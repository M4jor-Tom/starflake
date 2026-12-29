"""The real pinned CLI must preserve each independent schema change."""

import shutil
import subprocess
import tempfile
from pathlib import Path

import yaml

from tools.sync import control_labels, generate


def check_captions(inputs: Path, root: Path):
    labels = yaml.safe_load(
        (inputs / "design.game/spec/control_labels.yaml").read_bytes()
    )
    labels["mouse_motion"] = '🎮 "cursor"'
    labels["PadButton"]["face_a"] = "🎮 A"
    (root / "captions.hpp").write_bytes(control_labels(labels))
    probe = root / "captions.cpp"
    probe.write_text(
        """#include "captions.hpp"
#include <string_view>
using namespace control_labels;
static_assert(std::string_view(mouse_motion) == R"(🎮 "cursor")");
static_assert(std::string_view(caption(model::PadButton::FACE_A)) == "🎮 A");""",
        encoding="utf-8",
    )
    subprocess.run(
        ["c++", "-std=c++17", "-IGenerated", "-fsyntax-only", str(probe)], check=True
    )


def main():
    inputs = Path(__file__).resolve().parents[2]
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        check_captions(inputs, root)
        for directory in ("ontology/src", "design.game/schema"):
            shutil.copytree(inputs / directory, root / directory)
        path = root / "ontology/src/galaxy/star_systems.yaml"
        original = path.read_bytes()
        baseline = generate(root)
        assert baseline == generate(root), "non-deterministic generation"
        changes = [
            ("bounds_radius", {"range": "Speed"}, b"Speed bounds_radius;"),
            (
                "stellar_luminosity",
                {"range": "float"},
                b"std::optional<float> stellar_luminosity",
            ),
            (
                "jump_targets",
                {"inlined": True, "inlined_as_list": True},
                b"std::vector<StarSystem> jump_targets",
            ),
            ("bounds_radius", {}, b"Distance bounds_test;"),
        ]
        for field, update, expected in changes:
            schema = yaml.safe_load(original)
            attrs = schema["classes"]["StarSystem"]["attributes"]
            if update:
                attrs[field].update(update)
            else:
                attrs["bounds_test"] = attrs.pop(field)
            path.write_text(yaml.safe_dump(schema, sort_keys=False), encoding="utf-8")
            changed = generate(root)
            assert expected not in baseline and expected in changed, field
            print(f"mutation preserved: {expected.decode()}")


if __name__ == "__main__":
    main()
