# Starflake gameplay design

Edit typed YAML in `spec/`, LinkML in `schema/` and Gherkin in `features/`.
The schemas import the [workspace ontology](../ontology/src/) directly.

From the repository root:

```sh
nix develop .#design -c just -f design.game/justfile lint
nix develop .#design -c just -f design.game/justfile test
nix develop -c just generate
```

The first command checks formatting, Python and LinkML. The second also
validates the specification and scenarios. The third updates the game from
local inputs. Commit the generated changes with the design.

[Report a problem or idea](https://github.com/M4jor-Tom/starflake/issues/new/choose).
