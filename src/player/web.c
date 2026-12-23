// A small web page for the radio: stations, SoundCloud profiles, music sources, settings, transport.
// One thread, one request at a time, HTTP/1.0 style answers. It reads the data folder and asks the player over its
// control port (UDP 127.0.0.1:9181); station checks, station pictures and the network browser run player code on
// this thread (web_check_station, web_fetch_icon, web_net), never anything that touches the game.
//   GET  /                the page, built in (web/index.html at build time); <dir>/web/index.html instead when that file
//                         carries a version marker at least as new (page())
//   GET  /api/state       {"version","now","paused","vol","folder","pos","tracks","elapsed","dur","audible" (somebody hears it),
//                         "offline","foot","notify","fvol","shuffle","music" (the music folder's number),"mtracks",
//                         "mlocal":[on the PS5, on USB],"infavs" (the favourites play),"stations":[{name,genre,url}],"profiles":[...],
//                         "sources":[{url,name,n,why}] (what the last sync brought per line of soundcloud.txt)}
//   GET  /api/music       [["Name","Folder","Artist","Album","Genre","Source","Playlist"], ...]: the music folder, in the
//                         player's order ("" where unknown; music.h)
//   POST /api/net/<op>    the network browser: hosts | shares | dirs | sources | add | del | scan | progress | jf_find | jf_login |
//                         jf_qc_start | jf_qc_poll | dlna_find | dlna_dirs, input as lines (netfs.h)
//   POST /api/pc/<op>     the PC only: state | allow, the way for the phone through the firewall (src/pc/phone.c)
//   GET  /api/tracks      ["Artist - Title", ...]: the SoundCloud list, in order
//   GET  /api/scparts     [["Artist","Title","Source"], ...]: per SoundCloud track its artist, title and the profile or
//                         playlist it came from (soundcloud.parts; the player ignores it when its length differs)
//   GET  /api/wave?n=N    [n, ...]: the loudness over SoundCloud track N, 0 to 100 (sc_wave), [] while there is none
//   GET  /api/wave?f=NAME the same for a title by its name (percent-encoded), one that is in no list
//   GET  /api/x?l=L       {"state","cur","rows":[["name","artist","title",kind,seconds,favourite], ...]}: L is found (what
//                         the search in all of SoundCloud brought: state 1 it still runs, -1 no answer), queue or recent
//   GET  /api/dates       ["2025-11-30", ...]: the day each of them was published, "" where unknown
//   GET  /api/favs        [{"kind","name","sub","src","f","n"}, ...]: the favourites that are there (web_favs_json)
//   GET  /api/logs        [{"name","size","time"}, ...]: player.log, menu.log and the logs of earlier starts, newest first
//   GET  /api/log?name=N  one of those as text, masked (web_mask), its last 200 KB; with &download=1 all of it, as a file
//   GET  /cover?n=N       the picture of SoundCloud track N (covers/<name>.jpg)
//   GET  /cover?m=N       the picture of music entry N (mcovers/<name>.jpg or .png)
//   GET  /cover?f=NAME    the picture of a title by its name (percent-encoded), wherever it lies
//   GET  /icon?n=N        the picture of station N (icons/<name>.png or .jpg), 404 when it has none
//   POST /api/stations    body = stations.txt, lines "Name|Genre=http..."; at most RADIO_MAX_STATIONS; an address that
//                         is new is tried first, and nothing is saved when it does not play: 422 {"error":"Name: reason"}
//   POST /api/icon        body = station name, newline, address of a PNG or JPEG: the PS5 fetches it as that
//                         station's picture; 422 when it could not
//   POST /api/iconpng     body = station name, newline, a PNG in base64 (at most 48 KB): stored as that station's
//                         picture (the page draws one where a station has none)
//   POST /api/pic         body = "station <name>" or "music <N> <N> ..." (entries of /api/music), newline, a PNG or
//                         JPEG in base64 (at most 48 KB): the own picture of each; nothing after the newline removes
//                         it (a music entry gets its own back with the next read). The player then shows it at once.
//   POST /api/picurl      the same with an address instead of the picture: the PS5 fetches it; 422 when it could not
//   GET  /api/gtaradio?u=list | logo/<file>  the playlist of gtaradio.net or one of its station logos, fetched by the
//                         PS5 (the site sends no CORS header, so the page cannot read either itself); only these two
//                         addresses, 400 for anything else, 502 when the fetch fails
//   POST /api/soundcloud  body = soundcloud.txt, one profile address per line
//   POST /api/station/add, /api/soundcloud/add, /api/soundcloud/del   body = the one line to add or remove; the rest of the file
//                         stays as it is by then (the menu: its check may take longer than another change)
//   POST /api/sync        lists the SoundCloud profiles again (in the background)
//   POST /api/cmd         body = one control command (next, prev, pause, resume, vol N, cat N, goto F N [K name],
//                         goto fav N, fav F N, shuffle on|off, ...: cmd_allowed); {"r":"..."} is the
//                         player's answer to xadd and xfav
// No login. A request must name the PS5 in Host as an address or a home network name, and a POST must carry
// WEB_MARK (web.h): a page of another site can then neither change anything nor read an answer.
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <ifaddrs.h>
#include <poll.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "radio_version.h"
#include "soundcloud.h"
#include "web.h"
#include "index_html.h"             /* build/, made by tools/embed.py from web/index.html */

#define BODY_MAX 65536
#define HDR_MAX 4096
#define REQ_SECONDS 10                 /* one request, all of it */
#ifndef SEND_SECONDS
#define SEND_SECONDS 5                 /* one send() without progress */
#endif
#define OUT_MAX (1536 * 1024)          /* the music list: up to 4096 lines of seven columns */
#define CTL_PORT RADIO_CTL_PORT

static char g_dir[128];
int (*web_check_station)(const char *url, char *why, size_t cap);
int (*web_fetch_icon)(int music, const char *name, const char *url);
int (*web_pc)(const char *op, int here, char *out, size_t cap);
int (*web_net)(const char *op, char *body, char *out, size_t cap);
long (*web_http)(const char *url, char *out, size_t cap, size_t *len);
#define GTA_MAX (600 * 1024)           /* a logo of gtaradio.net or its playlist */

