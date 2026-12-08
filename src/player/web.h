#pragma once
#include <stddef.h>
/* Starts the web page's server on `port` (all interfaces); `dir` is the data folder. Returns 0 when the thread runs. */
int web_start(const char *dir, int port);
/* Set by the player: tries a station address, returns 0 when it plays, else the reason in `why`. While it is NULL,
   stations are saved unchecked. */
extern int (*web_check_station)(const char *url, char *why, size_t cap);
/* Set by the player: stores the picture at `url` as the station's picture. Returns 0 when it is stored. */
extern int (*web_fetch_icon)(const char *name, const char *url);
/* Exposed for the host check. */
size_t web_json_str(char *out, size_t o, size_t cap, const char *s);
int web_split_station(char *line, char **name, char **genre, char **url);
