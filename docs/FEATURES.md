# Feature parity spec: official AIOStreams app (v2.39.0) → native webOS client

Source: `Viren070/AIOStreams` main (v2.39.0). Paths are relative to `packages/`; `W/` = `packages/web/src/`.
The web app is a Jellyfin-API client of the AIOStreams server, with extensions (`/AIOStreams/*`, `aiostreams` fields).
The TV app is the same web build, wrapped by `smart-tv/`. The tags below mark features a native client cannot easily match:
- **[BROWSER]**: needs a browser engine, or something we would have to write ourselves.
- **[SKIP]**: not relevant on webOS.

## 0. Common facts

**Auth header** (`W/lib/jellyfin/client.ts:157`):
- Format: `Authorization: MediaBrowser Client="AIOStreams webOS", Device="LG <model>", DeviceId="<stored id>", Version="<ver>", Token="<token>"`.
- Every query also carries `userId`.
- Stream URLs carry `ApiKey=<token>` in the query.

**Server info**:
- `GET /System/Info/Public` → `aiostreams.features{name:version}` (`W/lib/jellyfin/server-info.ts`).
- Other fields: `logo`, `configureUrl`, `pinSignIn`, `personal`, `css`, `parties`, `reports`, `version`.
- `stock` = there is no `aiostreams` block, i.e. a plain Jellyfin server.

**Feature flags**:

| Flag | What it gates |
|---|---|
| `configSignIn` | UUID/alias + password sign-in copy |
| `users` | `/AIOStreams/Users` profile picker |
| `history` | `/AIOStreams/Activity`, `/AIOStreams/History` |
| `playedUpTo` | `POST /AIOStreams/PlayedUpTo/{id}` |
| `dropped` | `POST /UserItems/{id}/Rating?Likes=false` |
| `refreshVersions` | Refresh button in the version list |
| `versions` | stable version ids, which the last-played version memory needs; binge groups |
| `genreRequired` | the library must be sent `GenreIds` |
| `fillers` | filler/recap episode marks |
| `parties` | watch-party relay |
| `clientHints` | lets the client send hints |

**Images** (`W/lib/artwork/urls.ts:66`):
- Path: `/Items/{id}/Images/{Primary|Thumb|Logo}` or `/Items/{id}/Images/Backdrop/0`.
- Query: `?tag=&maxWidth=&quality=90`. `maxWidth` is snapped to steps from 120 to 3840.
- Fallbacks: `SeriesPrimaryImageTag`, `ParentBackdropItemId`/`ParentBackdropImageTags`, `ParentLogoItemId`/`ParentLogoImageTag`, `ParentThumbItemId`.

**Watch state** (`W/lib/jellyfin/watch-state.ts`):

| Change | Request |
|---|---|
| Played | `POST` / `DELETE /UserPlayedItems/{id}` |
| Clear resume | `POST /UserItems/{id}/UserData {PlaybackPositionTicks:0}` |
| Favourite | `POST` / `DELETE /UserFavoriteItems/{id}` |
| Rating | `POST /UserItems/{id}/UserData {Rating}`; clear with `DELETE /UserItems/{id}/Rating` |

**Single-item lookup**:
- `GET /Items?userId&Ids={id}&Fields=AirTime,Chapters,ExternalUrls,Genres,Overview,People,PrimaryImageAspectRatio,ProductionLocations,ProviderIds,RemoteTrailers,Studios,Taglines,Trickplay`.
- Never use `/Items/{id}`: it makes the server run its addons (`W/lib/jellyfin/queries.ts:423`).

## 1. Remote and input (all screens)

**Key codes** (`W/lib/input/keys.ts:10`):

| Key | Code |
|---|---|
| Back | 461 |
| Play | 415 |
| Pause | 19 |
| Stop | 413 |
| Rewind | 412 |
| Fast-forward | 417 |
| Channel Up | 427 |
| Channel Down | 428 |
| Track Previous | 10232 |
| Track Next | 10233 |
| Play/Pause | 10252 |

- Digits 0-9 and the arrows are read as normal keys.
- The app maps **no colour keys** (403-406).

**Actions** (`W/lib/input/actions.ts`):
- Arrows move focus. OK selects.
- **Hold OK for 500 ms** opens the context menu (`nav.menu`). A press that nothing claims as a hold is replayed as a normal press on release (`W/lib/input/dispatch.ts:153`).
- Back, in order (`W/components/shell/input-setup.tsx:38`):
  1. Focus moves into the nav rail.
  2. A focused text field is blurred.
  3. History goes back one step.
  4. The app exits with `platformBack()`.

**Card context menu** (`W/components/media/item-menu.tsx:272`):
- Play/Resume, plus "Choose a version" or "Play straight away" (whichever Play does not do).
- Details, Go to show, Random episode.
- Mark watched / unwatched, Mark watched up to here.
- Remove from continue watching, Drop show.
- Add or remove favourite, Add to playlist, Play on another device, Download.

**Nav rail** (`W/components/shell/nav/tv-rail.tsx`, `W/components/shell/layout.tsx:222`):
- Order: You (account / switch profile), Home, Discover, Search, Favourites, Live TV (only if a `livetv` view exists and `liveTv=nav`), Calendar, Activity, Playlists (sheet), Watch together (sheet), Settings (at the bottom).
- Downloads is hidden on webOS.

## 2. Screens

### Sign-in / servers / who's watching
See §5.

### Home (`W/app/home/page.tsx`)

**Shows**:
- A **hero** at the top: 8 items per source, at most 10. Sources come from the `featured` setting; `auto` = the first movie and first series library.
- **Continue watching**: wide cards. It merges Resume and Next Up (`mergeNextUp`, default on), sorted by last watched or aired. A card shows a progress bar and "Xm left". Header button: Activity.
- **Next up**: a separate row only when the merge is off.
- **Live TV**: favourite channels, then recent ones.
- **Upcoming**: day badge. Its cards open the show, not the player.
- **One row per library** (`/UserViews`), keeping only CollectionType movies, tvshows, boxsets, mixed or none.

