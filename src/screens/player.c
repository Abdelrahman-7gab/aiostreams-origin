/* The player (mockup 5 and 6): the TV's media pipeline under a transparent window, an overlay with title,
   seek bar and times; resume, progress reports (start, every 10 s, pause/unpause, stop), the version fallback
   (FEATURES.md 4.9: reopen a started version once, then the next versions in order), the next-episode card
   (4.3: at 30 s before the end, 15 s countdown, binge group or first version, EnableNextEpisodeAutoPlay,
   "Are you still watching?" after 3 titles in a row with no input). */
#include "screens/app.h"
#include "core/video.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define LEAD_S 30          /* nextLead */
#define COUNTDOWN_S 15     /* nextCountdown */
#define STILL_WATCHING 3   /* stillWatching */
#define STALL_S 15         /* failover STALL_MS */
#define START_TIMEOUT_S 30 /* a version that never starts */
#define EARLY_END_S 30     /* EARLY_END_MS */

static int unattended; /* titles played on by themselves since the last key (next-episode.tsx unattendedTitles) */
static struct {
  int gen, debug; char debugUrl[2048];
  AioItem it; AioStreams st; int idx; char *failed; long long startMs;
  int started, reopened, lastState, ending; double loadAt, bufSince, lastReport, startPos;
  float ov; double ovUntil; double seekTarget, seekShowUntil;
  /* next episode: 0 not asked, 1 asking, 2 ready, 3 none */
  int nextState, nextIdx, card, cardHidden, cardBtn; AioItem next; AioStreams nextSt; double countLeft, countAt; float cardA, cardF[2];
  int still, stillBtn, err, errBtn; char errMsg[160]; float dlgF[3];
} P;

/* ---------- reports (fire and forget) ---------- */
typedef struct { int kind; AioPlayReport r; char ev[24]; } Rep;
static void rep_work(void *ud) { Rep *j = ud;
  if (j->kind == 0) aio_report_start(&S, &j->r); else if (j->kind == 1) aio_report_progress(&S, &j->r, j->ev); else aio_report_stop(&S, &j->r); }
static void rep_done(void *ud) { free(ud); }
static void report(int kind, const char *ev, double posS) {
  if (P.debug || P.idx < 0 || P.idx >= P.st.count) return;
  Rep *j = calloc(1, sizeof *j); j->kind = kind; if (ev) snprintf(j->ev, sizeof j->ev, "%s", ev);
  AioSource *s = &P.st.sources[P.idx];
  snprintf(j->r.item_id, sizeof j->r.item_id, "%s", P.it.id); snprintf(j->r.source_id, sizeof j->r.source_id, "%s", s->id ? s->id : "");
  snprintf(j->r.play_session_id, sizeof j->r.play_session_id, "%s", P.st.play_session_id);
  double d = video_duration(); j->r.position_ms = (long long)(posS * 1000);
  j->r.runtime_ms = d > 0 ? (long long)(d * 1000) : P.it.runtime_ticks / AIO_TICKS_PER_MS;
  j->r.paused = video_state() == VID_PAUSED; j->r.audio_index = j->r.subtitle_index = AIO_TRACK_UNSET;
  net_job(rep_work, rep_done, j); P.lastReport = ui_time();
}

/* ---------- versions ---------- */
static void start_version(int i, double posS, int reopen) {
  P.idx = i; P.started = 0; P.reopened = reopen; P.loadAt = ui_time(); P.bufSince = 0; P.startPos = posS; P.lastState = VID_LOADING; P.ending = 0;
  char url[4096]; AioSource *s = &P.st.sources[i];
  if (aio_play_url(&S, P.it.id, s, url, sizeof url)) { P.loadAt = -1000; return; } /* (failed at once: the next tick moves on) */
  fprintf(stderr, "[player] version %d/%d (%s, %s%s) from %.0f s%s\n", i + 1, P.st.count, s->addon ? s->addon : "?", s->resolution ? s->resolution : "?",
          s->cached == 1 ? ", cached" : "", posS, reopen ? ", reopened" : "");
  video_load(url);
}
static void leave_player(void);
static void fail(const char *why) {
  double pos = video_time();
  fprintf(stderr, "[player] version %d failed: %s\n", P.idx + 1, why);
  if (P.debug) { P.err = 1; snprintf(P.errMsg, sizeof P.errMsg, "%s", why); video_unload(); return; }
  if (P.started && !P.reopened) { report(2, NULL, pos); toast("Reconnecting..."); start_version(P.idx, pos, 1); return; } /* a started version: once more where it was */
  if (P.started) report(2, NULL, pos);
  P.failed[P.idx] = 1;
  for (int k = 1; k < P.st.count; k++) { int j = (P.idx + k) % P.st.count;
    if (P.failed[j] || P.st.sources[j].placeholder) continue;
    toast("That version didn't play. Trying the next one");
    start_version(j, P.started ? pos : P.startMs / 1000.0, 0); return; }
  video_unload(); P.err = 1; P.errBtn = 0; snprintf(P.errMsg, sizeof P.errMsg, "%s", why);
}

