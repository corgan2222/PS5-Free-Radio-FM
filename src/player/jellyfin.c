// jellyfin: music from a Jellyfin server, see jellyfin.h.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "jellyfin.h"
#include "jsmin.h"
#include "netfs.h"
#include "radio_version.h"

#define JF_BUF (2u * 1024 * 1024)        /* a page of 200 items */
#define JF_PAGE 200
#define JF_ART (4u * 1024 * 1024)        /* an album's picture */
#define JF_ANSWER 65536                  /* a sign-in's answer */

/* The server's address as the sources keep it: "http://host:8096", without a slash at the end. -1 when it is none. */
static int jf_server(const char *in, char *out, size_t cap) {
    while (*in == ' ') in++;
    if (!strncmp(in, "jellyfin+", 9)) in += 9;
    int scheme = !strncmp(in, "http://", 7) || !strncmp(in, "https://", 8);
    if (!in[0] || strpbrk(in, " \t\r\n\"\\") || snprintf(out, cap, "%s%s", scheme ? "" : "http://", in) >= (int)cap) return -1;
    size_t l = strlen(out);
    while (l && out[l - 1] == '/') out[--l] = 0;
    return strchr(out, '?') || strchr(out, '#') ? -1 : 0;
}

/* Jellyfin wants to know the program and the device. The device's id is stable per server and tells nothing about
   the PS5 itself. */
