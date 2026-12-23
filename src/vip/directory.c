// The station directory for the in-game menu (see directory.h).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "directory.h"
#include "genres.h"

// ---------------- the directory's answer ----------------
/* The value of "key" inside the flat object [obj, end): a string without its quotes and escapes, or a number as
   text. Returns 1 when the key is there. */
static int field(const char *obj, const char *end, const char *key, char *out, size_t cap) {
    char pat[40];
    int n = snprintf(pat, sizeof pat, "\"%s\":", key);
    out[0] = 0;
    for (const char *p = obj; p + n < end; p++) {
        if (*p != '"') continue;
        if (!strncmp(p, pat, (size_t)n) && (p == obj || p[-1] == '{' || p[-1] == ',')) {
            const char *v = p + n;
            size_t o = 0;
            if (*v != '"') {                           /* a number, true, false or null */
                while (v < end && *v != ',' && *v != '}' && o + 1 < cap) out[o++] = *v++;
                out[o] = 0;
                return strcmp(out, "null") != 0;
            }
            for (v++; v < end && *v != '"'; v++) {
                unsigned c = (unsigned char)*v;
                if (c == '\\' && v + 1 < end) {
                    c = (unsigned char)*++v;
                    if (c == 'n' || c == 'r' || c == 't') c = ' ';
                    else if (c == 'u' && v + 4 < end) {    /* \uXXXX as UTF-8; a surrogate half becomes a blank */
                        char hex[5] = { v[1], v[2], v[3], v[4], 0 };
                        c = (unsigned)strtoul(hex, NULL, 16);
                        v += 4;
                        if (c >= 0xD800 && c <= 0xDFFF) c = ' ';
                        if (c >= 0x800) { if (o + 4 < cap) { out[o++] = (char)(0xE0 | c >> 12); out[o++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[o++] = (char)(0x80 | (c & 0x3F)); } continue; }
                        if (c >= 0x80) { if (o + 3 < cap) { out[o++] = (char)(0xC0 | c >> 6); out[o++] = (char)(0x80 | (c & 0x3F)); } continue; }
                    }
                }
                if (o + 1 < cap) out[o++] = (char)c;
            }
            out[o] = 0;
            return 1;
        }
        for (p++; p < end && *p != '"'; p++) if (*p == '\\') p++;     /* over a string that is not our key */
    }
    return 0;
}

/* A name as stations.txt and a file name can hold it: no sign in front (a # would make the line a comment), no =, |
   or control characters, at most max bytes and not cut inside a character. */
static void tidy(char *s, size_t max) {
    char *from = s;
    while (*from && (unsigned char)*from < 0x80 && !((*from >= '0' && *from <= '9') || ((*from | 32) >= 'a' && (*from | 32) <= 'z'))) from++;
    memmove(s, from, strlen(from) + 1);
    for (char *p = s; *p; p++) if (*p == '=' || *p == '|' || (unsigned char)*p < 0x20) *p = ' ';
    size_t n = strlen(s);
    if (n > max) { n = max; while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--; }
    while (n > 0 && s[n - 1] == ' ') n--;
    s[n] = 0;
}

int dir_parse(const char *json, struct dir_row *rows, int max) {
    int n = 0;
    for (const char *p = json; *p && n < max;) {
        const char *obj = strchr(p, '{');
        if (!obj) break;
        const char *end = obj + 1;
        for (; *end && *end != '}'; end++)                             /* the objects are flat: the next } outside a string */
            if (*end == '"') { for (end++; *end && *end != '"'; end++) if (*end == '\\' && end[1]) end++; if (!*end) break; }
        if (!*end) break;
        struct dir_row *r = &rows[n];
        char tags[200], num[16];
        memset(r, 0, sizeof *r);
        field(obj, end, "name", r->name, sizeof r->name);
        if (!field(obj, end, "url_resolved", r->url, sizeof r->url) || !r->url[0]) field(obj, end, "url", r->url, sizeof r->url);
        field(obj, end, "tags", tags, sizeof tags);
        tags[strcspn(tags, ",")] = 0;
        snprintf(r->genre, sizeof r->genre, "%s", tags);
        field(obj, end, "countrycode", r->cc, sizeof r->cc);
        field(obj, end, "favicon", r->icon, sizeof r->icon);
        if (field(obj, end, "bitrate", num, sizeof num)) r->bitrate = atoi(num);
        tidy(r->name, 40);
        tidy(r->genre, 20);
        if (strncmp(r->icon, "http://", 7) && strncmp(r->icon, "https://", 8)) r->icon[0] = 0;
        if (r->name[0] && (!strncmp(r->url, "http://", 7) || !strncmp(r->url, "https://", 8)) && !strpbrk(r->url, "\r\n ")) n++;
        p = end + 1;
    }
    return n;
}

/* The stations a tag has, out of the directory's list of tags: counts[1 + i] for RADIO_GENRES[i]. */
void dir_parse_counts(const char *json, int counts[17]) {
    for (const char *p = json; *p;) {
        const char *obj = strchr(p, '{');
        if (!obj) break;
        const char *end = strchr(obj, '}');
        if (!end) break;
        char name[48], num[16];
        if (field(obj, end, "name", name, sizeof name) && field(obj, end, "stationcount", num, sizeof num))
            for (int i = 0; i < 16; i++) if (!strcmp(name, RADIO_GENRES[i])) counts[1 + i] = atoi(num);
        p = end + 1;
    }
}

// ---------------- the cache's decisions ----------------
void dir_cache_name(const char *tag, const char *cc, int offset, char *out, size_t cap) {
    unsigned h = 2166136261u;
    for (const char *p = tag; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
    char c[3] = "xx";
    if (cc[0] && cc[1] && !cc[2]) for (int i = 0; i < 2; i++) c[i] = (char)((cc[i] | 32) >= 'a' && (cc[i] | 32) <= 'z' ? cc[i] | 32 : 'x');
    snprintf(out, cap, "q-%s-%d-%08x.json", c, offset < 0 ? 0 : offset, h);
}

int dir_cache_fresh(long long at, long long now) { return at > 0 && at <= now && now - at < DIR_FRESH; }

int dir_evict(const long long *mtime, const long *size, int n, int max_n, long max_bytes, int *drop) {
    long total = 0;
    int left = n, out = 0;
    for (int i = 0; i < n; i++) total += size[i];
    while (left > 0 && (left > max_n || total > max_bytes)) {   /* the oldest that is still there */
        int old = -1;
        for (int i = 0; i < n; i++) {
            int gone = 0;
            for (int k = 0; k < out && !gone; k++) gone = drop[k] == i;
            if (!gone && (old < 0 || mtime[i] < mtime[old])) old = i;
        }
        drop[out++] = old;
        total -= size[old];
        left--;
    }
    return out;
}

int dir_retry_ms(int round, long status) {
    static const int wait[] = { 2000, 4000, 8000 };
    if (status > 0 && status != 429 && status < 500) return -1;
    return round >= 1 && round <= 3 ? wait[round - 1] : -1;
}

int dir_pass_due(long long last, long long now) { return last <= 0 || now < last || now - last >= DIR_FRESH; }

#ifndef DIR_NO_NET
#include <dirent.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include "../player/audio_stream.h"
#include "../player/radio_version.h"
#include "../player/web.h"
#include "picture.h"

/* Asked in turn. radio-browser.info's documentation (api.radio-browser.info, read 2026-12-11) names de1 and the DNS
   name all.api.radio-browser.info, which lists every server; it names no other mirror. */
static const char *const SERVERS[] = { "https://de1.api.radio-browser.info", "https://de2.api.radio-browser.info", "https://all.api.radio-browser.info" };
#define LOGO_MAX (1024 * 1024)                  /* a logo as fetched; the picture store keeps it small (picture.h) */
#define PRELOAD_GAP_MS 2000                     /* the preload's pause between two requests, at least */
#define PRELOAD_PICS 300                        /* logos a preload pass fetches, at most */
static char g_dir[128], g_cache[160];
static int (*g_check)(const char *url, char *why, size_t cap);
static int (*g_icon)(const char *name, const char *url);
static int (*g_hold)(void);
static log_fn L;
static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER, g_trim_mx = PTHREAD_MUTEX_INITIALIZER;
static struct dir_row g_row[DIR_PAGE];
static int g_n, g_state = 2, g_offset, g_finding, g_adding, g_changed, g_counting;
static unsigned g_gen;                          /* +1 with every question: an older one's work is dropped */
static char g_tag[40], g_cc[4], g_result[200];
static int g_counts[17] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
static long long g_asked_at;                    /* when the last request went out, ms */

static long long now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000; }
static void asked(void) { pthread_mutex_lock(&g_mx); g_asked_at = now_ms(); pthread_mutex_unlock(&g_mx); }
static int superseded(unsigned gen) { pthread_mutex_lock(&g_mx); int s = gen != g_gen; pthread_mutex_unlock(&g_mx); return s; }

/* One GET at the first server that answers 200; while dir_retry_ms allows, `rounds` times across them with a pause
   between. gen: the question it answers (0 none), a newer one ends the waiting. Returns the body's length, -1 when no
   server answered, -2 when a newer question came. */
static long ask(const char *path, char *out, size_t cap, int rounds, unsigned gen) {
    char url[520];
    for (int r = 1;; r++) {
        long st = -1;
        for (size_t s = 0; s < sizeof SERVERS / sizeof *SERVERS; s++) {
            void *keep = NULL;
            size_t len = 0;
            snprintf(url, sizeof url, "%s%s", SERVERS[s], path);
            asked();
            st = http_fetch(&keep, url, out, cap - 1, &len);
            http_keep_close(&keep);
            if (st == 200 && len < cap) { out[len] = 0; return (long)len; }
            L("directory: %s answered %ld", SERVERS[s], st);
        }
        int ms = r < rounds ? dir_retry_ms(r, st) : -1;
        if (ms < 0) return -1;
        for (int t = 0; t < ms; t += 100) { usleep(100000); if (gen && superseded(gen)) return -2; }
    }
}

/* A cached answer's body into out and the time it was fetched into *at. Returns the body's length, -1 for none. */
static long cache_read(const char *name, char *out, size_t cap, long long *at) {
    char p[300], head[32];
    snprintf(p, sizeof p, "%s/%s", g_cache, name);
    FILE *f = fopen(p, "rb");
    if (!f) return -1;
    if (!fgets(head, sizeof head, f)) { fclose(f); return -1; }
    *at = atoll(head);
    size_t n = fread(out, 1, cap - 1, f);
    fclose(f);
    out[n] = 0;
    return (long)n;
}
static void cache_write(const char *name, const char *body, size_t len) {
    char p[300], tmp[310];
    snprintf(p, sizeof p, "%s/%s", g_cache, name);
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    fprintf(f, "%lld\n", (long long)time(NULL));
    int ok = fwrite(body, 1, len, f) == len;
    if (fclose(f) || !ok || rename(tmp, p)) remove(tmp);
}
/* The cache folder within its caps, the cached answers (q-*) and the logos (*.png, *.jpg) each on their own. */
static void cache_trim(void) {
    static char names[1200][40];
    static long long mt[1200];
    static long sz[1200];
    static int drop[1200];
    char p[300];
    struct stat st;
    pthread_mutex_lock(&g_trim_mx);
    for (int logos = 0; logos < 2; logos++) {
        int n = 0;
        DIR *d = opendir(g_cache);
        for (struct dirent *e; d && n < 1200 && (e = readdir(d));) {
            const char *dot = strrchr(e->d_name, '.');
            int logo = dot && (!strcmp(dot, ".png") || !strcmp(dot, ".jpg"));
            if ((logos ? !logo : strncmp(e->d_name, "q-", 2)) || strlen(e->d_name) >= sizeof names[0]) continue;
            snprintf(p, sizeof p, "%s/%s", g_cache, e->d_name);
            if (stat(p, &st)) continue;
            snprintf(names[n], sizeof names[0], "%s", e->d_name);
            mt[n] = st.st_mtime;
            sz[n++] = (long)st.st_size;
        }
        if (d) closedir(d);
        int k = dir_evict(mt, sz, n, logos ? DIR_LOGO_FILES : DIR_Q_FILES, logos ? DIR_LOGO_BYTES : DIR_Q_BYTES, drop);
        for (int i = 0; i < k; i++) { snprintf(p, sizeof p, "%s/%s", g_cache, names[drop[i]]); remove(p); }
        if (k) L("directory: %d old %s out of the cache", k, logos ? "logos" : "answers");
    }
    pthread_mutex_unlock(&g_trim_mx);
}

/* A station's logo into <data>/dircache/<key>.png or .jpg through the picture store (which scales a large one
   down), unless it is there. buf: LOGO_MAX bytes of the caller's. Returns 1 when it asked the network. */
static int logo(const struct dir_row *r, char *buf) {
    char base[300], p[310];
    size_t len = 0;
    void *keep = NULL;
    snprintf(base, sizeof base, "%s/%s", g_cache, r->key);
    snprintf(p, sizeof p, "%s.png", base);
    if (!access(p, F_OK)) return 0;
    snprintf(p, sizeof p, "%s.jpg", base);
    if (!access(p, F_OK)) return 0;
    asked();
    long st = http_fetch(&keep, r->icon, buf, LOGO_MAX, &len);
    http_keep_close(&keep);
    if (st == 200 && len) pic_store(base, (const unsigned char *)buf, len);
    return 1;
}

/* A page of the directory's answer into rows, each with the name of its logo's file (a number of its address). */
static int page_rows(const char *json, struct dir_row *rows) {
    int n = dir_parse(json, rows, DIR_PAGE);
    for (int i = 0; i < n; i++) {
        unsigned h = 2166136261u;
        for (const char *p = rows[i].icon; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
        if (rows[i].icon[0]) snprintf(rows[i].key, sizeof rows[i].key, "%08x", h);
    }
    return n;
}
/* The address of a page: stations with this tag and country code ("" any) from offset, most listened first. */
static void page_path(const char *tag, const char *cc, int offset, char *path, size_t cap) {
    char enc[130] = "";
    for (size_t i = 0, o = 0; tag[i] && o + 4 < sizeof enc; i++) {        /* the tag as part of an address */
        unsigned char c = (unsigned char)tag[i];
        if ((c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z')) enc[o++] = (char)c; else o += (size_t)snprintf(enc + o, 4, "%%%02X", c);
        enc[o] = 0;
    }
    snprintf(path, cap, "/json/stations/search?limit=%d&offset=%d&hidebroken=true&codec=MP3&order=clickcount&reverse=true%s%s%s%s",
             DIR_PAGE, offset, enc[0] ? "&tag=" : "", enc, cc[0] ? "&countrycode=" : "", cc);
}
/* The page for question gen, when that is still the one asked. Returns 1 when it is. */
static int publish(unsigned gen, const struct dir_row *rows, int n, int state) {
    pthread_mutex_lock(&g_mx);
    int current = gen == g_gen;
    if (current) { memcpy(g_row, rows, sizeof g_row); g_n = n; g_state = state; }
    pthread_mutex_unlock(&g_mx);
    return current;
}

static void *find_thread(void *arg) {
    static char json[192 * 1024];
    static struct dir_row rows[DIR_PAGE];
    char *buf = malloc(LOGO_MAX);
    (void)arg;
    for (;;) {
        char tag[40], cc[4], path[400], name[64];
        unsigned gen;
        int offset, n = 0;
        long long at = 0;
        pthread_mutex_lock(&g_mx);
        snprintf(tag, sizeof tag, "%s", g_tag);
        snprintf(cc, sizeof cc, "%s", g_cc);
        offset = g_offset;
        gen = g_gen;
        pthread_mutex_unlock(&g_mx);
        page_path(tag, cc, offset, path, sizeof path);
        dir_cache_name(tag, cc, offset, name, sizeof name);
        long len = cache_read(name, json, sizeof json, &at);       /* the cached answer at once, */
        int cached = len >= 0;
        if (cached) { n = page_rows(json, rows); publish(gen, rows, n, 1); }
        if (!cached || !dir_cache_fresh(at, (long long)time(NULL))) {   /* then, when it is older than a day, the directory */
            len = ask(path, json, sizeof json, 4, gen);
            if (len >= 0) { cache_write(name, json, (size_t)len); n = page_rows(json, rows); publish(gen, rows, n, 1); }
            else if (len == -1 && !cached) publish(gen, rows, 0, 2);   /* no answer and nothing cached: the error */
            L("directory: tag \"%s\" country \"%s\" from %d: %s, %d stations%s", tag, cc, offset, len >= 0 ? "answered" : "no answer", n,
              len < 0 && cached ? " (the cached ones)" : "");
        }
        for (int i = 0; buf && len != -2 && i < n && !superseded(gen); i++)   /* the page is out; now its logos */
            if (rows[i].key[0]) logo(&rows[i], buf);
        cache_trim();
        pthread_mutex_lock(&g_mx);
        if (gen == g_gen) { g_finding = 0; pthread_mutex_unlock(&g_mx); free(buf); return NULL; }
        pthread_mutex_unlock(&g_mx);                                       /* a newer question waits: answer that */
    }
}

void dir_find(const char *tag, const char *cc, int offset) {
    pthread_t t;
    pthread_mutex_lock(&g_mx);
    snprintf(g_tag, sizeof g_tag, "%s", tag);
    snprintf(g_cc, sizeof g_cc, "%s", cc);
    g_offset = offset < 0 ? 0 : offset;
    g_state = 0; g_n = 0; g_gen++;
    int start = !g_finding;
    g_finding = 1;
    pthread_mutex_unlock(&g_mx);
    if (!start) return;                                                    /* the running thread takes the new question */
    if (pthread_create(&t, NULL, find_thread, NULL)) { pthread_mutex_lock(&g_mx); g_finding = 0; g_state = 2; pthread_mutex_unlock(&g_mx); }
    else pthread_detach(t);
}

int dir_found(char *out, size_t cap) {
    pthread_mutex_lock(&g_mx);
    int m = snprintf(out, cap, "%d %d", g_state, g_offset);
    for (int i = 0; i < g_n && m < (int)cap - 180; i++)
        m += snprintf(out + m, cap - (size_t)m, "\n%s|%s|%s|%d|%s", g_row[i].name, g_row[i].genre, g_row[i].cc, g_row[i].bitrate, g_row[i].key);
    pthread_mutex_unlock(&g_mx);
    return m;
}

/* The stations per genre (counts.txt in the cache: the time fetched, then the 17 numbers): the cached ones at once,
   the directory's when those are older than a day. preload: a pass asks once, with a pause between its two requests.
   Returns 1 when the counts are known. */
static int counts_get(int preload) {
    static char json[256 * 1024];
    static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;       /* the counting thread and the preload share json */
    int c[17], ok = 0;
    long long at = 0;
    pthread_mutex_lock(&one);
    if (cache_read("counts.txt", json, sizeof json, &at) >= 0) {
        char *p = json;
        for (int i = 0; i < 17; i++) c[i] = (int)strtol(p, &p, 10);
        pthread_mutex_lock(&g_mx);
        memcpy(g_counts, c, sizeof g_counts);
        pthread_mutex_unlock(&g_mx);
        ok = 1;
    }
    if (!(ok && dir_cache_fresh(at, (long long)time(NULL)))) {
        for (int i = 0; i < 17; i++) c[i] = 0;
        long len = ask("/json/tags?order=stationcount&reverse=true&limit=400&hidebroken=true", json, sizeof json, preload ? 1 : 4, 0);
        if (len >= 0) {
            dir_parse_counts(json, c);
            if (preload) usleep(PRELOAD_GAP_MS * 1000);
            if (ask("/json/stats", json, sizeof json, preload ? 1 : 4, 0) >= 0) {   /* all stations, for "Most popular" */
                const char *p = strstr(json, "\"stations\":");
                if (p) c[0] = atoi(p + 11);
            }
            int m = 0;
            for (int i = 0; i < 17; i++) m += snprintf(json + m, sizeof json - (size_t)m, "%s%d", i ? " " : "", c[i]);
            cache_write("counts.txt", json, (size_t)m);
            pthread_mutex_lock(&g_mx);
            memcpy(g_counts, c, sizeof g_counts);
            pthread_mutex_unlock(&g_mx);
            ok = 1;
        }
        L("directory: station counts %s (techno %d)", len >= 0 ? "read" : ok ? "not read, the cached ones" : "not read", c[1]);
    }
    pthread_mutex_unlock(&one);
    return ok;
}
static void *count_thread(void *arg) {
    (void)arg;
    int ok = counts_get(0);                                           /* the cached counts at once, then the directory's */
    pthread_mutex_lock(&g_mx);
    g_counting = ok ? 2 : 0;                                               /* none: the next question tries again */
    pthread_mutex_unlock(&g_mx);
    return NULL;
}

// ---------------- the preload ----------------
/* Waits until the preload may send its next request: no question of the menu under way, the player not holding it
   back (g_hold), and PRELOAD_GAP_MS since the last request. */
static void preload_wait(void) {
    for (;;) {
        pthread_mutex_lock(&g_mx);
        int menu = g_finding || g_counting == 1 || g_adding;
        long long since = now_ms() - g_asked_at;
        pthread_mutex_unlock(&g_mx);
        if (!menu && since >= PRELOAD_GAP_MS && !(g_hold && g_hold())) return;
        sleep(0);                                                          /* on the PC the thread ends here when the plugin does */
        usleep(500000);
    }
}
/* Once a day, while the player is idle: for "all countries" and each country of the menu's list (genres.h), the first
   page of "Most popular" and of each of the sixteen genres, the genre counts, and the logos of those pages. A page
   cached less than a day ago is not asked again. One request at a time, PRELOAD_GAP_MS apart at least; after two
   failures in a row ten minutes of rest. At most 2 + 10 x 17 = 172 requests to the directory and PRELOAD_PICS logos
   (to the stations' own servers) a pass. The time of the last full pass: <data>/dircache/preload.time. */
static void *preload_thread(void *arg) {
    static char json[192 * 1024];
    static struct dir_row rows[DIR_PAGE];
    char *buf = malloc(LOGO_MAX), stamp[200], path[400], name[64];
    (void)arg;
    snprintf(stamp, sizeof stamp, "%s/preload.time", g_cache);
    sleep(120);                                                            /* the start of the game and the player first */
    for (;;) {
        long long last = 0;
        FILE *f = fopen(stamp, "r");
        if (f) { if (fscanf(f, "%lld", &last) != 1) last = 0; fclose(f); }
        if (!buf || !dir_pass_due(last, (long long)time(NULL))) { sleep(600); continue; }
        int fails = 0, requests = 0, pics = 0;
        L("directory: preload pass starts");
        preload_wait();
        counts_get(1);
        for (int job = 0; job < RADIO_COUNTRIES * 17; job++) {
            const char *cc = RADIO_COUNTRY[job / 17][0], *tag = job % 17 ? RADIO_GENRES[job % 17 - 1] : "";
            long long at = 0;
            dir_cache_name(tag, cc, 0, name, sizeof name);
            long len = cache_read(name, json, sizeof json, &at);
            if (len < 0 || !dir_cache_fresh(at, (long long)time(NULL))) {
                preload_wait();
                requests++;
                page_path(tag, cc, 0, path, sizeof path);
                if ((len = ask(path, json, sizeof json, 1, 0)) < 0) {
                    if (++fails >= 2) { L("directory: preload rests ten minutes after two failures"); sleep(600); fails = 0; }
                    continue;
                }
                fails = 0;
                cache_write(name, json, (size_t)len);
            }
            int n = page_rows(json, rows);
            for (int i = 0; i < n && pics < PRELOAD_PICS; i++) {
                if (!rows[i].key[0]) continue;
                preload_wait();
                pics += logo(&rows[i], buf);
            }
        }
        cache_trim();
        if ((f = fopen(stamp, "w"))) { fprintf(f, "%lld\n", (long long)time(NULL)); fclose(f); }
        L("directory: preload pass done, %d pages asked, %d logos fetched", requests, pics);
    }
    return NULL;
}

void dir_init(const char *data_dir, int (*check)(const char *url, char *why, size_t cap),
                  int (*icon)(const char *name, const char *url), int (*hold)(void), log_fn log) {
    pthread_t t;
    snprintf(g_dir, sizeof g_dir, "%s", data_dir);
    snprintf(g_cache, sizeof g_cache, "%s/dircache", data_dir);
    mkdir(g_cache, 0755);
    g_check = check; g_icon = icon; g_hold = hold; L = log;
    if (!pthread_create(&t, NULL, preload_thread, NULL)) pthread_detach(t);
}

int dir_counts(char *out, size_t cap) {
    pthread_t t;
    int m = 0, start;
    pthread_mutex_lock(&g_mx);
    start = !g_counting;
    if (start) g_counting = 1;
    for (int i = 0; i < 17 && m < (int)cap - 12; i++) m += snprintf(out + m, cap - (size_t)m, "%s%d", i ? " " : "", g_counts[i]);
    pthread_mutex_unlock(&g_mx);
    if (start) { if (pthread_create(&t, NULL, count_thread, NULL)) { pthread_mutex_lock(&g_mx); g_counting = 0; pthread_mutex_unlock(&g_mx); } else pthread_detach(t); }
    return m;
}

static void result(const char *fmt, const char *a, const char *b) {
    pthread_mutex_lock(&g_mx);
    snprintf(g_result, sizeof g_result, fmt, a, b);
    pthread_mutex_unlock(&g_mx);
}

/* How stations.txt stands for adding `url`: its stations, whether one has that address, whether it ends in a line
   break. Called with web_stations_mx held. */
static int list_state(const char *path, const char *url, int *known, int *ends) {
    char line[768];
    int count = 0;
    *known = 0; *ends = 1;
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof line, f)) {
        const char *u = strstr(line, "=http");
        *ends = line[strlen(line) - 1] == '\n';
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '#' || !u || u == line) continue;
        count++;
        if (!strcmp(u + 1, url)) *known = 1;
    }
    if (f) fclose(f);
    return count;
}

static void *add_thread(void *arg) {
    struct dir_row r = *(struct dir_row *)arg;
    char path[256], why[160] = "";
    int count, known, ends, added = 0;
    free(arg);
    result("0 Checking %s%s", r.name, "");
    snprintf(path, sizeof path, "%s/stations.txt", g_dir);
    pthread_mutex_lock(&web_stations_mx);
    count = list_state(path, r.url, &known, &ends);
    pthread_mutex_unlock(&web_stations_mx);
    if (known) result("2 %s is in your list already%s", r.name, "");
    else if (count >= RADIO_MAX_STATIONS) result("2 Your list is full: remove a station first%s%s", "", "");
    else if (g_check(r.url, why, sizeof why)) { result("2 %s: %s", r.name, why); L("directory: %s not added: %s", r.name, why); }
    else {
        pthread_mutex_lock(&web_stations_mx);           /* the list may have changed during the check */
        FILE *f = NULL;
        count = list_state(path, r.url, &known, &ends);
        if (known) result("2 %s is in your list already%s", r.name, "");
        else if (count >= RADIO_MAX_STATIONS) result("2 Your list is full: remove a station first%s%s", "", "");
        else if (!(f = fopen(path, "a"))) result("2 The station list could not be written%s%s", "", "");
        else {
            fprintf(f, "%s%s%s%s=%s\n", ends ? "" : "\n", r.name, r.genre[0] ? "|" : "", r.genre, r.url);
            fclose(f);
            added = 1;
        }
        pthread_mutex_unlock(&web_stations_mx);
    }
    if (added) {
        pthread_mutex_lock(&g_mx);
        g_changed = 1;
        pthread_mutex_unlock(&g_mx);
        if (r.icon[0]) g_icon(r.name, r.icon);                         /* its logo, when it is a PNG or JPEG */
        result("1 Added %s%s", r.name, "");
        L("directory: added %s (%s)", r.name, r.url);
    }
    pthread_mutex_lock(&g_mx);
    g_adding = 0;
    pthread_mutex_unlock(&g_mx);
    return NULL;
}

void dir_add(int n) {
    pthread_t t;
    struct dir_row *r = NULL;
    pthread_mutex_lock(&g_mx);
    if (!g_adding && n >= 0 && n < g_n && (r = malloc(sizeof *r))) { *r = g_row[n]; g_adding = 1; }
    pthread_mutex_unlock(&g_mx);
    if (!r) return;
    if (pthread_create(&t, NULL, add_thread, r)) { free(r); pthread_mutex_lock(&g_mx); g_adding = 0; pthread_mutex_unlock(&g_mx); }
    else pthread_detach(t);
}

int dir_added(char *out, size_t cap) {
    pthread_mutex_lock(&g_mx);
    int m = snprintf(out, cap, "%s", g_result);
    pthread_mutex_unlock(&g_mx);
    return m;
}

int dir_entry(int n, char *out, size_t cap) {
    int ok = 0;
    pthread_mutex_lock(&g_mx);
    if (n >= 0 && n < g_n) { snprintf(out, cap, "%s=%s", g_row[n].name, g_row[n].url); ok = 1; }
    pthread_mutex_unlock(&g_mx);
    return ok;
}

int dir_changed(void) {
    pthread_mutex_lock(&g_mx);
    int c = g_changed;
    g_changed = 0;
    pthread_mutex_unlock(&g_mx);
    return c;
}
#endif
