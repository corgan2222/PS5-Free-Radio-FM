// Makes the README's pictures from the web page's demo data: the web page in a headless browser, the in-game menu
// through its host preview (both views), and the now-playing cards over a stand-in for the game. Writes PNG files into
// docs/img/, removes the ones a run no longer makes, and writes the list docs/SCREENSHOTS.md. English only.
// Every row, card and cover must show its picture from web/demo/: a placeholder, a failed request or an error on the
// page ends the run.
//
//   node tools/screenshots.mjs [--image <docker image>] [--browser <path>] [--only web|menu]
//
// Needs:
//   - Node.js 22 or later (its built-in WebSocket talks to the browser). No npm packages.
//   - Chrome, Chromium or Edge. Found in the usual places, or named with --browser or the CHROME variable.
//   - For the menu: make, python3 and a C compiler (cc, gcc or clang), as for "make preview". Without a compiler,
//     --image names a Docker image that has them (the same image the host tests run in); the repository is mounted
//     into it at /src.
//
// The same sources give the same pictures: the page runs in its demo mode (no PS5 answers), animations are off,
// the browser profile is new for every run, and the menu's preview draws fixed sample states. Fonts come from the
// system, so pictures made on another system differ in the glyphs.
// The radio wheel is the game's own picture: docs/img/wheel.png is a photo, made by hand, and this script leaves it alone.
import { spawn, spawnSync } from "node:child_process";
import fs from "node:fs";
import http from "node:http";
import os from "node:os";
import path from "node:path";
import vm from "node:vm";
import zlib from "node:zlib";
import { fileURLToPath } from "node:url";

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const OUT = path.join(ROOT, "docs", "img");
const WORK = path.join(ROOT, "build", "shots");            /* inside the repository: the Docker build sees it as /src/build/shots */
const args = process.argv.slice(2);
const opt = (name) => { const i = args.indexOf(name); return i >= 0 ? args[i + 1] : undefined; };
const only = opt("--only");
const log = (m) => console.log(m);
const die = (m) => { console.error("screenshots: " + m); process.exit(1); };
if (typeof WebSocket !== "function") die("Node.js 22 or later is needed (built-in WebSocket); this is " + process.version);