static void jf_auth(const char *server, const char *token, char *out, size_t cap) {
    unsigned h = 2166136261u;
    for (const char *s = server; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
    snprintf(out, cap, "Authorization: MediaBrowser Client=\"Free Radio FM\", Device=\"" RADIO_HOME "\", DeviceId=\"free-radio-fm-%08x\", "
             "Version=\"" RADIO_VERSION "\"%s%s%s", h, token ? ", Token=\"" : "", token ? token : "", token ? "\"" : "");
}

/* One request to the server, the answer in buf. `json` NULL: a GET. Returns the HTTP status, -1 when it is out of reach. */
static long jf_req(const char *server, const char *token, const char *path, const char *json, char *buf, size_t cap) {
    char url[800], auth[400];
    const char *h[4] = { auth, "Accept: application/json", json ? "Content-Type: application/json" : NULL, NULL };
    if (!netfs_http_req || snprintf(url, sizeof url, "%s%s", server, path) >= (int)sizeof url) return -1;
    jf_auth(server, token, auth, sizeof auth);
    return netfs_http_req(url, h, json, buf, cap, NULL);
}

/* After a sign-in: the token and the user from its answer, then the source is added and scanned. */
static int jf_signed_in(const char *server, const char *answer, char *out, size_t cap) {
    char tok[100], uid[64], name[64], pass[170], url[400];
    const char *user = js_get(answer, "User");
    if (!js_get_str(answer, "AccessToken", tok, sizeof tok) || !tok[0] || !js_get_str(user, "Id", uid, sizeof uid) || !uid[0] ||
        strpbrk(tok, ":\t\r\n") || strpbrk(uid, ":\t\r\n"))
        return netfs_fail(out, cap, "Jellyfin answered the sign-in without a token");
    js_get_str(user, "Name", name, sizeof name);
    for (char *c = name; *c; c++) if ((unsigned char)*c < ' ') *c = ' ';
    snprintf(pass, sizeof pass, "%s:%s", uid, tok);
    snprintf(url, sizeof url, "jellyfin+%s", server);
    return netfs_add(url, name, pass, "", out, cap);
}

int jf_login(const char *srv, const char *user, const char *password, char *out, size_t cap) {
    char server[300], body[800];
    size_t o;
    if (jf_server(srv, server, sizeof server)) return netfs_fail(out, cap, "Type the Jellyfin server's address, for example http://jellyfin:8096");
    if (!user[0]) return netfs_fail(out, cap, "Type your Jellyfin user name");
    o = (size_t)snprintf(body, sizeof body, "{\"Username\":");
    o = netfs_jstr(body, o, sizeof body, user);
    o += (size_t)snprintf(body + o, sizeof body - o, ",\"Pw\":");
    o = netfs_jstr(body, o, sizeof body, password);
    if (o + 2 >= sizeof body) return netfs_fail(out, cap, "The user name or password is too long");
    body[o++] = '}';
    body[o] = 0;
    char *buf = malloc(JF_ANSWER);
    if (!buf) return netfs_fail(out, cap, "Out of memory");
    long st = jf_req(server, NULL, "/Users/AuthenticateByName", body, buf, JF_ANSWER);
    memset(body, 0, sizeof body);                            /* the password goes no further */
    int r = st < 0 ? netfs_fail(out, cap, "The Jellyfin server cannot be reached from the " RADIO_HOME)
          : st == 401 ? netfs_fail(out, cap, "Jellyfin did not accept this user name and password")
          : st != 200 ? netfs_fail(out, cap, "Jellyfin refused the sign-in")
          : jf_signed_in(server, buf, out, cap);
    free(buf);
    return r;
}

int jf_qc_start(const char *srv, char *out, size_t cap) {
    char server[300], code[32], secret[128], buf[4096];
    size_t o;
    if (jf_server(srv, server, sizeof server)) return netfs_fail(out, cap, "Type the Jellyfin server's address, for example http://jellyfin:8096");
    long st = jf_req(server, NULL, "/QuickConnect/Initiate", "", buf, sizeof buf);
    if (st == 404 || st == 405) st = jf_req(server, NULL, "/QuickConnect/Initiate", NULL, buf, sizeof buf);   /* older servers: a GET */
    if (st < 0) return netfs_fail(out, cap, "The Jellyfin server cannot be reached from the " RADIO_HOME);
    if (st == 400 || st == 401 || st == 403) return netfs_fail(out, cap, "Quick Connect is turned off on this Jellyfin server. Sign in with user name and password, or turn it on in Jellyfin's dashboard");
    if (st != 200 || !js_get_str(buf, "Code", code, sizeof code) || !js_get_str(buf, "Secret", secret, sizeof secret) || !code[0] || !secret[0])
        return netfs_fail(out, cap, "Jellyfin did not start Quick Connect");
    o = (size_t)snprintf(out, cap, "{\"code\":");
    o = netfs_jstr(out, o, cap, code);
    o += (size_t)snprintf(out + o, cap - o, ",\"secret\":");
    o = netfs_jstr(out, o, cap, secret);
    o += (size_t)snprintf(out + o, cap - o, "}");
    return (int)o;
}

int jf_qc_poll(const char *srv, const char *secret, char *out, size_t cap) {
    char server[300], path[300], body[200];
    if (jf_server(srv, server, sizeof server)) return netfs_fail(out, cap, "Type the Jellyfin server's address, for example http://jellyfin:8096");
    if (!secret[0] || strlen(secret) > 128 || strspn(secret, "0123456789abcdefABCDEF-") != strlen(secret))
        return netfs_fail(out, cap, "This Quick Connect request is not valid. Start again");
    char *buf = malloc(JF_ANSWER);
    if (!buf) return netfs_fail(out, cap, "Out of memory");
    snprintf(path, sizeof path, "/QuickConnect/Connect?secret=%s", secret);
    long st = jf_req(server, NULL, path, NULL, buf, JF_ANSWER);
    int r;
    if (st < 0) r = netfs_fail(out, cap, "The Jellyfin server cannot be reached from the " RADIO_HOME);
    else if (st != 200) r = netfs_fail(out, cap, "This Quick Connect request has expired. Start again");
    else if (!js_true(js_get(buf, "Authenticated"))) r = snprintf(out, cap, "{\"done\":false}");
    else {
        snprintf(body, sizeof body, "{\"Secret\":\"%s\"}", secret);
        st = jf_req(server, NULL, "/Users/AuthenticateWithQuickConnect", body, buf, JF_ANSWER);
        r = st < 0 ? netfs_fail(out, cap, "The Jellyfin server cannot be reached from the " RADIO_HOME)
          : st != 200 ? netfs_fail(out, cap, "Jellyfin refused the Quick Connect sign-in")
          : jf_signed_in(server, buf, out, cap);
        if (r > 0 && out[0] == '{' && (size_t)r + 13 < cap) {   /* the scan's answer, marked as done */
            memmove(out + 13, out + 1, (size_t)r);
            memcpy(out + 1, "\"done\":true,", 12);
            r += 12;
        }
    }
    free(buf);
    return r;
}

static long now_ms(void) { struct timeval tv; gettimeofday(&tv, NULL); return (long)tv.tv_sec * 1000 + tv.tv_usec / 1000; }

int jf_find(char *out, size_t cap) {
    static const char ask[] = "who is JellyfinServer?";
    char buf[2048], addr[300], name[128], seen[8][300];
    int s = socket(AF_INET, SOCK_DGRAM, 0), on = 1, n = 0;
    struct sockaddr_in a;
    size_t o = 0;
    if (s < 0) return netfs_fail(out, cap, "The " RADIO_HOME " could not open a network socket");
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(7359);
    a.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, &on, sizeof on);
    sendto(s, ask, sizeof ask - 1, 0, (struct sockaddr *)&a, sizeof a);
    out[o++] = '[';
    for (long end = now_ms() + 1500, left; (left = end - now_ms()) > 0;) {   /* every server that answers in 1.5 s */
        struct pollfd p = { s, POLLIN, 0 };
        if (poll(&p, 1, (int)left) <= 0) break;
        long k = recv(s, buf, sizeof buf - 1, 0);
        if (k <= 0) continue;
        buf[k] = 0;
        if (!js_get_str(buf, "Address", addr, sizeof addr) || strncmp(addr, "http", 4)) continue;
        js_get_str(buf, "Name", name, sizeof name);
        int dup = 0;
        for (int i = 0; i < n && !dup; i++) dup = !strcmp(seen[i], addr);
        if (dup || n == 8 || o + 800 >= cap) continue;
        snprintf(seen[n], sizeof seen[n], "%s", addr);
        o += (size_t)snprintf(out + o, cap - o, "%s{\"address\":", n++ ? "," : "");
        o = netfs_jstr(out, o, cap, addr);
        o += (size_t)snprintf(out + o, cap - o, ",\"name\":");
        o = netfs_jstr(out, o, cap, name);
        out[o++] = '}';
    }
    close(s);
    out[o++] = ']';
    out[o] = 0;
    return (int)o;
}

