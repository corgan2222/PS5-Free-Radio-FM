// One radio at a time. The player holds UDP RADIO_LOCK_PORT; a new start that finds it taken asks the running player
// "build" on the control port. It answers RADIO_BUILD and its version ("one 0.68": the single file, "two 0.68": the
// two payloads). The same kind of build is asked to stop and replaced, as an update needs. The other kind is left
// running and the new start ends: the single file and the two payloads never run beside each other. No answer means
// a radio before 0.68 (always two payloads) or another player on these ports: replaced, as before 0.68.
#pragma once
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "radio_version.h"

/* 1 when `reply` (the running player's answer to "build", "" for none) names the other kind of build than `mine`. */
static int instance_foreign(const char *mine, const char *reply) {
    size_t n = strcspn(reply, " \r\n");
    int known = (n == 3 && (!strncmp(reply, "one", 3) || !strncmp(reply, "two", 3)));
    return known && strncmp(reply, mine, 3) != 0;
}

/* Why this start ended, in <data>/start.log (the running radio's own logs stay untouched). */
static void instance_refused(const char *part, const char *reply) {
    FILE *f = fopen(RADIO_DATA "/start.log", "w");
    if (!f) return;
    fprintf(f, "%ld Free Radio FM %s " RADIO_VERSION " (%s build) not started: a %s build runs (\"%s\"). Stop it first: "
            "the single file and the two payloads never run together.\n", (long)time(NULL), part, RADIO_BUILD,
            !strncmp(reply, "one", 3) ? "single-file" : "two-payload", reply);
    fclose(f);
}
