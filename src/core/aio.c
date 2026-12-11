/* The AIOStreams client. See aio.h.
   Requests are shaped as packages/web/src/lib/jellyfin/{client,servers,session,queries,playback-info,user-config}.ts
   and packages/web/src/lib/playback/{stream,reporter,sources}.ts of Viren070/AIOStreams (AGPL-3.0) ask them;
   field names are checked against packages/server/src/routes/jellyfin/ (*.ts) of the same repo. */
#define _POSIX_C_SOURCE 200809L
#include "aio.h"
#include "net.h"
#include "cJSON.h"
#include <ctype.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>

/* ---------- small helpers ---------- */

static void seterr(AioErr *e, int status, const char *fmt, ...)
{
    if (!e) return;
    e->status = status;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e->msg, sizeof e->msg, fmt, ap);
    va_end(ap);
}

static int copy(char *dst, size_t n, const char *src)
{
    if (!src) src = "";
    size_t len = strlen(src);
    if (len >= n) { if (n) dst[0] = 0; return AIO_ERR_ARG; }
    memcpy(dst, src, len + 1);
    return AIO_OK;
}

static char *sdup(const char *s) { return s ? strdup(s) : NULL; }

static const char *jstr(const cJSON *o, const char *key)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}
static double jnum(const cJSON *o, const char *key, double dflt)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsNumber(v) ? v->valuedouble : dflt;
}
/* 1 true, 0 false, dflt when absent */
static int jbool(const cJSON *o, const char *key, int dflt)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsBool(v) ? cJSON_IsTrue(v) : dflt;
}

int aio_urlencode(const char *in, char *out, size_t n)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)(in ? in : ""); *p; p++) {
        if (isalnum(*p) || strchr("-_.~", *p)) {
            if (o + 1 >= n) goto full;
            out[o++] = (char)*p;
        } else {
            if (o + 3 >= n) goto full;
            out[o++] = '%'; out[o++] = hex[*p >> 4]; out[o++] = hex[*p & 15];
        }
    }
    if (o >= n) goto full;
    out[o] = 0;
    return AIO_OK;
full:
    if (n) out[0] = 0;
    return AIO_ERR_ARG;
}

/* A path with a query, built by appending; values are percent-encoded, NULL/"" values skipped. */
typedef struct { char buf[2048]; int bad; } Q;

static void q_path(Q *q, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(q->buf, sizeof q->buf, fmt, ap);
    va_end(ap);
    q->bad = n < 0 || n >= (int)sizeof q->buf;
}
static void q_add(Q *q, const char *key, const char *val)
{
    if (!val || !*val || q->bad) return;
    char enc[1024];
    if (aio_urlencode(val, enc, sizeof enc)) { q->bad = 1; return; }
    size_t len = strlen(q->buf);
    int n = snprintf(q->buf + len, sizeof q->buf - len, "%c%s=%s", strchr(q->buf, '?') ? '&' : '?', key, enc);
    if (n < 0 || (size_t)n >= sizeof q->buf - len) q->bad = 1;
}
static void q_int(Q *q, const char *key, long long v)
{
    char b[24];
    snprintf(b, sizeof b, "%lld", v);
    q_add(q, key, b);
}
/* An id inside a path, encoded. */
static const char *seg(const char *id, char *buf, size_t n) { return aio_urlencode(id, buf, n) ? "" : buf; }

static char *absolute(const AioSession *s, const char *u);

/* ---------- session ---------- */

static void random_hex(char *out, int bytes)
{
    unsigned char b[32] = {0};
    if (bytes > 32) bytes = 32;
    int fd = open("/dev/urandom", O_RDONLY);
    ssize_t got = fd >= 0 ? read(fd, b, (size_t)bytes) : -1;
    if (fd >= 0) close(fd);
    if (got != bytes) { /* ponytail: weak fallback, only if /dev/urandom is missing */
        srand((unsigned)time(NULL) ^ (unsigned)getpid());
        for (int i = 0; i < bytes; i++) b[i] = (unsigned char)rand();
    }
    for (int i = 0; i < bytes; i++) sprintf(out + 2 * i, "%02x", b[i]);
}

void aio_session_init(AioSession *s)
{
    memset(s, 0, sizeof *s);
    random_hex(s->device_id, 16);
    strcpy(s->device_name, AIO_DEVICE_NAME);
}

int aio_signed_in(const AioSession *s) { return s->base[0] && s->token[0] && s->user_id[0]; }

static void forget_auth(AioSession *s)
{
    s->token[0] = s->user_id[0] = s->user_name[0] = 0;
}

int aio_auth_header(const AioSession *s, char *out, size_t n)
{
    char dev[96];
    aio_urlencode(s->device_name[0] ? s->device_name : AIO_DEVICE_NAME, dev, sizeof dev); /* packages/web encodes Device; the server decodes it */
    int w = s->token[0]
        ? snprintf(out, n, "Authorization: MediaBrowser Client=\"%s\", Device=\"%s\", DeviceId=\"%s\", Version=\"%s\", Token=\"%s\"",
                   AIO_CLIENT_NAME, dev, s->device_id, AIO_CLIENT_VERSION, s->token)
        : snprintf(out, n, "Authorization: MediaBrowser Client=\"%s\", Device=\"%s\", DeviceId=\"%s\", Version=\"%s\"",
                   AIO_CLIENT_NAME, dev, s->device_id, AIO_CLIENT_VERSION);
    return (w < 0 || (size_t)w >= n) ? AIO_ERR_ARG : AIO_OK;
}

int aio_load(AioSession *s, const char *path)
{
    aio_session_init(s);
    FILE *f = fopen(path, "rb");
    if (!f) return AIO_ERR_IO;
    char buf[32768];
    size_t len = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[len] = 0;
    cJSON *j = cJSON_Parse(buf);
    if (!j) return AIO_ERR_PARSE;
    char keep_dev[40];
    memcpy(keep_dev, s->device_id, sizeof keep_dev);
    copy(s->base, sizeof s->base, jstr(j, "base"));
    copy(s->server_name, sizeof s->server_name, jstr(j, "serverName"));
    copy(s->server_id, sizeof s->server_id, jstr(j, "serverId"));
    s->is_aiostreams = jbool(j, "isAiostreams", 0);
    s->features = (unsigned)jnum(j, "features", 0);
    s->pin_sign_in = jbool(j, "pinSignIn", 0);
    s->personal = jbool(j, "personal", 0);
    copy(s->logo, sizeof s->logo, jstr(j, "logo"));
    if (copy(s->device_name, sizeof s->device_name, jstr(j, "deviceName")) || !s->device_name[0])
        strcpy(s->device_name, AIO_DEVICE_NAME);
    copy(s->user_id, sizeof s->user_id, jstr(j, "userId"));
    copy(s->user_name, sizeof s->user_name, jstr(j, "userName"));
    copy(s->token, sizeof s->token, jstr(j, "token"));
    if (copy(s->device_id, sizeof s->device_id, jstr(j, "deviceId")) || strlen(s->device_id) < 16)
        memcpy(s->device_id, keep_dev, sizeof keep_dev);
    const cJSON *last = cJSON_GetObjectItemCaseSensitive(j, "lastVersions"), *v;
    int i = 0;
    cJSON_ArrayForEach(v, last) {
        if (i >= AIO_LAST_VERSIONS) break;
        AioLastVersion *l = &s->last[i];
        if (copy(l->item_id, sizeof l->item_id, jstr(v, "item")) || !l->item_id[0]) continue;
        copy(l->source_id, sizeof l->source_id, jstr(v, "id"));
        copy(l->release, sizeof l->release, jstr(v, "release"));
        copy(l->service, sizeof l->service, jstr(v, "service"));
        i++;
    }
    cJSON_Delete(j);
    return AIO_OK;
}

