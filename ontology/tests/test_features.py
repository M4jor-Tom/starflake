"""Every ontology feature must contain at least one Gherkin scenario."""

from pathlib import Path

from gherkin.parser import Parser
from gherkin.pickles.compiler import Compiler

ROOT = Path(__file__).resolve().parents[1]


def test_feature_files_have_scenarios():
    paths = sorted((ROOT / "features").rglob("*.feature"))
    assert paths, "no .feature files in features/"
    for path in paths:
        document = Parser().parse(path.read_text(encoding="utf-8"))
        assert Compiler().compile(document | {"uri": str(path)}), f"no scenarios in {path}"
