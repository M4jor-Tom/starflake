#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
shopt -s nullglob
src=(Domain/*.{cpp,hpp} Design/*.{cpp,hpp} Tests/*.{cpp,hpp} Game/*.{cpp,hpp})
if [[ -d Sim ]]; then
  src+=(Sim/*.{cpp,hpp})
fi
(( ${#src[@]} > 0 ))
[[ -f Design/play.hpp && -f Design/play.cpp ]]
for f in "${src[@]}"; do
  awk 'NR > 1000 { print FILENAME ": too long"; exit 1 }' "$f"
done
clang-format --dry-run --Werror "${src[@]}"
clang-tidy -p .build/check Domain/*.cpp Design/*.cpp Sim/*.cpp Tests/edges.cpp
clang-tidy Domain/*.cpp Design/*.cpp Tests/*.cpp Sim/*.cpp -- -std=c++17 -DCOMBINED -I. -IGenerated \
  -isystem "$GODOT_CPP/include" -isystem .build/check/godot-cpp/gen/include
