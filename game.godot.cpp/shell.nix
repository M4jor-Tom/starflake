{
  pkgs,
  toolchain,
  generator,
}:
{
  GODOT_CPP = toolchain.godotCpp;
  GODOT_ARCH = toolchain.arch;
  # `just mutate`: Mull's plugin only loads in the Clang of its own LLVM version.
  MULL_PLUGIN = "${pkgs.mull}/${pkgs.mull.plugin}";
  MULL_CXX = "${pkgs.mull.llvmPackages.clang}/bin/clang++";
  # That Clang does not see the sanitizer headers godot-cpp includes.
  MULL_SANITIZER_HEADERS = "${pkgs.mull.llvmPackages.compiler-rt.dev}/include";
  packages = [
    toolchain.godot
    generator
    pkgs.clang-tools
    pkgs.ruff
    pkgs.treefmt
    pkgs.ripgrep
    pkgs.jq
    (pkgs.python314.withPackages (p: [ p.pyyaml ]))
    pkgs.mull
  ]
  ++ toolchain.nativeBuildInputs
  ++ toolchain.buildInputs;
}
