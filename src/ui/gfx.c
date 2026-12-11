/* One shader for everything: each quad carries its box (centre-relative position, half size), corner radius,
   edge softness, ring thickness and mode (texture x colour, alpha texture, plain colour); the fragment shader
   turns the rounded-box distance into coverage, which gives anti-aliased edges, outlines and soft shadows for
   the price of a quad. Plain colours need no texture, so they never break a batch. */
#include "ui/gfx.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct { float x, y, u, v, lx, ly, hw, hh, rad, soft, ring, mode; uint8_t c[4]; } Vtx;
#define MAXQ 2048
static Vtx vb[MAXQ * 4]; static GLushort ib[MAXQ * 6]; static int nq;
static GLuint prog, curTex, whiteTex; static GLint aPos, aUv, aLoc, aPar, aCol, uScreen;
static int sw = 1920, sh = 1080; static float kx = 1, ky = 1;
typedef struct { float s, ox, oy; } Xf;
static Xf xf[9]; static int nxf; static float op[9]; static int nop; static int clip[9][4]; static int nclip;

uint32_t col_alpha(uint32_t c, float k) { float a = ((c >> 24) & 255) * k; if (a < 0) a = 0; if (a > 255) a = 255; return (c & 0xffffffu) | ((uint32_t)(a + 0.5f) << 24); }
uint32_t col_mix(uint32_t a, uint32_t b, float t) {
  uint32_t o = 0; for (int s = 0; s < 32; s += 8) { float x = (float)((a >> s) & 255), y = (float)((b >> s) & 255); o |= (uint32_t)(x + (y - x) * t + 0.5f) << s; }
  return o; }

static const char *VS =
  "attribute vec4 aPos; attribute vec4 aLoc; attribute vec4 aPar; attribute vec4 aCol; attribute vec2 aUv;\n"
  "uniform vec2 uScreen; varying vec2 vUv; varying vec4 vLoc; varying vec4 vPar; varying vec4 vCol;\n"
  "void main() { vUv = aUv; vLoc = aLoc; vPar = aPar; vCol = aCol;\n"
  "  gl_Position = vec4(aPos.x / uScreen.x * 2.0 - 1.0, 1.0 - aPos.y / uScreen.y * 2.0, 0.0, 1.0); }\n";
static const char *FS =
  "uniform sampler2D uTex; varying vec2 vUv; varying vec4 vLoc; varying vec4 vPar; varying vec4 vCol;\n"
  "void main() {\n"
  "  vec2 q = abs(vLoc.xy) - vLoc.zw + vec2(vPar.x);\n"
  "  float d = min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - vPar.x;\n"
  "  if (vPar.z > 0.0) d = abs(d + vPar.z * 0.5) - vPar.z * 0.5;\n"
  "  float a = clamp(0.5 - d / vPar.y, 0.0, 1.0); a = a * a * (3.0 - 2.0 * a);\n"
  "  vec4 c = vCol;\n"
  "  if (vPar.w < 1.5) { vec4 t = texture2D(uTex, vUv); c = vPar.w < 0.5 ? c * t : vec4(c.rgb, c.a * t.a); }\n"
  "  gl_FragColor = vec4(c.rgb, c.a * a);\n"
  "}\n";
