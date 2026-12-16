#!/usr/bin/env bash
# Exercise the real gates on a disposable working copy, never the tracked snapshots.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd ..
git ls-files -z -- game.godot.cs ontology design.game | tar --null -T - -cf - | tar -xf - -C "$tmp"
cd "$tmp/game.godot.cs"

reject() {
  local diagnostic=$1
  shift
  if "$@" >"$tmp/log" 2>&1 || ! grep -Fq "$diagnostic" "$tmp/log"; then
    cat "$tmp/log" >&2
    echo "expected $* to fail with: $diagnostic" >&2
    exit 1
  fi
  echo "rejected: $diagnostic"
}

snapshots() {
  find Domain/Generated Design/Generated content/Generated Tests/Features spec -type f -print0 | sort -z | xargs -0 sha256sum
}

# Uncommitted edits must be visible to --check without publishing any files.
snapshots > "$tmp/before"
printf '\n' >> ../ontology/data/core.json
printf '\n' >> ../design.game/features/camera.feature
reject core.json just content
reject camera.feature just design
snapshots | diff -u "$tmp/before" -
just generate
cmp ../ontology/data/core.json content/Generated/core.json
cmp ../design.game/features/camera.feature Tests/Features/camera.feature
just check-generated

echo 'local edit' > Design/Generated/notes.txt
snapshots > "$tmp/before"
printf '#!/usr/bin/env bash\necho injected-generator-failure >&2\nexit 1\n' > "$tmp/uvx"
chmod +x "$tmp/uvx"
for script in tools/sync-{design,ontology}.sh; do
  reject 'usage:' "$script" --chek
  reject 'usage:' "$script" --check extra
  reject injected-generator-failure env -u CI PATH="$tmp:$PATH" LINKML_CSHARP_SOURCE=local "$script"
  snapshots | diff -u "$tmp/before" -
done
rm Design/Generated/notes.txt
for marker in Domain/Generated/.gdignore Design/Generated/.gdignore; do
  mv "$marker" "$tmp/marker"
  if [[ $marker == Domain/* ]]; then reject "$marker" just content; else reject "$marker" just design; fi
  mv "$tmp/marker" "$marker"
done

sed -i.bak 's/Include="xunit" Version="[^"]*"/Include="xunit" Version="2.8.0"/' Tests/Starflake.Tests.csproj
reject NU1004 just build
mv Tests/Starflake.Tests.csproj.bak Tests/Starflake.Tests.csproj
just build
snapshots > "$tmp/before"
timeout 180 godot-mono --headless --path . --import > "$tmp/import.log" 2>&1
if grep -E 'ERROR|Unhandled exception' "$tmp/import.log"; then exit 1; fi
snapshots | diff -u "$tmp/before" -
sed -i.bak 's/"Escape"/"Tab"/' spec/controls.json
reject 'boot check failed: Escape presses pause' tools/boot-check.sh
mv spec/controls.json.bak spec/controls.json
rm content/Generated/core.json
reject 'System.IO.IOException: res://content/Generated/core.json' tools/package-check.sh
