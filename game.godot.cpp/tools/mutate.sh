#!/usr/bin/env bash
# Mutation testing of the rules sources: `diff` mutates the lines changed since
# BASE, `full` all of them; SHARD ("k/N", k from 0) keeps one part of either.
# Fails under THRESHOLD (percent of mutants killed) and prints each surviving
# mutant as `survivor file:line:code`. The recipes pass the settings and run
# the tests first.
set -euo pipefail

threshold=${THRESHOLD:?}
out=reports/mutation
mkdir -p "$out"
base=""
if [[ $1 == diff ]]; then
  base=$(git merge-base "origin/${BASE:?}" HEAD 2>/dev/null || git merge-base "$BASE" HEAD)
fi

gate() { # <killed> <total>
  if [ "$2" -eq 0 ]; then
    echo "mutation: nothing to mutate"
    exit 0
  fi
  score=$(($1 * 100 / $2))
  echo "mutation score: $score% ($1/$2 mutants killed, threshold $threshold%)"
  if [ "$score" -lt "$threshold" ]; then
    echo "mutation: below the threshold, kill the survivors listed above with tests" >&2
    exit 1
  fi
}

# universalmutator writes one mutant per rule match. Each replaces its source in
# place, the sanitized programs rebuild, and the tests that build that source
# run until one fails. A mutant the compiler rejects is unviable, not counted.
read -ra sources < <(sed -n 's/^set(rules \(.*\))$/\1/p' CMakeLists.txt) || true
if ((${#sources[@]} == 0)); then
  echo "mutation: CMakeLists.txt has no set(rules ...) line" >&2
  exit 1
fi
backup=$out/backup
restore() { # every source a run mutated, also after an interrupted run
  [[ -d $backup ]] || return 0
  # A plain copy dates the source after its mutant's object: it recompiles.
  cp -r "$backup/." .
  rm -rf "$backup"
}
if [[ -d $backup ]]; then echo "mutation: restoring sources an interrupted run left mutated"; fi
restore
trap restore EXIT
trap 'exit 130' INT TERM

targets=("${sources[@]}")
if [[ -n $base ]]; then
  mapfile -t targets < <(
    git diff --name-only --relative --diff-filter=AMR "$base" -- "${sources[@]}"
    git ls-files --others --exclude-standard -- "${sources[@]}"
  )
fi
((${#targets[@]} > 0)) || gate 0 0
mutants=$out/mutants
rm -rf "$mutants"
for f in "${targets[@]}"; do
  dir=$mutants/$f
  mkdir -p "$dir"
  args=(--noCheck --mutantDir "$PWD/$dir")
  # A tracked source mutates the lines the diff adds; an untracked one, all.
  if [[ -n $base ]] && git ls-files --error-unmatch -- "$f" >/dev/null 2>&1; then
    git diff -U0 "$base" -- "$f" |
      sed -n 's/^@@ [^+]*+\([0-9]*\)\(,\([0-9]*\)\)\{0,1\} @@.*/\1 \3/p' |
      while read -r start count; do seq "$start" $((start + ${count:-1} - 1)); done >"$dir.lines"
    args+=(--lines "$PWD/$dir.lines")
  fi
  # `mutate` is universalmutator's command (mutator.nix). It writes a scratch
  # mutant into its working directory.
  (cd "$out" && mutate "$OLDPWD/$f" "${args[@]}") >"$dir.log"
done
IFS=/ read -r part parts <<<"${SHARD:-0/1}"
mapfile -t picked < <(find "$mutants" -name '*.mutant.*.cpp' | sort -V |
  awk -v k="$part" -v n="$parts" '(NR - 1) % n == k')
((${#picked[@]} > 0)) || gate 0 0

limit=600 # seconds before a looping mutant counts as caught
probes=()
caught() { # the acceptance tests, then each probe recipe that builds the source
  timeout -k 10 "$limit" just --no-deps acceptance >/dev/null 2>&1 || return 0
  local recipe
  for recipe in "${probes[@]}"; do
    timeout -k 10 "$limit" just --no-deps "$recipe" >/dev/null 2>&1 || return 0
  done
  return 1
}
where() { # <original> <mutant>: the mutated line's number and code
  diff "$1" "$2" | sed -n -e '1s/^\([0-9]*\).*/\1/p' -e 's/^> *//p' | paste -sd: - || true
}

echo "mutation: ${#picked[@]} mutants of ${targets[*]}"
killed=0 total=0 current=""
for m in "${picked[@]}"; do
  f=${m#"$mutants"/}
  f=${f%/*}
  if [[ $f != "$current" ]]; then
    current=$f probes=()
    for recipe in unit load; do
      if [[ $(just --show "$recipe") == *"$f"* ]]; then probes+=("$recipe"); fi
    done
  fi
  if [[ ! -f $backup/$f ]]; then
    mkdir -p "$(dirname "$backup/$f")"
    # Whole or absent: restore never copies back half a file.
    cp "$f" "$out/staging"
    mv "$out/staging" "$backup/$f"
  fi
  cp "$m" "$f"
  if just sanitized >/dev/null 2>&1; then
    total=$((total + 1))
    if caught; then
      killed=$((killed + 1))
    else
      echo "survivor $f:$(where "$backup/$f" "$m")"
    fi
  fi
  cp "$backup/$f" "$f"
done
gate "$killed" "$total"
