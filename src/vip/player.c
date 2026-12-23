// The radio player: internet radio, SoundCloud and music files on a station of its own in the radio wheel (GTA VI, PPSA38500 01.002.001).
//
// The game's own wave player plays, for one station, what sits in a ring of PCM in game memory (the technique of
// VI-Patch's radio inject). game_hook.c puts the hook and the station into the running game; this file fills the ring
// from streams.
//
//   Anywhere: R3 (or L3) + D-pad right / left = next / previous entry, + D-pad down = pause / resume.
//   Folders in the radio wheel (L3 = next folder, R2 / L2 = next / previous entry):
//     folder 0            "SoundCloud": the tracks in <data>/soundcloud.list
//     folders 1..15       one per line of <data>/stations.txt
//   UDP 127.0.0.1:9182    lock: one copy at a time; a new copy asks the old one to stop
//   UDP 127.0.0.1:9181    control, for the web page and the menu on the PS5 itself: next | prev | folder N | pause |
//                         resume | stop | vol N | fvol N | status | cats | play N | cat N | goto F N | rescan | time |
//                         opts ("<foot> <notify> <foot volume> <shuffle>") | foot pause|play (what a track does
//                         while the player is on foot) | notify on|off | shuffle on|off (SoundCloud and Music: next
//                         is a random other entry of the play scope; prev goes back through what played) |
//                         list F N ("<entries> <playing or -1>", then 8 entry names of folder F from N; a music
//                         entry "name<TAB>folder", a SoundCloud track "name<TAB>artist<TAB>title") | music ("<its folder> <entries> <on the PS5> <on USB>") |
//                         goto F N [K name] (K folder|artist|album|genre: entry N of the music folder, and next,
//                         prev and shuffle stay in that group until something is started without one) |
//                         groups K N ("<groups> <the group of what plays or -1>", then 8 lines
//                         "name<TAB>entries<TAB>its first entry's name" from N; sorted by name, "Unknown" for
//                         entries without one) | glist K N name ("<entries> <what plays among them or -1>", then 8
//                         lines "index<TAB>name<TAB>folder" from N; index: the entry's in the music folder) |
//                         groups 0 source N, glist 0 source N name, goto 0 N source name (the same for the
//                         SoundCloud tracks by the source the sync listed them for; glist lines
//                         "index<TAB>name<TAB>artist<TAB>title") |
//                         direct (on foot: go on through the PS5's own audio output, until a vehicle is entered) |
//                         volstep N (the volume that counts right now, by N; answers "<1 on foot> <volume>") |
//                         seek +N | -N | =N (seconds from here or from the start; answers "<position> <length>", "0 0"
//                         when what plays cannot be sought; past the end: the next entry) |
//                         fav F N [K name] | fav fav N (entry N of folder F, or favourite N, in or out of the favourites;
//                         answers 1 added, 0 removed, full) | favs N ("<favourites> <the playing one or -1>", then 8 lines
//                         "kind<TAB>name<TAB>second line<TAB>source<TAB>picture name<TAB>F<TAB>N", kind 0 SoundCloud,
//                         1 station, 2 music) | goto fav N (favourite N; next, prev and shuffle stay in the favourites).
//                         The rows of list, glist and cats end in a field 1 for a favourite, 0 for none; time's fifth
//                         number is 1 while the favourites play
//                         sfind <text or soundcloud.com link> (a search, answers ok) | xlist L N (L found, queue or
//                         recent: "<entries> <the playing one or -1> <1 searching, -1 failed, else 0>", then 8 lines
//                         "name<TAB>artist<TAB>title<TAB>kind<TAB>seconds<TAB>favourite" from N) | xplay L N (play it) |
//                         xadd L N, xadd F N (into the queue: entry N of a list, or of folder F; answers how many
//                         wait) | xdel N, xclear (out of the queue) | xfav L N, xfav now (as fav) |
//                         repeat on|off (the same entry again) | radio on|off (after a SoundCloud track similar ones) |
//                         fx bass|reverb N (0..100), fx speed N (50..150 percent), fx fade N (0..12 seconds) |
//                         xopts ("<repeat> <radio> <bass> <speed> <reverb> <fade> <queue> <1: not from a folder>")
//                         and for the menu's station directory (directory.h): find <offset> <country or -> <tag> |
//                         found | counts | add N | added | try N (plays station N of the page without adding
//                         it) | del N (takes station N out of stations.txt)
//   <data>/settings.txt   those settings, the volume, and what played last (it starts with that)
//   <data>/music.list     the music folder for the web page, see music.h
//   <data>/player.log     one line per step; the logs of the last ten starts in <data>/logs (logs.h)
//   <data>/favorites.txt  the favourites (see "favourites" below)
//   <data>/recent.txt     what played last, newest first
//   TCP 9180              the web page (web.c)
//
// It writes to game memory only where the radio's state block carries its magic number: small pieces of ordinary
// game memory (state, text line, ring), never another mod's graphics buffers.
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/param.h>
#include <sys/socket.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <sys/sysctl.h>
#include <sys/syscall.h>
#include <sys/user.h>
#endif
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include "../player/klock.h"
#include "../player/resampler.h"
#include "../player/fx.h"
#include "../player/soundcloud.h"
#include "../player/audio_stream.h"
#include "../player/as_core.h"
#include "../player/mvfg_bridge.h"
#include "../player/radio_version.h"
#include "../player/web.h"
#include "../player/logs.h"
#include "../player/sysinfo.h"
#include "../player/instance.h"
#include "directory.h"
#include "game_hook.h"
#include "label.h"
#include "wheel_icon.h"
#include "notify.h"
#include "foot_audio.h"
#include "picture.h"
#include "music.h"
#include "netfs.h"
#include "dlna.h"
#include "jellyfin.h"
#include "id3art.h"
#include "m3u.h"
#include "shuffle.h"

#define DATA RADIO_DATA
#define BASE 0x400000ULL
#define RI_STATE (BASE + 0xE7C6E00ULL)
#define RI_TITLE (BASE + 0xE7C6CC0ULL)
#define RI_MAGIC 0x44415249u
#define RI_NFR 65536u
#define RI_BLK 0xC00u
#define RI_HIGH (48000 * 3 / 10)        /* keep 0.3 s queued in the game, as VI-Patch's player does */
#define CHUNK 2048
#define PKT 512
#define MAX_FOLDERS (RADIO_MAX_STATIONS + 2)   /* SoundCloud, the stations, Music */
#define MAX_TRACKS 4096
#define OUT_HIGH 8192                   /* frames queued for the direct output, about 0.17 s */

/* The state block shared with the hook (cave/radio_hook.c). clock (the hook's last tick), have (unused) and lock (the
   hook's allocation claim) are here for the layout only; the player does not read them. */
struct ri_st { uint64_t mallocfn, ring; uint32_t wpos, rpos, target, clock; float gain; uint32_t have, lock, ver; };
enum { C_NONE, C_NEXT, C_PREV, C_FOLDER, C_PLAY, C_STOP, C_RELOAD, C_PREVIEW, C_SEEK, C_EXT };

static FILE *g_log;
/* One line of the log. An address's user and password and any token are masked before they reach the file
   (web_mask): the log is meant to be shown in a report. */
static pthread_mutex_t g_log_mx = PTHREAD_MUTEX_INITIALIZER;   /* the web thread and the directory's threads log too */
static void L(const char *fmt, ...) {
    static char line[2048], safe[4096];
    if (!g_log) return;
    va_list a;
    va_start(a, fmt);
    pthread_mutex_lock(&g_log_mx);
    vsnprintf(line, sizeof line, fmt, a);
    web_mask(line, safe, sizeof safe);
    if (g_log) { fprintf(g_log, "%ld %s\n", (long)time(NULL), safe); fflush(g_log); }
    pthread_mutex_unlock(&g_log_mx);
    va_end(a);
}
static double now_s(void) { struct timeval tv; gettimeofday(&tv, NULL); return (double)tv.tv_sec + (double)tv.tv_usec / 1e6; }

/* The language of the wheel's hints and the notices: the menu's settings file (lang=), read again when it changed,
   else the PS5's system language (read once, libSceSystemService). */
int sceSystemServiceParamGetInt(int id, int *value);
static int g_sys_lang = -1;
static int player_lang(void) {
    static time_t seen = -1;
    static int lang = L_EN;
    struct stat st;
    time_t m = stat(RADIO_MENU_CONF, &st) ? 0 : st.st_mtime;
    if (m == seen) return lang;
    char c[512] = "";
    FILE *f = fopen(RADIO_MENU_CONF, "r");
    if (f) { c[fread(c, 1, sizeof c - 1, f)] = 0; fclose(f); }
    int was = lang;
    lang = lang_pick(c, g_sys_lang);
    if (seen == -1 || lang != was) L("language: %s (system %d%s)", LANG_CODE[lang], g_sys_lang, lang_conf(c) >= 0 ? ", set in the menu" : "");
    seen = m;
    return lang;
}

// ---------------- the list: folders of entries "Name=address" ----------------
struct folder { char name[64]; int first, n, pos; };
static struct folder g_f[MAX_FOLDERS];
static char g_genre[MAX_FOLDERS][32];   /* a station's genre, "" without one */
static int g_nf, g_fcur;
static int g_music;                     /* the folder of MP3 files: always the last one, its entries are bare paths */
static char *g_tracks[MAX_TRACKS];
static int g_nt;
static char *g_sc_parts[MAX_TRACKS];    /* SoundCloud track k: "Artist<TAB>Title" from soundcloud.parts, or NULL */
static struct music_meta g_mm[MAX_TRACKS];   /* entry k of the music folder: its folder, artist, album, genre */
static int g_nlocal[2];                 /* music files on the PS5, on USB drives */
static int g_ord_ok[6];                 /* g_ord[kind] holds the music folder sorted by that kind's value */
static int g_ord[6][MAX_TRACKS];
static int g_ord0[MAX_TRACKS], g_ord0_ok;       /* the SoundCloud folder sorted by source */
static int g_hist_folder = -1;          /* what played before, for prev while shuffling; positions in this folder */

/* What plays, when it is not simply the current entry of the current folder: see "beside the folders". */
struct item { int kind; char key[1024], name[256], artist[96], title[176]; int secs; };   /* kind 0 SoundCloud, 1 station, 2 music */
static struct item g_now, g_ext;        /* what plays; what plays from beside the folders */
static int g_ext_on;
static int now_index(void);
static int now_in(int f);

static void name_of(const char *e, char *out, size_t cap);
static void file_name(char *out, size_t cap, const char *name);
static void music_art_link(void);
/* For the web page: the music folder's names and meta, one per line, in this player's order (music.h). */
static void music_list_write(void);
static int g_m3u_first;                 /* music entries from here on were added by playlists */
static const char *source_of(int k);
static void playlists_load(void);
static void fav_index(void);
static void add_entry(const char *line) { if (g_nt < MAX_TRACKS) g_tracks[g_nt++] = strdup(line); }
static void load_list(void) {
    char l[768], path[256];
    int was_music = g_nf && g_fcur == g_music, music_pos = g_nf ? g_f[g_music].pos : 0;
    for (int i = 0; i < g_nt; i++) free(g_tracks[i]);
    g_nt = g_nf = 0;
    snprintf(g_f[0].name, sizeof g_f[0].name, "SoundCloud");
    g_f[0].first = 0;
    snprintf(path, sizeof path, DATA "/soundcloud.list");
    FILE *f = fopen(path, "r");
    while (f && fgets(l, sizeof l, f)) { l[strcspn(l, "\r\n")] = 0; if (strstr(l, "=https://")) add_entry(l); }
    if (f) fclose(f);
    g_f[0].n = g_nt;
    g_nf = 1;
    for (int i = 0; i < MAX_TRACKS; i++) { free(g_sc_parts[i]); g_sc_parts[i] = NULL; }
    int np = 0;                                   /* each track's artist and title, if the sync wrote them for this list */
    f = fopen(DATA "/soundcloud.parts", "r");
    while (f && np < g_f[0].n && fgets(l, sizeof l, f)) { l[strcspn(l, "\r\n")] = 0; g_sc_parts[np++] = strdup(l); }
    if (f && (np != g_f[0].n || fgets(l, sizeof l, f))) for (int i = 0; i < np; i++) { free(g_sc_parts[i]); g_sc_parts[i] = NULL; }
    if (f) fclose(f);
    snprintf(path, sizeof path, DATA "/stations.txt");
    f = fopen(path, "r");
    while (f && fgets(l, sizeof l, f) && g_nf < MAX_FOLDERS - 1) {
        char *name, *genre, *url;
        if (!web_split_station(l, &name, &genre, &url)) continue;
        char entry[768];
        snprintf(entry, sizeof entry, "%s=%s", name, url);
        snprintf(g_f[g_nf].name, sizeof g_f[g_nf].name, "%s", name);
        snprintf(g_genre[g_nf], sizeof g_genre[0], "%s", genre ? genre : "");
        g_f[g_nf].first = g_nt;
        g_f[g_nf].n = 1;
        add_entry(entry);
        g_nf++;
    }
    if (f) fclose(f);
    g_music = g_nf++;
    snprintf(g_f[g_music].name, sizeof g_f[g_music].name, "Music");
    g_f[g_music].first = g_nt;
    g_f[g_music].n = music_scan(DATA, g_tracks + g_nt, MAX_TRACKS - g_nt);
    g_f[g_music].pos = music_pos;
    g_nt += g_f[g_music].n;
    char e[2100];                                 /* a media server's entry is up to 2047 signs (netfs_entry) */
    f = fopen(DATA "/network.list", "r");         /* what the last scan of the network folders found */
    while (f && g_nt < MAX_TRACKS && fgets(e, sizeof e, f)) { e[strcspn(e, "\r\n")] = 0; if (e[0]) { add_entry(e); g_f[g_music].n++; } }
    if (f) fclose(f);
    if (was_music) g_fcur = g_music;
    for (int k = 0; k < g_nf; k++) if (g_f[k].pos >= g_f[k].n) g_f[k].pos = 0;
    if (g_fcur >= g_nf || !g_f[g_fcur].n) { g_fcur = 0; while (g_fcur < g_nf - 1 && !g_f[g_fcur].n) g_fcur++; }
    L("list: %d folders, %d entries (%d SoundCloud tracks, %d music files)", g_nf, g_nt, g_f[0].n, g_f[g_music].n);
    mkdir(DATA "/mcovers", 0755);
    music_art_link();                             /* also reads the tags of local files not read before */
    g_nlocal[0] = g_nlocal[1] = 0;
    for (int k = 0; k < g_f[g_music].n; k++) {
        const char *e = g_tracks[g_f[g_music].first + k];
        music_meta_of(e, &g_mm[k], netfs_tags_get);
        if (!strncmp(e, DATA "/music/", sizeof DATA "/music/" - 1)) g_nlocal[0]++;
        else if (!strncmp(e, "/mnt/usb", 8)) g_nlocal[1]++;
    }
    playlists_load();
    memset(g_ord_ok, 0, sizeof g_ord_ok);
    g_ord0_ok = 0;
    g_hist_folder = -1;
    music_list_write();
    fav_index();
}
static const char *url_of(const char *e) { const char *u = strstr(e, "=http"); return u ? u + 1 : e; }
static void name_of(const char *e, char *out, size_t cap) { music_entry_name(e, out, cap); }
/* A media server's entry ("Name<SEP>Folder<SEP>Seconds=http..."): its length in seconds, 0 for any other entry. */
static int secs_of(const char *e) {
    const char *a = strchr(e, MUSIC_SEP), *b = a ? strchr(a + 1, MUSIC_SEP) : NULL;
    return b ? atoi(b + 1) : 0;
}
static int cur_index(void) { return g_f[g_fcur].first + g_f[g_fcur].pos; }
/* The picture of a music folder: cover, folder, front or album as .jpg, .jpeg or .png, else its first picture.
   Returns 1 with its path in `out`. Pictures over 4 MB are left alone: the menu would have to unpack them whole. */
static int folder_art(const char *dir, char *out, size_t cap) {
    static const char *const want[] = { "cover", "folder", "front", "album", NULL };
    DIR *d = opendir(dir);
    struct dirent *e;
    int best = 99;
    while (d && (e = readdir(d))) {
        const char *dot = strrchr(e->d_name, '.');
        char p[700];
        struct stat st;
        if (!dot || e->d_name[0] == '.' || (strcasecmp(dot, ".jpg") && strcasecmp(dot, ".jpeg") && strcasecmp(dot, ".png"))) continue;
        int rank = 50;
        for (int k = 0; want[k]; k++) if (strlen(want[k]) == (size_t)(dot - e->d_name) && !strncasecmp(e->d_name, want[k], strlen(want[k]))) rank = k;
        if (rank >= best || snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p || stat(p, &st) || st.st_size > 4 * 1024 * 1024) continue;
        best = rank;
        snprintf(out, cap, "%s", p);
    }
    if (d) closedir(d);
    return best < 99;
}
/* Every local music file gets <data>/mcovers/<its name>.jpg: the picture inside the file, else a copy of its
   folder's (the drive knows no links). The wheel, the menu and the web page look for a music entry's picture there,
   by name. A picture that is there stays; deleting it makes the next start fetch it again. A file's tags go to
   tags.cache (netfs.h) in the same read, once. */
