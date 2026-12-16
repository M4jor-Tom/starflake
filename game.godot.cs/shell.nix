{ toolchain, generator }:
toolchain.env
// {
  packages = [
    toolchain.godot
    generator
  ];
}
