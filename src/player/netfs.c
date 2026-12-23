// netfs: music from network folders, see netfs.h.
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <smb2/smb2.h>
#include <smb2/libsmb2.h>
#include <smb2/libsmb2-raw.h>
#include <smb2/libsmb2-dcerpc-srvsvc.h>

#include "netfs.h"
#include "radio_version.h"
#include "dlna.h"
#include "id3art.h"
#include "jellyfin.h"
#include "music.h"

#define NF_SRC 8                         /* sources */
#define NF_FILES 2000                    /* addresses a scan keeps */
#define NF_DEPTH 5                       /* folders below a source */
#define NF_PAGE 262144                   /* a web folder's page */

struct nf_src { char url[400], user[64], pass[128], name[128]; };   /* a Jellyfin sign-in is 65 signs */
static struct nf_src g_src[NF_SRC];
static int g_nsrc;
static char g_dir[200];
/* Each held only for moments: a scan works on a copy of the sources, so the player can open a file meanwhile. */
static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;   /* the sources */
static pthread_mutex_t g_pmx = PTHREAD_MUTEX_INITIALIZER;  /* the scan's progress */
static pthread_mutex_t g_tmx = PTHREAD_MUTEX_INITIALIZER;  /* the tags */

/* How far the scan is. `files` is written by the scan thread alone; the page reads it while the scan runs. */
static struct { int running, done, of, files, nerr; char source[200], errors[4096]; } g_prog;

long (*netfs_http_get)(const char *url, char *out, size_t cap);
long (*netfs_http_bytes)(const char *url, char *out, size_t cap, size_t *len, int tag_only);
int (*netfs_art_store)(const char *base, const unsigned char *data, unsigned long len);
long (*netfs_http_req)(const char *url, const char *const *headers, const char *post_body, char *out, size_t cap, size_t *len);

// ---------------- small things ----------------
static size_t jstr(char *out, size_t o, size_t cap, const char *s) {
    if (o + 2 < cap) out[o++] = '"';
    for (; *s && o + 8 < cap; s++) {
        unsigned char ch = (unsigned char)*s;
        if (ch == '"' || ch == '\\') { out[o++] = '\\'; out[o++] = (char)ch; }
        else if (ch >= 0x20) out[o++] = (char)ch;
    }
    if (o + 1 < cap) out[o++] = '"';
    out[o] = 0;
    return o;
}
static int fail(char *out, size_t cap, const char *why) {
    size_t o = (size_t)snprintf(out, cap, "{\"error\":");
    o = jstr(out, o, cap, why);
    if (o + 1 < cap) { out[o++] = '}'; out[o] = 0; }
    return -(int)o;
}
size_t netfs_jstr(char *out, size_t o, size_t cap, const char *s) { return jstr(out, o, cap, s); }
int netfs_fail(char *out, size_t cap, const char *why) { return fail(out, cap, why); }
static int is_mp3(const char *name) { size_t l = strlen(name); return l > 4 && !strcasecmp(name + l - 4, ".mp3"); }
static int cmp(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }

/* "smb://host/share/some/path" into its three parts; the path has no slash in front and may be empty. */
static int smb_split(const char *url, char *host, size_t hc, char *share, size_t sc, char *path, size_t pc) {
    if (strncmp(url, "smb://", 6)) return -1;
    const char *h = url + 6, *s = strchr(h, '/');
    if (!s || s == h) return -1;
    const char *p = strchr(s + 1, '/');
    snprintf(host, hc, "%.*s", (int)(s - h), h);
    snprintf(share, sc, "%.*s", p ? (int)(p - s - 1) : (int)strlen(s + 1), s + 1);
    snprintf(path, pc, "%s", p ? p + 1 : "");
    size_t l = strlen(path);
    while (l && path[l - 1] == '/') path[--l] = 0;
    return share[0] ? 0 : -1;
}

// ---------------- pictures: <data>/mcovers/<the entry's name>.jpg ----------------
#define ART_MAX (4u * 1024 * 1024)       /* a folder's picture larger than this is left alone */
static int is_img(const char *name) {
    const char *dot = strrchr(name, '.');
    return dot && (!strcasecmp(dot, ".jpg") || !strcasecmp(dot, ".jpeg") || !strcasecmp(dot, ".png"));
}
/* How good a picture's name is for a folder: 0 best, 50 any picture; only a lower rank replaces what was found. */
static int art_rank(const char *name) {
    static const char *const want[] = { "cover", "folder", "front", "album", NULL };
    const char *dot = strrchr(name, '.');
    for (int k = 0; dot && want[k]; k++) if (strlen(want[k]) == (size_t)(dot - name) && !strncasecmp(name, want[k], strlen(want[k]))) return k;
    return 50;
}
/* Where the picture of the entry `url` is kept, without the ending (.jpg or .png): named as the lists name the entry,
   without the signs a path cannot hold. */
