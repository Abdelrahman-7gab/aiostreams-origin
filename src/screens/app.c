/* The screens' shared state and widgets. See app.h. */
#include "screens/app.h"
#include "platform/plat.h"
#include "cJSON.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

AioSession S; Settings SET; AioPrefs PREFS; int prefs_loaded, app_watch_changed;

/* ---------- session, settings ---------- */
static void data_path(char *out, size_t n, const char *name) {
  const char *m = getenv("AIO_MOCK"); /* the mock server's sign-in never replaces a real one */
  snprintf(out, n, "%s/%s%s.json", plat_data_dir(), name, m && atoi(m) > 0 ? "-mock" : "");
}
/* S: the server's settings document, a copy on the TV (settings.json: {"prefs":{key:value}}) */
static AioPair *SP; static int nSP, spRead; /* spRead: the server's document was read (sending it back is safe) */
static AioPair *DP; static int nDP; /* D */
static PlayerSettings PS;
static int choice(const char *v, const char *const *names, int dflt) { for (int i = 0; v && names[i]; i++) if (!strcmp(v, names[i])) return i; return dflt; }
static unsigned hex(const char *v, unsigned dflt) { return v && v[0] == '#' && strlen(v) == 7 ? (unsigned)strtoul(v + 1, NULL, 16) : dflt; }
static int dint(const char *k, int dflt) { const char *v = dset_get(k, NULL); return v && *v ? atoi(v) : dflt; }
static void sp_apply(void) {
  static const char *const prompts[] = { "credits", "end", "off", NULL }, *const segs[] = { "ask", "skip", "none", NULL },
    *const segKeys[] = { "segmentIntro", "segmentRecap", "segmentOutro", "segmentPreview", "segmentCommercial" },
    *const sizes[] = { "tiny", "small", "normal", "large", "huge", NULL }, *const outlines[] = { "none", "thin", "normal", "thick", NULL },
    *const fits[] = { "fit", "crop", "stretch", NULL };
  static const float scale[] = { 0.65f, 0.8f, 1, 1.25f, 1.5f };
  PlayerSettings p = { 0 };
  p.autoplay_first = sset_flag("autoPlayFirst", 0); p.preload_versions = sset_flag("preloadVersions", 0);
  p.next_prompt = choice(sset_get("nextPrompt", NULL), prompts, 0); p.next_lead_s = sset_int("nextLead", 30); p.next_countdown_s = sset_int("nextCountdown", 15);
  p.next_fallback_first = sset_flag("nextFallbackFirst", 1); p.still_watching = sset_int("stillWatching", 3);
  p.skip_fillers = sset_flag("skipFillers", 1); p.skip_recaps = sset_flag("skipRecaps", 1); p.chapter_skips = sset_flag("chapterSkips", 1);
  for (int i = 0; i < SEG_N; i++) p.segment[i] = choice(sset_get(segKeys[i], NULL), segs, SEG_ASK);
  p.try_next_version = dint("tryNextVersion", 1); p.versions_at_once = dint("versionsAtOnce", 1); p.start_next_after_s = dint("startNextAfter", 4);
  p.wait_chosen_s = dint("waitChosen", 2); p.back_minimises = !strcmp(dset_get("playerBack", "stop"), "minimise"); p.skip_s = dint("seekStep", 10);
  p.held_rate = (float)atof(dset_get("holdRate", "2")); p.show_clock = dint("clock", 1); p.seek_previews = dint("thumbnails", 1);
  p.video_fit = choice(dset_get("videoFit", NULL), fits, FIT_FIT); p.play_usenet = dint("playUsenet", 1);
  p.sub_scale = scale[choice(sset_get("subtitleSize", NULL), sizes, 2)]; p.sub_outline_px = choice(sset_get("subtitleOutline", NULL), outlines, 2);
  snprintf(p.sub_font, sizeof p.sub_font, "%s", sset_get("subtitleFont", "default"));
  p.sub_color = hex(sset_get("subtitleColor", NULL), 0xffffff); p.sub_outline_color = hex(sset_get("subtitleOutlineColor", NULL), 0);
  p.sub_bg_color = hex(sset_get("subtitleBackgroundColor", NULL), 0); p.sub_bg_opacity = sset_int("subtitleBackgroundOpacity", 0);
  p.sub_bold = sset_flag("subtitleBold", 0); p.sub_shadow = sset_flag("subtitleShadow", 0); p.sub_override_styled = sset_flag("subtitleOverrideStyled", 0);
  p.sub_position = sset_int("subtitlePosition", 0); if (p.sub_position < -3) p.sub_position = -3; if (p.sub_position > 30) p.sub_position = 30;
  p.sub_hdr_brightness = dint("hdrBrightness", 80);
  PS = p; SET.autoplay_first = p.autoplay_first;
}
const PlayerSettings *player_settings(void) { return &PS; }
const char *dset_get(const char *key, const char *dflt) { for (int i = 0; i < nDP; i++) if (!strcmp(DP[i].key, key)) return DP[i].value; return dflt; }
static void pairs_put(AioPair **pp, int *n, const char *key, const char *value, const char *dflt) {
  AioPair *p = *pp; int at = -1; for (int i = 0; i < *n; i++) if (!strcmp(p[i].key, key)) at = i;
  int drop = !value || (dflt && !strcmp(value, dflt));
  if (at >= 0) { free(p[at].value); if (drop) { free(p[at].key); p[at] = p[--*n]; } else p[at].value = strdup(value); }
  else if (!drop) { p = realloc(p, (size_t)(*n + 2) * sizeof *p); p[*n].key = strdup(key); p[*n].value = strdup(value); ++*n; *pp = p; }
}
void dset_set(const char *key, const char *value, const char *dflt) { pairs_put(&DP, &nDP, key, value, dflt); sp_apply(); app_save_settings(); }
const char *sset_get(const char *key, const char *dflt) { for (int i = 0; i < nSP; i++) if (!strcmp(SP[i].key, key)) return SP[i].value; return dflt; }
int sset_flag(const char *key, int dflt) { const char *v = sset_get(key, NULL); return v ? !strcmp(v, "1") || !strcmp(v, "true") : dflt; }
int sset_int(const char *key, int dflt) { const char *v = sset_get(key, NULL); return v && *v ? atoi(v) : dflt; }
void app_load(void) {
  char p[1200]; data_path(p, sizeof p, "session");
  aio_session_init(&S); aio_load(&S, p);
  data_path(p, sizeof p, "settings");
  FILE *f = fopen(p, "rb"); char b[16384]; size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0; if (f) fclose(f); b[n] = 0;
  cJSON *j = n ? cJSON_Parse(b) : NULL, *v; aio_pairs_free(SP, nSP); SP = NULL; nSP = 0;
  const cJSON *pr = cJSON_GetObjectItem(j, "prefs"); SP = calloc((size_t)cJSON_GetArraySize(pr) + 1, sizeof *SP);
  cJSON_ArrayForEach(v, pr) if (cJSON_IsString(v) && v->string) { SP[nSP].key = strdup(v->string); SP[nSP].value = strdup(v->valuestring); nSP++; }
  aio_pairs_free(DP, nDP); DP = NULL; nDP = 0;
  cJSON_ArrayForEach(v, cJSON_GetObjectItem(j, "device")) if (cJSON_IsString(v) && v->string) pairs_put(&DP, &nDP, v->string, v->valuestring, NULL);
  if (cJSON_IsTrue(cJSON_GetObjectItem(j, "autoPlayFirst")) && !sset_get("autoPlayFirst", NULL)) sset_set("autoPlayFirst", "1", "0"); /* (phase 1 kept it here) */
  cJSON_Delete(j); sp_apply();
}
void app_save_session(void) { char p[1200]; data_path(p, sizeof p, "session"); if (aio_save(&S, p)) fprintf(stderr, "[app] could not save the session\n"); }
void app_save_settings(void) {
  char p[1200]; data_path(p, sizeof p, "settings"); cJSON *j = cJSON_CreateObject(), *pr = cJSON_AddObjectToObject(j, "prefs");
  for (int i = 0; i < nSP; i++) cJSON_AddStringToObject(pr, SP[i].key, SP[i].value);
  cJSON *dv = cJSON_AddObjectToObject(j, "device"); for (int i = 0; i < nDP; i++) cJSON_AddStringToObject(dv, DP[i].key, DP[i].value);
  char *t = cJSON_PrintUnformatted(j); cJSON_Delete(j); FILE *f = t ? fopen(p, "wb") : NULL; if (f) { fputs(t, f); fclose(f); } free(t);
}
typedef struct { int rc, got, send; AioPrefs prefs; AioPair *pairs; int n; AioErr e; char user[64]; } SyncJob;
static void sync_work(void *ud) { SyncJob *j = ud;
  if (j->send) { j->rc = aio_custom_prefs_set(&S, "aiostreams-web", j->pairs, j->n, &j->e); return; }
  j->rc = aio_prefs_get(&S, &j->prefs, &j->e); j->got = !aio_custom_prefs_get(&S, "aiostreams-web", &j->pairs, &j->n, NULL); }
