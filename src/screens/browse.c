/* Discover, Favourites and History (FEATURES.md Discover, Favourites, Activity / History): a bar of pills over a
   paged poster grid (60 a page, the next asked when focus reaches the last two rows).
   Discover: kind tabs (Movies / Shows / Collections), the catalog, the genre, the status filter and, on stock
     servers, the sort; the last catalog is kept on this TV (aiostreams-web-catalog).
   Favourites: tabs All / Movies / Shows, the sort (added by default) and a random pick.
   History: what was played, newest first (the stock fallback of history.ts; the AIOStreams day-grouped history
     and Now Playing are not here). */
#include "screens/app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE 60
enum { P_TAB, P_CATALOG, P_GENRE, P_STATUS, P_SORT, P_RANDOM };
typedef struct { int kind, arg; char label[96]; int sel; } Pill;
static const char *const KIND_LABEL[] = { "Movies", "Shows", "Collections" }, *const KIND_TYPE[] = { "Movie", "Series", "BoxSet" },
  *const KIND_COLL[] = { "movies", "tvshows", "boxsets" };
static const char *const FAV_LABEL[] = { "All", "Movies", "Shows" }, *const FAV_TYPE[] = { "Movie,Series", "Movie", "Series" };
static const char *const STATUS_LABEL[] = { "All", "Unwatched", "In progress", "Watched", "Favourites" },
  *const STATUS_FILTER[] = { NULL, "IsUnplayed", "IsResumable", "IsPlayed", "IsFavorite" };
/* sort-picker.tsx SORTS: name ascending, the rest descending */
static const char *const SORT_LABEL[] = { "Name", "Added", "Released", "Rating", "Runtime" },
  *const SORT_BY[] = { "SortName", "DateCreated,SortName", "PremiereDate,ProductionYear,SortName", "CommunityRating,SortName", "Runtime,SortName" };

static struct {
  int what, gen, tab, status, sort, inBar, bar, npill; Pill pills[12]; float pillF[12];
  AioItemList views, genres; int view, genre; /* view: index in views (-1 none); genre: index in genres (-1 all) */
  int viewsState; Grid g; char err[160];
} B;
typedef struct { int gen, kind, rc; AioItemList l; AioErr e; char view[80]; AioQuery q; char a[96], b[96], c[96], d[96]; } Job;
enum { J_VIEWS, J_GENRES, J_ITEMS, J_MORE, J_RANDOM };

static int stock(void) { return !S.is_aiostreams; }
static const AioItem *view(void) { return B.view >= 0 && B.view < B.views.count ? &B.views.items[B.view] : NULL; }
static int view_kind(const AioItem *v) { for (int i = 0; i < 3; i++) if (v->collection_type && !strcmp(v->collection_type, KIND_COLL[i])) return i; return -1; }
static int view_fits(const AioItem *v) { int k = view_kind(v); return k == B.tab || (k < 0 && B.tab != 2); } /* (an untyped catalog holds any kind but collections) */

/* ---------- jobs ---------- */
static void work(void *ud) { Job *j = ud;
  if (j->kind == J_VIEWS) j->rc = aio_views(&S, &j->l, &j->e);
  else if (j->kind == J_GENRES) j->rc = aio_genres(&S, j->view, &j->l, &j->e);
  else j->rc = aio_query(&S, &j->q, &j->l, &j->e); }