static void art_path(const char *url, char *out, size_t cap) {
    char nm[256];
    music_entry_name(url, nm, sizeof nm);
    for (char *c = nm; *c; c++) if (strchr("/\\:*?\"<>|", *c)) *c = '_';
    snprintf(out, cap, "%s/mcovers/%s", g_dir, nm);
}
static int art_missing(const char *url) {
    char p[700], f[720];
    struct stat st;
    art_path(url, p, sizeof p);
    snprintf(f, sizeof f, "%s.jpg", p);
    if (!stat(f, &st) && st.st_size) return 0;
    snprintf(f, sizeof f, "%s.png", p);
    return stat(f, &st) || !st.st_size;
}
static void art_write(const char *url, const uint8_t *img, size_t len) {
    char p[700], file[720];
    art_path(url, p, sizeof p);
    if (netfs_art_store) { netfs_art_store(p, img, len); return; }   /* the player's: makes a large picture small */
    snprintf(file, sizeof file, "%s.jpg", p);
    FILE *f = fopen(file, "wb");
    if (f) { fwrite(img, 1, len, f); fclose(f); }
}
int netfs_art_missing(const char *entry) { return art_missing(entry); }
void netfs_art_write(const char *entry, const uint8_t *img, size_t len) { art_write(entry, img, len); }

/* `s` into out without tabs, line breaks or MUSIC_SEP: they would split the lists' lines. */
static void plain(char *out, size_t cap, const char *s) {
    snprintf(out, cap, "%s", s ? s : "");
    for (char *c = out; *c; c++) if ((unsigned char)*c < ' ') *c = ' ';
}
char *netfs_entry(const char *artist, const char *title, const char *folder, long secs, const char *album,
                  const char *genre, const char *url) {
    char e[2048], a[200], t[200], f[120], al[128], g[64];
    if (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) return NULL;
    for (const char *c = url; *c; c++) if ((unsigned char)*c <= ' ') return NULL;
    plain(a, sizeof a, artist);
    plain(t, sizeof t, title);
    plain(f, sizeof f, folder);
    plain(al, sizeof al, album);
    plain(g, sizeof g, genre);
    int k = snprintf(e, sizeof e, "%s%s%s%c%s%c%ld%c%s%c%s%c%s=%s", a, a[0] ? " - " : "", t, MUSIC_SEP, f, MUSIC_SEP, secs > 0 ? secs : 0,
                     MUSIC_SEP, a, MUSIC_SEP, al, MUSIC_SEP, g, url);
    return k > 0 && k < (int)sizeof e ? strdup(e) : NULL;    /* a cut address plays nothing */
}

// ---------------- tags: <data>/tags.cache ----------------
#define NF_TAGS 8192                     /* addresses the table holds; at three quarters it starts again empty */
static char *g_tag[NF_TAGS];             /* "address\tartist\talbum\tgenre", open addressing by the address */
static int g_ntag, g_tag_dirty;
static int tag_slot(const char *addr) {
    size_t l = strlen(addr);
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < l; i++) h = (h ^ (unsigned char)addr[i]) * 16777619u;
    for (int k = 0; k < NF_TAGS; k++) {
        int s = (int)((h + (uint32_t)k) % NF_TAGS);
        if (!g_tag[s] || (!strncmp(g_tag[s], addr, l) && g_tag[s][l] == '\t')) return s;
    }
    return -1;
}
/* Field k (1 artist, 2 album, 3 genre) of a table line into out. */
static void tag_field(const char *line, int k, char *out, size_t cap) {
    for (int i = 0; i < k && line; i++) if ((line = strchr(line, '\t'))) line++;
    snprintf(out, cap, "%.*s", line ? (int)strcspn(line, "\t") : 0, line ? line : "");
}
static void tag_add_locked(const char *line) {
    char addr[1400];
    snprintf(addr, sizeof addr, "%.*s", (int)strcspn(line, "\t"), line);
    if (!addr[0] || !strchr(line, '\t')) return;
    if (g_ntag >= NF_TAGS * 3 / 4) {     /* ponytail: emptied when full; files are then read once more */
        for (int i = 0; i < NF_TAGS; i++) { free(g_tag[i]); g_tag[i] = NULL; }
        g_ntag = 0;
    }
    int s = tag_slot(addr);
    char *copy = s >= 0 ? strdup(line) : NULL;
    if (!copy) return;
    if (!g_tag[s]) g_ntag++;
    free(g_tag[s]);
    g_tag[s] = copy;
}
int netfs_tags_get(const char *addr, char *artist, char *album, char *genre, size_t cap) {
    pthread_mutex_lock(&g_tmx);
    int s = tag_slot(addr), have = s >= 0 && g_tag[s];
    if (have) {
        if (artist) tag_field(g_tag[s], 1, artist, cap);
        if (album) tag_field(g_tag[s], 2, album, cap);
        if (genre) tag_field(g_tag[s], 3, genre, cap);
    }
    pthread_mutex_unlock(&g_tmx);
    return have;
}
void netfs_tags_put(const char *addr, const char *artist, const char *album, const char *genre) {
    char line[1400], a[128], b[128], g[128];
    if (strpbrk(addr, "\t\r\n")) return;
    plain(a, sizeof a, artist);
    plain(b, sizeof b, album);
    plain(g, sizeof g, genre);
    if (snprintf(line, sizeof line, "%s\t%s\t%s\t%s", addr, a, b, g) >= (int)sizeof line) return;
    pthread_mutex_lock(&g_tmx);
    tag_add_locked(line);
    g_tag_dirty = 1;
    pthread_mutex_unlock(&g_tmx);
}
void netfs_tags_save(void) {
    char p[300], tmp[320];
    pthread_mutex_lock(&g_tmx);
    if (g_tag_dirty) {
        snprintf(p, sizeof p, "%s/tags.cache", g_dir);
        snprintf(tmp, sizeof tmp, "%s.tmp", p);
        FILE *f = fopen(tmp, "w");
        for (int i = 0; f && i < NF_TAGS; i++) if (g_tag[i]) fprintf(f, "%s\n", g_tag[i]);
        if (f && !fclose(f) && !rename(tmp, p)) g_tag_dirty = 0;
    }
    pthread_mutex_unlock(&g_tmx);
}
static void tags_load(void) {
    char p[300], l[1400];
    snprintf(p, sizeof p, "%s/tags.cache", g_dir);
    FILE *f = fopen(p, "r");
    pthread_mutex_lock(&g_tmx);
    for (int i = 0; i < NF_TAGS; i++) { free(g_tag[i]); g_tag[i] = NULL; }
    g_ntag = g_tag_dirty = 0;
    while (f && fgets(l, sizeof l, f)) { l[strcspn(l, "\r\n")] = 0; tag_add_locked(l); }
    pthread_mutex_unlock(&g_tmx);
    if (f) fclose(f);
}
/* What a file still needs: bit 1 its picture, bit 2 its tags. */
static int file_needs(const char *url) { return (art_missing(url) ? 1 : 0) | (netfs_tags_get(url, NULL, NULL, NULL, 0) ? 0 : 2); }
/* A file's tag, read for what it needs: the picture into mcovers/, the tags into the table. Returns 1 when it gave a
   picture; without one the caller may take the folder's. */
