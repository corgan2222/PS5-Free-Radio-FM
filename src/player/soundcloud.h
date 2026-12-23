#pragma once
#include <stddef.h>
/* 1 when the address is a page on soundcloud.com (a track, not a media file). */
int sc_is_soundcloud(const char *url);
/* The media address behind a SoundCloud track page: the progressive MP3 when the track has one (*hls = 0), else the
   HLS playlist of its AAC version (*hls = 1). The address is signed and expires, so resolve right before playing.
   Returns 0 on success; `title` gets "artist - title" when the page names them, *ms the track's length in
   milliseconds (0 when the page does not name it). */
int sc_resolve(const char *page, char *out, size_t out_sz, char *title, size_t title_sz, int *hls, long *ms);
/* The shape of a track's loudness, as the site draws it: <dir>/waves/<name>.json, a JSON array of SC_WAVE numbers from
   0 to 100, `name` being the track's name in soundcloud.list. Asks the site only when the file is not there yet.
   Returns 1 when it is there afterwards. */
#define SC_WAVE 240
int sc_wave(const char *dir, const char *page, const char *name);
/* A track the site named outside the synced list. name: "Artist - Title" as in soundcloud.list, the key of its picture
   and its waveform. */
struct sc_track { char name[256], page[160], artist[96], title[176], art[256]; int secs; };
/* Up to `max` tracks for what the user typed: a search, or behind a link to soundcloud.com the track, the playlist's
   tracks, a profile's own ones or (.../likes) the ones it likes. -1 when the site did not answer. Tracks that do not
   play here in full are left out. */
int sc_find(const char *q, struct sc_track *out, int max);
/* The same for the tracks the site calls related to the one at `page`. */
int sc_related(const char *page, struct sc_track *out, int max);
/* Stores the picture at art as <dir>/<sub>/<name>.jpg unless there is one. */
void sc_art(const char *dir, const char *sub, const struct sc_track *t);
/* The large picture (500 pixels) of the track at `page` in place of a smaller <dir>/covers/<name>.jpg, or in
   <dir>/xcovers. Returns 1 when a new one was stored. */
int sc_art_large(const char *dir, const char *page, const char *name);
/* Reads the sources in <dir>/soundcloud.txt, one address per line: a profile (its own tracks, reposts and the tracks
   of its playlists) or a playlist (.../sets/...). Writes their tracks to <dir>/soundcloud.list as
   "Artist - Title=<track page>" lines, in each page's order, each track's day of publication to
   <dir>/soundcloud.dates, and "Artist<TAB>Title<TAB>Source" to <dir>/soundcloud.parts, one line per track; and per
   source "<address><TAB><name><TAB><tracks><TAB><why>" to <dir>/soundcloud.sources, why being "" or unreachable,
   unknown (neither profile nor playlist), none (no tracks) or cap (a limit cut it). The tracks of <dir>/soundcloud.saved ("page<TAB>name<TAB>artist<TAB>title" each)
   follow, source "Favorites". Then fetches each track's
   picture to <dir>/covers/<name>.jpg unless it is there already.
   Returns the number of tracks, -1 when nothing could be read (the old list stays). */
int sc_sync(const char *dir);
/* A track's title as artist and title (see soundcloud.c). */
void sc_split_title(const char *t, const char *uploader, char *artist, size_t acap, char *title, size_t tcap);
/* A track's artist, title and source: from its line of soundcloud.parts (`parts`, NULL without one), else its list
   name split as sc_split_title does it and no source. */
void sc_parts(const char *name, const char *parts, char *artist, size_t acap, char *title, size_t tcap, char *source, size_t scap);
