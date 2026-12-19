#!/usr/bin/env bash
# Lock the actual build graph, not the game source. Each input derivation ID
# covers its transitive dependencies. Review the printed list before repinning.
set -euo pipefail
export LC_ALL=C

check() {
  local system=$1 expected=$2 inputs actual
  # Normalize both Nix JSON formats to sorted derivation names and outputs.
  inputs=$(nix derivation show --no-update-lock-file ".#packages.$system.game" |
    jq -er '(.derivations // .)[] | (.inputs.drvs // .inputDrvs) | to_entries[] |
      (.key | split("/") | last) + " " + ((.value | if type == "array" then . else .outputs end) | sort | join(" "))' |
    sort)
  actual=$(sha256sum <<< "$inputs")
  if [[ ${actual%% *} != "$expected" ]]; then
    printf '%s game build inputs changed (%s):\n%s\n' "$system" "${actual%% *}" "$inputs" >&2
    exit 1
  fi
}

check x86_64-linux 61498b21a392b78b15f642f117a1b5f79b0253ba283b3db1c663a6da0fb3ba28
check aarch64-linux 39f104767040180b7a84b576251294953c5bbc0a0bd2ff613210d8d73e7de000
