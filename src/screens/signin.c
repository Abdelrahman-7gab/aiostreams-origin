/* Sign-in (mockup 1, FEATURES.md 5): the server address with the on-screen keyboard, then Quick Connect (code,
   poll every 3 s) or the user picker / password (with the PIN retry), then "Who's watching" when the
   configuration has several profiles. Every server call runs in a job on its own copy of the session, which
   is taken back only if the screen is still at the step that asked (gen). */
#include "screens/app.h"
#include "platform/plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ST_ADDR, ST_QC, ST_USERS, ST_PASS, ST_PROFILES, ST_SECRET };
enum { J_FIND, J_QC_START, J_QC_POLL, J_QC_FINISH, J_SIGNIN, J_PROFILES, J_SWITCH };
typedef struct { int gen, kind, rc, qcEnabled, nusers; AioSession s; AioErr e; AioQuickConnect qc; AioUser *users; char a[512], b[256]; } Job;

static struct {
  int st, gen, busy; char busyMsg[64], err[200];
  char addr[512]; Osk osk; int oskFocus;         /* address, and every typed field */
  int qcEnabled; AioQuickConnect qc; int qcExpired; double qcNext; int btn; float btnF[4];
  AioUser *pub; int npub; int sel; float selF[12];
  char user[256], pass[256], pin[16]; int step, typedSlash; /* password: 0 user, 1 password, 2 PIN */
  AioUser *prof; int nprof; char secret[256], secretPin[16]; int secretStep;
} G;

static void job_free(Job *j) { if (j->users) free(j->users); memset(j->b, 0, sizeof j->b); memset(&j->s, 0, sizeof j->s); free(j); }
static void go(int st) { G.st = st; G.gen++; G.busy = 0; G.err[0] = 0; G.btn = st == ST_USERS ? -1 : 0; G.sel = 0; G.osk = (Osk){ 0 };
  G.oskFocus = st == ST_ADDR || st == ST_PASS || st == ST_SECRET;
  if (plat_text_input() && (st == ST_ADDR || st == ST_PASS || st == ST_SECRET)) { G.osk.r = 5; G.osk.c = 3; } /* (the Mac keyboard types: Return = Done) */
  screen_redraw(); }
static void busy(const char *m) { G.busy = 1; snprintf(G.busyMsg, sizeof G.busyMsg, "%s", m); G.err[0] = 0; }
static void work(void *ud);
static void done(void *ud);
static void start(int kind, const char *a, const char *b) {
  Job *j = calloc(1, sizeof *j); j->gen = G.gen; j->kind = kind; j->s = S;
  if (a) snprintf(j->a, sizeof j->a, "%s", a); if (b) snprintf(j->b, sizeof j->b, "%s", b);
  if (kind == J_QC_POLL || kind == J_QC_FINISH) j->qc = G.qc;
  net_job(work, done, j);
}

static void work(void *ud) {
  Job *j = ud;
  switch (j->kind) {
    case J_FIND: j->rc = aio_find_server(&j->s, j->a, &j->e);
      if (!j->rc) { aio_qc_enabled(&j->s, &j->qcEnabled, NULL); aio_public_users(&j->s, &j->users, &j->nusers, NULL); } break;
    case J_QC_START: j->rc = aio_qc_initiate(&j->s, &j->qc, &j->e); break;
    case J_QC_POLL: j->rc = aio_qc_poll(&j->s, &j->qc, &j->e); break;
    case J_QC_FINISH: j->rc = aio_qc_finish(&j->s, &j->qc, &j->e); break;
    case J_SIGNIN: j->rc = aio_sign_in(&j->s, j->a, j->b, &j->e); break;
    case J_PROFILES: j->rc = aio_users(&j->s, &j->users, &j->nusers, &j->e); break;
    case J_SWITCH: j->rc = aio_switch_user(&j->s, j->a, j->b[0] ? j->b : NULL, &j->e); break;
  }
}

static void finish(void) {
  app_save_session(); prefs_loaded = 0;
  char host[256]; app_host(S.base, host, sizeof host); fprintf(stderr, "[signin] signed in at %s\n", host);
  memset(G.pass, 0, sizeof G.pass); memset(G.pin, 0, sizeof G.pin); memset(G.secret, 0, sizeof G.secret);
  home_open();
}
/* after authenticating: who's watching (session.tsx; aio.h aio_users) */
static void profiles(void) { busy("Loading profiles..."); start(J_PROFILES, NULL, NULL); }
static void qc_start(void) { go(ST_QC); G.qcExpired = 0; G.qc.code[0] = 0; busy("Getting a code..."); start(J_QC_START, NULL, NULL); }

