/* HTTP through libcurl (on the TV its own, opened at run time, so its TLS and certificates are the TV's
   business; on the Mac the system's) and a small pool of job threads.
   Adapted from stremio-origin/webos, GPL-3.0: src/core/net.c (the run-time curl, the per-thread handles,
   the shared DNS/TLS cache, the OpenSSL 1.0 locks) */
#include "core/net.h"
#include "platform/plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <curl/curl.h>
#include <SDL2/SDL.h>
#ifndef AIO_MAC
#include <dlfcn.h>
#endif

#define WORKERS 4   /* jobs run 4 at a time: a slow stream list does not hold every picture back */

static CURL *(*f_easy_init)(void);
static CURLcode (*f_easy_setopt)(CURL *, CURLoption, ...);
static CURLcode (*f_easy_perform)(CURL *);
static CURLcode (*f_easy_getinfo)(CURL *, CURLINFO, ...);
static void (*f_easy_cleanup)(CURL *);
static void (*f_easy_reset)(CURL *);
static const char *(*f_easy_strerror)(CURLcode);
static struct curl_slist *(*f_slist_append)(struct curl_slist *, const char *);
static void (*f_slist_free_all)(struct curl_slist *);
static CURLcode (*f_global_init)(long);
static CURLSH *(*f_share_init)(void); static CURLSHcode (*f_share_setopt)(CURLSH *, CURLSHoption, ...); static curl_version_info_data *(*f_version_info)(CURLversion);
static int curlOk; static char caPath[1100];

static int resolve(void) {
#ifdef AIO_MAC
  f_easy_init = curl_easy_init; f_easy_setopt = curl_easy_setopt; f_easy_perform = curl_easy_perform; f_easy_getinfo = curl_easy_getinfo;
  f_easy_cleanup = curl_easy_cleanup; f_easy_reset = curl_easy_reset; f_easy_strerror = curl_easy_strerror; f_slist_append = curl_slist_append; f_slist_free_all = curl_slist_free_all;
  f_global_init = curl_global_init; f_share_init = curl_share_init; f_share_setopt = curl_share_setopt; f_version_info = curl_version_info;
  return 1;
#else
  static const char *names[] = { "libcurl.so.4", "libcurl.so.5", "libcurl.so", NULL };
  void *h = NULL; for (int i = 0; names[i] && !h; i++) h = dlopen(names[i], RTLD_NOW);
  if (!h) { fprintf(stderr, "[net] no libcurl: %s\n", dlerror()); return 0; }
#define L(v, n) do { *(void **)(&v) = dlsym(h, n); if (!v) { fprintf(stderr, "[net] missing %s\n", n); return 0; } } while (0)
  L(f_easy_init, "curl_easy_init"); L(f_easy_setopt, "curl_easy_setopt"); L(f_easy_perform, "curl_easy_perform"); L(f_easy_getinfo, "curl_easy_getinfo");
  L(f_easy_cleanup, "curl_easy_cleanup"); L(f_slist_append, "curl_slist_append"); L(f_slist_free_all, "curl_slist_free_all"); L(f_global_init, "curl_global_init");
#undef L
  *(void **)(&f_easy_reset) = dlsym(h, "curl_easy_reset"); *(void **)(&f_easy_strerror) = dlsym(h, "curl_easy_strerror");
  *(void **)(&f_share_init) = dlsym(h, "curl_share_init"); *(void **)(&f_share_setopt) = dlsym(h, "curl_share_setopt"); *(void **)(&f_version_info) = dlsym(h, "curl_version_info");
  return 1;
#endif
}

/* one cache of DNS answers and TLS sessions for every thread (never the connections: libcurl does not support
   sharing those between concurrent threads) */
static CURLSH *shareH; static pthread_mutex_t shareMu[8];
static void share_lock(CURL *h, curl_lock_data d, curl_lock_access a, void *u) { (void)h; (void)a; (void)u; pthread_mutex_lock(&shareMu[(unsigned)d & 7]); }
static void share_unlock(CURL *h, curl_lock_data d, void *u) { (void)h; (void)u; pthread_mutex_unlock(&shareMu[(unsigned)d & 7]); }
static void share_start(void) {
  if (!f_share_init || !f_share_setopt) return;
  for (int i = 0; i < 8; i++) pthread_mutex_init(&shareMu[i], NULL);
  CURLSH *sh = f_share_init(); if (!sh) return;
  f_share_setopt(sh, CURLSHOPT_LOCKFUNC, share_lock); f_share_setopt(sh, CURLSHOPT_UNLOCKFUNC, share_unlock);
  f_share_setopt(sh, CURLSHOPT_SHARE, CURL_LOCK_DATA_DNS); f_share_setopt(sh, CURLSHOPT_SHARE, CURL_LOCK_DATA_SSL_SESSION);
  shareH = sh;
}

