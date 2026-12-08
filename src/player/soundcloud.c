// SoundCloud: from a track's page address to its MP3 address, the way the site's own player does it.
//   1. the site's public client id: named in one of the script files its start page loads (cached in a file)
//   2. api-v2 /resolve?url=<page>          -> the track: title, user, transcodings, track_authorization
//   3. the "progressive" transcoding's url  -> {"url": "<signed MP3 address>"}
// Most tracks have no progressive MP3; for those the AAC version's HLS playlist is returned (hls_aac.c plays it).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "soundcloud.h"
#include "stream.h"

#ifndef SC_CACHE
#define SC_CACHE "/data/gta6-fm/sc_client_id.txt"
#endif
#define SC_API "https://api-v2.soundcloud.com"
#define PAGE_MAX (2u << 20)
#define JS_MAX (8u << 20)
#define JSON_MAX (1u << 20)

int sc_is_soundcloud(const char *url) {
    if (!url) return 0;
    const char *h = strstr(url, "://");
    if (!h) return 0;
    h += 3;
    if (!strncasecmp(h, "www.", 4)) h += 4;
    else if (!strncasecmp(h, "m.", 2)) h += 2;
    return !strncasecmp(h, "soundcloud.com/", 15);
}

/* JSON string escapes that occur in addresses and titles: \/ \" \\ and \uXXXX (as UTF-8, no surrogate pairs). */
static void unescape(char *s) {
    char *o = s;
    for (; *s; s++) {
        if (*s != '\\' || !s[1]) { *o++ = *s; continue; }
        s++;
        if (*s == 'u' && strlen(s) >= 5) {
            char hex[5] = { s[1], s[2], s[3], s[4], 0 };
            unsigned c = (unsigned)strtoul(hex, NULL, 16);
            s += 4;
            if (c < 0x80) *o++ = (char)c;
            else if (c < 0x800) { *o++ = (char)(0xC0 | c >> 6); *o++ = (char)(0x80 | (c & 0x3F)); }
            else { *o++ = (char)(0xE0 | c >> 12); *o++ = (char)(0x80 | ((c >> 6) & 0x3F)); *o++ = (char)(0x80 | (c & 0x3F)); }
        } else if (*s == 'n' || *s == 't' || *s == 'r') *o++ = ' ';
        else *o++ = *s;
    }
    *o = 0;
}

/* The string value of the first "key":"..." at or after `from`. Returns the position after it, or NULL. */
static const char *json_str(const char *from, const char *key, char *out, size_t cap) {
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\":\"", key);
    const char *p = strstr(from, pat);
    if (!p) return NULL;
    p += strlen(pat);
    const char *e = p;
    while (*e && *e != '"') e += (*e == '\\' && e[1]) ? 2 : 1;
    if (!*e || (size_t)(e - p) >= cap) return NULL;
    memcpy(out, p, (size_t)(e - p));
    out[e - p] = 0;
    unescape(out);
    return e + 1;
}

static int is_id(const char *p) {
    for (int i = 0; i < 32; i++)
        if (!((p[i] >= '0' && p[i] <= '9') || (p[i] >= 'a' && p[i] <= 'z') || (p[i] >= 'A' && p[i] <= 'Z'))) return 0;
    return p[32] == '"';
}

/* The id from the cache file, or (refresh, or no file) from the site's scripts. */
static int client_id(char id[33], int refresh) {
    FILE *f = refresh ? NULL : fopen(SC_CACHE, "r");
    if (f) {
        size_t n = fread(id, 1, 32, f);
        fclose(f);
        id[n] = '"';
        if (n == 32 && is_id(id)) { id[32] = 0; return 0; }
    }
    char *page = malloc(PAGE_MAX), *js = malloc(JS_MAX);
    int found = -1;
    if (page && js && vr_http_get("https://soundcloud.com/", page, PAGE_MAX) == 200) {
        const char *urls[32];
        int n = 0;
        for (char *p = page; n < 32 && (p = strstr(p, "https://a-v2.sndcdn.com/assets/")); p++) {
            char *e = strchr(p, '"');
            if (!e) break;
            *e = 0;
            if (e - p > 3 && !strcmp(e - 3, ".js")) urls[n++] = p;
            p = e;
        }
        for (int i = n - 1; i >= 0 && found; i--) {   /* the id sits in one of the last files */
            if (vr_http_get(urls[i], js, JS_MAX) != 200) continue;
            for (const char *p = js; (p = strstr(p, "client_id")); p += 9) {
                const char *v = p + 9;
                if ((v[0] == ':' || v[0] == '=') && v[1] == '"' && strlen(v) > 34 && is_id(v + 2)) {
                    memcpy(id, v + 2, 32);
                    id[32] = 0;
                    found = 0;
                    break;
                }
            }
        }
    }
    free(page);
    free(js);
    if (!found && (f = fopen(SC_CACHE, "w"))) { fwrite(id, 1, 32, f); fclose(f); }
    return found;
}

static void url_encode(const char *in, char *out, size_t cap) {
    size_t o = 0;
    for (; *in && o + 4 < cap; in++) {
        unsigned char c = (unsigned char)*in;
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.' || c == '~')
            out[o++] = (char)c;
        else o += (size_t)snprintf(out + o, 4, "%%%02X", c);
    }
    out[o] = 0;
}

int sc_resolve(const char *page, char *out, size_t out_sz, char *title, size_t title_sz, int *hls) {
    char id[34], enc[1024], req[2048];
    char *json = malloc(JSON_MAX);
    int rc = -1;
    if (!json) return -1;
    url_encode(page, enc, sizeof enc);
    for (int attempt = 0; attempt < 2 && rc; attempt++) {
        if (client_id(id, attempt)) break;
        snprintf(req, sizeof req, SC_API "/resolve?url=%s&client_id=%s", enc, id);
        long st = vr_http_get(req, json, JSON_MAX);
        if (st == 401 || st == 403) continue;      /* the cached id is no longer valid: read it again */
        if (st != 200) break;

        char auth[768], user[96] = "", name[160] = "", media[512] = "";
        const char *prog = strstr(json, "\"protocol\":\"progressive\"");
        *hls = !prog;
        if (!prog) prog = strstr(json, "\"preset\":\"aac_160k\"");
        if (!prog) prog = strstr(json, "\"preset\":\"aac_96k\"");
        if (!prog || !json_str(json, "track_authorization", auth, sizeof auth)) break;
        for (const char *p = json, *n; (n = strstr(p, "\"url\":\"")) && n < prog; p = n + 1)   /* the last url before it */
            json_str(n, "url", media, sizeof media);
        if (strncmp(media, SC_API "/media/", sizeof(SC_API "/media/") - 1)) break;
        json_str(json, "title", name, sizeof name);
        json_str(json, "username", user, sizeof user);

        snprintf(req, sizeof req, "%s?client_id=%s&track_authorization=%s", media, id, auth);
        if (vr_http_get(req, json, JSON_MAX) != 200 || !json_str(json, "url", out, out_sz)) break;
        if (title && title_sz) {
            if (user[0] && name[0]) snprintf(title, title_sz, "%s - %s", user, name);
            else snprintf(title, title_sz, "%s", name);
        }
        rc = 0;
    }
    free(json);
    return rc;
}
