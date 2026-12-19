{
  pkgs,
  toolchain,
  generator,
}:
{
  GODOT_CPP = toolchain.godotCpp;
  GODOT_ARCH = toolchain.arch;
  packages = [
    toolchain.godot
    generator
    pkgs.clang-tools
    pkgs.ruff
    pkgs.ripgrep
    pkgs.jq
    (pkgs.python314.withPackages (p: [ p.pyyaml ]))
    (pkgs.callPackage ./mutator.nix { })
  ]
  ++ toolchain.nativeBuildInputs
  ++ toolchain.buildInputs;
}
