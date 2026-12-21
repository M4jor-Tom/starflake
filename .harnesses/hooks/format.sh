#!/usr/bin/env bash
# After-edit hook of every harness: formats the file it is given with treefmt,
# as the game's treefmt.toml says.
set -euo pipefail
root=$(realpath "$(dirname "$0")/../..")
game=$root/game.godot.cpp
file=$(realpath -m -- "$1")
# An agent also edits the other projects and files treefmt.toml has no formatter
# for: those return here, before the game shell is entered. The root `just lint`
# keeps every include in the "*.<extension>" form this reads.
[[ $file == "$game"/* ]] && grep -qF "\"*.${file##*.}\"" "$game/treefmt.toml" || exit 0
# Outside the game shell, the flake provides treefmt and its formatters.
shell=()
[[ -n ${GODOT_CPP-} ]] || shell=(nix develop --no-update-lock-file "$root#game" --command)
# No cache: an edited file never hits it, and edits made at once queue on its lock.
exec "${shell[@]}" treefmt --no-cache -C "$game" "$file"
