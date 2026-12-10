// The station directory for the in-game menu (see vip_dir.h).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vip_dir.h"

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

#ifndef VIP_DIR_NO_NET
#include <pthread.h>
#include "../player/stream.h"

static const char *const SERVERS[] = { "https://de1.api.radio-browser.info", "https://de2.api.radio-browser.info", "https://all.api.radio-browser.info" };
static char g_dir[128];
static int (*g_check)(const char *url, char *why, size_t cap);
static int (*g_icon)(const char *name, const char *url);
static vip_log_fn L;
static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;
static struct dir_row g_row[DIR_PAGE];
static int g_n, g_state = 2, g_offset, g_finding, g_adding, g_changed;
static char g_tag[40], g_result[200];

void vip_dir_init(const char *data_dir, int (*check)(const char *url, char *why, size_t cap),
                  int (*icon)(const char *name, const char *url), vip_log_fn log) {
    snprintf(g_dir, sizeof g_dir, "%s", data_dir);
    g_check = check; g_icon = icon; L = log;
}

static void *find_thread(void *arg) {
    static char json[192 * 1024];
    static struct dir_row rows[DIR_PAGE];
    char tag[40], enc[130] = "", url[420];
    int offset, n = 0, ok = 0;
    (void)arg;
    pthread_mutex_lock(&g_mx);
    snprintf(tag, sizeof tag, "%s", g_tag);
    offset = g_offset;
    pthread_mutex_unlock(&g_mx);
    for (size_t i = 0, o = 0; tag[i] && o + 4 < sizeof enc; i++) {     /* the tag as part of an address */
        unsigned char c = (unsigned char)tag[i];
        if ((c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z')) enc[o++] = (char)c; else o += (size_t)snprintf(enc + o, 4, "%%%02X", c);
        enc[o] = 0;
    }
    for (size_t s = 0; s < sizeof SERVERS / sizeof *SERVERS && !ok; s++) {
        void *keep = NULL;
        size_t len = 0;
        snprintf(url, sizeof url, "%s/json/stations/search?limit=%d&offset=%d&hidebroken=true&codec=MP3&order=clickcount&reverse=true%s%s",
                 SERVERS[s], DIR_PAGE, offset, enc[0] ? "&tag=" : "", enc);
        long st = vr_http_fetch(&keep, url, json, sizeof json - 1, &len);
        vr_http_done(&keep);
        if (st == 200 && len < sizeof json) { json[len] = 0; n = vip_dir_parse(json, rows, DIR_PAGE); ok = 1; }
        else L("directory: %s answered %ld", SERVERS[s], st);
    }
    pthread_mutex_lock(&g_mx);
    if (ok) { memcpy(g_row, rows, sizeof g_row); g_n = n; }
    else g_n = 0;
    g_state = ok ? 1 : 2;
    g_finding = 0;
    pthread_mutex_unlock(&g_mx);
    L("directory: tag \"%s\" from %d: %s, %d stations", tag, offset, ok ? "answered" : "no answer", n);
    return NULL;
}

void vip_dir_find(const char *tag, int offset) {
    pthread_t t;
    pthread_mutex_lock(&g_mx);
    int busy = g_finding;
    if (!busy) {
        snprintf(g_tag, sizeof g_tag, "%s", tag);
        g_offset = offset < 0 ? 0 : offset;
        g_state = 0; g_n = 0; g_finding = 1;
    }
    pthread_mutex_unlock(&g_mx);
    if (busy) return;                                                  /* one question at a time: the menu asks again */
    if (pthread_create(&t, NULL, find_thread, NULL)) { pthread_mutex_lock(&g_mx); g_finding = 0; g_state = 2; pthread_mutex_unlock(&g_mx); }
    else pthread_detach(t);
}

int vip_dir_found(char *out, size_t cap) {
    pthread_mutex_lock(&g_mx);
    int m = snprintf(out, cap, "%d %d", g_state, g_offset);
    for (int i = 0; i < g_n && m < (int)cap - 160; i++)
        m += snprintf(out + m, cap - (size_t)m, "\n%s|%s|%s|%d", g_row[i].name, g_row[i].genre, g_row[i].cc, g_row[i].bitrate);
    pthread_mutex_unlock(&g_mx);
    return m;
}

static void result(const char *fmt, const char *a, const char *b) {
    pthread_mutex_lock(&g_mx);
    snprintf(g_result, sizeof g_result, fmt, a, b);
    pthread_mutex_unlock(&g_mx);
}

static void *add_thread(void *arg) {
    struct dir_row r = *(struct dir_row *)arg;
    char path[256], line[768], why[160] = "";
    int count = 0, known = 0, ends = 1;
    free(arg);
    result("0 Checking %s%s", r.name, "");
    snprintf(path, sizeof path, "%s/stations.txt", g_dir);
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof line, f)) {
        const char *u = strstr(line, "=http");
        ends = line[strlen(line) - 1] == '\n';
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '#' || !u || u == line) continue;
        count++;
        if (!strcmp(u + 1, r.url)) known = 1;
    }
    if (f) fclose(f);
    if (known) result("2 %s is in your list already%s", r.name, "");
    else if (count >= 15) result("2 Your list is full: 15 stations%s%s", "", "");
    else if (g_check(r.url, why, sizeof why)) { result("2 %s: %s", r.name, why); L("directory: %s not added: %s", r.name, why); }
    else if (!(f = fopen(path, "a"))) result("2 The station list could not be written%s%s", "", "");
    else {
        fprintf(f, "%s%s%s%s=%s\n", ends ? "" : "\n", r.name, r.genre[0] ? "|" : "", r.genre, r.url);
        fclose(f);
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
