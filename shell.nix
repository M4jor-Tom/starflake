{
  pkgs,
  toolchain,
  generator,
}:
let
  shell =
    args:
    pkgs.mkShell (
      args
      // {
        packages = pkgs.lib.unique (
          args.packages
          ++ [
            pkgs.uv
            pkgs.python314
            pkgs.just
          ]
        );
        UV_PYTHON_DOWNLOADS = "never";
        UV_LOCKED = "1";
        shellHook = ''
          git rev-parse --git-dir >/dev/null 2>&1 && git config core.hooksPath .githooks
          # PyOxigraph's wheel needs the C++ runtime on NixOS.
          export LD_LIBRARY_PATH="${
            pkgs.lib.makeLibraryPath [ pkgs.stdenv.cc.cc.lib ]
          }''${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
        '';
      }
    );
  ontology = pkgs.callPackage ./ontology/shell.nix { };
  design = pkgs.callPackage ./design.game/shell.nix { };
  game = import ./game.godot.cpp/shell.nix { inherit pkgs toolchain generator; };
in
{
  ontology = shell { packages = ontology; };
  design = shell { packages = design; };
  game = shell game;
  default = shell (
    game
    // {
      packages =
        game.packages
        ++ ontology
        ++ design
        ++ [
          pkgs.gh
          pkgs.yq-go
          pkgs.check-jsonschema
          pkgs.yamllint
          pkgs.actionlint
          pkgs.shellcheck
          pkgs.markdownlint-cli2
          pkgs.nixfmt
          pkgs.nodejs
        ];
    }
  );
}
