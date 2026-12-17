/* See aioaddon.h. The session store, the background helper, the built-in "AIOStreams addon" (aio://a/...: the
   Stremio addon protocol answered from the user's AIOStreams server, docs/FORK_PLAN.md) and the playback reports. */
#include "core/aioaddon.h"
#include "core/aioid.h"
#include "core/aiopark.h"
#include "core/net.h"
#include "core/stremio.h"
#include "platform/plat.h"
#include "cJSON.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <SDL2/SDL.h>

AioSession AIO;

static void path(char *out, size_t n) { snprintf(out, n, "%s/aio.json", plat_data_dir()); }
void aio_store_load(void) { char p[1200]; path(p, sizeof p); aio_session_init(&AIO); aio_load(&AIO, p); }
void aio_store_save(void) { char p[1200]; path(p, sizeof p); aio_save(&AIO, p); }
static void signout_work(void *ud) { aio_sign_out(ud); } /* (the server ends the token; it may be slow or away) */
void aio_store_forget(void) { AioSession *c = malloc(sizeof *c); if (c) { *c = AIO; aio_bg(signout_work, free, c); }
  AIO.token[0] = 0; aio_sign_out(&AIO); aio_store_save(); } /* (no token left: aio_sign_out only forgets the token and user here; the server's address stays, prefilled at the next sign-in) */

typedef struct { void (*work)(void *); void (*done)(void *); void *ud; } BgJob;
static void bg_done(int st, const unsigned char *b, size_t len, void *u) { (void)st; (void)b; (void)len; BgJob *j = u; if (j->done) j->done(j->ud); free(j); }
static void *bg_run(void *a) { plat_thread_background(5); BgJob *j = a; j->work(j->ud); net_file("", bg_done, j); return NULL; } /* (net_file of nothing: answered on the drawing thread next frame) */
void aio_bg(void (*work)(void *), void (*done)(void *), void *ud) {
  BgJob *j = malloc(sizeof *j); j->work = work; j->done = done; j->ud = ud; pthread_t t;
  if (pthread_create(&t, NULL, bg_run, j) == 0) { pthread_detach(t); return; }
  work(ud); bg_done(0, NULL, 0, j); }

/* ---- the addon ------------------------------------------------------------------------------- */
/* a worker's own copy of the session (the drawing thread may change AIO meanwhile: a version remembered) */
/* ponytail: copied without a lock; a torn read can only happen while signing in or out, when no rows are asked */
static AioSession *sess_copy(void) { AioSession *s = malloc(sizeof *s); if (s) memcpy(s, &AIO, sizeof *s); return s; }

static void pct_decode(char *s) { char *o = s; for (; *s; s++) { if (*s == '%' && s[1] && s[2]) { char h[3] = { s[1], s[2], 0 }; *o++ = (char)strtol(h, NULL, 16); s += 2; } else *o++ = *s; } *o = 0; }
/* "a=b&c=d" -> the value of key (decoded), "" when absent */
static void extra_get(const char *ex, const char *key, char *out, size_t cap) {
  out[0] = 0; size_t kl = strlen(key);
  for (const char *p = ex; p && *p; p = strchr(p, '&') ? strchr(p, '&') + 1 : NULL)
    if (!strncmp(p, key, kl) && p[kl] == '=') { size_t l = strcspn(p + kl + 1, "&"); if (l >= cap) l = cap - 1; memcpy(out, p + kl + 1, l); out[l] = 0; pct_decode(out); return; }
}
static const char *stype(const AioItem *it) { const char *t = it->type ? it->type : ""; return !strcmp(t, "Series") || !strcmp(t, "Season") || !strcmp(t, "Episode") ? "series" : "movie"; }
static void add_str(cJSON *o, const char *k, const char *v) { if (v && *v) cJSON_AddStringToObject(o, k, v); }

