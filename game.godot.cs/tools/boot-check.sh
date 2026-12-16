#!/usr/bin/env bash
# Boot the game headless with --boot-check: fail on a non-zero exit code, and also on any
# ERROR or unhandled-exception line Godot prints, since those do not change the exit code,
# on a missing success line, and on a hang (timeout).
#
#   tools/boot-check.sh [export-directory | -- command ...]
set -euo pipefail

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
if [[ ${1:-} == -- ]]; then
    shift
    mkdir "$tmp/work"
    cd "$tmp/work"
    export XDG_DATA_HOME="$tmp/data" XDG_CONFIG_HOME="$tmp/config" XDG_CACHE_HOME="$tmp/cache"
    game=("$@")
elif (( $# )); then
    cd "$1"
    game=(env -i HOME="$PWD/../home" ./Starflake --headless)
else
    cd "$(dirname "$0")/.."
    game=(godot-mono --headless --path .)
fi
log="$tmp/boot.log"

status=0
timeout 120 "${game[@]}" -- --boot-check 2>&1 | tee "$log" || status=$?
if [ "$status" -ne 0 ]; then
    echo "boot check: godot exited with $status" >&2
    exit 1
fi
if grep -Eq 'ERROR|Unhandled exception' "$log"; then
    echo "boot check: godot printed an error" >&2
    exit 1
fi
if ! grep -q 'boot check passed' "$log"; then
    echo "boot check: the check did not run to its end" >&2
    exit 1
fi
