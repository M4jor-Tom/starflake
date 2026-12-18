#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
shopt -s nullglob
src=(Domain/*.{cpp,hpp} Design/*.{cpp,hpp} Sim/*.{cpp,hpp} Tests/*.{cpp,hpp} Game/*.{cpp,hpp})
(( ${#src[@]} > 0 ))
for f in "${src[@]}"; do
  awk 'NR > 1000 { print FILENAME ": too long"; exit 1 }' "$f"
done
clang-format --dry-run --Werror "${src[@]}"
# Each source the check build compiles, once: the game library's rules, not the
# sanitized test copy of the same files.
db=$(mktemp -d)
trap 'rm -rf "$db"' EXIT
jq '[.[] | select(.output | test("/CMakeFiles/(starflake|edges|scenarios)\\.dir/"))]' \
  .build/check/compile_commands.json > "$db/compile_commands.json"
mapfile -t indexed < <(jq -r '.[].file' "$db/compile_commands.json")
mapfile -t objects < <(jq -r '.[] | select(.output | test("/starflake\\.dir/")) |
  .directory as $d | .output | ltrimstr($d + "/")' "$db/compile_commands.json")
(( ${#indexed[@]} > 0 && ${#objects[@]} > 0 ))
# The game library's own warnings-as-errors compile, without linking. The test
# programs compile under the same flags where they run: unit here, the rest on push.
ninja -C .build/check -j "${NIX_BUILD_CORES:-2}" "${objects[@]}"
# The check build instruments the tests for GCC's sanitizers, whose headers clang cannot see,
# and silences a GCC-only warning; the analysis reads the same code uninstrumented.
# One file per process, in parallel; xargs fails if any file does.
printf '%s\0' "${indexed[@]}" | xargs -0 -n1 -P"$(nproc)" clang-tidy -p "$db" \
  --extra-arg=-fno-sanitize=all --extra-arg=-UASAN_ENABLED \
  --extra-arg=-UUBSAN_ENABLED --extra-arg=-Wno-unknown-warning-option
# Sources outside the check build: the unit, loader and contract probes.
rest=()
for f in Domain/*.cpp Design/*.cpp Sim/*.cpp Game/*.cpp Tests/*.cpp; do
  [[ " ${indexed[*]} " == *" $PWD/$f "* ]] || rest+=("$f")
done
(( ${#rest[@]} == 0 )) || printf '%s\0' "${rest[@]}" | xargs -0 -I{} -P"$(nproc)" \
  clang-tidy {} -- -std=c++17 -DCOMBINED -I. -IGenerated \
  -isystem "$GODOT_CPP/include" -isystem .build/check/godot-cpp/gen/include