static void music_art_link(void) {
    enum { ART_MAX = 4 * 1024 * 1024 };
    char dir[700] = "", art[700] = "", nm[256], safe[256], base[700], file[720];
    int has = 0;
    for (int k = 0; k < g_f[g_music].n; k++) {
        const char *e = g_tracks[g_f[g_music].first + k], *slash = strrchr(e, '/');
        struct stat st;
        if (e[0] != '/' || !slash) continue;
        if ((size_t)(slash - e) != strlen(dir) || strncmp(dir, e, (size_t)(slash - e))) {   /* sorted by path: one look per folder */
            snprintf(dir, sizeof dir, "%.*s", (int)(slash - e), e);
            has = folder_art(dir, art, sizeof art);
        }
        name_of(e, nm, sizeof nm);
        file_name(safe, sizeof safe, nm);
        snprintf(base, sizeof base, DATA "/mcovers/%s", safe);
        int pic = 1, tagged = netfs_tags_get(e, NULL, NULL, NULL, 0);
        snprintf(file, sizeof file, "%s.jpg", base);
        if (stat(file, &st) || st.st_size <= 0) {
            snprintf(file, sizeof file, "%s.png", base);
            pic = !stat(file, &st) && st.st_size > 0;
        }
        if (pic && tagged) continue;
        uint8_t head[10], *buf = NULL;
        const uint8_t *img;
        size_t need = 0, len = 0;
        int done = 0;
        FILE *in = fopen(e, "rb");
        if (!in) continue;                        /* not readable now: asked again next time */
        if (fread(head, 1, 10, in) == 10 && (need = id3_tag_size(head)) && need <= ID3_TAG_MAX && (buf = malloc(need))) {
            memcpy(buf, head, 10);
            if (fread(buf + 10, 1, need - 10, in) == need - 10) {
                if (!tagged) {
                    char ar[128], al[128], ge[128];
                    id3_tags(buf, need, ar, al, ge, sizeof ar);
                    netfs_tags_put(e, ar, al, ge);
                    tagged = 1;
                }
                if (!pic && id3_picture(buf, need, &img, &len)) done = pic_store(base, img, len);
            }
        }
        fclose(in);
        free(buf);
        if (!tagged) netfs_tags_put(e, "", "", "");   /* no tag: known as one without */
        if (pic) continue;
        if (!done && has && (in = fopen(art, "rb"))) {
            if ((buf = malloc(ART_MAX)) && (len = fread(buf, 1, ART_MAX, in)) > 0) pic_store(base, buf, len);
            fclose(in);
            free(buf);
        }
    }
    netfs_tags_save();
}
/* The .m3u files of the music folders: each is a playlist named after the file. A line is matched to a music entry by
   its path (as written, or seen from the playlist's folder), else by its file name against any file entry; an address
   (http) that is no entry yet becomes one. An entry belongs to the first playlist that names it.
   ponytail: one playlist per entry and the folder's order inside it; a membership table would lift both. */
static void playlists_load(void) {
    static char *files[64];
    int nf = music_find(DATA, ".m3u", files, 64);
    g_m3u_first = g_f[g_music].n;
    for (int i = 0; i < nf; i++) {
        char pl[64], dir[700], line[1024], title[256], full[1800], want[256], have[256];
        int secs, got = 0;
        FILE *f = fopen(files[i], "rb");
        char *text = f ? malloc(262144) : NULL;
        size_t len = text ? fread(text, 1, 262143, f) : 0;
        if (f) fclose(f);
        music_name(files[i], pl, sizeof pl);
        snprintf(dir, sizeof dir, "%.*s", (int)(strrchr(files[i], '/') - files[i]), files[i]);
        if (text) text[len] = 0;
        for (const char *p = text; p && m3u_next(&p, line, sizeof line, title, sizeof title, &secs);) {
            int at = -1, n = g_f[g_music].n;
            for (char *c = line; *c; c++) if (*c == '\\') *c = '/';
            if (!strncasecmp(line, "http://", 7) || !strncasecmp(line, "https://", 8)) {
                for (int k = 0; k < n && at < 0; k++) if (!strcmp(url_of(g_tracks[g_f[g_music].first + k]), line)) at = k;
                if (at < 0 && g_nt < MAX_TRACKS && n < MAX_TRACKS) {   /* the music folder is the last one: a new entry goes behind it */
                    char e[2100];
                    if (!title[0]) music_name(line, title, sizeof title);
                    for (char *c = title; *c; c++) if (*c == MUSIC_SEP || *c == '\t') *c = ' ';
                    snprintf(e, sizeof e, "%s%c%s%c%d%c%c%c=%s", title, MUSIC_SEP, pl, MUSIC_SEP, secs, MUSIC_SEP, MUSIC_SEP, MUSIC_SEP, line);
                    add_entry(e);
                    at = g_f[g_music].n++;
                    music_meta_of(e, &g_mm[at], netfs_tags_get);
                }
            } else {
                snprintf(full, sizeof full, line[0] == '/' ? "%s%s" : "%s/%s", line[0] == '/' ? "" : dir, line);
                music_name(line, want, sizeof want);
                for (int k = 0; k < n && at < 0; k++) if (!strcasecmp(g_tracks[g_f[g_music].first + k], full)) at = k;
                for (int k = 0; k < n && at < 0; k++) {
                    const char *e = g_tracks[g_f[g_music].first + k];
                    if (strchr(e, MUSIC_SEP)) continue;
                    name_of(e, have, sizeof have);
                    if (!strcasecmp(have, want)) at = k;
                }
            }
            if (at >= 0 && !g_mm[at].playlist[0]) { snprintf(g_mm[at].playlist, sizeof g_mm[at].playlist, "%s", pl); got++; }
        }
        L("playlist %s: %d entries", pl, got);
        free(text);
        free(files[i]);
    }
}
/* Where a music entry comes from, as the lists say it. */
static const char *source_of(int k) {
    const char *e = g_tracks[g_f[g_music].first + k];
    if (k >= g_m3u_first) return "M3U";               /* an address that only a playlist names */
    if (e[0] == '/') return strncmp(e, "/mnt/usb", 8) ? RADIO_HOME : "USB";
    if (!strncmp(e, "smb://", 6)) return "Net";
    if (!strchr(e, MUSIC_SEP)) return "Web";
    return strstr(e, "api_key=") ? "Jellyfin" : "DLNA";   /* only a Jellyfin address carries its sign-in token */
}
/* A column of music.list: a tab or a line break inside a name or tag would shift the columns or the lines. */
static const char *flat(const char *s, char *buf, size_t cap) {
    snprintf(buf, cap, "%s", s);
    for (char *c = buf; *c; c++) if (*c == '\t' || *c == '\n' || *c == '\r') *c = ' ';
    return buf;
}
static void music_list_write(void) {
    char nm[256], c0[256], c1[256], c2[256], c3[256], c4[256], c5[256];
    FILE *f = fopen(DATA "/music.list.tmp", "w");
    for (int k = 0; f && k < g_f[g_music].n; k++) {
        const struct music_meta *m = &g_mm[k];
        name_of(g_tracks[g_f[g_music].first + k], nm, sizeof nm);
        fprintf(f, "%s\t%s\t%s\t%s\t%s\t%s\t%s\n", flat(nm, c0, sizeof c0), flat(m->folder, c1, sizeof c1), flat(m->artist, c2, sizeof c2),
                flat(m->album, c3, sizeof c3), flat(m->genre, c4, sizeof c4), source_of(k), flat(m->playlist, c5, sizeof c5));
    }
    if (f && !fclose(f)) rename(DATA "/music.list.tmp", DATA "/music.list");   /* the web page never reads half a list */
}

// ---------------- groups of the music folder: folder, artist, album, genre ----------------
static const char *const KINDS[6] = { "folder", "artist", "album", "genre", "playlist", "source" };
/* "folder artist ..." at s: the kind's number and its length in *len, -1 when s names none. */
static int kind_of(const char *s, size_t *len) {
    for (int i = 0; i < 6; i++) {
        size_t l = strlen(KINDS[i]);
        if (!strncmp(s, KINDS[i], l) && (s[l] == ' ' || !s[l])) { *len = l; return i; }
    }
    return -1;
}
/* The SoundCloud track k's source, "" when the sync did not name one. */
static const char *sc_source_of(int k) {
    const char *p = g_sc_parts[k] ? strchr(g_sc_parts[k], '\t') : NULL;
    p = p ? strchr(p + 1, '\t') : NULL;
    return p ? p + 1 : "";
}
/* Entry k's value for a kind: its group's name. The groups are the music folder's (f = g_music) or, by source only,
   the SoundCloud folder's (f = 0). */
static const char *mkey(int f, int k, int kind) {
    const struct music_meta *m = &g_mm[k];
    if (!f) { const char *s = sc_source_of(k); return s[0] ? s : "Unknown"; }
    if (kind == 5) return source_of(k);
    const char *v = kind == 0 ? m->folder : kind == 1 ? m->artist : kind == 2 ? m->album : kind == 3 ? m->genre : m->playlist;
    return v[0] || kind == 4 ? v : "Unknown";     /* an entry in no playlist is in no group of that kind */
}
static int g_sort_kind, g_sort_folder;
static int by_key(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b, c = strcasecmp(mkey(g_sort_folder, x, g_sort_kind), mkey(g_sort_folder, y, g_sort_kind));
    return c ? c : x - y;                         /* inside a group: the folder's order */
}
/* Folder f sorted by a kind's value, made once per list. */
static const int *order(int f, int kind) {
    int *o = f ? g_ord[kind] : g_ord0, *ok = f ? &g_ord_ok[kind] : &g_ord0_ok;
    if (!*ok) {
        for (int k = 0; k < g_f[f].n; k++) o[k] = k;
        g_sort_kind = kind;
        g_sort_folder = f;
        qsort(o, (size_t)g_f[f].n, sizeof (int), by_key);
        *ok = 1;
    }
    return o;
}
/* The entries of one group of folder f into out, in the folder's order. Returns how many. */
static int group_members(int f, int kind, const char *name, int *out) {
    const int *o = order(f, kind);
    int n = 0;
    for (int i = 0; i < g_f[f].n; i++) if (!strcasecmp(mkey(f, o[i], kind), name)) out[n++] = o[i];
    return n;
}

// ---------------- favourites: <data>/favorites.txt ----------------
/* One line per favourite, "<kind><TAB><key><TAB><name><TAB><second line>", kind soundcloud, station or music. The key
   finds the entry again when the lists are read anew: a SoundCloud track's page address, a station's stream address,
   a music entry's path or address (a media server's sign-in token cut off, it changes). Name and second line are what
   the entry showed when it was marked. A favourite whose entry is gone stays in the file and is listed again once the
   entry is back. */
#define FAV_MAX 500
static const char *const FAV_KIND[3] = { "soundcloud", "station", "music" };
struct fav { int kind; char *key; char name[128], sub[128]; };
static struct fav g_fav[FAV_MAX];
static int g_nfav;
static int g_fav_of[MAX_TRACKS];        /* entry g's favourite, -1 for none */
static int g_favlist[FAV_MAX], g_nfavlist;   /* the entries of the favourites that are there, in the file's order */
static int g_in_favs, g_want_favs;      /* next / prev / shuffle stay in the favourites; asked for by the last command */

static int entry_kind(int g) { return g < g_f[0].n ? 0 : g >= g_f[g_music].first ? 2 : 1; }
static int folder_of(int g) {
    if (entry_kind(g) != 1) return entry_kind(g) ? g_music : 0;
    for (int f = 1; f < g_music; f++) if (g_f[f].first == g) return f;
    return 0;
}
static void fav_key(int g, char *out, size_t cap) {
    char *t;
    snprintf(out, cap, "%s", url_of(g_tracks[g]));
    if ((t = strstr(out, "api_key="))) *t = 0;
    for (char *c = out; *c; c++) if (*c == '\t' || *c == '\n' || *c == '\r') *c = ' ';
}
/* Entry g as a row: first and second line as its own list shows them, where it comes from ("" for a station: the
   menu names it), the key of its picture. */
static void fav_fields(int g, char *name, char *sub, size_t cap, char *src, size_t scap, char *pic, size_t pcap) {
    int f = folder_of(g), k = g - g_f[f].first;
    name_of(g_tracks[g], pic, pcap);
    src[0] = 0;
    if (!f) {
        char ar[96], ti[176], so[96];
        sc_parts(pic, g_sc_parts[k], ar, sizeof ar, ti, sizeof ti, so, sizeof so);
        int both = ar[0] && ti[0];
        snprintf(name, cap, "%s", both ? ar : ti[0] ? ti : pic);
        snprintf(sub, cap, "%s", both ? ti : "");
        snprintf(src, scap, "SoundCloud");
    } else if (f != g_music) {
        snprintf(name, cap, "%s", g_f[f].name);
        snprintf(sub, cap, "%s", g_genre[f]);
        snprintf(pic, pcap, "%s", g_f[f].name);
    } else {
        snprintf(name, cap, "%s", pic);
        snprintf(sub, cap, "%s", g_mm[k].folder);
        snprintf(src, scap, "%s", source_of(k));
    }
    utf8_cut(name);
    utf8_cut(sub);
}
/* Which entries are favourites, after the lists or the favourites changed.
   ponytail: every entry against every favourite (4096 x 500 at most), only when something changed; a hash of the
   keys if that ever shows. */
static void fav_index(void) {
    char k[2100];
    int first[FAV_MAX];
    for (int i = 0; i < g_nfav; i++) first[i] = -1;
    for (int g = 0; g < g_nt; g++) {
        g_fav_of[g] = -1;
        if (!g_nfav) continue;
        int kind = entry_kind(g);
        fav_key(g, k, sizeof k);
        for (int i = 0; i < g_nfav; i++)
            if (g_fav[i].kind == kind && !strcmp(g_fav[i].key, k)) { g_fav_of[g] = i; if (first[i] < 0) first[i] = g; break; }
    }
    g_nfavlist = 0;
    for (int i = 0; i < g_nfav; i++) if (first[i] >= 0) g_favlist[g_nfavlist++] = first[i];
}
static void fav_load(void) {
    char l[2400];
    FILE *f = fopen(DATA "/favorites.txt", "r");
    while (f && g_nfav < FAV_MAX && fgets(l, sizeof l, f)) {
        char *c[4] = { l, NULL, NULL, NULL };
        l[strcspn(l, "\r\n")] = 0;
        for (int i = 1; i < 4 && c[i - 1]; i++) if ((c[i] = strchr(c[i - 1], '\t'))) *c[i]++ = 0;
        int kind = -1;
        for (int i = 0; i < 3; i++) if (!strcmp(c[0], FAV_KIND[i])) kind = i;
        if (kind < 0 || !c[1] || !c[1][0] || !(g_fav[g_nfav].key = strdup(c[1]))) continue;
        g_fav[g_nfav].kind = kind;
        snprintf(g_fav[g_nfav].name, sizeof g_fav[0].name, "%s", c[2] ? c[2] : "");
        snprintf(g_fav[g_nfav].sub, sizeof g_fav[0].sub, "%s", c[3] ? c[3] : "");
        g_nfav++;
    }
    if (f) fclose(f);
    L("favorites: %d", g_nfav);
}
static int fav_save(void) {
    FILE *f = fopen(DATA "/favorites.txt.tmp", "w");
    for (int i = 0; f && i < g_nfav; i++) fprintf(f, "%s\t%s\t%s\t%s\n", FAV_KIND[g_fav[i].kind], g_fav[i].key, g_fav[i].name, g_fav[i].sub);
    if (!f || fclose(f) || rename(DATA "/favorites.txt.tmp", DATA "/favorites.txt")) { L("favorites: not saved"); return -1; }
    return 0;
}
/* Entry g in or out of the favourites. Returns 1 added, 0 removed, -1 full or not stored. */
static int fav_toggle(int g) {
    int i = g_fav_of[g];
    if (i >= 0) {
        free(g_fav[i].key);
        memmove(&g_fav[i], &g_fav[i + 1], (size_t)(g_nfav - i - 1) * sizeof *g_fav);
        g_nfav--;
    } else {
        char k[2100], src[16], pic[256];
        struct fav *v = &g_fav[g_nfav];
        if (g_nfav >= FAV_MAX) return -1;
        fav_key(g, k, sizeof k);
        if (!(v->key = strdup(k))) return -1;
        v->kind = entry_kind(g);
        fav_fields(g, v->name, v->sub, sizeof v->name, src, sizeof src, pic, sizeof pic);
        for (char *c = v->name; *c; c++) if (*c == '\t') *c = ' ';
        for (char *c = v->sub; *c; c++) if (*c == '\t') *c = ' ';
        g_nfav++;
    }
    fav_save();
    fav_index();
    L("favorites: %s, %d now", i >= 0 ? "one removed" : "one added", g_nfav);
    return i < 0;
}
/* Where entry g stands in the favourites list, -1 when it is none of them. */
static int fav_pos(int g) {
    for (int i = 0; g_fav_of[g] >= 0 && i < g_nfavlist; i++) if (g_fav_of[g_favlist[i]] == g_fav_of[g]) return i;
    return -1;
}
/* "<TAB>1" or "<TAB>0" behind a list's row: entry g is a favourite or not. */
static int fav_mark(char *a, int m, size_t cap, int g) {
    if ((size_t)m + 3 < cap) m += snprintf(a + m, cap - (size_t)m, "\t%d", g_fav_of[g] >= 0);
    return m;
}

