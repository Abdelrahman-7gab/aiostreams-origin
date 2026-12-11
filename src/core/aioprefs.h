/* The AIOStreams settings this app shares with the user's other AIOStreams apps (docs/FEATURES.md §6): kept in the
   local store under their own keys, pulled from the server when a user signs in (or the app starts signed in), and
   pushed back when one changes here. Only values changed on this TV are pushed: the server's other settings, and the
   app's own defaults, are never written over.
   - S (DisplayPreferences "aiostreams-web"): autoPlayFirst, preloadVersions, nextFallbackFirst, nextPrompt, nextLead,
     nextCountdown, stillWatching, segmentOutro; segmentIntro/segmentRecap <-> skipIntro (skip/ask/none <-> auto/show/off)
   - J (Jellyfin user configuration): EnableNextEpisodeAutoPlay <-> bingeWatch (+ enableNextVideo),
     AudioLanguagePreference <-> defaultAudioTrack ("OriginalLanguage" <-> "orig"),
     SubtitleLanguagePreference / SubtitleMode <-> subsLang ("" = None) and subsMode ("forced" = OnlyForced) */
#ifndef AIOPREFS_H
#define AIOPREFS_H
void aioprefs_tick(void);  /* once a frame (core/best.c best_tick): pulls for a new user, pushes changes 1 s after the last */
void aioprefs_pull(void);  /* pull again now (a sign-in, a profile switch) */
#endif