#ifdef AIO_MAC
#define FS_HEAD ""
#else
#define FS_HEAD "#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n"
#endif
static GLuint shader(GLenum type, const char *head, const char *src) {
  GLuint s = glCreateShader(type); const char *parts[2] = { head, src }; glShaderSource(s, 2, parts, NULL); glCompileShader(s);
  GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) { char log[1024]; glGetShaderInfoLog(s, sizeof log, NULL, log); fprintf(stderr, "[gfx] shader: %s\n", log); return 0; }
  return s;
}
int gfx_init(int w, int h) {
  GLuint v = shader(GL_VERTEX_SHADER, "", VS), f = shader(GL_FRAGMENT_SHADER, FS_HEAD, FS); if (!v || !f) return 0;
  prog = glCreateProgram(); glAttachShader(prog, v); glAttachShader(prog, f); glLinkProgram(prog);
  GLint ok = 0; glGetProgramiv(prog, GL_LINK_STATUS, &ok); if (!ok) { fprintf(stderr, "[gfx] link failed\n"); return 0; }
  aPos = glGetAttribLocation(prog, "aPos"); aUv = glGetAttribLocation(prog, "aUv"); aLoc = glGetAttribLocation(prog, "aLoc");
  aPar = glGetAttribLocation(prog, "aPar"); aCol = glGetAttribLocation(prog, "aCol"); uScreen = glGetUniformLocation(prog, "uScreen");
  for (int i = 0; i < MAXQ; i++) { GLushort b = (GLushort)(i * 4); GLushort *p = ib + i * 6; p[0] = b; p[1] = b + 1; p[2] = b + 2; p[3] = b; p[4] = b + 2; p[5] = b + 3; }
  uint32_t white = 0xffffffffu; whiteTex = gfx_tex_create(&white, 1, 1, 4);
  xf[0] = (Xf){ 1, 0, 0 }; op[0] = 1;
  gfx_resize(w, h);
  fprintf(stderr, "[gfx] %s, surface %dx%d\n", (const char *)glGetString(GL_RENDERER), w, h);
  return 1;
}
void gfx_resize(int w, int h) { if (w > 0 && h > 0) { sw = w; sh = h; kx = sw / (float)UI_W; ky = sh / (float)UI_H; } }
float gfx_scale(void) { return ky; }

void gfx_flush(void) {
  if (!nq) return;
  glBindTexture(GL_TEXTURE_2D, curTex ? curTex : whiteTex);
  const char *b = (const char *)vb;
  glVertexAttribPointer((GLuint)aPos, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), b + offsetof(Vtx, x));
  glVertexAttribPointer((GLuint)aUv, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), b + offsetof(Vtx, u));
  glVertexAttribPointer((GLuint)aLoc, 4, GL_FLOAT, GL_FALSE, sizeof(Vtx), b + offsetof(Vtx, lx));
  glVertexAttribPointer((GLuint)aPar, 4, GL_FLOAT, GL_FALSE, sizeof(Vtx), b + offsetof(Vtx, rad));
  glVertexAttribPointer((GLuint)aCol, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vtx), b + offsetof(Vtx, c));
  glDrawElements(GL_TRIANGLES, nq * 6, GL_UNSIGNED_SHORT, ib);
  nq = 0;
}
static void set_scissor(void) {
  if (!nclip) { glDisable(GL_SCISSOR_TEST); return; }
  int *c = clip[nclip]; glEnable(GL_SCISSOR_TEST); glScissor(c[0], sh - c[1] - c[3], c[2], c[3]);
}
void gfx_begin(uint32_t clear) {
  glViewport(0, 0, sw, sh); glUseProgram(prog); glUniform2f(uScreen, (float)sw, (float)sh);
  glEnableVertexAttribArray((GLuint)aPos); glEnableVertexAttribArray((GLuint)aUv); glEnableVertexAttribArray((GLuint)aLoc);
  glEnableVertexAttribArray((GLuint)aPar); glEnableVertexAttribArray((GLuint)aCol);
  glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); /* the window's alpha stays right over the video plane */
  glActiveTexture(GL_TEXTURE0); nxf = nop = nclip = 0; curTex = 0; nq = 0;
  glDisable(GL_SCISSOR_TEST);
  glClearColor(((clear >> 16) & 255) / 255.0f, ((clear >> 8) & 255) / 255.0f, (clear & 255) / 255.0f, ((clear >> 24) & 255) / 255.0f);
  glClear(GL_COLOR_BUFFER_BIT);
}
void gfx_end(void) { gfx_flush(); if (nxf || nop || nclip) fprintf(stderr, "[gfx] unbalanced push/pop (xform %d, opacity %d, clip %d)\n", nxf, nop, nclip); }

/* one quad: the box in layout units, through the transform; mode 0 texture x colour, 1 alpha texture, 2 plain.
   c0..c3: top-left, top-right, bottom-right, bottom-left colours. blur = 0: a 1-pixel anti-aliased edge */
