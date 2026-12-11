#!/bin/bash
# Both packages of a release, from one tree: the plain AIOStreams build and the AIOStreams + IPTV build (docs/IPTV.md).
#   build/<id>_<version>_arm.ipk       (plain, as before)
#   build/<id>_<version>-iptv_arm.ipk  (IPTV: the same app id, it replaces the plain one on a TV)
# Upload both to the same GitHub release: core/update.c makes each build take only its own file.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
P=$(IPTV=0 "$ROOT/tools/package.sh"); I=$(IPTV=1 "$ROOT/tools/package.sh")
shasum -a 256 "$P" "$I"