static void sync_done(void *ud) { SyncJob *j = ud;
  if (strcmp(j->user, S.user_id)) {} /* (another user by now) */
  else if (j->send) { if (j->rc) { fprintf(stderr, "[settings] not sent: %s\n", j->e.msg); toast("Could not save that setting"); } }
  else {
    if (!j->rc) { PREFS = j->prefs; prefs_loaded = 1; fprintf(stderr, "[settings] next-episode autoplay %s, subtitles %s\n", PREFS.next_episode_autoplay ? "on" : "off", PREFS.subtitle_mode[0] ? PREFS.subtitle_mode : "Default"); }
    if (j->got) { aio_pairs_free(SP, nSP); SP = j->pairs; nSP = j->n; j->pairs = NULL; j->n = 0; spRead = 1; sp_apply(); app_save_settings(); fprintf(stderr, "[settings] %d server settings\n", nSP); }
    screen_redraw(); }
  aio_pairs_free(j->pairs, j->n); free(j); }
void settings_sync(void) { spRead = 0; SyncJob *j = calloc(1, sizeof *j); snprintf(j->user, sizeof j->user, "%s", S.user_id); net_job(sync_work, sync_done, j); }
/* Ported from Viren070/AIOStreams packages/web/src/lib/settings/store.ts: defaults are left out, "saved":"1" marks the document */
void sset_set(const char *key, const char *value, const char *dflt) {
  pairs_put(&SP, &nSP, key, value, dflt); pairs_put(&SP, &nSP, "saved", "1", NULL);
  sp_apply(); app_save_settings();
  if (!spRead || !aio_signed_in(&S)) return; /* ponytail: sent at once, no 500 ms debounce; settings change one press at a time */
  SyncJob *j = calloc(1, sizeof *j); snprintf(j->user, sizeof j->user, "%s", S.user_id); j->send = 1; j->n = nSP; j->pairs = calloc((size_t)nSP + 1, sizeof *j->pairs);
  for (int i = 0; i < nSP; i++) { j->pairs[i].key = strdup(SP[i].key); j->pairs[i].value = strdup(SP[i].value); }
  net_job(sync_work, sync_done, j);
}
typedef struct { char key[48], val[48]; int b, isBool; AioErr e; int rc; } JJob;
static void j_work(void *ud) { JJob *j = ud; j->rc = j->isBool ? aio_prefs_set_bool(&S, j->key, j->b, &j->e) : aio_prefs_set_string(&S, j->key, j->val, &j->e); }
static void j_done(void *ud) { JJob *j = ud; if (j->rc) toast("Could not save that setting"); free(j); }
void prefs_set_string(const char *key, const char *value) { JJob *j = calloc(1, sizeof *j); snprintf(j->key, sizeof j->key, "%s", key); snprintf(j->val, sizeof j->val, "%s", value ? value : ""); net_job(j_work, j_done, j); }
void prefs_set_bool(const char *key, int value) { JJob *j = calloc(1, sizeof *j); snprintf(j->key, sizeof j->key, "%s", key); j->b = value; j->isBool = 1; net_job(j_work, j_done, j); }
void app_host(const char *base, char *out, size_t n) {
  const char *h = strstr(base ? base : "", "://"); h = h ? h + 3 : (base ? base : "");
  size_t l = strcspn(h, "/?#"); const char *at = memchr(h, '@', l); if (at) { l -= (size_t)(at + 1 - h); h = at + 1; } /* (never credentials) */
  snprintf(out, n, "%.*s", (int)l, h);
}