/* an item as a Stremio meta (a list's slim one, or the title page's) */
static cJSON *meta_of(const AioSession *s, const AioItem *it, int full) {
  cJSON *m = cJSON_CreateObject(); char id[96], u[1200];
  aioid_to_stremio(it->id, id, sizeof id); cJSON_AddStringToObject(m, "id", id); cJSON_AddStringToObject(m, "type", stype(it)); add_str(m, "name", it->name);
  if (aio_poster_url(s, it, 480, u, sizeof u)) cJSON_AddStringToObject(m, "poster", u);
  if (aio_backdrop_url(s, it, 1280, u, sizeof u)) cJSON_AddStringToObject(m, "background", u);
  if (aio_image_url(s, it->id, "Logo", it->tag_logo, 640, u, sizeof u)) cJSON_AddStringToObject(m, "logo", u);
  add_str(m, "description", it->overview);
  if (it->year > 0) { char y[16]; snprintf(y, sizeof y, "%d", it->year); cJSON_AddStringToObject(m, "releaseInfo", y); }
  if (it->community_rating > 0) { char r[16]; snprintf(r, sizeof r, "%.1f", it->community_rating); cJSON_AddStringToObject(m, "imdbRating", r); }
  if (!full) return m;
  if (it->year > 0) cJSON_AddNumberToObject(m, "year", it->year);
  add_str(m, "imdb_id", it->imdb); add_str(m, "released", it->premiere_date);
  if (it->runtime_ticks > 0) { char r[24]; snprintf(r, sizeof r, "%lld min", it->runtime_ticks / AIO_TICKS_PER_MS / 60000); cJSON_AddStringToObject(m, "runtime", r); }
  if (it->genres) { cJSON *g = cJSON_AddArrayToObject(m, "genres"); char b[1024]; snprintf(b, sizeof b, "%s", it->genres);
    for (char *t = strtok(b, ","); t; t = strtok(NULL, ",")) { while (*t == ' ') t++; if (*t) cJSON_AddItemToArray(g, cJSON_CreateString(t)); } }
  if (it->trailers) { cJSON *tr = cJSON_AddArrayToObject(m, "trailers"); char b[256]; snprintf(b, sizeof b, "%s", it->trailers); /* (the server's RemoteTrailers: core/trailer.c plays them) */
    char *sv; for (char *t = strtok_r(b, ",", &sv); t; t = strtok_r(NULL, ",", &sv)) { cJSON *x = cJSON_CreateObject(); cJSON_AddStringToObject(x, "source", t); cJSON_AddStringToObject(x, "type", "Trailer"); cJSON_AddItemToArray(tr, x); } }
  cJSON_AddBoolToObject(m, "aioPlayed", it->played); cJSON_AddBoolToObject(m, "aioFavourite", it->favorite);
  if (it->position_ticks > 0) cJSON_AddNumberToObject(m, "aioPos", (double)(it->position_ticks / AIO_TICKS_PER_MS));
  return m;
}

/* the libraries and their genres, from the last manifest (catalog requests need the library's type and genre ids) */
static pthread_mutex_t vmu = PTHREAD_MUTEX_INITIALIZER;
static AioItemList views; static cJSON *genres; /* {viewId: {name: genreId}} */
static int view_find(const char *vid, AioItem *out) { /* a shallow copy of the fields a page needs (strings duplicated) */
  int ok = 0; pthread_mutex_lock(&vmu);
  for (int i = 0; i < views.count && !ok; i++) if (views.items[i].id && !strcmp(views.items[i].id, vid)) { memset(out, 0, sizeof *out); out->id = strdup(vid);
      out->collection_type = views.items[i].collection_type ? strdup(views.items[i].collection_type) : NULL; out->genre_required = views.items[i].genre_required; ok = 1; }
  pthread_mutex_unlock(&vmu); return ok; }
static const char *lib_type(const AioItem *v) { return v->collection_type && !strcmp(v->collection_type, "tvshows") ? "series" : "movie"; }

