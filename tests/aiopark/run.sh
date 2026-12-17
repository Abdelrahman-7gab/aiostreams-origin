#!/bin/bash
# tests/aiopark/run.sh : builds the paused-play test and runs it (any machine with a C compiler)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$ROOT/build"
cc -std=c11 -Wall -Wextra -O1 -I"$ROOT/src" "$ROOT/tests/aiopark/aiopark_test.c" -o "$ROOT/build/aiopark_test"
"$ROOT/build/aiopark_test"
