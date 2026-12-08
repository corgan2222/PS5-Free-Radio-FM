#!/usr/bin/env python3
"""Checks src/vip/out_cave.h without the game: every jump, call and rip-relative access of the radio's audio output
thread and its start hook lands where it is meant to, the site jump leads to it, it stays inside its reserved code and
data and apart from every other piece of code this repository puts into the game, and it reads no data from code
memory.

    python3 tests/out_cave_check.py [-v]      (from the repository root; needs objdump from binutils)
"""
import os
import re
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
H = open(os.path.join(ROOT, "src", "vip", "out_cave.h")).read()
BLK = open(os.path.join(ROOT, "src", "vip", "out_block.h")).read()
ICON = open(os.path.join(ROOT, "src", "vip", "icon_cave.h")).read()
TXT = open(os.path.join(ROOT, "src", "vip", "txt_cave.h")).read()
RI = open(os.path.join(ROOT, "src", "vip", "ri_cave.h")).read()
RM = open(os.path.join(ROOT, "src", "menu", "rm_cave.h")).read()
RMB = open(os.path.join(ROOT, "src", "menu", "rm_block.h")).read()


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


code, at, site = blob("OUT_CAVE"), define("OUT_CAVE_RVA"), define("OUT_SITE_RVA")
ob, ob_span = define("OB_RVA", BLK), define("OB_SPAN", BLK)
frames, grain = define("OB_FRAMES", BLK), define("OB_GRAIN", BLK)
SITE8 = site + 8
ORIG = bytes.fromhex("554889e541574156")

expect(len(code) == define("OUT_CAVE_LEN"), "blob length matches its define (%d bytes)" % len(code))
expect(0x8F6BC60 <= at and at + len(code) <= 0x8F6BF80, "code inside the reserved 0x8F6BC60..0x8F6BF80")
expect(0xE7C6600 <= ob and ob + ob_span <= 0xE7C6700, "block inside the reserved 0xE7C6600..0xE7C6700")
expect(site == 0x1F6B340 and blob("OUT_SITE_ORIG") == ORIG, "site is the text lookup with its original 8 bytes")
expect(rel_target(site, blob("OUT_SITE_JMP")) == at, "site jump -> output hook 0x%x" % at)
expect(frames & (frames - 1) == 0 and frames % grain == 0 and frames == 32768 and grain == 512,
       "ring of %d frames, a power of two and a multiple of %d" % (frames, grain))

# apart from every other piece of code and data this repository puts into the game
others_code = [(define("ICH_CAVE_RVA", ICON), define("ICH_CAVE_LEN", ICON)),
               (define("IP_CAVE_RVA", ICON), define("IP_CAVE_LEN", ICON)),
               (define("TXT_CAVE_RVA", TXT), define("TXT_CAVE_LEN", TXT)),
               (define("TRK_CAVE_RVA", TXT), define("TRK_CAVE_LEN", TXT)),
               (define("RI_CAVE_RVA", RI), define("RI_CAVE_LEN", RI)),
               (define("RM_CAVE_RVA", RM), define("RM_CAVE_LEN", RM)),
               (0x8F6B300, 0x8F6B4B4 - 0x8F6B300), (0x8F6B600, 0x8F6B67B - 0x8F6B600),
               (0x8F6B680, 0x8F6B9A0 - 0x8F6B680), (0x8F6B9A0, 0x8F6BBE4 - 0x8F6B9A0),
               (0x8F6BC00, 0x8F6BC58 - 0x8F6BC00)]
for a, n in others_code:
    expect(a + n <= at or at + len(code) <= a, "code apart from 0x%x..0x%x" % (a, a + n))
others_data = [(define("IC_RVA", ICON), 0x28), (define("IP_DATA_RVA", ICON), define("IP_SIZE", ICON)),
               (0xE7C63C0, 0xE7C6448 - 0xE7C63C0), (define("RB_RVA", RMB), define("RB_SPAN", RMB)),
               (define("TXT_SLOT_RVA", TXT), 8), (define("TRK_SLOT_RVA", TXT), 8), (0xE7C6E00, 0x80),
               (0xE7C6CC0, 0xE7C6F10 - 0xE7C6CC0), (0xE7C5800, 0x70)]
for a, n in others_data:
    expect(a + n <= ob or ob + ob_span <= a, "block apart from 0x%x..0x%x" % (a, a + n))
mine = blob("OUT_SITE_JMP")
theirs = [blob("TXT_SITE_JMP", TXT), blob("ICH_SITE_JMP", ICON), blob("RM_SITE_JMP", RM)]
listed = [bytes(int(x, 16) for x in r.split(", "))
          for r in re.findall(r"\{ ((?:0x[0-9A-F]{2}, ){4}0x[0-9A-F]{2}) \}", H.split("OUT_OTHER_JMP")[1])]
expect(listed == theirs, "OUT_OTHER_JMP holds the text capture's, the icon hook's and the menu's site jumps")
expect(mine not in theirs, "our site jump differs from theirs")

out, rows = disasm(code, at)
end = at + len(code)
# the hook: the lookup's own 8 bytes, then the jump behind them, before anything else can run
expect(rows[0][2].startswith("cmpl") and "$0x1" in rows[0][2] and ("# 0x%x" % ob) in rows[0][2],
       "hook starts with cmpl $1, start_req (0x%x)" % ob)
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
            expect(ob <= dest < ob + ob_span, "0x%x: rip-relative 0x%x in the block" % (a, dest))
        rip_reads.append(dest)
    if t.startswith("jmp") and "*" in t:
        expect(False, "0x%x: no indirect jump (%s)" % (a, t))
indirect = [(a, t) for a, _, t in rows if t.startswith("call") and "*" in t]
expect(len(indirect) == 5, "five indirect calls: pthread_create, malloc, usleep, open, output (%s)"
       % ", ".join(t for _, t in indirect))
# function pointers come from a register or the thread's own stack, never straight out of the block
expect(all(re.fullmatch(r"call\s+\*(%r\w+|(0x[0-9a-f]+)?\(%rsp\))", t) for _, t in indirect),
       "every indirect call goes through a register or the stack")
expect(any(d == ob for d in rip_reads), "block addressed")
texts = [t for _, _, t in rows]
expect(any(re.fullmatch(r"mov\s+\$0x%x,%%edi" % (frames * 4), t) for t in texts), "malloc of %d bytes" % (frames * 4))
mask = (frames * 4 - 1) & ~(grain * 4 - 1)
expect(any(re.fullmatch(r"and\s+\$0x%x,%%e\w\w" % mask, t) for t in texts),
       "ring offset masked with 0x%x: a block of %d bytes always ends inside the ring" % (mask, grain * 4))
# sceAudioOutOpen(255, 0, 0, 512, 48000, 1) right before an indirect call
opened = False
for i, (a, _, t) in enumerate(rows):
    if t.startswith("call") and "*" in t:
        prev = " ; ".join(x[2] for x in rows[max(0, i - 6):i])
        opened |= all(s in prev for s in ("$0xff,%edi", "$0x%x,%%ecx" % grain, "$0xbb80,%r8d", "$0x1,%r9d")) \
            and "%esi,%esi" in prev and "%edx,%edx" in prev
expect(opened, "open called with user 255, type 0, index 0, %d frames, 48000 Hz, param 1" % grain)

if "-v" in sys.argv:
    print(out)
print("ALL OK" if not fails else "%d FAILED" % len(fails))
sys.exit(1 if fails else 0)
