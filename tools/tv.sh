#!/bin/bash
# The TV in developer mode through the ares CLI (@webos-tools/cli), device "oldlg" unless DEVICE says otherwise:
#   tools/tv.sh install          install build/<id>_<version>_arm.ipk (tools/package.sh first if missing)
#   tools/tv.sh launch [json]    start the app, e.g. tools/tv.sh launch '{"play":"https://.../video.mp4"}'
#   tools/tv.sh close            close it
#   tools/tv.sh log              print the app's log (/tmp/<id>.log, else the kept one: <data folder>/applog.log)
#   tools/tv.sh run [seconds]    package, install, launch, wait (default 10 s), print the log
# Pairing the TV (ares-setup-device, the passphrase) is done by hand, never here.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; DEVICE="${DEVICE:-oldlg}"
APPID=$(sed -n 's/.*"id": *"\([^"]*\)".*/\1/p' "$ROOT/pkg/appinfo.json")
VERSION=$(sed -n 's/.*"version": *"\([^"]*\)".*/\1/p' "$ROOT/pkg/appinfo.json")
IPK="$ROOT/build/${APPID}_${VERSION}_arm.ipk"
install() { [ -f "$IPK" ] || "$ROOT/tools/package.sh" >/dev/null; ares-install -d "$DEVICE" "$IPK"; }
launch() { if [ -n "${1:-}" ]; then ares-launch -d "$DEVICE" "$APPID" -p "$1"; else ares-launch -d "$DEVICE" "$APPID"; fi; }
log() { ares-novacom -d "$DEVICE" --run "cat /tmp/$APPID.log /tmp/$APPID.*.log 2>/dev/null || cat /media/developer/apps/usr/palm/data/$APPID/applog.log /media/developer/.$APPID/applog.log /media/internal/.$APPID/applog.log /media/developer/apps/usr/palm/applications/$APPID/data/applog.log /tmp/$APPID/applog.log 2>/dev/null; true" | tail -"${LINES:-80}"; }
case "${1:-}" in
  install) install ;;
  launch) launch "${2:-}" ;;
  close) ares-launch -d "$DEVICE" --close "$APPID" ;;
  log) log ;;
  run) "$ROOT/tools/package.sh" >/dev/null; install; launch "${3:-}"; sleep "${2:-10}"; log ;;
  *) sed -n '2,8p' "$0"; exit 1 ;;
esac