/* A logo's file name as gtaradio.net names them: letters, digits, '.', '_', '-', a picture ending, no "..". */
int web_gta_file_ok(const char *f) {
    size_t n = strlen(f);
    if (!n || n > 100 || strstr(f, "..") || strspn(f, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._-") != n) return 0;
    return (n > 5 && !strcmp(f + n - 5, ".webp")) || (n > 4 && (!strcmp(f + n - 4, ".png") || !strcmp(f + n - 4, ".jpg")));
}
pthread_mutex_t web_stations_mx = PTHREAD_MUTEX_INITIALIZER;
void (*web_log)(const char *fmt, ...);

/* "<meta name="free-radio-version" content="0.68">" in a page as one number (0.68 -> 68000, 1.2.3 -> 1002003), 0 without. */
long web_page_version(const char *html, size_t len) {
    static const char key[] = "<meta name=\"free-radio-version\" content=\"";
    size_t kl = sizeof key - 1;
    for (size_t i = 0; i + kl < len && i < 8192; i++) {
        if (memcmp(html + i, key, kl)) continue;
        long v = 0, part = 0;
        int parts = 0;
        for (size_t j = i + kl; j < len && parts < 3; j++) {
            char c = html[j];
            if (c >= '0' && c <= '9') part = part * 10 + (c - '0');
            else if (c == '.' || c == '"') { v = v * 1000 + part; part = 0; parts++; if (c == '"') break; }
            else return 0;
        }
        while (parts++ < 3) v *= 1000;
        return v;
    }
    return 0;
}

/* The page: built in, or <dir>/web/index.html when that file is there and at least as new (its version marker) as the
   built-in one, so that the page can be changed on the PS5 without a new build. An older file, or one without a
   marker, is left over from an earlier install: the built-in page is served and the log says so, once per change. */
static size_t page(char *out, size_t cap, const char **body) {
    static int said = -1;                   /* 0 built in, 1 the file, 2 the file is too old */
    char p[256];
    long built = web_page_version((const char *)g_index_html, g_index_html_len), have = 0;
    snprintf(p, sizeof p, "%s/web/index.html", g_dir);
    FILE *f = fopen(p, "rb");
    size_t len = f ? fread(out, 1, cap, f) : 0;
    if (f) fclose(f);
    int use = !len ? 0 : (have = web_page_version(out, len)) >= built && len < cap ? 1 : 2;
    if (use != said && web_log) {
        if (use == 0) web_log("web: the built-in page (%u bytes)", g_index_html_len);
        else if (use == 1) web_log("web: the page from %s (version %ld.%ld, %zu bytes) instead of the built-in one", p, have / 1000000,
                                   have / 1000 % 1000, len);
        else web_log("web: %s is older than the built-in page (version %ld.%ld, built in %ld.%ld) or too large: the built-in page "
                     "is served; delete the file", p, have / 1000000, have / 1000 % 1000, built / 1000000, built / 1000 % 1000);
    }
    said = use;
    if (use == 1) { *body = out; return len; }
    *body = (const char *)g_index_html;
    return g_index_html_len;
}

static size_t logs_json(char *out, size_t cap);
static int log_path(const char *name, char *path, size_t cap);
static void send_log(int c, const char *path, const char *name, int download);

static int ctl(const char *cmd, char *reply, size_t cap) {
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return -1;
    struct sockaddr_in to;
    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET;
    to.sin_port = htons(CTL_PORT);
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sendto(s, cmd, strlen(cmd), 0, (struct sockaddr *)&to, sizeof to);
    int n = 0;
    if (reply && cap > 1) {
        struct timeval tv = { 0, 400 * 1000 };
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        n = (int)recv(s, reply, cap - 1, 0);
        reply[n > 0 ? n : 0] = 0;
    }
    close(s);
    return n;
}

/* Appends s as a JSON string. Returns the new length (stops silently when the buffer is full). */
size_t web_json_str(char *out, size_t o, size_t cap, const char *s) {
    if (o + 2 < cap) out[o++] = '"';
    for (; *s && o + 8 < cap; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { out[o++] = '\\'; out[o++] = (char)c; }
        else if (c < 0x20) o += (size_t)snprintf(out + o, cap - o, "\\u%04x", c);
        else out[o++] = (char)c;
    }
    if (o + 1 < cap) out[o++] = '"';
    out[o] = 0;
    return o;
}

/* "Name|Genre=http..." into its three parts (in place). Returns 0 when the line is no station. */
int web_split_station(char *line, char **name, char **genre, char **url) {
    line[strcspn(line, "\r\n")] = 0;
    if (!line[0] || line[0] == '#') return 0;
    char *u = strstr(line, "=http");
    if (!u) return 0;
    *u = 0;
    *url = u + 1;
    *name = line;
    char *bar = strchr(line, '|');
    if (bar) { *bar = 0; *genre = bar + 1; } else *genre = u;   /* u points at the terminator now: empty */
    return (*name)[0] != 0;
}

/* A title's name from an address, decoded, as its files are named: signs no file name may have as '_'. */
static void file_name(const char *from, char *name, size_t cap) {
    size_t o = 0;
    for (int h; *from && o + 1 < cap; from++) {
        char ch = *from;
        if (ch == '%' && sscanf(from + 1, "%2x", (unsigned *)&h) == 1 && from[1] && from[2]) { ch = (char)h; from += 2; }
        name[o++] = (unsigned char)ch < 32 || strchr("/\\:*?\"<>|", ch) ? '_' : ch;
    }
    name[o] = 0;
}

/* One of the player's lists of titles beside the folders, asked for eight rows at a time. */
static size_t x_json(const char *list, char *out, size_t cap) {
    char c[40], r[4700];
    int total = 0, cur = -1, state = 0, n = 0;
    size_t o = 0;
    do {
        int had = n;
        snprintf(c, sizeof c, "xlist %s %d", list, n);
        if (ctl(c, r, sizeof r) <= 0 || sscanf(r, "%d %d %d", &total, &cur, &state) != 3) break;
        if (!n) o = (size_t)snprintf(out, cap, "{\"state\":%d,\"cur\":%d,\"rows\":[", state, cur);
        for (char *nl = strchr(r, '\n'), *line = nl ? nl + 1 : NULL; line; line = nl ? nl + 1 : NULL) {
            char *f[6] = { line };
            if ((nl = strchr(line, '\n'))) *nl = 0;
            int k = 1;
            for (; k < 6 && (f[k] = strchr(f[k - 1], '\t')); k++) *f[k]++ = 0;
            if (k < 6 || o + 4096 > cap) continue;
            o += (size_t)snprintf(out + o, cap - o, "%s[", n++ ? "," : "");
            for (int i = 0; i < 3; i++) { o = web_json_str(out, o, cap, f[i]); out[o++] = ','; }
            o += (size_t)snprintf(out + o, cap - o, "%d,%d,%d]", atoi(f[3]), atoi(f[4]), atoi(f[5]));
        }
        if (n == had) break;
    } while (n < total);
    if (!o) return (size_t)snprintf(out, cap, "{\"state\":0,\"cur\":-1,\"rows\":[]}");
    return o + (size_t)snprintf(out + o, cap - o, "]}");
}

static size_t state_json(char *out, size_t cap) {
    char r[512] = "", cats[700] = "", path[256], line[768];
    int vol = 0, off = 0, paused = 0, tracks = 0, pos = 0, folder = -1;
    const char *now = "";
    if (ctl("status", r, sizeof r) > 0) {
        char st[16] = "";
        if (sscanf(r, "%15s %d/%*d vol %d %n", st, &pos, &vol, &off) >= 3 && off > 0) now = r + off;
        paused = !strcmp(st, "paused");
    }
    if (ctl("cats", cats, sizeof cats) > 0) folder = atoi(cats);
    char mu[32] = "";
    int music = -1, mtracks = 0, local[2] = { 0, 0 };
    if (ctl("music", mu, sizeof mu) > 0) sscanf(mu, "%d %d %d %d", &music, &mtracks, &local[0], &local[1]);
    char tm[48] = "";
    int elapsed = 0, dur = 0, audible = 0, offline = 0, infavs = 0;
    if (ctl("time", tm, sizeof tm) > 0) sscanf(tm, "%d %d %d %d %d", &elapsed, &dur, &audible, &offline, &infavs);
    char op[32] = "", foot[8] = "pause";
    int notify = 1, fvol = 40, shuffle = 0;
    if (ctl("opts", op, sizeof op) > 0) sscanf(op, "%7s %d %d %d", foot, &notify, &fvol, &shuffle);
    char xo[64] = "", xn[1024] = "", *x[4] = { xn, NULL, NULL, NULL };
    int rep = 0, sim = 0, bass = 0, speed = 100, reverb = 0, fade = 0, queue = 0, ext = 0;
    if (ctl("xopts", xo, sizeof xo) > 0) sscanf(xo, "%d %d %d %d %d %d %d %d", &rep, &sim, &bass, &speed, &reverb, &fade, &queue, &ext);
    if (ext && ctl("xnow", xn, sizeof xn) > 0) for (int k = 1; k < 4 && (x[k] = strchr(x[k - 1], '\t')); k++) *x[k]++ = 0;
    snprintf(path, sizeof path, "%s/soundcloud.list", g_dir);
    FILE *f = fopen(path, "r");
    if (f) { while (fgets(line, sizeof line, f)) tracks++; fclose(f); }

    size_t o = (size_t)snprintf(out, cap, "{\"version\":\"" RADIO_VERSION "\",\"now\":");
    o = web_json_str(out, o, cap, now);
    o += (size_t)snprintf(out + o, cap - o, ",\"paused\":%s,\"vol\":%d", paused ? "true" : "false", vol);
    o += (size_t)snprintf(out + o, cap - o, ",\"folder\":%d,\"pos\":%d,\"tracks\":%d,\"elapsed\":%d,\"dur\":%d,\"audible\":%s,\"offline\":%s,\"foot\":\"%s\",\"notify\":%s,\"fvol\":%d,\"shuffle\":%s,\"music\":%d,\"mtracks\":%d,\"mlocal\":[%d,%d],\"infavs\":%s",
                          folder, pos - 1, tracks, elapsed, dur, audible ? "true" : "false", offline ? "true" : "false", !strcmp(foot, "play") ? "play" : "pause",
                          notify ? "true" : "false", fvol, shuffle ? "true" : "false", music, mtracks, local[0], local[1], infavs ? "true" : "false");
    o += (size_t)snprintf(out + o, cap - o, ",\"repeat\":%s,\"similar\":%s,\"bass\":%d,\"speed\":%d,\"reverb\":%d,\"fade\":%d,\"queue\":%d,\"ext\":",
                          rep ? "true" : "false", sim ? "true" : "false", bass, speed, reverb, fade, queue);
    if (x[3]) {                                          /* what plays is in no folder: its name, artist, title */
        for (int k = 1; k < 4; k++) { out[o++] = k > 1 ? ',' : '['; o = web_json_str(out, o, cap, x[k]); }
        out[o++] = ']';
    } else o += (size_t)snprintf(out + o, cap - o, "null");
    o += (size_t)snprintf(out + o, cap - o, ",\"stations\":[");
    snprintf(path, sizeof path, "%s/stations.txt", g_dir);
    int n = 0;
    if ((f = fopen(path, "r"))) {
        char *name, *genre, *url;
        while (fgets(line, sizeof line, f) && o + 1200 < cap) {
            if (!web_split_station(line, &name, &genre, &url)) continue;
            o += (size_t)snprintf(out + o, cap - o, "%s{\"name\":", n++ ? "," : "");
            o = web_json_str(out, o, cap, name);
            o += (size_t)snprintf(out + o, cap - o, ",\"genre\":");
            o = web_json_str(out, o, cap, genre);
            o += (size_t)snprintf(out + o, cap - o, ",\"url\":");
            o = web_json_str(out, o, cap, url);
            o += (size_t)snprintf(out + o, cap - o, "}");
        }
        fclose(f);
    }
    o += (size_t)snprintf(out + o, cap - o, "],\"profiles\":[");
    snprintf(path, sizeof path, "%s/soundcloud.txt", g_dir);
    n = 0;
    if ((f = fopen(path, "r"))) {
        while (fgets(line, sizeof line, f) && o + 600 < cap) {
            line[strcspn(line, "\r\n")] = 0;
            if (!sc_is_soundcloud(line)) continue;
            if (n++) out[o++] = ',';
            o = web_json_str(out, o, cap, line);
        }
        fclose(f);
    }
    o += (size_t)snprintf(out + o, cap - o, "],\"sources\":[");   /* what the last sync brought per profile or playlist */
    snprintf(path, sizeof path, "%s/soundcloud.sources", g_dir);
    n = 0;
    if ((f = fopen(path, "r"))) {
        while (fgets(line, sizeof line, f) && o + 800 < cap) {
            line[strcspn(line, "\r\n")] = 0;
            char *col[4] = { line, NULL, NULL, NULL };   /* address, name, tracks, why */
            for (int k = 1; k < 4 && col[k - 1]; k++) if ((col[k] = strchr(col[k - 1], '\t'))) *col[k]++ = 0;
            if (!col[3]) continue;
            o += (size_t)snprintf(out + o, cap - o, "%s{\"url\":", n++ ? "," : "");
            o = web_json_str(out, o, cap, col[0]);
            o += (size_t)snprintf(out + o, cap - o, ",\"name\":");
            o = web_json_str(out, o, cap, col[1]);
            o += (size_t)snprintf(out + o, cap - o, ",\"n\":%d,\"why\":", atoi(col[2]));
            o = web_json_str(out, o, cap, col[3]);
            out[o++] = '}';
        }
        fclose(f);
    }
    o += (size_t)snprintf(out + o, cap - o, "]}");
    return o;
}

/* The favourites that are there, page by page from the player ("favs N", player.c): [{"kind","name","sub","src","f","n"}],
   kind 0 SoundCloud, 1 station, 2 music; f and n: the folder and entry the favourite is, as goto and fav name them. */
size_t web_favs_json(char *out, size_t cap, int (*ask)(const char *cmd, char *reply, size_t cap)) {
    static char r[4200];
    size_t o = 0;
    int got = 0, total = 1;
    out[o++] = '[';
    while (got < total && got < 500 && o + 4400 < cap) {
        char c[24], *line;
        int rows = 0;
        snprintf(c, sizeof c, "favs %d", got);
        if (ask(c, r, sizeof r) <= 0 || sscanf(r, "%d", &total) != 1) break;
        for (line = strchr(r, '\n'); line; rows++) {
            char *f[7], *p = ++line;
            line = strchr(p, '\n');
            if (line) *line = 0;
            int k = 0;
            for (; p && k < 7; k++) { f[k] = p; if ((p = strchr(p, '\t'))) *p++ = 0; }
            if (k < 7) continue;
            o += (size_t)snprintf(out + o, cap - o, "%s{\"kind\":%d,\"name\":", o > 1 ? "," : "", atoi(f[0]));
            o = web_json_str(out, o, cap, f[1]);
            o += (size_t)snprintf(out + o, cap - o, ",\"sub\":");
            o = web_json_str(out, o, cap, f[2]);
            o += (size_t)snprintf(out + o, cap - o, ",\"src\":");
            o = web_json_str(out, o, cap, f[3]);
            o += (size_t)snprintf(out + o, cap - o, ",\"f\":%d,\"n\":%d}", atoi(f[5]), atoi(f[6]));
        }
        if (!rows) break;
        got += rows;
    }
    out[o++] = ']';
    out[o] = 0;
    return o;
}

/* Line n of music.list, its name, in `name`. Returns 1 when there is one. */
static int music_entry(int n, char *name, size_t cap) {
    char path[256], line[1024];
    int found = 0;
    snprintf(path, sizeof path, "%s/music.list", g_dir);
    FILE *f = fopen(path, "r");
    for (int i = 0; f && fgets(line, sizeof line, f); i++) {
        if (i != n) continue;
        line[strcspn(line, "\t\r\n")] = 0;
        snprintf(name, cap, "%s", line);
        found = 1;
        break;
    }
    if (f) fclose(f);
    return found;
}
/* Line n of soundcloud.list, its name (the part before "=http") in `name`. Returns 1 when there is one. */
static int track_name(int n, char *name, size_t cap) {
    char path[256], line[768];
    snprintf(path, sizeof path, "%s/soundcloud.list", g_dir);
    FILE *f = fopen(path, "r");
    int found = 0;
    for (int i = 0; f && fgets(line, sizeof line, f); i++) {
        if (i != n) continue;
        char *eq = strstr(line, "=http");
        if (eq) { *eq = 0; snprintf(name, cap, "%s", line); found = 1; }
        break;
    }
    if (f) fclose(f);
    return found;
}

/* A file of the data folder with `ncol` tab-separated columns per line as [[...], ...] ("" for a missing column):
   music.list (name, folder, artist, album, genre, source, playlist; the player writes it whenever it reads its
   folders) and soundcloud.parts (artist, title, source; the sync writes it). */
static size_t table_json(char *out, size_t cap, const char *file, int ncol) {
    char path[256], line[1024];
    size_t o = 0;
    int n = 0;
    snprintf(path, sizeof path, "%s/%s", g_dir, file);
    FILE *f = fopen(path, "r");
    out[o++] = '[';
    while (f && fgets(line, sizeof line, f) && o + 800 < cap) {
        line[strcspn(line, "\r\n")] = 0;
        char *col[7] = { line, NULL, NULL, NULL, NULL, NULL, NULL };
        for (int k = 1; k < ncol && col[k - 1]; k++) if ((col[k] = strchr(col[k - 1], '\t'))) *col[k]++ = 0;
        if (n++) out[o++] = ',';
        for (int k = 0; k < ncol; k++) {
            out[o++] = k ? ',' : '[';
            o = web_json_str(out, o, cap, col[k] ? col[k] : "");
        }
        out[o++] = ']';
    }
    if (f) fclose(f);
    out[o++] = ']';
    return o;
}

static size_t tracks_json(char *out, size_t cap) {
    char path[256], line[768];
    size_t o = 0;
    int n = 0;
    snprintf(path, sizeof path, "%s/soundcloud.list", g_dir);
    FILE *f = fopen(path, "r");
    out[o++] = '[';
    while (f && fgets(line, sizeof line, f) && o + 800 < cap) {
        char *eq = strstr(line, "=http");
        if (!eq) continue;
        *eq = 0;
        if (n++) out[o++] = ',';
        o = web_json_str(out, o, cap, line);
    }
    if (f) fclose(f);
    out[o++] = ']';
    out[o] = 0;
    return o;
}

static size_t dates_json(char *out, size_t cap) {
    char path[256], line[64];
    size_t o = 0;
    int n = 0;
    snprintf(path, sizeof path, "%s/soundcloud.dates", g_dir);
    FILE *f = fopen(path, "r");
    out[o++] = '[';
    while (f && fgets(line, sizeof line, f) && o + 100 < cap) {
        line[strcspn(line, "\r\n")] = 0;
        if (n++) out[o++] = ',';
        o = web_json_str(out, o, cap, line);
    }
    if (f) fclose(f);
    out[o++] = ']';
    out[o] = 0;
    return o;
}

/* Keeps only the lines `keep` accepts and writes them to <dir>/<name> through a temporary file. */
static int save_lines(const char *name, char *body, int (*keep)(const char *line)) {
    char path[256], tmp[256];
    snprintf(path, sizeof path, "%s/%s", g_dir, name);
    snprintf(tmp, sizeof tmp, "%s/%s.tmp", g_dir, name);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    for (char *l = body, *e; l && *l; l = e) {
        e = strchr(l, '\n');
        if (e) *e++ = 0;
        l[strcspn(l, "\r")] = 0;
        if (keep(l)) fprintf(f, "%s\n", l);
    }
    fclose(f);
    return rename(tmp, path);
}
static int keep_station(const char *l) {
    const char *u = strstr(l, "=http");
    return l[0] && l[0] != '#' && u && u != l && strlen(l) < 700 && (!strncmp(u + 1, "http://", 7) || !strncmp(u + 1, "https://", 8));
}
/* One line added to a list, or taken out of it, and every other left as it is. 0, 1 when the list is full, -1 when it
   cannot be read or written. An address that is there already is added no second time. */
static int change_line(const char *name, const char *line, int add) {
    char path[256], tmp[256], l[1024];
    const char *addr = strstr(line, "=http");                /* a station is known by its address, not by its name */
    int there = 0, count = 0, ends = 1, bad = 0;
    snprintf(path, sizeof path, "%s/%s", g_dir, name);
    snprintf(tmp, sizeof tmp, "%s/%s.tmp", g_dir, name);
    pthread_mutex_lock(&web_stations_mx);
    errno = 0;
    FILE *f = fopen(path, "r"), *o = NULL;
    if (!f && errno != ENOENT) bad = -1;
    else if (!(o = fopen(tmp, "w"))) bad = -1;
    while (o && f && fgets(l, sizeof l, f)) {
        size_t n = strcspn(l, "\r\n");
        const char *u = strstr(l, "=http");
        int same = addr ? u && strcspn(u, "\r\n") == strlen(addr) && !strncmp(u, addr, strlen(addr)) : n == strlen(line) && !strncmp(l, line, n);
        ends = l[strlen(l) - 1] == '\n';
        there |= same;
        count += keep_station(l);
        if (add || !same) fputs(l, o);
    }
    if (f && ferror(f)) bad = -1;
    if (f) fclose(f);
    if (!bad && add && !there && addr && count >= RADIO_MAX_STATIONS) bad = 1;
    if (!bad && add && !there) fprintf(o, "%s%s\n", ends ? "" : "\n", line);
    if (o) { if (ferror(o)) bad = -1; if (fclose(o)) bad = -1; }
    if (!bad) bad = rename(tmp, path) ? -1 : 0; else if (o) remove(tmp);
    pthread_mutex_unlock(&web_stations_mx);
    return bad;
}
static int keep_profile(const char *l) { return sc_is_soundcloud(l) && strlen(l) < 300; }

/* Tries every station of `body` whose address stations.txt does not hold yet. Returns 1 with "Name: reason" in
   `err` at the first one that does not play. */
static int new_station_fails(const char *body, char *err, size_t cap) {
    if (!web_check_station) return 0;
    char path[256];
    char *old = calloc(1, BODY_MAX + 1), *copy = strdup(body);
    int bad = 0;
    snprintf(path, sizeof path, "%s/stations.txt", g_dir);
    FILE *f = fopen(path, "r");
    if (f && old) { size_t n = fread(old, 1, BODY_MAX, f); old[n] = 0; }
    if (f) fclose(f);
    for (char *l = copy, *e; old && l && *l && !bad; l = e) {
        e = strchr(l, '\n');
        if (e) *e++ = 0;
        l[strcspn(l, "\r")] = 0;
        if (!keep_station(l)) continue;
        const char *u = strstr(l, "=http") + 1;
        size_t ul = strlen(u);
        int known = 0;
        for (const char *p = old; !known && (p = strstr(p, u)); p += ul)
            known = p > old && p[-1] == '=' && (p[ul] == 0 || p[ul] == '\r' || p[ul] == '\n');
        char why[200] = "";
        if (!known && web_check_station(u, why, sizeof why)) {
            snprintf(err, cap, "%.*s: %s", (int)(u - 1 - l), l, why);
            bad = 1;
        }
    }
    free(old);
    free(copy);
    return bad;
}

/* Base64 into `out`. Returns the number of bytes, -1 when they do not fit. Signs outside the alphabet are skipped. */
static int unbase64(const char *in, unsigned char *out, size_t cap) {
    static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    unsigned acc = 0;
    int bits = 0;
    size_t n = 0;
    for (; *in && *in != '='; in++) {
        const char *at = strchr(abc, *in);
        if (!at) continue;
        acc = acc << 6 | (unsigned)(at - abc);
        if ((bits += 6) < 8) continue;
        bits -= 8;
        if (n >= cap) return -1;
        out[n++] = (unsigned char)(acc >> bits);
    }
    return (int)n;
}

/* A name as a file name: the signs a path cannot hold become _ (the player and the menu do the same). */
static void safe_name(char *s) {
    for (; *s; s++)
        if (strchr("/\\:*?\"<>|", *s)) *s = '_';
}

/* ---------------- own pictures: <dir>/icons/<station>, <dir>/mcovers/<music entry> ---------------- */
enum { PIC_MAX = 49152, PIC_KEEP = 320 * 1024, PIC_ENTRIES = 8192 };

/* Stores a PNG or JPEG as <dir>/<sub>/<name>.png or .jpg and removes the file of the other ending: the player looks
   for .jpg first, an older picture would hide the new one. len 0 removes both. Returns 0 when done, -1 for data that
   is neither PNG nor JPEG, -2 when it could not be written. */
static int pic_put(const char *sub, const char *name, const unsigned char *d, size_t len) {
    char p[700], other[700], nm[256];
    int png = len > 8 && !memcmp(d, "\x89PNG", 4), jpg = len > 3 && d[0] == 0xFF && d[1] == 0xD8;
    if (len && !png && !jpg) return -1;
    snprintf(nm, sizeof nm, "%s", name);
    safe_name(nm);
    snprintf(p, sizeof p, "%s/%s", g_dir, sub);
    mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/%s/%s.%s", g_dir, sub, nm, png ? "png" : "jpg");
    snprintf(other, sizeof other, "%s/%s/%s.%s", g_dir, sub, nm, png ? "jpg" : "png");
    if (!len) { remove(p); remove(other); return 0; }
    FILE *f = fopen(p, "wb");
    int ok = f && fwrite(d, 1, len, f) == len;
    if (f && fclose(f)) ok = 0;
    if (!ok) return -2;
    chmod(p, 0644);                                  /* the system UI reads it for its messages */
    remove(other);
    return 0;
}

/* The picture stored as <dir>/<sub>/<name>.jpg or .png into buf. Returns its length, 0 when there is none. */
static size_t pic_get(const char *sub, const char *name, unsigned char *buf, size_t cap) {
    char p[700], nm[256];
    size_t len = 0;
    snprintf(nm, sizeof nm, "%s", name);
    safe_name(nm);
    for (int e = 0; e < 2 && !len; e++) {
        snprintf(p, sizeof p, "%s/%s/%s.%s", g_dir, sub, nm, e ? "png" : "jpg");
        FILE *f = fopen(p, "rb");
        if (f) { len = fread(buf, 1, cap, f); fclose(f); }
    }
    return len;
}

/* The entries a picture is for: "station <name>", or "music <N> <N> ..." (lines of music.list, the player's order).
   Calls put once per entry, music.list read once. Returns the number of entries put refused, -1 when the line names
   none. */
static int pic_each(char *target, int (*put)(const char *sub, const char *name, void *arg), void *arg) {
    if (!strncmp(target, "station ", 8)) {
        const char *name = target + 8;
        if (!name[0] || name[0] == '.' || strlen(name) > 120) return -1;
        return put("icons", name, arg) != 0;
    }
    if (strncmp(target, "music ", 6)) return -1;
    static unsigned char want[PIC_ENTRIES / 8];
    int any = 0, bad = 0;
    memset(want, 0, sizeof want);
    for (char *s = target + 6, *end; *s; s = end) {
        long n = strtol(s, &end, 10);
        if (end == s) { if (*s != ' ') return -1; end = s + 1; continue; }
        if (n < 0 || n >= PIC_ENTRIES) return -1;
        want[n / 8] |= (unsigned char)(1u << (n % 8));
        any = 1;
    }
    if (!any) return -1;
    char p[256], line[1024];
    snprintf(p, sizeof p, "%s/music.list", g_dir);
    FILE *f = fopen(p, "r");
    for (int i = 0; f && i < PIC_ENTRIES && fgets(line, sizeof line, f); i++) {
        if (!(want[i / 8] & (1u << (i % 8)))) continue;
        line[strcspn(line, "\t\r\n")] = 0;
        if (line[0] && line[0] != '.') bad += put("mcovers", line, arg) != 0;
    }
    if (f) fclose(f);
    return bad;
}

struct pic_job { const unsigned char *d; size_t len; int not_pic; const char *url; int fetched; };
static int pic_job_put(const char *sub, const char *name, void *arg) {
    struct pic_job *j = arg;
    int rc = pic_put(sub, name, j->d, j->len);
    if (rc == -1) j->not_pic = 1;
    return rc;
}
/* An address: the player fetches it for the first entry, every further entry gets a copy of what it stored. */
static int pic_job_fetch(const char *sub, const char *name, void *arg) {
    static unsigned char keep[PIC_KEEP];
    struct pic_job *j = arg;
    if (j->fetched) return j->len ? pic_put(sub, name, keep, j->len) : -1;
    j->fetched = 1;
    if (!web_fetch_icon || web_fetch_icon(!strcmp(sub, "mcovers"), name, j->url)) return -1;
    j->len = pic_get(sub, name, keep, sizeof keep);
    return 0;
}

static int cmd_allowed(const char *c) {
    static const char *const ok[] = { "next", "prev", "pause", "resume", "vol ", "cat ", "goto ", "rescan", "foot ", "notify ", "fvol ",
                                      "shuffle ", "seek ", "fav ", "repeat ", "radio ", "fx ", "sfind ", "xplay ", "xadd ", "xdel ", "xclear", "xfav ", NULL };
    for (int i = 0; ok[i]; i++)
        if (!strncmp(c, ok[i], strlen(ok[i]))) return strlen(c) < 300;   /* goto may name a group, sfind has words or a link */
    return 0;
}

static void *sync_thread(void *arg) {
    (void)arg;
    if (sc_sync(g_dir) >= 0) ctl("rescan", NULL, 0);   /* -1: nothing read, or another sync runs */
    return NULL;
}

static void reply(int c, const char *status, const char *type, const char *body, size_t len) {
    char h[256];
    int n = snprintf(h, sizeof h, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
                     status, type, len);
    send(c, h, (size_t)n, 0);
    for (size_t o = 0; o < len;) {
        ssize_t k = send(c, body + o, len - o, 0);
        if (k <= 0) break;
        o += (size_t)k;
    }
}

/* The value of header `name` (with its colon) in the header block `req`, cut at the line's end into out. */
static int header(const char *req, const char *name, char *out, size_t cap) {
    size_t k = strlen(name);
    for (const char *h = req; (h = strchr(h, '\n')); h++) {
        if (strncasecmp(h + 1, name, k)) continue;
        const char *v = h + 1 + k;
        while (*v == ' ' || *v == '\t') v++;
        snprintf(out, cap, "%.*s", (int)strcspn(v, "\r\n"), v);
        return 1;
    }
    return 0;
}

int web_host_ok(const char *host) {
    char h[256];
    snprintf(h, sizeof h, "%s", host);
    if (h[0] == '[') return strchr(h, ']') != NULL;                 /* an IPv6 literal */
    h[strcspn(h, ":")] = 0;                                          /* the port */
    size_t n = strlen(h);
    if (n && h[n - 1] == '.') h[--n] = 0;
    if (!n) return 0;
    if (strspn(h, "0123456789.") == n) return 1;                    /* an IPv4 literal */
    if (!strchr(h, '.') || !strcasecmp(h, "localhost")) return 1;  /* a name on the LAN without a domain */
    return n > 6 && !strcasecmp(h + n - 6, ".local");
}

static void serve(int c) {
    /* A body of BODY_MAX after headers of HDR_MAX, and the terminating zero. */
    static char req[HDR_MAX + BODY_MAX + 1], out[OUT_MAX];
    size_t n = 0;
    char *body = NULL;
    long clen = 0;
    struct timeval tv = { 2, 0 };
    time_t until = time(NULL) + REQ_SECONDS;        /* a client that sends a byte now and then does not hold the page */
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    /* One client is served at a time. A client that asks for the page and then neither reads nor closes would hold
       send() for good, and with it every other client: after SEND_SECONDS without progress the answer is given up. */
    struct timeval stv = { SEND_SECONDS, 0 };
    setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &stv, sizeof stv);
#ifdef WEB_TEST_SNDBUF   /* the host test: a send buffer the page does not fit in, as on the PS5 */
    { int sb = WEB_TEST_SNDBUF; setsockopt(c, SOL_SOCKET, SO_SNDBUF, &sb, sizeof sb); }
#endif
    while (n < sizeof req - 1 && time(NULL) < until) {   /* headers, then as much body as Content-Length says */
        ssize_t k = recv(c, req + n, sizeof req - 1 - n, 0);
        if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) continue;
        if (k <= 0) break;
        n += (size_t)k;
        req[n] = 0;
        if (!body && (body = strstr(req, "\r\n\r\n"))) {
            *body = 0;
            body += 4;
            if (body - req > HDR_MAX) { reply(c, "431 Request Header Fields Too Large", "text/plain", "headers too large", 17); return; }
            char v[32];
            if (header(req, "Content-Length:", v, sizeof v)) clen = atol(v);
            if (clen < 0 || clen > BODY_MAX) { reply(c, "413 Payload Too Large", "text/plain", "too large", 9); return; }
        }
        if (!body && n > HDR_MAX) { reply(c, "431 Request Header Fields Too Large", "text/plain", "headers too large", 17); return; }
        if (body && (long)(n - (size_t)(body - req)) >= clen) break;
    }
    if (!body || (long)(n - (size_t)(body - req)) < clen) return;   /* incomplete: nothing of it is used */
    body[clen] = 0;
    char method[8] = "", path[1024] = "", host[256] = "", mark[8] = "";
    sscanf(req, "%7s %1023s", method, path);   /* a longer path is cut: it matches nothing */
    int post = !strcmp(method, "POST");
    /* A web page on another site can make the browser send a request here, and with a name that resolves to the PS5
       (DNS rebinding) also read the answer. Such a request names that site in Host; a POST from another site cannot
       carry WEB_MARK without the browser asking first (CORS), and this server never says yes. */
    if (header(req, "Host:", host, sizeof host) && !web_host_ok(host)) { reply(c, "403 Forbidden", "text/plain", "unknown host name", 17); return; }
    if (post && (!header(req, WEB_MARK ":", mark, sizeof mark) || strcmp(mark, "1"))) {
        reply(c, "403 Forbidden", "text/plain", "request from another page", 24);
        return;
    }

    if (!post && (!strcmp(path, "/") || !strcmp(path, "/index.html"))) {
        const char *html;
        size_t len = page(out, sizeof out, &html);
        reply(c, "200 OK", "text/html; charset=utf-8", html, len);
    } else if (!post && !strcmp(path, "/api/tracks")) {
        reply(c, "200 OK", "application/json", out, tracks_json(out, sizeof out));
    } else if (post && !strncmp(path, "/api/net/", 9) && web_net) {
        char none[1] = "";
        int n = web_net(path + 9, body ? body : none, out, sizeof out);
        reply(c, n < 0 ? "422 Unprocessable Content" : "200 OK", "application/json", out, (size_t)(n < 0 ? -n : n));
    } else if (post && !strncmp(path, "/api/pc/", 8) && web_pc) {
        struct sockaddr_in me, you;                  /* the same address at both ends: the machine itself asks */
        socklen_t a = sizeof me, b = sizeof you;
        int here = !getsockname(c, (struct sockaddr *)&me, &a) && !getpeername(c, (struct sockaddr *)&you, &b) && me.sin_addr.s_addr == you.sin_addr.s_addr;
        int n = web_pc(path + 8, here, out, sizeof out);
        reply(c, n < 0 ? "422 Unprocessable Content" : "200 OK", "application/json", out, (size_t)(n < 0 ? -n : n));
    } else if (!post && !strcmp(path, "/api/music")) {
        reply(c, "200 OK", "application/json", out, table_json(out, sizeof out, "music.list", 7));
    } else if (!post && !strcmp(path, "/api/scparts")) {
        reply(c, "200 OK", "application/json", out, table_json(out, sizeof out, "soundcloud.parts", 3));
    } else if (!post && !strcmp(path, "/api/logs")) {
        reply(c, "200 OK", "application/json", out, logs_json(out, sizeof out));
    } else if (!post && !strncmp(path, "/api/log?name=", 14)) {
        char name[100], p[400];
        snprintf(name, sizeof name, "%.*s", (int)strcspn(path + 14, "&"), path + 14);
        if (log_path(name, p, sizeof p)) send_log(c, p, name, strstr(path, "&download=1") != NULL);
        else reply(c, "404 Not Found", "text/plain", "no such log", 11);
    } else if (!post && !strncmp(path, "/api/gtaradio?u=", 16)) {
        const char *u = path + 16;
        char url[200] = "";
        size_t n = 0;
        int list = !strcmp(u, "list");
        if (list) snprintf(url, sizeof url, "https://gtaradio.net/streaming");
        else if (!strncmp(u, "logo/", 5) && web_gta_file_ok(u + 5)) snprintf(url, sizeof url, "https://gtaradio.net/build/games/assets/%s", u + 5);
        if (!url[0]) reply(c, "400 Bad Request", "text/plain", "not a gtaradio.net address", 26);
        else if (!web_http || web_http(url, out, GTA_MAX, &n) != 200) reply(c, "502 Bad Gateway", "text/plain", "gtaradio.net did not answer", 27);
        else reply(c, "200 OK", list ? "audio/x-mpegurl; charset=utf-8" : strstr(u, ".webp") ? "image/webp" : strstr(u, ".png") ? "image/png" : "image/jpeg", out, n);
    } else if (!post && !strcmp(path, "/api/favs")) {
        reply(c, "200 OK", "application/json", out, web_favs_json(out, sizeof out, ctl));
    } else if (!post && (!strncmp(path, "/api/wave?n=", 12) || !strncmp(path, "/api/wave?f=", 12))) {
        char name[256] = "", p[700];
        size_t len = 0;
        FILE *f = NULL;
        if (path[10] == 'f') file_name(path + 12, name, sizeof name);
        else if (track_name(atoi(path + 12), name, sizeof name))
            for (char *s = name; *s; s++) if (strchr("/\\:*?\"<>|", *s)) *s = '_';   /* as sc_wave names the file */
        if (name[0]) {
            snprintf(p, sizeof p, "%s/waves/%s.json", g_dir, name);
            f = fopen(p, "r");
        }
        if (f) { len = fread(out, 1, sizeof out, f); fclose(f); }
        if (len) reply(c, "200 OK", "application/json", out, len); else reply(c, "200 OK", "application/json", "[]", 2);
    } else if (!post && (!strcmp(path, "/api/x?l=found") || !strcmp(path, "/api/x?l=queue") || !strcmp(path, "/api/x?l=recent"))) {
        reply(c, "200 OK", "application/json", out, x_json(path + 9, out, sizeof out));
    } else if (!post && !strcmp(path, "/api/dates")) {
        reply(c, "200 OK", "application/json", out, dates_json(out, sizeof out));
    } else if (!post && (!strncmp(path, "/cover?n=", 9) || !strncmp(path, "/cover?m=", 9) || !strncmp(path, "/cover?f=", 9))) {   /* n: a SoundCloud track, m: a music entry, f: by name */
        char name[256], p[700];
        size_t len = 0;
        int png = 0;
        FILE *pic = NULL;
        if (path[7] == 'f') {
            static const char *const where[] = { "covers/%s.jpg", "xcovers/%s.jpg", "mcovers/%s.jpg", "icons/%s.jpg", "mcovers/%s.png", "icons/%s.png", NULL };
            char rel[300];
            struct stat st;
            file_name(path + 9, name, sizeof name);
            for (int k = 0; name[0] && where[k] && !pic; k++) {
                snprintf(rel, sizeof rel, where[k], name);
                snprintf(p, sizeof p, "%s/%s", g_dir, rel);
                if (!stat(p, &st) && st.st_size > 0 && (pic = fopen(p, "rb"))) { len = (size_t)st.st_size; png = k > 3; }
            }
        } else if (path[7] == 'm' ? music_entry(atoi(path + 9), name, sizeof name) : track_name(atoi(path + 9), name, sizeof name)) {
            for (char *s = name; *s; s++)                /* the same replacements as when the picture was stored */
                if (*s == '/' || *s == '\\' || *s == ':' || *s == '*' || *s == '?' || *s == '"' || *s == '<' || *s == '>' || *s == '|') *s = '_';
            struct stat st;
            snprintf(p, sizeof p, "%s/%s/%s.jpg", g_dir, path[7] == 'm' ? "mcovers" : "covers", name);
            if (stat(p, &st) && path[7] == 'm') { snprintf(p, sizeof p, "%s/mcovers/%s.png", g_dir, name); png = 1; }
            if (!stat(p, &st) && st.st_size > 0 && (pic = fopen(p, "rb"))) len = (size_t)st.st_size;
        }
        if (len) {
            char h[200];
            int n = snprintf(h, sizeof h, "HTTP/1.1 200 OK\r\nContent-Type: image/%s\r\nContent-Length: %zu\r\nCache-Control: max-age=86400\r\nConnection: close\r\n\r\n", png ? "png" : "jpeg", len);
            send(c, h, (size_t)n, 0);
            for (size_t got; (got = fread(out, 1, sizeof out, pic)) > 0;) {   /* a folder's picture may be larger than the buffer */
                size_t o = 0;
                for (ssize_t k; o < got && (k = send(c, out + o, got - o, 0)) > 0;) o += (size_t)k;
                if (o < got) break;
            }
        } else reply(c, "404 Not Found", "text/plain", "no picture", 10);
        if (pic) fclose(pic);
    } else if (!post && !strncmp(path, "/icon?n=", 8)) {
        char p[700], line[768], *name = NULL, *genre, *url;
        size_t len = 0;
        const char *type = "image/png";
        int want = atoi(path + 8), n = 0;
        snprintf(p, sizeof p, "%s/stations.txt", g_dir);
        FILE *f = fopen(p, "r");
        while (f && fgets(line, sizeof line, f))
            if (web_split_station(line, &name, &genre, &url) && n++ == want) break; else name = NULL;
        if (f) fclose(f);
        for (int e = 0; name && e < 2 && !len; e++) {
            for (char *s = name; *s; s++)                /* the same replacements as when the picture was stored */
                if (*s == '/' || *s == '\\' || *s == ':' || *s == '*' || *s == '?' || *s == '"' || *s == '<' || *s == '>' || *s == '|') *s = '_';
            snprintf(p, sizeof p, "%s/icons/%s.%s", g_dir, name, e ? "jpg" : "png");
            if ((f = fopen(p, "rb"))) { len = fread(out, 1, sizeof out, f); fclose(f); if (e) type = "image/jpeg"; }
        }
        if (len) reply(c, "200 OK", type, out, len);
        else reply(c, "404 Not Found", "text/plain", "no picture", 10);
    } else if (!post && !strcmp(path, "/api/state")) {
        reply(c, "200 OK", "application/json", out, state_json(out, sizeof out));
    } else if (post && !strcmp(path, "/api/stations")) {
        char err[300] = "";
        int count = 0;
        for (char *l = body; l && *l; l = strchr(l, '\n'), l = l ? l + 1 : NULL) {
            char line[768];
            snprintf(line, sizeof line, "%.*s", (int)strcspn(l, "\r\n"), l);
            count += keep_station(line);
        }
        if (count > RADIO_MAX_STATIONS) snprintf(err, sizeof err, "The list is full: at most %d stations", RADIO_MAX_STATIONS);
        if (err[0] || new_station_fails(body, err, sizeof err)) {
            size_t o = (size_t)snprintf(out, sizeof out, "{\"error\":");
            o = web_json_str(out, o, sizeof out, err);
            out[o++] = '}';
            reply(c, "422 Unprocessable Content", "application/json", out, o);
        } else {
            pthread_mutex_lock(&web_stations_mx);
            int rc = save_lines("stations.txt", body, keep_station);
            pthread_mutex_unlock(&web_stations_mx);
            ctl("rescan", NULL, 0);
            reply(c, rc ? "500 Internal Server Error" : "200 OK", "application/json", "{}", 2);
        }
    } else if (post && !strcmp(path, "/api/icon")) {
        char *url = strchr(body, '\n');
        if (url) { *url++ = 0; url[strcspn(url, "\r\n")] = 0; body[strcspn(body, "\r")] = 0; }
        if (!url || !web_fetch_icon) reply(c, "400 Bad Request", "text/plain", "name and address expected", 25);
        else if (web_fetch_icon(0, body, url)) reply(c, "422 Unprocessable Content", "application/json", "{}", 2);
        else reply(c, "200 OK", "application/json", "{}", 2);
    } else if (post && !strcmp(path, "/api/iconpng")) {
        static unsigned char png[PIC_MAX];
        char *data = strchr(body, '\n');
        int len = -1;
        if (data) { *data++ = 0; body[strcspn(body, "\r")] = 0; len = unbase64(data, png, sizeof png); }
        if (len < 8 || memcmp(png, "\x89PNG", 4) || !body[0] || body[0] == '.' || strlen(body) > 120) {
            reply(c, "400 Bad Request", "text/plain", "name and PNG expected", 21);
        } else {
            int rc = pic_put("icons", body, png, (size_t)len);
            reply(c, rc ? "500 Internal Server Error" : "200 OK", "application/json", "{}", 2);
        }
    } else if (post && (!strcmp(path, "/api/pic") || !strcmp(path, "/api/picurl"))) {
        static unsigned char pic[PIC_MAX];
        char *data = strchr(body, '\n');
        int len = 0, bad = -1;
        struct pic_job j = { pic, 0, 0, NULL, 0 };
        if (data) {
            *data++ = 0;
            body[strcspn(body, "\r")] = 0;
            data[strcspn(data, "\r\n")] = 0;
            if (path[8]) { j.url = data; if (web_fetch_icon && (!strncmp(data, "http://", 7) || !strncmp(data, "https://", 8))) bad = pic_each(body, pic_job_fetch, &j); }
            else if ((len = unbase64(data, pic, sizeof pic)) >= 0) { j.len = (size_t)len; bad = pic_each(body, pic_job_put, &j); }
        }
        if (bad < 0 || j.not_pic) reply(c, "400 Bad Request", "text/plain", "entries and a PNG, a JPEG or an address expected", 48);
        else if (bad) reply(c, path[8] ? "422 Unprocessable Content" : "500 Internal Server Error", "application/json", "{}", 2);
        else { ctl("pic", NULL, 0); reply(c, "200 OK", "application/json", "{}", 2); }
    } else if (post && !strcmp(path, "/api/soundcloud")) {
        pthread_mutex_lock(&web_stations_mx);
        int rc = save_lines("soundcloud.txt", body, keep_profile);
        pthread_mutex_unlock(&web_stations_mx);
        reply(c, rc ? "500 Internal Server Error" : "200 OK", "application/json", "{}", 2);
    } else if (post && (!strcmp(path, "/api/station/add") || !strcmp(path, "/api/soundcloud/add") || !strcmp(path, "/api/soundcloud/del"))) {
        char err[300] = "";
        int station = path[6] == 't', rc = -1;
        body[strcspn(body, "\r\n")] = 0;
        if (!(station ? keep_station(body) : keep_profile(body))) snprintf(err, sizeof err, "This address cannot be used");
        else if (!station || !new_station_fails(body, err, sizeof err)) {
            rc = change_line(station ? "stations.txt" : "soundcloud.txt", body, path[strlen(path) - 1] == 'd');
            if (rc) snprintf(err, sizeof err, rc > 0 ? "The list is full: at most %d stations" : "The list could not be written", RADIO_MAX_STATIONS);
            else if (station) ctl("rescan", NULL, 0);
        }
        if (rc) {
            size_t o = (size_t)snprintf(out, sizeof out, "{\"error\":");
            o = web_json_str(out, o, sizeof out, err);
            out[o++] = '}';
            reply(c, "422 Unprocessable Content", "application/json", out, o);
        } else reply(c, "200 OK", "application/json", "{}", 2);
    } else if (post && !strcmp(path, "/api/sync")) {
        pthread_t t;
        if (!pthread_create(&t, NULL, sync_thread, NULL)) pthread_detach(t);   /* sc_sync lets one run at a time */
        reply(c, "200 OK", "application/json", "{}", 2);
    } else if (post && !strcmp(path, "/api/cmd")) {
        body[strcspn(body, "\r\n")] = 0;
        if (!strncmp(body, "xadd ", 5) || !strncmp(body, "xfav ", 5)) {
            char r[16] = "";
            ctl(body, r, sizeof r);
            r[strspn(r, "-0123456789ful?")] = 0;
            reply(c, "200 OK", "application/json", out, (size_t)snprintf(out, sizeof out, "{\"r\":\"%s\"}", r));
        } else if (cmd_allowed(body)) { ctl(body, NULL, 0); reply(c, "200 OK", "application/json", "{}", 2); }
        else reply(c, "400 Bad Request", "text/plain", "unknown command", 15);
    } else reply(c, "404 Not Found", "text/plain", "not found", 9);
}

