# Native Godot C++ startup

This is the only supported game workspace. It is a boot-only milestone, not
playable: normal launch reads the real galaxy and six design documents through
Godot file access, resolves the configured starting system through the typed
catalog, displays Starflake and that system's name, and remains open. The 65
scenarios in 12 feature files are preserved, not executed as gameplay coverage.

## Use the shared root workspace

From the repository root:

```sh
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
just verify
```

`just generate` refreshes the combined C++ snapshot from the ontology and design
schemas. `just check-generated` is read-only. Contract tests compile each root
independently; only the combined generated model enters the app. Validation
checks authored inputs, freshness checks compare generated outputs, and C++
compilation checks the generated interface. The generator is pinned to reviewed
LinkML fork commit
`c00465f85eda4baf117e60fe02e5cc9ade1f057d` (PR #4404); follow-up `1284785`
changed tests only. It invokes `--id-references --nominal-types`.

Package verification from the root:

```sh
nix flake check --no-update-lock-file
nix build --no-link
nix run . -- --headless -- --boot-check
```

Nix package builds use checked-in snapshots and do not run the generator. Stage
new files before building because Nix evaluates tracked source. The root
`nix develop` and `nix develop .#game` use the same generator and native
Godot/C++ toolchain. The root pre-push hook runs the full `just test` gate.
