#!/bin/sh
# rmcopy.c -> rm.bin (the menu's copy thread and its one-shot start hook) -> rm_cave.py -> ../rm_cave.h
# Needs clang, python3 and either ld.lld + llvm-objcopy or GNU ld + objcopy.
set -e
cd "$(dirname "$0")"
T=${TMPDIR:-/tmp}/rm_cave.$$
mkdir -p "$T"
clang -target x86_64-unknown-linux-gnu -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -mgeneral-regs-only \
  -fno-asynchronous-unwind-tables -fno-stack-protector -fno-builtin -fno-jump-tables -fcf-protection=none \
  -c rmcopy.c -o "$T/rm.o"
if command -v ld.lld >/dev/null 2>&1; then LD=ld.lld; OC=llvm-objcopy; else LD=ld; OC=objcopy; fi
$LD -T rm.ld -o "$T/rm.elf" "$T/rm.o"
$OC -O binary -j .text "$T/rm.elf" "$T/rm.bin"
python3 rm_cave.py "$T/rm.bin"
rm -rf "$T"