// ---------------- what plays next: the play scope, shuffle, what played before ----------------
static int g_shuffle;                   /* SoundCloud and music: the next entry is a random one */
static unsigned g_seed;
static int g_scope_kind = -1;           /* a title started from a group: next / prev stay in it */
static char g_scope_name[128];
static int g_scope[MAX_TRACKS], g_hist[32], g_nhist;
/* The entries next / prev / shuffle choose from: the group a title was started from, else the whole folder. */
static int scope_list(int *out) {
    int n = (g_fcur == g_music || !g_fcur) && g_scope_kind >= 0 ? group_members(g_fcur, g_scope_kind, g_scope_name, out) : 0;
    for (int k = 0; !n && k < g_f[g_fcur].n; k++) out[k] = k;
    return n ? n : g_f[g_fcur].n;
}
static void hist_push(int pos) {
    if (g_hist_folder != g_fcur) { g_nhist = 0; g_hist_folder = g_fcur; }
    if (g_nhist == 32) { memmove(g_hist, g_hist + 1, 31 * sizeof *g_hist); g_nhist--; }
    g_hist[g_nhist++] = pos;
}
/* The position after (or with back, before) the current one of a folder of tracks. */
static int step_pos(int back) {
    int pos = g_f[g_fcur].pos, n = scope_list(g_scope), at = -1;
    if (g_hist_folder != g_fcur) { g_nhist = 0; g_hist_folder = g_fcur; }
    if (back && g_shuffle && g_nhist) return g_hist[--g_nhist];
    for (int i = 0; i < n && at < 0; i++) if (g_scope[i] == pos) at = i;
    if (!back) hist_push(pos);
    if (g_shuffle && !back) return shuffle_pick(g_scope, n, g_hist, g_nhist, pos, &g_seed);
    return at < 0 ? g_scope[0] : g_scope[(at + (back ? n - 1 : 1)) % n];
}
static int is_live(int f) { return f > 0 && f != g_music; }
/* The sources the wheel steps through: SoundCloud, the stations, each kind of music source that has entries, then the
   favourites when there are any. */
#define WHEEL_FAV 9
#define WHEEL_N 10
static const char *const WHEEL_SRC[WHEEL_N] = { "SoundCloud", "Stations", RADIO_HOME, "USB", "Net", "Web", "DLNA", "Jellyfin", "M3U", "Favorites" };
static int g_station_last = 1;          /* the station to come back to */
static int g_want_folder;
static char g_want_src[16];             /* with g_want_folder: the music source to stay in, "" for none */
static const char *source_of(int k);
static int music_first_of(const char *src) {
    for (int k = 0; k < g_f[g_music].n; k++) if (!strcmp(source_of(k), src)) return k;
    return -1;
}
static int wheel_src_has(int s) {
    return s == 0 ? g_f[0].n > 0 : s == 1 ? g_music > 1 : s == WHEEL_FAV ? g_nfavlist > 0 : music_first_of(WHEEL_SRC[s]) >= 0;
}
static int sources_count(void) { int n = 0; for (int s = 0; s < WHEEL_N; s++) n += wheel_src_has(s); return n; }
/* What plays belongs to which of them. */
static int wheel_src_now(void) {
    if (g_ext_on) return g_ext.kind ? 2 : 0;
    if (g_in_favs) return WHEEL_FAV;
    if (g_fcur != g_music) return g_fcur ? 1 : 0;
    const char *src = g_f[g_music].n ? source_of(g_f[g_music].pos) : "";
    for (int s = 2; s < 9; s++) if (!strcmp(WHEEL_SRC[s], src)) return s;
    return 2;
}
/* What the wheel shows above the title: the source and what is known about it. A station: its name and genre; a
   music entry: the kind of source and the folder or album it lies in. */
static const char *wheel_src_name(void) {
    int lang = lang_for_game(player_lang());
    const char *shown[WHEEL_N] = { "SoundCloud", "", RADIO_HOME, "USB", tr_in(lang, T_NETWORK), tr_in(lang, T_WEB_FOLDER), "DLNA", "Jellyfin",
                                   tr_in(lang, T_PLAYLIST), tr_in(lang, T_FAVORITES) };
    static char out[160];
    int s = wheel_src_now();
    if (g_ext_on && g_ext.kind) return tr_in(lang, T_MUSIC);
    const char *more = s == 1 ? g_genre[g_fcur] : s >= 2 && s < WHEEL_FAV && g_f[g_music].n ?
                       (s == 8 ? g_mm[g_f[g_music].pos].playlist : g_mm[g_f[g_music].pos].folder) : "";
    snprintf(out, sizeof out, more[0] ? "%s - %s" : "%s", s == 1 ? g_f[g_fcur].name : shown[s], more);
    utf8_cut(out);
    return out;
}
/* Asks for the next source that has entries (g_want_folder, g_want_src). Returns 0 when there is no other. */
static int next_source(void) {
    int now = wheel_src_now();
    if (now == 1) g_station_last = g_fcur;
    for (int i = 1; i < WHEEL_N; i++) {
        int s = (now + i) % WHEEL_N;
        if (!wheel_src_has(s)) continue;
        if (s < 2 || s == WHEEL_FAV) g_scope_kind = -1;   /* SoundCloud from the wheel: all of it */
        if (s == WHEEL_FAV) {                    /* the current entry when it is one of them, else the first */
            int at = fav_pos(cur_index()), g = g_favlist[at < 0 ? 0 : at];
            g_want_folder = folder_of(g);
            g_f[g_want_folder].pos = g - g_f[g_want_folder].first;
            g_want_src[0] = 0;
            g_want_favs = 1;
            return 1;
        }
        g_want_folder = s == 0 ? 0 : s == 1 ? (g_station_last >= 1 && g_station_last < g_music && g_f[g_station_last].n ? g_station_last : 1) : g_music;
        snprintf(g_want_src, sizeof g_want_src, "%s", s >= 2 ? WHEEL_SRC[s] : "");
        return 1;
    }
    return 0;
}   /* a station; the other folders hold tracks */

// ---------------- the game: the ring the hook reads ----------------
static pid_t g_pid = -1;
static uint64_t g_ring;
static uint32_t g_w;
static int g_volume = 70, g_paused, g_want_folder = -1, g_want_play = -1;
static char g_title[200], g_label[192];
static char g_preview[600];             /* "Name=address" of a directory station that is listened to without being added */
static double g_played;                 /* where the current entry is, in 48 kHz frames of its own */
static int g_dur_s, g_open_failed;      /* its length in seconds (0: a station, or unknown); the last open failed */
static int g_can_seek;                  /* what plays can be opened at another position */
static long g_seek_ms = -1;             /* the position a seek asked for, until it plays from there; -1 none */
static int g_foot_pause = 1;            /* a track waits while the player is on foot (a station always goes on) */
static int g_direct;                    /* on foot and asked for: the sound goes to the PS5's own audio output */
static int g_foot_vol = 40;             /* its volume: the game does not mix it, so it has a setting of its own */
static int g_game_paused;               /* the game's own pause screen is up */
#ifdef _WIN32
static int g_notify = 0, g_note_pending;   /* the menu's card says the same there */
#else
static int g_notify = 1, g_note_pending;   /* a PS5 message for every new title, sent once the station is heard */
#endif

static char g_last_folder[64], g_last_track[256];   /* what played last: the folder's name and, for SoundCloud, the track's */
static int g_offline;                   /* two opens failed and a plain request to the internet too */
static volatile int g_opening;          /* a title is being opened (the directory's preload waits) */

static int g_repeat, g_radio;           /* the same entry again; after a SoundCloud track similar ones */
static int g_bass, g_reverb, g_speed = 100, g_fade = 4;   /* percent, percent, percent, seconds two tracks overlap */
#define VOL_MAX 200                     /* above 100 the samples are made louder (fx.h) */
/* "bass" and so on with a value from outside: 1 when it is one. */
static int fx_put(const char *name, int v) {
    static const struct { const char *name; int *at, lo, hi; } F[] = { { "bass", &g_bass, 0, 100 }, { "reverb", &g_reverb, 0, 100 },
                                                                       { "speed", &g_speed, 50, 150 }, { "fade", &g_fade, 0, 12 } };
    for (int i = 0; i < 4; i++) if (!strcmp(name, F[i].name)) { *F[i].at = v < F[i].lo ? F[i].lo : v > F[i].hi ? F[i].hi : v; return 1; }
    return 0;
}

static void opts_save(void);
static void opts_load(void) {
    char l[400];
    int v, old = 0;
    FILE *f = fopen(DATA "/settings.txt", "r");
    if (!f && (f = fopen(DATA "/vipradio.txt", "r"))) old = 1;   /* the file's name before 0.56 */
    while (f && fgets(l, sizeof l, f)) {
        if (sscanf(l, "foot_pause=%d", &v) == 1) g_foot_pause = !!v;
        if (sscanf(l, "notify=%d", &v) == 1) g_notify = !!v;
        if (sscanf(l, "shuffle=%d", &v) == 1) g_shuffle = !!v;
        if (sscanf(l, "volume=%d", &v) == 1 && v >= 0 && v <= VOL_MAX) g_volume = v;
        if (sscanf(l, "foot_volume=%d", &v) == 1 && v >= 0 && v <= VOL_MAX) g_foot_vol = v;
        if (sscanf(l, "repeat=%d", &v) == 1) g_repeat = !!v;
        if (sscanf(l, "radio=%d", &v) == 1) g_radio = !!v;
        char fx[12];
        if (sscanf(l, "fx_%11[a-z]=%d", fx, &v) == 2) fx_put(fx, v);
        l[strcspn(l, "\r\n")] = 0;
        if (!strncmp(l, "last_folder=", 12)) snprintf(g_last_folder, sizeof g_last_folder, "%s", l + 12);
        if (!strncmp(l, "last_track=", 11)) snprintf(g_last_track, sizeof g_last_track, "%s", l + 11);
    }
    if (f) fclose(f);
    if (old) { opts_save(); if (!access(DATA "/settings.txt", F_OK)) remove(DATA "/vipradio.txt"); }   /* from now on the new name */
}
static void opts_save(void) {
    FILE *f = fopen(DATA "/settings.txt", "w");
    if (f) {
        fprintf(f, "foot_pause=%d\nnotify=%d\nshuffle=%d\nvolume=%d\nfoot_volume=%d\nrepeat=%d\nradio=%d\nfx_bass=%d\nfx_reverb=%d\nfx_speed=%d\nfx_fade=%d\n"
                   "last_folder=%s\nlast_track=%s\n", g_foot_pause, g_notify,
                g_shuffle, g_volume, g_foot_vol, g_repeat, g_radio, g_bass, g_reverb, g_speed, g_fade, g_last_folder, g_last_track);
        fclose(f);
    }
}

static int g_mvfg;                      /* a ps5-mvfg process runs (seen by game_pid) */
static double g_game_since;             /* when this game process was first seen */
#ifdef _WIN32
int game_running(void);                 /* src/pc/game.c: the player is a thread of the game */
static pid_t game_pid(void) { return game_running() ? (pid_t)getpid() : -1; }
#else
static pid_t game_pid(void) {
    int mib[3] = { CTL_KERN, KERN_PROC, KERN_PROC_PROC };
    size_t size = 0;
    if (sysctl(mib, 3, NULL, &size, NULL, 0) != 0 || size == 0) return -1;
    size += size / 4;
    unsigned char *buf = malloc(size);
    if (!buf) return -1;
    pid_t pid = -1;
    g_mvfg = 0;
    if (sysctl(mib, 3, buf, &size, NULL, 0) == 0) {
        size_t stride = (size_t)((const struct kinfo_proc *)buf)->ki_structsize;
        for (size_t at = 0; stride && at + stride <= size; at += stride) {
            const struct kinfo_proc *p = (const struct kinfo_proc *)(buf + at);
            if (pid < 0 && strncmp(p->ki_comm, "eboot.bin", COMMLEN) == 0) pid = p->ki_pid;
            if (strstr(p->ki_comm, "mvfg")) g_mvfg = 1;
        }
    }
    free(buf);
    return pid;
}
#endif
static int rd(uint64_t a, void *o, size_t n) { return g_pid > 0 && kx_mdbg_copyout(g_pid, (intptr_t)a, o, n) == 0; }
/* The debugger copy first; where it refuses (writes into the game, on this firmware), the kernel's process copy. */
static int wr(uint64_t a, const void *i, size_t n) {
    return g_pid > 0 && (kx_mdbg_copyin(g_pid, i, (intptr_t)a, n) == 0 || kx_proc_copyin(g_pid, i, (intptr_t)a, n) == 0);
}

static int g_on_foot, g_heard = -1;     /* from the game, four times a second */
static void net_warn(void);
static int g_room;                      /* on foot, and a radio that is not the car just left plays our station */
static int g_pad_event;                 /* PAD_* waiting for poll_cmd */
/* Silent while the player is on foot: the game keeps a parked car's radio audible, here it stops. */
#ifdef _WIN32
#define VOL_STEP 10                                 /* the volume squared, ten at a time: near the top five of a hundred cannot be heard */
#define VOL_GAIN(v) ((float)(v) * (float)(v) / 10000.0f)
#else
#define VOL_STEP 5
#define VOL_GAIN(v) ((float)(v) / 100.0f)
#endif
static void put_gain(void) { float g = g_on_foot && !g_room ? 0.0f : VOL_GAIN(g_volume > 100 ? 100 : g_volume) / 32768.0f; if (g_ring) wr(RI_STATE + 0x20, &g, 4); }

/* On foot our station is heard while the game plays it for a radio nearby. With "keep playing" that is all. With
   "pause when getting out" the music waits until a radio starts our station while the player is on foot: switching
   a room's radio on, or walking up to one. What already played when the player got out (the car's radio, for a
   few seconds more) does not start it. It ends when no radio plays our station any more, or in a vehicle. The
   game's sounds cannot be told apart by their addresses (it uses them again), so only their number counts.
   Four times a second, in the vehicle too. */
static void room_tick(double t, int got_out) {
    static double out_at = -100;
    static int was = -1, started;
    if (got_out) out_at = t;
    int n = game_room();
    if (n < 0) return;                              /* unreadable just now: keep what was */
    if (!g_on_foot || !n) started = 0;
    else if (n > was && t - out_at >= 3.0) started = 1;
    int room = g_on_foot && n && (started || !g_foot_pause);
    if (n != was) L("game: %d radios nearby on our station", n);
    was = n;
    if (room != g_room) {
        g_room = room;
        L("game: %s", room ? "a radio nearby plays our station" : "no radio nearby plays our station");
        if (room && g_paused) { g_paused = 0; L("game: our station is on, the pause ends"); }
        if (g_ring) put_gain();
    }
}
static void put_label(void) { if (g_ring) wr(RI_TITLE, g_label, strlen(g_label) + 1); }

/* The picture the wheel shows for our station: a track's cover, a station's own file <data>/icons/<name>.jpg or
   .png, else a plain tile. */
static unsigned char g_pic[PIC_BYTES];
static unsigned g_pic_ver;
/* A station's or track's name as a file name: the signs a path cannot hold become _ (the web page and the menu do
   the same). */
