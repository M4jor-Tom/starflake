{
  pkgs,
  uv2nix,
  pyproject-build-systems,
}:
let
  pin = builtins.fromJSON (builtins.readFile ./linkml-pin.json);
  source = builtins.fetchTarball {
    url = "https://github.com/M4jor-Tom/linkml/archive/${pin.rev}.tar.gz";
    sha256 = pin.hash;
  };
  ws = uv2nix.lib.workspace.loadWorkspace { workspaceRoot = source; };
  base = pkgs.callPackage uv2nix.inputs.pyproject-nix.build.packages {
    python = pkgs.python314;
  };
  py = base.overrideScope (
    pkgs.lib.composeManyExtensions [
      pyproject-build-systems.overlays.wheel
      (ws.mkPyprojectOverlay { sourcePreference = "wheel"; })
      (final: prev: {
        pytest-logging = prev.pytest-logging.overrideAttrs (old: {
          nativeBuildInputs = old.nativeBuildInputs ++ final.resolveBuildSystem { setuptools = [ ]; };
        });
      })
    ]
  );
  env = py.mkVirtualEnv "starflake-linkml" ws.deps.default;
in
assert builtins.match "[0-9a-f]{40}" pin.rev != null;
pkgs.writeShellScriptBin "gen-cpp-header" ''
  exec ${env}/bin/gen-cpp-header "$@"
''
