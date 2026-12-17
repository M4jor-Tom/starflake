{
  candidate ? null,
}:
let
  lock = (builtins.fromJSON (builtins.readFile ../flake.lock)).nodes.nixpkgs.locked;
  pkgs = import (builtins.fetchTarball {
    url = "https://github.com/NixOS/nixpkgs/archive/${lock.rev}.tar.gz";
    sha256 = lock.narHash;
  }) { };
  pin = builtins.fromJSON (builtins.readFile ./linkml-pin.json);
  toolchain = pkgs.callPackage ./toolchain.nix { };
  source = builtins.fetchTarball {
    url =
      if candidate == null then
        "https://github.com/M4jor-Tom/linkml/archive/${pin.rev}.tar.gz"
      else
        "file://${candidate}";
    sha256 = pin.hash;
  };
  generator = pkgs.writeShellScriptBin "gen-cpp-header" ''
    exec ${pkgs.uv}/bin/uv run --project ${source} --package linkml \
      --locked --isolated --no-editable --no-dev gen-cpp-header "$@"
  '';
in
assert builtins.match "[0-9a-f]{40}" pin.rev != null;
pkgs.mkShell {
  packages = [
    (pkgs.python314.withPackages (p: [ p.pyyaml ]))
    generator
    pkgs.just
    pkgs.clang-tools
    pkgs.nixfmt
    pkgs.uv
    pkgs.jq
    pkgs.ripgrep
    pkgs.ruff
  ]
  ++ toolchain.nativeBuildInputs
  ++ toolchain.buildInputs
  ++ [ toolchain.godot ];
  GODOT_CPP = toolchain.godotCpp;
  GODOT_ARCH = toolchain.arch;
  UV_PYTHON_DOWNLOADS = "never";
  LD_LIBRARY_PATH = pkgs.lib.makeLibraryPath [ pkgs.stdenv.cc.cc.lib ];
}