/* ---------- text ---------- */
float tdraw(const char *s, float x, float y, float size, float lh, int bold, uint32_t c) {
  return text_draw(s, x, y + (lh - text_line_h(size)) / 2, size, bold, c); }
float tdraw_fit(const char *s, float x, float y, float size, float lh, int bold, uint32_t c, float maxW) {
  return text_draw_fit(s, x, y + (lh - text_line_h(size)) / 2, size, bold, c, maxW); }
void tdraw_c(const char *s, float cx, float y, float size, float lh, int bold, uint32_t c) {
  tdraw(s, cx - text_width(s, size, bold) / 2, y, size, lh, bold, c); }

/* ---------- vector shapes: the mockup's SVG paths, filled into alpha textures once ---------- */
typedef struct { float x0, y0, x1, y1; } Edge;
typedef struct { Edge *e; int n, cap; float cx, cy, sx, sy, k, ox, oy; } Poly;
static void edge(Poly *p, float x0, float y0, float x1, float y1) {
  if (p->n == p->cap) { p->cap = p->cap ? p->cap * 2 : 256; p->e = realloc(p->e, (size_t)p->cap * sizeof *p->e); }
  p->e[p->n++] = (Edge){ (x0 - p->ox) * p->k, (y0 - p->oy) * p->k, (x1 - p->ox) * p->k, (y1 - p->oy) * p->k };
}
static void line_to(Poly *p, float x, float y) { edge(p, p->cx, p->cy, x, y); p->cx = x; p->cy = y; }
static void cubic(Poly *p, float x1, float y1, float x2, float y2, float x, float y) {
  float x0 = p->cx, y0 = p->cy;
  for (int i = 1; i <= 16; i++) { float t = i / 16.0f, u = 1 - t;
    line_to(p, u*u*u*x0 + 3*u*u*t*x1 + 3*u*t*t*x2 + t*t*t*x, u*u*u*y0 + 3*u*u*t*y1 + 3*u*t*t*y2 + t*t*t*y); }
}
/* SVG arc, endpoint form -> centre form (SVG 1.1 F.6.5) */
static void arc(Poly *p, float rx, float ry, int large, int sweep, float x, float y) {
  float x0 = p->cx, y0 = p->cy; if (rx == 0 || ry == 0) { line_to(p, x, y); return; }
  rx = fabsf(rx); ry = fabsf(ry);
  float dx = (x0 - x) / 2, dy = (y0 - y) / 2, l = dx * dx / (rx * rx) + dy * dy / (ry * ry);
  if (l > 1) { rx *= sqrtf(l); ry *= sqrtf(l); }
  float num = rx*rx*ry*ry - rx*rx*dy*dy - ry*ry*dx*dx, den = rx*rx*dy*dy + ry*ry*dx*dx;
  float co = sqrtf(fmaxf(0, num / den)) * (large == sweep ? -1 : 1);
  float cxp = co * rx * dy / ry, cyp = -co * ry * dx / rx, cx = cxp + (x0 + x) / 2, cy = cyp + (y0 + y) / 2;
  float a0 = atan2f((dy - cyp) / ry, (dx - cxp) / rx), a1 = atan2f((-dy - cyp) / ry, (-dx - cxp) / rx), da = a1 - a0;
  if (sweep && da < 0) da += 2 * (float)M_PI; else if (!sweep && da > 0) da -= 2 * (float)M_PI;
  int n = (int)(fabsf(da) / 0.15f) + 2;
  for (int i = 1; i <= n; i++) { float a = a0 + da * i / n; line_to(p, cx + rx * cosf(a), cy + ry * sinf(a)); }
  p->cx = x; p->cy = y;
}
static void path(Poly *p, const char *d) {
  char cmd = 0; float sx = 0, sy = 0;
  while (*d) {
    while (*d == ' ' || *d == ',') d++; if (!*d) break;
    if ((*d >= 'A' && *d <= 'Z') || (*d >= 'a' && *d <= 'z')) cmd = *d++;
    if (cmd == 'z' || cmd == 'Z') { line_to(p, sx, sy); continue; }
    float v[7]; int need = strchr("Mm", cmd) || strchr("Ll", cmd) ? 2 : strchr("HhVv", cmd) ? 1 : strchr("Cc", cmd) ? 6 : 7;
    for (int i = 0; i < need; i++) { while (*d == ' ' || *d == ',') d++; char *e; v[i] = strtof(d, &e); d = e; }
    int rel = cmd >= 'a'; float bx = rel ? p->cx : 0, by = rel ? p->cy : 0;
    switch (cmd | 32) {
      case 'm': p->cx = sx = v[0] + bx; p->cy = sy = v[1] + by; cmd = rel ? 'l' : 'L'; break;
      case 'l': line_to(p, v[0] + bx, v[1] + by); break;
      case 'h': line_to(p, v[0] + bx, p->cy); break;
      case 'v': line_to(p, p->cx, v[0] + by); break;
      case 'c': cubic(p, v[0] + bx, v[1] + by, v[2] + bx, v[3] + by, v[4] + bx, v[5] + by); break;
      case 'a': arc(p, v[0], v[1], v[3] != 0, v[4] != 0, v[5] + bx, v[6] + by); break;
    }
  }
}
/* nonzero fill, 4 rows a pixel with exact horizontal coverage */
static GLuint fill(Poly *p, int n) {
  float *cov = calloc((size_t)n * n, sizeof *cov); float *xs = malloc((size_t)p->n * sizeof *xs); int *ds = malloc((size_t)p->n * sizeof *ds);
  for (int sy = 0; sy < n * 4; sy++) { float yy = (sy + 0.5f) / 4; int m = 0;
    for (int i = 0; i < p->n; i++) { Edge *e = &p->e[i];
      if ((e->y0 <= yy && yy < e->y1) || (e->y1 <= yy && yy < e->y0)) { float x = e->x0 + (yy - e->y0) * (e->x1 - e->x0) / (e->y1 - e->y0); int d = e->y1 > e->y0 ? 1 : -1;
        int k = m++; while (k > 0 && xs[k - 1] > x) { xs[k] = xs[k - 1]; ds[k] = ds[k - 1]; k--; } xs[k] = x; ds[k] = d; } }
    float *row = cov + (size_t)(sy / 4) * n; int w = 0;
    for (int i = 0; i + 1 < m; i++) { w += ds[i]; if (!w) continue;
      float a = fmaxf(0, xs[i]), b = fminf((float)n, xs[i + 1]);
      for (int px = (int)a; px < n && px < b; px++) row[px] += 0.25f * (fminf(b, px + 1.0f) - fmaxf(a, (float)px)); } }
  unsigned char *a = malloc((size_t)n * n); for (int i = 0; i < n * n; i++) a[i] = (unsigned char)(fminf(1, cov[i]) * 255 + 0.5f);
  GLuint t = gfx_tex_create(a, n, n, 1); free(a); free(cov); free(xs); free(ds); free(p->e); return t;
}
static const char *ICONS[IC_N] = {
  "M7 4v16l13-8z", "M6 4h4v16H6zm8 0h4v16h-4z", "M12 3 2 11.5h3V21h5.5v-6h3v6H19v-9.5h3z",
  "M10 3a7 7 0 0 1 5.6 11.2l5.1 5.1-1.4 1.4-5.1-5.1A7 7 0 1 1 10 3zm0 2a5 5 0 1 0 0 10 5 5 0 0 0 0-10z",
  "M12 2a10 10 0 1 1 0 20 10 10 0 0 1 0-20zm0 2a8 8 0 1 0 0 16 8 8 0 0 0 0-16zm4.5 3.5-2.8 6.2-6.2 2.8 2.8-6.2z",
  "M12 21 3.5 12.6A5.2 5.2 0 0 1 12 6a5.2 5.2 0 0 1 8.5 6.6z",
  "M12 21 3.5 12.6A5.2 5.2 0 0 1 12 6a5.2 5.2 0 0 1 8.5 6.6zm0-2.8 7-7a3.2 3.2 0 0 0-5.6-3.4L12 9.2l-1.4-1.4A3.2 3.2 0 0 0 5 11.2z",
  "m10 2h4l.6 2.8 1.9 1.1 2.7-.9 2 3.5-2.1 1.9v2.2l2.1 1.9-2 3.5-2.7-.9-1.9 1.1L14 22h-4l-.6-2.8-1.9-1.1-2.7.9-2-3.5 2.1-1.9v-2.2L2.8 9.5l2-3.5 2.7.9 1.9-1.1zm2 6.5a3.5 3.5 0 1 0 0 7 3.5 3.5 0 0 0 0-7z",
  "m12 2 10 5-10 5L2 7zm-7.6 8.8L12 14.6l7.6-3.8L22 12l-10 5-10-5zm0 5L12 19.6l7.6-3.8L22 17l-10 5-10-5z",
  "m9.5 16.2-4.2-4.2-1.4 1.4 5.6 5.6 11-11-1.4-1.4z", "M13 2 4 14h6l-1 8 9-12h-6z",
  "M7 19a5 5 0 0 1-.6-10A6 6 0 0 1 18 9.5a4.8 4.8 0 0 1-.5 9.5z", "M3 4h18v7H3zm0 9h18v7H3zm3-6.5v2h2v-2zm0 9v2h2v-2z",
  "M5 4v16l11-8zm12 0h3v16h-3z", "M12 4V1L7 5l5 4V6a6 6 0 1 1-6 6H4a8 8 0 1 0 8-8z", "M12 4V1l5 4-5 4V6a6 6 0 1 0 6 6h2a8 8 0 1 1-8-8z",
  "m9 5 7 7-7 7-1.4-1.4 5.6-5.6-5.6-5.6z", "M12 2a10 10 0 1 1 0 20 10 10 0 0 1 0-20zm-1 8v7h2v-7zm0-4v2h2V6z",
  "M12 4V1L7 5l5 4V6a6 6 0 1 1-6 6H4a8 8 0 1 0 8-8z",
  "M3 5h18v14H3zm2 2v10h14V7zm2 3h4v1.5H8.5v1h2.5V14H7zm6 0h4v1.5h-2.5v1h2.5V14h-4z",
  "M3 9h4l5-4v14l-5-4H3zm13-1a5 5 0 0 1 0 8l-1.4-1.4a3 3 0 0 0 0-5.2zm2.8-2.8a9 9 0 0 1 0 13.6l-1.4-1.4a7 7 0 0 0 0-10.8z",
  "M4 5v14l8-7zm8 0v14l8-7z",
  "M12 2a10 10 0 1 1 0 20 10 10 0 0 1 0-20zm0 2a8 8 0 1 0 0 16 8 8 0 0 0 0-16zm-1 3h2v5.4l3.8 2.2-1 1.7-4.8-2.8z",
  "M12 4a9 9 0 0 1 8.5 12l-1.9-.7A7 7 0 1 0 5.4 15.3l-1.9.7A9 9 0 0 1 12 4zm4.2 3.4 1.4 1.4-4.2 4.2a1.6 1.6 0 1 1-1.4-1.4z" };
