// The stream reader and the plain HTTP requests, see audio_stream.h.
//
// An MP3 over http or https: a receiving thread (libcurl) takes the ICY metadata out of the bytes and queues the
// audio in a byte ring (as_core.c); dr_mp3 reads from the ring in the caller's thread. A full ring holds the transfer
// back, an empty one holds the decoder back. Files on the PS5 and on a share are read by dr_mp3 itself.
#include <curl/curl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#define DR_MP3_IMPLEMENTATION
#include "../third_party/dr_mp3.h"
#include "as_core.h"
#include "audio_stream.h"
#include "cacert_pem.h"
#include "hls_aac.h"
#include "id3art.h"
#include "m3u.h"
#include "netfs.h"
#include "radio_version.h"
#include "soundcloud.h"

#define RING_BYTES (128u * 1024)       /* about 8 s of a 128 kbit/s station */
#define START_BYTES 4096u              /* audio queued before the decoder starts */
#define START_WAIT_MS 15000            /* connection, TLS and the first audio */
#define STALL_MS 5000                  /* the decoder waits this long for more bytes before the stream counts as ended */
#define PLAYLIST_MAX 16384
#define ERROR_MAX 200

/* Shoutcast sends its status page instead of audio to an agent that calls itself Mozilla. */
#define STATION_AGENT "Free-Radio-FM/" RADIO_VERSION " (internet radio player)"
#define BROWSER_AGENT "Mozilla/5.0 (PlayStation 5) Free-Radio-FM/" RADIO_VERSION
/* Public names are looked up over HTTPS: a PS5 set up for homebrew often has a DNS server that blocks or redirects
   names (Sony's, among others), and its own resolver gives no way around that. A name only the home network knows
   (url_host_is_local) cannot be found that way, so it goes to the system's resolver. */
#ifndef AS_DOH_URL
#define AS_DOH_URL "https://1.1.1.1/dns-query"
#endif

// ---- the error text, one per thread ----

static pthread_key_t g_error_key;
static pthread_once_t g_error_once = PTHREAD_ONCE_INIT;
static void error_key_make(void) { pthread_key_create(&g_error_key, free); }

static char *error_text(void) {
    pthread_once(&g_error_once, error_key_make);
    char *t = pthread_getspecific(g_error_key);
    if (!t && (t = calloc(1, ERROR_MAX))) pthread_setspecific(g_error_key, t);
    return t;
}

static void fail(const char *fmt, ...) {
    char *t = error_text();
    if (!t) return;
    va_list a;
    va_start(a, fmt);
    vsnprintf(t, ERROR_MAX, fmt, a);
    va_end(a);
}

const char *as_error(void) {
    const char *t = error_text();
    return t ? t : "out of memory";
}

// ---- curl ----

static void curl_start(void) { curl_global_init(CURL_GLOBAL_DEFAULT); }

static void http_setup(CURL *c, const char *url, const char *agent) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    static const struct curl_blob roots = { (void *)CACERT_PEM, sizeof CACERT_PEM - 1, CURL_BLOB_NOCOPY };
    pthread_once(&once, curl_start);
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_USERAGENT, agent);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_CAINFO_BLOB, &roots);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    if (AS_DOH_URL[0] && !url_host_is_local(url)) curl_easy_setopt(c, CURLOPT_DOH_URL, AS_DOH_URL);
}

// ---- plain requests ----

struct sink { char *p; size_t len, cap; };

/* Collects a body; one that does not fit stops the transfer. */
static size_t sink_write(char *d, size_t size, size_t count, void *ud) {
    struct sink *s = ud;
    size_t n = size * count;
    if (s->len + n + 1 > s->cap) return 0;
    memcpy(s->p + s->len, d, n);
    s->len += n;
    s->p[s->len] = 0;
    return n;
}

static long perform_into(CURL *c, struct sink *s) {
    long status = -1;
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, sink_write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, s);
    if (curl_easy_perform(c) == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    return status;
}

/* curl calls this about once a second, also while it resolves or connects: a cleared flag ends the transfer. */
static int still_wanted(void *ud, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d) {
    (void)a; (void)b; (void)c; (void)d;
    return !*(const volatile int *)ud;
}

