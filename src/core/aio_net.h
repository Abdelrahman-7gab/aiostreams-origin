/* The blocking HTTP call the AIOStreams client (core/aio.c) is written against. In the app it is core/net.c's
   (libcurl, the app's CA bundle and User-Agent); in tools/aio-cli it is tools/net_mac_cli.c's. */
#ifndef AIO_NET_H
#define AIO_NET_H
#include <stddef.h>

typedef struct { int status; char *body; size_t len; char *final_url; } NetResp; /* status 0 = no answer (network error) */

/* Worker threads only (it blocks). method "GET", "POST", "DELETE"...; headers: a NULL-terminated list of
   "Name: value" (may be NULL); body may be NULL. Redirects are followed; final_url is where they ended.
   body (NUL-terminated) and final_url are malloc'd: net_free() them. */
NetResp net_request(const char *method, const char *url, const char *const *headers, const char *body, size_t body_len);
void net_free(NetResp *r);
#endif
