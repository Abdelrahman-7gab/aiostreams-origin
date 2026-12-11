/* What the screens share: the session, the local settings, the look (docs/mockup: palette, type scale, focus
   ring) and the widgets (buttons, cards, chips, spinner, toast, icons, the on-screen keyboard), and the ways
   from one screen to the next. Everything here runs on the drawing thread. */
#ifndef APP_H
#define APP_H
#include "core/aio.h"
#include "core/keys.h"
#include "core/net.h"
#include "ui/gfx.h"
#include "ui/hit.h"
#include "ui/img.h"
#include "ui/screen.h"
#include "ui/text.h"
#include <stddef.h>

/* ---- session and settings ---- */
extern AioSession S;          /* the signed-in session; jobs read it, only the drawing thread changes it */
typedef struct { int autoplay_first; } Settings; /* S autoPlayFirst (default off), kept in step with sset_* */
extern Settings SET;
extern AioPrefs PREFS; extern int prefs_loaded; /* the server's user configuration (J: EnableNextEpisodeAutoPlay, languages) */
/* The app's settings kept on the server per user (FEATURES.md 6, "S": DisplayPreferences aiostreams-web, CustomPrefs
   strings, booleans "1"/"0", only non-default values). A copy is kept on the TV for before the server answers.
   settings_sync() asks the server for S and J (Home does it once per sign-in). sset_set() changes one value and
   sends the whole document back (only once the server's document was read: never a partial one over it). */
void settings_sync(void);
const char *sset_get(const char *key, const char *dflt);
int  sset_flag(const char *key, int dflt);
int  sset_int(const char *key, int dflt);
void sset_set(const char *key, const char *value, const char *dflt); /* value == dflt: the key is left out */
void prefs_set_string(const char *key, const char *value); /* J: the server in the background (PREFS: the caller) */
void prefs_set_bool(const char *key, int value);
/* D: this TV only (settings.json "device"), same calls as S */
const char *dset_get(const char *key, const char *dflt);
void dset_set(const char *key, const char *value, const char *dflt);

/* Everything the player and the version list go by, from S, D and J (FEATURES.md 6), always current:
   read it when needed, don't keep a copy. J values (languages, subtitle mode, next-episode autoplay) are in PREFS. */
enum { SEG_INTRO, SEG_RECAP, SEG_OUTRO, SEG_PREVIEW, SEG_COMMERCIAL, SEG_N };
enum { SEG_ASK, SEG_SKIP, SEG_NONE };
enum { NEXT_AT_CREDITS, NEXT_AT_END, NEXT_OFF };
enum { FIT_FIT, FIT_CROP, FIT_STRETCH };
typedef struct {
  /* Playback (S) */
  int autoplay_first, preload_versions;
  int next_prompt, next_lead_s, next_countdown_s, next_fallback_first; /* NEXT_AT_*; seconds; play the first version when none matches */
  int still_watching;              /* ask after this many episodes in a row without a key; 0 = never */
  int skip_fillers, skip_recaps;
  int segment[SEG_N];              /* SEG_ASK / SEG_SKIP / SEG_NONE, per MediaSegment type */
  int chapter_skips;               /* also skip by the file's chapter names */
  /* Player (D) */
  int try_next_version, versions_at_once, start_next_after_s, wait_chosen_s;
  int back_minimises, skip_s, show_clock, seek_previews, video_fit, play_usenet;
  float held_rate;                 /* speed while a seek key is held */
  /* Subtitle style (S, D for HDR) */
  float sub_scale;                 /* tiny .65, small .8, normal 1, large 1.25, huge 1.5 */
  int sub_outline_px;              /* none 0, thin 1, normal 2, thick 3 */
  char sub_font[24];               /* default, sans-serif, serif, monospace, casual, cursive, ... */
  unsigned sub_color, sub_outline_color, sub_bg_color; /* 0xRRGGBB */
  int sub_bg_opacity;              /* 0..100 */
  int sub_bold, sub_shadow, sub_override_styled;
  int sub_position;                /* percent of the picture's height up from the default, -3..30 */
  int sub_hdr_brightness;          /* percent, 80 on TV */
} PlayerSettings;
const PlayerSettings *player_settings(void);
void app_load(void);          /* session + settings from plat_data_dir() */
void app_save_session(void);
void app_save_settings(void);
void app_host(const char *base, char *out, size_t n); /* "host[:port]" of an address: all the logs may show */
extern int app_watch_changed; /* set when something was played: Home and the title page reload watch state */
extern const char *app_launch_params;