// ---------------- the logs, for a report of a problem ----------------
/* What must not reach a public report, as ***: the user and password of an address (scheme://user:pass@host), and
   the values of api_key, ApiKey, X-Emby-Token, token, sid and client_id. The rest stays as it is. Returns the length. */
size_t web_mask(const char *in, char *out, size_t cap) {
    static const char *const keys[] = { "api_key=", "apikey=", "x-emby-token", "token=", "sid=", "client_id=", NULL };
    size_t o = 0;
#define PUT(ch) do { if (o + 1 < cap) out[o++] = (ch); } while (0)
#define PUTS(s) do { for (const char *q_ = (s); *q_; q_++) PUT(*q_); } while (0)
    for (const char *p = in; *p;) {
        if (!strncmp(p, "://", 3)) {                           /* an address: its user part up to the last @ of the host */
            const char *a = p + 3, *end = a + strcspn(a, "/?# \t\r\n\"'<>"), *at = NULL;
            for (const char *q = a; q < end; q++) if (*q == '@') at = q;
            PUTS("://");
            if (at) PUTS("***");
            p = at ? at : a;
            continue;
        }
        int k = -1;
        if (p == in || !((p[-1] >= '0' && p[-1] <= '9') || ((p[-1] | 32) >= 'a' && (p[-1] | 32) <= 'z')))
            for (int i = 0; keys[i] && k < 0; i++) if (!strncasecmp(p, keys[i], strlen(keys[i]))) k = i;
        if (k < 0) { PUT(*p); p++; continue; }
        for (size_t i = strlen(keys[k]); i--; p++) PUT(*p);   /* the key as it was written */
        while (*p == ':' || *p == '=' || *p == ' ' || *p == '"') { PUT(*p); p++; }
        size_t v = strcspn(p, "&# \t\r\n\"',;");
        if (v) { PUTS("***"); p += v; }
    }
#undef PUT
#undef PUTS
    if (cap) out[o < cap ? o : cap - 1] = 0;
    return o;
}

