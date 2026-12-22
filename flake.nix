{
  description = "Dax — customizable Unix shell with interactive features and Janet scripting";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  };

  outputs = { self, nixpkgs }:
    let
      supportedSystems = [
        "x86_64-linux"
        "aarch64-linux"
        "x86_64-darwin"
        "aarch64-darwin"
      ];
      forAllSystems = nixpkgs.lib.genAttrs supportedSystems;
    in
    {
      packages = forAllSystems (system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
        in
        {
          dax = pkgs.stdenv.mkDerivation {
            pname = "dax-shell";
            version = self.shortRev or "dirty";

            src = self;

            buildInputs = [ pkgs.ncurses ];

            makeFlags = [
              "VERSION=${self.shortRev or "dirty"}"
              "PREFIX=${placeholder "out"}"
            ];

            enableParallelBuilding = true;

            meta = with pkgs.lib; {
              description = "Customizable Unix shell with interactive features and Janet scripting";
              homepage = "https://github.com/sameepkat/Dax";
              license = with licenses; [ gpl3Plus mit ];
              mainProgram = "dax";
              platforms = platforms.unix;
            };
          };

          default = self.packages.${system}.dax;
        });

      devShells = forAllSystems (system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
        in
        {
          default = pkgs.mkShell {
            inputsFrom = [ self.packages.${system}.dax ];
            packages = [
              pkgs.python3
              pkgs.bash
            ];
          };
        });
    };
}