long http_fetch_while(void **keep, const volatile int *alive, const char *url, char *out, size_t cap, size_t *len) {
    CURL *c = *keep ? *keep : curl_easy_init();
    if (len) *len = 0;
    if (!c) return -1;
    *keep = c;
    if (cap < 2) return -1;
    struct sink s = { out, 0, cap };
    out[0] = 0;
    curl_easy_reset(c);                          /* the connection stays, the options go */
    http_setup(c, url, BROWSER_AGENT);
    if (alive) {
        curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, still_wanted);
        curl_easy_setopt(c, CURLOPT_XFERINFODATA, (void *)alive);
    }
    long status = perform_into(c, &s);
    if (len) *len = s.len;
    return status;
}

long http_fetch(void **keep, const char *url, char *out, size_t cap, size_t *len) {
    return http_fetch_while(keep, NULL, url, out, cap, len);
}

void http_keep_close(void **keep) {
    if (*keep) curl_easy_cleanup(*keep);
    *keep = NULL;
}

long http_get(const char *url, char *out, size_t cap) {
    void *keep = NULL;
    long status = http_fetch(&keep, url, out, cap, NULL);
    http_keep_close(&keep);
    return status;
}

long http_request(const char *url, const char *const *headers, const char *post_body, char *out, size_t cap, size_t *len) {
    if (len) *len = 0;
    if (cap < 2) return -1;
    CURL *c = curl_easy_init();
    struct curl_slist *lines = curl_slist_append(NULL, "Expect:");   /* send a body at once, no "100 Continue" first */
    for (; headers && *headers; headers++) lines = curl_slist_append(lines, *headers);
    long status = -1;
    if (c && lines) {
        struct sink s = { out, 0, cap };
        out[0] = 0;
        http_setup(c, url, BROWSER_AGENT);
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, lines);
        if (post_body) curl_easy_setopt(c, CURLOPT_POSTFIELDS, post_body);
        status = perform_into(c, &s);
        if (len) *len = s.len;
    }
    if (c) curl_easy_cleanup(c);
    curl_slist_free_all(lines);
    return status;
}

struct head { uint8_t *p; size_t len, cap; int id3_only; };

static size_t head_write(char *d, size_t size, size_t count, void *ud) {
    struct head *h = ud;
    size_t n = size * count, take = n < h->cap - h->len ? n : h->cap - h->len;
    memcpy(h->p + h->len, d, take);
    h->len += take;
    if (take < n) return 0;                      /* full */
    if (h->id3_only && h->len >= 10) {
        size_t tag = id3_tag_size(h->p);
        if (!tag || h->len >= tag) return 0;     /* no tag, or the whole tag is here */
    }
    return n;
}

long http_head_bytes(const char *url, char *out, size_t cap, size_t *len, int id3_only) {
    struct head h = { (uint8_t *)out, 0, cap, id3_only };
    long status = -1;
    *len = 0;
    CURL *c = curl_easy_init();
    if (!c || !cap) { if (c) curl_easy_cleanup(c); return -1; }
    char range[48];
    http_setup(c, url, BROWSER_AGENT);
    if (id3_only) {                              /* a server that knows ranges sends no more than this */
        snprintf(range, sizeof range, "0-%zu", cap - 1);
        curl_easy_setopt(c, CURLOPT_RANGE, range);
    }
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, head_write);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &h);
    curl_easy_perform(c);                        /* stopping early is an error for curl, not here */
    if (h.len) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(c);
    *len = h.len;
    return status;
}

// ---- receiving an MP3 over http ----

struct receiver {
    CURL *curl;
    struct curl_slist *request_lines, *ok_lines;
    pthread_t thread;
    int running;
    volatile int stop;
    struct byte_ring ring;
    struct icy_filter icy;                      /* the receiving thread's */
    unsigned titles_seen;
    char title[256];                            /* under ring.lock */
    uint64_t content_length;                    /* set by the headers, before the first audio */
    int ranges;                                 /* the server announced Accept-Ranges: bytes */
    int code;                                   /* the status of the last response's first line */
    CURLcode result;                            /* set before the ring is marked done */
    long status;
};

