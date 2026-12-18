{ fetchFromGitHub, python3Packages }:
# Regexp-based mutant generator behind `just mutate`; no C++ mutation tool is packaged in Nixpkgs.
python3Packages.buildPythonApplication {
  pname = "universalmutator";
  version = "1.14.1";
  pyproject = true;
  src = fetchFromGitHub {
    owner = "agroce";
    repo = "universalmutator";
    rev = "fec4223b30f9e26b9e0497d43375fbd5c1ecd5bf";
    hash = "sha256-LeP+dTJnHfqt6t69UkYS/jnGc64lgSpF7rA+dW/wYVs=";
  };
  build-system = [ python3Packages.setuptools ];
  dependencies = [
    python3Packages.levenshtein
    python3Packages.tabulate
  ];
  # Comby is only imported by --comby, which the recipes never pass.
  pythonRemoveDeps = [
    "comby"
    "python-levenshtein"
  ];
  pythonImportsCheck = [ "universalmutator.genmutants" ];
}
