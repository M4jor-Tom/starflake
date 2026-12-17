#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
shopt -s nullglob
src=(Domain/*.{cpp,hpp} Design/*.{cpp,hpp} Tests/*.{cpp,hpp} Game/*.{cpp,hpp})
(( ${#src[@]} > 0 ))
for f in "${src[@]}"; do
  awk 'NR > 1000 { print FILENAME ": too long"; exit 1 }' "$f"
done
clang-format --dry-run --Werror "${src[@]}"
clang-tidy Domain/*.cpp Design/*.cpp Tests/*.cpp -- \
  -std=c++17 -DCOMBINED -I. -IGenerated
