#!/bin/bash
# Both webOS packages of a release, from one tree: the plain AIOStreams build and the Bundled IPTV build (docs/IPTV.md).
#   build/<id>_<version>_arm.ipk               (plain, as before)
#   build/<id>_<version>-bundled-iptv_arm.ipk  (Bundled IPTV: the same app id, it replaces the plain one on a TV)
# (tools/release-all.sh: these and the two Android TV APKs)
# Upload both to the same GitHub release: core/update.c makes each build take only its own file.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
P=$(IPTV=0 "$ROOT/tools/package.sh"); I=$(IPTV=1 "$ROOT/tools/package.sh")
shasum -a 256 "$P" "$I"