void icon(int id, float x, float y, float size, uint32_t c) {
  static GLuint tex[IC_N]; if (id < 0 || id >= IC_N) return;
  if (!tex[id]) { Poly p = { .k = 64 / 24.0f }; path(&p, ICONS[id]); tex[id] = fill(&p, 64); }
  gfx_alpha_tex(tex[id], x, y, size, size, c, 0, 0, 1, 1);
}
/* The AIOStreams logo ("Logo White (No BG).svg", Viren070/AIOStreams branding/, AGPL-3.0), as in the mockup */
void logo(float x, float y, float size, uint32_t c) {
  static GLuint tex; if (!tex) { Poly p = { .k = 256 / 420.0f, .ox = 330, .oy = 330 };
    path(&p, "M508.34,338.5h3.14c65.24,0,106.01,70.62,73.39,127.12l-160.44,277.88h0c-66.63,0-108.27-72.13-74.96-129.83l158.87-275.17Z");
    p.cx = 644.89f + 97.36f; p.cy = 644.5f; for (int i = 1; i <= 96; i++) { float a = i * 2 * (float)M_PI / 96; line_to(&p, 644.89f + 97.36f * cosf(a), 644.5f + 99 * sinf(a)); }
    tex = fill(&p, 256); }
  gfx_alpha_tex(tex, x, y, size, size, c, 0, 0, 1, 1);
}

