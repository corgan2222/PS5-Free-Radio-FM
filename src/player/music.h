// The MP3 files of the music folders, sorted by path: <data>/music on the PS5 and /mnt/usb0..7/music, subfolders
// included. The player and the web page both list with this, so entry n is the same file for both.
#ifndef MUSIC_H
#define MUSIC_H
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define MUSIC_MAX 2000

static int music_cmp(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }

static void music_walk(const char *dir, int depth, char **out, int *n, int cap) {
    DIR *d = opendir(dir);
    struct dirent *e;
    while (d && *n < cap && (e = readdir(d))) {
        char p[700];
        struct stat st;
        if (e->d_name[0] == '.' || snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p || stat(p, &st)) continue;
        size_t l = strlen(p);
        if (S_ISDIR(st.st_mode)) { if (depth < 4) music_walk(p, depth + 1, out, n, cap); }
        else if (l > 4 && !strcasecmp(p + l - 4, ".mp3")) out[(*n)++] = strdup(p);
    }
    if (d) closedir(d);
}

/* Fills `out` with up to `cap` paths the caller frees; returns how many. */
static int music_scan(const char *data, char **out, int cap) {
    int n = 0;
    char p[300];
    if (cap > MUSIC_MAX) cap = MUSIC_MAX;
    snprintf(p, sizeof p, "%s/music", data);
    music_walk(p, 0, out, &n, cap);
    for (int u = 0; u < 8; u++) { snprintf(p, sizeof p, "/mnt/usb%d/music", u); music_walk(p, 0, out, &n, cap); }
    qsort(out, (size_t)n, sizeof *out, music_cmp);
    return n;
}

/* What a file is called in the lists: its name without folder and ending. */
static void music_name(const char *path, char *out, size_t cap) {
    const char *b = strrchr(path, '/'), *dot;
    b = b ? b + 1 : path;
    dot = strrchr(b, '.');
    snprintf(out, cap, "%.*s", dot ? (int)(dot - b) : (int)strlen(b), b);
}

/* Parts of an entry from a media server: "Name<MUSIC_SEP>Folder<MUSIC_SEP>Seconds=http...". */
#define MUSIC_SEP '\x1f'

/* What an entry of the lists is called: a path, an smb:// or a bare http address by its file name (an address's %20
   read as a blank), a media server's entry by its first part, "Name=http..." by what stands before "=http". The
   pictures in mcovers/ carry this name too. */
static void music_entry_name(const char *e, char *out, size_t cap) {
    const char *sep = strchr(e, MUSIC_SEP);
    int web = !strncmp(e, "http", 4) && !strstr(e, "=http");
    if (sep) { snprintf(out, cap, "%.*s", (int)(sep - e), e); return; }
    if (e[0] == '/' || !strncmp(e, "smb://", 6) || web) {
        music_name(e, out, cap);
        for (char *r = out, *w = out; web;) {
            unsigned v;
            if (r[0] == '%' && r[1] && r[2] && sscanf(r + 1, "%2x", &v) == 1) { *w++ = (char)v; r += 3; }
            else if (!(*w++ = *r++)) break;
        }
        return;
    }
    const char *u = strstr(e, "=http");
    snprintf(out, cap, "%.*s", u ? (int)(u - e) : (int)strlen(e), e);
}
#endif
