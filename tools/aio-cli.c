/* Mac command-line test of src/core/aio.c. Build and run with tools/aio-cli.sh.
     info <server>                       what /System/Info/Public says
     qc <server> <session.json>          Quick Connect: shows the code, waits for approval, saves the session
     home <session.json>                 libraries and their first items, Continue Watching, Next Up
     item <session.json> <id>            detail; seasons and episodes for a series
     streams <session.json> <id>         the version list
     url <session.json> <id> <sourceId>  the URL the player would open (may hold the token: don't share it)
     selftest                            offline checks of the pure logic and the parsing */
#include "aio.h"
#include "core/aio_net.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int net_init(void); /* tools/net_mac_cli.c */
extern NetResp (*net_mock)(const char *method, const char *url, const char *const *headers, const char *body);

static int fail(const char *what, int rc, const AioErr *e)
{
    fprintf(stderr, "%s failed (%d): %s\n", what, rc, e->msg);
    return 1;
}

static int load(AioSession *s, const char *path)
{
    if (aio_load(s, path) != AIO_OK || !aio_signed_in(s)) {
        fprintf(stderr, "No signed-in session in %s (run: qc <server> %s)\n", path, path);
        return 1;
    }
    return 0;
}

static void print_item(const AioSession *s, const AioItem *it, const char *indent)
{
    char img[2048];
    printf("%s%-9s %s", indent, it->type ? it->type : "?", it->name ? it->name : "?");
    if (it->year) printf(" (%d)", it->year);
    if (it->parent_index_number >= 0 && it->index_number >= 0) printf(" S%02dE%02d", it->parent_index_number, it->index_number);
    if (it->series_name) printf(" [%s]", it->series_name);
    if (it->position_ticks) printf(" resume %lld s", it->position_ticks / AIO_TICKS_PER_MS / 1000);
    if (it->played) printf(" played");
    printf("  id=%s\n", it->id);
    if (aio_poster_url(s, it, 300, img, sizeof img)) printf("%s  poster: %.100s...\n", indent, img);
}

static int cmd_info(const char *server)
{
    AioSession s;
    AioErr e = {0};
    aio_session_init(&s);
    char cand[AIO_MAX_CANDIDATES][AIO_URL_LEN];
    int n = aio_address_candidates(server, cand);
    for (int i = 0; i < n; i++) printf("candidate: %s\n", cand[i]);
    int rc = aio_find_server(&s, server, &e);
    if (rc) return fail("find server", rc, &e);
    printf("base: %s\nname: %s\nid: %s\naiostreams: %d\nfeatures: 0x%x\npinSignIn: %d\n", s.base, s.server_name,
           s.server_id, s.is_aiostreams, s.features, s.pin_sign_in);
    int qc = 0;
    rc = aio_qc_enabled(&s, &qc, &e);
    printf("quick connect: %s\n", rc ? e.msg : qc ? "enabled" : "disabled");
    return 0;
}

static int cmd_qc(const char *server, const char *path)
{
    AioSession s;
    AioErr e = {0};
    AioQuickConnect qc;
    aio_load(&s, path); /* keeps the device id if the file exists */
    int rc = aio_find_server(&s, server, &e);
    if (rc) return fail("find server", rc, &e);
    if ((rc = aio_qc_initiate(&s, &qc, &e))) return fail("Quick Connect", rc, &e);
    printf("Quick Connect code: %s\nApprove it in the AIOStreams app or web page (Settings > Quick Connect).\n", qc.code);
    for (int i = 0; i < 200 && !qc.authenticated; i++) { /* 10 minutes, as the server keeps a code */
        sleep(3);
        if ((rc = aio_qc_poll(&s, &qc, &e))) return fail("Quick Connect status", rc, &e);
    }
    if (!qc.authenticated) { fprintf(stderr, "Not approved in time\n"); return 1; }
    if ((rc = aio_qc_finish(&s, &qc, &e))) return fail("sign-in", rc, &e);
    if ((rc = aio_save(&s, path))) { fprintf(stderr, "could not save %s\n", path); return 1; }
    printf("Signed in as %s; session saved to %s\n", s.user_name, path);
    return 0;
}

