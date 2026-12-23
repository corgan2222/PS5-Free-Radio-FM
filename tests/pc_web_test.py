#!/usr/bin/env python3
"""Asks the web page of the running PC plugin for everything it can do, on http://127.0.0.1:9180.

    python3 tests/pc_web_test.py         starts build/pc/plugin_test.exe itself (GTA6_EXE names the game's program)

Needs ffmpeg (for the MP3 files) and the internet. The data folder is build/pc/home, made anew.
"""
import base64
import functools
import http.server
import json
import os
import shutil
import socket
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PC = os.path.join(ROOT, os.environ.get("OUT", "build/pc"))      # OUT=build/pcside: the build beside a running game
HOME = os.path.join(PC, "home")
PORT = 9180 if PC.endswith("pc") else 9280
URL = "http://127.0.0.1:%d" % PORT
failed = []


def ask(path, body=None, mark="1", host=None):
    req = urllib.request.Request(URL + path, None if body is None else body.encode() if isinstance(body, str) else body)
    if mark:
        req.add_header("X-Free-Radio", mark)
    if host:
        req.add_header("Host", host)
    try:
        with urllib.request.urlopen(req, timeout=60) as r:
            return r.status, r.read()
    except urllib.error.HTTPError as e:
        return e.code, e.read()


def js(path, body=None):
    code, data = ask(path, body)
    return json.loads(data)


def check(what, ok, more=""):
    print(("ok      " if ok else "FAILED  ") + what + (("   " + str(more)[:200]) if more != "" else ""), flush=True)
    if not ok:
        failed.append(what)


def until(fn, seconds=15):
    end = time.time() + seconds
    while time.time() < end:
        try:
            v = fn()
        except OSError:
            v = None
        if v:
            return v
        time.sleep(0.3)
    return None


def cmd(text):
    return ask("/api/cmd", text)[0] == 200


def state():
    return js("/api/state")


def mp3(path, title, artist, album, seconds=40, cover=None):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    pic = ["-i", cover, "-map", "0:a", "-map", "1:v", "-c:v", "copy", "-disposition:v", "attached_pic"] if cover else []
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "lavfi", "-i", "sine=frequency=330:duration=%d" % seconds, *pic,
                    "-b:a", "128k", "-id3v2_version", "3", "-metadata", "title=" + title, "-metadata", "artist=" + artist,
                    "-metadata", "album=" + album, "-metadata", "genre=Test", path], check=True)


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    shutil.rmtree(HOME, ignore_errors=True)
    for f in ("stop", "foot"):
        if os.path.exists(os.path.join(PC, f)):
            os.remove(os.path.join(PC, f))
    cover, png = os.path.join(PC, "cover.jpg"), os.path.join(PC, "tiny.png")
    for f in (cover, png):
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "lavfi", "-i", "color=c=red:s=64x64", "-frames:v", "1", f], check=True)
    mp3(os.path.join(HOME, "music", "Künstler Ä", "01 Größe.mp3"), "Größe", "Künstler Ä", "Album Ö", cover=cover)
    mp3(os.path.join(HOME, "music", "Künstler Ä", "02 Zwei.mp3"), "Zwei", "Künstler Ä", "Album Ö")
    mp3(os.path.join(HOME, "music", "日本.mp3"), "日本", "東京", "")
    with open(os.path.join(HOME, "music", "Liste.m3u"), "w", encoding="utf-8") as f:
        f.write("#EXTM3U\nKünstler Ä/02 Zwei.mp3\n日本.mp3\n")
    web = os.path.join(PC, "webfolder")
    mp3(os.path.join(web, "Netz Ü", "eins.mp3"), "Eins", "Netz", "Netzalbum")
    shutil.copy(cover, os.path.join(web, "Netz Ü", "cover.jpg"))
    quiet = type("Quiet", (http.server.SimpleHTTPRequestHandler,), {"log_message": lambda *a: None})
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(quiet, directory=web))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    folder = "http://127.0.0.1:%d/" % server.server_port

    game = os.environ.get("GTA6_EXE", "D:/Games/Grand Theft Auto VI/_game/game_scarlett_master.exe")
    log = open(os.path.join(PC, "plugin_test.log"), "w")
    p = subprocess.Popen([os.path.join(PC, "plugin_test.exe"), game, "3600" if "stay" in sys.argv else "600"], cwd=ROOT, stdout=log, stderr=log)
    try:
        check("page is up", until(lambda: ask("/")[0] == 200, 20))
        check("the mixer's 12 seconds", until(lambda: "serving" in open(os.path.join(PC, "plugin_test.log")).read(), 60))
        run(folder, png)
        check("plugin still runs", p.poll() is None)
    finally:
        if "stay" not in sys.argv:
            open(os.path.join(PC, "stop"), "w").close()
            try:
                p.wait(20)
            except subprocess.TimeoutExpired:
                p.kill()
    text = open(os.path.join(PC, "plugin_test.log"), encoding="utf-8", errors="replace").read()
    if "stay" not in sys.argv:
        check("messages drawn, with pictures", "notices: " in text and " 0 texts" not in text and " 0 pictures" not in text)
        check("sound reached the game's mixer, hook removed at the end", "pc_plugin: ok" in text, text[-300:].strip().replace("\n", " | "))
    print("%d failed" % len(failed))
    sys.exit(bool(failed))


