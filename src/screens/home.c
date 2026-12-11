/* Home (mockup 2, FEATURES.md Home): the top nav, a hero of the focused title over its backdrop, Continue
   Watching (Resume + Next Up merged, with progress) and one row per library. Rows load as focus nears them
   (first page 20, then 60 at a time), only the cards on screen ask for their pictures, and every answer is
   dropped when Home was reset since it was asked (gen). */
#include "screens/app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAXROWS 24
#define CARD_GAP 32.0f
#define ROWS_Y 640.0f
typedef struct { char title[96]; int cw; AioItem view; AioItemList l; int state, paging, focus; float sx, *zf; int zcap; } Row; /* state: 0 idle, 1 loading, 2 loaded, 3 failed */
static struct {
  int gen, started, viewsState, watchSeen; char err[200];
  Row rows[MAXROWS]; int nrows, fr, nav; /* fr: the focused row; nav: focus in the top nav (tab index), -1 none */
  float vy, navF[5], heroA; char heroUrl[1200], heroShown[1200]; double focusAt; Hold hold;
  int confirm, confirmBtn; float confirmF[2];
} H;

typedef struct { int gen, row, start, rc, cw; AioItem view; AioItemList l, views; AioErr e; AioPrefs prefs; } Job; /* (the job's own copy of the row's library) */

/* ---------- loading ---------- */
static void views_work(void *ud) { Job *j = ud; j->rc = aio_views(&S, &j->views, &j->e); }
static void rows_load(int r);
static void views_done(void *ud) {
  Job *j = ud;
  if (j->gen != H.gen) { aio_items_free(&j->views); free(j); return; }
  if (j->rc) {
    H.viewsState = 3; snprintf(H.err, sizeof H.err, "%s", j->rc == AIO_ERR_NET ? "Can't reach the server" : j->e.msg);
    fprintf(stderr, "[home] libraries failed: %d %s\n", j->rc, j->e.msg);
    if (j->rc == AIO_ERR_AUTH) { toast("Your sign-in has ended. Sign in again."); S.token[0] = 0; app_save_session(); signin_open(); }
    free(j); screen_redraw(); return; }
  H.viewsState = 2;
  for (int i = 0; i < j->views.count && H.nrows < MAXROWS; i++) {
    Row *r = &H.rows[H.nrows++]; memset(r, 0, sizeof *r);
    snprintf(r->title, sizeof r->title, "%s", j->views.items[i].name ? j->views.items[i].name : "Library");
    item_copy(&r->view, &j->views.items[i]); }
  fprintf(stderr, "[home] %d libraries\n", j->views.count);
  aio_items_free(&j->views); free(j);
  for (int r = 0; r < H.nrows && r < 3; r++) rows_load(r);
  screen_redraw();
}
static void row_done(void *ud);
static void row_work(void *ud) { Job *j = ud;
  j->rc = j->cw ? aio_continue_watching(&S, &j->l, &j->e) : aio_view_items(&S, &j->view, NULL, j->start, j->start ? 60 : 20, &j->l, &j->e); }
static void row_job(int i, int start) { Row *r = &H.rows[i]; Job *j = calloc(1, sizeof *j); j->gen = H.gen; j->row = i; j->start = start; j->cw = r->cw;
  if (!r->cw) item_copy(&j->view, &r->view); net_job(row_work, row_done, j); }
