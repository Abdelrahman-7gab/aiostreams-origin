/* The title page (mockup 3, FEATURES.md Item): backdrop, title or logo, meta, overview; Play / Resume <SxEy>,
   Restart, Versions, Favourite; for a series the season tabs and the episode row with watched and progress
   marks. Holding OK on Play, Restart or an episode does the opposite of what Play does (FEATURES.md 4.1). */
#include "screens/app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { B_PLAY, B_RESTART, B_VERSIONS, B_FAV };
static struct {
  int gen, loaded, watchSeen, series; AioItem it; char err[200];
  AioItemList seasons, eps; int season, epsLoading; AioItem next; int hasNext; /* the series' next-up episode */
  int zone, btn, ep; float btnF[4], seasonF[16], *epF; int epCap; float esx, ssx; Hold hold; int holdOn; /* holdOn: what the hold is on (zone*100 + index) */
} I;
typedef struct { int gen, rc, kind, found; char id[80], season[80]; AioItem it, next; AioItemList seasons, eps; AioErr e; } Job;

static void episodes(int si);
static int is_series(void) { return I.it.type && !strcmp(I.it.type, "Series"); }
/* what Play plays: the next-up episode, else the first episode in view, else the title itself */
static AioItem *target(void) {
  if (!is_series()) return &I.it;
  if (I.hasNext) return &I.next;
  return I.eps.count ? &I.eps.items[0] : NULL;
}
static void work(void *ud) {
  Job *j = ud;
  if (j->kind == 0) { j->rc = aio_item(&S, j->id, &j->it, &j->e);
    if (!j->rc && j->it.type && !strcmp(j->it.type, "Series")) { aio_seasons(&S, j->id, &j->seasons, &j->e); aio_series_next_up(&S, j->id, &j->next, &j->found, NULL); } }
  else j->rc = aio_episodes(&S, j->id, j->season, &j->eps, &j->e);
}
static void done(void *ud) {
  Job *j = ud;
  if (j->gen != I.gen) { aio_item_free(&j->it); aio_item_free(&j->next); aio_items_free(&j->seasons); aio_items_free(&j->eps); free(j); return; }
  if (j->kind == 0) {
    if (j->rc) { snprintf(I.err, sizeof I.err, "%s", j->e.msg); fprintf(stderr, "[item] failed: %s\n", j->e.msg); }
    else { aio_item_free(&I.it); I.it = j->it; memset(&j->it, 0, sizeof j->it); I.loaded = 1;
      aio_items_free(&I.seasons); I.seasons = j->seasons; memset(&j->seasons, 0, sizeof j->seasons);
      aio_item_free(&I.next); I.next = j->next; I.hasNext = j->found; memset(&j->next, 0, sizeof j->next);
      if (is_series() && I.seasons.count) { /* the opening season: next up's, else the first unplayed regular one */
        int si = -1;
        for (int i = 0; i < I.seasons.count && si < 0; i++) if (I.hasNext && I.next.season_id && I.seasons.items[i].id && !strcmp(I.seasons.items[i].id, I.next.season_id)) si = i;
        for (int i = 0; i < I.seasons.count && si < 0; i++) if (I.seasons.items[i].index_number > 0 && !I.seasons.items[i].played) si = i;
        if (I.eps.count && I.season < I.seasons.count) si = I.season; /* (a reload keeps the season in view) */
        episodes(si < 0 ? 0 : si); }
      fprintf(stderr, "[item] %s, %d seasons%s\n", I.it.type ? I.it.type : "?", I.seasons.count, I.hasNext ? ", has next up" : ""); }
  } else if (j->kind == 1) {
    I.epsLoading = 0;
    if (!j->rc) { aio_items_free(&I.eps); I.eps = j->eps; memset(&j->eps, 0, sizeof j->eps);
      if (I.epCap < I.eps.count) { I.epF = realloc(I.epF, (size_t)I.eps.count * sizeof *I.epF); I.epCap = I.eps.count; }
      memset(I.epF, 0, (size_t)I.eps.count * sizeof *I.epF);
      I.ep = 0; for (int i = 0; i < I.eps.count; i++) if (I.hasNext && I.next.id && !strcmp(I.eps.items[i].id, I.next.id)) I.ep = i; }
  } else if (j->rc) { /* favourite failed: back as it was */
    I.it.favorite = !I.it.favorite; toast("Could not change your favourites"); }
  free(j); screen_redraw();
}
static void load(void) { Job *j = calloc(1, sizeof *j); j->gen = I.gen; snprintf(j->id, sizeof j->id, "%s", I.it.id); net_job(work, done, j); }
static void episodes(int si) {
  if (si < 0 || si >= I.seasons.count) return; I.season = si; I.epsLoading = 1;
  Job *j = calloc(1, sizeof *j); j->gen = I.gen; j->kind = 1; snprintf(j->id, sizeof j->id, "%s", I.it.id); snprintf(j->season, sizeof j->season, "%s", I.seasons.items[si].id);
  net_job(work, done, j);
}
static void fav_work(void *ud) { Job *j = ud; j->rc = aio_set_favourite(&S, j->id, j->found, &j->e); }

