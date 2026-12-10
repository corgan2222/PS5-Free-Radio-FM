// SoundCloud: from a track's page address to its MP3 address, the way the site's own player does it.
//   1. the site's public client id: named in one of the script files its start page loads (cached in a file)
//   2. api-v2 /resolve?url=<page>          -> the track: title, user, transcodings, track_authorization
//   3. the "progressive" transcoding's url  -> {"url": "<signed MP3 address>"}
// Most tracks have no progressive MP3; for those the AAC version's HLS playlist is returned (hls_aac.c plays it).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "soundcloud.h"
#include "audio_stream.h"

#ifndef SC_CACHE
#include "radio_version.h"
#define SC_CACHE RADIO_DATA "/sc_client_id.txt"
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
    if (page && js && http_get("https://soundcloud.com/", page, PAGE_MAX) == 200) {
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
            if (http_get(urls[i], js, JS_MAX) != 200) continue;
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

int sc_resolve(const char *page, char *out, size_t out_sz, char *title, size_t title_sz, int *hls, long *ms) {
    *ms = 0;
    char id[34], enc[1024], req[2048];
    char *json = malloc(JSON_MAX);
    int rc = -1;
    if (!json) return -1;
    url_encode(page, enc, sizeof enc);
    for (int attempt = 0; attempt < 2 && rc; attempt++) {
        if (client_id(id, attempt)) break;
        snprintf(req, sizeof req, SC_API "/resolve?url=%s&client_id=%s", enc, id);
        long st = http_get(req, json, JSON_MAX);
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
        const char *dur = strstr(json, "\"full_duration\":");
        if (dur) *ms = atol(dur + 16);

        snprintf(req, sizeof req, "%s?client_id=%s&track_authorization=%s", media, id, auth);
        if (http_get(req, json, JSON_MAX) != 200 || !json_str(json, "url", out, out_sz)) break;
        if (title && title_sz) {
            if (user[0] && name[0]) snprintf(title, title_sz, "%s - %s", user, name);
            else snprintf(title, title_sz, "%s", name);
        }
        rc = 0;
    }
    free(json);
    return rc;
}

// ---- a profile page as a track list ----
// Just enough JSON reading to walk the API's answer: skip a value, find a direct member, step through an array.

static const char *jws(const char *p) { while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++; return p; }
static const char *jskip_str(const char *p) {            /* p at the opening quote; returns after the closing one */
    for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++;
    return *p ? p + 1 : p;
}
static const char *jskip(const char *p) {                /* returns after the value at p */
    p = jws(p);
    if (*p == '"') return jskip_str(p);
    if (*p == '{' || *p == '[') {
        int depth = 0;
        do {
            if (*p == '"') { p = jskip_str(p); continue; }
            if (*p == '{' || *p == '[') depth++;
            else if (*p == '}' || *p == ']') depth--;
            p++;
        } while (*p && depth > 0);
        return p;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']') p++;
    return p;
}
/* The value of a direct member of the object at `obj`, or NULL. */
static const char *jmember(const char *obj, const char *key) {
    if (!obj) return NULL;
    const char *p = jws(obj);
    if (*p != '{') return NULL;
    size_t kl = strlen(key);
    for (p = jws(p + 1); *p == '"';) {
        const char *k = p + 1, *ke = jskip_str(p);
        p = jws(ke);
        if (*p != ':') return NULL;
        p = jws(p + 1);
        if ((size_t)(ke - 1 - k) == kl && !memcmp(k, key, kl)) return p;
        p = jws(jskip(p));
        if (*p != ',') return NULL;
        p = jws(p + 1);
    }
    return NULL;
}
static const char *jfirst(const char *arr) {
    if (!arr) return NULL;
    const char *p = jws(arr);
    if (*p != '[') return NULL;
    p = jws(p + 1);
    return *p == ']' || !*p ? NULL : p;
}
static const char *jnext(const char *elem) {
    const char *p = jws(jskip(elem));
    return *p == ',' ? jws(p + 1) : NULL;
}
static int jstring(const char *val, char *out, size_t cap) {
    out[0] = 0;
    if (!val || *val != '"') return 0;
    const char *e = jskip_str(val) - 1;
    if (e <= val) return 0;                              /* a lone quote at the end of the text */
    size_t n = (size_t)(e - val - 1);
    if (n >= cap) n = cap - 1;
    memcpy(out, val + 1, n);
    out[n] = 0;
    unescape(out);
    return out[0] != 0;
}

/* Each line of soundcloud.txt is a source: a profile or a playlist. Each brings up to SC_PER_SOURCE tracks, all
   together at most SC_MAX_TRACKS (the player holds 4096 entries for everything); a source over either limit is cut
   and says so in soundcloud.sources. A track two sources name is listed once, for the first. */
#define SC_PER_SOURCE 600
#define SC_MAX_TRACKS 2400
struct sync {
    FILE *list, *dates, *parts;
    char (*seen)[160];          /* track pages already written */
    char (*art)[2][256];        /* per track: name, picture address */
    int n;
    char ids[SC_PER_SOURCE][24]; int nids;   /* playlist tracks the answer only names by id */
    int ids_done;
    char src[96];               /* the source being read: its name */
    int src_n, capped;          /* its tracks so far; a limit cut it */
};

/* The track's title as artist and title: split at the first separator of the first kind it holds, else the title
   as it is and the uploader as the artist. Runs of blanks become one, both parts are trimmed, and a split that would
   leave a part empty is not made. */
void sc_split_title(const char *t, const char *uploader, char *artist, size_t acap, char *title, size_t tcap) {
    static const char *const SEP[] = { " - ", " \xE2\x80\x93 ", " \xE2\x80\x94 ", " @ ", "_" };   /* - en dash em dash @ _ */
    char a[300] = "", b[300];
    snprintf(b, sizeof b, "%s", t);
    for (size_t k = 0; k < sizeof SEP / sizeof *SEP; k++) {
        const char *at = strstr(t, SEP[k]);
        if (!at) continue;
        char x[300], y[300];
        snprintf(x, sizeof x, "%.*s", (int)(at - t), t);
        snprintf(y, sizeof y, "%s", at + strlen(SEP[k]));
        if (strspn(x, " ") == strlen(x) || strspn(y, " ") == strlen(y)) continue;
        snprintf(a, sizeof a, "%s", x);
        snprintf(b, sizeof b, "%s", y);
        break;
    }
    if (!a[0]) snprintf(a, sizeof a, "%s", uploader);
    char *part[2] = { a, b };
    for (int i = 0; i < 2; i++) {                    /* blanks: one at a time, none at either end */
        char *o = part[i];
        for (const char *p = part[i]; *p; p++) if (*p != ' ' || (o > part[i] && o[-1] != ' ')) *o++ = *p;
        while (o > part[i] && o[-1] == ' ') o--;
        *o = 0;
    }
    snprintf(artist, acap, "%s", a);
    snprintf(title, tcap, "%s", b);
}

/* A text as one column of soundcloud.parts: no tabs or line breaks. */
static void column(char *s) { for (; *s; s++) if (*s == '\t' || (unsigned char)*s < 0x20) *s = ' '; }

/* A name as it may stand left of "=" in the list and as a file name: no = | and no path characters. */
static void list_name(char *s) {
    for (; *s; s++)
        if (*s == '=' || *s == '|' || *s == '/' || *s == '\\' || *s == ':' || *s == '*' || *s == '?' || *s == '"' || *s == '<' ||
            *s == '>' || (unsigned char)*s < 0x20)
            *s = '_';
}

static void sync_track(struct sync *y, const char *t) {
    char title[160], user[80], page[160], art[256], name[256];
    if (y->n >= SC_MAX_TRACKS || y->src_n >= SC_PER_SOURCE) { y->capped = 1; return; }
    if (!jstring(jmember(t, "title"), title, sizeof title)) {      /* only an id: ask for the track later */
        const char *id = jmember(t, "id");
        if (id && !y->ids_done && y->nids < SC_PER_SOURCE) snprintf(y->ids[y->nids++], sizeof y->ids[0], "%.*s", (int)(jskip(id) - id), id);
        return;
    }
    if (!jstring(jmember(t, "permalink_url"), page, sizeof page)) return;
    for (int i = 0; i < y->n; i++) if (!strcmp(y->seen[i], page)) return;   /* an earlier source has it */
    const char *u = jmember(t, "user");
    jstring(jmember(u, "username"), user, sizeof user);
    if (!jstring(jmember(t, "artwork_url"), art, sizeof art)) jstring(jmember(u, "avatar_url"), art, sizeof art);
    char *lg = strstr(art, "-large.");
    if (lg && strlen(art) + 4 < sizeof art) { memmove(lg + 9, lg + 6, strlen(lg + 6) + 1); memcpy(lg, "-t300x300", 9); }
    if (user[0] && strncasecmp(title, user, strlen(user))) snprintf(name, sizeof name, "%s - %s", user, title);
    else snprintf(name, sizeof name, "%s", title);
    list_name(name);
    fprintf(y->list, "%s=%s\n", name, page);
    char when[40] = "";                              /* the day it was published, as YYYY-MM-DD */
    if (!jstring(jmember(t, "display_date"), when, sizeof when)) jstring(jmember(t, "created_at"), when, sizeof when);
    when[10] = 0;
    if (y->dates) fprintf(y->dates, "%s\n", when);
    if (y->parts) {                                  /* artist, title and source apart */
        char ar[300], ti[300];
        column(user);
        column(title);
        sc_split_title(title, user, ar, sizeof ar, ti, sizeof ti);
        fprintf(y->parts, "%s\t%s\t%s\n", ar, ti, y->src);
    }
    snprintf(y->seen[y->n], sizeof y->seen[0], "%s", page);
    snprintf(y->art[y->n][0], 256, "%s", name);
    snprintf(y->art[y->n][1], 256, "%s", art);
    y->n++;
    y->src_n++;
}

/* The tracks of the current source that came only as ids, 40 per request. */
static void sync_ids(struct sync *y, void **keep, const char *id, char *json, char *req, size_t reqcap) {
    int nids = y->nids;
    y->ids_done = 1;                                  /* a track without a title in these answers is not asked for again */
    for (int i = 0; i < nids && !y->capped;) {
        int o = snprintf(req, reqcap, SC_API "/tracks?client_id=%s&ids=", id);
        for (int k = 0; k < 40 && i < nids; k++, i++) o += snprintf(req + o, reqcap - (size_t)o, "%s%s", k ? "%2C" : "", y->ids[i]);
        if (http_fetch(keep, req, json, 8u << 20, NULL) != 200) continue;
        for (const char *t = jfirst(json); t; t = jnext(t)) sync_track(y, t);
    }
}

static int sync_run(const char *dir) {
    char path[512], tmp[512], line[512], id[34], req[2048], uid[32] = "";
    struct sync *y = calloc(1, sizeof *y);
    char *json = malloc(8u << 20);
    void *keep = NULL;
    int total = -1;
    snprintf(path, sizeof path, "%s/soundcloud.txt", dir);
    FILE *in = fopen(path, "r");
    if (!y || !json || !in || client_id(id, 0)) goto done;
    y->seen = calloc(SC_MAX_TRACKS, sizeof *y->seen);
    y->art = calloc(SC_MAX_TRACKS, sizeof *y->art);
    snprintf(tmp, sizeof tmp, "%s/soundcloud.list.tmp", dir);
    if (!y->seen || !y->art || !(y->list = fopen(tmp, "w"))) goto done;
    char dtmp[512], dpath[512];
    snprintf(dtmp, sizeof dtmp, "%s/soundcloud.dates.tmp", dir);
    snprintf(dpath, sizeof dpath, "%s/soundcloud.dates", dir);
    y->dates = fopen(dtmp, "w");
    char ptmp[512], ppath[512];
    snprintf(ptmp, sizeof ptmp, "%s/soundcloud.parts.tmp", dir);
    snprintf(ppath, sizeof ppath, "%s/soundcloud.parts", dir);
    y->parts = fopen(ptmp, "w");
    char stmp[512], spath[512];
    snprintf(stmp, sizeof stmp, "%s/soundcloud.sources.tmp", dir);
    snprintf(spath, sizeof spath, "%s/soundcloud.sources", dir);
    FILE *srcs = fopen(stmp, "w");

    while (fgets(line, sizeof line, in)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!sc_is_soundcloud(line)) continue;
        char enc[1024], kind[16] = "";
        const char *why = "";
        y->src_n = y->nids = y->ids_done = y->capped = 0;
        snprintf(y->src, sizeof y->src, "%s", line);
        url_encode(line, enc, sizeof enc);
        snprintf(req, sizeof req, SC_API "/resolve?url=%s&client_id=%s", enc, id);
        if (http_fetch(&keep, req, json, 8u << 20, NULL) != 200) why = "unreachable";
        else jstring(jmember(json, "kind"), kind, sizeof kind);
        const char *v = jmember(json, "id");
        char nm[96];                                     /* the source's name: the playlist's title, the user's name */
        if (!why[0] && jstring(jmember(json, !strcmp(kind, "playlist") ? "title" : "username"), nm, sizeof nm)) snprintf(y->src, sizeof y->src, "%s", nm);
        column(y->src);
        if (why[0]) {
        } else if (!strcmp(kind, "playlist")) {          /* a playlist (.../sets/...): its tracks, some only as ids */
            for (const char *pt = jfirst(jmember(json, "tracks")); pt; pt = jnext(pt)) sync_track(y, pt);
        } else if (!strcmp(kind, "user") && v) {         /* a profile: its stream of tracks, reposts and playlists */
            snprintf(uid, sizeof uid, "%.*s", (int)(jskip(v) - v), v);
            snprintf(req, sizeof req, SC_API "/stream/users/%s?limit=100&client_id=%s", uid, id);
            for (int page = 0; page < 6 && req[0] && !y->capped; page++) {
                if (http_fetch(&keep, req, json, 8u << 20, NULL) != 200) break;
                for (const char *it = jfirst(jmember(json, "collection")); it; it = jnext(it)) {
                    const char *t = jmember(it, "track"), *pl = jmember(it, "playlist");
                    if (t) sync_track(y, t);
                    for (const char *pt = jfirst(jmember(pl, "tracks")); pt; pt = jnext(pt)) sync_track(y, pt);
                }
                char next[1024];
                req[0] = 0;
                if (jstring(jmember(json, "next_href"), next, sizeof next))
                    snprintf(req, sizeof req, "%s%sclient_id=%s", next, strchr(next, '?') ? "&" : "?", id);
            }
        } else why = "unknown";
        sync_ids(y, &keep, id, json, req, sizeof req);
        if (!why[0]) why = y->capped ? "cap" : !y->src_n ? "none" : "";
        if (srcs) fprintf(srcs, "%s\t%s\t%d\t%s\n", line, y->src, y->src_n, why);
    }
    if (srcs && !fclose(srcs)) rename(stmp, spath);   /* what each source brought, also when none brought anything */
    fclose(y->list);
    y->list = NULL;
    total = y->n;
    if (y->dates) fclose(y->dates);
    int parts_ok = y->parts && !fclose(y->parts);
    y->parts = NULL;
    if (total > 0) {
        snprintf(path, sizeof path, "%s/soundcloud.list", dir);
        if (!parts_ok) remove(ppath);                 /* no parts rather than another list's: the reader splits names */
        rename(tmp, path);
        rename(dtmp, dpath);
        if (parts_ok) rename(ptmp, ppath);
    } else { remove(tmp); remove(dtmp); remove(ptmp); }

    snprintf(path, sizeof path, "%s/covers", dir);
    mkdir(path, 0777);
    for (int i = 0; i < y->n; i++) {                  /* pictures: only what is missing */
        if (!y->art[i][1][0]) continue;
        snprintf(path, sizeof path, "%s/covers/%s.jpg", dir, y->art[i][0]);
        if (!access(path, F_OK)) continue;
        size_t len = 0;
        if (http_fetch(&keep, y->art[i][1], json, 8u << 20, &len) != 200 || len < 100) continue;
        FILE *f = fopen(path, "wb");
        if (f) { fwrite(json, 1, len, f); fclose(f); }
    }
done:
    if (in) fclose(in);
    if (y && y->list) fclose(y->list);
    if (y && y->parts) fclose(y->parts);
    http_keep_close(&keep);
    if (y) { free(y->seen); free(y->art); }
    free(y);
    free(json);
    return total;
}

void sc_parts(const char *name, const char *parts, char *artist, size_t acap, char *title, size_t tcap, char *source, size_t scap) {
    const char *tab = parts ? strchr(parts, '\t') : NULL, *tab2 = tab ? strchr(tab + 1, '\t') : NULL;
    size_t tl = tab ? (tab2 ? (size_t)(tab2 - tab - 1) : strcspn(tab + 1, "\r\n")) : 0;
    snprintf(source, scap, "%.*s", tab2 ? (int)strcspn(tab2 + 1, "\r\n") : 0, tab2 ? tab2 + 1 : "");
    if (tl) {
        snprintf(artist, acap, "%.*s", (int)(tab - parts), parts);
        snprintf(title, tcap, "%.*s", (int)tl, tab + 1);
    } else sc_split_title(name, "", artist, acap, title, tcap);   /* synced before the parts were kept */
}

/* Two syncs at once would write the same temporary files: the second one returns at once. */
int sc_sync(const char *dir) {
    static int busy;
    if (__atomic_exchange_n(&busy, 1, __ATOMIC_ACQ_REL)) return -1;
    int n = sync_run(dir);
    __atomic_store_n(&busy, 0, __ATOMIC_RELEASE);
    return n;
}
