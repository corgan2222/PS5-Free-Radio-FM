// Host check of the wheel label.  cc -Isrc/vip -o t tests/label_test.c && ./t
#include <assert.h>
#include "label.h"

int main(void) {
    char l[192];
    wheel_label(l, sizeof l, "SoundCloud", "Demo Artist - Night Bus - Extended Mix");
    assert(!strcmp(l, "SoundCloud~n~Demo Artist - Night Bus - Extended Mix"));
    wheel_label(l, sizeof l, "Deutschlandfunk", "");                       /* a station without a song name: one line */
    assert(!strcmp(l, "Deutschlandfunk"));
    wheel_label(l, sizeof l, "A very long station name that does not fit", "x");
    assert(!strcmp(l, "A very long station na~n~x"));
    wheel_label(l, sizeof l, "S", "Tilde ~ and \t tab");                   /* ~ would start a control code */
    assert(!strcmp(l, "S~n~Tilde   and   tab"));
    /* 52 bytes would cut the two-byte character in half: it goes whole */
    wheel_label(l, sizeof l, "S", "012345678901234567890123456789012345678901234567890\xc3\xa4z");
    assert(strlen(l) == 4 + 51 && strlen(l) <= 80);
    wheel_label(l, sizeof l, "0123456789012345678901", "0123456789012345678901234567890123456789012345678901");
    assert(strlen(l) == 22 + 3 + 52 && strlen(l) <= 80);
    char w[WHEEL_CAP];
    wheel_text(w, l, 1);                                             /* the longest label still ends with the hint */
    assert(strlen(w) == 77 + 43 && !strcmp(w + 77, "~n~~INPUT_SCRIPT_LT~ ~INPUT_SCRIPT_RT~ Skip"));
    wheel_text(w, l, 3);                                             /* with the source hint: shorter label, still inside the buffer */
    assert(strlen(w) < WHEEL_CAP && strstr(w, "~INPUT_SCRIPT_LS~ Source") && !strncmp(w, l, 56));
    wheel_text(w, "012345678901234567890123456789012345678901234567890123~n~x", 3);   /* the cut falls inside the line break: all of it goes */
    assert(!strncmp(w, "012345678901234567890123456789012345678901234567890123~n~~INPUT", 54 + 9) && strlen(w) < WHEEL_CAP);
    wheel_text(w, "0123456789012345678901234567890123456789012345678901234~n~x", 3);
    assert(!strncmp(w, "0123456789012345678901234567890123456789012345678901234~n~~INPUT", 55 + 9));
    wheel_text(w, "", 1);
    assert(!strncmp(w, "Custom~n~", 9));
    puts("ok");
    return 0;
}