static cJSON *manifest(const AioSession *s, int *st) {
  AioItemList vs; AioErr e; int rc = aio_views(s, &vs, &e); if (rc) { *st = rc == AIO_ERR_AUTH ? 401 : 502; return NULL; }
  cJSON *m = cJSON_CreateObject(), *g = cJSON_CreateObject();
  cJSON_AddStringToObject(m, "id", "aiostreams.native"); cJSON_AddStringToObject(m, "version", "1.0.0"); cJSON_AddStringToObject(m, "name", s->server_name[0] ? s->server_name : "AIOStreams");
  cJSON *res = cJSON_AddArrayToObject(m, "resources"), *ty = cJSON_AddArrayToObject(m, "types"), *cats = cJSON_AddArrayToObject(m, "catalogs");
  const char *R[] = { "catalog", "meta", "stream", "subtitles" }; for (int i = 0; i < 4; i++) cJSON_AddItemToArray(res, cJSON_CreateString(R[i]));
  cJSON_AddItemToArray(ty, cJSON_CreateString("movie")); cJSON_AddItemToArray(ty, cJSON_CreateString("series"));
  for (int i = 0; i < vs.count; i++) { AioItem *v = &vs.items[i]; if (v->collection_type && !strcmp(v->collection_type, "boxsets")) continue; /* ponytail: collections have no Stremio page; shown when a box set screen exists */
    cJSON *c = cJSON_CreateObject(); cJSON_AddStringToObject(c, "type", lib_type(v)); cJSON_AddStringToObject(c, "id", v->id); add_str(c, "name", v->name);
    cJSON *ex = cJSON_AddArrayToObject(c, "extra"), *ge = cJSON_CreateObject(); cJSON_AddStringToObject(ge, "name", "genre"); cJSON_AddBoolToObject(ge, "isRequired", v->genre_required);
    AioItemList gl; cJSON *opts = cJSON_AddArrayToObject(ge, "options"), *gm = cJSON_AddObjectToObject(g, v->id);
    if (!aio_genres(s, v->id, &gl, &e)) { for (int pass = 0; pass < 2; pass++) for (int k = 0; k < gl.count; k++) { const char *nm = gl.items[k].name; if (!nm || !gl.items[k].id || (pass == 0) != !strcmp(nm, "None")) continue; /* ("None" first: the server's default genre) */
          cJSON_AddItemToArray(opts, cJSON_CreateString(nm)); if (!cJSON_GetObjectItemCaseSensitive(gm, nm)) cJSON_AddStringToObject(gm, nm, gl.items[k].id); }
      aio_items_free(&gl); }
    if (cJSON_GetArraySize(opts) || !v->genre_required) cJSON_AddItemToArray(ex, ge); else cJSON_Delete(ge);
    cJSON *sk = cJSON_CreateObject(); cJSON_AddStringToObject(sk, "name", "skip"); cJSON_AddItemToArray(ex, sk);
    cJSON_AddItemToArray(cats, c); }
  for (int i = 0; i < 2; i++) { cJSON *c = cJSON_CreateObject(); cJSON_AddStringToObject(c, "type", i ? "series" : "movie"); cJSON_AddStringToObject(c, "id", "search"); cJSON_AddStringToObject(c, "name", "Search");
    cJSON *ex = cJSON_AddArrayToObject(c, "extra"), *se = cJSON_CreateObject(); cJSON_AddStringToObject(se, "name", "search"); cJSON_AddBoolToObject(se, "isRequired", 1); cJSON_AddItemToArray(ex, se); cJSON_AddItemToArray(cats, c); }
  pthread_mutex_lock(&vmu); aio_items_free(&views); views = vs; cJSON_Delete(genres); genres = g; pthread_mutex_unlock(&vmu);
  return m;
}