static void done(void *ud) {
  Job *j = ud;
  if (j->gen != G.gen || screen_top() != &signinScreen) { job_free(j); return; } /* the step moved on: drop it */
  G.busy = 0; screen_redraw();
  switch (j->kind) {
    case J_FIND:
      if (j->rc) { snprintf(G.err, sizeof G.err, "%s", j->e.msg[0] ? j->e.msg : "No server answered at that address."); break; }
      S = j->s; G.qcEnabled = j->qcEnabled; free(G.pub); G.pub = j->users; G.npub = j->nusers; j->users = NULL;
      { char host[256]; app_host(S.base, host, sizeof host); fprintf(stderr, "[signin] server found at %s (%s, features 0x%x), quick connect %s, %d public users\n", host, S.is_aiostreams ? "AIOStreams" : "stock", S.features, G.qcEnabled ? "on" : "off", G.npub); }
      app_save_session();
      if (G.qcEnabled) qc_start(); else if (G.npub) go(ST_USERS); else { go(ST_PASS); G.step = 0; }
      break;
    case J_QC_START:
      if (j->rc) { G.qcExpired = 1; snprintf(G.err, sizeof G.err, "%s", j->e.msg); break; }
      G.qc = j->qc; G.qcNext = ui_time() + 3; screen_redraw_after(3000); break;
    case J_QC_POLL:
      if (j->rc) { G.qcExpired = 1; fprintf(stderr, "[signin] quick connect code expired (%d)\n", j->e.status); break; }
      G.qc = j->qc;
      if (G.qc.authenticated) { busy("Signing in..."); start(J_QC_FINISH, NULL, NULL); G.qcNext = 0; }
      else { G.qcNext = ui_time() + 3; screen_redraw_after(3000); }
      break;
    case J_QC_FINISH:
      if (j->rc) { G.qcExpired = 1; snprintf(G.err, sizeof G.err, "%s", j->e.msg); break; }
      S = j->s; G.typedSlash = 0; G.user[0] = 0; profiles(); break;
    case J_SIGNIN:
      if (j->rc == AIO_ERR_PIN) { G.step = 2; G.pin[0] = 0; G.osk = plat_text_input() ? (Osk){ .r = 5, .c = 3 } : (Osk){ .r = 3 }; snprintf(G.err, sizeof G.err, "This profile needs its PIN."); break; }
      if (j->rc) { snprintf(G.err, sizeof G.err, "%s", j->e.msg[0] ? j->e.msg : "Could not sign in."); if (G.step == 2) G.pin[0] = 0; else { G.step = 1; G.pass[0] = 0; } break; }
      S = j->s; profiles(); break;
    case J_PROFILES:
      if (j->rc) { finish(); break; } /* a stock server: keep the signed-in user */
      free(G.prof); G.prof = j->users; G.nprof = j->nusers; j->users = NULL;
      if (G.typedSlash || (G.user[0] && !strcmp(G.user, S.user_name)) || G.nprof == 0) { finish(); break; }
      if (G.nprof == 1) {
        if (!strcmp(G.prof[0].id, S.user_id) || G.prof[0].needs[0]) { finish(); break; }
        busy("Switching profile..."); start(J_SWITCH, G.prof[0].id, ""); break; }
      go(ST_PROFILES);
      for (int i = 0; i < G.nprof; i++) if (!strcmp(G.prof[i].id, S.user_id)) G.sel = i;
      break;
    case J_SWITCH:
      if (j->rc) { snprintf(G.err, sizeof G.err, "%s", j->e.msg[0] ? j->e.msg : "Could not switch."); if (G.st == ST_SECRET) { G.secret[0] = G.secretPin[0] = 0; G.secretStep = 0; } break; }
      S = j->s; finish(); break;
  }
  job_free(j);
}

