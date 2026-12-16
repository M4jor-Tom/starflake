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

check x86_64-linux d11adec37b07643c05348cb6ab9e4944ffc91763c99390db827af6f96ee5630c
check aarch64-linux c7bb17c7ebd1a7ba13e62d263d86a4ea5ce1925ebc0efff58c5fbb224c86a8fb