static void file_name(char *out, size_t cap, const char *name) {
    snprintf(out, cap, "%s", name);
    for (char *s = out; *s; s++)
        if (*s == '/' || *s == '\\' || *s == ':' || *s == '*' || *s == '?' || *s == '"' || *s == '<' || *s == '>' || *s == '|') *s = '_';
}
static char g_pic_entry[256];                       /* whose picture g_pic is: "pic" from the web page loads it again */
static void set_pic(const char *entry) {
    char path[400], name[256];
    if (entry != g_pic_entry) snprintf(g_pic_entry, sizeof g_pic_entry, "%s", entry);
    file_name(name, sizeof name, entry);
    static const char *const where[3][2] = { { DATA "/covers/%s.jpg", DATA "/xcovers/%s.jpg" }, { DATA "/icons/%s.jpg", DATA "/icons/%s.png" },
                                             { DATA "/mcovers/%s.jpg", DATA "/mcovers/%s.png" } };
    int ok = 0;
    for (int i = 0; i < 2 && !ok; i++) {
        snprintf(path, sizeof path, where[g_now.kind][i], name);
        ok = pic_load(path, g_pic);
    }
    if (!ok) pic_default(g_pic);
    g_pic_ver++;
}

/* The PS5's own message for what plays now: title, folder, and for a SoundCloud track its picture. */
static void send_note(void) {
    char icon[400] = "", path[400], name[256];
    struct stat st;
    g_note_pending = 0;
    if (!g_notify || !g_now.name[0]) return;
    file_name(name, sizeof name, g_now.name);
    /* a track's cover, a station's own picture; the system UI knows /data as /user/data and must be able to read it */
    static const char *const where[6] = { "covers/%s.jpg", "xcovers/%s.jpg", "icons/%s.png", "icons/%s.jpg", "mcovers/%s.jpg", "mcovers/%s.png" };
    for (int i = g_now.kind * 2; i < g_now.kind * 2 + 2 && !icon[0]; i++) {
        char rel[300];
        snprintf(rel, sizeof rel, where[i], name);
        snprintf(path, sizeof path, DATA "/%s", rel);
        if (stat(path, &st)) continue;
        chmod(path, 0644);
        snprintf(icon, sizeof icon, "/user" DATA "/%s", rel);
    }
    int rc = notify_send(g_title, g_now.kind == 2 ? tr_in(player_lang(), T_MUSIC) : g_now.kind ? g_now.name : "SoundCloud", icon);
    L("note: \"%s\" (%s)%s", g_title, icon[0] ? "with picture" : "no picture", rc ? ": not sent" : "");
}

/* Frames queued in the game, -1 while there is no ring (the hook not in yet, or no game). */
static long ri_fill(void) {
    static double pid_at, label_at, tick_at;
    double t = now_s();
    if (t - pid_at > 3.0) {
        pid_at = t;
        pid_t p = game_pid();
        if (p != g_pid) {
            g_pid = p; g_ring = 0; g_game_since = t;
            L(p > 0 ? "game: running (pid %d)" : "game: not running", (int)p);
            if (p > 0) sysinfo_log(L, DATA, p);    /* the game, and the payloads started since */
        }
    }
    static double pad_at;
    if (t - pad_at > 0.05) {                      /* the pad in the radio wheel */
        pad_at = t;
        int ev = pad_poll(g_pid, game_station(), g_heard == 1 || g_room || (g_direct && g_on_foot), (long long)(t * 1000.0));
        if (ev != PAD_NONE) g_pad_event = ev;
    }
    if (t - tick_at > 0.25) {                     /* the hook and the station, once the game is ready */
        tick_at = t;
        /* ps5-mvfg loads its module into the same free code this radio uses, minutes after the game started, and gives
           up when the place is taken. So while an mvfg process runs and its module is not in yet (its bridge block has
           no magic), a game this radio has not set up is left alone: until the module is in, or for five minutes. */
        int hold = 0;
        if (g_pid > 0 && g_mvfg && !game_station() && t - g_game_since < 300) {
            uint64_t bridge = 0;
            uint32_t ours = 0;
            rd(RI_STATE + 0x2C, &ours, 4);
            rd(BASE + 0xE7C5800ULL, &bridge, 8);
            hold = ours != RI_MAGIC && bridge != 0x4742444d46365347ULL;
            static pid_t said;
            if (hold && said != g_pid) { said = g_pid; L("game: ps5-mvfg is still loading, the radio waits for it (five minutes at most)"); }
        }
        if (hold) return -1;
        net_warn();
        game_tick(g_pid, t);
        game_label(g_label, g_room ? -1 : sources_count(), g_room ? -1 : g_volume, player_lang());   /* a room's radio: the label alone */
        wheel_icon_tick(g_pid, game_station(), g_pic_ver ? g_pic : NULL, g_pic_ver);
        g_game_paused = ((game_flags() >> 8) & 0xFF) != 0;   /* the game's own pause screen */
        int foot = 0, heard = game_heard(&foot);
        if (heard != g_heard || foot != g_on_foot) {
            L("game: %s, %s", foot ? "on foot" : "in a vehicle", heard == 1 ? "our station plays" : heard == 0 ? "our station does not play" : "radio unknown");
            if (heard == 1 && g_paused) { g_paused = 0; L("game: our station is on, the pause ends"); }
            int was_foot = g_on_foot, knew = g_heard != -1;   /* the first answer after a start is not a getting out */
            g_heard = heard; g_on_foot = foot;
            if (was_foot != foot && g_ring) put_gain();
            if (was_foot && !foot && g_direct) { g_direct = 0; L("direct: off, in a vehicle the radio plays"); }
            room_tick(t, knew && !was_foot && foot);
        }
        room_tick(t, 0);
        if (g_note_pending && (g_heard == 1 || g_room || (g_direct && g_on_foot)) && !g_paused) send_note();
    }
    struct ri_st st;
    if (!rd(RI_STATE, &st, sizeof st) || st.ver != RI_MAGIC || !st.ring) { g_ring = 0; return -1; }
    if (st.ring != g_ring) {                      /* new ring (game start): continue where the hook reads */
        g_ring = st.ring;
        g_w = st.rpos;
        wr(RI_STATE + 0x10, &g_w, 4);
        put_gain();
        put_label();
        L("ring %llx, read pos %u, target %x", (unsigned long long)st.ring, st.rpos, st.target);
    }
    if (t - label_at > 60) { label_at = t; put_label(); }   /* the game clears the text now and then */
    uint32_t q = g_w - st.rpos;
    if (q > RI_NFR) { g_w = st.rpos; wr(RI_STATE + 0x10, &g_w, 4); q = 0; }
    return (long)q;
}
static void ri_write(const int16_t *frames, uint32_t n) {
    if (!g_ring) return;
    while (n) {
        uint32_t at = g_w & (RI_NFR - 1), k = RI_NFR - at < n ? RI_NFR - at : n;
        if (!wr(g_ring + RI_BLK + (uint64_t)at * 4, frames, (size_t)k * 4)) { L("ring write failed"); g_ring = 0; return; }
        g_w += k; frames += k * 2; n -= k;
    }
    wr(RI_STATE + 0x10, &g_w, 4);
}
/* Drop what is still queued. Only with a ring: without one the state block may belong to another game. */
static void ri_flush(void) { static uint32_t n; if (!g_ring) return; n++; wr(RI_STATE + 0x40, &n, 4); }

/* Asks for favourite i: its folder in g_want_folder or, when it is the current one, its entry in g_want_play. */
static int fav_goto(int i) {
    int g = g_favlist[i], f = folder_of(g);
    g_f[f].pos = g - g_f[f].first;
    g_want_favs = 1;
    g_scope_kind = -1;
    if (f == g_fcur) { g_want_play = g_f[f].pos; return C_PLAY; }
    g_want_folder = f;
    return C_FOLDER;
}
static int g_fhist[32], g_nfhist;       /* the favourites that played before, for prev while shuffling */
/* The favourite after (back: before) the current one becomes the current entry. Returns 0 when there is none. */
static int fav_step(int back) {
    int n = g_nfavlist, at = fav_pos(cur_index()), pick, all[FAV_MAX];
    if (!n) return 0;
    if (g_shuffle && back && g_nfhist) pick = g_fhist[--g_nfhist];
    else if (g_shuffle && !back) {
        for (int i = 0; i < n; i++) all[i] = i;
        if (g_nfhist == 32) { memmove(g_fhist, g_fhist + 1, 31 * sizeof *g_fhist); g_nfhist--; }
        if (at >= 0) g_fhist[g_nfhist++] = at;
        pick = shuffle_pick(all, n, g_fhist, g_nfhist, at, &g_seed);
    } else pick = at < 0 ? 0 : (at + (back ? n - 1 : 1)) % n;
    if (pick < 0 || pick >= n) pick = 0;    /* a position kept from before the list changed */
    int g = g_favlist[pick];
    g_fcur = folder_of(g);
    g_f[g_fcur].pos = g - g_f[g_fcur].first;
    return 1;
}

// ---------------- beside the folders: the queue, what a search found, similar tracks, what played last ----------------
/* A SoundCloud track that is in no list plays as an item, "name=page". The set is a run of such tracks that next and
   previous go through: what a search found or, with the track radio, similar ones; there its first is the track they are
   similar to, and more are asked for before it ends. The queue goes before everything: what waits there plays next, and
   then it goes on where it was. */
#define FOUND_MAX 100
#define SET_MAX 200
#define QUEUE_MAX 100
#define RECENT_MAX 50
static struct item g_found[FOUND_MAX], g_set[SET_MAX], g_queue[QUEUE_MAX], g_recent[RECENT_MAX];
static int g_nfound, g_nset, g_nqueue, g_nrecent;
static int g_find_state;                /* 1 searching, -1 the last one failed */
static int g_set_on, g_set_pos, g_set_radio;   /* next and previous go through the set; where in it; it is the track radio's */
static int g_from_queue;                /* what plays came from the queue */
static volatile int g_pic_new;          /* a thread stored a picture for what plays */

/* A search beside the playing. The newest one counts. */
struct job { int related; unsigned nr; char text[300]; struct sc_track *t; int n; };
static pthread_mutex_t g_job_mx = PTHREAD_MUTEX_INITIALIZER;
static volatile unsigned g_job_nr[2];
static struct job *g_job_done[2];
static int g_radio_asked;               /* similar tracks are on their way */
static void *job_thread(void *arg) {
    struct job *j = arg;
    int old = 0;
    j->t = calloc(FOUND_MAX, sizeof *j->t);
    j->n = !j->t ? -1 : j->related ? sc_related(j->text, j->t, FOUND_MAX) : sc_find(j->text, j->t, FOUND_MAX);
    struct sc_track *pics = j->related || j->n <= 0 ? NULL : malloc((size_t)j->n * sizeof *pics);
    int n = j->n, rel = j->related;
    unsigned nr = j->nr;
    if (pics) memcpy(pics, j->t, (size_t)n * sizeof *pics);
    pthread_mutex_lock(&g_job_mx);
    struct job *was = j;
    if (nr == g_job_nr[rel]) { was = g_job_done[rel]; g_job_done[rel] = j; } else old = 1;
    pthread_mutex_unlock(&g_job_mx);
    if (was) { free(was->t); free(was); }
    for (int i = 0; pics && !old && i < n && nr == g_job_nr[rel]; i++) {   /* the pictures for the lists */
#ifdef _WIN32
        if (pc_off) break;
#endif
        char p[700], nm[256];
        file_name(nm, sizeof nm, pics[i].name);
        snprintf(p, sizeof p, DATA "/covers/%s.jpg", nm);
        if (access(p, F_OK)) sc_art(DATA, "xcovers", &pics[i]);
    }
    free(pics);
    return NULL;
}
static int job_start(int related, const char *text) {
    pthread_t t;
    struct job *j = calloc(1, sizeof *j);
    if (!j) return 0;
    j->related = related;
    snprintf(j->text, sizeof j->text, "%s", text);
    pthread_mutex_lock(&g_job_mx);
    struct job *was = g_job_done[related];          /* an answer nobody took yet belongs to an older question */
    g_job_done[related] = NULL;
    j->nr = ++g_job_nr[related];
    pthread_mutex_unlock(&g_job_mx);
    if (was) { free(was->t); free(was); }
    if (pthread_create(&t, NULL, job_thread, j)) { free(j); return 0; }
    pthread_detach(t);
    return 1;
}
static struct job *job_take(int related) {
    pthread_mutex_lock(&g_job_mx);
    struct job *j = g_job_done[related];
    g_job_done[related] = NULL;
    pthread_mutex_unlock(&g_job_mx);
    return j;
}
static void item_of_sc(struct item *it, const struct sc_track *t) {
    memset(it, 0, sizeof *it);
    snprintf(it->key, sizeof it->key, "%s", t->page);
    snprintf(it->name, sizeof it->name, "%s", t->name);
    snprintf(it->artist, sizeof it->artist, "%s", t->artist);
    snprintf(it->title, sizeof it->title, "%s", t->title);
    it->secs = t->secs;
}
/* Entry g of the lists as an item. */
static void item_of(struct item *it, int g) {
    char k[2100], src[96];
    int f = folder_of(g);
    memset(it, 0, sizeof *it);
    it->kind = entry_kind(g);
    fav_key(g, k, sizeof k);
    if (strlen(k) < sizeof it->key) snprintf(it->key, sizeof it->key, "%s", k);   /* "": too long to be found again */
    name_of(g_tracks[g], it->name, sizeof it->name);
    if (!it->kind) sc_parts(it->name, g_sc_parts[g], it->artist, sizeof it->artist, it->title, sizeof it->title, src, sizeof src);
    else {
        snprintf(it->title, sizeof it->title, "%s", it->name);
        snprintf(it->artist, sizeof it->artist, "%s", it->kind == 1 ? g_genre[f] : g_mm[g - g_f[f].first].artist);
    }
    utf8_cut(it->artist);
    utf8_cut(it->title);
}
/* The entry of the lists an item is, -1 when it is in none. */
static int item_index(const struct item *it) {
    char k[2100];
    int from = it->kind == 0 ? 0 : it->kind == 1 ? g_f[0].n : g_f[g_music].first, to = it->kind == 0 ? g_f[0].n : it->kind == 1 ? g_f[g_music].first : g_nt;
    size_t l = strlen(it->key);
    for (int g = from; l && g < to; g++) {
        if (strncmp(url_of(g_tracks[g]), it->key, 24)) continue;   /* most differ here already */
        fav_key(g, k, sizeof k);
        if (!strcmp(k, it->key)) return g;
    }
    return -1;
}
/* Which entry of the lists plays, -1 for none of them; its place in folder f, or -1. */
static int now_index(void) { return g_ext_on ? item_index(&g_ext) : g_nt ? cur_index() : -1; }
static int now_in(int f) {
    int g = now_index();
    return g >= 0 && folder_of(g) == f ? g - g_f[f].first : -1;
}
static int now_folder(void) { return g_ext_on ? (g_ext.kind ? g_music : 0) : g_fcur; }
/* What the player opens for it; "" when it is gone. */
static void item_entry(const struct item *it, char *out, size_t cap) {
    int g = it->kind ? item_index(it) : -1;
    out[0] = 0;
    if (g >= 0) snprintf(out, cap, "%s", g_tracks[g]);
    else if (!it->kind) snprintf(out, cap, "%s=%s", it->name, it->key);
}
/* The list a command names ("found 3"), its entry's number in *k. */
static struct item *item_list(const char *p, int *n, int *k) {
    static const struct { const char *name; struct item *at; int *n; } X[] = { { "found ", g_found, &g_nfound }, { "queue ", g_queue, &g_nqueue }, { "recent ", g_recent, &g_nrecent } };
    for (int i = 0; i < 3; i++) {
        size_t l = strlen(X[i].name);
        if (!strncmp(p, X[i].name, l)) { *n = *X[i].n; *k = atoi(p + l); return X[i].at; }
    }
    return NULL;
}
static void queue_drop(int i) { memmove(g_queue + i, g_queue + i + 1, (size_t)(g_nqueue - i - 1) * sizeof *g_queue); g_nqueue--; }
static void recent_save(void) {
    FILE *f = fopen(DATA "/recent.txt.tmp", "w");
    for (int i = 0; f && i < g_nrecent; i++) {
        const struct item *it = &g_recent[i];
        fprintf(f, "%d\t%d\t%s\t%s\t%s\t%s\n", it->kind, it->secs, it->key, it->name, it->artist, it->title);
    }
    if (f && !fclose(f)) rename(DATA "/recent.txt.tmp", DATA "/recent.txt");
}
static void recent_load(void) {
    char l[1800];
    FILE *f = fopen(DATA "/recent.txt", "r");
    while (f && g_nrecent < RECENT_MAX && fgets(l, sizeof l, f)) {
        char *c[6] = { l };
        int n = 1;
        l[strcspn(l, "\r\n")] = 0;
        for (; n < 6 && (c[n] = strchr(c[n - 1], '\t')); n++) *c[n]++ = 0;
        struct item *it = &g_recent[g_nrecent];
        if (n < 6 || !c[2][0] || strlen(c[2]) >= sizeof it->key || atoi(c[0]) < 0 || atoi(c[0]) > 2) continue;
        memset(it, 0, sizeof *it);
        it->kind = atoi(c[0]);
        it->secs = atoi(c[1]);
        snprintf(it->key, sizeof it->key, "%s", c[2]);
        snprintf(it->name, sizeof it->name, "%s", c[3]);
        snprintf(it->artist, sizeof it->artist, "%s", c[4]);
        snprintf(it->title, sizeof it->title, "%s", c[5]);
        g_nrecent++;
    }
    if (f) fclose(f);
}
/* What plays goes to the top of what played last. */
static void recent_add(void) {
    int at = 0;
    if (!g_now.key[0] || !g_now.name[0]) return;
    while (at < g_nrecent && (g_recent[at].kind != g_now.kind || strcmp(g_recent[at].key, g_now.key))) at++;
    if (!at && g_nrecent) return;
    if (at == g_nrecent) { if (g_nrecent < RECENT_MAX) g_nrecent++; else at--; }
    memmove(g_recent + 1, g_recent, (size_t)at * sizeof *g_recent);
    g_recent[0] = g_now;
    for (char *p = g_recent[0].name; *p; p++) if ((unsigned char)*p < 0x20) *p = ' ';
    for (char *p = g_recent[0].title; *p; p++) if ((unsigned char)*p < 0x20) *p = ' ';
    for (char *p = g_recent[0].artist; *p; p++) if ((unsigned char)*p < 0x20) *p = ' ';
    recent_save();
}
/* The track radio, at the start of every entry: a SoundCloud track that is not one of the similar ones itself begins a
   new set, and near a set's end more is asked for. */
