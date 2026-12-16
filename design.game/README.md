# starflake-design

Gameplay specification for Starflake: typed YAML in `spec/`, Gherkin in `features/`.

```shell
nix develop      # uv, Python, just
just test        # run lint, then validate spec/ and features/
just lint        # fetch the pin, check Python with Ruff, and lint schema/ with LinkML
just fetch       # only fetch the pinned ontology
```

`nix develop` enables the pre-push hook in `.githooks/`, which runs `just test`.
CI runs the same command on every pull request.

To upgrade the ontology, bump `ONTOLOGY_REF` in `design.lock` and run `just test`.

## Reporting a problem

Report problems and ideas for any part of Starflake in one place:
<https://github.com/M4jor-Tom/starflake/issues/new/choose>.
