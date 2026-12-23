/* The part of libcurl's easy interface that audio_stream.c uses, on top of Windows' own WinHTTP (curl_winhttp.c).
 * Names and meaning are libcurl's; the numbers are not. */
#pragma once
#include <stddef.h>

typedef void CURL;
typedef long long curl_off_t;
typedef enum { CURLE_OK, CURLE_FAILED, CURLE_COULDNT_CONNECT, CURLE_WRITE_ERROR, CURLE_HTTP_RETURNED_ERROR,
               CURLE_ABORTED_BY_CALLBACK, CURLE_OPERATION_TIMEDOUT } CURLcode;
struct curl_slist { char *data; struct curl_slist *next; };
struct curl_blob { void *data; size_t len; unsigned flags; };
#define CURL_BLOB_NOCOPY 0u
#define CURL_GLOBAL_DEFAULT 0L

typedef enum {
    CURLOPT_URL, CURLOPT_USERAGENT, CURLOPT_HTTPHEADER, CURLOPT_POSTFIELDS, CURLOPT_RANGE,
    CURLOPT_WRITEFUNCTION, CURLOPT_WRITEDATA, CURLOPT_HEADERFUNCTION, CURLOPT_HEADERDATA,
    CURLOPT_XFERINFOFUNCTION, CURLOPT_XFERINFODATA, CURLOPT_NOPROGRESS, CURLOPT_TIMEOUT, CURLOPT_CONNECTTIMEOUT,
    CURLOPT_FAILONERROR, CURLOPT_MAXREDIRS,
    /* taken and ignored: WinHTTP does this by itself, or has nothing like it */
    CURLOPT_NOSIGNAL, CURLOPT_PROTOCOLS_STR, CURLOPT_REDIR_PROTOCOLS_STR, CURLOPT_FOLLOWLOCATION, CURLOPT_CAINFO_BLOB,
    CURLOPT_SSL_VERIFYPEER, CURLOPT_SSL_VERIFYHOST, CURLOPT_DOH_URL, CURLOPT_ACCEPT_ENCODING, CURLOPT_HTTP200ALIASES,
    CURLOPT_TCP_KEEPALIVE
} CURLoption;
typedef enum { CURLINFO_RESPONSE_CODE } CURLINFO;

CURLcode curl_global_init(long flags);
CURL *curl_easy_init(void);
void curl_easy_reset(CURL *c);
void curl_easy_cleanup(CURL *c);
CURLcode curl_easy_setopt(CURL *c, CURLoption option, ...);
CURLcode curl_easy_perform(CURL *c);
CURLcode curl_easy_getinfo(CURL *c, CURLINFO info, ...);
const char *curl_easy_strerror(CURLcode code);
struct curl_slist *curl_slist_append(struct curl_slist *list, const char *line);
void curl_slist_free_all(struct curl_slist *list);