static int file_tag_use(const char *url, int needs, const uint8_t *tag, size_t n) {
    const uint8_t *img;
    size_t len = 0;
    if (needs & 2) {
        char a[128], b[128], g[128];
        id3_tags(tag, n, a, b, g, sizeof a);
        netfs_tags_put(url, a, b, g);
    }
    if ((needs & 1) && tag && id3_picture(tag, n, &img, &len)) { art_write(url, img, len); return 1; }
    return 0;
}

// ---------------- the sources ----------------
enum { K_NONE, K_SMB, K_WEB, K_JELLYFIN, K_DLNA };
static int src_kind(const char *u) {
    if (!strncmp(u, "smb://", 6)) return K_SMB;
    if (!strncmp(u, "http://", 7) || !strncmp(u, "https://", 8)) return K_WEB;
    if (!strncmp(u, "jellyfin+http://", 16) || !strncmp(u, "jellyfin+https://", 17)) return K_JELLYFIN;
    if ((!strncmp(u, "dlna+http://", 12) || !strncmp(u, "dlna+https://", 13)) && strchr(u, '#')) return K_DLNA;
    return K_NONE;
}
static void src_save(void) {
    char p[300];
    snprintf(p, sizeof p, "%s/network.txt", g_dir);
    FILE *f = fopen(p, "w");
    if (!f) return;
    for (int i = 0; i < g_nsrc; i++)
        fprintf(f, "%s\t%s\t%s%s%s\n", g_src[i].url, g_src[i].user, g_src[i].pass, g_src[i].name[0] ? "\t" : "", g_src[i].name);
    fclose(f);
    chmod(p, 0600);                      /* it holds passwords */
}
void netfs_init(const char *data_dir) {
    char p[300], l[900];
    snprintf(g_dir, sizeof g_dir, "%s", data_dir);
    snprintf(p, sizeof p, "%s/network.txt", g_dir);
    FILE *f = fopen(p, "r");
    pthread_mutex_lock(&g_mx);
    g_nsrc = 0;
    while (f && g_nsrc < NF_SRC && fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0;
        char *part[4] = { l, NULL, NULL, NULL };
        for (int k = 1; k < 4 && part[k - 1]; k++) if ((part[k] = strchr(part[k - 1], '\t'))) *part[k]++ = 0;
        if (!src_kind(l)) continue;
        snprintf(g_src[g_nsrc].url, sizeof g_src[0].url, "%s", l);
        snprintf(g_src[g_nsrc].user, sizeof g_src[0].user, "%s", part[1] ? part[1] : "");
        snprintf(g_src[g_nsrc].pass, sizeof g_src[0].pass, "%s", part[2] ? part[2] : "");
        snprintf(g_src[g_nsrc].name, sizeof g_src[0].name, "%s", part[3] ? part[3] : "");
        g_nsrc++;
    }
    pthread_mutex_unlock(&g_mx);
    if (f) fclose(f);
    tags_load();
}
/* The host of an address "scheme://host[:port]/...". */
static void url_host(const char *u, char *out, size_t cap) {
    const char *h = strstr(u, "://");
    h = h ? h + 3 : u;
    snprintf(out, cap, "%.*s", (int)strcspn(h, "/?#"), h);
}
/* What a person reads for a source, see netfs_sources. */
static void src_label(const struct nf_src *s, char *out, size_t cap) {
    char host[128], share[128], path[512];
    int kind = src_kind(s->url);
    if (s->name[0]) snprintf(out, cap, "%s", s->name);
    else if (kind == K_SMB && !smb_split(s->url, host, sizeof host, share, sizeof share, path, sizeof path))
        snprintf(out, cap, "%s%s%s on %s", share, path[0] ? "/" : "", path, host);
    else if (kind == K_WEB) {
        const char *h = strstr(s->url, "://") + 3;
        size_t o = 0;
        for (const char *r = h; *r && o + 1 < cap; r++) {   /* %20 read as a blank */
            unsigned v;
            if (r[0] == '%' && r[1] && r[2] && sscanf(r + 1, "%2x", &v) == 1 && v >= ' ') { out[o++] = (char)v; r += 2; }
            else out[o++] = *r;
        }
        while (o > 1 && out[o - 1] == '/') o--;
        out[o] = 0;
    } else url_host(kind == K_JELLYFIN ? s->url + 9 : kind == K_DLNA ? s->url + 5 : s->url, out, cap);
}
int netfs_sources(char *out, size_t cap) {
    static const char *const kinds[] = { "", "smb", "web", "jellyfin", "dlna" };
    size_t o = 0;
    char label[400];
    pthread_mutex_lock(&g_mx);
    out[o++] = '[';
    for (int i = 0; i < g_nsrc && o + 1400 < cap; i++) {
        src_label(&g_src[i], label, sizeof label);
        o += (size_t)snprintf(out + o, cap - o, "%s{\"url\":", i ? "," : "");
        o = jstr(out, o, cap, g_src[i].url);
        o += (size_t)snprintf(out + o, cap - o, ",\"user\":");
        o = jstr(out, o, cap, g_src[i].user);
        o += (size_t)snprintf(out + o, cap - o, ",\"kind\":\"%s\",\"label\":", kinds[src_kind(g_src[i].url)]);
        o = jstr(out, o, cap, label);
        out[o++] = '}';
    }
    out[o++] = ']';
    out[o] = 0;
    pthread_mutex_unlock(&g_mx);
    return (int)o;
}

