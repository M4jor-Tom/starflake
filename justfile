# Full gate. Never regenerate the game's inputs before checking them.
test: vocabulary lint check-generated ontology design game release

# Refresh from the working tree, including unpublished schema and spec edits.
generate:
    just -f ontology/justfile gen-graph
    just -f game.godot.cpp/justfile generate

# A development build refreshes inputs. Plain `nix build` does not.
build: generate
    @new=$(git ls-files -o --exclude-standard -- game.godot.cpp); \
      if [ -n "$new" ]; then \
        printf 'Nix needs new game files staged first:\n%s\n' "$new" >&2; exit 1; \
      fi
    nix build --no-update-lock-file --no-link --print-out-paths

check-generated:
    just -f game.godot.cpp/justfile check-generated

ontology:
    just -f ontology/justfile test

design:
    just -f design.game/justfile test

game:
    just -f game.godot.cpp/justfile verify

release:
    bash tools/check-dependencies.sh
    nix flake check --no-update-lock-file

vocabulary:
    @status=0; git grep -nIi '[h]ull' || status=$?; test "$status" = 1

lint:
    just --unstable --fmt --check
    just -f design.game/justfile --unstable --fmt --check
    just -f game.godot.cpp/justfile --unstable --fmt --check
    nixfmt --check $(git ls-files '*.nix')
    shellcheck -x -P game.godot.cpp $(git ls-files '*.sh' .githooks)
    yamllint .github labels.yaml
    cd ontology && yamllint $(git ls-files '*.yaml' '*.yml')
    actionlint
    check-jsonschema --check-metaschema labels.schema.json
    check-jsonschema --schemafile labels.schema.json labels.yaml
    check-jsonschema --schemafile https://json.schemastore.org/github-issue-forms.json $(git ls-files '.github/ISSUE_TEMPLATE/*.yaml')
    check-jsonschema --schemafile https://json.schemastore.org/github-issue-config.json .github/ISSUE_TEMPLATE/config.yml
    yq -o=json '.' labels.yaml .github/ISSUE_TEMPLATE/*.yaml | jq -es '([.[1:][] | .labels[]] - [.[0].labels[].name]) == []'
    markdownlint-cli2 $(git ls-files '*.md')

# Create or update definitions on the workspace tracker. Never delete labels.
labels:
    #!/usr/bin/env bash
    set -euo pipefail
    yq -r '.labels[] | [.name, .color, .description] | @tsv' labels.yaml |
      while IFS=$'\t' read -r name color description; do
        gh label create "$name" --color "$color" --description "$description" --force
      done
