/* Settings (FEATURES.md 6; sections and wording from Viren070/AIOStreams packages/web/src/app/settings/*.tsx):
   sections down the left, the section's rows on the right. Each row says where it is kept: S = the server's
   aiostreams-web document (sset_set), J = the user's Jellyfin configuration (prefs_set_*), D = this TV (dset_set).
   Left/Right (or OK) changes a choice, OK flips a switch. Only options that mean something on a TV are listed. */
#include "screens/app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *label, *help; char store; const char *key, *opts, *dflt; } Row;
/* store: S/J/D, A = an action (key names it), I = information (key names it). opts "value=Label|...", NULL = a switch ("1"/"0") */
#define LANGS "eng=English|fre=French|spa=Spanish|ger=German|ita=Italian|por=Portuguese|dut=Dutch|swe=Swedish|nor=Norwegian|dan=Danish|fin=Finnish|pol=Polish|rus=Russian|tur=Turkish|ara=Arabic|heb=Hebrew|hin=Hindi|jpn=Japanese|kor=Korean|chi=Chinese"
#define SEG "ask=Ask|skip=Skip|none=Don't skip"
#define COLOURS "#ffffff=White|#ffff00=Yellow|#00ffff=Cyan|#00ff00=Green|#ff00ff=Magenta|#000000=Black"
static const Row R_PLAYBACK[] = {
  { "Auto-play the first version", "Play starts the first version; hold OK on Play to choose.", 'S', "autoPlayFirst", NULL, "0" },
  { "Find versions when a title opens", "Ask the addons as soon as a title's page opens.", 'S', "preloadVersions", NULL, "0" },
  { "Next episode: play automatically", "When the countdown ends.", 'J', "EnableNextEpisodeAutoPlay", NULL, "1" },
  { "Show the next-episode prompt", "At the credits, at the very end, or not at all.", 'S', "nextPrompt", "credits=At the credits|end=At the end|off=Off", "credits" },
  { "Before the end", "When there are no credits to go by.", 'S', "nextLead", "15=15 s|30=30 s|45=45 s|60=1 min|90=1 min 30 s|120=2 min", "30" },
  { "Countdown", NULL, 'S', "nextCountdown", "5=5 s|10=10 s|15=15 s|30=30 s", "15" },
  { "Play the first version when none matches", "For the next episode.", 'S', "nextFallbackFirst", NULL, "1" },
  { "Ask if still watching", "After this many episodes without a key press.", 'S', "stillWatching", "0=Never|2=2 episodes|3=3 episodes|4=4 episodes|5=5 episodes|8=8 episodes", "3" },
  { "Skip filler episodes", NULL, 'S', "skipFillers", NULL, "1" },
  { "Skip recap episodes", NULL, 'S', "skipRecaps", NULL, "1" },
  { "Intros", NULL, 'S', "segmentIntro", SEG, "ask" },
  { "Recaps", NULL, 'S', "segmentRecap", SEG, "ask" },
  { "Credits", NULL, 'S', "segmentOutro", SEG, "ask" },
  { "Previews", NULL, 'S', "segmentPreview", SEG, "ask" },
  { "Ads", NULL, 'S', "segmentCommercial", SEG, "ask" },
  { "Skip by the file's chapters", "When the server has no segments, go by chapter names.", 'S', "chapterSkips", NULL, "1" },
  { NULL } };
static const Row R_PLAYER[] = {
  { "Try the next version when one doesn't start", NULL, 'D', "tryNextVersion", NULL, "1" },
  { "Versions starting at once", NULL, 'D', "versionsAtOnce", "1=1|2=2|3=3", "1" },
  { "Start the next after", NULL, 'D', "startNextAfter", "2=2 s|4=4 s|6=6 s|10=10 s", "4" },
  { "Wait for the one chosen", NULL, 'D', "waitChosen", "0=No|2=2 s|4=4 s", "2" },
  { "Back in the player", NULL, 'D', "playerBack", "stop=Stops playback|minimise=Minimises", "stop" },
  { "Skip length", "Left and Right while playing.", 'D', "seekStep", "5=5 s|10=10 s|15=15 s|30=30 s", "10" },
  { "Held speed", "While a seek key is held.", 'D', "holdRate", "1.5=1.5\xc3\x97|2=2\xc3\x97|3=3\xc3\x97|4=4\xc3\x97", "2" },
  { "Show the time", NULL, 'D', "clock", NULL, "1" },
  { "Seek bar previews", NULL, 'D', "thumbnails", NULL, "1" },
  { "Video fit", NULL, 'D', "videoFit", "fit=Fit|crop=Crop|stretch=Stretch", "fit" },
  { "Play usenet versions", NULL, 'D', "playUsenet", NULL, "1" },
  { NULL } };
