#!/usr/bin/env python3
"""Checks src/menu/rm_cave.h without the game: every jump, call and rip-relative access of the menu's copy thread and
its start hook lands where it is meant to, the site jump leads to it, it stays inside its reserved code and data and
apart from every other piece of code this repository puts into the game, and it reads no data from code memory.

    python3 tests/rm_cave_check.py [-v]      (from the repository root; needs objdump from binutils)
"""
import os
import re
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
H = open(os.path.join(ROOT, "src", "menu", "rm_cave.h")).read()
BLK = open(os.path.join(ROOT, "src", "menu", "rm_block.h")).read()
ICON = open(os.path.join(ROOT, "src", "vip", "icon_cave.h")).read()
TXT = open(os.path.join(ROOT, "src", "vip", "txt_cave.h")).read()
RI = open(os.path.join(ROOT, "src", "vip", "ri_cave.h")).read()


def define(n, h=H):
    return int(re.search(r"#define %s (0x[0-9A-Fa-f]+|\d+)" % n, h).group(1).rstrip("uUlL"), 0)


def blob(n, h=H):
    body = re.search(r"%s\[\d+\] = \{(.*?)\};" % n, h, re.S).group(1)
    return bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", body))


def disasm(data, vma):
    with tempfile.NamedTemporaryFile(suffix=".bin", delete=False) as f:
        f.write(data)
    try:
        out = subprocess.run(["objdump", "-D", "-b", "binary", "-m", "i386:x86-64", "--adjust-vma=0x%x" % vma, f.name],
                             check=True, capture_output=True, text=True).stdout
    finally:
        os.unlink(f.name)
    rows = []
    for line in out.splitlines():
        m = re.match(r"\s*([0-9a-f]+):\t([0-9a-f ]+)\t(.*)", line)
        if m:
            rows.append((int(m.group(1), 16), bytes.fromhex(m.group(2).replace(" ", "")), m.group(3).strip()))
    return out, rows


fails = []


def expect(cond, msg):
    print(("ok   " if cond else "FAIL ") + msg)
    if not cond:
        fails.append(msg)


def rel_target(site, jmp):
    assert jmp[0] == 0xE9 and len(jmp) == 5
    return site + 5 + struct.unpack("<i", jmp[1:])[0]


code, at, site = blob("RM_CAVE"), define("RM_CAVE_RVA"), define("RM_SITE_RVA")
rb = define("RB_RVA", BLK)
rb_span = define("RB_SPAN", BLK)
FMB, FMB_LEN = 0xE7C5800, 0x70
SITE8 = site + 8
ORIG = bytes.fromhex("554889e541574156")

expect(len(code) == define("RM_CAVE_LEN"), "blob length matches its define (%d bytes)" % len(code))
expect(0x8F6A700 <= at and at + len(code) <= 0x8F6AF80, "code inside the reserved 0x8F6A700..0x8F6AF80")
expect(0xE7C6500 <= rb and rb + rb_span <= 0xE7C6600, "block inside the reserved 0xE7C6500..0xE7C6600")
expect(site == 0x1F6B340 and blob("RM_SITE_ORIG") == ORIG, "site is the text lookup with its original 8 bytes")
expect(rel_target(site, blob("RM_SITE_JMP")) == at, "site jump -> copy hook 0x%x" % at)

# apart from every other piece of code and data this repository puts into the game
others_code = [(define("ICH_CAVE_RVA", ICON), define("ICH_CAVE_LEN", ICON)),
               (define("IP_CAVE_RVA", ICON), define("IP_CAVE_LEN", ICON)),
               (define("TXT_CAVE_RVA", TXT), define("TXT_CAVE_LEN", TXT)),
               (define("TRK_CAVE_RVA", TXT), define("TRK_CAVE_LEN", TXT)),
               (define("RI_CAVE_RVA", RI), define("RI_CAVE_LEN", RI))]
for a, n in others_code:
    expect(a + n <= at or at + len(code) <= a, "code apart from 0x%x..0x%x" % (a, a + n))
others_data = [(define("IC_RVA", ICON), 0x28), (define("IP_DATA_RVA", ICON), define("IP_SIZE", ICON)),
               (define("TXT_SLOT_RVA", TXT), 8), (define("TRK_SLOT_RVA", TXT), 8), (0xE7C6E00, 0x80),
               (0xE7C6CC0, 0xC0), (0xE7C6D80, 0x100), (FMB, FMB_LEN)]
for a, n in others_data:
    expect(a + n <= rb or rb + rb_span <= a, "block apart from 0x%x..0x%x" % (a, a + n))
mine = blob("RM_SITE_JMP")
theirs = [blob("TXT_SITE_JMP", TXT), blob("ICH_SITE_JMP", ICON)]
listed = [bytes(int(x, 16) for x in r.split(", "))
          for r in re.findall(r"\{ ((?:0x[0-9A-F]{2}, ){4}0x[0-9A-F]{2}) \}", H.split("RM_OTHER_JMP")[1])]
expect(listed == theirs, "RM_OTHER_JMP holds the text capture's and the icon hook's site jumps")
expect(mine not in theirs, "our site jump differs from theirs")

out, rows = disasm(code, at)
end = at + len(code)
# the hook: the lookup's own 8 bytes, then the jump behind them, before anything else can run
expect(rows[0][2].startswith("cmpl") and "$0x1" in rows[0][2] and ("# 0x%x" % rb) in rows[0][2],
       "hook starts with cmpl $1, start_req (0x%x)" % rb)
expect(rows[1][2].startswith("je "), "then je to the request path")
expect(code[9:17] == ORIG, "the lookup's own 8 bytes at +9")
jmp_row = [r for r in rows if r[0] == at + 17][0]
expect(jmp_row[1][0] == 0xE9 and rel_target(at + 17, jmp_row[1]) == SITE8, "then jmp 0x%x" % SITE8)
expect(not any(r[1] and r[1][0] == 0xC3 for r in rows if r[0] < at + 22), "no ret before the lookup goes on")

rip_reads = []
for a, b, t in rows:
    m = re.match(r"(j\w+|call)\s+0x([0-9a-f]+)", t)
    if m:
        dest = int(m.group(2), 16)
        ok = at <= dest < end or dest == SITE8
        expect(ok, "0x%x: %s 0x%x %s" % (a, m.group(1), dest, "(behind the lookup's 8 bytes)" if dest == SITE8 else ""))
    m = re.search(r"# 0x([0-9a-f]+)", t)
    if m:
        dest = int(m.group(1), 16)
        if at <= dest < end:
            expect(t.startswith("lea"), "0x%x: only the address of its own code is taken (%s)" % (a, t))
        else:
            ok = rb <= dest < rb + rb_span or FMB <= dest < FMB + FMB_LEN
            expect(ok, "0x%x: rip-relative 0x%x in the block or the fm_bridge" % (a, dest))
        rip_reads.append(dest)
    if t.startswith("jmp") and "*" in t:
        expect(False, "0x%x: no indirect jump (%s)" % (a, t))
indirect = [t for _, _, t in rows if t.startswith("call") and "*" in t]
expect(len(indirect) == 3, "three indirect calls: pthread_create, malloc, usleep (%s)" % ", ".join(indirect))
expect(any(d == rb for d in rip_reads) and any(d == FMB for d in rip_reads), "block and fm_bridge addressed")
expect(sum(1 for _, b, _ in rows if b == bytes.fromhex("f3a4")) == 1, "one rep movsb: the copy")

if "-v" in sys.argv:
    print(out)
print("ALL OK" if not fails else "%d FAILED" % len(fails))
sys.exit(1 if fails else 0)