void item_open(const AioItem *it) {
  I.gen++; aio_item_free(&I.it); aio_item_free(&I.next); aio_items_free(&I.seasons); aio_items_free(&I.eps);
  item_copy(&I.it, it); I.loaded = I.hasNext = 0; I.err[0] = 0; I.zone = I.btn = I.ep = 0; I.season = 0; I.esx = I.ssx = 0; I.watchSeen = app_watch_changed;
  memset(I.btnF, 0, sizeof I.btnF); memset(I.seasonF, 0, sizeof I.seasonF);
  fprintf(stderr, "[item] open %s\n", it->type ? it->type : "?");
  load(); screen_push(&itemScreen);
}
static void enter(void) {
  if (I.watchSeen != app_watch_changed) { I.watchSeen = app_watch_changed; load(); } /* back from the player: progress and next up again */
}
static void leave(void) { I.hold.down = 0; }

/* the pointer (ui/hit.h) */
static void pt_btn(int i, int b) { I.zone = 0; I.btn = i; }
static void pt_season(int i, int b) { I.zone = 1; if (i != I.season) episodes(i); }
static void pt_ep(int i, int b) { I.zone = 2; I.ep = i; }
static int buttons(int *ids) {
  int n = 0; AioItem *t = target(); ids[n++] = B_PLAY;
  if (t && resume_ms(t) > 0) ids[n++] = B_RESTART;
  ids[n++] = B_VERSIONS; ids[n++] = B_FAV; return n;
}
static void act(int held) {
  int ids[4]; buttons(ids);
  if (I.zone == 0) { AioItem *t = target(); if (!t) { toast("Nothing to play yet"); return; }
    switch (ids[I.btn]) {
      case B_PLAY: play_item(t, resume_ms(t), held, 0); break;
      case B_RESTART: play_item(t, 0, held, 0); break;
      case B_VERSIONS: play_item(t, resume_ms(t), 0, 1); break;
      case B_FAV: { I.it.favorite = !I.it.favorite; Job *j = calloc(1, sizeof *j); j->gen = I.gen; j->kind = 2; j->found = I.it.favorite; snprintf(j->id, sizeof j->id, "%s", I.it.id); net_job(fav_work, done, j);
        toast(I.it.favorite ? "Added to favourites" : "Removed from favourites"); break; } } }
  else if (I.zone == 1) episodes(I.season);
  else if (I.zone == 2 && I.ep < I.eps.count) { AioItem *e = &I.eps.items[I.ep]; play_item(e, resume_ms(e), held, 0); }
}
static int holds(void) { int ids[4]; buttons(ids); return (I.zone == 0 && (ids[I.btn] == B_PLAY || ids[I.btn] == B_RESTART)) || I.zone == 2; }
static void key(int k) {
  if (k == K_OK && holds()) { hold_down(&I.hold); I.holdOn = I.zone * 100 + (I.zone ? I.ep : I.btn); return; }
  if (I.hold.down) return;
  int ids[4], nb = buttons(ids), ser = is_series() && I.seasons.count;
  if (k == K_BACK) { screen_pop(); return; }
  if (I.zone == 0) {
    if (k == K_LEFT && I.btn > 0) I.btn--; else if (k == K_RIGHT && I.btn < nb - 1) I.btn++;
    else if (k == K_DOWN && ser) I.zone = I.seasons.count > 1 ? 1 : 2;
    else if (k == K_OK) act(0); }
  else if (I.zone == 1) {
    if (k == K_LEFT && I.season > 0) episodes(I.season - 1); else if (k == K_RIGHT && I.season < I.seasons.count - 1) episodes(I.season + 1);
    else if (k == K_UP) I.zone = 0; else if (k == K_DOWN && I.eps.count) I.zone = 2; }
  else {
    if (k == K_LEFT && I.ep > 0) I.ep--; else if (k == K_RIGHT && I.ep < I.eps.count - 1) I.ep++;
    else if (k == K_UP) I.zone = I.seasons.count > 1 ? 1 : 0; }
  if (I.btn >= nb) I.btn = nb - 1;
}
static void keyup(int k) { if (k == K_OK && hold_up(&I.hold) && I.holdOn == I.zone * 100 + (I.zone ? I.ep : I.btn)) act(0); }

