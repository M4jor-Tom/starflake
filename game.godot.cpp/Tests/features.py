"""Run every authored scenario against the C++ rules, then prove the run rejects mutations.

Without arguments: compile Tests/Features, check it against the authored inventory, execute
it with the scenarios program SCENARIOS names, reconcile the counts, then run the negative probes on
mutated copies. With --check DIR: do the same for DIR only, without probes.
"""

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

from gherkin.parser import Parser
from gherkin.pickles.compiler import Compiler

FEATURES = Path("Tests/Features")
# No default: `just mutate` must never fall back to another build's program.
RUNNER = Path(os.environ["SCENARIOS"])
ROLES = ("Context", "Action", "Outcome")
# The authored inventory: (cases, steps) per feature, Background steps counted per case.
# Update it deliberately with authored feature changes; it is not a scenario dispatcher.
INVENTORY = {
    "session.feature": (5, 24),
    "jump.feature": (8, 38),
    "respawn.feature": (2, 11),
    "flight.feature": (10, 43),
    "strafing.feature": (5, 15),
    "system_bounds.feature": (2, 7),
    "camera.feature": (5, 21),
    "combat.feature": (9, 40),
    "destruction.feature": (2, 8),
    "fuel_scoop.feature": (5, 38),
    "raider_ai.feature": (6, 36),
    "hud.feature": (10, 36),
    "pause.feature": (6, 31),
}
ROLE_TOTALS = {"Context": 98, "Action": 97, "Outcome": 153}
PASSED = re.compile(r"passed (\S+): (.*) \((\d+) steps\)")


class Rejected(Exception):
    """The features or their execution do not match what was authored."""


def compile_file(path: Path) -> list[dict]:
    doc = Parser().parse(path.read_text(encoding="utf-8"))
    doc["uri"] = path.name
    return Compiler().compile(doc)


def compile_dir(folder: Path) -> list[dict]:
    files = sorted(folder.glob("*.feature"))
    names = {p.name for p in files}
    if names != set(INVENTORY):
        missing = sorted(set(INVENTORY) - names)
        extra = sorted(names - set(INVENTORY))
        raise Rejected(f"feature files differ: missing {missing}, extra {extra}")
    return [row for p in files for row in compile_file(p)]


def check_case(row: dict) -> None:
    where = f"{row['uri']}: {row['name']}"
    if row["tags"]:
        tags = " ".join(tag["name"] for tag in row["tags"])
        raise Rejected(f"{where}: tagged {tags}")
    if not row["steps"]:
        raise Rejected(f"{where}: no steps")
    for number, step in enumerate(row["steps"], 1):
        if step["type"] not in ROLES:
            raise Rejected(f"{where}: step {number} has unknown role {step['type']}")
        if "argument" in step:
            raise Rejected(
                f"{where}: step {number} has an argument the runner cannot use"
            )
        if not step["text"].strip():
            raise Rejected(f"{where}: step {number} is empty")


def inventory(rows: list[dict]) -> tuple[dict, Counter]:
    seen = Counter((row["uri"], row["name"]) for row in rows)
    duplicates = sorted(f"{uri}: {name}" for (uri, name), n in seen.items() if n > 1)
    if duplicates:
        raise Rejected(f"duplicate scenarios: {duplicates}")
    features: dict = {uri: [0, 0] for uri in INVENTORY}
    roles: Counter = Counter()
    for row in rows:
        check_case(row)
        features[row["uri"]][0] += 1
        features[row["uri"]][1] += len(row["steps"])
        roles.update(step["type"] for step in row["steps"])
    for uri, (cases, steps) in features.items():
        if (cases, steps) != INVENTORY[uri]:
            want = INVENTORY[uri]
            raise Rejected(
                f"{uri}: {cases} cases and {steps} steps, expected {want[0]} and {want[1]}"
            )
    if dict(roles) != ROLE_TOTALS:
        raise Rejected(f"step roles {dict(roles)}, expected {ROLE_TOTALS}")
    return features, roles


def execute(rows: list[dict], flags: list[str]) -> str:
    try:
        done = subprocess.run(
            [str(RUNNER), *flags],
            input=json.dumps(rows),
            text=True,
            encoding="utf-8",
            stdout=subprocess.PIPE,
            check=True,
        )
    except subprocess.CalledProcessError as failed:
        print(failed.stdout, end="")
        raise Rejected(f"scenarios exited with {failed.returncode}") from None
    return done.stdout


