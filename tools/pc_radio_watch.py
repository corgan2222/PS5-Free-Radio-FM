"""Reads the running game's radio object and prints what changes, to find where the open radio wheel shows. Read only.
    python tools/pc_radio_watch.py [seconds]"""
import ctypes as C, os, re, struct, sys, time
from ctypes import wintypes as W
log = open(os.path.join(os.environ['LOCALAPPDATA'], 'vodka', 'vise.log'), errors='replace').read()
base = int(re.findall(r'matched target image.*?base=(0x[0-9A-Fa-f]+)', log)[-1], 16)
pid = int(re.search(r'"(\d+)"', os.popen('tasklist /fi "imagename eq vodka.exe" /fo csv /nh').read()).group(1))
k = C.WinDLL('kernel32', use_last_error=True)
k.OpenProcess.restype = W.HANDLE
k.ReadProcessMemory.argtypes = [W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t, C.c_void_p]
h = k.OpenProcess(0x10, False, pid)
def rd(a, n):
    b = C.create_string_buffer(n)
    return b.raw if k.ReadProcessMemory(h, a, b, n, None) else b''
def q(a): b = rd(a, 8); return struct.unpack('<Q', b)[0] if b else 0
print('base %x pid %d' % (base, pid))
last, t0 = None, time.time()
while time.time() - t0 < float(sys.argv[1] if len(sys.argv) > 1 else 30):
    ro = q(base + 0xAB5CDF8)
    out = []
    for off in (0xD78, 0xD80, 0xD88):
        b = rd(ro + off, 16)
        if not b: continue
        cap, n, arr = struct.unpack('<IIQ', b)
        ents = []
        if 0 < n <= 16 and n <= cap <= 4096 and arr:
            for i in range(n):
                e = rd(q(arr + 8 * i), 24)
                ents.append('%x kind %d thread %x fn %x id %x' % ((lambda v, *r: (v - base,) + r)(*struct.unpack('<QiIII', e))) if e else '?')
        out.append('%x: %d/%d %s' % (off, n, cap, ents))
    cur, veh, on = q(ro + 0xF60), q(ro + 0xF90), rd(ro + 0x1000, 1)
    s = '%s | current %x vehicle %s on %s' % (' ; '.join(out), cur, bool(veh), on.hex())
    if s != last: print('%.2f %s' % (time.time() - t0, s), flush=True); last = s
    time.sleep(.03)
