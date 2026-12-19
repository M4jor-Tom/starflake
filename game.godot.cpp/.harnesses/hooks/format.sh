#!/usr/bin/env bash
# After-edit hook: formats the file named in the tool payload on stdin with
# tools/format.sh, the formatter every harness shares. Silent, never blocks,
# ignores unmanaged files.
f=$(jq -r '.tool_input.file_path // .tool_input.notebook_path // empty' 2>/dev/null)
[ -f "$f" ] || exit 0
"${CLAUDE_PROJECT_DIR:-.}/tools/format.sh" "$f" >/dev/null 2>&1
exit 0