static const Row R_AUDIO[] = {
  { "Audio language", "The track picked first.", 'J', "AudioLanguagePreference", "=Any|OriginalLanguage=Original language|" LANGS, "" },
  { "Play the version's default track first", NULL, 'J', "PlayDefaultAudioTrack", NULL, "1" },
  { "Remember picks per show", NULL, 'J', "RememberAudioSelections", NULL, "1" },
  { NULL } };
static const Row R_SUBS[] = {
  { "Subtitles", NULL, 'J', "SubtitleMode", "Default=Default|Always=Always|Smart=Smart|OnlyForced=Only forced|None=None", "Default" },
  { "Subtitle language", NULL, 'J', "SubtitleLanguagePreference", "=Any|" LANGS, "" },
  { "Remember picks per show", NULL, 'J', "RememberSubtitleSelections", NULL, "1" },
  { "Size", NULL, 'S', "subtitleSize", "tiny=Tiny|small=Small|normal=Normal|large=Large|huge=Huge", "normal" },
  { "Font", NULL, 'S', "subtitleFont", "default=Default|sans-serif=Sans serif|serif=Serif|monospace=Monospace|casual=Casual|cursive=Cursive", "default" },
  { "Colour", NULL, 'S', "subtitleColor", COLOURS, "#ffffff" },
  { "Bold", NULL, 'S', "subtitleBold", NULL, "0" },
  { "Height", "Up from the bottom, in % of the picture.", 'S', "subtitlePosition", "-3=-3 %|0=0 %|5=5 %|10=10 %|15=15 %|20=20 %|30=30 %", "0" },
  { "Outline", NULL, 'S', "subtitleOutline", "none=None|thin=Thin|normal=Normal|thick=Thick", "normal" },
  { "Shadow", NULL, 'S', "subtitleShadow", NULL, "0" },
  { "Outline colour", NULL, 'S', "subtitleOutlineColor", COLOURS, "#000000" },
  { "Background colour", NULL, 'S', "subtitleBackgroundColor", COLOURS, "#000000" },
  { "Background opacity", NULL, 'S', "subtitleBackgroundOpacity", "0=Off|25=25 %|50=50 %|75=75 %|100=Solid", "0" },
  { "Brightness over HDR", "On this TV.", 'D', "hdrBrightness", "50=50 %|65=65 %|80=80 %|100=100 %", "80" },
  { "Apply to styled subtitles", "Use these over the file's own styles.", 'S', "subtitleOverrideStyled", NULL, "0" },
  { NULL } };
static const Row R_BROWSING[] = {
  { "Merge continue watching and next up", NULL, 'S', "mergeNextUp", NULL, "1" },
  { "Under posters", NULL, 'S', "posterText", "title,year=Title and year|title=Title|none=Nothing", "title,year" },
  { "Blur unstarted episodes", "Hide the pictures and summaries of episodes you haven't seen.", 'S', "blurSpoilers", NULL, "0" },
  { "Mark unaired episodes", NULL, 'S', "markUnaired", NULL, "1" },
  { "Ask who's watching when the app opens", NULL, 'D', "askProfile", NULL, "0" },
  { NULL } };
static const Row R_ACCOUNT[] = {
  { "Profile", NULL, 'I', "user", NULL, NULL },
  { "Server", NULL, 'I', "server", NULL, NULL },
  { "Switch profile", NULL, 'A', "switch", NULL, NULL },
  { "Sign out", NULL, 'A', "signout", NULL, NULL },
  { NULL } };
