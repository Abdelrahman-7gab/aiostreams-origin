/* The loop: events -> keys -> the top screen; the network jobs' results; the video pipeline; a frame drawn only
   when something asked for one (budget TVs: an idle menu costs nothing).
   Window and GL setup adapted from stremio-origin/webos, GPL-3.0: src/main.c
   Development: AIO_SHOT=file.ppm writes the AIO_SHOT_FRAME-th drawn frame (default 30); AIO_QUIT_AFTER=seconds;
   AIO_KEYS="1.5 down ok 2 hold shot:/tmp/a.ppm type:abc back" plays remote keys (numbers wait that many seconds,
   hold = OK held 0.7 s, shot: writes the next frame, type: sends text, ptr:x,y moves the pointer (layout units),
   click clicks it, wheel:n scrolls) to walk the screens unattended.
   The Magic Remote's pointer (ported from stremio-origin/webos, GPL-3.0: src/core/app.c app_pointer_*): pointing at
   something focuses it (ui/hit.h), a click is OK on it, the wheel is Up/Down; an arrow puts the pointer away (the
   TV's own pointer too) and moves focus on from what was pointed at, as the TV's own apps do. */
#include "platform/plat.h"
#include "core/keys.h"
#include "core/net.h"
#include "core/video.h"
#include "ui/gfx.h"
#include "ui/text.h"
#include "ui/img.h"
#include "ui/screen.h"
#include "ui/hit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <locale.h>
#include <math.h>

const char *app_launch_params; /* webOS hands a native app its launch parameters as JSON in argv[1] */
extern const Screen splashScreen; /* screens/splash.c */

static const char *script, *shotNow; static double scriptAt, holdUntil; static char shotBuf[512];
static void key_to_top(int k, int up) { const Screen *t = screen_top(); if (!t) return;
  if (!up && k == K_EXIT) screen_quit(); else if (!up && t->key) t->key(k); else if (up && t->keyup) t->keyup(k); screen_redraw(); }