/* ---------- the next episode ---------- */
typedef struct { int gen, found, idx; AioItem cur, next; AioStreams st; char group[160]; } NJob;
static void next_work(void *ud) {
  NJob *j = ud; AioErr e;
  if (aio_next_episode(&S, &j->cur, &j->next, &j->found, &e) || !j->found) { j->found = 0; return; }
  if (aio_streams(&S, j->next.id, 0, &j->st, &e)) { j->found = 0; return; }
  /* Ported from Viren070/AIOStreams packages/web/src/features/player/next-episode.tsx (carryOn), nextFallbackFirst on */
  j->idx = -1; int n = 0, first = -1;
  for (int i = 0; i < j->st.count; i++) { AioSource *s = &j->st.sources[i]; if (s->placeholder) continue; n++; if (first < 0) first = i;
    if (j->idx < 0 && j->group[0] && s->binge_group && !strcmp(s->binge_group, j->group)) j->idx = i; }
  if (j->idx < 0) j->idx = first;
  (void)n;
}
static void next_done(void *ud) {
  NJob *j = ud; aio_item_free(&j->cur);
  if (j->gen != P.gen) { aio_item_free(&j->next); aio_streams_free(&j->st); free(j); return; }
  if (!j->found) { P.nextState = 3; fprintf(stderr, "[player] no next episode\n"); }
  else { P.nextState = 2; aio_item_free(&P.next); aio_streams_free(&P.nextSt); P.next = j->next; P.nextSt = j->st; P.nextIdx = j->idx;
    char c[24]; fprintf(stderr, "[player] next episode %s ready, version %d/%d%s\n", ep_code(&P.next, c, sizeof c), j->idx + 1, P.nextSt.count, j->group[0] ? " (binge group asked)" : ""); }
  free(j); screen_redraw();
}
static void next_fetch(void) {
  P.nextState = 1; NJob *j = calloc(1, sizeof *j); j->gen = P.gen; item_copy(&j->cur, &P.it);
  AioSource *s = P.idx >= 0 && P.idx < P.st.count ? &P.st.sources[P.idx] : NULL;
  if (s && s->binge_group) snprintf(j->group, sizeof j->group, "%s", s->binge_group);
  net_job(next_work, next_done, j);
}
static void open_item(const AioItem *it, AioStreams *st, int idx, long long startMs);
static void play_next(int automatic) {
  if (P.nextState != 2) return;
  if (automatic && unattended + 1 >= STILL_WATCHING) { video_pause(); P.still = 1; P.stillBtn = 0; P.card = 0; fprintf(stderr, "[player] are you still watching?\n"); return; }
  unattended = automatic ? unattended + 1 : 0;
  double d = video_duration(); report(2, NULL, d > 0 && video_time() >= d - LEAD_S - 1 ? d : video_time()); /* moving on from past the prompt counts as watched */
  video_unload(); app_watch_changed++;
  AioItem next = P.next; AioStreams st = P.nextSt; int idx = P.nextIdx; memset(&P.next, 0, sizeof P.next); memset(&P.nextSt, 0, sizeof P.nextSt);
  if (idx < 0) { /* nothing to carry on with: the next episode's version list */
    AioItem keep = next; screen_pop(); play_item(&keep, resume_ms(&keep), 0, 1); aio_item_free(&keep); aio_streams_free(&st); return; }
  open_item(&next, &st, idx, resume_ms(&next)); aio_item_free(&next);
}

