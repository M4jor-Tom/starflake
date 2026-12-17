# C++ model consumer

Development-only consumer of [LinkML PR #4404](https://github.com/linkml/linkml/pull/4404).
Run `nix-shell --run 'just test'` from this directory. No local LinkML checkout
or archive is required.

## Source pin

- LinkML commit: `c00465f85eda4baf117e60fe02e5cc9ade1f057d`.
- Unpacked NAR: `sha256-HBKVulAm8sYVpN/gIlC01iL0poHBznqvXDs5i6y4VBc=`.

`shell.nix` fetches the commit from [M4jor-Tom/linkml](https://github.com/M4jor-Tom/linkml)
using `linkml-pin.json`, not a moving branch or PR ref. To test a local archive
of the same source, use `nix-shell --argstr candidate /absolute/path/to/linkml.tar.gz`.
Both sources must match the pinned unpacked hash.

## Shell and contract test

From this directory, run `nix-shell` without Python/uv environment overrides.

The shell uses the parent `flake.lock` Nixpkgs revision, its default C++ compiler,
and the candidate workspace's `uv.lock`. `gen-cpp-header` on PATH runs upstream
via `uv run --locked --isolated --no-editable --no-dev`; it does not use a sibling
checkout or ambient generator. Initial dependency installation may need network
access. The caller's directory stays unchanged so schema imports resolve.

Inside that shell:

```bash
set -eu
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
roots=(../ontology/src/starflake_ontology.yaml)
roots+=(../design.game/schema/starflake_design.yaml)
for root in "${roots[@]}"; do
  gen-cpp-header --namespace model --id-references --nominal-types \
    "$root" > "$out/model.hpp"
  args=()
  if [[ $root == *starflake_design.yaml ]]; then args=(-DCOMBINED); fi
  c++ -std=c++17 -pedantic-errors -fsyntax-only -I"$out" \
    "${args[@]}" Tests/model_contract.cpp
  printf '%s: generation=0 compile=0\n' "$root"
done
nixfmt --check shell.nix
```

The roots compile separately. Only the combined design header may enter future
game builds. The assertions cover typed foreign IDs, embedded objects, domain
scalars, double precision, and rejected cross-kind ID/quantity assignment.

## Reviewing or refreshing the pin

A different candidate needs explicit review first. Set `expected` below to its
reviewed full SHA, never merely accept whatever happens to be HEAD. For the
current candidate, run from this directory:

```bash
set -eu
export LINKML=/home/theta/repos/linkml
expected=c00465f85eda4baf117e60fe02e5cc9ade1f057d
base=02f9fe9d84f7c1cc3337c48829288b01c8c2c1b8
test -z "$(git -C "$LINKML" status --porcelain)"
rev=$(git -C "$LINKML" rev-parse HEAD)
test "$rev" = "$expected"
test "$rev" != "$base"
git -C "$LINKML" merge-base --is-ancestor "$base" "$rev"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
archive=/home/theta/.cache/starflake/linkml-$rev.tar.gz
git -C "$LINKML" archive --format=tar.gz --prefix=linkml/ \
  -o "$work/expected.tar.gz" "$rev"
mkdir -p "$(dirname "$archive")"
if test -e "$archive"; then
  cmp "$work/expected.tar.gz" "$archive"
else
  (set -o noclobber; cat "$work/expected.tar.gz" > "$archive")
fi
test "$(gzip -dc "$archive" | git get-tar-commit-id)" = "$rev"
tar -xzf "$archive" -C "$work"
hash=$(nix hash path "$work/linkml")
printf 'Candidate: %s\nArchive: %s\nNAR: %s\n' "$rev" "$archive" "$hash"
# Compare SHA and hash with the reviewed handoff before updating the pin.
jq -n --arg rev "$rev" --arg hash "$hash" '{rev:$rev,hash:$hash}' > linkml-pin.json
```

Preserve the development archive outside both repositories. Review the pin diff,
update this provenance, regenerate any downstream outputs, and repeat all
contract/freshness checks. Never change the upstream lock or replace the
candidate with PyPI LinkML to bypass an installation failure.

### Fixed-output rejection check

From this directory, outside the shell, use a disposable component copy:

```bash
set -eu
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
cp ../flake.lock "$scratch/flake.lock"
cp -r . "$scratch/game.godot.cpp"
jq '.hash = "sha256-AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA="' \
  linkml-pin.json > "$scratch/game.godot.cpp/linkml-pin.json"
if (cd "$scratch/game.godot.cpp" && nix-shell \
  --run 'gen-cpp-header --help') > "$scratch/failure.log" 2>&1; then
  echo 'ERROR: incorrect hash accepted' >&2
  exit 1
fi
grep 'NAR hash mismatch' "$scratch/failure.log"
```

## Typed document loaders and local acceptance

`test: contract load` checks freshness without writes, real-generator schema
mutations, independent compilation of both roots, and the standalone C++ loader
checks. `just load` is the focused loader check. No Godot runtime is needed.

`load_galaxy(std::string_view)` in `Domain/catalog.hpp` owns the canonical
collections. `Design/spec.hpp` exposes `Documents = std::map<std::string,
std::string>` keyed by file stem and `load_spec(const Documents&, const Catalog&)`.
Pass raw JSON for `controls`, `tuning`, `camera`, `hud`, `menus`, and `session`;
the returned `Spec` bundles the six generated roots, not handwritten substitutes.
Starting IDs resolve against the catalog before use. File readers, including a
future Godot `res://` reader, sit outside these parsing interfaces.

`number(const Documents&, std::string_view)` reads a dotted numeric path from the
original JSON as a double. `flight.*` and `raider_ai.*` map to `tuning.json`;
other paths start with the document stem, for example `camera.offset.y`.
Missing/nonnumeric leaves fail with the requested path. Design validation names
the file and indexed slot, rejects unknown keys at every object level, duplicate
IDs within each collection and duplicate JSON keys, invalid device/key/button
combinations, required-list shape errors, unsafe integer conversions and missing
starting references. The tests exercise all seven required-list slots (including
`core.json`'s `star_systems`), both region counts and design integer boundaries.

### Next workstream: game parity, not another generator

The future Godot 4.7.2 game must use these exact bindings for simulation and
presentation. Map all 65 scenarios in the 12 authored feature files to executable
checks, including loader and simulation edge regressions. Use C# `Sim/` order and
real `Game/` input, HUD, camera, menu and rendering as the reference. Verify normal
flight, a fuel-funded jump and return, pause focus/resume/quit, rendered
comparisons reviewed in Playwright, and a clean packaged Linux boot outside the
checkout. Report x86-64 and ARM64 evidence separately. Compare matched workloads;
record generator maintenance independently of runtime performance. Generator
success is not game parity. No UI, simulation or game work is implemented here.
