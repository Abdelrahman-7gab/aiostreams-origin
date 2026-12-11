# Design

A native AIOStreams client for LG webOS TVs (webOS 3 and later, ARMv7), built the way
[stremio-origin](https://github.com/stremio-origin/webos) is: one C program, SDL2 + OpenGL ES 2 for drawing,
the TV's own media pipeline (`com.webos.media`) for video. No browser engine, so the TV's browser age does
not matter (the official AIOStreams TV app needs Chrome 94+).

## What it talks to
The user's AIOStreams server, through its Jellyfin-compatible API ("Jellyfin apps" in the AIOStreams
configuration), the same API the official apps and [native-aio](https://github.com/thomasrtg/native-aio) use.
We do not reimplement the server.
Built against **AIOStreams v2.39.0** (released 2026-12-09; main at 3c17e08), following the official app
(`packages/web`, which is also the official TV app) where it differs from native-aio.

- Sign-in: Quick Connect (`/QuickConnect/Initiate`, poll `/QuickConnect/Connect?secret=`, then
  `/Users/AuthenticateWithQuickConnect`) or user name + password (`/Users/AuthenticateByName`).
  The token and server address are kept only on the TV, in the app's data folder.
- Home: `/UserViews` (one row per catalog) and `/Items?ParentId=...` for each row.
- Detail: `/Items/{id}`, for series `/Shows/{id}/Seasons` and `/Shows/{id}/Episodes`.
- Streams: `/Items/{id}/PlaybackInfo` (MediaSources = the stream list).
- Play: `/Videos/{id}/stream?static=true&MediaSourceId=...` (the server redirects to the real link),
  progress reported to `/Sessions/Playing*`.

## Layout
```
src/main.c            the loop: events, screens, drawing
src/platform/         per-device code; webos/ is adapted from stremio-origin (GPL-3.0), mac/ is a preview
src/core/net.*        HTTP (the TV's own libcurl, opened at run time) and the background job queue
src/core/aio.*        the AIOStreams (Jellyfin API) client
src/ui/               drawing: GL quads, text (stb_truetype), images (stb_image)
src/screens/          login, home, detail, streams, player
third_party/          cJSON, stb (with their licences)
assets/               font and icons, copied into the package
pkg/appinfo.json      the webOS app description
tools/                setup-toolchain.sh, build.sh (mac | webos), package.sh (.ipk), tv.sh (install/launch/log)
```

## Remote
Arrows move focus, OK selects, Back goes back (and exits from Home), Play/Pause toggles in the player,
left/right seek 10 s while the controls show.

## Scope
The target is feature parity with the official AIOStreams app, built in phases (full list in FEATURES.md):
1. Sign-in (Quick Connect, password), Home, title page, versions list, player, resume, and the official
   autoplay: "Auto-play the first version" (Play starts the first version, resuming returns to the version you
   were watching, holding OK on Play lists versions) and next-episode autoplay with countdown and
   "still watching?".
2. Search, Discover, Favourites, History, person pages, skip intro/recap/credits, audio and subtitle tracks,
   settings.
3. Calendar, Live TV, trailers, and the rest of FEATURES.md.

## Look
A 10-foot UI matching the official app's dark look (black and grey, white focus ring and progress, the
AIOStreams logo on the splash, sign-in and Home), its type (Inter), drawn with plain GL (rounded rectangles,
gradients, images, a soft glow for focus, fades and scale animations; no blur), so it stays smooth on budget
TVs. The mockup in docs/mockup/ is the reference.
