/* The loop: events -> keys -> the top screen; the network jobs' results; the video pipeline; a frame drawn only
   when something asked for one (budget TVs: an idle menu costs nothing).
   Window and GL setup adapted from stremio-origin/webos, GPL-3.0: src/main.c
   Development: AIO_SHOT=file.ppm writes the AIO_SHOT_FRAME-th drawn frame (default 30); AIO_QUIT_AFTER=seconds. */
#include "platform/plat.h"
#include "core/keys.h"
#include "core/net.h"
#include "core/video.h"
#include "ui/gfx.h"
#include "ui/text.h"
#include "ui/img.h"
#include "ui/screen.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <locale.h>

const char *app_launch_params; /* webOS hands a native app its launch parameters as JSON in argv[1] */
extern const Screen testScreen; /* screens/test.c */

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
  screen_push(&testScreen);

  const char *shot = getenv("AIO_SHOT"); int shotAt = getenv("AIO_SHOT_FRAME") ? atoi(getenv("AIO_SHOT_FRAME")) : 30;
  double quitAt = getenv("AIO_QUIT_AFTER") ? atof(getenv("AIO_QUIT_AFTER")) : 0;
  int frames = 0;
  while (!screen_quitting()) {
    SDL_Event e; int have = SDL_WaitEventTimeout(&e, screen_wait_ms(100)); /* asleep until an event, a job's result or a timed frame */
    while (have) {
      if (plat_lifecycle(&e) > 0) screen_redraw();
      if (e.type == SDL_QUIT) screen_quit();
      else if (e.type == SDL_KEYDOWN) { int k = plat_map_key(&e.key); const Screen *t = screen_top();
        if (k == K_EXIT) screen_quit(); else if (k && t && t->key) { t->key(k); screen_redraw(); } }
      else if (e.type == SDL_TEXTINPUT) { const Screen *t = screen_top(); if (t && t->text) { t->text(e.text.text); screen_redraw(); } }
      else if (e.type == SDL_WINDOWEVENT && (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e.window.event == SDL_WINDOWEVENT_EXPOSED)) {
        SDL_GL_GetDrawableSize(win, &dw, &dh); gfx_resize(dw, dh); video_set_surface(dw, dh); screen_redraw(); }
      have = SDL_PollEvent(&e);
    }
    net_pump(); video_pump(); plat_luna_pump();
    if (quitAt > 0 && ui_time() > quitAt) screen_quit();
    if (plat_behind() || !screen_wants_frame()) continue;
    Uint32 t0 = SDL_GetTicks();
    screen_frame_begin(); img_frame();
    gfx_begin(0); /* transparent: the video plane under the window shows where a screen draws nothing */
    const Screen *t = screen_top(); if (t && t->draw) t->draw();
    gfx_end();
    if (shot && ++frames == shotAt) fprintf(stderr, "[dev] screenshot %s: %s\n", shot, gfx_screenshot(shot) ? "written" : "failed");
    SDL_GL_SwapWindow(win);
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