void signin_open(void) {
  while (screen_depth() > 1) screen_pop();
  screen_replace(&signinScreen);
}
void profiles_open(void) { /* Settings > Switch profile: who's watching, for the signed-in account */
  while (screen_depth() > 1) screen_pop();
  G.typedSlash = 0; G.user[0] = 0; go(ST_PROFILES); screen_replace(&signinScreen); profiles();
}
static void enter(void) {
  if (G.st != ST_ADDR || G.addr[0]) return;
  go(ST_ADDR); fprintf(stderr, "[signin] server address step\n");
  if (getenv("AIO_MOCK")) snprintf(G.addr, sizeof G.addr, "mock.aio");
  else if (S.base[0]) { const char *h = strstr(S.base, "://"); snprintf(G.addr, sizeof G.addr, "%s", h ? h + 3 : S.base); }
}
static void leave(void) { G.gen++; }

static void connect_addr(void) {
  if (!G.addr[0]) { snprintf(G.err, sizeof G.err, "Type your server's address first."); return; }
  char host[256]; app_host(G.addr, host, sizeof host); fprintf(stderr, "[signin] looking for a server at %s\n", host);
  busy("Connecting..."); start(J_FIND, G.addr, NULL);
}
static const char *user_label(void) { return S.features & AIO_F_CONFIG_SIGNIN ? (S.pin_sign_in ? "User or UUID" : "UUID or alias") : "User name"; }
static const char *pass_label(void) { return S.pin_sign_in ? "PIN or password" : "Password"; }
static void submit_pass(void) {
  char pw[300]; snprintf(pw, sizeof pw, "%s%s%s", G.pass, G.step == 2 ? "/" : "", G.step == 2 ? G.pin : "");
  G.typedSlash = strchr(G.user, '/') != NULL;
  busy("Signing in..."); start(J_SIGNIN, G.user, pw); memset(pw, 0, sizeof pw);
}
static void pick_profile(void) {
  AioUser *u = &G.prof[G.sel];
  if (!u->needs[0]) { busy("Switching profile..."); start(J_SWITCH, u->id, ""); return; }
  go(ST_SECRET); G.sel = (int)(u - G.prof); G.secretStep = !strcmp(u->needs, "pin") ? 1 : 0; G.secret[0] = G.secretPin[0] = 0;
  if (G.secretStep && !plat_text_input()) G.osk.r = 3;
}

/* the buttons each step offers under its card */
static int buttons(const char **lab) {
  int n = 0;
  if (G.st == ST_QC) { if (G.qcExpired) lab[n++] = "New code"; lab[n++] = "Sign in with password"; lab[n++] = "Change server"; }
  else if (G.st == ST_USERS) { lab[n++] = "Other profile"; if (G.qcEnabled) lab[n++] = "Quick Connect"; lab[n++] = "Change server"; }
  else if (G.st == ST_PASS) { if (G.qcEnabled) lab[n++] = "Quick Connect"; lab[n++] = "Change server"; }
  return n;
}
static void press(const char *b) {
  if (!strcmp(b, "New code")) qc_start();
  else if (!strcmp(b, "Sign in with password")) { if (G.npub) go(ST_USERS); else { go(ST_PASS); G.step = 0; G.user[0] = 0; } }
  else if (!strcmp(b, "Other profile")) { go(ST_PASS); G.step = 0; G.user[0] = 0; }
  else if (!strcmp(b, "Quick Connect")) qc_start();
  else if (!strcmp(b, "Change server")) go(ST_ADDR);
}

