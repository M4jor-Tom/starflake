{ pkgs, generator }:
let
  fs = pkgs.lib.fileset;
  sources = fs.toSource {
    root = ../.;
    fileset = fs.unions [
      ../ontology/src
      ../ontology/data
      ../design.game/schema
      ../design.game/spec
      ../design.game/features
      ./tools/sync.py
      ./Generated
      ./content/Generated
      ./spec
      ./Tests/Features
    ];
  };
in
pkgs.runCommand "generated-files-fresh"
  {
    nativeBuildInputs = [
      generator
      (pkgs.python314.withPackages (p: [ p.pyyaml ]))
    ];
  }
  ''
    export HOME="$TMPDIR" UV_OFFLINE=1
    cd ${sources}/game.godot.cpp
    python -B tools/sync.py --check
    touch "$out"
  ''
