#!/usr/bin/env bash
# Formats files in place with the formatters `just lint` checks; `just fmt` and
# any agent's after-edit hook call it. .clang-format-ignore skips generated code.
set -euo pipefail
# Only this project's sources: an agent started at the repository root also
# edits the other projects. Nothing left returns before entering the game shell.
mapfile -t real < <(realpath -m -- "$(dirname "$0")/.." "$@")
here=${real[0]}
cxx=() py=()
for f in "${real[@]:1}"; do
  case $f in
    "$here"/*.cpp | "$here"/*.hpp) cxx+=("$f") ;;
    "$here"/*.py) py+=("$f") ;;
  esac
done
((${#cxx[@]} + ${#py[@]})) || exit 0
# Outside the game shell, the flake at the repository root provides them.
if [[ -z ${GODOT_CPP-} ]]; then
  root=$(git -C "$here" rev-parse --show-toplevel)
  exec nix develop --no-update-lock-file "$root#game" --command "$0" "${cxx[@]}" "${py[@]}"
fi
[[ ${#cxx[@]} -eq 0 ]] || clang-format -i "${cxx[@]}"
[[ ${#py[@]} -eq 0 ]] || ruff format -q "${py[@]}"
