{
  description = "Starflake";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  inputs.linkml-csharp.url = "github:M4jor-Tom/linkml-csharp";
  inputs.linkml-csharp.inputs.nixpkgs.follows = "nixpkgs";

  outputs =
    { nixpkgs, linkml-csharp, ... }:
    let
      eachSystem = nixpkgs.lib.genAttrs [
        "x86_64-linux"
        "aarch64-linux"
      ];
      systems = eachSystem (
        system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          toolchain = pkgs.callPackage ./game.godot.cs/toolchain.nix { };
          game = pkgs.callPackage ./game.godot.cs/package.nix { inherit toolchain; };
          generator = linkml-csharp.packages.${system}.default;
        in
        {
          packages = {
            inherit game;
            default = game;
          };
          app = {
            type = "app";
            meta.description = "Play Starflake";
            program = "${game}/bin/Starflake";
          };
          shells = import ./shell.nix { inherit pkgs toolchain generator; };
          checks = import ./checks.nix { inherit pkgs game generator; };
        }
      );
    in
    {
      packages = eachSystem (system: systems.${system}.packages);
      apps = eachSystem (system: {
        default = systems.${system}.app;
        game = systems.${system}.app;
      });
      devShells = eachSystem (system: systems.${system}.shells);
      checks = eachSystem (system: systems.${system}.checks);
    };
}