// ---------------- SMB ----------------
static struct smb2_context *smb_connect(const char *host, const char *share, const char *user, const char *pass, char *err, size_t cap) {
    struct smb2_context *c = smb2_init_context();
    if (!c) { snprintf(err, cap, "out of memory"); return NULL; }
    smb2_set_timeout(c, 8);
    smb2_set_security_mode(c, SMB2_NEGOTIATE_SIGNING_ENABLED);
    smb2_set_user(c, user && user[0] ? user : "Guest");
    smb2_set_password(c, pass ? pass : "");
    if (smb2_connect_share(c, host, share, NULL) < 0) {
        snprintf(err, cap, "%s", smb2_get_error(c));
        smb2_destroy_context(c);
        return NULL;
    }
    return c;
}
static void smb_done(struct smb2_context *c) { smb2_disconnect_share(c); smb2_destroy_context(c); }

struct enum_st { int done, status; char *out; size_t o, cap; int n; };
static void enum_cb(struct smb2_context *c, int status, void *data, void *cb) {
    struct enum_st *s = cb;
    struct srvsvc_NetrShareEnum_rep *rep = data;
    s->done = 1;
    s->status = status;
    if (status) { if (rep) smb2_free_data(c, rep); return; }   /* a refusal from the server still comes with its answer */
    for (uint32_t i = 0; i < rep->ses.ShareInfo.Level1.EntriesRead; i++) {
        struct srvsvc_SHARE_INFO_1 *e = &rep->ses.ShareInfo.Level1.Buffer->share_info_1[i];
        if ((e->type & 3) != SHARE_TYPE_DISKTREE || (e->type & SHARE_TYPE_HIDDEN) || !e->netname.utf8) continue;
        if (s->o + 300 >= s->cap) break;
        if (s->n++) s->out[s->o++] = ',';
        s->o = jstr(s->out, s->o, s->cap, e->netname.utf8);
    }
    smb2_free_data(c, rep);
}
int netfs_shares(const char *host, const char *user, const char *pass, char *out, size_t cap) {
    char err[300] = "";
    struct smb2_context *c = smb_connect(host, "IPC$", user, pass, err, sizeof err);
    if (!c) return fail(out, cap, err);
    struct enum_st st = { 0, 0, out, 1, cap, 0 };
    out[0] = '[';
    if (smb2_share_enum_async(c, SHARE_INFO_1, enum_cb, &st)) { snprintf(err, sizeof err, "%s", smb2_get_error(c)); smb_done(c); return fail(out, cap, err); }
    for (int i = 0; i < 100 && !st.done; i++) {          /* up to ten seconds */
        struct pollfd pfd = { smb2_get_fd(c), (short)smb2_which_events(c), 0 };
        if (poll(&pfd, 1, 100) < 0) break;
        if (pfd.revents && smb2_service(c, pfd.revents) < 0) break;
    }
    if (!st.done || st.status) snprintf(err, sizeof err, "%s", st.done ? smb2_get_error(c) : "the server did not list its shares in time");
    smb_done(c);
    if (err[0]) return fail(out, cap, err);
    out[st.o++] = ']';
    out[st.o] = 0;
    return (int)st.o;
}
int netfs_dirs(const char *host, const char *share, const char *path, const char *user, const char *pass, char *out, size_t cap) {
    char err[300] = "";
    struct smb2_context *c = smb_connect(host, share, user, pass, err, sizeof err);
    if (!c) return fail(out, cap, err);
    struct smb2dir *d = smb2_opendir(c, path);
    if (!d) { snprintf(err, sizeof err, "%s", smb2_get_error(c)); smb_done(c); return fail(out, cap, err); }
    size_t o = (size_t)snprintf(out, cap, "{\"dirs\":[");
    int n = 0, files = 0;
    for (struct smb2dirent *e; (e = smb2_readdir(c, d));) {
        if (e->name[0] == '.') continue;
        if (e->st.smb2_type == SMB2_TYPE_DIRECTORY) {
            if (o + 400 >= cap) continue;
            if (n++) out[o++] = ',';
            o = jstr(out, o, cap, e->name);
        } else if (is_mp3(e->name)) files++;
    }
    smb2_closedir(c, d);
    smb_done(c);
    o += (size_t)snprintf(out + o, cap - o, "],\"files\":%d}", files);
    return (int)o;
}
/* A file of a share into memory: all of it up to ART_MAX, or with `tag_only` just its ID3v2 tag. The caller frees. */
static uint8_t *smb_slurp(struct smb2_context *c, const char *path, int tag_only, size_t *n) {
    struct smb2fh *fh = smb2_open(c, path, O_RDONLY);
    struct smb2_stat_64 st;
    uint8_t head[10], *buf = NULL;
    size_t want = 0, got = 0;
    uint32_t max = fh ? smb2_get_max_read_size(c) : 0;
    *n = 0;
    if (!fh) return NULL;
    if (!tag_only) { if (smb2_fstat(c, fh, &st) >= 0 && st.smb2_size <= ART_MAX) want = (size_t)st.smb2_size; }
    else if (smb2_pread(c, fh, head, 10, 0) == 10 && (want = id3_tag_size(head)) > ID3_TAG_MAX) want = 0;
    if (want && (buf = malloc(want))) {
        while (got < want) {
            size_t k = want - got;
            if (max && k > max) k = max;
            int r = smb2_pread(c, fh, buf + got, (uint32_t)k, got);
            if (r <= 0) break;
            got += (size_t)r;
        }
        if (got < want) { free(buf); buf = NULL; }
    }
    smb2_close(c, fh);
    if (buf) *n = want;
    return buf;
}
static void smb_walk(struct smb2_context *c, const char *base, const char *path, int depth, char **out, int *n) {
    struct smb2dir *d = smb2_opendir(c, path);
    char art[900] = "";
    int rank = 99, first = *n, mine[256], nmine = 0;
    if (!d) return;
    for (struct smb2dirent *e; *n < NF_FILES && (e = smb2_readdir(c, d));) {
        char child[900], full[1400];
        if (e->name[0] == '.') continue;
        snprintf(child, sizeof child, "%s%s%s", path, path[0] ? "/" : "", e->name);
        if (e->st.smb2_type == SMB2_TYPE_DIRECTORY) { if (depth < NF_DEPTH) smb_walk(c, base, child, depth + 1, out, n); }
        else if (is_mp3(e->name)) { snprintf(full, sizeof full, "%s/%s", base, child); if (nmine < 256) mine[nmine++] = *n; out[(*n)++] = strdup(full); }
        else if (is_img(e->name) && art_rank(e->name) < rank && e->st.smb2_size <= ART_MAX) { rank = art_rank(e->name); snprintf(art, sizeof art, "%s", child); }
    }
    smb2_closedir(c, d);
    (void)first;
    uint8_t *folder = NULL;                                   /* the folder's picture, read once when a file needs it */
    size_t flen = 0;
    int asked = 0;
    for (int i = 0; i < nmine; i++) {
        const char *url = out[mine[i]], *file = url + strlen(base) + 1;
        size_t tn = 0;
        int needs = file_needs(url);
        if (!needs) continue;
        uint8_t *tag = smb_slurp(c, file, 1, &tn);
        if (!file_tag_use(url, needs, tag, tn) && (needs & 1)) {
            if (art[0] && !asked++) folder = smb_slurp(c, art, 0, &flen);
            if (folder) art_write(url, folder, flen);
        }
        free(tag);
    }
    free(folder);
}

