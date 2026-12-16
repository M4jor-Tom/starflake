{ writeShellScriptBin, uv }:
[
  (writeShellScriptBin "gen-erdiagram" ''
    exec ${uv}/bin/uv run --locked -m linkml.generators.erdiagramgen "$@"
  '')
]
