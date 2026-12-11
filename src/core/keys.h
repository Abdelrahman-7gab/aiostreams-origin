/* The app's own key codes: what the screens see, whatever the remote or keyboard sent.
   Adapted from stremio-origin/webos, GPL-3.0: src/core/keys.h */
#ifndef KEYS_H
#define KEYS_H
enum {
  K_NONE = 0,
  K_LEFT, K_RIGHT, K_UP, K_DOWN, K_OK, K_BACK,
  K_PLAY, K_PAUSE, K_PLAYPAUSE, K_STOP, K_REW, K_FF,
  K_RED, K_GREEN, K_YELLOW, K_BLUE,
  K_CH_UP, K_CH_DOWN, K_EXIT,
  K_INFO,                          /* the remote's Info key */
  K_CURSOR_SHOW, K_CURSOR_HIDE,    /* the Magic Remote pointer appeared / went away */
  K_0, K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9 /* the remote's number keys (K_0 + n) */
};
#endif
