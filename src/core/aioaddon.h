/* The AIOStreams side of the app: the signed-in session, a background-job helper, and the built-in
   "AIOStreams addon" that answers aio:// URLs with Stremio-shaped JSON (docs/FORK_PLAN.md). */
#ifndef AIOADDON_H
#define AIOADDON_H
#include <stddef.h>
#include "core/aio.h"

extern AioSession AIO;              /* the session; only touched on the drawing thread, or copied into a job */
void aio_store_load(void);          /* reads plat_data_dir()/aio.json into AIO (at start) */
void aio_store_save(void);          /* writes AIO to plat_data_dir()/aio.json (mode 0600) */
void aio_store_forget(void);        /* signs out locally and deletes aio.json */

/* work(ud) on a detached background thread, then done(ud) on the drawing thread next frame */
void aio_bg(void (*work)(void *ud), void (*done)(void *ud), void *ud);

/* answers an aio:// URL on a net worker: HTTP-like status, malloc'd body (owner: caller) */
int aioaddon_serve(const char *url, char **body, size_t *len);

/* playback reports from the player (see FORK_PLAN "Reports") */
void aioplay_tick(const char *url, int state, double pos, double dur);
void aioplay_end(double pos, double dur, int ended);
#endif
