// Host check of src/player/soundcloud.c with a faked HTTP: the client id, resolving a track, listing a profile with a
// playlist that names a track only by its id, one sync at a time, and the JSON string reader at the end of a text.
//   make build/test/soundcloud && ./build/test/soundcloud
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define SC_CACHE "build/test/sc_client_id.txt"
#include "../src/player/soundcloud.c"

#define ID "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdef"

static volatile int g_inside, g_release = 1;
static int g_requests;

static long answer(const char *url, char *out, size_t cap, size_t *len) {
    const char *body = NULL;
    g_requests++;
    if (!strcmp(url, "https://soundcloud.com/"))
        body = "<script crossorigin src=\"https://a-v2.sndcdn.com/assets/0-abc.js\"></script>";
    else if (strstr(url, "/assets/0-abc.js")) body = "var a={client_id:\"" ID "\",x:1}";
    else if (strstr(url, "/resolve?url=https%3A%2F%2Fsoundcloud.com%2Fdemo-artist&")) body = "{\"id\":4711,\"kind\":\"user\",\"username\":\"Demo Artist\"}";
    else if (strstr(url, "/resolve?url=https%3A%2F%2Fsoundcloud.com%2Fother-band%2Fsets%2Flive&"))
        body = "{\"kind\":\"playlist\",\"id\":5,\"title\":\"Live Sets\",\"user\":{\"username\":\"Other Band\"},\"tracks\":["
               "{\"title\":\"Night Bus\",\"permalink_url\":\"https://soundcloud.com/demo-artist/night-bus\",\"user\":{\"username\":\"Demo Artist\"}},"
               "{\"id\":816}]}";
    else if (strstr(url, "/tracks?client_id=" ID "&ids=816") || strstr(url, "/tracks?ids=816&"))
        body = "[{\"title\":\"Encore\",\"permalink_url\":\"https://soundcloud.com/other-band/encore\",\"user\":{\"username\":\"Other Band\"}}]";
    else if (strstr(url, "/search/tracks?q=night%20bus&"))
        body = "{\"collection\":[{\"title\":\"Night Bus\",\"permalink_url\":\"https://soundcloud.com/demo-artist/night-bus\",\"full_duration\":61000,\"user\":{\"username\":\"Demo Artist\"}},"
               "{\"title\":\"Night Bus\",\"permalink_url\":\"https://soundcloud.com/demo-artist/night-bus\",\"user\":{\"username\":\"Demo Artist\"}},"
               "{\"title\":\"Thirty seconds\",\"permalink_url\":\"https://soundcloud.com/demo-artist/snip\",\"policy\":\"SNIP\",\"user\":{\"username\":\"Demo Artist\"}},"
               "{\"title\":\"Locked\",\"permalink_url\":\"https://soundcloud.com/demo-artist/locked\",\"media\":{\"transcodings\":[{\"format\":{\"protocol\":\"ctr-encrypted-hls\"}}]},\"user\":{\"username\":\"Demo Artist\"}},"
               "{\"title\":\"Elsewhere\",\"permalink_url\":\"https://evil.example/x\",\"user\":{\"username\":\"X\"}}]}";
    else if (strstr(url, "/users/4711/likes?"))
        body = "{\"collection\":[{\"track\":{\"title\":\"Encore\",\"permalink_url\":\"https://soundcloud.com/other-band/encore\",\"user\":{\"username\":\"Other Band\"}}},{\"playlist\":{\"title\":\"P\"}}]}";
    else if (strstr(url, "/tracks/7/related?"))
        body = "{\"collection\":[{\"title\":\"Encore\",\"permalink_url\":\"https://soundcloud.com/other-band/encore\",\"user\":{\"username\":\"Other Band\"}}]}";
    else if (strstr(url, "/resolve?url=https%3A%2F%2Fsoundcloud.com%2Fbig&")) body = "{\"id\":99,\"kind\":\"user\",\"username\":\"Big\"}";
    else if (strstr(url, "/resolve?url=https%3A%2F%2Fsoundcloud.com%2Fbig%2Ftrack-1&")) body = "{\"id\":7,\"kind\":\"track\"}";
    else if (strstr(url, "/stream/users/99?")) {         /* more tracks than one source may bring */
        static char big[200000];
        size_t o = (size_t)snprintf(big, sizeof big, "{\"collection\":[");
        for (int i = 0; i < 650; i++)
            o += (size_t)snprintf(big + o, sizeof big - o, "%s{\"track\":{\"title\":\"T%d\",\"permalink_url\":\"https://soundcloud.com/big/t%d\","
                                  "\"user\":{\"username\":\"Big\"}}}", i ? "," : "", i, i);
        snprintf(big + o, sizeof big - o, "],\"next_href\":null}");
        body = big;
    }
    else if (strstr(url, "/stream/users/4711?")) {
        g_inside = 1;
        while (!g_release) usleep(1000);
        body = "{\"collection\":["
               "{\"track\":{\"title\":\"First Light\",\"permalink_url\":\"https://soundcloud.com/demo-artist/first-light\","
               "\"user\":{\"username\":\"Demo Artist\",\"avatar_url\":\"https://img.example/a-large.jpg\"},"
               "\"display_date\":\"2026-03-01T10:00:00Z\"}},"
               "{\"playlist\":{\"tracks\":[{\"title\":\"Night Bus\",\"permalink_url\":\"https://soundcloud.com/demo-artist/night-bus\","
               "\"user\":{\"username\":\"Demo Artist\"},\"artwork_url\":\"https://img.example/n-large.jpg\"},{\"id\":815}]}},"
               "{\"track\":{\"title\":\"First Light\",\"permalink_url\":\"https://soundcloud.com/demo-artist/first-light\"}}],"
               "\"next_href\":null}";
    } else if (strstr(url, "/tracks?client_id=" ID "&ids=815"))
        body = "[{\"title\":\"Harbour: Dawn\",\"permalink_url\":\"https://soundcloud.com/other-band/harbour\",\"user\":{\"username\":\"Other Band\"}}]";
    else if (strstr(url, "/resolve?url=https%3A%2F%2Fsoundcloud.com%2Fdemo-artist%2Ffirst-light&"))
        body = "{\"title\":\"First Light\",\"waveform_url\":\"https://wave.sndcdn.com/abc_m.json\",\"full_duration\":215000,\"user\":{\"username\":\"Demo Artist\"},\"media\":{\"transcodings\":["
               "{\"url\":\"https://api-v2.soundcloud.com/media/soundcloud:tracks:1/abc/stream/hls\",\"preset\":\"mp3_0_0\",\"format\":{\"protocol\":\"hls\"}},"
               "{\"url\":\"https://api-v2.soundcloud.com/media/soundcloud:tracks:1/abc/stream/progressive\",\"format\":{\"protocol\":\"progressive\"}}]},"
               "\"track_authorization\":\"tok\"}";
    else if (strstr(url, "/media/soundcloud:tracks:1/abc/stream/progressive?client_id=" ID "&track_authorization=tok"))
        body = "{\"url\":\"https://cf-media.example/first-light.mp3?sig\\u0026x=1\"}";
    else if (!strcmp(url, "https://wave.sndcdn.com/abc_m.json")) {
        static char w[6000];
        size_t o = (size_t)snprintf(w, sizeof w, "{\"width\":480,\"height\":200,\"samples\":[");
        for (int i = 0; i < 480; i++) o += (size_t)snprintf(w + o, sizeof w - o, "%s%d", i ? "," : "", i < 240 ? 100 : i % 2 ? 200 : 60);
        snprintf(w + o, sizeof w - o, "]}");
        body = w;
    }
    else if (strstr(url, "https://img.example/")) {
        memset(out, 'J', 200);
        *len = 200;
        return 200;
    }
    if (!body) return 404;
    size_t n = strlen(body);
    if (n + 1 > cap) return -1;
    memcpy(out, body, n + 1);
    *len = n;
    return 200;
}

