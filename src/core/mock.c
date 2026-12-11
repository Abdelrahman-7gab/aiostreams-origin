/* Development only: with AIO_MOCK=1 the host "mock.aio" answers like an AIOStreams server, from tools/mock.json
   (AIO_MOCK_FILE overrides), so every screen and the player can be walked on the Mac without a server.
   It answers at the HTTP level, so aio.c parses the same JSON a real server sends. Pictures are made up:
   a gradient PNG per item. Sign-in: any password works, "pin" asks for the PIN, "wrong" is refused. */
#include "core/net.h"
#include "cJSON.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static cJSON *db; static int polls;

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
static int k_id(const cJSON *v, const char *a) { return !strcmp(js(v, "Id"), a); }
static int k_season(const cJSON *v, const char *a) { return !strcmp(js(v, "SeasonId"), a); }
static int k_seasons(const cJSON *v, const char *a) { return !strcmp(js(v, "Type"), "Season") && !strcmp(js(v, "SeriesId"), a); }
static int k_eps(const cJSON *v, const char *a) { return !strcmp(js(v, "Type"), "Episode") && !strcmp(js(v, "SeriesId"), a); }
static int k_resume(const cJSON *v, const char *a) { (void)a; const cJSON *u = cJSON_GetObjectItem(v, "UserData"); return cJSON_GetNumberValue(cJSON_GetObjectItem(u, "PlaybackPositionTicks")) > 0; }
static int k_nextup(const cJSON *v, const char *a) { return cJSON_IsTrue(cJSON_GetObjectItem(v, "_nextup")) && (!*a || !strcmp(js(v, "SeriesId"), a)); }
static int k_series_nextup(const cJSON *v, const char *a) { /* the in-progress or first unplayed episode */
  if (strcmp(js(v, "Type"), "Episode") || strcmp(js(v, "SeriesId"), a)) return 0;
  return !cJSON_IsTrue(cJSON_GetObjectItem(cJSON_GetObjectItem(v, "UserData"), "Played")); }

/* /Items filters: the query's SearchTerm, IncludeItemTypes, Filters, PersonIds, GenreIds, ParentId */
static void qdec(char *v) { char *o = v; for (char *c = v; *c; c++) { if (*c == '%' && c[1] && c[2]) { char h[3] = { c[1], c[2], 0 }; *o++ = (char)strtol(h, NULL, 16); c += 2; } else *o++ = *c == '+' ? ' ' : *c; } *o = 0; }
static int has_str(const cJSON *arr, const char *key, const char *val) { const cJSON *v; cJSON_ArrayForEach(v, arr) { const char *x = key ? js(v, key) : cJSON_IsString(v) ? v->valuestring : ""; if (!strcasecmp(x, val)) return 1; } return 0; }
static const char *genre_name(const char *id) { const cJSON *g; cJSON_ArrayForEach(g, cJSON_GetObjectItem(db, "genres")) if (!strcmp(js(g, "Id"), id)) return js(g, "Name"); return ""; }
static int k_query(const cJSON *v, const char *q) {
  char a[256]; const cJSON *ud = cJSON_GetObjectItem(v, "UserData");
  if (qget(q, "ParentId", a, sizeof a) && strcmp(js(v, "_view"), a)) return 0;
  if (qget(q, "IncludeItemTypes", a, sizeof a)) { char t[64]; snprintf(t, sizeof t, "%s", js(v, "Type")); qdec(a); int ok = 0; for (char *p = strtok(a, ","); p; p = strtok(NULL, ",")) if (!strcmp(p, t)) ok = 1; if (!ok) return 0; }
  else if (!strcmp(js(v, "Type"), "Person") || !strcmp(js(v, "Type"), "Season") || !strcmp(js(v, "Type"), "Episode")) return 0;
  if (qget(q, "SearchTerm", a, sizeof a)) { qdec(a); if (!strcasestr(js(v, "Name"), a)) return 0; }
  if (qget(q, "PersonIds", a, sizeof a) && (qdec(a), 1) && !has_str(cJSON_GetObjectItem(v, "People"), "Id", a)) return 0;
  if (qget(q, "GenreIds", a, sizeof a) && (qdec(a), *a) && !has_str(cJSON_GetObjectItem(v, "Genres"), NULL, genre_name(a))) return 0;
  if (qget(q, "Filters", a, sizeof a)) {
    if (!strcmp(a, "IsFavorite") && !cJSON_IsTrue(cJSON_GetObjectItem(ud, "IsFavorite"))) return 0;
    if (!strcmp(a, "IsPlayed") && !cJSON_IsTrue(cJSON_GetObjectItem(ud, "Played"))) return 0;
    if (!strcmp(a, "IsUnplayed") && cJSON_IsTrue(cJSON_GetObjectItem(ud, "Played"))) return 0;
    if (!strcmp(a, "IsResumable") && !(cJSON_GetNumberValue(cJSON_GetObjectItem(ud, "PlaybackPositionTicks")) > 0)) return 0; }
  return 1;
}
static int by_name(const void *a, const void *b) { return strcasecmp(js(*(cJSON *const *)a, "Name"), js(*(cJSON *const *)b, "Name")); }
static cJSON *sorted(cJSON *arr, const char *q) { /* SortBy SortName only (the rest keep the file's order) */
  char a[64], o[32] = ""; if (!qget(q, "SortBy", a, sizeof a) || strncmp(a, "SortName", 8)) return arr; qget(q, "SortOrder", o, sizeof o);
  int n = cJSON_GetArraySize(arr); cJSON **v = malloc((size_t)(n + 1) * sizeof *v); for (int i = 0; i < n; i++) v[i] = cJSON_DetachItemFromArray(arr, 0);
  qsort(v, (size_t)n, sizeof *v, by_name); for (int i = 0; i < n; i++) cJSON_AddItemToArray(arr, v[!strcmp(o, "Descending") ? n - 1 - i : i]); free(v); return arr; }
