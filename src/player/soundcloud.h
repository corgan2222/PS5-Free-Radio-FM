#pragma once
#include <stddef.h>
/* 1 when the address is a page on soundcloud.com (a track, not a media file). */
int sc_is_soundcloud(const char *url);
/* The MP3 address behind a SoundCloud track page. The address is signed and expires, so resolve right before playing.
   Returns 0 on success; `title` gets "artist - title" when the page names them. */
int sc_resolve(const char *page, char *out, size_t out_sz, char *title, size_t title_sz);
