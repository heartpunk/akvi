{
  description = "Concrete trace investigation development tools";
  inputs.ifrl.url = "github:heartpunk/ifrl/5f67049576962b25e664515a1b1db4b8dc6eeb24";
  inputs.nixpkgs.follows = "ifrl/nixpkgs";
  inputs.rust-overlay.follows = "ifrl/rust-overlay";
  outputs = { nixpkgs, rust-overlay, ifrl, ... }:
    let systems = [ "x86_64-linux" "aarch64-darwin" ];
    in { devShells = nixpkgs.lib.genAttrs systems (system:
      let pkgs = import nixpkgs { inherit system; overlays = [ rust-overlay.overlays.default ]; };
        bazel = import "${ifrl}/nix/bazel.nix" { inherit pkgs; };
        python = pkgs.python312.withPackages (ps: [ ps.coverage ]);
      in pkgs.lib.optionalAttrs pkgs.stdenv.isLinux {
        native-ci = pkgs.mkShell {
          IFRL_SRC = ifrl.outPath;
          packages = [ bazel pkgs.git pkgs.python312 pkgs.binutils pkgs.rust-bin.stable."1.95.0".default pkgs.cmake ];
          DYNAMORIO_DIR = pkgs.callPackage ./nix/dynamorio.nix {};
        };
      } // {
        # Bazel's Python bootstrap resolves the local C/C++ toolchain.
        python-ci = pkgs.mkShell {
          IFRL_SRC = ifrl.outPath;
          IFRL_NIX_PYTHON_ROOT = python;
          IFRL_NIX_PYTHON_RUNTIME = pkgs.python312;
          packages = [
            bazel
            python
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
