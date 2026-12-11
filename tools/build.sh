#!/bin/bash
# Builds the app for one target (adapted from stremio-origin/webos, GPL-3.0: tools/build.sh):
#   tools/build.sh mac          -> build/mac/aiostreams     (the Mac preview: Homebrew SDL2, OpenGL 2.1, system libcurl)
#   tools/build.sh webos        -> build/webos/aiostreams   (LG webOS, ARMv7, SDL2 + GLES2; libcurl opened at run time)
#   tools/build.sh mac --run    -> build and start the preview
# webOS uses zig cc and the openlgtv buildroot sysroot from tools/setup-toolchain.sh, against glibc 2.12 so the
# binary also starts on the oldest TVs.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TARGET="${1:-mac}"; RUN="${2:-}"
B="$ROOT/build/$TARGET"; mkdir -p "$B"
APPID=$(sed -n 's/.*"id": *"\([^"]*\)".*/\1/p' "$ROOT/pkg/appinfo.json")
VERSION=$(sed -n 's/.*"version": *"\([^"]*\)".*/\1/p' "$ROOT/pkg/appinfo.json")
SRC=("$ROOT"/src/main.c "$ROOT"/src/core/*.c "$ROOT"/src/ui/*.c "$ROOT"/src/screens/*.c "$ROOT"/third_party/cjson/cJSON.c)
CFLAGS=(-O2 -std=c11 -D_GNU_SOURCE -fno-strict-aliasing -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
        "-DAPP_ID=\"$APPID\"" "-DAPP_VERSION=\"$VERSION\"" -I"$ROOT/src" -I"$ROOT/third_party/cjson" -I"$ROOT/third_party/stb" -I"$ROOT/third_party/webp")
# libwebp's decoder, compiled once per target into build/<target>/webp/ (its NEON paths break zig's ARM backend:
# plain C there, as stremio-origin builds it)
webp() { mkdir -p "$B/webp"; WEBP=()
  for f in "$ROOT"/third_party/webp/src/{dec,dsp,utils}/*.c; do o="$B/webp/$(basename "${f%.c}").o"
    [ -f "$o" ] || "$@" -O2 -w -DWEBP_REDUCE_CSP -I"$ROOT/third_party/webp" -c "$f" -o "$o"; WEBP+=("$o"); done; }
case "$TARGET" in
  mac)
    BREW="${BREW:-/opt/homebrew}"
    webp cc
    cc "${CFLAGS[@]}" -DAIO_MAC=1 -I"$BREW/include" -I"$BREW/include/SDL2" "${SRC[@]}" "$ROOT"/src/platform/mac/*.c "${WEBP[@]}" \
      -L"$BREW/lib" -lSDL2 -Wl,-framework,OpenGL -lcurl -o "$B/aiostreams"
    ;;
  webos)
    ZIG="${ZIG:-$ROOT/toolchain/zig/zig}"
    SDK="${SDK:-$ROOT/toolchain/sdk/arm-webos-linux-gnueabi_sdk-buildroot/arm-webos-linux-gnueabi/sysroot}"
    [ -x "$ZIG" ] && [ -d "$SDK" ] || { echo "no toolchain: run tools/setup-toolchain.sh"; exit 1; }
    webp "$ZIG" cc -target arm-linux-gnueabi.2.12 -mcpu=cortex_a9-neon -mfloat-abi=softfp
    # -idirafter: the SDK's headers after the compiler's own libc headers (its old glibc headers must not mix with them)
    "$ZIG" cc -target arm-linux-gnueabi.2.12 -mcpu=cortex_a9 -mfloat-abi=softfp "${CFLAGS[@]}" -DAIO_WEBOS=1 -D_FILE_OFFSET_BITS=64 -idirafter "$SDK/usr/include" \
      "${SRC[@]}" "$ROOT"/src/platform/webos/*.c "${WEBP[@]}" \
      -Wl,--gc-sections -Wl,-T,"$ROOT/tools/webos-relocs.ld" "$SDK/usr/lib/libSDL2.so" "$SDK/usr/lib/libGLESv2.so" -ldl -lpthread -lm -o "$B/aiostreams.dbg"
    python3 -I "$ROOT/tools/relocs-check.py" "$B/aiostreams.dbg"     # (webOS 3 starts it only with its two relocation tables together)
    python3 -I "$ROOT/tools/elfstrip.py" "$B/aiostreams.dbg" "$B/aiostreams" && chmod +x "$B/aiostreams"
    ;;
  *) echo "usage: tools/build.sh mac|webos [--run]"; exit 1;;
esac
ls -l "$B/aiostreams" | awk '{printf "%s  %.1f MB\n", $NF, $5/1048576}'
if [ "$RUN" = --run ] && [ "$TARGET" = mac ]; then cd "$ROOT" && exec "$B/aiostreams"; fi
