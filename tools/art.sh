#!/bin/bash
# tools/art.sh <AIOStreams branding dir>: the app's pictures from AIOStreams' logo (branding/PNG, white), with macOS sips:
# assets/logo.png, splashicon.png (white on transparent), icon.png, splashbg.jpg (black), pkg/bgImage.png, imageForRecents.png
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; P="${1:?branding dir}/PNG"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
s() { sips "$@" >/dev/null 2>&1; }
s -c 460 460 "$P/Logo-White-(No-BG).png" --out "$T/clear.png"   # the mark, a little room round it
s -c 460 460 "$P/Logo-White.png" --out "$T/black.png"
s -z 512 512 "$T/clear.png" --out "$ROOT/assets/logo.png"
s -z 400 400 "$T/clear.png" --out "$ROOT/assets/splashicon.png"
s -c 640 640 "$P/Logo-White.png" --out "$T/icon.png"; s -z 256 256 "$T/icon.png" --out "$ROOT/assets/icon.png"
python3 -I -c 'import sys,zlib,struct
c=lambda t,d: struct.pack(">I",len(d))+t+d+struct.pack(">I",zlib.crc32(t+d))
sys.stdout.buffer.write(b"\x89PNG\r\n\x1a\n"+c(b"IHDR",struct.pack(">IIBBBBB",960,540,8,2,0,0,0))+c(b"IDAT",zlib.compress(bytes(540*2881)))+c(b"IEND",b""))' > "$T/k.png"   # plain black
s -s format jpeg "$T/k.png" --out "$ROOT/assets/splashbg.jpg"
s -p 1080 1920 --padColor 000000 "$T/black.png" --out "$ROOT/pkg/bgImage.png"
s -z 250 250 "$T/clear.png" --out "$T/r.png"; s -p 350 400 "$T/r.png" --out "$ROOT/pkg/imageForRecents.png"
echo ok