long http_fetch(void **keep, const char *url, char *out, size_t cap, size_t *len) {
    size_t n = 0;
    *keep = (void *)1;
    long st = answer(url, out, cap, &n);
    if (len) *len = n;
    return st;
}
void http_keep_close(void **keep) { *keep = NULL; }
long http_get(const char *url, char *out, size_t cap) { size_t n; return answer(url, out, cap, &n); }

static void *sync_in_thread(void *dir) { return (void *)(intptr_t)sc_sync(dir); }

static char *slurp(const char *path) {
    static char text[4096];
    FILE *f = fopen(path, "r");
    size_t n = f ? fread(text, 1, sizeof text - 1, f) : 0;
    if (f) fclose(f);
    text[n] = 0;
    return text;
}

int main(void) {
    char dir[] = "build/test/scXXXXXX", path[300];
    assert(mkdtemp(dir));
    remove(SC_CACHE);

    /* the JSON string reader: a lone quote at the very end of the text reads as nothing */
    char *tail = malloc(2), out[160];
    memcpy(tail, "\"", 2);
    assert(jstring(tail, out, sizeof out) == 0 && !out[0]);
    free(tail);
    assert(jstring("\"a\\u00e9b\"", out, sizeof out) == 1 && !strcmp(out, "a\xc3\xa9" "b"));

    /* a track page: its progressive MP3, its name and its length */
    char media[512], title[200];
    int hls = -1;
    long ms = -1;
    assert(sc_resolve("https://soundcloud.com/demo-artist/first-light", media, sizeof media, title, sizeof title, &hls, &ms) == 0);
    assert(!strcmp(media, "https://cf-media.example/first-light.mp3?sig&x=1") && hls == 0 && ms == 215000);
    assert(!strcmp(title, "Demo Artist - First Light"));
    assert(!strcmp(slurp(SC_CACHE), ID));                    /* the client id is kept for the next time */
    assert(sc_resolve("https://soundcloud.com/nobody/nothing", media, sizeof media, title, sizeof title, &hls, &ms) == -1 && ms == 0);

    /* words, and links to a track, a playlist, what a profile likes; what is similar to a track */
    static struct sc_track hit[8];
    assert(sc_find("night bus", hit, 8) == 1 && !strcmp(hit[0].name, "Demo Artist - Night Bus") && !strcmp(hit[0].artist, "Demo Artist") && hit[0].secs == 61);
    assert(sc_find("https://m.soundcloud.com/demo-artist/first-light?si=1&utm_source=x", hit, 8) == 0);   /* its answer names no address */
    assert(sc_find("https://soundcloud.com/other-band/sets/live", hit, 8) == 2 && !strcmp(hit[1].title, "Encore"));
    assert(sc_find("https://soundcloud.com/other-band/sets/live", hit, 1) == 1);
    assert(sc_find("https://www.soundcloud.com/demo-artist/likes/", hit, 8) == 1 && !strcmp(hit[0].title, "Encore"));
    assert(sc_find("https://soundcloud.com/nobody", hit, 8) == -1);
    assert(sc_related("https://soundcloud.com/big/track-1", hit, 8) == 1 && !strcmp(hit[0].page, "https://soundcloud.com/other-band/encore"));

    /* a profile: own tracks and a playlist, a duplicate once, a track named only by its id asked for afterwards */
    snprintf(path, sizeof path, "%s/soundcloud.txt", dir);
    FILE *f = fopen(path, "w");
    fputs("https://soundcloud.com/demo-artist\nhttps://evil.example/x\nhttps://soundcloud.com/other-band/sets/live\nhttps://soundcloud.com/nobody\n"
          "https://soundcloud.com/big/track-1\n", f);
    fclose(f);
    g_release = 0;
    pthread_t t;
    assert(!pthread_create(&t, NULL, sync_in_thread, dir));
    while (!g_inside) usleep(1000);
    int before = g_requests;
    assert(sc_sync(dir) == -1 && g_requests == before);    /* a second sync while the first runs: nothing happens */
    g_release = 1;
    void *rc;
    pthread_join(t, &rc);
    /* a profile, a playlist (whose first track the profile listed already, whose second came only as an id), an
       address that does not resolve and one that is a single track */
    assert((intptr_t)rc == 4);
    snprintf(path, sizeof path, "%s/soundcloud.list", dir);
    assert(!strcmp(slurp(path), "Demo Artist - First Light=https://soundcloud.com/demo-artist/first-light\n"
                                "Demo Artist - Night Bus=https://soundcloud.com/demo-artist/night-bus\n"
                                "Other Band - Harbour_ Dawn=https://soundcloud.com/other-band/harbour\n"
                                "Other Band - Encore=https://soundcloud.com/other-band/encore\n"));
    snprintf(path, sizeof path, "%s/soundcloud.dates", dir);
    assert(!strcmp(slurp(path), "2026-03-01\n\n\n\n"));
    snprintf(path, sizeof path, "%s/soundcloud.parts", dir);    /* artist, title and source apart */
    assert(!strcmp(slurp(path), "Demo Artist\tFirst Light\tDemo Artist\nDemo Artist\tNight Bus\tDemo Artist\n"
                                "Other Band\tHarbour: Dawn\tDemo Artist\nOther Band\tEncore\tLive Sets\n"));
    snprintf(path, sizeof path, "%s/soundcloud.sources", dir);
    assert(!strcmp(slurp(path), "https://soundcloud.com/demo-artist\tDemo Artist\t3\t\n"
                                "https://soundcloud.com/other-band/sets/live\tLive Sets\t1\t\n"
                                "https://soundcloud.com/nobody\thttps://soundcloud.com/nobody\t0\tunreachable\n"
                                "https://soundcloud.com/big/track-1\thttps://soundcloud.com/big/track-1\t0\tunknown\n"));
    /* what the player reads back after a restart: the stored parts of the fourth line */
    snprintf(path, sizeof path, "%s/soundcloud.parts", dir);
    f = fopen(path, "r");
    char line[300], ar[96], ti[160], so[96];
    for (int i = 0; i < 4; i++) assert(fgets(line, sizeof line, f));
    fclose(f);
    sc_parts("Other Band - Encore", line, ar, sizeof ar, ti, sizeof ti, so, sizeof so);
    assert(!strcmp(ar, "Other Band") && !strcmp(ti, "Encore") && !strcmp(so, "Live Sets"));
    sc_parts("Old Name - Old Song - Live", NULL, ar, sizeof ar, ti, sizeof ti, so, sizeof so);   /* synced before: the name split */
    assert(!strcmp(ar, "Old Name") && !strcmp(ti, "Old Song - Live") && !so[0]);
    sc_parts("Untitled Mix", NULL, ar, sizeof ar, ti, sizeof ti, so, sizeof so);
    assert(!ar[0] && !strcmp(ti, "Untitled Mix"));
    sc_parts("A - B", "\tOnly Title\tX", ar, sizeof ar, ti, sizeof ti, so, sizeof so);
    assert(!ar[0] && !strcmp(ti, "Only Title") && !strcmp(so, "X"));

    /* splitting a track's title */
    sc_split_title("KORV\xCE\x9E" "N @ DuskRoom [30.11.2025]", "uploader", ar, sizeof ar, ti, sizeof ti);
    assert(!strcmp(ar, "KORV\xCE\x9E" "N") && !strcmp(ti, "DuskRoom [30.11.2025]"));
    sc_split_title("Kreis Nord @ NEST L\xC3\xBC" "beck Nov 2016", "u", ar, sizeof ar, ti, sizeof ti);
    assert(!strcmp(ar, "Kreis Nord") && !strcmp(ti, "NEST L\xC3\xBC" "beck Nov 2016"));
    sc_split_title("tomvelde - Tom Velde  Wiesenpfad  Gather16", "u", ar, sizeof ar, ti, sizeof ti);
    assert(!strcmp(ar, "tomvelde") && !strcmp(ti, "Tom Velde Wiesenpfad Gather16"));
    sc_split_title("A_B @ C - D", "u", ar, sizeof ar, ti, sizeof ti);          /* " - " before " @ " before "_" */
    assert(!strcmp(ar, "A_B @ C") && !strcmp(ti, "D"));
    sc_split_title("A_B @ C", "u", ar, sizeof ar, ti, sizeof ti);
    assert(!strcmp(ar, "A_B") && !strcmp(ti, "C"));
    sc_split_title("Night \xE2\x80\x93 Bus", "u", ar, sizeof ar, ti, sizeof ti);   /* an en dash */
    assert(!strcmp(ar, "Night") && !strcmp(ti, "Bus"));
    sc_split_title("First Light", "Demo Artist", ar, sizeof ar, ti, sizeof ti);    /* no separator: the uploader */
    assert(!strcmp(ar, "Demo Artist") && !strcmp(ti, "First Light"));
    sc_split_title(" - Intro", "Up", ar, sizeof ar, ti, sizeof ti);             /* an empty part: no split there */
    assert(!strcmp(ar, "Up") && !strcmp(ti, "- Intro"));
    sc_split_title("_hidden_", "Up", ar, sizeof ar, ti, sizeof ti);
    assert(!strcmp(ar, "Up") && !strcmp(ti, "_hidden_"));

    /* a source with more tracks than one may bring: the next source still gets its turn */
    char dir2[] = "build/test/scXXXXXX";
    assert(mkdtemp(dir2));
    snprintf(path, sizeof path, "%s/soundcloud.txt", dir2);
    f = fopen(path, "w");
    fputs("https://soundcloud.com/big\nhttps://soundcloud.com/other-band/sets/live\n", f);
    fclose(f);
    assert(sc_sync(dir2) == SC_PER_SOURCE + 2);
    snprintf(path, sizeof path, "%s/soundcloud.sources", dir2);
    assert(!strcmp(slurp(path), "https://soundcloud.com/big\tBig\t600\tcap\nhttps://soundcloud.com/other-band/sets/live\tLive Sets\t2\t\n"));
    snprintf(path, sizeof path, "%s/covers/Demo Artist - Night Bus.jpg", dir);
    assert(!access(path, F_OK));
    snprintf(path, sizeof path, "%s/covers/Other Band - Harbour_ Dawn.jpg", dir);
    assert(access(path, F_OK));                              /* no picture named */
    /* the loudness of a track, in percent; the second call asks nobody, a track without one leaves no file */
    const char *fl = "https://soundcloud.com/demo-artist/first-light";
    assert(sc_wave(dir, fl, "Demo: Light"));
    snprintf(path, sizeof path, "%s/waves/Demo_ Light.json", dir);
    const char *w = slurp(path);
    int nw = 0;
    for (const char *p = w; (p = strpbrk(p, "[,")); p++) { assert(atoi(p + 1) == (nw < SC_WAVE / 2 ? 50 : 100)); nw++; }
    assert(nw == SC_WAVE && w[strlen(w) - 1] == ']');
    int asked = g_requests;
    assert(sc_wave(dir, fl, "Demo: Light") && g_requests == asked);
    assert(!sc_wave(dir, "https://soundcloud.com/nobody/nothing", "Nothing"));
    snprintf(path, sizeof path, "%s/waves/Nothing.json", dir);
    assert(access(path, F_OK));
    puts("ok");
    return 0;
}