static void radio_tick(void) {
    if (!g_radio || g_from_queue) return;
    if (g_now.kind) { if (!g_set_on) g_set_radio = g_nset = 0; return; }
    if (!g_set_on || !g_set_radio) {
        g_set[0] = g_now;
        g_nset = 1;
        g_set_pos = 0;
        g_set_radio = 1;
        g_radio_asked = 0;
    }
    if (g_set_pos + 2 < g_nset || g_radio_asked) return;
    g_radio_asked = job_start(1, g_set[g_nset - 1].key);
}
/* What the searches brought. */
static void jobs_tick(void) {
    struct job *j = job_take(0);
    if (j) {
        g_find_state = j->n < 0 ? -1 : 0;
        g_nfound = j->n < 0 ? 0 : j->n;
        for (int i = 0; i < g_nfound; i++) item_of_sc(&g_found[i], &j->t[i]);
        L("search: %d tracks", j->n);
        free(j->t);
        free(j);
    }
    if (!(j = job_take(1))) return;
    int added = 0;
    g_radio_asked = 0;
    for (int again = 0; again < 2 && !added; again++)           /* first only what did not play lately */
        for (int i = 0; g_set_radio && i < j->n; i++) {
            int seen = 0;
            for (int k = 0; k < g_nset && !seen; k++) seen = !strcmp(g_set[k].key, j->t[i].page);
            for (int k = 0; k < g_nrecent && !seen && !again; k++) seen = !strcmp(g_recent[k].key, j->t[i].page);
            if (seen) continue;
            if (g_nset == SET_MAX) {                            /* the oldest ones go; what plays stays */
                int cut = g_set_pos < 50 ? g_set_pos : 50;
                if (!cut) break;
                memmove(g_set, g_set + cut, (size_t)(g_nset - cut) * sizeof *g_set);
                g_nset -= cut;
                g_set_pos -= cut;
            }
            item_of_sc(&g_set[g_nset++], &j->t[i]);
            added++;
        }
    L("track radio: %d similar tracks", added);
    free(j->t);
    free(j);
}
/* A SoundCloud track that is in no list joins the SoundCloud list for good: <data>/soundcloud.saved, which every sync
   puts behind the profiles' tracks, and the list as it is now. */
static int sc_save_track(const struct item *it) {
    static const char *const file[4] = { DATA "/soundcloud.saved", DATA "/soundcloud.list", DATA "/soundcloud.parts", DATA "/soundcloud.dates" };
    int ok = 0;
    for (int i = 0; i < 4; i++) {
        FILE *f = i < 2 || !access(file[i], F_OK) ? fopen(file[i], "a") : NULL;
        if (!f) continue;
        if (i == 0) fprintf(f, "%s\t%s\t%s\t%s\n", it->key, it->name, it->artist, it->title);
        if (i == 1) fprintf(f, "%s=%s\n", it->name, it->key);
        if (i == 2) fprintf(f, "%s\t%s\tFavorites\n", it->artist, it->title);
        if (i == 3) fputc('\n', f);
        ok += !fclose(f) && i < 2;
    }
    return ok == 2;
}
static void sc_unsave_track(const char *page) {
    char l[800];
    size_t n = strlen(page);
    FILE *in = fopen(DATA "/soundcloud.saved", "r"), *out = in ? fopen(DATA "/soundcloud.saved.tmp", "w") : NULL;
    while (out && fgets(l, sizeof l, in)) if (strncmp(l, page, n) || l[n] != '\t') fputs(l, out);
    if (in) fclose(in);
    if (out && !fclose(out)) rename(DATA "/soundcloud.saved.tmp", DATA "/soundcloud.saved");
}
/* The item in or out of the favourites, as fav_toggle. */
static int item_fav(const struct item *it) {
    struct item copy = *it;                         /* load_list and the lists may move */
    int g = item_index(&copy);
    if (g < 0) {
        if (copy.kind || !copy.key[0] || g_nfav >= FAV_MAX || !sc_save_track(&copy)) return -1;
        load_list();
        if ((g = item_index(&copy)) < 0) return -1;
    }
    int r = fav_toggle(g);
    if (!r && !copy.kind) sc_unsave_track(copy.key);
    return r;
}
/* Starts item k of a list. */
static int item_play(struct item *list, int n, int k) {
    if (k < 0 || k >= n) return C_NONE;
    struct item it = list[k];
    int g = item_index(&it);
    if (list == g_queue) queue_drop(k);
    if (list == g_found) {                          /* next and previous go through what was found */
        memcpy(g_set, g_found, (size_t)n * sizeof *g_set);
        g_nset = n;
        g_set_pos = k;
        g_set_on = 1;
        g_set_radio = g_radio_asked = 0;
    } else if (g >= 0) {                            /* an entry of the lists: from its own folder */
        int f = folder_of(g);
        g_f[f].pos = g - g_f[f].first;
        g_scope_kind = -1;
        if (f == g_fcur) { g_want_play = g_f[f].pos; return C_PLAY; }
        g_want_folder = f;
        return C_FOLDER;
    } else if (it.kind) return C_NONE;
    else { g_set[0] = it; g_nset = 1; g_set_pos = 0; g_set_on = 1; g_set_radio = g_radio_asked = 0; }
    g_ext = it;
    return C_EXT;
}
/* Any other track of the set; it has at least three. */
static int set_other(void) {
    g_seed = g_seed * 1103515245u + 12345u;
    return (g_set_pos + 1 + (int)((g_seed >> 16) % (unsigned)(g_nset - 1))) % g_nset;
}
/* What comes after (back: before) what played, when that is no matter of the folders: 1 with it in g_ext, 2 when the
   folder's current entry is next. c: C_NONE it ended, C_NEXT, C_PREV. */
static int ext_step(int c) {
    int was_ext = g_ext_on, was_set = g_set_on, was_radio = g_set_radio;
    if (c != C_PREV)
        while (g_nqueue) {
            char e[8];
            g_ext = g_queue[0];
            queue_drop(0);
            item_entry(&g_ext, e, sizeof e);
            if (!e[0]) continue;                    /* its file or server is gone */
            g_ext_on = g_from_queue = 1;
            return 1;
        }
    int queued = g_from_queue;
    g_from_queue = 0;
    if (g_set_on && queued && c == C_PREV) { g_ext = g_set[g_set_pos]; g_ext_on = 1; return 1; }
    if (g_set_radio && !g_radio && g_set_on) g_set_on = 0;                       /* switched off: back to the list */
    if (g_set_radio && g_radio && (g_set_on || (!was_ext && c != C_PREV) || queued)) {
        if (c != C_PREV && g_set_pos + 1 < g_nset) { g_ext = g_set[++g_set_pos]; g_ext_on = g_set_on = 1; return 1; }
        if (c == C_PREV && g_set_on && g_set_pos > 0) { g_ext = g_set[--g_set_pos]; return g_ext_on = 1; }
        g_set_on = 0;
    } else if (g_set_on) {
        int at = c == C_PREV ? g_set_pos - 1 : g_shuffle && g_nset > 2 ? set_other() : g_set_pos + 1;
        if (at >= 0 && at < g_nset) { g_set_pos = at; g_ext = g_set[at]; g_ext_on = 1; return 1; }
        g_set_on = 0;
    }
    g_ext_on = 0;
    if (was_ext && (c == C_PREV || is_live(g_fcur))) return 2;   /* back to what played before, */
    return was_set && !was_radio ? 2 : 0;                        /* or on in its folder */
}
/* For the overlay's thread: where what plays is, in seconds. */
void player_progress(int *at, int *length) {
    *at = g_seek_ms >= 0 ? (int)(g_seek_ms / 1000) : (int)(g_played / 48000);
    *length = g_dur_s;
}