/* ---------- widgets ---------- */
void ring(float x, float y, float w, float h, float r, float a) {
  if (a <= 0.01f) return;
  gfx_shadow(x, y + 16, w, h, r, 40, col_alpha(RGBA(0, 0, 0, 153), a));
  gfx_rrect_outline(x - 4, y - 4, w + 8, h + 8, r + 4, 4, col_alpha(C_BG, a));
  gfx_rrect_outline(x - 9, y - 9, w + 18, h + 18, r + 9, 5, col_alpha(C_WHITE, a));
}
static float btn_font(float h) { return h >= 88 ? 28 : h >= 72 ? 24 : 22; }
float button_w(float h, int ic, const char *label) {
  float pad = h >= 88 ? 44 : h >= 72 ? 36 : 28, isz = h >= 88 ? 36 : 32;
  if (!label || !*label) return h;
  return pad * 2 + (ic >= 0 ? isz + 14 : 0) + text_width(label, btn_font(h), 1);
}
float button(float x, float y, float h, int ic, const char *label, int style, float f) {
  float w = button_w(h, ic, label), isz = h >= 88 ? 36 : 32, pad = h >= 88 ? 44 : h >= 72 ? 36 : 28;
  gfx_push_xform(x + w / 2, y + h / 2, 1 + 0.06f * f, 0, 0);
  ring(x, y, w, h, h / 2, f);
  uint32_t fg = style == BTN_WHITE ? C_BLACK : C_WHITE;
  if (style == BTN_WHITE) gfx_rrect(x, y, w, h, h / 2, C_WHITE);
  else if (style == BTN_SUBTLE) gfx_rrect(x, y, w, h, h / 2, RGBA(255, 255, 255, (int)(38 + 20 * f)));
  else { gfx_rrect(x, y, w, h, h / 2, RGBA(255, 255, 255, (int)(20 * f))); gfx_rrect_outline(x, y, w, h, h / 2, 2, RGBA(255, 255, 255, 77)); }
  if (!label || !*label) icon(ic, x + (w - isz) / 2, y + (h - isz) / 2, isz, fg);
  else { float tx = x + pad; if (ic >= 0) { icon(ic, tx, y + (h - isz) / 2, isz, fg); tx += isz + 14; }
    float fs = btn_font(h); text_draw(label, tx, y + (h - text_line_h(fs)) / 2, fs, 1, fg); }
  gfx_pop_xform(); return w;
}
void spinner(float cx, float cy, float r, uint32_t c) {
  float t = (float)ui_time() * 1.2f;
  for (int i = 0; i < 10; i++) { float a = i * 0.628f, k = fmodf(t - i / 10.0f + 10, 1.0f);
    gfx_rrect(cx + r * cosf(a) - 4, cy + r * sinf(a) - 4, 8, 8, 4, col_alpha(c, 0.15f + 0.85f * (1 - k))); }
  screen_redraw_after(40);
}
void bar(float x, float y, float w, float h, float frac, uint32_t track, uint32_t fill_) {
  if (frac < 0) frac = 0; if (frac > 1) frac = 1;
  gfx_rrect(x, y, w, h, h / 2, track); if (frac > 0) gfx_rrect(x, y, w * frac < h ? h : w * frac, h, h / 2, fill_);
}
float chip(float x, float y, const char *s, int strong) {
  float w = text_width(s, 20, 1) + 24;
  gfx_rrect_outline(x, y, w, 36, 8, 2, strong ? C_WHITE : RGBA(255, 255, 255, 153));
  text_draw(s, x + 12, y + (36 - text_line_h(20)) / 2, 20, 1, C_WHITE); return w;
}
int px_of(float u) { float k = gfx_scale(); return (int)(u * (k < 1 ? k : 1) + 0.5f); }
int picture(const char *url, float x, float y, float w, float h, float r, float alpha) {
  ImgTex t; int st = url && *url ? img_get(url, px_of(w), px_of(h), &t) : -1;
  if (st <= 0) return 0;
  float a = t.age / 0.25f; if (a < 1) screen_redraw(); else a = 1;
  /* cover: crop the picture to the box's shape */
  float ia = (float)t.w / t.h, ba = w / h, u0 = 0, v0 = 0, u1 = 1, v1 = 1;
  if (ia > ba) { float k = ba / ia; u0 = (1 - k) / 2; u1 = 1 - u0; } else if (ia < ba) { float k = ia / ba; v0 = (1 - k) / 2; v1 = 1 - v0; }
  gfx_image_uv(t.tex, x, y, w, h, r, col_alpha(C_WHITE, a * alpha), u0, v0, u1, v1); return 1;
}

