// Host check of the wheel label.  cc -Isrc/vip -o t tests/vip_label_test.c && ./t
#include <assert.h>
#include "vip_label.h"

int main(void) {
    char l[192];
    vip_label(l, sizeof l, "SoundCloud", "Demo Artist - Night Bus - Extended Mix");
    assert(!strcmp(l, "SoundCloud~n~Demo Artist - Night Bus - Extended Mix"));
    vip_label(l, sizeof l, "Deutschlandfunk", "");                       /* a station without a song name: one line */
    assert(!strcmp(l, "Deutschlandfunk"));
    vip_label(l, sizeof l, "A very long station name that does not fit", "x");
    assert(!strcmp(l, "A very long station na~n~x"));
    vip_label(l, sizeof l, "S", "Tilde ~ and \t tab");                   /* ~ would start a control code */
    assert(!strcmp(l, "S~n~Tilde   and   tab"));
    /* 52 bytes would cut the two-byte character in half: it goes whole */
    vip_label(l, sizeof l, "S", "012345678901234567890123456789012345678901234567890\xc3\xa4z");
    assert(strlen(l) == 4 + 51 && strlen(l) <= 80);
    vip_label(l, sizeof l, "0123456789012345678901", "0123456789012345678901234567890123456789012345678901");
    assert(strlen(l) == 22 + 3 + 52 && strlen(l) <= 80);
    char w[VIP_WHEEL_CAP];
    vip_wheel_text(w, l);                                                /* the longest label still ends with the hint */
    assert(strlen(w) == 77 + 43 && !strcmp(w + 77, "~n~~INPUT_SCRIPT_LT~ ~INPUT_SCRIPT_RT~ Skip"));
    vip_wheel_text(w, "");
    assert(!strncmp(w, "Custom~n~", 9));
    puts("ok");
    return 0;
}