int aio_save(const AioSession *s, const char *path)
{
    cJSON *j = cJSON_CreateObject(), *last = cJSON_CreateArray();
    cJSON_AddStringToObject(j, "base", s->base);
    cJSON_AddStringToObject(j, "serverName", s->server_name);
    cJSON_AddStringToObject(j, "serverId", s->server_id);
    cJSON_AddBoolToObject(j, "isAiostreams", s->is_aiostreams);
    cJSON_AddNumberToObject(j, "features", s->features);
    cJSON_AddBoolToObject(j, "pinSignIn", s->pin_sign_in);
    cJSON_AddBoolToObject(j, "personal", s->personal);
    cJSON_AddStringToObject(j, "logo", s->logo);
    cJSON_AddStringToObject(j, "deviceName", s->device_name);
    cJSON_AddStringToObject(j, "userId", s->user_id);
    cJSON_AddStringToObject(j, "userName", s->user_name);
    cJSON_AddStringToObject(j, "token", s->token);
    cJSON_AddStringToObject(j, "deviceId", s->device_id);
    for (int i = 0; i < AIO_LAST_VERSIONS && s->last[i].item_id[0]; i++) {
        cJSON *v = cJSON_CreateObject();
        cJSON_AddStringToObject(v, "item", s->last[i].item_id);
        cJSON_AddStringToObject(v, "id", s->last[i].source_id);
        cJSON_AddStringToObject(v, "release", s->last[i].release);
        cJSON_AddStringToObject(v, "service", s->last[i].service);
        cJSON_AddItemToArray(last, v);
    }
    cJSON_AddItemToObject(j, "lastVersions", last);
    char *text = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!text) return AIO_ERR_IO;

    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    int rc = AIO_ERR_IO, fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) {
        size_t len = strlen(text);
        int ok = fchmod(fd, 0600) == 0 && write(fd, text, len) == (ssize_t)len;
        ok = (fsync(fd) == 0) && ok;
        close(fd);
        if (ok && rename(tmp, path) == 0) rc = AIO_OK;
        else unlink(tmp);
    }
    free(text);
    return rc;
}

/* ---------- HTTP ---------- */

/* One request to the API. *out gets the parsed JSON (NULL for an empty answer); pass out NULL to ignore it. */
static int call(const AioSession *s, const char *method, const char *pathq, const char *body, cJSON **out, AioErr *e)
{
    if (out) *out = NULL;
    if (!s->base[0]) { seterr(e, 0, "No server chosen"); return AIO_ERR_ARG; }
    char url[4096], auth[2400], hc[96], hd[160];
    if (snprintf(url, sizeof url, "%s%s", s->base, pathq) >= (int)sizeof url || aio_auth_header(s, auth, sizeof auth)) {
        seterr(e, 0, "Request too long");
        return AIO_ERR_ARG;
    }
    const char *headers[8];
    int h = 0;
    headers[h++] = auth;
    headers[h++] = "Accept: application/json";
    if (body) headers[h++] = "Content-Type: application/json";
    if (s->features & AIO_F_CLIENT_HINTS) { /* client.ts hints(): what variant conditions read */
        snprintf(hc, sizeof hc, "X-AIOStreams-Client: %s", AIO_CLIENT_NAME);
        snprintf(hd, sizeof hd, "X-AIOStreams-Device: %s", s->device_name[0] ? s->device_name : AIO_DEVICE_NAME);
        headers[h++] = hc;
        headers[h++] = hd;
        headers[h++] = "X-AIOStreams-Platform: webos";
    }
    headers[h] = NULL;
    NetResp r = net_request(method, url, headers, body, body ? strlen(body) : 0);
    int rc = AIO_OK;
    if (r.status == 0) {
        seterr(e, 0, "Can't reach the server");
        rc = AIO_ERR_NET;
    } else if (r.status < 200 || r.status >= 300) {
        cJSON *j = r.body ? cJSON_ParseWithLength(r.body, r.len) : NULL;
        const char *m = jstr(j, "Message");
        if (m) seterr(e, r.status, "%s", m);
        else seterr(e, r.status, "Request failed (%d)", r.status);
        cJSON_Delete(j);
        rc = r.status == 401 ? AIO_ERR_AUTH : AIO_ERR_HTTP;
    } else if (out && r.body && r.len) {
        *out = cJSON_ParseWithLength(r.body, r.len);
        if (!*out) { seterr(e, r.status, "The server's answer was not understood"); rc = AIO_ERR_PARSE; }
    }
    net_free(&r);
    return rc;
}

static int call_q(const AioSession *s, const char *method, const Q *q, const char *body, cJSON **out, AioErr *e)
{
    if (q->bad) { seterr(e, 0, "Request too long"); return AIO_ERR_ARG; }
    return call(s, method, q->buf, body, out, e);
}

/* ---------- server address ---------- */

static int starts_ci(const char *s, const char *p) { return strncasecmp(s, p, strlen(p)) == 0; }
static int ends_ci(const char *s, size_t len, const char *p)
{
    size_t pl = strlen(p);
    return len >= pl && strncasecmp(s + len - pl, p, pl) == 0;
}

/* "<anything>/stremio/<a>/<b>" -> "<anything>/jellyfin/<a>/<b>"; 1 when it matched. */
static int stremio_to_jellyfin(char *path)
{
    char *b = strrchr(path, '/');
    if (!b || !b[1] || b == path) return 0;
    *b = 0;
    char *a = strrchr(path, '/');
    *b = '/';
    if (!a || a + 1 == b || a - path < 8 || strncasecmp(a - 8, "/stremio", 8) != 0) return 0;
    size_t tail = strlen(a);
    memmove(a + 1, a, tail + 1); /* "/stremio" (8) -> "/jellyfin" (9) */
    memcpy(a - 8, "/jellyfin", 9);
    return 1;
}

/* Ported from Viren070/AIOStreams packages/web/src/lib/jellyfin/servers.ts (findServer), which
   thomasrtg/native-aio Core/Server.cs also follows; unlike them a bare host tries https before http. */
int aio_address_candidates(const char *input, char out[AIO_MAX_CANDIDATES][AIO_URL_LEN])
{
    char raw[AIO_URL_LEN];
    while (input && isspace((unsigned char)*input)) input++;
    if (!input || copy(raw, sizeof raw, input)) return 0;
    for (size_t l = strlen(raw); l && isspace((unsigned char)raw[l - 1]); ) raw[--l] = 0;
    if (!raw[0]) return 0;

    const char *schemes[2] = {0};
    int nschemes = 0;
    const char *rest;
    if (starts_ci(raw, "stremio://")) { schemes[nschemes++] = "https"; rest = raw + 10; }
    else if (starts_ci(raw, "https://")) { schemes[nschemes++] = "https"; rest = raw + 8; }
    else if (starts_ci(raw, "http://")) { schemes[nschemes++] = "http"; rest = raw + 7; }
    else {
        const char *p = raw; /* another scheme ("ftp://") is not an address */
        while (isalnum((unsigned char)*p) || *p == '+' || *p == '.' || *p == '-') p++;
        if (p != raw && strncmp(p, "://", 3) == 0) return 0;
        schemes[nschemes++] = "https";
        schemes[nschemes++] = "http";
        rest = raw;
    }
    /* authority = up to the first / ? #; path = up to ? # */
    size_t alen = strcspn(rest, "/?#");
    if (alen == 0 || alen >= 256) return 0;
    char authority[256], path[AIO_URL_LEN];
    memcpy(authority, rest, alen);
    authority[alen] = 0;
    const char *at = strrchr(authority, '@'); /* never keep user:pass@ */
    const char *host = at ? at + 1 : authority;
    if (!*host || strpbrk(host, " \t\\")) return 0;
    size_t plen = strcspn(rest + alen, "?#");
    memcpy(path, rest + alen, plen);
    path[plen] = 0;

    while (plen && path[plen - 1] == '/') path[--plen] = 0;
    if (ends_ci(path, plen, "/web/index.html")) path[plen -= 15] = 0;
    else if (ends_ci(path, plen, "/web")) path[plen -= 4] = 0;
    /* /stremio/<uuid>/<password>[/v/<x>]/manifest.json at the end -> /jellyfin/<uuid>/<password> */
    if (ends_ci(path, plen, "/manifest.json")) {
        path[plen -= 14] = 0;
        int done = stremio_to_jellyfin(path);
        if (!done) { /* drop /v/<x> and try again */
            char *x = strrchr(path, '/');
            if (x && x - path >= 2 && strncasecmp(x - 2, "/v", 2) == 0) {
                char saved[AIO_URL_LEN];
                memcpy(saved, path, plen + 1);
                x[-2] = 0;
                done = stremio_to_jellyfin(path);
                if (!done) memcpy(path, saved, plen + 1);
            }
        }
        if (!done) path[plen] = '/'; /* not an AIOStreams manifest: keep the path as typed */
        plen = strlen(path);
    }

    int n = 0;
    for (int i = 0; i < nschemes; i++) {
        if (plen) {
            snprintf(out[n++], AIO_URL_LEN, "%s://%s%s", schemes[i], host, path);
        } else {
            snprintf(out[n++], AIO_URL_LEN, "%s://%s/jellyfin", schemes[i], host);
            snprintf(out[n++], AIO_URL_LEN, "%s://%s", schemes[i], host);
        }
    }
    return n;
}

static unsigned features_of(const cJSON *f)
{
    static const char *names[] = {"configSignIn", "reports", "users", "history", "playedUpTo", "dropped",
                                  "refreshVersions", "versions", "genreRequired", "fillers", "parties", "clientHints"};
    unsigned bits = 0;
    for (unsigned i = 0; i < sizeof names / sizeof *names; i++)
        if (jnum(f, names[i], 0) > 0) bits |= 1u << i;
    return bits;
}

