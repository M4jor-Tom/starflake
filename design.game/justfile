# Validate the whole specification.
test: lint
    uv run pytest

# Check the Python files and lint all authored LinkML modules.
lint: fetch
    ruff check
    ruff format --check
    uv run linkml-lint schema

# Fetch the ontology release pinned in design.lock.
fetch:
    tools/fetch-ontology.sh