static void items(int more);
static void pick_genre(void) { /* a catalog that needs a genre gets "None", else the first (queries.ts) */
  B.genre = -1; const AioItem *v = view();
  if (!v || !v->genre_required || !B.genres.count) return;
  B.genre = 0; for (int i = 0; i < B.genres.count; i++) if (B.genres.items[i].name && !strcmp(B.genres.items[i].name, "None")) B.genre = i;
}
static void done(void *ud);
static void run(Job *j) { j->gen = B.gen; net_job(work, done, j); }
static void done(void *ud) {
  Job *j = ud;
  if (j->gen != B.gen || screen_top() != &browseScreen) { aio_items_free(&j->l); free(j); return; }
  if (j->kind == J_VIEWS) {
    if (j->rc) { B.g.state = 3; snprintf(B.err, sizeof B.err, "%s", j->e.msg); }
    else { aio_items_free(&B.views); B.views = j->l; memset(&j->l, 0, sizeof j->l); B.viewsState = 2; B.view = -1;
      const char *last = dset_get("catalog", "");
      for (int i = 0; i < B.views.count; i++) if (!strcmp(B.views.items[i].id, last)) { B.view = i; int k = view_kind(&B.views.items[i]); if (k >= 0) B.tab = k; }
      if (B.view < 0) for (int i = 0; i < B.views.count && B.view < 0; i++) if (view_fits(&B.views.items[i])) B.view = i;
      Job *n = calloc(1, sizeof *n); n->kind = J_GENRES; if (view()) snprintf(n->view, sizeof n->view, "%s", view()->id); run(n); } }
  else if (j->kind == J_GENRES) { aio_items_free(&B.genres); if (!j->rc) { B.genres = j->l; memset(&j->l, 0, sizeof j->l); } pick_genre(); items(0); }
  else if (j->kind == J_RANDOM) { if (!j->rc && j->l.count) open_any(&j->l.items[0]); else toast("Nothing to pick from"); }
  else if (j->rc) { if (j->kind == J_MORE) B.g.paging = 0; else B.g.state = 3; snprintf(B.err, sizeof B.err, "%s", j->e.msg); }
  else { grid_take(&B.g, &j->l, j->kind == J_MORE); fprintf(stderr, "[browse] %d of %d\n", B.g.l.count, B.g.l.total); }
  screen_redraw(); aio_items_free(&j->l); free(j);
}
static void query(Job *j) { /* the grid's query, strings copied into the job */
  AioQuery *q = &j->q; memset(q, 0, sizeof *q); q->limit = PAGE;
  if (B.what == BROWSE_DISCOVER) {
    const AioItem *v = view(); if (v) { snprintf(j->a, sizeof j->a, "%s", v->id); q->parent_id = j->a; }
    q->types = KIND_TYPE[B.tab]; q->filters = STATUS_FILTER[B.status];
    if (B.genre >= 0 && B.genre < B.genres.count) { snprintf(j->b, sizeof j->b, "%s", B.genres.items[B.genre].id); q->genre_id = j->b; }
    if (stock()) { q->sort_by = SORT_BY[B.sort]; q->sort_order = B.sort ? "Descending" : "Ascending"; } }
  else if (B.what == BROWSE_FAVOURITES) { q->types = FAV_TYPE[B.tab]; q->filters = "IsFavorite"; q->sort_by = SORT_BY[B.sort]; q->sort_order = B.sort ? "Descending" : "Ascending"; }
  else { q->types = "Movie,Episode"; q->filters = "IsPlayed"; q->sort_by = "DatePlayed"; q->sort_order = "Descending"; }
}
static void items(int more) {
  if (!more) { B.gen++; grid_clear(&B.g); B.g.state = 1; } else B.g.paging = 1;
  Job *j = calloc(1, sizeof *j); j->kind = more ? J_MORE : J_ITEMS; query(j); j->q.start = more ? B.g.l.count : 0; run(j);
}
static void random_pick(void) { /* random-pick.tsx: one at a random place in the whole list */
  if (B.g.state != 2 || !B.g.l.total) { toast("Nothing to pick from"); return; }
  Job *j = calloc(1, sizeof *j); j->kind = J_RANDOM; query(j); j->q.start = rand() % B.g.l.total; j->q.limit = 1; run(j);
}