float pill_w(const char *label) { return text_width(label, 24, 1) + 56; }
float pill(float x, float y, const char *label, int sel, float f) {
  float w = pill_w(label);
  gfx_push_xform(x + w / 2, y + 28, 1 + 0.06f * f, 0, 0); ring(x, y, w, 56, 28, f);
  if (sel) gfx_rrect(x, y, w, 56, 28, RGBA(255, 255, 255, 38));
  tdraw(label, x + 28, y + 12, 24, 32, 1, sel || f > 0.5f ? C_WHITE : C_MUTED_HI); gfx_pop_xform(); return w;
}
void page_head(const char *title) {
  logo(SAFE_X, SAFE_Y + 10, 52, C_WHITE); tdraw("AIOStreams", SAFE_X + 68, SAFE_Y + 17, 30, 38, 1, C_WHITE);
  if (title) tdraw(title, SAFE_X, SAFE_Y + 100, 48, 56, 1, C_WHITE);
}

/* ---------- the poster grid ---------- */
int grid_cols(float w) { int c = (int)((w + 32) / (GRID_CW + 32)); return c < 1 ? 1 : c; }
void grid_clear(Grid *g) { aio_items_free(&g->l); free(g->zf); memset(g, 0, sizeof *g); }
void grid_take(Grid *g, AioItemList *l, int append) {
  if (!append) { aio_items_free(&g->l); g->l = *l; g->focus = 0; g->sy = 0; }
  else { AioItem *n = realloc(g->l.items, (size_t)(g->l.count + l->count + 1) * sizeof *n);
    if (!n) { aio_items_free(l); return; }
    g->l.items = n; memcpy(n + g->l.count, l->items, (size_t)l->count * sizeof *n); g->l.count += l->count; g->l.total = l->total; free(l->items); }
  memset(l, 0, sizeof *l); g->state = 2; g->paging = 0;
  if (g->zcap < g->l.count + 1) { g->zf = realloc(g->zf, (size_t)(g->l.count + 1) * sizeof *g->zf); for (int i = g->zcap; i <= g->l.count; i++) g->zf[i] = 0; g->zcap = g->l.count + 1; }
  if (g->focus >= g->l.count) g->focus = g->l.count ? g->l.count - 1 : 0;
}
AioItem *grid_item(Grid *g) { return g->state == 2 && g->focus < g->l.count ? &g->l.items[g->focus] : NULL; }
int grid_key(Grid *g, int cols, int k) {
  int n = g->l.count, f = g->focus;
  if (k == K_LEFT && f % cols > 0) f--; else if (k == K_RIGHT && f % cols < cols - 1 && f + 1 < n) f++;
  else if (k == K_UP && f >= cols) f -= cols; else if (k == K_DOWN && f + cols < n) f += cols;
  else if (k == K_DOWN && f / cols < (n - 1) / cols) f = n - 1; /* (the last row is short) */
  else return 0;
  g->focus = f; return 1;
}
int grid_wants_more(const Grid *g, int cols) { return g->state == 2 && !g->paging && g->l.count < g->l.total && g->focus / cols >= (g->l.count - 1) / cols - 1; }
static void grid_card(const AioItem *it, float x, float y, float z) {
  float w = GRID_CW, h = 348; char u[1200], b[64]; int person = it->type && !strcmp(it->type, "Person");
  gfx_push_opacity(0.85f + 0.15f * z);
  gfx_push_xform(x + w / 2, y + h / 2, 1 + 0.08f * z, 0, 0);
  if (person) { float d = w - 16, px = x + 8, py = y + (h - d) / 2; ring(px, py, d, d, d / 2, z); gfx_rrect(px, py, d, d, d / 2, RGB(54, 54, 54));
    if (!aio_image_url(&S, it->id, "Primary", it->tag_primary, 240, u, sizeof u) || !picture(u, px, py, d, d, d / 2, 1)) {
      char in[8] = { 0 }; size_t l = 1; const char *nm = it->name ? it->name : "?"; while (nm[l] && (nm[l] & 0xc0) == 0x80) l++; memcpy(in, nm, l < 7 ? l : 7); tdraw_c(in, px + d / 2, py + (d - 56) / 2, 48, 56, 1, C_WHITE); } }
  else { ring(x, y, w, h, 12, z); gfx_rrect(x, y, w, h, 12, C_SURFACE);
    int has = aio_poster_url(&S, it, 240, u, sizeof u);
    if (!has || !picture(u, x, y, w, h, 12, 1)) { if (!has) { gfx_rrect_grad(x, y, w, h, 12, RGB(54, 54, 54), C_PAPER, 1); text_draw_wrap(it->name ? it->name : "", x + 20, y + h - 94, 26, 1, C_WHITE, w - 40, 2, 32); } }
    gfx_rrect_outline(x, y, w, h, 12, 1, RGBA(255, 255, 255, 13));
    if (it->position_ticks > 0 && it->runtime_ticks > 0 && !it->played) { gfx_push_clip(x, y, w, h); gfx_rect(x, y + h - 8, w, 8, RGBA(0, 0, 0, 153)); gfx_rect(x, y + h - 8, w * (float)it->position_ticks / it->runtime_ticks, 8, C_WHITE); gfx_pop_clip(); }
    if (it->played) { gfx_rrect(x + w - 52, y + 12, 40, 40, 20, C_WHITE); icon(IC_CHECK, x + w - 46, y + 18, 28, C_BLACK); } }
  gfx_pop_xform();
  float ty = y + h + 12 + 14 * z;
  tdraw_fit(it->name ? it->name : "", x, ty, 22, 30, 1, z > 0.5f ? C_WHITE : C_FG, w);
  if (person && it->role) tdraw_fit(it->role, x, ty + 30, 20, 28, 0, C_MUTED, w);
  else if (it->year > 0) { snprintf(b, sizeof b, "%d", it->year); tdraw(b, x, ty + 30, 20, 28, 0, C_MUTED); }
  gfx_pop_opacity();
}
void grid_draw(Grid *g, float x, float y, float w, float h, int focused, HitFn pt) {
  int cols = grid_cols(w); float step = (w - GRID_CW) / (cols > 1 ? cols - 1 : 1); if (step > GRID_CW + 48) step = GRID_CW + 48;
  if (g->state == 1) { spinner(x + 40, y + 120, 22, C_WHITE); return; }
  if (g->state == 3) { tdraw("This could not be loaded. Press OK to try again.", x, y + 40, 26, 38, 0, C_MUTED); return; }
  if (g->state != 2) return;
  int fr = g->focus / cols; float want = fr > 0 ? (fr - 0.35f) * GRID_ROW : 0; if (want < 0) want = 0;
  anim_to(&g->sy, want, 14);
  gfx_push_clip(x - 40, y - 30, w + 80, h + 30);
  int r0 = (int)(g->sy / GRID_ROW) - 1; if (r0 < 0) r0 = 0;
  for (int i = r0 * cols; i < g->l.count; i++) { int r = i / cols, c = i % cols; float cy = y + r * GRID_ROW - g->sy; if (cy > y + h) break;
    int f = focused && i == g->focus; if (i < g->zcap) anim_fade(&g->zf[i], f, 14);
    grid_card(&g->l.items[i], x + c * step, cy, i < g->zcap ? g->zf[i] : f);
    if (pt) hit_add(x + c * step, cy, GRID_CW, 348 + 70, pt, i, 0); }
  if (g->paging) spinner(x + w / 2, y + h - 40, 18, C_WHITE);
  gfx_pop_clip();
}
void open_any(const AioItem *it) { if (it->type && !strcmp(it->type, "Person")) person_open(it); else item_open(it); }

