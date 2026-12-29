{
  description = "Concrete trace investigation development tools";
  inputs.ifrl.url = "github:heartpunk/ifrl/e976728d8d315092bd9ada34cb7f0c70639ba284";
  inputs.nixpkgs.follows = "ifrl/nixpkgs";
  inputs.rust-overlay.follows = "ifrl/rust-overlay";
  outputs = { nixpkgs, rust-overlay, ifrl, ... }:
    let systems = [ "x86_64-linux" "aarch64-darwin" ];
    in { devShells = nixpkgs.lib.genAttrs systems (system:
      let pkgs = import nixpkgs { inherit system; overlays = [ rust-overlay.overlays.default ]; };
      in pkgs.lib.optionalAttrs pkgs.stdenv.isLinux {
        native-ci = pkgs.mkShell {
          packages = [ pkgs.rust-bin.stable."1.95.0".default pkgs.cmake ];
          DYNAMORIO_DIR = pkgs.callPackage ./nix/dynamorio.nix {};
        };
      } // {
        python-ci = pkgs.mkShellNoCC {
          packages = [
            (pkgs.python312.withPackages (ps: [ ps.coverage ]))
            pkgs.ruff
            pkgs.git
          ];
        };
        default = pkgs.mkShell {
        inputsFrom = [ ifrl.devShells.${system}.default ];
        packages = [ pkgs.python3 pkgs.elan pkgs.rust-bin.stable."1.95.0".default pkgs.cmake pkgs.gcc pkgs.pkg-config pkgs.git pkgs.rsync pkgs.binutils pkgs.perl ] ++ pkgs.lib.optionals pkgs.stdenv.isLinux [ (pkgs.callPackage ./nix/dynamorio.nix {}) ];
        shellHook = ''
          toolchain="$HOME/.elan/toolchains/leanprover--lean4---v4.34.1"
          if [ ! -x "$toolchain/bin/lean" ]; then
            elan toolchain install leanprover/lean4:v4.34.1 || return 1
          fi
          export PATH="$toolchain/bin:$PATH"
          export LEAN_NUM_THREADS=4
          ${if pkgs.stdenv.isLinux then "export DYNAMORIO_DIR=${pkgs.callPackage ./nix/dynamorio.nix {}}" else ""}
        '';
      }; }); };
}
