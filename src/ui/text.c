#include "ui/text.h"
#include "ui/gfx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#include "stb_truetype.h"
#pragma GCC diagnostic pop

/* ponytail: no kerning (stb's GPOS lookup per glyph pair is slow on a TV CPU); add a per-atlas pair cache if it shows */
typedef struct { int cp; unsigned short x, y, w, h; short ox, oy; float adv; } Glyph; /* atlas pixels; adv in pixels */
#define GSLOTS 512
typedef struct { int bold, px, side; GLuint tex; int penX, penY, rowH; float scale, ascent; Glyph g[GSLOTS]; int used; } Atlas;
#define MAXATLAS 16
static Atlas atlas[MAXATLAS]; static int natlas;
static stbtt_fontinfo font[2]; static unsigned char *fontData[2];

static unsigned char *read_file(const char *p) {
  FILE *f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  unsigned char *b = n > 0 ? malloc((size_t)n) : NULL; if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
  fclose(f); return b;
}
int text_init(const char *assetDir) {
  static const char *names[2] = { "Inter-Regular.ttf", "Inter-SemiBold.ttf" };
  for (int i = 0; i < 2; i++) { char p[1200]; snprintf(p, sizeof p, "%s/fonts/%s", assetDir, names[i]);
    fontData[i] = read_file(p);
    if (!fontData[i] || !stbtt_InitFont(&font[i], fontData[i], stbtt_GetFontOffsetForIndex(fontData[i], 0))) { fprintf(stderr, "[text] cannot load %s\n", p); return 0; } }
  return 1;
}
static Atlas *atlas_for(float size, int bold) {
  bold = bold ? 1 : 0; int px = (int)lroundf(size * gfx_scale()); if (px < 6) px = 6;
  for (int i = 0; i < natlas; i++) if (atlas[i].px == px && atlas[i].bold == bold) return &atlas[i];
  Atlas *a = natlas < MAXATLAS ? &atlas[natlas++] : &atlas[MAXATLAS - 1]; /* (more sizes than that: the last one is reused) */
  if (a->tex) gfx_tex_free(a->tex);
  memset(a, 0, sizeof *a); a->bold = bold; a->px = px; a->side = px <= 20 ? 256 : px <= 40 ? 512 : 1024; /* (room for Latin with accents at that size) */
  a->scale = stbtt_ScaleForMappingEmToPixels(&font[bold], (float)px);
  int asc, desc, gap; stbtt_GetFontVMetrics(&font[bold], &asc, &desc, &gap); a->ascent = asc * a->scale;
  unsigned char *z = calloc((size_t)a->side * a->side, 1); a->tex = gfx_tex_create(z, a->side, a->side, 1); free(z);
  a->penX = a->penY = 1;
  return a;
}
static Glyph *glyph(Atlas *a, int cp) {
  unsigned h = (unsigned)cp * 2654435761u % GSLOTS;
  for (int i = 0; i < GSLOTS; i++) { Glyph *g = &a->g[(h + i) % GSLOTS]; if (g->cp == cp) return g; if (!g->cp) break; }
  if (a->used > GSLOTS * 3 / 4) goto full;
  stbtt_fontinfo *f = &font[a->bold]; int gi = stbtt_FindGlyphIndex(f, cp); if (!gi && cp != '?') return glyph(a, '?');
  int adv, lsb, x0, y0, x1, y1; stbtt_GetGlyphHMetrics(f, gi, &adv, &lsb); stbtt_GetGlyphBitmapBox(f, gi, a->scale, a->scale, &x0, &y0, &x1, &y1);
  int w = x1 - x0, hh = y1 - y0;
  if (a->penX + w + 1 > a->side) { a->penX = 1; a->penY += a->rowH + 1; a->rowH = 0; }
  if (a->penY + hh + 1 > a->side) goto full;
  if (w > 0 && hh > 0) {
    unsigned char *buf = malloc((size_t)w * hh); if (!buf) return NULL;
    stbtt_MakeGlyphBitmap(f, buf, w, hh, w, a->scale, a->scale, gi);
    glBindTexture(GL_TEXTURE_2D, a->tex); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, a->penX, a->penY, w, hh, GL_ALPHA, GL_UNSIGNED_BYTE, buf); free(buf);
  }
  for (int i = 0; i < GSLOTS; i++) { Glyph *g = &a->g[(h + i) % GSLOTS]; if (g->cp) continue;
    g->cp = cp; g->x = (unsigned short)a->penX; g->y = (unsigned short)a->penY; g->w = (unsigned short)w; g->h = (unsigned short)hh;
    g->ox = (short)x0; g->oy = (short)y0; g->adv = adv * a->scale; a->used++;
    a->penX += w + 1; if (hh > a->rowH) a->rowH = hh; return g; }
