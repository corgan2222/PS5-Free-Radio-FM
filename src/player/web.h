#pragma once
#include <pthread.h>
#include <stddef.h>
/* The request header every POST must carry with the value 1. The page sends it; a page of another site cannot send it
   without the browser's CORS preflight, which this server does not answer. */
#define WEB_MARK "X-Free-Radio"
/* Starts the web page's server on `port` (all interfaces); `dir` is the data folder. Returns 0 when the thread runs. */
int web_start(const char *dir, int port);
void web_stop(void);
/* Set by the player: tries a station address, returns 0 when it plays, else the reason in `why`. While it is NULL,
   stations are saved unchecked. */
extern int (*web_check_station)(const char *url, char *why, size_t cap);
/* Set by the player: stores the picture at `url` as the picture of station `name` (music 0) or of music entry `name`
   (music 1). Returns 0 when it is stored. */
extern int (*web_fetch_icon)(int music, const char *name, const char *url);
/* Set by the player: the network browser. One operation (hosts, shares, dirs, sources, add, del, scan) with its lines
   of input; writes JSON and returns its length, negative when the JSON is an error. */
extern int (*web_net)(const char *op, char *body, char *out, size_t cap);
/* The PC only (src/pc/phone.c), NULL on the PS5: the page on the phone. here: the request comes from the PC itself. */
extern int (*web_pc)(const char *op, int here, char *out, size_t cap);
/* Set by the player: fetches `url` into out (at most cap bytes), the length into *len. Returns the HTTP status. */
extern long (*web_http)(const char *url, char *out, size_t cap, size_t *len);
/* 1 for a file name a logo of gtaradio.net may have (letters, digits, '.', '_', '-', .webp, .png or .jpg, no ".."). */
int web_gta_file_ok(const char *f);
/* Held by everyone who writes <data>/stations.txt: the web page, the directory's add and the player's del. */
extern pthread_mutex_t web_stations_mx;
/* Set by the player: its log, for which page is served. */
extern void (*web_log)(const char *fmt, ...);
/* The page's version marker as a number (0.68 -> 68000), 0 without one. */
long web_page_version(const char *html, size_t len);
/* The PS5's own address as the server watches it (web.c: it opens its port again when it changes). Exposed for the
   host check, which swaps it. */
extern unsigned (*web_own_ip)(void);
/* Exposed for the host check. */
size_t web_json_str(char *out, size_t o, size_t cap, const char *s);
int web_split_station(char *line, char **name, char **genre, char **url);
/* `in` with what must not reach a public report as ***: an address's user and password, and token values (api_key,
   ApiKey, X-Emby-Token, token, sid, client_id). Returns the length of out. */
size_t web_mask(const char *in, char *out, size_t cap);
/* 1 for a name a log may have: letters, digits, '.', '_', '-', ending in .log, no "..". */
int web_log_name_ok(const char *name);
/* The favourites as JSON, asked page by page through `ask` (the player's "favs N"). Returns the length. */
size_t web_favs_json(char *out, size_t cap, int (*ask)(const char *cmd, char *reply, size_t cap));
/* 1 when a Host header names the PS5 the way a user reaches it: an IP address, a name without a dot, localhost or a
   name under .local; with or without a port. */
int web_host_ok(const char *host);