/* ---------- open, leave ---------- */
static void reset_state(void) {
  P.gen++; P.ov = 0; P.ovUntil = 0; P.seekTarget = -1; P.seekShowUntil = 0; P.nextState = 0; P.card = P.cardHidden = 0; P.cardA = 0;
  P.still = P.err = 0; aio_item_free(&P.next); aio_streams_free(&P.nextSt);
}
static void open_item(const AioItem *it, AioStreams *st, int idx, long long startMs) {
  reset_state(); P.debug = 0;
  aio_item_free(&P.it); item_copy(&P.it, it); /* (it is never P.it itself) */
  aio_streams_free(&P.st); P.st = *st; memset(st, 0, sizeof *st);
  free(P.failed); P.failed = calloc((size_t)P.st.count + 1, 1); P.startMs = startMs;
  start_version(idx, startMs / 1000.0, 0);
}
void player_open(const AioItem *it, AioStreams *st, int idx, long long startMs) {
  unattended = 0; img_trim(); /* (the posters go: the decoder wants the RAM) */
  open_item(it, st, idx, startMs);
  screen_replace(&playerScreen);
}
void player_open_url(const char *url) {
  reset_state(); P.debug = 1; aio_item_free(&P.it); aio_streams_free(&P.st); P.idx = -1; snprintf(P.debugUrl, sizeof P.debugUrl, "%s", url);
  fprintf(stderr, "[player] debug playback\n"); video_load(url); P.loadAt = ui_time(); P.started = 0;
  screen_replace(&playerScreen);
}
static void leave_player(void) {
  if (P.started && !P.err) report(2, NULL, video_time());
  video_unload(); app_watch_changed++; P.gen++;
  screen_pop();
}

/* ---------- the clock of the player: states, reports, the prompt ---------- */
static void tick(void) {
  VidState s = video_state(); double now = ui_time(), t = video_time(), d = video_duration();
  if (P.err || P.still) return;
  if (!P.started) {
    if (s == VID_PLAYING || s == VID_PAUSED) { P.started = 1;
      if (P.startPos > 5 && (d <= 0 || P.startPos < d - 5)) video_seek(P.startPos);
      if (!P.debug) { memset(P.failed, 0, (size_t)P.st.count); report(0, NULL, P.startPos);
        if ((S.features & AIO_F_VERSIONS) || !S.is_aiostreams) { aio_remember_version(&S, P.it.id, &P.st.sources[P.idx]); app_save_session(); } }
      fprintf(stderr, "[player] playing (%.0f s long)\n", d); }
    else if (s == VID_ERROR) fail(video_error()[0] ? video_error() : "The TV could not play it");
    else if (now - P.loadAt > START_TIMEOUT_S) fail("It did not start");
    P.lastState = s; return; }
  if (s == VID_ERROR) { fail(video_error()[0] ? video_error() : "Playback error"); return; }
  if (s == VID_BUFFERING) { if (!P.bufSince) P.bufSince = now; else if (now - P.bufSince > STALL_S) { P.bufSince = 0; fail("It stalled"); return; } } else P.bufSince = 0;
  if (s == VID_ENDED && !P.ending) { P.ending = 1;
    if (d > 0 && t < d - EARLY_END_S) { fail("It ended early"); return; }
    if (!P.debug && P.nextState == 2 && PREFS.next_episode_autoplay && P.nextIdx >= -1 && !P.cardHidden) { play_next(1); return; } /* playOn */
    if (!P.debug && P.nextState == 2 && P.card) return; /* the card waits for its button */
    leave_player(); return; }
  if (P.lastState == VID_PLAYING && s == VID_PAUSED) report(1, "Pause", t);
  else if (P.lastState == VID_PAUSED && s == VID_PLAYING) report(1, "Unpause", t);
  else if ((s == VID_PLAYING || s == VID_PAUSED) && now - P.lastReport >= 10) report(1, "TimeUpdate", t);
  P.lastState = s;
  /* next episode (episodes of at least 40 s) */
  int ep = P.it.type && !strcmp(P.it.type, "Episode");
  if (P.debug || !ep || d < 40) return;
  double promptAt = d - LEAD_S;
  if (P.nextState == 0 && t >= promptAt - 120) next_fetch();
  if (t < promptAt - 1) { P.card = 0; P.cardHidden = 0; } /* seeking back re-arms it */
  else if (!P.card && !P.cardHidden && P.nextState == 2) { P.card = 1; P.cardBtn = 0; P.ov = 0; P.ovUntil = 0;
    P.countLeft = PREFS.next_episode_autoplay ? COUNTDOWN_S : -1; P.countAt = now; fprintf(stderr, "[player] next-episode card\n"); }
  if (P.card && P.countLeft >= 0) {
    if (s == VID_PLAYING) P.countLeft -= now - P.countAt; P.countAt = now;
    if (P.countLeft <= 0) play_next(1); }
}

