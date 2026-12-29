{
  description = "Starflake";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  inputs.uv2nix.url = "github:pyproject-nix/uv2nix/c361746c7d630d98b972378290547c8d35542a7a";
  inputs.uv2nix.inputs.nixpkgs.follows = "nixpkgs";
  inputs.pyproject-build-systems.url = "github:pyproject-nix/build-system-pkgs/bdbc5f8dd2ad6136bb2ccecb14f6ec343965b194";
  inputs.pyproject-build-systems.inputs = {
    nixpkgs.follows = "nixpkgs";
    uv2nix.follows = "uv2nix";
    pyproject-nix.follows = "uv2nix/pyproject-nix";
  };
  # Drop this and the overlay below once the nixpkgs input has Mull.
  inputs.nixpkgs-mull.url = "github:NixOS/nixpkgs/pull/605402/head";
  inputs.nixpkgs-mull.flake = false;

  outputs =
    {
      nixpkgs,
      nixpkgs-mull,
      uv2nix,
      pyproject-build-systems,
      ...
    }:
    let
      eachSystem = nixpkgs.lib.genAttrs [
        "x86_64-linux"
        "aarch64-linux"
      ];
      systems = eachSystem (
        system:
        let
          # The pull request's package, built here so that its plugin matches this Clang.
          pkgs = nixpkgs.legacyPackages.${system}.extend (
            final: _: {
              mull = final.callPackage "${nixpkgs-mull}/pkgs/by-name/mu/mull/package.nix" { };
            }
          );
          toolchain = pkgs.callPackage ./game.godot.cpp/toolchain.nix { };
          game = pkgs.callPackage ./game.godot.cpp/package.nix { inherit toolchain; };
          game-test = game.override { bootChecks = true; };
          generator = import ./game.godot.cpp/generator.nix {
            inherit pkgs uv2nix pyproject-build-systems;
          };
        in
        {
          packages = {
            inherit game game-test;
            default = game;
          };
          app = {
            type = "app";
            meta.description = "Launch Starflake";
            program = "${game}/bin/Starflake";
          };
          shells = import ./shell.nix { inherit pkgs toolchain generator; };
          checks = import ./checks.nix {
            inherit
              pkgs
              game
              game-test
              generator
              ;
          };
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