int aio_find_server(AioSession *s, const char *input, AioErr *e)
{
    char cand[AIO_MAX_CANDIDATES][AIO_URL_LEN];
    int n = aio_address_candidates(input, cand);
    if (!n) { seterr(e, 0, "That is not a valid address."); return AIO_ERR_ARG; }
    static const char INFO[] = "/System/Info/Public";
    for (int i = 0; i < n; i++) {
        char url[AIO_URL_LEN + 32];
        snprintf(url, sizeof url, "%s%s", cand[i], INFO);
        const char *hdr[] = {"Accept: application/json", NULL};
        NetResp r = net_request("GET", url, hdr, NULL, 0);
        cJSON *j = (r.status == 200 && r.body) ? cJSON_ParseWithLength(r.body, r.len) : NULL;
        const char *id = jstr(j, "Id");
        if (id && *id) {
            /* The address that answered, after redirects (http -> https, say). */
            char base[AIO_URL_LEN];
            const char *fin = r.final_url;
            size_t fl = fin ? strlen(fin) : 0;
            if (fin && ends_ci(fin, fl, INFO) && fl - (sizeof INFO - 1) < sizeof base) {
                memcpy(base, fin, fl - (sizeof INFO - 1));
                base[fl - (sizeof INFO - 1)] = 0;
            } else {
                copy(base, sizeof base, cand[i]);
            }
            if (strcmp(base, s->base) != 0) forget_auth(s);
            copy(s->base, sizeof s->base, base);
            const char *name = jstr(j, "ServerName");
            copy(s->server_name, sizeof s->server_name, name && *name ? name : "AIOStreams");
            copy(s->server_id, sizeof s->server_id, id);
            const cJSON *aio = cJSON_GetObjectItemCaseSensitive(j, "aiostreams");
            s->is_aiostreams = cJSON_IsObject(aio);
            s->features = features_of(cJSON_GetObjectItemCaseSensitive(aio, "features"));
            s->pin_sign_in = jbool(aio, "pinSignIn", 0);
            s->personal = jbool(aio, "personal", 0);
            copy(s->logo, sizeof s->logo, jstr(aio, "logo"));
            cJSON_Delete(j);
            net_free(&r);
            return AIO_OK;
        }
        cJSON_Delete(j);
        net_free(&r);
    }
    seterr(e, 0, "No server answered at that address.");
    return AIO_ERR_NOSERVER;
}

/* ---------- sign-in ---------- */

static int adopt(AioSession *s, const cJSON *auth, AioErr *e)
{
    const cJSON *user = cJSON_GetObjectItemCaseSensitive(auth, "User");
    const char *token = jstr(auth, "AccessToken"), *id = jstr(user, "Id");
    if (!token || !id) { seterr(e, 0, "The server's answer was not understood"); return AIO_ERR_PARSE; }
    if (copy(s->token, sizeof s->token, token) || copy(s->user_id, sizeof s->user_id, id)) {
        forget_auth(s);
        seterr(e, 0, "The server's token is too long");
        return AIO_ERR_PARSE;
    }
    copy(s->user_name, sizeof s->user_name, jstr(user, "Name"));
    const char *sid = jstr(auth, "ServerId");
    if (sid) copy(s->server_id, sizeof s->server_id, sid);
    return AIO_OK;
}

int aio_qc_enabled(const AioSession *s, int *enabled, AioErr *e)
{
    cJSON *j;
    *enabled = 0;
    int rc = call(s, "GET", "/QuickConnect/Enabled", NULL, &j, e);
    if (rc == AIO_OK) *enabled = cJSON_IsTrue(j);
    cJSON_Delete(j);
    return rc;
}

static int qc_read(const cJSON *j, AioQuickConnect *qc, AioErr *e)
{
    const char *code = jstr(j, "Code"), *secret = jstr(j, "Secret");
    if (!code || !secret) { seterr(e, 0, "The server's answer was not understood"); return AIO_ERR_PARSE; }
    copy(qc->code, sizeof qc->code, code);
    copy(qc->secret, sizeof qc->secret, secret);
    qc->authenticated = jbool(j, "Authenticated", 0);
    return AIO_OK;
}

int aio_qc_initiate(const AioSession *s, AioQuickConnect *qc, AioErr *e)
{
    cJSON *j;
    memset(qc, 0, sizeof *qc);
    int rc = call(s, "POST", "/QuickConnect/Initiate", NULL, &j, e);
    if (rc == AIO_OK) rc = qc_read(j, qc, e);
    cJSON_Delete(j);
    return rc;
}

int aio_qc_poll(const AioSession *s, AioQuickConnect *qc, AioErr *e)
{
    Q q;
    cJSON *j;
    q_path(&q, "/QuickConnect/Connect");
    q_add(&q, "secret", qc->secret);
    int rc = call_q(s, "GET", &q, NULL, &j, e); /* 404 "Unknown secret": the code expired (10 min) */
    if (rc == AIO_OK) rc = qc_read(j, qc, e);
    cJSON_Delete(j);
    return rc;
}

int aio_qc_finish(AioSession *s, const AioQuickConnect *qc, AioErr *e)
{
    cJSON *b = cJSON_CreateObject(), *j;
    cJSON_AddStringToObject(b, "Secret", qc->secret);
    char *body = cJSON_PrintUnformatted(b);
    cJSON_Delete(b);
    forget_auth(s);
    int rc = call(s, "POST", "/Users/AuthenticateWithQuickConnect", body, &j, e);
    free(body);
    if (rc == AIO_OK) rc = adopt(s, j, e);
    cJSON_Delete(j);
    return rc;
}

int aio_sign_in(AioSession *s, const char *user, const char *password, AioErr *e)
{
    cJSON *b = cJSON_CreateObject(), *j;
    cJSON_AddStringToObject(b, "Username", user ? user : "");
    cJSON_AddStringToObject(b, "Pw", password ? password : "");
    char *body = cJSON_PrintUnformatted(b);
    cJSON_Delete(b);
    forget_auth(s);
    AioErr mine = {0};
    if (!e) e = &mine;
    int rc = call(s, "POST", "/Users/AuthenticateByName", body, &j, e);
    if (body) { memset(body, 0, strlen(body)); free(body); }
    if (rc == AIO_ERR_AUTH && !strcmp(e->msg, "PIN required")) rc = AIO_ERR_PIN; /* context.ts PIN_REQUIRED */
    if (rc == AIO_OK) rc = adopt(s, j, e);
    cJSON_Delete(j);
    return rc;
}

int aio_users(const AioSession *s, AioUser **out, int *count, AioErr *e)
{
    cJSON *j, *v;
    *out = NULL;
    *count = 0;
    int rc = call(s, "GET", "/AIOStreams/Users", NULL, &j, e);
    if (rc) return rc;
    int n = cJSON_GetArraySize(j);
    *out = calloc(n ? (size_t)n : 1, sizeof **out);
    cJSON_ArrayForEach(v, j) {
        const cJSON *u = cJSON_GetObjectItemCaseSensitive(v, "user");
        AioUser *o = &(*out)[*count];
        if (copy(o->id, sizeof o->id, jstr(u, "Id")) || !o->id[0]) continue;
        copy(o->name, sizeof o->name, jstr(u, "Name"));
        copy(o->needs, sizeof o->needs, jstr(v, "needs"));
        const char *av = jstr(v, "avatar");
        if (av) {
            char *abs = absolute(s, av);
            copy(o->avatar, sizeof o->avatar, abs);
            free(abs);
        }
        (*count)++;
    }
    cJSON_Delete(j);
    return AIO_OK;
}

int aio_public_users(const AioSession *s, AioUser **out, int *count, AioErr *e)
{
    cJSON *j, *v;
    *out = NULL;
    *count = 0;
    int rc = call(s, "GET", "/Users/Public", NULL, &j, e);
    if (rc) return rc;
    int n = cJSON_GetArraySize(j);
    *out = calloc(n ? (size_t)n : 1, sizeof **out);
    cJSON_ArrayForEach(v, j) {
        AioUser *o = &(*out)[*count];
        if (copy(o->id, sizeof o->id, jstr(v, "Id")) || !o->id[0]) continue;
        copy(o->name, sizeof o->name, jstr(v, "Name"));
        copy(o->needs, sizeof o->needs, jbool(v, "HasPassword", 1) ? "password" : "");
        const char *tag = jstr(v, "PrimaryImageTag");
        char it[160], tg[1024];
        if (tag && !aio_urlencode(o->id, it, sizeof it) && !aio_urlencode(tag, tg, sizeof tg))
            snprintf(o->avatar, sizeof o->avatar, "%s/Users/%s/Images/Primary?tag=%s&maxWidth=256", s->base, it, tg);
        (*count)++;
    }
    cJSON_Delete(j);
    return AIO_OK;
}

