/* Search (FEATURES.md Search): the on-screen keyboard (ported from stremio-origin/webos, GPL-3.0: src/ui/osk.c,
   screens/search.c) and the results as they are typed: titles (Movie,Series) then people, asked 400 ms after the
   last key once there are 2 characters. With nothing typed: the last 12 searches, kept on this TV per user. */
#include "screens/app.h"
#include "platform/plat.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEBOUNCE_S 0.4
#define HISTORY 12
enum { Z_OSK, Z_RECENT, Z_GRID };
static struct {
  char term[128], asked[128]; Osk osk; int zone, gen, recentFocus; double dueAt; Grid g; char err[160];
  char recent[HISTORY][128]; int nrecent; float recentF[HISTORY];
} Q;
typedef struct { int gen, rc; char term[128]; AioItemList titles, people; AioErr e; } Job;

/* ---------- recent searches (search-history:{userId}, terms only) ---------- */
static void hist_path(char *p, size_t n) { const char *m = getenv("AIO_MOCK"); snprintf(p, n, "%s/search-history%s.json", plat_data_dir(), m && atoi(m) > 0 ? "-mock" : ""); }
static void hist_load(void) {
  char p[1200]; hist_path(p, sizeof p); FILE *f = fopen(p, "rb"); char b[8192]; size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0; if (f) fclose(f); b[n] = 0;
  cJSON *j = n ? cJSON_Parse(b) : NULL, *v; Q.nrecent = 0;
  cJSON_ArrayForEach(v, cJSON_GetObjectItem(j, S.user_id)) if (cJSON_IsString(v) && Q.nrecent < HISTORY) snprintf(Q.recent[Q.nrecent++], 128, "%s", v->valuestring);
  cJSON_Delete(j);
}
static void hist_add(const char *t) {
  if (strlen(t) < 2) return;
  int at = Q.nrecent < HISTORY ? Q.nrecent : HISTORY - 1; for (int i = 0; i < Q.nrecent; i++) if (!strcasecmp(Q.recent[i], t)) at = i;
  memmove(Q.recent[1], Q.recent[0], (size_t)at * 128); snprintf(Q.recent[0], 128, "%s", t); if (at == Q.nrecent) Q.nrecent++;
  char p[1200]; hist_path(p, sizeof p); FILE *f = fopen(p, "rb"); char b[8192]; size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0; if (f) fclose(f); b[n] = 0;
  cJSON *j = n ? cJSON_Parse(b) : NULL; if (!j) j = cJSON_CreateObject();
  cJSON *a = cJSON_CreateArray(); for (int i = 0; i < Q.nrecent; i++) cJSON_AddItemToArray(a, cJSON_CreateString(Q.recent[i]));
  cJSON_DeleteItemFromObject(j, S.user_id); cJSON_AddItemToObject(j, S.user_id, a);
  char *s = cJSON_PrintUnformatted(j); cJSON_Delete(j); f = s ? fopen(p, "wb") : NULL; if (f) { fputs(s, f); fclose(f); } free(s);
}

/* ---------- asking ---------- */
static void work(void *ud) { Job *j = ud;
  j->rc = aio_search(&S, j->term, "Movie,Series", &j->titles, &j->e);
  if (!j->rc) aio_search(&S, j->term, "Person", &j->people, NULL); }
static void done(void *ud) {
  Job *j = ud;
  if (j->gen == Q.gen) {
    if (j->rc) { Q.g.state = 3; snprintf(Q.err, sizeof Q.err, "%s", j->e.msg); }
    else { int n = j->titles.count; grid_take(&Q.g, &j->titles, 0); grid_take(&Q.g, &j->people, 1); Q.g.l.total = Q.g.l.count;
      fprintf(stderr, "[search] %d titles, %d people\n", n, Q.g.l.count - n); }
    screen_redraw(); }
  aio_items_free(&j->titles); aio_items_free(&j->people); free(j);
}
static void changed(void) { Q.dueAt = ui_time() + DEBOUNCE_S; screen_redraw_after((int)(DEBOUNCE_S * 1000) + 10); }
static void ask_now(void) {
  Q.dueAt = 0; Q.gen++; snprintf(Q.asked, sizeof Q.asked, "%s", Q.term);
  if (strlen(Q.term) < 2) { grid_clear(&Q.g); return; }
  Q.g.state = Q.g.l.count ? 2 : 1; /* (the old results stay until the new ones come: keepPreviousData) */
  Job *j = calloc(1, sizeof *j); j->gen = Q.gen; snprintf(j->term, sizeof j->term, "%s", Q.term); net_job(work, done, j);
}

void search_open(void) {
  Q.term[0] = Q.asked[0] = 0; Q.zone = Z_OSK; Q.gen++; Q.dueAt = 0; grid_clear(&Q.g); memset(&Q.osk, 0, sizeof Q.osk);
  if (plat_text_input()) { Q.osk.r = 5; Q.osk.c = 3; }
  hist_load(); screen_push(&searchScreen);
}
static void leave(void) { Q.gen++; }

