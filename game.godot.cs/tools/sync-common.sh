#!/usr/bin/env bash
# Stage on the same filesystem so publication uses renames.
prepare() {
  local marker=$1/.gdignore
  shift
  if [[ $# -gt 1 || ( $# -eq 1 && $1 != --check ) ]]; then
    echo "usage: $0 [--check]" >&2
    exit 2
  fi
  check=${1:-}
  if [[ ! -f $marker ]]; then
    echo "missing Godot import marker: $marker" >&2
    exit 1
  fi
  tmp=$(mktemp -d "$PWD/.sync.XXXXXXXX")
  out=$tmp/out
  trap 'rm -rf "$tmp"' EXIT
  # The Nix application links gen-csharp from its locked Python environment.
  # Use its matching validator and PyYAML, never the developer's ambient Python.
  local cli
  cli=$(realpath "$(command -v gen-csharp)")
  test -x "${cli%/*}/linkml-validate" && test -x "${cli%/*}/python" || {
    echo 'missing generator environment; run inside nix develop' >&2
    exit 1
  }
  export PATH="${cli%/*}:$PATH"
}

generate() {
  if [[ -n ${LINKML_CSHARP_SOURCE:-} && -z ${CI:-} ]]; then
    uvx --from "$LINKML_CSHARP_SOURCE" gen-csharp "$@"
  else
    gen-csharp "$@"
  fi
}

# Keep unrelated files (including .gdignore). If a rename fails, restore all prior directories.
publish() {
  local pattern dir mask
  dirs=()
  for pattern; do
    dir=${pattern%/*}
    mask=${pattern##*/}
    if [[ $check == --check ]]; then
      if [[ $mask == '*.'* ]]; then
        diff -r -x .gdignore "$out/$dir" "$dir"
      else
        diff -u "$out/$pattern" "$pattern"
      fi
      continue
    fi
    dirs+=("$dir")
    mkdir -p "$tmp/new/$dir" "$tmp/old/$(dirname "$dir")"
    if [[ -d $dir ]]; then cp -a "$dir/." "$tmp/new/$dir/"; fi
    if [[ $mask == '*.'* ]]; then
      rm -f "$tmp/new/$dir"/*."${mask#*.}"
      cp "$out/$dir"/*."${mask#*.}" "$tmp/new/$dir/"
    else
      cp --remove-destination "$out/$pattern" "$tmp/new/$pattern"
    fi
  done
  trap rollback EXIT
  for dir in "${dirs[@]}"; do
    if [[ -d $dir ]]; then mv -T "$dir" "$tmp/old/$dir"; fi
    mv -T "$tmp/new/$dir" "$dir"
  done
  trap 'rm -rf "$tmp"' EXIT
}

rollback() {
  local dir
  for dir in "${dirs[@]}"; do
    if [[ ! -d $tmp/new/$dir ]]; then mv -T "$dir" "$tmp/new/$dir"; fi
    if [[ -d $tmp/old/$dir ]]; then mv -T "$tmp/old/$dir" "$dir"; fi
  done
  rm -rf "$tmp"
}
