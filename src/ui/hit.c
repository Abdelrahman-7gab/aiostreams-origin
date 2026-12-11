/* Ported from stremio-origin/webos, GPL-3.0: src/core/hit.c */
#include "ui/hit.h"
#include "ui/gfx.h"
#include <stddef.h>
#define MAXHIT 512
static Hit hits[MAXHIT]; static int n;
void hit_begin(void) { n = 0; }
void hit_add(float x, float y, float w, float h, HitFn focus, int a, int b) {
  if (n >= MAXHIT || !focus) return; gfx_xform_rect(&x, &y, &w, &h); if (w <= 0 || h <= 0) return;
  hits[n++] = (Hit){ x, y, w, h, focus, a, b };
}
const Hit *hit_at(float x, float y) { for (int i = n - 1; i >= 0; i--) { const Hit *t = &hits[i]; if (x >= t->x && x < t->x + t->w && y >= t->y && y < t->y + t->h) return t; } return NULL; }
int hit_same(const Hit *a, const Hit *b) { return a && b && a->focus == b->focus && a->a == b->a && a->b == b->b; }
const Hit *hit_find(const Hit *like) { for (int i = n - 1; i >= 0; i--) if (hit_same(&hits[i], like)) return &hits[i]; return NULL; }
