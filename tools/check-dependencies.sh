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

check x86_64-linux 0d7f1599fbf2040fe93ae7bae99a1de9ca4cccbb3533603f320ee2e5f4107c07
check aarch64-linux 8b5e1ef2e910dbb9f507f7dd209141115310657b433294bd5ff9605b555542ab
