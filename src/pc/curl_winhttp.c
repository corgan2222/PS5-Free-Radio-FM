// libcurl's easy interface as far as audio_stream.c needs it, on WinHTTP: see compat/curl/curl.h.
//
// WinHTTP checks certificates against Windows' own roots and follows redirects (never from https down to http).
// A transfer is synchronous; once a second a timer asks the caller's progress function, and closes the request when it
// says stop or the time is up: that ends whatever call is waiting in it.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <curl/curl.h>

typedef size_t (*data_fn)(char *, size_t, size_t, void *);
typedef int (*progress_fn)(void *, curl_off_t, curl_off_t, curl_off_t, curl_off_t);

struct easy {
    char *url, *agent, *range;                  /* copies, as libcurl makes them */
    const struct curl_slist *lines;
    const char *post;
    data_fn write, header;
    void *write_ud, *header_ud, *progress_ud;
    progress_fn progress;
    long quiet, timeout_s, connect_s, fail_on_error, redirects;
    long status;
    ULONGLONG started;
    PVOID volatile request;                     /* closed by whoever takes it out */
    volatile LONG why;                          /* a CURLcode the timer set */
};

static void set_text(char **at, const char *t) {
    free(*at);
    *at = t ? _strdup(t) : NULL;
}

CURLcode curl_global_init(long flags) { (void)flags; return CURLE_OK; }

void curl_easy_reset(CURL *h) {
    struct easy *e = h;
    set_text(&e->url, NULL);
    set_text(&e->agent, NULL);
    set_text(&e->range, NULL);
    memset(e, 0, sizeof *e);
    e->quiet = 1;
    e->connect_s = 60;
    e->redirects = 10;
}

CURL *curl_easy_init(void) {
    struct easy *e = calloc(1, sizeof *e);
    if (e) curl_easy_reset(e);
    return e;
}

void curl_easy_cleanup(CURL *h) {
    if (!h) return;
    curl_easy_reset(h);
    free(h);
}

CURLcode curl_easy_setopt(CURL *h, CURLoption o, ...) {
    struct easy *e = h;
    va_list a;
    va_start(a, o);
    switch (o) {
    case CURLOPT_URL: set_text(&e->url, va_arg(a, const char *)); break;
    case CURLOPT_USERAGENT: set_text(&e->agent, va_arg(a, const char *)); break;
    case CURLOPT_RANGE: set_text(&e->range, va_arg(a, const char *)); break;
    case CURLOPT_HTTPHEADER: e->lines = va_arg(a, const struct curl_slist *); break;
    case CURLOPT_POSTFIELDS: e->post = va_arg(a, const char *); break;
    case CURLOPT_WRITEFUNCTION: e->write = va_arg(a, data_fn); break;
    case CURLOPT_WRITEDATA: e->write_ud = va_arg(a, void *); break;
    case CURLOPT_HEADERFUNCTION: e->header = va_arg(a, data_fn); break;
    case CURLOPT_HEADERDATA: e->header_ud = va_arg(a, void *); break;
    case CURLOPT_XFERINFOFUNCTION: e->progress = va_arg(a, progress_fn); break;
    case CURLOPT_XFERINFODATA: e->progress_ud = va_arg(a, void *); break;
    case CURLOPT_NOPROGRESS: e->quiet = va_arg(a, long); break;
    case CURLOPT_TIMEOUT: e->timeout_s = va_arg(a, long); break;
    case CURLOPT_CONNECTTIMEOUT: e->connect_s = va_arg(a, long); break;
    case CURLOPT_FAILONERROR: e->fail_on_error = va_arg(a, long); break;
    case CURLOPT_MAXREDIRS: e->redirects = va_arg(a, long); break;
    default: break;
    }
    va_end(a);
    return CURLE_OK;
}

CURLcode curl_easy_getinfo(CURL *h, CURLINFO info, ...) {
    va_list a;
    va_start(a, info);
    *va_arg(a, long *) = ((struct easy *)h)->status;
    va_end(a);
    return CURLE_OK;
}

static void close_request(struct easy *e) {
    HINTERNET r = InterlockedExchangePointer(&e->request, NULL);
    if (r) WinHttpCloseHandle(r);
}

static void CALLBACK each_second(PVOID ud, BOOLEAN fired) {
    struct easy *e = ud;
    LONG why = CURLE_OK;
    (void)fired;
    if (e->timeout_s && GetTickCount64() - e->started > (ULONGLONG)e->timeout_s * 1000) why = CURLE_OPERATION_TIMEDOUT;
    else if (!e->quiet && e->progress && e->progress(e->progress_ud, 0, 0, 0, 0)) why = CURLE_ABORTED_BY_CALLBACK;
    if (!why) return;
    InterlockedCompareExchange(&e->why, why, CURLE_OK);
    close_request(e);
}

static wchar_t *wide(const char *t) {
    int n = MultiByteToWideChar(CP_UTF8, 0, t, -1, NULL, 0);
    wchar_t *w = n > 0 ? malloc((size_t)n * sizeof *w) : NULL;
    if (w) MultiByteToWideChar(CP_UTF8, 0, t, -1, w, n);
    return w;
}

