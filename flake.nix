{
  description = "Evil Engine: Skullmonkeys on the PC";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  outputs = { self, nixpkgs }:
    let
      pkgs = nixpkgs.legacyPackages.x86_64-linux;
      pkgs32 = pkgs.pkgsi686Linux;
      # gcc_multi compiles and links with -m32; the shell's own gcc only compiles.
      port-cc = pkgs.writeShellScriptBin "port-cc" ''exec ${pkgs.gcc_multi}/bin/gcc "$@"'';
    in {
      devShells.x86_64-linux.default = pkgs.mkShell {
        packages = [ port-cc pkgs.gnumake pkgs.cmake pkgs.ninja pkgs.pkg-config pkgs.python3 pkgs.gdb ];
        PORT_PKG_CONFIG_PATH = "${pkgs32.SDL2.dev}/lib/pkgconfig:${pkgs32.libGL.dev}/lib/pkgconfig";
      };
    };
}
