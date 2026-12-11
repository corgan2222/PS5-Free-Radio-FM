// Host check of the text table (src/player/lang.h): every language has every key and every plural form, the
// placeholders of a translation are the English ones in number and order (a wrong %s or %d would crash snprintf),
// no text can start a control code of the game (~), and the menu's font has a glyph for every character.
//   make test   (needs build/roboto_ttf.h, made by tools/embed.py)
#include <assert.h>
#include <stdlib.h>
#include "lang.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"
#include "roboto_ttf.h"

static int bad;
#define FAIL(...) do { printf(__VA_ARGS__); putchar('\n'); bad = 1; } while (0)

static unsigned next_cp(const unsigned char **p) {
    unsigned c = *(*p)++;
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (more) c &= 0x3F >> more;
    while (more-- && **p) c = c << 6 | (*(*p)++ & 0x3F);
    return c;
}
/* The conversions of a printf format, e.g. "ds" for "%d of %s". */
static void convs(const char *s, size_t n, char *out) {
    size_t k = 0;
    for (size_t i = 0; i < n; i++)
        if (s[i] == '%' && i + 1 < n) { i++; if (s[i] != '%') out[k++] = s[i]; }
    out[k] = 0;
}
static int forms(const char *s) { int n = 1; for (; *s; s++) n += *s == '|'; return n; }

int main(void) {
    stbtt_fontinfo font;
    if (!stbtt_InitFont(&font, g_roboto_ttf, 0)) { puts("font"); return 1; }
    int strings = 0, plural = 0;
    for (int k = 0; k < T_KEYS; k++) {
        const char *en = TR[k][L_EN];
        if (!en || !en[0]) { FAIL("key %d has no English text", k); continue; }
        int pl = strchr(en, '|') != NULL;
        plural += pl;
        for (int l = 0; l < LANGS; l++) {
            const char *s = TR[k][l];
            if (!s || !s[0]) { FAIL("%s: key %d (\"%s\") is missing", LANG_CODE[l], k, en); continue; }
            strings++;
            int want = pl ? (l == L_EN ? 2 : tr_forms(l)) : 1;
            if (forms(s) != want) FAIL("%s: \"%s\" has %d forms, the language needs %d", LANG_CODE[l], s, forms(s), want);
            char ce[16], cs[16];
            convs(en, strcspn(en, "|"), ce);
            for (const char *f = s; f; f = strchr(f, '|') ? strchr(f, '|') + 1 : NULL) {
                convs(f, strcspn(f, "|"), cs);
                if (strcmp(ce, cs)) FAIL("%s: \"%s\" has the placeholders \"%s\", English \"%s\"", LANG_CODE[l], s, cs, ce);
            }
            if (strchr(s, '~')) FAIL("%s: \"%s\" holds a ~", LANG_CODE[l], s);
            int breaks = 0;                                  /* the large view breaks T_WEB_HINT at its one line break */
            for (const char *c = s; *c; c++) breaks += *c == '\n';
            if (breaks != (k == T_WEB_HINT)) FAIL("%s: \"%s\" has %d line breaks", LANG_CODE[l], s, breaks);
            static const char *const console[] = { "onsol", "Konsol", "консол", "Консол" };
            for (int c = 0; c < 4; c++) if (strstr(s, console[c])) FAIL("%s: \"%s\" says console, not PS5", LANG_CODE[l], s);
            for (const unsigned char *p = (const unsigned char *)s; *p;) {
                unsigned cp = next_cp(&p);
                if (cp != '|' && cp != '\n' && !stbtt_FindGlyphIndex(&font, (int)cp)) FAIL("%s: \"%s\": the font has no U+%04X", LANG_CODE[l], s, cp);
            }
        }
    }
    for (int l = 0; l < LANGS; l++)
        for (const unsigned char *p = (const unsigned char *)LANG_NAME[l]; *p;) {
            unsigned cp = next_cp(&p);
            if (!stbtt_FindGlyphIndex(&font, (int)cp)) FAIL("the font has no U+%04X of %s", cp, LANG_NAME[l]);
        }

    /* plural forms */
    static const struct { int lang, n, form; } pf[] = {
        { L_EN, 1, 0 }, { L_EN, 0, 1 }, { L_EN, 2, 1 }, { L_DE, 1, 0 }, { L_FR, 0, 0 }, { L_FR, 1, 0 }, { L_FR, 2, 1 },
        { L_PL, 1, 0 }, { L_PL, 2, 1 }, { L_PL, 4, 1 }, { L_PL, 5, 2 }, { L_PL, 12, 2 }, { L_PL, 22, 1 }, { L_PL, 21, 2 },
        { L_RU, 1, 0 }, { L_RU, 21, 0 }, { L_RU, 11, 2 }, { L_RU, 3, 1 }, { L_RU, 13, 2 }, { L_RU, 5, 2 }, { L_UK, 104, 1 },
        { L_RO, 1, 0 }, { L_RO, 0, 1 }, { L_RO, 19, 1 }, { L_RO, 20, 2 }, { L_RO, 101, 1 }, { L_RO, 120, 2 } };
    for (size_t i = 0; i < sizeof pf / sizeof *pf; i++)
        if (tr_plural(pf[i].lang, pf[i].n) != pf[i].form) FAIL("%s: %d takes form %d", LANG_CODE[pf[i].lang], pf[i].n, tr_plural(pf[i].lang, pf[i].n));
    char t[64];
    tr_count(t, sizeof t, L_EN, T_N_TITLES, 1); assert(!strcmp(t, "1 title"));
    tr_count(t, sizeof t, L_EN, T_N_TITLES, 3); assert(!strcmp(t, "3 titles"));
    tr_count(t, sizeof t, L_PL, T_N_TITLES, 5); assert(!strcmp(t, "5 utworów"));
    tr_count(t, sizeof t, L_RO, T_N_STATIONS, 52000); assert(!strcmp(t, "52000 de posturi"));
    tr_count(t, sizeof t, L_RU, T_N_STATIONS, 1444); assert(!strcmp(t, "1444 станции"));

    /* a cut text keeps whole characters */
    tr_fmt(t, 7, "%s", "Lautstärke");                   /* "Lautst" fits whole */
    assert(!strcmp(t, "Lautst"));
    tr_fmt(t, 8, "%s", "Lautstärke");                   /* 7 bytes would cut the two bytes of ä in half */
    assert(!strcmp(t, "Lautst"));
    tr_fmt(t, 9, "%s", "Lautstärke");
    assert(!strcmp(t, "Lautstä"));

    /* which language: the settings file first, then the PS5's */
    assert(lang_conf("") == -1 && lang_conf("lang=auto\n") == -1 && lang_conf("lang=ja\n") == -1);
    assert(lang_conf("large=1\nlang=de\r\ncard=small\n") == L_DE && lang_conf("lang=uk") == L_UK && lang_conf("xlang=de") == -1);
    assert(lang_pick("", 4) == L_DE && lang_pick("lang=fr\n", 4) == L_FR && lang_pick("lang=auto\n", 30) == L_UK);
    assert(lang_pick("", -1) == L_EN && lang_pick("", 0) == L_EN && lang_pick("", 99) == L_EN && lang_pick("", 17) == L_PT);
    assert(lang_for_game(L_RU) == L_EN && lang_for_game(L_DE) == L_DE);
    assert(!strcmp(tr_in(99, T_PLAY), "Play"));

    if (bad) return 1;
    printf("ok: %d keys (%d counted), %d languages, %d texts\n", T_KEYS, plural, LANGS, strings);
    return 0;
}
