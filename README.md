# Starflake

A solo space game for Windows x64 and Linux x86-64 or ARM64.

**Windows:** Download `Starflake-Windows-x64` from the artifacts of a
[successful Test run on master](https://github.com/M4jor-Tom/starflake/actions/workflows/test.yaml?query=branch%3Amaster+event%3Apush+is%3Asuccess).
Extract the whole ZIP and run `Starflake.exe` alongside its `.pck` and DLLs.

**Linux:** Launch with Nix flakes:

```sh
nix run .
```

You start in Sol with a repaired scout and an empty tank. Shoot asteroids and
raiders for fuel, then jump between star systems. `ontology/` and
`design.game/` remain authoritative; the game reads them through the generated
C++ model and the files in `game.godot.cpp/spec/`.

## Play

[How to play and default controls](game.godot.cpp/README.md#play)

## Develop

Hooks live in `.githooks/`. The root `nix develop` shell sets them; outside it:

```sh
git config core.hooksPath .githooks
```

From the repository root:

```sh
nix develop --command just test  # Every test group, every file
```

`just test` runs three disjoint groups; each check belongs to exactly one:

- **Commit, `commit-fast`:** vocabulary; formatting, Nix, shell, YAML,
  workflow, schema, label and Markdown lint; C++ format, size, complexity and
  clang-tidy; the game library compiled with warnings as errors; Python lint;
  hook selection fixtures; C++ unit tests.
- **Commit, `commit-data`:** read-only generated freshness; ontology and design
  schema, data and scenario tests.
- **Push, `push-check`:** generator contract probes for both roots; loader.
- **CI, `ci-check`:** edge cases and all scenarios under ASan and UBSan;
  source boot and failure controls; runtime closure; packaged headless boot.
  These need cold native and Nix builds, too slow for a hook, so only CI runs
  them.

`just commit-check` runs both commit recipes. The pre-commit hook runs it on
the staged snapshot when authored data, managed outputs, tooling, lockfiles or
gates change, and `commit-fast` otherwise. The pre-push hook runs `push-check`
once per distinct outgoing tree. Both check a disposable copy, never the
checkout. For component work, enter the game shell once from the root, then
run its commands in the component directory:

```sh
nix develop .#game
cd game.godot.cpp
just build
just test
```

From the root shell, the generation and package commands are:

```sh
just generate               # Update ontology graph and C++ model snapshots
just check-generated        # Read-only freshness check
just build                  # Regenerate, then build the package
just release                # Fingerprints and native package checks
```

Open the project in Godot with `godot --path game.godot.cpp`. The generator is
pinned to the reviewed LinkML fork commit
`c00465f85eda4baf117e60fe02e5cc9ade1f057d`, which contains PR #4404's typed C++
generator change; the later `1284785` change was tests-only. Generation uses
`--id-references --nominal-types`. Validation of authored inputs, read-only
snapshot freshness, and generated C++ compilation are separate checks. Stage
new game files before building: Nix reads tracked files only.

## Evidence

The scenarios and edge cases, including a trip from Sol with no fuel that
earns fuel, jumps and returns, run against the real C++ rules without Godot.
Native Godot evidence is the startup check: it checks mouse steering, aim and
capture, tests bound inputs and pause menu transitions, and requires the
`Starflake input`, `Starflake menu` and `Starflake ready` markers in order.
Only the developer build and `.#game-test` include these playthroughs.
The default package excludes the runner and both input scripts. CI checks the
production extension for test code and launches it for ten frames, headless
and under Xvfb. Failure controls reject bad specs and a missing library.

## Package checks

`nix build` and `nix run` package checked-in sources and assets; they do not
regenerate. `nix flake check --no-update-lock-file` checks generated-file
freshness, the production runtime closure and both packages headlessly.
`just release` runs the closure and package checks. The local graphical
equivalent of CI is:

```sh
id=$(jq -er .starting_system game.godot.cpp/spec/session.json)
xvfb=$(nix build --no-link --print-out-paths --inputs-from . nixpkgs#xvfb-run)
boot() {
  bash game.godot.cpp/tools/boot-check.sh "$1" -- "$xvfb/bin/xvfb-run" -a \
    nix run --no-update-lock-file "$2" -- --display-driver x11 --audio-driver Dummy
}
boot --production "$PWD"
boot "$id" "$PWD#game-test"
```

CI runs `just test` on x86-64 and, on native x86-64 and ARM64 runners, the
full flake check, a package build and that graphical check. The Windows x64
job builds the C++ extension, exports with Godot and runs the production
smoke test headlessly before uploading the game. Every job is mandatory.

## Report a problem

[Report problems and ideas](https://github.com/M4jor-Tom/starflake/issues/new/choose).
`just labels` publishes definitions from `labels.yaml` to this tracker only.
Reports start with `triage` and `intaken`; replace `triage` with one or more of
`ontology`, `design.game` and `game.godot.cpp` once scope is agreed. Use exactly
one progression label: `intaken` → `refined` → `built` → `reviewed` →
`approved` → `done`. The remote default branch is not changed by this local
workspace cutover.
