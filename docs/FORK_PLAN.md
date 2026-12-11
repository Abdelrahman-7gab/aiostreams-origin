# Plan: stremio-origin as the app, AIOStreams as its only data source

User decision: keep stremio-origin "exactly as is in everything" (it is fast and complete); replace only sign-in
(our working Jellyfin Quick Connect / password / profiles) and the data source, and add AIOStreams'
"Auto-play the first version" setting. O = stremio-origin (refs clone), R = this repo.

## Core idea: a built-in "AIOStreams addon" at aio:// URLs
stremio-origin speaks the Stremio addon protocol in core/stremio.c and already has one pseudo-URL addon
(Trakt rows: `trakt:...` answered as {"metas":[...]}; stremio.c:383,398, traktrows.c). We add one more:
- `net.c:perform()` first line: `if (!strncmp(r->url,"aio:",4)) { r->status = aioaddon_serve(r->url,(char**)&r->body,&r->len); return; }`
  (covers net_get, net_get_timeout, net_get_first; JSON still parsed on the worker). Route aio://.../stream/ through
  the slow queue (aio_streams can take tens of seconds).
- `src/core/aioaddon.c/.h`: holds `AioSession AIO` (plat_data_dir()/aio.json) and `aioaddon_serve(url,&body,&len)`:
  - `aio://a/manifest.json` <- aio_views (+ aio_genres per view, or lazily): {id:"aiostreams.native", name:server_name,
    resources:[catalog,meta,stream,subtitles], types:[movie,series]}, no idPrefixes; one catalog per view (type from
    collection_type, extra genre (isRequired = genre_required) + skip) plus one search catalog per type.
  - `aio://a/catalog/<type>/<viewId>[/genre=..&skip=N].json` <- aio_view_items -> {metas:[{id,type,name,poster,background,logo,description,releaseInfo}]}
  - `.../catalog/<type>/search/search=q.json` <- aio_search; `.../catalog/<type>/similar/<sid>.json` <- aio_similar (similar.c:82 builds it).
  - `.../meta/<type>/<sid>.json` <- aio_item (+ aio_episodes(series, NULL) = all episodes) -> meta{..., imdb_id, runtime, genres,
    imdbRating, videos[{id, season, episode, title, released, thumbnail, overview, aioPlayed}]}; movies get aioPlayed, aioPos.
  - `.../stream/<type>/<vid>.json` <- aio_streams in AIOStreams' order, placeholders dropped -> {streams:[{name:title, title:description,
    url:aio_play_url(...), behaviorHints:{bingeGroup, filename:release, videoSize:size}}]}; side table url -> {jf item, source id,
    play session, release, service}.
  - `.../subtitles/...` <- aio_stream_detail(..., addon_subs=1), external tracks only.
- `src/core/aio_net.h`: NetResp/net_request/net_free as aio.c uses; implemented in O's net.c (~30 lines with curl:
  method, header slist, body, CURLINFO_EFFECTIVE_URL). tools/aio-cli keeps R's net_mac_cli.c. aio.c includes "core/aio_net.h".

## Ids: keep Stremio ids everywhere (src/core/aioid.c, used only by the translator)
AIOStreams Jellyfin ids are packed (server packages/core/src/jellyfin/ids.ts tryPack), 16 bytes: [0]=0xa1;
[1]=(kind<<4)|idtype (kind movie1 series2 season3 episode4 boxset5; idtype imdb1 tmdb2 tvdb3 kitsu4 mal5 anilist6 anidb7 simkl8);
[2] media type (movie1 series2 anime3 tv4); [3..8] numeric id 48-bit BE; [9..10] season BE (0xffff none); [11..12] episode.
- aioid_to_stremio(hex): imdb -> tt123 / tt123:1:2; tmdb -> tmdb:123; else jf<32hex> (no colon).
- aioid_to_jf(type, sid): in-memory table of every hex id seen first, else pack.
- Add char *imdb, *tmdb to AioItem from ProviderIds; set meta.imdb_id. Risk: anime media type (3 vs 2): test one anime title.

## stremio.c rewiring
sb_signed_in -> aio_signed_in(&AIO); sb_auth_key -> AIO.token; sb_user_id -> AIO.user_id; sb_user_email -> "user · server";
sb_logout -> aio_sign_out (job) + sb_forget_local (also deletes aio.json); sb_session_check treats aio 401 as gone;
sb_sync_addons -> store [{transportUrl:"aio://a/manifest.json", manifest}]. Keep sb_suggest (IMDb) and the Cinemeta rescue.

