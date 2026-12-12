#!/bin/bash
# Every file of a release, from one tree, into build/release-<version>/ with their SHA-256s (SHA256SUMS):
#   io.github.abdelrahman7gab.nativeaio_<version>_arm.ipk                 webOS, AIOStreams
#   io.github.abdelrahman7gab.nativeaio_<version>-bundled-iptv_arm.ipk    webOS, AIOStreams Origin IPTV
#   aiostreams-androidtv_<version>.apk                                    Android TV, AIOStreams
#   aiostreams-bundled-iptv-androidtv_<version>.apk                       Android TV, AIOStreams Origin IPTV
#   aiostreams-[bundled-iptv-]android-phone_<version>-<abi>.apk           Android phones and tablets (arm64-v8a, armeabi-v7a)
# Upload them all to one GitHub release: core/update.c makes each build take only its own file.
# Needs the webOS toolchain (tools/setup-toolchain.sh, ares-package) and the Android tools (README, Android TV).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION=$(sed -n 's/.*"version": *"\([^"]*\)".*/\1/p' "$ROOT/pkg/appinfo.json")
OUT="$ROOT/build/release-$VERSION"; rm -rf "$OUT"; mkdir -p "$OUT"
for I in 0 1; do cp "$(IPTV=$I "$ROOT/tools/package.sh")" "$OUT/"; done
for ABI in arm64-v8a armeabi-v7a; do "$ROOT/tools/androidtv/build-deps.sh" "$ABI" >&2; done   # (once; then nothing to do)
for I in 0 1; do
  IPTV=$I "$ROOT/tools/build.sh" atv-arm64 >&2; IPTV=$I "$ROOT/tools/build.sh" atv-armv7 >&2
  IPTV=$I "$ROOT/tools/androidtv/apk.sh" release >&2
done
cp "$ROOT/build/apk/aiostreams-androidtv_$VERSION.apk" "$ROOT/build/apk/aiostreams-bundled-iptv-androidtv_$VERSION.apk" "$OUT/"
# the phone and tablet app (its build needs a path without spaces: run this script from one)
for I in 0 1; do for ABI in arm64-v8a armeabi-v7a; do IPTV=$I "$ROOT/tools/phone/build.sh" "$ABI" >&2; done; IPTV=$I "$ROOT/tools/phone/apk.sh" release >&2; done
cp "$ROOT"/build/apk-phone/aiostreams-*android-phone_"$VERSION"-*.apk "$OUT/"
(cd "$OUT" && shasum -a 256 *.ipk *.apk > SHA256SUMS)
echo "== release $VERSION: $OUT"; (cd "$OUT" && ls -l *.ipk *.apk | awk '{printf "%-70s %6.1f MB\n", $NF, $5/1048576}'; cat SHA256SUMS)
