#!/usr/bin/env python3
"""Writes ../icon_cave.h: the two pieces of game code behind our own picture in the radio wheel.

1. The icon hook (icon.c, built by build_icon.sh into the .bin given as argument): a one-shot jump at the game's text
   lookup leads there; it asks the game's UI for a 128x128 image and later for its texture.
2. The image hook, assembled here: the game's "UI image from icon key" reads the icon slot's texture at RVA 0x2402FB0
   (`mov rsi, [rcx]; test rsi, rsi; je +0x28`, key in r12). A jump there leads to these bytes. For the borrowed icon
   key they hand over our texture instead, but only while our image still links our UI texture and our grcTexture is
   still held (count at +0x46 >= 2); every other key, and every refusal, takes the game's own texture. Same logic and
   the same registers as VI-Patch's iconpick v2 (src/iconpick2.h), with a single picture and every pointer checked
   for 0 before it is read through: the data lives in the tail of the game's data, which the game clears now and then.

    sh build_icon.sh        (from this folder; runs this script)
"""
import re
import struct
import sys

BASE = 0x400000
ICH_CAVE = 0x8F6B300      # icon hook, must match icon.ld
ICH_END = 0x8F6B600
ICH_SITE = 0x1F6B340      # the text lookup
ICH_ORIG = bytes.fromhex("554889e541574156")   # push rbp; mov rbp,rsp; push r15; push r14
IC = 0xE7C63C0            # request block of icon.c, 0x28 bytes

IP_CAVE = 0x8F6B600       # image hook
IP_END = 0x8F6B700
IP_SITE = 0x2402FB0
IP_ORIG = bytes.fromhex("488b314885f67428")    # mov rsi,[rcx]; test rsi,rsi; je 0x2402FE0
IP_CONT = IP_SITE + 8     # behind the three instructions
IP_ZERO = IP_SITE + 8 + 0x28                   # the je's target
D = 0xE7C6400             # data of the image hook
OFF = dict(KEY=0x00, GRC=0x08, IMG=0x10, UITEX=0x18, SEEN=0x20, USED=0x24, CALLS=0x28, REFUSED=0x2C, LAST=0x30,
           PINNED=0x38, HASH=0x40, SIZE=0x48)

# Free code and data, and what we already use, as measured on the running game.
FREE_CODE = [(0x8F6B300, 0x8F6B9A0), (0x8F6BC60, 0x8F6BF80)]
FREE_BSS = [(0xE7C63C0, 0xE7C6CC0), (0xE7C6F10, 0xE7C7000)]


def inside(a, b, ranges):
    return any(lo <= a and b <= hi for lo, hi in ranges)


def check_ld():
    ld = open("icon.ld").read()
    sym = {k: int(v, 16) for k, v in re.findall(r"^(\w+)\s*=\s*(0x[0-9A-Fa-f]+);", ld, re.M)}
    assert sym["IC"] == IC and sym["SITE8"] == ICH_SITE + 8, sym
    assert "\n  . = 0x%X;" % ICH_CAVE in ld and "<= 0x%X," % ICH_END in ld


def rel32(frm_end, to):
    return struct.pack("<i", to - frm_end)


def assemble(origin, items):
    """items: bytes | ('lbl', name) | ('rip', pre, target, post) | ('j8', op, label) | ('j32', op, target)."""
    size = {"rip": lambda i: len(i[1]) + 4 + len(i[3]), "j8": lambda i: 2, "j32": lambda i: len(i[1]) + 4}
    labels, pc = {}, origin
    for i in items:
        if isinstance(i, bytes):
            pc += len(i)
        elif i[0] == "lbl":
            labels[i[1]] = pc
        else:
            pc += size[i[0]](i)
    out, pc = bytearray(), origin
    for i in items:
        if isinstance(i, bytes):
            out += i
        elif i[0] == "rip":
            end = pc + size["rip"](i)
            out += i[1] + rel32(end, i[2]) + i[3]
        elif i[0] == "j8":
            d = labels[i[2]] - (pc + 2)
            assert -128 <= d < 128
            out += bytes([i[1], d & 0xFF])
        elif i[0] == "j32":
            out += i[1] + rel32(pc + len(i[1]) + 4, i[2])
        elif i[0] == "lbl":
            continue
        pc = origin + len(out)
    return bytes(out)


def d(name):
    return D + OFF[name]