/* the pointer (ui/hit.h) */
static void osk_sync(void) { if (G.osk.pointed) { G.osk.pointed = 0; if (!G.busy) G.oskFocus = 1; } }
static void pt_btn(int i, int b) { G.oskFocus = 0; G.btn = i; }
static void pt_user(int u, int b) { G.btn = -1; G.sel = u; }
static void key(int k) {
  osk_sync();
  const char *lab[4]; int nb = buttons(lab);
  if (G.busy && k != K_BACK) return;
  if (G.busy) { go(G.st == ST_QC || G.st == ST_PROFILES ? ST_ADDR : G.st); return; } /* Back while waiting: give up the step */
  /* typed fields: the keyboard has focus, Up from its top row reaches the buttons */
  char *buf = NULL; size_t cap = 0;
  if (G.st == ST_ADDR) { buf = G.addr; cap = sizeof G.addr; }
  else if (G.st == ST_PASS) { buf = G.step == 0 ? G.user : G.step == 1 ? G.pass : G.pin; cap = G.step == 2 ? sizeof G.pin : sizeof G.user; }
  else if (G.st == ST_SECRET) { buf = G.secretStep ? G.secretPin : G.secret; cap = G.secretStep ? sizeof G.secretPin : sizeof G.secret; }
  if (buf && G.oskFocus) {
    if (k == K_BACK && !buf[0]) { /* empty field: one step back */
      if (G.st == ST_PASS && G.step > 0) { G.step--; G.err[0] = 0; }
      else if (G.st == ST_PASS) { if (G.qcEnabled) qc_start(); else if (G.npub) go(ST_USERS); else go(ST_ADDR); }
      else if (G.st == ST_SECRET && G.secretStep && !strcmp(G.prof[G.sel].needs, "password-pin")) G.secretStep = 0;
      else if (G.st == ST_SECRET) { int s = G.sel; go(ST_PROFILES); G.sel = s; }
      else screen_quit(); /* the first screen: Back leaves the app */
      return; }
    int r = osk_key(&G.osk, k, buf, cap);
    if (r == 0 && k == K_UP && nb) { G.oskFocus = 0; G.btn = 0; }
    if (r == 2) {
      if (G.st == ST_ADDR) connect_addr();
      else if (G.st == ST_PASS) {
        if (G.step == 0) { if (G.user[0]) { G.step = 1; G.osk.r = 0; G.osk.c = 0; if (plat_text_input()) { G.osk.r = 5; G.osk.c = 3; } } }
        else submit_pass(); }
      else if (G.st == ST_SECRET) {
        if (!G.secretStep && !strcmp(G.prof[G.sel].needs, "password-pin")) { G.secretStep = 1; if (!plat_text_input()) G.osk.r = 3; }
        else { char sec[300]; const char *n = G.prof[G.sel].needs;
          if (!strcmp(n, "password-pin")) snprintf(sec, sizeof sec, "%s/%s", G.secret, G.secretPin);
          else snprintf(sec, sizeof sec, "%s", !strcmp(n, "pin") ? G.secretPin : G.secret);
          busy("Switching profile..."); start(J_SWITCH, G.prof[G.sel].id, sec); memset(sec, 0, sizeof sec); } }
    }
    if (r == 1 && k == K_OK && G.st != ST_PASS) G.err[0] = 0;
    return;
  }
  if (G.st == ST_PROFILES) {
    if (k == K_LEFT && G.sel > 0) G.sel--; else if (k == K_RIGHT && G.sel < G.nprof - 1) G.sel++;
    else if (k == K_OK) pick_profile(); else if (k == K_BACK) finish(); /* keep the user signed in as */
    return; }
  if (G.st == ST_USERS) { /* the user row (btn = -1) and the buttons */
    if (G.btn < 0) {
      if (k == K_LEFT && G.sel > 0) G.sel--; else if (k == K_RIGHT && G.sel < G.npub - 1) G.sel++;
      else if (k == K_DOWN) G.btn = 0;
      else if (k == K_OK) { AioUser *u = &G.pub[G.sel]; snprintf(G.user, sizeof G.user, "%s", u->name);
        if (!u->needs[0]) { G.pass[0] = 0; G.step = 1; submit_pass(); } else { go(ST_PASS); G.step = 1; } }
      else if (k == K_BACK) go(ST_ADDR);
      return; }
    if (k == K_UP) { G.btn = -1; return; } }
  /* the button row */
  if (k == K_LEFT && G.btn > 0) G.btn--;
  else if (k == K_RIGHT && G.btn < nb - 1) G.btn++;
  else if (k == K_DOWN && buf) G.oskFocus = 1;
  else if (k == K_OK && G.btn >= 0 && G.btn < nb) press(lab[G.btn]);
  else if (k == K_BACK) { if (buf) G.oskFocus = 1; else if (G.st == ST_QC || G.st == ST_USERS) go(ST_ADDR); else screen_quit(); }
}
static void text(const char *t) {
  if (G.busy) return;
  if (G.st == ST_ADDR) text_append(G.addr, sizeof G.addr, t);
  else if (G.st == ST_PASS) text_append(G.step == 0 ? G.user : G.step == 1 ? G.pass : G.pin, G.step == 2 ? sizeof G.pin : sizeof G.user, t);
  else if (G.st == ST_SECRET) text_append(G.secretStep ? G.secretPin : G.secret, G.secretStep ? sizeof G.secretPin : sizeof G.secret, t);
}

