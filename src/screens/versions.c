/* The version list (mockup 4, FEATURES.md Version list) and the Play decision (FEATURES.md 4.1): Play pushes this
   screen, which finds the versions and then either plays straight away (replacing itself with the player) or
   shows them. Rows: the resolution and quality badges, the addon's description lines, size, addon, cached mark;
   notices (Placeholder) are shown but not playable. */
#include "screens/app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static struct {
  int gen, state, list, held, focus; long long startMs; AioItem it; AioStreams st; char err[200]; /* state: 1 finding, 2 shown, 3 failed */
  float sy, *f; int fcap;
} V;
typedef struct { int gen, rc; char id[80]; AioStreams st; AioErr e; } Job;

static int playable(const AioSource *s) { return s && !s->placeholder; }
static void play(int i) {
  fprintf(stderr, "[versions] playing version %d of %d\n", i + 1, V.st.count);
  AioStreams st = V.st; memset(&V.st, 0, sizeof V.st); V.state = 0;
  player_open(&V.it, &st, i, V.startMs);
}
static void show(void) {
  V.state = 2; V.focus = 0;
  int r = aio_find_version(&S, V.it.id, &V.st); if (r >= 0) V.focus = r;
  else for (int i = 0; i < V.st.count; i++) if (playable(&V.st.sources[i])) { V.focus = i; break; }
  if (V.fcap < V.st.count) { V.f = realloc(V.f, (size_t)V.st.count * sizeof *V.f); V.fcap = V.st.count; }
  memset(V.f, 0, (size_t)V.st.count * sizeof *V.f); V.sy = 0;
}
/* Ported from Viren070/AIOStreams packages/web/src/features/versions/version-picker.tsx (useStraightPlay, play) */
static void decide(void) {
  int n = 0, only = -1; for (int i = 0; i < V.st.count; i++) if (playable(&V.st.sources[i])) { n++; only = i; }
  int remembered = V.startMs > 0 ? aio_find_version(&S, V.it.id, &V.st) : -1;
  int straight = SET.autoplay_first || remembered >= 0;
  fprintf(stderr, "[versions] %d versions (%d playable), auto-play first %s, remembered %d, held %d\n", V.st.count, n, SET.autoplay_first ? "on" : "off", remembered, V.held);
  if (V.list || !n) { show(); return; }
  if (straight != V.held) { /* playStraight: the remembered version, else the first in the server's order */
    int i = remembered; for (int k = 0; i < 0 && k < V.st.count; k++) if (playable(&V.st.sources[k])) i = k;
    play(i); return; }
  if (V.held) { show(); return; }
  if (n == 1) play(only); else show(); /* listOrPlay */
}
static void work(void *ud) { Job *j = ud; j->rc = aio_streams(&S, j->id, 0, &j->st, &j->e); }
static void done(void *ud) {
  Job *j = ud;
  if (j->gen != V.gen || screen_top() != &versionsScreen) { aio_streams_free(&j->st); free(j); return; }
  if (j->rc) { V.state = 3; snprintf(V.err, sizeof V.err, "%s", j->e.msg[0] ? j->e.msg : "Could not find versions"); fprintf(stderr, "[versions] failed: %s\n", j->e.msg); }
  else { aio_streams_free(&V.st); V.st = j->st; decide(); }
  free(j); screen_redraw();
}
static void find(void) { V.state = 1; Job *j = calloc(1, sizeof *j); j->gen = V.gen; snprintf(j->id, sizeof j->id, "%s", V.it.id); net_job(work, done, j); }

void play_item(const AioItem *it, long long startMs, int held, int list) {
  if (!it || !it->id) return;
  V.gen++; aio_item_free(&V.it); aio_streams_free(&V.st); item_copy(&V.it, it);
  V.startMs = startMs; V.held = held; V.list = list; V.err[0] = 0;
  fprintf(stderr, "[versions] play %s from %lld s%s%s\n", it->type ? it->type : "?", startMs / 1000, held ? ", held" : "", list ? ", list" : "");
  find(); screen_push(&versionsScreen);
}
static void leave(void) { V.gen++; } /* (replaced by the player or popped: answers still on the way are dropped) */

static void pt_row(int i, int b) { V.focus = i; }
static void key(int k) {
  if (k == K_BACK) { screen_pop(); return; }
  if (V.state == 3 && k == K_OK) { find(); return; }
  if (V.state != 2) return;
  if (k == K_UP && V.focus > 0) V.focus--;
  else if (k == K_DOWN && V.focus < V.st.count - 1) V.focus++;
  else if (k == K_OK) { if (playable(&V.st.sources[V.focus])) play(V.focus); else toast("This is a notice from an addon, not a version"); }
}