/* 1 for a name a log may have: letters, digits, '.', '_' and '-', ending in .log, no "..". */
int web_log_name_ok(const char *name) {
    size_t n = strlen(name);
    if (n < 5 || n > 95 || strcmp(name + n - 4, ".log") || strstr(name, "..")) return 0;
    for (const char *p = name; *p; p++)
        if (!((*p >= '0' && *p <= '9') || ((*p | 32) >= 'a' && (*p | 32) <= 'z') || *p == '.' || *p == '_' || *p == '-')) return 0;
    return 1;
}
/* The path of the log `name` when it is one of those listed (player.log and menu.log in the data folder, the .log
   files of logs/), else 0. */
static int log_path(const char *name, char *path, size_t cap) {
    char dir[200];
    int found = 0;
    if (!web_log_name_ok(name)) return 0;
    if (!strcmp(name, "player.log") || !strcmp(name, "menu.log")) {
        snprintf(path, cap, "%s/%s", g_dir, name);
        return !access(path, R_OK);
    }
    snprintf(dir, sizeof dir, "%s/logs", g_dir);
    DIR *d = opendir(dir);
    for (struct dirent *e; d && !found && (e = readdir(d));) found = !strcmp(e->d_name, name);
    if (d) closedir(d);
    if (found) snprintf(path, cap, "%s/%s", dir, name);
    return found;
}
struct logfile { char name[100]; long size; long long time; };
static int by_time(const void *a, const void *b) {
    long long x = ((const struct logfile *)a)->time, y = ((const struct logfile *)b)->time;
    return x < y ? 1 : x > y ? -1 : strcmp(((const struct logfile *)b)->name, ((const struct logfile *)a)->name);
}
/* [{"name","size","time"}, ...]: the logs, newest first; time in seconds since 1970. */
static size_t logs_json(char *out, size_t cap) {
    static struct logfile l[64];
    static const char *const live[] = { "player.log", "menu.log" };
    char dir[200], p[400];
    struct stat st;
    int n = 0;
    for (int i = 0; i < 2; i++) {
        snprintf(p, sizeof p, "%s/%s", g_dir, live[i]);
        if (!stat(p, &st)) { snprintf(l[n].name, sizeof l[n].name, "%s", live[i]); l[n].size = (long)st.st_size; l[n++].time = st.st_mtime; }
    }
    snprintf(dir, sizeof dir, "%s/logs", g_dir);
    DIR *d = opendir(dir);
    for (struct dirent *e; d && n < 64 && (e = readdir(d));) {
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (!web_log_name_ok(e->d_name) || stat(p, &st)) continue;
        snprintf(l[n].name, sizeof l[n].name, "%s", e->d_name);
        l[n].size = (long)st.st_size;
        l[n++].time = st.st_mtime;
    }
    if (d) closedir(d);
    qsort(l, (size_t)n, sizeof *l, by_time);
    size_t o = 0;
    out[o++] = '[';
    for (int i = 0; i < n; i++)
        o += (size_t)snprintf(out + o, cap - o, "%s{\"name\":\"%s\",\"size\":%ld,\"time\":%lld}", i ? "," : "", l[i].name, l[i].size, l[i].time);
    out[o++] = ']';
    out[o] = 0;
    return o;
}
/* The log at path, masked line by line (web_mask) and sent as it is read; to view only its last 200 KB, from a line's
   start. download: as a file to save. */
