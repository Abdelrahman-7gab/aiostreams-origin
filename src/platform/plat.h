/* What differs per device, behind one small interface: webOS (webos/) and the Mac preview (mac/).
   Adapted from stremio-origin/webos, GPL-3.0: src/platform/plat.h */
#ifndef PLAT_H
#define PLAT_H
#include <SDL2/SDL.h>

/* before SDL_Init: environment, hints, the log file, the data folder */
void plat_pre_init(const char *appId);
/* where the bundled assets are (fonts) and where to keep data (sign-in, settings) */
const char *plat_asset_dir(void);
const char *plat_data_dir(void);
/* the window size and flags to ask for */
void plat_window_size(int *w, int *h, Uint32 *flags);
/* an SDL key event -> the app's key code (core/keys.h); K_NONE = not a key the app uses */
int plat_map_key(const SDL_KeyboardEvent *e);
/* 1 when the platform types text for us (a keyboard on the Mac); 0 = the app shows its own keyboard */
int plat_text_input(void);
/* "LG webOS 7.6.0", "Mac preview" */
const char *plat_device_name(void);
/* the device's RAM in MB (0 when unknown): picks the picture budget */
int plat_mem_total_mb(void);
/* the calling thread yields to the drawing thread (Linux nice value) */
void plat_thread_background(int nice);
/* an SDL event as the app's life sees it: 1 = back in front, -1 = sent to the back, 0 = neither */
int plat_lifecycle(const SDL_Event *e);
int plat_behind(void); /* 1 while the app is behind another app (from plat_lifecycle) */
/* the TV's UI language ("fr-FR"), asked once; NULL when the platform does not say */
const char *plat_ui_locale(void);
/* a one-reply call to a system service, waited for at most timeoutMs: the reply (malloc'd) or NULL.
   webOS: luna ("luna://com.webos.settingsservice/getSystemSettings"); elsewhere always NULL */
char *plat_luna_call(const char *uri, const char *payload, int timeoutMs);
/* a call that answers more than once ({"subscribe":true}): each reply reaches cb on the main thread from
   plat_luna_pump(). A handle, or 0 when the call could not be made (always 0 off webOS) */
typedef void (*PlatLunaCb)(const char *payload, void *ud);
unsigned long plat_luna_subscribe(const char *uri, const char *payload, PlatLunaCb cb, void *ud);
/* the same on a handle of the app's own name (the TV's screen-saver request and its answer) */
unsigned long plat_luna_subscribe_app(const char *uri, const char *payload, PlatLunaCb cb, void *ud);
int plat_luna_send_app(const char *uri, const char *payload);
void plat_luna_cancel(unsigned long handle);
void plat_luna_pump(void);
/* a call whose answer nobody waits for; 0 when it could not be sent (always 0 off webOS) */
int plat_luna_send(const char *uri, const char *payload);
/* shows or hides the TV's own pointer (the Magic Remote's); nothing off webOS */
void plat_pointer_visible(int on);
#endif
