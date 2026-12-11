/* Settings (phase 1): "Auto-play the first version" (kept on this TV for now; off by default, as the official
   app) and Sign out. */
#include "screens/app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int focus; static float f[2], knob;
static void logout_work(void *ud) { aio_sign_out(ud); }
static void logout_done(void *ud) { memset(ud, 0, sizeof(AioSession)); free(ud); }
void settings_open(void) { focus = 0; screen_push(&settingsScreen); }
static void pt_row(int i, int b) { focus = i; }
static void key(int k) {
  if (k == K_BACK) screen_pop();
  else if (k == K_UP) focus = 0; else if (k == K_DOWN) focus = 1;
  else if (k == K_OK && focus == 0) { SET.autoplay_first = !SET.autoplay_first; app_save_settings(); fprintf(stderr, "[settings] auto-play first version %s\n", SET.autoplay_first ? "on" : "off"); }
  else if (k == K_OK) { /* the token ends on the server in the background; here it is forgotten at once */
    AioSession *c = malloc(sizeof *c); *c = S; net_job(logout_work, logout_done, c);
    memset(S.token, 0, sizeof S.token); S.user_id[0] = S.user_name[0] = 0; app_save_session(); prefs_loaded = 0;
    fprintf(stderr, "[settings] signed out\n"); signin_open(); }
}
static void draw(void) {
  gfx_rect(0, 0, UI_W, UI_H, C_BG);
  logo(SAFE_X, SAFE_Y + 10, 52, C_WHITE); tdraw("AIOStreams", SAFE_X + 68, SAFE_Y + 17, 30, 38, 1, C_WHITE);
  float x = SAFE_X + 200, w = UI_W - 2 * x, y = 200; char b[400], host[256];
  tdraw("Settings", x, y, 48, 56, 1, C_WHITE); y += 72;
  app_host(S.base, host, sizeof host); snprintf(b, sizeof b, "Signed in as %s on %s", S.user_name[0] ? S.user_name : "?", host);
  tdraw_fit(b, x, y, 26, 38, 0, C_MUTED_HI, w); y += 90;
  tdraw("PLAYBACK", x, y, 20, 28, 1, C_MUTED); y += 44;
  for (int i = 0; i < 2; i++) { anim_fade(&f[i], focus == i, 16); float h = i ? 96 : 128;
    gfx_push_xform(x + w / 2, y + h / 2, 1 + 0.02f * f[i], 0, 0);
    gfx_rrect(x, y, w, h, 18, col_mix(RGBA(255, 255, 255, 8), RGBA(255, 255, 255, 20), f[i])); gfx_rrect_outline(x, y, w, h, 18, 2, RGBA(255, 255, 255, 13));
    if (f[i] > 0.01f) gfx_rrect_outline(x, y, w, h, 18, 4, col_alpha(C_WHITE, f[i]));
    if (!i) { tdraw("Auto-play the first version", x + 36, y + 24, 30, 38, 1, C_WHITE);
      tdraw_fit("Play starts the first version; resuming returns to the version you were watching; hold OK on Play to choose.", x + 36, y + 66, 22, 30, 0, C_MUTED, w - 220);
      anim_fade(&knob, SET.autoplay_first, 14); float sx = x + w - 36 - 96, sy = y + (h - 52) / 2;
      gfx_rrect(sx, sy, 96, 52, 26, col_mix(RGBA(255, 255, 255, 51), C_WHITE, knob)); gfx_rrect(sx + 6 + 44 * knob, sy + 6, 40, 40, 20, col_mix(C_WHITE, C_BLACK, knob)); }
    else tdraw("Sign out", x + 36, y + 29, 30, 38, 1, C_RED);
    gfx_pop_xform(); hit_add(x, y, w, h, pt_row, i, 0);
    y += h + (i ? 0 : 76);
    if (!i) tdraw("ACCOUNT", x, y - 48, 20, 28, 1, C_MUTED); }
  overlays_draw();
}
const Screen settingsScreen = { key, draw, NULL, NULL, NULL, NULL };
