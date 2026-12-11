/* The Mac preview: a window, keyboard keys standing in for the remote.
   Adapted from stremio-origin/webos, GPL-3.0: src/platform/mac/plat_mac.c
   Keys: arrows, Return = OK, Esc/Backspace = Back, Space = Play/Pause, F1-F4 = red/green/yellow/blue,
   , and . = rewind/fast-forward, PageUp/PageDown = channel, I = Info, digits. AIO_WINDOW=WxH sets the size. */
#include "platform/plat.h"
#include "core/keys.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

static char assetDir[1024], dataDir[1024];
void plat_pre_init(const char *appId) { (void)appId;
  const char *a = getenv("AIO_ASSETS"); snprintf(assetDir, sizeof assetDir, "%s", a ? a : "assets");
  const char *h = getenv("HOME"); snprintf(dataDir, sizeof dataDir, "%s/Library/Application Support/AIOStreamsPreview", h ? h : "/tmp");
  mkdir(dataDir, 0755);
}
const char *plat_asset_dir(void) { return assetDir; }
const char *plat_data_dir(void) { return dataDir; }
void plat_window_size(int *w, int *h, Uint32 *flags) {
  const char *s = getenv("AIO_WINDOW"); int ww = 1280, hh = 720;
  if (s && sscanf(s, "%dx%d", &ww, &hh) == 2 && ww > 100 && hh > 100) {}
  *w = ww; *h = hh; *flags = SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_RESIZABLE;
}
int plat_map_key(const SDL_KeyboardEvent *e) {
  SDL_Keycode s = e->keysym.sym;
  if (s >= SDLK_0 && s <= SDLK_9) return K_0 + (int)(s - SDLK_0);
  switch (s) {
    case SDLK_LEFT: return K_LEFT; case SDLK_RIGHT: return K_RIGHT; case SDLK_UP: return K_UP; case SDLK_DOWN: return K_DOWN;
    case SDLK_RETURN: case SDLK_KP_ENTER: return K_OK;
    case SDLK_ESCAPE: case SDLK_BACKSPACE: return K_BACK;
    case SDLK_SPACE: return K_PLAYPAUSE;
    case SDLK_F1: return K_RED; case SDLK_F2: return K_GREEN; case SDLK_F3: return K_YELLOW; case SDLK_F4: return K_BLUE;
    case SDLK_COMMA: return K_REW; case SDLK_PERIOD: return K_FF;
    case SDLK_PAGEUP: return K_CH_UP; case SDLK_PAGEDOWN: return K_CH_DOWN;
    case SDLK_i: return K_INFO;
    default: return K_NONE;
  }
}
const char *plat_device_name(void) { return "Mac preview"; }
int plat_text_input(void) { return 1; }
void plat_thread_background(int nice) { (void)nice; }
int plat_mem_total_mb(void) { return getenv("AIO_MEMMB") ? atoi(getenv("AIO_MEMMB")) : 0; } /* AIO_MEMMB=1024: act like a small TV */
static int away;
int plat_behind(void) { return away; }
/* the window minimised and brought back stands in for the TV sending the app away and back */
int plat_lifecycle(const SDL_Event *e) {
  if (e->type == SDL_WINDOWEVENT && e->window.event == SDL_WINDOWEVENT_RESTORED && away) { away = 0; return 1; }
  if (e->type == SDL_WINDOWEVENT && e->window.event == SDL_WINDOWEVENT_MINIMIZED) { away = 1; return -1; }
  return 0;
}
const char *plat_ui_locale(void) { return NULL; }
char *plat_luna_call(const char *uri, const char *payload, int timeoutMs) { (void)uri; (void)payload; (void)timeoutMs; return NULL; }
unsigned long plat_luna_subscribe(const char *uri, const char *payload, PlatLunaCb cb, void *ud) { (void)uri; (void)payload; (void)cb; (void)ud; return 0; }
unsigned long plat_luna_subscribe_app(const char *uri, const char *payload, PlatLunaCb cb, void *ud) { (void)uri; (void)payload; (void)cb; (void)ud; return 0; }
int plat_luna_send_app(const char *uri, const char *payload) { (void)uri; (void)payload; return 0; }
void plat_luna_cancel(unsigned long handle) { (void)handle; }
void plat_luna_pump(void) {}
int plat_luna_send(const char *uri, const char *payload) { (void)uri; (void)payload; return 0; }
void plat_pointer_visible(int on) { (void)on; }
