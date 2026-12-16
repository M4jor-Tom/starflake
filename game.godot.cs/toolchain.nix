{
  godot-mono,
  dotnet-sdk_10,
  stdenv,
}:
let
  dotnet-sdk = dotnet-sdk_10;
  godot = godot-mono.overrideAttrs { inherit dotnet-sdk; };
in
{
  inherit godot dotnet-sdk;
  env = {
    # Godot probes system .NET before PATH; prefer the SDK that resolves Nix's libssl.
    DOTNET_ROOT = "${dotnet-sdk.unwrapped}/share/dotnet";
    GODOT_ARCH = stdenv.hostPlatform.linuxArch;
    GODOT_TEMPLATES = "${godot.export-template}/share/godot/export_templates";
    DOTNET_CLI_TELEMETRY_OPTOUT = "1";
    DOTNET_NOLOGO = "1";
  };
}
