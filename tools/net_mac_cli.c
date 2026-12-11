/* A minimal net_request() for the Mac command-line test (tools/aio-cli.c), on the system libcurl.
   Not the engine's net.c: no job queue, and a hook (net_mock) so the self-check can answer offline. */
#include "core/aio_net.h"
#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>

NetResp (*net_mock)(const char *method, const char *url, const char *const *headers, const char *body);

typedef struct { char *p; size_t n; } Buf;

static size_t on_data(char *d, size_t sz, size_t nm, void *ud)
{
    Buf *b = ud;
    size_t add = sz * nm;
    char *p = realloc(b->p, b->n + add + 1);
    if (!p) return 0;
    memcpy(p + b->n, d, add);
    b->p = p;
    b->n += add;
    b->p[b->n] = 0;
    return add;
}

int net_init(void) { return curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK ? 0 : -1; }

NetResp net_request(const char *method, const char *url, const char *const *headers, const char *body, size_t body_len)
{
    if (net_mock) return net_mock(method, url, headers, body);
    NetResp r = {0};
    CURL *c = curl_easy_init();
    if (!c) return r;
    Buf b = {0};
    struct curl_slist *hl = NULL;
    for (int i = 0; headers && headers[i]; i++) hl = curl_slist_append(hl, headers[i]);
    hl = curl_slist_append(hl, "Expect:");
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, hl);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 10L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 120L); /* PlaybackInfo runs the addons */
    curl_easy_setopt(c, CURLOPT_USERAGENT, "AIOStreams-webOS-cli/0.1");
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &b);
    if (!strcmp(method, "POST")) {
        curl_easy_setopt(c, CURLOPT_POST, 1L);
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, body ? body : "");
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)(body ? body_len : 0));
    } else if (strcmp(method, "GET")) {
        curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, method);
    }
    if (curl_easy_perform(c) == CURLE_OK) {
        long code = 0;
        char *eff = NULL;
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
        curl_easy_getinfo(c, CURLINFO_EFFECTIVE_URL, &eff);
        r.status = (int)code;
        r.body = b.p;
        r.len = b.n;
        r.final_url = eff ? strdup(eff) : NULL;
    } else {
        free(b.p);
    }
    curl_slist_free_all(hl);
    curl_easy_cleanup(c);
    return r;
}

void net_free(NetResp *r)
{
    free(r->body);
    free(r->final_url);
    memset(r, 0, sizeof *r);
}