static cJSON *metas_of(const AioSession *s, const AioItemList *l, const char *onlyType) {
  cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "metas");
  for (int i = 0; i < l->count; i++) { const AioItem *it = &l->items[i]; if (onlyType && strcmp(stype(it), onlyType)) continue; if (it->type && strcmp(it->type, "Movie") && strcmp(it->type, "Series")) continue; cJSON_AddItemToArray(a, meta_of(s, it, 0)); }
  cJSON_AddNumberToObject(o, "cacheMaxAge", 0); /* (the server's own order shows as it comes, never a kept copy instead) */
  return o;
}
#define PAGE 50
static cJSON *catalog(const AioSession *s, const char *type, const char *cid, const char *ex, int *st) {
  AioItemList l; AioErr e; int rc; char v[512];
  if (!strcmp(cid, "search")) { extra_get(ex, "search", v, sizeof v); if (strlen(v) < 2) return metas_of(s, &(AioItemList){ 0 }, NULL); rc = aio_search(s, v, &l, &e); if (rc) goto fail; cJSON *o = metas_of(s, &l, type); aio_items_free(&l); return o; }
  if (!strcmp(cid, "similar")) { char jf[96]; if (!aioid_to_jf(type, ex, jf, sizeof jf)) { *st = 404; return NULL; } rc = aio_similar(s, jf, &l, &e); if (rc) goto fail; cJSON *o = metas_of(s, &l, NULL); aio_items_free(&l); return o; }
  AioItem view; if (!view_find(cid, &view)) { int ms; cJSON_Delete(manifest(s, &ms)); if (!view_find(cid, &view)) { *st = 404; return NULL; } } /* (a library this launch has not listed yet) */
  char g[200], sk[16], gid[96] = ""; extra_get(ex, "genre", g, sizeof g); extra_get(ex, "skip", sk, sizeof sk);
  if (g[0]) { pthread_mutex_lock(&vmu); const cJSON *x = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(genres, cid), g); if (cJSON_IsString(x)) snprintf(gid, sizeof gid, "%s", x->valuestring); pthread_mutex_unlock(&vmu); }
  int start = atoi(sk); rc = aio_view_items(s, &view, gid[0] ? gid : NULL, start, PAGE, &l, &e); aio_item_free(&view); if (rc) goto fail;
  cJSON *o = metas_of(s, &l, NULL); cJSON_AddBoolToObject(o, "hasMore", start + l.count < l.total); aio_items_free(&l); return o;
fail: *st = rc == AIO_ERR_AUTH ? 401 : 502; return NULL;
}

static cJSON *meta(const AioSession *s, const char *type, const char *sid, int *st) {
  char jf[96]; AioItem it; AioErr e; if (!aioid_to_jf(type, sid, jf, sizeof jf)) { *st = 404; return NULL; }
  int rc = aio_item(s, jf, &it, &e); if (rc) { *st = rc == AIO_ERR_AUTH ? 401 : 404; return NULL; }
  cJSON *m = meta_of(s, &it, 1); cJSON_ReplaceItemInObject(m, "id", cJSON_CreateString(sid)); /* (asked as it is kept: the page's id stays the one it was opened with) */
  if (!strcmp(stype(&it), "series")) { AioItemList eps; cJSON *vids = cJSON_AddArrayToObject(m, "videos");
    if (!aio_episodes(s, jf, NULL, &eps, &e)) { for (int i = 0; i < eps.count; i++) { const AioItem *ep = &eps.items[i]; char vid[96], u[1200]; cJSON *v = cJSON_CreateObject();
        aioid_to_stremio(ep->id, vid, sizeof vid); cJSON_AddStringToObject(v, "id", vid); add_str(v, "title", ep->name); add_str(v, "name", ep->name);
        if (ep->parent_index_number >= 0) cJSON_AddNumberToObject(v, "season", ep->parent_index_number); if (ep->index_number >= 0) cJSON_AddNumberToObject(v, "episode", ep->index_number);
        add_str(v, "released", ep->premiere_date); add_str(v, "overview", ep->overview); if (aio_landscape_url(s, ep, 640, u, sizeof u)) cJSON_AddStringToObject(v, "thumbnail", u);
        cJSON_AddBoolToObject(v, "aioPlayed", ep->played); if (ep->position_ticks > 0) cJSON_AddNumberToObject(v, "aioPos", (double)(ep->position_ticks / AIO_TICKS_PER_MS));
        cJSON_AddItemToArray(vids, v); }
      aio_items_free(&eps); } }
  aio_item_free(&it);
  cJSON *o = cJSON_CreateObject(); cJSON_AddItemToObject(o, "meta", m); return o;
}

