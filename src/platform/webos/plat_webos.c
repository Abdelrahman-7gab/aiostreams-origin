/* LG webOS: the compositor needs the app's identity in the environment before SDL starts, the Wayland
   driver, and the hints that hand the Back and Exit keys to the app (otherwise the system takes them).
   Remote keys arrive as scancodes defined by the TV's SDL.
   Adapted from stremio-origin/webos, GPL-3.0: src/platform/webos/plat_webos.c, src/platform/webos/mem_webos.c */
#include "platform/plat.h"
#include "core/keys.h"
#include "cJSON.h"
#include <SDL2/SDL_webOS.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <dlfcn.h>

static char assetDir[1024], dataDir[1024], devName[160];
/* the folder takes a new file (a mount can be read-only, a folder another user's) */
static int writable_dir(const char *d) {
  char p[1100]; snprintf(p, sizeof p, "%s", d);
  for (char *s = p + 1; *s; s++) if (*s == '/') { *s = 0; mkdir(p, 0755); *s = '/'; } mkdir(p, 0755);
  struct stat st; if (stat(d, &st) || !S_ISDIR(st.st_mode)) return 0;
  snprintf(p, sizeof p, "%s/.w%d", d, (int)getpid()); int fd = open(p, O_CREAT | O_WRONLY | O_TRUNC, 0600); if (fd < 0) return 0;
  close(fd); unlink(p); return 1;
}
void plat_pre_init(const char *appId) {
  setenv("APPID", appId, 0); setenv("LS2_APPID", appId, 0);
  setenv("SDL_VIDEODRIVER", "wayland", 0);
  if (!getenv("XDG_RUNTIME_DIR")) setenv("XDG_RUNTIME_DIR", "/tmp/xdg", 1);
  SDL_SetHint(SDL_HINT_WEBOS_ACCESS_POLICY_KEYS_BACK, "true");
  SDL_SetHint(SDL_HINT_WEBOS_ACCESS_POLICY_KEYS_EXIT, "true");
  char *base = SDL_GetBasePath(); /* from /proc/self/exe: inside the jail, the jail's own path to the app */
  snprintf(assetDir, sizeof assetDir, "%sassets", base ? base : "./");
  /* the app's writable folder, kept across updates where the install allows it. The first that takes a file:
     a rooted TV's; developer mode (ares-install, jailed as a plain user: LG's jail mounts /media/developer
     read-write as the home); the Homebrew Channel's jail (/media/internal); beside the binary (emptied by
     every update); /tmp (RAM: lost when the TV restarts) */
  char cands[5][1024]; int nc = 0;
  snprintf(cands[nc++], 1024, "/media/developer/apps/usr/palm/data/%s", appId);
  snprintf(cands[nc++], 1024, "/media/developer/.%s", appId);
  snprintf(cands[nc++], 1024, "/media/internal/.%s", appId);
  if (base) snprintf(cands[nc++], 1024, "%sdata", base);
  snprintf(cands[nc++], 1024, "/tmp/%s", appId);
  if (base) SDL_free(base);
  dataDir[0] = 0;
  for (int i = 0; i < nc && !dataDir[0]; i++) if (writable_dir(cands[i])) snprintf(dataDir, sizeof dataDir, "%s", cands[i]);
  if (!dataDir[0]) snprintf(dataDir, sizeof dataDir, "/tmp/%s", appId);
  /* the log: <data>/log.txt (readable with tools/tv.sh log), else /tmp/<appid>.log */
  { char lp[1100]; snprintf(lp, sizeof lp, "%s/log.txt", dataDir); FILE *f = freopen(lp, "w", stderr);
    if (!f) { snprintf(lp, sizeof lp, "/tmp/%s.log", appId); f = freopen(lp, "w", stderr); }
    if (f) setvbuf(stderr, NULL, _IOLBF, 0); }
  fprintf(stderr, "[store] data in %s (uid %d)\n", dataDir, (int)getuid());
  /* the device, for logs and the video path */
  FILE *f = fopen("/var/run/nyx/os_info.json", "r"); char buf[8192] = ""; if (f) { size_t n = fread(buf, 1, sizeof buf - 1, f); buf[n] = 0; fclose(f); }
  const char *r = strstr(buf, "\"webos_release\""); char rel[32] = "?";
  if (r) { r = strchr(r + 15, '"'); if (r) { r++; size_t k = 0; while (*r && *r != '"' && k + 1 < sizeof rel) rel[k++] = *r++; rel[k] = 0; } }
  snprintf(devName, sizeof devName, "LG webOS %s", rel);
}
const char *plat_asset_dir(void) { return assetDir; }
const char *plat_data_dir(void) { return dataDir; }
void plat_window_size(int *w, int *h, Uint32 *flags) {
  *w = 1920; *h = 1080; *flags = SDL_WINDOW_OPENGL; /* measured on a webOS 4.4 set: with SDL_WINDOW_FULLSCREEN the compositor hands back a 1280x720 surface; without it, 1920x1080 */
  /* webOS 3 (its older SDL and compositor): a full-screen window, or only the launcher's white screen */
  { int major = 0; const char *v = strstr(devName, "webOS "); if (v) major = atoi(v + 6); if (major > 0 && major < 4) *flags |= SDL_WINDOW_FULLSCREEN; }
}
int plat_map_key(const SDL_KeyboardEvent *e) {
  switch ((int)e->keysym.scancode) {
    case SDL_WEBOS_SCANCODE_BACK: return K_BACK;
    case SDL_WEBOS_SCANCODE_RED: return K_RED; case SDL_WEBOS_SCANCODE_GREEN: return K_GREEN;
    case SDL_WEBOS_SCANCODE_YELLOW: return K_YELLOW; case SDL_WEBOS_SCANCODE_BLUE: return K_BLUE;
    case SDL_WEBOS_SCANCODE_CH_UP: return K_CH_UP; case SDL_WEBOS_SCANCODE_CH_DOWN: return K_CH_DOWN;
    case SDL_WEBOS_SCANCODE_CURSOR_SHOW: return K_CURSOR_SHOW; case SDL_WEBOS_SCANCODE_CURSOR_HIDE: return K_CURSOR_HIDE;
    case SDL_WEBOS_SCANCODE_EXIT: return K_EXIT;
    case 483: case SDL_SCANCODE_MENU: return K_INFO;
    /* Play (KEY_PLAY) and the single play/pause key (KEY_PLAYPAUSE) both arrive as AUDIOPLAY: it toggles */
    case SDL_SCANCODE_AUDIOPLAY: return K_PLAYPAUSE;
    case SDL_SCANCODE_PAUSE: return K_PAUSE;
    case SDL_SCANCODE_AUDIOSTOP: case SDL_SCANCODE_STOP: return K_STOP;
    case SDL_SCANCODE_AUDIOREWIND: return K_REW;
    case SDL_SCANCODE_AUDIOFASTFORWARD: return K_FF;
    /* LG's own scancodes past SDL's range (sym 0), measured on a webOS 4.5 set: the separate Play button,
       fast-forward, rewind, the channel rocker */
    case 450: return K_PLAY;
    case 451: return K_FF; case 452: return K_REW;
    case 300: return K_CH_UP; case 301: return K_CH_DOWN;
    default: break;
  }
  SDL_Keycode s = e->keysym.sym;
  if (s >= SDLK_0 && s <= SDLK_9) return K_0 + (int)(s - SDLK_0);
  switch (s) {
    case SDLK_LEFT: return K_LEFT; case SDLK_RIGHT: return K_RIGHT; case SDLK_UP: return K_UP; case SDLK_DOWN: return K_DOWN;
    case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SELECT: return K_OK;
    case SDLK_AC_BACK: case SDLK_ESCAPE: case SDLK_BACKSPACE: return K_BACK;
    case SDLK_AUDIOPLAY: return K_PLAYPAUSE; case SDLK_AUDIOSTOP: return K_STOP;
    case SDLK_AUDIOREWIND: return K_REW; case SDLK_AUDIOFASTFORWARD: return K_FF;
    case SDLK_PAUSE: return K_PAUSE;
    default: break;
  }
  if (e->type == SDL_KEYDOWN) fprintf(stderr, "[key] not mapped: scancode %d, sym %d\n", (int)e->keysym.scancode, (int)e->keysym.sym);
  return K_NONE;
}
const char *plat_device_name(void) { return devName; }
int plat_text_input(void) { return 0; } /* the remote has no keyboard: the app draws one */
void plat_thread_background(int nice) { setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), nice); } /* per thread on Linux */
int plat_mem_total_mb(void) {
  FILE *f = fopen("/proc/meminfo", "r"); if (!f) return 0;
  char line[128]; long kb = 0; while (fgets(line, sizeof line, f)) if (sscanf(line, "MemTotal: %ld kB", &kb) == 1) break;
  fclose(f); return (int)(kb / 1024);
}
/* the TV sends the app to the back for another app, the launcher or the screen saver, and a relaunch brings the
   same process back: the window loses and regains its focus. Only a return after a leave counts */