/* ---- palette (mockup :root) ---- */
#define C_BG       RGB(7, 7, 7)
#define C_PAPER    RGB(11, 11, 11)
#define C_SURFACE  RGB(16, 16, 16)
#define C_RAISED   RGB(28, 28, 28)
#define C_FG       RGB(209, 209, 209)
#define C_FG2      RGB(202, 202, 202)
#define C_WHITE    RGB(255, 255, 255)
#define C_BLACK    RGB(0, 0, 0)
#define C_MUTED    RGBA(255, 255, 255, 102)
#define C_MUTED_HI RGBA(255, 255, 255, 153)
#define C_LINE     RGBA(255, 255, 255, 26)
#define C_SUBTLE   RGBA(255, 255, 255, 15)
#define C_GREEN    RGB(123, 208, 167)
#define C_AMBER    RGB(252, 211, 77)
#define C_RED      RGB(209, 71, 71)
#define SAFE_X 96.0f
#define SAFE_Y 54.0f
/* type scale (size, line height): display 64/72, h1 48/56, h2 36/44, title 30/38, body 26/38, label 24/32, caption 22/30 */
float tdraw(const char *s, float x, float y, float size, float lh, int bold, uint32_t c);   /* y = top of a CSS line box lh high */
float tdraw_fit(const char *s, float x, float y, float size, float lh, int bold, uint32_t c, float maxW);
void  tdraw_c(const char *s, float cx, float y, float size, float lh, int bold, uint32_t c); /* centred on cx */

/* ---- icons (mockup glyphs, rasterised once) and the logo ---- */
enum { IC_PLAY, IC_PAUSE, IC_HOME, IC_SEARCH, IC_COMPASS, IC_HEART, IC_HEART_O, IC_GEAR, IC_LAYERS, IC_CHECK,
       IC_BOLT, IC_CLOUD, IC_SERVER, IC_NEXT, IC_BACK10, IC_FWD10, IC_CHEV, IC_INFO, IC_RESTART, IC_CC, IC_AUDIO, IC_SKIP,
       IC_CLOCK, IC_SPEED, IC_N };
void icon(int id, float x, float y, float size, uint32_t c);
void logo(float x, float y, float size, uint32_t c);

/* ---- widgets ---- */
enum { BTN_WHITE, BTN_OUTLINE, BTN_SUBTLE };
/* a pill button h high (72, or 88 for the title page's main one); f = focus 0..1 (scale 1.06 + ring); returns its width */
float button(float x, float y, float h, int ic, const char *label, int style, float f);
float button_w(float h, int ic, const char *label);
void  ring(float x, float y, float w, float h, float r, float a);  /* the focus ring: 4 px gap, 5 px white, a shadow */
void  spinner(float cx, float cy, float r, uint32_t c);            /* keeps frames coming while drawn */
void  bar(float x, float y, float w, float h, float frac, uint32_t track, uint32_t fill);
float chip(float x, float y, const char *s, int strong);          /* a quality badge 36 high; returns its width */
/* a picture from a URL in a box (placeholder colour while it loads, faded in); 1 drawn */
int   picture(const char *url, float x, float y, float w, float h, float r, float alpha);
int   px_of(float layoutUnits);                                    /* layout units -> pixels to ask a picture at (<= layout size) */
void  toast(const char *fmt, ...);
void  overlays_draw(void);                                         /* the toast; every screen's draw() ends with it */

/* hold OK for 500 ms: hold_down() on the press, hold_up() on the release (1 = it was a short press),
   hold_fired() polled while drawing (1 once when the 500 ms pass). Repeats of a held key are ignored. */