#ifndef AIO_MAC
/* OpenSSL 1.0 (the TV's, under its libcurl) is thread-safe only with locks the app hands it; 1.1+ locks by itself */
static pthread_mutex_t *sslLocks;
static void ssl_lock(int mode, int n, const char *file, int line) { (void)file; (void)line; if (mode & 1) pthread_mutex_lock(&sslLocks[n]); else pthread_mutex_unlock(&sslLocks[n]); }
static unsigned long ssl_id(void) { return (unsigned long)pthread_self(); }
static void (*sslSetNum)(void *, unsigned long);
static void ssl_threadid(void *id) { sslSetNum(id, (unsigned long)pthread_self()); }
static void ssl_locks(void) {
  static const char *names[] = { "libcrypto.so.1.0.0", "libcrypto.so.1.0.2", "libcrypto.so.10", "libcrypto.so", NULL };
  void *h = NULL; for (int i = 0; names[i] && !h; i++) h = dlopen(names[i], RTLD_NOW | RTLD_NOLOAD); /* the one curl brought in */
  if (!h) return;
  int (*num)(void) = NULL; void (*setLock)(void (*)(int, int, const char *, int)) = NULL; void *(*getLock)(void) = NULL; void (*setId)(unsigned long (*)(void)) = NULL; int (*setTid)(void (*)(void *)) = NULL;
  *(void **)(&num) = dlsym(h, "CRYPTO_num_locks"); *(void **)(&setLock) = dlsym(h, "CRYPTO_set_locking_callback"); *(void **)(&getLock) = dlsym(h, "CRYPTO_get_locking_callback");
  *(void **)(&setId) = dlsym(h, "CRYPTO_set_id_callback"); *(void **)(&setTid) = dlsym(h, "CRYPTO_THREADID_set_callback");
  if (!num || !setLock || (getLock && getLock())) return;
  int n = num(); if (n <= 0) return; sslLocks = calloc((size_t)n, sizeof *sslLocks); if (!sslLocks) return;
  for (int i = 0; i < n; i++) pthread_mutex_init(&sslLocks[i], NULL);
  *(void **)(&sslSetNum) = dlsym(h, "CRYPTO_THREADID_set_numeric");
  if (setTid && sslSetNum) setTid(ssl_threadid); else if (setId) setId(ssl_id); else return;
  setLock(ssl_lock); fprintf(stderr, "[net] tls: OpenSSL 1.0 given %d locks\n", n);
}
#endif

/* each thread keeps one handle: the connection to a host stays open between its requests */
static pthread_key_t tlsKey; static pthread_once_t tlsOnce = PTHREAD_ONCE_INIT;
static void tls_end(void *c) { if (c) f_easy_cleanup((CURL *)c); }
static void tls_key(void) { pthread_key_create(&tlsKey, tls_end); }
static CURL *thread_handle(void) {
  pthread_once(&tlsOnce, tls_key);
  CURL *c = f_easy_reset ? pthread_getspecific(tlsKey) : NULL;
  if (c) f_easy_reset(c); else { c = f_easy_init(); if (c && f_easy_reset) pthread_setspecific(tlsKey, c); }
  return c;
}

typedef struct { char *buf; size_t len, cap; } Buf;
static size_t on_data(char *p, size_t s, size_t n, void *ud) {
  Buf *b = ud; size_t add = s * n;
  if (b->len + add + 1 > b->cap) { size_t cap = (b->len + add + 1) * 2; char *nb = realloc(b->buf, cap); if (!nb) return 0; b->buf = nb; b->cap = cap; }
  memcpy(b->buf + b->len, p, add); b->len += add; b->buf[b->len] = 0; return add;
}

