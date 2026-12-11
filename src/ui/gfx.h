/* Drawing: every screen draws itself in a 1920x1080 layout space, scaled to the real surface. One shader
   does it all (rounded rectangles with anti-aliased edges, outlines, soft shadows and glows, gradients,
   textured quads, alpha-only glyphs); quads are batched and flushed when the texture or the clip changes.
   GLES2 on the TV, OpenGL 2.1 on the Mac preview. */
#ifndef GFX_H
#define GFX_H
#include <stdint.h>
#if defined(AIO_MAC)
#  define GL_SILENCE_DEPRECATION 1
#  include <OpenGL/gl.h>
#else
#  include <GLES2/gl2.h>
#endif

#define UI_W 1920
#define UI_H 1080
/* colours are 0xAARRGGBB */
#define RGBA(r, g, b, a) ((uint32_t)(((a) & 255) << 24 | ((r) & 255) << 16 | ((g) & 255) << 8 | ((b) & 255)))
#define RGB(r, g, b) RGBA(r, g, b, 255)
uint32_t col_alpha(uint32_t c, float k);            /* the colour with its alpha multiplied by k */
uint32_t col_mix(uint32_t a, uint32_t b, float t);  /* a..b, t 0..1 */

int   gfx_init(int surfW, int surfH);
void  gfx_resize(int surfW, int surfH);
void  gfx_begin(uint32_t clear);  /* clears (alpha 0: the video plane under the window shows through) */
void  gfx_end(void);              /* flushes; main.c swaps */
void  gfx_flush(void);
float gfx_scale(void);            /* surface pixels per layout unit */

/* shapes; r = corner radius (0 square), all edges anti-aliased */
void gfx_rect(float x, float y, float w, float h, uint32_t c);
void gfx_rrect(float x, float y, float w, float h, float r, uint32_t c);
void gfx_rrect_grad(float x, float y, float w, float h, float r, uint32_t c0, uint32_t c1, int vertical); /* c0 top/left -> c1 bottom/right */
void gfx_rrect_outline(float x, float y, float w, float h, float r, float thick, uint32_t c);   /* a ring inside the box (focus ring) */
/* a soft shadow or glow of the box (x,y,w,h,r), blurred over `blur` units outward; offset it yourself (y + 8) */
void gfx_shadow(float x, float y, float w, float h, float r, float blur, uint32_t c);

/* textures: create from pixels (channels 1 = alpha only, 3 = RGB, 4 = RGBA), free */
GLuint gfx_tex_create(const void *px, int w, int h, int channels);
void   gfx_tex_free(GLuint t);
/* a texture in a box, corners rounded by r, tinted (RGB(255,255,255) as it is; alpha = opacity) */
void gfx_image(GLuint tex, float x, float y, float w, float h, float r, uint32_t tint);
void gfx_image_uv(GLuint tex, float x, float y, float w, float h, float r, uint32_t tint, float u0, float v0, float u1, float v1);
/* an alpha-only texture (a glyph) in colour c */
void gfx_alpha_tex(GLuint tex, float x, float y, float w, float h, uint32_t c, float u0, float v0, float u1, float v1);

/* state stacks (8 deep each): clip rectangles intersect; opacity multiplies every colour's alpha; a
   transform scales by s around (cx, cy) then moves by (dx, dy): focus zoom is
   gfx_push_xform(cardCenterX, cardCenterY, 1.08f, 0, 0); scrolling is gfx_push_xform(0, 0, 1, -scrollX, 0) */
void gfx_push_clip(float x, float y, float w, float h);
void gfx_pop_clip(void);
void gfx_push_opacity(float a);
void gfx_pop_opacity(void);
void gfx_push_xform(float cx, float cy, float s, float dx, float dy);
void gfx_pop_xform(void);
/* a box as it lands on screen: through the transform, cut by the clip (layout units; w/h 0 when clipped away) */
void gfx_xform_rect(float *x, float *y, float *w, float *h);

/* development: the last drawn frame as a PPM file (main.c: AIO_SHOT=path) */
int gfx_screenshot(const char *path);
#endif