H = bytes.fromhex
ip = assemble(IP_CAVE, [
    H("488b31"),                                # mov rsi, [rcx]            the slot's texture (original)
    H("4885f6"),                                # test rsi, rsi             (original)
    ("j8", 0x74, "zero"),                       # je zero                   no texture: as the original je
    ("rip", H("f0ff05"), d("CALLS"), b""),      # lock inc dword [calls]
    ("rip", H("4c8925"), d("LAST"), b""),       # mov [last], r12           the icon key asked for
    ("rip", H("4c3b25"), d("KEY"), b""),        # cmp r12, [key]
    ("j8", 0x75, "game"),                       # jne game                  another key: the game's own texture
    ("rip", H("f0ff05"), d("SEEN"), b""),       # lock inc dword [seen]
    ("rip", H("488b05"), d("IMG"), b""),        # mov rax, [img]
    H("4885c0"),                                # test rax, rax
    ("j8", 0x74, "refused"),                    # je refused                cleared or not set
    H("488b5010"),                              # mov rdx, [rax+0x10]       the image's UI texture
    H("4885d2"),                                # test rdx, rdx
    ("j8", 0x74, "refused"),                    # je refused
    ("rip", H("483b15"), d("UITEX"), b""),      # cmp rdx, [uitex]
    ("j8", 0x75, "refused"),                    # jne refused               the image lost our texture
    ("rip", H("488b05"), d("GRC"), b""),        # mov rax, [grc]
    H("4885c0"),                                # test rax, rax
    ("j8", 0x74, "refused"),                    # je refused
    H("6683784602"),                            # cmp word [rax+0x46], 2    held by the texture and by us
    ("j8", 0x72, "refused"),                    # jb refused
    H("4889c6"),                                # mov rsi, rax              ours instead of the slot's
    ("rip", H("f0ff05"), d("USED"), b""),       # lock inc dword [used]
    H("31d2"),                                  # xor edx, edx              as iconpick v2 on both ways out
    ("j32", H("e9"), IP_CONT),                  # jmp behind the site
    ("lbl", "refused"),
    ("rip", H("f0ff05"), d("REFUSED"), b""),    # lock inc dword [refused]
    ("lbl", "game"),
    H("31d2"),                                  # xor edx, edx
    ("j32", H("e9"), IP_CONT),                  # jmp behind the site
    ("lbl", "zero"),
    ("j32", H("e9"), IP_ZERO),                  # jmp to the original je's target
])
ip_jmp = b"\xE9" + rel32(IP_SITE + 5, IP_CAVE)
ich_jmp = b"\xE9" + rel32(ICH_SITE + 5, ICH_CAVE)


def main():
    check_ld()
    ich = open(sys.argv[1], "rb").read()
    assert 0 < len(ich) <= ICH_END - ICH_CAVE, len(ich)
    assert len(ip) <= IP_END - IP_CAVE, len(ip)
    assert inside(ICH_CAVE, ICH_END, FREE_CODE) and inside(IP_CAVE, IP_END, FREE_CODE)
    assert inside(IC, IC + 0x28, FREE_BSS) and inside(D, D + OFF["SIZE"], FREE_BSS) and not (IC < D + OFF["SIZE"] and D < IC + 0x28)
    with open("../icon_cave.h", "w", newline="\n") as f:
        f.write("// Generated by cave/build_icon.sh and cave/icon_cave.py: our own picture in the radio wheel.\n#pragma once\n")
        f.write(f"#define ICH_CAVE_RVA 0x{ICH_CAVE:X}ULL\n#define ICH_SITE_RVA 0x{ICH_SITE:X}ULL\n#define ICH_CAVE_LEN {len(ich)}\n")
        f.write(f"#define IC_RVA 0x{IC:X}ULL\n")
        f.write(f"#define IP_CAVE_RVA 0x{IP_CAVE:X}ULL\n#define IP_SITE_RVA 0x{IP_SITE:X}ULL\n#define IP_CAVE_LEN {len(ip)}\n")
        f.write(f"#define IP_DATA_RVA 0x{D:X}ULL\n")
        for k, v in OFF.items():
            f.write(f"#define IP_{k} 0x{v:X}\n")
        for name, data in (("ICH_CAVE", ich), ("ICH_SITE_ORIG", ICH_ORIG), ("ICH_SITE_JMP", ich_jmp),
                           ("IP_CAVE", ip), ("IP_SITE_ORIG", IP_ORIG), ("IP_SITE_JMP", ip_jmp)):
            rows = [", ".join(f"0x{b:02X}" for b in data[i:i + 16]) for i in range(0, len(data), 16)]
            f.write(f"static const unsigned char {name}[{len(data)}] = {{\n  " + ",\n  ".join(rows) + "\n};\n")
    print("icon hook", len(ich), "bytes, image hook", len(ip), "bytes")


if __name__ == "__main__":
    main()
