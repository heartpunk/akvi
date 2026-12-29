#!/usr/bin/env bash
set -euo pipefail

mkdir -p build
rustc --edition=2021 --test experiments/tinymemory.rs -o build/tinymemory-tests
build/tinymemory-tests --test-threads=1
rustc --edition=2021 experiments/driver.rs -o build/driver
rustc --edition=2021 experiments/two-lane-driver.rs -o build/two-lane-driver
test "$(build/driver 7 -2)" = 'result=5 pc=4'
test "$(build/two-lane-driver branch 1 2)" = 'pc=4'
test "$(build/two-lane-driver memory 64 42 0)" = 'loaded=42 pc=8'

cmake -S dynamorio-clients -B build/clients -DDynamoRIO_DIR="${DYNAMORIO_DIR:?}/cmake"
cmake --build build/clients --parallel 2
