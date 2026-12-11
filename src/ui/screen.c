#include "ui/screen.h"
#include <SDL2/SDL.h>
#include <math.h>

#define DEPTH 16
static const Screen *stack[DEPTH]; static int depth, dirty = 1, quitting;
static float dt = 1 / 60.0f; static Uint32 lastFrame, dueAt;

void screen_redraw(void) { dirty = 1; }
void screen_redraw_after(int ms) { Uint32 t = SDL_GetTicks() + (Uint32)(ms > 0 ? ms : 0); if (!dueAt || (Sint32)(t - dueAt) < 0) dueAt = t ? t : 1; }
void screen_quit(void) { quitting = 1; }
int screen_quitting(void) { return quitting; }
const Screen *screen_top(void) { return depth ? stack[depth - 1] : NULL; }
int screen_depth(void) { return depth; }
static void leave_top(void) { const Screen *t = screen_top(); if (t && t->leave) t->leave(); }
static void enter_top(void) { const Screen *t = screen_top(); if (t && t->enter) t->enter(); dirty = 1; }
void screen_push(const Screen *s) { if (depth == DEPTH) return; leave_top(); stack[depth++] = s; enter_top(); }
void screen_pop(void) { if (!depth) return; leave_top(); depth--; if (!depth) { quitting = 1; return; } enter_top(); }
void screen_replace(const Screen *s) { if (!depth) { screen_push(s); return; } leave_top(); stack[depth - 1] = s; enter_top(); }

void screen_frame_begin(void) {
  Uint32 now = SDL_GetTicks(); float d = (now - lastFrame) / 1000.0f; lastFrame = now;
  dt = d > 0.25f ? 1 / 60.0f : d > 0.1f ? 0.1f : d < 0.001f ? 0.001f : d; /* (after an idle spell, one ordinary step: no jump; slow frames keep real time, so a glide never crawls) */
}
int screen_wants_frame(void) {
  if (dueAt && (Sint32)(SDL_GetTicks() - dueAt) >= 0) { dueAt = 0; dirty = 1; }
  int d = dirty; dirty = 0; return d; }
int screen_wait_ms(int cap) { if (dirty) return 0; if (!dueAt) return cap; Sint32 left = (Sint32)(dueAt - SDL_GetTicks()); return left <= 0 ? 0 : left < cap ? (int)left : cap; }
float ui_dt(void) { return dt; }
double ui_time(void) { return SDL_GetTicks() / 1000.0; }
static int ease(float *v, float target, float speed, float eps) {
  float d = target - *v; if (fabsf(d) <= eps) { *v = target; return 0; }
  *v += d * (1.0f - expf(-speed * dt)); dirty = 1; return 1;
}
int anim_to(float *v, float target, float speed) { return ease(v, target, speed, 0.2f); }
int anim_fade(float *v, float target, float speed) { return ease(v, target, speed, 0.002f); }
