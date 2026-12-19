#!/usr/bin/env bash
# Formats files in place with the formatters `just lint` checks; `just fmt` and
# any agent's after-edit hook call it. .clang-format-ignore skips generated code.
set -euo pipefail
# Nothing it formats: return before entering the game shell.
case " $* " in *".cpp "* | *".hpp "* | *".py "*) ;; *) exit 0 ;; esac
# Outside the game shell, the flake at the repository root provides them.
if [[ -z ${GODOT_CPP-} ]]; then
  root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
  exec nix develop --no-update-lock-file "$root#game" --command "$0" "$@"
fi
for f in "$@"; do
  case "$f" in
    *.cpp | *.hpp) clang-format -i "$f" ;;
    *.py) ruff format -q "$f" ;;
  esac
done