/* ---------- drawing ---------- */
static void brand(void) { logo(SAFE_X, SAFE_Y + 10, 52, C_WHITE); tdraw("AIOStreams", SAFE_X + 68, SAFE_Y + 17, 30, 38, 1, C_WHITE); }
static void left_col(const char *h, const char *p, const char *const *steps, int ns) {
  float x = SAFE_X, y = 240;
  int n = text_draw_wrap(h, x, y, 64, 1, C_WHITE, 760, 3, 72); y += n * 72 + 24;
  n = text_draw_wrap(p, x, y, 26, 0, C_MUTED_HI, 760, 4, 38); y += n * 38 + 56;
  for (int i = 0; i < ns; i++, y += 80) {
    gfx_rrect(x, y, 52, 52, 26, RGBA(255, 255, 255, 26)); char d[4]; snprintf(d, sizeof d, "%d", i + 1);
    tdraw_c(d, x + 26, y + 10, 24, 32, 1, C_WHITE); text_draw_wrap(steps[i], x + 76, y + 7, 26, 0, C_FG, 680, 2, 38); }
}
static float field(float x, float y, float w, const char *label, const char *val, int secret, int on, const char *placeholder) {
  if (label) { tdraw(label, x, y, 22, 30, 0, C_MUTED); y += 38; }
  gfx_rrect(x, y, w, 72, 16, C_SUBTLE); gfx_rrect_outline(x, y, w, 72, 16, 2, on ? RGBA(255, 255, 255, 179) : C_LINE);
  char shown[300]; if (secret) { size_t n = strlen(val); if (n > 60) n = 60; for (size_t i = 0; i < n; i++) memcpy(shown + i * 3, "\xe2\x80\xa2", 3); shown[n * 3] = 0; }
  else snprintf(shown, sizeof shown, "%s", val);
  float tw = text_width(shown, 26, 0), avail = w - 48, sx = tw > avail ? avail - tw : 0; /* long addresses: the end stays in view */
  gfx_push_clip(x + 24, y, avail + 4, 72);
  if (shown[0]) tdraw(shown, x + 24 + sx, y + 17, 26, 38, 0, C_WHITE); else if (placeholder) tdraw(placeholder, x + 24, y + 17, 26, 38, 0, RGBA(255, 255, 255, 77));
  if (on && fmod(ui_time(), 1.0) < 0.55) gfx_rect(x + 24 + sx + tw + 2, y + 18, 3, 36, C_WHITE);
  gfx_pop_clip(); if (on) screen_redraw_after(250);
  return y + 72;
}
static void button_row(float cx, float y) {
  const char *lab[4]; int nb = buttons(lab); if (!nb) return;
  float w = 0; for (int i = 0; i < nb; i++) w += button_w(72, -1, lab[i]) + (i ? 24 : 0);
  float x = cx - w / 2;
  for (int i = 0; i < nb; i++) { int f = !G.oskFocus && G.btn == i && !G.busy; anim_fade(&G.btnF[i], f, 16);
    float bw = button(x, y, 72, -1, lab[i], i == 0 && G.st == ST_QC ? BTN_SUBTLE : BTN_OUTLINE, G.btnF[i]); hit_add(x, y, bw, 72, pt_btn, i, 0); x += bw + 24; }
}
static float card(float h) { float x = UI_W - SAFE_X - 880, y = 150; /* (the keyboard fits: 792 + 2 x 44) */
  gfx_shadow(x, y + 32, 880, h, 32, 80, RGBA(0, 0, 0, 204)); gfx_rrect(x, y, 880, h, 32, C_PAPER); gfx_rrect_outline(x, y, 880, h, 32, 2, C_LINE); return x; }
static void status_line(float cx, float y) {
  if (G.busy) { float w = text_width(G.busyMsg, 24, 0) + 44; spinner(cx - w / 2 + 14, y + 16, 12, C_WHITE); tdraw(G.busyMsg, cx - w / 2 + 44, y, 24, 32, 0, C_MUTED_HI); }
  else if (G.err[0]) tdraw_c(G.err, cx, y, 22, 30, 0, RGB(255, 140, 140));
}

