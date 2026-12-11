/* See aioaddon.h. The session store and the background helper; the addon translator lands here in phase 1. */
#include "core/aioaddon.h"
#include "core/net.h"
#include "platform/plat.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

AioSession AIO;

static void path(char *out, size_t n) { snprintf(out, n, "%s/aio.json", plat_data_dir()); }
void aio_store_load(void) { char p[1200]; path(p, sizeof p); aio_session_init(&AIO); aio_load(&AIO, p); }
void aio_store_save(void) { char p[1200]; path(p, sizeof p); aio_save(&AIO, p); }
void aio_store_forget(void) { char p[1200]; path(p, sizeof p); aio_sign_out(&AIO); unlink(p); }

typedef struct { void (*work)(void *); void (*done)(void *); void *ud; } BgJob;
static void bg_done(int st, const unsigned char *b, size_t len, void *u) { (void)st; (void)b; (void)len; BgJob *j = u; if (j->done) j->done(j->ud); free(j); }
static void *bg_run(void *a) { plat_thread_background(5); BgJob *j = a; j->work(j->ud); net_file("", bg_done, j); return NULL; } /* (net_file of nothing: answered on the drawing thread next frame) */
void aio_bg(void (*work)(void *), void (*done)(void *), void *ud) {
  BgJob *j = malloc(sizeof *j); j->work = work; j->done = done; j->ud = ud; pthread_t t;
  if (pthread_create(&t, NULL, bg_run, j) == 0) { pthread_detach(t); return; }
  work(ud); bg_done(0, NULL, 0, j); }

/* phase 1 fills these in */
int aioaddon_serve(const char *url, char **body, size_t *len) { (void)url; *body = NULL; *len = 0; return 404; }
void aioplay_tick(const char *url, int state, double pos, double dur) { (void)url; (void)state; (void)pos; (void)dur; }
void aioplay_end(double pos, double dur, int ended) { (void)pos; (void)dur; (void)ended; }