static int cmd_home(const char *path)
{
    AioSession s;
    AioErr e = {0};
    AioItemList views, l;
    if (load(&s, path)) return 1;
    int rc = aio_continue_watching(&s, &l, &e);
    printf("== Continue Watching (%s)\n", rc ? e.msg : "ok");
    for (int i = 0; !rc && i < l.count; i++) print_item(&s, &l.items[i], "  ");
    aio_items_free(&l);
    if ((rc = aio_views(&s, &views, &e))) return fail("views", rc, &e);
    for (int v = 0; v < views.count; v++) {
        rc = aio_view_items(&s, &views.items[v], NULL, 0, 30, &l, &e);
        printf("== %s [%s]%s (%s, %d of %d)\n", views.items[v].name, views.items[v].collection_type ? views.items[v].collection_type : "mixed",
               views.items[v].genre_required ? " genre required" : "", rc ? e.msg : "ok", l.count, l.total);
        for (int i = 0; !rc && i < l.count && i < 5; i++) print_item(&s, &l.items[i], "  ");
        aio_items_free(&l);
    }
    aio_items_free(&views);
    return 0;
}

static int cmd_item(const char *path, const char *id)
{
    AioSession s;
    AioErr e = {0};
    AioItem it;
    char img[2048];
    if (load(&s, path)) return 1;
    int rc = aio_item(&s, id, &it, &e);
    if (rc) return fail("item", rc, &e);
    print_item(&s, &it, "");
    printf("genres: %s\nrating: %.1f %s\nruntime: %lld min\n\n%s\n", it.genres ? it.genres : "", it.community_rating,
           it.official_rating ? it.official_rating : "", it.runtime_ticks / AIO_TICKS_PER_MS / 60000, it.overview ? it.overview : "");
    if (aio_backdrop_url(&s, &it, 1280, img, sizeof img)) printf("backdrop: %.100s...\n", img);
    if (it.type && !strcmp(it.type, "Series")) {
        AioItemList seasons, eps;
        AioItem next;
        int found;
        if (!aio_series_next_up(&s, it.id, &next, &found, &e) && found) {
            printf("next up: ");
            print_item(&s, &next, "");
            aio_item_free(&next);
        }
        if ((rc = aio_seasons(&s, it.id, &seasons, &e))) return fail("seasons", rc, &e);
        for (int i = 0; i < seasons.count; i++) {
            printf("== %s  id=%s\n", seasons.items[i].name, seasons.items[i].id);
            if (aio_episodes(&s, it.id, seasons.items[i].id, &eps, &e)) { printf("  %s\n", e.msg); continue; }
            for (int k = 0; k < eps.count; k++) print_item(&s, &eps.items[k], "  ");
            aio_items_free(&eps);
        }
        aio_items_free(&seasons);
    }
    aio_item_free(&it);
    return 0;
}

static int cmd_streams(const char *path, const char *id)
{
    AioSession s;
    AioErr e = {0};
    AioStreams st;
    if (load(&s, path)) return 1;
    int rc = aio_streams(&s, id, 0, &st, &e);
    if (rc) return fail("streams", rc, &e);
    printf("PlaySessionId: %s, %d versions\n", st.play_session_id, st.count);
    for (int i = 0; i < st.count; i++) {
        const AioSource *x = &st.sources[i];
        printf("\n[%d] id=%s%s\n  Name: %s\n  container=%s size=%lld bitrate=%lld cached=%d addon=%s service=%s\n", i, x->id,
               x->placeholder ? " (notice)" : "", x->name ? x->name : "", x->container ? x->container : "?", x->size,
               x->bitrate, x->cached, x->addon ? x->addon : "", x->service ? x->service : "");
        if (x->title) printf("  --- name ---\n%s\n", x->title);
        if (x->description) printf("  --- description ---\n%s\n", x->description);
    }
    aio_streams_free(&st);
    return 0;
}

