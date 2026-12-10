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
    else if (strstr(url, "/resolve?url=https%3A%2F%2Fsoundcloud.com%2Fdemo-artist&")) body = "{\"id\":4711,\"kind\":\"user\"}";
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
        body = "{\"title\":\"First Light\",\"full_duration\":215000,\"user\":{\"username\":\"Demo Artist\"},\"media\":{\"transcodings\":["
               "{\"url\":\"https://api-v2.soundcloud.com/media/soundcloud:tracks:1/abc/stream/hls\",\"preset\":\"mp3_0_0\",\"format\":{\"protocol\":\"hls\"}},"
               "{\"url\":\"https://api-v2.soundcloud.com/media/soundcloud:tracks:1/abc/stream/progressive\",\"format\":{\"protocol\":\"progressive\"}}]},"
               "\"track_authorization\":\"tok\"}";
    else if (strstr(url, "/media/soundcloud:tracks:1/abc/stream/progressive?client_id=" ID "&track_authorization=tok"))
        body = "{\"url\":\"https://cf-media.example/first-light.mp3?sig\\u0026x=1\"}";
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

    /* a profile: own tracks and a playlist, a duplicate once, a track named only by its id asked for afterwards */
    snprintf(path, sizeof path, "%s/soundcloud.txt", dir);
    FILE *f = fopen(path, "w");
    fputs("https://soundcloud.com/demo-artist\nhttps://evil.example/x\n", f);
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
    assert((intptr_t)rc == 3);
    snprintf(path, sizeof path, "%s/soundcloud.list", dir);
    assert(!strcmp(slurp(path), "Demo Artist - First Light=https://soundcloud.com/demo-artist/first-light\n"
                                "Demo Artist - Night Bus=https://soundcloud.com/demo-artist/night-bus\n"
                                "Other Band - Harbour_ Dawn=https://soundcloud.com/other-band/harbour\n"));
    snprintf(path, sizeof path, "%s/soundcloud.dates", dir);
    assert(!strcmp(slurp(path), "2026-03-01\n\n\n"));
    snprintf(path, sizeof path, "%s/soundcloud.parts", dir);    /* artist and title apart, the title as the API has it */
    assert(!strcmp(slurp(path), "Demo Artist\tFirst Light\nDemo Artist\tNight Bus\nOther Band\tHarbour: Dawn\n"));
    char ar[96], ti[160];
    sc_parts("Other Band - Harbour_ Dawn", "Other Band\tHarbour: Dawn\n", ar, sizeof ar, ti, sizeof ti);
    assert(!strcmp(ar, "Other Band") && !strcmp(ti, "Harbour: Dawn"));
    sc_parts("Old Name - Old Song - Live", NULL, ar, sizeof ar, ti, sizeof ti);   /* synced before: split at the first " - " */
    assert(!strcmp(ar, "Old Name") && !strcmp(ti, "Old Song - Live"));
    sc_parts("Untitled Mix", NULL, ar, sizeof ar, ti, sizeof ti);
    assert(!ar[0] && !strcmp(ti, "Untitled Mix"));
    sc_parts("A - B", "\tOnly Title", ar, sizeof ar, ti, sizeof ti);
    assert(!ar[0] && !strcmp(ti, "Only Title"));
    snprintf(path, sizeof path, "%s/covers/Demo Artist - Night Bus.jpg", dir);
    assert(!access(path, F_OK));
    snprintf(path, sizeof path, "%s/covers/Other Band - Harbour_ Dawn.jpg", dir);
    assert(access(path, F_OK));                              /* no picture named */
    puts("ok");
    return 0;
}
