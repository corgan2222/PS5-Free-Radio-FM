// Playlist files: M3U (one path or address per line, "#EXTINF:seconds,title" before an entry) and PLS ("FileN=...").
#ifndef M3U_H
#define M3U_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* 1 when an address or path names a playlist file: it ends, before any '?', in .m3u or .pls. (.m3u8 is something
   else: a stream cut into pieces.) */
static int m3u_is_list(const char *url) {
    size_t l = strcspn(url, "?#");
    return l > 4 && (!strncasecmp(url + l - 4, ".m3u", 4) || !strncasecmp(url + l - 4, ".pls", 4));
}

/* The next entry of a playlist's text from *p on: the path or address in `line`, and what an #EXTINF line before it
   said in `title` and *secs ("" and 0 without one). Returns 0 at the end. */
static int m3u_next(const char **p, char *line, size_t cap, char *title, size_t tcap, int *secs) {
    if (tcap) title[0] = 0;
    *secs = 0;
    while (**p) {
        const char *s = *p, *e = s + strcspn(s, "\n");
        *p = *e ? e + 1 : e;
        if (!strncmp(s, "\xEF\xBB\xBF", 3)) s += 3;           /* a byte order mark */
        while (s < e && (*s == ' ' || *s == '\t')) s++;
        while (e > s && (e[-1] == '\r' || e[-1] == ' ' || e[-1] == '\t')) e--;
        if (e == s || *s == '[') continue;
        if (!strncasecmp(s, "#EXTINF:", 8)) {
            const char *c = memchr(s, ',', (size_t)(e - s));
            int v = atoi(s + 8);
            *secs = v > 0 ? v : 0;
            if (c) snprintf(title, tcap, "%.*s", (int)(e - c - 1), c + 1);
            continue;
        }
        if (*s == '#') continue;
        const char *eq = memchr(s, '=', (size_t)(e - s));
        if (eq && !strncasecmp(s, "File", 4) && strspn(s + 4, "0123456789") == (size_t)(eq - s - 4)) s = eq + 1;   /* PLS */
        else if (eq && (!strncasecmp(s, "Title", 5) || !strncasecmp(s, "Length", 6) || !strncasecmp(s, "NumberOfEntries", 15) || !strncasecmp(s, "Version", 7)) &&
                 strncasecmp(s, "http", 4) && !memchr(s, '/', (size_t)(eq - s))) continue;
        snprintf(line, cap, "%.*s", (int)(e - s), s);
        return 1;
    }
    return 0;
}

/* The first address (http or https) a playlist's text names. Returns 1 with it in `out`. */
static int m3u_first_stream(const char *text, char *out, size_t cap) {
    char title[8];
    int secs;
    while (m3u_next(&text, out, cap, title, sizeof title, &secs))
        if (!strncasecmp(out, "http://", 7) || !strncasecmp(out, "https://", 8)) return 1;
    out[0] = 0;
    return 0;
}
#endif