**Remote**:
- OK on a Continue card plays at once if `useStraightPlay` is true (auto-play setting, live item, or a remembered version); otherwise it opens the version list (§4.1).
- OK on other cards opens the item. Hold OK opens the menu.

**Endpoints** (`W/lib/jellyfin/queries.ts`):
- `GET /UserViews?userId`
- `GET /UserItems/Resume?userId&Limit=24&MediaTypes=Video`
- `GET /Shows/NextUp?userId&Limit=24&EnableResumable=false`
- `GET /Shows/Upcoming?userId&Limit=24`
- Library rows: `GET /Items?userId&ParentId={view}&IncludeItemTypes=Movie|Series|BoxSet|Movie,Series&Recursive=true&StartIndex&Limit` (first page 20, then 60; `EnableTotalRecordCount=true`). Stock servers add `SortBy=DateCreated,SortName&SortOrder=Descending`.
- A library flagged `aiostreams.genreRequired` first calls `GET /Genres?userId&ParentId` and sends `GenreIds` = the genre named "None", else the first genre.

### Discover (`W/app/discover/page.tsx`)

**Shows**:
- A catalog picker and kind tabs (Movies / Shows / Collections).
- A genre filter: pills or a searchable select.
- Status filter: All / Unwatched / In progress / Watched / Favourites → `Filters=IsUnplayed|IsResumable|IsPlayed|IsFavorite`.
- Sort (stock servers only, `W/components/media/sort-picker.tsx:8`): `SortName`, `DateCreated,SortName`, `PremiereDate,ProductionYear,SortName`, `CommunityRating,SortName` or `Runtime,SortName`. Name sorts ascending, the rest descending.
- A paged poster grid.
- The last catalog used is kept locally in `aiostreams-web-catalog`.

**Endpoints**:
- `/Items` with the same parameters as library rows, plus `GenreIds`, `Filters`, `SortBy`, `SortOrder`.
- `/Genres`.

### Search (`W/app/search/page.tsx`)

**Shows**:
- One field: "Movies, shows, people or a link".
- With no term: history of 12 terms per user, kept locally in `aiostreams-web-search-history:{userId}`.
- Suggestions, debounced 200 ms.
- Result rows: Movies and Shows (or one combined row if `combineSearch`), People, Channels. Stock servers also show Collections and Episodes.

**Remote**: OK on the field opens the webOS system keyboard. Enter searches.

**Endpoints**:
- `GET /Search/Hints?userId&SearchTerm&IncludeItemTypes=Movie,Series&Limit`
- `GET /Items?userId&SearchTerm&Recursive=true&IncludeItemTypes=<type>&Limit=48`. Needs at least 2 characters; debounced 400 ms.

### Item (`W/app/item/page.tsx`, `W/app/item/_components/*`)

**Shows**:
- Backdrop, with an optional muted-or-sound trailer [BROWSER, needs YouTube].
- Logo or title, then meta, tagline and overview.
- **Play / Resume button**: "Resume S1E2" or "Resume from 12:34". For a series the target is NextUp, for a movie the movie itself (`W/app/item/_components/header.tsx:178`).
- **Restart button**.
- Quick actions: Trailer, Random, Watched, Favourite, Rate (0-10 stars), Drop, Playlist, Play on, Download.
- Series: season tabs and an episode list or row. `openingSeason` = the first unplayed regular season.
- BoxSet: its parts.
- Cast & crew, Details, Similar.

**Remote**:
- **Hold OK on Play or Restart** opens the version list (`held:true`). If auto-play is off, the hold does the reverse and plays straight away (`W/features/versions/version-picker.tsx:306`).
- Up from the action row while a hero trailer plays opens it full screen.
- On the rating stars, the arrows change the value and OK sets it.

**Endpoints**:
- The single-item lookup (§0).
- `GET /Shows/{id}/Seasons?userId`
- `GET /Shows/{id}/Episodes?userId&SeasonId`
- `GET /Shows/NextUp?userId&SeriesId&Limit=1`
- `GET /Items/{id}/Similar?userId&Limit=20`
- Preload (§4.2): `POST /Items/{target}/PlaybackInfo`.

### Version list (`W/features/versions/version-list.tsx`, `version-picker.tsx`)