/* what was handed out to play: its version, so the reports and "the last version" know it (by its address) */
typedef struct { unsigned long long h; char item[80], source[80], session[128], release[48], service[48]; long long size; } Played;
static Played played[256]; static int playedAt; static pthread_mutex_t pmu = PTHREAD_MUTEX_INITIALIZER;
static unsigned long long hash(const char *s) { unsigned long long h = 1469598103934665603ULL; for (; s && *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211ULL; return h; }
static void played_put(const char *url, const char *item, const AioSource *x, const char *session) {
  pthread_mutex_lock(&pmu); Played *p = &played[playedAt]; playedAt = (playedAt + 1) & 255; memset(p, 0, sizeof *p); p->h = hash(url);
  snprintf(p->item, sizeof p->item, "%s", item); snprintf(p->source, sizeof p->source, "%s", x->id ? x->id : ""); snprintf(p->session, sizeof p->session, "%s", session);
  snprintf(p->release, sizeof p->release, "%s", x->release ? x->release : ""); snprintf(p->service, sizeof p->service, "%s", x->service ? x->service : ""); p->size = x->size; pthread_mutex_unlock(&pmu); }
static int played_get(const char *url, const char *item, Played *out) { /* by address, or (url NULL) the newest of that item */
  unsigned long long h = url ? hash(url) : 0; int ok = 0; pthread_mutex_lock(&pmu);
  for (int k = 1; k <= 256 && !ok; k++) { Played *p = &played[(playedAt - k) & 255]; if (p->item[0] && (url ? p->h == h : !strcmp(p->item, item))) { *out = *p; ok = 1; } }
  pthread_mutex_unlock(&pmu); return ok; }

static struct { unsigned long long h; Played p; int started, state, parked; double pos, dur, lastAt, pausedAt, parkedPos; } PL; /* (parked: ended on the server after a long pause, see aiopark.h) */
/* the version a subtitle request is for: listing an episode hands out every version, so "the newest of that item"
   is just the last one listed. The player names the file it plays (the stream's filename and videoSize, from
   its behaviorHints); else the one playing now; else, as before, the newest handed out. */
static int played_for_subs(const char *item, const char *ex, Played *out) {
  char fn[1024] = "", vs[32] = ""; extra_get(ex, "filename", fn, sizeof fn); extra_get(ex, "videoSize", vs, sizeof vs);
  long long size = vs[0] ? atoll(vs) : 0; int ok = 0;
  if (fn[0]) { pthread_mutex_lock(&pmu);
    for (int k = 1; k <= 256 && !ok; k++) { Played *p = &played[(playedAt - k) & 255];
      if (p->item[0] && !strcmp(p->item, item) && p->release[0] && !strncmp(p->release, fn, sizeof p->release - 1) /* (kept cut to its size) */ && (!size || !p->size || p->size == size)) { *out = *p; ok = 1; } }
    pthread_mutex_unlock(&pmu); if (ok) return 1; }
  if (PL.p.item[0] && !strcmp(PL.p.item, item)) { *out = PL.p; return 1; }
  return played_get(NULL, item, out);
}

static cJSON *stream_of(const AioSession *s, const char *jf, const AioSource *x, const char *session) {
  char url[4096]; if (x->placeholder || aio_play_url(s, jf, x, url, sizeof url)) return NULL;
  cJSON *o = cJSON_CreateObject(); add_str(o, "name", x->title ? x->title : x->name); add_str(o, "description", x->description); cJSON_AddStringToObject(o, "url", url);
  cJSON *bh = cJSON_AddObjectToObject(o, "behaviorHints"); add_str(bh, "bingeGroup", x->binge_group); add_str(bh, "filename", x->release); if (x->size > 0) cJSON_AddNumberToObject(bh, "videoSize", (double)x->size);
  played_put(url, jf, x, session); return o;
}
static cJSON *streams(const AioSession *s, const char *type, const char *vid, int resume, int *st) {
  char jf[96]; AioStreams ss; AioErr e; if (!aioid_to_jf(type, vid, jf, sizeof jf)) { *st = 404; return NULL; }
  int rc = aio_streams(s, jf, 0, &ss, &e); if (rc) { *st = rc == AIO_ERR_AUTH ? 401 : 502; return NULL; }
  cJSON *o = cJSON_CreateObject();
  if (resume) { /* the version it last played in, found again (its address may have expired), else the first */
    int i = aio_find_version(s, jf, &ss); for (int k = 0; i < 0 && k < ss.count; k++) if (!ss.sources[k].placeholder) i = k;
    cJSON *x = i >= 0 ? stream_of(s, jf, &ss.sources[i], ss.play_session_id) : NULL; if (x) cJSON_AddItemToObject(o, "stream", x); else { *st = 404; cJSON_Delete(o); o = NULL; } }
  else { cJSON *a = cJSON_AddArrayToObject(o, "streams"); for (int i = 0; i < ss.count; i++) { cJSON *x = stream_of(s, jf, &ss.sources[i], ss.play_session_id); if (x) cJSON_AddItemToArray(a, x); } }
  aio_streams_free(&ss); return o;
}
static cJSON *subtitles(const AioSession *s, const char *type, const char *vid, const char *ex) {
  cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "subtitles"); char jf[96]; Played p; AioStreams ss; AioErr e;
  if (!aioid_to_jf(type, vid, jf, sizeof jf) || !played_for_subs(jf, ex, &p) || aio_stream_detail(s, jf, p.source, 1, &ss, &e)) return o; /* (the version being played: see played_for_subs) */
  if (ss.count) { const AioSource *x = &ss.sources[0]; /* (the named version, moved first; another only when the server no longer lists it) */ for (int i = 0; i < x->track_count; i++) { const AioTrack *t = &x->tracks[i]; if (strcmp(t->type, "Subtitle") || !t->url) continue;
      cJSON *v = cJSON_CreateObject(); char id[24]; snprintf(id, sizeof id, "aio%d", t->index); cJSON_AddStringToObject(v, "id", id); cJSON_AddStringToObject(v, "url", t->url);
      cJSON_AddStringToObject(v, "lang", t->language ? t->language : "und"); add_str(v, "label", t->title); cJSON_AddItemToArray(a, v); } }
  aio_streams_free(&ss); return o;
}

