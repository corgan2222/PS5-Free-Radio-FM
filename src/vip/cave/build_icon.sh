#!/bin/sh
# icon.c -> icon.bin (the one-shot icon hook) -> icon_cave.py -> ../icon_cave.h (with the image hook).
# Needs clang, python3 and either ld.lld + llvm-objcopy or GNU ld + objcopy.
set -e
cd "$(dirname "$0")"
T=${TMPDIR:-/tmp}/wheel_icon.$$
mkdir -p "$T"
clang -target x86_64-unknown-linux-gnu -Os -ffreestanding -fpie -fvisibility=hidden -mno-red-zone -mgeneral-regs-only \
  -fno-asynchronous-unwind-tables -fno-stack-protector -fno-builtin -fno-jump-tables -fcf-protection=none \
  -c icon.c -o "$T/icon.o"
if command -v ld.lld >/dev/null 2>&1; then LD=ld.lld; OC=llvm-objcopy; else LD=ld; OC=objcopy; fi
$LD -T icon.ld -o "$T/icon.elf" "$T/icon.o"
$OC -O binary -j .text "$T/icon.elf" "$T/icon.bin"
python3 icon_cave.py "$T/icon.bin"
rm -rf "$T"
