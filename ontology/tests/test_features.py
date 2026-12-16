"""Check ontology feature syntax and the fixture-backed melting-radius examples."""

from math import pi, sqrt
from pathlib import Path

import yaml
from gherkin.parser import Parser
from gherkin.pickles.compiler import Compiler

ROOT = Path(__file__).resolve().parents[1]


def test_feature_files_have_scenarios():
    paths = sorted((ROOT / "features").rglob("*.feature"))
    assert paths, "no .feature files in features/"
    for path in paths:
        document = Parser().parse(path.read_text(encoding="utf-8"))
        assert Compiler().compile(document | {"uri": str(path)}), (
            f"no scenarios in {path}"
        )


def test_reference_melting_radii():
    galaxy = yaml.safe_load((ROOT / "tests/data/valid/Galaxy-001.yaml").read_text())
    sol = next(s for s in galaxy["star_systems"] if s["id"] == "sol")
    materials = {m["name"]: m for m in galaxy["materials"]}

    path = ROOT / "features/competency_questions.feature"
    feature = Parser().parse(path.read_text(encoding="utf-8"))["feature"]
    (examples,) = (
        table
        for child in feature["children"]
        for table in child.get("scenario", {}).get("examples", [])
        if table["name"] == "Reference melting radii"
    )
    columns = [cell["value"] for cell in examples["tableHeader"]["cells"]]
    sigma = 5.670374419e-8  # Stefan–Boltzmann constant, W m⁻² K⁻⁴
    seen = set()
    for row in examples["tableBody"]:
        case = dict(zip(columns, (cell["value"] for cell in row["cells"]), strict=True))
        name = case["material"]
        seen.add(name)
        temperature = materials[name]["reference_melting_point"]
        assert temperature == float(case["temperature_K"]), name
        metres = sqrt(sol["stellar_luminosity"] / (16 * pi * sigma)) / temperature**2
        # The examples give million km, rounded to three significant figures.
        assert float(f"{metres / 1e9:.3g}") == float(case["million_km"]), name
    assert {"pure iron", "water ice"} <= seen