// ---------------- PNG ----------------
const CRC = new Int32Array(256).map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; return c; });
function crc32(buf) { let c = -1; for (const b of buf) c = CRC[(c ^ b) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; }
function chunk(type, data) {
  const out = Buffer.alloc(12 + data.length), td = Buffer.concat([Buffer.from(type, "latin1"), data]);
  out.writeUInt32BE(data.length, 0); td.copy(out, 4); out.writeUInt32BE(crc32(td), 8 + data.length);
  return out;
}
/* RGBA pixels (straight alpha) as a PNG; RGB when every pixel is opaque. Each row takes the filter with the smallest
   sum of absolute values, the usual heuristic. */
function encodePng(w, h, rgba) {
  let opaque = true;
  for (let i = 3; i < rgba.length; i += 4) if (rgba[i] !== 255) { opaque = false; break; }
  const bpp = opaque ? 3 : 4, stride = w * bpp, raw = Buffer.alloc(h * (stride + 1));
  let prev = Buffer.alloc(stride);
  const cand = [0, 1, 2, 3, 4].map(() => Buffer.alloc(stride));
  for (let y = 0; y < h; y++) {
    const row = Buffer.alloc(stride);
    for (let x = 0; x < w; x++) for (let k = 0; k < bpp; k++) row[x * bpp + k] = rgba[(y * w + x) * 4 + k];
    let best = 0, bestSum = Infinity;
    for (let f = 0; f < 5; f++) {
      const c = cand[f]; let sum = 0;
      for (let i = 0; i < stride; i++) {
        const a = i >= bpp ? row[i - bpp] : 0, b = prev[i], cc = i >= bpp ? prev[i - bpp] : 0;
        let p;
        if (f === 0) p = 0; else if (f === 1) p = a; else if (f === 2) p = b; else if (f === 3) p = (a + b) >> 1;
        else { const pa = Math.abs(b - cc), pb = Math.abs(a - cc), pc = Math.abs(a + b - 2 * cc); p = pa <= pb && pa <= pc ? a : pb <= pc ? b : cc; }
        const v = (row[i] - p) & 255; c[i] = v; sum += v < 128 ? v : 256 - v;
      }
      if (sum < bestSum) { bestSum = sum; best = f; }
    }
    raw[y * (stride + 1)] = best; cand[best].copy(raw, y * (stride + 1) + 1);
    prev = row;
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = opaque ? 2 : 6;
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk("IHDR", ihdr),
    chunk("IDAT", zlib.deflateSync(raw, { level: 9 })), chunk("IEND", Buffer.alloc(0))]);
}
/* A PNG as RGBA: 8-bit RGB or RGBA without interlacing, which is what the browser writes. */
function decodePng(buf) {
  let w = 0, h = 0, type = 0; const idat = [];
  for (let o = 8; o < buf.length;) {
    const n = buf.readUInt32BE(o), t = buf.toString("latin1", o + 4, o + 8), d = buf.subarray(o + 8, o + 8 + n);
    if (t === "IHDR") { w = d.readUInt32BE(0); h = d.readUInt32BE(4); type = d[9]; if (d[8] !== 8 || d[12] || (type !== 2 && type !== 6)) throw new Error("unexpected PNG kind"); }
    if (t === "IDAT") idat.push(d);
    o += 12 + n;
  }
  const bpp = type === 6 ? 4 : 3, stride = w * bpp, raw = zlib.inflateSync(Buffer.concat(idat)), px = Buffer.alloc(w * h * 4);
  let prev = Buffer.alloc(stride);
  for (let y = 0; y < h; y++) {
    const f = raw[y * (stride + 1)], row = Buffer.from(raw.subarray(y * (stride + 1) + 1, (y + 1) * (stride + 1)));
    for (let i = 0; i < stride; i++) {
      const a = i >= bpp ? row[i - bpp] : 0, b = prev[i], c = i >= bpp ? prev[i - bpp] : 0;
      let p = 0;
      if (f === 1) p = a; else if (f === 2) p = b; else if (f === 3) p = (a + b) >> 1;
      else if (f === 4) { const pa = Math.abs(b - c), pb = Math.abs(a - c), pc = Math.abs(a + b - 2 * c); p = pa <= pb && pa <= pc ? a : pb <= pc ? b : c; }
      row[i] = (row[i] + p) & 255;
    }
    for (let x = 0; x < w; x++) { for (let k = 0; k < 3; k++) px[(y * w + x) * 4 + k] = row[x * bpp + k]; px[(y * w + x) * 4 + 3] = bpp === 4 ? row[x * 4 + 3] : 255; }
    prev = row;
  }
  return { w, h, px };
}
/* The menu preview's PAM files: P7, RGB_ALPHA, straight alpha. */
function readPam(file) {
  const buf = fs.readFileSync(file), end = buf.indexOf("ENDHDR\n") + 7, head = buf.toString("latin1", 0, end);
  const w = +/WIDTH (\d+)/.exec(head)[1], h = +/HEIGHT (\d+)/.exec(head)[1];
  return { w, h, px: Buffer.from(buf.subarray(end, end + w * h * 4)) };
}
function blank(w, h) { return { w, h, px: Buffer.alloc(w * h * 4) }; }
/* src over dst at (dx, dy), straight alpha */
function over(dst, src, dx, dy) {
  for (let y = 0; y < src.h; y++) for (let x = 0; x < src.w; x++) {
    const X = dx + x, Y = dy + y;
    if (X < 0 || Y < 0 || X >= dst.w || Y >= dst.h) continue;
    const s = (y * src.w + x) * 4, d = (Y * dst.w + X) * 4, sa = src.px[s + 3] / 255, da = dst.px[d + 3] / 255, oa = sa + da * (1 - sa);
    for (let k = 0; k < 3; k++) dst.px[d + k] = oa ? Math.round((src.px[s + k] * sa + dst.px[d + k] * da * (1 - sa)) / oa) : 0;
    dst.px[d + 3] = Math.round(oa * 255);
  }
}
/* Half the size: each 2 x 2 block averaged with its alpha as weight. */
function half(img) {
  const o = blank(img.w >> 1, img.h >> 1);
  for (let y = 0; y < o.h; y++) for (let x = 0; x < o.w; x++) {
    let r = 0, g = 0, b = 0, a = 0;
    for (const [ix, iy] of [[0, 0], [1, 0], [0, 1], [1, 1]]) {
      const s = ((2 * y + iy) * img.w + 2 * x + ix) * 4, al = img.px[s + 3];
      r += img.px[s] * al; g += img.px[s + 1] * al; b += img.px[s + 2] * al; a += al;
    }
    const d = (y * o.w + x) * 4;
    if (a) { o.px[d] = Math.round(r / a); o.px[d + 1] = Math.round(g / a); o.px[d + 2] = Math.round(b / a); }
    o.px[d + 3] = Math.round(a / 4);
  }
  return o;
}
/* A stand-in for the game behind the card: an evening sky over a row of dark blocks. Not the game's picture. */
function scene(w, h) {
  const o = blank(w, h), top = [38, 24, 74], mid = [196, 74, 120], low = [255, 168, 92];
  for (let y = 0; y < h; y++) {
    const t = y / (h - 1), c = t < 0.6 ? top.map((v, k) => v + (mid[k] - v) * t / 0.6) : mid.map((v, k) => v + (low[k] - v) * (t - 0.6) / 0.4);
    for (let x = 0; x < w; x++) { const d = (y * w + x) * 4; o.px[d] = c[0]; o.px[d + 1] = c[1]; o.px[d + 2] = c[2]; o.px[d + 3] = 255; }
  }
  let seed = 7;
  const rnd = () => (seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff;
  for (let x = 0; x < w;) {                                   /* buildings with a few lit windows */
    const bw = 30 + Math.floor(rnd() * 60), bh = Math.floor(h * (0.2 + rnd() * 0.4));
    for (let y = h - bh; y < h; y++) for (let i = x; i < Math.min(w, x + bw); i++) {
      const d = (y * w + i) * 4, lit = (i - x) % 10 > 5 && (y - h + bh) % 14 > 8 && (i * 7 + y * 3) % 5 === 0;
      o.px[d] = lit ? 255 : 24; o.px[d + 1] = lit ? 209 : 14; o.px[d + 2] = lit ? 140 : 40;
    }
    x += bw + 2;
  }
  return o;
}
const written = [];
function save(name, img, what) {
  fs.writeFileSync(path.join(OUT, name), encodePng(img.w, img.h, img.px));
  written.push([name, what]);
  log("  " + name);
}

// ---------------- the browser ----------------
function findBrowser() {
  const named = opt("--browser") || process.env.CHROME;
  if (named) return named;
  const files = process.platform === "win32" ? [
    path.join(process.env["ProgramFiles"] || "", "Google/Chrome/Application/chrome.exe"),
    path.join(process.env["ProgramFiles(x86)"] || "", "Google/Chrome/Application/chrome.exe"),
    path.join(process.env.LOCALAPPDATA || "", "Google/Chrome/Application/chrome.exe"),
    path.join(process.env["ProgramFiles(x86)"] || "", "Microsoft/Edge/Application/msedge.exe"),
    path.join(process.env["ProgramFiles"] || "", "Microsoft/Edge/Application/msedge.exe"),
  ] : process.platform === "darwin" ? ["/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
    "/Applications/Chromium.app/Contents/MacOS/Chromium", "/Applications/Microsoft Edge.app/Contents/MacOS/Microsoft Edge"] : [];
  for (const f of files) if (fs.existsSync(f)) return f;
  for (const c of ["google-chrome", "google-chrome-stable", "chromium", "chromium-browser", "microsoft-edge"]) {
    const r = spawnSync("sh", ["-c", "command -v " + c], { encoding: "utf8" });
    if (r.status === 0 && r.stdout.trim()) return r.stdout.trim();
  }
  die("no Chrome, Chromium or Edge found; name one with --browser <path> or the CHROME variable");
}
/* The page's folder over HTTP on a free port of the loopback, as GitHub Pages serves it. /api/... is not there: the
   page turns into its demo. */
function serve() {
  const srv = http.createServer((req, res) => {
    const p = decodeURIComponent(new URL(req.url, "http://x").pathname);
    const file = path.join(ROOT, "web", p === "/" ? "index.html" : p);
    if (!file.startsWith(path.join(ROOT, "web")) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) { res.writeHead(404); res.end(); return; }
    const type = { ".jpg": "image/jpeg", ".png": "image/png" }[path.extname(file)] || "text/html; charset=utf-8";
    res.writeHead(200, { "Content-Type": type });
    res.end(fs.readFileSync(file));
  });
  return new Promise((ok, fail) => { srv.on("error", fail); srv.listen(0, "127.0.0.1", () => ok(srv)); });
}
async function launch(exe) {
  const profile = fs.mkdtempSync(path.join(os.tmpdir(), "radio-shots-"));
  const flags = ["--headless=new", "--remote-debugging-port=0", "--user-data-dir=" + profile, "--no-first-run",
    "--no-default-browser-check", "--disable-gpu", "--hide-scrollbars", "--force-device-scale-factor=1", "--lang=en-US",
    "--disable-extensions", "--disable-background-networking", "--font-render-hinting=none", "about:blank"];
  if (process.platform === "linux") flags.unshift("--no-sandbox");   /* CI runners start it as root */
  const proc = spawn(exe, flags, { stdio: "ignore" });
  const portFile = path.join(profile, "DevToolsActivePort");
  for (let i = 0; i < 200 && !fs.existsSync(portFile); i++) await new Promise((r) => setTimeout(r, 100));
  if (!fs.existsSync(portFile)) { proc.kill(); die("the browser did not start: " + exe); }
  const port = fs.readFileSync(portFile, "utf8").split("\n")[0].trim();
  const targets = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
  const page = targets.find((t) => t.type === "page");
  const ws = new WebSocket(page.webSocketDebuggerUrl);
  await new Promise((ok, fail) => { ws.onopen = ok; ws.onerror = () => fail(new Error("no connection to the browser")); });
  let id = 0; const wait = new Map(), events = [];
  ws.onmessage = (m) => {
    const msg = JSON.parse(m.data);
    if (msg.id && wait.has(msg.id)) { const w = wait.get(msg.id); wait.delete(msg.id); msg.error ? w.fail(new Error(msg.error.message)) : w.ok(msg.result); }
    else if (msg.method) events.push(msg);
  };
  const send = (method, params = {}) => new Promise((ok, fail) => { const i = ++id; wait.set(i, { ok, fail }); ws.send(JSON.stringify({ id: i, method, params })); });
  const close = () => { ws.close(); proc.kill(); setTimeout(() => fs.rmSync(profile, { recursive: true, force: true }), 500); };
  return { send, events, close };
}

// ---------------- the web page ----------------
const STILL = "*, *::before, *::after { animation: none !important; transition: none !important; caret-color: transparent !important; }";
async function webShots(cdp, base) {
  const { send } = cdp;
  const js = async (expr) => {
    const r = await send("Runtime.evaluate", { expression: expr, awaitPromise: true, returnByValue: true });
    if (r.exceptionDetails) throw new Error(expr + ": " + (r.exceptionDetails.exception?.description || r.exceptionDetails.text));
    return r.result.value;
  };
  /* two frames, then every picture loaded */
  const settle = () => js(`new Promise(r => requestAnimationFrame(() => requestAnimationFrame(r))).then(() => Promise.all([...document.images]
    .filter(i => i.getAttribute("src") && !i.complete).map(i => new Promise(r => { i.addEventListener("load", r); i.addEventListener("error", r); }))))
    .then(() => new Promise(r => setTimeout(r, 50)))`);
  await send("Page.enable"); await send("Runtime.enable"); await send("Network.enable");
  /* every picture at once: a lazy picture below the visible part would stay empty in a picture of the whole card */
  await send("Page.addScriptToEvaluateOnNewDocument", { source: `Object.defineProperty(HTMLImageElement.prototype, "loading", { set() {}, get() { return "eager"; } });
    document.addEventListener("DOMContentLoaded", () => { const s = document.createElement("style"); s.textContent = ${JSON.stringify(STILL)}; document.head.appendChild(s); });` });
  await send("Emulation.setEmulatedMedia", { features: [{ name: "prefers-reduced-motion", value: "reduce" }] });

  /* what the page fetched: the page, its state (not there: the demo), its pictures under demo/; and what failed */
  const failed = new Set();
  cdp.events.length = 0;
  const sizes = [{ w: 1280, h: 900, tag: "", mobile: false }, { w: 420, h: 860, tag: "-phone", mobile: true }];
  for (const size of sizes) {
    await send("Emulation.setDeviceMetricsOverride", { width: size.w, height: size.h, deviceScaleFactor: 1, mobile: size.mobile });
    await js("window.oldPage = true");                         /* gone once the new page stands */
    await send("Page.navigate", { url: base });
    for (let i = 0; i < 100; i++) { if (await js(`!window.oldPage && !!document.getElementById("demo") && !document.getElementById("demo").hidden`)) break; await new Promise((r) => setTimeout(r, 100)); }
    if (!(await js(`!document.getElementById("demo").hidden`))) die("the page did not switch to its demo");
    const phone = !!size.tag;
    /* name, what it shows, and where: a selector or a list of them (the box around all), none for the window */
    const shot = async (name, what, sel, most) => {         /* most: the picture's greatest height */
      await js(`document.body.style.backgroundAttachment = ${JSON.stringify(sel ? "scroll" : "")}`);   /* a tall card: the fixed background would end at the window's bottom */
      await settle();
      const sels = sel ? [].concat(sel) : [];
      /* no picture missing where the shot looks: every list picture and the cover has a source that loaded */
      const empty = await js(`(() => { const roots = ${JSON.stringify(sels)}.map(s => document.querySelector(s)).filter(Boolean);
        const r0 = roots.length ? null : { top: scrollY, bottom: scrollY + innerHeight };
        const inside = (e) => roots.length ? roots.some(r => r.contains(e)) : (() => { const b = e.getBoundingClientRect(); return b.bottom + scrollY > r0.top && b.top + scrollY < r0.bottom; })();
        return [...document.querySelectorAll(".artbox img, #cover")].filter(i => i.offsetParent && inside(i) && !(i.getAttribute("src") && i.complete && i.naturalWidth))
          .map(i => (i.closest("li") || i.parentNode).textContent.trim().slice(0, 60)); })()`);
      if (empty.length) die(name + ": no picture for " + empty.join(" | "));
      let clip;
      if (sels.length) {
        const r = await js(`(() => { const bs = ${JSON.stringify(sels)}.map(s => document.querySelector(s)).filter(Boolean).map(e => e.getBoundingClientRect());
          if (!bs.length) return null; const x = Math.min(...bs.map(b => b.left)), y = Math.min(...bs.map(b => b.top));
          return { x: x + scrollX, y: y + scrollY, width: Math.max(...bs.map(b => b.right)) - x, height: Math.max(...bs.map(b => b.bottom)) - y }; })()`);
        if (!r) die("nothing on the page matches " + sels.join(", "));
        const pad = 12;
        clip = { x: Math.max(0, Math.floor(r.x - pad)), y: Math.max(0, Math.floor(r.y - pad)), width: Math.ceil(r.width + 2 * pad), height: Math.ceil(r.height + 2 * pad), scale: 1 };
        clip.width = Math.min(clip.width, size.w - clip.x);
        if (most) clip.height = Math.min(clip.height, most);
      } else clip = { x: 0, y: await js("scrollY"), width: size.w, height: size.h, scale: 1 };
      const r = await send("Page.captureScreenshot", { format: "png", clip, captureBeyondViewport: true });
      save(name + size.tag + ".png", decodePng(Buffer.from(r.data, "base64")), what + (phone ? ", phone width" : ""));
    };
    const click = (sel) => js(`document.querySelector(${JSON.stringify(sel)}).click()`);
    const pick = (id) => js(`(() => { const r = document.getElementById(${JSON.stringify(id)}); r.checked = true; r.onchange(); })()`);
    const clickText = (list, text) => js(`[...document.querySelectorAll(${JSON.stringify(list)})].find(e => e.textContent.trim().startsWith(${JSON.stringify(text)})).click()`);

    await js("scrollTo(0, 0)");
    if (phone) {                                              /* the phone: the start, then the first list */
      await shot("web-top", "The start: on air with the track's cover, the volumes and switches");
      await shot("web-soundcloud", "The SoundCloud list below it", "#library", size.h);
      continue;
    }
    await shot("web-top", "The start: the page's top with the SoundCloud track that plays");
    await shot("web-on-air", "On air: cover, title, position, the volumes and the settings (shuffle on)", "#nowcard");
    await js(`setTab("sc")`); await pick("sv-source"); await clickText("#tracks li", "Fusion Festival 2026");
    await shot("web-soundcloud", "SoundCloud by source: the playlist open, artist above and title below, the playing one marked", "#library");
    await click("#t-back"); await pick("sv-all");
    await js(`setTab("fv")`);
    await shot("web-favorites", "Favorites from every source: tracks, a station, music files", "#library");
    await js(`setTab("st")`);
    await shot("web-stations", "Internet radio: the stations in the list with their logos and genres", ["#library .tabs", "#stations"]);
    await js(`$("rb-fold").open = true`);
    await click("#findstation button[type=submit]");
    await shot("web-station-search", "Internet radio: the station directory, most listened first, with logos and Add", ["#findstation", "#f-tags", "#found"]);
    await js(`setTab("mu")`); await pick("mv-album");
    await shot("web-music-albums", "Music by album: one album from each kind of source", "#c-music .area:nth-of-type(1)");
    await clickText("#music li", "Curses From Past Times");
    await shot("web-music-album", "Music: one album open", "#c-music .area:nth-of-type(1)");
    await click("#m-back"); await pick("mv-all");
    await shot("web-sources", "Music, sources: the PS5 folder, USB, a network share, a web folder, DLNA and Jellyfin, a reading in progress", "#c-music .area:nth-of-type(2)");
    const add = "#c-music .area:nth-of-type(3)";
    await pick("ak-smb"); await click("#n-find"); await clickText("#n-list button", "NAS"); await clickText("#n-list button", "music");
    await shot("web-add-smb", "Add a source, network share: the folders inside a share", add);
    await pick("ak-jellyfin"); await click("#j-find"); await click("#j-qc");
    await shot("web-add-jellyfin", "Add a source, Jellyfin: the server found, sign-in or a Quick Connect code", add);
    await click("#j-cancel"); await pick("ak-smb");
    await js(`document.getElementById("logcard").open = true`); await settle();
    await clickText("#logs li", "player.log");
    await shot("web-logs", "Logs: the player's log, to copy or download for a report", "#logcard");
  }
  /* the demo on a static host: the page, once its state, its pictures, nothing else; nothing failed, nothing thrown */
  const asked = cdp.events.filter((e) => e.method === "Network.requestWillBeSent").map((e) => new URL(e.params.request.url))
    .filter((u) => u.protocol !== "data:" && u.protocol !== "blob:").map((u) => u.pathname);
  const odd = [...new Set(asked)].filter((p) => !["/", "/api/state", "/favicon.ico"].includes(p) && !/^\/demo\/[a-z0-9-]+\.jpg$/.test(p));
  if (odd.length) die("the demo asked for more than it should: " + odd.join(", "));
  const urls = new Map(cdp.events.filter((e) => e.method === "Network.requestWillBeSent").map((e) => [e.params.requestId, new URL(e.params.request.url).pathname]));
  for (const e of cdp.events) {
    const p = urls.get(e.params?.requestId);
    if (!p || p === "/api/state" || p === "/favicon.ico") continue;
    if (e.method === "Network.loadingFailed" || (e.method === "Network.responseReceived" && e.params.response.status >= 400)) failed.add(p);
  }
  if (failed.size) die("requests failed: " + [...failed].join(", "));
  const thrown = cdp.events.filter((e) => e.method === "Runtime.exceptionThrown" ||
    (e.method === "Runtime.consoleAPICalled" && e.params.type === "error"));
  if (thrown.length) die("the page reported errors: " + JSON.stringify(thrown.map((e) => e.params)).slice(0, 500));
  log("  demo: " + new Set(asked.filter((p) => p.startsWith("/demo/"))).size + " pictures, no failed request, no error");
}

// ---------------- the menu ----------------
function have(cmd) { return spawnSync(process.platform === "win32" ? "where" : "sh", process.platform === "win32" ? [cmd] : ["-c", "command -v " + cmd], { stdio: "ignore" }).status === 0; }
/* The menu's pictures: every name the demo knows (a track's, a station's, a music file's) as <name>.jpg, with the
   replacements the player makes for file names, copied from web/demo/. The names come from the page's demo data. */
function menuPictures(dir) {
  const html = fs.readFileSync(path.join(ROOT, "web", "index.html"), "utf8");
  const data = html.slice(html.indexOf("var SAMPLE_PL"), html.indexOf("function load()"));
  const box = {};
  vm.runInNewContext(data + "\nthis.d = [SAMPLE_SC.map((s, i) => [s[0], SAMPLE_SCPARTS[i][3]]), SAMPLE_FOUND.map((s) => [s[0], samplePic(s[5])]), SAMPLE_MUSIC.map((m) => [m[0], m[7]])];", box);
  fs.rmSync(dir, { recursive: true, force: true });
  fs.mkdirSync(dir, { recursive: true });
  for (const [name, file] of box.d.flat()) fs.copyFileSync(path.join(ROOT, "web", file), path.join(dir, name.replace(/[/\\:*?"<>|]/g, "_") + ".jpg"));
}
function menuShots() {
  const out = path.join(WORK, "menu");
  fs.mkdirSync(out, { recursive: true });
  menuPictures(path.join(WORK, "pics"));
  const cc = ["cc", "gcc", "clang"].find(have), image = opt("--image");
  const run = "make preview && ./build/menu-preview demo build/shots/pics build/shots/menu";
  let r;
  if (cc && have("make") && process.platform !== "win32") r = spawnSync("sh", ["-c", run], { cwd: ROOT, stdio: "inherit", env: { ...process.env, HOSTCC: cc } });
  else if (image) {
    log("  building the menu preview in " + image);
    r = spawnSync("docker", ["run", "--rm", "-v", ROOT.split(path.sep).join("/") + ":/src", "-w", "/src", image, "sh", "-c", run], { stdio: "inherit", env: { ...process.env, MSYS_NO_PATHCONV: "1" } });
  } else die("the menu preview needs make and a C compiler (cc, gcc or clang), or --image <docker image> with both");
  if (r.status !== 0) die("the menu preview failed (a row without its picture fails it too)");
  const views = [["menu-favorites", "the favorites from every source"], ["menu-soundcloud", "the SoundCloud tab, artist above and title below"],
    ["menu-stations", "the stations with their logos"], ["menu-browse-results", "Browse, the most listened stations of the directory"], ["menu-music-albums", "Music by album"],
    ["menu-music-album", "Music, one album open"], ["menu-settings", "the settings panel"], ["menu-phone", "the web page's address as a QR code"]];
  const img = {};
  for (const [classic, kind] of [["", "large view"], ["-classic", "classic view"]])
    for (const [v, what] of views) { img[v + classic] = readPam(path.join(out, v + classic + ".pam")); save(v + classic + ".png", img[v + classic], "Menu, " + kind + ": " + what); }
  /* the strip for the README's head: four panels at half size */
  const strip = ["menu-soundcloud", "menu-stations", "menu-music-albums", "menu-settings"].map((v) => half(img[v]));
  const gap = 16, s = blank(strip.length * 256 + (strip.length - 1) * gap, 512);
  strip.forEach((p, i) => over(s, p, i * (256 + gap), 0));
  save("menu-strip.png", s, "Menu panels side by side: SoundCloud, stations, Music by album, settings");
  for (const [v, file, what] of [["toast-music", "now-playing.png", "The now-playing card over a stand-in for the game: a SoundCloud track with its cover"],
    ["toast-music-small", "now-playing-small.png", "The small now-playing card"],
    ["toast-station", "now-playing-station.png", "The now-playing card for a station, with its logo"]]) {
    const card = readPam(path.join(out, v + ".pam")), bg = scene(1024, Math.max(card.h, 160));
    over(bg, card, 256, 0);
    save(file, bg, what);
  }
}

// ---------------- run ----------------
fs.mkdirSync(OUT, { recursive: true });
fs.mkdirSync(WORK, { recursive: true });
if (only !== "menu") {
  const exe = findBrowser(), srv = await serve(), base = `http://127.0.0.1:${srv.address().port}/`;
  log("web page, " + path.basename(exe) + ", " + base);
  const cdp = await launch(exe);
  try { await webShots(cdp, base); } finally { cdp.close(); srv.close(); }
}
if (only !== "web") { log("menu"); menuShots(); }
if (!only) {
  /* a picture no run makes any more goes; the photo of the radio wheel stays */
  const made = new Set(written.map(([n]) => n));
  for (const f of fs.readdirSync(OUT)) if (f.endsWith(".png") && f !== "wheel.png" && !made.has(f)) { fs.rmSync(path.join(OUT, f)); log("  removed " + f); }
  const lines = ["# Screenshots", "", "Made by `node tools/screenshots.mjs` from the web page's demo data: real stations, a public SoundCloud playlist and",
    "albums, each with its own picture from `web/demo/`. The network addresses are made up.", "",
    "| Picture | What it shows |", "|---|---|", ...written.map(([n, w]) => `| [${n}](img/${n}) | ${w} |`),
    "| `wheel.png` | The station in the game's radio wheel: a photo, not made by the script |", ""];
  fs.writeFileSync(path.join(ROOT, "docs", "SCREENSHOTS.md"), lines.join("\n"));
}
if (!fs.existsSync(path.join(OUT, "wheel.png"))) log("note: docs/img/wheel.png (a photo of the radio wheel) is still missing");
log("done: " + written.length + " pictures in docs/img");
