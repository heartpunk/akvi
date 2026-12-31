#!/usr/bin/env bash
set -euo pipefail

root=${IFRL_CI_ROOT:-${IFRL_SRC:?run inside nix develop .#native-ci}}
shell=()
if [[ -z ${DYNAMORIO_DIR:-} ]]; then shell=(--nix-shell .#native-ci); fi
export IFRL_BUILDBUDDY_IMAGE=ghcr.io/heartpunk/ifrl-buildbuddy-worker@sha256:88a4fcdbf79f1954f3ad51ac9e69b29e0f86e8866ddba60ea3cf758d7963cb7d
# The native worker can compile Rust. The Nix SDK and drrun are host-only.
exec bash "$root/ci/bazel.sh" "${shell[@]}" test \
  --lockfile_mode=error --override_module="ifrl=$root" --strategy=Genrule=local --strategy=TestRunner=local \
  --action_env=PATH --action_env=DYNAMORIO_DIR --test_env=DYNAMORIO_DIR --test_env=PATH \
  //:tinymemory_test //:drivers_test //:dynamorio_test