typedef struct { double at; int down, fired; } Hold;
void hold_down(Hold *h);
int  hold_up(Hold *h);
int  hold_fired(Hold *h);
float hold_progress(const Hold *h);

/* the on-screen keyboard (ported from stremio-origin_webos/src/ui/osk.c, GPL-3.0) */
typedef struct { int r, c, shift; float fx, fy, fw; int shown, pointed; } Osk; /* pointed: the pointer moved onto a key (the screen gives the keyboard focus) */
#define OSK_W 792.0f
#define OSK_H 376.0f
int  osk_key(Osk *k, int key, char *buf, size_t cap); /* 1 handled, 2 Done pressed (or Back on empty), 0 not ours (Up from the top row) */
void osk_draw(Osk *k, float x, float y, int focused, const char *doneLabel);
void text_append(char *buf, size_t cap, const char *utf8); /* the Mac keyboard's text */

/* a pill tab or choice 56 high (season tabs, Discover's filters): sel = the current one, f = focus; returns its width */
float pill(float x, float y, const char *label, int sel, float f);
float pill_w(const char *label);
/* the page heading every browse screen has: the logo, then a title */
void page_head(const char *title);

/* a poster grid (Discover, Favourites, History, Search, Person): rows of 2:3 posters (people round) with the title
   and year under them, the focused one zoomed with the ring; only the rows in view are drawn (and ask pictures).
   pt: the pointer's focus callback, called with (index, 0). state: 0 nothing asked, 1 loading, 2 loaded, 3 failed */
typedef struct { AioItemList l; int focus, state, paging; float sy, *zf; int zcap; } Grid;
#define GRID_CW 232.0f
#define GRID_ROW 470.0f
int  grid_cols(float w);
void grid_take(Grid *g, AioItemList *l, int append); /* takes the list's items (append: after the ones there) */
void grid_clear(Grid *g);
int  grid_key(Grid *g, int cols, int k);             /* 1 = moved; 0 = not its key (Up from the top row, Left at the edge...) */
int  grid_wants_more(const Grid *g, int cols);       /* focus in the last two rows and more on the server */
void grid_draw(Grid *g, float x, float y, float w, float h, int focused, HitFn pt);
AioItem *grid_item(Grid *g);
void open_any(const AioItem *it);                    /* a card's OK: a person's page, else the title page */

/* ---- items ---- */
void item_copy(AioItem *dst, const AioItem *src); /* deep copy; free with aio_item_free */
void fmt_time(char *out, size_t n, double sec);     /* 18:42, 1:02:03 */
void fmt_left(char *out, size_t n, long long ticks);/* "34 min left", "1 h 2 min left" */
void fmt_runtime(char *out, size_t n, long long ticks); /* "52 min", "1 h 48 min" */
void fmt_size(char *out, size_t n, long long bytes);
const char *ep_code(const AioItem *it, char *out, size_t n); /* "S1 E3", "" when not an episode */
long long resume_ms(const AioItem *it); /* the resume point (0 when played: FEATURES.md 4.6) */

/* ---- screens and the ways between them ---- */
extern const Screen splashScreen, signinScreen, homeScreen, itemScreen, versionsScreen, playerScreen, settingsScreen,
                    searchScreen, browseScreen, personScreen;
void signin_open(void);                       /* replaces everything with the sign-in screen */
void home_open(void);                         /* replaces everything with Home */
void item_open(const AioItem *it);            /* pushes the title page */
void settings_open(void);
void search_open(void);
void profiles_open(void);
enum { BROWSE_DISCOVER, BROWSE_FAVOURITES, BROWSE_HISTORY };
void browse_open(int kind);
void person_open(const AioItem *person);
/* Play: FEATURES.md 4.1. held = OK was held on the button. Pushes the version list, which plays straight away
   (replacing itself with the player) or shows the versions. list = 1: always show the list (the Versions button). */
void play_item(const AioItem *it, long long start_ms, int held, int list);
/* the player, replacing the top screen; takes st (index idx plays). start_ms = resume point. */
void player_open(const AioItem *it, AioStreams *st, int idx, long long start_ms);
void player_open_url(const char *url);        /* debugging: {"play":"<url>"} at launch */
#endif