/* ---------- keys ---------- */
static void show_overlay(void) { P.ovUntil = ui_time() + 4; screen_redraw(); }
static void seek_by(double ds) {
  double d = video_duration(); if (d <= 0) return;
  double base = P.seekTarget >= 0 && ui_time() < P.seekShowUntil ? P.seekTarget : video_time();
  P.seekTarget = base + ds; if (P.seekTarget < 0) P.seekTarget = 0; if (P.seekTarget > d - 1) P.seekTarget = d - 1;
  video_seek(P.seekTarget); P.seekShowUntil = ui_time() + 1.5; show_overlay();
}
static void toggle_pause(void) { if (video_state() == VID_PAUSED) video_play(); else video_pause(); show_overlay(); }
static void key(int k) {
  unattended = 0;
  if (P.still) {
    if (k == K_LEFT) P.stillBtn = 0; else if (k == K_RIGHT) P.stillBtn = 1;
    else if (k == K_OK && P.stillBtn == 0) { P.still = 0; play_next(0); }
    else if (k == K_OK || k == K_BACK) { P.still = 0; leave_player(); }
    return; }
  if (P.err) {
    int nb = P.debug ? 1 : 3;
    if (k == K_LEFT && P.errBtn > 0) P.errBtn--; else if (k == K_RIGHT && P.errBtn < nb - 1) P.errBtn++;
    else if (k == K_BACK || (k == K_OK && P.errBtn == nb - 1)) { P.err = 0; leave_player(); }
    else if (k == K_OK && P.errBtn == 0) { P.err = 0; memset(P.failed, 0, (size_t)P.st.count); int f = 0; while (f < P.st.count - 1 && P.st.sources[f].placeholder) f++; start_version(f, P.startMs / 1000.0, 0); }
    else if (k == K_OK && P.errBtn == 1) { AioItem it; item_copy(&it, &P.it); long long ms = P.startMs; P.err = 0; leave_player(); play_item(&it, ms, 0, 1); aio_item_free(&it); }
    return; }
  if (P.card) {
    if (k == K_LEFT) { P.cardBtn = 0; return; } if (k == K_RIGHT) { P.cardBtn = 1; return; }
    if (k == K_BACK || (k == K_OK && P.cardBtn == 1)) { P.card = 0; P.cardHidden = 1; return; }
    if (k == K_OK) { play_next(0); return; } }
  switch (k) {
    case K_OK: if (P.ov > 0.5f) toggle_pause(); else show_overlay(); break;
    case K_LEFT: case K_REW: seek_by(-10); break;
    case K_RIGHT: case K_FF: seek_by(10); break;
    case K_UP: case K_DOWN: case K_INFO: show_overlay(); break;
    case K_PLAY: video_play(); show_overlay(); break;
    case K_PAUSE: video_pause(); show_overlay(); break;
    case K_PLAYPAUSE: toggle_pause(); break;
    case K_STOP: leave_player(); break;
    case K_BACK: if (P.ov > 0.5f) { P.ovUntil = 0; } else leave_player(); break;
    default: if (k >= K_0 && k <= K_9 && video_duration() > 0) { P.seekTarget = -1; seek_by(video_duration() * (k - K_0) / 10 - video_time()); } }
}

