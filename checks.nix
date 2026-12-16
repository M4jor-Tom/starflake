{
  pkgs,
  game,
  generator,
}:
let
  inherit (pkgs) lib runCommand;
  runtime = pkgs.closureInfo { rootPaths = [ game ]; };
  sources = lib.fileset.toSource {
    root = ./.;
    fileset = lib.fileset.unions [
      ./ontology/src
      ./ontology/data
      ./design.game/schema
      ./design.game/spec
      ./design.game/features
      ./game.godot.cs/tools/sync-common.sh
      ./game.godot.cs/tools/sync-design.sh
      ./game.godot.cs/tools/sync-ontology.sh
      ./game.godot.cs/Domain/Generated
      ./game.godot.cs/Design/Generated
      ./game.godot.cs/content/Generated
      ./game.godot.cs/spec
      ./game.godot.cs/Tests/Features
    ];
  };
in
{
  generated-files-fresh = runCommand "generated-files-fresh" { nativeBuildInputs = [ generator ]; } ''
    cp -R --no-preserve=mode ${sources} workspace
    cd workspace/game.godot.cs
    export HOME="$TMPDIR" CI=true
    bash tools/sync-ontology.sh --check
    bash tools/sync-design.sh --check
    touch "$out"
  '';

  runtime-dependencies = runCommand "runtime-dependencies" { } ''
    # Mesa itself depends on Python. Check the actual development tools, not Python.
    if grep -Ei -- '-(godot(-mono)?(-wrapper)?|dotnet-sdk|linkml|uv|just|pytest|xunit|reqnroll)(-|$)' ${runtime}/store-paths; then
      echo 'development tool in runtime closure' >&2
      exit 1
    fi
    # The Linux package including the non-NixOS Mesa fallback is about 2 GiB.
    size=$(<${runtime}/total-nar-size)
    if (( size >= 2304 * 1024 * 1024 )); then
      echo "game runtime closure exceeds 2304 MiB: $size bytes" >&2
      exit 1
    fi
    touch "$out"
  '';

  packaged-game-boots = runCommand "packaged-game-boots" { } ''
    export HOME="$TMPDIR" FONTCONFIG_FILE="${pkgs.fontconfig.out}/etc/fonts/fonts.conf"
    bash ${./game.godot.cs/tools/boot-check.sh} -- ${game}/bin/Starflake --headless
    touch "$out"
  '';
}