/* ---- the pointer ---- */
#define PTR_DEDUPE 0.15    /* a click and the OK key of the same press: one press */
#define PTR_ARROW_WIN 0.35 /* the tremble of the hand pressing an arrow is not a movement */
#define PTR_ARROW_DIST 32
#define PTR_SETTLE 0.15    /* what was pointed at is still sliding (a row gliding): wait before focusing anew */
static struct { int on, hidden, dirty, down, eatOk, hasHv; float x, y, ax, ay, hx, hy; double arrowAt, clickAt, okKeyAt, movedAt; Hit hv; } PTR;
static void ptr_show(void) { if (PTR.hidden) { PTR.hidden = 0; plat_pointer_visible(1); } if (!PTR.on) { PTR.on = 1; PTR.hasHv = 0; } }
static void ptr_put_away(void) { PTR.on = 0; PTR.hasHv = 0; if (!PTR.hidden) { PTR.hidden = 1; plat_pointer_visible(0); } }
static void ptr_move(float x, float y) {
  if (x == PTR.x && y == PTR.y) return; PTR.x = x; PTR.y = y;
  if (ui_time() - PTR.arrowAt < PTR_ARROW_WIN && (x - PTR.ax) * (x - PTR.ax) + (y - PTR.ay) * (y - PTR.ay) < PTR_ARROW_DIST * PTR_ARROW_DIST) return;
  ptr_show(); PTR.dirty = 1; screen_redraw();
}
static void ptr_button(int down) {
  double now = ui_time();
  if (down) { ptr_show();
    if (PTR.okKeyAt && now - PTR.okKeyAt < PTR_DEDUPE) return; /* the OK key of this press came first */
    PTR.clickAt = now; const Hit *h = hit_at(PTR.x, PTR.y);
    if (h) { if (!PTR.hasHv || !hit_same(h, &PTR.hv)) h->focus(h->a, h->b); PTR.hv = *h; PTR.hasHv = 1; }
    else { PTR.hasHv = 0; return; } /* over nothing: nothing pressed (the player registers the whole screen: a click there is OK) */
    PTR.down = 1; key_to_top(K_OK, 0); return; }
  if (PTR.down) { PTR.down = 0; key_to_top(K_OK, 1); }
}
static void ptr_wheel(int dy) { if (dy) { int k = dy > 0 ? K_UP : K_DOWN; key_to_top(k, 0); key_to_top(k, 1); } }
/* after a frame is drawn (its rectangles registered): focus what the pointer is on, once it rests on something still */
static void ptr_frame(void) {
  if (!PTR.on || !PTR.dirty || PTR.down) return; double now = ui_time();
  if (PTR.hasHv) { const Hit *e = hit_find(&PTR.hv);
    if (!e) PTR.hasHv = 0; else { float cx = e->x + e->w / 2, cy = e->y + e->h / 2; if (fabsf(cx - PTR.hx) > 3 || fabsf(cy - PTR.hy) > 3) PTR.movedAt = now; PTR.hx = cx; PTR.hy = cy; } }
  const Hit *h = hit_at(PTR.x, PTR.y);
  if (!h) { PTR.dirty = 0; return; }
  if (PTR.hasHv && hit_same(h, &PTR.hv)) { PTR.dirty = 0; return; }
  if (now - PTR.movedAt < PTR_SETTLE) { screen_redraw_after(40); return; }
  PTR.dirty = 0; h->focus(h->a, h->b); PTR.hv = *h; PTR.hasHv = 1; PTR.hx = h->x + h->w / 2; PTR.hy = h->y + h->h / 2; PTR.movedAt = now; screen_redraw();
}
/* a remote key: the pointer's notices, arrows putting it away, OK of a press the click already took */
static void key_in(int k, int up) {
  double now = ui_time();
  if (k == K_CURSOR_SHOW || k == K_CURSOR_HIDE) { if (!up) { if (k == K_CURSOR_SHOW) { PTR.hidden = 0; if (now - PTR.arrowAt >= PTR_ARROW_WIN) ptr_show(); else ptr_put_away(); } else { PTR.on = 0; PTR.hasHv = 0; PTR.hidden = 1; } } return; }
  if (k == K_OK) {
    if (!up) { if (PTR.eatOk || PTR.down || (PTR.clickAt && now - PTR.clickAt < PTR_DEDUPE)) { PTR.eatOk = 1; return; } PTR.okKeyAt = now; }
    else if (PTR.eatOk) { PTR.eatOk = 0; return; } }
  if (!up && k >= K_LEFT && k <= K_DOWN) { if (PTR.on || !PTR.hidden) ptr_put_away(); PTR.arrowAt = now; PTR.ax = PTR.x; PTR.ay = PTR.y; }
  key_to_top(k, up);
}
static void script_step(void) {
  static const char *names[] = { "left", "right", "up", "down", "ok", "back", "play", "pause", "pp", "stop", "rew", "ff", "red", "green", "yellow", "blue", "chup", "chdown", "exit", "info" };
  static const int codes[] = { K_LEFT, K_RIGHT, K_UP, K_DOWN, K_OK, K_BACK, K_PLAY, K_PAUSE, K_PLAYPAUSE, K_STOP, K_REW, K_FF, K_RED, K_GREEN, K_YELLOW, K_BLUE, K_CH_UP, K_CH_DOWN, K_EXIT, K_INFO };
  if (holdUntil > 0) { if (ui_time() < holdUntil) return; holdUntil = 0; key_to_top(K_OK, 1); }
  while (script && *script && ui_time() >= scriptAt) {
    while (*script == ' ') script++;
    size_t n = strcspn(script, " "); char tok[300]; if (!n) break; snprintf(tok, sizeof tok, "%.*s", (int)(n < 299 ? n : 299), script); script += n;
    fprintf(stderr, "[keys] %s\n", tok);
    if ((tok[0] >= '0' && tok[0] <= '9') || tok[0] == '.') { scriptAt = ui_time() + atof(tok); return; }
    if (!strncmp(tok, "shot:", 5)) { snprintf(shotBuf, sizeof shotBuf, "%s", tok + 5); shotNow = shotBuf; screen_redraw(); scriptAt = ui_time() + 0.1; return; }
    if (!strncmp(tok, "type:", 5)) { const Screen *t = screen_top(); if (t && t->text) t->text(tok + 5); screen_redraw(); continue; }
    if (!strncmp(tok, "ptr:", 4)) { float x = 0, y = 0; sscanf(tok + 4, "%f,%f", &x, &y); PTR.arrowAt = 0; ptr_move(x, y); continue; }
    if (!strcmp(tok, "click")) { ptr_button(1); ptr_button(0); continue; }
    if (!strncmp(tok, "wheel:", 6)) { ptr_wheel(atoi(tok + 6)); continue; }
    if (!strcmp(tok, "hold")) { key_to_top(K_OK, 0); holdUntil = ui_time() + 0.7; return; }
    if (tok[0] == 'k' && tok[1] >= '0' && tok[1] <= '9' && !tok[2]) { key_to_top(K_0 + tok[1] - '0', 0); key_to_top(K_0 + tok[1] - '0', 1); continue; }
    for (unsigned i = 0; i < sizeof names / sizeof *names; i++) if (!strcmp(tok, names[i])) { key_in(codes[i], 0); key_in(codes[i], 1); }
  }
}

