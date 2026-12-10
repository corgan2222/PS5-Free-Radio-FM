// The station directory for the in-game menu (see vip_dir.h).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "vip_dir.h"
#include "vip_genres.h"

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

int vip_dir_parse(const char *json, struct dir_row *rows, int max) {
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

/* The stations a tag has, out of the directory's list of tags: counts[1 + i] for VIP_GENRES[i]. */
void vip_dir_parse_counts(const char *json, int counts[17]) {
    for (const char *p = json; *p;) {
        const char *obj = strchr(p, '{');
        if (!obj) break;
        const char *end = strchr(obj, '}');
        if (!end) break;
        char name[48], num[16];
        if (field(obj, end, "name", name, sizeof name) && field(obj, end, "stationcount", num, sizeof num))
            for (int i = 0; i < 16; i++) if (!strcmp(name, VIP_GENRES[i])) counts[1 + i] = atoi(num);
        p = end + 1;
    }
}

#ifndef VIP_DIR_NO_NET
#include <dirent.h>
#include <pthread.h>
#include <unistd.h>
#include "../player/audio_stream.h"
#include "../player/radio_version.h"
#include "../player/web.h"

static const char *const SERVERS[] = { "https://de1.api.radio-browser.info", "https://de2.api.radio-browser.info", "https://all.api.radio-browser.info" };
static char g_dir[128];
static int (*g_check)(const char *url, char *why, size_t cap);
static int (*g_icon)(const char *name, const char *url);
static vip_log_fn L;
static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;
static struct dir_row g_row[DIR_PAGE];
static int g_n, g_state = 2, g_offset, g_finding, g_adding, g_changed, g_counting;
static unsigned g_gen;                          /* +1 with every question: an older one's work is dropped */
static char g_tag[40], g_cc[4], g_result[200];
static int g_counts[17] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };

void vip_dir_init(const char *data_dir, int (*check)(const char *url, char *why, size_t cap),
                  int (*icon)(const char *name, const char *url), vip_log_fn log) {
    snprintf(g_dir, sizeof g_dir, "%s", data_dir);
    g_check = check; g_icon = icon; L = log;
}

/* One GET at the first server that answers 200. Returns the body's length, -1 when none did. */
static long ask(const char *path, char *out, size_t cap) {
    char url[520];
    for (size_t s = 0; s < sizeof SERVERS / sizeof *SERVERS; s++) {
        void *keep = NULL;
        size_t len = 0;
        snprintf(url, sizeof url, "%s%s", SERVERS[s], path);
        long st = http_fetch(&keep, url, out, cap - 1, &len);
        http_keep_close(&keep);
        if (st == 200 && len < cap) { out[len] = 0; return (long)len; }
        L("directory: %s answered %ld", SERVERS[s], st);
    }
    return -1;
}

/* A station's logo into <data>/dircache/<key>.png or .jpg for the menu's list; only PNG and JPEG, at most 300 KB. */
static void logo(const struct dir_row *r) {
    static char buf[300 * 1024];
    char path[300];
    void *keep = NULL;
    size_t len = 0;
    long st = http_fetch(&keep, r->icon, buf, sizeof buf, &len);
    http_keep_close(&keep);
    const unsigned char *b = (const unsigned char *)buf;
    int png = len > 8 && !memcmp(b, "\x89PNG", 4), jpg = len > 3 && b[0] == 0xFF && b[1] == 0xD8;
    if (st != 200 || (!png && !jpg)) return;
    snprintf(path, sizeof path, "%s/dircache/%s.%s", g_dir, r->key, png ? "png" : "jpg");
    FILE *f = fopen(path, "wb");
    if (f) { fwrite(buf, 1, len, f); fclose(f); }
}