static char toastMsg[200]; static double toastAt;
void toast(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vsnprintf(toastMsg, sizeof toastMsg, fmt, ap); va_end(ap);
  toastAt = ui_time(); fprintf(stderr, "[toast] %s\n", toastMsg); screen_redraw(); }
void overlays_draw(void) {
  double age = ui_time() - toastAt; if (!toastMsg[0] || age > 3.4) return;
  float a = age < 0.2 ? (float)age / 0.2f : age > 3.0 ? (float)(3.4 - age) / 0.4f : 1;
  float w = text_width(toastMsg, 24, 0) + 72, x = (UI_W - w) / 2, y = UI_H - SAFE_Y - 72 - 24 * a;
  gfx_push_opacity(a);
  gfx_shadow(x, y + 12, w, 72, 36, 36, RGBA(0, 0, 0, 160)); gfx_rrect(x, y, w, 72, 36, C_RAISED); gfx_rrect_outline(x, y, w, 72, 36, 2, C_LINE);
  tdraw(toastMsg, x + 36, y + 20, 24, 32, 0, C_WHITE);
  gfx_pop_opacity(); screen_redraw_after(30);
}

void hold_down(Hold *h) { if (h->down) return; h->down = 1; h->fired = 0; h->at = ui_time(); screen_redraw_after(30); }
int hold_up(Hold *h) { if (!h->down) return 0; h->down = 0; return !h->fired; }
int hold_fired(Hold *h) {
  if (!h->down || h->fired) return 0;
  if (ui_time() - h->at >= 0.5) { h->fired = 1; return 1; }
  screen_redraw_after(30); return 0;
}
float hold_progress(const Hold *h) { if (!h->down || h->fired) return 0; float p = (float)(ui_time() - h->at) / 0.5f; return p > 1 ? 1 : p; }

/* ---------- on-screen keyboard ---------- */
/* Ported from stremio-origin_webos/src/ui/osk.c (GPL-3.0): ten keys a row, the address symbols, a last row of
   Shift, Space, Delete, Done; the remote's arrows move a highlight that glides. */
