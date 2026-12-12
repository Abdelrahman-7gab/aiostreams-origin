# AIOStreams Origin: AIOStreams for LG webOS, Android TV and Android phones (unofficial)

> **Built on top of [stremio-origin](https://github.com/stremio-origin/webos)** (and, for phones, its
> [android-phone](https://github.com/stremio-origin/android-phone) app). This is stremio-origin's fast native
> TV app (its screens, player, seek previews, subtitles and speed), with your AIOStreams server as its data source.
> All credit for the app itself goes to the stremio-origin authors; see [Licences and credits](#licences-and-credits).

A native app for LG webOS TVs, Android TV / Google TV, and Android phones and tablets. It signs in to **your own AIOStreams server** (its Jellyfin-compatible API, with
Quick Connect, password and profiles) and shows your server's catalogs, titles, streams, Continue Watching, watched
marks and favourites. No Stremio account needed.

Unofficial. Not affiliated with AIOStreams, Stremio, Stremio Origin, LG or Google. Work in progress, tested so far on:
- two LG TVs (webOS TV 7, 2022 models);
- a Xiaomi Mi Box 4 (Android 9);
- a Samsung Galaxy S24 Ultra (Android 17), the phone app (64-bit file only so far).

## Download
Get the latest release from the [releases page](https://github.com/Abdelrahman-7gab/aiostreams-origin/releases),
then install it as below (a release may carry only some platforms: take the newest one that has your file). Each
platform has a plain and an IPTV file; pick one:

| File | What it is |
|---|---|
| `io.github.abdelrahman7gab.nativeaio_<version>_arm.ipk` | **AIOStreams** for LG webOS: the plain app |
| `io.github.abdelrahman7gab.nativeaio_<version>-bundled-iptv_arm.ipk` | **AIOStreams Origin IPTV** for LG webOS: the same app plus your IPTV provider ([below](#aiostreams--iptv-a-second-build)) |
| `aiostreams-androidtv_<version>.apk` | **AIOStreams** for Android TV / Google TV (64- and 32-bit in one file) |
| `aiostreams-bundled-iptv-androidtv_<version>.apk` | **AIOStreams Origin IPTV** for Android TV / Google TV |
| `aiostreams-android-phone_<version>-arm64-v8a.apk` | **AIOStreams** for Android phones and tablets (almost every phone from 2017 on) |
| `aiostreams-bundled-iptv-android-phone_<version>-arm64-v8a.apk` | **AIOStreams Origin IPTV** for phones and tablets |
| `...-armeabi-v7a.apk` | the same two for older 32-bit phones |

On each platform, the plain and IPTV builds share one app id: installing one replaces the other, and your AIOStreams
sign-in is kept. The Android TV files work on Android 5.0 and up (Google TV, Chromecast with Google TV, Mi Box,
Shield, Fire TV...).

The phone app is a separate app (`io.github.abdelrahman7gab.aiostreams.phone`) that can sit beside the TV app on the
same device; its plain and IPTV files replace each other. It needs Android 7.0 or newer.

## What's different from stremio-origin
- Sign-in is AIOStreams: your server address, then Quick Connect or user name and password (PIN), then who's watching.
- Home, Discover, Search, title pages, episodes and the stream list come from your AIOStreams server, in its order.
- Continue Watching, resume, watched marks and favourites sync with your server (and so with your other AIOStreams apps).
- Settings add AIOStreams' playback options, synced with your server: Auto-play the first version, next-episode prompt
  and countdown, "Are you still watching?", Find versions when a title opens. "Load previews before playing" is off,
  so films start at once.
- No Stremio services: title info, posters, trailers and subtitles come from your server (subtitles also from the file).
- Stremio-only parts are hidden: Trakt, local profiles, the addon page, torrents, support and update cards.
- The sign-in keyboard's Shift key gives the address symbols (`: / ? =` ...). You can leave out `https://`.
  ◀ ▶ keys move the cursor to fix a typo, and a keyboard key hands typing to the TV's own keyboard.
- The search keyboard has an Arabic layout (the عربي / ABC key), whatever the TV's keyboard languages are.
- On Android TV, every text field types with Android's own keyboard (Gboard), the Google TV / Google Home phone remote,
  voice or a USB/Bluetooth keyboard, like any Android app. Gboard's Done key acts as OK, and Back leaves the field.
  How it works: [docs/TEXT_INPUT.md](docs/TEXT_INPUT.md).

## AIOStreams + IPTV (a second build)
Each release also has an `..._<version>-bundled-iptv_arm.ipk` (and `aiostreams-bundled-iptv-androidtv_<version>.apk`). It is the same app with IPTV added: live TV, films and series
from your IPTV provider (Xtream Codes, or an M3U playlist URL). It has the same app id, so it replaces the plain app
(the TV shows it as "AIOStreams Origin IPTV"). Each build updates only to its own kind of package.

- **Setup on the TV:** install the `bundled-iptv` file, sign in to AIOStreams as usual, then Settings → IPTV. Pick the source,
  type the server, user name and password (or the playlist address), then **Save and test**. The page shows how many
  channels, films and series it found. The details are kept per TV: set them up on each TV once.
- **Updating:** installing a newer `bundled-iptv` file keeps both your AIOStreams sign-in and your IPTV details.
- **What you get:**
  - Home: a "Live now" band with the provider's channels, plus rows named "IPTV · Movies" and "IPTV · Series".
  - All channels: one tab per category.
  - Channel up/down zapping, with live failover between the HLS and TS streams.
  - Search results marked with an "IPTV" chip.
  - Title pages and the stream list that say "IPTV".
- **Why it works where IPTV addons fail:** the TV fetches the lists and streams itself, from your home connection.
  Providers that block cloud servers' IP addresses still work. The details stay on the TV, and nothing goes anywhere
  except your provider.
- **If nothing plays, or posters are blank:** most providers send their video over plain http (port 80). Some home
  connections catch all plain http; WE / TE Data in Egypt does this when a line has used its monthly quota, sending
  every http request to a notice page. The lists still load (the provider's own port is not caught), but no channel or
  film plays. Check your quota (`*414#` or the My WE app) and restart the router; opening `http://example.com` in a
  browser on the same Wi-Fi shows whether plain http works. A VPN on the router also gets around it.
- **Not yet:** the EPG link is saved but not used for a guide; no catch-up or timeshift.
- **Diagnosis:** launching the app with `{"iptvProbe":1}` (for example `ares-launch -d <tv> io.github.abdelrahman7gab.nativeaio -p '{"iptvProbe":1}'`)
  logs where a few channel, film and poster links lead, hop by hop, with kinds only (no addresses or logins).
- Design, limits and the mock provider: [docs/IPTV.md](docs/IPTV.md).

## Install on LG webOS
You need an LG account and the TV in Developer Mode:
1. On the TV, install **Developer Mode** from the LG Content Store, sign in with your LG account, turn
   **Dev Mode Status** on (the TV restarts), then turn **Key Server** on.
2. Get the `.ipk` file (the GitHub releases page, or build it yourself, below).

**Without a terminal:** use [webOS Dev Manager](https://github.com/webosbrew/dev-manager-desktop)
("Device Manager for webOS"): add the TV, type the passphrase shown in the Developer Mode app, then install the `.ipk`.

**With a terminal** (the [webOS CLI](https://webostv.developer.lge.com/develop/tools/cli-installation), `npm i -g @webos-tools/cli`):
```sh
ares-setup-device                 # add the TV: its IP, port 9922, user "prisoner"
ares-novacom --device tv --getkey # then type the 6-character passphrase from the Developer Mode app yourself
ares-install --device tv io.github.abdelrahman7gab.nativeaio_<version>_arm.ipk
```
Open **AIOStreams** from the TV's app list and sign in with your server address (Quick Connect or a password).

## Install on Android TV / Google TV
No developer mode or account needed: install the `.apk` like any app from outside the Play Store.

### Install on Android TV with Downloader
The easiest way: no computer, nothing to type but a number.

**Downloader code: `1561943`** (or `aftv.news/1561943` in any browser)

1. On the TV, install **Downloader** (by AFTVnews) from the Google Play Store or Amazon Appstore.
2. Allow it to install apps: Settings → Apps → Security & restrictions (Fire TV: Settings → My Fire TV →
   Developer options) → **Unknown sources** → turn on **Downloader**.
3. Open Downloader, type the code above in the address box and press **Go**. (Instead of the code you can type
   the full address: `https://github.com/Abdelrahman-7gab/aiostreams-origin/releases/latest/download/aiostreams-origin-androidtv.apk`)
4. When it finishes downloading, press **Install**, then **Open**. Downloader offers to delete the file afterwards:
   say yes.

The code always gets the newest Android TV version (the Bundled IPTV build). To update later, do the same again,
or use the app's own update notice. Want the plain build without IPTV? Download
`aiostreams-androidtv_<version>.apk` from the [releases page](https://github.com/Abdelrahman-7gab/aiostreams-origin/releases).

### Install on Android TV from a computer (adb)
With Android's platform tools:
1. On the TV, turn on Developer options (Settings → Device Preferences → About → press **Build** 7 times), then
   **USB debugging** or **Network debugging** in Developer options.
2. Run these, and allow the computer on the TV when it asks:
```sh
adb connect <tv-ip>:5555
adb install -r aiostreams-bundled-iptv-androidtv_<version>.apk
```
Open **AIOStreams Origin** from the TV's apps and sign in with your server address (Quick Connect or a password).
Updating: install the newer `.apk` the same way (`adb install -r` or Downloader); your sign-in and IPTV details stay.
Uninstall: Settings → Apps → AIOStreams Origin → Uninstall, or `adb uninstall io.github.abdelrahman7gab.aiostreams`.

## Install on an Android phone or tablet
1. On the phone, open this project's [releases page](https://github.com/Abdelrahman-7gab/aiostreams-origin/releases)
   and download `aiostreams-bundled-iptv-android-phone_<version>-arm64-v8a.apk` (or the plain one; `armeabi-v7a`
   only for old 32-bit phones).
2. Open the downloaded file. When Android asks, allow your browser or Files app to install unknown apps, then **Install**.
3. Open **AIOStreams Origin**, type your server's address, and sign in with Quick Connect (approve the code from a
   device already signed in to AIOStreams) or your user name and password, then pick a profile.

In the IPTV build, set up your provider in Settings → IPTV. Updating: install the newer file the same way; your
sign-in and IPTV details stay.

**Casting:** the cast button (bottom right) finds AIOStreams Origin on your LG or Android TV on the same Wi-Fi
(opening it if it's closed), pairs once with a 4-digit code shown on the TV, then plays there with the phone as the
remote. The torrent and download engines aren't included yet.

## Keep Developer Mode on (LG)
Developer Mode only lasts a limited time (the Developer Mode app shows what is left). Open the Developer Mode
app now and then and press **Extend** while the TV is online. If it runs out, LG turns Developer Mode off at the
next restart and removes the apps you installed this way; you would then reinstall.

## Uninstall (LG)
From the TV's app list (hold OK on the app, then remove), or `ares-install --device tv -r io.github.abdelrahman7gab.nativeaio`.

## Build it yourself (Apple silicon Mac)
```sh
tools/setup-toolchain.sh   # zig and the webOS SDK into toolchain/ (~400 MB, once)
tools/build.sh mac --run   # Mac preview (needs Homebrew sdl2)
tools/build.sh webos       # the TV binary
tools/package.sh           # build/<id>_<version>_arm.ipk
IPTV=1 tools/build.sh webos && IPTV=1 tools/package.sh   # the Bundled IPTV build: build/<id>_<version>-bundled-iptv_arm.ipk
tools/package-both.sh      # both webOS packages for a release, with their SHA-256
tools/tv.sh run            # install, start and show the log (DEVICE=<your ares device name>)
```

### Android TV
Needs the Android SDK with an NDK (`ANDROID_HOME`, default `~/Library/Android/sdk`), a JDK 17-23 (`JAVA_HOME`) and
Gradle 8.9+ on the `PATH` (`brew install gradle`). Gradle fetches the Android build plugin, Media3 and any missing SDK
platform on the first build.
```sh
tools/androidtv/build-deps.sh arm64-v8a      # SDL2, curl and mbedTLS with the NDK, into build/atv-<abi>/deps (once per ABI;
tools/androidtv/build-deps.sh armeabi-v7a    #   fetches their source archives into ~/origin-build/src and checks their SHA-256)
tools/build.sh atv-arm64 && tools/build.sh atv-armv7   # build/atv-<abi>/libmain.so (IPTV=1: build/atv-<abi>-iptv)
tools/androidtv/apk.sh release               # build/apk/aiostreams-androidtv_<version>.apk, both ABIs in one APK
IPTV=1 tools/build.sh atv-arm64 && IPTV=1 tools/build.sh atv-armv7 && IPTV=1 tools/androidtv/apk.sh release
                                             # build/apk/aiostreams-bundled-iptv-androidtv_<version>.apk
```
The release key is made on the first `apk.sh release` in `~/origin-build/android/keys/` (`tv.jks` and `tv.properties`
with its password; `ATV_KEYS=` for another folder). Keep both safe and out of the repo: every later update has to be
signed with the same key. `apk.sh debug` signs with the SDK's debug key instead.

### Phones and tablets
Same Android tools as Android TV, plus `build/atv-<abi>/deps` from `build-deps.sh` above. The phone build needs a
checkout path without spaces.
```sh
tools/phone/build.sh mac                     # a Mac preview (Homebrew SDL2): build/phone-mac/stremioorigin-phone
tools/phone/build.sh arm64-v8a && tools/phone/build.sh armeabi-v7a   # build/phone-<abi>/libmain.so (IPTV=1: -iptv)
tools/phone/apk.sh release                   # build/apk-phone/aiostreams-android-phone_<version>-<abi>.apk, one per ABI
```
It signs with the same key as Android TV (`~/origin-build/android/keys/tv.properties`).

### Everything for a release
```sh
tools/release-all.sh       # every package (webOS, Android TV, phone) in build/release-<version>/, with SHA256SUMS
tools/tv-link.sh v<version> # after publishing ANY release (phone-only too): attaches aiostreams-origin-androidtv.apk, the Downloader link
```

## Working on another machine
Everything an agent needs travels with this repo: `CLAUDE.md` (the rules) and `.claude/skills/` (install on
devices, release). On a new Mac:
1. Clone this repo (and `iptv-origin`, and the `AIOStreams` fork if you'll change the server). Sign in to GitHub
   with `gh auth login`.
2. Install the tools: `npm i -g @webos-tools/cli` (LG), `brew install android-platform-tools` (adb), and for
   building, the toolchains under "Build it yourself".
3. Copy `~/origin-build/android/keys/` from the old Mac. It holds the Android signing key; without it, updates
   won't install over the apps already on your devices. Never commit it.
4. Pair each LG TV again (Key Server on, type the passphrase), and allow the new Mac on each Android device.
5. Open Claude Code in this folder and ask, for example, "install the latest version on the TV" or "release
   the phone fix".

## Known limits
- Needs an AIOStreams server you can reach from the TV, with its Jellyfin apps option on.
- Debrid and HTTP streams only: no torrent (P2P) engine.
- Some stremio-origin features are hidden or idle here: Trakt (your server syncs it), local profiles,
  the addon page, crash reports and Share logs, the support card, the first-start tour.
- Updates on LG: the app checks this project's GitHub releases. Installing an update needs the Homebrew Channel (rooted
  TVs); otherwise reinstall the new `.ipk` as above.
- Updates on Android TV: the app checks the same releases. If it doesn't offer the update, install the new `.apk` as
  above.
- Android TV: tested on one device so far (Mi Box 4). Not yet tested on a device: the phone-remote keyboard, voice
  typing, paste, and typing in Search.

## Privacy
Your server address and sign-in token stay on the TV. The app talks to your AIOStreams server, plus a few public
services for pictures, trailers and ratings (TMDB images, Wikidata, IMDb, YouTube). It uses no Stremio or
stremio-origin service, and sends no crash reports, logs or analytics.
The IPTV build also talks to the IPTV provider you set up, and only from the TV. Its details are saved only on the TV,
and are never written to logs.

## Licences and credits
This combined work is AGPL-3.0 ([LICENSE](LICENSE)); the parts from stremio-origin stay GPL-3.0 (GPLv3 §13 allows the combination).
- [stremio-origin/webos](https://github.com/stremio-origin/webos) (GPL-3.0): the app itself (almost all of `src/`,
  `assets/`, `tests/`, most of `tools/`). Licence in `third_party/licenses/stremio-origin-LICENSE`; per-file notices kept.
- [stremio-origin/android-phone](https://github.com/stremio-origin/android-phone) (GPL-3.0): the phone and tablet
  app (`src/phone/`, `android-phone/`, `tools/phone/`), merged with this fork's changes.
- [AIOStreams](https://github.com/Viren070/AIOStreams) by Viren070 (AGPL-3.0): the server this app uses, and its
  logo (from its `branding/` folder, unmodified) for the icon and start screen.
- [native-aio](https://github.com/thomasrtg/native-aio) by thomasrtg (AGPL-3.0): a native AIOStreams client for
  Samsung TVs, used as a reference.
- [IPTV-Stremio-Addon](https://github.com/Abdelrahman-7gab/IPTV-Stremio-Addon) and its upstream
  [Inside4ndroid/IPTV-Stremio-Addon](https://github.com/Inside4ndroid/IPTV-Stremio-Addon) (MIT): the concept and
  provider handling (Xtream Codes, M3U) that the IPTV build's on-TV addon (`src/core/iptvaddon.c`) ports to C.
- [openlgtv/buildroot-nc4](https://github.com/openlgtv/buildroot-nc4): the webOS SDK the build uses.
- Third-party libraries (details in `third_party/licenses/README.txt`): FreeType, HarfBuzz, FriBidi, libass, cJSON,
  stb, qrcodegen, libwebp, SDL2, libVLC for Android (LGPL-2.1, the phone app's player), micro-ecc (BSD-2-Clause), Brad Conte's crypto-algorithms (public domain),
  FFmpeg (LGPL-2.1, optional DTS converter), libdovi (MIT, optional), Lucide (ISC) and Phosphor (MIT) icons.