int aio_switch_user(AioSession *s, const char *user_id, const char *secret, AioErr *e)
{
    cJSON *b = cJSON_CreateObject(), *j;
    cJSON_AddStringToObject(b, "UserId", user_id);
    if (secret && *secret) cJSON_AddStringToObject(b, "Pw", secret);
    char *body = cJSON_PrintUnformatted(b);
    cJSON_Delete(b);
    int rc = call(s, "POST", "/AIOStreams/Token", body, &j, e);
    if (body) { memset(body, 0, strlen(body)); free(body); }
    if (rc == AIO_OK) rc = adopt(s, j, e);
    cJSON_Delete(j);
    return rc;
}

void aio_sign_out(AioSession *s)
{
    if (s->token[0]) call(s, "POST", "/Sessions/Logout", NULL, NULL, NULL);
    forget_auth(s);
}

/* ---------- items ---------- */

void aio_item_free(AioItem *it)
{
    if (!it) return;
    char **f[] = {&it->id, &it->name, &it->type, &it->collection_type, &it->series_id, &it->series_name,
                  &it->season_id, &it->overview, &it->official_rating, &it->premiere_date, &it->genres,
                  &it->tag_primary, &it->tag_thumb, &it->tag_logo, &it->tag_backdrop, &it->series_primary_tag,
                  &it->parent_backdrop_id, &it->parent_backdrop_tag, &it->parent_thumb_id, &it->parent_thumb_tag,
                  &it->last_played, &it->role, &it->end_date};
    for (size_t i = 0; i < sizeof f / sizeof *f; i++) free(*f[i]);
    memset(it, 0, sizeof *it);
}

void aio_items_free(AioItemList *l)
{
    if (!l) return;
    for (int i = 0; i < l->count; i++) aio_item_free(&l->items[i]);
    free(l->items);
    memset(l, 0, sizeof *l);
}