def run(folder, png):
    page = ask("/")[1].decode()
    check("page speaks of the PC", "your PC" in page and "your PS5" not in page)
    check("other site refused", ask("/api/cmd", "next", mark=None)[0] == 403 and ask("/api/state", host="evil.example.com")[0] == 403)
    check("unknown path", ask("/nothing")[0] == 404)
    s = until(lambda: (lambda s: s if s["mtracks"] == 3 else None)(state()), 20) or state()
    check("music folder read", s["mtracks"] == 3 and s["mlocal"][0] == 3, (s["mtracks"], s["mlocal"]))
    music = js("/api/music")
    names = [m[0] for m in music]
    check("names and tags in UTF-8", any("Größe" in n for n in names) and any("日本" in n for n in names) and music[0][5] == "PC", music)
    check("playlist file", any(m[6] for m in music), [m[6] for m in music])
    big = next(i for i, n in enumerate(names) if "Größe" in n)

    # what the game hears: the test program is a car with its radio on, once its own check is through
    check("heard in the car", until(lambda: state()["audible"], 60))
    now = until(lambda: state()["now"], 20)
    check("station plays with its title", now, now)
    check("volume", cmd("vol 71") and until(lambda: state()["vol"] == 71))
    check("pause and resume", cmd("pause") and until(lambda: state()["paused"]) and cmd("resume") and until(lambda: not state()["paused"]))
    check("settings", cmd("foot play") and cmd("notify off") and cmd("fvol 22") and cmd("shuffle on") and
          until(lambda: (lambda s: s["foot"] == "play" and not s["notify"] and s["fvol"] == 22 and s["shuffle"])(state())))
    cmd("shuffle off"), cmd("notify on"), cmd("foot pause")
    check("unknown command refused", not cmd("stop"))

    m = state()["music"]
    check("play a music file", cmd("goto %d %d" % (m, big)) and until(lambda: (lambda s: s["folder"] == m and "Größe" in s["now"])(state())), state()["now"])
    t = until(lambda: (lambda s: s if s["dur"] >= 39 and s["elapsed"] >= 1 else None)(state()))
    check("its time", t and t["dur"] in (39, 40, 41), t and (t["elapsed"], t["dur"]))
    check("seek", cmd("seek =30") and until(lambda: state()["elapsed"] >= 29, 6), state()["elapsed"])
    check("next and previous", cmd("next") and until(lambda: state()["pos"] != big) and cmd("prev") and until(lambda: state()["pos"] == big))
    check("its picture", until(lambda: ask("/cover?m=%d" % big)[0] == 200, 10))
    pic = base64.b64encode(open(png, "rb").read()).decode()
    other = next(i for i, n in enumerate(names) if "日本" in n)
    check("own picture for a music file", ask("/api/pic", "music %d\n%s" % (other, pic))[0] == 200 and ask("/cover?m=%d" % other)[1][:4] == b"\x89PNG")
    check("and gone again", ask("/api/pic", "music %d\n" % other)[0] == 200 and ask("/cover?m=%d" % other)[0] == 404)
    check("favourites", cmd("fav %d %d" % (m, big)) and until(lambda: len(js("/api/favs")) == 1) and cmd("fav 1 0") and until(lambda: len(js("/api/favs")) == 2), js("/api/favs"))
    check("play from the favourites", cmd("goto fav 1") and until(lambda: state()["infavs"]))

    lines = "Groove Salad|Ambient=https://ice2.somafm.com/groovesalad-128-mp3\n"
    code, data = ask("/api/stations", lines + "Tot|Test=http://127.0.0.1:9/none.mp3\n")
    check("dead station refused with a reason", code == 422 and b"Tot" in data, data.decode())
    code, data = ask("/api/stations", lines + "Drone Zöne: ä/b|Ambient=http://ice1.somafm.com/dronezone-128-mp3\n")
    check("station added", code == 200 and until(lambda: len(state()["stations"]) == 2), data.decode())
    check("its picture, names with signs Windows forbids", ask("/api/iconpng", "Drone Zöne: ä/b\n" + pic)[0] == 200 and ask("/icon?n=1")[0] == 200)
    check("picture from an address", ask("/api/icon", "Groove Salad\nhttps://somafm.com/img3/groovesalad-400.jpg")[0] == 200 and ask("/icon?n=0")[0] == 200)
    check("play the new station", cmd("goto 2 0") and until(lambda: (lambda s: s["folder"] == 2 and s["now"])(state()), 20), state()["now"])
    check("station removed", ask("/api/stations", lines)[0] == 200 and until(lambda: len(state()["stations"]) == 1))

    code, data = ask("/api/gtaradio?u=list")
    check("gtaradio.net list", code == 200 and data[:7] == b"#EXTM3U", len(data))
    logo = next((w.split(b"/assets/")[1].split(b'"')[0].decode() for w in data.split() if b"/assets/" in w), None)
    if logo:
        check("gtaradio.net logo", ask("/api/gtaradio?u=logo/" + logo)[0] == 200, logo)

    # on foot, through Windows' own output, silent
    foot = os.path.join(PC, "foot")
    cmd("fvol 0"), cmd("goto %d %d" % (m, big))
    open(foot, "w").close()
    time.sleep(2)
    t = state()["elapsed"]
    time.sleep(3)
    check("the track waits when getting out", state()["elapsed"] <= t + 1, (t, state()["elapsed"]))
    cmd("goto %d %d" % (m, big))
    check("started on foot it plays there", until(lambda: state()["elapsed"] in (3, 4, 5), 10) and state()["audible"] and
          "sound output open" in ask("/api/log?name=player.log")[1].decode(), state()["elapsed"])
    os.remove(foot)
    t = state()["elapsed"]
    check("and goes on in the car", until(lambda: state()["elapsed"] >= t + 2, 10))

    print("network", flush=True)
    r = js("/api/net/add", folder + "\n\n\nMein Webordner")
    check("web folder added", r.get("started"), r)
    r = until(lambda: (lambda r: r if not r["running"] else None)(js("/api/net/progress", "")), 30)
    check("web folder read", r and r["files"] == 1 and not r["errors"], r)
    cmd("rescan")                                           # as the page does when the reading ended
    check("in the music list", until(lambda: any(x[0].endswith("eins") for x in js("/api/music"))), [x for x in js("/api/music") if "eins" in x[0]])
    at = next((i for i, x in enumerate(js("/api/music")) if x[0].endswith("eins")), 0)
    check("its picture came along", ask("/cover?m=%d" % at)[0] == 200)
    check("it plays", cmd("goto %d %d" % (m, at)) and until(lambda: "eins" in state()["now"] and state()["elapsed"] >= 1), state()["now"])
    src = js("/api/net/sources", "")
    check("sources listed", len(src) == 1 and src[0]["kind"] == "web", src)
    js("/api/net/del", "0")
    until(lambda: not js("/api/net/progress", "")["running"])
    cmd("rescan")
    check("source removed", js("/api/net/sources", "") == [] and until(lambda: state()["mtracks"] == 3))
    hosts = js("/api/net/hosts", "")
    check("computers with shares searched", isinstance(hosts, list) and len({h["ip"] for h in hosts}) == len(hosts), "%d found" % len(hosts))
    me = socket.gethostbyname(socket.gethostname())
    code, data = ask("/api/net/shares", "%s\nnobody-here\nwrong" % me)
    check("SMB: this PC answers a wrong password", code == 422 and b"error" in data, data.decode())
    jf = js("/api/net/jf_find", "")
    check("Jellyfin search", isinstance(jf, list), "%d found" % len(jf))
    dl = js("/api/net/dlna_find", "")
    check("DLNA search", isinstance(dl, list), "%d found" % len(dl))
    code, data = ask("/api/net/jf_login", "https://demo.jellyfin.org/stable\ndemo\n")
    check("Jellyfin login on the public demo", code == 200, data.decode()[:60])
    check("Jellyfin quick connect", ask("/api/net/jf_qc_start", "https://demo.jellyfin.org/stable")[0] in (200, 422))

    # the way for the phone; "allow" would bring up Windows' own question, so only its refusal from elsewhere is asked for
    ph = js("/api/pc/state", "")
    check("way for the phone", ph["here"] and ph["url"].endswith(":9180") and len(ph["qr"]) == 841 and ph["step"] == "idle", (ph["open"], ph["url"]))

    key = js("/api/pc/key", "")
    check("menu key changed, a wrong one refused", key["here"] and js("/api/pc/key/34", "")["name"] != key["name"] and ask("/api/pc/key/27", "")[0] == 422 and
          js("/api/pc/key/36", "") == key, key["name"])

    print("SoundCloud", flush=True)
    check("profile saved", ask("/api/soundcloud", "https://soundcloud.com/nocopyrightsounds\n")[0] == 200 and state()["profiles"])
    ask("/api/sync", "")
    n = until(lambda: state()["tracks"], 60)
    check("tracks listed", n, n)
    if n:
        cmd("rescan")                                       # the player does it itself once the pictures are there
        time.sleep(2)
        check("artists, dates", len(js("/api/scparts")) == n and len(js("/api/dates")) == n and len(js("/api/tracks")) == n)
        check("a track plays", until(lambda: cmd("goto 0 0") and time.sleep(4) is None and state()["folder"] == 0 and state()["elapsed"] >= 1, 30), state()["now"])
        check("its picture", until(lambda: ask("/cover?n=0")[0] == 200, 15))
    logs = js("/api/logs")
    code, data = ask("/api/log?name=player.log&download=1")
    check("logs", logs and logs[0]["name"] == "player.log" and code == 200 and b"Free Radio FM" in data, logs)
    check("log outside the folder refused", ask("/api/log?name=../x.log")[0] == 404)


if __name__ == "__main__":
    main()
