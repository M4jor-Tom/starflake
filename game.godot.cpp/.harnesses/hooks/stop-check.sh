#!/usr/bin/env bash
# End-of-turn hook: runs `just lint` once per state of the working tree. Exit 2
# hands the failure back to the agent.
[ "$(jq -r '.stop_hook_active // false' 2>/dev/null)" = true ] && exit 0
cd "$(dirname "$(realpath "$0")")/../.." || exit 0
# Prose cannot break the check: a turn that changed only Markdown is let through.
git status --porcelain -- . 2>/dev/null | grep -qvE '\.md"?$' || exit 0
stamp="$(git rev-parse --git-dir)/bootstrap-stop-check"
state=$({
  git diff HEAD -- .
  git ls-files --others --exclude-standard -z -- . | xargs -0r git hash-object --
} | git hash-object --stdin)
[ "$state" != "$(cat "$stamp" 2>/dev/null)" ] || exit 0
echo "$state" >"$stamp"
# The flake at the repository root provides the game shell, in it or not.
log=$(nix develop --no-update-lock-file "$(git rev-parse --show-toplevel)#game" \
  --command just lint 2>&1 </dev/null) && exit 0
printf '%s\n' "just lint failed:" "$log" | tail -n 50 >&2
exit 2