**Shows**: a modal list of `MediaSources`. Each row has:
- `source.Name` and `aiostreams.description` (multi-line, the addon's formatted text).
- Badges from the `versionBadges` setting, and a cached mark (`aiostreams.cached`).
- Notices: sources with `Type=Placeholder` are not playable; they are shown placed by `aiostreams.index`.

Controls: a quick-filter bar (`versionFilters`), a text filter, and "Search again" (only with the `refreshVersions` flag; sends `Refresh:true`). Hold on a row opens Download / Copy stream link.

**Endpoint**: `POST /Items/{id}/PlaybackInfo?userId&MediaSourceFields=Id,Type,Name,Path,RunTimeTicks,aiostreams`. Body (`W/lib/jellyfin/playback-info.ts:56`):
- `UserId`, `DeviceProfile`, `AllVersions:true`, `Fresh:true` (unless the cached list is wanted), `SkipSubtitles:true`.
- Optional: `EnableTorrents`, `EnableUsenet`, `EnableYouTube`, `EnableRequiredHttpHeaders`, `Refresh`.
- To play one version: add `MediaSourceId` and `MaxStreamingBitrate`, and drop `MediaSourceFields` to get the whole source.
- Use `aiostreams.id` as the version id: the first source carries the item id instead.

Timing:
- The list refetches on every open. A preloaded list is reused if it is less than 3 min old (`PRELOADED_MS`).
- A list with exactly one version plays it at once. If the list is expected to be quick, the app waits up to 350 ms before showing the dialog (`LIST_WAIT_MS`).
- An unaired episode asks first ("unaired-question").

### Person (`W/app/person/page.tsx`)

**Shows**: photo, born/died, overview, and a works grid with tabs (All / Movies / Shows).

**Endpoint**: `GET /Items?userId&PersonIds&IncludeItemTypes&Recursive=true&SortBy=PremiereDate,ProductionYear,SortName&SortOrder=Descending&StartIndex&Limit=60`.

### Favourites (`W/app/favourites/page.tsx`)

**Shows**: tabs All / Movies / Shows (plus Channels). Sort: added (default), name, released, rating. A random-pick button.

**Endpoints**:
- `GET /Items?Filters=IsFavorite&Recursive=true&IncludeItemTypes&SortBy&SortOrder`, paged.
- Channels: `GET /LiveTv/Channels?IsFavorite=true`.

### Activity / History (`W/app/history/page.tsx`, `W/lib/jellyfin/history.ts`)

**Shows**: a Now Playing row of sessions (OK on another device's session = remote control [phase 3]), totals, and history grouped by day.

With the `history` flag:
- `GET /AIOStreams/Activity` every 15 s.
- `GET /AIOStreams/History?userId&source=local&cursor`
- `POST /AIOStreams/History/Clear {userId,itemKeys?}`
- Export: `GET /AIOStreams/History/Export`.

Stock fallback:
- `GET /Sessions?ActiveWithinSeconds=960`
- `GET /Items?Filters=IsPlayed&SortBy=DatePlayed&SortOrder=Descending&Recursive=true&IncludeItemTypes=Movie,Episode&StartIndex&Limit=60&EnableTotalRecordCount=true`
- Totals use `Limit=0` queries.

### Calendar (`W/app/calendar/page.tsx`)

**Shows**: a month grid (2 items per day) or an agenda. OK on a day opens a dialog with that day's items.

**Endpoint**: `GET /Items?userId&IncludeItemTypes=Episode,Movie&Recursive=true&MinPremiereDate&MaxPremiereDate&SortBy=PremiereDate&Limit=500`.

### Live TV (`W/app/live-tv/page.tsx`, `W/features/live-tv/live-tv.ts`)

**Shows**:
- Groups: Favourites, Recent (30, kept locally), All, then genres (`view.aiostreams.groups`).
- A list view (TV default), or an EPG guide (needs `aiostreams.guide`) with a day picker.
- Reminders, kept locally.

**Remote**:
- Digits type a channel number.
- In list and guide: Up/Down move through channels, Left/Right move through time, PageUp/PageDown move a page, OK plays.
- In the guide, OK on a programme: on now = watch, future = set a reminder, past with `catchup` = play from its start.
- In the player, Channel Up/Down and Up/Down (with controls hidden) zap.

**Endpoints**:
- `GET /LiveTv/Channels?userId&StartIndex&Limit=100&IsFavorite&GenreIds&AddCurrentProgram=true&EnableTotalRecordCount=true`
- `GET /LiveTv/GuideInfo`
- `POST /LiveTv/Programs {UserId,ChannelIds[],MinEndDate,MaxStartDate,SortBy:["StartDate"],Fields:["Overview","Genres"]}` (6 h windows)
- Channel by number: `GET /Items?SearchTerm={n}&IncludeItemTypes=TvChannel&Recursive=true&Limit=1`
- Groups: `GET /Genres?ParentId={livetv view}`
- Live failure recovery: retry delays 0/1/3/5 s, 20 s outage limit (`W/lib/playback/live-recovery.ts`).

### Trailer (`W/app/trailer/page.tsx`, `W/lib/playback/trailers.ts`)
- Plays `item.RemoteTrailers[].Url` full screen, with Previous / Next.
- A non-YouTube URL plays directly.
- YouTube is resolved by the webOS luna service (`smart-tv/webos-service/service.js`, a CORS-free fetch proxy). Without that it falls back to an iframe.
- **[BROWSER]** for YouTube unless we resolve YouTube ourselves; direct URLs are fine.

### Link (`W/app/link/page.tsx`, `W/lib/playback/links.ts:83`)
- Plays a pasted info hash, `magnet:`, http(s) URL, YouTube link or NZB through the app's own engines. No server call.
- **[SKIP]** for torrent, usenet and magnet links: the app's local engine (desktop/Android only) plays those. http URLs are feasible.

### Servers (`W/app/servers/page.tsx`, `W/lib/jellyfin/servers.ts`)
- Saved servers with logo, name and status: signed in (`/Users/Me` answers), signed out (401) or unreachable.
- Add a server; per server: show on picker, Sign out (`POST /Sessions/Logout`), Remove.

### Not in the TV build, or out of scope
- Downloads: the host has no `downloads` on webOS. **[SKIP]**
- Shortcuts settings page: hidden on TV.
- Report dialog: `POST /AIOStreams/Reports`, shown on TV only if `server.reports`.

## 3. TV packaging (`smart-tv/`)
- One web build (`dist-standalone`) for webOS 23+ and Tizen 7+.
- `smart-tv/boot.js` shows "too old" below Chrome 94. That limit is why we go native: webOS 3+.
- `smart-tv/webos/appinfo.json`: id `io.github.viren070.aiostreams`, `resolution:1280x720`, `disableBackHistoryAPI:true`.
- `W/lib/tv.ts`: viewport fixed at 1280 CSS px. On a 1080p panel, 1 CSS px = 1.5 device px.
- webOS host (`W/lib/hosts/webos/index.ts`):
  - exit = `platformBack()`
  - `blockScreenSaver` while playing
  - device name "LG {modelName}"
- Luna service `luna://io.github.viren070.aiostreams.service/fetch` (subscribe):
  - Input: `{url,headers,method,body}`.
  - Follows up to 8 redirects and drops Authorization when the host changes. Timeout 20 s.
  - Streams back base64 pieces of 256 KB. It exists only to get past CORS for subtitles, fonts and YouTube.
  - We do not need it natively: libcurl has no CORS.
- Playback on LG is the page's `<video>` (the "browser" engine), which hands it to the TV's media pipeline. We use `com.webos.media` directly.

## 4. Playback behaviour

### 4.1 Play button logic (`W/features/versions/version-picker.tsx`)

**Straight play**: `useStraightPlay(item,startMs)` is true when any of these hold:
- `autoPlayFirst` is on.
- The item is live (TvChannel or Program).
- `startMs>0` and a version is remembered for the item.

`play()` then does this:
- `straight(item) !== held` → `playStraight`.
- `held` (and straight would be false) → open the list.
- Otherwise → `listOrPlay`: a single version plays, else the list shows.

**playStraight**:
- The version to play: the remembered one, matched by `findVersion` (`W/lib/playback/sources.ts:33`): same `Id`, else same `aiostreams.release` + `aiostreams.service`. Otherwise `sources[0]`, the first in the server's order.
- If no source is playable, the list opens.

**Resume returns to the last-played version**:
- Stored locally in `aiostreams-web-last-versions`, an LRU of 500 entries: `{id, release, service}` per itemId.
- Written when playback **starts** and the server has the `versions` flag (or the source has no `aiostreams` block) (`W/app/player/page.tsx:546`).
- Consulted only when resuming (`startMs>0`) or for live items.

**Player page fallback** (`W/app/player/page.tsx:270`):
- The named version is gone: use the last version's release match, else `sources[0]` if auto-play is on, else go to the version list.
- Live items keep their remembered version per channel.

**Hold Play to choose**: on item, Home and episode cards, Hold OK runs `play(...,{held:true})`. With auto-play on, this opens the list.

### 4.2 Find versions when a title opens (`preloadVersions`, default off)
- `usePreloadVersions(target)` prefetches `PlaybackInfo` for the item page's Play target (NextUp episode or movie) as the page opens.
- The data is kept for `PRELOADED_MS` = 3 min, and the version list reuses it within that window (`W/lib/jellyfin/playback-info.ts:183`).

### 4.3 Next-episode prompt (`W/features/player/next-episode.tsx`)

**What comes next**:
- `useAdjacentEpisodes`: `GET /Shows/{sid}/Episodes?userId&AdjacentTo={id}`. If any neighbour is skipped, the whole show is fetched.
- Fillers and recaps are skipped if the `fillers` flag is set and `skipFillers` / `skipRecaps` are on (both default true).
- Unaired episodes stop the search (`pickable`).
- Inside a playlist, the next playlist entry is used instead.

**When the prompt shows** (`promptAt`):
- `nextPrompt` (default `credits`).
  - `credits`: if there is an Outro segment ending in the last 10% and within 30 s of the end, show at its start.
  - Otherwise: `durationMs - nextLead*1000` (lead default **30 s**; options 15/30/45/60/90/120).
- `off` means no prompt.
- Videos shorter than 40 s get no prompt.
- Seeking back before the prompt re-arms it.

**Countdown**:
- `nextCountdown` (default **15 s**; options 5/10/15/30). It ticks every 250 ms while the prompt shows and playback is not paused.
- At 0 the next episode plays.
- With autoplay off, the card shows "Play now" without counting.
- The card takes focus as it appears. Back hides it ("Hide"). While it shows it stands in for the skip-credits button.

**Autoplay**:
- `EnableNextEpisodeAutoPlay` is a **Jellyfin user Configuration** field (server-side, `GET /Users/Me` → `.Configuration`; `POST /Users/Configuration?userId`). It is on unless `=== false`.
- At the end of the file with no prompt shown, the next episode plays anyway (`playOn`).
- An end-of-file more than 30 s before the duration counts as a failure, not the end (`EARLY_END_MS`, `W/lib/playback/use-player.ts:45`).

**Version carried on** (`carryOn`):
- First, the source with the same `aiostreams.bingeGroup`.
- Else the only source.
- Else `sources[0]` if `nextFallbackFirst` (default **true**).
- Else the version list for that episode opens.

**Pre-fetch**:
- The next episode's `PlaybackInfo` is fetched 2 min before the prompt (`LIST_LEAD_MS`).
- With autoplay on, the chosen version's full info is fetched at the prompt (or 30 s before the end if there is no prompt).

**Still watching**:
- `stillWatching` (default **3**; options 0=never, 2, 3, 4, 5, 8). This counts titles played on in a row with no input (`inputCount`).
- When the next one would reach N: pause and ask, instead of playing on.

**Moving on counts as watched**: moving on from past the prompt reports the stop at full duration (`finish()`).

### 4.4 Skip intro / recap / credits (`W/features/player/segments.ts`)

**Source**:
- `GET /MediaSegments/{itemId}` → `Items[{Type,StartTicks,EndTicks}]`, cached for 1 h.
- Merged with chapter-derived segments (`W/app/player/page.tsx:830`). For each kind, take the first source that has it.
  - Order when `chapterSkips` is on (default): chapter names → server → guessed.
  - Otherwise: server → chapters → guessed.

**Settings**: `segmentIntro`, `segmentRecap`, `segmentOutro`, `segmentPreview`, `segmentCommercial`. Each is `ask` (default), `skip` or `none`.

**Behaviour**:
- `ask`: a "Skip intro / Skip recap / Skip credits / Skip preview / Skip ad" button shows for 8 s from the segment's start, and again with the controls.
- `skip`: seek to the segment end, snapping within 1 s of a keyframe, and show the notice "Skipped intro". Each segment is skipped only once; seeking back into it offers the button instead.
- OK with the controls hidden presses the visible skip button (`W/features/player/keys.ts:196`).
- An Outro that ends the episode is covered by the next-episode card.

### 4.5 Chapters (`W/lib/playback/chapters.ts`)
- Chapters come from `item.Chapters` (asked for in Fields) and the file.
- **Chapter skips**:
  - Chapter titles are matched to kinds. Intro: `op|opening|… |main titles`. Outro: `ed|ending|end credits|credits|outro`. Recap: `recap|previously(on)`. Preview: `preview|next episode(preview)|next time`.
  - Named chapters longer than 180 s are ignored, except credits.
  - For episodes whose chapters are only numbered, an 85-110 s chapter in the first third is guessed as Intro, and one in the last third as Outro.
- **Chapter keys**: Channel Up/PageUp = next chapter, Channel Down/PageDown = previous. Within 3 s of a chapter's start, "previous" goes to the chapter before. A notice shows the chapter title.
- Chapter ticks are drawn on the seek bar.

### 4.6 Resume
- `startMs = UserData.PlaybackPositionTicks / 10000`.
- Episodes marked Played start at 0 when played on.
- The item page has a separate Restart button. Hold on Restart opens the version list.

### 4.7 Progress reporting (`W/lib/playback/reporter.ts`)
- On start: `POST /Sessions/Playing`.
- Every **10 s**: `POST /Sessions/Playing/Progress` with `EventName=TimeUpdate`. Also on Pause, Unpause, AudioTrackChange and SubtitleTrackChange.
- On end: `POST /Sessions/Playing/Stopped`.
- Body: `{ItemId, MediaSourceId, PlaySessionId, PositionTicks, RunTimeTicks, IsPaused, AudioStreamIndex, SubtitleStreamIndex, CanSeek:true, PlayMethod:'DirectPlay'|'Transcode', LiveStreamId}`.
- Ticks = ms × 10000.
- A stop that fails for lack of connection is queued locally (`aiostreams-web-pending-progress`). It is replayed later as `POST /UserItems/{id}/UserData {PlaybackPositionTicks,RunTimeTicks,LastPlayedDate}`.

### 4.8 Stream URL (`W/lib/playback/stream.ts`)
- If `source.Path` is http(s) and the server is not a stock one: play `Path` directly.
- Otherwise: `/Videos/{itemId}/stream?static=true&MediaSourceId=&ApiKey=`.
- Send `RequiredHttpHeaders`.
- A torrent or usenet source (`aiostreams.torrent` / `.usenet`) has the file inside the release picked with `POST /Items/{id}/ChooseFile {MediaSourceId, Files:[{Name,Size}]}` → `{Index}`. It plays through the app's own engine (desktop/Android) **[SKIP]**. Debrid (http) sources are fine.
- Trickplay thumbnails: `/Videos/{id}/Trickplay/{width}/{n}.jpg`, using `item.Trickplay`.

### 4.9 Version fallback (`W/lib/playback/failover.ts`; `failover.enabled` default true)
- A version that **had started** and then fails or stalls (buffering 15 s while playing, `STALL_MS`) is reopened **once** at the current position.
- After that, or if it never started: try the next versions in list order, skipping those that already failed for this item. The failed set is cleared when one plays.
- If none are left, show the error with "Try again".
- `failover.parallel` (1-3, default 1), `failover.stagger` (default 4 s) and `failover.grace` (default 2 s) start several versions at once. Native: start with sequential only.

### 4.10 Track selection (`W/lib/playback/track-picks.ts`, `W/lib/playback/show-tracks.ts`)

**Audio**:
- Take the first track in the user's `AudioLanguages` / `AudioLanguagePreference`. `OriginalLanguage` means the language of the server's `DefaultAudioStreamIndex`.
- Then prefer the source's default track if `PlayDefaultAudioTrack !== false`.
- Then apply the `AudioTypes` order (main / description / commentary).

**Subtitles**:
- `SubtitleMode`:
  - None = off.
  - OnlyForced = forced tracks only.
  - Default = the first track in the user's languages.
  - Always = always on, using a server (addon) subtitle if the file has none in that language.
  - Smart = like Always when the audio is not in the user's languages, otherwise forced only.
- `SubtitleTypes` ranks normal / sdh / forced / signs.

**Per-show memory**:
- Stored server-side in DisplayPreferences `aiostreams-web-tracks`: `CustomPrefs[seriesId|channelId] = "audioLang|subLang[:type]"` or `off`.
- Saved only when `Remember*Selections !== false` and the pick differs from what the settings would choose.

**Player keys**: `player.audio` cycles the audio tracks; `player.subtitles` toggles the last subtitle on or off. The options menu holds the full lists (`W/features/player/options.tsx`).

### 4.11 Subtitles
- External or addon subtitles come from `MediaStreams[].DeliveryUrl`. Their numbering continues after the file's own (`useLaterSubtitles` re-asks `PlaybackInfo` without `SkipSubtitles`).
- The web app converts them to VTT by rewriting `Stream.xxx` to `Stream.vtt` (`W/lib/subtitles/tracks.ts:80`).
- The web app draws subtitles itself: VTT/SRT cues, ASS through libass-wasm, PGS through a worker, and embedded tracks read out of MKV/MP4 with range requests (`W/lib/subtitles/*`).
- Style settings: §6 Subtitles.
- Native plan:
  - Fetch `Stream.srt` or `Stream.vtt` and draw it with our GL text.
  - Embedded text tracks: try the pipeline's own track selection.
  - ASS styling and PGS **[BROWSER-level effort]**: later, or plain text only.
  - Subtitle offset/sync: `W/features/player/subtitle-sync.tsx` (phase 2).

### 4.12 Player keys (`W/features/player/keys.ts`)

| Key | Effect |
|---|---|
| OK | play/pause with the controls hidden; press the skip button if it shows; focus Play if the controls show |
| Left / Right | seek by `seekStep` (default 10 s); held = scrub |
| Up / Down (TV) | show the controls, or zap channels when live |
| 0-9 | jump to n×10% (live: type a channel number) |
| Play / Pause / PlayPause | as named |
| Stop | leave the player |
| Rewind / Fast-forward | seek back / forward |
| Channel Up / Down | next / previous chapter (live: zap) |
| Track Next / Previous | next / previous episode |
| Hold OK | speed ×`holdRate` (default 2) while held |
| Back | hides the controls first, then leaves (`player.back`: stop / minimise) |

## 5. Sign-in flow (exact)

**1. Server address** (`W/app/servers/page.tsx:60`, `findServer` in `W/lib/jellyfin/servers.ts:175`):
- Text: "Add a server". Placeholder `https://aiostreams.example.com`. Button: Connect.
- Input normalisation:
  - `stremio://` becomes `https://`.
  - A missing scheme becomes `http://`.
  - A trailing `/web` or `/web/index.html` is stripped.
  - A Stremio manifest URL `/stremio/<a>/<b>[/v/x]/manifest.json` becomes `/jellyfin/<a>/<b>`.
- Probe `GET {base}/System/Info/Public` (10 s timeout) on the path. A bare host is tried as `/jellyfin` first, then the root.
- Success = JSON with `Id`. The base becomes the URL the server answered at, after redirects.
- The server is saved locally (`SavedServer{base,name,logo,lastUsed}`).
- Errors: "That is not a valid address." / "The address must start with http:// or https://." / "No server answered at that address."

**2. User list** (`SignInScreen`, `W/app/sign-in/page.tsx:497`):
- `GET /Users/Public` (errors → none) and `GET /QuickConnect/Enabled`.
- If users are listed, show a **user picker** with avatars (`/Users/{id}/Images/Primary?tag&maxWidth=256`).
  - Picking a user with no password signs in at once with an empty password.
  - Otherwise the password form opens for that user.
- Links: "Other profile" (typed name), "Quick Connect", "Change server".
- A `personal` server with one user skips the picker.

**3. Password** (`SignInPage`):
- `POST /Users/AuthenticateByName {Username, Pw}` → `{AccessToken, User, ServerId}`.
- Labels depend on the server:
  - `configSignIn` on: "UUID or alias" / "Password" ("User or UUID" / "PIN or password" when `pinSignIn`).
  - Plain Jellyfin: "User name" / "Password".
- If the error message is exactly `PIN required`: a PIN field appears (digits only, max 12), and the request is resent with `Pw = "<password>/<pin>"`.

**4. Quick Connect** (`QuickConnectPage`, `W/app/sign-in/page.tsx:397`):
- `POST /QuickConnect/Initiate` → `{Code, Secret}`. The code is shown large in mono with wide spacing.
- Poll `GET /QuickConnect/Connect?secret=` every **3 s** until `Authenticated`.
- Then `POST /Users/AuthenticateWithQuickConnect {Secret}`.
- An error while polling means "This code has expired." and offers a "New code" button.
- Help text mentions approving on the server's configure page (`configureUrl`).

**5. Who's watching** (`W/lib/jellyfin/session.tsx`):
- After authenticating: `GET /AIOStreams/Users` → `[{user, avatar, needs:'pin'|'password'|'password-pin'|null}]`. If it fails, adopt the signed-in user (stock server).
- Which user comes in:
  - Only one user, or the last user (`aiostreams-web-last-user:{base}`), with no secret needed and `askWho` off → switch to them directly.
  - Otherwise show the picker.
- Switching: `POST /AIOStreams/Token {UserId, Pw?}` with the current token → a new token. `password-pin` sends `<password>/<pin>`.
- Ask on open (`account.askWho`, default off): ask when the app opens, or when it returns after **30 min** away (`AWAY_MS`), unless the player is open.
- "Switch profile" in the rail marks the user as left (`aiostreams-web-left-user:{base}`); a PIN is then needed to come back.

**Stored locally**: credentials per base `{serverId, token, userId}`, the server list, the current server, and the device id (`aiostreams-web-device`).

**Sign out**: `POST /Sessions/Logout`, then forget the credentials.

**Unreachable server**: "Can’t reach the server", with Try again / Change server. The last user is kept.

## 6. Settings (defaults, storage)

**Storage**:
- **S** = server, per user: `GET`/`POST /DisplayPreferences/aiostreams-web?client=aiostreams-web&userId=`.
  - Body: `{Id,Client,CustomPrefs:{key:string}}`. The whole document is sent each time, with only non-default values plus `saved:"1"`. Booleans are `'1'`/`'0'`. Writes are debounced 500 ms.
  - An "everyone" document (`user.aiostreams.everyone`) supplies defaults (`W/lib/settings/store.ts`).
- **J** = Jellyfin user Configuration (`/Users/Me`, `POST /Users/Configuration?userId` with the full object).
- **D/L** = this device only.

Native: implement S and J for real; keep D/L in a local JSON file.

**Playback (`W/app/settings/playback.tsx`)**:

| Setting | Default | Store |
|---|---|---|
| Auto-play the first version | off | S `autoPlayFirst` |
| Find versions when a title opens | off | S `preloadVersions` |
| Quick filters | — | S `versionFilters` (JSON; edit-on-phone on TV) |
| Badges | — | S `versionBadges` (JSON; edit-on-phone on TV) |
| Next episode › Play automatically | on | **J `EnableNextEpisodeAutoPlay`** |
| Ask if still watching | 3 (0/2/3/4/5/8) | S `stillWatching` |
| Play the first version when none matches | on | S `nextFallbackFirst` |
| Show the prompt | credits (credits/end/off) | S `nextPrompt` |
| Before the end | 30 s | S `nextLead` |
| Countdown | 15 s | S `nextCountdown` |
| Skip filler / recap episodes | on / on | S `skipFillers`, `skipRecaps` (flag `fillers`) |
| Intros, Recaps, Credits, Previews, Ads | ask | S `segmentIntro`, `segmentRecap`, `segmentOutro`, `segmentPreview`, `segmentCommercial` |
| Skip by the file's chapters | on | S `chapterSkips` |
| Party messages / reactions / reaction set / speed sync | on / on / 👍😂😮😢❤️🔥 / on | S — phase 3 |

**Player**:

| Setting | Default | Store |
|---|---|---|
| Try the next version when one doesn't start | on | D |
| Versions starting at once | 1 | D |
| Start next after | 4 s | D |
| Wait for the one chosen | 2 s | D |
| Quality cap | Original (0) | D; only if the user may transcode |
| Back in the player | stop (or minimise) | D |
| Skip length | 10 s | D |
| Held speed | 2× | D |
| Show the time | on | D |
| Seek bar previews | on | D |
| Video fit | fit / crop / stretch | D |
| Play usenet versions | on | D |
| Play torrent versions | off | L; [SKIP] |

"Play versions in" (external players), engines, HDR, upscaling, mpv and the Android/desktop items are hidden on TV or are shell-only. **[SKIP]**

**Audio**:

| Setting | Store |
|---|---|
| Audio languages (ordered, incl. OriginalLanguage) | J `AudioLanguages` / `AudioLanguagePreference` |
| Play the version's default track first | J `PlayDefaultAudioTrack` (on) |
| Audio types | J `AudioTypes` (extension; only if present) |
| Remember picks per show | J `RememberAudioSelections` (on) |

Output, passthrough, dialogue boost and delay are shell-only. **[SKIP]**

**Subtitles**:

| Setting | Default | Store |
|---|---|---|
| Subtitle languages | — | J `SubtitleLanguages` / `SubtitleLanguagePreference` |
| Subtitles | Default | J `SubtitleMode` (Default/Always/Smart/OnlyForced/None) |
| Subtitle types | — | J `SubtitleTypes` |
| List only my languages | — | J `ListPreferredSubtitlesOnly` |
| Remember picks per show | on | J `RememberSubtitleSelections` |
| Size | normal (tiny…huge) | S `subtitleSize` |
| Font | default | S `subtitleFont` |
| Colour | #ffffff | S `subtitleColor` |
| Bold | off | S `subtitleBold` |
| Height | 0 % (-3…30) | S `subtitlePosition` |
| Outline | normal (none/thin/normal/thick) | S `subtitleOutline` |
| Shadow | off | S `subtitleShadow` |
| Outline colour | #000000 | S `subtitleOutlineColor` |
| Background colour | #000000 | S `subtitleBackgroundColor` |
| Background opacity | 0 | S `subtitleBackgroundOpacity` |
| Brightness over HDR | **80 % on TV** | D |
| Apply to styled subtitles | off | S `subtitleOverrideStyled` |

**Interface / Browsing**:

| Setting | Default | Store |
|---|---|---|
| App language | auto | S `language` |
| Time format | auto (12/24) | S `timeFormat` |
| Start on | home | D |
| TV navigation style | rail (or top) | D |
| Rail shape | docked | D |
| Rail page names | auto = shown while the rail has focus | D |
| Featured on home | auto (≤4 of resume, next-up, view:id; or none) | S `featured` |
| Hero | rotate (follow/corner) | S `heroMode` |
| Time on each title | 9 s | S `heroSeconds` |
| Merge continue watching and next up | on | S `mergeNextUp` |
| Live TV | home (nav/off) | S `liveTv` |
| Poster size | medium | S `posterSize` |
| Under posters | title,year | S `posterText` |
| Combine search results | off | S `combineSearch` |
| Card preview | on | D |
| Trailers on cards / hero / item | on (TV) | D; [BROWSER] for YouTube |
| Trailer sound | on (TV) | D |
| Episode layout | auto (row/list) | D |
| Blur unstarted episodes | off | S `blurSpoilers` |
| Mark unaired episodes | on | S `markUnaired` |

**Theme**:

| Setting | Default | Store |
|---|---|---|
| Accent / Background (presets, §7) | unset = stylesheet default | S `accentColor`, `backgroundColor` |
| Background from artwork | item, browse, other | S `artBackground` |
| Glass surface | frosted | D |
| Glass panels | off | D |

Server CSS, CSS items and custom CSS (S `serverCss`, `cssItems`, `customCss`) are **[BROWSER]**.

**Account / Cache / About**:
- Ask who's watching when the app opens: off (D).
- Quick Connect approve (`POST /QuickConnect/Authorize?code=`, checked with `/QuickConnect/Enabled`), Switch profile, Sign out, Server.
- Cache: enabled, keep 7 days, 500 MB (L).
- About: `/System/Info/Public`.

## 7. Visual style (to match in mockups)

Sources: `ui/theme.css`, `ui/src/utils/palette.ts`, `W/styles.css`, `W/components/media/*`.

**Scale**: layout at 1280×720 CSS px. On 1920×1080 everything ×1.5. 1rem = 16 CSS px = 24 device px. The values below are in CSS px.

**Colours** (dark mode always):

| Role | Value |
|---|---|
| Background | **#070707** |
| Accent (brand-500) | **#6152df** |
| Focus ring (brand-400) | **#9f92ff** |
| Brand-200 | #d4d0ff |
| Brand-600 | #5243cb |
| Brand-700 | #3f2eb2 |
| Text | #d1d1d1 (gray-200); headings and active items white |
| Secondary text | #cacaca |
| Muted | rgba(255,255,255,.4) |
| Surface | #0b0b0b |
| Card placeholder | #101010 |
| Subtle fill | rgba(255,255,255,.06) |
| Border | rgba(255,255,255,.1) |
| Inactive nav item | #8f8f8f |

Gray scale: 400 #8f8f8f, 500 #5a5a5a, 700 #363636, 800 #1c1c1c.

Theme presets (background / accent):

| Preset | Background | Accent |
|---|---|---|
| Default | #070707 | #6152df |
| Midnight | #000000 | #5649bb |
| Deep purple | #0a050d | #8659c9 |
| Desert | #090e11 | #c08b57 |
| Pink | #0f060c | #bb5889 |
| Sun | #0b0803 | #c17e21 |
| Crimson | #0c0d10 | #8c1d1d |
| Rainforest | #050d0c | #1d975a |
| Ocean | #050a0d | #1a72a8 |

**Fonts**:
- **Inter** 400/500/600/700 (`@fontsource/inter`). Fallback: system sans.
- Base size 16. Row title 20 semibold. Hero title (no logo) 48 bold. h1 36-48 extrabold, tracking tight.

**Cards** (`W/components/media/cards.tsx`, `W/components/media/media-row.tsx`):
- Poster: 2:3, **184 wide**, radius 8, ring white/5. Title 14 medium, year 12 muted, gap 8.
- Wide: 16:9, **320 wide**, radius 12. Title 16 semibold, subtitle 14 muted, meta at right 12.
- Wide card progress bar: 4 px, track black/60, fill #6152df.
- Watched check or unwatched count: brand-500 pill, top corner.
- Gap between cards 16. Rows stacked 40 apart. Row title 12 above the cards.
- Rows do not scroll natively: they glide when focus moves (250 ms; ease-out for a single press, `cubic-bezier(.5,0,.5,1)` while held). The page scroll follows.

**Focus**:
- Outline **3 px #9f92ff on TV**, offset 2 px (−2 inside rows and menus).
- The art inside the card frame zooms to **1.04** (wide 1.03), with a black/20 shade. 250 ms.
- Buttons: a focused player button fills white with a black icon.

**Rail**:
- Docked, 80 wide, with icons in 48-high round pills (icon 24).
- On focus the labels fade in (200 ms), the rail widens to 256, and a black gradient shade 576 wide appears behind it.
- Current page: bg white/10 + white text. Focused item: white text and an inset white/20 fill.

**Hero**:
- Height max(576, 53vh). Content at bottom-left, max 768 wide.
- Logo max 112 high. Meta 14 gray-200 with • separators. Overview 14 gray-300.
- Buttons are round, 40 high: Play = white with black text; More info = gray outline.
- Left and bottom fades into the background. Dots bottom-right. Rotates every 9 s.

**Backgrounds**:
- Art wash: the backdrop is blurred heavily and darkened to mean brightness 0.045, saturated ×1.5, darkened up to 30% toward the bottom. It crossfades over 600 ms (`W/lib/artwork/wash.ts`).
- Native: a downscaled blurred backdrop texture.

**Glass panels**: rgba(14,14,18,.55), border white/10, blur 24. Native: a semi-opaque panel without blur.

**Item page**:
- Poster 224 wide, radius 12. Logo max 128 high, or title 48 bold.
- Tagline italic gray-300. Overview 16 gray-300.
- Tags: border white/30, text 12.

**Player** (TV sizes):
- Controls 52 (3.25 rem), icon 30, title 20, time 18.
- Top gradient black/80 → transparent. Bottom gradient black/85 → black/40 → transparent. Fades 300 ms.
- Seek bar: 4 px (6 px when focused), track white/20, buffered white/30, **progress #9f92ff**, skip segments amber/60, chapter ticks 2 px black/70.
- Thumb 14 white (16 + white/40 ring when focused). Preview thumbnail 192 wide.

**Next-episode card**:
- Bottom-right, 320 wide, radius 12, bg #0b0b0b, border white/10. Slides in over 300 ms.
- 16:9 still, then a heading (12 uppercase muted), title (semibold, 2 lines) and subtitle (14).
- "Play in Ns" button: white outline, solid white when focused. A "Hide" button.
- Countdown bar 4 px: white over white/10.

**Sign-in card**:
- A centred card. Primary buttons white, round, full width.
- Quick Connect code: mono 36 semibold, letter spacing 0.3 em.

## 8. Phased plan

**Phase 1: watchable**
- Server address entry and probe (§5.1), user picker, password (incl. PIN retry), Quick Connect, who's watching (`/AIOStreams/Users`, `/AIOStreams/Token`).
- Credentials saved locally.
- Home: Continue watching (merged), library rows, simple static hero.
- Item page: Play/Resume, Restart, season tabs and episodes.
- Version list: name, description, cached mark, notices; Hold OK = list.
- Player on `com.webos.media`:
  - Stream URL rules (§4.8).
  - Auto-play first version and last-version memory (§4.1).
  - Resume, progress reporting (§4.7).
  - Next-episode prompt with lead, countdown, binge group / fallback-first, still-watching, and `EnableNextEpisodeAutoPlay` read from J.
  - Seek keys, Back.
- Settings read from S/J with the defaults in §6. No settings UI yet beyond the playback toggles.

**Phase 2: parity of everyday use**
- Skip intro/recap/credits (MediaSegments plus chapter-derived), chapter keys and seek-bar ticks.
- Failover (sequential), stall detection.
- Audio and subtitle selection per J prefs, plus per-show memory (`aiostreams-web-tracks`).
- External text subtitles drawn by us, with the S style settings.
- Preload versions.
- Search (keyboard and hints), Discover (filters, genres, sorts), Favourites, Person, Similar, Upcoming and Next Up rows, context menu (watched, favourite, remove-from-resume), Calendar.
- Settings screens for every S/J item in §6.
- Theme presets, art-wash background, trickplay thumbnails, rotating/following hero.
- Quick filters and badges (read-only, applied from S JSON).

**Phase 3: the rest**
- Live TV: channels, guide, zapping, catch-up; reminders.
- Activity/History (AIOStreams and stock).
- Playlists, Rate, Drop, Mark watched up to here, Random.
- Multi-server list, Quick Connect authorise, ask-who on return.
- Parallel failover; subtitle sync/offset; ASS/PGS rendering **[BROWSER-level effort]**; embedded subtitle extraction.
- Trailers (direct URLs only; YouTube needs our own resolver, **[BROWSER]** for the embed fallback).
- **Not feasible or not applicable**:
  - Watch together (WebRTC relay, crypto).
  - Remote control of other sessions (feasible later via `/Sessions/{id}/Playing/*`).
  - Custom/server/community CSS.
  - Downloads, torrent/usenet/magnet engines, external players, mpv/WebGPU options, PiP, Discord.