/* the badges a row shows: the resolution's, then what the addon's text names (a stand-in for the versionBadges setting) */
static int badges(const AioSource *s, const char **out) {
  static const char *keys[][2] = { { "dolby vision", "DV" }, { " dv", "DV" }, { "hdr10+", "HDR10+" }, { "hdr", "HDR" }, { "atmos", "Atmos" },
                                   { "remux", "REMUX" }, { "hevc", "HEVC" }, { "x265", "HEVC" }, { "h265", "HEVC" }, { "web-dl", "WEB-DL" } };
  int n = 0; char text[1200]; snprintf(text, sizeof text, " %s %s %s", s->title ? s->title : "", s->description ? s->description : "", s->name ? s->name : "");
  for (char *c = text; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32; else if (*c == '.' || *c == '\n') *c = ' ';
  if (s->resolution && (!strcasecmp(s->resolution, "2160p") || !strcasecmp(s->resolution, "4k"))) out[n++] = "4K";
  for (size_t i = 0; i < sizeof keys / sizeof *keys && n < 5; i++) if (strstr(text, keys[i][0])) {
    int dup = 0; for (int k = 0; k < n; k++) if (!strcmp(out[k], keys[i][1]) || (!strcmp(keys[i][1], "HDR") && !strcmp(out[k], "HDR10+"))) dup = 1;
    if (!dup) out[n++] = keys[i][1]; }
  return n;
}
static void line(const char *s, int idx, char *out, size_t n) { /* the idx-th line of a multi-line text */
  out[0] = 0; if (!s) return;
  for (int i = 0; i < idx && s; i++) { s = strchr(s, '\n'); if (s) s++; }
  if (s) { size_t l = strcspn(s, "\n"); if (l >= n) l = n - 1; memcpy(out, s, l); out[l] = 0; }
}
static void row(int i, float x, float y, float w, float h, float f) {
  AioSource *s = &V.st.sources[i]; char b[400];
  gfx_push_xform(x + w / 2, y + h / 2, 1 + 0.02f * f, 0, 0);
  if (f > 0.01f) gfx_shadow(x, y + 16, w, h, 18, 40, col_alpha(RGBA(0, 0, 0, 153), f));
  gfx_rrect(x, y, w, h, 18, col_mix(RGBA(255, 255, 255, 8), RGBA(255, 255, 255, 20), f));
  gfx_rrect_outline(x, y, w, h, 18, 2, RGBA(255, 255, 255, 13));
  if (f > 0.01f) gfx_rrect_outline(x, y, w, h, 18, 4, col_alpha(C_WHITE, f));
  float gx = x + 32, gy = y + (h - 64) / 2;
  if (s->placeholder) icon(IC_INFO, gx + 14, gy + 14, 36, C_MUTED);
  else { gfx_rrect(gx, gy, 64, 64, 32, col_mix(RGBA(255, 255, 255, 26), C_WHITE, f)); icon(IC_PLAY, gx + 17, gy + 16, 32, col_mix(C_WHITE, C_BLACK, f)); }
  float bx = gx + 64 + 28, side = 300, bw = w - (bx - x) - side - 32;
  /* top: resolution (or the label's first line) and the badges */
  if (s->placeholder) { line(s->title, 0, b, sizeof b); if (!b[0]) snprintf(b, sizeof b, "%s", s->name ? s->name : "Notice"); }
  else if (s->resolution && *s->resolution) snprintf(b, sizeof b, "%s", s->resolution); else line(s->title ? s->title : s->name, 0, b, sizeof b);
  float tx = bx + tdraw_fit(b, bx, y + 22, 30, 38, 1, s->placeholder ? C_MUTED_HI : C_WHITE, bw * 0.5f) + 16;
  const char *bd[6]; int nb = s->placeholder ? 0 : badges(s, bd);
  for (int k = 0; k < nb && tx < bx + bw - 80; k++) tx += chip(tx, y + 23, bd[k], !strcmp(bd[k], "4K")) + 12;
  line(s->description, 0, b, sizeof b); if (!b[0] && s->name) snprintf(b, sizeof b, "%s", s->name);
  tdraw_fit(b, bx, y + 70, 22, 30, 0, C_MUTED, bw);
  line(s->description, 1, b, sizeof b); if (b[0]) tdraw_fit(b, bx, y + 100, 22, 30, 0, C_FG, bw);
  /* side: size, addon, cached */
  if (!s->placeholder) {
    fmt_size(b, sizeof b, s->size); if (b[0]) { float sw = text_width(b, 30, 1); tdraw(b, x + w - 32 - sw, y + 26, 30, 38, 1, C_WHITE); }
    snprintf(b, sizeof b, "%s", s->addon ? s->addon : ""); float aw = text_width(b, 22, 0), ax = x + w - 32 - aw;
    tdraw(b, ax, y + 72, 22, 30, 0, C_MUTED_HI);
    if (s->cached == 1) icon(IC_BOLT, ax - 36, y + 73, 28, C_GREEN); else if (s->cached == 0) icon(IC_CLOUD, ax - 36, y + 73, 28, C_MUTED);
  }
  gfx_pop_xform();
}
static void draw(void) {
  gfx_rect(0, 0, UI_W, UI_H, C_BG);
  char u[1200], b[300], c[24];
  if (aio_backdrop_url(&S, &V.it, 1280, u, sizeof u)) picture(u, 0, 0, UI_W, UI_H, 0, 0.25f);
  gfx_rrect_grad(0, 0, UI_W, UI_H, 0, RGBA(7, 7, 7, 242), RGBA(7, 7, 7, 217), 0);
  /* side */
  float x = SAFE_X, y = 170;
  gfx_rrect(x, y, 420, 236, 12, C_SURFACE);
  if (aio_landscape_url(&S, &V.it, 480, u, sizeof u)) picture(u, x, y, 420, 236, 12, 1);
  y += 236 + 28; tdraw("Versions", x, y, 48, 56, 1, C_WHITE); y += 64;
  int ep = V.it.type && !strcmp(V.it.type, "Episode");
  tdraw_fit(ep && V.it.series_name ? V.it.series_name : V.it.name ? V.it.name : "", x, y, 26, 38, 0, C_MUTED_HI, 420); y += 38;
  if (ep) { snprintf(b, sizeof b, "%s \xc2\xb7 %s", ep_code(&V.it, c, sizeof c), V.it.name ? V.it.name : ""); tdraw_fit(b, x, y, 26, 38, 0, C_MUTED_HI, 420); y += 38; }
  if (V.state == 2) { int n = 0, addons = 0; const char *seen[32];
    for (int i = 0; i < V.st.count; i++) { if (playable(&V.st.sources[i])) n++; const char *a = V.st.sources[i].addon; int k = 0;
      if (!a) continue; for (; k < addons && strcmp(seen[k], a); k++) {} if (k == addons && addons < 32) seen[addons++] = a; }
    snprintf(b, sizeof b, "%d version%s from %d addon%s", n, n == 1 ? "" : "s", addons, addons == 1 ? "" : "s"); tdraw(b, x, y + 28, 22, 30, 0, C_MUTED); }
  if (V.startMs > 0) { char t[32]; fmt_time(t, sizeof t, V.startMs / 1000.0); snprintf(b, sizeof b, "Resumes from %s", t); tdraw(b, x, y + 62, 22, 30, 0, C_MUTED); }
  /* main */
  float mx = 620, mw = UI_W - SAFE_X - mx, top = 150, rh = 140, gap = 16;
  if (V.state == 1) { spinner(mx + 40, top + 60, 22, C_WHITE); tdraw("Finding versions...", mx + 84, top + 44, 30, 38, 1, C_WHITE);
    tdraw("Your addons are searching. This can take a little while.", mx + 84, top + 92, 24, 32, 0, C_MUTED); }
  else if (V.state == 3) { tdraw(V.err, mx, top + 40, 30, 38, 1, C_WHITE); tdraw("Press OK to try again", mx, top + 90, 24, 32, 0, C_MUTED); }
  else if (V.state == 2 && !V.st.count) tdraw("No versions found for this title.", mx, top + 40, 30, 38, 1, C_WHITE);
  else if (V.state == 2) {
    float viewH = UI_H - top - 30, want = V.focus * (rh + gap) - (viewH - rh) / 2; if (want < 0) want = 0;
    float maxS = V.st.count * (rh + gap) - gap - viewH; if (maxS < 0) maxS = 0; if (want > maxS) want = maxS;
    anim_to(&V.sy, want, 12);
    gfx_push_clip(mx - 30, top - 20, mw + 60, viewH + 40);
    for (int i = 0; i < V.st.count; i++) { float ry = top + i * (rh + gap) - V.sy; if (ry > UI_H || ry + rh < 0) continue;
      anim_fade(&V.f[i], i == V.focus, 16); row(i, mx, ry, mw, rh, V.f[i]); hit_add(mx, ry, mw, rh, pt_row, i, 0); }
    gfx_pop_clip();
  }
  overlays_draw();
}
const Screen versionsScreen = { key, draw, NULL, leave, NULL, NULL };
