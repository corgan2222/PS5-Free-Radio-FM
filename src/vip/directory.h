// The station directory for the in-game menu: the free community directory radio-browser.info, asked by the player
// (the menu has no network), eight stations a page, most listened first. Adding a station tries it first, as the web
// page's check does, then writes it to <data>/stations.txt and fetches its picture.
//
// Answers are kept in <data>/dircache (one file per query, the time fetched on its first line; counts.txt for the
// genre counts) and served from there at once; one older than a day is asked again behind it, and kept when the
// servers fail. A failed question is tried again across the servers with a growing pause. Once a day, while the
// player is idle, a preload pass fills the cache for what the Browse tab offers (see directory.c).
#pragma once
#include <stddef.h>
#include "game_hook.h"

#define DIR_PAGE 8
struct dir_row { char name[64], genre[24], cc[4], url[512], icon[512], key[12]; int bitrate; };   /* key: the logo's file in <data>/dircache */

/* Reads the directory's answer (a JSON array of flat objects) into rows. Returns how many usable stations it held:
   those with an http address and a name. Names are made fit for stations.txt (no leading sign, no = or |). */
int dir_parse(const char *json, struct dir_row *rows, int max);
/* Reads the directory's list of tags: counts[1 + i] gets the stations of genre i (genres.h). */
void dir_parse_counts(const char *json, int counts[17]);

// ---- the cache of answers in <data>/dircache: decisions without the network, for the host tests ----
#define DIR_FRESH (24 * 3600)           /* an answer this old (seconds) is asked again; older ones still serve */
#define DIR_Q_FILES 400                 /* cached answers: at most this many files and bytes */
#define DIR_Q_BYTES (8L << 20)
#define DIR_LOGO_FILES 600              /* station logos: at most this many files and bytes */
#define DIR_LOGO_BYTES (30L << 20)
/* The file of a query's answer: "q-<country or xx>-<offset>-<hash of the tag>.json". */
void dir_cache_name(const char *tag, const char *cc, int offset, char *out, size_t cap);
/* 1 while an answer fetched at `at` (seconds) is fresh at `now`; a time ahead of now (a clock set back) is not. */
int dir_cache_fresh(long long at, long long now);
/* Of n files (mtime, size), those to delete so that at most max_n files and max_bytes stay: the oldest first, their
   indexes in drop[]. Returns how many. */
int dir_evict(const long long *mtime, const long *size, int n, int max_n, long max_bytes, int *drop);
/* After a failed try with HTTP status `status` (0 or less: no answer), the wait in ms before try `round` + 1 across
   the servers (round 1 is the first retry), -1 to give up: only no answer, 429 and 5xx are worth another try. */
int dir_retry_ms(int round, long status);
/* 1 when a preload pass is due: none yet (last 0), or the last one began a day before now, or the clock went back. */
int dir_pass_due(long long last, long long now);

#ifndef DIR_NO_NET
/* check: 0 when the address plays, else the reason in why. icon: stores the picture at an address as the station's.
   hold: 1 while the preload must wait (a title is being opened, a list read from the network, no internet). */
void dir_init(const char *data_dir, int (*check)(const char *url, char *why, size_t cap),
                  int (*icon)(const char *name, const char *url), int (*hold)(void), log_fn log);
/* Asks for a page in the background: stations with this tag and country code ("" = any) from this offset. A newer
   question replaces one that is still being answered. The page's logos follow into <data>/dircache. */
void dir_find(const char *tag, const char *cc, int offset);
/* "<state> <offset>" and a line "name|genre|country|kbit|logo key" per station. State 0 = still asking, 1 = here they are,
   2 = the directory did not answer. Returns the length. */
int dir_found(char *out, size_t cap);
/* "<all stations> <stations of genre 1> ... <of genre 16>", -1 each while not known; the first call starts reading them. */
int dir_counts(char *out, size_t cap);
/* Adds station n of the page in the background. */
void dir_add(int n);
/* "0 Checking <name>", "1 Added <name>" or "2 <why not>"; empty before the first add. Returns the length. */
int dir_added(char *out, size_t cap);
/* Station n of the page as an entry "Name=address" to play without adding it. Returns 0 when there is none. */
int dir_entry(int n, char *out, size_t cap);
/* 1 once after stations.txt changed: the player reads its list again. */
int dir_changed(void);
#endif
