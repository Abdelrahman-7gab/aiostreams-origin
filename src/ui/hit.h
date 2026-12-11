/* What the Magic Remote's pointer can land on: each screen registers its rectangles while it draws (the later one
   is on top), with what pointing at it does: focus(a, b) moves the screen's focus there. A click is the OK key on
   the focused thing (so holds work as with the remote). main.c drives it.
   Ported from stremio-origin/webos, GPL-3.0: src/core/hit.c */
#ifndef HIT_H
#define HIT_H
typedef void (*HitFn)(int a, int b);
typedef struct { float x, y, w, h; HitFn focus; int a, b; } Hit;
void hit_begin(void);                                                   /* each frame, before drawing */
void hit_add(float x, float y, float w, float h, HitFn focus, int a, int b); /* in the current transform and clip */
const Hit *hit_at(float x, float y);                                    /* the topmost one, or NULL */
const Hit *hit_find(const Hit *like);                                   /* the same element in this frame, or NULL */
int  hit_same(const Hit *a, const Hit *b);
#endif
