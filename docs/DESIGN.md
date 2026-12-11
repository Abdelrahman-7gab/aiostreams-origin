# Design

A native AIOStreams client for LG webOS TVs (webOS 3 and later, ARMv7), built on
[stremio-origin](https://github.com/stremio-origin/webos): one C program, SDL2 + OpenGL ES 2 for drawing,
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
Since docs/FORK_PLAN.md the app is stremio-origin/webos (GPL-3.0) as is; AIOStreams is its only data source:
```
src/core/aio.*        the AIOStreams (Jellyfin API) client
src/core/aioaddon.*   a built-in addon at aio:// URLs: the server's views, items, streams as Stremio addon answers
src/core/aioid.*      AIOStreams ids <-> Stremio ids (tt..., tmdb:..., jf<hex>)
src/core/stremio.c    stremio-origin's account/library layer, rewired to the AIOStreams session
src/screens/login.c   sign-in: server address, Quick Connect or password, who's watching
everything else       stremio-origin's own code (screens, player, ui, platform)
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
TVs. The mockup in docs/mockup/ was the reference for the earlier own UI; the app now keeps stremio-origin's look.
