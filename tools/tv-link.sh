#!/usr/bin/env bash
# tv-link.sh TAG: attaches the newest Android TV (Bundled IPTV) APK to release TAG
# as aiostreams-origin-androidtv.apk, a name with no version, so
# releases/latest/download/aiostreams-origin-androidtv.apk (the Downloader code)
# always works. Run it after every release, phone-only ones too.
# The in-app updater ignores this name (it looks for <prefix>_<version>).
set -euo pipefail
TAG=${1:?usage: tools/tv-link.sh TAG}
R=Abdelrahman-7gab/aiostreams-origin F=aiostreams-origin-androidtv.apk
T=$(mktemp -d); trap 'rm -rf "${T:?}"' EXIT
src=""
for t in $(gh release list -R $R --limit 50 --exclude-drafts --exclude-pre-releases --json tagName --jq '.[].tagName'); do
  a=$(gh release view "$t" -R $R --json assets --jq '[.assets[].name|select(startswith("aiostreams-bundled-iptv-androidtv_"))][0] // empty')
  [ -n "$a" ] && { src="$t $a"; break; }
done
[ -n "$src" ] || { echo "no Android TV APK in any release"; exit 1; }
set -- $src; echo "using $2 from $1"
gh release download "$1" -R $R -p "$2" -D "$T"; cp "$T/$2" "$T/$F"
gh release download "$TAG" -R $R -p SHA256SUMS -D "$T/s" 2>/dev/null || mkdir -p "$T/s"
{ grep -v " $F\$" "$T/s/SHA256SUMS" 2>/dev/null || true; (cd "$T" && shasum -a 256 "$F"); } > "$T/SHA256SUMS"
gh release upload "$TAG" -R $R --clobber "$T/$F" "$T/SHA256SUMS"
echo "attached $F to $TAG"
