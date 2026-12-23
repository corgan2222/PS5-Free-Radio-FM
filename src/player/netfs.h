// netfs: music from network folders. SMB shares through libsmb2, and plain web folders (a page of links to MP3 files).
// The sources stand in <data>/network.txt, one per line: address, user, password and an optional name to show,
// separated by tabs (lines without the name still load). A scan writes every MP3 address it finds into
// <data>/network.list; the player reads that list, so it never waits for the network when it starts. A scan also
// stores each new file's picture as <data>/mcovers/<name>.jpg (the one inside the MP3, else its folder's: cover,
// folder, front, album, or the first picture there) and its tags in <data>/tags.cache. A file is read for both in one
// request, and only while one of the two is missing.
//
// A scan runs in a thread of its own: add, del and scan start it and return at once, netfs_progress tells how far it
// is. One scan at a time. network.list is replaced only when a scan is complete.
#ifndef NETFS_H
#define NETFS_H
#include <stddef.h>
#include <stdint.h>

/* For web folders: fetches a page, returns the HTTP status. Set before the first scan. */
extern long (*netfs_http_get)(const char *url, char *out, size_t cap);

/* For the pictures of a web folder: a file's first bytes, see http_head_bytes. */
extern long (*netfs_http_bytes)(const char *url, char *out, size_t cap, size_t *len, int tag_only);

/* Optional: stores a picture as `base`.jpg or `base`.png and returns 1. Without it the bytes go to `base`.jpg as they are. */
extern int (*netfs_art_store)(const char *base, const unsigned char *data, unsigned long len);

/* For Jellyfin and DLNA: a request with header lines and an optional POST body, see http_request. */
extern long (*netfs_http_req)(const char *url, const char *const *headers, const char *post_body, char *out, size_t cap, size_t *len);

void netfs_init(const char *data_dir);

/* Each writes JSON into `out` and returns its length. On failure the JSON is {"error":"..."} and the length is negative. */
int netfs_hosts(char *out, size_t cap);                       /* [{"ip":"..","name":".."}]: who in this /24 answers on port 445 */
int netfs_shares(const char *host, const char *user, const char *pass, char *out, size_t cap);          /* ["Music", ...] */
int netfs_dirs(const char *host, const char *share, const char *path, const char *user, const char *pass,
               char *out, size_t cap);                        /* {"dirs":[...],"files":N}: N MP3 files right here */
/* [{"url":"..","user":"..","kind":"smb|web|jellyfin|dlna","label":".."}]: never the passwords. The label is what a
   person reads: "share/folder on host", "host/path", the media server's name. */
int netfs_sources(char *out, size_t cap);
/* These three start a scan: {"started":true}, an error while one runs. `name`: what the lists call the source ("" for
   its address). */
int netfs_add(const char *url, const char *user, const char *pass, const char *name, char *out, size_t cap);
int netfs_del(int n, char *out, size_t cap);
int netfs_del_named(int n, const char *name, char *out, size_t cap);   /* only while source n has this label ("": any) */
int netfs_scan(char *out, size_t cap);
/* {"running":true,"source":"<label>","done":2,"of":5,"files":1234,"errors":[...]} while a scan runs (files: found so
   far), {"running":false,"files":N,"errors":[...]} for the last one. */
int netfs_progress(char *out, size_t cap);

/* Sources besides smb:// and http(s):// folders: "jellyfin+http(s)://server" with the user's name as user and
   "userId:accessToken" as password (jellyfin.c), and "dlna+<control address>#<object id>" (dlna.c). */

/* For jellyfin.c and dlna.c. An entry of network.list for a file a media server describes (music.h, MUSIC_SEP):
   "Artist - Title" (Title alone without an artist), its folder, its length in seconds (0: unknown), artist, album,
   genre, its address. Returns it allocated, NULL when the address is unusable. */
char *netfs_entry(const char *artist, const char *title, const char *folder, long secs, const char *album,
                  const char *genre, const char *url);
int netfs_art_missing(const char *entry);                    /* 1 while the entry has no picture in mcovers/ */
void netfs_art_write(const char *entry, const uint8_t *img, size_t len);
size_t netfs_jstr(char *out, size_t o, size_t cap, const char *s);   /* a JSON string at out + o; the new length */
int netfs_fail(char *out, size_t cap, const char *why);      /* {"error":"why"}, its length negative */

/* The tags of files, <data>/tags.cache: a line per file, its address, artist, album and genre separated by tabs.
   Safe from any thread. get returns 1 when the address is known (its fields may be ""); NULL fields are not filled.
   save writes the file when something changed. */
int netfs_tags_get(const char *addr, char *artist, char *album, char *genre, size_t cap);
void netfs_tags_put(const char *addr, const char *artist, const char *album, const char *genre);
void netfs_tags_save(void);

/* An MP3 on a share, "smb://host/share/path": the user and password of the source it belongs to are used. */
typedef struct nf_file nf_file;
nf_file *netfs_fopen(const char *url, char *err, size_t cap);
size_t netfs_fread(nf_file *f, void *buf, size_t n);
int netfs_fseek(nf_file *f, int64_t off, int whence);         /* 0 from the start, 1 from here, 2 from the end */
int64_t netfs_ftell(nf_file *f);
void netfs_fclose(nf_file *f);

/* The next href="..." of a page from *p on, into `href`; 0 when there is none. */
int netfs_next_link(const char **p, char *href, size_t cap);
/* What a link of a folder page is: 0 nothing of ours, 1 an MP3 file, 2 a subfolder. */
int netfs_link_kind(const char *href);
#endif
