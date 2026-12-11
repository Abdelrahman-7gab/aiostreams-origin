/* HTTP and the background job queue. The contract between the engine and the AIOStreams client. */
#ifndef NET_H
#define NET_H
#include <stddef.h>

typedef struct { int status; char *body; size_t len; char *final_url; } NetResp; /* status 0 = no answer (network error) */

int net_init(void);
/* A blocking request; call it from a job, never from the drawing thread. method "GET"/"POST"; headers is a
   NULL-terminated list of "Name: value" lines (may be NULL); body may be NULL. body/final_url are malloc'd. */
NetResp net_request(const char *method, const char *url, const char *const *headers, const char *body, size_t body_len);
void net_free(NetResp *r);

/* Runs work(ud) on a background thread, then done(ud) on the drawing thread (from net_pump()). */
void net_job(void (*work)(void *ud), void (*done)(void *ud), void *ud);
void net_pump(void); /* called once per frame by the main loop */
#endif
