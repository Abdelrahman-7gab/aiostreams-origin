#!/bin/bash
# Builds the sound converter library the app loads when a file's only sound is one the TV can't decode (DTS, TrueHD):
#   tools/build-ffmpeg.sh webos  -> build/webos/libsbdts.so      (ARMv7 soft-float, glibc 2.17)
#   tools/build-ffmpeg.sh mac    -> build/mac/libsbdts.dylib     (the Mac preview)
# Inside: tools/dts/sbdts.c (Matroska / MP4 in, MPEG-TS segments out: video copied, a Dolby Vision profile 7 picture
# as 8.1, the chosen track decoded and encoded as AC3 or copied) over a minimal static FFmpeg (LGPL 2.1+, no GPL or nonfree parts, no network code: every read goes
# through the app's own range reader). The exact configure line, the source pin and the LGPL text are kept in
# third_party/licenses so the library can be rebuilt and relinked; it is a separate shared library for that reason
# too. Sources and build folders live in $ORIGIN_BUILD/ffmpeg (toolchain/ffmpeg, git-ignored).
# Adapted from stremio-origin/webos, GPL-3.0: tools/build-ffmpeg.sh (toolchain/ paths; a checkout path with spaces;
# tools/dovi optional, see below).set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# FFmpeg's configure and make refuse paths with spaces: everything goes through a space-free link to the checkout
case "$ROOT" in *" "*) LNK="${TMPDIR:-/tmp}"; LNK="${LNK%/}/sbdts-root-$(id -u)"; ln -sfn "$ROOT" "$LNK"; ROOT="$LNK" ;; esac
ORIGIN_BUILD="${ORIGIN_BUILD:-$ROOT/toolchain}"   # the build folder (git-ignored): zig, the webOS SDK, FFmpeg's sources and builds
TARGET="${1:-webos}"
W="${FFMPEG_WORK:-$ORIGIN_BUILD/ffmpeg}"; mkdir -p "$W"
ZIG="${ZIG:-$ORIGIN_BUILD/zig/zig}"
SDK="${SDK:-$ORIGIN_BUILD/sdk/arm-webos-linux-gnueabi_sdk-buildroot/arm-webos-linux-gnueabi/sysroot}"
VERSION=7.1.1
SHA256=733984395e0dbbe5c046abda2dc49a5544e7e0e1e2366bba849222ae9e3a03b1
TARBALL="$W/ffmpeg-$VERSION.tar.xz"
[ -f "$TARBALL" ] || curl -fsSL -o "$TARBALL" "https://ffmpeg.org/releases/ffmpeg-$VERSION.tar.xz"
echo "$SHA256  $TARBALL" | shasum -a 256 -c - >/dev/null
SRC="$W/ffmpeg-$VERSION"; [ -f "$SRC/configure" ] || tar -xJf "$TARBALL" -C "$W"
# One change to the pinned source (#131, as FFmpeg 8.0 does it): hevc_mp4toannexb puts a Matroska header's parameter sets
# in front of an IRAP packet's own, so a stale header PPS no longer overrides every keyframe's (pale, pink Dolby Vision)
HPATCH="$ROOT/tools/dts/ffmpeg-hevc-ps-order.patch"; HFILE=libavcodec/bsf/hevc_mp4toannexb.c
if [ "$(cat "$SRC/.sb-hevc-patch" 2>/dev/null)" != "$(shasum "$HPATCH" | cut -c1-40)" ]; then   # (the file as released, then this very patch: never an older one left in)
  tar -xJf "$TARBALL" -C "$W" "ffmpeg-$VERSION/$HFILE" && patch -s -d "$SRC" -p1 < "$HPATCH" && shasum "$HPATCH" | cut -c1-40 > "$SRC/.sb-hevc-patch"
fi
B="$W/build-$TARGET"; P="$W/prefix-$TARGET"
# The Dolby Vision step (tools/dovi, Rust) only turns a profile 7 picture into 8.1; DTS / TrueHD and previews don't need
# it. Built when cargo is there (SBD_DOVI=0 leaves it out); without it a profile 7 picture goes out as its HDR10 base layer and the library links for the
# app's glibc (tools/build.sh: 2.12). With it, 2.17 (Rust's armv7 floor; webOS 3 has 2.19).
DOVI_ON=0; if [ "${SBD_DOVI:-1}" = 1 ] && command -v cargo >/dev/null; then DOVI_ON=1; fi
[ $DOVI_ON = 1 ] && GLIBC_DEF=2.17 || GLIBC_DEF=2.12
# What the converter needs and nothing more: the DTS decoder (the core only is decoded, never the lossless XLL
# extension), TrueHD / MLP, the AC3 encoder, the Matroska and MP4 readers, the MPEG-TS writer, the parsers and the
# bitstream filters that turn Matroska's length-prefixed H.264 / HEVC into the start-code form MPEG-TS carries.
COMPONENTS="--disable-everything --enable-decoder=dca,truehd,mlp --enable-encoder=ac3 --enable-demuxer=matroska,mov --enable-muxer=mpegts,adts \
  --enable-parser=dca,h264,hevc,ac3,aac,mlp --enable-bsf=h264_mp4toannexb,hevc_mp4toannexb,dca_core"
