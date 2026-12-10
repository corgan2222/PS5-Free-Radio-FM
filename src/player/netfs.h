// netfs: music from network folders. SMB shares through libsmb2, and plain web folders (a page of links to MP3 files).
// The sources stand in <data>/network.txt, one per line: address, user, password, separated by tabs. A scan writes
// every MP3 address it finds into <data>/network.list; the player reads that list, so it never waits for the network
// when it starts. A scan also stores each new file's picture as <data>/mcovers/<name>.jpg: the one inside the MP3,
// else its folder's (cover, folder, front, album, or the first picture there).
#ifndef NETFS_H
#define NETFS_H
#include <stddef.h>
#include <stdint.h>

/* For web folders: fetches a page, returns the HTTP status. Set before the first scan. */
extern long (*netfs_http_get)(const char *url, char *out, size_t cap);

/* For the pictures of a web folder: a file's first bytes, see vr_http_bytes. */
extern long (*netfs_http_bytes)(const char *url, char *out, size_t cap, size_t *len, int tag_only);

/* Optional: stores a picture as `base`.jpg or `base`.png and returns 1. Without it the bytes go to `base`.jpg as they are. */
extern int (*netfs_art_store)(const char *base, const unsigned char *data, unsigned long len);

void netfs_init(const char *data_dir);

/* Each writes JSON into `out` and returns its length. On failure the JSON is {"error":"..."} and the length is negative. */
int netfs_hosts(char *out, size_t cap);                       /* [{"ip":"..","name":".."}]: who in this /24 answers on port 445 */
int netfs_shares(const char *host, const char *user, const char *pass, char *out, size_t cap);          /* ["Music", ...] */
int netfs_dirs(const char *host, const char *share, const char *path, const char *user, const char *pass,
               char *out, size_t cap);                        /* {"dirs":[...],"files":N}: N MP3 files right here */
int netfs_sources(char *out, size_t cap);                     /* [{"url":"..","user":".."}]: never the passwords */
int netfs_add(const char *url, const char *user, const char *pass, char *out, size_t cap);              /* then scans */
int netfs_del(int n, char *out, size_t cap);                  /* then scans */
int netfs_scan(char *out, size_t cap);                        /* {"files":N,"errors":[...]} */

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
