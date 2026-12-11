/* See aioprefs.h. One job at a time; the store is touched only on the drawing thread (in done). */
#include "core/aioprefs.h"
#include "core/aioaddon.h"
#include "core/app.h"
#include "core/store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the local keys kept in step, in this order: S plain keys first, then skipIntro (S, mapped), then the J ones */
typedef struct { const char *k, *sk, *sd; int b; } Key; /* store key, server key, the server's default (server form), a switch */
static const Key KS[] = {
  { "autoPlayFirst", "autoPlayFirst", "0", 1 }, { "preloadVersions", "preloadVersions", "0", 1 },
  { "nextFallbackFirst", "nextFallbackFirst", "1", 1 }, { "nextPrompt", "nextPrompt", "credits", 0 },
  { "nextLead", "nextLead", "30", 0 }, { "nextCountdown", "nextCountdown", "15", 0 },
  { "stillWatching", "stillWatching", "3", 0 }, { "segmentOutro", "segmentOutro", "ask", 0 } };
#define NS ((int)(sizeof KS / sizeof KS[0]))
enum { K_SKIP = NS, K_BINGE, K_AUDIO, K_SUBLANG, K_SUBMODE, NK };
static const char *key_of(int i) { return i < NS ? KS[i].k : i == K_SKIP ? "skipIntro" : i == K_BINGE ? "bingeWatch" : i == K_AUDIO ? "defaultAudioTrack" : i == K_SUBLANG ? "subsLang" : "subsMode"; }
static const char *def_of(int i) { return i < NS ? (KS[i].b ? (strcmp(KS[i].sd, "1") ? "false" : "true") : KS[i].sd) : i == K_SKIP ? "auto" : i == K_BINGE ? "true" : i == K_AUDIO ? "orig" : i == K_SUBLANG ? "eng" : "all"; } /* (the app's own defaults, as settings.c has them) */
#define SMASK ((1u << NS) - 1 | 1u << K_SKIP)

static char synced[NK][64], pulledFor[64]; static int busy; static unsigned seen; static double dueAt, retryAt;

typedef struct { AioSession s; int pull, rc, nP, prOk; AioPair *P; AioPrefs pr; unsigned dirty; char want[NK][64]; char uid[64]; } Job;

static const char *skip_to_server(const char *v) { return !strcmp(v, "off") ? "none" : !strcmp(v, "show") ? "ask" : "skip"; }
static const char *skip_from_server(const char *v) { return !strcmp(v, "none") ? "off" : !strcmp(v, "ask") ? "show" : "auto"; }
static const char *pair(const AioPair *p, int n, const char *k) { for (int i = 0; i < n; i++) if (p[i].key && !strcmp(p[i].key, k)) return p[i].value; return NULL; }

static void work(void *ud) {
  Job *j = ud; AioErr e;
  if (j->pull) { j->rc = aio_custom_prefs_get(&j->s, "aiostreams-web", &j->P, &j->nP, &e); j->prOk = aio_prefs_get(&j->s, &j->pr, NULL) == AIO_OK; return; }
  j->rc = AIO_OK;
  if (j->dirty & SMASK) { /* the whole document goes back: get, change ours, set (the web app's way) */
    AioPair *p = NULL; int n = 0; j->rc = aio_custom_prefs_get(&j->s, "aiostreams-web", &p, &n, &e);
    if (!j->rc) {
      AioPair *q = calloc((size_t)n + NS + 4, sizeof *q); int m = 0; for (int i = 0; i < n; i++) q[m++] = p[i];
      #define PUT(KEY, VAL, DEF) do { const char *v_ = (VAL); int at_ = -1; for (int i_ = 0; i_ < m; i_++) if (!strcmp(q[i_].key, KEY)) at_ = i_; \
        if (at_ < 0) { at_ = m++; q[at_].key = (char *)(KEY); } q[at_].value = !strcmp(v_, DEF) ? NULL : (char *)v_; } while (0) /* (a default is left out) */
      for (int i = 0; i < NS; i++) if (j->dirty & 1u << i) PUT(KS[i].sk, KS[i].b ? (strcmp(j->want[i], "false") ? "1" : "0") : j->want[i], KS[i].sd);
      if (j->dirty & 1u << K_SKIP) { PUT("segmentIntro", skip_to_server(j->want[K_SKIP]), "ask"); PUT("segmentRecap", skip_to_server(j->want[K_SKIP]), "ask"); }
      PUT("saved", "1", "");
      #undef PUT
      j->rc = aio_custom_prefs_set(&j->s, "aiostreams-web", q, m, &e); free(q); }
    aio_pairs_free(p, n); }
  if (j->dirty & 1u << K_BINGE) j->rc |= aio_prefs_set_bool(&j->s, "EnableNextEpisodeAutoPlay", strcmp(j->want[K_BINGE], "false") != 0, NULL);
  if (j->dirty & 1u << K_AUDIO) j->rc |= aio_prefs_set_string(&j->s, "AudioLanguagePreference", !strcmp(j->want[K_AUDIO], "orig") ? "OriginalLanguage" : j->want[K_AUDIO], NULL);
  if (j->dirty & (1u << K_SUBLANG | 1u << K_SUBMODE)) {
    if (!j->want[K_SUBLANG][0]) j->rc |= aio_prefs_set_string(&j->s, "SubtitleMode", "None", NULL);
    else { j->rc |= aio_prefs_set_string(&j->s, "SubtitleLanguagePreference", j->want[K_SUBLANG], NULL);
      j->rc |= aio_prefs_set_string(&j->s, "SubtitleMode", !strcmp(j->want[K_SUBMODE], "forced") ? "OnlyForced" : "Default", NULL); } }
}

