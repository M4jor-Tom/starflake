# Native Godot C++ game

This is the only supported game workspace. Normal launch reads the real galaxy
and six design documents through Godot file access, validates them, and starts
the solo game in the configured starting system. `Sim/` holds the rules as
plain C++ values; `Game/` adapts them to Godot input, the 3D scene and the HUD.

## Play

From the repository root, `nix run .`. In this directory inside the game shell,
`just build` then `godot --path .`.

Mouse: steer and request aim with the `+`. The camera leads the ship, which
turns proportionally faster beyond a small neutral zone, up to its turn limit
at 2/9 of the viewport height. Motion retains the same aim across resolutions;
stopping the mouse holds the sight. Centre the `+` to stop the ship turning
while the view settles back to the nose. Shots still travel along the nose until
[weapon aiming (#10)](https://github.com/M4jor-Tom/starflake/issues/10).

Controls come from `spec/controls.json`: W/S thrust and reverse, A/D strafe
left/right, Space/Ctrl strafe up/down, Q/E roll, left click to fire, Tab for
the next jump target, J to jump and Escape to pause. The HUD shows hints for
the last deliberately used device.

On an Xbox controller, the right stick steers and aims. Releasing it centres
the sight and stops turning, not velocity. Its radial dead zone is 15%; 75%
travel reaches full steering and the outer quarter progressively extends aim to
the visible edge. RT accelerates and LT brakes through zero into reverse.
Both respond proportionally above 5% travel; equal trigger pressure cancels.
LB/RB roll left/right. Press and hold either stick (LS or RS) to fire.
Move the left stick to strafe. Thrust increases proportionally from the 15%
radial dead zone to full travel. D-pad right selects a target, D-pad up jumps
and Menu pauses.

Strafing moves the ship relative to its own sides and top without changing
where you aim. Opposite inputs cancel. All directions share the same acceleration
and speed limits, so combining thrust and strafe gives no diagonal speed boost.
Drag slows you down when you stop thrusting on all axes.

- **Earning fuel:** destroyed asteroids and raiders leave fuel pods; the
  tractor pulls pods in range and the scoop collects them up to the tank's
  capacity. A full tank ignores pods.
- **Costs and selection:** Tab cycles and wraps the jump targets. A jump costs
  the fuel of the system left; exactly that much is enough, less keeps you
  there. The HUD shows READY or the fuel missing. Arrival resets the selection
  and revisited systems keep their state.
- **Defeat:** raiders close in and fire in their aim cone. At zero structure
  HP the ship returns repaired at the arrival point with its fuel and
  selection; the system is unchanged.
- **Pause:** Escape freezes the game, releases the mouse and opens Resume
  and Quit. Resume or Escape recaptures the mouse with the sight centred.
  Menu input doesn't steer or fire; release and press fire again if it was
  held on resume. On the pad, Resume is focused first; D-pad up/down moves
  focus, A confirms on release and Menu also resumes. Release held strafe keys
  and centre each held stick before using it again. Disconnecting clears that
  pad's held controls and aim, without erasing a subsequent mouse sight.

## Use the shared root workspace

From the repository root:

```sh
git config core.hooksPath .githooks  # Also set by the root nix develop shell
nix run .
nix develop .#game
```

From this directory inside the game shell:

```sh
cd game.godot.cpp
just build
godot --path .
just generate
just check-generated
just test
```

`just test` validates authored inputs, checks freshness and runs `verify`,
which is `lint`, `unit`, `integration` and `mutate`. The root assigns these to
its groups:

- **Commit:** `lint` (clang-format, file and function size, complexity,
  clang-tidy over the check compile database once per source plus the probes
  outside it, the game library compiled with warnings as errors, ruff) and
  `unit`. `lint` configures the check build and generates Godot bindings only;
  it does not build the extension, import the project or run tests.
- **Push:** `contract` and `load`, the part of `integration` short enough for
  a hook.
- **CI:** the rest of `integration`, which is `acceptance` (edges and every
  authored scenario under ASan and UBSan; Gherkin compiled with the locked
  design environment, no pytest), and `boot` and `controls` sharing one
  `prepare`, then `mutate`. `controls` ends with a deliberate missing-library
  probe, so a trailing "Can't open dynamic library" line is expected.
  `mutate` builds the rules and their tests again in `.build/mutation`, with
  Clang and Mull's plugin, then runs the tests once per mutant.

`just generate` refreshes the combined C++ snapshot from the ontology and design
schemas. It also compiles `design.game/spec/control_labels.yaml` into
`Generated/control_labels.hpp`. Captions follow physical controls when rebound;
Godot supplies letter keys from the active keyboard layout when available.
`just check-generated` is read-only. Contract tests compile each root
independently; only the combined generated model enters the app. Validation
checks authored inputs, freshness checks compare generated outputs, and C++
compilation checks the generated interface. The generator is pinned to reviewed
LinkML fork commit
`c00465f85eda4baf117e60fe02e5cc9ade1f057d` (PR #4404); follow-up `1284785`
changed tests only. It invokes `--id-references --nominal-types`.

## Evidence

Scenarios, edge cases and the earned Sol round trip exercise `Sim/` directly,
without Godot. The Godot evidence is `tools/boot-check.sh`: real input events,
sight placement, aim projection, capture and pause menu transitions, then the
ready marker. `just boot` runs both playthroughs in the debug build. The
separate `.#game-test` package runs them headlessly in `nix flake check` and
under Xvfb in CI. `just native release` and the default Nix package exclude
`Tests/boot*.cpp` and their command-line hooks. The production smoke test
uses Godot's `--quit-after 10` instead.

Package verification from the root:

```sh
nix flake check --no-update-lock-file
nix build --no-link
just release
```

Nix package builds use checked-in snapshots and do not run the generator. Stage
new files before building because Nix evaluates tracked source. The root
`nix develop` and `nix develop .#game` use the same generator and native
Godot/C++ toolchain. Native ARM64 builds and launches run only on the CI
ARM64 runner.