static const char *ROWS[5] = { "abcdefghij", "klmnopqrst", "uvwxyz-_.@", "1234567890", ":/?=&%#+!~" };
#define KW 72.0f
#define KH 56.0f
#define KG 8.0f
static float key_w(int r, int c) { if (r < 5) return KW; return c == 1 ? 3 * KW + 2 * KG : c == 3 ? 4 * KW + 3 * KG : KW * 1.5f + KG / 2; }
static float key_x(int r, int c) { if (r < 5) return c * (KW + KG); float x = 0; for (int i = 0; i < c; i++) x += key_w(r, i) + KG; return x; }
static int ncols(int r) { return r < 5 ? 10 : 4; }
static void backspace(char *buf) { size_t n = strlen(buf); if (!n) return; n--; while (n && (buf[n] & 0xc0) == 0x80) n--; buf[n] = 0; }
int osk_key(Osk *k, int key, char *buf, size_t cap) {
  if (key == K_LEFT) { if (k->c > 0) k->c--; }
  else if (key == K_RIGHT) { if (k->c < ncols(k->r) - 1) k->c++; }
  else if (key == K_UP || key == K_DOWN) {
    if (key == K_UP && k->r == 0) return 0;
    if (key == K_DOWN && k->r == 5) return 1;
    float fx = key_x(k->r, k->c) + key_w(k->r, k->c) / 2; k->r += key == K_UP ? -1 : 1;
    k->c = 0; for (int i = 0; i < ncols(k->r); i++) if (fx >= key_x(k->r, i)) k->c = i; }
  else if (key == K_OK) { size_t n = strlen(buf);
    if (k->r < 5) { char ch = ROWS[k->r][k->c]; if (k->shift && ch >= 'a' && ch <= 'z') ch -= 32; if (n + 1 < cap) { buf[n] = ch; buf[n + 1] = 0; } k->shift = 0; }
    else if (k->c == 0) k->shift = !k->shift;
    else if (k->c == 1) { if (n + 1 < cap) { buf[n] = ' '; buf[n + 1] = 0; } }
    else if (k->c == 2) backspace(buf);
    else return 2; }
  else if (key == K_BACK) { if (!buf[0]) return 2; backspace(buf); }
  else if (key >= K_0 && key <= K_9) { size_t n = strlen(buf); if (n + 1 < cap) { buf[n] = (char)('0' + key - K_0); buf[n + 1] = 0; } }
  else return 0;
  return 1;
}
static Osk *pointedOsk;
static void osk_point(int r, int c) { if (pointedOsk) { pointedOsk->r = r; pointedOsk->c = c; pointedOsk->pointed = 1; } }
void osk_draw(Osk *k, float x, float y, int focused, const char *done) {
  float tx = x + key_x(k->r, k->c), ty = y + k->r * (KH + KG), tw = key_w(k->r, k->c);
  if (!k->shown) { k->fx = tx; k->fy = ty; k->fw = tw; k->shown = 1; }
  anim_to(&k->fx, tx, 60); anim_to(&k->fy, ty, 60); anim_to(&k->fw, tw, 60); /* (~100 ms: a press answers at once) */
  pointedOsk = k;
  for (int r = 0; r < 6; r++) for (int c = 0; c < ncols(r); c++) hit_add(x + key_x(r, c) - KG / 2, y + r * (KH + KG) - KG / 2, key_w(r, c) + KG, KH + KG, osk_point, r, c);
  if (focused) gfx_rrect(k->fx, k->fy, k->fw, KH, 12, C_WHITE);
  for (int r = 0; r < 6; r++) for (int c = 0; c < ncols(r); c++) {
    float kx = x + key_x(r, c), ky = y + r * (KH + KG), kw = key_w(r, c); int f = focused && r == k->r && c == k->c;
    if (!f) gfx_rrect(kx, ky, kw, KH, 12, RGBA(255, 255, 255, r == 5 && c == 0 && k->shift ? 46 : 15));
    uint32_t fg = f ? C_BLACK : RGBA(255, 255, 255, 219); char s[2] = { 0, 0 }; const char *lab = s; float sz = 26;
    if (r < 5) { s[0] = ROWS[r][c]; if (k->shift && s[0] >= 'a' && s[0] <= 'z') s[0] -= 32; }
    else { sz = 22; lab = c == 0 ? (k->shift ? "ABC" : "abc") : c == 1 ? "Space" : c == 2 ? "Delete" : done; }
    tdraw_c(lab, kx + kw / 2, ky, sz, KH, 1, fg);
  }
}
void text_append(char *buf, size_t cap, const char *t) { size_t n = strlen(buf), m = strlen(t); if (n + m < cap) memcpy(buf + n, t, m + 1); }

/* ---------- items ---------- */
static char *dup(const char *s) { return s ? strdup(s) : NULL; }
void item_copy(AioItem *d, const AioItem *s) {
  *d = *s;
  char **f[] = { &d->id, &d->name, &d->type, &d->collection_type, &d->series_id, &d->series_name, &d->season_id, &d->overview,
                 &d->official_rating, &d->premiere_date, &d->genres, &d->tag_primary, &d->tag_thumb, &d->tag_logo, &d->tag_backdrop,
                 &d->series_primary_tag, &d->parent_backdrop_id, &d->parent_backdrop_tag, &d->parent_thumb_id, &d->parent_thumb_tag, &d->last_played, &d->role, &d->end_date };
  for (size_t i = 0; i < sizeof f / sizeof *f; i++) *f[i] = dup(*f[i]);
}
void fmt_time(char *o, size_t n, double sec) {
  long s = sec > 0 ? (long)sec : 0;
  if (s >= 3600) snprintf(o, n, "%ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60); else snprintf(o, n, "%ld:%02ld", s / 60, s % 60);
}
void fmt_runtime(char *o, size_t n, long long ticks) {
  long m = (long)(ticks / AIO_TICKS_PER_MS / 60000); if (m < 1) m = 1;
  if (m >= 60) snprintf(o, n, "%ld h %ld min", m / 60, m % 60); else snprintf(o, n, "%ld min", m);
}
void fmt_left(char *o, size_t n, long long ticks) { char r[40]; fmt_runtime(r, sizeof r, ticks); snprintf(o, n, "%s left", r); }
void fmt_size(char *o, size_t n, long long b) {
  if (b <= 0) o[0] = 0; else if (b >= 1LL << 30) snprintf(o, n, "%.1f GB", b / 1073741824.0); else snprintf(o, n, "%.0f MB", b / 1048576.0);
}
const char *ep_code(const AioItem *it, char *o, size_t n) {
  o[0] = 0;
  if (it->type && !strcmp(it->type, "Episode") && it->index_number >= 0) {
    if (it->parent_index_number >= 0) snprintf(o, n, "S%d E%d", it->parent_index_number, it->index_number); else snprintf(o, n, "E%d", it->index_number); }
  return o;
}
long long resume_ms(const AioItem *it) { return it->played ? 0 : it->position_ticks / AIO_TICKS_PER_MS; }
