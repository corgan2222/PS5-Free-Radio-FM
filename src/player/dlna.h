// dlna: the MP3 files of a UPnP / DLNA media server as a network source. A source is "dlna+<control address>#<object
// id>", the id URL-encoded; a scan browses that object's folders through the server's ContentDirectory. Requests go
// through netfs_http_req and netfs_http_get; finding servers is an SSDP M-SEARCH.
#ifndef DLNA_H
#define DLNA_H
#include <stddef.h>

/* Each writes JSON into `out` and returns its length, negative with {"error":"..."} on failure. */
int dlna_find(char *out, size_t cap);                         /* [{"name":"..","control":"http://.."}] */
int dlna_dirs(const char *control, const char *id, char *out, size_t cap);   /* {"dirs":[{"id":"..","title":".."}],"files":N} */

/* For a scan: the MP3 files below `src` ("<control address>#<object id>") as entries into files[*n..max). */
void dlna_scan(const char *src, char **files, int *n, int max, char *err, size_t ecap);

/* The XML pieces, pure functions. */
size_t dlna_unescape(const char *in, size_t len, char *out, size_t cap);   /* &amp; &lt; &gt; &quot; &apos; &#N; &#xN; */
/* The text of the first element `name` in [p, end), unescaped into out. Returns the place after it, NULL when there is none. */
const char *dlna_tag(const char *p, const char *end, const char *name, char *out, size_t cap);
/* From a device description fetched at `url`: its friendlyName and the ContentDirectory's control address. 0 when both are there. */
int dlna_desc(const char *xml, const char *url, char *name, size_t ncap, char *control, size_t ccap);
struct dlna_obj {
    int item;                                                 /* 1 an item, 0 a container */
    int secs;                                                 /* an item's length, 0 when unknown */
    char id[256], title[256], album[256], artist[256], genre[128], art[512];
    char res[1024];                                           /* an item's MP3 address, "" when it has none */
};
/* The next container or item of a DIDL-Lite text from *p on. Returns 0 when there is none. */
int dlna_next(const char **p, struct dlna_obj *o);
#endif
