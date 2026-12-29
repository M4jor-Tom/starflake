{
  pkgs,
  lib,
  toolchain,
  bootChecks ? false,
}:
let
  inherit (toolchain) godot;
in
pkgs.stdenv.mkDerivation {
  pname = if bootChecks then "starflake-test" else "starflake";
  version = "0.1.0";
  meta.mainProgram = "Starflake";
  src = lib.fileset.toSource {
    root = ./.;
    fileset = lib.fileset.unions (
      [
        ./Game
        ./Sim
        ./Design
        ./Domain
        ./Generated
        ./content/Generated/core.json
        ./spec
        ./CMakeLists.txt
        ./build-profile.json
        ./Main.tscn
        ./starflake.gdextension
        ./starflake.gdextension.uid
        ./project.godot
        ./export_presets.cfg
        ./justfile
      ]
      ++ lib.optionals bootChecks [
        ./Tests/boot.hpp
        ./Tests/boot.cpp
        ./Tests/boot_pad.cpp
      ]
    );
  };
  nativeBuildInputs = toolchain.nativeBuildInputs ++ [
    godot
    pkgs.just
    pkgs.makeWrapper
  ];
  inherit (toolchain) buildInputs;
  STARFLAKE_BOOT_CHECKS = if bootChecks then "ON" else "OFF";
  GODOT_CPP = toolchain.godotCpp;
  GODOT_ARCH = toolchain.arch;
  GODOT_TEMPLATES = "${toolchain.godot.export-template}/share/godot/export_templates";
  FONTCONFIG_FILE = "${pkgs.fontconfig.out}/etc/fonts/fonts.conf";
  dontConfigure = true;
  dontFixup = true;

  postPatch = ''
    substituteInPlace justfile --replace-fail \
      '#!/usr/bin/env bash' '#!${pkgs.runtimeShell}'
  '';

  buildPhase = ''
    set -eo pipefail
    runHook preBuild
    export HOME="$TMPDIR/home" XDG_DATA_HOME="$TMPDIR/data"
    mkdir -p "$HOME" "$XDG_DATA_HOME/godot" "$TMPDIR/dist"
    ln -s "$GODOT_TEMPLATES" "$XDG_DATA_HOME/godot/export_templates"
    just native debug
    just native release
    timeout 180 just import-project 2>&1 | tee import.log
    timeout 300 godot --headless --path . --export-release "Linux $GODOT_ARCH" \
      "$TMPDIR/dist/Starflake" 2>&1 | tee export.log
    if grep -F ERROR import.log export.log; then exit 1; fi
    test -x "$TMPDIR/dist/Starflake"
    test -s "$TMPDIR/dist/Starflake.pck"
    test -s "$TMPDIR/dist/libstarflake.template_release.$GODOT_ARCH.so"
    runHook postBuild
  '';

  installPhase = ''
    set -eo pipefail
    runHook preInstall
    mkdir "$out"
    mv "$TMPDIR/dist" "$out/libexec"
    makeWrapper "$out/libexec/Starflake" "$out/bin/Starflake" --run '
      if [[ ! -d ${pkgs.libglvnd.driverLink}/lib ]]; then
        export LD_LIBRARY_PATH="''${LD_LIBRARY_PATH:+$LD_LIBRARY_PATH:}${pkgs.mesa}/lib"
        export __EGL_VENDOR_LIBRARY_DIRS="''${__EGL_VENDOR_LIBRARY_DIRS:-${pkgs.mesa}/share/glvnd/egl_vendor.d}"
      fi'
    runHook postInstall
  '';
}