static const Row R_ABOUT[] = {
  { "App", NULL, 'I', "app", NULL, NULL },
  { "Server", NULL, 'I', "serverVersion", NULL, NULL },
  { NULL } };
static const struct { const char *name; const Row *rows; } SECS[] = {
  { "Playback", R_PLAYBACK }, { "Player", R_PLAYER }, { "Audio", R_AUDIO }, { "Subtitles", R_SUBS },
  { "Browsing", R_BROWSING }, { "Account", R_ACCOUNT }, { "About", R_ABOUT } };
#define NSEC (int)(sizeof SECS / sizeof *SECS)

static struct { int sec, row, inRows; float sy, secF[NSEC], rowF[24], knob[24]; } T;
static int nrows(void) { int n = 0; while (SECS[T.sec].rows[n].label) n++; return n; }

/* ---------- values ---------- */
static const char *j_get(const char *k, char *b, size_t n) {
  int v = -1; const char *s = NULL;
  if (!strcmp(k, "EnableNextEpisodeAutoPlay")) v = PREFS.next_episode_autoplay; else if (!strcmp(k, "PlayDefaultAudioTrack")) v = PREFS.play_default_audio;
  else if (!strcmp(k, "RememberAudioSelections")) v = PREFS.remember_audio; else if (!strcmp(k, "RememberSubtitleSelections")) v = PREFS.remember_subtitles;
  else if (!strcmp(k, "AudioLanguagePreference")) s = PREFS.audio_language; else if (!strcmp(k, "SubtitleLanguagePreference")) s = PREFS.subtitle_language;
  else if (!strcmp(k, "SubtitleMode")) s = PREFS.subtitle_mode[0] ? PREFS.subtitle_mode : "Default";
  if (s) return s; snprintf(b, n, "%d", v > 0); return b;
}
static void j_put(const char *k, const char *val) {
  int on = !strcmp(val, "1");
  if (!strcmp(k, "EnableNextEpisodeAutoPlay")) PREFS.next_episode_autoplay = on; else if (!strcmp(k, "PlayDefaultAudioTrack")) PREFS.play_default_audio = on;
  else if (!strcmp(k, "RememberAudioSelections")) PREFS.remember_audio = on; else if (!strcmp(k, "RememberSubtitleSelections")) PREFS.remember_subtitles = on;
  else if (!strcmp(k, "AudioLanguagePreference")) snprintf(PREFS.audio_language, sizeof PREFS.audio_language, "%s", val);
  else if (!strcmp(k, "SubtitleLanguagePreference")) snprintf(PREFS.subtitle_language, sizeof PREFS.subtitle_language, "%s", val);
  else if (!strcmp(k, "SubtitleMode")) snprintf(PREFS.subtitle_mode, sizeof PREFS.subtitle_mode, "%s", val);
  if (strstr(k, "Preference") || !strcmp(k, "SubtitleMode")) prefs_set_string(k, val); else prefs_set_bool(k, on);
}
static const char *value(const Row *r, char *b, size_t n) {
  if (r->store == 'S') return sset_get(r->key, r->dflt);
  if (r->store == 'D') return dset_get(r->key, r->dflt);
  if (r->store == 'J') return j_get(r->key, b, n);
  if (!strcmp(r->key, "user")) return S.user_name[0] ? S.user_name : "?";
  if (!strcmp(r->key, "server") || !strcmp(r->key, "serverVersion")) return S.server_name[0] ? S.server_name : "AIOStreams";
  if (!strcmp(r->key, "app")) return "AIOStreams for webOS " APP_VERSION;
  return "";
}
/* the option list as (value, label) at index i; returns the count */
static int opt(const char *opts, int i, char *v, size_t vn, char *l, size_t ln) {
  int k = 0; for (const char *p = opts; *p; k++) { const char *end = strchr(p, '|'); if (!end) end = p + strlen(p);
    const char *eq = memchr(p, '=', (size_t)(end - p));
    if (k == i && eq) { snprintf(v, vn, "%.*s", (int)(eq - p), p); snprintf(l, ln, "%.*s", (int)(end - eq - 1), eq + 1); }
    p = *end ? end + 1 : end; }
  return k;
}
static int opt_index(const Row *r, const char *cur) { char v[64], l[64]; int n = opt(r->opts, 0, v, sizeof v, l, sizeof l);
  for (int i = 0; i < n; i++) { opt(r->opts, i, v, sizeof v, l, sizeof l); if (!strcmp(v, cur)) return i; } return -1; }
