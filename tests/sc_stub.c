// SoundCloud functions for the web server's host check: no network.
#include <string.h>
#include <strings.h>
#include "soundcloud.h"

int sc_is_soundcloud(const char *url) { return url && !strncasecmp(url, "https://soundcloud.com/", 23); }
int sc_sync(const char *dir) { (void)dir; return 0; }