static void add_line(HINTERNET r, const char *line) {
    const char *colon = strchr(line, ':');
    if (!colon || !colon[1]) return;             /* "Name:" takes a header out in libcurl; WinHTTP sends none of those */
    wchar_t *w = wide(line);
    if (w) WinHttpAddRequestHeaders(r, w, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    free(w);
}

/* The response's lines one by one, the way libcurl hands them over: each with its line end, an empty one last. */
static void hand_headers(struct easy *e, HINTERNET r) {
    DWORD bytes = 0;
    WinHttpQueryHeaders(r, WINHTTP_QUERY_RAW_HEADERS_CRLF, NULL, NULL, &bytes, NULL);
    wchar_t *w = e->header && bytes ? malloc(bytes + sizeof *w) : NULL;
    char *t = w ? malloc(bytes * 2 + 4) : NULL;
    if (t && WinHttpQueryHeaders(r, WINHTTP_QUERY_RAW_HEADERS_CRLF, NULL, w, &bytes, NULL)) {
        int n = WideCharToMultiByte(CP_UTF8, 0, w, (int)(bytes / sizeof *w), t, (int)bytes * 2, NULL, NULL);
        t[n > 0 ? n : 0] = 0;
        for (char *p = t, *end; (end = strstr(p, "\r\n")); p = end + 2) e->header(p, 1, (size_t)(end + 2 - p), e->header_ud);
    }
    free(t);
    free(w);
}

CURLcode curl_easy_perform(CURL *h) {
    struct easy *e = h;
    CURLcode rc = CURLE_COULDNT_CONNECT;
    HINTERNET session = NULL, server = NULL, r = NULL;
    HANDLE timer = NULL;
    wchar_t *url = e->url ? wide(e->url) : NULL, *agent = wide(e->agent ? e->agent : "Free-Radio-FM"), *host = NULL;
    char *buf = malloc(16384);
    URL_COMPONENTS u = { .dwStructSize = sizeof u, .dwHostNameLength = (DWORD)-1, .dwUrlPathLength = (DWORD)-1 };
    e->status = 0;
    e->why = CURLE_OK;
    e->started = GetTickCount64();
    if (!url || !agent || !buf || !WinHttpCrackUrl(url, 0, 0, &u)) { rc = CURLE_FAILED; goto out; }
    if (!(host = calloc(u.dwHostNameLength + 1, sizeof *host))) goto out;
    memcpy(host, u.lpszHostName, u.dwHostNameLength * sizeof *host);
    wchar_t *fragment = wcschr(u.lpszUrlPath, L'#');
    if (fragment) *fragment = 0;
    session = WinHttpOpen(agent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0);
    if (!session) goto out;
    int connect_ms = (int)e->connect_s * 1000;
    WinHttpSetTimeouts(session, connect_ms, connect_ms, 30000, 30000);
    if (!(server = WinHttpConnect(session, host, u.nPort, 0))) goto out;
    r = WinHttpOpenRequest(server, e->post ? L"POST" : L"GET", u.lpszUrlPath, NULL, NULL, NULL,
                           u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!r) goto out;
    DWORD redirects = (DWORD)e->redirects, unpack = WINHTTP_DECOMPRESSION_FLAG_ALL;
    WinHttpSetOption(r, WINHTTP_OPTION_MAX_HTTP_AUTOMATIC_REDIRECTS, &redirects, sizeof redirects);
    WinHttpSetOption(r, WINHTTP_OPTION_DECOMPRESSION, &unpack, sizeof unpack);
    if (e->post) add_line(r, "Content-Type: application/x-www-form-urlencoded");
    for (const struct curl_slist *l = e->lines; l; l = l->next) add_line(r, l->data);
    if (e->range) {
        char line[64];
        snprintf(line, sizeof line, "Range: bytes=%s", e->range);
        add_line(r, line);
    }
    e->request = r;
    if (!CreateTimerQueueTimer(&timer, NULL, each_second, e, 1000, 1000, WT_EXECUTEDEFAULT)) { timer = NULL; goto out; }
    DWORD post_len = e->post ? (DWORD)strlen(e->post) : 0;
    if (!WinHttpSendRequest(r, NULL, 0, (void *)e->post, post_len, post_len, 0) || !WinHttpReceiveResponse(r, NULL)) goto out;
    DWORD status = 0, size = sizeof status;
    WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &status, &size, NULL);
    e->status = (long)status;
    hand_headers(e, r);
    if (e->fail_on_error && status >= 400) { rc = CURLE_HTTP_RETURNED_ERROR; goto out; }
    for (;;) {
        DWORD got = 0;
        if (!WinHttpReadData(r, buf, 16384, &got)) { rc = CURLE_FAILED; break; }
        if (!got) { rc = CURLE_OK; break; }
        if (e->write && e->write(buf, 1, got, e->write_ud) != got) { rc = CURLE_WRITE_ERROR; break; }
    }
out:
    if (timer) DeleteTimerQueueTimer(NULL, timer, INVALID_HANDLE_VALUE);   /* waits for a call that is running */
    if (e->why) rc = (CURLcode)e->why;
    close_request(e);
    if (server) WinHttpCloseHandle(server);
    if (session) WinHttpCloseHandle(session);
    free(host);
    free(agent);
    free(url);
    free(buf);
    return rc;
}

const char *curl_easy_strerror(CURLcode c) {
    switch (c) {
    case CURLE_OK: return "no error";
    case CURLE_COULDNT_CONNECT: return "no connection";
    case CURLE_WRITE_ERROR: return "the transfer was stopped";
    case CURLE_HTTP_RETURNED_ERROR: return "the server answered with an error";
    case CURLE_ABORTED_BY_CALLBACK: return "stopped";
    case CURLE_OPERATION_TIMEDOUT: return "timed out";
    default: return "the transfer failed";
    }
}

struct curl_slist *curl_slist_append(struct curl_slist *list, const char *line) {
    struct curl_slist *n = calloc(1, sizeof *n), **end = &list;
    if (!n || !(n->data = _strdup(line))) { free(n); return NULL; }
    while (*end) end = &(*end)->next;
    *end = n;
    return list;
}

void curl_slist_free_all(struct curl_slist *l) {
    while (l) {
        struct curl_slist *next = l->next;
        free(l->data);
        free(l);
        l = next;
    }
}