# The H.264 and HEVC decoders too, for seek previews (LGPL as the rest, no scaler). In every build, releases too (the
# owner's decision, 2026-11-13); SBD_PREVIEW=0 leaves them out, and a library without them simply has no previews.
PV=""; if [ "${SBD_PREVIEW:-1}" = 1 ]; then COMPONENTS="$COMPONENTS --enable-decoder=h264,hevc"; PV="-prev"; fi
# The picture subtitle decoders (PGS, VobSub, DVB), for the app's own drawing of a film's picture subtitles where the
# TV can't (the owner's ask, 2026-11-30): in every build; SBD_SUBS=0 leaves them out (no picture subtitles of our own).
SB=""; if [ "${SBD_SUBS:-1}" = 1 ]; then COMPONENTS="$COMPONENTS --enable-decoder=pgssub,dvdsub,dvbsub"; SB="-subs"; fi
COMMON="--disable-autodetect --enable-zlib --disable-shared --enable-static --enable-pic --disable-programs --disable-doc --disable-debug \
  --disable-network --disable-avdevice --disable-avfilter --disable-swscale --disable-postproc --enable-avcodec --enable-avformat \
  --enable-avutil --enable-swresample --disable-iconv"
case "$TARGET" in
  webos)
    ZT="-target arm-linux-gnueabi.${GLIBC:-$GLIBC_DEF} -mcpu=cortex_a9-neon -mfloat-abi=softfp"   # soft-float ABI like the app
    TC="$W/tc-webos"; mkdir -p "$TC"
    printf '#!/bin/sh\nexec "%s" cc %s "$@"\n' "$ZIG" "$ZT" > "$TC/cc"; printf '#!/bin/sh\nexec "%s" ar "$@"\n' "$ZIG" > "$TC/ar"; printf '#!/bin/sh\nexec "%s" ranlib "$@"\n' "$ZIG" > "$TC/ranlib"
    chmod 755 "$TC/cc" "$TC/ar" "$TC/ranlib"
    ARCH="--enable-cross-compile --arch=arm --target-os=linux --cc=$TC/cc --ar=$TC/ar --ranlib=$TC/ranlib --nm=nm"   # NEON assembly kept (softfp calling convention detected); --cpu is left out, this compiler names the cores its own way
    XC="-O2 -ffunction-sections -fdata-sections -idirafter $SDK/usr/include -ffile-prefix-map=$W=/ffmpeg -ffile-prefix-map=$HOME=/src"
    XL="-L$SDK/usr/lib"   # (the TV's own libz, as the app uses)
    OUT="$ROOT/build/webos/libsbdts.so" ;;
  mac)
    ARCH="--cc=cc"; XC="-O2 -ffile-prefix-map=$W=/ffmpeg -ffile-prefix-map=$HOME=/src"; XL=""; OUT="$ROOT/build/mac/libsbdts.dylib" ;;
  *) echo "unknown target $TARGET"; exit 1 ;;
esac
CONF="$COMMON $COMPONENTS $ARCH"
B="$B$PV"; P="$P$PV"; mkdir -p "$B"   # (each kind its own build folder: switching never rebuilds the other)
PSUM="$(shasum "$ROOT/tools/dts/ffmpeg-hevc-ps-order.patch" | cut -c1-12)"   # (the source change counts as the configuration: a new one builds FFmpeg again)
if [ ! -f "$P/lib/libavformat.a" ] || [ "$(cat "$B/.conf" 2>/dev/null)" != "$CONF $XC $PSUM ${ZT:-}" ]; then
  echo "== FFmpeg $VERSION ($TARGET)"
  (cd "$B" && "$SRC/configure" --prefix="$P" $CONF --extra-cflags="$XC" --extra-ldflags="$XL" >/dev/null \
    && { [ "$TARGET" != webos ] || sed -i '' 's/#define HAVE_SYSCTL 1/#define HAVE_SYSCTL 0/' config.h; } \
    && make -j"${FFMPEG_JOBS:-4}" >/dev/null && make install >/dev/null)   # (the compiler's newer libc headers make configure see a sysctl glibc 2.17 never had)
  echo "$CONF $XC $PSUM ${ZT:-}" > "$B/.conf"
