#pragma once
#include <stddef.h>
/* Starts the web page's server on `port` (all interfaces); `dir` is the data folder. Returns 0 when the thread runs. */
int web_start(const char *dir, int port);
/* Exposed for the host check. */
size_t web_json_str(char *out, size_t o, size_t cap, const char *s);
int web_split_station(char *line, char **name, char **genre, char **url);
