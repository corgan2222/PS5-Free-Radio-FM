#!/bin/sh
# outplay.c -> out.bin (the radio's audio output thread and its one-shot start hook) -> out_cave.py -> ../out_cave.h
# Needs clang, python3 and either ld.lld + llvm-objcopy or GNU ld + objcopy.
set -e
cd "$(dirname "$0")"
T=${TMPDIR:-/tmp}/out_cave.$$
mkdir -p "$T"
clang -target x86_64-unknown-linux-gnu -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -mgeneral-regs-only \
  -fno-asynchronous-unwind-tables -fno-stack-protector -fno-builtin -fno-jump-tables -fcf-protection=none \
  -c outplay.c -o "$T/out.o"
if command -v ld.lld >/dev/null 2>&1; then LD=ld.lld; OC=llvm-objcopy; else LD=ld; OC=objcopy; fi
$LD -T out.ld -o "$T/out.elf" "$T/out.o"
$OC -O binary -j .text "$T/out.elf" "$T/out.bin"
python3 out_cave.py "$T/out.bin"
rm -rf "$T"