void browse_open(int what) {
  B.gen++; grid_clear(&B.g); aio_items_free(&B.views); aio_items_free(&B.genres);
  B.what = what; B.tab = B.status = B.inBar = B.bar = 0; B.sort = what == BROWSE_FAVOURITES ? 1 : 0; B.view = B.genre = -1; B.viewsState = 0;
  memset(B.pillF, 0, sizeof B.pillF); screen_push(&browseScreen);
  if (what == BROWSE_DISCOVER) { B.g.state = 1; Job *j = calloc(1, sizeof *j); j->kind = J_VIEWS; run(j); } else items(0);
}
static void leave(void) { B.gen++; grid_clear(&B.g); aio_items_free(&B.views); aio_items_free(&B.genres); img_trim(); }

/* ---------- the bar ---------- */
static void pills(void) {
  int n = 0; Pill *p = B.pills;
  if (B.what == BROWSE_DISCOVER) {
    for (int i = 0; i < 3; i++) { int any = 0; for (int v = 0; v < B.views.count; v++) if (view_kind(&B.views.items[v]) == i || (view_kind(&B.views.items[v]) < 0 && i != 2)) any = 1;
      if (any || i == B.tab) p[n++] = (Pill){ P_TAB, i, "", B.tab == i }, snprintf(p[n - 1].label, 96, "%s", KIND_LABEL[i]); }
    const AioItem *v = view(); int nv = 0; for (int i = 0; i < B.views.count; i++) nv += view_fits(&B.views.items[i]);
    if (nv > 1) { p[n] = (Pill){ P_CATALOG, 0, "", 0 }; snprintf(p[n++].label, 96, "Catalog: %s", v && v->name ? v->name : "All"); }
    if (B.genres.count) { p[n] = (Pill){ P_GENRE, 0, "", 0 }; snprintf(p[n++].label, 96, "Genre: %s", B.genre >= 0 ? B.genres.items[B.genre].name : "All"); }
    p[n] = (Pill){ P_STATUS, 0, "", 0 }; snprintf(p[n++].label, 96, "Show: %s", STATUS_LABEL[B.status]);
    if (stock()) { p[n] = (Pill){ P_SORT, 0, "", 0 }; snprintf(p[n++].label, 96, "Sort: %s", SORT_LABEL[B.sort]); } }
  else if (B.what == BROWSE_FAVOURITES) {
    for (int i = 0; i < 3; i++) { p[n] = (Pill){ P_TAB, i, "", B.tab == i }; snprintf(p[n++].label, 96, "%s", FAV_LABEL[i]); }
    p[n] = (Pill){ P_SORT, 0, "", 0 }; snprintf(p[n++].label, 96, "Sort: %s", SORT_LABEL[B.sort]);
    p[n] = (Pill){ P_RANDOM, 0, "Random pick", 0 }; n++; }
  B.npill = n; if (B.bar >= n) B.bar = n ? n - 1 : 0;
}
static void pill_ok(const Pill *p) {
  if (p->kind == P_TAB) { if (B.tab == p->arg) return; B.tab = p->arg;
    if (B.what == BROWSE_DISCOVER) { const AioItem *v = view(); if (!v || !view_fits(v)) { B.view = -1; for (int i = 0; i < B.views.count && B.view < 0; i++) if (view_fits(&B.views.items[i])) B.view = i; }
      B.gen++; Job *j = calloc(1, sizeof *j); j->kind = J_GENRES; if (view()) snprintf(j->view, sizeof j->view, "%s", view()->id); grid_clear(&B.g); B.g.state = 1; run(j); return; }
    items(0); }
  else if (p->kind == P_CATALOG) { int n = B.views.count; for (int k = 1; k <= n; k++) { int i = (B.view + k) % n; if (view_fits(&B.views.items[i])) { B.view = i; break; } }
    if (view()) dset_set("catalog", view()->id, NULL);
    B.gen++; Job *j = calloc(1, sizeof *j); j->kind = J_GENRES; if (view()) snprintf(j->view, sizeof j->view, "%s", view()->id); grid_clear(&B.g); B.g.state = 1; run(j); }
  else if (p->kind == P_GENRE) { const AioItem *v = view(); int lo = v && v->genre_required ? 0 : -1; B.genre = B.genre + 1 >= B.genres.count ? lo : B.genre + 1; items(0); }
  else if (p->kind == P_STATUS) { B.status = (B.status + 1) % 5; items(0); }
  else if (p->kind == P_SORT) { static const int fav[] = { 1, 0, 2, 3, 1 }; /* favourites: added, name, released, rating */
    if (B.what == BROWSE_FAVOURITES) { int i = 0; while (fav[i] != B.sort) i++; B.sort = fav[i + 1]; } else B.sort = (B.sort + 1) % 5; items(0); }
  else random_pick();
}