static int away;
int plat_behind(void) { return away; }
int plat_lifecycle(const SDL_Event *e) {
  int in = 0, out = 0;
  if (e->type == SDL_APP_WILLENTERBACKGROUND || e->type == SDL_APP_DIDENTERBACKGROUND) out = 1;
  else if (e->type == SDL_APP_WILLENTERFOREGROUND || e->type == SDL_APP_DIDENTERFOREGROUND) in = 1;
  else if (e->type == SDL_WINDOWEVENT) switch (e->window.event) {
    case SDL_WINDOWEVENT_FOCUS_LOST: case SDL_WINDOWEVENT_HIDDEN: case SDL_WINDOWEVENT_MINIMIZED: out = 1; break;
    case SDL_WINDOWEVENT_FOCUS_GAINED: case SDL_WINDOWEVENT_SHOWN: case SDL_WINDOWEVENT_RESTORED: in = 1; break;
    default: break; }
  if (out) { if (!away) fprintf(stderr, "[life] to the back\n"); away = 1; return -1; }
  if (in && away) { away = 0; fprintf(stderr, "[life] back in front\n"); return 1; }
  return 0;
}
/* the TV's UI language, from its settings service, else from the TV's SDL (2.0.14 on) */
const char *plat_ui_locale(void) {
  static char loc[24]; static int asked;
  if (asked) return loc[0] ? loc : NULL; asked = 1;
  char *r = plat_luna_call("luna://com.webos.settingsservice/getSystemSettings", "{\"keys\":[\"localeInfo\"]}", 1500);
  cJSON *j = r ? cJSON_Parse(r) : NULL; free(r);
  cJSON *u = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j, "settings"), "localeInfo"), "locales"), "UI");
  if (cJSON_IsString(u) && u->valuestring) snprintf(loc, sizeof loc, "%s", u->valuestring);
  cJSON_Delete(j);
  if (!loc[0]) {
    SDL_Locale *(*pref)(void) = NULL; *(void **)(&pref) = dlsym(RTLD_DEFAULT, "SDL_GetPreferredLocales");
    SDL_Locale *l = pref ? pref() : NULL;
    if (l && l[0].language && strcmp(l[0].language, "C") && strcmp(l[0].language, "POSIX")) snprintf(loc, sizeof loc, "%s%s%s", l[0].language, l[0].country ? "-" : "", l[0].country ? l[0].country : "");
    if (l) SDL_free(l); }
  fprintf(stderr, "[i18n] TV language: %s\n", loc[0] ? loc : "(no answer)");
  return loc[0] ? loc : NULL;
}
/* the TV's own pointer, through the TV's SDL call for it, looked up at run time. Never SDL_ShowCursor(SDL_DISABLE):
   on webOS 4.5 the hidden pointer then sent no movement, the only thing that showed it again */
void plat_pointer_visible(int on) {
  static SDL_bool (*vis)(SDL_bool); static int looked;
  if (!looked) { looked = 1; void *me = dlopen(NULL, RTLD_NOW); if (me) *(void **)(&vis) = dlsym(me, "SDL_webOSCursorVisibility"); }
  if (vis) vis(on ? SDL_TRUE : SDL_FALSE);
}
