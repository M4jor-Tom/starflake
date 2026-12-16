# Starflake for Godot

Open-world 3D space explorer (Godot 4.7, C#), played solo. Each star system
holds asteroid fields and raider ships; breaking them up is the only source of
the fuel that each jump to a neighbouring system burns.

## Play

```sh
nix run github:M4jor-Tom/starflake
```

The Linux release runs on x86-64 and ARM64. No checkout, Godot editor or
system .NET installation is needed. The launcher provides a Mesa fallback
on desktops without a system GL driver path. Controls are in `spec/controls.json`
and on the HUD.

## Develop

From the workspace root:

```sh
nix develop .#game
cd game.godot.cs
just generate         # Refresh the game from both local source directories
just build            # Compile the current game and tests with locked restore
godot-mono --path .   # Play; add -e for the editor
just test             # Freshness, analyzers, scenarios, source and export boot
tools/negative-controls.sh
```

Use the [root commands](../README.md) to update the ontology graph, run the
whole suite or build the Nix package. The toolchain pins Godot .NET 4.7.2,
its matching Linux export template, SDK 10.0.403 and runtime 10.0.14.
Both projects target `net10.0`. See `.editorconfig` for the enforced method,
file length and cognitive complexity limits (80, 1000 and 15).

`just package` exports and boots in a temporary directory with an empty
environment and private home. Keep the executable, external PCK and
`data_Starflake_linuxbsd_<arch>/` together. Both boot checks exercise
physical Escape and quit through the menu.

## Sources and generated files

- [Ontology](../ontology/): `tools/sync-ontology.sh` regenerates
  `Domain/Generated/` and validates and copies the starting galaxy to
  `content/Generated/core.json`. Edit `../ontology/data/core.json` instead.
  The domain uses `--nominal-types`: construct IDs and quantities at input
  boundaries, keep them typed in the model, and read `.Value` for maths or
  formatting. References remain objects; `IdValue` exposes the underlying
  string when working through `NamedThing` or `SpaceEntity`.
- [Design](../design.game/): `tools/sync-design.sh` regenerates
  `Design/Generated/`, `spec/*.json` and `Tests/Features/` from the local
  schemas, typed gameplay specification and scenarios.
- Handwritten code lives in `Domain/Bindings/`, `Design/` outside `Generated/`,
  `Sim/` (engine-independent), `Game/` (Godot) and `Tests/` outside `Features/`.
  `SpecLiteralsTests` checks display strings and matching numeric tokens in
  handwritten code, including conditional branches, except scenery, 0 and 1.
  It does not evaluate expressions.

Run either sync script with `--check` to compare without publishing changes.
Keep both `Generated/.gdignore` files: Godot ignores these directories but
MSBuild still compiles the classes. Commit updated outputs and the corresponding
handwritten changes together. To try an unpublished generator outside CI:

```sh
UV_NO_CACHE=1 LINKML_CSHARP_SOURCE=../../linkml-csharp tools/sync-design.sh
```

## Updating dependencies

The root `flake.lock` pins `nixpkgs` and `linkml-csharp`. Use the default
workspace shell for dependency reviews. For intentional NuGet changes, edit
the package references, then run here:

```sh
dotnet restore Tests --force-evaluate -p:RestoreLockedMode=false
dotnet restore Starflake.csproj --force-evaluate \
  -p:Configuration=ExportRelease -p:RestoreLockedMode=false
```

Review `packages.lock.json`, `Tests/packages.lock.json` and
`packages.export.lock.json` (the export omits the editor assembly).
Update the raw archive hashes in `package.nix`, not the NuGet content hashes.
From the repository root run `just release`. Review changed build inputs
before updating the matching fingerprints in `tools/check-dependencies.sh`.
Test the launcher from outside the checkout with:

```sh
game.godot.cs/tools/boot-check.sh -- nix run "$PWD" -- --headless
```

[Report a problem or idea](https://github.com/M4jor-Tom/starflake/issues/new/choose).
