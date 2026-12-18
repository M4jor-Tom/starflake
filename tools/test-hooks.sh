#!/usr/bin/env bash
# Hook selection on small Git fixtures. A test `nix` records each check's
# arguments, snapshot tree, probe file and directory; it never runs a check.
set -euo pipefail
src=$(cd "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
trap 'echo "hook-tests: failed at line $LINENO" >&2' ERR
work=$tmp/work
remote=$tmp/remote.git
export LOG=$tmp/calls GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
export PATH=$tmp/bin:$PATH
mkdir -p "$tmp/bin" "$work/.githooks" "$work/tools" "$work/ontology"
cat >"$tmp/bin/nix" <<'EOF'
#!/usr/bin/env bash
printf '%s\t%s\t%s\t%s\n' "$*" "$(git write-tree)" "$(<probe)" "$PWD" >>"$LOG"
[[ $(<probe) != bad ]]
EOF
chmod +x "$tmp/bin/nix"
cp "$src/.githooks/pre-commit" "$src/.githooks/pre-push" "$work/.githooks/"
cp "$src/tools/check-tree.sh" "$work/tools/"
cd "$work"
echo good >probe
echo a >ontology/a.yaml
echo b >ontology/b.yaml
git init -q -b main
git config user.name Fixture
git config user.email fixture@example.invalid
git config core.hooksPath .githooks
: >"$LOG"

fail() {
  echo "hook-tests: $*" >&2
  exit 1
}
refuse() { if "$@"; then fail "accepted: $*"; fi; }
tree() { git rev-parse "$1^{tree}"; }
check() { printf 'develop --no-update-lock-file --command just %s %s %s' "$@"; }
# Exactly these checks ran since the last call, in any order, each in a
# snapshot outside the checkout that is gone afterwards.
expect() {
  local args snapshot probe dir actual=()
  while IFS=$'\t' read -r args snapshot probe dir; do
    [[ $dir != "$work"* && ! -e $dir ]] || fail "check ran in $dir"
    actual+=("$args $snapshot $probe")
  done <"$LOG"
  : >"$LOG"
  diff <(printf '%s\n' "$@" | sort) <(printf '%s\n' "${actual[@]}" | sort) ||
    fail "unexpected checks"
}

# Pre-commit: an initial commit has no HEAD to compare against.
git add -A
git commit -qm initial
expect "$(check commit-check "$(tree HEAD)" good)"
echo fast >probe
git commit -qam fast
expect "$(check commit-fast "$(tree HEAD)" fast)"

# A staged defect is not masked by a good working copy, and nothing changes.
echo bad >probe
git add probe
echo good >probe
staged=$(git ls-files --stage -z | sha256sum)
refuse git commit -qm bad
cp .git/index "$tmp/index"
refuse .githooks/pre-commit
cmp .git/index "$tmp/index"
[[ $(git ls-files --stage -z | sha256sum) == "$staged" && $(<probe) == good ]] ||
  fail "a refused commit changed the index or working copy"
expect "$(check commit-fast "$(git write-tree)" bad)" \
  "$(check commit-fast "$(git write-tree)" bad)"
echo staged >probe
git add probe
echo bad >probe
git commit -qm staged
expect "$(check commit-fast "$(tree HEAD)" staged)"

# Git's temporary index for `git commit -- PATH` holds only HEAD and PATH.
echo changed >ontology/a.yaml
git add ontology/a.yaml
echo partial >probe
git commit -qm partial -- probe
expect "$(check commit-fast "$(tree HEAD)" partial)"
git commit -qm data
expect "$(check commit-check "$(tree HEAD)" partial)"
git rm -q ontology/b.yaml
git commit -qm remove
expect "$(check commit-check "$(tree HEAD)" partial)"
git mv ontology/a.yaml notes.yaml
git commit -qm rename
expect "$(check commit-check "$(tree HEAD)" partial)"
(
  export GIT_INDEX_FILE=$tmp/alternate
  git read-tree HEAD
  oid=$(echo alternate | git hash-object -w --stdin)
  git update-index --cacheinfo "100644,$oid,probe"
  git commit -qm alternate
)
expect "$(check commit-fast "$(tree HEAD)" alternate)"

# Pre-push: each distinct outgoing tree once, never the dirty checkout.
a=$(git rev-parse HEAD)
git tag -a v1 -m v1 "$a"
b=$(git commit-tree "$a^{tree}" -p "$a" -m same)
probe_commit() {
  local oid
  oid=$(echo "$1" | git hash-object -w --stdin)
  git commit-tree "$(printf '100644 blob %s\tprobe\n' "$oid" | git mktree)" \
    -p "$b" -m "$1"
}
c=$(probe_commit other)
d=$(probe_commit bad)
echo bad >probe
git init -q --bare "$remote"
git push -q "$remote" "$a:refs/heads/gone"
expect "$(check push-check "$(tree "$a")" alternate)"
git push -q "$remote" "$a:refs/heads/one" "$b:refs/heads/two" \
  "$c:refs/heads/three" refs/tags/v1 :refs/heads/gone
expect "$(check push-check "$(tree "$a")" alternate)" \
  "$(check push-check "$(tree "$c")" other)"
git push -q "$remote" :refs/heads/one
expect
refuse git push -q "$remote" "$d:refs/heads/two"
expect "$(check push-check "$(tree "$d")" bad)"
[[ $(git --git-dir="$remote" rev-parse refs/heads/two) == "$b" ]] ||
  fail "a refused push moved the remote"

# Malformed, unresolved or non-tree lines reject the push before any check.
zero=${a//?/0}
for line in "refs/heads/x zzz refs/heads/x $zero" \
  "refs/heads/x $a refs/heads/x 123" "refs/heads/x $a" \
  "refs/heads/x $a refs/heads/x $zero extra" \
  "refs/heads/x $(git rev-parse "$a:probe") refs/heads/x $zero" \
  "refs/heads/x ${a//?/1} refs/heads/x $zero"; do
  refuse .githooks/pre-push origin "$remote" \
    <<<"refs/heads/ok $a refs/heads/ok $zero"$'\n'"$line"
  expect
done
echo "hook-tests: passed"
