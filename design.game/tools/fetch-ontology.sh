#!/usr/bin/env bash
# Clone the ontology release pinned in design.lock into .ontology/ (gitignored).
# Override for an unpublished local checkout:
#   STARFLAKE_ONTOLOGY_REPO=file://$PWD/../ontology tools/fetch-ontology.sh
set -euo pipefail
cd "$(dirname "$0")/.."
# shellcheck source=../design.lock
source design.lock

if [ -d .ontology/.git ] && [ "$(git -C .ontology rev-parse HEAD)" = "$ONTOLOGY_REF" ]; then
  exit 0
fi
rm -rf .ontology
git init --quiet .ontology
git -C .ontology fetch --quiet --depth 1 "${STARFLAKE_ONTOLOGY_REPO:-$ONTOLOGY_REPO}" "$ONTOLOGY_REF"
git -C .ontology -c advice.detachedHead=false checkout --quiet FETCH_HEAD
