# Starflake

A solo space game for x86-64 or ARM64 Linux with Nix flakes. Launch it:

```sh
nix run .
```

You start in Sol with a repaired scout and an empty tank. Shoot asteroids and
raiders for fuel, then jump between star systems. `ontology/` and
`design.game/` remain authoritative; the game reads them through the generated
C++ model and the files in `game.godot.cpp/spec/`.

## Play

| Key | Action |
| --- | --- |
| W / S | Thrust / reverse |
| Mouse | Steer and request aim; centre to stop turning |
| Q / E | Roll left / right |
| Space or left mouse button | Fire (hold) |
| Tab | Next jump target |
| J | Jump |
| Escape | Pause |

The HUD shows the system, structure HP, fuel, the selected jump route, the
counts of asteroids, raiders and fuel pods, and control hints. The `+` shows
where you're requesting aim. The camera turns ahead of the ship, which turns
at its own rate. Centre the `+` to stop the ship turning while the view settles
back to the nose. Shots still travel along the nose until
[weapon aiming (#10)](https://github.com/M4jor-Tom/starflake/issues/10).

- **Earning fuel.** A destroyed asteroid or raider leaves a fuel pod. Pods
  within tractor range drift toward you and are collected inside the scoop
  radius. Fuel over the tank's capacity is lost; a full tank ignores pods.
- **Costs and selection.** Tab cycles the jump targets and wraps. A jump costs
  the fuel of the system you leave; holding exactly that is enough. The HUD
  says READY or how much fuel is missing; short of fuel, you stay. Arrival
  resets the selection. Revisited systems keep their state.
- **Defeat.** Raiders close in and fire inside their aim cone. At zero
  structure HP the ship is destroyed and comes back repaired at the arrival
  point, keeping its fuel and selection. The system is unchanged.
- **Pause.** Escape freezes the system, releases the mouse and opens the
  pause menu. Resume (or Escape again) recaptures the mouse with the sight
  centred. Menu input doesn't steer or fire; release and press fire again if
  it was held on resume. Quit closes the game.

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
It runs from source, packaged and headless, and under Xvfb with the X11 driver.
Failure controls reject bad specs and a missing library.

## Package checks

`nix build` and `nix run` package checked-in sources and assets; they do not
regenerate. `nix flake check --no-update-lock-file` checks generated-file
freshness, the runtime closure and a packaged headless boot. `just release`
checks both platform build-input graphs and builds only the runtime closure and
packaged boot checks. The local graphical equivalent of CI is:

```sh
id=$(jq -er .starting_system game.godot.cpp/spec/session.json)
xvfb=$(nix build --no-link --print-out-paths --inputs-from . nixpkgs#xvfb-run)
bash game.godot.cpp/tools/boot-check.sh "$id" -- "$xvfb/bin/xvfb-run" -a \
  nix run --no-update-lock-file . -- --display-driver x11 --audio-driver Dummy
```

CI runs `just test` on x86-64 and, on native x86-64 and ARM64 runners, the
full flake check, a package build and that graphical check. Every job is
mandatory. An x86-64 host does not check ARM64: its native build and launch
are CI results, not local ones.

## Report a problem

[Report problems and ideas](https://github.com/M4jor-Tom/starflake/issues/new/choose).
`just labels` publishes definitions from `labels.yaml` to this tracker only.
Reports start with `triage` and `intaken`; replace `triage` with one or more of
`ontology`, `design.game` and `game.godot.cpp` once scope is agreed. Use exactly
one progression label: `intaken` → `refined` → `built` → `reviewed` →
`approved` → `done`. The remote default branch is not changed by this local
workspace cutover.
