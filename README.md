# Starflake

Boot the Starflake starting system on x86-64 or ARM64 Linux with Nix flakes:

```sh
nix run .
```

This milestone is boot-only, not playable. It loads the authored galaxy and
starting design, then displays Starflake and the configured system name. All 65
scenarios in 12 feature files are retained but are not executed as gameplay
coverage. `ontology/` and `design.game/` remain authoritative.

## Develop

From the repository root:

```sh
nix develop --command just test  # Full project gate; shared tools and hook
```

For component work, enter the game shell once from the root, then run its
commands in the component directory:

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
just test                   # Full project gate
```

Open the project in Godot with `godot --path .`. The generator is pinned to the
reviewed LinkML fork commit `c00465f85eda4baf117e60fe02e5cc9ade1f057d`, which
contains PR #4404's typed C++ generator change; the later `1284785` change was
tests-only. Generation uses `--id-references --nominal-types`. Validation of
authored inputs, read-only snapshot freshness, and generated C++ compilation
are separate checks. Stage new game files before building: Nix reads tracked
files only.

## Package checks

`nix build` and `nix run` package checked-in sources and assets; they do not
regenerate. `nix flake check` checks generated-file freshness, the runtime
closure and a packaged headless boot. `just release` checks both platform
build-input graphs and the flake checks. The graphical CI job boots the app
under Xvfb. Neither boot check nor the 65 unimplemented scenarios claim
playability or gameplay coverage.

## Report a problem

[Report problems and ideas](https://github.com/M4jor-Tom/starflake/issues/new/choose).
`just labels` publishes definitions from `labels.yaml` to this tracker only.
Reports start with `triage` and `intaken`; replace `triage` with one or more of
`ontology`, `design.game` and `game.godot.cpp` once scope is agreed. Use exactly
one progression label: `intaken` → `refined` → `built` → `reviewed` →
`approved` → `done`. The remote default branch is not changed by this local
workspace cutover.