int aioaddon_serve(const char *url, char **body, size_t *len) {
  *body = NULL; *len = 0; if (strncmp(url, "aio://a/", 8)) return 404;
  char p[2048]; snprintf(p, sizeof p, "%s", url + 8); char *q = strchr(p, '?'); if (q) *q = 0; size_t n = strlen(p); if (n > 5 && !strcmp(p + n - 5, ".json")) p[n - 5] = 0;
  char *seg[4] = { 0 }; int ns = 0; for (char *t = p; t && ns < 4; ns++) { seg[ns] = t; t = strchr(t, '/'); if (t) *t++ = 0; }
  for (int i = 1; i < 3 && i < ns; i++) pct_decode(seg[i]); /* (type, id; the extra is decoded value by value) */
  AioSession *s = sess_copy(); if (!s) return 500; if (!aio_signed_in(s)) { free(s); return 401; }
  int st = 200; cJSON *o = NULL; const char *ex = ns > 3 ? seg[3] : "";
  if (!strcmp(seg[0], "manifest")) o = manifest(s, &st);
  else if (ns < 3) st = 404;
  else if (!strcmp(seg[0], "catalog")) { if (!strcmp(seg[2], "similar")) pct_decode(seg[3] ? seg[3] : (char *)ex); o = catalog(s, seg[1], seg[2], ex, &st); }
  else if (!strcmp(seg[0], "meta")) o = meta(s, seg[1], seg[2], &st);
  else if (!strcmp(seg[0], "stream")) o = streams(s, seg[1], seg[2], 0, &st);
  else if (!strcmp(seg[0], "resume")) o = streams(s, seg[1], seg[2], 1, &st);
  else if (!strcmp(seg[0], "subtitles")) o = subtitles(s, seg[1], seg[2], ex);
  else st = 404;
  free(s);
  if (o) { *body = cJSON_PrintUnformatted(o); cJSON_Delete(o); *len = *body ? strlen(*body) : 0; }
  if (st == 401) fprintf(stderr, "[aio] the server refused the session (%s)\n", seg[0]);
  return st;
}