// ---------------- control ----------------
static int g_ctl = -1;
/* A SoundCloud track as a line of an answer: "name<TAB>artist<TAB>title", the name being the key of its picture. */
static int sc_row(char *out, size_t cap, int k, const char *name) {
    char ar[96], ti[176], so[96];
    sc_parts(name, g_sc_parts[k], ar, sizeof ar, ti, sizeof ti, so, sizeof so);
    int n = snprintf(out, cap, "%s\t%s\t%s", name, ar, ti);
    return n < 0 ? 0 : (size_t)n < cap ? n : (int)cap - 1;
}
/* "groups" and "glist" name a folder first or not: the music folder unless "0 " (SoundCloud) leads. -1: another. */
static int group_folder(const char **p) {
    if (**p < '0' || **p > '9') return g_music;
    char *e;
    long f = strtol(*p, &e, 10);
    *p = e + (*e == ' ');
    return f == 0 || f == g_music ? (int)f : -1;
}
static int do_cmd(const char *c, struct sockaddr_in *from, socklen_t fl) {
    char a[4200];                                   /* eight lines of up to 400 signs; the menu reads 4200 */
    int m = 0;
    /* On foot the radio is silent. The menu opening, or anything that asks for music, switches to the direct output. */
    if (g_on_foot && !g_direct && (!strncmp(c, "direct", 6) || !strncmp(c, "resume", 6) || !strncmp(c, "play ", 5) || !strncmp(c, "goto ", 5) ||
                                    !strncmp(c, "cat ", 4) || !strncmp(c, "next", 4) || !strncmp(c, "prev", 4) || !strncmp(c, "try ", 4) || !strncmp(c, "xplay ", 6))) {
        g_direct = 1;
        g_paused = 0;
        L("direct: on foot, the PS5's own audio output takes over");
    }
    /* asking for an entry ends a pause, wherever the player stands */
    if (!strncmp(c, "play ", 5) || !strncmp(c, "goto ", 5) || !strncmp(c, "cat ", 4) || !strncmp(c, "try ", 4) || !strncmp(c, "xplay ", 6)) g_paused = 0;
    if (!strncmp(c, "xplay ", 6)) {
        int n = 0, k = 0;
        struct item *l = item_list(c + 6, &n, &k);
        return l ? item_play(l, n, k) : C_NONE;
    }
    if (!strncmp(c, "xclear", 6)) { g_nqueue = 0; return C_NONE; }
    if (!strncmp(c, "xdel ", 5)) { int k = atoi(c + 5); if (k >= 0 && k < g_nqueue) queue_drop(k); return C_NONE; }
    if (!strncmp(c, "repeat ", 7)) { g_repeat = !strncmp(c + 7, "on", 2); opts_save(); L("ctl: %s", c); return C_NONE; }
    if (!strncmp(c, "radio ", 6)) {
        g_radio = !strncmp(c + 6, "on", 2);
        opts_save();
        L("ctl: %s", c);
        radio_tick();                               /* for what plays already */
        return C_NONE;
    }
    if (!strncmp(c, "fx ", 3)) {
        char nm[12];
        int v;
        if (sscanf(c + 3, "%11[a-z] %d", nm, &v) == 2 && fx_put(nm, v)) opts_save();
        return C_NONE;
    }
    if (!strncmp(c, "try ", 4)) return dir_entry(atoi(c + 4), g_preview, sizeof g_preview) ? C_PREVIEW : C_NONE;
    if (!strncmp(c, "del ", 4)) {                   /* station N (0 = the first) out of stations.txt; its folder is N + 1 */
        int want = atoi(c + 4), n = 0, gone = 0;
        char line[768], keep[768];
        pthread_mutex_lock(&web_stations_mx);
        FILE *in = fopen(DATA "/stations.txt", "r"), *out = in ? fopen(DATA "/stations.txt.tmp", "w") : NULL;
        while (out && fgets(line, sizeof line, in)) {
            char *name, *genre, *url;
            snprintf(keep, sizeof keep, "%s", line);
            if (web_split_station(line, &name, &genre, &url) && n++ == want) { gone = 1; L("ctl: station %s removed", name); continue; }
            fputs(keep, out);
            if (keep[0] && keep[strlen(keep) - 1] != '\n') fputc('\n', out);
        }
        if (in) fclose(in);
        if (out) fclose(out);
        int fail = !out || !gone || rename(DATA "/stations.txt.tmp", DATA "/stations.txt");
        if (fail) remove(DATA "/stations.txt.tmp");
        pthread_mutex_unlock(&web_stations_mx);
        if (fail) return C_NONE;
        int folder = want + 1, was = g_fcur;
        if (folder < was) g_fcur--;                 /* the playing station moved up one place */
        load_list();
        return folder == was ? C_RELOAD : C_NONE;   /* the playing station itself is gone: whatever stands there now */
    }
    if (!strncmp(c, "seek ", 5)) {                  /* answered at once with where it goes; play() opens it there */
        long cur = g_seek_ms >= 0 ? g_seek_ms : (long)(g_played * 1000 / 48000), t = 0;
        int ok = g_can_seek && seek_target_ms(c + 5, cur, g_dur_s * 1000L, &t), past = ok && t >= g_dur_s * 1000L;
        m = ok ? snprintf(a, sizeof a, "%ld %d", t / 1000, g_dur_s) : snprintf(a, sizeof a, "0 0");
        if (from) sendto(g_ctl, a, (size_t)m, 0, (struct sockaddr *)from, fl);
        if (!ok) return C_NONE;
        if (past) return C_NEXT;
        g_seek_ms = t;
        return C_SEEK;
    }
    if (!strncmp(c, "next", 4)) return C_NEXT;
    if (!strncmp(c, "prev", 4)) return C_PREV;
    if (!strncmp(c, "stop", 4)) return C_STOP;
    if (!strncmp(c, "pause", 5)) { g_paused = 1; L("ctl: pause"); return C_NONE; }
    if (!strncmp(c, "resume", 6)) { g_paused = 0; L("ctl: resume"); return C_NONE; }
    if (!strncmp(c, "rescan", 6)) return C_RELOAD;
    if (!strcmp(c, "pic")) { if (g_pic_entry[0]) set_pic(g_pic_entry); return C_NONE; }   /* the web page stored a picture */
    if (!strncmp(c, "foot ", 5)) { g_foot_pause = !strncmp(c + 5, "pause", 5); opts_save(); L("ctl: %s", c); return C_NONE; }
    if (!strncmp(c, "notify ", 7)) { g_notify = !strncmp(c + 7, "on", 2); opts_save(); L("ctl: %s", c); return C_NONE; }
    if (!strncmp(c, "shuffle ", 8)) { g_shuffle = !strncmp(c + 8, "on", 2); opts_save(); L("ctl: %s", c); return C_NONE; }
    if (!strncmp(c, "fvol ", 5)) { int v = atoi(c + 5); if (v >= 0 && v <= VOL_MAX) { g_foot_vol = v; opts_save(); } return C_NONE; }
    if (!strncmp(c, "vol ", 4)) {                  /* with the blank: "volstep" is another command */
        int v = atoi(c + 4);
        if (v >= 0 && v <= VOL_MAX) { g_volume = v; if (g_ring) put_gain(); opts_save(); }
        return C_NONE;
    }
    if (!strncmp(c, "folder", 6) || !strncmp(c, "cat ", 4)) {
        int k = atoi(c + (c[0] == 'f' ? 6 : 4));
        if (k < 0 || k >= g_nf || !g_f[k].n || (k == g_fcur && !g_ext_on)) return C_NONE;
        g_want_folder = k;
        g_scope_kind = -1;
        return C_FOLDER;
    }
    if (!strncmp(c, "goto fav ", 9)) {              /* favourite N: next, prev and shuffle stay in the favourites */
        int i = atoi(c + 9);
        return i >= 0 && i < g_nfavlist ? fav_goto(i) : C_NONE;
    }
    if (!strncmp(c, "goto ", 5)) {                  /* "goto F N [K name]": entry N of folder F, a group as play scope */
        int f = -1, k = -1, at = 0, kind = -1;
        size_t kl = 0;
        if (sscanf(c + 5, "%d %d %n", &f, &k, &at) < 2 || f < 0 || f >= g_nf || k < 0 || k >= g_f[f].n) return C_NONE;
        if (at && (f == g_music || !f)) kind = kind_of(c + 5 + at, &kl);
        if (!f && kind != 5) kind = -1;             /* SoundCloud has groups by source only */
        g_scope_kind = kind;
        if (kind >= 0) snprintf(g_scope_name, sizeof g_scope_name, "%s", c + 5 + at + kl + (c[5 + at + kl] == ' '));
        if (f == g_fcur && !is_live(f)) hist_push(g_f[f].pos);
        g_f[f].pos = k;
        if (f == g_fcur) { g_want_play = k; return C_PLAY; }
        g_want_folder = f;
        return C_FOLDER;
    }
    if (!strncmp(c, "play ", 5)) {                  /* an entry of the current folder */
        int k = atoi(c + 5);
        if (k < 0 || k >= g_f[g_fcur].n) return C_NONE;
        g_want_play = k;
        return C_PLAY;
    }
    if (!strncmp(c, "build", 5))                    /* the kind of build and the version, for a new start (instance.h) */
        m = snprintf(a, sizeof a, "%s %s", RADIO_BUILD, RADIO_VERSION);
    else if (!strncmp(c, "status", 6))
        m = snprintf(a, sizeof a, "%s %d/%d vol %d %s", g_paused ? "paused" : "playing", now_in(now_folder()) + 1, g_f[now_folder()].n, g_volume, g_title);
    else if (!strncmp(c, "time", 4))                /* seconds played, length, 1 while somebody hears it, offline, in the favourites */
        m = snprintf(a, sizeof a, "%d %d %d %d %d", g_seek_ms >= 0 ? (int)(g_seek_ms / 1000) : (int)(g_played / 48000), g_dur_s,
                     !g_paused && (g_heard == 1 || g_room || (g_direct && g_on_foot && !g_game_paused)), g_offline, g_in_favs && !g_ext_on);
    else if (!strncmp(c, "sfind ", 6)) {            /* a search or a link */
        const char *q = c + 6 + strspn(c + 6, " ");
        if (*q && job_start(0, q)) { g_find_state = 1; g_nfound = 0; }
        m = snprintf(a, sizeof a, "ok");
    } else if (!strncmp(c, "xopts", 5))
        m = snprintf(a, sizeof a, "%d %d %d %d %d %d %d %d", g_repeat, g_radio, g_bass, g_speed, g_reverb, g_fade, g_nqueue, g_ext_on);
    else if (!strncmp(c, "xnow", 4))                /* 1 when it plays from beside the folders, its name, artist, title */
        m = snprintf(a, sizeof a, "%d\t%s\t%s\t%s", g_ext_on, g_ext.name, g_ext.artist, g_ext.title);
    else if (!strncmp(c, "xlist ", 6)) {
        int n = 0, first = 0, mine = -1;
        const struct item *l = item_list(c + 6, &n, &first);
        if (first < 0 || first > n) first = first < 0 ? 0 : n;
        for (int i = 0; l && l != g_queue && i < n && mine < 0; i++) if (l[i].kind == g_now.kind && g_now.key[0] && !strcmp(l[i].key, g_now.key)) mine = i;
        if (l) m = snprintf(a, sizeof a, "%d %d %d", n, mine, l == g_found ? g_find_state : 0);
        for (int i = first; l && i < n && i < first + 8 && m < (int)sizeof a - 560; i++) {   /* a row: 555 bytes at most */
            int g = item_index(&l[i]);
            m += snprintf(a + m, sizeof a - (size_t)m, "\n%s\t%s\t%s\t%d\t%d\t%d", l[i].name, l[i].artist, l[i].title, l[i].kind, l[i].secs, g >= 0 && g_fav_of[g] >= 0);
        }
    } else if (!strncmp(c, "xadd ", 5)) {           /* into the queue; a station would never end */
        int n = 0, k = -1, f = -1;
        const struct item *l = item_list(c + 5, &n, &k);
        struct item it = { 0 };
        if (l && k >= 0 && k < n) it = l[k];
        else if (!l && sscanf(c + 5, "%d %d", &f, &k) == 2 && f >= 0 && f < g_nf && k >= 0 && k < g_f[f].n) item_of(&it, g_f[f].first + k);
        int ok = it.key[0] && it.kind != 1 && g_nqueue < QUEUE_MAX;
        if (ok) g_queue[g_nqueue++] = it;
        m = snprintf(a, sizeof a, "%d", ok ? g_nqueue : -1);
    } else if (!strncmp(c, "xfav ", 5)) {
        int n = 0, k = -1;
        const struct item *l = item_list(c + 5, &n, &k);
        if (!strncmp(c + 5, "now", 3)) { l = &g_now; n = 1; k = 0; }
        int r = l && k >= 0 && k < n && l[k].key[0] ? item_fav(&l[k]) : -2;
        m = snprintf(a, sizeof a, "%s", r == 1 ? "1" : r == 0 ? "0" : r == -1 ? "full" : "?");
    }
    else if (!strncmp(c, "favs ", 5)) {            /* "favs N": "<favourites> <the playing one or -1>", then 8 rows from N */
        int first = atoi(c + 5), g0 = now_index();
        if (first < 0 || first > g_nfavlist) first = first < 0 ? 0 : g_nfavlist;
        m = snprintf(a, sizeof a, "%d %d", g_nfavlist, g0 >= 0 ? fav_pos(g0) : -1);
        for (int i = first; i < g_nfavlist && i < first + 8 && m < (int)sizeof a - 560; i++) {   /* a row is at most 555 bytes */
            char nm[128], sub[128], src[16], pic[256];
            int g = g_favlist[i], f = folder_of(g);
            fav_fields(g, nm, sub, sizeof nm, src, sizeof src, pic, sizeof pic);
            m += snprintf(a + m, sizeof a - (size_t)m, "\n%d\t%s\t%s\t%s\t%s\t%d\t%d", entry_kind(g), nm, sub, src, pic, f, g - g_f[f].first);
        }
    } else if (!strncmp(c, "fav ", 4)) {            /* "fav F N [K name]" or "fav fav N": answers 1 added, 0 removed, full */
        int f = -1, k = -1, g = -1, r;
        if (!strncmp(c + 4, "fav ", 4)) { k = atoi(c + 8); if (k >= 0 && k < g_nfavlist) g = g_favlist[k]; }
        else if (sscanf(c + 4, "%d %d", &f, &k) == 2 && f >= 0 && f < g_nf && k >= 0 && k < g_f[f].n) g = g_f[f].first + k;
        r = g >= 0 ? fav_toggle(g) : -2;
        m = snprintf(a, sizeof a, "%s", r == 1 ? "1" : r == 0 ? "0" : r == -1 ? "full" : "?");
    }
    else if (!strncmp(c, "opts", 4)) m = snprintf(a, sizeof a, "%s %d %d %d", g_foot_pause ? "pause" : "play", g_notify, g_foot_vol, g_shuffle);
    else if (!strncmp(c, "find ", 5)) {            /* "find <offset> <country or -> <tag>": the tag may be missing or hold blanks */
        char cc[4] = "";
        const char *p = strchr(c + 5, ' '), *tag = p ? strchr(p + 1, ' ') : NULL;
        if (p && p[1] != '-') snprintf(cc, sizeof cc, "%.*s", (int)strcspn(p + 1, " ") > 2 ? 2 : (int)strcspn(p + 1, " "), p + 1);
        dir_find(tag ? tag + 1 : "", cc, atoi(c + 5));
        m = snprintf(a, sizeof a, "ok");
    } else if (!strncmp(c, "found", 5)) m = dir_found(a, sizeof a);
    else if (!strncmp(c, "counts", 6)) m = dir_counts(a, sizeof a);
    else if (!strncmp(c, "added", 5)) m = dir_added(a, sizeof a);
    else if (!strncmp(c, "add ", 4)) { dir_add(atoi(c + 4)); m = snprintf(a, sizeof a, "ok"); }
    else if (!strncmp(c, "volstep ", 8)) {         /* on foot the direct output's own volume, else the radio's */
        int foot = g_on_foot && !g_room, *v = foot ? &g_foot_vol : &g_volume, d = atoi(c + 8);
        *v = *v + d < 0 ? 0 : *v + d > VOL_MAX ? VOL_MAX : *v + d;
        if (d) { if (!foot && g_ring) put_gain(); opts_save(); }
        m = snprintf(a, sizeof a, "%d %d", foot, *v);
    } else if (!strncmp(c, "list ", 5)) {
        int f = -1, first = 0;
        if (sscanf(c + 5, "%d %d", &f, &first) >= 1 && f >= 0 && f < g_nf) {
            if (first < 0 || first > g_f[f].n) first = first < 0 ? 0 : g_f[f].n;   /* first + 8 below must not overflow */
            m = snprintf(a, sizeof a, "%d %d", g_f[f].n, now_in(f));
            for (int k = first; k < g_f[f].n && k < first + 8 && m < (int)sizeof a - 540; k++) {   /* a row: 532 bytes at most */
                char nm[256];
                const char *e = g_tracks[g_f[f].first + k], *dir = f == g_music ? g_mm[k].folder : "";
                name_of(e, nm, sizeof nm);
                if (!f) { a[m++] = '\n'; m += sc_row(a + m, sizeof a - (size_t)m, k, nm); }
                else if (f != g_music) m += snprintf(a + m, sizeof a - (size_t)m, "\n%s", nm);
                else m += snprintf(a + m, sizeof a - (size_t)m, "\n%s\t%s%s%s", nm, dir, dir[0] ? " - " : "", source_of(k));   /* a music entry: folder and source after a tab */
                m = fav_mark(a, m, sizeof a, g_f[f].first + k);   /* the last field: 1 for a favourite */
            }
        }
    } else if (!strncmp(c, "groups ", 7)) {          /* "groups [F] K N": F the music folder, or 0 for SoundCloud by source */
        size_t kl = 0;
        const char *p = c + 7;
        int f = group_folder(&p), kind = f >= 0 ? kind_of(p, &kl) : -1, first = atoi(p + kl), ng = 0, mine = -1, n = f >= 0 ? g_f[f].n : 0;
        if (!f && kind != 5) kind = -1;
        const int *o = kind >= 0 ? order(f, kind) : NULL;
        if (first < 0 || first > n) first = first < 0 ? 0 : n;
        char line[4200] = "";
        int l = 0, now = f >= 0 ? now_in(f) : -1;
        for (int i = 0; o && i < n;) {             /* runs of one value in the sorted folder */
            int j = i;
            while (j < n && !strcasecmp(mkey(f, o[j], kind), mkey(f, o[i], kind))) j++;
            if (!mkey(f, o[i], kind)[0]) { i = j; continue; }
            for (int k = i; k < j && now >= 0; k++) if (o[k] == now) mine = ng;
            if (ng >= first && ng < first + 8 && l < (int)sizeof line - 400) {
                char nm[256];
                name_of(g_tracks[g_f[f].first + o[i]], nm, sizeof nm);
                l += snprintf(line + l, sizeof line - (size_t)l, "\n%s\t%d\t%s", mkey(f, o[i], kind), j - i, nm);
            }
            ng++;
            i = j;
        }
        if (o) m = snprintf(a, sizeof a, "%d %d%s", ng, mine, line);
    } else if (!strncmp(c, "glist ", 6)) {           /* "glist [F] K N name" */
        size_t kl = 0;
        const char *p = c + 6;
        int f = group_folder(&p), kind = f >= 0 ? kind_of(p, &kl) : -1, first = 0, at = 0;
        if (!f && kind != 5) kind = -1;
        if (kind >= 0 && sscanf(p + kl, " %d %n", &first, &at) == 1 && at) {
            int n = group_members(f, kind, p + kl + at, g_scope), mine = -1, now = now_in(f);
            for (int i = 0; i < n && now >= 0; i++) if (g_scope[i] == now) mine = i;
            m = snprintf(a, sizeof a, "%d %d", n, mine);
            if (first < 0 || first > n) first = first < 0 ? 0 : n;
            for (int i = first; i < n && i < first + 8 && m < (int)sizeof a - 550; i++) {   /* a row: 538 bytes at most */
                char nm[256];
                name_of(g_tracks[g_f[f].first + g_scope[i]], nm, sizeof nm);
                m += snprintf(a + m, sizeof a - (size_t)m, "\n%d", g_scope[i]);
                if (!f) { a[m++] = '\t'; m += sc_row(a + m, sizeof a - (size_t)m, g_scope[i], nm); }
                else {
                    const char *dir = g_mm[g_scope[i]].folder;
                    m += snprintf(a + m, sizeof a - (size_t)m, "\t%s\t%s%s%s", nm, dir, dir[0] ? " - " : "", source_of(g_scope[i]));
                }
                m = fav_mark(a, m, sizeof a, g_f[f].first + g_scope[i]);   /* the last field: 1 for a favourite */
            }
        }
    }
    else if (!strncmp(c, "cats", 4)) {
        /* "cats [N]": the folder that plays and how many there are, then their names from folder N on, as many as fit */
        int from_k = atoi(c + 4);
        m = snprintf(a, sizeof a, "%d %d", now_folder(), g_music);
        for (int k = from_k > 0 ? from_k : 0; k < g_music && m < (int)sizeof a - 80; k++) {   /* a station's line: its name, 1 when a favourite */
            m += snprintf(a + m, sizeof a - (size_t)m, "\n%s", g_f[k].name);
            if (k) m = fav_mark(a, m, sizeof a, g_f[k].first);
        }
    } else if (!strncmp(c, "music", 5)) {             /* where the MP3 files are: the folder's number, how many, how many local */
        m = snprintf(a, sizeof a, "%d %d %d %d", g_music, g_f[g_music].n, g_nlocal[0], g_nlocal[1]);
    }
    if (m > 0 && from) sendto(g_ctl, a, (size_t)m, 0, (struct sockaddr *)from, fl);
    return C_NONE;
}
static int poll_cmd(void) {
    char c[512];
    struct sockaddr_in from;
    socklen_t fl = sizeof from;
    ssize_t n;
    int r = C_NONE;
#ifdef _WIN32
    if (pc_off) return C_STOP;
#endif
    if (dir_changed()) load_list();           /* a station added from the menu: the list again, what plays goes on */
    jobs_tick();
    if (g_pic_new) { g_pic_new = 0; if (g_pic_entry[0]) set_pic(g_pic_entry); }
    if (g_pad_event) {                            /* a button in the radio wheel */
        int ev = g_pad_event;
        g_pad_event = 0;
        if (ev == PAD_PAUSE) { g_paused = !g_paused; L("pad: %s", g_paused ? "pause" : "resume"); return C_NONE; }
        if (ev == PAD_NEXT) { L("pad: next"); return C_NEXT; }
        if ((ev == PAD_VOL_DOWN || ev == PAD_VOL_UP) && !g_room) {     /* in the wheel: the volume in the vehicle */
            int v = g_volume + (ev == PAD_VOL_UP ? VOL_STEP : -VOL_STEP);
            g_volume = v < 0 ? 0 : v > VOL_MAX ? VOL_MAX : v;
            put_gain();
            opts_save();
            L("pad: volume %d", g_volume);
            return C_NONE;
        }
        if (ev == PAD_PREV) { L("pad: previous"); return C_PREV; }
        if (next_source()) { L("pad: source %s", g_want_src[0] ? g_want_src : g_f[g_want_folder].name); return C_FOLDER; }   /* R3 */
    }
    while (r == C_NONE && g_ctl >= 0 && (n = recvfrom(g_ctl, c, sizeof c - 1, MSG_DONTWAIT, (struct sockaddr *)&from, &fl)) > 0) {
        c[n] = 0;
        c[strcspn(c, "\r\n")] = 0;
        r = do_cmd(c, &from, fl);
        if (r != C_NONE) L("ctl: %s", c);
    }
    return r;
}

/* Waits, and on the PC only until the menu asks: it asks some ten things for each key pressed, one after the other. */
static void nap(int us) {
#ifdef _WIN32
    struct pollfd p = { .fd = g_ctl, .events = POLLIN };
    if (g_ctl >= 0) { poll(&p, 1, us / 1000); return; }
#endif
    usleep((useconds_t)us);
}

