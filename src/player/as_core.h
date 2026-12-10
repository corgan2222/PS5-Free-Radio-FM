/* The parts of the stream reader that need neither network nor decoder: the byte queue between the receiving thread
 * and the decoder, the removal of ICY metadata from a station's bytes, header lines, and the length estimate of an
 * MP3. audio_stream.c uses them; tests/audio_stream_test.c checks them on the host. */
#pragma once
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>

/* A fixed-size byte queue for one writer thread and one reader thread. The writer waits while it is full, the reader
   while it is empty; either side can stop the other. */
struct byte_ring {
    uint8_t *data;
    size_t size, start, count;  /* bytes held: count, the oldest at data[start] */
    int writer_done;            /* nothing more will come */
    int reader_gone;            /* nobody reads any more: the writer gives up */
    pthread_mutex_t lock;
    pthread_cond_t changed;
};
int ring_init(struct byte_ring *r, size_t size);
void ring_free(struct byte_ring *r);
/* Appends all `n` bytes, waiting for room as long as the reader is there. 0, or -1 once the reader is gone. */
int ring_write(struct byte_ring *r, const uint8_t *p, size_t n);
/* Takes up to `n` bytes. Waits while the queue is empty and the writer is not done, at most `wait_ms` since the last
   byte arrived. Returns fewer than `n` only at the end or after that wait. */
size_t ring_read(struct byte_ring *r, uint8_t *p, size_t n, int wait_ms);
/* Waits until `want` bytes are held, the writer is done, or `wait_ms` passed. Returns the bytes held. */
size_t ring_wait_for(struct byte_ring *r, size_t want, int wait_ms);
void ring_writer_done(struct byte_ring *r);
void ring_reader_gone(struct byte_ring *r);

/* Shoutcast and Icecast metadata: after every `interval` audio bytes comes one length byte, then 16 x that many bytes
   of text such as  StreamTitle='Artist - Song';StreamUrl='';  padded with zero bytes. */
#define ICY_META_MAX (255 * 16)
struct icy_filter {
    unsigned interval;          /* 0: the stream carries no metadata */
    unsigned audio_left;        /* audio bytes before the next length byte */
    unsigned meta_left, meta_len;
    char meta[ICY_META_MAX + 1];
    char title[256];            /* the latest StreamTitle; "" until one came */
    unsigned titles;            /* counts the titles taken */
};
void icy_start(struct icy_filter *f, unsigned interval);
/* Passes the audio among `n` received bytes to `audio` and keeps the metadata. Returns 0, or -1 as soon as `audio`
   returns non-zero. */
int icy_feed(struct icy_filter *f, const uint8_t *p, size_t n, int (*audio)(void *ud, const uint8_t *p, size_t n),
             void *ud);
/* The StreamTitle of one metadata block into `out`. 1 when the block had one. A title may hold ' and ; itself: it
   ends at the "';" that the end of the block or the next "Key='" follows. */
int icy_title(const char *meta, size_t len, char *out, size_t cap);

/* When `line` (one header line, CR LF or not) is "<name>: value", the trimmed value goes into `out` and it returns 1. */
int header_value(const char *line, size_t len, const char *name, char *out, size_t cap);
/* 1 when the line starts a response ("HTTP/1.1 200 OK", "ICY 200 OK"): the headers before it were a redirect's. */
int header_is_status(const char *line, size_t len);

/* 1 when the host of `url` is one only the home network knows: a name without a dot, localhost, or one under .local,
   .lan, .home, .internal, .localdomain or .home.arpa; also an IP address. Such names go to the system's resolver, all
   others to DNS over HTTPS. */
int url_host_is_local(const char *url);

/* An MP3's playing time in ms without reading it through: from its frame count when an Xing or Info header gave one
   (`pcm_frames`, UINT64_MAX when not), else from `bytes` - `audio_start` at the bit rate of the first frame header
   `frame` (exact for a constant bit rate). 0 when neither is known. */
long mp3_length_ms(uint64_t pcm_frames, unsigned rate, const uint8_t frame[4], uint64_t bytes, uint64_t audio_start);

/* Seeking. The byte where `pos_ms` of an MP3 starts: its audio from `audio_start` to `bytes` spread evenly over
   `length_ms` (exact for a constant bit rate, close for a variable one; the decoder finds the next frame from there). */
uint64_t mp3_byte_at(uint64_t audio_start, uint64_t bytes, long length_ms, long pos_ms);
/* 1 when `url` is a Jellyfin server's audio stream (".../Audio/<id>/stream...?...api_key=..."). The server transcodes
   it, so it has no byte ranges; it takes a start position as startTimeTicks instead. */
int jf_is_stream(const char *url);
/* `url` with startTimeTicks (100 ns units) for `ms`, an earlier startTimeTicks left out. 0, or -1 when `out` is too
   small. */
int jf_url_at(const char *url, long ms, char *out, size_t cap);
/* The HLS segment that holds `ms` among `n` segments of dur[i] seconds: its index, its start in *seg_ms; -1 (and the
   end in *seg_ms) past the last one. */
int hls_segment_at(const float *dur, int n, long ms, long *seg_ms);
/* The position a seek command asks for: "+N" or "-N" seconds from `cur_ms`, "=N" seconds from the start, clamped to
   0..`dur_ms`. Returns 1, or 0 when `arg` is malformed or there is no length. */
int seek_target_ms(const char *arg, long cur_ms, long dur_ms, long *out);