static void send_log(int c, const char *path, const char *name, int download) {
    enum { VIEW_MAX = 200 * 1024 };
    static char line[4096], masked[8192];
    char h[300];
    struct stat st;
    FILE *f = fopen(path, "r");
    if (!f || fstat(fileno(f), &st)) { if (f) fclose(f); reply(c, "404 Not Found", "text/plain", "no such log", 11); return; }
    if (!download && st.st_size > VIEW_MAX && !fseek(f, (long)st.st_size - VIEW_MAX, SEEK_SET)) (void)!fgets(line, sizeof line, f);   /* the cut line goes */
    int n = snprintf(h, sizeof h, "HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\n");
    if (download) n += snprintf(h + n, sizeof h - (size_t)n, "Content-Disposition: attachment; filename=\"%s\"\r\n", name);
    n += snprintf(h + n, sizeof h - (size_t)n, "\r\n");
    send(c, h, (size_t)n, 0);
    while (fgets(line, sizeof line, f)) {
        size_t len = web_mask(line, masked, sizeof masked), o = 0;
        for (ssize_t k; o < len && (k = send(c, masked + o, len - o, 0)) > 0;) o += (size_t)k;
        if (o < len) break;
    }
    fclose(f);
}

/* The PS5's own IPv4 address in network order, 0 while it has none (loopback and 0.0.0.0 do not count). */
static unsigned own_ip(void) {
    struct ifaddrs *all, *i;
    unsigned ip = 0;
    if (getifaddrs(&all)) return 0;
    for (i = all; i && !ip; i = i->ifa_next)
        if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && strncmp(i->ifa_name, "lo", 2))
            ip = ((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr;
    freeifaddrs(all);
    return ip;
}
unsigned (*web_own_ip)(void) = own_ip;

static int web_listen(int port) {
    int s = socket(AF_INET, SOCK_STREAM, 0), on = 1;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (s >= 0) setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 4)) { if (s >= 0) close(s); return -1; }
    return s;
}