static const char *first_str(const cJSON *arr)
{
    const cJSON *v = cJSON_GetArrayItem(arr, 0);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

/* "2026-12-01T12:34:56.789Z" (or without time) -> epoch seconds, UTC; 0 when unreadable. */
static long long iso_time(const char *t)
{
    int y, mo, d, h = 0, mi = 0, sec = 0;
    if (!t || sscanf(t, "%d-%d-%d", &y, &mo, &d) != 3 || mo < 1 || mo > 12 || d < 1 || d > 31) return 0;
    const char *T = strchr(t, 'T');
    if (T) sscanf(T + 1, "%d:%d:%d", &h, &mi, &sec);
    /* days from civil (H. Hinnant) */
    y -= mo <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400, yoe = y - era * 400;
    long long doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (era * 146097 + doe - 719468) * 86400 + h * 3600 + mi * 60 + sec;
}

static void parse_item(const cJSON *o, AioItem *it)
{
    memset(it, 0, sizeof *it);
    it->id = sdup(jstr(o, "Id"));
    it->name = sdup(jstr(o, "Name"));
    it->type = sdup(jstr(o, "Type"));
    it->collection_type = sdup(jstr(o, "CollectionType"));
    it->series_id = sdup(jstr(o, "SeriesId"));
    it->series_name = sdup(jstr(o, "SeriesName"));
    it->season_id = sdup(jstr(o, "SeasonId"));
    it->overview = sdup(jstr(o, "Overview"));
    it->official_rating = sdup(jstr(o, "OfficialRating"));
    it->premiere_date = sdup(jstr(o, "PremiereDate"));
    const cJSON *tags = cJSON_GetObjectItemCaseSensitive(o, "ImageTags");
    it->tag_primary = sdup(jstr(tags, "Primary"));
    it->tag_thumb = sdup(jstr(tags, "Thumb"));
    it->tag_logo = sdup(jstr(tags, "Logo"));
    it->tag_backdrop = sdup(first_str(cJSON_GetObjectItemCaseSensitive(o, "BackdropImageTags")));
    it->series_primary_tag = sdup(jstr(o, "SeriesPrimaryImageTag"));
    it->parent_backdrop_id = sdup(jstr(o, "ParentBackdropItemId"));
    it->parent_backdrop_tag = sdup(first_str(cJSON_GetObjectItemCaseSensitive(o, "ParentBackdropImageTags")));
    it->parent_thumb_id = sdup(jstr(o, "ParentThumbItemId"));
    it->parent_thumb_tag = sdup(jstr(o, "ParentThumbImageTag"));
    it->year = (int)jnum(o, "ProductionYear", 0);
    it->index_number = (int)jnum(o, "IndexNumber", -1);
    it->parent_index_number = (int)jnum(o, "ParentIndexNumber", -1);
    it->runtime_ticks = (long long)jnum(o, "RunTimeTicks", 0);
    it->community_rating = jnum(o, "CommunityRating", 0);
    const cJSON *ud = cJSON_GetObjectItemCaseSensitive(o, "UserData");
    it->position_ticks = (long long)jnum(ud, "PlaybackPositionTicks", 0);
    it->played_pct = jnum(ud, "PlayedPercentage", 0);
    it->played = jbool(ud, "Played", 0);
    it->favorite = jbool(ud, "IsFavorite", 0);
    it->last_played = sdup(jstr(ud, "LastPlayedDate"));
    it->user_rating = (int)jnum(ud, "Rating", -1);
    const cJSON *ext = cJSON_GetObjectItemCaseSensitive(o, "aiostreams");
    it->genre_required = jbool(ext, "genreRequired", 0);
    const char *show = jstr(ext, "showWatchedAt"); /* queries.ts watchedAt() */
    it->watched_at = iso_time(show ? show : it->last_played);
    it->aired_at = iso_time(it->premiere_date);
    it->end_date = sdup(jstr(o, "EndDate"));
    it->role = sdup(jstr(o, "Role"));
    if (!it->tag_primary) it->tag_primary = sdup(jstr(o, "PrimaryImageTag")); /* (People entries) */

    const cJSON *genres = cJSON_GetObjectItemCaseSensitive(o, "Genres"), *g;
    size_t len = 0;
    cJSON_ArrayForEach(g, genres) if (cJSON_IsString(g)) len += strlen(g->valuestring) + 2;
    if (len) {
        it->genres = calloc(1, len + 1);
        cJSON_ArrayForEach(g, genres) if (cJSON_IsString(g)) {
            if (it->genres[0]) strcat(it->genres, ", ");
            strcat(it->genres, g->valuestring);
        }
    }
}

/* {Items:[...], TotalRecordCount} or a bare array (/Items/Latest). */
static void parse_list(const cJSON *j, AioItemList *out)
{
    const cJSON *arr = cJSON_IsArray(j) ? j : cJSON_GetObjectItemCaseSensitive(j, "Items"), *v;
    int n = cJSON_GetArraySize(arr);
    out->items = calloc(n ? (size_t)n : 1, sizeof *out->items);
    out->count = 0;
    cJSON_ArrayForEach(v, arr) {
        if (!jstr(v, "Id")) continue;
        parse_item(v, &out->items[out->count++]);
    }
    out->total = (int)jnum(j, "TotalRecordCount", out->count);
}

static int get_list(const AioSession *s, const Q *q, AioItemList *out, AioErr *e)
{
    cJSON *j;
    memset(out, 0, sizeof *out);
    int rc = call_q(s, "GET", q, NULL, &j, e);
    if (rc == AIO_OK) parse_list(j, out);
    cJSON_Delete(j);
    return rc;
}

static void items_path(Q *q, const AioSession *s, const char *path)
{
    q_path(q, "%s", path);
    q_add(q, "userId", s->user_id);
}

int aio_views(const AioSession *s, AioItemList *out, AioErr *e)
{
    Q q;
    items_path(&q, s, "/UserViews");
    int rc = get_list(s, &q, out, e);
    if (rc) return rc;
    /* queries.ts SHOWN_LIBRARIES: movies, tvshows, boxsets, mixed, or no type */
    int k = 0;
    for (int i = 0; i < out->count; i++) {
        const char *t = out->items[i].collection_type;
        if (!t || !strcmp(t, "movies") || !strcmp(t, "tvshows") || !strcmp(t, "boxsets") || !strcmp(t, "mixed"))
            out->items[k++] = out->items[i];
        else
            aio_item_free(&out->items[i]);
    }
    out->count = out->total = k;
    return AIO_OK;
}

int aio_genres(const AioSession *s, const char *view_id, AioItemList *out, AioErr *e)
{
    Q q;
    items_path(&q, s, "/Genres");
    q_add(&q, "ParentId", view_id);
    return get_list(s, &q, out, e);
}

static const char *library_types(const AioItem *view)
{
    const char *t = view->collection_type ? view->collection_type : "";
    if (!strcmp(t, "movies")) return "Movie";
    if (!strcmp(t, "tvshows")) return "Series";
    if (!strcmp(t, "boxsets")) return "BoxSet";
    return "Movie,Series";
}

int aio_view_items(const AioSession *s, const AioItem *view, const char *genre_id, int start, int limit,
                   AioItemList *out, AioErr *e)
{
    char picked[128] = "";
    if (!genre_id && view->genre_required) {
        /* queries.ts defaultGenre(): "None" where offered, else the first */
        AioItemList g;
        int rc = aio_genres(s, view->id, &g, e);
        if (rc) { memset(out, 0, sizeof *out); return rc; }
        for (int i = 0; i < g.count; i++)
            if (g.items[i].name && !strcmp(g.items[i].name, "None")) copy(picked, sizeof picked, g.items[i].id);
        if (!picked[0] && g.count) copy(picked, sizeof picked, g.items[0].id);
        aio_items_free(&g);
        genre_id = picked;
    }
    Q q;
    items_path(&q, s, "/Items");
    q_add(&q, "ParentId", view->id);
    q_add(&q, "IncludeItemTypes", library_types(view));
    q_add(&q, "GenreIds", genre_id);
    q_add(&q, "Recursive", "true");
    q_int(&q, "StartIndex", start);
    q_int(&q, "Limit", limit);
    q_add(&q, "EnableTotalRecordCount", "true");
    if (!s->is_aiostreams) { /* a stock server lists its newest first */
        q_add(&q, "SortBy", "DateCreated,SortName");
        q_add(&q, "SortOrder", "Descending");
    }
    return get_list(s, &q, out, e);
}

int aio_resume(const AioSession *s, AioItemList *out, AioErr *e)
{
    Q q;
    items_path(&q, s, "/UserItems/Resume");
    q_add(&q, "Limit", "24");
    q_add(&q, "MediaTypes", "Video");
    return get_list(s, &q, out, e);
}

/* queries.ts upNextAt() */
static long long up_next_at(const AioItem *it)
{
    long long now = (long long)time(NULL), aired = it->aired_at < now ? it->aired_at : now;
    return it->watched_at ? (it->watched_at > aired ? it->watched_at : aired) : 0;
}

/* Ported from Viren070/AIOStreams packages/web/src/lib/jellyfin/queries.ts (mergeRows). */
int aio_continue_watching(const AioSession *s, AioItemList *out, AioErr *e)
{
    AioItemList r, n;
    memset(out, 0, sizeof *out);
    int rc = aio_resume(s, &r, e);
    if (rc) return rc;
    if ((rc = aio_next_up(s, &n, e))) { aio_items_free(&r); return rc; }
    out->items = calloc((size_t)(r.count + n.count + 1), sizeof *out->items);
    for (int pass = 0; pass < 2; pass++) {
        AioItemList *src = pass ? &n : &r;
        for (int i = 0; i < src->count; i++) {
            AioItem *it = &src->items[i];
            int seen = 0;
            for (int k = 0; k < out->count && !seen; k++) {
                const AioItem *o = &out->items[k];
                const char *keys[2] = {it->id, it->series_id}, *have[2] = {o->id, o->series_id};
                for (int a = 0; a < 2; a++)
                    for (int b = 0; b < 2; b++)
                        if (keys[a] && have[b] && !strcmp(keys[a], have[b])) seen = 1;
            }
            if (seen) continue;
            out->items[out->count++] = *it;
            memset(it, 0, sizeof *it);
        }
    }
    aio_items_free(&r);
    aio_items_free(&n);
    for (int i = 1; i < out->count; i++) { /* stable insertion sort, newest first */
        AioItem x = out->items[i];
        int k = i;
        while (k > 0 && up_next_at(&out->items[k - 1]) < up_next_at(&x)) { out->items[k] = out->items[k - 1]; k--; }
        out->items[k] = x;
    }
    out->total = out->count;
    return AIO_OK;
}

int aio_upcoming(const AioSession *s, AioItemList *out, AioErr *e)
{
    Q q;
    items_path(&q, s, "/Shows/Upcoming");
    q_add(&q, "Limit", "24");
    return get_list(s, &q, out, e);
}

int aio_similar(const AioSession *s, const char *id, AioItemList *out, AioErr *e)
{
    Q q;
    char b[256];
    q_path(&q, "/Items/%s/Similar", seg(id, b, sizeof b));
    q_add(&q, "userId", s->user_id);
    q_add(&q, "Limit", "20");
    return get_list(s, &q, out, e);
}

int aio_person_items(const AioSession *s, const char *person_id, const char *types, int start, int limit,
                     AioItemList *out, AioErr *e)
{
    Q q;
    items_path(&q, s, "/Items");
    q_add(&q, "PersonIds", person_id);
    q_add(&q, "IncludeItemTypes", types ? types : "Movie,Series");
    q_add(&q, "Recursive", "true");
    q_add(&q, "SortBy", "PremiereDate,ProductionYear,SortName");
    q_add(&q, "SortOrder", "Descending");
    q_int(&q, "StartIndex", start);
    q_int(&q, "Limit", limit);
    return get_list(s, &q, out, e);
}

int aio_next_up(const AioSession *s, AioItemList *out, AioErr *e)
{
    Q q;
    items_path(&q, s, "/Shows/NextUp");
    q_add(&q, "Limit", "24");
    q_add(&q, "EnableResumable", "false");
    return get_list(s, &q, out, e);
}

int aio_search(const AioSession *s, const char *term, const char *types, AioItemList *out, AioErr *e)
{
    Q q;
    items_path(&q, s, "/Items");
    q_add(&q, "SearchTerm", term);
    q_add(&q, "Recursive", "true");
    q_add(&q, "IncludeItemTypes", types ? types : "Movie,Series");
    q_add(&q, "Limit", "48");
    return get_list(s, &q, out, e);
}

int aio_query(const AioSession *s, const AioQuery *a, AioItemList *out, AioErr *e)
{
    Q q;
    items_path(&q, s, "/Items");
    q_add(&q, "ParentId", a->parent_id);
    q_add(&q, "PersonIds", a->person_id);
    q_add(&q, "IncludeItemTypes", a->types ? a->types : "Movie,Series");
    q_add(&q, "GenreIds", a->genre_id);
    q_add(&q, "Filters", a->filters);
    q_add(&q, "SortBy", a->sort_by);
    q_add(&q, "SortOrder", a->sort_order);
    q_add(&q, "Recursive", "true");
    q_int(&q, "StartIndex", a->start);
    q_int(&q, "Limit", a->limit > 0 ? a->limit : 60);
    q_add(&q, "EnableTotalRecordCount", "true");
    return get_list(s, &q, out, e);
}

int aio_segments(const AioSession *s, const char *item_id, AioSegment **out, int *count, AioErr *e)
{
    Q q;
    char b[256];
    cJSON *j, *v;
    *out = NULL;
    *count = 0;
    q_path(&q, "/MediaSegments/%s", seg(item_id, b, sizeof b));
    int rc = call_q(s, "GET", &q, NULL, &j, e);
    if (rc) return rc;
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(j, "Items");
    *out = calloc((size_t)cJSON_GetArraySize(arr) + 1, sizeof **out);
    cJSON_ArrayForEach(v, arr) { /* segments.ts segmentsOf(): kept when they end after they start */
        AioSegment *g = &(*out)[*count];
        copy(g->type, sizeof g->type, jstr(v, "Type"));
        g->start_ms = (long long)jnum(v, "StartTicks", 0) / AIO_TICKS_PER_MS;
        g->end_ms = (long long)jnum(v, "EndTicks", 0) / AIO_TICKS_PER_MS;
        if (g->type[0] && g->end_ms > g->start_ms) (*count)++;
    }
    cJSON_Delete(j);
    return AIO_OK;
}

int aio_favourites(const AioSession *s, int start, int limit, AioItemList *out, AioErr *e)
{
    Q q;
    items_path(&q, s, "/Items");
    q_add(&q, "Filters", "IsFavorite");
    q_add(&q, "IncludeItemTypes", "Movie,Series");
    q_add(&q, "Recursive", "true");
    q_int(&q, "StartIndex", start);
    q_int(&q, "Limit", limit);
    q_add(&q, "EnableTotalRecordCount", "true");
    return get_list(s, &q, out, e);
}

int aio_history(const AioSession *s, int start, int limit, AioItemList *out, AioErr *e)
{
    Q q; /* history.ts useOwnHistory */
    items_path(&q, s, "/Items");
    q_add(&q, "Filters", "IsPlayed");
    q_add(&q, "SortBy", "DatePlayed");
    q_add(&q, "SortOrder", "Descending");
    q_add(&q, "Recursive", "true");
    q_add(&q, "IncludeItemTypes", "Movie,Episode");
    q_int(&q, "StartIndex", start);
    q_int(&q, "Limit", limit);
    q_add(&q, "EnableTotalRecordCount", "true");
    return get_list(s, &q, out, e);
}

static int first_of(AioItemList *l, AioItem *out, int *found)
{
    if (found) *found = l->count > 0;
    if (l->count) { *out = l->items[0]; memset(&l->items[0], 0, sizeof l->items[0]); }
    aio_items_free(l);
    return AIO_OK;
}

int aio_item_people(const AioSession *s, const char *id, AioItem *out, AioItemList *people, AioErr *e)
{
    Q q;
    cJSON *j, *p;
    memset(out, 0, sizeof *out);
    if (people) memset(people, 0, sizeof *people);
    items_path(&q, s, "/Items");
    q_add(&q, "Ids", id);
    q_add(&q, "Fields", "Genres,Overview,People,ProviderIds,RemoteTrailers,Studios,Taglines,PrimaryImageAspectRatio");
    int rc = call_q(s, "GET", &q, NULL, &j, e);
    if (rc) return rc;
    const cJSON *first = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(j, "Items"), 0);
    if (!first || !jstr(first, "Id")) { cJSON_Delete(j); seterr(e, 404, "This item was not found"); return AIO_ERR_HTTP; }
    parse_item(first, out);
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(first, "People");
    if (people && cJSON_GetArraySize(arr)) {
        people->items = calloc((size_t)cJSON_GetArraySize(arr), sizeof *people->items);
        cJSON_ArrayForEach(p, arr) {
            if (!jstr(p, "Id") || !jstr(p, "Name")) continue;
            AioItem *it = &people->items[people->count++];
            parse_item(p, it); /* Id, Name, Role, PrimaryImageTag; Type is the person's job */
            if (!it->role || !*it->role) { free(it->role); it->role = it->type; it->type = NULL; } else { free(it->type); it->type = NULL; }
            it->type = strdup("Person");
        }
        people->total = people->count;
    }
    cJSON_Delete(j);
    return AIO_OK;
}

