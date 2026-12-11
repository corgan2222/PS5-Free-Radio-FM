// Host check of the wheel label.  cc -Isrc/vip -o t tests/label_test.c && ./t
#include <assert.h>
#include "label.h"

int main(void) {
    char l[192];
    wheel_label(l, sizeof l, "SoundCloud", "Demo Artist - Night Bus - Extended Mix");
    assert(!strcmp(l, "SoundCloud~n~Demo Artist - Night Bus - Extended Mix"));
    wheel_label(l, sizeof l, "Kanal Nordwelle", "");                       /* a station without a song name: one line */
    assert(!strcmp(l, "Kanal Nordwelle"));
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
    wheel_text(w, l, 1, -1, L_EN);                                   /* one source, no volume: label and the skip keys */
    assert(strlen(w) == 111 + 43 && !strcmp(w + 111, "~n~~INPUT_SCRIPT_LT~ ~INPUT_SCRIPT_RT~ Skip"));
    wheel_text(w, l, 3, 65, L_EN);                                   /* everything: the longest text stays inside the buffer */
    assert(strlen(w) < WHEEL_CAP - 1 && strstr(w, "Skip  ~INPUT_SCRIPT_RS~ Source~n~~INPUT_SCRIPT_RLEFT~ ~INPUT_SCRIPT_RRIGHT~ Volume 65"));
    wheel_text(w, l, 1, 100, L_EN);
    assert(!strstr(w, "Source") && strstr(w, "Volume 100"));
    wheel_text(w, "", 1, -1, L_EN);
    assert(!strncmp(w, "Custom~n~", 9));
    wheel_text(w, l, 3, 65, L_DE);
    assert(strstr(w, "~ Überspringen  ~INPUT_SCRIPT_RS~ Quelle~n~") && strstr(w, "~ Lautstärke 65"));
    wheel_text(w, l, 3, 65, L_RU);                                   /* the game's font has no Cyrillic: English */
    assert(strstr(w, "Skip") && strstr(w, "Volume 65"));
    /* every language: the longest text stays inside the buffer, a full label of multi-byte characters is cut whole,
       and control codes come in pairs of ~ */
    char big[200] = "x";                                             /* 120 bytes would end inside the 60th ä */
    for (int i = 0; i < 70; i++) strcat(big, "\xc3\xa4");
    for (int lang = 0; lang < LANGS; lang++) {
        for (int k = 0; k < 2; k++) {
            wheel_text(w, k ? big : "", 3, 100, lang);
            int tildes = 0;
            for (char *p = w; *p; p++) tildes += *p == '~';
            assert(strlen(w) < WHEEL_CAP - 1 && tildes == 2 * 2 + 5 * 2);   /* two ~n~ and five keys */
            const char *e = strstr(w, "~n~");
            assert(e && (!k || e - w == 119));
        }
    }
    puts("ok");
    return 0;
}