static void row_done(void *ud) {
  Job *j = ud; aio_item_free(&j->view);
  if (j->gen != H.gen) { aio_items_free(&j->l); free(j); return; }
  Row *r = &H.rows[j->row]; r->paging = 0;
  if (j->rc) { if (!j->start) r->state = 3; fprintf(stderr, "[home] row \"%s\" failed: %s\n", r->title, j->e.msg); }
  else if (!j->start) { aio_items_free(&r->l); r->l = j->l; r->state = 2; j->l.items = NULL; }
  else { /* the next page: append */
    AioItem *n = realloc(r->l.items, (size_t)(r->l.count + j->l.count + 1) * sizeof *n);
    if (n) { r->l.items = n; memcpy(n + r->l.count, j->l.items, (size_t)j->l.count * sizeof *n); r->l.count += j->l.count; r->l.total = j->l.total; free(j->l.items); j->l.items = NULL; }
    else aio_items_free(&j->l); }
  if (r->zcap < r->l.count + 1) { r->zf = realloc(r->zf, (size_t)(r->l.count + 1) * sizeof *r->zf); for (int i = r->zcap; i < r->l.count + 1; i++) r->zf[i] = 0; r->zcap = r->l.count + 1; }
  if (r->focus >= r->l.count) r->focus = r->l.count ? r->l.count - 1 : 0;
  free(j); screen_redraw();
}
static void rows_load(int i) {
  if (i < 0 || i >= H.nrows) return; Row *r = &H.rows[i]; if (r->state == 1 || r->state == 2) return;
  r->state = 1; row_job(i, 0);
}
static void page_more(Row *r, int i) {
  if (r->cw || r->paging || r->state != 2 || r->l.count >= r->l.total || r->focus < r->l.count - 6) return;
  r->paging = 1; row_job(i, r->l.count);
}
static void prefs_work(void *ud) { Job *j = ud; j->rc = aio_prefs_get(&S, &j->prefs, &j->e); }
static void prefs_done(void *ud) { Job *j = ud; if (!j->rc && j->gen == H.gen) { PREFS = j->prefs; prefs_loaded = 1;
    fprintf(stderr, "[home] next-episode autoplay %s\n", PREFS.next_episode_autoplay ? "on" : "off"); } free(j); }

static void reset(void) {
  H.gen++;
  for (int i = 0; i < H.nrows; i++) { aio_items_free(&H.rows[i].l); aio_item_free(&H.rows[i].view); free(H.rows[i].zf); }
  memset(H.rows, 0, sizeof H.rows); H.nrows = 1; H.fr = 0; H.nav = -1; H.vy = 0; H.heroUrl[0] = H.heroShown[0] = 0; H.err[0] = 0; H.confirm = 0;
  snprintf(H.rows[0].title, sizeof H.rows[0].title, "Continue Watching"); H.rows[0].cw = 1;
  H.viewsState = 1; H.watchSeen = app_watch_changed;
  Job *j = calloc(1, sizeof *j); j->gen = H.gen; net_job(views_work, views_done, j);
  rows_load(0);
  if (!prefs_loaded) { j = calloc(1, sizeof *j); j->gen = H.gen; net_job(prefs_work, prefs_done, j); }
}
void home_open(void) {
  while (screen_depth() > 1) screen_pop();
  H.started = 0; screen_replace(&homeScreen);
}
static void enter(void) {
  if (!aio_signed_in(&S)) return;
  if (!H.started) { H.started = 1; reset(); return; }
  if (H.watchSeen != app_watch_changed) { /* back from the player: Continue Watching again */
    H.watchSeen = app_watch_changed; Row *r = &H.rows[0]; if (r->state != 1) { r->state = 0; rows_load(0); } }
}

/* ---------- focus ---------- */
static int shown(int i) { Row *r = &H.rows[i]; return !(r->state == 2 && r->l.count == 0) && !(r->cw && r->state != 2); }
static int step_row(int from, int d) { for (int i = from + d; i >= 0 && i < H.nrows; i += d) if (shown(i)) return i; return -1; }
static AioItem *focused(void) { if (H.fr < 0 || H.fr >= H.nrows) return NULL; Row *r = &H.rows[H.fr]; return r->state == 2 && r->focus < r->l.count ? &r->l.items[r->focus] : NULL; }
static float card_w(const Row *r) { return r->cw ? 400 : 232; }
static float row_h(const Row *r) { return r->cw ? 64 + 225 + 90 + 56 : 64 + 348 + 56; }

