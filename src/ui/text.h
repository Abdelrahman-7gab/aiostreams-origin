/* Text: Inter regular and semibold (assets/fonts, the mockup's two weights; "bold" = SemiBold 600), rasterised by stb_truetype into one glyph atlas per
   (weight, size), glyphs added as they are first drawn. Any size works; each size used costs one small atlas
   (256-1024 px square, alpha only), so stick to a handful (e.g. 22, 28, 36, 48, 64).
   Sizes are the em size as in CSS (font-size: 26px -> 26), positions in 1920x1080 layout units; y is the top
   of the line box (the text sits like CSS text with line-height = text_line_h). UTF-8 in. */
#ifndef TEXT_H
#define TEXT_H
#include <stdint.h>

int   text_init(const char *assetDir);
float text_width(const char *s, float size, int bold);
float text_line_h(float size);                       /* the font's line height at this size (about 1.21 x size for Inter) */
float text_draw(const char *s, float x, float y, float size, int bold, uint32_t c); /* returns the width */
/* one line, cut with an ellipsis to maxW; returns the width drawn */
float text_draw_fit(const char *s, float x, float y, float size, int bold, uint32_t c, float maxW);
/* wrapped at spaces to maxW, at most maxLines lines (the last one ellipsised), lineH apart (0: text_line_h);
   returns the number of lines. c = 0 measures without drawing */
int   text_draw_wrap(const char *s, float x, float y, float size, int bold, uint32_t c, float maxW, int maxLines, float lineH);
#endif
