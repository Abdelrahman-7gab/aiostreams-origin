/* Development only: with AIO_MOCK=1 the host "mock.aio" answers like an AIOStreams server, from tools/mock.json
   (AIO_MOCK_FILE overrides), so every screen and the player can be walked on the Mac without a server.
   It answers at the HTTP level, so aio.c parses the same JSON a real server sends. Pictures are made up:
   a gradient PNG per item. Sign-in: any password works, "pin" asks for the PIN, "wrong" is refused. */
#include "core/aio_net.h"
#include "cJSON.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static cJSON *db; static int polls, qcApproved; /* (qcApproved: Authorize was called with the code; AIO_MOCK_QC_FILE shares it between runs) */

int mock_match(const char *url) {
  static int on = -1; if (on < 0) on = getenv("AIO_MOCK") && atoi(getenv("AIO_MOCK")) > 0;
  const char *h = on && url ? strstr(url, "://mock.aio") : NULL; return h && (h[11] == '/' || h[11] == 0 || h[11] == ':');
}

static NetResp answer(int status, char *body, const char *url) {
  NetResp r = { status, body ? body : calloc(1, 1), body ? strlen(body) : 0, strdup(url) }; return r;
}
static NetResp json(cJSON *j, const char *url) { char *s = cJSON_PrintUnformatted(j); return answer(200, s, url); }

/* a query value, decoded enough for ids (no % in them) */
static int qget(const char *q, const char *key, char *out, size_t n) {
  size_t kl = strlen(key); out[0] = 0;
  for (const char *p = q; p && *p; p = strchr(p, '&') ? strchr(p, '&') + 1 : NULL)
    if (!strncasecmp(p, key, kl) && p[kl] == '=') { size_t l = strcspn(p + kl + 1, "&"); if (l >= n) l = n - 1; memcpy(out, p + kl + 1, l); out[l] = 0; return 1; }
  return 0;
}
static const char *js(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : ""; }

/* ---- a PNG with stored (uncompressed) deflate blocks ---- */
static unsigned crc_tab[256];
static unsigned crc(const unsigned char *b, size_t n, unsigned c) {
  if (!crc_tab[1]) for (unsigned i = 0; i < 256; i++) { unsigned x = i; for (int k = 0; k < 8; k++) x = x & 1 ? 0xEDB88320u ^ (x >> 1) : x >> 1; crc_tab[i] = x; }
  c = ~c; for (size_t i = 0; i < n; i++) c = crc_tab[(c ^ b[i]) & 255] ^ (c >> 8); return ~c;
}
static unsigned char *put32(unsigned char *p, unsigned v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; return p + 4; }
static unsigned char *chunk(unsigned char *p, const char *type, const unsigned char *d, size_t n) {
  p = put32(p, (unsigned)n); unsigned char *t = p; memcpy(p, type, 4); p += 4; if (n) memcpy(p, d, n); p += n; return put32(p, crc(t, n + 4, 0));
}
static NetResp png(const char *id, int w, int h, const char *url) {
  unsigned hsh = 2166136261u; for (const char *c = id; *c; c++) hsh = (hsh ^ (unsigned char)*c) * 16777619u;
  int r0 = 40 + hsh % 120, g0 = 30 + (hsh >> 8) % 100, b0 = 50 + (hsh >> 16) % 140;
  size_t raw = (size_t)(w * 3 + 1) * h; unsigned char *px = malloc(raw);
  for (int y = 0; y < h; y++) { unsigned char *row = px + (size_t)y * (w * 3 + 1); row[0] = 0;
    for (int x = 0; x < w; x++) { float k = 1.0f - 0.75f * (float)(x + y) / (w + h), ring = ((x - w * 0.7f) * (x - w * 0.7f) + (y - h * 0.35f) * (y - h * 0.35f)) < (h * h) / 30.0f ? 1.25f : 1.0f;
      row[1 + x * 3] = (unsigned char)(r0 * k * ring > 255 ? 255 : r0 * k * ring); row[2 + x * 3] = (unsigned char)(g0 * k * ring > 255 ? 255 : g0 * k * ring); row[3 + x * 3] = (unsigned char)(b0 * k * ring > 255 ? 255 : b0 * k * ring); } }
  size_t blocks = raw / 65535 + 1, zl = 2 + raw + blocks * 5 + 4; unsigned char *z = malloc(zl), *q = z; *q++ = 0x78; *q++ = 0x01;
  unsigned a = 1, b = 0; for (size_t i = 0; i < raw; i++) { a = (a + px[i]) % 65521; b = (b + a) % 65521; }
  for (size_t off = 0; off < raw || off == 0; ) { size_t n = raw - off > 65535 ? 65535 : raw - off; *q++ = off + n >= raw;
    *q++ = n & 255; *q++ = n >> 8; *q++ = ~n & 255; *q++ = (~n >> 8) & 255; memcpy(q, px + off, n); q += n; off += n; if (!n) break; }
  q = put32(q, b << 16 | a); zl = (size_t)(q - z);
  unsigned char ih[13]; put32(ih, (unsigned)w); put32(ih + 4, (unsigned)h); ih[8] = 8; ih[9] = 2; ih[10] = ih[11] = ih[12] = 0;
  unsigned char *out = malloc(8 + 25 + 12 + zl + 12), *o = out; memcpy(o, "\x89PNG\r\n\x1a\n", 8); o += 8;
  o = chunk(o, "IHDR", ih, 13); o = chunk(o, "IDAT", z, zl); o = chunk(o, "IEND", NULL, 0);
  free(px); free(z); NetResp r = { 200, (char *)out, (size_t)(o - out), strdup(url) }; return r;
}