static void gl_config(int cfg) { /* 0 RGBA8, 1 RGB565; never depth, stencil or multisampling */
  SDL_GL_SetAttribute(SDL_GL_RED_SIZE, cfg ? 5 : 8); SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, cfg ? 6 : 8);
  SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, cfg ? 5 : 8); SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, cfg ? 0 : 8);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0); SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0); SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
}

int main(int argc, char **argv) {
  app_launch_params = argc > 1 ? argv[1] : NULL;
  setlocale(LC_NUMERIC, "C");
  plat_pre_init(APP_ID);
  fprintf(stderr, "[start] %s %s on %s%s%s\n", APP_ID, APP_VERSION, plat_device_name(), app_launch_params ? ", params " : "", app_launch_params ? app_launch_params : "");
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) { fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1; }
#ifdef AIO_MAC
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
#else
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
#endif
  gl_config(0);
  int w, h; Uint32 flags; plat_window_size(&w, &h, &flags);
  SDL_Window *win = SDL_CreateWindow("AIOStreams", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, flags);
  SDL_GLContext ctx = win ? SDL_GL_CreateContext(win) : NULL;
  if (!ctx) { /* a TV that refuses the surface asked for gets a plainer one, as apps known to start on the oldest sets do */
    fprintf(stderr, "[start] surface refused (%s): trying RGB565\n", SDL_GetError());
    if (win) SDL_DestroyWindow(win);
    gl_config(1); win = SDL_CreateWindow("AIOStreams", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, flags); ctx = win ? SDL_GL_CreateContext(win) : NULL; }
  if (!win || !ctx) { fprintf(stderr, "[start] no window: %s\n", SDL_GetError()); return 1; }
#ifdef AIO_MAC
  SDL_GL_SetSwapInterval(1);
#else
  SDL_GL_SetSwapInterval(0); /* measured on the TVs (stremio-origin): with vsync the driver blocks a whole extra frame; the loop paces itself */
