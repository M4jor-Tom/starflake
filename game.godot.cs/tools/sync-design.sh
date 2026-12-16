#!/usr/bin/env bash
# Regenerate the game specification, acceptance scenarios and classes, or compare with --check.
set -euo pipefail
cd "$(dirname "$0")/.."
source tools/sync-common.sh
prepare Design/Generated "$@"

mkdir -p "$out/spec" "$out/Tests/Features"
for yaml in ../design.game/spec/*.yaml; do
  python -c \
    'import json, sys, yaml; open(sys.argv[2], "w", encoding="utf-8").write(json.dumps(yaml.safe_load(open(sys.argv[1], encoding="utf-8")), indent=2, ensure_ascii=False) + "\n")' \
    "$yaml" "$out/spec/$(basename "$yaml" .yaml).json"
done
cp ../design.game/features/*.feature "$out/Tests/Features/"

# Imported ontology types already belong to Starflake.Domain.
imports=()
for module in ../ontology/src/{*,*/*}.yaml; do
  name=$(python -c 'import sys, yaml; print(yaml.safe_load(open(sys.argv[1]))["name"])' "$module")
  imports+=(--import-namespace "$name=Starflake.Domain")
done
generate ../design.game/schema/starflake_design.yaml -d "$out/Design/Generated" \
  --namespace Starflake.Design "${imports[@]}"

publish 'spec/*.json' 'Tests/Features/*.feature' 'Design/Generated/*.cs'
