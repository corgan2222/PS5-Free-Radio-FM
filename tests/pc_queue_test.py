"""The player's search, queue, track radio, crossfade and options against the real SoundCloud, without the game and beside
a radio that runs in it: ports and data folder of its own. Needs the internet and the game's program file.
  OUT=build/pcside sh src/pc/build.sh && gcc -D_WIN32_WINNT=0x0A00 '-DOUT="build/pcside"' -w -o build/pcside/plugin_test.exe tests/pc_plugin_test.c
  python tests/pc_queue_test.py"""
import json, os, socket, subprocess, sys, time, urllib.error, urllib.parse, urllib.request

OUT, PORT = "build/pcside", 9281
GAME = os.environ.get("GTA6_EXE", "D:/Games/Grand Theft Auto VI/_game/game_scarlett_master.exe")
sys.stdout.reconfigure(encoding="utf-8")
for f in ("stop", "home/settings.txt", "home/recent.txt", "home/soundcloud.saved", "home/favorites.txt", "home/soundcloud.list", "home/soundcloud.parts", "home/soundcloud.dates", "home/soundcloud.txt", "home/soundcloud.sources", "home/network.txt", "home/network.list", "home/stations.txt"):
    if os.path.exists(f"{OUT}/{f}"): os.remove(f"{OUT}/{f}")
run = subprocess.Popen([os.path.abspath(f"{OUT}/plugin_test.exe"), GAME, "300"], stdout=open(f"{OUT}/test.txt", "w"))

def ask(cmd, answer=True):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(1.5)
    s.sendto(cmd.encode(), ("127.0.0.1", PORT))
    try: return s.recv(4200).decode("utf-8", "replace") if answer else ""
    except OSError: return ""
    finally: s.close()
def web(path, body=None, raw=False):
    r = urllib.request.Request("http://127.0.0.1:9280" + path, body and body.encode(), {"X-Free-Radio": "1"})
    try: b = urllib.request.urlopen(r, timeout=10).read()
    except urllib.error.HTTPError as e: b = e.read()
    return b if raw else json.loads(b)
def until(what, ok, secs=30):
    end = time.time() + secs
    while time.time() < end:
        v = what()
        if ok(v): return v
        time.sleep(0.3)
    raise SystemExit(f"FAILED: still {v!r}\n" + open(f"{OUT}/home/player.log", encoding="utf-8").read()[-1500:])
def rows(cmd): return [r.split("\t") for r in ask(cmd).split("\n")]
title = lambda: ask("status").split(" ", 4)[-1]
clock = lambda: [int(x) for x in (ask("time") or "0 0 0 0 0").split()]
def check(c, what):
    print("ok  " if c else "FAILED", what)
    if not c: run.kill(); sys.exit(1)