static cJSON *list_of(cJSON *arr) { cJSON *o = cJSON_CreateObject(); cJSON_AddItemToObject(o, "Items", arr); cJSON_AddNumberToObject(o, "TotalRecordCount", cJSON_GetArraySize(arr)); return o; }
static cJSON *items_where(int (*keep)(const cJSON *, const char *), const char *arg) {
  cJSON *arr = cJSON_CreateArray(), *v;
  cJSON_ArrayForEach(v, cJSON_GetObjectItem(db, "items")) if (keep(v, arg)) cJSON_AddItemToArray(arr, cJSON_Duplicate(v, 1));
  return arr;
}
static int k_view(const cJSON *v, const char *a) { return !strcmp(js(v, "_view"), a); }
static int k_id(const cJSON *v, const char *a) { return !strcmp(js(v, "Id"), a); }
static int k_season(const cJSON *v, const char *a) { return !strcmp(js(v, "SeasonId"), a); }
static int k_seasons(const cJSON *v, const char *a) { return !strcmp(js(v, "Type"), "Season") && !strcmp(js(v, "SeriesId"), a); }
static int k_eps(const cJSON *v, const char *a) { return !strcmp(js(v, "Type"), "Episode") && !strcmp(js(v, "SeriesId"), a); }
static int k_resume(const cJSON *v, const char *a) { (void)a; const cJSON *u = cJSON_GetObjectItem(v, "UserData"); return cJSON_GetNumberValue(cJSON_GetObjectItem(u, "PlaybackPositionTicks")) > 0; }
static int k_nextup(const cJSON *v, const char *a) { return cJSON_IsTrue(cJSON_GetObjectItem(v, "_nextup")) && (!*a || !strcmp(js(v, "SeriesId"), a)); }
static int k_search(const cJSON *v, const char *a) { const char *t = js(v, "Type"); return (!strcmp(t, "Movie") || !strcmp(t, "Series")) && strcasestr(js(v, "Name"), a); }
static int k_fav(const cJSON *v, const char *a) { (void)a; return cJSON_IsTrue(cJSON_GetObjectItem(cJSON_GetObjectItem(v, "UserData"), "IsFavorite")); }
static int k_played(const cJSON *v, const char *a) { (void)a; return cJSON_IsTrue(cJSON_GetObjectItem(cJSON_GetObjectItem(v, "UserData"), "Played")); }
static int k_ids(const cJSON *v, const char *a) { const char *id = js(v, "Id"); size_t n = strlen(id); for (const char *p = a; *p; p += strcspn(p, ",") + (p[strcspn(p, ",")] ? 1 : 0)) if (strcspn(p, ",") == n && !strncmp(p, id, n)) return 1; return 0; }
static cJSON *find_item(const char *id) { cJSON *v; cJSON_ArrayForEach(v, cJSON_GetObjectItem(db, "items")) if (!strcmp(js(v, "Id"), id)) return v; return NULL; }
/* a write the server would keep: the item's UserData changed in memory (this run only) */
static void put_ud(const char *id, const char *key, cJSON *val) { cJSON *it = find_item(id); if (!it) { cJSON_Delete(val); return; } cJSON *u = cJSON_GetObjectItem(it, "UserData"); if (!u) u = cJSON_AddObjectToObject(it, "UserData"); cJSON_DeleteItemFromObject(u, key); cJSON_AddItemToObject(u, key, val); }
static void now_iso(char *out, size_t n) { time_t t = time(NULL); struct tm tm; gmtime_r(&t, &tm); strftime(out, n, "%Y-%m-%dT%H:%M:%SZ", &tm); }
static int k_series_nextup(const cJSON *v, const char *a) { /* the in-progress or first unplayed episode */
  if (strcmp(js(v, "Type"), "Episode") || strcmp(js(v, "SeriesId"), a)) return 0;
  return !cJSON_IsTrue(cJSON_GetObjectItem(cJSON_GetObjectItem(v, "UserData"), "Played")); }