/* ---- playback reports: start, every 10 s, pause / unpause, stop (docs/FEATURES.md 4.7) ---------- */
typedef struct { int kind; AioSession s; AioPlayReport r; char ev[24]; } Rep;
static void rep_work(void *ud) { Rep *j = ud; if (j->kind == 0) aio_report_start(&j->s, &j->r); else if (j->kind == 1) aio_report_progress(&j->s, &j->r, j->ev); else aio_report_stop(&j->s, &j->r); }
static void rep_done(void *ud) { Rep *j = ud; if (j->kind == 2) sb_sync_soon(1); free(j); } /* (after the stop: Continue Watching from the server again) */
static void report(int kind, const char *ev) {
  if (!PL.started || !aio_signed_in(&AIO)) return; Rep *j = calloc(1, sizeof *j); if (!j) return; j->kind = kind; j->s = AIO; if (ev) snprintf(j->ev, sizeof j->ev, "%s", ev);
  snprintf(j->r.item_id, sizeof j->r.item_id, "%s", PL.p.item); snprintf(j->r.source_id, sizeof j->r.source_id, "%s", PL.p.source); snprintf(j->r.play_session_id, sizeof j->r.play_session_id, "%s", PL.p.session);
  j->r.position_ms = (long long)(PL.pos * 1000); j->r.runtime_ms = PL.dur > 0 ? (long long)(PL.dur * 1000) : 0; j->r.paused = PL.state == 2; j->r.audio_index = j->r.subtitle_index = AIO_TRACK_UNSET;
  PL.lastAt = SDL_GetTicks() / 1000.0; aio_bg(rep_work, rep_done, j); }
void aioplay_tick(const char *url, int state, double pos, double dur) {
  if (!url || strncmp(url, "http", 4)) return; unsigned long long h = hash(url);
  if (PL.h != h) { if (PL.started) aioplay_end(PL.pos, PL.dur, 0); memset(&PL, 0, sizeof PL); PL.h = h; if (!played_get(url, NULL, &PL.p)) PL.p.item[0] = 0; } /* (another version or episode: the last one's stop first) */
  if (!PL.p.item[0]) return;
  if (pos >= 0) PL.pos = pos; if (dur > 0) PL.dur = dur;
  if (!PL.started) { if (state != 1 || pos <= 0) return; PL.started = 1; /* (playing from where it starts: a resumed one's place, not 0) */ PL.state = 1; report(0, NULL);
    if ((AIO.features & AIO_F_VERSIONS) || !AIO.is_aiostreams) { AioSource x; memset(&x, 0, sizeof x); x.id = PL.p.source; x.release = PL.p.release; x.service = PL.p.service; aio_remember_version(&AIO, PL.p.item, &x); aio_store_save(); }
    return; }
  int was = PL.state; if (state) PL.state = state; double now = SDL_GetTicks() / 1000.0;
  if (PL.parked) { if (state == 1) { PL.parked = 0; PL.pausedAt = 0; report(0, NULL); fprintf(stderr, "[aio] playing again after a long pause: a new play\n"); } return; } /* (parked: nothing until it plays) */
  if (PL.state == 2) { if (was != 2 || PL.pausedAt <= 0) PL.pausedAt = now; } else PL.pausedAt = 0;
  if (aioplay_park_due(PL.state, PL.pausedAt, now)) { report(2, NULL); PL.parked = 1; PL.parkedPos = PL.pos; fprintf(stderr, "[aio] paused %.0f min: the play ended on the server at %.0f s\n", AIOPLAY_PARK_S / 60, PL.pos); return; }
  if (was == 1 && state == 2) report(1, "Pause"); else if (was == 2 && state == 1) report(1, "Unpause");
  else if (state && SDL_GetTicks() / 1000.0 - PL.lastAt >= 10) report(1, "TimeUpdate");
}
void aioplay_end(double pos, double dur, int ended) {
  if (!PL.started) { PL.h = 0; return; }
  if (!ended && !aioplay_end_reports(PL.parked, PL.parkedPos, pos)) { memset(&PL, 0, sizeof PL); return; } /* (ended on the server already, at this place) */
  if (dur > 0) PL.dur = dur; PL.pos = ended && PL.dur > 0 ? PL.dur : pos >= 0 ? pos : PL.pos; report(2, NULL); memset(&PL, 0, sizeof PL); }
/* development (AIO_MOCK=1 AIO_MOCK_SIGNIN=1): signed in to the mock server, as the sign-in page would */
void aio_mock_sign_in(void) { AioErr e; if (aio_find_server(&AIO, "mock.aio", &e) || aio_sign_in(&AIO, "mock", "mock", &e)) { fprintf(stderr, "[aio] mock sign-in failed: %s\n", e.msg); return; } aio_store_save(); fprintf(stderr, "[aio] signed in to the mock server\n"); }