fi
# the line a rebuild needs (local paths left out), kept beside the LGPL text
L="$ROOT/third_party/licenses"; mkdir -p "$L"
cp "$SRC/COPYING.LGPLv2.1" "$L/ffmpeg-LGPL-2.1.txt"
{ echo "FFmpeg $VERSION (LGPL 2.1 or later), linked statically into libsbdts, a shared library of its own: it can be rebuilt"
  echo "and replaced, or relinked against another FFmpeg built the same way. Source: https://ffmpeg.org/releases/ffmpeg-$VERSION.tar.xz"
  echo "SHA-256 $SHA256, with one change: tools/dts/ffmpeg-hevc-ps-order.patch (hevc_mp4toannexb, #131), applied by the build. The converter's own source and the build recipe: tools/build-ffmpeg.sh, tools/dts/sbdts.c."
  echo "Build it: tools/build-ffmpeg.sh webos (zig 0.17.0 and the webOS SDK in toolchain/, see tools/setup-toolchain.sh)."
  echo; echo "configure (the TV):"; echo "  $COMMON $COMPONENTS" | sed "s#$HOME#~#g"
  echo "  --enable-cross-compile --arch=arm --target-os=linux (zig cc -target arm-linux-gnueabi.${GLIBC:-$GLIBC_DEF} -mcpu=cortex_a9-neon -mfloat-abi=softfp), HAVE_SYSCTL 0"
} > "$L/ffmpeg-SOURCE.txt"
# The Dolby Vision step: tools/dovi (libdovi 3.3.2, MIT, pinned in Cargo.lock) as a static library, its licenses beside
# FFmpeg's. Rust's armv7-unknown-linux-gnueabi is the soft-float ABI the app uses, built for glibc 2.17; its unwinding
# symbols come from the TV's libgcc_s. Its source paths are rewritten (the build machine's folders never travel).
DOVI=""; NODOVI="-DSBD_NO_DOVI"
if [ $DOVI_ON = 1 ]; then
  case "$TARGET" in webos) RT=armv7-unknown-linux-gnueabi ;; mac) RT=$(rustc -vV | sed -n 's/^host: //p') ;; esac
  DV="$ORIGIN_BUILD/dovi"
  RUSTFLAGS="--remap-path-prefix=$HOME=/src --remap-path-prefix=$ROOT=/app" cargo build --manifest-path "$ROOT/tools/dovi/Cargo.toml" --locked --release --target "$RT" --target-dir "$DV/target" >/dev/null 2>&1 \
    || { echo "the Dolby Vision library didn't build (rustup target add $RT)"; exit 1; }
  DOVI="$DV/target/$RT/release/libsbdovi.a"
  mkdir -p "$L/dovi"
  cargo metadata --manifest-path "$ROOT/tools/dovi/Cargo.toml" --locked --format-version 1 --filter-platform "$RT" 2>/dev/null | python3 -c '
import json, pathlib, shutil, sys
out = pathlib.Path(sys.argv[1]); m = json.load(sys.stdin)
used = {n["id"] for n in m["resolve"]["nodes"]}
for p in m["packages"]:
    if p["id"] not in used or p["name"] == "sbdovi": continue
    root = pathlib.Path(p["manifest_path"]).parent
    for f in root.iterdir():
        if f.is_file() and f.name.upper().startswith(("LICENSE", "COPYING", "NOTICE")): shutil.copyfile(f, out / (p["name"] + "-" + p["version"] + "-" + f.name))
' "$L/dovi"
  echo "libdovi (dolby_vision 3.3.2, MIT, https://github.com/quietvoid/dovi_tool) and its dependencies, linked statically into libsbdts; their licenses are here. Exact versions: tools/dovi/Cargo.lock." > "$L/dovi/SOURCE.txt"
  NODOVI=""
fi
mkdir -p "$(dirname "$OUT")"
LIBS="$P/lib/libavformat.a $P/lib/libavcodec.a $P/lib/libswresample.a $P/lib/libavutil.a $DOVI"
if [ "$TARGET" = webos ]; then
  echo "{ global: sbd_get;${PV:+ sbd_prev_get;}${SB:+ sbd_sub_get;} local: *; };" > "$TC/exports.map"
  "$TC/cc" -std=c11 -O2 -fPIC -shared -fvisibility=hidden -D_GNU_SOURCE ${PV:+-DSBD_PREVIEW} ${SB:+-DSBD_SUBS} $NODOVI -I"$P/include" -I"$ROOT/src" -ffile-prefix-map=$W=/ffmpeg -ffile-prefix-map=$HOME=/src -ffile-prefix-map=$ROOT=/app \
    "$ROOT/tools/dts/sbdts.c" $LIBS "$SDK/usr/lib/libz.so" "$SDK/lib/libgcc_s.so.1" -Wl,--gc-sections -Wl,-T,"$ROOT/tools/webos-relocs.ld" -Wl,--version-script="$TC/exports.map" -Wl,--strip-all -Wl,-soname,libsbdts.so -lpthread -lm -o "$OUT"
  python3 "$ROOT/tools/relocs-check.py" "$OUT"   # (webOS 3 starts it only with them together)
else
  cc -std=c11 -O2 -shared -fvisibility=hidden -D_GNU_SOURCE ${PV:+-DSBD_PREVIEW} ${SB:+-DSBD_SUBS} $NODOVI -I"$P/include" -I"$ROOT/src" "$ROOT/tools/dts/sbdts.c" $LIBS -lz -Wl,-dead_strip -Wl,-install_name,@rpath/libsbdts.dylib -o "$OUT"   # (the install name: not the temporary link's path)
fi
ls -l "$OUT" | awk '{printf "%s  %.1f MB\n", $NF, $5/1048576}'