static void activate(int held) {
  AioItem *it = focused(); if (!it) return;
  if (H.rows[H.fr].cw) play_item(it, resume_ms(it), held, 0); /* Continue: play (FEATURES.md Home Remote) */
  else item_open(it);
}
/* the pointer (ui/hit.h) */
static void pt_nav(int i, int b) { if (!H.confirm) H.nav = i; }
static void pt_card(int ri, int i) { if (H.confirm) return; H.nav = -1; H.fr = ri; H.rows[ri].focus = i; H.focusAt = ui_time(); page_more(&H.rows[ri], ri); }
static void pt_confirm(int i, int b) { H.confirmBtn = i; }
static const char *TABS[5] = { "Home", "Search", "Discover", "Favourites", "Settings" };
static const int TAB_IC[5] = { IC_HOME, IC_SEARCH, IC_COMPASS, IC_HEART, IC_GEAR };

static void key(int k) {
  if (H.confirm) {
    if (k == K_LEFT) H.confirmBtn = 0; else if (k == K_RIGHT) H.confirmBtn = 1;
    else if (k == K_BACK) H.confirm = 0;
    else if (k == K_OK) { if (H.confirmBtn == 0) screen_quit(); else H.confirm = 0; }
    return; }
  if (H.viewsState == 3) { if (k == K_OK) { H.started = 0; enter(); } else if (k == K_BACK) { H.confirm = 1; H.confirmBtn = 1; } return; }
  if (k == K_OK && H.nav < 0 && H.rows[H.fr].cw) { hold_down(&H.hold); return; }
  if (H.hold.down) return; /* (the held key's repeats) */
  if (H.nav >= 0) {
    if (k == K_LEFT && H.nav > 0) H.nav--; else if (k == K_RIGHT && H.nav < 4) H.nav++;
    else if (k == K_DOWN) { if (step_row(-1, 1) >= 0) { H.nav = -1; if (!shown(H.fr)) H.fr = step_row(-1, 1); } }
    else if (k == K_OK) { if (H.nav == 4) settings_open(); else if (H.nav > 0) toast("%s is coming soon", TABS[H.nav]); }
    else if (k == K_BACK) { H.confirm = 1; H.confirmBtn = 1; H.confirmF[0] = H.confirmF[1] = 0; }
    return; }
  Row *r = &H.rows[H.fr];
  if (k == K_LEFT && r->focus > 0) r->focus--;
  else if (k == K_RIGHT && r->focus < r->l.count - 1) { r->focus++; page_more(r, H.fr); }
  else if (k == K_UP) { int n = step_row(H.fr, -1); if (n >= 0) H.fr = n; else H.nav = 0; }
  else if (k == K_DOWN) { int n = step_row(H.fr, 1); if (n >= 0) H.fr = n; }
  else if (k == K_OK) activate(0);
  else if (k == K_BACK) H.nav = 0;
  else return;
  H.focusAt = ui_time();
  for (int i = H.fr - 1; i <= H.fr + 2; i++) rows_load(i);
}
static void keyup(int k) { if (k == K_OK && hold_up(&H.hold)) activate(0); }

