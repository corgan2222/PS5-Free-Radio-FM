#!/usr/bin/env python3
"""Checks src/vip/icon_cave.h without the game: every jump, call and rip-relative access in both generated blobs lands
where it is meant to, and the two site jumps lead to the blobs.

    python3 tests/icon_cave_check.py        (from the repository root; needs objdump from binutils)
"""
import os
import re
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
H = open(os.path.join(ROOT, "src", "vip", "icon_cave.h")).read()


def define(n):
    return int(re.search(r"#define %s (0x[0-9A-F]+|\d+)" % n, H).group(1), 0)


def blob(n):
    body = re.search(r"%s\[\d+\] = \{(.*?)\};" % n, H, re.S).group(1)
    return bytes(int(x, 16) for x in re.findall(r"0x([0-9A-F]{2})", body))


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
            rows.append((int(m.group(1), 16), bytes.fromhex(m.group(2).replace(" ", "")), m.group(3)))
    return out, rows


def targets(rows):
    """(address, kind, target) for every direct branch and every rip-relative operand."""
    res = []
    for a, b, t in rows:
        m = re.match(r"(j\w+|call)\s+0x([0-9a-f]+)", t)
        if m:
            res.append((a, m.group(1), int(m.group(2), 16)))
        m = re.search(r"# 0x([0-9a-f]+)", t)
        if m:
            res.append((a, "rip", int(m.group(1), 16)))
    return res


def rel_target(site, jmp):
    assert jmp[0] == 0xE9 and len(jmp) == 5
    return site + 5 + struct.unpack("<i", jmp[1:])[0]


fails = []


def expect(cond, msg):
    print(("ok   " if cond else "FAIL ") + msg)
    if not cond:
        fails.append(msg)


ich, ich_at = blob("ICH_CAVE"), define("ICH_CAVE_RVA")
ip, ip_at = blob("IP_CAVE"), define("IP_CAVE_RVA")
ich_site, ip_site = define("ICH_SITE_RVA"), define("IP_SITE_RVA")
ic, data, size = define("IC_RVA"), define("IP_DATA_RVA"), define("IP_SIZE")
expect(len(ich) == define("ICH_CAVE_LEN") and len(ip) == define("IP_CAVE_LEN"), "blob lengths match their defines")
expect(rel_target(ich_site, blob("ICH_SITE_JMP")) == ich_at, "text lookup jump -> icon hook 0x%x" % ich_at)
expect(rel_target(ip_site, blob("IP_SITE_JMP")) == ip_at, "image site jump -> image hook 0x%x" % ip_at)
expect(blob("ICH_SITE_ORIG") == bytes.fromhex("554889e541574156"), "text lookup original bytes")
expect(blob("IP_SITE_ORIG") == bytes.fromhex("488b314885f67428"), "image site original bytes")
ip_cont, ip_zero = ip_site + 8, ip_site + 8 + 0x28
expect(ip_site + 6 + 2 + 0x28 == ip_zero, "the site's je +0x28 goes to 0x%x" % ip_zero)
# free code and data as measured on the running game, minus what is ours already
free_code = [(0x8F6B300, 0x8F6B9A0), (0x8F6BC60, 0x8F6BF80)]
free_bss = [(0xE7C63C0, 0xE7C6CC0), (0xE7C6F10, 0xE7C7000)]
expect(any(lo <= ich_at and ich_at + len(ich) <= hi for lo, hi in free_code), "icon hook inside free code")
expect(any(lo <= ip_at and ip_at + len(ip) <= hi for lo, hi in free_code), "image hook inside free code")
expect(ich_at + len(ich) <= ip_at, "icon hook ends before the image hook")
expect(any(lo <= ic and ic + 0x28 <= hi for lo, hi in free_bss), "request block inside free data")
expect(any(lo <= data and data + size <= hi for lo, hi in free_bss), "image hook data inside free data")
expect(ic + 0x28 <= data or data + size <= ic, "request block and image hook data apart")

# icon hook: branches inside itself or to the three game addresses; data only in the request block
out1, rows1 = disasm(ich, ich_at)
game = {ich_site + 8: "behind the text lookup's first 8 bytes", 0x8EE1900: "UI image factory", 0x8EF1290: "GetTexture"}
for a, k, t in targets(rows1):
    if k == "rip":
        ok = ic <= t < ic + 0x28 or ich_at <= t < ich_at + len(ich)
        expect(ok, "icon hook 0x%x: rip-relative 0x%x in the request block or itself" % (a, t))
    else:
        ok = ich_at <= t < ich_at + len(ich) or t in game
        expect(ok, "icon hook 0x%x: %s 0x%x %s" % (a, k, t, game.get(t, "(inside)")))
expect(ich[0x12:0x1A] == bytes.fromhex("554889e541574156") and rel_target(ich_at + 0x1A, ich[0x1A:0x1F]) == ich_site + 8,
       "icon hook runs the lookup's own 8 bytes, then jumps to 0x%x" % (ich_site + 8))
expect(not any(r[1] and r[1][0] == 0xC3 for r in rows1 if r[0] < ich_at + 0x1F), "no ret before the lookup goes on")

# image hook: exactly the planned instruction sequence
out2, rows2 = disasm(ip, ip_at)
expect(ip[:8] == bytes.fromhex("488b314885f674") + ip[7:8], "image hook starts with the site's mov / test / je")
for a, k, t in targets(rows2):
    if k == "rip":
        expect(data <= t < data + size, "image hook 0x%x: rip-relative 0x%x in its data" % (a, t))
    else:
        expect(ip_at <= t < ip_at + len(ip) or t in (ip_cont, ip_zero), "image hook 0x%x: %s 0x%x" % (a, k, t))
outs = [(a, t) for a, k, t in targets(rows2) if k == "jmp" and not ip_at <= t < ip_at + len(ip)]
expect([t for _, t in outs] == [ip_cont, ip_cont, ip_zero], "three ways out: ours, the game's, the je's target")
for a, _ in outs[:2]:
    prev = [r for r in rows2 if r[0] < a][-1]
    expect(prev[1] == bytes.fromhex("31d2"), "xor edx, edx right before the jump at 0x%x" % a)
je0 = [t for a, k, t in targets(rows2) if a == ip_at + 6][0]
expect(rel_target(je0, ip[je0 - ip_at:je0 - ip_at + 5]) == ip_zero, "rsi == 0 goes to 0x%x as the original je" % ip_zero)
used = [r for r in rows2 if r[1] == bytes.fromhex("4889c6")]
expect(len(used) == 1, "rsi replaced in exactly one place")
want_rip = {"KEY": 0, "GRC": 8, "IMG": 0x10, "UITEX": 0x18}
for name, off in want_rip.items():
    expect(any(k == "rip" and t == data + off for _, k, t in targets(rows2)), "image hook reads %s at 0x%x" % (name, data + off))

if "-v" in sys.argv:
    print(out1, out2)
print("ALL OK" if not fails else "%d FAILED" % len(fails))
sys.exit(1 if fails else 0)
