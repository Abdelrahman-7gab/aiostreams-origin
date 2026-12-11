#!/bin/bash
# Builds the installable package: build/<id>_<version>_arm.ipk (tools/build.sh webos first when the binary is missing).
# Adapted from stremio-origin/webos, GPL-3.0: tools/package.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$ROOT/build/webos/aiostreams"
[ -x "$BIN" ] || "$ROOT/tools/build.sh" webos
APPID=$(sed -n 's/.*"id": *"\([^"]*\)".*/\1/p' "$ROOT/pkg/appinfo.json")
VERSION=$(sed -n 's/.*"version": *"\([^"]*\)".*/\1/p' "$ROOT/pkg/appinfo.json")
STAGE="$(mktemp -d)"; trap 'rm -rf "$STAGE"' EXIT
A="$STAGE/app"; mkdir -p "$A/assets" "$A/licenses"
cp "$ROOT/pkg/appinfo.json" "$ROOT/pkg/icon.png" "$ROOT/pkg/largeIcon.png" "$A/"
cp "$BIN" "$A/aiostreams"; chmod 755 "$A/aiostreams"
cp -R "$ROOT/assets/fonts" "$ROOT/assets/cacert.pem" "$A/assets/"
cp "$ROOT/LICENSE" "$A/licenses/AGPL-3.0.txt"; cp "$ROOT/third_party/README.txt" "$A/licenses/"
cp "$ROOT/third_party/cjson/LICENSE" "$A/licenses/cJSON-MIT.txt"; cp "$ROOT/third_party/stb/LICENSE" "$A/licenses/stb-MIT.txt"; cp "$ROOT/third_party/webp/COPYING" "$A/licenses/libwebp-BSD.txt"
# nothing personal may travel in the package (the binary is stripped of build paths)
if grep -rl -e "$HOME" -e "$(basename "$HOME")@" "$STAGE" >/dev/null 2>&1; then echo "personal path in the package:"; grep -rl -e "$HOME" "$STAGE"; exit 1; fi
mkdir -p "$ROOT/build"
ares-package -n -o "$ROOT/build" "$A" >/dev/null
IPK="$ROOT/build/${APPID}_${VERSION}_arm.ipk"
python3 -I "$ROOT/tools/scrub_ipk.py" "$IPK" # (the archives would record the build machine's user and group)
echo "$IPK"