static int cmd_url(const char *path, const char *id, const char *source)
{
    AioSession s;
    AioErr e = {0};
    AioStreams st;
    char url[8192];
    if (load(&s, path)) return 1;
    int rc = aio_stream_detail(&s, id, source, 0, &st, &e);
    if (rc) return fail("version", rc, &e);
    if (!st.count || (rc = aio_play_url(&s, id, &st.sources[0], url, sizeof url))) {
        fprintf(stderr, "no playable URL for that version\n");
        aio_streams_free(&st);
        return 1;
    }
    printf("%s\n", url);
    for (int i = 0; i < st.sources[0].track_count; i++) {
        const AioTrack *t = &st.sources[0].tracks[i];
        printf("  track %d %s %s %s%s\n", t->index, t->type, t->language ? t->language : "", t->title ? t->title : "",
               t->url ? " (external)" : "");
    }
    aio_streams_free(&st);
    return 0;
}

/* ---------- selftest: no network ---------- */

static int mock_calls;
static char last_auth[2600], last_body[4096], last_url[2048], last_method[8];

static NetResp answer(int status, const char *body, const char *final_url)
{
    NetResp r = {status, body ? strdup(body) : NULL, body ? strlen(body) : 0, final_url ? strdup(final_url) : NULL};
    return r;
}

