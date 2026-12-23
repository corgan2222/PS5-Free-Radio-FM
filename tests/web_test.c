// Host check of the web server: starts it on a data folder, plays the player's control port, and talks HTTP to it.
//   cc -Isrc/player -o web_test tests/web_test.c src/player/web.c tests/sc_stub.c -lpthread && ./web_test <empty dir>
// Uses port 19180 + (pid % 500) so two runs on one machine do not collide.
#include <arpa/inet.h>
#include <assert.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "web.h"
#include "radio_version.h"
#include "index_html.h"

static char g_last_cmd[300];

/* The player's side of the control port: answers what the page asks, remembers the rest. */
static void *fake_player(void *arg) {
    (void)arg;
    int s = socket(AF_INET, SOCK_DGRAM, 0), on = 1;
    struct sockaddr_in a, from;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(RADIO_CTL_PORT);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    assert(bind(s, (struct sockaddr *)&a, sizeof a) == 0);
    for (;;) {
        char c[400];
        socklen_t fl = sizeof from;
        ssize_t n = recvfrom(s, c, sizeof c - 1, 0, (struct sockaddr *)&from, &fl);
        if (n <= 0) continue;
        c[n] = 0;
        const char *r = NULL;
        if (!strcmp(c, "status")) r = "playing 3/607 vol 35 He said \"hi\" \\ there";
        else if (!strcmp(c, "time")) r = "75 3600 0 1";
        else if (!strcmp(c, "opts")) r = "play 0 55 1";
        else if (!strcmp(c, "music")) r = "4 10 7 2";
        else snprintf(g_last_cmd, sizeof g_last_cmd, "%s", c);
        if (r) sendto(s, r, strlen(r), 0, (struct sockaddr *)&from, fl);
    }
    return NULL;
}

/* The player's "favs N" for web_favs_json: ten favourites, eight a page. */
static int g_favs_asked;
static int favs_stub(const char *cmd, char *reply, size_t cap) {
    int first = atoi(cmd + 5), m = snprintf(reply, cap, "10 -1");
    g_favs_asked++;
    for (int i = first; i < 10 && i < first + 8; i++) {
        if (i == 0) m += snprintf(reply + m, cap - (size_t)m, "\n0\tMira Sol\tNight Bus\tSoundCloud\tMira Sol - Night Bus\t0\t3");
        else if (i == 1) m += snprintf(reply + m, cap - (size_t)m, "\n1\tHarbour \"FM\"\t\t\tHarbour FM\t2\t0");
        else if (i == 2) m += snprintf(reply + m, cap - (size_t)m, "\nbroken\tline");
        else m += snprintf(reply + m, cap - (size_t)m, "\n2\tF%d\tFolder\tPS5\tF%d\t5\t%d", i, i, i);
    }
    return m;
}
static char g_icon[200];
static const char *g_dir;
/* The address the server sees as its own, and what it logs. */
static volatile unsigned g_ip = 0x0a00002a;
static unsigned fake_ip(void) { return g_ip; }
static char g_logged[300];
static void log_stub(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_logged, sizeof g_logged, fmt, ap);
    va_end(ap);
}
/* The player's fetch: remembers what it was asked; a music entry's picture it stores as a small JPEG, as pic_store would. */
static int icon(int music, const char *name, const char *url) {
    snprintf(g_icon, sizeof g_icon, "%d|%s|%s", music, name, url);
    if (strstr(url, "bad")) return -1;
    if (music) {
        char p[512];
        snprintf(p, sizeof p, "%s/mcovers/%s.jpg", g_dir, name);
        FILE *f = fopen(p, "wb");
        if (!f) return -1;
        fputs("\xff\xd8URL", f);
        fclose(f);
    }
    return 0;
}
/* The size of <dir>/<rel>, -1 when it is not there. */
/* gtaradio.net as the player would fetch it: the playlist, one logo, anything else fails. */
static char g_fetched[200];
static long gta_http(const char *url, char *out, size_t cap, size_t *len) {
    snprintf(g_fetched, sizeof g_fetched, "%s", url);
    const char *body = !strcmp(url, "https://gtaradio.net/streaming") ? "#EXTM3U\n" :
                       !strcmp(url, "https://gtaradio.net/build/games/assets/a-1.webp") ? "RIFFWEBP" : NULL;
    if (!body) return 404;
    *len = strlen(body) < cap ? strlen(body) : cap;
    memcpy(out, body, *len);
    return 200;
}
static long fsize(const char *rel) {
    char p[512];
    struct stat st;
    snprintf(p, sizeof p, "%s/%s", g_dir, rel);
    return stat(p, &st) ? -1 : (long)st.st_size;
}
static int g_checked;
static int check(const char *url, char *why, size_t cap) {
    g_checked++;
    if (!strstr(url, "dead")) return 0;
    snprintf(why, cap, "no \"audio\"");
    return -1;
}

