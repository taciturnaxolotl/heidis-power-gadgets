{
  description = "Heidi's power gadgets firmware (CH32V003)";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";

  outputs =
    { nixpkgs, ... }:
    let
      systems = [
        "aarch64-darwin"
        "aarch64-linux"
        "x86_64-linux"
      ];
      forAllSystems = nixpkgs.lib.genAttrs systems;
    in
    {
      devShells = forAllSystems (
        system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
        in
        {
          default = pkgs.mkShell {
            packages = [
              pkgs.gnumake
              pkgs.git
              pkgs.pkgsCross.riscv64-embedded.buildPackages.gcc
              (pkgs.python3.withPackages (p: [ p.unicorn ])) # make emulate
              pkgs.pkg-config
              pkgs.libusb1 # minichlink, for flashing
            ];
            # The wrapper's hardening flags don't suit a bare chip.
            hardeningDisable = [ "all" ];
          };
        }
      );
    };
}