/* Shapes as the server route handlers (packages/server/src/routes/jellyfin) send them. */
static NetResp mock(const char *method, const char *url, const char *const *headers, const char *body)
{
    mock_calls++;
    snprintf(last_url, sizeof last_url, "%s", url);
    snprintf(last_method, sizeof last_method, "%s", method);
    snprintf(last_body, sizeof last_body, "%s", body ? body : "");
    last_auth[0] = 0;
    for (int i = 0; headers && headers[i]; i++)
        if (!strncmp(headers[i], "Authorization: ", 15)) snprintf(last_auth, sizeof last_auth, "%s", headers[i]);
    if (strstr(url, "://my.host.com/jellyfin/System/Info/Public"))
        return answer(200, "{\"LocalAddress\":\"https://my.host.com/jellyfin\",\"ServerName\":\"Home AIO\","
                           "\"aiostreams\":{\"features\":{\"clientHints\":1,\"versions\":1}},\"Version\":\"10.11.0\","
                           "\"ProductName\":\"Jellyfin Server\",\"Id\":\"0123456789abcdef0123456789abcdef\"}",
                      "https://my.host.com/jellyfin/System/Info/Public");
    if (strstr(url, "/System/Info/Public")) return answer(404, "{\"Message\":\"nope\"}", url);
    if (strstr(url, "/QuickConnect/Enabled")) return answer(200, "true", url);
    if (strstr(url, "/QuickConnect/Initiate"))
        return answer(200, "{\"Authenticated\":false,\"Secret\":\"sEcReT_x\",\"Code\":\"042137\",\"DeviceId\":\"d\","
                           "\"DeviceName\":\"LG webOS TV\",\"AppName\":\"AIOStreams webOS\",\"AppVersion\":\"0.1.0\",\"DateAdded\":\"x\"}", url);
    if (strstr(url, "/QuickConnect/Connect?secret=sEcReT_x"))
        return answer(200, "{\"Authenticated\":true,\"Secret\":\"sEcReT_x\",\"Code\":\"042137\"}", url);
    if (strstr(url, "/Users/AuthenticateWithQuickConnect"))
        return answer(200, "{\"User\":{\"Name\":\"Owner\",\"Id\":\"aaaabbbbccccddddeeeeffff00001111\"},\"SessionInfo\":{},"
                           "\"AccessToken\":\"tok/en+v=\",\"ServerId\":\"0123456789abcdef0123456789abcdef\"}", url);
    if (strstr(url, "/Users/AuthenticateByName"))
        return answer(401, strstr(body, "\"Pw\":\"pin-me\"") ? "{\"Message\":\"PIN required\"}"
                                                         : "{\"Message\":\"Invalid username or password\"}", url);
    if (strstr(url, "/Users/Public"))
        return answer(200, "[{\"Name\":\"Kids\",\"Id\":\"k1\",\"PrimaryImageTag\":\"av\",\"HasPassword\":true}]", url);
    if (strstr(url, "/UserItems/Resume"))
        return answer(200, "{\"Items\":[{\"Id\":\"m1\",\"Name\":\"Old movie\",\"Type\":\"Movie\",\"UserData\":{\"LastPlayedDate\":\"2026-11-01T10:00:00.000Z\"}},"
                           "{\"Id\":\"e5\",\"Name\":\"Ep 5\",\"Type\":\"Episode\",\"SeriesId\":\"s9\",\"UserData\":{\"LastPlayedDate\":\"2026-12-01T10:00:00.000Z\"}}]}", url);
    if (strstr(url, "/Shows/NextUp"))
        return answer(200, "{\"Items\":[{\"Id\":\"e6\",\"Name\":\"Ep 6\",\"Type\":\"Episode\",\"SeriesId\":\"s9\"},"
                           "{\"Id\":\"x2\",\"Name\":\"Other\",\"Type\":\"Episode\",\"SeriesId\":\"s2\",\"PremiereDate\":\"2026-11-20T00:00:00.000Z\","
                           "\"aiostreams\":{\"showWatchedAt\":\"2026-11-15T00:00:00.000Z\"}}]}", url);
    if (strstr(url, "/DisplayPreferences/aiostreams-web") && !strcmp(method, "GET"))
        return answer(200, "{\"Id\":\"aiostreams-web\",\"CustomPrefs\":{\"autoPlayFirst\":\"1\",\"saved\":\"1\"},\"Client\":\"aiostreams-web\"}", url);
    if (strstr(url, "/UserViews"))
        return answer(200, "{\"Items\":[{\"Name\":\"Movies\",\"Id\":\"v1\",\"Type\":\"CollectionFolder\",\"CollectionType\":\"movies\"},"
                           "{\"Name\":\"Live TV\",\"Id\":\"v2\",\"CollectionType\":\"livetv\"},"
                           "{\"Name\":\"Anime\",\"Id\":\"v3\",\"CollectionType\":\"tvshows\",\"aiostreams\":{\"genreRequired\":true}}],"
                           "\"TotalRecordCount\":3,\"StartIndex\":0}", url);
    if (strstr(url, "/Genres?"))
        return answer(200, "{\"Items\":[{\"Name\":\"Action\",\"Id\":\"g1\"},{\"Name\":\"None\",\"Id\":\"g0\"}],\"TotalRecordCount\":2}", url);
    if (strstr(url, "/PlaybackInfo"))
        return answer(200, "{\"MediaSources\":[{\"Protocol\":\"Http\",\"Id\":\"item1\",\"Path\":\"https://cdn.example/f.mkv\","
                           "\"Type\":\"Default\",\"Container\":\"mkv\",\"Size\":1234567890,\"Name\":\"RD+ 2160p\",\"Bitrate\":25000000,"
                           "\"aiostreams\":{\"name\":\"[RD+] AIO\\n2160p\",\"description\":\"Movie.2160p.mkv\\n1.1 GB\",\"addon\":\"Torrentio\","
                           "\"service\":\"realdebrid\",\"release\":\"r1\",\"cached\":true,\"id\":\"msidA\"},"
                           "\"MediaStreams\":[{\"Type\":\"Subtitle\",\"Index\":3,\"Language\":\"eng\",\"DisplayTitle\":\"English\","
                           "\"IsExternal\":true,\"DeliveryMethod\":\"External\",\"DeliveryUrl\":\"/Videos/item1/msidA/Subtitles/1000/0/Stream.srt?ApiKey=t\"}]},"
                           "{\"Id\":\"msidB\",\"Type\":\"Default\",\"Name\":\"B\",\"Container\":\"mp4\",\"aiostreams\":{\"release\":\"r2\",\"service\":\"torbox\"}},"
                           "{\"Id\":\"msidN\",\"Type\":\"Placeholder\",\"Name\":\"No streams found\",\"Path\":\"/static/x\"}],"
                           "\"PlaySessionId\":\"psid9\"}", url);
    if (strstr(url, "/Items?"))
        return answer(200, "{\"Items\":[{\"Name\":\"Ep 2\",\"Id\":\"e2\",\"Type\":\"Episode\",\"SeriesId\":\"s1\",\"SeriesName\":\"Show\","
                           "\"IndexNumber\":2,\"ParentIndexNumber\":1,\"ImageTags\":{\"Primary\":\"TAG/+1\"},\"SeriesPrimaryImageTag\":\"STAG\","
                           "\"Genres\":[\"Drama\",\"Crime\"],\"UserData\":{\"PlaybackPositionTicks\":6000000000,\"Played\":false,\"IsFavorite\":true}}],"
                           "\"TotalRecordCount\":7,\"StartIndex\":0}", url);
    if (strstr(url, "/Shows/s1/Episodes"))
        return answer(200, "{\"Items\":[{\"Name\":\"Ep 2\",\"Id\":\"e2\",\"Type\":\"Episode\",\"SeriesId\":\"s1\"},"
                           "{\"Name\":\"Ep 3\",\"Id\":\"e3\",\"Type\":\"Episode\",\"SeriesId\":\"s1\"}],\"TotalRecordCount\":2}", url);
    if (strstr(url, "/Users/Me"))
        return answer(200, "{\"Id\":\"u\",\"Configuration\":{\"EnableNextEpisodeAutoPlay\":false,\"SubtitleMode\":\"Smart\","
                           "\"AudioLanguagePreference\":\"OriginalLanguage\"}}", url);
    if (strstr(url, "/Sessions/Playing") || strstr(url, "/UserData") || strstr(url, "/Users/Configuration") ||
        strstr(url, "/DisplayPreferences/") || strstr(url, "/Rating"))
        return answer(204, NULL, url);
    return answer(0, NULL, NULL);
}

