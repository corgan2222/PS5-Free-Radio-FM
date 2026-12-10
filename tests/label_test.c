// Host check of the wheel label.  cc -Isrc/vip -o t tests/label_test.c && ./t
#include <assert.h>
#include "label.h"

int main(void) {
    char l[192];
    wheel_label(l, sizeof l, "SoundCloud", "Demo Artist - Night Bus - Extended Mix");
    assert(!strcmp(l, "SoundCloud~n~Demo Artist - Night Bus - Extended Mix"));
    wheel_label(l, sizeof l, "Deutschlandfunk", "");                       /* a station without a song name: one line */
    assert(!strcmp(l, "Deutschlandfunk"));
    wheel_label(l, sizeof l, "A very long source name that does not fit into its forty-eight bytes", "x");
    assert(!strcmp(l, "A very long source name that does not fit into i~n~x"));
    wheel_label(l, sizeof l, "S", "Tilde ~ and \t tab");                   /* ~ would start a control code */
    assert(!strcmp(l, "S~n~Tilde   and   tab"));
    /* 60 bytes would cut the two-byte character in half: it goes whole */
    wheel_label(l, sizeof l, "S", "01234567890123456789012345678901234567890123456789012345678\xc3\xa4z");
    assert(strlen(l) == 4 + 59);
    wheel_label(l, sizeof l, "012345678901234567890123456789012345678901234567", "012345678901234567890123456789012345678901234567890123456789");
    assert(strlen(l) == 48 + 3 + 60);

    char w[WHEEL_CAP];
    wheel_text(w, l, 1, -1);                                         /* one source, no volume: label and the skip keys */
    assert(strlen(w) == 111 + 43 && !strcmp(w + 111, "~n~~INPUT_SCRIPT_LT~ ~INPUT_SCRIPT_RT~ Skip"));
    wheel_text(w, l, 3, 65);                                         /* everything: the longest text stays inside the buffer */
    assert(strlen(w) < WHEEL_CAP - 1 && strstr(w, "Skip  ~INPUT_SCRIPT_RS~ Source~n~~INPUT_SCRIPT_RLEFT~ ~INPUT_SCRIPT_RRIGHT~ Volume 65"));
    wheel_text(w, l, 1, 100);
    assert(!strstr(w, "Source") && strstr(w, "Volume 100"));
    wheel_text(w, "", 1, -1);
    assert(!strncmp(w, "Custom~n~", 9));
    int tildes = 0;                                                  /* control codes come in pairs of ~ */
    wheel_text(w, l, 3, 0);
    for (char *p = w; *p; p++) tildes += *p == '~';
    assert(tildes % 2 == 0);
    puts("ok");
    return 0;
}
