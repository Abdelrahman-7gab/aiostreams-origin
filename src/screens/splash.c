/* Splash (mockup 0): the logo while the saved session loads, then Home or Sign-in.
   Launched with {"play":"<url>"} it opens the player on that address instead (debugging). */
#include "screens/app.h"
#include "platform/plat.h"
#include <stdio.h>
#include <string.h>

static double shownAt; static int left;

static void enter(void) {
  if (shownAt) return;
  shownAt = ui_time(); app_load();
  char host[256]; app_host(S.base, host, sizeof host);
  fprintf(stderr, "[splash] session: %s%s%s\n", aio_signed_in(&S) ? "signed in at " : "not signed in", aio_signed_in(&S) ? host : "", getenv("AIO_MOCK") ? " (mock)" : "");
}
static void key(int k) { (void)k; }
static void draw(void) {
  gfx_rect(0, 0, UI_W, UI_H, C_BLACK);
  double t = ui_time() - shownAt; float a = t < 0.3 ? (float)(t / 0.3) : 1;
  gfx_push_opacity(a);
  logo((UI_W - 220) / 2, 268, 220, C_WHITE);
  tdraw_c("AIOStreams", UI_W / 2, 536, 64, 72, 1, C_WHITE);
  tdraw_c("Unofficial client for LG webOS", UI_W / 2, 620, 26, 38, 0, C_MUTED_HI);
  tdraw_c("v" APP_VERSION, UI_W / 2, UI_H - SAFE_Y - 30, 22, 30, 0, C_MUTED);
  gfx_pop_opacity();
  if (t < 0.9) { screen_redraw_after(30); return; }
  if (left) return; left = 1;
  const char *p = app_launch_params ? strstr(app_launch_params, "\"play\"") : NULL; /* {"play":"https://..."} */
  if (p && (p = strchr(p + 6, '"'))) { char u[2048]; size_t n = strcspn(p + 1, "\""); if (n < sizeof u) { memcpy(u, p + 1, n); u[n] = 0; player_open_url(u); return; } }
  if (aio_signed_in(&S)) home_open(); else signin_open();
}
const Screen splashScreen = { key, draw, enter, NULL, NULL, NULL };
