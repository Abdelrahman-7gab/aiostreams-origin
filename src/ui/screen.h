/* The screen stack and the frame clock. main.c draws only when something asked for it (a key, a finished
   job, an animation still moving), so a screen that changes what it shows outside key() calls screen_redraw().
   Only the top screen gets keys and draws. enter() runs when a screen becomes the top one (pushed, or
   uncovered by a pop); leave() when it stops being the top one (popped, covered by a push, or replaced). */
#ifndef SCREEN_H
#define SCREEN_H

typedef struct Screen {
  void (*key)(int k);               /* core/keys.h codes; key-downs and their repeats */
  void (*draw)(void);
  void (*enter)(void);              /* may be NULL */
  void (*leave)(void);              /* may be NULL */
  void (*text)(const char *utf8);   /* typed text (the Mac preview's keyboard); may be NULL */
  void (*keyup)(int k);             /* a key let go (hold-to-act: OK held 500 ms); may be NULL */
} Screen;

void screen_push(const Screen *s);
void screen_pop(void);              /* popping the last screen quits the app */
void screen_replace(const Screen *s);
const Screen *screen_top(void);
int  screen_depth(void);
void screen_redraw(void);           /* draw one more frame */
void screen_redraw_after(int ms);   /* draw a frame in ms (a clock, a progress bar: no 60 fps for that) */
void screen_quit(void);
int  screen_quitting(void);

/* the frame clock: seconds since the previous drawn frame (at most 0.05, 1/60 after an idle spell) */
float  ui_dt(void);
double ui_time(void);               /* seconds since start */
/* eases *v toward target by frame time (speed ~ 1/seconds: 10 glides, 18 snaps), keeps frames coming while it
   moves; returns 1 while moving. anim_to: layout units (settles within 0.2); anim_fade: 0..1 values */
int anim_to(float *v, float target, float speed);
int anim_fade(float *v, float target, float speed);

/* main.c only */
void screen_frame_begin(void);      /* sets the frame clock */
int  screen_wants_frame(void);      /* a frame is due (and the request is cleared) */
int  screen_wait_ms(int cap);       /* how long the loop may sleep before the next timed frame */
#endif
