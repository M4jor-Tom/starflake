{
  description = "Starflake game and development shell";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs =
    { self, nixpkgs, ... }:
    let
      eachSystem = nixpkgs.lib.genAttrs [
        "x86_64-linux"
        "aarch64-linux"
      ];
      systems = eachSystem (
        system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          dotnet-sdk = pkgs.dotnet-sdk_10;
          godot = pkgs.godot-mono.overrideAttrs { inherit dotnet-sdk; };
          godotEnv = {
            # Godot probes system .NET before PATH; use the SDK that resolves Nix's libssl.
            DOTNET_ROOT = "${dotnet-sdk.unwrapped}/share/dotnet";
            GODOT_ARCH = pkgs.stdenv.hostPlatform.linuxArch;
            GODOT_TEMPLATES = "${godot.export-template}/share/godot/export_templates";
            DOTNET_CLI_TELEMETRY_OPTOUT = "1";
            DOTNET_NOLOGO = "1";
          };
          # Use the original NuGet archives: the locked restore checks their package contents.
          nupkg =
            id: version: hash:
            let
              name = "${id}.${version}.nupkg";
            in
            {
              inherit name;
              path = pkgs.fetchurl {
                inherit hash;
                url = "https://api.nuget.org/v3-flatcontainer/${id}/${version}/${name}";
              };
            };
          godotVersion = pkgs.lib.removeSuffix "-stable" godot.version;
          rid = pkgs.dotnetCorePackages.systemToDotnetRid system;
          # The export lock covers both Linux RIDs; the SDK only bundles its native packs.
          otherRid = if rid == "linux-x64" then "linux-arm64" else "linux-x64";
          otherPacks = builtins.filter (
            pack:
            builtins.elem pack.pname [
              "Microsoft.NETCore.App.Runtime.${otherRid}"
              "Microsoft.NETCore.App.Host.${otherRid}"
              "Microsoft.AspNetCore.App.Runtime.${otherRid}"
            ]
          ) dotnet-sdk.targetPackages.${otherRid};
          nugetFeed = pkgs.linkFarm "starflake-nuget" (
            [
              (nupkg "godot.net.sdk" godotVersion
                "sha512-qChAc5IA5AFawC5Y+deCX833h585tdBryNk3dvMm2FV71lMxi4R65L8exVjzL3gBR5ewK7DyBYUmR4YHR0dsIw=="
              )
              (nupkg "godot.sourcegenerators" godotVersion
                "sha512-uINKQdXh/77XNHo7EbgQUSkL5IAqLnDzeSOGAj3Cagyf0KT31jirTo9ayfqQ5HgwrpsWfiebMVJOa9NyRkJ2DQ=="
              )
              (nupkg "godotsharp" godotVersion
                "sha512-ZTXrsCl9SH55GkDNp7cAl8ZQQ7LpAka3N+vAe9Zu29DcmuGZFqT5debN48YTvOYH4nTn1vG+sZz2BUcRSjzomw=="
              )
              (nupkg "sonaranalyzer.csharp" "10.37.0.15768"
                "sha512-u2Qspf+w4kJ5G+aorH8OYLQ+IuD+eUNGih/3iHcqvSegfjTR21y0g+ABWVN8Ti6sHDql+DlE6j76LNwXMU09Pg=="
              )
            ]
            ++ map (pack: nupkg (pkgs.lib.toLower pack.pname) pack.version pack.src.outputHash) otherPacks
          );
        in
        {
          package = pkgs.stdenvNoCC.mkDerivation (
            godotEnv
            // {
              name = "starflake";
              src = self;
              nativeBuildInputs = [
                godot
                pkgs.makeWrapper
              ];
              dontConfigure = true;
              dontConfigureNuget = true;
              FONTCONFIG_FILE = "${pkgs.fontconfig.out}/etc/fonts/fonts.conf";
              # Preserve the Nix template and the SDK's already-patched runtime libraries.
              dontFixup = true;
              buildPhase = ''
                export HOME="$TMPDIR/home" XDG_DATA_HOME="$TMPDIR/data"
                mkdir -p "$HOME" "$XDG_DATA_HOME/godot" "$TMPDIR/dist"
                ln -s "$GODOT_TEMPLATES" "$XDG_DATA_HOME/godot/export_templates"
                cat > NuGet.Config <<'EOF'
                <configuration>
                  <packageSources>
                    <clear />
                    <add key="locked" value="${nugetFeed}" />
                  </packageSources>
                </configuration>
                EOF
                # Restore before the Godot wrapper can supply its repackaged fallback assemblies.
                dotnet restore Starflake.csproj --locked-mode -p:Configuration=ExportRelease -p:RuntimeIdentifier=${rid} -p:SelfContained=true
                if ! godot-mono --headless --path . --export-release "Linux $GODOT_ARCH" "$TMPDIR/dist/Starflake" 2>&1 | tee export.log \
                  || grep -Eq 'ERROR|Unhandled exception' export.log; then
                  find "$XDG_DATA_HOME" -name msbuild_issues.csv -exec cat {} +
                  exit 1
                fi
                test -x "$TMPDIR/dist/Starflake"
                test -s "$TMPDIR/dist/Starflake.pck"
              '';
              installPhase = ''
                mkdir "$out"
                mv "$TMPDIR/dist" "$out/libexec"
                # Non-NixOS desktops need a GL vendor library visible to the Nix loader.
                makeWrapper "$out/libexec/Starflake" "$out/bin/Starflake" --run '
                  if [[ ! -d ${pkgs.libglvnd.driverLink}/lib ]]; then
                    export LD_LIBRARY_PATH="''${LD_LIBRARY_PATH:+$LD_LIBRARY_PATH:}${pkgs.mesa}/lib"
                    export __EGL_VENDOR_LIBRARY_DIRS="''${__EGL_VENDOR_LIBRARY_DIRS:-${pkgs.mesa}/share/glvnd/egl_vendor.d}"
                  fi'
              '';
            }
          );
          shell = pkgs.mkShell (
            godotEnv
            // {
              packages = [
                godot
                pkgs.uv
                pkgs.python314
                pkgs.just
              ];
              # PyOxigraph's PyPI wheel (pulled in by linkml) needs the C++ runtime.
              shellHook = ''
                # Run the checks before every push (.githooks/pre-push).
                git rev-parse --git-dir >/dev/null 2>&1 && git config core.hooksPath .githooks
                export LD_LIBRARY_PATH="${
                  pkgs.lib.makeLibraryPath [ pkgs.stdenv.cc.cc.lib ]
                }''${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
              '';
              # uv's downloaded interpreters cannot run on NixOS: use the one above.
              UV_PYTHON_DOWNLOADS = "never";
            }
          );
        }
      );
    in
    {
      packages = eachSystem (system: {
        default = systems.${system}.package;
      });
      apps = eachSystem (system: {
        default = {
          type = "app";
          meta.description = "Play Starflake";
          program = "${self.packages.${system}.default}/bin/Starflake";
        };
      });
      devShells = eachSystem (system: {
        default = systems.${system}.shell;
      });
    };
}
