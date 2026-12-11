/* The Mac preview's player: nothing is decoded, a clock runs so the player screens can be worked on.
   A URL with "fail" in it errors 1.2 s after loading; AIO_VID_DUR sets the length in seconds.
   Adapted from stremio-origin/webos, GPL-3.0: src/platform/mac/video_mac.c (the simulated half) */
#include "core/video.h"
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static VidState st = VID_IDLE; static double t0, pos, dur = 5400; static int live, fails, cur, curTxt = -1; static float rate = 1;
static double now(void) { return SDL_GetTicks() / 1000.0; }
int video_init(void) { if (getenv("AIO_VID_DUR")) dur = atof(getenv("AIO_VID_DUR")); return 1; }
void video_load(const char *u) { video_init(); st = VID_LOADING; t0 = now() + 1.2; pos = 0; live = 0; fails = u && strstr(u, "fail"); fprintf(stderr, "[video] load %.*s\n", u ? (int)strcspn(u, "?") : 0, u ? u : ""); /* no query: it carries the ApiKey */ }
void video_unload(void) { st = VID_IDLE; live = 0; }
void video_play(void) { if (st == VID_PAUSED) { st = VID_PLAYING; t0 = now() - pos / rate; } }
void video_pause(void) { if (st == VID_PLAYING) st = VID_PAUSED; }
void video_seek(double s) { pos = s < 0 ? 0 : s > dur ? dur : s; t0 = now() - pos / rate; }
void video_set_rate(float r) { if (r < 0.25f || r > 4) r = 1; rate = r; t0 = now() - pos / rate; }
int video_rate_refused(void) { return 0; }
double video_time(void) { return pos; }
double video_duration(void) { return st == VID_IDLE || st == VID_LOADING ? 0 : dur; }
double video_buffered_end(void) { return pos + 90 > dur ? dur : pos + 90; }
VidState video_state(void) { return st; }
const char *video_error(void) { return st == VID_ERROR ? "101 simulated failure" : ""; }
int video_live(void) { return live; }
int video_settling(void) { return 0; }
int video_width(void) { return live ? 1920 : 0; }
int video_height(void) { return live ? 800 : 0; }
double video_fps(void) { return live ? 23.976 : 0; }
int video_hdr(char *out, int cap) { if (cap > 0) snprintf(out, (size_t)cap, "%s", live ? "none" : ""); return live; }
void video_set_volume(int pct, int easeMs) { (void)pct; (void)easeMs; }
int video_audio_unsupported(void) { return 0; }
static int two(VidTrack *out, int max, const char *c0, const char *c1) {
  if (!live || max < 2) return 0; memset(out, 0, 2 * sizeof *out);
  snprintf(out[0].lang, 16, "eng"); snprintf(out[0].name, 64, "English"); snprintf(out[0].codec, 16, "%s", c0); out[0].idx = 0; out[0].channels = 6;
  snprintf(out[1].lang, 16, "fre"); snprintf(out[1].name, 64, "French"); snprintf(out[1].codec, 16, "%s", c1); out[1].idx = 1; out[1].channels = 2; return 2; }
int video_audio_tracks(VidTrack *out, int max) { return two(out, max, "eac3", "aac"); }
int video_audio_current(void) { return cur; }
void video_select_audio(int idx) { cur = idx; }
int video_text_tracks(VidTrack *out, int max) { return two(out, max, "", ""); }
void video_select_text(int idx) { curTxt = idx; }
void video_set_window(float x, float y, float w, float h) { (void)x; (void)y; (void)w; (void)h; }
int video_partial_plane(void) { return 1; }
int video_set_crop(int sx, int sy, int sw, int sh, float dx, float dy, float dw, float dh) { (void)sx; (void)sy; (void)sw; (void)sh; (void)dx; (void)dy; (void)dw; (void)dh; return 1; }
void video_set_surface(int w, int h) { (void)w; (void)h; }
void video_pump(void) {
  double t = now();
  if (st == VID_LOADING && t >= t0) { if (fails) { st = VID_ERROR; return; } st = VID_PLAYING; live = 1; t0 = t; pos = 0; }
  if (st == VID_PLAYING) { pos = (t - t0) * rate; if (pos >= dur) { pos = dur; st = VID_ENDED; } }
}
