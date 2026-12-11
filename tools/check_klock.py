#!/usr/bin/env python3
"""Fails when code outside src/player/klock.c calls the payload SDK's kernel or debugger helpers directly.

    python3 tools/check_klock.py        (from the repository's root)

Those helpers share one pipe and socket pair of the process and must never run in two threads at once; the kx_*
wrappers in src/player/klock.h hold one mutex around each call. Looked for, outside comments: a call of mdbg_*,
kernel_* or dlopen (the SDK's dlopen reads kernel memory), and an #include of <ps5/kernel.h> or <ps5/mdbg.h>.
src/third_party/ and the code caves (src/*/cave/, they run inside the game) are left out.
"""
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
WRAPPER = "src/player/klock.c"
CALL = re.compile(r"\b(mdbg_\w+|kernel_\w+|dlopen)\s*\(")
INCLUDE = re.compile(r"#\s*include\s*<ps5/(kernel|mdbg)\.h>")
COMMENT = re.compile(r"//[^\n]*|/\*.*?\*/", re.S)


def problems_in(rel, text):
    out = []
    code = COMMENT.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)   # keeps the line numbers
    for no, line in enumerate(code.split("\n"), 1):
        for m in CALL.finditer(line):
            out.append("%s:%d: %s() called directly: use kx_%s from src/player/klock.h (one lock for every SDK kernel call)"
                       % (rel, no, m.group(1), m.group(1).replace("kernel_", "", 1)))
        if INCLUDE.search(line):
            out.append("%s:%d: <ps5/%s.h> included: only src/player/klock.c may; include \"klock.h\" instead"
                       % (rel, no, INCLUDE.search(line).group(1)))
    return out


def main():
    problems = []
    src = os.path.join(ROOT, "src")
    for d, dirs, files in os.walk(src):
        rel_d = os.path.relpath(d, ROOT).replace(os.sep, "/")
        dirs[:] = [x for x in dirs if not (rel_d == "src" and x == "third_party") and x != "cave"]
        for f in files:
            rel = rel_d + "/" + f
            if not f.endswith((".c", ".h")) or rel == WRAPPER:
                continue
            with open(os.path.join(d, f), encoding="utf-8", errors="replace") as fh:
                problems += problems_in(rel, fh.read())
    # the check itself: a direct call is found, a comment and a wrapper call are not
    assert problems_in("x.c", "int a = mdbg_copyout(p, 1, b, 2);")
    assert not problems_in("x.c", "/* mdbg_copyout(p) */ int a = kx_mdbg_copyout(p, 1, b, 2); // dlopen(x)")
    for p in problems:
        print(p)
    if problems:
        sys.exit("check_klock: %d direct SDK kernel call(s); route them through src/player/klock.h" % len(problems))
    print("ok: every SDK kernel call goes through src/player/klock.c")


if __name__ == "__main__":
    main()
