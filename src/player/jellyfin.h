// jellyfin: the music of a Jellyfin server as a network source. The source keeps the server's address, the user's
// name and a sign-in token ("userId:accessToken"), never the password. Requests go through netfs_http_req.
#ifndef JELLYFIN_H
#define JELLYFIN_H
#include <stddef.h>

/* Each writes JSON into `out` and returns its length, negative with {"error":"..."} on failure. */
int jf_find(char *out, size_t cap);                           /* [{"address":"http://..","name":".."}]: servers on the LAN */
int jf_login(const char *server, const char *user, const char *password, char *out, size_t cap);   /* adds the source: as netfs_add */
int jf_qc_start(const char *server, char *out, size_t cap);  /* {"code":"..","secret":".."}: a Quick Connect request */
int jf_qc_poll(const char *server, const char *secret, char *out, size_t cap);   /* {"done":false}, or as netfs_add plus "done":true */

/* For a scan: every audio file of the server behind `server` ("http://host:8096") as entries into files[*n..max). */
void jf_scan(const char *server, const char *pass, char **files, int *n, int max, char *err, size_t ecap);
#endif
