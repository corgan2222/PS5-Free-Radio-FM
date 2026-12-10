#pragma once
#include <stddef.h>
/* 1 when the address is a page on soundcloud.com (a track, not a media file). */
int sc_is_soundcloud(const char *url);
/* The media address behind a SoundCloud track page: the progressive MP3 when the track has one (*hls = 0), else the
   HLS playlist of its AAC version (*hls = 1). The address is signed and expires, so resolve right before playing.
   Returns 0 on success; `title` gets "artist - title" when the page names them, *ms the track's length in
   milliseconds (0 when the page does not name it). */
int sc_resolve(const char *page, char *out, size_t out_sz, char *title, size_t title_sz, int *hls, long *ms);
/* Reads the sources in <dir>/soundcloud.txt, one address per line: a profile (its own tracks, reposts and the tracks
   of its playlists) or a playlist (.../sets/...). Writes their tracks to <dir>/soundcloud.list as
   "Artist - Title=<track page>" lines, in each page's order, each track's day of publication to
   <dir>/soundcloud.dates, and "Artist<TAB>Title<TAB>Source" to <dir>/soundcloud.parts, one line per track; and per
   source "<address><TAB><name><TAB><tracks><TAB><why>" to <dir>/soundcloud.sources, why being "" or unreachable,
   unknown (neither profile nor playlist), none (no tracks) or cap (a limit cut it). Then fetches each track's
   picture to <dir>/covers/<name>.jpg unless it is there already.
   Returns the number of tracks, -1 when nothing could be read (the old list stays). */
int sc_sync(const char *dir);
/* A track's title as artist and title (see soundcloud.c). */
void sc_split_title(const char *t, const char *uploader, char *artist, size_t acap, char *title, size_t tcap);
/* A track's artist, title and source: from its line of soundcloud.parts (`parts`, NULL without one), else its list
   name split as sc_split_title does it and no source. */
void sc_parts(const char *name, const char *parts, char *artist, size_t acap, char *title, size_t tcap, char *source, size_t scap);
