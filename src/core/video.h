/* Video playback behind one small interface: the TV's own media pipeline on webOS (the picture is on the
   video plane under the app's window: draw the player with a transparent clear, gfx_begin(0)), a stub that
   pretends to play on the Mac preview. All calls from the drawing thread.
   Adapted from stremio-origin/webos, GPL-3.0: src/core/video.h */
#ifndef VIDEO_H
#define VIDEO_H
typedef enum { VID_IDLE = 0, VID_LOADING, VID_PLAYING, VID_PAUSED, VID_BUFFERING, VID_ENDED, VID_ERROR } VidState;
typedef struct { char lang[16], name[64], codec[16]; int idx, forced, channels; } VidTrack; /* codec as the TV names it ("ac3", "eac3", "dts"), "" unknown */

int    video_init(void);                  /* optional: video_load starts it */
void   video_load(const char *url);       /* loads and plays (the address is the final one: redirects are followed by the TV) */
void   video_unload(void);                /* stop: releases the decoder */
void   video_play(void);                  /* resume */
void   video_pause(void);
void   video_seek(double sec);            /* presses add up: one seek goes out 350 ms after the last */
void   video_set_rate(float rate);        /* 0.5-2, 1 normal; kept over loads */
int    video_rate_refused(void);          /* 1 once after the TV refused the speed (it plays at 1x again) */
double video_time(void);                  /* seconds */
double video_duration(void);              /* 0 while unknown */
double video_buffered_end(void);          /* seconds buffered (absolute position) */
VidState video_state(void);
const char *video_error(void);            /* the TV's error codes and texts ("202 Media Not Found") */
int    video_live(void);                  /* 1 once a first frame has been shown */
int    video_settling(void);              /* 1 while a seek is on its way */
int    video_width(void);
int    video_height(void);
double video_fps(void);
int    video_hdr(char *out, int cap);     /* "HDR10", "DolbyVision", "none"...; 0 while unknown */
void   video_set_volume(int pct, int easeMs);
int    video_audio_unsupported(void);     /* 1 when the TV plays the picture but not this audio track */
int    video_audio_tracks(VidTrack *out, int max);
int    video_audio_current(void);
void   video_select_audio(int idx);
int    video_text_tracks(VidTrack *out, int max); /* subtitle tracks inside the file (the TV draws them) */
void   video_select_text(int idx);        /* -1 = off */
/* where the picture goes, in 1920x1080 layout units; kept inside the screen (a TV's plane goes black for a
   rectangle that leaves it). video_partial_plane(): 0 when only the whole screen is safe (webOS 3/4) */
void   video_set_window(float x, float y, float w, float h);
int    video_partial_plane(void);
/* zoom/fill: a part of the decoded frame (pixels of video_width x video_height) in a screen rectangle; 0 when the TV can't crop */
int    video_set_crop(int sx, int sy, int sw, int sh, float dx, float dy, float dw, float dh);
void   video_set_surface(int w, int h);   /* the drawable's size (main.c calls it) */
void   video_pump(void);                  /* the TV's events, the debounced seek, recovery; main.c calls it every loop */
#endif