static int queue_audio(void *ud, const uint8_t *p, size_t n) {
    return ring_write(&((struct receiver *)ud)->ring, p, n);
}

static void set_title(struct receiver *r, const char *t) {
    pthread_mutex_lock(&r->ring.lock);
    snprintf(r->title, sizeof r->title, "%s", t);
    pthread_mutex_unlock(&r->ring.lock);
}

static size_t on_body(char *d, size_t size, size_t count, void *ud) {
    struct receiver *r = ud;
    size_t n = size * count;
    if (icy_feed(&r->icy, (const uint8_t *)d, n, queue_audio, r)) return 0;
    if (r->icy.titles != r->titles_seen) {
        r->titles_seen = r->icy.titles;
        set_title(r, r->icy.title);
    }
    return n;
}

static size_t on_header(char *line, size_t size, size_t count, void *ud) {
    struct receiver *r = ud;
    size_t n = size * count;
    char v[256];
    if (header_is_status(line, n)) {             /* a new response: what came before was a redirect's */
        const char *sp = memchr(line, ' ', n);
        icy_start(&r->icy, 0);
        r->content_length = 0;
        r->ranges = 0;
        r->code = sp ? atoi(sp + 1) : 0;
    } else if (header_value(line, n, "accept-ranges", v, sizeof v)) {
        r->ranges = !strcasecmp(v, "bytes");
    } else if (header_value(line, n, "icy-metaint", v, sizeof v)) {
        long every = strtol(v, NULL, 10);
        if (every > 0 && every < (1L << 24)) icy_start(&r->icy, (unsigned)every);
    } else if (header_value(line, n, "content-length", v, sizeof v)) {
        r->content_length = strtoull(v, NULL, 10);
    } else if (header_value(line, n, "icy-name", v, sizeof v) && v[0]) {
        set_title(r, v);
    }
    return n;
}

/* curl calls this about once a second, also while nothing arrives: the way to end a silent connection. */
static int on_progress(void *ud, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d) {
    (void)a; (void)b; (void)c; (void)d;
    return ((struct receiver *)ud)->stop;
}

static void *receive(void *arg) {
    struct receiver *r = arg;
    r->result = curl_easy_perform(r->curl);
    curl_easy_getinfo(r->curl, CURLINFO_RESPONSE_CODE, &r->status);
    ring_writer_done(&r->ring);
    return NULL;
}

static void receiver_free(struct receiver *r) {
    r->stop = 1;
    ring_reader_gone(&r->ring);
    if (r->running) pthread_join(r->thread, NULL);
    if (r->curl) curl_easy_cleanup(r->curl);
    curl_slist_free_all(r->request_lines);
    curl_slist_free_all(r->ok_lines);
    ring_free(&r->ring);
    free(r);
}

/* Starts the transfer of `url`, from byte `from` on. A station asks for ICY titles; `title` is what as_title shows
   until one comes. */
