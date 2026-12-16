# Starflake

Play on x86-64 or ARM64 Linux with Nix flakes enabled:

```sh
nix run github:M4jor-Tom/starflake
```

One checkout contains the [domain model and starting galaxy](ontology/),
[gameplay specification](design.game/) and [Godot C# game](game.godot.cs/).
Clone normally. No submodules or sibling repositories are required.

## Develop

From the repository root:

```sh
nix develop             # All tools; also enables the pre-push hook
just generate           # Update the ontology graph, C#, JSON and scenarios
just check-generated    # Compare game inputs without rewriting them
just build              # Regenerate, then build the Linux release
just test               # Full gate, including ontology graph freshness
```

For a smaller shell, use `nix develop .#ontology`, `.#design` or `.#game`.
The component READMEs describe their local commands. The root shell also
provides `gen-csharp` for experimenting with a schema in a fresh directory.

Edit the authored inputs, not the copies in the game. Regeneration reads
local files, including uncommitted changes. Review and commit the outputs
with their sources. Stage new files before building: Nix ignores untracked
files in a Git checkout.

## Release and checks

`nix build` and `nix run` use only the game sources and assets selected by
[`package.nix`](game.godot.cs/package.nix). They never regenerate anything.
If you edit a schema without regenerating, they still use the old game files.

`nix flake check` independently checks generation, runtime dependencies and
the packaged game boot on the native architecture. `just release` also
checks the build dependencies for both Linux architectures. `just test`
runs these gates, project lint, model validation, gameplay tests and exports.
CI and the pre-push hook invoke `nix develop --no-update-lock-file -c just test`.
CI also runs the ontology Python matrix and graphical Linux package tests.

## Report a problem

[Report problems and ideas](https://github.com/M4jor-Tom/starflake/issues/new/choose)
for any component in this repository. `just labels` publishes definitions
from `labels.yaml` to this tracker only.

New reports start with `triage` and `intaken`. Once scope is agreed, replace
`triage` with one or more of `ontology`, `design.game` and `game.godot.cs`.
`bug` describes the kind of report, not its scope or progress.

Use exactly one progression label: `intaken` → `refined` → `built` →
`reviewed` → `approved` → `done`. Advance only when all scoped work meets that
stage. If a human decision blocks progress, replace the stage with
`needing human` and comment with the question and the stage to return to.
