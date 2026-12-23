// Checks the translations of web/index.html:  node tests/i18n_check.js
// Fails when the script does not parse, a language lacks a key English has or has one English lacks, a placeholder
// of the English text is missing in a translation, a count lacks a plural form its language uses, or a text of the
// page (a text node, placeholder, aria-label or title, or a sentence in the script) is English outside the table.
"use strict";
const fs = require("fs"), path = require("path"), vm = require("vm");
const html = fs.readFileSync(path.join(__dirname, "..", "web", "index.html"), "utf8");
const errors = [];
const fail = (m) => errors.push(m);

/* Not translated: names, addresses, the controller's buttons, and the countries (the page names them through
   Intl.DisplayNames). */
const KEEP = new Set(["Free Radio", "FM", "Vice", "radio-browser", "GTA Radio", "SoundCloud", "DLNA", "Jellyfin", "Quick Connect", "USB",
  "L1", "R1", "L2", "R2", "L3", "R3", "0:00", "https://soundcloud.com/your-name", "http://nas/music/",
  "/data/gta6-free-radio-fm/network.txt",
  "Germany", "Austria", "Switzerland", "United Kingdom", "United States", "Netherlands", "France", "Italy", "Spain"]);

const script = /<script>([\s\S]*?)<\/script>/.exec(html)[1];
try { new vm.Script(script); } catch (e) { fail("the script does not parse: " + e.message); }

/* The table: from LANG_NAMES up to pickLang, run on its own. */
const table = script.slice(script.indexOf("var LANG_NAMES"), script.indexOf("function pickLang"));
const box = {};
vm.runInNewContext(table + "\nthis.LANG_NAMES = LANG_NAMES; this.EN_PLURAL = EN_PLURAL; this.I18N = I18N;", box);
const { LANG_NAMES, EN_PLURAL, I18N } = box;

/* English keys: the page's fixed texts and every t("…") in the script. */
const norm = (s) => s.replace(/\s+/g, " ").trim();
const keys = new Set(), fixed = [];
const body = html.slice(html.indexOf("<body>"), html.indexOf("<script>"))
  .replace(/<style[\s\S]*?<\/style>/g, "").replace(/<svg[\s\S]*?<\/svg>/g, "");
for (const m of body.matchAll(/>([^<]+)</g)) fixed.push(norm(m[1]));
for (const m of body.matchAll(/\s(?:placeholder|aria-label|title)="([^"]*)"/g)) fixed.push(norm(m[1]));
for (const s of fixed) {
  if (!s || !/\p{L}/u.test(s) || KEEP.has(s)) continue;
  keys.add(s);
}
const code = script.slice(script.indexOf("function pickLang"));
for (const m of code.matchAll(/\bt\("((?:[^"\\]|\\.)*)"/g)) keys.add(JSON.parse('"' + m[1] + '"'));
for (const k of Object.keys(EN_PLURAL)) if (!keys.has(k)) fail("EN_PLURAL has " + JSON.stringify(k) + ", the page does not use it");

/* A sentence in the script outside t(): a literal of two or more words that starts with a capital letter. The sample
   data of the preview, the GTA station list and the names below are no texts of the page. */
const CODE_KEEP = new Set(["Segoe UI", "Living Room Server / Music / Albums"]);
const scan = code.replace(/var SAMPLE[\s\S]*?function load\(\)/, "").replace(/var GTA_RADIO[\s\S]*?\n\];/, "").replace(/\/\*[\s\S]*?\*\//g, "");
for (const m of scan.matchAll(/(\bt\(\s*)?"([A-Z][a-z']*(?: [^"\\]+)+)"/g)) {
  if (m[1] || CODE_KEEP.has(m[2])) continue;
  fail("English text in the script outside the table: " + JSON.stringify(m[2]));
}

const holders = (s) => (s.match(/\{\w+\}/g) || []).sort();
const NOT_PS5 = /console|konsol|консол|コンソール|콘솔|主机|主機|本体|کنسول|كونسول|คอนโซล/i;
const checkText = (lang, key, v, where) => {
  if (typeof v !== "string" || !v.trim()) { fail(`${lang}: ${JSON.stringify(key)}${where} is empty`); return; }
  for (const h of holders(EN_PLURAL[key] ? EN_PLURAL[key].other : key))
    if (!v.includes(h)) fail(`${lang}: ${JSON.stringify(key)}${where} lacks ${h}`);
  if (NOT_PS5.test(v)) fail(`${lang}: ${JSON.stringify(key)}${where} says console, not PS5`);
};
for (const lang of Object.keys(LANG_NAMES)) {
  if (lang === "en") continue;
  const tr = I18N[lang];
  if (!tr) { fail(lang + ": no table"); continue; }
  const cats = new Intl.PluralRules(lang).resolvedOptions().pluralCategories.sort().join(",");
  for (const k of keys) {
    if (!(k in tr)) { fail(`${lang}: lacks ${JSON.stringify(k)}`); continue; }
    const v = tr[k];
    if (EN_PLURAL[k]) {
      if (typeof v !== "object") { fail(`${lang}: ${JSON.stringify(k)} is a count and needs plural forms`); continue; }
      if (Object.keys(v).sort().join(",") !== cats) fail(`${lang}: ${JSON.stringify(k)} has forms ${Object.keys(v)}, the language uses ${cats}`);
      for (const c of Object.keys(v)) checkText(lang, k, v[c], " (" + c + ")");
    } else checkText(lang, k, v, "");
  }
  for (const k of Object.keys(tr)) if (!keys.has(k)) fail(`${lang}: has ${JSON.stringify(k)}, English does not`);
}
for (const l of Object.keys(I18N)) if (!LANG_NAMES[l]) fail(l + ": a table without a name in LANG_NAMES");

if (errors.length) { console.error(errors.join("\n") + "\n" + errors.length + " problems"); process.exit(1); }
console.log("i18n ok: " + keys.size + " keys, " + (Object.keys(LANG_NAMES).length - 1) + " languages besides English");