try:
    until(lambda: ask("build"), bool)
    until(clock, lambda c: c[0] > 2)
    check(ask("xopts") == "0 0 0 100 0 4 0 0", "the options as they come")
    ask("vol 200", False); until(lambda: ask("status").split()[3], lambda v: v == "200"); ask("vol 70", False)
    ask("sfind ben klock")
    r = until(lambda: rows("xlist found 0"), lambda r: r[0][0].endswith(" 0") and len(r) > 5)
    found = [x[0] for x in r[1:]]
    check(all(len(x) == 6 for x in r[1:]), f"search: {r[0][0]}")
    ask("xplay found 1", False)
    until(title, lambda t: t == found[1]); until(clock, lambda c: c[0] >= 1 and c[1] > 60)
    check(ask("list 0 0").split("\n")[0].endswith("-1") and ask("xlist found 0").split("\n")[0].split()[1] == "1", "a found track plays, the lists mark none")
    check(ask("xnow").split("\t")[:2] == ["1", found[1]], "and is named")
    st = web("/api/state"); check(st["ext"][0] == found[1] and st["speed"] == 100 and st["queue"] == 0, "the page: what plays")
    x = web("/api/x?l=found"); check([r[0] for r in x["rows"]][:len(found)] == found and x["cur"] == 1 and len(x["rows"]) == int(r[0][0].split()[0]), f"the page: {len(x['rows'])} found")
    q = urllib.parse.quote(found[1], safe="")
    until(lambda: web("/cover?f=" + q, raw=True)[:2], lambda b: b == b"\xff\xd8"); until(lambda: len(web("/api/wave?f=" + q)), bool); print("ok   the page: its picture and loudness")
    check(web("/cover?f=..%2Fplayer.log", raw=True) == b"no picture", "the page: no way out of the folder")
    check(web("/api/cmd", "xadd found 0") == {"r": "1"}, "the page: into the queue"); ask("xclear", False)
    check(ask("xadd found 3") == "1" and ask("xadd 1 0") == "-1" and rows("xlist queue 0")[1][0] == found[3], "into the queue; a station not")
    ask("next", False); until(title, lambda t: t == found[3]); until(clock, lambda c: c[1] > 0)
    check(ask("xopts").split()[6] == "0", "the queue goes first and empties")
    ask("next", False); until(title, lambda t: t == found[2]); until(clock, lambda c: c[1] > 0); print("ok   then on where it was")
    ask("fx speed 50", False); time.sleep(1); a, t = clock()[0], time.time(); time.sleep(6)
    slow = (clock()[0] - a) / (time.time() - t); ask("fx speed 100", False)
    check(0.3 < slow < 0.75, f"half as fast: {slow:.2f}")
    ask("fx bass 80", False); ask("fx reverb 60", False); ask("fx fade 5", False)
    check(ask("xfav now") == "1" and ask("list 0 0").startswith("1 0"), "a found track among the favourites, and in the list")
    check(ask("favs 0").startswith("1 0") and os.path.getsize(f"{OUT}/home/soundcloud.saved") > 20, "kept for the next sync")
    check(ask("xfav now") == "0" and os.path.getsize(f"{OUT}/home/soundcloud.saved") == 0, "and out again")
    ask("radio on", False)
    until(lambda: open(f"{OUT}/home/player.log", encoding="utf-8").read(), lambda l: "track radio:" in l)
    was = title(); end = clock()[1]
    print("    ", ask(f"seek ={end - 12}"))
    t0 = until(title, lambda t: t != was, 40); left = open(f"{OUT}/home/player.log", encoding="utf-8").read()
    check(t0 not in found[:1], f"by itself on to a similar one: {t0}")
    until(clock, lambda c: c[0] >= 7); check("ring write failed" not in left, "it plays on after the crossfade")
    ask("prev", False); until(title, lambda t: t == was); until(clock, lambda c: c[1] > 0); print("ok   back to the one before")
    ask("radio off", False); ask("repeat on", False); time.sleep(0.5)
    ask(f"seek ={clock()[1] - 4}"); time.sleep(9)
    check(title() == was and clock()[0] < 9, "repeat: the same again")
    ask("repeat off", False)
    r = rows("xlist recent 0"); check(int(r[0][0].split()[0]) >= 4 and r[1][0] == was, f"what played last: {r[0][0]}")
    k = [i for i, x in enumerate(r[1:]) if x[3] == "1"][0]
    ask(f"xplay recent {k}", False); until(lambda: ask("cats").split("\n")[0].split()[0], lambda c: c == "1"); print("ok   back to the station")
    ask("sfind https://soundcloud.com/benklock/likes?utm_source=x"); r = until(lambda: rows("xlist found 0"), lambda r: not r[0][0].endswith(" 1")); print("     link with likes:", r[0][0])
    print("pc_queue: ok")
finally:
    open(f"{OUT}/stop", "w").close()
    try: run.wait(20)
    except subprocess.TimeoutExpired: run.kill()
    print(open(f"{OUT}/test.txt").read()[-300:])
