# Full gate: every test group, each test in exactly one. Never regenerate first.
test: commit-check push-check ci-check

# Commit group: staged-snapshot checks.
commit-check: commit-fast commit-data

# Formatting, static analysis, compiler warnings, hook selection and the fast C++ unit tests.
commit-fast: vocabulary lint hook-tests
    just -f game.godot.cpp/justfile lint unit

# Authored data, schemas, scenarios and read-only generated freshness.
commit-data: check-generated ontology design

# Push group: outgoing-tree checks short enough for a hook.
push-check:
    just -f game.godot.cpp/justfile contract load

# CI group: cold native, sanitizer and Nix package builds, too slow for a hook.
ci-check: game release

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

# Sanitized edges and scenarios, source boot and controls, mutation of the rules.
game:
    just -f game.godot.cpp/justfile acceptance boot controls mutate

# The native package checks, not the freshness one.
release:
    system=$(nix eval --impure --raw --expr builtins.currentSystem); \
      nix build --no-update-lock-file --no-link \
        ".#checks.$system.runtime-dependencies" \
        ".#checks.$system.packaged-game-boots"

# Git hook selection on small fixtures with a test `nix`, never running the checks; then the agent hooks.
hook-tests:
    bash tools/test-hooks.sh
    node --test .pi/hooks.test.ts .claude/hooks.test.ts

vocabulary:
    @status=0; git grep -nIi '[h]ull' || status=$?; test "$status" = 1

lint:
    just --unstable --fmt --check
    just -f design.game/justfile --unstable --fmt --check
    just -f game.godot.cpp/justfile --unstable --fmt --check
    nixfmt --check $(git ls-files '*.nix')
    shellcheck -x -P game.godot.cpp $(git ls-files '*.sh' .githooks)
    yamllint .github labels.yaml game.godot.cpp/mull.yml
    yq -p toml -e '[.formatter[].includes[] | test("^\*\.\w+$")] | all' game.godot.cpp/treefmt.toml # the format hook reads them as text
    git ls-files -s | awk '$1 == 120000 { print $4 }' | xargs -r -n1 test -e # every tracked symlink resolves
    cd ontology && yamllint $(git ls-files '*.yaml' '*.yml')
    actionlint
    check-jsonschema --check-metaschema labels.schema.json
    check-jsonschema --schemafile https://json.schemastore.org/claude-code-settings.json .claude/settings.json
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