static void draw_addr(void) {
  static const char *steps[] = { "Open the address you use for AIOStreams", "Type it here, like aio.example.com", "Then sign in with a code or your password" };
  left_col("Connect to your AIOStreams server", "This TV talks to your own AIOStreams server through its Jellyfin apps support. The address stays on this TV.", steps, 3);
  float x = card(860), cx = x + 440;
  tdraw_c("Add a server", cx, 214, 48, 56, 1, C_WHITE);
  tdraw_c("The address of your AIOStreams server", cx, 286, 26, 38, 0, C_MUTED);
  field(x + 44, 360, 792, NULL, G.addr, 0, G.oskFocus && !G.busy, "https://aiostreams.example.com");
  status_line(cx, 452);
  osk_draw(&G.osk, x + 44, 510, G.oskFocus && !G.busy, "Connect");
  tdraw_c(plat_text_input() ? "Type with your keyboard, Return connects" : "Back deletes  \xc2\xb7  Done connects", cx, 920, 22, 30, 0, C_MUTED);
}
static void draw_qc(void) {
  static const char *steps[] = { "Open AIOStreams on your phone or computer", "Go to Settings, then Quick Connect", "Enter the code shown here and approve" };
  left_col("Sign in on your TV without typing a password", "Quick Connect links this TV to your account from a device you are already signed in on.", steps, 3);
  float x = card(780), cx = x + 440;
  tdraw_c("Quick Connect", cx, 214, 48, 56, 1, C_WHITE);
  text_draw_wrap("Enter this code under Quick Connect in an app already signed in to this server.", x + 64, 286, 26, 0, C_MUTED, 752, 2, 38);
  float y = 400, bx = cx - (6 * 108 + 5 * 20 + 24) / 2;
  for (int i = 0; i < 6; i++) { float px = bx + i * 128 + (i >= 3 ? 24 : 0); char d[2] = { G.qc.code[i] ? G.qc.code[i] : ' ', 0 };
    gfx_rrect(px, y, 108, 140, 18, C_SUBTLE); gfx_rrect_outline(px, y, 108, 140, 18, 2, C_LINE);
    if (G.qc.code[0] && !G.qcExpired) tdraw_c(d, px + 54, y, 88, 140, 1, C_WHITE); }
  y = 576;
  if (G.busy) status_line(cx, y);
  else if (G.qcExpired) tdraw_c(G.err[0] ? G.err : "This code has expired.", cx, y, 24, 32, 0, RGB(255, 140, 140));
  else { const char *m = "Waiting for approval..."; float w = text_width(m, 24, 0) + 44; spinner(cx - w / 2 + 14, y + 16, 12, C_WHITE); tdraw(m, cx - w / 2 + 44, y, 24, 32, 0, C_MUTED_HI); }
  y = 636; gfx_rrect(x + 64, y, 752, 92, 18, C_SUBTLE); icon(IC_SERVER, x + 92, y + 28, 36, C_MUTED_HI);
  char host[256]; app_host(S.base, host, sizeof host);
  tdraw("Server", x + 148, y + 10, 22, 30, 0, C_MUTED); tdraw_fit(host, x + 148, y + 42, 24, 32, 1, C_WHITE, 460);
  icon(IC_CHECK, x + 660, y + 34, 24, C_GREEN); tdraw("Reachable", x + 690, y + 31, 22, 30, 0, C_GREEN);
  button_row(cx, 780 + 48);
  if (G.qcNext > 0 && !G.busy && !G.qcExpired && ui_time() >= G.qcNext) { G.qcNext = 0; start(J_QC_POLL, NULL, NULL); }
}
static void avatar(const char *name, const char *url, float x, float y, float d, float f) {
  gfx_push_xform(x + d / 2, y + d / 2, 1 + 0.08f * f, 0, 0); ring(x, y, d, d, d / 2, f);
  gfx_rrect(x, y, d, d, d / 2, RGB(54, 54, 54));
  if (!picture(url, x, y, d, d, d / 2, 1)) { char in[8] = { 0 }; size_t l = 1; while (name[l] && (name[l] & 0xc0) == 0x80) l++; memcpy(in, name, l < 7 ? l : 7); tdraw_c(in, x + d / 2, y + (d - 56) / 2, 48, 56, 1, C_WHITE); }
  gfx_pop_xform();
  tdraw_c(name, x + d / 2, y + d + 24 + 14 * f, 26, 38, f > 0.5f, f > 0.5f ? C_WHITE : C_FG);
}
static void draw_users(void) {
  float x = card(700), cx = x + 440;
  tdraw_c("Who is signing in?", cx, 214, 48, 56, 1, C_WHITE);
  int n = G.npub > 4 ? 4 : G.npub, first = G.sel >= 4 ? G.sel - 3 : 0; float d = 150, gap = 40, w = n * d + (n - 1) * gap;
  for (int i = 0; i < n; i++) { int u = first + i; anim_fade(&G.selF[i], G.btn < 0 && G.sel == u, 16);
    avatar(G.pub[u].name, G.pub[u].avatar, cx - w / 2 + i * (d + gap), 330, d, G.selF[i]); hit_add(cx - w / 2 + i * (d + gap), 330, d, d + 80, pt_user, u, 0); }
  status_line(cx, 590); button_row(cx, 690);
}
static void draw_pass(void) {
  static const char *steps[] = { "Use your configuration's name or UUID", "Then its password", "Profiles with a PIN ask for it next" };
  left_col("Sign in with your password", S.features & AIO_F_CONFIG_SIGNIN ? "AIOStreams signs you in with your configuration's UUID or alias and its password." : "Use your user name and password on this server.", steps, 3);
  float x = card(880), cx = x + 440, y = 200;
  tdraw_c("Sign in", cx, y, 48, 56, 1, C_WHITE); y += 80;
  const char *lab = G.step == 0 ? user_label() : G.step == 1 ? pass_label() : "PIN";
  if (G.step > 0) { char sum[300]; snprintf(sum, sizeof sum, "%s: %s", user_label(), G.user); tdraw_c(sum, cx, y, 24, 32, 0, C_MUTED_HI); }
  y += 40;
  y = field(x + 44, y, 792, lab, G.step == 0 ? G.user : G.step == 1 ? G.pass : G.pin, G.step > 0, G.oskFocus && !G.busy, NULL);
  status_line(cx, y + 14);
  osk_draw(&G.osk, x + 44, y + 64, G.oskFocus && !G.busy, G.step == 0 ? "Next" : "Sign in");
  button_row(cx, y + 64 + OSK_H + 30);
}
static void draw_profiles(void) {
  gfx_rect(0, 0, UI_W, UI_H, C_BG);
  tdraw_c("Who's watching?", UI_W / 2, 260, 64, 72, 1, C_WHITE);
  int n = G.nprof > 6 ? 6 : G.nprof, first = G.sel >= 6 ? G.sel - 5 : 0; float d = 200, gap = 56, w = n * d + (n - 1) * gap;
  for (int i = 0; i < n; i++) { int u = first + i; anim_fade(&G.selF[i], G.sel == u && !G.busy, 16);
    avatar(G.prof[u].name, G.prof[u].avatar, UI_W / 2 - w / 2 + i * (d + gap), 420, d, G.selF[i]); hit_add(UI_W / 2 - w / 2 + i * (d + gap), 420, d, d + 80, pt_user, u, 0);
    if (G.prof[u].needs[0]) tdraw_c(!strcmp(G.prof[u].needs, "pin") ? "PIN" : "Password", UI_W / 2 - w / 2 + i * (d + gap) + d / 2, 420 + d + 70, 20, 28, 0, C_MUTED); }
  status_line(UI_W / 2, 800);
}
static void draw_secret(void) {
  AioUser *u = &G.prof[G.sel];
  float x = card(820), cx = x + 440, y = 200; char t[200];
  snprintf(t, sizeof t, "%s", u->name); tdraw_c(t, cx, y, 48, 56, 1, C_WHITE); y += 120;
  y = field(x + 44, y, 792, G.secretStep ? "PIN" : "Password", G.secretStep ? G.secretPin : G.secret, 1, G.oskFocus && !G.busy, NULL);
  status_line(cx, y + 14);
  osk_draw(&G.osk, x + 44, y + 64, G.oskFocus && !G.busy, "Continue");
}
static void draw(void) {
  osk_sync();
  gfx_rrect_grad(0, 0, UI_W, UI_H, 0, RGB(22, 22, 22), C_BG, 1);
  if (G.st != ST_PROFILES) brand();
  switch (G.st) { case ST_ADDR: draw_addr(); break; case ST_QC: draw_qc(); break; case ST_USERS: draw_users(); break;
    case ST_PASS: draw_pass(); break; case ST_PROFILES: draw_profiles(); break; case ST_SECRET: draw_secret(); break; }
  overlays_draw();
}
const Screen signinScreen = { key, draw, enter, leave, text, NULL };