void jf_scan(const char *src, const char *pass, char **files, int *n, int max, char *err, size_t ecap) {
    char server[300], uid[64], tok[100], path[600], url[800], id[64], album_id[64], last[64] = "", name[200], artist[200], album[200], genre[64];
    const char *colon = strchr(pass, ':');
    if (jf_server(src, server, sizeof server) || !colon || colon == pass || (size_t)(colon - pass) >= sizeof uid || strlen(colon + 1) >= sizeof tok) {
        snprintf(err, ecap, "Jellyfin at %s: sign in again", src);
        return;
    }
    snprintf(uid, sizeof uid, "%.*s", (int)(colon - pass), pass);
    snprintf(tok, sizeof tok, "%s", colon + 1);
    char *buf = malloc(JF_BUF), *pic = malloc(JF_ART);
    size_t plen = 0;
    for (long long start = 0, total = 1; buf && pic && start < total && *n < max;) {
        snprintf(path, sizeof path, "/Users/%s/Items?IncludeItemTypes=Audio&Recursive=true&SortBy=AlbumArtist,Album,ParentIndexNumber,IndexNumber,SortName"
                 "&Fields=Genres&EnableUserData=false&EnableImages=false&StartIndex=%lld&Limit=%d", uid, start, JF_PAGE);
        long st = jf_req(server, tok, path, NULL, buf, JF_BUF);
        if (st < 0) { snprintf(err, ecap, "Jellyfin at %s cannot be reached from the " RADIO_HOME, server); break; }
        if (st == 401) { snprintf(err, ecap, "Jellyfin at %s no longer accepts the sign-in: sign in again", server); break; }
        if (st != 200) { snprintf(err, ecap, "Jellyfin at %s answered HTTP %ld", server, st); break; }
        total = js_num(js_get(buf, "TotalRecordCount"), 0);
        int got = 0, before = *n;
        for (const char *it = js_first(js_get(buf, "Items")); it && *n < max; it = js_next(it), got++) {
            js_get_str(it, "Id", id, sizeof id);
            js_get_str(it, "Name", name, sizeof name);
            js_get_str(it, "Album", album, sizeof album);
            js_get_str(it, "AlbumId", album_id, sizeof album_id);
            if (!js_get_str(it, "AlbumArtist", artist, sizeof artist) || !artist[0]) js_str(js_first(js_get(it, "Artists")), artist, sizeof artist);
            js_str(js_first(js_get(it, "Genres")), genre, sizeof genre);
            if (!id[0] || strspn(id, "0123456789abcdefABCDEF-") != strlen(id)) continue;
            snprintf(url, sizeof url, "%s/Audio/%s/stream.mp3?api_key=%s&audioCodec=mp3&audioBitRate=320000", server, id, tok);
            char *e = netfs_entry(artist, name[0] ? name : id, album[0] ? album : artist, (long)(js_num(js_get(it, "RunTimeTicks"), 0) / 10000000),
                                  album, genre, url);
            if (!e) continue;
            files[(*n)++] = e;
            if (!netfs_art_missing(e)) continue;
            const char *pid = album_id[0] && strspn(album_id, "0123456789abcdefABCDEF-") == strlen(album_id) ? album_id : id;
            if (strcmp(pid, last)) {                         /* an album's picture once, for all its tracks */
                snprintf(last, sizeof last, "%s", pid);
                snprintf(url, sizeof url, "%s/Items/%s/Images/Primary?maxWidth=256&quality=85&api_key=%s", server, pid, tok);
                if (netfs_http_req(url, NULL, NULL, pic, JF_ART, &plen) != 200) plen = 0;
            }
            if (plen) netfs_art_write(e, (const uint8_t *)pic, plen);
        }
        if (*n == before) break;                             /* a page that added nothing: no endless asking */
        start += got;
    }
    free(buf);
    free(pic);
}