## Library, Continue Watching, watched, progress (server is the source of truth)
- sb_pull_library: job runs aio_continue_watching, aio_favourites (all pages), aio_prefs_get; rebuilds lib entries keyed by Stremio id
  (series key for episodes; state{timeOffset=position_ms, duration=runtime_ms, video_id, lastWatched}; Next Up -> timeOffset=1,duration=0
  (O's own "next episode from start" marker, stremio.c:874); missing -> timeOffset=0; removed/temp = !favourite). sync.c timing unchanged.
- Watched: meta videos[].aioPlayed -> state.watched bitfield via new lib_apply_played(id, meta) (uses ep_encode) from meta_publish.
- Writes: push_raw no-op; lib_toggle -> aio_set_favourite; lib_set_watched/lib_toggle_watched -> aio_set_played; lib_set_progress local only.
- Reports: aioplay_tick(url,state,pos,dur) / aioplay_end(pos,dur,ended) next to scrobble_player/scrobble_player_end (player.c ~2538,2765,2848):
  start on first play, progress every 10 s, pause/unpause, stop; detached thread; after stop aio_remember_version + sb_sync_soon(1).
  Port the logic from R's tag own-ui-phase1 src/screens/player.c.

## Sign-in (screens/login.c, keep its look, OSK and login_finish)
Port the step machine from R's tag own-ui-phase1 src/screens/signin.c (address -> Quick Connect (left half: big code, poll 3 s, renewal;
QR may encode <base>/web/) or password (right half; AIO_ERR_PIN -> PIN; aio_public_users picker) -> who's watching (aio_users /
aio_switch_user, faces like whos.c) -> aio_save -> login_finish (sb_sync_addons + sb_pull_library + prefs). Blocking aio_* calls in a
detached thread ending with net_file("", cb, ud) (main-thread hand-back, stremio.c:331). Settings acctS[]: "Switch profile" row.

## Autoplay (follow docs/FEATURES.md §4)
- best.c: best_on() reads autoPlayFirst; best_choose = first stream in answer order not in best_skip (no scoring, no speed test);
  remembered version tried first only when resuming. Hold OK on Play lists versions (detail.c:519 playHold) already exists.
- settings.c: playBase "Auto-play the first version" (autoPlayFirst, default false); remove autoBest speed-test hooks (ab_busy, on_speed,
  playFromHome gating, welcome speed-test step).
- core/aioprefs.c: pull CustomPrefs "aiostreams-web" autoPlayFirst -> store; EnableNextEpisodeAutoPlay -> bingeWatch/enableNextVideo;
  push on change (aio_custom_prefs_get+set, aio_prefs_set_bool).
- player.c ~1528: non-binge next-episode fallback = first in order (nextFallbackFirst).
- Resume with expired URLs: on resume refetch aio_streams and pick aio_find_version, else first.

## Remove or hide (guard UI entry points, don't delete code)
Trakt (settings.c:332; server already syncs Trakt), local Profiles + profcarry (settings.c:330), addon on/off page (331), update channel
(stub: none), crash relay (off without CRASH_URL), Ko-fi/support cards, P2P/USB/torrent rows, Stremio sync (push_raw).
Keep: cast/phone link, Live TV and notify (dormant), Taste, collections, reviews, parental guide, trailers (work with tt ids; TMDB-only
bits need a user key, O's existing no-key path).

## Repo and build
Replace R's src/ (except src/core/aio.*), third_party/, assets/, tests/, tools/ with O's; keep R's aio.*, tools/aio-cli.c, aio-cli.sh,
net_mac_cli.c, mock.json, docs/, LICENSE (AGPL-3.0), toolchain/, pkg/*.png. Add O's licence as third_party/licenses/stremio-origin-LICENSE.
Drop NOTICE-keys.md, tools/crashrelay, release.sh, homebrew bits.
tools/build.sh: ORIGIN_BUILD=${ORIGIN_BUILD:-$ROOT/toolchain}; ZIG=$ORIGIN_BUILD/zig/zig; SDK under toolchain/sdk/...;
MACSDL=$(brew --prefix sdl2) (fall back to sdl2-config --libs); APPID from pkg/appinfo.json; binary "aiostreams". Works without keys.env.
pkg/appinfo.json: id io.github.abdelrahman7gab.nativeaio, title AIOStreams, main aiostreams, R's icons; bgImage/imageForRecents via
tools/launcher_art.py. Assets: AIOStreams art for icon/logo/splash; empty whatsnew. package.sh: skip libsbengine; libsbdts optional later.
Branding: user-visible "Stremio" strings in i18n, login.c, welcome.c; User-Agent "AIOStreams-webOS/<ver>".

## Phases (each ends building and running on Mac preview and TV)
0. Transplant (one agent): everything in "Repo and build" + aio_net.h + net_request + aio.c include. Done: O runs under the new id/title,
   aio.c compiles in, aio-cli selftest passes.
1. (A) Addon translator: aioid, aioaddon, net.c guard, stremio.c account/addon functions, main.c, similar.c, aio.* ProviderIds; tests/aioid.
2. (B, parallel with 1) Sign-in: login.c, settings.c account rows.
3. (A) Library/progress/watched: stremio.c lib section, aioaddon.c aioplay_*, player.c report sites + fallback line.
4. (B) Autoplay and settings: best.c, aioprefs.c, settings.c rows + hiding, welcome.c.
5. (C, last) Cleanup: update.c, profcarry, support cards, i18n/branding, README, package art.
Ownership: A = stremio.c, net.c, main.c, player.c, aioaddon.c, aioid.c, aio.*; B = login.c, settings.c, best.c, aioprefs.c, welcome.c.

## Risks
Huge files with long lines (board.c, player.c, stremio.c): edit whole lines, never reformat. Store under new id starts empty (fine).
Unverified: subtitles resource without videoHash; sb_stream_addons/sb_streams_one with one addon; jf<hex> ids vs addons.c prefix matching.