static char subs_text[64 * 1024];
static const char *subtitle_file(int vtt) { /* a line every 4 s for 10 minutes */
  size_t o = 0; if (vtt) o += (size_t)snprintf(subs_text, sizeof subs_text, "WEBVTT\n\n");
  for (int i = 0; i < 150 && o < sizeof subs_text - 200; i++) { int s = i * 4 + 1, e = s + 3;
    if (vtt) o += (size_t)snprintf(subs_text + o, sizeof subs_text - o, "%02d:%02d:%02d.000 --> %02d:%02d:%02d.500\n<i>English SDH</i> line %d\nthe second row\n\n", s / 3600, s / 60 % 60, s % 60, e / 3600, e / 60 % 60, e % 60, i + 1);
    else o += (size_t)snprintf(subs_text + o, sizeof subs_text - o, "%d\n%02d:%02d:%02d,000 --> %02d:%02d:%02d,500\nL\xc3\xadnea %d en espa\xc3\xb1ol\n\n", i + 1, s / 3600, s / 60 % 60, s % 60, e / 3600, e / 60 % 60, e % 60, i + 1); }
  return subs_text;
}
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
  else if (!strcmp(path, "/QuickConnect/Initiate")) { polls = 0; r = answer(200, strdup("{\"Code\":\"482913\",\"Secret\":\"mock-secret\",\"Authenticated\":false}"), url); }
  else if (!strcmp(path, "/QuickConnect/Connect")) { int ok = ++polls >= (getenv("AIO_MOCK_QC") ? atoi(getenv("AIO_MOCK_QC")) : 3);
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
  else if (!strcmp(path, "/Genres")) { cJSON *o = list_of(cJSON_Duplicate(cJSON_GetObjectItem(db, "genres"), 1)); r = json(o, url); cJSON_Delete(o); }
  else if (!strncmp(path, "/MediaSegments/", 15)) { cJSON *o = list_of(cJSON_Duplicate(cJSON_GetObjectItem(db, "segments"), 1)); r = json(o, url); cJSON_Delete(o); }
  else if (strstr(path, "/Subtitles/")) r = answer(200, strdup(subtitle_file(strstr(path, ".vtt") != NULL)), url);
  else if (!strncmp(path, "/DisplayPreferences/", 20)) { cJSON *dp = cJSON_GetObjectItem(db, "displayPrefs"); const char *doc = path + 20;
    if (!strcmp(method, "POST") && in) { cJSON_DeleteItemFromObject(dp, doc); cJSON_AddItemToObject(dp, doc, cJSON_Duplicate(cJSON_GetObjectItem(in, "CustomPrefs"), 1)); fprintf(stderr, "[mock] POST %s %s\n", path, body); r = answer(204, NULL, url); }
    else { cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "Id", doc); cJSON *cp = cJSON_GetObjectItem(dp, doc); cJSON_AddItemToObject(o, "CustomPrefs", cp ? cJSON_Duplicate(cp, 1) : cJSON_CreateObject()); r = json(o, url); cJSON_Delete(o); } }
  else if (!strncmp(path, "/Users/Configuration", 20) && in) { cJSON *c = cJSON_GetObjectItem(db, "config"), *v;
    cJSON_ArrayForEach(v, in) { cJSON_DeleteItemFromObject(c, v->string); cJSON_AddItemToObject(c, v->string, cJSON_Duplicate(v, 1)); }
    fprintf(stderr, "[mock] POST %s %s\n", path, body); r = answer(204, NULL, url); }
  else if (!strncmp(path, "/UserItems/", 11) && strstr(path, "/UserData") && in) { char id[64]; snprintf(id, sizeof id, "%.*s", (int)(strstr(path, "/UserData") - path - 11), path + 11);
    cJSON *v; cJSON_ArrayForEach(v, cJSON_GetObjectItem(db, "items")) if (!strcmp(js(v, "Id"), id)) { cJSON *ud = cJSON_GetObjectItem(v, "UserData"), *x;
      cJSON_ArrayForEach(x, in) { cJSON_DeleteItemFromObject(ud, x->string); cJSON_AddItemToObject(ud, x->string, cJSON_Duplicate(x, 1)); } }
    fprintf(stderr, "[mock] POST %s %s\n", path, body); r = answer(204, NULL, url); }
  else if (!strcmp(path, "/Users/Me")) { cJSON *o = cJSON_CreateObject(); cJSON_AddItemToObject(o, "Configuration", cJSON_Duplicate(cJSON_GetObjectItem(db, "config"), 1)); r = json(o, url); cJSON_Delete(o); }
  else if (!strcmp(path, "/Items")) { cJSON *arr;
    if (qget(q, "Ids", a, sizeof a)) arr = items_where(k_id, a);
    else if (qget(q, "ParentId", a, sizeof a) || qget(q, "SearchTerm", a, sizeof a) || qget(q, "Filters", a, sizeof a) || qget(q, "PersonIds", a, sizeof a)) { arr = sorted(items_where(k_query, q), q);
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
    cJSON *o = cJSON_CreateObject(), *ms = cJSON_Duplicate(cJSON_GetObjectItem(cJSON_GetObjectItem(db, "streams"), which), 1);
    if (in && *js(in, "MediaSourceId")) { cJSON *v; cJSON_ArrayForEach(v, ms) cJSON_AddItemToObject(v, "MediaStreams", cJSON_Duplicate(cJSON_GetObjectItem(db, "mediaStreams"), 1)); }
    cJSON_AddItemToObject(o, "MediaSources", ms);
    cJSON_AddStringToObject(o, "PlaySessionId", "mock-session"); r = json(o, url); cJSON_Delete(o);
    pthread_mutex_unlock(&mu); cJSON_Delete(in); struct timespec ts = { 0, 700 * 1000000L }; nanosleep(&ts, NULL); return r; /* a stream search takes a moment */ }
  else if (!strncmp(path, "/Items/", 7) && strstr(path, "/Images/")) {
    snprintf(a, sizeof a, "%.*s", (int)(strstr(path, "/Images/") - path - 7), path + 7);
    int wide = strstr(path, "Backdrop") || strstr(path, "Thumb") || (strstr(a, "e") && a[0] == 's' && strlen(a) > 4);
    r = wide ? png(a, 320, 180, url) : png(a, 120, 180, url); }
  else if (!strncmp(path, "/Sessions/", 10) || !strncmp(path, "/UserItems/", 11) || !strncmp(path, "/Users/Configuration", 20)) {
    fprintf(stderr, "[mock] %s %s %s\n", method, path, body ? body : ""); r = answer(204, NULL, url); }
  else { fprintf(stderr, "[mock] no answer for %s %s\n", method, path); r = answer(404, strdup("{\"Message\":\"Not in the mock\"}"), url); }
out:
  pthread_mutex_unlock(&mu); cJSON_Delete(in); return r;
}
