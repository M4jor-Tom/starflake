{
  pkgs,
  game,
  game-test,
  generator,
}:
let
  inherit (pkgs) lib runCommand;
  runtime = pkgs.closureInfo { rootPaths = [ game ]; };
  session = builtins.fromJSON (builtins.readFile ./game.godot.cpp/spec/session.json);
in
{
  generated-files-fresh = import ./game.godot.cpp/freshness.nix {
    inherit pkgs generator;
  };

  runtime-dependencies = runCommand "runtime-dependencies" { } ''
    # Mesa itself depends on Python. Check executable tools, not runtime libraries.
    while IFS= read -r path; do
      for tool in godot cc c++ gcc g++ clang clang++ cmake dotnet mono nuget; do
        if test -x "$path/bin/$tool"; then
          echo "development tool in runtime closure: $path/bin/$tool" >&2
          exit 1
        fi
      done
    done < ${runtime}/store-paths
    if grep -Ei -- '-(linkml|uv|just|pytest|xunit|reqnroll|dotnet(-sdk)?|mono|nuget)(-|$)' ${runtime}/store-paths; then
      echo 'development runtime in game closure' >&2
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
    if grep -aEq -- '--boot-check|--boot-pad|boot check failed:|Starflake input:|boot_check|game4Boot' \
        ${game}/libexec/libstarflake.*.so; then
      echo 'boot test code found in production extension' >&2
      exit 1
    fi
    bash ${./game.godot.cpp/tools/boot-check.sh} --production -- ${game}/bin/Starflake --headless
    bash ${./game.godot.cpp/tools/boot-check.sh} \
      ${lib.escapeShellArg session.starting_system} -- \
      ${game-test}/bin/Starflake --headless
    touch "$out"
  '';
}