#endif
  int dw, dh; SDL_GL_GetDrawableSize(win, &dw, &dh);
  fprintf(stderr, "[start] window %dx%d, drawable %dx%d, %d MB RAM\n", w, h, dw, dh, plat_mem_total_mb());
  if (!gfx_init(dw, dh)) return 1;
  video_set_surface(dw, dh);
  net_init();
  img_init(0);
  if (!text_init(plat_asset_dir())) return 1;
  screen_push(&splashScreen);
  script = getenv("AIO_KEYS");

  const char *shot = getenv("AIO_SHOT"); int shotAt = getenv("AIO_SHOT_FRAME") ? atoi(getenv("AIO_SHOT_FRAME")) : 30;
  double quitAt = getenv("AIO_QUIT_AFTER") ? atof(getenv("AIO_QUIT_AFTER")) : 0;
  int frames = 0;
  while (!screen_quitting()) {
    SDL_Event e; int have = SDL_WaitEventTimeout(&e, screen_wait_ms(100)); /* asleep until an event, a job's result or a timed frame */
    while (have) {
      if (plat_lifecycle(&e) > 0) screen_redraw();
      if (e.type == SDL_QUIT) screen_quit();
      else if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) { int k = plat_map_key(&e.key); if (k) key_in(k, e.type == SDL_KEYUP); }
      else if (script && (e.type == SDL_MOUSEMOTION || e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP || e.type == SDL_MOUSEWHEEL)) {} /* a scripted run: the real mouse stays out */
      else if (e.type == SDL_MOUSEMOTION) { int ww, wh; SDL_GetWindowSize(win, &ww, &wh); if (ww > 0 && wh > 0) ptr_move(e.motion.x * (float)UI_W / ww, e.motion.y * (float)UI_H / wh); }
      else if ((e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) && e.button.button == SDL_BUTTON_LEFT) {
        int ww, wh; SDL_GetWindowSize(win, &ww, &wh); if (ww > 0 && wh > 0) { PTR.x = e.button.x * (float)UI_W / ww; PTR.y = e.button.y * (float)UI_H / wh; }
        ptr_button(e.type == SDL_MOUSEBUTTONDOWN); }
      else if (e.type == SDL_MOUSEWHEEL) ptr_wheel(e.wheel.y);
      else if (e.type == SDL_TEXTINPUT) { const Screen *t = screen_top(); if (t && t->text) { t->text(e.text.text); screen_redraw(); } }
      else if (e.type == SDL_WINDOWEVENT && (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e.window.event == SDL_WINDOWEVENT_EXPOSED)) {
        SDL_GL_GetDrawableSize(win, &dw, &dh); gfx_resize(dw, dh); video_set_surface(dw, dh); screen_redraw(); }
      have = SDL_PollEvent(&e);
    }
    net_pump(); video_pump(); plat_luna_pump(); if (script || holdUntil > 0) script_step();
    if (quitAt > 0 && ui_time() > quitAt) screen_quit();
    if (plat_behind() || !screen_wants_frame()) continue;
    Uint32 t0 = SDL_GetTicks();
    screen_frame_begin(); img_frame(); hit_begin();
    gfx_begin(0); /* transparent: the video plane under the window shows where a screen draws nothing */
    const Screen *t = screen_top(); if (t && t->draw) t->draw();
    gfx_end(); Uint32 tDraw = SDL_GetTicks() - t0;
    if (shot && ++frames == shotAt) fprintf(stderr, "[dev] screenshot %s: %s\n", shot, gfx_screenshot(shot) ? "written" : "failed");
    if (shotNow) { fprintf(stderr, "[dev] screenshot %s: %s\n", shotNow, gfx_screenshot(shotNow) ? "written" : "failed"); shotNow = NULL; }
    SDL_GL_SwapWindow(win);
    ptr_frame();
    { /* slow frames, at most a line every 2 s: how long, how much of it drawing (CPU + GL calls) and swapping (the GPU) */
      static Uint32 logAt; static int slow, all, worst; Uint32 spent = SDL_GetTicks() - t0; all++;
      if (spent > 20) { slow++; if ((int)spent > worst) worst = (int)spent; }
      if (slow && SDL_GetTicks() - logAt > 2000) { fprintf(stderr, "[frame] %d of %d frames over 20 ms, worst %d ms; last %u ms (draw %u, swap %u)\n", slow, all, worst, spent, tDraw, spent - tDraw);
        logAt = SDL_GetTicks(); slow = all = worst = 0; } }
#ifndef AIO_MAC
    { Uint32 spent = SDL_GetTicks() - t0; if (spent < 16) SDL_Delay(16 - spent); } /* (no vsync: at most ~60 frames a second) */
#else
    (void)t0;
#endif
  }
  fprintf(stderr, "[exit]\n");
  video_unload();
  SDL_GL_DeleteContext(ctx); SDL_DestroyWindow(win); SDL_Quit();
  return 0;
}