/* Sends `req` as it is, ends the sending side, and reads the whole answer. Returns the HTTP status, 0 for none. */
static int raw(int port, const char *req, size_t len, char *out, size_t cap) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    for (int i = 0; connect(s, (struct sockaddr *)&a, sizeof a); i++) { assert(i < 50); usleep(50000); }
    for (size_t o = 0; o < len;) { ssize_t k = send(s, req + o, len - o, 0); if (k <= 0) break; o += (size_t)k; }
    shutdown(s, SHUT_WR);
    size_t o = 0;
    for (ssize_t k; o < cap - 1 && (k = recv(s, out + o, cap - 1 - o, 0)) > 0;) o += (size_t)k;
    out[o] = 0;
    close(s);
    int status = 0;
    sscanf(out, "HTTP/1.1 %d", &status);
    return status;
}

/* A request as the page sends it: Host a name without a dot, and the page's mark on a POST. */
static int http(int port, const char *method, const char *path, const char *body, char *out, size_t cap) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    for (int i = 0; connect(s, (struct sockaddr *)&a, sizeof a); i++) { assert(i < 50); usleep(50000); }
    char req[4096];
    int n = snprintf(req, sizeof req, "%s %s HTTP/1.1\r\nHost: x\r\n" WEB_MARK ": 1\r\nContent-Length: %zu\r\n\r\n%s", method, path,
                     strlen(body), body);
    send(s, req, (size_t)n, 0);
    size_t o = 0;
    for (ssize_t k; o < cap - 1 && (k = recv(s, out + o, cap - 1 - o, 0)) > 0;) o += (size_t)k;
    out[o] = 0;
    close(s);
    int status = 0;
    sscanf(out, "HTTP/1.1 %d", &status);
    return status;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    signal(SIGPIPE, SIG_IGN);                      /* the server may close while a refused request is still being sent */
    const char *dir = argv[1];
    g_dir = dir;
    int port = 19180 + (int)(getpid() % 500);
    char p[512], out[70000];
    snprintf(p, sizeof p, "%s/web", dir);
    mkdir(p, 0777);
    snprintf(p, sizeof p, "%s/web/index.html", dir);
    FILE *f = fopen(p, "w");
    fputs("<h1>page</h1>", f);
    fclose(f);
    snprintf(p, sizeof p, "%s/stations.txt", dir);
    f = fopen(p, "w");
    fputs("# comment\nDLF|Info=https://example.org/a.mp3\nPlain=http://example.org/b\nbroken line\n", f);
    fclose(f);

    snprintf(p, sizeof p, "%s/soundcloud.list", dir);
    f = fopen(p, "w");
    fputs("A - One=https://soundcloud.com/a/one\nB: \"Two\"=https://soundcloud.com/b/two\n", f);
    fclose(f);
    snprintf(p, sizeof p, "%s/covers", dir);
    mkdir(p, 0777);
    snprintf(p, sizeof p, "%s/covers/B_ _Two_.jpg", dir);   /* the name with : and \" replaced, as the sync stores it */
    f = fopen(p, "w");
    fputs("JPEGDATA", f);
    fclose(f);
    snprintf(p, sizeof p, "%s/icons", dir);
    mkdir(p, 0777);
    snprintf(p, sizeof p, "%s/icons/Plain.jpg", dir);
    f = fopen(p, "w");
    fputs("ICONDATA", f);
    fclose(f);
    snprintf(p, sizeof p, "%s/stations.txt", dir);

    pthread_t t;
    pthread_create(&t, NULL, fake_player, NULL);
    web_own_ip = fake_ip;
    web_log = log_stub;
    assert(web_start(dir, port) == 0);

    {   /* the page: built in; a file on the PS5 only when its version marker is at least the built-in one's */
        static const char mark[] = "<meta name=\"free-radio-version\" content=\"" RADIO_VERSION "\">";
        long built = web_page_version((const char *)g_index_html, g_index_html_len);
        assert(built > 0 && built == web_page_version(mark, sizeof mark - 1));   /* web/index.html names radio_version.h's version */
        static const char v123[] = "<meta name=\"free-radio-version\" content=\"1.2.3\">", bad[] = "<meta name=\"free-radio-version\" content=\"0.9x\">";
        assert(web_page_version(v123, strlen(v123)) == 1002003);
        assert(web_page_version(bad, strlen(bad)) == 0);
        assert(http(port, "GET", "/", "", out, sizeof out) == 200 && strstr(out, mark) && !strstr(out, "<h1>page</h1>"));   /* no marker */
        char pg[512];
        snprintf(pg, sizeof pg, "%s/web/index.html", dir);
        f = fopen(pg, "w");
        fprintf(f, "%s<h1>dev page</h1>", mark);
        fclose(f);
        assert(http(port, "GET", "/", "", out, sizeof out) == 200 && strstr(out, "<h1>dev page</h1>"));
        f = fopen(pg, "w");
        fputs("<meta name=\"free-radio-version\" content=\"0.1\"><h1>old page</h1>", f);
        fclose(f);
        assert(http(port, "GET", "/", "", out, sizeof out) == 200 && strstr(out, mark) && !strstr(out, "<h1>old page</h1>"));
        remove(pg);
        assert(http(port, "GET", "/", "", out, sizeof out) == 200 && strstr(out, mark));   /* no file at all */
    }
    assert(http(port, "GET", "/api/tracks", "", out, sizeof out) == 200 && strstr(out, "[\"A - One\",\"B: \\\"Two\\\"\"]"));
    assert(http(port, "GET", "/cover?n=1", "", out, sizeof out) == 200 && strstr(out, "image/jpeg") && strstr(out, "JPEGDATA"));
    assert(http(port, "GET", "/cover?n=0", "", out, sizeof out) == 404);      /* no picture stored */
    assert(http(port, "GET", "/cover?n=99", "", out, sizeof out) == 404);     /* no such track */
    assert(http(port, "GET", "/icon?n=1", "", out, sizeof out) == 200 && strstr(out, "image/jpeg") && strstr(out, "ICONDATA"));
    assert(http(port, "GET", "/icon?n=0", "", out, sizeof out) == 404);       /* a station without a picture */
    assert(http(port, "GET", "/icon?n=9", "", out, sizeof out) == 404);       /* no such station */
    /* a picture drawn by the page: base64 in, the PNG out; anything else is refused */
    assert(http(port, "POST", "/api/iconpng", "DLF\niVBORw0KGgp4eA==", out, sizeof out) == 200);
    assert(http(port, "GET", "/icon?n=0", "", out, sizeof out) == 200 && strstr(out, "image/png") && strstr(out, "PNG\r\n\x1a\nxx"));
    assert(http(port, "POST", "/api/iconpng", "DLF\naGVsbG8gd29ybGQ=", out, sizeof out) == 400);   /* not a PNG */
    assert(http(port, "POST", "/api/iconpng", "only a name", out, sizeof out) == 400);
    /* a PNG for a station that had a JPEG: the JPEG goes, or the player would keep finding it first */
    assert(http(port, "POST", "/api/iconpng", "Plain\niVBORw0KGgp4eA==", out, sizeof out) == 200);
    assert(fsize("icons/Plain.jpg") == -1 && fsize("icons/Plain.png") == 10);
    assert(http(port, "GET", "/icon?n=1", "", out, sizeof out) == 200 && strstr(out, "image/png"));
    assert(http(port, "GET", "/api/state", "", out, sizeof out) == 200);
    assert(strstr(out, "{\"version\":\"0."));
    assert(strstr(out, "\"now\":\"He said \\\"hi\\\" \\\\ there\""));           /* quotes and backslash escaped */
    assert(strstr(out, "\"paused\":false,\"vol\":35,\"folder\""));
    assert(strstr(out, "\"elapsed\":75,\"dur\":3600,\"audible\":false,\"offline\":true,\"foot\":\"play\",\"notify\":false,\"fvol\":55,\"shuffle\":true"));
    assert(strstr(out, "\"music\":4,\"mtracks\":10,\"mlocal\":[7,2]"));
    assert(strstr(out, "{\"name\":\"DLF\",\"genre\":\"Info\",\"url\":\"https://example.org/a.mp3\"}"));
    assert(strstr(out, "{\"name\":\"Plain\",\"genre\":\"\",\"url\":\"http://example.org/b\"}"));
    assert(!strstr(out, "broken"));
    assert(http(port, "GET", "/api/dates", "", out, sizeof out) == 200 && strstr(out, "\r\n\r\n[]"));   /* no dates listed yet */
    assert(http(port, "POST", "/api/cmd", "foot pause", out, sizeof out) == 200);

    /* saving keeps stations only: no comment, no script, no line without an address */
    assert(http(port, "POST", "/api/stations", "New|Pop=https://example.org/n\n<script>\nBad=ftp://x\n", out, sizeof out) == 200);
    f = fopen(p, "r");
    char file[256] = "";
    fread(file, 1, sizeof file - 1, f);
    fclose(f);
    assert(!strcmp(file, "New|Pop=https://example.org/n\n"));
    usleep(100000);
    assert(!strcmp(g_last_cmd, "rescan"));

    /* with a check: a new address that does not play is refused and nothing is saved; a known one is not tried */
    web_check_station = check;
    assert(http(port, "POST", "/api/stations", "New|Pop=https://example.org/n\nGone=http://dead.example/s\n", out, sizeof out) == 422);
    assert(strstr(out, "{\"error\":\"Gone: no \\\"audio\\\"\"}") && g_checked == 1);
    f = fopen(p, "r");
    memset(file, 0, sizeof file);
    fread(file, 1, sizeof file - 1, f);
    fclose(f);
    assert(!strcmp(file, "New|Pop=https://example.org/n\n"));
    assert(http(port, "POST", "/api/stations", "New|Pop=https://example.org/n\nFine=http://ok.example/s\n", out, sizeof out) == 200);
    assert(g_checked == 2);
    /* one line added: checked too, comments and the other stations stay, an address that is there is not added again */
    f = fopen(p, "w"); fputs("# mine\nNew|Pop=https://example.org/n", f); fclose(f);
    assert(http(port, "POST", "/api/station/add", "Gone=http://dead.example/s", out, sizeof out) == 422 && g_checked == 3);
    assert(http(port, "POST", "/api/station/add", "Fine=http://ok.example/s", out, sizeof out) == 200 && g_checked == 4);
    assert(http(port, "POST", "/api/station/add", "Again=http://ok.example/s\nx", out, sizeof out) == 200 && g_checked == 4);
    assert(http(port, "POST", "/api/station/add", "no address", out, sizeof out) == 422);
    f = fopen(p, "r"); memset(file, 0, sizeof file); fread(file, 1, sizeof file - 1, f); fclose(f);
    assert(!strcmp(file, "# mine\nNew|Pop=https://example.org/n\nFine=http://ok.example/s\n"));
    web_check_station = NULL;

    /* a station's picture: name and address reach the player's fetch; without both, or when it fails, an error */
    assert(http(port, "POST", "/api/icon", "DLF\nhttps://example.org/i.png\n", out, sizeof out) == 400);   /* no fetch set */
    web_fetch_icon = icon;
    assert(http(port, "POST", "/api/icon", "DLF\r\nhttps://example.org/i.png\r\n", out, sizeof out) == 200);
    assert(!strcmp(g_icon, "0|DLF|https://example.org/i.png"));
    assert(http(port, "POST", "/api/icon", "DLF\nhttps://example.org/bad.png", out, sizeof out) == 422);
    assert(http(port, "POST", "/api/icon", "only a name", out, sizeof out) == 400);
    web_fetch_icon = NULL;

    assert(http(port, "POST", "/api/cmd", "vol 50", out, sizeof out) == 200);
    usleep(100000);
    assert(!strcmp(g_last_cmd, "vol 50"));
    assert(http(port, "POST", "/api/cmd", "stop", out, sizeof out) == 400);            /* not on the list */
    assert(http(port, "POST", "/api/cmd", "shuffle on", out, sizeof out) == 200);
    assert(http(port, "POST", "/api/cmd", "goto 4 12 album A Rather Long Album Name (Deluxe Edition, Remastered)", out, sizeof out) == 200);
    usleep(100000);
    assert(!strcmp(g_last_cmd, "goto 4 12 album A Rather Long Album Name (Deluxe Edition, Remastered)"));

    /* the music list: five columns, and a line of an older player with two */
    snprintf(p, sizeof p, "%s/music.list", dir);
    f = fopen(p, "w");
    fputs("One\tRock\tBand\tFirst \"LP\"\tRock\nOld\tFolder\n", f);
    fclose(f);
    assert(http(port, "GET", "/api/music", "", out, sizeof out) == 200);
    assert(strstr(out, "[[\"One\",\"Rock\",\"Band\",\"First \\\"LP\\\"\",\"Rock\",\"\",\"\"],[\"Old\",\"Folder\",\"\",\"\",\"\",\"\",\"\"]]"));   /* a line without the source column: "" */

    /* own pictures: one picture for several music entries, the other ending removed, the player told; empty removes */
    g_last_cmd[0] = 0;
    assert(http(port, "POST", "/api/pic", "music 0\niVBORw0KGgp4eA==", out, sizeof out) == 200);
    assert(fsize("mcovers/One.png") == 10);
    assert(http(port, "POST", "/api/pic", "music 0 1\n/9j/4Hh4", out, sizeof out) == 200);
    assert(fsize("mcovers/One.png") == -1 && fsize("mcovers/One.jpg") == 6 && fsize("mcovers/Old.jpg") == 6);
    assert(http(port, "GET", "/cover?m=1", "", out, sizeof out) == 200 && strstr(out, "image/jpeg"));
    usleep(100000);
    assert(!strcmp(g_last_cmd, "pic"));
    assert(http(port, "POST", "/api/pic", "music 1\n", out, sizeof out) == 200);
    assert(fsize("mcovers/Old.jpg") == -1 && fsize("mcovers/One.jpg") == 6);
    assert(http(port, "GET", "/cover?m=1", "", out, sizeof out) == 404);
    assert(http(port, "POST", "/api/pic", "station New\n/9j/4Hh4", out, sizeof out) == 200 && fsize("icons/New.jpg") == 6);
    assert(http(port, "POST", "/api/pic", "music 0\naGVsbG8gd29ybGQ=", out, sizeof out) == 400);   /* not a picture */
    assert(http(port, "POST", "/api/pic", "music x\n/9j/4Hh4", out, sizeof out) == 400);
    assert(http(port, "POST", "/api/pic", "music 99999\n/9j/4Hh4", out, sizeof out) == 400);
    assert(http(port, "POST", "/api/pic", "radio 0\n/9j/4Hh4", out, sizeof out) == 400);
    assert(http(port, "POST", "/api/pic", "station ..\n/9j/4Hh4", out, sizeof out) == 400);
    assert(http(port, "POST", "/api/pic", "music 0", out, sizeof out) == 400);                  /* no picture line */
    /* from an address: the player fetches it once, the other entries get a copy */
    assert(http(port, "POST", "/api/picurl", "music 0 1\nhttps://example.org/a.jpg", out, sizeof out) == 400);   /* no fetch set */
    web_fetch_icon = icon;
    assert(http(port, "POST", "/api/picurl", "music 0 1\nhttps://example.org/a.jpg", out, sizeof out) == 200);
    assert(!strcmp(g_icon, "1|One|https://example.org/a.jpg") && fsize("mcovers/Old.jpg") == 5);
    assert(http(port, "POST", "/api/picurl", "station New\nhttps://example.org/s.png", out, sizeof out) == 200 && !strcmp(g_icon, "0|New|https://example.org/s.png"));
    assert(http(port, "POST", "/api/picurl", "music 0\nhttps://example.org/bad.jpg", out, sizeof out) == 422);
    assert(http(port, "POST", "/api/picurl", "music 0\nftp://example.org/a.jpg", out, sizeof out) == 400);
    web_fetch_icon = NULL;
    /* gtaradio.net through the PS5: only its playlist and its logos */
    assert(http(port, "GET", "/api/gtaradio?u=list", "", out, sizeof out) == 502);                /* no fetch set */
    web_http = gta_http;
    assert(http(port, "GET", "/api/gtaradio?u=list", "", out, sizeof out) == 200 && strstr(out, "audio/x-mpegurl") && strstr(out, "\r\n\r\n#EXTM3U"));
    assert(http(port, "GET", "/api/gtaradio?u=logo/a-1.webp", "", out, sizeof out) == 200 && strstr(out, "image/webp") && strstr(out, "RIFFWEBP"));
    assert(http(port, "GET", "/api/gtaradio?u=logo/b-2.png", "", out, sizeof out) == 502 && !strcmp(g_fetched, "https://gtaradio.net/build/games/assets/b-2.png"));
    g_fetched[0] = 0;
    assert(http(port, "GET", "/api/gtaradio?u=logo/../x.png", "", out, sizeof out) == 400);
    assert(http(port, "GET", "/api/gtaradio?u=logo/a%2fb.png", "", out, sizeof out) == 400);
    assert(http(port, "GET", "/api/gtaradio?u=logo/a.exe", "", out, sizeof out) == 400);
    assert(http(port, "GET", "/api/gtaradio?u=https://evil.example/x.png", "", out, sizeof out) == 400 && !g_fetched[0]);
    assert(web_gta_file_ok("kjah-CiBgjhy8.png") && web_gta_file_ok("non-stop-pop-fm-C4bDIbw4.webp") && !web_gta_file_ok("") && !web_gta_file_ok("a.webp.sh"));
    web_http = NULL;
    /* the SoundCloud tracks' artist, title and source */
    snprintf(p, sizeof p, "%s/soundcloud.parts", dir);
    f = fopen(p, "w");
    fputs("Mira Sol\tNight Bus\tLate Night Mixes\nSolo\n", f);
    fclose(f);
    assert(http(port, "GET", "/api/scparts", "", out, sizeof out) == 200);
    assert(strstr(out, "[[\"Mira Sol\",\"Night Bus\",\"Late Night Mixes\"],[\"Solo\",\"\",\"\"]]"));
    snprintf(p, sizeof p, "%s/stations.txt", dir);
    assert(http(port, "GET", "/../etc/passwd", "", out, sizeof out) == 404);

    assert(http(port, "POST", "/api/soundcloud", "https://soundcloud.com/someone\nhttps://evil.example/x\n", out, sizeof out) == 200);
    assert(http(port, "GET", "/api/state", "", out, sizeof out) == 200 && strstr(out, "\"profiles\":[\"https://soundcloud.com/someone\"]"));
    assert(http(port, "POST", "/api/soundcloud/add", "https://soundcloud.com/other", out, sizeof out) == 200);
    assert(http(port, "POST", "/api/soundcloud/add", "https://evil.example/x", out, sizeof out) == 422);
    assert(http(port, "POST", "/api/soundcloud/del", "https://soundcloud.com/someone", out, sizeof out) == 200);
    assert(http(port, "GET", "/api/state", "", out, sizeof out) == 200 && strstr(out, "\"profiles\":[\"https://soundcloud.com/other\"]"));
    snprintf(p, sizeof p, "%s/soundcloud.sources", dir);   /* what the last sync brought per source */
    f = fopen(p, "w");
    fputs("https://soundcloud.com/someone\tSome \"One\"\t600\tcap\nhttps://soundcloud.com/x/sets/y\thttps://soundcloud.com/x/sets/y\t0\tunreachable\nbroken line\n", f);
    fclose(f);
    assert(http(port, "GET", "/api/state", "", out, sizeof out) == 200);
    assert(strstr(out, "\"sources\":[{\"url\":\"https://soundcloud.com/someone\",\"name\":\"Some \\\"One\\\"\",\"n\":600,\"why\":\"cap\"},"
                       "{\"url\":\"https://soundcloud.com/x/sets/y\",\"name\":\"https://soundcloud.com/x/sets/y\",\"n\":0,\"why\":\"unreachable\"}]}"));

    /* Host names a user reaches the PS5 by, and those a foreign site would send */
    assert(web_host_ok("192.0.2.10:9180") && web_host_ok("192.0.2.10") && web_host_ok("[2001:db8::1]:9180") && web_host_ok("localhost:9180"));
    assert(web_host_ok("ps5") && web_host_ok("ps5:9180") && web_host_ok("ps5.local") && web_host_ok("PS5.LOCAL.:9180"));
    assert(!web_host_ok("evil.example") && !web_host_ok("evil.example:9180") && !web_host_ok("192.0.2.10.evil.example") && !web_host_ok(""));
    assert(web_host_ok("local") && !web_host_ok("x.localhost.example"));

    /* a POST without the page's mark, or with a foreign Host, changes nothing */
    snprintf(g_last_cmd, sizeof g_last_cmd, "-");
    const char *cross = "POST /api/cmd HTTP/1.1\r\nHost: 192.0.2.10:9180\r\nContent-Type: text/plain\r\nContent-Length: 5\r\n\r\nvol 9";
    assert(raw(port, cross, strlen(cross), out, sizeof out) == 403);
    const char *rebind = "GET /api/state HTTP/1.1\r\nHost: radio.evil.example:9180\r\n\r\n";
    assert(raw(port, rebind, strlen(rebind), out, sizeof out) == 403 && !strstr(out, "stations"));
    const char *rebind_post = "POST /api/cmd HTTP/1.1\r\nHost: radio.evil.example\r\n" WEB_MARK ": 1\r\nContent-Length: 5\r\n\r\nvol 9";
    assert(raw(port, rebind_post, strlen(rebind_post), out, sizeof out) == 403);
    const char *wrong_mark = "POST /api/cmd HTTP/1.1\r\nHost: ps5.local\r\n" WEB_MARK ": 0\r\nContent-Length: 5\r\n\r\nvol 9";
    assert(raw(port, wrong_mark, strlen(wrong_mark), out, sizeof out) == 403);
    usleep(100000);
    assert(!strcmp(g_last_cmd, "-"));
    const char *page = "POST /api/cmd HTTP/1.1\r\nHost: 192.0.2.10:9180\r\n" WEB_MARK ": 1\r\nContent-Length: 5\r\n\r\nvol 9";
    assert(raw(port, page, strlen(page), out, sizeof out) == 200);
    usleep(100000);
    assert(!strcmp(g_last_cmd, "vol 9"));
    const char *plain_get = "GET /api/state HTTP/1.0\r\n\r\n";            /* no Host at all: a tool, not a browser */
    assert(raw(port, plain_get, strlen(plain_get), out, sizeof out) == 200);

    /* a body shorter than its Content-Length is not used, also when an earlier request left bytes in the buffer */
    const char *full = "POST /api/cmd HTTP/1.1\r\nHost: x\r\n" WEB_MARK ": 1\r\nContent-Length: 12\r\n\r\nxxxxxxxxxxxx";
    assert(raw(port, full, strlen(full), out, sizeof out) == 400);        /* no command; its bytes stay in the buffer */
    const char *cut = "POST /api/cmd HTTP/1.1\r\nHost: x\r\n" WEB_MARK ": 1\r\nContent-Length: 12\r\n\r\nvol 7";
    snprintf(g_last_cmd, sizeof g_last_cmd, "-");
    assert(raw(port, cut, strlen(cut), out, sizeof out) == 0);
    usleep(100000);
    assert(!strcmp(g_last_cmd, "-"));

    /* headers longer than 4096 bytes are refused before any body is read, a body over 64 KB too */
    static char big[70000];
    int bl = snprintf(big, sizeof big, "POST /api/cmd HTTP/1.1\r\nHost: x\r\n" WEB_MARK ": 1\r\nX-Pad: ");
    memset(big + bl, 'a', 60000);
    bl += 60000;
    bl += snprintf(big + bl, sizeof big - (size_t)bl, "\r\nContent-Length: 65536\r\n\r\nvol 5");
    assert(raw(port, big, (size_t)bl, out, sizeof out) == 431);
    bl = snprintf(big, sizeof big, "GET / HTTP/1.1\r\nHost: x\r\nX-Pad: ");
    memset(big + bl, 'a', 5000);
    bl += 5000;
    assert(raw(port, big, (size_t)bl, out, sizeof out) == 431);          /* and without their end */
    const char *huge = "POST /api/cmd HTTP/1.1\r\nHost: x\r\n" WEB_MARK ": 1\r\nContent-Length: 65537\r\n\r\nvol 5";
    assert(raw(port, huge, strlen(huge), out, sizeof out) == 413);

    /* at most RADIO_MAX_STATIONS stations: one more is refused with a reason, the list stays */
    char list[4096] = "";
    for (int i = 0; i <= RADIO_MAX_STATIONS; i++)
        snprintf(list + strlen(list), sizeof list - strlen(list), "S%d=https://example.org/%d\n", i, i);
    assert(http(port, "POST", "/api/stations", list, out, sizeof out) == 422 && strstr(out, "full"));
    *strrchr(list, 'S') = 0;                                               /* exactly the limit */
    assert(http(port, "POST", "/api/stations", list, out, sizeof out) == 200);

    /* the favourites, read page by page; a quote in a name is escaped, a short line is left out */
    assert(web_favs_json(out, sizeof out, favs_stub) > 0);
    assert(strstr(out, "[{\"kind\":0,\"name\":\"Mira Sol\",\"sub\":\"Night Bus\",\"src\":\"SoundCloud\",\"f\":0,\"n\":3},") == out);
    assert(strstr(out, "{\"kind\":1,\"name\":\"Harbour \\\"FM\\\"\",\"sub\":\"\",\"src\":\"\",\"f\":2,\"n\":0}"));
    assert(strstr(out, "\"name\":\"F9\"") && !strstr(out, "\"name\":\"F10\"") && !strstr(out, "broken"));
    assert(g_favs_asked == 2);                                              /* rows 0..7, then 8..9 */

    /* what a log may not show */
    static const char *const mask[][2] = {
        { "open https://anna:secret@nas.example/music/a.mp3 now", "open https://***@nas.example/music/a.mp3 now" },
        { "smb://user@host/share", "smb://***@host/share" },
        { "http://host/a@b and mail me@example.org", "http://host/a@b and mail me@example.org" },   /* an @ in the path stays */
        { "http://jf.example:8096/Items/1/Download?api_key=0123abcd&static=true", "http://jf.example:8096/Items/1/Download?api_key=***&static=true" },
        { "x?ApiKey=AbC&token=xyz#f sid=99 client_id=c1;", "x?ApiKey=***&token=***#f sid=*** client_id=***;" },
        { "header X-Emby-Token: s3cr3t, next", "header X-Emby-Token: ***, next" },
        { "inside=1 tokens=2 paid=3", "inside=1 tokens=2 paid=3" },              /* other keys stay */
        { "client_id=c1", "client_id=***" },
        /* the facts at the top of player.log (sysinfo.h) stay readable */
        { "sys: firmware 12.20 (kernel value 0x12200000), system software 12.20", "sys: firmware 12.20 (kernel value 0x12200000), system software 12.20" },
        { "sys: data folder /data/gta6-free-radio-fm: 812345 MB free of 953674 MB", "sys: data folder /data/gta6-free-radio-fm: 812345 MB free of 953674 MB" },
        { "sys: payloads (2): pldmgr.elf 71, gta6-free-radio-fm-player.elf 80", "sys: payloads (2): pldmgr.elf 71, gta6-free-radio-fm-player.elf 80" },
        { "sys: game PPSA00000 version 01.002.001 (pid 93)", "sys: game PPSA00000 version 01.002.001 (pid 93)" } };
    char m[200];
    for (size_t i = 0; i < sizeof mask / sizeof *mask; i++) {
        web_mask(mask[i][0], m, sizeof m);
        if (strcmp(m, mask[i][1])) { printf("mask: \"%s\" became \"%s\"\n", mask[i][0], m); return 1; }
    }
    web_mask("https://u:p@h/x", m, 10);                                     /* cut at the buffer's end, terminated */
    assert(strlen(m) == 9);

    /* the names a log may have */
    assert(web_log_name_ok("player.log") && web_log_name_ok("menu_2026.12.11_01_01_01_2.log"));
    assert(!web_log_name_ok("../player.log") && !web_log_name_ok("logs/player.log") && !web_log_name_ok("a\\b.log"));
    assert(!web_log_name_ok("settings.txt") && !web_log_name_ok("x..log") && !web_log_name_ok(".log") && !web_log_name_ok("a%2fb.log"));

    /* the logs over HTTP: listed, shown masked, refused outside the list */
    char path[600];
    snprintf(path, sizeof path, "%s/logs", dir);
    mkdir(path, 0755);
    snprintf(path, sizeof path, "%s/logs/player_2026.12.10_10_00_00.log", dir);
    FILE *lf = fopen(path, "w");
    fprintf(lf, "1 open https://anna:secret@nas.example/a.mp3\n");
    fclose(lf);
    snprintf(path, sizeof path, "%s/logs/notes.txt", dir);
    lf = fopen(path, "w");
    fputs("private\n", lf);
    fclose(lf);
    assert(http(port, "GET", "/api/logs", "", out, sizeof out) == 200 && strstr(out, "\"name\":\"player_2026.12.10_10_00_00.log\"") && !strstr(out, "notes"));
    assert(http(port, "GET", "/api/log?name=player_2026.12.10_10_00_00.log", "", out, sizeof out) == 200 &&
           strstr(out, "https://***@nas.example/a.mp3") && !strstr(out, "secret") && !strstr(out, "attachment"));
    assert(http(port, "GET", "/api/log?name=player_2026.12.10_10_00_00.log&download=1", "", out, sizeof out) == 200 &&
           strstr(out, "attachment; filename=\"player_2026.12.10_10_00_00.log\""));
    assert(http(port, "GET", "/api/log?name=notes.txt", "", out, sizeof out) == 404);
    assert(http(port, "GET", "/api/log?name=..%2fsettings.log", "", out, sizeof out) == 404);
    assert(http(port, "GET", "/api/log?name=other.log", "", out, sizeof out) == 404);

    {   /* a client that asks for the page and then neither reads nor closes must not hold the server:
           after SEND_SECONDS (1 in this build) the next client is served */
        int stalled = socket(AF_INET, SOCK_STREAM, 0);
        int small = 2048;
        setsockopt(stalled, SOL_SOCKET, SO_RCVBUF, &small, sizeof small);   /* so the page does not fit in the buffers */
        struct sockaddr_in a;
        memset(&a, 0, sizeof a);
        a.sin_family = AF_INET;
        a.sin_port = htons((uint16_t)port);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        for (int i = 0; connect(stalled, (struct sockaddr *)&a, sizeof a); i++) { assert(i < 50); usleep(50000); }
        static const char get[] = "GET / HTTP/1.1\r\nHost: x\r\n\r\n";
        assert(send(stalled, get, sizeof get - 1, 0) == (ssize_t)(sizeof get - 1));
        assert(g_index_html_len > 200000);            /* the built-in page: far more than a socket buffer takes */
        time_t before = time(NULL);
        alarm(20);                                    /* a server held for good ends this test instead of hanging it */
        assert(http(port, "GET", "/api/logs", "", out, sizeof out) == 200);
        alarm(0);
        assert(time(NULL) - before <= 6);
        close(stalled);
    }
    {   /* the network changes (a new DNS setting reconnects it): the server opens its port again and still answers */
        g_logged[0] = 0;
        g_ip = 0x0a00002b;
        for (int i = 0; i < 40 && !strstr(g_logged, "opened again"); i++) usleep(100000);
        assert(strstr(g_logged, "web: the network changed: port"));
        usleep(900000);                                /* the pause before it listens again */
        assert(http(port, "GET", "/api/state", "", out, sizeof out) == 200);
        g_logged[0] = 0;
        g_ip = 0;                                      /* the network gone: once more */
        for (int i = 0; i < 40 && !strstr(g_logged, "opened again"); i++) usleep(100000);
        assert(strstr(g_logged, "opened again"));
        usleep(900000);
        assert(http(port, "GET", "/api/state", "", out, sizeof out) == 200);
    }
    puts("ok");
    return 0;
}