// ---------------- web folders ----------------
int netfs_next_link(const char **p, char *href, size_t cap) {
    for (const char *s = *p; (s = strstr(s, "href=")); s += 5) {
        char q = s[5];
        if (q != '"' && q != '\'') continue;
        const char *e = strchr(s + 6, q);
        if (!e) break;
        size_t o = 0;
        for (const char *k = s + 6; k < e && o + 1 < cap; k++) {
            if (!strncmp(k, "&amp;", 5)) { href[o++] = '&'; k += 4; } else href[o++] = *k;
        }
        href[o] = 0;
        *p = e + 1;
        return 1;
    }
    return 0;
}
int netfs_link_kind(const char *h) {
    size_t l = strlen(h);
    if (!l || h[0] == '?' || h[0] == '#' || h[0] == '/' || h[0] == '.' || strstr(h, "://") || strchr(h, '?')) return 0;
    if (h[l - 1] == '/') return 2;
    return is_mp3(h) ? 1 : 0;
}
static void http_walk(const char *base, int depth, char **out, int *n, char *err, size_t ecap) {
    char *page = malloc(NF_PAGE), href[600], full[1400], art[1400] = "";
    int rank = 99, mine[256], nmine = 0;
    if (!page || !netfs_http_get) { free(page); return; }
    page[0] = 0;
    long st = netfs_http_get(base, page, NF_PAGE);
    page[NF_PAGE - 1] = 0;
    if (st < 0 && !depth) snprintf(err, ecap, "%s cannot be reached from the " RADIO_HOME, base);
    else if (st != 200 && !depth) snprintf(err, ecap, "%s answered HTTP %ld", base, st);
    for (const char *p = page; st == 200 && *n < NF_FILES && netfs_next_link(&p, href, sizeof href);) {
        int kind = netfs_link_kind(href);
        snprintf(full, sizeof full, "%s%s", base, href);
        if (kind == 1) { if (nmine < 256) mine[nmine++] = *n; out[(*n)++] = strdup(full); }
        else if (kind == 2 && depth < 3) http_walk(full, depth + 1, out, n, err, ecap);
        else if (is_img(href) && href[0] != '/' && href[0] != '.' && !strstr(href, "://") && !strchr(href, '?') && art_rank(href) < rank) {
            rank = art_rank(href);
            snprintf(art, sizeof art, "%s", full);
        }
    }
    free(page);
    char *buf = netfs_http_bytes && nmine ? malloc(ART_MAX) : NULL, *folder = NULL;   /* a file's tag; the folder's picture, fetched once */
    size_t flen = 0;
    int asked = 0;
    for (int i = 0; buf && i < nmine; i++) {
        size_t tn = 0;
        int needs = file_needs(out[mine[i]]);
        if (!needs) continue;
        long st = netfs_http_bytes(out[mine[i]], buf, ART_MAX, &tn, 1);
        if (st != 200 && st != 206) continue;                   /* not reached: asked again next time */
        if (file_tag_use(out[mine[i]], needs, (const uint8_t *)buf, tn) || !(needs & 1)) continue;
        if (art[0] && !asked++ && (folder = malloc(ART_MAX)) && (netfs_http_bytes(art, folder, ART_MAX, &flen, 0) != 200 || !flen || flen == ART_MAX)) { free(folder); folder = NULL; }
        if (folder) art_write(out[mine[i]], (const uint8_t *)folder, flen);
    }
    free(buf);
    free(folder);
}

