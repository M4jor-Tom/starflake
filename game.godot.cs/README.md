# Starflake

Open-world 3D space explorer (Godot 4.7, C#), played solo. Each star system
holds asteroid fields and raider ships; breaking them up is the only source of
the fuel that each jump on to a neighbouring system burns.

## Play

On x86-64 or ARM64 Linux with Nix flakes enabled, run from any directory:

```shell
nix run github:M4jor-Tom/starflake.game.godot.cs
```

The first run builds the Linux release. No checkout, Godot editor, or system .NET install is needed.
On non-NixOS desktops, the launcher supplies Mesa for OpenGL.

## Develop

```shell
nix develop                      # Godot .NET, .NET 10 SDK, uv, just
just build                       # locked restore and analyzer builds
godot-mono --path .              # play; or `godot-mono -e --path .` for the editor (F5 runs)
just test                        # build, scenarios, source and packaged boots, content, design
```

`nix develop` enables the pre-push hook in `.githooks/`. The hook and CI both
run `nix develop --command just test` regardless of ambient tools. The build fails on a method
over 80 lines, a file over 1000 lines or a cognitive complexity over 15
(SonarAnalyzer's defaults, see `.editorconfig`).

Controls: see `spec/controls.json` (the HUD also lists them while you play).

## Reproducing the gate

The flake supplies Godot .NET 4.7.2 (including its matching native Linux release
template), SDK 10.0.403 and runtime 10.0.14. Both projects target `net10.0`.
`just package` exports the native `Linux x86_64` or `Linux arm64` preset to a temporary directory,
then launches the executable there with an empty environment and a private home.
It needs the Nix native libraries, not an installed .NET runtime or checkout.
Keep the executable, external PCK and `data_Starflake_linuxbsd_<arch>/` together.
Both boot checks press and release physical Escape and quit through the menu.
`nix develop -c tools/negative-controls.sh` exercises failure paths in a disposable copy.

For an intentional NuGet update, edit the package references and run in the shell:

```shell
dotnet restore Tests --force-evaluate -p:RestoreLockedMode=false
dotnet restore Starflake.csproj -p:Configuration=ExportRelease --force-evaluate -p:RestoreLockedMode=false
```

Review `packages.lock.json`, `Tests/packages.lock.json` and `packages.export.lock.json`
(the export omits the editor assembly). Update the raw `.nupkg` hashes in `flake.nix`
for packages used by the Nix export, then run `nix build --no-link` and
`tools/boot-check.sh -- nix run "$PWD" --` (add `--headless` after the final `--` if needed).
For the Python snapshot tools, update
`tools/pyproject.toml` and run `uv lock --project tools --upgrade`. Review the
resolved versions, hashes and generator commit in `tools/uv.lock`, then run `just test`.

## Layout

| Path | What | Edited by |
|---|---|---|
| `Domain/Generated/` | Domain classes generated from the ontology | `tools/sync-ontology.sh` only |
| `Domain/Bindings/` | Partial-class extensions and the galaxy loader | hand |
| `Design/Generated/` | Spec classes generated from the design schema | `tools/sync-design.sh` only |
| `Design/` (rest) | The spec and its loader | hand |
| `spec/*.json` | Gameplay specification: tuning, HUD, menus, controls, camera, session | `tools/sync-design.sh` only |
| `Sim/` | The simulation (engine-free): flight, combat, raiders, fuel, HUD, camera, menus | hand |
| `Game/` | Godot nodes that feed input to the simulation and draw it | hand |
| `Tests/Features/` | Acceptance scenarios of the design release | `tools/sync-design.sh` only |
| `Tests/` (rest) | Step bindings, loader and edge tests, the spec-literal scan | hand |
| `content/Generated/core.json` | Predefined galaxy, copied from the ontology's `data/core.json` | `tools/sync-ontology.sh` only |
| `ontology.lock` | Pinned ontology release | bump to upgrade |
| `design.lock` | Pinned design release | bump to upgrade |

## Ontology

The domain model lives in the separate
[starflake.ontology.linkml](https://github.com/M4jor-Tom/starflake.ontology.linkml) repository.
`ontology.lock` pins the same revision for the model and the predefined galaxy. Edit
`data/core.json` in the ontology repository, not the generated copy here. To upgrade:

1. bump `ONTOLOGY_REF` in `ontology.lock`;
2. run `tools/sync-ontology.sh` (inside `nix develop`): it regenerates
   `Domain/Generated/` and copies the schema-validated galaxy to `content/Generated/core.json`;
3. `git status Domain/Generated content/Generated` shows the changes; fix `Domain/Bindings/` and
   `Design/`, `Sim/` and `Game/` until `just test` passes, then commit everything together.

`just content` (part of `just test`) runs `tools/sync-ontology.sh --check`: it
fails if the generated classes or galaxy are missing or differ from the pin, without
changing the working tree. To sync an unpublished commit from `game.godot.cs/`,
run `STARFLAKE_ONTOLOGY_REPO="file://$PWD/../ontology" tools/sync-ontology.sh`.
Both `Domain/Generated/.gdignore` and `Design/Generated/.gdignore` are required
consumer-owned markers: Godot ignores the classes but MSBuild still compiles them.
Sync accepts only no arguments (stage then replace) or `--check` (compare only).

## Design

The gameplay specification (tuning, HUD texts, menus, controls, camera, session)
and its acceptance scenarios live in
[starflake.design.game](https://github.com/M4jor-Tom/starflake.design.game).
`design.lock` pins a release commit. Read display text and numbers from `spec/*.json`.
`SpecLiteralsTests` checks display fragments and uses the SDK's C# parser to flag
matching numeric tokens across conditional branches in handwritten game code
(except scenery and 0, 1, 2).
It does not evaluate expressions. To upgrade:

1. bump `DESIGN_REF` in `design.lock`;
2. run `tools/sync-design.sh` (inside `nix develop`): it rewrites `spec/*.json`
   and `Tests/Features/`, and regenerates `Design/Generated/`;
3. `git status spec Tests/Features Design/Generated` shows the drift; fix
   `Design/`, `Sim/`, `Game/` and the step bindings in `Tests/Steps/` until
   `just test` passes, then commit everything together.

`just design` (part of `just test`) runs `tools/sync-design.sh --check`: it
fails when `spec/`, `Tests/Features/` or `Design/Generated/` differ from the
pinned release, without rewriting snapshots.

## Local generator checkout

`tools/pyproject.toml` pins the commit of
[linkml-csharp](https://github.com/M4jor-Tom/linkml-csharp) that generates both
`Generated/` directories. To try an unreleased generator, point both sync
scripts at a local checkout outside CI. `UV_NO_CACHE=1` makes `uvx` build it afresh instead
of serving a stale cached build:

```shell
UV_NO_CACHE=1 LINKML_CSHARP_SOURCE=../../linkml-csharp tools/sync-ontology.sh
UV_NO_CACHE=1 LINKML_CSHARP_SOURCE=../../linkml-csharp tools/sync-design.sh
```

## Reporting a problem

Report problems and ideas for any part of Starflake in one place:
<https://github.com/M4jor-Tom/starflake/issues/new/choose>.