full: /* the atlas is full: start it again (what this frame already drew from it is flushed first) */
  fprintf(stderr, "[text] atlas %dpx full: cleared\n", a->px);
  gfx_flush(); { unsigned char *z = calloc((size_t)a->side * a->side, 1); glBindTexture(GL_TEXTURE_2D, a->tex); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, a->side, a->side, GL_ALPHA, GL_UNSIGNED_BYTE, z); free(z); }
  memset(a->g, 0, sizeof a->g); a->used = 0; a->penX = a->penY = 1; a->rowH = 0;
  return cp == '?' ? NULL : glyph(a, cp);
}
static int utf8(const char **s) {
  const unsigned char *p = (const unsigned char *)*s; int c = *p++;
  if (c >= 0xf0 && (p[0] & 0xc0) == 0x80 && (p[1] & 0xc0) == 0x80 && (p[2] & 0xc0) == 0x80) { c = (c & 7) << 18 | (p[0] & 63) << 12 | (p[1] & 63) << 6 | (p[2] & 63); p += 3; }
  else if (c >= 0xe0 && (p[0] & 0xc0) == 0x80 && (p[1] & 0xc0) == 0x80) { c = (c & 15) << 12 | (p[0] & 63) << 6 | (p[1] & 63); p += 2; }
  else if (c >= 0xc0 && (p[0] & 0xc0) == 0x80) { c = (c & 31) << 6 | (p[0] & 63); p += 1; }
  else if (c >= 0x80) c = 0xfffd;
  *s = (const char *)p; return c;
}
/* draws (c != 0) or measures [s, end) */
static float run(Atlas *a, const char *s, const char *end, float x, float y, uint32_t c) {
  float k = gfx_scale(), pen = 0, base = y * k + a->ascent;
  while (*s && (!end || s < end)) { int cp = utf8(&s); if (cp == '\n' || cp == '\r') continue; if (cp == '\t') cp = ' ';
    Glyph *g = glyph(a, cp); if (!g) continue;
    if (c && g->w) { float gx = x * k + pen + g->ox, gy = floorf(base + 0.5f) + g->oy; float sd = (float)a->side;
      gfx_alpha_tex(a->tex, gx / k, gy / k, g->w / k, g->h / k, c, g->x / sd, g->y / sd, (g->x + g->w) / sd, (g->y + g->h) / sd); }
    pen += g->adv; }
  return pen / k;
}
float text_width(const char *s, float size, int bold) { return s ? run(atlas_for(size, bold), s, NULL, 0, 0, 0) : 0; }
float text_line_h(float size) { int asc, desc, gap; stbtt_GetFontVMetrics(&font[0], &asc, &desc, &gap); return (asc - desc + gap) * stbtt_ScaleForMappingEmToPixels(&font[0], size); }
float text_draw(const char *s, float x, float y, float size, int bold, uint32_t c) { return s ? run(atlas_for(size, bold), s, NULL, x, y, c) : 0; }
/* how much of [s, end) fits in maxW with an ellipsis after it: the end of the part kept */
static const char *fit_end(Atlas *a, const char *s, const char *end, float maxW) {
  float ell = run(a, "\xe2\x80\xa6", NULL, 0, 0, 0), k = gfx_scale(), pen = 0; const char *p = s, *keep = s;
  while (*p && p < end) { const char *q = p; Glyph *g = glyph(a, utf8(&q)); pen += g ? g->adv / k : 0; if (pen + ell > maxW) break; p = q; keep = p; }
  return keep;
}
float text_draw_fit(const char *s, float x, float y, float size, int bold, uint32_t c, float maxW) {
  if (!s) return 0; Atlas *a = atlas_for(size, bold); float w = run(a, s, NULL, 0, 0, 0);
  if (w <= maxW) return c ? run(a, s, NULL, x, y, c) : w;
  const char *e = fit_end(a, s, s + strlen(s), maxW); while (e > s && e[-1] == ' ') e--;
  float w1 = c ? run(a, s, e, x, y, c) : run(a, s, e, 0, 0, 0);
  return w1 + (c ? run(a, "\xe2\x80\xa6", NULL, x + w1, y, c) : run(a, "\xe2\x80\xa6", NULL, 0, 0, 0));
}
int text_draw_wrap(const char *s, float x, float y, float size, int bold, uint32_t c, float maxW, int maxLines, float lineH) {
  if (!s || !*s) return 0; Atlas *a = atlas_for(size, bold); if (lineH <= 0) lineH = text_line_h(size);
  int lines = 0; const char *p = s;
  while (*p && lines < maxLines) {
    while (*p == ' ') p++;
    /* the longest run of words that fits (a word longer than the line is cut where it stops fitting) */
    const char *q = p, *brk = NULL;
    float pen = 0, k = gfx_scale();
    while (*q && *q != '\n') { const char *n = q; Glyph *g = glyph(a, utf8(&n)); pen += g ? g->adv / k : 0; if (pen > maxW) break; q = n; if (*q == ' ' || *q == '\n' || !*q) brk = q; }
    const char *e = (*q && *q != '\n' && brk) ? brk : q; if (e == p) { e = p; utf8(&e); }
    const char *next = e; while (*next == ' ') next++; if (*next == '\n') next++;
    lines++;
    if (lines == maxLines && *next) { /* text left over: the last line ends in an ellipsis */
      const char *le = p; while (*le && *le != '\n') le++;
      const char *k2 = fit_end(a, p, le, maxW); while (k2 > p && k2[-1] == ' ') k2--;
      if (c) { float w1 = run(a, p, k2, x, y, c); run(a, "\xe2\x80\xa6", NULL, x + w1, y, c); }
      break; }
    if (c) run(a, p, e, x, y, c);
    y += lineH; p = next;
  }
  return lines;
}