static void put(const Row *r, const char *val) {
  if (r->store == 'S') sset_set(r->key, val, r->dflt); else if (r->store == 'D') dset_set(r->key, val, r->dflt); else if (r->store == 'J') j_put(r->key, val);
  fprintf(stderr, "[settings] %s = %s (%c)\n", r->key, val, r->store);
}

/* ---------- actions ---------- */
static void logout_work(void *ud) { aio_sign_out(ud); }
static void logout_done(void *ud) { memset(ud, 0, sizeof(AioSession)); free(ud); }
static void sign_out(void) { /* the token ends on the server in the background; here it is forgotten at once */
  AioSession *c = malloc(sizeof *c); *c = S; net_job(logout_work, logout_done, c);
  memset(S.token, 0, sizeof S.token); S.user_id[0] = S.user_name[0] = 0; app_save_session(); prefs_loaded = 0;
  fprintf(stderr, "[settings] signed out\n"); signin_open();
}
static void change(int dir) {
  const Row *r = &SECS[T.sec].rows[T.row]; char b[64], v[64], l[64];
  if (r->store == 'A') { if (dir) return; if (!strcmp(r->key, "signout")) sign_out(); else profiles_open(); return; }
  if (r->store == 'I') return;
  const char *cur = value(r, b, sizeof b);
  if (!r->opts) { put(r, strcmp(cur, "1") ? "1" : "0"); return; }
  int n = opt(r->opts, 0, v, sizeof v, l, sizeof l), i = opt_index(r, cur);
  i = i < 0 ? 0 : (i + (dir < 0 ? n - 1 : 1)) % n; opt(r->opts, i, v, sizeof v, l, sizeof l); put(r, v);
}

void settings_open(void) { memset(&T, 0, sizeof T); screen_push(&settingsScreen); }
static void pt_sec(int i, int b) { T.inRows = 0; if (T.sec != i) { T.sec = i; T.row = 0; T.sy = 0; } }
static void pt_row(int i, int b) { T.inRows = 1; T.row = i; }
static void key(int k) {
  int n = nrows();
  if (!T.inRows) {
    if (k == K_BACK) screen_pop();
    else if (k == K_UP && T.sec > 0) { T.sec--; T.row = 0; T.sy = 0; } else if (k == K_DOWN && T.sec < NSEC - 1) { T.sec++; T.row = 0; T.sy = 0; }
    else if (k == K_RIGHT || k == K_OK) T.inRows = 1;
    return; }
  const Row *r = &SECS[T.sec].rows[T.row];
  if (k == K_BACK) T.inRows = 0;
  else if (k == K_UP && T.row > 0) T.row--; else if (k == K_DOWN && T.row < n - 1) T.row++;
  else if (k == K_OK) change(0);
  else if ((k == K_LEFT || k == K_RIGHT) && r->opts) change(k == K_LEFT ? -1 : 1);
  else if (k == K_LEFT) T.inRows = 0;
}