/* ---------- drawing ---------- */
/* the pointer (ui/hit.h): a click anywhere is OK; the dialogs' and the card's buttons focus when pointed at */
static void pt_none(int a, int b) {}
static void pt_dlg(int i, int b) { if (P.still) P.stillBtn = i; else if (P.err) P.errBtn = i; }
static void pt_card(int i, int b) { P.cardBtn = i; }
static void dialog(const char *title, const char *sub, const char **lab, int nb, int focus) {
  gfx_rect(0, 0, UI_W, UI_H, RGBA(0, 0, 0, 191));
  float w = 900, h = 340, x = (UI_W - w) / 2, y = (UI_H - h) / 2;
  gfx_shadow(x, y + 32, w, h, 32, 80, RGBA(0, 0, 0, 204)); gfx_rrect(x, y, w, h, 32, C_PAPER); gfx_rrect_outline(x, y, w, h, 32, 2, C_LINE);
  tdraw_c(title, UI_W / 2, y + 60, 48, 56, 1, C_WHITE); if (sub) { char s[160]; snprintf(s, sizeof s, "%s", sub); text_draw_fit(s, x + 60, y + 132, 24, 0, C_MUTED, w - 120); }
  float bw = 0; for (int i = 0; i < nb; i++) bw += button_w(72, -1, lab[i]) + (i ? 24 : 0);
  float bx = UI_W / 2 - bw / 2;
  for (int i = 0; i < nb; i++) { anim_fade(&P.dlgF[i], focus == i, 16); float w = button(bx, y + 220, 72, -1, lab[i], i == 0 ? BTN_WHITE : BTN_OUTLINE, P.dlgF[i]); hit_add(bx, y + 220, w, 72, pt_dlg, i, 0); bx += w + 24; }
}
static void title_of(const AioItem *it, char *t, size_t tn, char *sub, size_t sn) {
  char c[24]; int ep = it->type && !strcmp(it->type, "Episode");
  snprintf(t, tn, "%s", ep && it->series_name ? it->series_name : it->name ? it->name : "");
  if (ep) snprintf(sub, sn, "%s \xc2\xb7 %s", ep_code(it, c, sizeof c), it->name ? it->name : ""); else if (it->year > 0) snprintf(sub, sn, "%d", it->year); else sub[0] = 0;
}
static void overlay(double t, double d) {
  float a = P.ov; gfx_push_opacity(a);
  gfx_rrect_grad(0, 0, UI_W, 300, 0, RGBA(0, 0, 0, 204), RGBA(0, 0, 0, 0), 1);
  gfx_rrect_grad(0, UI_H - 480, UI_W, 480, 0, RGBA(0, 0, 0, 0), RGBA(0, 0, 0, 230), 1);
  char tt[300], sub[300], b[80], e[40];
  if (P.debug) { snprintf(tt, sizeof tt, "Test playback"); sub[0] = 0; } else title_of(&P.it, tt, sizeof tt, sub, sizeof sub);
  tdraw_fit(tt, SAFE_X, SAFE_Y, 48, 56, 1, C_WHITE, 1100); if (sub[0]) tdraw_fit(sub, SAFE_X, SAFE_Y + 60, 26, 38, 0, C_FG, 1100);
  time_t now = time(NULL); struct tm tm; localtime_r(&now, &tm); strftime(b, sizeof b, "%H:%M", &tm);
  if (d > 0) { time_t end = now + (time_t)(d - t); struct tm te; localtime_r(&end, &te); strftime(e, sizeof e, "%H:%M", &te); size_t l = strlen(b); snprintf(b + l, sizeof b - l, " \xc2\xb7 ends %s", e); }
  float cx = UI_W - SAFE_X;
  if (!P.debug && P.idx >= 0 && P.st.sources[P.idx].resolution) { const char *r = P.st.sources[P.idx].resolution; const char *lab = !strcmp(r, "2160p") ? "4K" : r;
    float w = text_width(lab, 20, 1) + 24; cx -= w; chip(cx, SAFE_Y + 10, lab, 1); cx -= 24; }
  tdraw(b, cx - text_width(b, 24, 1), SAFE_Y + 12, 24, 32, 1, C_MUTED_HI);
  /* seek bar */
  float sx = SAFE_X, sw = UI_W - 2 * SAFE_X, sy = UI_H - 196 - 10;
  double shown = P.seekTarget >= 0 && (ui_time() < P.seekShowUntil || video_settling()) ? P.seekTarget : t;
  float fp = d > 0 ? (float)(shown / d) : 0, fb = d > 0 ? (float)(video_buffered_end() / d) : 0;
  gfx_rrect(sx, sy, sw, 10, 5, RGBA(255, 255, 255, 51));
  if (fb > 0) gfx_rrect(sx, sy, sw * (fb > 1 ? 1 : fb), 10, 5, RGBA(255, 255, 255, 77));
  if (fp > 0) gfx_rrect(sx, sy, sw * fp, 10, 5, C_WHITE);
  gfx_shadow(sx + sw * fp - 14, sy - 9 + 2, 28, 28, 14, 8, RGBA(0, 0, 0, 153)); gfx_rrect(sx + sw * fp - 14, sy - 9, 28, 28, 14, C_WHITE);
  fmt_time(b, sizeof b, shown); tdraw(b, sx, sy + 30, 24, 32, 1, C_WHITE);
  if (d > 0) { char l[32], du[32]; fmt_time(l, sizeof l, d - shown); fmt_time(du, sizeof du, d); snprintf(b, sizeof b, "-%s \xc2\xb7 %s", l, du); tdraw(b, sx + sw - text_width(b, 24, 0), sy + 30, 24, 32, 0, C_MUTED_HI); }
  /* controls: back 10, play/pause (OK), forward 10 */
  float by = UI_H - SAFE_Y - 96, mid = UI_W / 2;
  icon(IC_BACK10, mid - 48 - 32 - 80 + 20, by + 28, 40, C_WHITE); tdraw_c("10", mid - 48 - 32 - 40, by + 58, 14, 18, 1, C_WHITE);
  icon(IC_FWD10, mid + 48 + 32 + 20, by + 28, 40, C_WHITE); tdraw_c("10", mid + 48 + 32 + 40, by + 58, 14, 18, 1, C_WHITE);
  gfx_rrect(mid - 48, by, 96, 96, 48, C_WHITE);
  icon(video_state() == VID_PAUSED ? IC_PLAY : IC_PAUSE, mid - 24, by + 24, 48, C_BLACK);
  gfx_pop_opacity();
}
static void arc_ring(float cx, float cy, float r, float frac, uint32_t track, uint32_t fill) { /* (dots along the circle: no arc mesh needed) */
  int n = 72; for (int i = 0; i < n; i++) { float a = -1.5708f + i * 6.2832f / n; int on = (float)i / n < frac;
    gfx_rrect(cx + r * cosf(a) - 3, cy + r * sinf(a) - 3, 6, 6, 3, on ? fill : track); }
}
static void next_card(void) {
  anim_fade(&P.cardA, P.card ? 1 : 0, 10); float a = P.cardA; if (a < 0.01f) return;
  gfx_push_opacity(a);
  gfx_rrect_grad(UI_W * 0.45f, 0, UI_W * 0.55f, UI_H, 0, RGBA(0, 0, 0, 0), RGBA(0, 0, 0, 217), 0);
  float w = 680, x = UI_W - SAFE_X - w + 60 * (1 - a), h = 382 + 290, y = UI_H - 120 - h; char u[1200], b[200], c[24];
  gfx_shadow(x, y + 40, w, h, 24, 80, RGBA(0, 0, 0, 230)); gfx_rrect(x, y, w, h, 24, C_PAPER);
  gfx_push_clip(x, y, w, 382); gfx_rrect(x, y, w, 382 + 24, 24, C_SURFACE);
  if (aio_landscape_url(&S, &P.next, 800, u, sizeof u)) picture(u, x, y, w, 382 + 24, 24, 1);
  gfx_pop_clip(); gfx_rrect_outline(x, y, w, h, 24, 2, C_LINE);
  float px = x + 36, py = y + 382 + 32;
  snprintf(b, sizeof b, "UP NEXT \xc2\xb7 %s", ep_code(&P.next, c, sizeof c)); tdraw(b, px, py, 20, 28, 1, C_MUTED);
  tdraw_fit(P.next.name ? P.next.name : "", px, py + 36, 36, 44, 1, C_WHITE, w - 72);
  char rt[40] = ""; if (P.next.runtime_ticks) fmt_runtime(rt, sizeof rt, P.next.runtime_ticks);
  AioSource *s = P.nextIdx >= 0 && P.nextIdx < P.nextSt.count ? &P.nextSt.sources[P.nextIdx] : NULL;
  snprintf(b, sizeof b, "%s%s%s%s", rt, s ? " \xc2\xb7 " : "", s && s->resolution ? s->resolution : "", s ? (s->cached == 1 ? " cached version ready" : " version ready") : "");
  tdraw_fit(b, px, py + 86, 22, 30, 0, C_FG, w - 72);
  float by = py + 148; anim_fade(&P.cardF[0], P.cardBtn == 0, 16); anim_fade(&P.cardF[1], P.cardBtn == 1, 16);
  if (P.countLeft >= 0) { /* the white Play button with the countdown ring in it */
    const char *lab = "Play next episode"; float bw = 10 + 72 + 16 + text_width(lab, 28, 1) + 44;
    gfx_push_xform(px + bw / 2, by + 44, 1 + 0.06f * P.cardF[0], 0, 0); ring(px, by, bw, 88, 44, P.cardF[0]);
    gfx_rrect(px, by, bw, 88, 44, C_WHITE);
    arc_ring(px + 10 + 36, by + 44, 30, (float)(P.countLeft / COUNTDOWN_S), RGBA(0, 0, 0, 31), C_BLACK);
    snprintf(b, sizeof b, "%d", (int)ceil(P.countLeft)); tdraw_c(b, px + 46, by + 26, 26, 36, 1, C_BLACK);
    tdraw(lab, px + 98, by + 26, 28, 36, 1, C_BLACK); gfx_pop_xform(); hit_add(px, by, bw, 88, pt_card, 0, 0); px += bw + 20; }
  else { float bw = button(px, by, 88, IC_PLAY, "Play now", BTN_WHITE, P.cardF[0]); hit_add(px, by, bw, 88, pt_card, 0, 0); px += bw + 20; }
  if (P.card) hit_add(px, by + 8, button(px, by + 8, 72, -1, "Watch credits", BTN_OUTLINE, P.cardF[1]), 72, pt_card, 1, 0); else button(px, by + 8, 72, -1, "Watch credits", BTN_OUTLINE, P.cardF[1]);
  gfx_pop_opacity();
}
static void draw(void) {
  tick();
  if (screen_top() != &playerScreen) return; /* (tick left the player) */
  VidState s = video_state(); double t = P.started ? video_time() : P.startPos, d = video_duration();
  hit_add(0, 0, UI_W, UI_H, pt_none, 0, 0);
  if (!video_live() || s == VID_IDLE) gfx_rect(0, 0, UI_W, UI_H, C_BLACK); /* nothing on the video plane yet */
  int busy = !P.err && (!P.started || s == VID_BUFFERING || s == VID_LOADING || video_settling());
  int want = !P.card && !P.still && !P.err && (ui_time() < P.ovUntil || s == VID_PAUSED || !P.started);
  anim_fade(&P.ov, want ? 1 : 0, 10);
  if (P.ov > 0.01f) overlay(t, d);
  if (busy) spinner(UI_W / 2, UI_H / 2, 36, C_WHITE);
  if (!P.debug) next_card();
  if (P.still) { const char *lab[2] = { "Continue watching", "Stop" }; dialog("Are you still watching?", NULL, lab, 2, P.stillBtn); }
  if (P.err) { const char *lab3[3] = { "Try again", "Choose a version", "Back" }, *lab1[1] = { "Back" };
    dialog("This title didn't play", P.errMsg, P.debug ? lab1 : lab3, P.debug ? 1 : 3, P.errBtn); }
  overlays_draw();
  screen_redraw_after(P.ov > 0.01f || P.card ? 100 : 250); /* the clock, the seek bar, the TV's states */
}
const Screen playerScreen = { key, draw, NULL, NULL, NULL, NULL };
