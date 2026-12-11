#!/bin/bash
# Downloads the build tools into toolchain/ (not in git): the zig C compiler and the webOS SDK sysroot
# (openlgtv/buildroot-nc4), the same pair stremio-origin builds with. About 400 MB to download.
set -euo pipefail
cd "$(dirname "$0")/.."; mkdir -p toolchain; cd toolchain
ZIG_VER=0.17.0; ZIG_SHA=b607e9b9234790a008116ae5bdb71c6243b84b9fb42a53a9e70fde41c06c536a
SDK_TAG=2026.11-webos; SDK=arm-webos-linux-gnueabi_sdk-buildroot
[ "$(uname -sm)" = "Darwin arm64" ] || { echo "this script is written for an Apple silicon Mac"; exit 1; }
if [ ! -x zig/zig ]; then
  curl -fL -o zig.tar.xz "https://ziglang.org/download/$ZIG_VER/zig-aarch64-macos-$ZIG_VER.tar.xz"
  echo "$ZIG_SHA  zig.tar.xz" | shasum -a 256 -c -
  mkdir -p zig && tar -xJf zig.tar.xz -C zig --strip-components 1 && rm zig.tar.xz
fi
if [ ! -d sdk/$SDK ]; then
  curl -fL -o sdk.tar.gz "https://github.com/openlgtv/buildroot-nc4/releases/download/$SDK_TAG/$SDK-aarch64.tar.gz"
  mkdir -p sdk && tar -xzf sdk.tar.gz -C sdk && rm sdk.tar.gz
fi
echo "toolchain ready: $(zig/zig version), sdk in toolchain/sdk"
