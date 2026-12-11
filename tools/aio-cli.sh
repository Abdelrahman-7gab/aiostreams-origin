#!/bin/sh
# Builds the Mac command-line test of the AIOStreams client and runs it with the given arguments.
#   tools/aio-cli.sh selftest
#   tools/aio-cli.sh info my.server.com
#   tools/aio-cli.sh qc my.server.com ~/aio-session.json     (keep session files out of the repo)
# CJSON_DIR overrides where cJSON.c/cJSON.h are (default third_party/cjson).
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
CJSON_DIR=${CJSON_DIR:-$ROOT/third_party/cjson}
OUT=$ROOT/build/mac-cli
[ -f "$CJSON_DIR/cJSON.c" ] || { echo "cJSON not found in $CJSON_DIR (set CJSON_DIR)" >&2; exit 1; }
mkdir -p "$OUT"
cc -std=c11 -Wall -Wextra -Wno-unused-parameter -O1 -g -UNDEBUG \
    -I"$ROOT/src" -I"$ROOT/src/core" -I"$CJSON_DIR" \
    "$ROOT/src/core/aio.c" "$ROOT/tools/net_mac_cli.c" "$ROOT/tools/aio-cli.c" "$CJSON_DIR/cJSON.c" \
    -lcurl -o "$OUT/aio-cli"
exec "$OUT/aio-cli" "$@"