/* ---------- drawing ---------- */
#define ROW_H 104.0f
static void draw_row(const Row *r, int i, float x, float y, float w) {
  int f = T.inRows && T.row == i; anim_fade(&T.rowF[i], f, 16); float z = T.rowF[i]; char b[64], v[64], l[64];
  int isSwitch = (r->store == 'S' || r->store == 'D' || r->store == 'J') && !r->opts;
  gfx_push_xform(x + w / 2, y + ROW_H / 2, 1 + 0.015f * z, 0, 0);
  gfx_rrect(x, y, w, ROW_H - 12, 18, col_mix(RGBA(255, 255, 255, 8), RGBA(255, 255, 255, 20), z));
  if (z > 0.01f) gfx_rrect_outline(x, y, w, ROW_H - 12, 18, 4, col_alpha(C_WHITE, z));
  float tx = x + 32, ty = r->help ? y + 12 : y + 27, vw = 420;
  tdraw_fit(r->label, tx, ty, 28, 36, 1, r->store == 'A' && !strcmp(r->key, "signout") ? C_RED : C_WHITE, w - vw - 80);
  if (r->help) tdraw_fit(r->help, tx, ty + 42, 21, 28, 0, C_MUTED, w - vw - 80);
  const char *cur = value(r, b, sizeof b);
  if (isSwitch) { anim_fade(&T.knob[i], !strcmp(cur, "1"), 14); float sx = x + w - 36 - 96, sy = y + (ROW_H - 12 - 52) / 2;
    gfx_rrect(sx, sy, 96, 52, 26, col_mix(RGBA(255, 255, 255, 51), C_WHITE, T.knob[i])); gfx_rrect(sx + 6 + 44 * T.knob[i], sy + 6, 40, 40, 20, col_mix(C_WHITE, C_BLACK, T.knob[i])); }
  else if (r->opts) { int at = opt_index(r, cur); if (at >= 0) opt(r->opts, at, v, sizeof v, l, sizeof l); else snprintf(l, sizeof l, "%s", cur);
    float lw = text_width(l, 26, 1), rx = x + w - 36;
    if (f) icon(IC_CHEV, rx - 28, y + 32, 28, C_WHITE);
    tdraw(l, rx - 40 - lw, y + 27, 26, 36, 1, f ? C_WHITE : C_MUTED_HI);
    if (r->opts[0] == '#') { unsigned c = (unsigned)strtoul(v + 1, NULL, 16); gfx_rrect(rx - 40 - lw - 52, y + 30, 34, 34, 17, RGB(c >> 16, (c >> 8) & 255, c & 255)); gfx_rrect_outline(rx - 40 - lw - 52, y + 30, 34, 34, 17, 2, C_LINE); } }
  else if (r->store == 'I') tdraw_fit(cur, x + w - 36 - vw, y + 27, 26, 36, 0, C_MUTED_HI, vw);
  gfx_pop_xform(); hit_add(x, y, w, ROW_H - 12, pt_row, i, 0);
}
static void draw(void) {
  gfx_rect(0, 0, UI_W, UI_H, C_BG);
  page_head("Settings");
  float sx = SAFE_X, sy = 260, sw = 340;
  for (int i = 0; i < NSEC; i++) { int sel = T.sec == i, f = sel && !T.inRows; anim_fade(&T.secF[i], f, 16); float y = sy + i * 76;
    if (sel || T.secF[i] > 0.01f) gfx_rrect(sx - 20, y, sw, 64, 32, sel ? col_mix(RGBA(255, 255, 255, 30), C_WHITE, T.secF[i]) : col_alpha(C_WHITE, T.secF[i]));
    tdraw(SECS[i].name, sx + 8, y + 14, 28, 36, 1, f ? C_BLACK : sel ? C_WHITE : C_MUTED_HI);
    hit_add(sx - 20, y, sw, 64, pt_sec, i, 0); }
  float x = sx + sw + 60, w = UI_W - SAFE_X - x, top = 180, h = UI_H - top - 40; int n = nrows();
  float want = T.row * ROW_H - h / 2 + ROW_H; float maxY = n * ROW_H - h; if (want > maxY) want = maxY; if (want < 0) want = 0;
  anim_to(&T.sy, want, 14);
  gfx_push_clip(x - 20, top - 10, w + 40, h + 20);
  for (int i = 0; i < n; i++) { float y = top + i * ROW_H - T.sy; if (y > top + h || y + ROW_H < top - 10) continue; draw_row(&SECS[T.sec].rows[i], i, x, y, w); }
  gfx_pop_clip();
  overlays_draw();
}
const Screen settingsScreen = { key, draw, NULL, NULL, NULL, NULL };