int aio_item(const AioSession *s, const char *id, AioItem *out, AioErr *e) { return aio_item_people(s, id, out, NULL, e); }

int aio_seasons(const AioSession *s, const char *series_id, AioItemList *out, AioErr *e)
{
    Q q;
    char b[256];
    q_path(&q, "/Shows/%s/Seasons", seg(series_id, b, sizeof b));
    q_add(&q, "userId", s->user_id);
    return get_list(s, &q, out, e);
}

int aio_episodes(const AioSession *s, const char *series_id, const char *season_id, AioItemList *out, AioErr *e)
{
    Q q;
    char b[256];
    q_path(&q, "/Shows/%s/Episodes", seg(series_id, b, sizeof b));
    q_add(&q, "userId", s->user_id);
    q_add(&q, "SeasonId", season_id);
    q_add(&q, "Fields", "Overview");
    return get_list(s, &q, out, e);
}

int aio_series_next_up(const AioSession *s, const char *series_id, AioItem *out, int *found, AioErr *e)
{
    Q q;
    AioItemList l;
    memset(out, 0, sizeof *out);
    *found = 0;
    items_path(&q, s, "/Shows/NextUp");
    q_add(&q, "SeriesId", series_id);
    q_add(&q, "Limit", "1");
    int rc = get_list(s, &q, &l, e);
    return rc ? rc : first_of(&l, out, found);
}

int aio_next_episode(const AioSession *s, const AioItem *ep, AioItem *out, int *found, AioErr *e)
{
    Q q;
    AioItemList l;
    char b[256];
    memset(out, 0, sizeof *out);
    *found = 0;
    if (!ep->series_id || !ep->id) return AIO_OK;
    /* queries.ts useEpisodesAfter: the list from this episode on */
    q_path(&q, "/Shows/%s/Episodes", seg(ep->series_id, b, sizeof b));
    q_add(&q, "userId", s->user_id);
    q_add(&q, "StartItemId", ep->id);
    q_add(&q, "Limit", "2");
    int rc = get_list(s, &q, &l, e);
    if (rc) return rc;
    if (l.count >= 2 && l.items[0].id && !strcmp(l.items[0].id, ep->id)) {
        *out = l.items[1];
        memset(&l.items[1], 0, sizeof l.items[1]);
        *found = 1;
    }
    aio_items_free(&l);
    return AIO_OK;
}

/* POST /UserItems/{id}/UserData takes Played, IsFavorite and PlaybackPositionTicks (playstate.ts). */
static int user_data(const AioSession *s, const char *id, const char *body, AioErr *e)
{
    Q q;
    char b[256];
    q_path(&q, "/UserItems/%s/UserData", seg(id, b, sizeof b));
    q_add(&q, "userId", s->user_id);
    return call_q(s, "POST", &q, body, NULL, e);
}
int aio_set_favourite(const AioSession *s, const char *id, int on, AioErr *e)
{
    return user_data(s, id, on ? "{\"IsFavorite\":true}" : "{\"IsFavorite\":false}", e);
}
int aio_set_played(const AioSession *s, const char *id, int on, AioErr *e)
{
    return user_data(s, id, on ? "{\"Played\":true}" : "{\"Played\":false}", e);
}
int aio_clear_resume(const AioSession *s, const char *id, AioErr *e)
{
    return user_data(s, id, "{\"PlaybackPositionTicks\":0}", e);
}

/* POST/DELETE /UserItems/{id}/Rating (playstate.ts RATING_PATHS); DELETE needs net_request to pass the method. */
static int rating_call(const AioSession *s, const char *method, const char *id, const char *likes, AioErr *e)
{
    Q q;
    char b[256];
    q_path(&q, "/UserItems/%s/Rating", seg(id, b, sizeof b));
    q_add(&q, "userId", s->user_id);
    q_add(&q, "Likes", likes);
    return call_q(s, method, &q, NULL, NULL, e);
}

int aio_set_rating(const AioSession *s, const char *id, int rating, AioErr *e)
{
    if (rating < 0) return rating_call(s, "DELETE", id, NULL, e);
    char body[40];
    snprintf(body, sizeof body, "{\"Rating\":%d}", rating > 10 ? 10 : rating);
    return user_data(s, id, body, e);
}

int aio_set_dropped(const AioSession *s, const char *series_id, int on, AioErr *e)
{
    return on ? rating_call(s, "POST", series_id, "false", e) : rating_call(s, "DELETE", series_id, NULL, e);
}

/* ---------- streams ---------- */

static void track_free(AioTrack *t) { free(t->language); free(t->title); free(t->codec); free(t->url); }

void aio_streams_free(AioStreams *st)
{
    if (!st) return;
    for (int i = 0; i < st->count; i++) {
        AioSource *x = &st->sources[i];
        char **f[] = {&x->id, &x->name, &x->title, &x->description, &x->path, &x->container, &x->addon,
                      &x->service, &x->release, &x->resolution, &x->binge_group};
        for (size_t k = 0; k < sizeof f / sizeof *f; k++) free(*f[k]);
        for (int k = 0; k < x->track_count; k++) track_free(&x->tracks[k]);
        free(x->tracks);
    }
    free(st->sources);
    memset(st, 0, sizeof *st);
}

static char *absolute(const AioSession *s, const char *u)
{
    if (!u) return NULL;
    if (u[0] != '/') return strdup(u);
    size_t n = strlen(s->base) + strlen(u) + 1;
    char *r = malloc(n);
    if (r) snprintf(r, n, "%s%s", s->base, u);
    return r;
}