// ---------------- a scan: every source into network.list ----------------
/* The address of an entry: a media server's entry names its file differently in another folder. */
static const char *entry_addr(const char *e) {
    const char *u = strchr(e, MUSIC_SEP) ? strstr(e, "=http") : NULL;
    return u ? u + 1 : e;
}
/* The scan itself, in its own thread, on a copy of the sources. */
static void *scan_thread(void *arg) {
    static char *files[NF_FILES];
    static struct nf_src src[NF_SRC];
    int ns, *n = &g_prog.files;           /* the walks count into the progress: what the page shows as found so far */
    char pics[300];
    (void)arg;
    pthread_mutex_lock(&g_mx);
    ns = g_nsrc;
    memcpy(src, g_src, sizeof src);
    pthread_mutex_unlock(&g_mx);
    snprintf(pics, sizeof pics, "%s/mcovers", g_dir);
    mkdir(pics, 0755);
    for (int i = 0; i < ns; i++) {
        char err[400] = "", host[128], share[128], path[512], base[300];
        int before = *n, kind = src_kind(src[i].url);
        pthread_mutex_lock(&g_pmx);
        src_label(&src[i], g_prog.source, sizeof g_prog.source);
        g_prog.done = i;
        pthread_mutex_unlock(&g_pmx);
        if (kind == K_SMB) {
            if (smb_split(src[i].url, host, sizeof host, share, sizeof share, path, sizeof path)) continue;
            struct smb2_context *c = smb_connect(host, share, src[i].user, src[i].pass, err, sizeof err);
            if (c) { snprintf(base, sizeof base, "smb://%s/%s", host, share); smb_walk(c, base, path, 0, files, n); smb_done(c); }
        } else if (kind == K_JELLYFIN) {
            jf_scan(src[i].url + 9, src[i].pass, files, n, NF_FILES, err, sizeof err);
        } else if (kind == K_DLNA) {
            dlna_scan(src[i].url + 5, files, n, NF_FILES, err, sizeof err);
        } else {
            char b[420];
            snprintf(b, sizeof b, "%s%s", src[i].url, src[i].url[strlen(src[i].url) - 1] == '/' ? "" : "/");
            http_walk(b, 0, files, n, err, sizeof err);
        }
        /* each source in its own order, one after the other; a media server's order (artist, album, track) stays */
        if (kind == K_SMB || kind == K_WEB) qsort(files + before, (size_t)(*n - before), sizeof *files, cmp);
        for (int k = before; k < *n; k++) {                  /* a folder inside a folder that is a source too: each file once */
            int dup = 0;
            for (int j = 0; j < before && !dup; j++) dup = !strcmp(entry_addr(files[j]), entry_addr(files[k]));
            if (dup) { free(files[k]); memmove(files + k, files + k + 1, (size_t)(*n - k - 1) * sizeof *files); (*n)--; k--; }
        }
        pthread_mutex_lock(&g_pmx);
        size_t o = strlen(g_prog.errors);
        if (err[0] && o + 500 < sizeof g_prog.errors) { if (g_prog.nerr++) g_prog.errors[o++] = ','; jstr(g_prog.errors, o, sizeof g_prog.errors, err); }
        pthread_mutex_unlock(&g_pmx);
    }
    char p[300], tmp[320];
    snprintf(p, sizeof p, "%s/network.list", g_dir);
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    FILE *f = fopen(tmp, "w");
    for (int i = 0; i < *n; i++) { if (f) fprintf(f, "%s\n", files[i]); free(files[i]); }
    if (f) { fclose(f); rename(tmp, p); }
    netfs_tags_save();
    pthread_mutex_lock(&g_pmx);
    g_prog.done = ns;
    g_prog.running = 0;
    pthread_mutex_unlock(&g_pmx);
    return NULL;
}
/* Starts a scan unless one runs. Called with nothing held. */
static int scan_start(char *out, size_t cap) {
    pthread_t t;
    pthread_mutex_lock(&g_pmx);
    int busy = g_prog.running;
    if (!busy) {
        pthread_mutex_lock(&g_mx);
        g_prog.of = g_nsrc;
        pthread_mutex_unlock(&g_mx);
        g_prog.running = 1;
        g_prog.done = g_prog.files = g_prog.nerr = 0;
        g_prog.source[0] = g_prog.errors[0] = 0;
        if (pthread_create(&t, NULL, scan_thread, NULL)) { g_prog.running = 0; busy = -1; }
        else pthread_detach(t);
    }
    pthread_mutex_unlock(&g_pmx);
    if (busy > 0) return fail(out, cap, "The sources are being read right now. Wait until that is done");
    if (busy < 0) return fail(out, cap, "The " RADIO_HOME " could not start reading the sources");
    return snprintf(out, cap, "{\"started\":true}");
}
static int scan_running(void) {
    pthread_mutex_lock(&g_pmx);
    int r = g_prog.running;
    pthread_mutex_unlock(&g_pmx);
    return r;
}
int netfs_progress(char *out, size_t cap) {
    pthread_mutex_lock(&g_pmx);
    int files = __atomic_load_n(&g_prog.files, __ATOMIC_RELAXED);   /* the scan thread counts without the lock */
    size_t o = (size_t)snprintf(out, cap, "{\"running\":%s", g_prog.running ? "true" : "false");
    if (g_prog.running) {
        o += (size_t)snprintf(out + o, cap - o, ",\"source\":");
        o = jstr(out, o, cap, g_prog.source);
        o += (size_t)snprintf(out + o, cap - o, ",\"done\":%d,\"of\":%d", g_prog.done, g_prog.of);
    }
    o += (size_t)snprintf(out + o, cap - o, ",\"files\":%d,\"errors\":[%s]}", files, g_prog.errors);
    pthread_mutex_unlock(&g_pmx);
    return o < cap ? (int)o : fail(out, cap, "too long");
}
int netfs_scan(char *out, size_t cap) { return scan_start(out, cap); }
int netfs_add(const char *url, const char *user, const char *pass, const char *name, char *out, size_t cap) {
    char host[128], share[128], path[512];
    int smb = src_kind(url) == K_SMB;
    if (!src_kind(url)) return fail(out, cap, "The address must start with smb://, http:// or https://");
    if (smb && smb_split(url, host, sizeof host, share, sizeof share, path, sizeof path)) return fail(out, cap, "An SMB address needs a computer and a share: smb://computer/share/folder");
    if (strlen(url) >= sizeof g_src[0].url || strpbrk(url, "\t\r\n") || strpbrk(user, "\t\r\n") || strpbrk(pass, "\t\r\n")) return fail(out, cap, "The address is too long or holds a tab");
    if (scan_running()) return fail(out, cap, "The sources are being read right now. Wait until that is done");
    pthread_mutex_lock(&g_mx);
    int at = -1;
    for (int i = 0; i < g_nsrc; i++) if (!strcmp(g_src[i].url, url)) at = i;   /* the same folder again: new user and password */
    if (at < 0 && g_nsrc == NF_SRC) { pthread_mutex_unlock(&g_mx); return fail(out, cap, "Eight network folders are the limit"); }
    if (at < 0) at = g_nsrc++;
    snprintf(g_src[at].url, sizeof g_src[0].url, "%s", url);
    snprintf(g_src[at].user, sizeof g_src[0].user, "%s", user);
    snprintf(g_src[at].pass, sizeof g_src[0].pass, "%s", pass);
    plain(g_src[at].name, sizeof g_src[0].name, name);
    src_save();
    pthread_mutex_unlock(&g_mx);
    return scan_start(out, cap);
}
int netfs_del_named(int k, const char *name, char *out, size_t cap) {
    char label[600];
    pthread_mutex_lock(&g_mx);
    int same = !name[0] || (k >= 0 && k < g_nsrc && (src_label(&g_src[k], label, sizeof label), !strcmp(label, name)));
    pthread_mutex_unlock(&g_mx);
    return same ? netfs_del(k, out, cap) : fail(out, cap, "The list of sources has changed. Look at it again");
}
int netfs_del(int k, char *out, size_t cap) {
    if (scan_running()) return fail(out, cap, "The sources are being read right now. Wait until that is done");
    pthread_mutex_lock(&g_mx);
    if (k >= 0 && k < g_nsrc) {
        memmove(&g_src[k], &g_src[k + 1], (size_t)(g_nsrc - k - 1) * sizeof g_src[0]);
        g_nsrc--;
        src_save();
    }
    pthread_mutex_unlock(&g_mx);
    return scan_start(out, cap);
}

