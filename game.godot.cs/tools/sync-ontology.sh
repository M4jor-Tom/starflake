#!/usr/bin/env bash
# Regenerate the domain classes and starting galaxy from one pinned revision.
# Pass --check to detect drift without changing the working tree. Run inside `nix develop`.
#
# Overrides for local checkouts:
#   STARFLAKE_ONTOLOGY_REPO=file://$PWD/../ontology UV_NO_CACHE=1 LINKML_CSHARP_SOURCE=../../linkml-csharp tools/sync-ontology.sh
set -euo pipefail
cd "$(dirname "$0")/.."
source ontology.lock

source tools/sync-common.sh
prepare Domain/Generated "$@"

# init + fetch instead of clone --branch: a shallow clone of an annotated tag warns that it "is not a commit".
git init --quiet "$tmp/ontology"
git -C "$tmp/ontology" fetch --quiet --depth 1 "${STARFLAKE_ONTOLOGY_REPO:-$ONTOLOGY_REPO}" "$ONTOLOGY_REF"
git -C "$tmp/ontology" -c advice.detachedHead=false checkout --quiet FETCH_HEAD
schema="$tmp/ontology/src/starflake_ontology.yaml"
galaxy="$tmp/ontology/data/core.json"
linkml-validate -s "$schema" -C Galaxy "$galaxy"
generate "$schema" -d "$out/Domain/Generated" --namespace Starflake.Domain
mkdir -p "$out/content/Generated"
cp "$galaxy" "$out/content/Generated/core.json"
publish 'Domain/Generated/*.cs' content/Generated/core.json
