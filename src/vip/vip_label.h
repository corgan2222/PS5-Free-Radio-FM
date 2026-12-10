// The text the radio wheel shows under the radio's station: "<folder>~n~<title>", ~n~ being the game's line break.
// The skip hint below shares the game's 128-byte text buffer with it, so the label stays within 80 bytes: the
// folder up to 22 bytes, the title up to 52, each cut at a character boundary.
#pragma once
#include <stdio.h>
#include <string.h>

static void vip_part(char *out, size_t cap, const char *s, size_t max) {
    size_t n = strlen(s);
    if (n > max) { n = max; while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--; }   /* not inside a UTF-8 character */
    if (n >= cap) n = cap - 1;
    memcpy(out, s, n);
    out[n] = 0;
    for (char *p = out; *p; p++) if (*p == '~' || (unsigned char)*p < 0x20) *p = ' ';      /* ~ starts a control code */
}

static void vip_label(char *out, size_t cap, const char *folder, const char *title) {
    char a[32], b[64];
    vip_part(a, sizeof a, folder, 22);
    vip_part(b, sizeof b, title, 52);
    if (b[0]) snprintf(out, cap, "%s~n~%s", a, b); else snprintf(out, cap, "%s", a);
}

/* What the wheel shows under the station: the label and, in the game's own button pictures, how to skip. The game's
   text buffer for it holds 128 bytes; label (at most 77) and hint (43) stay below. */
#define VIP_WHEEL_CAP 0x80
static void vip_wheel_text(char out[VIP_WHEEL_CAP], const char *label) {
    snprintf(out, VIP_WHEEL_CAP, "%.77s~n~~INPUT_SCRIPT_LT~ ~INPUT_SCRIPT_RT~ Skip", label[0] ? label : "Custom");
}
