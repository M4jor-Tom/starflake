#!/usr/bin/env bash
set -euo pipefail
id=${1:?expected starting ID or --production}; shift
test "${1:-}" = --; shift
(( $# > 0 ))
args=("$@")
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/work"; cd "$tmp/work"
export XDG_CONFIG_HOME="$tmp/config" XDG_DATA_HOME="$tmp/data"
export XDG_CACHE_HOME="$tmp/cache"
keep_home=false
for i in "${!args[@]}"; do
    if [[ ${args[i]} == nix && ${args[i+1]:-} == run ]]; then keep_home=true; break; fi
done
if [[ $keep_home == false ]]; then export HOME="$tmp/home"; fi
mkdir -p "$HOME" "$XDG_CONFIG_HOME" "$XDG_DATA_HOME" "$XDG_CACHE_HOME"
modes=(desktop pad)
if [[ $id == --production ]]; then modes=(production); fi
for mode in "${modes[@]}"; do
    case $mode in
        production) extra=(--verbose --quit-after 10) ;;
        desktop) extra=(-- --boot-check) ;;
        pad) extra=(-- --boot-check --boot-pad) ;;
    esac
    log="$tmp/log"
    status=0
    timeout 120 "$@" "${extra[@]}" 2>&1 | tee "$log" || status=$?
    if (( status != 0 )); then
        echo "boot check: command exited with $status" >&2
        exit "$status"
    fi
    if grep -Eq 'ERROR|SCRIPT ERROR|Failed to load' "$log"; then
        echo "boot check: command printed an error" >&2
        exit 1
    fi
    if [[ $mode == production ]]; then
        grep -Fq "Completed load for: 'res://Main.tscn'" "$log" || {
            echo 'boot check: production main scene did not load' >&2
            exit 1
        }
        continue
    fi
    # Exactly these markers, once each and in this order: no duplicate, reordered or other-ID success.
    expected=$(printf '%s\n' 'Starflake input: flight fire release' \
        'Starflake menu: focus freeze resume quit' "Starflake ready: $id")
    if [[ $(grep -aE '^Starflake (input|menu|ready):' "$log" || true) != "$expected" ]]; then
        echo "boot check: expected exactly, in order:" >&2
        echo "$expected" >&2
        exit 1
    fi
done