/* ---------- drawing ---------- */
static void hero(void) {
  AioItem *it = focused();
  /* the backdrop follows focus once it rests 0.35 s (no picture per card flown past) */
  if (it && ui_time() - H.focusAt > 0.35) { char u[1200]; if (aio_backdrop_url(&S, it, 1280, u, sizeof u) && strcmp(u, H.heroUrl)) { snprintf(H.heroUrl, sizeof H.heroUrl, "%s", u); H.heroA = 0; } }
  else if (it) screen_redraw_after(360);
  float bx = 420, bw = 1500, bh = 700;
  if (H.heroShown[0]) picture(H.heroShown, bx, 0, bw, bh, 0, 1);
  if (H.heroUrl[0] && strcmp(H.heroUrl, H.heroShown)) {
    ImgTex t; if (img_get(H.heroUrl, px_of(bw), px_of(bh), &t) > 0) { anim_fade(&H.heroA, 1, 8); picture(H.heroUrl, bx, 0, bw, bh, 0, H.heroA);
      if (H.heroA >= 1) snprintf(H.heroShown, sizeof H.heroShown, "%s", H.heroUrl); } }
  gfx_rrect_grad(bx, 0, 260, bh, 0, C_BG, RGBA(7, 7, 7, 0), 0);                       /* BackdropFrame left fade */
  gfx_rrect_grad(0, 0, 672, bh, 0, C_BG, RGBA(7, 7, 7, 179), 0);                       /* shade-side */
  gfx_rrect_grad(672, 0, 576, bh, 0, RGBA(7, 7, 7, 179), RGBA(7, 7, 7, 0), 0);
  gfx_rrect_grad(0, bh - 462, UI_W, 231, 0, RGBA(7, 7, 7, 0), RGBA(7, 7, 7, 153), 1);  /* shade-bottom */
  gfx_rrect_grad(0, bh - 231, UI_W, 231, 0, RGBA(7, 7, 7, 153), C_BG, 1);
  gfx_rrect_grad(0, 0, UI_W, 240, 0, RGBA(7, 7, 7, 191), RGBA(7, 7, 7, 0), 1);       /* shade-top */
  if (!it) return;
  float x = SAFE_X, y = 210; int ep = it->type && !strcmp(it->type, "Episode");
  char kick[120]; snprintf(kick, sizeof kick, "%s", H.rows[H.fr].title); for (char *c = kick; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
  tdraw(kick, x, y, 20, 32, 1, C_MUTED_HI);
  tdraw_fit(ep && it->series_name ? it->series_name : it->name ? it->name : "", x, y + 44, 80, 88, 1, C_WHITE, 1100);
  /* meta: year · rating · kind · runtime · score */
  float mx = x, my = y + 152; char b[160]; int n = 0;
#define SEP() do { if (n++) { mx += 16; mx += tdraw("\xe2\x80\xa2", mx, my, 24, 32, 0, RGBA(255, 255, 255, 89)) + 16; } } while (0)
  if (ep) { char c[24]; SEP(); snprintf(b, sizeof b, "%s \xc2\xb7 %s", ep_code(it, c, sizeof c), it->name ? it->name : ""); mx += tdraw_fit(b, mx, my, 24, 32, 0, C_FG, 700); }
  if (it->year > 0) { SEP(); snprintf(b, sizeof b, "%d", it->year); mx += tdraw(b, mx, my, 24, 32, 0, C_FG); }
  if (it->official_rating) { SEP(); float w = text_width(it->official_rating, 20, 1) + 16; gfx_rrect_outline(mx, my + 1, w, 30, 6, 2, RGBA(255, 255, 255, 102)); tdraw(it->official_rating, mx + 8, my + 1, 20, 30, 1, C_FG); mx += w; }
  if (!ep && it->type) { SEP(); mx += tdraw(!strcmp(it->type, "Series") ? "Series" : !strcmp(it->type, "Movie") ? "Movie" : it->type, mx, my, 24, 32, 0, C_FG); }
  if (it->runtime_ticks > 0 && !ep) { SEP(); fmt_runtime(b, sizeof b, it->runtime_ticks); mx += tdraw(b, mx, my, 24, 32, 0, C_FG); }
  if (it->community_rating > 0) { SEP(); snprintf(b, sizeof b, "\xe2\x98\x85 %.1f", it->community_rating); mx += tdraw(b, mx, my, 24, 32, 1, C_AMBER); }
#undef SEP
  if (it->overview) text_draw_wrap(it->overview, x, my + 52, 26, 0, C_FG2, 880, 3, 38);
}
static void nav(void) {
  float x = SAFE_X, y = SAFE_Y;
  logo(x, y + 10, 52, C_WHITE); x += 68; x += tdraw("AIOStreams", x, y + 17, 30, 38, 1, C_WHITE) + 56;
  float w = 16; for (int i = 0; i < 5; i++) w += 56 + 40 + text_width(TABS[i], 24, 1) + (i ? 4 : 0);
  gfx_rrect(x, y, w, 72, 36, RGBA(11, 11, 11, 204)); gfx_rrect_outline(x, y, w, 72, 36, 2, C_LINE);
  float px = x + 8;
  for (int i = 0; i < 5; i++) { float pw = 56 + 40 + text_width(TABS[i], 24, 1); anim_fade(&H.navF[i], H.nav == i && !H.confirm, 16);
    gfx_push_xform(px + pw / 2, y + 36, 1 + 0.06f * H.navF[i], 0, 0); ring(px, y + 8, pw, 56, 28, H.navF[i]);
    if (i == 0) gfx_rrect(px, y + 8, pw, 56, 28, RGBA(255, 255, 255, 38));
    uint32_t c = i == 0 || H.navF[i] > 0.5f ? C_WHITE : C_MUTED_HI;
    icon(TAB_IC[i], px + 28, y + 22, 28, c); tdraw(TABS[i], px + 68, y + 20, 24, 32, 1, c);
    gfx_pop_xform(); hit_add(px, y + 8, pw, 56, pt_nav, i, 0); px += pw + 4; }
  time_t now = time(NULL); struct tm tm; localtime_r(&now, &tm); char clk[16]; strftime(clk, sizeof clk, "%H:%M", &tm);
  float ax = UI_W - SAFE_X - 64; tdraw(clk, ax - 24 - text_width(clk, 24, 1), y + 20, 24, 32, 1, C_MUTED_HI);
  gfx_rrect(ax, y + 4, 64, 64, 32, RGB(54, 54, 54)); char in[8] = { S.user_name[0] ? S.user_name[0] : '?', 0 }; if (in[0] >= 'a' && in[0] <= 'z') in[0] -= 32;
  tdraw_c(in, ax + 32, y + 17, 30, 38, 1, C_WHITE);
  screen_redraw_after((60 - tm.tm_sec) * 1000);
}
static void card(Row *r, int i, float x, float y, float z) {
  AioItem *it = &r->l.items[i]; float w = card_w(r), h = r->cw ? 225 : 348; char u[1200], b[160], c[24];
  gfx_push_opacity(0.85f + 0.15f * z);
  gfx_push_xform(x + w / 2, y + h / 2, 1 + 0.08f * z, 0, 0);
  ring(x, y, w, h, 12, z);
  gfx_rrect(x, y, w, h, 12, C_SURFACE);
  int has = r->cw ? aio_landscape_url(&S, it, 400, u, sizeof u) : aio_poster_url(&S, it, 240, u, sizeof u);
  if (!has || !picture(u, x, y, w, h, 12, 1)) {
    if (!has) { gfx_rrect_grad(x, y, w, h, 12, RGB(54, 54, 54), C_PAPER, 1); text_draw_wrap(it->name ? it->name : "", x + 20, y + h - 94, 26, 1, C_WHITE, w - 40, 2, 32); } }
  gfx_rrect_outline(x, y, w, h, 12, 1, RGBA(255, 255, 255, 13));
  if (r->cw) { double pct = it->played_pct > 0 ? it->played_pct / 100 : it->runtime_ticks ? (double)it->position_ticks / it->runtime_ticks : 0;
    if (it->position_ticks > 0) { gfx_push_clip(x, y, w, h); gfx_rect(x, y + h - 8, w, 8, RGBA(0, 0, 0, 153)); gfx_rect(x, y + h - 8, w * (float)pct, 8, C_WHITE); gfx_pop_clip(); } }
  if (it->played) { gfx_rrect(x + w - 52, y + 12, 40, 40, 20, C_WHITE); icon(IC_CHECK, x + w - 46, y + 18, 28, C_BLACK); }
  gfx_pop_xform();
  if (r->cw) { int ep = it->type && !strcmp(it->type, "Episode"); float ty = y + h + 14 + 14 * z;
    tdraw_fit(ep && it->series_name ? it->series_name : it->name ? it->name : "", x, ty, 24, 32, 1, z > 0.5f ? C_WHITE : C_FG, w);
    char left[48] = ""; if (it->position_ticks > 0 && it->runtime_ticks > it->position_ticks) fmt_left(left, sizeof left, it->runtime_ticks - it->position_ticks);
    if (ep) snprintf(b, sizeof b, "%s \xc2\xb7 %s", ep_code(it, c, sizeof c), left[0] ? left : "Up next"); else snprintf(b, sizeof b, "%s", left);
    tdraw_fit(b, x, ty + 32, 22, 30, 0, C_MUTED, w); }
  gfx_pop_opacity();
}
static void rows(void) {
  float target = 0; for (int i = 0; i < H.fr; i++) if (shown(i)) target += row_h(&H.rows[i]);
  anim_to(&H.vy, target, 12);
  gfx_push_clip(0, ROWS_Y - 30, UI_W, UI_H - ROWS_Y + 30);
  float y = ROWS_Y - H.vy;
  for (int ri = 0; ri < H.nrows && y < UI_H; ri++) {
    if (!shown(ri)) continue; Row *r = &H.rows[ri]; float rh = row_h(r);
    if (y + rh < ROWS_Y - 30) { y += rh; continue; }
    if (r->state == 0) rows_load(ri); /* scrolled into view */
    tdraw(r->title, SAFE_X, y, 32, 40, 1, C_WHITE);
    float cw = card_w(r), step = cw + CARD_GAP, cy = y + 64;
    if (r->state == 1) spinner(SAFE_X + 40, cy + 80, 22, C_WHITE);
    else if (r->state == 3) tdraw("This row could not be loaded.", SAFE_X, cy + 40, 24, 32, 0, C_MUTED);
    else {
      float want = r->focus > 0 ? (r->focus - 1) * step : 0; anim_to(&r->sx, want, 12);
      int first = (int)(r->sx / step) - 1, last = first + (int)(UI_W / step) + 3; if (first < 0) first = 0; if (last > r->l.count) last = r->l.count;
      for (int i = first; i < last; i++) { int f = ri == H.fr && H.nav < 0 && i == r->focus && !H.confirm; if (i < r->zcap) anim_fade(&r->zf[i], f, 14);
        card(r, i, SAFE_X + i * step - r->sx, cy, i < r->zcap ? r->zf[i] : f); hit_add(SAFE_X + i * step - r->sx, cy, cw, r->cw ? 225 : 348, pt_card, ri, i); }
      if (r->paging) spinner(SAFE_X + r->l.count * step - r->sx + 40, cy + 100, 18, C_WHITE);
    }
    y += rh;
  }
  gfx_pop_clip();
}
static void confirm(void) {
  gfx_rect(0, 0, UI_W, UI_H, RGBA(0, 0, 0, 191));
  float w = 760, h = 330, x = (UI_W - w) / 2, y = (UI_H - h) / 2;
  gfx_shadow(x, y + 32, w, h, 32, 80, RGBA(0, 0, 0, 204)); gfx_rrect(x, y, w, h, 32, C_PAPER); gfx_rrect_outline(x, y, w, h, 32, 2, C_LINE);
  tdraw_c("Exit AIOStreams?", UI_W / 2, y + 64, 48, 56, 1, C_WHITE);
  tdraw_c("You can come back to where you were.", UI_W / 2, y + 132, 26, 38, 0, C_MUTED);
  const char *lab[2] = { "Exit", "Cancel" }; float bw = button_w(72, -1, lab[0]) + 24 + button_w(72, -1, lab[1]), bx = UI_W / 2 - bw / 2;
  for (int i = 0; i < 2; i++) { anim_fade(&H.confirmF[i], H.confirmBtn == i, 16); float w = button(bx, y + 216, 72, -1, lab[i], i == 0 ? BTN_WHITE : BTN_OUTLINE, H.confirmF[i]); hit_add(bx, y + 216, w, 72, pt_confirm, i, 0); bx += w + 24; }
}
static void draw(void) {
  gfx_rect(0, 0, UI_W, UI_H, C_BG);
  if (hold_fired(&H.hold)) activate(1);
  hero(); nav();
  if (H.viewsState == 3) {
    tdraw_c(H.err, UI_W / 2, 700, 36, 44, 1, C_WHITE);
    tdraw_c("Press OK to try again", UI_W / 2, 760, 26, 38, 0, C_MUTED);
  } else if (H.viewsState == 1 && H.rows[0].state == 1) spinner(UI_W / 2, 800, 28, C_WHITE);
  else rows();
  if (!shown(H.fr) && H.nav < 0) { int n = step_row(-1, 1); if (n >= 0) H.fr = n; }
  if (H.confirm) confirm();
  overlays_draw();
}
const Screen homeScreen = { key, draw, enter, NULL, NULL, keyup };
