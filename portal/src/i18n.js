// The Board in ZyperOS's ten languages: its own words only. What people post
// stays as the Board keeps it (English, src/translate.js); a visitor's browser
// translates that if they want.
//
// A string's key is its English text: tr("Post a bug or idea"). The other
// languages are src/i18n/<code>.json, with the same codes and terms as the
// handheld (res/strings/GLOSSARY.md). A key not translated yet shows in
// English. {name} is a value put in; a count is {n}, and its forms are an
// object ({"one": ..., "other": ...}, Intl.PluralRules' names), in en.json too.
// tools/i18n-keys.mjs finds every key the code uses: tr("..."), tk("...")
// (a key kept in a table, translated where it is shown), en("...") and the
// page script's T("...").
//
// Words the Board keeps (an item's history, the bell's Updates) are stored in
// English, made with en(); trStored() reads them back in a language by their
// key, so rows written before a translation existed are translated too.
import { context } from "./ctx.js";
import { cookies, esc, raw, isHtml } from "./http.js";
import { STORED } from "./gen/i18n-keys.js";
import { FW } from "./gen/fw-strings.js";
import EN from "./i18n/en.json";
import ZH from "./i18n/zh-Hans.json";
import ES from "./i18n/es.json";
import PT from "./i18n/pt-BR.json";
import FR from "./i18n/fr.json";
import DE from "./i18n/de.json";
import JA from "./i18n/ja.json";
import IT from "./i18n/it.json";
import VI from "./i18n/vi.json";
import KO from "./i18n/ko.json";

// The order and the names of ZyperOS's Language page
export const LANGS = [["en", "English"], ["zh-Hans", "简体中文"], ["es", "Español"], ["pt-BR", "Português (Brasil)"], ["fr", "Français"],
  ["de", "Deutsch"], ["ja", "日本語"], ["it", "Italiano"], ["vi", "Tiếng Việt"], ["ko", "한국어"]];
export const CODES = LANGS.map(l => l[0]);
export const CATALOGS = { en: EN, "zh-Hans": ZH, es: ES, "pt-BR": PT, fr: FR, de: DE, ja: JA, it: IT, vi: VI, ko: KO };
// The cookie the language switch sets, for the whole site (the landing page
// reads and sets the same one), so it is not HttpOnly
export const LANG_COOKIE = "zy_lang";
const YEAR = 365 * 24 * 3600;
export const langCookie = code => `${LANG_COOKIE}=${code}; Path=/; Max-Age=${YEAR}; Secure; SameSite=Lax`;

// The best of the ten for an Accept-Language header: its languages by
// weight, each matched whole, then by its first part (es-MX is es, fr-CA is
// fr); Portuguese is Brazil's, Chinese is Simplified unless it says it is
// Traditional (then it is passed over, as no Traditional Chinese exists here)
export function negotiate(header) {
  const asked = String(header || "").split(",").map((p, i) => {
    const [tag, ...ps] = p.trim().split(";");
    const q = ps.map(x => x.trim()).find(x => x.startsWith("q="));
    return { tag: tag.trim().toLowerCase(), q: q ? Number(q.slice(2)) : 1, i };
  }).filter(x => x.tag && x.tag !== "*" && x.q > 0 && Number.isFinite(x.q)).sort((a, b) => b.q - a.q || a.i - b.i);
  for (const { tag } of asked) {
    const exact = CODES.find(c => c.toLowerCase() === tag);
    if (exact) return exact;
    const [first, ...rest] = tag.split("-");
    if (first === "zh") {
      if (rest.some(x => ["hant", "tw", "hk", "mo"].includes(x))) continue;
      return "zh-Hans";
    }
    if (first === "pt") return "pt-BR";
    const near = CODES.find(c => c.split("-")[0].toLowerCase() === first);
    if (near) return near;
  }
  return "en";
}
// A request's language: the switch's cookie, else the browser's
export function pickLang(req) {
  const c = cookies(req)[LANG_COOKIE];
  return CODES.includes(c) ? c : negotiate(req.headers.get("Accept-Language"));
}
export const okLang = code => CODES.includes(code) ? code : "en";
// This request's language (index.js puts it in the context)
export const lang = () => okLang(context().lang);
// Intl's name for a code: the Board's dates are en-GB's in English
export const locale = code => (code === "en" ? "en-GB" : code);

