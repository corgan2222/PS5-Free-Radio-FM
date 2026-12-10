#!/usr/bin/env python3
"""Writes icon.png beside this file: the player's four bars on the night-coloured tile, 256 x 256.

    python make_icon.py
"""
import struct, zlib
from pathlib import Path

S = 256
NIGHT = (0x14, 0x0A, 0x26)
BARS = [((0xFF, 0x4F, 0xA3), 0.55), ((0xFF, 0x9A, 0x3C), 1.00), ((0xFF, 0xD1, 0x66), 0.75), ((0x2D, 0xE2, 0xE6), 0.40)]
RADIUS, PAD, GAP, BAR_R = 48, 52, 14, 10


def inside_round(x, y, x0, y0, x1, y1, r):
    """1 when the pixel lies in the rectangle with rounded corners."""
    if not (x0 <= x < x1 and y0 <= y < y1):
        return False
    cx = min(max(x, x0 + r), x1 - 1 - r)
    cy = min(max(y, y0 + r), y1 - 1 - r)
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r


bar_w = (S - 2 * PAD - 3 * GAP) // 4
rows = []
for y in range(S):
    row = bytearray([0])
    for x in range(S):
        px = (0, 0, 0, 0)
        if inside_round(x, y, 0, 0, S, S, RADIUS):
            px = NIGHT + (255,)
            for i, (colour, height) in enumerate(BARS):
                x0 = PAD + i * (bar_w + GAP)
                top = S - PAD - int((S - 2 * PAD) * height)
                if inside_round(x, y, x0, top, x0 + bar_w, S - PAD, BAR_R):
                    px = colour + (255,)
        row += bytes(px)
    rows.append(bytes(row))


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)


png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", S, S, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b"")
out = Path(__file__).with_name("icon.png")
out.write_bytes(png)
print(out.name, len(png), "bytes")
