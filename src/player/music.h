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
#endif