/* When the PS5's network goes away or changes (a new DNS setting reconnects it, so does waking from rest mode), its
   listening sockets stop taking connections without an error: the page was gone while the player played on. As the
   Payload Manager does, the server looks at its own address every WEB_IP_SECONDS and opens its port again when the
   address changed. */
#ifndef WEB_IP_SECONDS
#define WEB_IP_SECONDS 5
#endif
static volatile int g_stop;
static int g_port;
static void *web_thread(void *arg) {
    int port = (int)(intptr_t)arg;
    for (;;) {
        int s = web_listen(port);
        if (s < 0) { sleep(1); continue; }
        unsigned ip = web_own_ip();
        for (;;) {
            struct pollfd p = { s, POLLIN, 0 };
            int r = poll(&p, 1, WEB_IP_SECONDS * 1000);
            if (g_stop) { close(s); return NULL; }
            if (r > 0) {
                int c = accept(s, NULL, NULL);
                if (c >= 0) { serve(c); close(c); }
                continue;
            }
            if (r < 0 && errno == EINTR) continue;
            if (r < 0 || web_own_ip() != ip) break;
        }
        close(s);
        if (web_log) web_log("web: the network changed: port %d opened again", port);
        usleep(800000);
    }
    return NULL;
}

int web_start(const char *dir, int port) {
    pthread_t t;
    snprintf(g_dir, sizeof g_dir, "%s", dir);
    g_stop = 0;
    g_port = port;
    if (pthread_create(&t, NULL, web_thread, (void *)(intptr_t)port)) return -1;
    pthread_detach(t);
    return 0;
}

/* The page ends and its port is free: a call of our own wakes the thread that waits for one. */
void web_stop(void) {
    struct sockaddr_in a;
    int s = socket(AF_INET, SOCK_STREAM, 0);
    g_stop = 1;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)g_port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (s >= 0) { (void)!connect(s, (struct sockaddr *)&a, sizeof a); close(s); }
}