static void set_local(int i, const char *v) { if (strcmp(store_get(key_of(i), def_of(i)), v)) store_set(key_of(i), v); if (i == K_BINGE) store_set("enableNextVideo", v); }
static void done(void *ud) {
  Job *j = ud; busy = 0;
  if (strcmp(j->uid, AIO.user_id)) goto out; /* signed out or switched meanwhile: dropped */
  if (j->pull) { int n = 0;
    if (!j->rc) { for (int i = 0; i < NS; i++) { const char *v = pair(j->P, j->nP, KS[i].sk); if (!v) continue; set_local(i, KS[i].b ? (!strcmp(v, "1") || !strcmp(v, "true") ? "true" : "false") : v); n++; }
      { const char *v = pair(j->P, j->nP, "segmentIntro"); if (v) { set_local(K_SKIP, skip_from_server(v)); n++; } } }
    if (j->prOk) { set_local(K_BINGE, j->pr.next_episode_autoplay ? "true" : "false"); n++;
      if (j->pr.audio_language[0]) { set_local(K_AUDIO, !strcmp(j->pr.audio_language, "OriginalLanguage") ? "orig" : j->pr.audio_language); n++; }
      if (!strcmp(j->pr.subtitle_mode, "None")) set_local(K_SUBLANG, ""); else if (j->pr.subtitle_language[0]) set_local(K_SUBLANG, j->pr.subtitle_language);
      if (j->pr.subtitle_mode[0]) set_local(K_SUBMODE, !strcmp(j->pr.subtitle_mode, "OnlyForced") ? "forced" : "all"); }
    for (int i = 0; i < NK; i++) snprintf(synced[i], sizeof synced[i], "%s", store_get(key_of(i), def_of(i))); /* what is here now is in step: only later changes go back */
    snprintf(pulledFor, sizeof pulledFor, "%s", j->uid); seen = 0;
    fprintf(stderr, "[aioprefs] pulled %d settings%s%s\n", n, j->rc ? " (no app settings on the server)" : "", j->prOk ? "" : " (no user configuration)"); }
  else if (j->rc) { retryAt = app_now() + 30; fprintf(stderr, "[aioprefs] push failed, again in 30 s\n"); }
  else { for (int i = 0; i < NK; i++) if (j->dirty & 1u << i) snprintf(synced[i], sizeof synced[i], "%s", j->want[i]); fprintf(stderr, "[aioprefs] pushed (mask 0x%x)\n", j->dirty); }
out:
  aio_pairs_free(j->P, j->nP); memset(&j->s, 0, sizeof j->s); free(j);
}

static void start(int pull, unsigned dirty) {
  Job *j = calloc(1, sizeof *j); j->s = AIO; j->pull = pull; j->dirty = dirty; snprintf(j->uid, sizeof j->uid, "%s", AIO.user_id);
  for (int i = 0; i < NK; i++) snprintf(j->want[i], sizeof j->want[i], "%s", store_get(key_of(i), def_of(i)));
  busy = 1; aio_bg(work, done, j);
}
void aioprefs_pull(void) { pulledFor[0] = 0; }
void aioprefs_tick(void) {
  if (busy || !aio_signed_in(&AIO) || getenv("SB_SKIP_LOGIN")) return;
  if (strcmp(pulledFor, AIO.user_id)) { start(1, 0); return; }
  if (app_now() < retryAt) return;
  unsigned s = store_serial(); if (s == seen && !dueAt) return; seen = s;
  unsigned dirty = 0; for (int i = 0; i < NK; i++) if (strcmp(store_get(key_of(i), def_of(i)), synced[i])) dirty |= 1u << i;
  if (!dirty) { dueAt = 0; return; }
  if (!dueAt) { dueAt = app_now() + 1; return; } /* a moment after the last change (a value flicked through) */
  if (app_now() < dueAt) return;
  dueAt = 0; start(0, dirty);
}
