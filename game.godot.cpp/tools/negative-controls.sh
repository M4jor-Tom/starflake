#!/usr/bin/env bash
set -euo pipefail
e=$(mktemp -d)
trap 'rm -rf "$e"' EXIT
mkdir "$e/game"
cp -r project.godot Main.tscn starflake.gdextension bin content spec justfile "$e/game/"
check=$PWD/tools/boot-check.sh
cd "$e/game"
just import-project
boot() { local id=$1; shift; bash "$check" "$id" -- godot --headless --path "$PWD" "$@"; }
reject() {
  local rc=0
  boot "$id" "${@:2}" > "$e/log" 2>&1 || rc=$?
  (( rc != 0 && rc != 124 ))
  grep -F -- "$1" "$e/log"
  if grep -F 'Starflake ready:' "$e/log"; then exit 1; fi
}
id=$(jq -er .starting_system spec/session.json)
other=$(jq -er --arg id "$id" '[.star_systems[].id | select(.!=$id)][0]' content/Generated/core.json)
cp spec/session.json "$e/original"
jq --arg id "$other" '.starting_system=$id' "$e/original" > spec/session.json
boot "$other"
jq '.starting_system="absent-system"' "$e/original" > spec/session.json
reject 'absent-system'
rc=0
timeout 120 godot --headless --path . -- --boot-check > "$e/raw" 2>&1 || rc=$?
test "$rc" = 1
grep -F 'session.json: starting_system:' "$e/raw"
cp "$e/original" spec/session.json
cp spec/controls.json "$e/controls"
jq '(.actions[] | select(.id=="jump").kind)="hold"' "$e/controls" > spec/controls.json
reject "controls.json: action 'jump' has wrong kind 'hold'"
cp "$e/controls" spec/controls.json
cp spec/hud.json "$e/hud"
jq '(.readouts[] | select(.id=="jump_route_none").text)="{binding:warp}"' \
  "$e/hud" > spec/hud.json
reject "hud.json: jump_route_none: unknown placeholder 'binding:warp'"
cp "$e/hud" spec/hud.json
for path in content/Generated/core.json spec/*.json; do
  mv "$path" "$e/file"
  reject "$path"
  mv "$e/file" "$path"
done
mv bin "$e/libraries"
reject 'libstarflake' --quit-after 10