static int selftest(void)
{
    char c[AIO_MAX_CANDIDATES][AIO_URL_LEN], buf[4096];
    /* addresses (servers.ts findServer) */
    assert(aio_address_candidates("  my.host.com  ", c) == 4);
    assert(!strcmp(c[0], "https://my.host.com/jellyfin") && !strcmp(c[1], "https://my.host.com"));
    assert(!strcmp(c[2], "http://my.host.com/jellyfin") && !strcmp(c[3], "http://my.host.com"));
    assert(aio_address_candidates("http://10.0.0.5:3000/", c) == 2 && !strcmp(c[0], "http://10.0.0.5:3000/jellyfin"));
    assert(aio_address_candidates("https://h.com/jellyfin/web/index.html", c) == 1 && !strcmp(c[0], "https://h.com/jellyfin"));
    assert(aio_address_candidates("https://h.com/jellyfin/web/", c) == 1 && !strcmp(c[0], "https://h.com/jellyfin"));
    assert(aio_address_candidates("stremio://h.com/stremio/uu-id/ENC/manifest.json", c) == 1 &&
           !strcmp(c[0], "https://h.com/jellyfin/uu-id/ENC"));
    assert(aio_address_candidates("https://h.com/stremio/uu/ENC/v/abc/manifest.json?x=1", c) == 1 &&
           !strcmp(c[0], "https://h.com/jellyfin/uu/ENC"));
    assert(aio_address_candidates("https://h.com/jellyfin/p/abcdefghij", c) == 1 && !strcmp(c[0], "https://h.com/jellyfin/p/abcdefghij"));
    assert(aio_address_candidates("https://user:pw@h.com", c) == 2 && !strcmp(c[0], "https://h.com/jellyfin"));
    assert(aio_address_candidates("ftp://h.com", c) == 0 && aio_address_candidates("   ", c) == 0 &&
           aio_address_candidates("https:///x", c) == 0);

    /* auth header (core/src/jellyfin/auth.ts parseMediaBrowserHeader) */
    AioSession s;
    aio_session_init(&s);
    assert(strlen(s.device_id) == 32);
    memcpy(s.device_id, "00112233445566778899aabbccddeeff", 33);
    assert(aio_auth_header(&s, buf, sizeof buf) == 0);
    assert(!strcmp(buf, "Authorization: MediaBrowser Client=\"AIOStreams webOS\", Device=\"LG%20webOS%20TV\", "
                        "DeviceId=\"00112233445566778899aabbccddeeff\", Version=\"0.1.0\""));
    assert(aio_auth_header(&s, buf, 20) == AIO_ERR_ARG);

    /* the server, Quick Connect and the saved session, against canned answers */
    AioErr e = {0};
    net_mock = mock;
    assert(aio_find_server(&s, "my.host.com", &e) == AIO_OK);
    assert(!strcmp(s.base, "https://my.host.com/jellyfin") && !strcmp(s.server_name, "Home AIO") && s.is_aiostreams &&
           s.features == (AIO_F_CLIENT_HINTS | AIO_F_VERSIONS));
    assert(aio_find_server(&s, "other.host", &e) == AIO_ERR_NOSERVER);
    int on = 0;
    assert(aio_qc_enabled(&s, &on, &e) == 0 && on);
    AioQuickConnect qc;
    assert(aio_qc_initiate(&s, &qc, &e) == 0 && !strcmp(qc.code, "042137") && !qc.authenticated);
    assert(aio_qc_poll(&s, &qc, &e) == 0 && qc.authenticated);
    assert(aio_qc_finish(&s, &qc, &e) == 0 && aio_signed_in(&s) && !strcmp(s.user_name, "Owner"));
    assert(strstr(last_body, "\"Secret\":\"sEcReT_x\""));
    assert(aio_sign_in(&s, "x", "y", &e) == AIO_ERR_AUTH && !strcmp(e.msg, "Invalid username or password") && !aio_signed_in(&s));
    assert(aio_sign_in(&s, "x", "pin-me", &e) == AIO_ERR_PIN);
    AioUser *users;
    int nu;
    assert(aio_public_users(&s, &users, &nu, &e) == 0 && nu == 1 && !strcmp(users[0].needs, "password") &&
           !strcmp(users[0].avatar, "https://my.host.com/jellyfin/Users/k1/Images/Primary?tag=av&maxWidth=256"));
    free(users);
    assert(aio_qc_finish(&s, &qc, &e) == 0);

    /* home */
    AioItemList l;
    assert(aio_views(&s, &l, &e) == 0 && l.count == 2 && !strcmp(l.items[1].name, "Anime") && l.items[1].genre_required);
    assert(strstr(last_auth, "Token=\"tok/en+v=\""));
    AioItem view = l.items[1];
    AioItemList page;
    assert(aio_view_items(&s, &view, NULL, 0, 30, &page, &e) == 0);
    assert(strstr(last_url, "/Items?userId=aaaabbbbccccddddeeeeffff00001111&ParentId=v3&IncludeItemTypes=Series&GenreIds=g0&Recursive=true&StartIndex=0&Limit=30"));
    AioItem *it = &page.items[0];
    assert(page.total == 7 && it->position_ticks == 6000000000LL && it->favorite && !strcmp(it->genres, "Drama, Crime"));
    assert(aio_poster_url(&s, it, 300, buf, sizeof buf) &&
           !strcmp(buf, "https://my.host.com/jellyfin/Items/s1/Images/Primary?tag=STAG&maxWidth=320&quality=90"));
    assert(aio_landscape_url(&s, it, 0, buf, sizeof buf) && !strcmp(buf, "https://my.host.com/jellyfin/Items/e2/Images/Primary?tag=TAG%2F%2B1"));
    assert(aio_image_url(&s, "x", "Backdrop", "t", 1280, buf, sizeof buf) &&
           !strcmp(buf, "https://my.host.com/jellyfin/Items/x/Images/Backdrop/0?tag=t&maxWidth=1280&quality=90"));
    assert(aio_image_url(&s, "x", "Backdrop", NULL, 1280, buf, sizeof buf) == 0 && !buf[0]);
    AioItem next;
    int found;
    assert(aio_next_episode(&s, it, &next, &found, &e) == 0 && found && !strcmp(next.id, "e3"));
    assert(strstr(last_url, "/Shows/s1/Episodes?userId=") && strstr(last_url, "&StartItemId=e2&Limit=2"));
    aio_item_free(&next);
    aio_items_free(&page);
    aio_items_free(&l);
    assert(aio_search(&s, "the wire", &l, &e) == 0 && strstr(last_url, "SearchTerm=the%20wire"));
    aio_items_free(&l);
    /* Continue Watching: e6 drops (its show is in Resume); x2 (show watched 11-15, aired 11-20) sorts between */
    assert(aio_continue_watching(&s, &l, &e) == 0 && l.count == 3);
    assert(!strcmp(l.items[0].id, "e5") && !strcmp(l.items[1].id, "x2") && !strcmp(l.items[2].id, "m1"));
    assert(l.items[0].watched_at == 1796119200LL); /* 2026-12-01T10:00:00Z */
    aio_items_free(&l);

    /* streams and the play URL (playback.ts, core media.ts buildMediaSource, web stream.ts) */
    AioStreams st;
    assert(aio_streams(&s, "item1", 0, &st, &e) == 0 && st.count == 3 && !strcmp(st.play_session_id, "psid9"));
    assert(strstr(last_url, "MediaSourceFields=Id%2CType%2CName%2CPath"));
    assert(strstr(last_body, "\"Fresh\":true") && strstr(last_body, "\"SkipSubtitles\":true") && strstr(last_body, "\"AllVersions\":true"));
    assert(!strstr(last_body, "EnableRequiredHttpHeaders"));
    AioSource *a = &st.sources[0], *b = &st.sources[1];
    assert(!strcmp(a->id, "msidA") && a->size == 1234567890LL && a->bitrate == 25000000 && a->cached == 1);
    assert(!strcmp(a->title, "[RD+] AIO\n2160p") && !strcmp(a->container, "mkv") && st.sources[2].placeholder);
    assert(!strcmp(a->tracks[0].url, "https://my.host.com/jellyfin/Videos/item1/msidA/Subtitles/1000/0/Stream.srt?ApiKey=t"));
    assert(aio_play_url(&s, "item1", a, buf, sizeof buf) == 0 && !strcmp(buf, "https://cdn.example/f.mkv"));
    assert(aio_play_url(&s, "item1", b, buf, sizeof buf) == 0 &&
           !strcmp(buf, "https://my.host.com/jellyfin/Videos/item1/stream?static=true&MediaSourceId=msidB&ApiKey=tok%2Fen%2Bv%3D"));
    assert(aio_play_url(&s, "item1", &st.sources[2], buf, sizeof buf) == AIO_ERR_ARG);
    assert(aio_find_version(&s, "item1", &st) == -1);
    AioSource moved = *b;
    moved.id = "gone";
    aio_remember_version(&s, "item1", &moved);              /* id gone: found by release + service */
    assert(aio_find_version(&s, "item1", &st) == 1);
    aio_remember_version(&s, "item1", a);
    assert(aio_find_version(&s, "item1", &st) == 0 && !strcmp(s.last[0].source_id, "msidA") && !s.last[1].item_id[0]);
    aio_streams_free(&st);
    assert(aio_stream_detail(&s, "item1", "msidB", 0, &st, &e) == 0 && !strcmp(st.sources[0].id, "msidB"));
    assert(strstr(last_body, "\"MediaSourceId\":\"msidB\"") && !strstr(last_url, "MediaSourceFields"));
    aio_streams_free(&st);

    /* reports, user data, preferences */
    AioPlayReport r = {"item1", "msidA", "psid9", 61000, 0, 1, AIO_TRACK_UNSET, -1};
    assert(aio_report_progress(&s, &r, "Pause") == 0 && strstr(last_url, "/Sessions/Playing/Progress"));
    assert(strstr(last_body, "\"PositionTicks\":610000000") && strstr(last_body, "\"IsPaused\":true") &&
           strstr(last_body, "\"SubtitleStreamIndex\":-1") && !strstr(last_body, "AudioStreamIndex") &&
           strstr(last_body, "\"EventName\":\"Pause\"") && strstr(last_body, "\"PlaySessionId\":\"psid9\""));
    assert(aio_set_favourite(&s, "e2", 0, &e) == 0 && strstr(last_url, "/UserItems/e2/UserData?userId=") &&
           !strcmp(last_body, "{\"IsFavorite\":false}"));
    AioPrefs p;
    assert(aio_prefs_get(&s, &p, &e) == 0 && !p.next_episode_autoplay && !strcmp(p.subtitle_mode, "Smart") && p.remember_audio);
    assert(aio_prefs_set_bool(&s, "EnableNextEpisodeAutoPlay", 1, &e) == 0 &&
           !strcmp(last_body, "{\"EnableNextEpisodeAutoPlay\":true}") && strstr(last_url, "/Users/Configuration?userId="));

    AioPair *kv;
    int nkv;
    assert(aio_custom_prefs_get(&s, "aiostreams-web", &kv, &nkv, &e) == 0 && nkv == 2 && !strcmp(kv[0].key, "autoPlayFirst") &&
           !strcmp(kv[0].value, "1"));
    assert(aio_custom_prefs_set(&s, "aiostreams-web", kv, nkv, &e) == 0 &&
           strstr(last_url, "/DisplayPreferences/aiostreams-web?client=aiostreams-web&userId=") &&
           !strcmp(last_body, "{\"Id\":\"aiostreams-web\",\"Client\":\"aiostreams-web\",\"CustomPrefs\":{\"autoPlayFirst\":\"1\",\"saved\":\"1\"}}"));
    aio_pairs_free(kv, nkv);
    assert(aio_set_dropped(&s, "s1", 1, &e) == 0 && strstr(last_url, "/UserItems/s1/Rating?userId=") && strstr(last_url, "&Likes=false"));
    assert(aio_set_rating(&s, "s1", -1, &e) == 0 && !strcmp(last_method, "DELETE"));

    /* save / load round trip, mode 0600 */
    char path[] = "/tmp/aio-selftest-XXXXXX";
    int fd = mkstemp(path);
    assert(fd >= 0);
    close(fd);
    assert(aio_save(&s, path) == 0);
    char cmd[256];
    snprintf(cmd, sizeof cmd, "test \"$(stat -f %%Lp %s)\" = 600", path);
    assert(system(cmd) == 0);
    AioSession t;
    assert(aio_load(&t, path) == 0 && !strcmp(t.token, s.token) && !strcmp(t.device_id, s.device_id) &&
           !strcmp(t.base, s.base) && t.features == s.features && !strcmp(t.device_name, "LG webOS TV") && !strcmp(t.last[0].release, "r1"));
    unlink(path);
    assert(aio_load(&t, path) == AIO_ERR_IO && strlen(t.device_id) == 32);

    unsigned char webp[] = "RIFF\0\0\0\0WEBPVP8 ", jpg[] = {0xFF, 0xD8, 0xFF, 0xE0};
    assert(aio_image_kind(webp, 16) == AIO_IMG_WEBP && aio_image_kind(jpg, 4) == AIO_IMG_JPEG);
    net_mock = NULL;
    printf("selftest ok (%d canned requests)\n", mock_calls);
    return 0;
}

int main(int argc, char **argv)
{
    net_init();
    const char *c = argc > 1 ? argv[1] : "";
    if (!strcmp(c, "selftest")) return selftest();
    if (!strcmp(c, "info") && argc == 3) return cmd_info(argv[2]);
    if (!strcmp(c, "qc") && argc == 4) return cmd_qc(argv[2], argv[3]);
    if (!strcmp(c, "home") && argc == 3) return cmd_home(argv[2]);
    if (!strcmp(c, "item") && argc == 4) return cmd_item(argv[2], argv[3]);
    if (!strcmp(c, "streams") && argc == 4) return cmd_streams(argv[2], argv[3]);
    if (!strcmp(c, "url") && argc == 5) return cmd_url(argv[2], argv[3], argv[4]);
    fprintf(stderr, "usage: aio-cli info <server> | qc <server> <session.json> | home <session.json> |\n"
                    "       item <session.json> <id> | streams <session.json> <id> | url <session.json> <id> <sourceId> | selftest\n");
    return 2;
}