static void quad(GLuint tex, int mode, float x, float y, float w, float h, float r, float ring, float blur,
                 uint32_t c0, uint32_t c1, uint32_t c2, uint32_t c3, float u0, float v0, float u1, float v1) {
  if (w <= 0 || h <= 0) return;
  Xf t = xf[nxf]; float a = op[nop];
  float bx = (x * t.s + t.ox) * kx, by = (y * t.s + t.oy) * ky, bw = w * t.s * kx, bh = h * t.s * ky;
  float soft = blur > 0 ? blur * t.s * ky : 1.0f, e = soft * 0.5f + 1.0f;
  if (nclip) { int *c = clip[nclip]; if (bx + bw + e < c[0] || by + bh + e < c[1] || bx - e > c[0] + c[2] || by - e > c[1] + c[3]) return; }
  if (bx + bw + e < 0 || by + bh + e < 0 || bx - e > sw || by - e > sh) return;
  if (mode != 2 && tex != curTex) { gfx_flush(); curTex = tex; }
  if (nq == MAXQ) gfx_flush();
  float hw = bw * 0.5f, hh = bh * 0.5f, rad = r * t.s * ky; if (rad > hw) rad = hw; if (rad > hh) rad = hh; if (rad < 0) rad = 0;
  float rg = ring * t.s * ky, cx = bx + hw, cy = by + hh;
  float du = (u1 - u0) / bw * e, dv = (v1 - v0) / bh * e;
  const float px[4] = { -hw - e, hw + e, hw + e, -hw - e }, py[4] = { -hh - e, -hh - e, hh + e, hh + e };
  const float pu[4] = { u0 - du, u1 + du, u1 + du, u0 - du }, pv[4] = { v0 - dv, v0 - dv, v1 + dv, v1 + dv };
  const uint32_t cs[4] = { c0, c1, c2, c3 };
  Vtx *o = vb + nq * 4;
  for (int i = 0; i < 4; i++) {
    Vtx *v = o + i; v->x = cx + px[i]; v->y = cy + py[i]; v->u = pu[i]; v->v = pv[i]; v->lx = px[i]; v->ly = py[i]; v->hw = hw; v->hh = hh;
    v->rad = rad; v->soft = soft; v->ring = rg; v->mode = (float)mode;
    uint32_t c = cs[i]; v->c[0] = (uint8_t)(c >> 16); v->c[1] = (uint8_t)(c >> 8); v->c[2] = (uint8_t)c; v->c[3] = (uint8_t)(((c >> 24) & 255) * a + 0.5f);
  }
  nq++;
}
void gfx_rect(float x, float y, float w, float h, uint32_t c) { quad(0, 2, x, y, w, h, 0, 0, 0, c, c, c, c, 0, 0, 1, 1); }
void gfx_rrect(float x, float y, float w, float h, float r, uint32_t c) { quad(0, 2, x, y, w, h, r, 0, 0, c, c, c, c, 0, 0, 1, 1); }
void gfx_rrect_grad(float x, float y, float w, float h, float r, uint32_t c0, uint32_t c1, int vertical) {
  if (vertical) quad(0, 2, x, y, w, h, r, 0, 0, c0, c0, c1, c1, 0, 0, 1, 1); else quad(0, 2, x, y, w, h, r, 0, 0, c0, c1, c1, c0, 0, 0, 1, 1); }
void gfx_rrect_outline(float x, float y, float w, float h, float r, float thick, uint32_t c) { quad(0, 2, x, y, w, h, r, thick, 0, c, c, c, c, 0, 0, 1, 1); }
void gfx_shadow(float x, float y, float w, float h, float r, float blur, uint32_t c) {
  /* the coverage ramp is centred on the edge: grown by half the blur, the shadow starts fading at the box's own edge */
  float g = blur * 0.5f; quad(0, 2, x - g, y - g, w + 2 * g, h + 2 * g, r + g, 0, blur, c, c, c, c, 0, 0, 1, 1); }
void gfx_image(GLuint tex, float x, float y, float w, float h, float r, uint32_t tint) { quad(tex, 0, x, y, w, h, r, 0, 0, tint, tint, tint, tint, 0, 0, 1, 1); }
void gfx_image_uv(GLuint tex, float x, float y, float w, float h, float r, uint32_t tint, float u0, float v0, float u1, float v1) { quad(tex, 0, x, y, w, h, r, 0, 0, tint, tint, tint, tint, u0, v0, u1, v1); }
void gfx_alpha_tex(GLuint tex, float x, float y, float w, float h, uint32_t c, float u0, float v0, float u1, float v1) { quad(tex, 1, x, y, w, h, 0, 0, 0, c, c, c, c, u0, v0, u1, v1); }

