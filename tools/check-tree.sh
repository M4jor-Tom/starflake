#!/usr/bin/env bash
# Run one recipe group on a disposable Git snapshot of exactly what is checked:
#   commit-fast|commit-check  the current index (honors GIT_INDEX_FILE)
#   push-check TREE           an outgoing tree
# Never touches the primary index, working files or untracked work.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
format=$(git rev-parse --show-object-format)
root=$tmp/tree
mkdir "$root"
case "${1-}" in
  commit-fast | commit-check)
    git ls-files --stage -z >"$tmp/expected"
    git checkout-index --all --ignore-skip-worktree-bits --prefix="$root/"
    ;;
  push-check) git archive "$2" | tar -xf - -C "$root" ;;
  *)
    echo "usage: check-tree.sh commit-fast|commit-check|push-check TREE" >&2
    exit 2
    ;;
esac
mapfile -t vars < <(git rev-parse --local-env-vars)
unset "${vars[@]}"
cd "$root"
git init -q --object-format="$format"
git add -f -A -- .
if [[ $1 == push-check ]]; then
  actual=$(git write-tree)
  if [[ $actual != "$2" ]]; then
    echo "check-tree: snapshot tree $actual differs from $2" >&2
    exit 1
  fi
else
  git ls-files --stage -z >"$tmp/observed"
  cmp "$tmp/expected" "$tmp/observed"
fi
nix develop --no-update-lock-file --command just "$1" </dev/null