static void parse_source(const AioSession *s, const cJSON *o, AioSource *x)
{
    const cJSON *ext = cJSON_GetObjectItemCaseSensitive(o, "aiostreams");
    /* playback-info.ts withOwnId(): the first version carries the item's id; its own is aiostreams.id */
    const char *own = jstr(ext, "id");
    x->id = sdup(own ? own : jstr(o, "Id"));
    x->name = sdup(jstr(o, "Name"));
    x->title = sdup(jstr(ext, "name"));
    x->description = sdup(jstr(ext, "description"));
    x->path = sdup(jstr(o, "Path"));
    x->container = sdup(jstr(o, "Container"));
    x->addon = sdup(jstr(ext, "addon"));
    x->service = sdup(jstr(ext, "service"));
    x->release = sdup(jstr(ext, "release"));
    x->resolution = sdup(jstr(ext, "resolution"));
    x->binge_group = sdup(jstr(ext, "bingeGroup"));
    x->size = (long long)jnum(o, "Size", jnum(ext, "size", 0));
    x->bitrate = (long long)jnum(o, "Bitrate", 0);
    x->runtime_ticks = (long long)jnum(o, "RunTimeTicks", 0);
    x->cached = jbool(ext, "cached", -1);
    const char *type = jstr(o, "Type");
    x->placeholder = type && !strcmp(type, "Placeholder");
    x->default_audio = (int)jnum(o, "DefaultAudioStreamIndex", -1);
    x->default_subtitle = (int)jnum(o, "DefaultSubtitleStreamIndex", -1);
    const cJSON *streams = cJSON_GetObjectItemCaseSensitive(o, "MediaStreams"), *m;
    int n = cJSON_GetArraySize(streams);
    if (!n) return;
    x->tracks = calloc((size_t)n, sizeof *x->tracks);
    cJSON_ArrayForEach(m, streams) {
        AioTrack *t = &x->tracks[x->track_count++];
        t->index = (int)jnum(m, "Index", -1);
        copy(t->type, sizeof t->type, jstr(m, "Type"));
        t->language = sdup(jstr(m, "Language"));
        t->title = sdup(jstr(m, "DisplayTitle"));
        t->codec = sdup(jstr(m, "Codec"));
        t->external = jbool(m, "IsExternal", 0);
        t->is_default = jbool(m, "IsDefault", 0);
        t->forced = jbool(m, "IsForced", 0);
        t->channels = (int)jnum(m, "Channels", 0);
        const char *dm = jstr(m, "DeliveryMethod");
        if (dm && !strcmp(dm, "External")) t->url = absolute(s, jstr(m, "DeliveryUrl"));
    }
}

static int playback_info(const AioSession *s, const char *item_id, const char *source_id, int refresh,
                         int addon_subs, AioStreams *out, AioErr *e)
{
    memset(out, 0, sizeof *out);
    Q q;
    char b[256];
    q_path(&q, "/Items/%s/PlaybackInfo", seg(item_id, b, sizeof b));
    q_add(&q, "userId", s->user_id);
    /* The list asks only what it shows (playback-info.ts LISTED_FIELDS, plus Container, Size, Bitrate). */
    if (!source_id) q_add(&q, "MediaSourceFields", "Id,Type,Name,Path,Container,Size,Bitrate,RunTimeTicks,aiostreams");

    /* The TV's player opens any container; subtitles come as files. No EnableRequiredHttpHeaders,
       EnableTorrents, EnableUsenet, EnableYouTube: the server then offers only versions a URL plays. */
    cJSON *body = cJSON_CreateObject();
    cJSON_AddStringToObject(body, "UserId", s->user_id);
    cJSON *prof = cJSON_AddObjectToObject(body, "DeviceProfile");
    cJSON *dp = cJSON_AddArrayToObject(prof, "DirectPlayProfiles"), *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "Type", "Video");
    cJSON_AddItemToArray(dp, p);
    cJSON *sp = cJSON_AddArrayToObject(prof, "SubtitleProfiles");
    const char *fmts[] = {"srt", "vtt"};
    for (int i = 0; i < 2; i++) {
        p = cJSON_CreateObject();
        cJSON_AddStringToObject(p, "Format", fmts[i]);
        cJSON_AddStringToObject(p, "Method", "External");
        cJSON_AddItemToArray(sp, p);
    }
    if (source_id) cJSON_AddStringToObject(body, "MediaSourceId", source_id);
    else cJSON_AddBoolToObject(body, "Fresh", 1);
    if (!addon_subs) cJSON_AddBoolToObject(body, "SkipSubtitles", 1);
    if (refresh) cJSON_AddBoolToObject(body, "Refresh", 1);
    cJSON_AddBoolToObject(body, "AllVersions", 1);
    char *text = cJSON_PrintUnformatted(body);
    cJSON_Delete(body);

    cJSON *j;
    int rc = call_q(s, "POST", &q, text, &j, e);
    free(text);
    if (rc) return rc;
    copy(out->play_session_id, sizeof out->play_session_id, jstr(j, "PlaySessionId"));
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(j, "MediaSources"), *v;
    int n = cJSON_GetArraySize(arr);
    out->sources = calloc(n ? (size_t)n : 1, sizeof *out->sources);
    cJSON_ArrayForEach(v, arr) parse_source(s, v, &out->sources[out->count++]);
    cJSON_Delete(j);
    return AIO_OK;
}

int aio_streams(const AioSession *s, const char *item_id, int refresh, AioStreams *out, AioErr *e)
{
    return playback_info(s, item_id, NULL, refresh, 0, out, e);
}

int aio_stream_detail(const AioSession *s, const char *item_id, const char *source_id, int addon_subs,
                      AioStreams *out, AioErr *e)
{
    int rc = playback_info(s, item_id, source_id, 0, addon_subs, out, e);
    if (rc) return rc;
    /* The named version comes first; keep only it. */
    for (int i = 0; i < out->count; i++)
        if (out->sources[i].id && !strcmp(out->sources[i].id, source_id)) {
            AioSource keep = out->sources[i];
            out->sources[i] = out->sources[0];
            out->sources[0] = keep;
            break;
        }
    return AIO_OK;
}

/* Ported from Viren070/AIOStreams packages/web/src/lib/playback/stream.ts (directUrl, streamUrl). */
int aio_play_url(const AioSession *s, const char *item_id, const AioSource *src, char *out, size_t n)
{
    if (!src || src->placeholder) return AIO_ERR_ARG;
    if (src->path && (starts_ci(src->path, "http://") || starts_ci(src->path, "https://")))
        return copy(out, n, src->path);
    char it[256], ms[256], tok[4096];
    if (aio_urlencode(item_id, it, sizeof it) || aio_urlencode(src->id, ms, sizeof ms) ||
        aio_urlencode(s->token, tok, sizeof tok))
        return AIO_ERR_ARG;
    int w = snprintf(out, n, "%s/Videos/%s/stream?static=true&MediaSourceId=%s&ApiKey=%s", s->base, it, ms, tok);
    return (w < 0 || (size_t)w >= n) ? AIO_ERR_ARG : AIO_OK;
}

/* Ported from Viren070/AIOStreams packages/web/src/lib/playback/sources.ts (lastVersions, findVersion). */
void aio_remember_version(AioSession *s, const char *item_id, const AioSource *src)
{
    if (!item_id || !src || !src->id) return;
    AioLastVersion v = {0};
    if (copy(v.item_id, sizeof v.item_id, item_id) || copy(v.source_id, sizeof v.source_id, src->id)) return;
    copy(v.release, sizeof v.release, src->release);
    copy(v.service, sizeof v.service, src->service);
    /* newest first; drop the old entry for this item, or the oldest */
    int at = AIO_LAST_VERSIONS - 1;
    for (int i = 0; i < AIO_LAST_VERSIONS; i++)
        if (!s->last[i].item_id[0] || !strcmp(s->last[i].item_id, item_id)) { at = i; break; }
    memmove(&s->last[1], &s->last[0], (size_t)at * sizeof s->last[0]);
    s->last[0] = v;
}

int aio_find_version(const AioSession *s, const char *item_id, const AioStreams *st)
{
    const AioLastVersion *l = NULL;
    for (int i = 0; i < AIO_LAST_VERSIONS && s->last[i].item_id[0]; i++)
        if (!strcmp(s->last[i].item_id, item_id)) { l = &s->last[i]; break; }
    if (!l) return -1;
    for (int i = 0; i < st->count; i++)
        if (st->sources[i].id && !strcmp(st->sources[i].id, l->source_id)) return i;
    if (l->release[0])
        for (int i = 0; i < st->count; i++) {
            const AioSource *x = &st->sources[i];
            if (x->release && !strcmp(x->release, l->release) && !strcmp(x->service ? x->service : "", l->service))
                return i;
        }
    return -1;
}

/* ---------- images ---------- */

