#!/usr/bin/env python3
"""Fails when code of the project this repository was cloned from is still in HEAD.

    python3 tools/check_no_foreign.py        (from anywhere inside the repository)

Three checks:
  - no path of the clone's starting commit BASE exists in HEAD, except the files listed in REWRITTEN and
    src/third_party/;
  - no line of the old stream reader, resampler and bridge header (OLD_SOURCES) appears verbatim in any file of HEAD
    outside src/third_party/. Lines shorter than MIN_LINE characters, #include lines and lines without a letter or
    digit are left out, and so are the few call idioms in IDIOMS, each made only of GENERIC names;
  - no file of HEAD names the old project (OLD_NAMES, any case), except README.md and the one folder name the
    frame-generation mod requires (ALLOWED_NAME_LINES).
"""
import re
import subprocess
import sys

BASE = "a236d2c"
REWRITTEN = {"README.md", ".gitignore", "Makefile"}
OLD_SOURCES = ["src/player/stream.c", "src/player/stream.h", "src/player/resample.h", "src/player/fm_bridge.h"]
MIN_LINE = 25
# Lines that any C program writes the same way when it calls these functions; their presence says nothing about
# where the code came from.
IDIOMS = {
    "for (int i = 0; i < n; i++) {",
    "int s = socket(AF_INET, SOCK_DGRAM, 0);",
    "int s = socket(AF_INET, SOCK_STREAM, 0);",
    "setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);",
    "clock_gettime(CLOCK_REALTIME, &ts);",
    "int n = snprintf(req, sizeof req,",
}
# The only names an idiom may hold: C, the C library, POSIX sockets, and one-letter or conventional local names.
GENERIC = {"for", "int", "sizeof", "i", "n", "s", "tv", "ts", "req", "socket", "setsockopt", "snprintf", "clock_gettime",
           "AF_INET", "SOCK_DGRAM", "SOCK_STREAM", "SOL_SOCKET", "SO_RCVTIMEO", "CLOCK_REALTIME"}
# Written in parts, so that this file does not name them itself.
OLD_NAMES = ["master" + "sword", "gta6" + "-fm", "gta6" + "fm"]
ALLOWED_NAME_LINES = {("src/player/mvfg_bridge.h", '#define MVFG_RADIO_DIR "/data/' + "gta6" + '-fm"')}


def git(*args):
    return subprocess.run(["git", *args], check=True, capture_output=True).stdout


def paths(rev):
    return set(git("ls-tree", "-r", "-z", "--name-only", rev).decode().split("\0")) - {""}


def third_party(path):
    return path.startswith("src/third_party/")


def main():
    problems = []
    for idiom in sorted(IDIOMS):
        extra = set(re.findall(r"[A-Za-z_][A-Za-z0-9_]*", idiom)) - GENERIC
        if extra:
            problems.append("IDIOMS holds a name that is not generic (%s): %s" % (", ".join(sorted(extra)), idiom))
    head = paths("HEAD")
    for p in sorted(paths(BASE) & head):
        if p not in REWRITTEN and not third_party(p):
            problems.append("path from %s still present: %s" % (BASE, p))

    old_lines = set()
    for src in OLD_SOURCES:
        for line in git("show", "%s:%s" % (BASE, src)).decode("utf-8", "replace").splitlines():
            line = line.strip()
            if (len(line) >= MIN_LINE and not line.startswith("#include") and re.search(r"[A-Za-z0-9]", line)
                    and line not in IDIOMS):
                old_lines.add(line)

    checked = 0
    for p in sorted(head):
        if third_party(p):
            continue
        data = git("show", "HEAD:" + p)
        if b"\0" in data:
            continue                                   # binary
        text = data.decode("utf-8", "replace")
        checked += 1
        for line in sorted(old_lines):
            if line in text:
                problems.append("%s holds a line of the old sources: %s" % (p, line))
        if p == "README.md":
            continue
        for n, line in enumerate(text.splitlines(), 1):
            low = line.lower()
            if any(name in low for name in OLD_NAMES) and (p, line.split("/*")[0].strip()) not in ALLOWED_NAME_LINES:
                problems.append("%s:%d names the old project: %s" % (p, n, line.strip()))

    for msg in problems:
        print(msg)
    if problems:
        print("%d finding(s)" % len(problems))
        return 1
    print("no foreign paths or lines (%d old lines, %d files checked)" % (len(old_lines), checked))
    return 0


if __name__ == "__main__":
    sys.exit(main())
