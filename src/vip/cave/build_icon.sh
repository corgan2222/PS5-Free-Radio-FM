#!/bin/sh
# icon.c -> icon.bin (the one-shot icon hook) -> icon_cave.py -> ../icon_cave.h (with the image hook).
# Needs clang, python3 and GNU ld and objcopy, or else ld.lld and llvm-objcopy (also with a version suffix).
set -e
cd "$(dirname "$0")"
pick() { for t in "$@"; do if command -v "$t" >/dev/null 2>&1; then echo "$t"; return; fi; done; echo "none of: $*" >&2; exit 1; }
CC=$(pick clang clang-18)
# GNU ld first: it fills the gaps between functions with NOPs as in the checked-in header; lld fills them with int3.
if command -v ld >/dev/null 2>&1 && command -v objcopy >/dev/null 2>&1; then LD=ld; OC=objcopy
else LD=$(pick ld.lld ld.lld-18); OC=$(pick llvm-objcopy llvm-objcopy-18); fi
T=${TMPDIR:-/tmp}/wheel_icon.$$
mkdir -p "$T"
$CC -target x86_64-unknown-linux-gnu -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -mgeneral-regs-only \
  -fno-asynchronous-unwind-tables -fno-stack-protector -fno-builtin -fno-jump-tables -fcf-protection=none \
  -c icon.c -o "$T/icon.o"
$LD -T icon.ld -o "$T/icon.elf" "$T/icon.o"
$OC -O binary -j .text "$T/icon.elf" "$T/icon.bin"
python3 icon_cave.py "$T/icon.bin"
rm -rf "$T"
