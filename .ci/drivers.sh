#!/usr/bin/env bash
set -euo pipefail

actual=$("$1" 7 -2)
test "$actual" = 'result=5 pc=4'
actual=$("$2" branch 1 2)
test "$actual" = 'pc=4'
actual=$("$2" memory 64 42 0)
test "$actual" = 'loaded=42 pc=8'