// ---------------- playing one entry ----------------
/* Sends what is in out[0..k) once the game has room. Returns a command, or C_NONE. A live stream that nobody
   hears is not held back: its audio is dropped so it stays live; a track waits. */
static int deliver(const int16_t *out, int k, int live) {
    double full_since = 0;
    for (;;) {
        int c = poll_cmd();
        if (c) return c;
        long q = ri_fill();                       /* also while paused: it reads the pad and the game's state */
        if (g_direct && g_on_foot && !g_room && !g_paused && !g_game_paused) {   /* on foot and asked for: straight to the PS5's audio output */
            int r = foot_audio_ready(g_pid);
            if (r < 0) { g_direct = 0; continue; }
            long oq = r ? foot_audio_fill() : -1;
            if (oq >= 0 && oq < OUT_HIGH) {
                static int16_t loud[PKT * 2];         /* the game applies the volume for the radio; here it is ours to do */
                for (int j = 0; j < k * 2; j++) loud[j] = (int16_t)(out[j] * (g_foot_vol > 100 ? 100 : g_foot_vol) / 100);
                foot_audio_write(loud, (uint32_t)k);
                g_played += k * (live ? 1.0 : g_speed / 100.0);
                return C_NONE;
            }
            usleep(oq < 0 ? 20000 : 4000);
            continue;
        }
        if (g_paused || (g_on_foot && !g_room && !live && (g_foot_pause || g_direct))) q = RI_HIGH;   /* a track waits; a station's audio is dropped below */
        if (q >= 0 && q < RI_HIGH) { ri_write(out, (uint32_t)k); g_played += k * (live ? 1.0 : g_speed / 100.0); return C_NONE; }
        if (live) {                               /* no ring, paused, or the station is not heard */
            if (full_since == 0) full_since = now_s();
            if (now_s() - full_since > 0.08) return C_NONE;   /* about one packet's time: drop it and read on */
        }
        nap(q < 0 ? 50000 : 8000);
    }
}

/* One packet through the effects and out. */
static int send_packet(float *f, int live) {
    static int16_t out[PKT * 2];
    int v = g_direct && g_on_foot && !g_room ? g_foot_vol : g_volume;
    struct fx_set s = { g_bass, g_reverb, v > 100 ? (float)v / 100 : 1 };
    fx_run(f, PKT, &s);
    for (int j = 0; j < PKT * 2; j++) out[j] = (int16_t)(f[j] > 32767 ? 32767 : f[j] < -32768 ? -32768 : f[j]);
    return deliver(out, PKT, live);
}

/* The end of a track, kept while the next one opens and faded out under its first seconds. */
static struct { as_stream *s; struct resampler rs; unsigned ch; int over, k; float rest[PKT * 2]; } g_tail;   /* rest: k frames that were ready already */
static void tail_close(void) {
    if (!g_tail.s) return;
    as_close(g_tail.s);
    resampler_close(&g_tail.rs);
    memset(&g_tail, 0, sizeof g_tail);
}
/* Up to n frames of it. 0 when it has none right now; it is closed once it ended. */
static int tail_read(float *f, int n) {
    static int16_t in[CHUNK * 8];
    int k = g_tail.s ? g_tail.k : 0;                 /* fewer than a packet, and n is one */
    if (k) memcpy(f, g_tail.rest, (size_t)k * 2 * sizeof *f);
    g_tail.k = 0;
    while (g_tail.s && k < n) {
        int got = (int)resampler_read(&g_tail.rs, f + 2 * k, (size_t)(n - k));
        k += got;
        if (got) continue;
        if (g_tail.over) { tail_close(); break; }
        long r = as_read(g_tail.s, in, CHUNK);
        if (r == AS_WAIT) break;
        if (r > 0) resampler_write(&g_tail.rs, in, (size_t)r, g_tail.ch); else { resampler_finish(&g_tail.rs); g_tail.over = 1; }
    }
    return k;
}

/* Opening an address takes up to a minute (playlist, SoundCloud, TLS, the first audio). A thread of its own does it,
   so that the main thread answers commands, reads the pad and follows the game meanwhile. */
struct opening {
    pthread_mutex_t mx;
    int done, gone;                     /* done: the thread is through; gone: nobody waits for it any more */
    char url[2100], why[200];
    as_stream *s;
    unsigned rate, ch;
    int probe, probed, offline;         /* after a failure: ask the internet once */
    int seek;                           /* open `from` at start_ms instead of url; at_ms: where it starts */
    as_origin from;
    long start_ms, at_ms;
};
static void *open_thread(void *arg) {
    struct opening *o = arg;
    as_stream *s = o->seek ? as_open_at(&o->from, o->start_ms, &o->rate, &o->ch, &o->at_ms) : as_open(o->url, &o->rate, &o->ch);
    if (!s) {
        snprintf(o->why, sizeof o->why, "%s", as_error());
        if (o->probe) {
            char b[600];
            o->offline = http_get("https://1.1.1.1/cdn-cgi/trace", b, sizeof b) != 200;
            o->probed = 1;
        }
    }
    pthread_mutex_lock(&o->mx);
    o->s = s;
    o->done = 1;
    int gone = o->gone;
    pthread_mutex_unlock(&o->mx);
    if (gone) { as_close(s); pthread_mutex_destroy(&o->mx); free(o); }
    return NULL;
}
/* Opens url, or with `from` that stream at start_ms. */
static struct opening *open_start(const char *url, int probe, const as_origin *from, long start_ms) {
    struct opening *o = calloc(1, sizeof *o);
    pthread_t t;
    if (!o) return NULL;
    snprintf(o->url, sizeof o->url, "%s", url);
    o->probe = probe;
    if (from) { o->seek = 1; o->from = *from; o->start_ms = start_ms; }
    pthread_mutex_init(&o->mx, NULL);
    if (pthread_create(&t, NULL, open_thread, o)) open_thread(o);   /* no thread: open here, waiting */
    else pthread_detach(t);
    return o;
}
static int open_done(struct opening *o) {
    pthread_mutex_lock(&o->mx);
    int done = o->done;
    pthread_mutex_unlock(&o->mx);
    return done;
}
/* Nobody waits for o any more: what it opened is closed, now or by its thread when it is through. */
static void open_drop(struct opening *o) {
    pthread_mutex_lock(&o->mx);
    int done = o->done;
    o->gone = !done;
    pthread_mutex_unlock(&o->mx);
    if (done) { as_close(o->s); pthread_mutex_destroy(&o->mx); free(o); }
}
/* The stream once it is open; NULL when it failed (o->why says why; the caller frees o) or when a command came
   first (in *cmd; the thread then closes what it opens and frees o). */
static as_stream *open_wait(struct opening *o, unsigned *rate, unsigned *ch, int *cmd) {
    for (; o;) {
        if (open_done(o)) { *rate = o->rate; *ch = o->ch; pthread_mutex_destroy(&o->mx); return o->s; }
        static float f[PKT * 2];
        int n = tail_read(f, PKT);              /* the track before plays on meanwhile */
        memset(f + 2 * n, 0, (size_t)(PKT - n) * 2 * sizeof *f);
        int c = n ? send_packet(f, 0) : poll_cmd();
        if (c && c != C_SEEK) {
            open_drop(o);
            *cmd = c;
            return NULL;
        }
        if (n) continue;
        ri_fill();                              /* the pad and the game's state, as while playing */
        usleep(20000);
    }
    return NULL;
}

/* The loudness of a SoundCloud track for the web page and the menu, beside the playing: nothing waits for it. */
struct wave { char page[400], name[256]; unsigned nr; };
static volatile unsigned g_wave_nr;             /* counts the tracks: one skipped over needs none any more */
static void *wave_thread(void *arg) {
    static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
    struct wave *w = arg;
    pthread_mutex_lock(&mx);
    int want = w->nr == g_wave_nr;
#ifdef _WIN32
    if (pc_off) want = 0;
#endif
    if (want && sc_art_large(DATA, w->page, w->name)) g_pic_new = 1;   /* the lists' small picture is not enough for the wheel */
    if (want && !sc_wave(DATA, w->page, w->name)) L("soundcloud: no waveform for %s", w->name);
    pthread_mutex_unlock(&mx);
    free(w);
    return NULL;
}
static void wave_start(const char *page, const char *name) {
    pthread_t t;
    struct wave *w = sc_is_soundcloud(page) ? malloc(sizeof *w) : NULL;
    if (!w) return;
    w->nr = ++g_wave_nr;
    snprintf(w->page, sizeof w->page, "%s", page);
    snprintf(w->name, sizeof w->name, "%s", name);
    if (pthread_create(&t, NULL, wave_thread, w)) free(w); else pthread_detach(t);
}

/* The rate the resampler is told, so that the entry plays at `speed` percent. */
static unsigned rate_at(unsigned rate, int speed) {
    unsigned r = rate * (unsigned)speed / 100;
    return speed == 100 ? rate : r < 8000 ? 8000 : r > 192000 ? 192000 : r;
}
static int play(const char *entry, int live) {
    unsigned rate = 0, ch = 0;
    char name[256];
    name_of(entry, name, sizeof name);
    snprintf(g_title, sizeof g_title, "%s", name);
    g_pic_new = 0;
    set_pic(name);
    wheel_label(g_label, sizeof g_label, wheel_src_name(), live ? "" : name);
    put_label();
    wave_start(url_of(entry), name);
    const char *key = strstr(url_of(entry), "api_key=");   /* a sign-in token stays out of the log */
    L("open %.*s", key ? (int)(key - url_of(entry)) : (int)strlen(url_of(entry)), url_of(entry));
    g_played = 0;
    g_dur_s = 0;
    int listed_s = secs_of(entry), cmd = C_NONE;   /* a command below may reload the list: entry is not read after it */
    static int fails;
    static double asked;
    /* is it this address, or the internet? After a second failure in a row, one plain request tells */
    g_can_seek = 0;
    g_seek_ms = -1;
    g_opening = 1;
    struct opening *o = open_start(url_of(entry), fails >= 1 && now_s() - asked > 60, NULL, 0);
    as_stream *s = open_wait(o, &rate, &ch, &cmd);
    g_opening = 0;
    g_open_failed = !s && !cmd;
    if (cmd) return cmd;
    if (!s) {
        L("cannot open: %s", o ? o->why : "out of memory");
        tail_close();
        if (++fails >= 2 && o && o->probed) {
            asked = now_s();
            g_offline = o->offline;
            if (g_offline) L("net: no internet access (the probe got no answer)");
            fails = 0;
        }
        free(o);
        for (int i = 0; i < 30; i++) { int c = poll_cmd(); if (c) return c; usleep(100000); }   /* not a busy loop on a dead address */
        return C_NONE;
    }
    free(o);
    struct resampler rs, rs2;
    int speed = live ? 100 : g_speed;
    if (resampler_open(&rs, rate_at(rate, speed))) { L("cannot resample %u Hz", rate); as_close(s); return C_NONE; }
    g_dur_s = live ? 0 : (int)(as_length_ms(s) / 1000);
    if (!live && !g_dur_s) g_dur_s = listed_s;   /* a server's stream that sends no length: the length it listed */
    L("playing %s (%u Hz, %u ch, %d s)", name, rate, ch, g_dur_s);
    g_offline = 0;
    g_note_pending = 1;
    recent_add();
    static int16_t in[CHUNK * 8];
    static float outf[PKT * 2], under[PKT * 2];
    int fade = g_tail.s ? g_fade * 48000 : 0, faded = 0;   /* the track before goes under this one */
    char shown[256] = "";
    int k = 0, end = 0;
    as_origin from;
    struct opening *seek = NULL;            /* the stream opened anew at g_seek_ms; this one plays until it is ready */
    long seek_asked = -1;
    g_can_seek = !live && g_dur_s > 0 && as_origin_of(s, &from);
    if (!fade) tail_close();                /* switched off meanwhile */
    if (!g_tail.s) ri_flush();
    g_played = 0;
    while (!end && !cmd) {
        if (!live && speed != g_speed) {        /* slower or faster from here on; the pitch goes with it */
            if (!resampler_open(&rs2, rate_at(rate, g_speed))) { resampler_close(&rs); rs = rs2; }
            speed = g_speed;
        }
        if (cmd == C_NONE && g_seek_ms >= 0 && !seek) {
            seek_asked = g_seek_ms;
            seek = open_start("", 0, &from, seek_asked);
        }
        if (seek && open_done(seek)) {      /* ready: the old stream, the resampler's and the game's queued audio go */
            as_stream *n = seek->s;
            unsigned nrate = seek->rate, nch = seek->ch;
            long at = seek->at_ms;
            if (!n) L("seek to %ld s: %s", seek_asked / 1000, seek->why);
            pthread_mutex_destroy(&seek->mx);
            free(seek);
            seek = NULL;
            if (n && g_seek_ms != seek_asked) { as_close(n); n = NULL; }   /* another press came meanwhile: that one */
            if (n && !resampler_open(&rs2, rate_at(nrate, speed))) {
                as_close(s);
                tail_close();
                s = n;
                ch = nch;
                rate = nrate;
                resampler_close(&rs);
                rs = rs2;
                k = 0;
                ri_flush();
                g_played = at * 48.0;
                L("seek: %ld s", at / 1000);
            } else if (n) { L("cannot resample %u Hz", nrate); as_close(n); }
            if (g_seek_ms == seek_asked) g_seek_ms = -1;
        }
        long got = as_read(s, in, CHUNK);
        if (got == AS_WAIT || (got == 0 && seek)) { if (!(cmd = poll_cmd())) { ri_fill(); if (got == 0) usleep(20000); } }
        else if (got > 0) resampler_write(&rs, in, (size_t)got, ch); else { resampler_finish(&rs); end = 1; }
        for (int n; !cmd && (n = (int)resampler_read(&rs, outf + 2 * k, PKT - k)) > 0;) {
            if ((k += n) < PKT) continue;
            if (faded < fade) {                   /* equal power: as loud in the middle as at both ends */
                int n2 = tail_read(under, PKT);
                float a = (float)faded / (float)fade * 1.5707963f, in_g = sinf(a), out_g = cosf(a);
                for (int j = 0; j < PKT * 2; j++) outf[j] = outf[j] * in_g + (j < n2 * 2 ? under[j] * out_g : 0);
                if ((faded += PKT) >= fade) tail_close();
            }
            cmd = send_packet(outf, live);
            k = 0;
        }
        /* near its end, with time for the next one to open: it goes on as the tail of that one */
        if (!cmd && !end && !live && !seek && g_seek_ms < 0 && g_fade && !g_repeat && g_dur_s > 4 * g_fade + 20 && !g_tail.s &&
            g_played / 48000 > g_dur_s - g_fade - 4) {
            g_tail.s = s;
            g_tail.rs = rs;
            g_tail.ch = ch;
            memcpy(g_tail.rest, outf, (size_t)(g_tail.k = k) * 2 * sizeof *outf);
            g_can_seek = 0;
            return C_NONE;
        }
        if (cmd == C_SEEK) cmd = C_NONE;    /* g_seek_ms holds where to: opened at the top of the loop */
        if (live) {                               /* a station: the song its stream names */
            const char *t = as_title(s);
            if (t && t[0] && strcmp(t, shown)) {
                snprintf(shown, sizeof shown, "%s", t);
                snprintf(g_title, sizeof g_title, "%s", strcmp(t, name) ? t : name);
                wheel_label(g_label, sizeof g_label, wheel_src_name(), strcmp(t, name) ? t : "");
                put_label();
                g_note_pending = 1;
            }
        }
    }
    if (seek) open_drop(seek);
    g_can_seek = 0;
    g_seek_ms = -1;
    resampler_close(&rs);
    as_close(s);
    return cmd;                                   /* C_NONE: it ended by itself */
}

/* For the web page: a picture from an address into <data>/icons/<name> (a station's, music 0) or <data>/mcovers/<name>
   (a music entry's, music 1), what the menu and the wheel show for it. Only PNG and JPEG, at most 600 KB; pic_store
   makes a large one smaller and removes the file of the other ending. Returns 0 when it is stored. */