def reconcile(output: str, features: dict, roles: Counter) -> None:
    ran: dict = {uri: [0, 0] for uri in INVENTORY}
    for line in output.splitlines():
        if found := PASSED.fullmatch(line):
            ran[found[1]][0] += 1
            ran[found[1]][1] += int(found[3])
    if ran != features:
        raise Rejected(f"executed {ran}, compiled {features}")
    cases = sum(n for n, _ in features.values())
    total = f"total: {cases} scenarios, {sum(roles.values())} steps: " + ", ".join(
        f"{roles[role]} {role}" for role in ROLES
    )
    if total not in output.splitlines():
        raise Rejected(f"the runner did not report {total!r}")


def check(folder: Path, flags: list[str]) -> None:
    rows = compile_dir(folder)
    features, roles = inventory(rows)
    output = execute(rows, flags)
    print(output, end="")
    reconcile(output, features, roles)


def mutate(root: Path, name: str, old: str, new: str) -> None:
    path = root / name
    text = path.read_text(encoding="utf-8")
    if old not in text:
        raise Rejected(f"probe cannot find {old!r} in {name}")
    path.write_text(text.replace(old, new, 1), encoding="utf-8")


def changed_fuel(root: Path) -> None:
    src = (root / "jump.feature").read_text(encoding="utf-8")
    assert src.count("Then the ship holds 10 fuel") == 2
    mutate(
        root,
        "jump.feature",
        "Then the ship holds 10 fuel",
        "Then the ship holds 11 fuel",
    )


FUEL = (
    'jump.feature: A jump with enough fuel spends the cost and arrives at rest: step 4 (Outcome) "the ship holds 11 fuel": fuel mismatch',
    changed_fuel,
    [],
)
DELETED = (
    "feature files differ: missing ['pause.feature'], extra []",
    lambda root: (root / "pause.feature").unlink(),
    [],
)
UNBOUND = (
    'pause.feature: Quit closes the game: step 3 (Outcome) "the game closes quietly": unbound step',
    lambda root: mutate(
        root, "pause.feature", "Then the game closes", "Then the game closes quietly"
    ),
    [],
)
BACKGROUND = (
    "fuel_scoop.feature: 5 cases and 33 steps, expected 5 and 38",
    lambda root: mutate(
        root, "fuel_scoop.feature", "    And a fuel capacity of 100\n", ""
    ),
    [],
)
SKIPPED = (
    "pause.feature: Quit closes the game: tagged @skip",
    lambda root: mutate(
        root,
        "pause.feature",
        "  Scenario: Quit closes the game",
        "  @skip\n  Scenario: Quit closes the game",
    ),
    [],
)
AMBIGUOUS = (
    'camera.feature: The camera is aligned at rest with the crosshair centred: step 1 (Context) "a pilot ship at rest with the crosshair centred": ambiguous step',
    lambda root: None,
    ["--duplicate-first-rule"],
)
PROBES = (FUEL, DELETED, UNBOUND, BACKGROUND, SKIPPED, AMBIGUOUS)
CRASHES = ("Sanitizer", "runtime error:", "Traceback", "Segmentation fault")


def probe(expected: str, change, flags: list[str]) -> None:
    with tempfile.TemporaryDirectory() as scratch:
        root = Path(scratch) / "Features"
        shutil.copytree(FEATURES, root)
        change(root)
        run = subprocess.run(
            [sys.executable, "-B", __file__, "--check", str(root), *flags],
            capture_output=True,
            text=True,
            encoding="utf-8",
            check=False,
        )
    output = run.stdout + run.stderr
    if run.returncode != 1 or expected not in output:
        raise Rejected(
            f"probe expected status 1 and {expected!r}, got {run.returncode}:\n{output}"
        )
    if crash := next((mark for mark in CRASHES if mark in output), None):
        raise Rejected(f"probe for {expected!r} crashed with {crash!r}:\n{output}")
    others = [other for other, _, _ in PROBES if other != expected and other in output]
    if others:
        raise Rejected(f"probe for {expected!r} also reported {others}")
    print(f"rejected as expected: {expected}")


def main(args: list[str]) -> None:
    if args[:1] == ["--check"] and len(args) >= 2:
        check(Path(args[1]), args[2:])
        return
    if args:
        raise Rejected("usage: features.py [--check DIR [--duplicate-first-rule]]")
    if len({expected for expected, _, _ in PROBES}) != len(PROBES):
        raise Rejected("negative probes must fail in distinct ways")
    check(FEATURES, [])
    print(f"reconciled: {len(INVENTORY)} features against the authored inventory")
    for expected, change, flags in PROBES:
        probe(expected, change, flags)
    print(f"features: passed, {len(PROBES)} negative probes rejected")


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except Rejected as error:
        sys.exit(f"features: {error}")
