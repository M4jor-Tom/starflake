{ pkgs }:
{
  inherit (pkgs) godot;
  arch = pkgs.stdenv.hostPlatform.linuxArch;
  godotCpp = pkgs.fetchFromGitHub {
    owner = "godotengine";
    repo = "godot-cpp";
    rev = "7d69bf214ce5f4bd2a75ce9047f606bdd536e679";
    hash = "sha256-kVP7PH40b2JgTO21CkLoEijFO8kUjO3HeUiAbaqOf3g=";
  };
  nativeBuildInputs = [
    pkgs.cmake
    pkgs.ninja
    pkgs.python314
  ];
  buildInputs = [ pkgs.nlohmann_json ];
}
