{
  description = "Evil Engine: Skullmonkeys on the PC";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  outputs = { self, nixpkgs }:
    let
      pkgs = nixpkgs.legacyPackages.x86_64-linux;
      pkgs32 = pkgs.pkgsi686Linux;
      # gcc_multi compiles and links with -m32; the shell's own gcc only compiles.
      shell = cc: pkgs.mkShell {
        packages = [ (pkgs.writeShellScriptBin "port-cc" ''exec ${cc} "$@"'') pkgs.gnumake pkgs.cmake pkgs.ninja pkgs.pkg-config pkgs.python3 pkgs.gdb ];
        PORT_PKG_CONFIG_PATH = "${pkgs32.SDL2.dev}/lib/pkgconfig";
      };
    in {
      devShells.x86_64-linux.default = shell "${pkgs.gcc_multi}/bin/gcc";
      devShells.x86_64-linux.clang = shell "${pkgs.clang_multi}/bin/clang";
    };
}
