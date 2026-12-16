#!/usr/bin/env bash
# Export with the matching Nix .NET template, then boot only what Godot distributed.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export XDG_DATA_HOME="$tmp/data"
mkdir -p "$XDG_DATA_HOME/godot" "$tmp/dist"
ln -s "$GODOT_TEMPLATES" "$XDG_DATA_HOME/godot/export_templates"
for marker in Domain/Generated/.gdignore Design/Generated/.gdignore; do
  [[ -f $marker ]] || { echo "missing Godot import marker: $marker" >&2; exit 1; }
done
timeout 300 godot-mono --headless --path . --export-release "Linux $GODOT_ARCH" "$tmp/dist/Starflake" 2>&1 | tee "$tmp/export.log"
if grep -Eq 'ERROR|Unhandled exception' "$tmp/export.log"; then exit 1; fi

data="$tmp/dist/data_Starflake_linuxbsd_$GODOT_ARCH"
for file in "$tmp/dist/Starflake.pck" "$data"/{Starflake.dll,GodotSharp.dll,libhostfxr.so,libcoreclr.so}; do
  [[ -s $file ]] || { echo "missing export file: $file" >&2; exit 1; }
done
tools/boot-check.sh "$tmp/dist"