static struct receiver *receiver_start(const char *url, int station, const char *title, uint64_t from) {
    struct receiver *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    if (ring_init(&r->ring, RING_BYTES) || !(r->curl = curl_easy_init())) { receiver_free(r); return NULL; }
    snprintf(r->title, sizeof r->title, "%s", title);
    http_setup(r->curl, url, station ? STATION_AGENT : BROWSER_AGENT);
    if (station) r->request_lines = curl_slist_append(NULL, "Icy-MetaData: 1");
    r->ok_lines = curl_slist_append(NULL, "ICY 200 OK");   /* old Shoutcast servers answer with this status line */
    curl_easy_setopt(r->curl, CURLOPT_HTTPHEADER, r->request_lines);
    curl_easy_setopt(r->curl, CURLOPT_HTTP200ALIASES, r->ok_lines);
    curl_easy_setopt(r->curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(r->curl, CURLOPT_TCP_KEEPALIVE, 1L);
    curl_easy_setopt(r->curl, CURLOPT_HEADERFUNCTION, on_header);
    curl_easy_setopt(r->curl, CURLOPT_HEADERDATA, r);
    curl_easy_setopt(r->curl, CURLOPT_WRITEFUNCTION, on_body);
    curl_easy_setopt(r->curl, CURLOPT_WRITEDATA, r);
    curl_easy_setopt(r->curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(r->curl, CURLOPT_XFERINFOFUNCTION, on_progress);
    curl_easy_setopt(r->curl, CURLOPT_XFERINFODATA, r);
    if (from) {
        char range[32];
        snprintf(range, sizeof range, "%llu-", (unsigned long long)from);
        curl_easy_setopt(r->curl, CURLOPT_RANGE, range);   /* curl copies the text */
    }
    if (pthread_create(&r->thread, NULL, receive, r)) { receiver_free(r); return NULL; }
    r->running = 1;
    return r;
}

static size_t ring_source(void *ud, void *out, size_t n) {
    return ring_read(&((struct receiver *)ud)->ring, out, n, STALL_MS);
}

// ---- streams ----

struct as_stream {
    drmp3 mp3;
    int decoding;                               /* mp3 is initialised */
    nf_file *share;
    FILE *file;                                 /* a file on the PS5 opened from a byte on (as_open_at) */
    int64_t base;                               /* share or file: the byte dr_mp3 sees as the start */
    hls_t *hls;
    struct receiver *net;
    long length_ms;
    char title[256];                            /* the caller's copy */
    as_origin from;                             /* how to open it again elsewhere; from.how 0: not at all */
};

// ---- files on a share, or on the PS5 from a byte on ----

static size_t part_read(void *ud, void *out, size_t n) {
    as_stream *s = ud;
    return s->share ? netfs_fread(s->share, out, n) : fread(out, 1, n, s->file);
}
static drmp3_bool32 part_seek(void *ud, int offset, drmp3_seek_origin from) {
    as_stream *s = ud;
    int whence = from == DRMP3_SEEK_SET ? 0 : from == DRMP3_SEEK_CUR ? 1 : 2;
    int64_t to = offset + (whence ? 0 : s->base);
    if (s->share) return netfs_fseek(s->share, to, whence) == 0;
    return fseek(s->file, (long)to, whence == 0 ? SEEK_SET : whence == 1 ? SEEK_CUR : SEEK_END) == 0;
}
static drmp3_bool32 part_tell(void *ud, drmp3_int64 *at) {
    as_stream *s = ud;
    *at = (s->share ? netfs_ftell(s->share) : (int64_t)ftell(s->file)) - s->base;
    return *at >= 0;
}

static long length_of(const drmp3 *m, uint64_t bytes) {
    return mp3_length_ms(m->totalPCMFrameCount, m->sampleRate, m->decoder.header, bytes, m->streamStartOffset);
}

/* A file from byte `from` on; at 0 its length is measured. */
static int open_file(as_stream *s, const char *path, uint64_t from) {
    s->base = (int64_t)from;
    if (!strncmp(path, "smb://", 6)) {
        char why[ERROR_MAX] = "";
        if (!(s->share = netfs_fopen(path, why, sizeof why))) {
            fail("%s", why[0] ? why : "the file on the share cannot be opened");
            return -1;
        }
    } else if (from && !(s->file = fopen(path, "rb"))) {
        fail("the file is missing");
        return -1;
    }
    if (s->share || s->file) {
        if ((from && !part_seek(s, 0, DRMP3_SEEK_SET)) || !drmp3_init(&s->mp3, part_read, part_seek, part_tell, NULL, s, NULL)) {
            fail("the file is not MP3 audio");
            return -1;
        }
        if (!from) s->length_ms = length_of(&s->mp3, s->mp3.streamLength);   /* counting the frames would read the whole file */
    } else {
        if (!drmp3_init_file(&s->mp3, path, NULL)) {
            fail("the file is missing or not MP3 audio");
            return -1;
        }
        unsigned rate = s->mp3.sampleRate ? s->mp3.sampleRate : 1;
        s->length_ms = (long)(drmp3_get_pcm_frame_count(&s->mp3) * 1000 / rate);
    }
    s->decoding = 1;
    return 0;
}

/* An MP3 over http(s), from byte `from` on: then the server must answer with that part (206). */
static int open_http(as_stream *s, const char *url, int station, const char *title, uint64_t from) {
    char host[256];
    if (!title[0]) {                             /* until the server names the station: its host */
        const char *h = strstr(url, "://");
        h = h ? h + 3 : url;
        snprintf(host, sizeof host, "%.*s", (int)strcspn(h, "/:?"), h);
        title = host;
    }
    if (!(s->net = receiver_start(url, station, title, from))) {
        fail("out of memory for the connection");
        return -1;
    }
    struct receiver *r = s->net;
    size_t have = ring_wait_for(&r->ring, START_BYTES, START_WAIT_MS);
    if (have && from && r->code != 206) {       /* the whole file again: the server ignored the range */
        fail("the server did not send the part asked for (HTTP %d)", r->code);
        return -1;
    }
    if (!have) {
        pthread_mutex_lock(&r->ring.lock);
        int done = r->ring.writer_done;
        pthread_mutex_unlock(&r->ring.lock);
        if (!done) fail("no audio arrived within 15 seconds");
        else if (r->result == CURLE_HTTP_RETURNED_ERROR) fail("the server answered HTTP %ld", r->status);
        else if (r->result != CURLE_OK) fail("the address cannot be reached (%s)", curl_easy_strerror(r->result));
        else fail("the server sent no audio");
        return -1;
    }
    if (!drmp3_init(&s->mp3, ring_source, NULL, NULL, NULL, r, NULL)) {   /* no seek: a stream goes one way */
        fail("the address does not send MP3 audio");
        return -1;
    }
    s->decoding = 1;
    if (!s->length_ms) s->length_ms = length_of(&s->mp3, r->content_length);   /* a station sends no length */
    return 0;
}

/* How a stream that just opened from its start can be opened again at another position (as_open_at). `address`: the
   entry's address, after a station playlist; for SoundCloud the track's page, since its media address is signed. */
static void origin_note(as_stream *s, const char *address, int sc) {
    as_origin *o = &s->from;
    snprintf(o->address, sizeof o->address, "%s", address);
    o->sc = sc;
    o->length_ms = s->length_ms;
    if (s->hls) { o->how = sc ? AS_SEEK_HLS : AS_SEEK_NONE; return; }
    if (!s->decoding) return;
    o->audio_start = s->mp3.streamStartOffset;
    if (s->net) {
        if (jf_is_stream(address)) o->how = AS_SEEK_JELLYFIN;
        else if (s->net->ranges && s->net->content_length && s->length_ms > 0) { o->how = AS_SEEK_RANGE; o->bytes = s->net->content_length; }
    } else if (s->mp3.streamLength != DRMP3_UINT64_MAX && s->length_ms > 0) {
        o->how = AS_SEEK_FILE;
        o->bytes = s->mp3.streamLength;
    }
    if (o->bytes && o->bytes <= o->audio_start) o->how = AS_SEEK_NONE;
}

int as_origin_of(const as_stream *s, as_origin *o) {
    if (!s->from.how) return 0;
    *o = s->from;
    return 1;
}

as_stream *as_open_at(const as_origin *o, long start_ms, unsigned *rate, unsigned *channels, long *at_ms) {
    char resolved[1024], url[2200], sc_name[256] = "";
    const char *address = o->address;
    int hls = 0, rc = -1;
    long known_ms = 0;
    *at_ms = start_ms;
    if (o->sc) {                                 /* a new signed address for the same track */
        if (sc_resolve(address, resolved, sizeof resolved, sc_name, sizeof sc_name, &hls, &known_ms) || hls != (o->how == AS_SEEK_HLS)) {
            fail("SoundCloud gave no playable address for this page");
            return NULL;
        }
        address = resolved;
    }
    as_stream *s = calloc(1, sizeof *s);
    if (!s) { fail("out of memory"); return NULL; }
    s->from = *o;
    s->length_ms = o->length_ms;
    snprintf(s->title, sizeof s->title, "%s", sc_name);
    uint64_t byte = mp3_byte_at(o->audio_start, o->bytes, o->length_ms, start_ms);
    if (o->how == AS_SEEK_FILE) rc = open_file(s, address, byte);
    else if (o->how == AS_SEEK_RANGE) rc = open_http(s, address, !o->sc, sc_name, byte);
    else if (o->how == AS_SEEK_JELLYFIN) {
        if (jf_url_at(address, start_ms, url, sizeof url)) fail("the address is too long");
        else rc = open_http(s, url, 1, "", 0);
    } else if (o->how == AS_SEEK_HLS) {
        rc = (s->hls = hls_open(address, start_ms, rate, channels, at_ms)) ? 0 : -1;
        if (rc) fail("the AAC playlist could not be read from there");
    } else fail("this stream cannot be started elsewhere");
    if (rc) { as_close(s); return NULL; }
    s->length_ms = o->length_ms;                 /* what open_* measured from here on is a remainder */
    if (s->decoding) {                           /* an HLS stream set both in hls_open */
        const drmp3 *m = &s->mp3;
        *rate = m->sampleRate;
        *channels = m->channels;
    }
    return s;
}

as_stream *as_open(const char *address, unsigned *rate, unsigned *channels) {
    char resolved[1024], playlist_entry[1024], sc_name[256] = "";
    int hls = 0, is_file = address[0] == '/' || !strncmp(address, "smb://", 6);
    long known_ms = 0;
    if (!is_file && !strncmp(address, "http", 4) && m3u_is_list(address)) {   /* a station's playlist: its stream */
        char *text = malloc(PLAYLIST_MAX);
        int found = text && http_get(address, text, PLAYLIST_MAX) == 200 &&
                    m3u_first_stream(text, playlist_entry, sizeof playlist_entry);
        free(text);
        if (!found) { fail("the playlist at this address names no stream"); return NULL; }
        address = playlist_entry;
    }
    const char *page = address;                  /* what as_open_at opens again */
    if (!is_file && sc_is_soundcloud(address)) {
        if (sc_resolve(address, resolved, sizeof resolved, sc_name, sizeof sc_name, &hls, &known_ms)) {
            fail("SoundCloud gave no playable address for this page");
            return NULL;
        }
        address = resolved;
    }
    if (!is_file && strncmp(address, "http://", 7) && strncmp(address, "https://", 8)) {
        fail("this kind of address cannot be played");
        return NULL;
    }
    as_stream *s = calloc(1, sizeof *s);
    if (!s) { fail("out of memory"); return NULL; }
    s->length_ms = known_ms;
    int rc;
    long at_ms = 0;
    if (is_file) rc = open_file(s, address, 0);
    else if (hls) {
        rc = (s->hls = hls_open(address, 0, rate, channels, &at_ms)) ? 0 : -1;
        if (rc) fail("the AAC playlist could not be read");
        snprintf(s->title, sizeof s->title, "%s", sc_name);
    } else rc = open_http(s, address, !sc_name[0], sc_name, 0);
    if (rc) { as_close(s); return NULL; }
    origin_note(s, page, !is_file && sc_is_soundcloud(page));
    if (s->decoding) {                           /* an HLS stream set both in hls_open */
        const drmp3 *m = &s->mp3;
        *rate = m->sampleRate;
        *channels = m->channels;
    }
    return s;
}

long as_read(as_stream *s, int16_t *pcm, long frames) {
    if (frames <= 0) return 0;
    if (s->hls) return hls_read(s->hls, pcm, frames);
    return (long)drmp3_read_pcm_frames_s16(&s->mp3, (drmp3_uint64)frames, pcm);
}

const char *as_title(as_stream *s) {
    if (s->net) {
        pthread_mutex_lock(&s->net->ring.lock);
        memcpy(s->title, s->net->title, sizeof s->title);
        pthread_mutex_unlock(&s->net->ring.lock);
    }
    return s->title;
}

long as_length_ms(as_stream *s) { return s->length_ms; }

void as_close(as_stream *s) {
    if (!s) return;
    if (s->decoding) drmp3_uninit(&s->mp3);
    if (s->net) receiver_free(s->net);
    if (s->share) netfs_fclose(s->share);
    if (s->file) fclose(s->file);
    hls_close(s->hls);
    free(s);
}