static int fetch_pic(int music, const char *entry, const char *url) {
    enum { ICON_MAX = 600 * 1024 };
    size_t len = 0;
    void *keep = NULL;
    char base[400], name[160], *buf;
    if (!entry[0] || strlen(entry) > 120 || entry[0] == '.') return -1;
    file_name(name, sizeof name, entry);
    if (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) return -1;
    if (!(buf = malloc(ICON_MAX))) return -1;       /* one per call: the web thread and the directory call this */
    long st = http_fetch(&keep, url, buf, ICON_MAX, &len);
    http_keep_close(&keep);
    const unsigned char *b = (const unsigned char *)buf;
    int png = len > 8 && !memcmp(b, "\x89PNG", 4), jpg = len > 3 && b[0] == 0xFF && b[1] == 0xD8, rc = -1;
    if (st != 200 || (!png && !jpg)) L("picture for %s: not stored (status %ld, %zu bytes, %s)", name, st, len, png || jpg ? "ok" : "neither PNG nor JPEG");
    else {
        snprintf(base, sizeof base, DATA "/%s/%s", music ? "mcovers" : "icons", name);
        if (pic_store(base, b, len)) {
            char path[420];
            snprintf(path, sizeof path, "%s.jpg", base);
            chmod(path, 0644);                      /* the system UI reads it for its messages; one of the two is there */
            snprintf(path, sizeof path, "%s.png", base);
            chmod(path, 0644);
            L("picture for %s: %zu bytes stored", name, len);
            rc = 0;
        } else L("picture for %s: not stored (not readable or too large)", name);
    }
    free(buf);
    return rc;
}
static int fetch_icon(const char *station, const char *url) { return fetch_pic(0, station, url); }
/* For the web page: an address of gtaradio.net it cannot read itself (web.c, /api/gtaradio). */
static long web_get(const char *url, char *out, size_t cap, size_t *len) {
    void *keep = NULL;
    long st = http_fetch(&keep, url, out, cap, len);
    http_keep_close(&keep);
    return st;
}

/* For the web page: does this address play? Opens it beside what is playing and closes it again. */
static int check_station(const char *url, char *why, size_t cap) {
    unsigned rate = 0, ch = 0;
    as_stream *s = as_open(url, &rate, &ch);
    if (!s) { snprintf(why, cap, "%s", as_error()); L("check %s: %s", url, why); return -1; }
    as_close(s);
    return 0;
}

/* What plays now is what the next start begins with. */
static void remember(void) {
    char name[256];
    if (g_ext_on) return;
    name_of(g_tracks[cur_index()], name, sizeof name);
    if (is_live(g_fcur)) name[0] = 0;               /* a station is its folder */
    if (!strcmp(g_f[g_fcur].name, g_last_folder) && !strcmp(name, g_last_track)) return;
    snprintf(g_last_folder, sizeof g_last_folder, "%s", g_f[g_fcur].name);
    snprintf(g_last_track, sizeof g_last_track, "%s", name);
    opts_save();
}

/* For the web page's network browser: one operation, its lines of input in `body`, JSON out. */
static int net_op(const char *op, char *body, char *out, size_t cap) {
    char *f[5] = { "", "", "", "", "" };
    int n = 0;
    for (char *p = body; p && n < 5; n++) {
        char *nl = strchr(p, '\n');
        f[n] = p;
        if (nl) { *nl = 0; if (nl > p && nl[-1] == '\r') nl[-1] = 0; }
        p = nl ? nl + 1 : NULL;
    }
    if (!strcmp(op, "hosts")) return netfs_hosts(out, cap);
    if (!strcmp(op, "shares")) return netfs_shares(f[0], f[1], f[2], out, cap);
    if (!strcmp(op, "dirs")) return netfs_dirs(f[0], f[1], f[2], f[3], f[4], out, cap);
    if (!strcmp(op, "sources")) return netfs_sources(out, cap);
    if (!strcmp(op, "add")) return netfs_add(f[0], f[1], f[2], f[3], out, cap);   /* address, user, password, name */
    if (!strcmp(op, "del")) return netfs_del_named(atoi(f[0]), f[1], out, cap);
    if (!strcmp(op, "scan")) return netfs_scan(out, cap);
    if (!strcmp(op, "progress")) return netfs_progress(out, cap);
    if (!strcmp(op, "jf_find")) return jf_find(out, cap);
    if (!strcmp(op, "jf_login")) return jf_login(f[0], f[1], f[2], out, cap);   /* server, user, password */
    if (!strcmp(op, "jf_qc_start")) return jf_qc_start(f[0], out, cap);         /* server */
    if (!strcmp(op, "jf_qc_poll")) return jf_qc_poll(f[0], f[1], out, cap);     /* server, secret */
    if (!strcmp(op, "dlna_find")) return dlna_find(out, cap);
    if (!strcmp(op, "dlna_dirs")) return dlna_dirs(f[0], f[1], out, cap);       /* control address, object id */
    return -snprintf(out, cap, "{\"error\":\"unknown operation\"}");
}

static volatile int g_syncing;
static void *sync_thread(void *arg) {
    (void)arg;
    g_syncing = 1;
    int n = sc_sync(DATA);
    g_syncing = 0;
    L("soundcloud: %d tracks listed", n);
    return NULL;
}
/* 1 while the directory's preload must wait: a title is being opened, the SoundCloud list or the network sources are
   being read, or there is no internet. */
static int dir_hold(void) {
    char p[8192];
    return g_opening || g_syncing || g_offline || (netfs_progress(p, sizeof p) > 0 && strstr(p, "\"running\":true"));
}

/* The PS5's plain text notice, as other payloads show it when they load. */
int sceKernelSendNotificationRequest(int device, void *req, size_t size, int blocking);
static void ps5_notice(const char *head, const char *second);
#ifdef _WIN32                           /* no nanoDNS there; the menu's key and the page's address */
#define HINT_OFFLINE(lang) ((void)(lang), "")
#include "../pc/ingame.h"
static const char *HINT_LOADED(int lang) {
    static char t[160];
    tr_fmt(t, sizeof t, tr_in(lang, T_LOADED_HINT), ingame_key(KEY_MENU));
    return t;
}
#else
#define HINT_OFFLINE(lang) tr_in(lang, T_CHECK_DNS)
#define HINT_LOADED(lang) tr_in(lang, T_LOADED_HINT)
#endif

/* The internet, asked at the start and every minute while it is away. The radio resolves public names itself over
   this same address, so the PS5's own name service is not asked: a blocker there does not stop the music. */
static void *net_watch(void *arg) {
    (void)arg;
    for (;;) {
        char b[256];
        int off = http_get("https://1.1.1.1/cdn-cgi/trace", b, sizeof b) != 200;
        if (off != g_offline) L("net: %s", off ? "no internet access" : "the internet answers");
        g_offline = off;
        sleep(off ? 60 : 600);
    }
    return NULL;
}

/* A PS5 notice once per outage, from the main thread. */
static void net_warn(void) {
    static int told;
    if (!g_offline) { told = 0; return; }
    if (told) return;
    told = 1;
    char head[96];
    int lang = player_lang();
    snprintf(head, sizeof head, "Free Radio FM: %s", tr_in(lang, T_NO_INTERNET));
    ps5_notice(head, HINT_OFFLINE(lang));
}

static void ps5_notice(const char *head, const char *second) {
    struct { char pad[45]; char message[3075]; } req;
    memset(&req, 0, sizeof req);
    snprintf(req.message, sizeof req.message, second[0] ? "%s\n%s" : "%s%s", head, second);
    sceKernelSendNotificationRequest(0, &req, sizeof req, 0);
}
/* One command to a player already running on the control port; its answer in `reply`, "" without one. */
static void ask_running(const char *cmd, char *reply, size_t cap) {
    struct sockaddr_in to;
    struct timeval tv = { 0, 300 * 1000 };
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    reply[0] = 0;
    if (s < 0) return;
    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET;
    to.sin_port = htons(RADIO_CTL_PORT);
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    sendto(s, cmd, strlen(cmd), 0, (struct sockaddr *)&to, sizeof to);
    ssize_t n = recv(s, reply, cap - 1, 0);
    reply[n > 0 ? n : 0] = 0;
    close(s);
}
#ifdef RADIO_ONE
int radio_one_started(void);                      /* src/one/main.c: starts the menu's thread */
#endif
#ifdef _WIN32
#define LOCK_TRIES 150                  /* a copy just switched off may still be opening a station */
void radio_one_wait(void);              /* src/pc/ingame.c: until the menu's thread has ended */
#else
#define LOCK_TRIES 30
#endif

int main(void) {
    /* The ELF loader calls every payload "payload.elf". A name of its own tells a payload manager and a log which
       process this is. The kernel keeps 19 signs, so the name goes without its ending. */
#ifndef _WIN32
    (void)syscall(SYS_thr_set_name, -1, !strcmp(RADIO_BUILD, "one") ? "gta6-free-radio-fm" : "gta6-frfm-player");
#endif
    mkdir(DATA, 0777);
    mkdir(DATA "/music", 0755);
    netfs_http_get = http_get;
    netfs_http_bytes = http_head_bytes;
    netfs_http_req = http_request;
    netfs_art_store = pic_store;
    netfs_init(DATA);
    mkdir(MVFG_RADIO_DIR, 0777);                  /* the frame-generation mod sets up its block only when this exists */
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int lock = socket(AF_INET, SOCK_DGRAM, 0);
    for (int i = 0;; i++) {                       /* an older copy of either build, or VI-Patch's own player, may hold the lock: ask it to stop */
#ifdef _WIN32
        if (pc_off) { if (lock >= 0) close(lock); return 0; }   /* a still newer copy came: this one must not stop it */
#endif
        a.sin_port = htons(RADIO_LOCK_PORT);
        if (lock >= 0 && !bind(lock, (struct sockaddr *)&a, sizeof a)) break;
        if (i >= LOCK_TRIES) return 1;
        int c = socket(AF_INET, SOCK_DGRAM, 0);
        a.sin_port = htons(RADIO_CTL_PORT);
        if (c >= 0) { sendto(c, "stop", 4, 0, (struct sockaddr *)&a, sizeof a); close(c); }
        usleep(100000);
    }
    remove(DATA "/vipradio.log");                 /* the log's name before 0.56 */
    log_rotate(DATA, "player");                   /* the last run's log into <data>/logs */
    g_log = fopen(DATA "/player.log", "w");
    L("Free Radio FM player " RADIO_VERSION " (%s)", !strcmp(RADIO_BUILD, "one") ? "single file, the menu a thread of it" : "two payloads");
    sysinfo_log(L, DATA, 0);                      /* the PS5's facts for a report (sysinfo.h) */
#ifdef RADIO_ONE
    if (radio_one_started()) L("menu: its thread did not start: no in-game menu");
#endif
    if (sceSystemServiceParamGetInt(1, &g_sys_lang)) g_sys_lang = -1;   /* 1: SCE_SYSTEM_SERVICE_PARAM_ID_LANG */
    {
        int lang = player_lang();
        char head[128];
        tr_fmt(head, sizeof head, tr_in(lang, T_LOADED), RADIO_VERSION);
        ps5_notice(head, HINT_LOADED(lang));
    }
    { pthread_t th; if (!pthread_create(&th, NULL, net_watch, NULL)) pthread_detach(th); }
    g_seed = (unsigned)time(NULL) ^ (unsigned)getpid() << 16;
    opts_load();
    fav_load();
    chmod(DATA, 0755);                           /* the system UI reads the pictures for its messages from here */
    chmod(DATA "/covers", 0755);
    game_init(L);
    wheel_icon_init(L);
    foot_audio_init(L);
    dir_init(DATA, check_station, fetch_icon, dir_hold, L);
    mkdir(DATA "/icons", 0755);
    mkdir(DATA "/xcovers", 0755);
    recent_load();
    g_ctl = socket(AF_INET, SOCK_DGRAM, 0);
    a.sin_port = htons(RADIO_CTL_PORT);           /* loopback only: the web page and the menu run on the PS5 itself */
    if (g_ctl < 0 || bind(g_ctl, (struct sockaddr *)&a, sizeof a)) { L("control port busy"); if (g_ctl >= 0) close(g_ctl); g_ctl = -1; }
    load_list();
    for (int k = 0; k < g_nf; k++) if (g_f[k].n && !strcmp(g_f[k].name, g_last_folder)) g_fcur = k;   /* what played last */
    for (int k = 0; !is_live(g_fcur) && g_last_track[0] && k < g_f[g_fcur].n; k++) {
        char nm[256];
        name_of(g_tracks[g_f[g_fcur].first + k], nm, sizeof nm);
        if (!strcmp(nm, g_last_track)) { g_f[g_fcur].pos = k; break; }
    }
    { pthread_t t; if (!pthread_create(&t, NULL, sync_thread, NULL)) pthread_detach(t); }
    web_check_station = check_station;
    web_fetch_icon = fetch_pic;
    web_http = web_get;
    web_net = net_op;
    web_log = L;
    if (web_start(DATA, RADIO_WEB_PORT)) L("web: could not start"); else L("web: page on port %d", RADIO_WEB_PORT);
    if (!g_nt) { L("nothing to play: " DATA "/stations.txt and soundcloud.list are empty"); }

    for (int fails = 0;;) {
        if (!g_nt && !g_ext_on) { int c = poll_cmd(); if (c == C_EXT) { g_ext_on = 1; continue; } if (c == C_STOP) break; if (c == C_RELOAD) load_list(); nap(20000); continue; }   /* the menu asks several things in a row and waits for each */
        static char ext[2400];
        int pv = g_preview[0] != 0, live = pv || (!g_ext_on && is_live(g_fcur));
        if (!pv && g_ext_on) {
            item_entry(&g_ext, ext, sizeof ext);
            if (!ext[0]) { g_ext_on = g_set_on = g_from_queue = 0; continue; }
            g_now = g_ext;
        } else if (!pv) { remember(); item_of(&g_now, cur_index()); }
        else { memset(&g_now, 0, sizeof g_now); g_now.kind = 1; }   /* a station listened to: not among what played last */
        if (!pv) radio_tick();
        int c = play(pv ? g_preview : g_ext_on ? ext : g_tracks[cur_index()], live);
        if (c != C_NONE) tail_close();
        struct folder *f = &g_f[g_fcur];
        if (c == C_PREVIEW) continue;               /* (another) station to listen to */
        if (pv) { g_preview[0] = 0; if (c == C_NONE) continue; }   /* it ended or did not open: back to what played before */
        if (c == C_STOP) break;
        if (c == C_RELOAD) { load_list(); continue; }
        if (c == C_EXT) { g_ext_on = 1; g_from_queue = 0; continue; }
        if (c == C_FOLDER || c == C_PLAY) g_ext_on = g_set_on = g_from_queue = 0;
        if (c == C_FOLDER && g_want_folder >= 0) {
            g_fcur = g_want_folder;
            g_want_folder = -1;
            g_in_favs = g_want_favs;                /* started from the favourites, or from anywhere else */
            g_want_favs = 0;
            if (g_fcur == g_music && g_want_src[0]) {   /* a music source: next and previous stay in it */
                g_scope_kind = 5;
                snprintf(g_scope_name, sizeof g_scope_name, "%s", g_want_src);
                if (strcmp(source_of(g_f[g_music].pos), g_want_src)) g_f[g_music].pos = music_first_of(g_want_src);
                g_want_src[0] = 0;
            }
            continue;
        }
        if (c == C_PLAY && g_want_play >= 0) { f->pos = g_want_play; g_want_play = -1; g_in_favs = g_want_favs; g_want_favs = 0; continue; }
        g_want_favs = 0;
        if (c == C_NONE && g_repeat && !live && !g_open_failed) continue;   /* the same one again */
        if (c == C_NONE || c == C_NEXT || c == C_PREV) {
            int was_ext = g_ext_on, x = ext_step(c);
            if (x == 1) continue;
            if (!g_nt || x == 2) continue;
            if (was_ext && c == C_NONE) c = C_NEXT;             /* a queued one ended: on in the folder */
        }
        if (!g_open_failed || c != C_NONE) fails = 0;
        if (c == C_NONE && f->n == 1) {             /* a station's stream ended or failed: the same station again, */
            if (!g_open_failed || ++fails < 2) continue;
            L("%s does not answer: on to the next", f->name);   /* but not for ever on a dead address */
            fails = 0;
            c = C_NEXT;
        }
        if (!g_nfavlist) g_in_favs = 0;             /* the last favourite went: on through its own list */
        if (g_in_favs && (c == C_NONE || c == C_NEXT || c == C_PREV) && fav_step(c == C_PREV)) continue;   /* among the favourites */
        if (f->n > 1) f->pos = step_pos(c == C_PREV);
        else if (c == C_NEXT || c == C_PREV) {      /* a station has one entry: next / previous change the station */
            int k = g_fcur;
            do k = k + (c == C_PREV ? -1 : 1), k = k < 1 ? g_music - 1 : k >= g_music ? 1 : k; while (k != g_fcur && !g_f[k].n);   /* among the stations */
            g_fcur = k;
        }
    }
    L("stopped");
#ifdef _WIN32                           /* no process ends here: what the next copy needs is given back, the lock last */
    pc_off = 1;
    web_stop();
    radio_one_wait();
    pthread_mutex_lock(&g_log_mx);
    if (g_log) fclose(g_log);
    g_log = NULL;
    pthread_mutex_unlock(&g_log_mx);
    if (g_ctl >= 0) close(g_ctl);
    g_ctl = -1;
    if (lock >= 0) close(lock);
#endif
    return 0;
}
