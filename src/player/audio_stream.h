/* Opens an address and delivers decoded PCM, and makes the plain HTTP requests the rest of the player needs.
 *
 * Addresses: a file on the PS5 (/...), an MP3 on a network share (smb://...), a playlist (.m3u or .pls over http or
 * https: its first stream), a SoundCloud track page, and an MP3 over http or https: a station (with ICY titles) or a
 * file from a web server. All functions may run in several threads at once; one stream belongs to one thread. */
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct as_stream as_stream;

/* Opens `address`. On success *rate and *channels describe the PCM that as_read delivers. NULL on failure; then
   as_error tells why. */
as_stream *as_open(const char *address, unsigned *rate, unsigned *channels);
/* Up to `frames` interleaved int16 frames into `pcm`. Returns how many; 0 at the end or when the connection is gone;
   AS_WAIT when an HLS stream has had nothing for a second but may still go on: call again. */
#define AS_WAIT (-1L)
long as_read(as_stream *s, int16_t *pcm, long frames);
/* What plays: a station's current song (or its name, or its host), a SoundCloud track's name, "" for a file. */
const char *as_title(as_stream *s);
/* The playing time in ms; 0 for a station or when it is not known. */
long as_length_ms(as_stream *s);
void as_close(as_stream *s);

/* Seeking: a stream is opened anew at the position, so that the one playing goes on until the new one is ready.
   A file on the PS5 or a share, and an MP3 over http(s) whose server announced byte ranges, start at the byte the bit
   rate gives (exact for a constant bit rate); a Jellyfin stream, which the server transcodes, starts with
   startTimeTicks; SoundCloud's HLS at the segment that holds the position. A station cannot be sought. */
enum { AS_SEEK_NONE, AS_SEEK_FILE, AS_SEEK_RANGE, AS_SEEK_JELLYFIN, AS_SEEK_HLS };
typedef struct {
    char address[2100];         /* the entry's address; for SoundCloud the track's page, resolved again */
    int how, sc;                /* AS_SEEK_*; 1 for a SoundCloud page */
    uint64_t bytes, audio_start;   /* an MP3's size and where its audio starts, in bytes */
    long length_ms;
} as_origin;
/* 1 when `s` can be opened again elsewhere; then *o says how. It reads only what as_open set. */
int as_origin_of(const as_stream *s, as_origin *o);
/* Opens the stream `o` describes at about `start_ms`: *at_ms gets the position its first frame is at. As as_open
   otherwise; it may take as long. */
as_stream *as_open_at(const as_origin *o, long start_ms, unsigned *rate, unsigned *channels, long *at_ms);
/* Why the calling thread's last as_open failed, as a short English sentence. */
const char *as_error(void);

/* One GET into `out` (always NUL-terminated). Returns the HTTP status, -1 on failure or when the body does not fit. */
long http_get(const char *url, char *out, size_t cap);
/* The same over a connection kept in *keep for the next call (start with NULL, end with http_keep_close); the body's
   length goes into *len when `len` is not NULL. */
long http_fetch(void **keep, const char *url, char *out, size_t cap, size_t *len);
/* http_fetch that gives up within about a second once *alive is 0 (then it returns -1). */
long http_fetch_while(void **keep, const volatile int *alive, const char *url, char *out, size_t cap, size_t *len);
void http_keep_close(void **keep);
/* The body's first bytes, at most `cap`, their count in *len. With `id3_only` the transfer ends as soon as the file's
   ID3v2 tag is complete, or at once when it has none. Returns the HTTP status, -1 when nothing arrived. */
long http_head_bytes(const char *url, char *out, size_t cap, size_t *len, int id3_only);
/* One request with extra header lines (`headers`: complete lines, NULL-terminated, may be NULL) and, when `post_body`
   is not NULL, a POST of that text. The answer goes into `out` as with http_fetch. Returns the HTTP status, or -1. */
long http_request(const char *url, const char *const *headers, const char *post_body, char *out, size_t cap, size_t *len);
