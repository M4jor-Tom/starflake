# game.godot.cpp

Guidance for any coding agent working in this directory. `CLAUDE.md` is a
symlink to this file; `README.md` covers play, packaging and the test groups.

## Architecture

- `Sim/` holds the rules as plain C++ values on godot-cpp's math types, never
  the engine: `sim::Session` steps flight, combat, raiders, the fuel scoop and
  the HUD state.
- `Domain/` parses the galaxy and `Design/` the six design documents into the
  generated `model::` types; `Game/main.cpp` reads them through Godot and
  `Game/` adapts a session to input, the 3D scene, the HUD and the pause menu.
- `Generated/`, `content/Generated/`, `spec/*.json` and
  `Tests/Features/*.feature` are snapshots `tools/sync.py` copies from the
  sibling `ontology/` and `design.game/`. Edit them there, then
  `just generate`; `just check-generated` fails on a hand edit.
- `Tests/features.py` runs the Gherkin through the build's `scenarios` program
  against an authored per-feature inventory: update it with the features.

## Shared mechanisms

- Harnesses start at the repository root. `.harnesses/` there holds the agent
  and hook definitions any of them can use; `.claude/` and `.pi/` wire those
  into Claude Code and pi.
- `../.harnesses/hooks/format.sh <file>` formats a source as `treefmt.toml`
  says, which is what `just lint` checks. Call it after an edit when your
  harness has no hook for that; `just fmt` formats them all.
- Before merging a change to `Sim/` or `Design/play.cpp`, follow the review in
  `../.harnesses/agents/sim-reviewer.md`.
- The root `.githooks` gate commits and pushes whatever the harness.

<!-- bootstrap:begin (managed block: rerun /bootstrap to update) -->
## Commands

Run them here inside the game shell (`nix develop .#game` from the root).

```bash
just test          # the gate: authored inputs, freshness, then verify
just verify        # lint, unit, integration, mutation
just lint          # format check, size, complexity, clang-tidy, ruff (fast)
just unit
just mutate        # mutation of the rules with Mull; fails under 80 %
just fmt
```

`just test` is the command the Definition of Done runs; CI runs the same
recipes through the root `just test`. `just mutate` prints each surviving
mutant as `file:line:column` with the change the tests missed.
<!-- bootstrap:end -->
