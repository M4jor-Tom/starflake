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
  boot "$id" > "$e/log" 2>&1 || rc=$?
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
for path in content/Generated/core.json spec/*.json; do
  mv "$path" "$e/file"
  reject "$path"
  mv "$e/file" "$path"
done
mv bin "$e/libraries"
rc=0
boot "$id" --quit-after 10 > "$e/log" 2>&1 || rc=$?
(( rc != 0 ))
grep -F 'libstarflake' "$e/log"
if grep -F 'Starflake ready:' "$e/log"; then exit 1; fi