static void ep_card(int i, float x, float y, float z) {
  AioItem *e = &I.eps.items[i]; char u[1200], b[200]; float w = 400, h = 225; int up = I.hasNext && I.next.id && !strcmp(e->id, I.next.id);
  gfx_push_opacity(0.85f + 0.15f * z);
  gfx_push_xform(x + w / 2, y + h / 2, 1 + 0.08f * z, 0, 0); ring(x, y, w, h, 12, z);
  if (up && z < 0.5f) gfx_rrect_outline(x - 3, y - 3, w + 6, h + 6, 15, 3, RGBA(255, 255, 255, 89));
  gfx_rrect(x, y, w, h, 12, C_SURFACE);
  if (aio_landscape_url(&S, e, 400, u, sizeof u)) picture(u, x, y, w, h, 12, 1);
  if (e->position_ticks > 0 && e->runtime_ticks > 0 && !e->played) { gfx_push_clip(x, y, w, h); gfx_rect(x, y + h - 8, w, 8, RGBA(0, 0, 0, 153)); gfx_rect(x, y + h - 8, w * (float)e->position_ticks / e->runtime_ticks, 8, C_WHITE); gfx_pop_clip(); }
  if (e->played) { gfx_rrect(x + w - 52, y + 12, 40, 40, 20, C_WHITE); icon(IC_CHECK, x + w - 46, y + 18, 28, C_BLACK); }
  if (up) { float tw = text_width("Up next", 18, 1) + 24; gfx_rrect(x + 12, y + 12, tw, 30, 15, C_WHITE); tdraw("Up next", x + 24, y + 12, 18, 30, 1, C_BLACK); }
  gfx_pop_xform();
  float ty = y + h + 14 + 14 * z;
  snprintf(b, sizeof b, "%d. %s", e->index_number, e->name ? e->name : ""); tdraw_fit(b, x, ty, 24, 32, 1, C_WHITE, w);
  char rt[40] = ""; if (e->runtime_ticks) fmt_runtime(rt, sizeof rt, e->runtime_ticks);
  char dt[40] = ""; if (e->aired_at) { time_t t = (time_t)e->aired_at; struct tm tm; gmtime_r(&t, &tm); strftime(dt, sizeof dt, "%d %b %Y", &tm); if (dt[0] == '0') memmove(dt, dt + 1, strlen(dt)); }
  snprintf(b, sizeof b, "%s%s%s", rt, rt[0] && dt[0] ? " \xc2\xb7 " : "", dt); tdraw_fit(b, x, ty + 32, 22, 30, 0, C_MUTED, w);
  gfx_pop_opacity();
}
static void draw(void) {
  gfx_rect(0, 0, UI_W, UI_H, C_BG);
  if (hold_fired(&I.hold) && I.holdOn == I.zone * 100 + (I.zone ? I.ep : I.btn)) act(1);
  char u[1200], b[300], c[24];
  if (aio_backdrop_url(&S, &I.it, 1280, u, sizeof u)) picture(u, 300, 0, 1620, UI_H, 0, 1);
  gfx_rrect_grad(0, 0, 300, UI_H, 0, C_BG, C_BG, 0);
  gfx_rrect_grad(300, 0, 180, UI_H, 0, C_BG, RGBA(7, 7, 7, 235), 0);
  gfx_rrect_grad(480, 0, 672, UI_H, 0, RGBA(7, 7, 7, 235), RGBA(7, 7, 7, 89), 0);
  gfx_rrect_grad(1152, 0, 768, UI_H, 0, RGBA(7, 7, 7, 89), RGBA(7, 7, 7, 26), 0);
  gfx_rrect_grad(0, UI_H / 2, UI_W, UI_H / 4, 0, RGBA(7, 7, 7, 0), RGBA(7, 7, 7, 153), 1);
  gfx_rrect_grad(0, UI_H * 3 / 4, UI_W, UI_H / 4, 0, RGBA(7, 7, 7, 153), C_BG, 1);
  logo(SAFE_X, SAFE_Y + 10, 52, C_WHITE); tdraw("AIOStreams", SAFE_X + 68, SAFE_Y + 17, 30, 38, 1, C_WHITE);
  float x = SAFE_X, y = 150;
  /* the title: its logo picture when it has one */
  ImgTex lt; int hasLogo = aio_image_url(&S, I.it.id, "Logo", I.it.tag_logo, 800, u, sizeof u) && img_get(u, px_of(800), px_of(160), &lt) > 0;
  if (hasLogo) { float h = 140, w = h * lt.w / lt.h; if (w > 800) { w = 800; h = w * lt.h / lt.w; } gfx_image(lt.tex, x, y + 140 - h, w, h, 0, C_WHITE); y += 160; }
  else if (is_series()) { tdraw_fit(I.it.name ? I.it.name : "", x, y, 80, 88, 1, C_WHITE, 1100); y += 112; } /* (one line: the seasons need the room) */
  else { int n = text_draw_wrap(I.it.name ? I.it.name : "", x, y, 80, 1, C_WHITE, 1100, 2, 88); y += n * 88 + 24; }
  float mx = x; int n = 0;
#define SEP() do { if (n++) { mx += 16; mx += tdraw("\xe2\x80\xa2", mx, y, 24, 32, 0, RGBA(255, 255, 255, 89)) + 16; } } while (0)
  if (I.it.year > 0) { SEP(); snprintf(b, sizeof b, "%d", I.it.year); mx += tdraw(b, mx, y, 24, 32, 0, C_FG); }
  if (I.it.official_rating) { SEP(); float w = text_width(I.it.official_rating, 20, 1) + 16; gfx_rrect_outline(mx, y + 1, w, 30, 6, 2, RGBA(255, 255, 255, 102)); tdraw(I.it.official_rating, mx + 8, y + 1, 20, 30, 1, C_FG); mx += w; }
  if (is_series() && I.seasons.count) { SEP(); snprintf(b, sizeof b, "%d Season%s", I.seasons.count, I.seasons.count > 1 ? "s" : ""); mx += tdraw(b, mx, y, 24, 32, 0, C_FG); }
  if (I.it.runtime_ticks > 0) { SEP(); fmt_runtime(b, sizeof b, I.it.runtime_ticks); mx += tdraw(b, mx, y, 24, 32, 0, C_FG); }
  if (I.it.community_rating > 0) { SEP(); snprintf(b, sizeof b, "\xe2\x98\x85 %.1f", I.it.community_rating); mx += tdraw(b, mx, y, 24, 32, 1, C_AMBER); }
#undef SEP
  y += 56;
  if (I.it.genres) { snprintf(b, sizeof b, "%s", I.it.genres); for (char *p = b; (p = strstr(p, ", ")); ) { memmove(p + 4, p + 2, strlen(p + 2) + 1); memcpy(p, " \xc2\xb7 ", 4); p += 4; }
    tdraw_fit(b, x, y, 26, 38, 0, C_FG2, 1000); y += 44; }
  if (I.it.overview) y += text_draw_wrap(I.it.overview, x, y, 26, 0, C_FG2, 1000, is_series() ? 2 : 4, 38) * 38;
  if (!I.loaded) { if (I.err[0]) tdraw(I.err, x, y + 40, 26, 38, 0, RGB(255, 140, 140)); else spinner(x + 30, y + 80, 22, C_WHITE); overlays_draw(); return; }
  y = is_series() ? 480 : y + 40;
  /* actions */
  AioItem *t = target(); long long rm = t ? resume_ms(t) : 0; int ids[4], nb = buttons(ids); float bx = x;
  for (int i = 0; i < nb; i++) { int f = I.zone == 0 && I.btn == i; anim_fade(&I.btnF[i], f, 16);
    const char *lab = ""; int ic = -1, st = BTN_OUTLINE;
    if (ids[i] == B_PLAY) { ep_code(t ? t : &I.it, c, sizeof c); st = BTN_WHITE; ic = IC_PLAY;
      if (rm > 0) snprintf(b, sizeof b, c[0] ? "Resume %s" : "Resume", c); else snprintf(b, sizeof b, c[0] ? "Play %s" : "Play", c); lab = b; }
    else if (ids[i] == B_RESTART) { lab = "Restart"; ic = IC_RESTART; }
    else if (ids[i] == B_VERSIONS) { lab = "Versions"; ic = IC_LAYERS; }
    else ic = I.it.favorite ? IC_HEART : IC_HEART_O;
    float bw = button(bx, y, 88, ic, ids[i] == B_FAV ? NULL : lab, st, I.btnF[i]);
    if (f && I.hold.down && holds()) { float p = hold_progress(&I.hold); gfx_rrect(bx + 20, y + 88 + 12, (bw - 40) * p, 4, 2, C_WHITE); }
    hit_add(bx, y, bw, 88, pt_btn, i, 0); bx += bw + 24; }
  y += 88 + 22;
  if (t && rm > 0 && t->runtime_ticks > 0) { bar(x, y + 12, 220, 6, (float)(rm * AIO_TICKS_PER_MS) / t->runtime_ticks, RGBA(255, 255, 255, 51), C_WHITE);
    char left[48]; fmt_left(left, sizeof left, t->runtime_ticks - rm * AIO_TICKS_PER_MS);
    snprintf(b, sizeof b, "%s%s%s", left, t != &I.it && t->name ? " \xc2\xb7 " : "", t != &I.it && t->name ? t->name : ""); tdraw_fit(b, x + 236, y, 22, 30, 0, C_MUTED_HI, 900); }
  else tdraw(SET.autoplay_first ? "Hold OK on Play to choose a version" : "Hold OK on Play to play the first version", x, y, 22, 30, 0, C_MUTED);
  /* seasons and episodes */
  if (is_series() && I.seasons.count) {
    float sy = 668, sx = x;
    if (I.seasons.count > 1) for (int i = 0; i < I.seasons.count && i < 16; i++) { const char *nm = I.seasons.items[i].name ? I.seasons.items[i].name : "Season";
      float pw = text_width(nm, 24, 1) + 56; int f = I.zone == 1 && I.season == i; anim_fade(&I.seasonF[i], f, 16);
      gfx_push_xform(sx + pw / 2, sy + 28, 1 + 0.06f * I.seasonF[i], 0, 0); ring(sx, sy, pw, 56, 28, I.seasonF[i]);
      if (i == I.season) gfx_rrect(sx, sy, pw, 56, 28, RGBA(255, 255, 255, 38));
      tdraw(nm, sx + 28, sy + 12, 24, 32, 1, i == I.season ? C_WHITE : C_MUTED_HI); gfx_pop_xform(); hit_add(sx, sy, pw, 56, pt_season, i, 0); sx += pw + 8; }
    float ey = I.seasons.count > 1 ? 752 : 680, step = 432;
    if (I.epsLoading && !I.eps.count) spinner(x + 40, ey + 100, 22, C_WHITE);
    float want = I.ep > 0 ? (I.ep - 1) * step : 0; anim_to(&I.esx, want, 12);
    gfx_push_clip(0, ey - 40, UI_W, UI_H - ey + 40);
    for (int i = 0; i < I.eps.count; i++) { float ex = x + i * step - I.esx; if (ex < -step || ex > UI_W) continue;
      int f = I.zone == 2 && I.ep == i; anim_fade(&I.epF[i], f, 14); ep_card(i, ex, ey, I.epF[i]); hit_add(ex, ey, 400, 225, pt_ep, i, 0); }
    gfx_pop_clip();
  }
  overlays_draw();
}
const Screen itemScreen = { key, draw, enter, leave, NULL, keyup };
