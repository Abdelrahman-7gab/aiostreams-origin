#include "ui/img.h"
#include "ui/screen.h"
#include "core/net.h"
#include "platform/plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#include "stb_image.h"
#pragma GCC diagnostic pop
#include "src/webp/decode.h"

enum { E_IDLE, E_LOADING, E_DECODED, E_READY, E_FAILED };
typedef struct Ent {
  char *url; unsigned hash; int mw, mh; volatile int state; volatile int lastFrame;
  unsigned char *px; int w, h, ch; GLuint tex; size_t bytes; Uint32 readyAt; struct Ent *next;
} Ent;
static Ent *ents; static int nents, frame; static size_t used, budget = 64u << 20;

void img_init(int budgetMB) {
  if (budgetMB <= 0) { int ram = plat_mem_total_mb(); budgetMB = ram <= 0 ? 96 : ram < 1200 ? 48 : ram < 3000 ? 96 : 160; }
  budget = (size_t)budgetMB << 20; fprintf(stderr, "[img] picture budget %d MB\n", budgetMB);
}
static unsigned hash_of(const char *s, int mw, int mh) { unsigned h = 2166136261u ^ (unsigned)(mw * 31 + mh); while (*s) h = (h ^ (unsigned char)*s++) * 16777619u; return h; }

/* area-average shrink to fit mw x mh (never enlarged) */
static unsigned char *shrink(unsigned char *src, int w, int h, int ch, int mw, int mh, int *ow, int *oh) {
  float k = 1; if (mw > 0 && w > mw) k = (float)mw / w; if (mh > 0 && h * k > mh) k = (float)mh / h;
  int dw = (int)(w * k + 0.5f), dh = (int)(h * k + 0.5f); if (dw < 1) dw = 1; if (dh < 1) dh = 1;
  *ow = dw; *oh = dh; if (dw == w && dh == h) return src;
  unsigned char *dst = malloc((size_t)dw * dh * ch); if (!dst) { *ow = w; *oh = h; return src; }
  for (int y = 0; y < dh; y++) { int y0 = y * h / dh, y1 = (y + 1) * h / dh; if (y1 <= y0) y1 = y0 + 1;
    for (int x = 0; x < dw; x++) { int x0 = x * w / dw, x1 = (x + 1) * w / dw; if (x1 <= x0) x1 = x0 + 1;
      unsigned sum[4] = { 0, 0, 0, 0 }; int n = (x1 - x0) * (y1 - y0);
      for (int yy = y0; yy < y1; yy++) { const unsigned char *p = src + ((size_t)yy * w + x0) * ch; for (int xx = x0; xx < x1; xx++) for (int c = 0; c < ch; c++) sum[c] += *p++; }
      unsigned char *o = dst + ((size_t)y * dw + x) * ch; for (int c = 0; c < ch; c++) o[c] = (unsigned char)(sum[c] / n); } }
  free(src); return dst;
}
static void work(void *ud) {
  Ent *e = ud;
  if (frame - e->lastFrame > 30) { e->state = E_IDLE; return; } /* scrolled away while it waited: asked again when it is drawn */
  unsigned char *data = NULL; size_t len = 0; NetResp r = { 0, NULL, 0, NULL };
  if (strncmp(e->url, "http", 4)) { FILE *f = fopen(e->url, "rb"); if (f) { fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); data = n > 0 ? malloc((size_t)n) : NULL; if (data && fread(data, 1, (size_t)n, f) == (size_t)n) len = (size_t)n; fclose(f); } }
  else { r = net_request("GET", e->url, NULL, NULL, 0); if (r.status == 200) { data = (unsigned char *)r.body; len = r.len; r.body = NULL; } }
  net_free(&r);
  int w, h, comp; unsigned char *px = NULL;
  if (len > 12 && !memcmp(data, "RIFF", 4) && !memcmp(data + 8, "WEBP", 4)) { e->ch = 4; px = WebPDecodeRGBA(data, len, &w, &h); } /* (posters from addon hosts arrive as WebP; RGBA only: built with WEBP_REDUCE_CSP) */
  else if (len && stbi_info_from_memory(data, (int)len, &w, &h, &comp)) { e->ch = comp == 2 || comp == 4 ? 4 : 3; px = stbi_load_from_memory(data, (int)len, &w, &h, &comp, e->ch); }
  free(data);
  if (!px) { e->state = E_FAILED; return; }
  e->px = shrink(px, w, h, e->ch, e->mw, e->mh, &e->w, &e->h);
  __sync_synchronize(); e->state = E_DECODED; /* (the pixels are seen before the state on the TV's ARM) */
}
static void done(void *ud) { (void)ud; screen_redraw(); }

int img_get(const char *url, int maxW, int maxH, ImgTex *out) {
  if (!url || !*url) return -1;
  unsigned h = hash_of(url, maxW, maxH); Ent *e = ents;
  while (e && !(e->hash == h && e->mw == maxW && e->mh == maxH && !strcmp(e->url, url))) e = e->next;
  if (!e) { e = calloc(1, sizeof *e); if (!e) return -1; e->url = strdup(url); e->hash = h; e->mw = maxW; e->mh = maxH; e->next = ents; ents = e; nents++; }
  e->lastFrame = frame;
  if (e->state == E_IDLE) { e->state = E_LOADING; net_job(work, done, e); }
  if (e->state == E_FAILED) return -1;
  if (e->state != E_READY) return 0;
  if (out) { out->tex = e->tex; out->w = e->w; out->h = e->h; out->age = (SDL_GetTicks() - e->readyAt) / 1000.0f; }
  return 1;
}
static int trim;
void img_trim(void) { trim = 1; }
void img_frame(void) {
  frame++;
  int uploads = 0, more = 0;
  for (Ent *e = ents; e; e = e->next) if (e->state == E_DECODED) {
    if (uploads == 3) { more = 1; break; } /* a few per frame: an upload is milliseconds on a TV */
    e->tex = gfx_tex_create(e->px, e->w, e->h, e->ch); free(e->px); e->px = NULL;
    e->bytes = (size_t)e->w * e->h * 4; used += e->bytes; e->readyAt = SDL_GetTicks(); e->state = E_READY; uploads++; }
  if (more) screen_redraw();
  /* over the budget, or too many entries: the least recently drawn go (never one drawn last frame, never one being loaded) */
  size_t cap = budget; if (trim) { budget = 0; trim = 0; }
  while (used > budget || nents > 600) {
    Ent **victim = NULL;
    for (Ent **pp = &ents; *pp; pp = &(*pp)->next) { Ent *e = *pp;
      if (e->state == E_LOADING || e->state == E_DECODED || frame - e->lastFrame < 2) continue;
      if (used <= budget && e->state == E_READY) continue; /* (only the count is over: drop failed / idle ones first) */
      if (!victim || e->lastFrame < (*victim)->lastFrame) victim = pp; }
    if (!victim) break;
    Ent *e = *victim; *victim = e->next; nents--;
    if (e->tex) { gfx_tex_free(e->tex); used -= e->bytes; }
    free(e->url); free(e);
  }
  budget = cap;
}
