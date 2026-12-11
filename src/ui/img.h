/* Pictures from URLs: fetched and decoded (JPEG/PNG with stb_image, WebP with libwebp) in a net_job, shrunk to fit maxW x maxH
   pixels, uploaded on the drawing thread (a few per frame), kept in an LRU cache under a texture budget.
   Ask every frame you draw it: img_get starts the load and keeps the entry fresh. */
#ifndef IMG_H
#define IMG_H
#include "ui/gfx.h"

typedef struct { GLuint tex; int w, h; float age; } ImgTex; /* age: seconds since it became ready (fade it in) */
void img_init(int budgetMB);   /* 0: picked from the device's RAM */
/* 1 ready (*out filled), 0 loading, -1 failed. maxW/maxH: in pixels (a poster drawn 240x360 at layout scale 1: 240, 360) */
int  img_get(const char *url, int maxW, int maxH, ImgTex *out);
void img_trim(void);           /* frees every picture not drawn in the last frame (before the player: the decoder wants the RAM) */
void img_frame(void);          /* main.c, once per frame before drawing: uploads, eviction */
#endif