/* ---------- keys ---------- */
static void pt_grid(int i, int b) { Q.zone = Z_GRID; Q.g.focus = i; }
static void pt_recent(int i, int b) { Q.zone = Z_RECENT; Q.recentFocus = i; }
static void sync(void) { if (Q.osk.pointed) { Q.osk.pointed = 0; Q.zone = Z_OSK; } }
static int results(void) { return Q.term[0] ? Q.g.state == 2 && Q.g.l.count : Q.nrecent; }
static void key(int k) {
  sync();
  int cols = grid_cols(UI_W - SAFE_X - 1000);
  if (Q.zone == Z_OSK) {
    if (k == K_RIGHT && Q.osk.c == (Q.osk.r < 5 ? 9 : 3) && results()) { Q.zone = Q.term[0] ? Z_GRID : Z_RECENT; return; }
    if (k == K_BACK && !Q.term[0]) { screen_pop(); return; }
    char before[128]; snprintf(before, sizeof before, "%s", Q.term);
    int r = osk_key(&Q.osk, k, Q.term, sizeof Q.term);
    if (strcmp(before, Q.term)) changed();
    if (r == 2) { if (Q.dueAt || strcmp(Q.asked, Q.term)) ask_now(); hist_add(Q.term); if (results()) Q.zone = Q.term[0] ? Z_GRID : Z_RECENT; }
    return; }
  if (k == K_BACK) { Q.zone = Z_OSK; return; }
  if (Q.zone == Z_RECENT) {
    if (k == K_UP && Q.recentFocus > 0) Q.recentFocus--; else if (k == K_DOWN && Q.recentFocus < Q.nrecent - 1) Q.recentFocus++;
    else if (k == K_LEFT) Q.zone = Z_OSK;
    else if (k == K_OK && Q.recentFocus < Q.nrecent) { snprintf(Q.term, sizeof Q.term, "%s", Q.recent[Q.recentFocus]); ask_now(); Q.zone = Z_OSK; }
    return; }
  if (k == K_OK) { AioItem *it = grid_item(&Q.g); if (it) { hist_add(Q.term); open_any(it); } else if (Q.g.state == 3) ask_now(); return; }
  if (!grid_key(&Q.g, cols, k) && k == K_LEFT) Q.zone = Z_OSK;
}
static void text(const char *t) { text_append(Q.term, sizeof Q.term, t); changed(); }

/* ---------- drawing ---------- */
static void draw(void) {
  sync();
  if (Q.dueAt && ui_time() >= Q.dueAt) ask_now();
  gfx_rect(0, 0, UI_W, UI_H, C_BG);
  page_head("Search");
  float x = SAFE_X, y = 260;
  /* the field */
  gfx_rrect(x, y, OSK_W, 72, 16, C_SUBTLE); gfx_rrect_outline(x, y, OSK_W, 72, 16, 2, Q.zone == Z_OSK ? RGBA(255, 255, 255, 179) : C_LINE);
  icon(IC_SEARCH, x + 20, y + 20, 32, C_MUTED_HI);
  gfx_push_clip(x + 64, y, OSK_W - 84, 72);
  float tw = text_width(Q.term, 26, 0), avail = OSK_W - 92, sx = tw > avail ? avail - tw : 0;
  if (Q.term[0]) tdraw(Q.term, x + 68 + sx, y + 17, 26, 38, 0, C_WHITE); else tdraw("Movies, shows or people", x + 68, y + 17, 26, 38, 0, RGBA(255, 255, 255, 77));
  if (Q.zone == Z_OSK && fmod(ui_time(), 1.0) < 0.55) gfx_rect(x + 70 + sx + tw, y + 18, 3, 36, C_WHITE);
  gfx_pop_clip(); if (Q.zone == Z_OSK) screen_redraw_after(250);
  osk_draw(&Q.osk, x, y + 110, Q.zone == Z_OSK, "Search");
  tdraw(plat_text_input() ? "Type with your keyboard" : "Back deletes  \xc2\xb7  Right goes to the results", x, y + 110 + OSK_H + 24, 22, 30, 0, C_MUTED);
  /* the results */
  float rx = 1000, rw = UI_W - SAFE_X - rx, ry = 180;
  if (!Q.term[0]) {
    tdraw("Recent searches", rx, ry, 32, 40, 1, C_WHITE);
    if (!Q.nrecent) tdraw("What you search for shows here.", rx, ry + 64, 26, 38, 0, C_MUTED);
    for (int i = 0; i < Q.nrecent; i++) { float iy = ry + 64 + i * 64; int f = Q.zone == Z_RECENT && Q.recentFocus == i; anim_fade(&Q.recentF[i], f, 16);
      if (Q.recentF[i] > 0.01f) gfx_rrect(rx - 16, iy, rw, 56, 28, col_alpha(RGBA(255, 255, 255, 38), Q.recentF[i]));
      icon(IC_CLOCK, rx, iy + 14, 28, C_MUTED); tdraw_fit(Q.recent[i], rx + 44, iy + 12, 26, 32, f, f ? C_WHITE : C_FG, rw - 80);
      hit_add(rx - 16, iy, rw, 56, pt_recent, i, 0); }
  } else if (strlen(Q.term) < 2) tdraw("Type at least 2 letters.", rx, ry + 8, 26, 38, 0, C_MUTED);
  else if (Q.g.state == 2 && !Q.g.l.count) { char b[200]; snprintf(b, sizeof b, "Nothing found for \"%s\".", Q.asked); tdraw_fit(b, rx, ry + 8, 26, 38, 0, C_MUTED, rw); }
  else grid_draw(&Q.g, rx, ry + 10, rw, UI_H - ry - 10, Q.zone == Z_GRID, pt_grid);
  overlays_draw();
}
const Screen searchScreen = { key, draw, NULL, leave, text, NULL };
