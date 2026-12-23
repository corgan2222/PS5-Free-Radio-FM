#!/usr/bin/env python3
"""Writes the PC's copy of the web page: the PS5 becomes the PC, in every language.

    python3 tools/pc_page.py web/index.html <output>

"PC" has another gender than "PS5" in most languages, so the phrases of RULES go first, in their order; what is left is a
plain replacement. A new sentence about the PS5 in one of these languages may need a rule.
"""
import json
import os
import re
import sys

RULES = {
    "de": [("keine PS5 gesteuert", "kein PC gesteuert"), ("auf deine PS5", "auf deinen PC"), ("an deine PS5", "an deinen PC"),
    ("auf deiner PS5", "auf deinem PC"), ("auf der PS5", "auf dem PC"), ("deine PS5", "dein PC"), ("Deine PS5", "Dein PC")],
    "es": [("ninguna PS5", "ningún PC"), ("de la PS5", "del PC"), ("en la PS5", "en el PC")],
    "fr": [("aucune PS5 n'est pilotée", "aucun PC n'est piloté"), ("sur la PS5", "sur le PC")],
    "it": [("nessuna PS5 viene controllata", "nessun PC viene controllato"), ("La tua PS5 non è riuscita", "Il tuo PC non è riuscito"),
    ("alla tua PS5", "al tuo PC"), ("sulla tua PS5", "sul tuo PC"), ("sulla PS5", "sul PC"), ("La tua PS5", "Il tuo PC"),
    ("la tua PS5", "il tuo PC")],
    "pt": [("nenhuma PS5 é controlada", "nenhum PC é controlado"), ("para a tua PS5", "para o teu PC"), ("A tua PS5", "O teu PC"),
    ("na sua PS5", "no seu PC"), ("A sua PS5", "O seu PC"), ("a sua PS5", "o seu PC"), ("da PS5", "do PC"), ("na PS5", "no PC")],
    "pl": [("żadna PS5 nie jest sterowana", "żaden PC nie jest sterowany"), ("do twojej PS5", "do twojego PC"),
    ("Twoja PS5 nie mogła", "Twój PC nie mógł"), ("twoje PS5", "twój PC"), ("Twoje PS5", "Twój PC")],
    "ro": [("nicio PS5", "niciun PC")],
    "hu": [("PS5-ödre", "PC-dre"), ("PS5-ödön", "PC-den"), ("PS5-ön", "PC-n"), ("PS5-öt", "PC-t"), ("PS5-öd", "PC-d")],
    "ru": [("никакая PS5", "никакой ПК"), ("Ваша PS5 не смогла", "Ваш ПК не смог"), ("Ваша PS5 не сохранила", "Ваш ПК не сохранил"),
    ("на вашу PS5", "на ваш ПК"), ("на вашей PS5", "на вашем ПК"), ("ваша PS5", "ваш ПК"), ("Ваша PS5", "Ваш ПК"), ("PS5", "ПК")],
    "uk": [("жодна PS5", "жоден ПК"), ("Ваша PS5 не змогла", "Ваш ПК не зміг"), ("Ваша PS5 не зберегла", "Ваш ПК не зберіг"),
    ("на вашу PS5", "на ваш ПК"), ("на вашій PS5", "на вашому ПК"), ("ваша PS5", "ваш ПК"), ("Ваша PS5", "Ваш ПК"), ("PS5", "ПК")],
    "tr": [("PS5'teki", "PC'deki"), ("PS5'inde", "PC'nde"), ("PS5'ine", "PC'ne"), ("PS5'in", "PC'n")],
}
KEEP = "PS5-Free-Radio-FM"                    # the repository


def no_nanodns(line):
    """nanoDNS is a PS5 program: only the first sentence of its hint, key and translation."""
    return re.sub(r'"([^"]*?[.。]|[^"]*?(?= หาก))[^"]*nanoDNS[^"]*"', r'"\1"', line)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    page = open(sys.argv[1], encoding="utf-8").read()
    page = page.replace(KEEP, "\0")
    for a, b in ((r"/data/gta6-free-radio-fm/network.txt", r"%APPDATA%\FreeRadioFM\network.txt"),
                 (r"/data/gta6-free-radio-fm/music", r"%USERPROFILE%\\Music")):
        assert page.count(a) == 1, a
        page = page.replace(a, b)
    # the PC has other keys: web/pc_keys.html comes in here
    # ponytail: not the pad outside the menu and in the wheel: into that file when the PC has them
    page, n = re.subn(r' *<section class="card" aria-label="Controls on the PS5">.*?</section>\n', "\1", page, flags=re.S)
    assert n == 1
    page = "".join(no_nanodns(line) for line in page.splitlines(True))
    for lang, rules in RULES.items():
        start = page.index('\n"%s": {\n' % lang)
        end = page.index("\n}", start)
        rows = [re.match(r'( *"[^"]*": )(.*)', row, re.S) for row in page[start:end].split("\n")]
        text = [m.group(2) if m else "" for m in rows]
        for a, b in rules:
            assert any(a in t for t in text), "%s: no sentence has %r any more" % (lang, a)
            text = [t.replace(a, b) for t in text]
        lines = page[start:end].split("\n")
        page = page[:start] + "\n".join(m.group(1) + t if m else l for m, t, l in zip(rows, text, lines)) + page[end:]
    page = page.replace("PS5", "PC").replace("\0", KEEP)
    languages = set(re.findall(r'^"([a-zA-Z-]+)": \{$', page, re.M))
    for name, count, place in (("pc_phone.html", 8, '  <section class="card" id="nowcard"'), ("pc_keys.html", 11, "\1")):
        card, script = open(os.path.join(os.path.dirname(sys.argv[1]), name), encoding="utf-8").read().split("<!-- script -->\n")
        texts = json.loads(re.search(r"var [A-Z]+_T = (\{.*?\n\});", script, re.S).group(1))
        assert set(texts) == languages and {len(v) for v in texts.values()} == {count}, "a language of " + name
        for before, part in ((place, card), ("setInterval(function () { if (!demo) load(); }", script)):
            assert page.count(before) == 1, before
            page = page.replace(before, part + before)
    page = page.replace("\1", "")
    os.makedirs(os.path.dirname(sys.argv[2]) or ".", exist_ok=True)
    with open(sys.argv[2], "w", encoding="utf-8", newline="\n") as f:
        f.write(page)


if __name__ == "__main__":
    main()