/* Ported from thomasrtg/native-aio src/NativeAIO/Core/Library.cs (Image, Poster, Backdrop, LandscapeCandidates). */
int aio_image_url(const AioSession *s, const char *item_id, const char *type, const char *tag, int max_width,
                  char *out, size_t n)
{
    if (n) out[0] = 0;
    if (!item_id || !tag || !*tag) return 0;
    char it[256], tg[2048];
    if (aio_urlencode(item_id, it, sizeof it) || aio_urlencode(tag, tg, sizeof tg)) return 0;
    static const int steps[] = {120, 160, 240, 320, 400, 480, 640, 800, 960, 1280, 1600, 1920, 2560, 3840};
    for (size_t i = 0; max_width > 0 && i < sizeof steps / sizeof *steps; i++) /* web artwork/urls.ts */
        if (steps[i] >= max_width) { max_width = steps[i]; break; }
    int w = snprintf(out, n, "%s/Items/%s/Images/%s%s?tag=%s", s->base, it, type,
                     strcmp(type, "Backdrop") ? "" : "/0", tg);
    if (w >= 0 && (size_t)w < n && max_width > 0)
        w += snprintf(out + w, n - (size_t)w, "&maxWidth=%d&quality=90", max_width);
    if (w < 0 || (size_t)w >= n) { if (n) out[0] = 0; return 0; }
    return 1;
}

int aio_poster_url(const AioSession *s, const AioItem *it, int w, char *out, size_t n)
{
    if (it->type && !strcmp(it->type, "Episode") &&
        aio_image_url(s, it->series_id, "Primary", it->series_primary_tag, w, out, n))
        return 1;
    return aio_image_url(s, it->id, "Primary", it->tag_primary, w, out, n);
}

int aio_backdrop_url(const AioSession *s, const AioItem *it, int w, char *out, size_t n)
{
    return aio_image_url(s, it->id, "Backdrop", it->tag_backdrop, w, out, n) ||
           aio_image_url(s, it->parent_backdrop_id, "Backdrop", it->parent_backdrop_tag, w, out, n);
}

int aio_landscape_url(const AioSession *s, const AioItem *it, int w, char *out, size_t n)
{
    if (it->type && !strcmp(it->type, "Episode") && aio_image_url(s, it->id, "Primary", it->tag_primary, w, out, n))
        return 1;
    return aio_image_url(s, it->id, "Thumb", it->tag_thumb, w, out, n) ||
           aio_image_url(s, it->parent_thumb_id, "Thumb", it->parent_thumb_tag, w, out, n) ||
           aio_backdrop_url(s, it, w, out, n);
}

int aio_image_kind(const unsigned char *b, size_t len)
{
    if (len >= 3 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) return AIO_IMG_JPEG;
    if (len >= 8 && !memcmp(b, "\x89PNG\r\n\x1a\n", 8)) return AIO_IMG_PNG;
    if (len >= 12 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WEBP", 4)) return AIO_IMG_WEBP;
    if (len >= 4 && !memcmp(b, "GIF8", 4)) return AIO_IMG_GIF;
    return AIO_IMG_UNKNOWN;
}

/* ---------- playback reports ---------- */

/* Ported from Viren070/AIOStreams packages/web/src/lib/playback/reporter.ts (body()). */
static int report(const AioSession *s, const char *path, const AioPlayReport *r, const char *event)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddStringToObject(b, "ItemId", r->item_id);
    cJSON_AddStringToObject(b, "MediaSourceId", r->source_id);
    if (r->play_session_id[0]) cJSON_AddStringToObject(b, "PlaySessionId", r->play_session_id);
    cJSON_AddNumberToObject(b, "PositionTicks", (double)(r->position_ms * AIO_TICKS_PER_MS));
    if (r->runtime_ms > 0) cJSON_AddNumberToObject(b, "RunTimeTicks", (double)(r->runtime_ms * AIO_TICKS_PER_MS));
    cJSON_AddBoolToObject(b, "IsPaused", r->paused);
    if (r->audio_index != AIO_TRACK_UNSET) cJSON_AddNumberToObject(b, "AudioStreamIndex", r->audio_index);
    if (r->subtitle_index != AIO_TRACK_UNSET) cJSON_AddNumberToObject(b, "SubtitleStreamIndex", r->subtitle_index);
    cJSON_AddBoolToObject(b, "CanSeek", 1);
    cJSON_AddStringToObject(b, "PlayMethod", "DirectPlay");
    if (event) cJSON_AddStringToObject(b, "EventName", event);
    char *text = cJSON_PrintUnformatted(b);
    cJSON_Delete(b);
    int rc = call(s, "POST", path, text, NULL, NULL);
    free(text);
    return rc;
}
int aio_report_start(const AioSession *s, const AioPlayReport *r) { return report(s, "/Sessions/Playing", r, NULL); }
int aio_report_progress(const AioSession *s, const AioPlayReport *r, const char *event)
{
    return report(s, "/Sessions/Playing/Progress", r, event ? event : "TimeUpdate");
}
int aio_report_stop(const AioSession *s, const AioPlayReport *r) { return report(s, "/Sessions/Playing/Stopped", r, NULL); }

/* ---------- preferences (user-config.ts) ---------- */

int aio_prefs_get(const AioSession *s, AioPrefs *out, AioErr *e)
{
    memset(out, 0, sizeof *out);
    cJSON *j;
    int rc = call(s, "GET", "/Users/Me", NULL, &j, e);
    if (rc) return rc;
    const cJSON *c = cJSON_GetObjectItemCaseSensitive(j, "Configuration");
    out->next_episode_autoplay = jbool(c, "EnableNextEpisodeAutoPlay", 1);
    out->play_default_audio = jbool(c, "PlayDefaultAudioTrack", 1);
    out->remember_audio = jbool(c, "RememberAudioSelections", 1);
    out->remember_subtitles = jbool(c, "RememberSubtitleSelections", 1);
    copy(out->audio_language, sizeof out->audio_language, jstr(c, "AudioLanguagePreference"));
    copy(out->subtitle_language, sizeof out->subtitle_language, jstr(c, "SubtitleLanguagePreference"));
    copy(out->subtitle_mode, sizeof out->subtitle_mode, jstr(c, "SubtitleMode"));
    cJSON_Delete(j);
    return AIO_OK;
}

static int prefs_post(const AioSession *s, cJSON *b, AioErr *e)
{
    Q q;
    q_path(&q, "/Users/Configuration");
    q_add(&q, "userId", s->user_id);
    char *text = cJSON_PrintUnformatted(b);
    cJSON_Delete(b);
    int rc = call_q(s, "POST", &q, text, NULL, e);
    free(text);
    return rc;
}
int aio_prefs_set_bool(const AioSession *s, const char *key, int value, AioErr *e)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddBoolToObject(b, key, value);
    return prefs_post(s, b, e);
}
int aio_prefs_set_string(const AioSession *s, const char *key, const char *value, AioErr *e)
{
    cJSON *b = cJSON_CreateObject();
    cJSON_AddStringToObject(b, key, value ? value : "");
    return prefs_post(s, b, e);
}

/* ---------- the app's settings: DisplayPreferences (web lib/settings/store.ts) ---------- */

void aio_pairs_free(AioPair *p, int count)
{
    for (int i = 0; p && i < count; i++) { free(p[i].key); free(p[i].value); }
    free(p);
}

static void prefs_path(Q *q, const AioSession *s, const char *doc)
{
    char b[256];
    q_path(q, "/DisplayPreferences/%s", seg(doc, b, sizeof b));
    q_add(q, "client", "aiostreams-web");
    q_add(q, "userId", s->user_id);
}

int aio_custom_prefs_get(const AioSession *s, const char *doc, AioPair **out, int *count, AioErr *e)
{
    Q q;
    cJSON *j, *v;
    *out = NULL;
    *count = 0;
    prefs_path(&q, s, doc);
    int rc = call_q(s, "GET", &q, NULL, &j, e);
    if (rc) return rc;
    const cJSON *cp = cJSON_GetObjectItemCaseSensitive(j, "CustomPrefs");
    *out = calloc((size_t)cJSON_GetArraySize(cp) + 1, sizeof **out);
    cJSON_ArrayForEach(v, cp) {
        if (!cJSON_IsString(v) || !v->string) continue;
        (*out)[*count].key = strdup(v->string);
        (*out)[*count].value = strdup(v->valuestring);
        (*count)++;
    }
    cJSON_Delete(j);
    return AIO_OK;
}

int aio_custom_prefs_set(const AioSession *s, const char *doc, const AioPair *pairs, int count, AioErr *e)
{
    Q q;
    prefs_path(&q, s, doc);
    cJSON *b = cJSON_CreateObject();
    cJSON_AddStringToObject(b, "Id", doc);
    cJSON_AddStringToObject(b, "Client", "aiostreams-web");
    cJSON *cp = cJSON_AddObjectToObject(b, "CustomPrefs");
    for (int i = 0; i < count; i++)
        if (pairs[i].key && pairs[i].value) cJSON_AddStringToObject(cp, pairs[i].key, pairs[i].value);
    char *text = cJSON_PrintUnformatted(b);
    cJSON_Delete(b);
    int rc = call_q(s, "POST", &q, text, NULL, e);
    free(text);
    return rc;
}