/* ---------- keys ---------- */
static float gx(void) { return SAFE_X; }
static float gw(void) { return UI_W - 2 * SAFE_X; }
static void pt_pill(int i, int b) { B.inBar = 1; B.bar = i; }
static void pt_card(int i, int b) { B.inBar = 0; B.g.focus = i; }
static void key(int k) {
  pills(); int cols = grid_cols(gw());
  if (k == K_BACK) { if (!B.inBar && B.npill && B.g.focus >= cols) { B.g.focus = 0; return; } screen_pop(); return; }
  if (B.inBar) {
    if (k == K_LEFT && B.bar > 0) B.bar--; else if (k == K_RIGHT && B.bar < B.npill - 1) B.bar++;
    else if (k == K_DOWN && B.g.state == 2 && B.g.l.count) B.inBar = 0;
    else if (k == K_OK && B.bar < B.npill) pill_ok(&B.pills[B.bar]);
    return; }
  if (k == K_OK) { AioItem *it = grid_item(&B.g); if (it) open_any(it); else if (B.g.state == 3) { if (B.what == BROWSE_DISCOVER && B.viewsState != 2) browse_open(B.what); else items(0); } return; }
  if (!grid_key(&B.g, cols, k) && k == K_UP && B.npill) B.inBar = 1;
  if (grid_wants_more(&B.g, cols)) items(1);
}

/* ---------- drawing ---------- */
static void draw(void) {
  pills(); gfx_rect(0, 0, UI_W, UI_H, C_BG);
  page_head(B.what == BROWSE_DISCOVER ? "Discover" : B.what == BROWSE_FAVOURITES ? "Favourites" : "History");
  float x = SAFE_X, y = 250;
  if (B.inBar && B.g.state != 2) B.inBar = B.npill > 0;
  if (!B.inBar && B.g.state != 2 && B.npill) B.inBar = 1;
  for (int i = 0; i < B.npill; i++) { int f = B.inBar && B.bar == i; anim_fade(&B.pillF[i], f, 16);
    float w = pill(x, y, B.pills[i].label, B.pills[i].sel, B.pillF[i]); hit_add(x, y, w, 56, pt_pill, i, 0); x += w + 16; }
  if (B.g.state == 2 && B.g.l.total) { char b[64]; snprintf(b, sizeof b, "%d title%s", B.g.l.total, B.g.l.total == 1 ? "" : "s"); tdraw(b, UI_W - SAFE_X - text_width(b, 22, 0), y + 14, 22, 30, 0, C_MUTED); }
  float top = B.npill ? 350 : 260;
  if (B.g.state == 2 && !B.g.l.count) tdraw(B.what == BROWSE_FAVOURITES ? "Titles you favourite show here." : B.what == BROWSE_HISTORY ? "What you watch shows here." : "Nothing here with these filters.", SAFE_X, top + 20, 26, 38, 0, C_MUTED);
  else grid_draw(&B.g, gx(), top, gw(), UI_H - top, !B.inBar, pt_card);
  overlays_draw();
}
const Screen browseScreen = { key, draw, NULL, leave, NULL, NULL };
