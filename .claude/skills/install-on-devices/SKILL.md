---
name: install-on-devices
description: Install or update AIOStreams Origin or IPTV Origin on the owner's LG webOS TVs, Android TV boxes or Android phones, from a published GitHub release. Use when asked to install, update or check the apps on a TV, the Mi Box or a phone, or to find a device on the network.
---

# Install on devices

Always install from a published release and check SHA256SUMS first. Use the bundled-IPTV build of AIOStreams
Origin everywhere unless the owner asks otherwise.

| | AIOStreams Origin | IPTV Origin |
|---|---|---|
| Repo | Abdelrahman-7gab/aiostreams-origin | Abdelrahman-7gab/iptv-origin |
| LG file | `io.github.abdelrahman7gab.nativeaio_<v>-bundled-iptv_arm.ipk` | `io.github.abdelrahman7gab.iptvorigin_<v>_arm.ipk` |
| LG app id | `io.github.abdelrahman7gab.nativeaio` | `io.github.abdelrahman7gab.iptvorigin` |
| Android TV file | `aiostreams-bundled-iptv-androidtv_<v>.apk` | `iptv-origin-androidtv_<v>.apk` |
| Phone file | `aiostreams-bundled-iptv-android-phone_<v>-arm64-v8a.apk` | `iptv-origin-android-phone_<v>-arm64-v8a.apk` |

The newest release may be phone-only. For TV files, take the newest release that has them:
```sh
R=Abdelrahman-7gab/aiostreams-origin
for t in $(gh release list -R $R -L 30 --exclude-drafts --json tagName -q '.[].tagName'); do
  gh release view $t -R $R --json assets -q '.assets[].name' | grep -q '\.ipk$' && { echo $t; break; }; done
D=$(mktemp -d); gh release download <tag> -R $R -p '<file>' -p SHA256SUMS -D $D
(cd $D && grep " <file>\$" SHA256SUMS | shasum -a 256 -c -)
```

## Find a device
Addresses change. Scan the Mac's network for the right port:
```sh
NET=$(ipconfig getifaddr en0 | cut -d. -f1-3)
for i in $(seq 2 254); do (nc -z -G 1 $NET.$i 9922 >/dev/null 2>&1 && echo "LG dev mode: $NET.$i") & done; wait   # 5555 for adb
```
9922 = LG Developer Mode, 9991 = LG Key Server, 5555 = Android adb over Wi-Fi.

## LG webOS (Developer Mode, no root)
Tools: `npm i -g @webos-tools/cli` (ares-*). Owner side, on the TV: Developer Mode app installed, signed in with
the owner's LG account, Dev Mode on, **Key Server on, app left open on screen**.
1. `ares-setup-device --add lg-<ip-dashes> -i "{'host':'<ip>','port':'9922','username':'prisoner'}"`
2. Pairing needs the passphrase from the TV, typed by the owner: open a terminal tab for them running
   `ares-novacom --device lg-<ip-dashes> --getkey` and wait for them to say it's done. If port 9991 is closed, ask
   them to close and reopen the Developer Mode app.
3. `ares-install -d <device> <file.ipk>` for each app, then check the version:
   `ares-novacom -d <device> --run 'grep "\"version\"" /media/developer/apps/usr/palm/applications/<app id>/appinfo.json'`
4. TV model and webOS version: `ares-device -i -d <device>`.

Renewal token (owner asks to compare it with n8n): read
`/var/luna/preferences/devmode_enabled` with `ares-novacom --run`, pipe it to `pbcopy`, report only its length.

## Android TV / Google TV (adb)
Owner side: Developer options on, USB/Network debugging on.
1. `adb connect <ip>:5555`. The TV asks "Allow USB debugging?": owner ticks Always allow.
2. `adb -s <ip>:5555 install -r <file.apk>`. If it fails with `INSTALL_FAILED_VERIFICATION_FAILURE`, Play Protect
   was waiting on screen: ask the owner to retry and press Install anyway. Don't turn Play Protect off unasked.
3. Check: `adb -s <ip>:5555 shell dumpsys package <package> | grep versionName`.
4. `adb disconnect <ip>:5555` when done.
Without a computer: the Downloader app and the address in README ("Install on Android TV with Downloader").

## Android phone (Wireless debugging)
The owner opens Settings → Developer options → Wireless debugging and sends the IP address & port (it changes
each time; pair first with `adb pair <ip>:<pair-port>` and the code they read out if the phone is new to this Mac).
Then `adb connect <ip>:<port>` and install as above.

## Report
Finish with a table: device, app, version installed, and anything not tested.