static void load(void) {
  if (db) return; const char *p = getenv("AIO_MOCK_FILE"); if (!p) p = "tools/mock.json";
  FILE *f = fopen(p, "rb"); if (!f) { fprintf(stderr, "[mock] no %s\n", p); db = cJSON_CreateObject(); return; }
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); char *b = malloc((size_t)n + 1);
  size_t got = fread(b, 1, (size_t)n, f); b[got] = 0; fclose(f); db = cJSON_Parse(b); free(b);
  if (!db) { fprintf(stderr, "[mock] %s is not JSON\n", p); db = cJSON_CreateObject(); }
}
static cJSON *auth(const char *id, const char *name) {
  cJSON *o = cJSON_CreateObject(), *u = cJSON_AddObjectToObject(o, "User");
  cJSON_AddStringToObject(u, "Id", id); cJSON_AddStringToObject(u, "Name", name);
  cJSON_AddStringToObject(o, "AccessToken", "mock-token"); cJSON_AddStringToObject(o, "ServerId", "mock-server"); return o;
}
static cJSON *first_n(cJSON *arr, int n) { while (cJSON_GetArraySize(arr) > n) cJSON_DeleteItemFromArray(arr, n); return arr; }


/* ---- a fake Xtream Codes provider (the IPTV build, docs/IPTV.md): tools/mock.json's "iptv", or with AIO_MOCK_IPTV_BIG=1
   generated lists of 20000 channels in 80 categories, 30000 films and 3000 series (the memory and speed check) ---- */
