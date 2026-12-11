// The text the radio wheel shows under the radio's station: "<source>~n~<title>" and below it, in the game's own
// button pictures, what the keys do. ~n~ is the game's line break. Source up to 48 bytes, title up to 60, each cut at
// a character boundary; with the hints the whole stays far below the buffer of WHEEL_CAP bytes.
#pragma once
#include <stdio.h>
#include <string.h>
#include "../player/lang.h"

static void label_part(char *out, size_t cap, const char *s, size_t max) {
    size_t n = strlen(s);
    if (n > max) { n = max; while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--; }   /* not inside a UTF-8 character */
    if (n >= cap) n = cap - 1;
    memcpy(out, s, n);
    out[n] = 0;
    for (char *p = out; *p; p++) if (*p == '~' || (unsigned char)*p < 0x20) *p = ' ';      /* ~ starts a control code */
}

static void wheel_label(char *out, size_t cap, const char *source, const char *title) {
    char a[64], b[80];
    label_part(a, sizeof a, source, 48);
    label_part(b, sizeof b, title, 60);
    if (b[0]) snprintf(out, cap, "%s~n~%s", a, b); else snprintf(out, cap, "%s", a);
}

/* The wheel's whole text: the label, the skip keys, with more than one source the key that changes it, and with a
   volume (0..100; -1: none) the two keys that set it. lang: one of lang.h's; the game's font decides which
   (lang_for_game). */
#define WHEEL_CAP 0x200
static void wheel_text(char out[WHEEL_CAP], const char *label, int sources, int volume, int lang) {
    char v[48];
    char l[124];
    lang = lang_for_game(lang);
    snprintf(l, sizeof l, "%.120s", label[0] ? label : tr_in(lang, T_CUSTOM));
    utf8_cut(l);
    if (sources < 0) { snprintf(out, WHEEL_CAP, "%s", l); return; }   /* a room's radio: its keys are the game's */
    int n = snprintf(out, WHEEL_CAP, "%s~n~~INPUT_SCRIPT_LT~ ~INPUT_SCRIPT_RT~ %s", l, tr_in(lang, T_SKIP));
    if (sources > 1) n += snprintf(out + n, WHEEL_CAP - (size_t)n, "  ~INPUT_SCRIPT_RS~ %s", tr_in(lang, T_SOURCE));
    if (volume >= 0) {
        tr_fmt(v, sizeof v, tr_in(lang, T_W_VOLUME), volume);
        snprintf(out + n, WHEEL_CAP - (size_t)n, "~n~~INPUT_SCRIPT_RLEFT~ ~INPUT_SCRIPT_RRIGHT~ %s", v);
    }
}