int mock_match(const char *url); /* core/mock.c: AIO_MOCK=1 answers for the host mock.aio */
NetResp mock_request(const char *method, const char *url, const char *body, size_t body_len);
NetResp net_request(const char *method, const char *url, const char *const *headers, const char *body, size_t body_len) {
  if (mock_match(url)) return mock_request(method, url, body, body_len);
  NetResp r = { 0, NULL, 0, NULL };
  if (!curlOk || !url) return r;
  CURL *c = thread_handle(); if (!c) return r;
  Buf b = { NULL, 0, 0 }; struct curl_slist *hs = NULL;
  f_easy_setopt(c, CURLOPT_URL, url);
  f_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data); f_easy_setopt(c, CURLOPT_WRITEDATA, &b);
  f_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L); f_easy_setopt(c, CURLOPT_MAXREDIRS, 10L); f_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
  f_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, 15000L); f_easy_setopt(c, CURLOPT_TIMEOUT_MS, 90000L); /* (a stream search can take a minute) */
  f_easy_setopt(c, CURLOPT_TCP_KEEPALIVE, 1L); f_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
  f_easy_setopt(c, CURLOPT_USERAGENT, "AIOStreams-webOS/" APP_VERSION);
  if (shareH) f_easy_setopt(c, CURLOPT_SHARE, shareH);
  if (caPath[0]) f_easy_setopt(c, CURLOPT_CAINFO, caPath);
  for (int i = 0; headers && headers[i]; i++) hs = f_slist_append(hs, headers[i]);
  if (body || !strcmp(method, "POST")) { f_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)(body ? body_len : 0)); f_easy_setopt(c, CURLOPT_POSTFIELDS, body ? body : ""); }
  if (strcmp(method, "GET") && strcmp(method, "POST")) f_easy_setopt(c, CURLOPT_CUSTOMREQUEST, method);
  if (hs) f_easy_setopt(c, CURLOPT_HTTPHEADER, hs);
  CURLcode rc = f_easy_perform(c);
  long code = 0; f_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
  char *eff = NULL; f_easy_getinfo(c, CURLINFO_EFFECTIVE_URL, &eff);
  if (rc == CURLE_OK) { r.status = (int)code; r.body = b.buf ? b.buf : calloc(1, 1); r.len = b.len; b.buf = NULL; r.final_url = strdup(eff ? eff : url); }
  else fprintf(stderr, "[net] %s failed: %s\n", method, f_easy_strerror ? f_easy_strerror(rc) : "error"); /* (no address in the log: it may carry a token) */
  free(b.buf);
  f_easy_setopt(c, CURLOPT_HTTPHEADER, (struct curl_slist *)NULL); f_easy_setopt(c, CURLOPT_POSTFIELDS, (char *)NULL);
  if (!f_easy_reset) f_easy_cleanup(c);
  if (hs) f_slist_free_all(hs);
  return r;
}
void net_free(NetResp *r) { if (!r) return; free(r->body); free(r->final_url); r->body = r->final_url = NULL; r->len = 0; }

/* ---- jobs ---- */
typedef struct Job { void (*work)(void *); void (*done)(void *); void *ud; struct Job *next; } Job;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static Job *qHead, *qTail, *dHead, *dTail;
static void *worker(void *a) { (void)a;
  plat_thread_background(5);
  for (;;) {
    pthread_mutex_lock(&mu); while (!qHead) pthread_cond_wait(&cv, &mu);
    Job *j = qHead; qHead = j->next; if (!qHead) qTail = NULL; pthread_mutex_unlock(&mu);
    if (j->work) j->work(j->ud);
    j->next = NULL; pthread_mutex_lock(&mu); if (dTail) dTail->next = j; else dHead = j; dTail = j; pthread_mutex_unlock(&mu);
    SDL_Event e; memset(&e, 0, sizeof e); e.type = SDL_USEREVENT; SDL_PushEvent(&e); /* wakes the main loop (thread-safe) */
  }
  return NULL;
}
static int started;
int net_init(void) {
  if (started) return curlOk; started = 1;
  curlOk = resolve();
#ifndef AIO_MAC
  if (curlOk) ssl_locks(); /* before the first request and the worker threads */
  { snprintf(caPath, sizeof caPath, "%s/cacert.pem", plat_asset_dir()); FILE *f = fopen(caPath, "r"); if (f) fclose(f); else caPath[0] = 0; } /* the bundled list: the jail may hide the TV's */
#endif
  if (curlOk) { f_global_init(CURL_GLOBAL_ALL); share_start();
    if (f_version_info) { curl_version_info_data *v = f_version_info(CURLVERSION_NOW); if (v) fprintf(stderr, "[net] libcurl %s (%s)%s\n", v->version, v->ssl_version ? v->ssl_version : "no TLS", caPath[0] ? ", bundled CA list" : ""); } }
  for (int i = 0; i < WORKERS; i++) { pthread_t t; if (!pthread_create(&t, NULL, worker, NULL)) pthread_detach(t); }
  return curlOk;
}
void net_job(void (*work)(void *ud), void (*done)(void *ud), void *ud) {
  if (!started) net_init();
  Job *j = calloc(1, sizeof *j); if (!j) return; j->work = work; j->done = done; j->ud = ud;
  pthread_mutex_lock(&mu); if (qTail) qTail->next = j; else qHead = j; qTail = j; pthread_cond_signal(&cv); pthread_mutex_unlock(&mu);
}
void net_pump(void) {
  pthread_mutex_lock(&mu); Job *j = dHead; dHead = dTail = NULL; pthread_mutex_unlock(&mu);
  while (j) { Job *n = j->next; if (j->done) j->done(j->ud); free(j); j = n; }
}