// ---------------- who is there: port 445 in this /24, with the NetBIOS name where one is told ----------------
static void nb_name(uint32_t ip_be, char *name, size_t cap) {
    unsigned char q[50] = { 0x13, 0x37, 0, 0, 0, 1 }, r[600];   /* node status of the name "*": header, 34 bytes of name, type 0x21, class 1 */
    q[12] = 0x20; q[13] = 'C'; q[14] = 'K';
    memset(q + 15, 'A', 30);
    q[47] = 0x21; q[49] = 1;
    struct sockaddr_in a;
    struct timeval tv = { 0, 250000 };
    name[0] = 0;
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(137);
    a.sin_addr.s_addr = ip_be;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    sendto(s, q, sizeof q, 0, (struct sockaddr *)&a, sizeof a);
    long n = recv(s, r, sizeof r, 0);
    close(s);
    if (n < 57) return;
    for (int i = 0, cnt = r[56]; i < cnt && 57 + (i + 1) * 18 <= n; i++) {
        const unsigned char *e = r + 57 + i * 18;
        if (e[15] != 0x00 || (e[16] & 0x80)) continue;   /* the computer's own name, not a group's */
        int l = 15;
        while (l && (e[l - 1] == ' ' || !e[l - 1])) l--;
        snprintf(name, cap, "%.*s", l, (const char *)e);
        return;
    }
}
int netfs_hosts(char *out, size_t cap) {
    struct sockaddr_in me, a;
    socklen_t ml = sizeof me;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(53);
    a.sin_addr.s_addr = htonl(0x08080808);
    int u = socket(AF_INET, SOCK_DGRAM, 0);                  /* no packet leaves: the route tells this PS5's own address */
    if (u < 0 || connect(u, (struct sockaddr *)&a, sizeof a) || getsockname(u, (struct sockaddr *)&me, &ml)) { if (u >= 0) close(u); return fail(out, cap, "This " RADIO_HOME " has no network address"); }
    close(u);
    uint32_t own = ntohl(me.sin_addr.s_addr), net = own & 0xFFFFFF00u;
    size_t o = 0;
    int n = 0;
    out[o++] = '[';
    a.sin_port = htons(445);
    for (int first = 1; first < 255; first += 64) {          /* 64 at a time: sockets are few */
        struct pollfd pfd[64];
        int cnt = 0;
        for (int h = first; h < first + 64 && h < 255; h++, cnt++) {
            pfd[cnt].fd = (net | (uint32_t)h) == own ? -1 : socket(AF_INET, SOCK_STREAM, 0);
            pfd[cnt].events = POLLOUT;
            pfd[cnt].revents = 0;
            if (pfd[cnt].fd < 0) continue;
            fcntl(pfd[cnt].fd, F_SETFL, fcntl(pfd[cnt].fd, F_GETFL, 0) | O_NONBLOCK);
            a.sin_addr.s_addr = htonl(net | (uint32_t)h);
            connect(pfd[cnt].fd, (struct sockaddr *)&a, sizeof a);
        }
        for (int round = 0; round < 7; round++) poll(pfd, (nfds_t)cnt, 100);   /* 0.7 s for the whole batch */
        for (int i = 0; i < cnt; i++) {
            if (pfd[i].fd < 0) continue;
            int e = 1;
            socklen_t el = sizeof e;
            struct pollfd one = { pfd[i].fd, POLLOUT, 0 };
            int open = poll(&one, 1, 0) > 0 && (one.revents & POLLOUT) && !getsockopt(pfd[i].fd, SOL_SOCKET, SO_ERROR, &e, &el) && !e;
            close(pfd[i].fd);
            if (!open || o + 200 >= cap) continue;
            char ip[32], name[32];
            struct in_addr ia;
            ia.s_addr = htonl(net | (uint32_t)(first + i));
            inet_ntop(AF_INET, &ia, ip, sizeof ip);
            nb_name(ia.s_addr, name, sizeof name);
            o += (size_t)snprintf(out + o, cap - o, "%s{\"ip\":\"%s\",\"name\":", n++ ? "," : "", ip);
            o = jstr(out, o, cap, name);
            out[o++] = '}';
        }
    }
    out[o++] = ']';
    out[o] = 0;
    return (int)o;
}