static void *find_thread(void *arg) {
    static char json[192 * 1024];
    static struct dir_row rows[DIR_PAGE];
    (void)arg;
    for (;;) {
        char tag[40], cc[4], enc[130] = "", path[400];
        unsigned gen;
        int offset, n = 0;
        pthread_mutex_lock(&g_mx);
        snprintf(tag, sizeof tag, "%s", g_tag);
        snprintf(cc, sizeof cc, "%s", g_cc);
        offset = g_offset;
        gen = g_gen;
        pthread_mutex_unlock(&g_mx);
        for (size_t i = 0, o = 0; tag[i] && o + 4 < sizeof enc; i++) {     /* the tag as part of an address */
            unsigned char c = (unsigned char)tag[i];
            if ((c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z')) enc[o++] = (char)c; else o += (size_t)snprintf(enc + o, 4, "%%%02X", c);
            enc[o] = 0;
        }
        snprintf(path, sizeof path, "/json/stations/search?limit=%d&offset=%d&hidebroken=true&codec=MP3&order=clickcount&reverse=true%s%s%s%s",
                 DIR_PAGE, offset, enc[0] ? "&tag=" : "", enc, cc[0] ? "&countrycode=" : "", cc);
        long len = ask(path, json, sizeof json);
        if (len >= 0) n = vip_dir_parse(json, rows, DIR_PAGE);
        for (int i = 0; i < n; i++) {                                      /* a name for each logo's file: a number of its address */
            unsigned h = 2166136261u;
            for (const char *p = rows[i].icon; *p; p++) h = (h ^ (unsigned char)*p) * 16777619u;
            if (rows[i].icon[0]) snprintf(rows[i].key, sizeof rows[i].key, "%08x", h);
        }
        pthread_mutex_lock(&g_mx);
        int current = gen == g_gen;
        if (current) { memcpy(g_row, rows, sizeof g_row); g_n = len >= 0 ? n : 0; g_state = len >= 0 ? 1 : 2; }
        pthread_mutex_unlock(&g_mx);
        L("directory: tag \"%s\" country \"%s\" from %d: %s, %d stations", tag, cc, offset, len >= 0 ? "answered" : "no answer", n);
        if (current) {                                                     /* the list is out; now its logos, older ones away first */
            char dirp[200], file[520];
            snprintf(dirp, sizeof dirp, "%s/dircache", g_dir);
            mkdir(dirp, 0755);
            DIR *d = opendir(dirp);
            for (struct dirent *e; d && (e = readdir(d));)
                if (e->d_name[0] != '.') { snprintf(file, sizeof file, "%s/%s", dirp, e->d_name); remove(file); }
            if (d) closedir(d);
            for (int i = 0; i < n; i++) {
                pthread_mutex_lock(&g_mx);
                current = gen == g_gen;
                pthread_mutex_unlock(&g_mx);
                if (!current) break;                                       /* another page was asked for meanwhile */
                if (rows[i].key[0]) logo(&rows[i]);
            }
        }
        pthread_mutex_lock(&g_mx);
        if (gen == g_gen) { g_finding = 0; pthread_mutex_unlock(&g_mx); return NULL; }
        pthread_mutex_unlock(&g_mx);                                       /* a newer question waits: answer that */
    }
}

void vip_dir_find(const char *tag, const char *cc, int offset) {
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

int vip_dir_found(char *out, size_t cap) {
    pthread_mutex_lock(&g_mx);
    int m = snprintf(out, cap, "%d %d", g_state, g_offset);
    for (int i = 0; i < g_n && m < (int)cap - 180; i++)
        m += snprintf(out + m, cap - (size_t)m, "\n%s|%s|%s|%d|%s", g_row[i].name, g_row[i].genre, g_row[i].cc, g_row[i].bitrate, g_row[i].key);
    pthread_mutex_unlock(&g_mx);
    return m;
}

static void *count_thread(void *arg) {
    static char json[256 * 1024];
    int c[17];
    (void)arg;
    for (int i = 0; i < 17; i++) c[i] = 0;
    long len = ask("/json/tags?order=stationcount&reverse=true&limit=400&hidebroken=true", json, sizeof json);
    if (len >= 0) vip_dir_parse_counts(json, c);
    if (ask("/json/stats", json, sizeof json) >= 0) {                      /* all stations, for "Most popular" */
        const char *p = strstr(json, "\"stations\":");
        if (p) c[0] = atoi(p + 11);
    }
    pthread_mutex_lock(&g_mx);
    if (len >= 0) memcpy(g_counts, c, sizeof g_counts);
    g_counting = len >= 0 ? 2 : 0;                                         /* no answer: the next question tries again */
    pthread_mutex_unlock(&g_mx);
    L("directory: station counts %s (techno %d)", len >= 0 ? "read" : "not read", c[1]);
    return NULL;
}

int vip_dir_counts(char *out, size_t cap) {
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

void vip_dir_add(int n) {
    pthread_t t;
    struct dir_row *r = NULL;
    pthread_mutex_lock(&g_mx);
    if (!g_adding && n >= 0 && n < g_n && (r = malloc(sizeof *r))) { *r = g_row[n]; g_adding = 1; }
    pthread_mutex_unlock(&g_mx);
    if (!r) return;
    if (pthread_create(&t, NULL, add_thread, r)) { free(r); pthread_mutex_lock(&g_mx); g_adding = 0; pthread_mutex_unlock(&g_mx); }
    else pthread_detach(t);
}

int vip_dir_added(char *out, size_t cap) {
    pthread_mutex_lock(&g_mx);
    int m = snprintf(out, cap, "%s", g_result);
    pthread_mutex_unlock(&g_mx);
    return m;
}

int vip_dir_entry(int n, char *out, size_t cap) {
    int ok = 0;
    pthread_mutex_lock(&g_mx);
    if (n >= 0 && n < g_n) { snprintf(out, cap, "%s=%s", g_row[n].name, g_row[n].url); ok = 1; }
    pthread_mutex_unlock(&g_mx);
    return ok;
}

int vip_dir_changed(void) {
    pthread_mutex_lock(&g_mx);
    int c = g_changed;
    g_changed = 0;
    pthread_mutex_unlock(&g_mx);
    return c;
}
#endif
