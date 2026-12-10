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

static void music_walk(const char *dir, int depth, char **out, int *n, int cap, const char *ext) {
    DIR *d = opendir(dir);
    struct dirent *e;
    while (d && *n < cap && (e = readdir(d))) {
        char p[700];
        struct stat st;
        if (e->d_name[0] == '.' || snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p || stat(p, &st)) continue;
        size_t l = strlen(p);
        if (S_ISDIR(st.st_mode)) { if (depth < 4) music_walk(p, depth + 1, out, n, cap, ext); }
        else if (l > 4 && !strcasecmp(p + l - 4, ext)) out[(*n)++] = strdup(p);
    }
    if (d) closedir(d);
}

/* The files with one ending (four signs, like ".mp3") under the music folders, sorted by path. Fills `out` with up to
   `cap` paths the caller frees; returns how many. */
static int music_find(const char *data, const char *ext, char **out, int cap) {
    int n = 0;
    char p[300];
    if (cap > MUSIC_MAX) cap = MUSIC_MAX;
    snprintf(p, sizeof p, "%s/music", data);
    music_walk(p, 0, out, &n, cap, ext);
    for (int u = 0; u < 8; u++) { snprintf(p, sizeof p, "/mnt/usb%d/music", u); music_walk(p, 0, out, &n, cap, ext); }
    qsort(out, (size_t)n, sizeof *out, music_cmp);
    return n;
}
static int music_scan(const char *data, char **out, int cap) { return music_find(data, ".mp3", out, cap); }

/* What a file is called in the lists: its name without folder and ending. */
static void music_name(const char *path, char *out, size_t cap) {
    const char *b = strrchr(path, '/'), *dot;
    b = b ? b + 1 : path;
    dot = strrchr(b, '.');
    snprintf(out, cap, "%.*s", dot ? (int)(dot - b) : (int)strlen(b), b);
}

/* Parts of an entry from a media server: "Name<SEP>Folder<SEP>Seconds<SEP>Artist<SEP>Album<SEP>Genre=http...". Entries
   written before 0.47 end after Seconds; their last three parts read as "". */
#define MUSIC_SEP '\x1f'
enum { MUSIC_F_NAME, MUSIC_F_FOLDER, MUSIC_F_SECS, MUSIC_F_ARTIST, MUSIC_F_ALBUM, MUSIC_F_GENRE };

/* Part k of a media server's entry into out; "" when the entry is none or has no such part. */
static void music_entry_field(const char *e, int k, char *out, size_t cap) {
    const char *p = e, *u = strstr(e, "=http");
    out[0] = 0;
    if (!strchr(e, MUSIC_SEP)) return;
    for (int i = 0; i < k; i++) if (!(p = strchr(p, MUSIC_SEP)) || (u && p > u)) return; else p++;
    const char *end = strchr(p, MUSIC_SEP);
    if (!end || (u && u < end)) end = u ? u : p + strlen(p);
    snprintf(out, cap, "%.*s", (int)(end - p), p);
}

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

/* The folder an entry lies in, as the lists show it: a media server's entry its second part, a file the last part of
   its folder's path (an address's %20 read as a blank). */
static void music_entry_folder(const char *e, char *out, size_t cap) {
    const char *end = strrchr(e, '/'), *b = end;
    out[0] = 0;
    if (strchr(e, MUSIC_SEP)) { music_entry_field(e, MUSIC_F_FOLDER, out, cap); return; }
    if (!end) return;
    while (b > e && b[-1] != '/') b--;
    snprintf(out, cap, "%.*s", (int)(end - b), b);
    for (char *r = out, *w = out; !strncmp(e, "http", 4);) {
        unsigned v;
        if (r[0] == '%' && r[1] && r[2] && sscanf(r + 1, "%2x", &v) == 1) { *w++ = (char)v; r += 3; }
        else if (!(*w++ = *r++)) break;
    }
}

/* What the lists know of an entry besides its name. The player writes it for the web page into <data>/music.list, a
   line per entry of the music folder in the player's order: name, folder, artist, album, genre, separated by tabs
   (lines written before 0.47 hold only name and folder). */
struct music_meta { char folder[64], artist[128], album[128], genre[64], playlist[64]; };   /* playlist: the .m3u file that names it */

/* An entry's meta: a media server's entry carries it, a file's tags come from `tags` (NULL: none), which returns 1
   when it knows the address. */
static void music_meta_of(const char *e, struct music_meta *m,
                          int (*tags)(const char *addr, char *artist, char *album, char *genre, size_t cap)) {
    char a[128] = "", b[128] = "", g[128] = "";
    music_entry_folder(e, m->folder, sizeof m->folder);
    m->playlist[0] = 0;
    if (strchr(e, MUSIC_SEP)) {
        music_entry_field(e, MUSIC_F_ARTIST, a, sizeof a);
        music_entry_field(e, MUSIC_F_ALBUM, b, sizeof b);
        music_entry_field(e, MUSIC_F_GENRE, g, sizeof g);
    } else if (tags) tags(e, a, b, g, sizeof a);
    snprintf(m->artist, sizeof m->artist, "%s", a);
    snprintf(m->album, sizeof m->album, "%s", b);
    snprintf(m->genre, sizeof m->genre, "%s", g);
}
#endif