const rules = new Map();
const pluralOf = (code, n) => {
  if (!rules.has(code)) rules.set(code, new Intl.PluralRules(locale(code)));
  return rules.get(code).select(Number(n) || 0);
};
// {name} for its value. Plain text in, plain text out; with an html`` value
// (a link inside a sentence) the result is html, the words escaped
function fill(s, params) {
  if (!params) return s;
  const vals = Object.values(params);
  if (!vals.some(isHtml)) return s.replace(/\{(\w+)\}/g, (m, k) => (k in params && params[k] != null ? String(params[k]) : m));
  return raw(s.split(/(\{\w+\})/).map(part => {
    const m = part.match(/^\{(\w+)\}$/);
    if (!m || !(m[1] in params)) return esc(part);
    const v = params[m[1]];
    return v == null ? "" : isHtml(v) ? v.s : esc(v);
  }).join(""));
}

// A key in a language: its text there, else English's, else the key
export function trIn(code, key, params) {
  code = okLang(code);
  let v = CATALOGS[code][key], c = code;
  if (v == null || v === "") { v = EN[key]; c = "en"; }
  if (v == null) v = key;
  if (typeof v === "object") v = v[pluralOf(c, params && params.n)] ?? v.other ?? key;
  return fill(v, params);
}
// In the request's language
export const tr = (key, params) => trIn(lang(), key, params);
// In English, for the words the Board stores (src/gen/i18n-keys.js lists them)
export const en = (key, params) => trIn("en", key, params);
// A key in a table, translated where it is shown with tr(KEY[x])
export const tk = key => key;
// One of the handheld's own strings (res/strings/*.txt, by its id), as the
// handheld shows it in this language: a menu's or a row's name the Board
// tells people to open reads the same on both
export const fw = (id, code = lang()) => (FW[id] && (FW[id][okLang(code)] || FW[id].en)) || id;

// Every stored key as a pattern its English text matches, the longest
// fixed words first. A count's key matches each of its English forms.
const escRe = s => s.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
let PATTERNS = null;
function patterns() {
  if (PATTERNS) return PATTERNS;
  PATTERNS = [];
  for (const key of STORED) {
    const forms = typeof EN[key] === "object" ? Object.values(EN[key]) : [key];
    for (const form of forms) {
      const names = [], parts = form.split(/(\{\w+\})/);
      const re = parts.map(p => { const m = p.match(/^\{(\w+)\}$/); if (!m) return escRe(p); names.push(m[1]); return "([\\s\\S]+?)"; }).join("");
      PATTERNS.push({ key, names, re: new RegExp(`^${re}$`), fixed: parts.filter(p => !/^\{\w+\}$/.test(p)).join("").length, one: !form.includes("{n}") });
    }
  }
  PATTERNS.sort((a, b) => b.fixed - a.fixed);
  return PATTERNS;
}
// The values of a stored key that are words of the Board's own (a reason, a
// list of what is asked) and are translated in turn; any other (a name, a
// version, a number, someone's note) stays as it was written
const WORDS = new Set(["reason", "why", "what", "step"]);
const LISTS = new Set(["list"]);
const SEP = { "zh-Hans": "、", ja: "、" };

// A text the Board stored in English, in a language
export function trStored(text, code = lang()) {
  code = okLang(code);
  if (text == null || text === "" || code === "en") return text;
  const s = String(text);
  if (typeof CATALOGS[code][s] === "string" && CATALOGS[code][s]) return CATALOGS[code][s];
  for (const p of patterns()) {
    const m = s.match(p.re);
    if (!m) continue;
    const params = {};
    p.names.forEach((k, i) => {
      const v = m[i + 1];
      params[k] = WORDS.has(k) ? trStored(v, code) : LISTS.has(k) ? v.split(", ").map(x => trStored(x, code)).join(SEP[code] || ", ") : v;
    });
    if (p.one && !("n" in params)) params.n = 1;
    return trIn(code, p.key, params);
  }
  return s;
}
