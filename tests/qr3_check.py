#!/usr/bin/env python3
"""Compares src/menu/qr3.h with the Python package qrcode: same version, level and mask must give the same modules.

    cc -Isrc/menu -o /tmp/qr3_test tests/qr3_test.c && python3 tests/qr3_check.py /tmp/qr3_test      (needs: pip install qrcode)
"""
import subprocess, sys
import qrcode

TEXTS = ["http://192.168.1.50:9180", "http://10.0.0.1:9180", "http://192.168.100.200:9180", "a", "x" * 53]
out = subprocess.run([sys.argv[1]] + TEXTS, capture_output=True, text=True, check=True).stdout.strip().split("\n\n")
assert len(out) == len(TEXTS), len(out)
for text, got in zip(TEXTS, out):
    q = qrcode.QRCode(version=3, error_correction=qrcode.constants.ERROR_CORRECT_L, mask_pattern=0, border=0)
    q.add_data(text, optimize=0)
    q.make(fit=False)
    want = "\n".join("".join("1" if c else "0" for c in row) for row in q.get_matrix())
    if got != want:
        bad = sum(a != b for a, b in zip(got, want))
        print(f"DIFFERENT for {text!r}: {bad} modules")
        for g, w in zip(got.split("\n"), want.split("\n")):
            print(g, w, "".join("^" if a != b else " " for a, b in zip(g, w)))
        sys.exit(1)
    print("same:", text)
print("ALL OK")
