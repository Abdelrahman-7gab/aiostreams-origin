#!/bin/bash
# tests/aioid/run.sh : the AIOStreams id <-> Stremio id mapping (src/core/aioid.c), both ways
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$ROOT/build"
cc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -O1 -g -I"$ROOT/src" "$ROOT/tests/aioid/test_aioid.c" "$ROOT/src/core/aioid.c" -o "$ROOT/build/test_aioid"
"$ROOT/build/test_aioid"