// ---------------- a file on a share ----------------
struct nf_file { struct smb2_context *c; struct smb2fh *fh; int64_t pos, size; };

nf_file *netfs_fopen(const char *url, char *err, size_t cap) {
    char host[128], share[128], path[900], user[sizeof g_src[0].user] = "", pass[sizeof g_src[0].pass] = "";
    size_t best = 0;
    if (smb_split(url, host, sizeof host, share, sizeof share, path, sizeof path)) { snprintf(err, cap, "not an SMB address"); return NULL; }
    pthread_mutex_lock(&g_mx);
    for (int i = 0; i < g_nsrc; i++) {                       /* the source this file lies under: the longest that fits */
        size_t l = strlen(g_src[i].url);
        if (l > best && !strncmp(url, g_src[i].url, l)) { best = l; snprintf(user, sizeof user, "%s", g_src[i].user); snprintf(pass, sizeof pass, "%s", g_src[i].pass); }
    }
    pthread_mutex_unlock(&g_mx);
    nf_file *f = calloc(1, sizeof *f);
    if (!f) return NULL;
    if (!(f->c = smb_connect(host, share, user, pass, err, cap))) { free(f); return NULL; }
    struct smb2_stat_64 st;
    if (!(f->fh = smb2_open(f->c, path, O_RDONLY)) || smb2_fstat(f->c, f->fh, &st) < 0) {
        snprintf(err, cap, "%s", smb2_get_error(f->c));
        netfs_fclose(f);
        return NULL;
    }
    f->size = (int64_t)st.smb2_size;
    return f;
}
size_t netfs_fread(nf_file *f, void *buf, size_t n) {
    size_t got = 0;
    uint32_t max = smb2_get_max_read_size(f->c);
    while (got < n && f->pos < f->size) {
        size_t want = n - got;
        if (max && want > max) want = max;
        int r = smb2_pread(f->c, f->fh, (uint8_t *)buf + got, (uint32_t)want, (uint64_t)f->pos);
        if (r <= 0) break;
        got += (size_t)r;
        f->pos += r;
    }
    return got;
}
int netfs_fseek(nf_file *f, int64_t off, int whence) {
    int64_t to = whence == 0 ? off : whence == 1 ? f->pos + off : f->size + off;
    if (to < 0 || to > f->size) return -1;
    f->pos = to;
    return 0;
}
int64_t netfs_ftell(nf_file *f) { return f->pos; }
void netfs_fclose(nf_file *f) {
    if (!f) return;
    if (f->fh) smb2_close(f->c, f->fh);
    if (f->c) smb_done(f->c);
    free(f);
}
