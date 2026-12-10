#!/bin/sh
# rmcopy.c -> rm.bin (the menu's copy thread and its one-shot start hook) -> rm_cave.py -> ../rm_cave.h
# Needs clang, python3 and GNU ld and objcopy, or else ld.lld and llvm-objcopy (also with a version suffix).
set -e
cd "$(dirname "$0")"
pick() { for t in "$@"; do if command -v "$t" >/dev/null 2>&1; then echo "$t"; return; fi; done; echo "none of: $*" >&2; exit 1; }
CC=$(pick clang clang-18)
# GNU ld first: it fills the gaps between functions with NOPs as in the checked-in header; lld fills them with int3.
if command -v ld >/dev/null 2>&1 && command -v objcopy >/dev/null 2>&1; then LD=ld; OC=objcopy
else LD=$(pick ld.lld ld.lld-18); OC=$(pick llvm-objcopy llvm-objcopy-18); fi
T=${TMPDIR:-/tmp}/rm_cave.$$
mkdir -p "$T"
$CC -target x86_64-unknown-linux-gnu -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -mgeneral-regs-only \
  -fno-asynchronous-unwind-tables -fno-stack-protector -fno-builtin -fno-jump-tables -fcf-protection=none \
  -c rmcopy.c -o "$T/rm.o"
$LD -T rm.ld -o "$T/rm.elf" "$T/rm.o"
$OC -O binary -j .text "$T/rm.elf" "$T/rm.bin"
python3 rm_cave.py "$T/rm.bin"
rm -rf "$T"