typedef struct { char *s; size_t n, cap; } Buf;
static void bput(Buf *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void bput(Buf *b, const char *fmt, ...) { va_list a; va_start(a, fmt); char t[1024]; int n = vsnprintf(t, sizeof t, fmt, a); va_end(a); if (n < 0) return; if ((size_t)n >= sizeof t) n = sizeof t - 1;
  if (b->n + (size_t)n + 1 > b->cap) { b->cap = (b->cap + (size_t)n + 1) * 2; b->s = realloc(b->s, b->cap); } memcpy(b->s + b->n, t, (size_t)n); b->n += (size_t)n; b->s[b->n] = 0; }
static int big(void) { return getenv("AIO_MOCK_IPTV_BIG") && atoi(getenv("AIO_MOCK_IPTV_BIG")) > 0; }
static const char *const BIGW[] = { "Red", "Silent", "Golden", "Last", "Night", "River", "Iron", "Paper", "Glass", "Northern", "Hidden", "Electric", "Winter", "Broken", "Bright" };
static char *big_list(const char *action) { /* made once per action, kept */
  static char *made[6]; static const char *const A[6] = { "get_live_categories", "get_live_streams", "get_vod_categories", "get_vod_streams", "get_series_categories", "get_series" };
  int k = -1; for (int i = 0; i < 6; i++) if (!strcmp(action, A[i])) k = i; if (k < 0) return NULL; if (made[k]) return strdup(made[k]);
  Buf b = { 0 }; bput(&b, "[");
  static const int NC[3] = { 80, 60, 30 }, NE[3] = { 20000, 30000, 3000 };
  int kind = k / 2;
  if (k % 2 == 0) for (int i = 0; i < NC[kind]; i++) bput(&b, "%s{\"category_id\":\"%d\",\"category_name\":\"%s %s %d\",\"parent_id\":0}", i ? "," : "", kind * 1000 + i + 1, BIGW[i % 15], kind == 0 ? "TV" : kind == 1 ? "Films" : "Shows", i + 1);
  else for (int i = 0; i < NE[kind]; i++) { int c = kind * 1000 + i % NC[kind] + 1; const char *w1 = BIGW[i % 15], *w2 = BIGW[(i / 15) % 15];
    if (kind == 0) bput(&b, "%s{\"num\":%d,\"name\":\"%s %s %d HD\",\"stream_type\":\"live\",\"stream_id\":%d,\"stream_icon\":\"http://mock.aio/Items/iptvl%d/Images/Primary\",\"epg_channel_id\":\"c%d.mock\",\"added\":\"1700000000\",\"category_id\":\"%d\",\"custom_sid\":\"\",\"tv_archive\":0,\"direct_source\":\"\",\"tv_archive_duration\":0}", i ? "," : "", i + 1, w1, w2, i, 10000 + i, 10000 + i, i, c);
    else if (kind == 1) bput(&b, "%s{\"num\":%d,\"name\":\"The %s %s %d (%d)\",\"stream_type\":\"movie\",\"stream_id\":%d,\"stream_icon\":\"http://mock.aio/Items/iptvv%d/Images/Primary\",\"rating\":\"6.5\",\"rating_5based\":3.3,\"added\":\"%d\",\"category_id\":\"%d\",\"container_extension\":\"mkv\",\"custom_sid\":\"\",\"direct_source\":\"\"}", i ? "," : "", i + 1, w1, w2, i, 1980 + i % 45, 100000 + i, 100000 + i, 1600000000 + i, c);
    else bput(&b, "%s{\"num\":%d,\"name\":\"%s %s Chronicles %d\",\"series_id\":%d,\"cover\":\"http://mock.aio/Items/iptvs%d/Images/Primary\",\"plot\":\"A generated series for the speed check, with a plot about as long as a real one's, to weigh the same.\",\"cast\":\"\",\"director\":\"\",\"genre\":\"Drama\",\"releaseDate\":\"2020-01-01\",\"last_modified\":\"%d\",\"rating\":\"7\",\"category_id\":\"%d\"}", i ? "," : "", i + 1, w1, w2, i, 300000 + i, 300000 + i, 1600000000 + i, c); }
  bput(&b, "]"); made[k] = b.s; return strdup(b.s); }
static NetResp iptv_api(const char *q, const char *url) {
  char u[64], pw[64], act[64], id[32]; qget(q, "username", u, sizeof u); qget(q, "password", pw, sizeof pw); qget(q, "action", act, sizeof act);
  cJSON *iv = cJSON_GetObjectItem(db, "iptv");
  if (strcmp(u, "mock") || strcmp(pw, "mock")) return answer(200, strdup("{\"user_info\":{\"auth\":0}}"), url);
  if (!act[0]) { cJSON *o = cJSON_CreateObject(); cJSON_AddItemToObject(o, "user_info", cJSON_Duplicate(cJSON_GetObjectItem(iv, "user_info"), 1)); cJSON_AddItemToObject(o, "server_info", cJSON_Duplicate(cJSON_GetObjectItem(iv, "server_info"), 1)); NetResp r = json(o, url); cJSON_Delete(o); return r; }
  if (big()) { char *b = big_list(act); if (b) return answer(200, b, url); }
  if (!strcmp(act, "get_series_info")) { qget(q, "series_id", id, sizeof id); cJSON *x = cJSON_GetObjectItem(cJSON_GetObjectItem(iv, "series_info"), id); if (!x) x = cJSON_GetObjectItem(cJSON_GetObjectItem(iv, "series_info"), "202"); return json(x, url); }
  if (!strcmp(act, "get_short_epg")) return json(cJSON_GetObjectItem(iv, "short_epg"), url);
  if (!strcmp(act, "get_vod_info")) return json(cJSON_GetObjectItem(iv, "vod_info"), url);
  cJSON *x = cJSON_GetObjectItem(iv, act + 4); /* get_live_streams -> live_streams */
  return x ? json(x, url) : answer(200, strdup("[]"), url); }
static NetResp iptv_m3u(const char *q, const char *url) { /* the same provider as an M3U playlist (get.php?username=mock&password=mock&type=m3u_plus) */
  char u[64], pw[64]; qget(q, "username", u, sizeof u); qget(q, "password", pw, sizeof pw); if (strcmp(u, "mock") || strcmp(pw, "mock")) return answer(401, NULL, url);
  cJSON *iv = cJSON_GetObjectItem(db, "iptv"), *e; Buf b = { 0 }; bput(&b, "#EXTM3U\n");
  if (big()) { for (int i = 0; i < 20000; i++) bput(&b, "#EXTINF:-1 tvg-id=\"c%d\" tvg-logo=\"http://mock.aio/Items/iptvl%d/Images/Primary\" group-title=\"%s TV %d\",%s %s %d HD\nhttp://mock.aio/live/mock/mock/%d.ts\n", i, 10000 + i, BIGW[(i % 80) % 15], i % 80 + 1, BIGW[i % 15], BIGW[(i / 15) % 15], i, 10000 + i);
    for (int i = 0; i < 30000; i++) bput(&b, "#EXTINF:-1 tvg-logo=\"http://mock.aio/Items/iptvv%d/Images/Primary\" group-title=\"%s Films\",The %s %s %d (%d)\nhttp://mock.aio/movie/mock/mock/%d.mkv\n", 100000 + i, BIGW[i % 15], BIGW[i % 15], BIGW[(i / 15) % 15], i, 1980 + i % 45, 100000 + i);
    return answer(200, b.s, url); }
  const char *gc[64] = { 0 }; cJSON_ArrayForEach(e, cJSON_GetObjectItem(iv, "live_categories")) { int c = atoi(js(e, "category_id")); if (c > 0 && c < 64) gc[c] = js(e, "category_name"); }
  cJSON_ArrayForEach(e, cJSON_GetObjectItem(iv, "live_streams")) { int c = atoi(js(e, "category_id")); bput(&b, "#EXTINF:-1 tvg-id=\"%s\" tvg-logo=\"%s\" group-title=\"%s\",%s\nhttp://mock.aio/live/mock/mock/%d.ts\n", js(e, "epg_channel_id"), js(e, "stream_icon"), c > 0 && c < 64 && gc[c] ? gc[c] : "", js(e, "name"), (int)cJSON_GetNumberValue(cJSON_GetObjectItem(e, "stream_id"))); }
  cJSON_ArrayForEach(e, cJSON_GetObjectItem(iv, "vod_streams")) bput(&b, "#EXTINF:-1 tvg-logo=\"%s\" group-title=\"Movies\",%s\nhttp://mock.aio/movie/mock/mock/%d.%s\n", js(e, "stream_icon"), js(e, "name"), (int)cJSON_GetNumberValue(cJSON_GetObjectItem(e, "stream_id")), js(e, "container_extension"));
  for (int ep = 1; ep <= 4; ep++) bput(&b, "#EXTINF:-1 tvg-logo=\"http://mock.aio/Items/iptvs201/Images/Primary\" group-title=\"Series\",Hollow Meridian S01E0%d\nhttp://mock.aio/series/mock/mock/2011%d.mkv\n", ep, ep);
  return answer(200, b.s, url); }

NetResp mock_request(const char *method, const char *url, const char *body, size_t body_len) {
  (void)body_len;
  pthread_mutex_lock(&mu); load();
  const char *p = strstr(url, "://mock.aio") + 11; p += strcspn(p, "/");
  if (!strncmp(p, "/jellyfin", 9)) p += 9;
  char path[512]; size_t pl = strcspn(p, "?"); if (pl >= sizeof path) pl = sizeof path - 1; memcpy(path, p, pl); path[pl] = 0;
  const char *q = p[pl] == '?' ? p + pl + 1 : ""; char a[128], b2[128];
  cJSON *in = body ? cJSON_Parse(body) : NULL; NetResp r;
  if (!strcmp(path, "/System/Info/Public")) r = json(cJSON_GetObjectItem(db, "info"), url);
  else if (!strcmp(path, "/Users/Public")) r = json(cJSON_GetObjectItem(db, "publicUsers"), url);
  else if (!strcmp(path, "/QuickConnect/Enabled")) r = answer(200, strdup("true"), url);
  else if (!strcmp(path, "/QuickConnect/Initiate")) { polls = 0; qcApproved = 0; r = answer(200, strdup("{\"Code\":\"482913\",\"Secret\":\"mock-secret\",\"Authenticated\":false}"), url); }
  else if (!strcmp(path, "/QuickConnect/Authorize")) { const char *c = strstr(q, "code=") ? strstr(q, "code=") + 5 : ""; int ok = !strncmp(c, "482913", 6) && (!c[6] || c[6] == '&');
    if (ok) { qcApproved = 1; const char *f = getenv("AIO_MOCK_QC_FILE"); FILE *o = f ? fopen(f, "w") : NULL; if (o) { fputs("approved", o); fclose(o); } }
    fprintf(stderr, "[mock] Quick Connect approve: %s\n", ok ? "approved" : "unknown code"); r = answer(200, strdup(ok ? "true" : "false"), url); }
  else if (!strcmp(path, "/QuickConnect/Connect")) { const char *f = getenv("AIO_MOCK_QC_FILE"); FILE *in2 = f ? fopen(f, "r") : NULL; if (in2) { qcApproved = 1; fclose(in2); }
    int ok = qcApproved || ++polls >= (getenv("AIO_MOCK_QC") ? atoi(getenv("AIO_MOCK_QC")) : 3);
    char t[160]; snprintf(t, sizeof t, "{\"Code\":\"482913\",\"Secret\":\"mock-secret\",\"Authenticated\":%s}", ok ? "true" : "false"); r = answer(200, strdup(t), url); }
  else if (!strcmp(path, "/Users/AuthenticateWithQuickConnect")) { cJSON *o = auth("u1", "Mona"); r = json(o, url); cJSON_Delete(o); }
  else if (!strcmp(path, "/Users/AuthenticateByName")) { const char *pw = js(in, "Pw");
    if (!strcmp(pw, "wrong")) r = answer(401, strdup("{\"Message\":\"Invalid user name or password\"}"), url);
    else if (!strcmp(pw, "pin")) r = answer(401, strdup("{\"Message\":\"PIN required\"}"), url);
    else { cJSON *o = auth("u1", js(in, "Username")); r = json(o, url); cJSON_Delete(o); } }
  else if (!strcmp(path, "/AIOStreams/Users")) r = json(cJSON_GetObjectItem(db, "profiles"), url);
  else if (!strcmp(path, "/AIOStreams/Token")) { const char *uid = js(in, "UserId"), *name = "?"; cJSON *v;
    cJSON_ArrayForEach(v, cJSON_GetObjectItem(db, "profiles")) if (!strcmp(js(cJSON_GetObjectItem(v, "user"), "Id"), uid)) name = js(cJSON_GetObjectItem(v, "user"), "Name");
    if (!strcmp(uid, "u2") && strcmp(js(in, "Pw"), "1234")) r = answer(401, strdup("{\"Message\":\"Wrong PIN\"}"), url);
    else { cJSON *o = auth(uid, name); r = json(o, url); cJSON_Delete(o); } }
  else if (!strcmp(path, "/UserViews")) { cJSON *o = list_of(cJSON_Duplicate(cJSON_GetObjectItem(db, "views"), 1)); r = json(o, url); cJSON_Delete(o); }
  else if (!strcmp(path, "/Genres")) r = answer(200, strdup("{\"Items\":[],\"TotalRecordCount\":0}"), url);
  else if (!strcmp(path, "/Users/Me")) { cJSON *o = cJSON_CreateObject(); cJSON_AddItemToObject(o, "Configuration", cJSON_Duplicate(cJSON_GetObjectItem(db, "config"), 1)); r = json(o, url); cJSON_Delete(o); }
  else if (!strcmp(path, "/Items")) { cJSON *arr;
    if (qget(q, "Ids", a, sizeof a)) arr = items_where(k_ids, a);
    else if (qget(q, "SearchTerm", a, sizeof a)) { for (char *c = a; *c; c++) if (*c == '+') *c = ' '; arr = items_where(k_search, a); }
    else if (qget(q, "Filters", a, sizeof a)) arr = items_where(!strcmp(a, "IsFavorite") ? k_fav : k_played, "");
    else if (qget(q, "ParentId", a, sizeof a)) { arr = items_where(k_view, a);
      int start = qget(q, "StartIndex", b2, sizeof b2) ? atoi(b2) : 0, lim = qget(q, "Limit", b2, sizeof b2) ? atoi(b2) : 100;
      int total = cJSON_GetArraySize(arr); for (int i = 0; i < start && cJSON_GetArraySize(arr); i++) cJSON_DeleteItemFromArray(arr, 0);
      first_n(arr, lim); cJSON *o = list_of(arr); cJSON_ReplaceItemInObject(o, "TotalRecordCount", cJSON_CreateNumber(total)); r = json(o, url); cJSON_Delete(o); goto out; }
    else arr = cJSON_CreateArray();
    cJSON *o = list_of(arr); r = json(o, url); cJSON_Delete(o); }
  else if (!strcmp(path, "/UserItems/Resume")) { cJSON *o = list_of(items_where(k_resume, "")); r = json(o, url); cJSON_Delete(o); }
  else if (!strcmp(path, "/Shows/NextUp")) { cJSON *arr;
    if (qget(q, "SeriesId", a, sizeof a)) arr = first_n(items_where(k_series_nextup, a), 1); else arr = items_where(k_nextup, "");
    cJSON *o = list_of(arr); r = json(o, url); cJSON_Delete(o); }
  else if (!strncmp(path, "/Shows/", 7) && strstr(path, "/Seasons")) { snprintf(a, sizeof a, "%.*s", (int)(strstr(path, "/Seasons") - path - 7), path + 7);
    cJSON *o = list_of(items_where(k_seasons, a)); r = json(o, url); cJSON_Delete(o); }
  else if (!strncmp(path, "/Shows/", 7) && strstr(path, "/Episodes")) { cJSON *arr;
    snprintf(b2, sizeof b2, "%.*s", (int)(strstr(path, "/Episodes") - path - 7), path + 7);
    if (qget(q, "SeasonId", a, sizeof a)) arr = items_where(k_season, a);
    else { arr = items_where(k_eps, b2); if (qget(q, "StartItemId", a, sizeof a)) {
        while (cJSON_GetArraySize(arr) && strcmp(js(cJSON_GetArrayItem(arr, 0), "Id"), a)) cJSON_DeleteItemFromArray(arr, 0);
        first_n(arr, qget(q, "Limit", b2, sizeof b2) ? atoi(b2) : 100); } }
    cJSON *o = list_of(arr); r = json(o, url); cJSON_Delete(o); }
  else if (!strncmp(path, "/Items/", 7) && strstr(path, "/PlaybackInfo")) {
    snprintf(a, sizeof a, "%.*s", (int)(strstr(path, "/PlaybackInfo") - path - 7), path + 7);
    cJSON *found = items_where(k_id, a), *it = cJSON_GetArrayItem(found, 0); char which[32];
    snprintf(which, sizeof which, "%s", it && *js(it, "_streams") ? js(it, "_streams") : "default"); cJSON_Delete(found);
    cJSON *o = cJSON_CreateObject(); cJSON_AddItemToObject(o, "MediaSources", cJSON_Duplicate(cJSON_GetObjectItem(cJSON_GetObjectItem(db, "streams"), which), 1));
    cJSON_AddStringToObject(o, "PlaySessionId", "mock-session"); r = json(o, url); cJSON_Delete(o);
    pthread_mutex_unlock(&mu); cJSON_Delete(in); struct timespec ts = { 0, 700 * 1000000L }; nanosleep(&ts, NULL); return r; /* a stream search takes a moment */ }
  else if (!strncmp(path, "/Items/", 7) && strstr(path, "/Similar")) {
    snprintf(a, sizeof a, "%.*s", (int)(strstr(path, "/Similar") - path - 7), path + 7); cJSON *it = find_item(a);
    cJSON *arr = items_where(k_view, it ? js(it, "_view") : ""), *v; int i = 0;
    cJSON_ArrayForEach(v, arr) { if (!strcmp(js(v, "Id"), a)) { cJSON_DeleteItemFromArray(arr, i); break; } i++; }
    cJSON *o = list_of(arr); r = json(o, url); cJSON_Delete(o); }
  else if (!strncmp(path, "/UserItems/", 11) && strstr(path, "/UserData") && in) {
    snprintf(a, sizeof a, "%.*s", (int)(strstr(path, "/UserData") - path - 11), path + 11); cJSON *v;
    cJSON_ArrayForEach(v, in) if (v->string) put_ud(a, v->string, cJSON_Duplicate(v, 1));
    fprintf(stderr, "[mock] %s %s %s\n", method, path, body); r = answer(200, strdup("{}"), url); }
  else if (!strcmp(path, "/Sessions/Playing/Stopped") && in) { /* the stop keeps the place, as the server does */
    const char *id = js(in, "ItemId"); double pos = cJSON_GetNumberValue(cJSON_GetObjectItem(in, "PositionTicks")), rt = cJSON_GetNumberValue(cJSON_GetObjectItem(in, "RunTimeTicks")); char iso[40]; now_iso(iso, sizeof iso);
    int done = rt > 0 && pos >= rt * 0.9; put_ud(id, "PlaybackPositionTicks", cJSON_CreateNumber(done ? 0 : pos)); if (done) put_ud(id, "Played", cJSON_CreateTrue()); put_ud(id, "LastPlayedDate", cJSON_CreateString(iso));
    fprintf(stderr, "[mock] %s %s %s\n", method, path, body); r = answer(204, NULL, url); }
  else if (!strncmp(path, "/Items/", 7) && strstr(path, "/Images/")) {
    snprintf(a, sizeof a, "%.*s", (int)(strstr(path, "/Images/") - path - 7), path + 7);
    int wide = strstr(path, "Backdrop") || strstr(path, "Thumb") || (strstr(a, "e") && a[0] == 's' && strlen(a) > 4);
    r = wide ? png(a, 320, 180, url) : png(a, 120, 180, url); }
  else if (!strncmp(path, "/Sessions/", 10) || !strncmp(path, "/UserItems/", 11) || !strncmp(path, "/Users/Configuration", 20)) {
    fprintf(stderr, "[mock] %s %s %s\n", method, path, body ? body : ""); r = answer(204, NULL, url); }
  else if (!strncmp(path, "/DisplayPreferences/", 20)) { /* the web client's settings document (core/aioprefs.c): mock.json's "displayPrefs", replaced by a POST (this run only) */
    if (!strcmp(method, "POST") && in) { cJSON_DeleteItemFromObject(db, "displayPrefs"); cJSON_AddItemToObject(db, "displayPrefs", cJSON_Duplicate(in, 1)); fprintf(stderr, "[mock] %s %s %s\n", method, path, body); r = answer(204, NULL, url); }
    else { cJSON *d = cJSON_GetObjectItem(db, "displayPrefs"); if (!d) { d = cJSON_AddObjectToObject(db, "displayPrefs"); cJSON_AddStringToObject(d, "Id", path + 20); cJSON_AddStringToObject(d, "Client", "aiostreams-web"); cJSON_AddObjectToObject(d, "CustomPrefs"); } r = json(d, url); } }
  else if (!strcmp(path, "/player_api.php")) r = iptv_api(q, url); /* the fake Xtream Codes provider (the IPTV build) */
  else if (!strcmp(path, "/get.php")) r = iptv_m3u(q, url);
  else if (!strncmp(path, "/live/", 6) && strstr(path, "/mock/mock/")) { /* a channel: an HLS playlist of one segment, or the segment (MPEG-TS sync bytes); 101: no HLS (the .ts plays), 111: off air */
    const char *f = strrchr(path, '/') + 1; int id = atoi(f[0] == 's' ? f + 3 : f);
    if (id == 111 || (id == 101 && strstr(f, ".m3u8"))) r = answer(404, NULL, url);
    else if (strstr(f, ".m3u8")) { char t[200]; snprintf(t, sizeof t, "#EXTM3U\n#EXT-X-VERSION:3\n#EXT-X-TARGETDURATION:6\n#EXT-X-MEDIA-SEQUENCE:1\n#EXTINF:6.0,\nseg%d_1.ts\n", id); r = answer(200, strdup(t), url); }
    else { size_t n = 188 * 12; char *b = calloc(1, n + 1); for (size_t i = 0; i < n; i += 188) b[i] = 0x47; r = (NetResp){ 200, b, n, strdup(url) }; } }
  else if (!strncmp(path, "/live/", 6) || !strncmp(path, "/movie/", 7) || !strncmp(path, "/series/", 8)) r = answer(strstr(path, "/mock/mock/") ? 200 : 403, NULL, url); /* (its streams: the player's look) */
  else if (!strncmp(path, "/video/", 7)) r = answer(200, NULL, url); /* (the player's look at a file) */
  else { fprintf(stderr, "[mock] no answer for %s %s\n", method, path); r = answer(404, strdup("{\"Message\":\"Not in the mock\"}"), url); }
out:
  pthread_mutex_unlock(&mu); cJSON_Delete(in); return r;
}
