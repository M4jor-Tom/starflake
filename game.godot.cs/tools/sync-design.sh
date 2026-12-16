#!/usr/bin/env bash
# Sync the pinned design release: spec/*.json (from its YAML), Tests/Features
# and Design/Generated. Run inside `nix develop`.
#
#   tools/sync-design.sh          # sync everything
#   tools/sync-design.sh --check  # compare all three with the release; write nothing, fail on drift
#
# Overrides for local checkouts:
#   STARFLAKE_DESIGN_REPO=file://$PWD/../design.game STARFLAKE_ONTOLOGY_REPO=file://$PWD/../ontology \
#     UV_NO_CACHE=1 LINKML_CSHARP_SOURCE=../../linkml-csharp tools/sync-design.sh
set -euo pipefail
cd "$(dirname "$0")/.."
source design.lock
source tools/sync-common.sh
prepare Design/Generated "$@"

# init + fetch instead of clone --branch: a shallow clone of an annotated tag warns that it "is not a commit".
git init --quiet "$tmp/design"
git -C "$tmp/design" fetch --quiet --depth 1 "${STARFLAKE_DESIGN_REPO:-$DESIGN_REPO}" "$DESIGN_REF"
git -C "$tmp/design" -c advice.detachedHead=false checkout --quiet FETCH_HEAD

mkdir -p "$out/spec" "$out/Tests/Features"
for yaml in "$tmp"/design/spec/*.yaml; do
  python -c \
    'import json, sys, yaml; open(sys.argv[2], "w", encoding="utf-8").write(json.dumps(yaml.safe_load(open(sys.argv[1], encoding="utf-8")), indent=2, ensure_ascii=False) + "\n")' \
    "$yaml" "$out/spec/$(basename "$yaml" .yaml).json"
done
cp "$tmp"/design/features/*.feature "$out/Tests/Features/"

"$tmp/design/tools/fetch-ontology.sh" # the design schema imports the ontology it pins
# Each module of the imported ontology owns its types; do not generate them again under Design.
imports=()
for module in "$tmp"/design/.ontology/src/{*,*/*}.yaml; do
  name=$(python -c 'import sys, yaml; print(yaml.safe_load(open(sys.argv[1]))["name"])' "$module")
  imports+=(--import-namespace "$name=Starflake.Domain")
done
generate "$tmp/design/schema/starflake_design.yaml" -d "$out/Design/Generated" \
  --namespace Starflake.Design "${imports[@]}"

publish 'spec/*.json' 'Tests/Features/*.feature' 'Design/Generated/*.cs'
