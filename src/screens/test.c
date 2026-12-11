/* A temporary screen that exercises the engine: text, a focusable row that glides, a picture from the web,
   a request through a redirect, and (Play, or launched with {"play":"<url>"}) the video pipeline. */
#include "ui/screen.h"
#include "ui/gfx.h"
#include "ui/text.h"
#include "ui/img.h"
#include "core/keys.h"
#include "core/net.h"
#include "core/video.h"
#include "platform/plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define IMG_URL "https://www.gstatic.com/webp/gallery/1.jpg"
#define WEBP_URL "https://www.gstatic.com/webp/gallery/2.webp"
#define NET_URL "https://github.com/nothings/stb/raw/master/LICENSE" /* answers with a redirect */
#define VID_URL "https://test-videos.co.uk/vids/bigbuckbunny/mp4/h264/1080/Big_Buck_Bunny_1080_10s_5MB.mp4"
extern const char *app_launch_params;

static int focus; static float scrollX, zoom[10], ring; static char netLine[200] = "request: waiting";
static NetResp nr;
static void net_work(void *ud) { (void)ud; nr = net_request("GET", NET_URL, NULL, NULL, 0); }
static void net_done(void *ud) { (void)ud;
  const char *host = nr.final_url ? strstr(nr.final_url, "://") : NULL;
  snprintf(netLine, sizeof netLine, "request: HTTP %d, %zu bytes, ended at %.40s", nr.status, nr.len, host ? host + 3 : "(no answer)");
  fprintf(stderr, "[test] %s\n", netLine); net_free(&nr); }

