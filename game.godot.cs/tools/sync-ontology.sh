#!/usr/bin/env bash
# Regenerate the domain classes and validated starting galaxy, or compare with --check.
set -euo pipefail
cd "$(dirname "$0")/.."
source tools/sync-common.sh
prepare Domain/Generated "$@"

schema=../ontology/src/starflake_ontology.yaml
galaxy=../ontology/data/core.json
linkml-validate -s "$schema" -C Galaxy "$galaxy"
generate "$schema" -d "$out/Domain/Generated" --namespace Starflake.Domain --nominal-types
mkdir -p "$out/content/Generated"
cp "$galaxy" "$out/content/Generated/core.json"
publish 'Domain/Generated/*.cs' content/Generated/core.json
