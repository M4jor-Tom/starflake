"""Validate authored inputs and publish or compare the managed snapshots."""

import argparse
import json
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

import yaml

MANAGED = {
    Path("Generated"): "model.hpp",
    Path("content/Generated"): "core.json",
    Path("spec"): "*.json",
    Path("Tests/Features"): "*.feature",
}


def generate(root: Path) -> bytes:
    return subprocess.check_output(
        [
            "gen-cpp-header",
            "--id-references",
            "--nominal-types",
            "--namespace",
            "model",
            str(root / "design.game/schema/starflake_design.yaml"),
        ]
    )


def validate(inputs: Path):
    # Keep uv environments and test/lint caches out of the authored directories.
    with tempfile.TemporaryDirectory(prefix="starflake-validation-") as temporary:
        env = os.environ | {
            "PYTHONDONTWRITEBYTECODE": "1",
            "RUFF_NO_CACHE": "true",
            "PYTEST_ADDOPTS": "-p no:cacheprovider",
            "UV_LOCKED": "1",
        }
        for directory, command in (
            (
                "ontology",
                [
                    "uv",
                    "run",
                    "--locked",
                    "linkml-validate",
                    "-s",
                    "src/starflake_ontology.yaml",
                    "-C",
                    "Galaxy",
                    "data/core.json",
                ],
            ),
            ("design.game", ["just", "test"]),
        ):
            env["UV_PROJECT_ENVIRONMENT"] = str(Path(temporary) / directory)
            subprocess.run(command, cwd=inputs / directory, env=env, check=True)


def snapshots(inputs: Path) -> dict[Path, bytes]:
    outputs = {
        Path("Generated/model.hpp"): generate(inputs),
        Path("content/Generated/core.json"): (
            inputs / "ontology/data/core.json"
        ).read_bytes(),
    }
    for source in sorted((inputs / "design.game/spec").glob("*.yaml")):
        data = yaml.safe_load(source.read_bytes())
        outputs[Path("spec") / (source.stem + ".json")] = (
            json.dumps(data, ensure_ascii=False, indent=2) + "\n"
        ).encode()
    for source in sorted((inputs / "design.game/features").glob("*.feature")):
        outputs[Path("Tests/Features") / source.name] = source.read_bytes()
    return outputs


def check(outputs: dict[Path, bytes]) -> bool:
    expected = set(outputs)
    actual = {
        path
        for directory, pattern in MANAGED.items()
        for path in directory.glob(pattern)
    }
    missing = expected - actual
    extra = actual - expected
    stale = {path for path in expected & actual if path.read_bytes() != outputs[path]}
    for label, paths in (("missing", missing), ("stale", stale), ("extra", extra)):
        for path in sorted(paths):
            print(f"{label}: {path}")
    return not (missing or stale or extra)


def publish(outputs: dict[Path, bytes]):
    # Both staging and backups live on the output filesystem, as in sync-common.sh.
    with tempfile.TemporaryDirectory(prefix=".sync-", dir=".") as temporary:
        stage = Path(temporary)
        for directory, pattern in MANAGED.items():
            new = stage / "new" / directory
            if directory.exists():
                shutil.copytree(directory, new, symlinks=True)
            else:
                new.mkdir(parents=True)
            for path in new.glob(pattern):
                path.unlink()
        for path, data in outputs.items():
            (stage / "new" / path).write_bytes(data)
        subprocess.run(
            [
                "c++",
                "-std=c++17",
                "-pedantic-errors",
                "-DCOMBINED",
                "-I" + str(stage / "new/Generated"),
                "-fsyntax-only",
                "Tests/model_contract.cpp",
            ],
            check=True,
        )
        moved = []
        try:
            for directory in MANAGED:
                backup = stage / "old" / directory
                backup.parent.mkdir(parents=True, exist_ok=True)
                directory.parent.mkdir(parents=True, exist_ok=True)
                if directory.exists():
                    directory.rename(backup)
                moved.append(directory)
                (stage / "new" / directory).rename(directory)
        except BaseException:
            for directory in reversed(moved):
                if directory.exists():
                    shutil.rmtree(directory)
                backup = stage / "old" / directory
                if backup.exists():
                    backup.rename(directory)
            raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--check", action="store_true", help="report drift without writing outputs"
    )
    args = parser.parse_args()
    os.chdir(Path(__file__).resolve().parents[1])
    inputs = Path("..")
    validate(inputs)
    outputs = snapshots(inputs)
    if args.check:
        return 0 if check(outputs) else 1
    publish(outputs)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
