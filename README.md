# AIOStreams for LG webOS (unofficial)

A native app for LG webOS TVs, webOS 3 and later. It is the
[stremio-origin](https://github.com/stremio-origin/webos) TV app with one change: everything it shows comes
from **your own AIOStreams server** (its Jellyfin-compatible API). No Stremio account, no Stremio Origin services.

Unofficial. Not affiliated with AIOStreams, Stremio, Stremio Origin or LG. Work in progress.

## Install on your TV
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

## Keep Developer Mode on
Developer Mode only lasts a limited time (the Developer Mode app shows what is left). Open the Developer Mode
app now and then and press **Extend** while the TV is online. If it runs out, LG turns Developer Mode off at the
next restart and removes the apps you installed this way; you would then reinstall.

## Uninstall
From the TV's app list (hold OK on the app, then remove), or `ares-install --device tv -r io.github.abdelrahman7gab.nativeaio`.

## Build it yourself (Apple silicon Mac)
```sh
tools/setup-toolchain.sh   # zig and the webOS SDK into toolchain/ (~400 MB, once)
tools/build.sh mac --run   # Mac preview (needs Homebrew sdl2)
tools/build.sh webos       # the TV binary
tools/package.sh           # build/<id>_<version>_arm.ipk
tools/tv.sh run            # install, start and show the log (DEVICE=<your ares device name>)
```

## Known limits
- Needs an AIOStreams server you can reach from the TV, with its Jellyfin apps option on.
- Debrid and HTTP streams only: no torrent (P2P) engine.
- Some stremio-origin features are hidden or idle here: Trakt (your server syncs it), local profiles,
  the addon page, crash reports and Share logs, the support card.
- Updates: the app checks this project's GitHub releases; installing one needs the Homebrew Channel (rooted TVs),
  otherwise reinstall the new `.ipk` as above.

## Privacy
Your server address and sign-in token stay on the TV. The app talks to your AIOStreams server, plus the public
services stremio-origin already uses for pictures, trailers, ratings and subtitles (for example TMDB images,
Wikidata, IMDb, YouTube). It sends no crash reports or analytics.

## Licences and credits
This combined work is AGPL-3.0 ([LICENSE](LICENSE)); the parts from stremio-origin stay GPL-3.0 (GPLv3 §13 allows the combination).
- [stremio-origin/webos](https://github.com/stremio-origin/webos) (GPL-3.0): the app itself (almost all of `src/`,
  `assets/`, `tests/`, most of `tools/`). Licence in `third_party/licenses/stremio-origin-LICENSE`; per-file notices kept.
- [AIOStreams](https://github.com/Viren070/AIOStreams) by Viren070 (AGPL-3.0): the server this app uses, and its
  logo (from its `branding/` folder, unmodified) for the icon and start screen.
- [native-aio](https://github.com/thomasrtg/native-aio) by thomasrtg (AGPL-3.0): a native AIOStreams client for
  Samsung TVs, used as a reference.
- [openlgtv/buildroot-nc4](https://github.com/openlgtv/buildroot-nc4): the webOS SDK the build uses.
- Third-party libraries (details in `third_party/licenses/README.txt`): FreeType, HarfBuzz, FriBidi, libass, cJSON,
  stb, qrcodegen, libwebp, SDL2, micro-ecc (BSD-2-Clause), Brad Conte's crypto-algorithms (public domain),
  FFmpeg (LGPL-2.1, optional DTS converter), libdovi (MIT, optional), Lucide (ISC) and Phosphor (MIT) icons.