GLuint gfx_tex_create(const void *px, int w, int h, int channels) {
  GLuint t = 0; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  GLenum fmt = channels == 1 ? GL_ALPHA : channels == 3 ? GL_RGB : GL_RGBA;
  glTexImage2D(GL_TEXTURE_2D, 0, (GLint)fmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, px);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  /* (a batch in progress is unaffected: gfx_flush binds its own texture) */
  return t;
}
void gfx_tex_free(GLuint t) { if (!t) return; if (t == curTex) { gfx_flush(); curTex = 0; } glDeleteTextures(1, &t); }

void gfx_push_clip(float x, float y, float w, float h) {
  if (nclip == 8) { fprintf(stderr, "[gfx] clip stack full\n"); return; }
  gfx_flush(); Xf t = xf[nxf];
  int c[4] = { (int)floorf((x * t.s + t.ox) * kx), (int)floorf((y * t.s + t.oy) * ky), 0, 0 };
  c[2] = (int)ceilf(((x + w) * t.s + t.ox) * kx) - c[0]; c[3] = (int)ceilf(((y + h) * t.s + t.oy) * ky) - c[1];
  if (nclip) { int *p = clip[nclip]; int x0 = c[0] > p[0] ? c[0] : p[0], y0 = c[1] > p[1] ? c[1] : p[1];
    int x1 = c[0] + c[2] < p[0] + p[2] ? c[0] + c[2] : p[0] + p[2], y1 = c[1] + c[3] < p[1] + p[3] ? c[1] + c[3] : p[1] + p[3];
    c[0] = x0; c[1] = y0; c[2] = x1 > x0 ? x1 - x0 : 0; c[3] = y1 > y0 ? y1 - y0 : 0; }
  nclip++; memcpy(clip[nclip], c, sizeof c); set_scissor();
}
void gfx_pop_clip(void) { if (!nclip) return; gfx_flush(); nclip--; set_scissor(); }
void gfx_push_opacity(float a) { if (nop == 8) return; op[nop + 1] = op[nop] * (a < 0 ? 0 : a > 1 ? 1 : a); nop++; }
void gfx_pop_opacity(void) { if (nop) nop--; }
void gfx_push_xform(float cx, float cy, float s, float dx, float dy) {
  if (nxf == 8) return; Xf t = xf[nxf];
  xf[nxf + 1] = (Xf){ s * t.s, (cx - cx * s + dx) * t.s + t.ox, (cy - cy * s + dy) * t.s + t.oy }; nxf++;
}
void gfx_pop_xform(void) { if (nxf) nxf--; }
void gfx_xform_rect(float *x, float *y, float *w, float *h) {
  Xf t = xf[nxf]; *x = *x * t.s + t.ox; *y = *y * t.s + t.oy; *w *= t.s; *h *= t.s;
  if (!nclip) return; /* the clip, back in layout units */
  int *c = clip[nclip]; float cx0 = c[0] / kx, cy0 = c[1] / ky, cx1 = (c[0] + c[2]) / kx, cy1 = (c[1] + c[3]) / ky;
  float x1 = *x + *w, y1 = *y + *h; if (*x < cx0) *x = cx0; if (*y < cy0) *y = cy0; if (x1 > cx1) x1 = cx1; if (y1 > cy1) y1 = cy1;
  *w = x1 > *x ? x1 - *x : 0; *h = y1 > *y ? y1 - *y : 0;
}

int gfx_screenshot(const char *path) {
  unsigned char *p = malloc((size_t)sw * sh * 4); FILE *f = p ? fopen(path, "wb") : NULL; if (!f) { free(p); return 0; }
  glReadPixels(0, 0, sw, sh, GL_RGBA, GL_UNSIGNED_BYTE, p);
  fprintf(f, "P6\n%d %d\n255\n", sw, sh);
  for (int y = sh - 1; y >= 0; y--) for (int x = 0; x < sw; x++) fwrite(p + ((size_t)y * sw + x) * 4, 1, 3, f);
  fclose(f); free(p); return 1;
}