static void play(const char *url) { fprintf(stderr, "[test] playing %s\n", url); video_load(url); }
static void enter(void) {
  static int once; if (once) return; once = 1;
  net_job(net_work, net_done, NULL);
  const char *p = app_launch_params ? strstr(app_launch_params, "\"play\"") : NULL; /* {"play":"https://..."} */
  if (p && (p = strchr(p + 6, '"'))) { char u[2048]; size_t n = strcspn(p + 1, "\""); if (n < sizeof u) { memcpy(u, p + 1, n); u[n] = 0; play(u); } }
}
static void key(int k) {
  if (k == K_LEFT && focus > 0) focus--;
  else if (k == K_RIGHT && focus < 9) focus++;
  else if (k == K_PLAY || k == K_PLAYPAUSE) { VidState s = video_state(); if (s == VID_IDLE || s == VID_ENDED || s == VID_ERROR) play(VID_URL); else if (s == VID_PAUSED) video_play(); else video_pause(); }
  else if (k == K_PAUSE) video_pause();
  else if (k == K_FF) video_seek(video_time() + 30); else if (k == K_REW) video_seek(video_time() - 30);
  else if (k == K_STOP) video_unload();
  else if (k == K_BACK) { if (video_state() != VID_IDLE) video_unload(); else screen_pop(); }
}
static void draw(void) {
  VidState vs = video_state();
  if (vs == VID_IDLE) gfx_rect(0, 0, UI_W, UI_H, RGB(7, 7, 7));
  else { /* the video plane shows through; a status card over it */
    static const char *names[] = { "idle", "loading", "playing", "paused", "buffering", "ended", "error" };
    char b[300]; VidTrack at[8], tt[8]; int na = video_audio_tracks(at, 8), nt = video_text_tracks(tt, 8);
    snprintf(b, sizeof b, "video %s  %.0f / %.0f s  %dx%d  audio %d (%s) subs %d  %s", names[vs], video_time(), video_duration(), video_width(), video_height(), na, na ? at[0].codec : "-", nt, video_error());
    gfx_rrect(60, 960, 1800, 80, 16, RGBA(0, 0, 0, 170)); text_draw_fit(b, 90, 978, 28, 0, RGB(255, 255, 255), 1740);
    screen_redraw_after(500); return; }
  text_draw("AIOStreams", 120, 80, 64, 1, RGB(255, 255, 255));
  char info[200]; snprintf(info, sizeof info, "Engine test on %s  ·  Ünïcödé àccents ñ ç ø  ·  %.0f fps budget", plat_device_name(), 60.0);
  text_draw(info, 120, 170, 28, 0, RGBA(255, 255, 255, 170));
  text_draw(netLine, 120, 215, 22, 0, RGBA(255, 255, 255, 102));
  /* the row: focus zooms the card, the row scrolls to keep it in view */
  float cw = 260, ch = 150, gap = 40, x0 = 120, y0 = 330;
  float want = focus * (cw + gap) - 3 * (cw + gap); if (want < 0) want = 0; anim_to(&scrollX, want, 12);
  gfx_push_clip(0, y0 - 100, UI_W, ch + 200); gfx_push_xform(0, 0, 1, -scrollX, 0);
  for (int i = 0; i < 10; i++) {
    anim_fade(&zoom[i], i == focus, 14);
    float x = x0 + i * (cw + gap), z = 1 + 0.10f * zoom[i];
    gfx_push_xform(x + cw / 2, y0 + ch / 2, z, 0, 0);
    gfx_shadow(x, y0 + 10, cw, ch, 18, 40 + 30 * zoom[i], RGBA(0, 0, 0, 160));
    gfx_rrect_grad(x, y0, cw, ch, 12, col_mix(RGB(28, 28, 28), RGB(44, 44, 44), zoom[i]), RGB(16, 16, 16), 1);
    if (zoom[i] > 0.01f) gfx_rrect_outline(x - 9, y0 - 9, cw + 18, ch + 18, 21, 5, col_alpha(RGB(255, 255, 255), zoom[i])); /* the mockup's ring: 4 px gap, 5 px white */
    char n[32]; snprintf(n, sizeof n, "Card %d", i + 1); text_draw_fit(n, x + 24, y0 + ch - 54, 30, 1, RGB(255, 255, 255), cw - 48);
    gfx_pop_xform();
  }
  gfx_pop_xform(); gfx_pop_clip();
  /* a picture from the web, faded in */
  ImgTex it; int st = img_get(IMG_URL, 400, 300, &it);
  gfx_rrect(120, 560, 400, 268, 12, RGB(16, 16, 16));
  if (st > 0) { float a = it.age / 0.3f; if (a < 1) screen_redraw(); else a = 1;
    gfx_image(it.tex, 120, 560, 400, 400.0f * it.h / it.w, 12, col_alpha(RGB(255, 255, 255), a)); }
  else text_draw(st < 0 ? "image failed" : "loading image...", 150, 680, 26, 0, RGBA(255, 255, 255, 102));
  st = img_get(WEBP_URL, 300, 220, &it); /* a WebP one */
  if (st > 0) gfx_image(it.tex, 1500, 820, 300, 300.0f * it.h / it.w, 12, RGB(255, 255, 255));
  else text_draw(st < 0 ? "webp failed" : "loading webp...", 1500, 860, 26, 0, RGBA(255, 255, 255, 102));
  text_draw_wrap("Wrapped text: arrows move the focus, Play plays a sample video through the TV's media pipeline, "
                 "fast-forward and rewind seek 30 s, Stop or Back stops it, Back quits. This paragraph is cut to three "
                 "lines with an ellipsis so long descriptions never overflow their box on the detail pages.",
                 600, 570, 30, 0, RGB(209, 209, 209), 1150, 3, 0);
  gfx_rrect(600, 720, 300, 64, 32, RGB(255, 255, 255)); text_draw("Pill button", 660, 732, 30, 1, RGB(10, 10, 20));
  ring += ui_dt(); /* a moving glow: shows the frame clock is smooth */
  { float g = 0.5f + 0.5f * __builtin_sinf(ring * 3); gfx_shadow(960, 720, 300, 64, 32, 30, RGBA(255, 255, 255, (int)(90 * g))); gfx_rrect(960, 720, 300, 64, 32, RGB(28, 28, 28)); }
  text_draw("Glow", 1070, 732, 30, 1, RGB(255, 255, 255));
  screen_redraw_after(33);
}
const Screen testScreen = { key, draw, enter, NULL, NULL };
