# Contributing to the Starflake ontology

Please read the [Code of Conduct](CODE_OF_CONDUCT.md). We welcome new
contributors, questions and suggestions for improving these guidelines.

## Issues and pull requests

Use the [workspace tracker](https://github.com/M4jor-Tom/starflake/issues/)
for problems, questions and proposed schema elements. Keep each issue
focused on one actionable change. Break larger requests into related issues
when they can be delivered independently.

Work on a feature branch, not the default branch. Core developers may use
branches in the main repository instead of forks. Submit a focused
[pull request](https://github.com/M4jor-Tom/starflake/pulls/) referencing the
issue. Include related design changes, game bindings, tests and regenerated
files in the same PR. Use `Fixes #123` only if the PR completes the issue.

Avoid long-running PRs. Contributors should resolve conflicts and failing
checks promptly. Technical leads should review changes promptly and never
merge a PR with failing checks.

See GitHub's guides to [issues][issues], [branches][branches] and [pull
requests][pulls], and [tips for pull requests][tips].

## Modeling practices

Start with the LinkML [overview](https://linkml.io/linkml/intro/overview.html),
[tutorial](https://linkml.io/linkml/intro/tutorial.html),
[schemas](https://linkml.io/linkml/schemas/index.html) and
[FAQ](https://linkml.io/linkml/faq/index.html).

- Use UpperCamelCase for classes and enumerations, snake_case for slots
  and plural names for multivalued slots. Run `just lint` in `ontology/`.
- Give each element a clear description. Avoid jargon and ambiguous terms.
- Add examples and counterexamples in `tests/data/valid/` and
  `tests/data/invalid/` with each new element. Each invalid example should
  violate just one rule. Name the file after the violation and explain how
  to make it valid.
- Prefer enumerations for finite sets of values, and ranges for limits.
- Reuse existing definitions. Check for an existing slot before adding one;
  refine its usage in a class when appropriate. Reuse classes through
  inheritance and avoid duplicate sources of truth.

See [development instructions](README.md#development-on-nixos) for generation
and testing before review.

[issues]: https://docs.github.com/en/issues/tracking-your-work-with-issues/about-issues
[branches]: https://docs.github.com/en/pull-requests/collaborating-with-pull-requests/proposing-changes-to-your-work-with-pull-requests/about-branches
[pulls]: https://docs.github.com/en/pull-requests/collaborating-with-pull-requests/proposing-changes-to-your-work-with-pull-requests/about-pull-requests
[tips]: https://blog.mergify.com/github-pull-requests-10-tips-to-know/
