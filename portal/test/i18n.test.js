// The Board in ZyperOS's ten languages (src/i18n.js): which language a
// visitor gets, the switch, each language's file against the code's keys,
// and the stored English read back in a language.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { negotiate, trIn, trStored, CATALOGS, CODES, LANGS } from "../src/i18n.js";
import { KEYS, WHERE, STORED, CLIENT } from "../src/gen/i18n-keys.js";

beforeEach(wipe);
const names = s => [...String(s).matchAll(/\{(\w+)\}/g)].map(m => m[1]).sort();

describe("the visitor's language", () => {
  it("is the best of the ten for the browser's Accept-Language", () => {
    expect(negotiate("pt-BR,pt;q=0.9,en;q=0.8")).toBe("pt-BR");
    expect(negotiate("pt-PT")).toBe("pt-BR");
    expect(negotiate("es-MX,es;q=0.9")).toBe("es");
    expect(negotiate("de-AT")).toBe("de");
    expect(negotiate("zh-CN")).toBe("zh-Hans");
    expect(negotiate("zh-Hans-SG")).toBe("zh-Hans");
    expect(negotiate("zh-TW,ja;q=0.5")).toBe("ja");
    expect(negotiate("ru,ko;q=0.3")).toBe("ko");
    expect(negotiate("en;q=0.2,fr")).toBe("fr");
    expect(negotiate("nl")).toBe("en");
    expect(negotiate("")).toBe("en");
    expect(negotiate(null)).toBe("en");
  });
  it("draws the page in it, and the switch's cookie wins over the browser", async () => {
    let r = await call("/board", { headers: { "Accept-Language": "ja,en;q=0.5" } });
    let t = await r.text();
    expect(t).toContain('<html lang="ja">');
    expect(r.headers.get("content-language")).toBe("ja");
    expect(t).toMatch(/<button name="l" value="ja" lang="ja" aria-current="true">日本語<\/button>/);
    r = await call("/board", { headers: { "Accept-Language": "ja" }, cookie: "zy_lang=de" });
    t = await r.text();
    expect(t).toContain('<html lang="de">');
    // The site's header in the site's own German (site/i18n/de.json), and
    // the menu button's words for site/header.js
    expect(t).toContain('data-site-link="Support">Unterstützen</a>');
    expect(t).toContain('aria-label="ZyperOS auf GitHub"');
    expect(t).toContain('<script type="application/json" id="page-words">{"Menu":"Menü","Close":"Schließen","Your tip arrived. Show your name?":"Deine Unterstützung ist da. Deinen Namen zeigen?"}</script>');
    // A cookie that is not one of the ten is passed over
    expect(await (await call("/board", { headers: { "Accept-Language": "it" }, cookie: "zy_lang=xx" })).text()).toContain('<html lang="it">');
    expect(await (await call("/board")).text()).toContain('<html lang="en">');
  });
  it("lists the ten in their own words, as ZyperOS's Language page", async () => {
    const t = await (await call("/board")).text();
    const opts = [...t.matchAll(/<button name="l" value="([\w-]+)" lang="[\w-]+"[^>]*>([^<]+)<\/button>/g)].map(m => [m[1], m[2]]);
    expect(opts).toEqual(LANGS);
    // In the site's header, on its globe; the foot of the page has none
    const [header, rest] = t.split("</header>");
    expect(header).toContain('<details class="zy-lang"><summary aria-label="Language: English">');
    expect(header).toContain('<form method="post" action="/board/lang"><input type="hidden" name="return" value="/board">');
    expect(rest).not.toContain("/board/lang");
  });
  it("the globe names the page's language and comes back to this page", async () => {
    const t = await (await call("/board/privacy", { cookie: "zy_lang=pt-BR" })).text();
    expect(t).toContain('<summary aria-label="Idioma: Português (Brasil)">');
    expect(t).toContain('name="return" value="/board/privacy"');
    expect(t.match(/<button name="l"[^>]*aria-current="true"[^>]*>/g)).toEqual(['<button name="l" value="pt-BR" lang="pt-BR" aria-current="true">']);
  });
  it("the header's links go to the site in the page's language", async () => {
    const t = await (await call("/board", { cookie: "zy_lang=pt-BR" })).text();
    for (const a of ["pt-br/#tour", "pt-br/blog/", "pt-br/handhelds/", "pt-br/download/", "board"]) expect(t).toContain(`href="https://zyperos.com/${a}"`);
    expect(await (await call("/board")).text()).toContain('href="https://zyperos.com/download/"');
  });
});

describe("the language switch", () => {
  it("sets the cookie for the whole site and goes back to the page", async () => {
    const r = await call("/board/lang", { method: "POST", form: { l: "pt-BR", return: "/board/5" } });
    expect(r.status).toBe(303);
    expect(r.headers.get("location")).toBe("/board/5");
    const c = r.headers.get("set-cookie");
    expect(c).toMatch(/^zy_lang=pt-BR; Path=\/; Max-Age=31536000; Secure; SameSite=Lax$/);
    expect(c).not.toContain("HttpOnly");
  });
  it("takes only the ten, and goes back only to the Board", async () => {
    let r = await call("/board/lang", { method: "POST", form: { l: "xx", return: "/board/5" } });
    expect(r.headers.get("set-cookie")).toBeNull();
    r = await call("/board/lang", { method: "POST", form: { l: "fr", return: "https://evil.example" } });
    expect(r.headers.get("location")).toBe("/board");
  });
  it("is the Board's own: a POST from another site changes nothing", async () => {
    const [c, p] = await signedIn("sami");
    const r = await call("/board/lang", { method: "POST", form: { l: "ja", return: "/board" }, cookie: c, headers: { Origin: "https://evil.example" } });
    expect(r.status).toBe(403);
    expect(r.headers.get("set-cookie")).toBeNull();
    expect((await env.DB.prepare("SELECT lang FROM people WHERE id = ?").bind(p).first()).lang).not.toBe("ja");
  });
  it("keeps a signed-in person's pick, for every browser and for Zyper's messages", async () => {
    const [c, p] = await signedIn("sami");
    await call("/board/lang", { method: "POST", form: { l: "ko", return: "/board" }, cookie: c });
    expect((await env.DB.prepare("SELECT lang FROM people WHERE id = ?").bind(p).first()).lang).toBe("ko");
    // Another browser, with no cookie and another language: the saved one
    expect(await (await call("/board", { cookie: c, headers: { "Accept-Language": "fr" } })).text()).toContain('<html lang="ko">');
  });
  it("saves the browser's language for a person who never picked one", async () => {
    const [c, p] = await signedIn("sami");
    await env.DB.prepare("UPDATE people SET lang = NULL WHERE id = ?").bind(p).run();
    await call("/board", { cookie: c, headers: { "Accept-Language": "vi" } });
    expect((await env.DB.prepare("SELECT lang FROM people WHERE id = ?").bind(p).first()).lang).toBe("vi");
  });
  it("keeps one copy of a cached page for each language", async () => {
    const id = await request({ status: "accepted", title: "Same page" });
    const envOver = { PAGE_CACHE_SECONDS: "60" };
    const a = await (await call(`/board/${id}`, { envOver, headers: { "Accept-Language": "es" } })).text();
    const b = await (await call(`/board/${id}`, { envOver, headers: { "Accept-Language": "it" } })).text();
    expect(a).toContain('<html lang="es">');
    expect(b).toContain('<html lang="it">');
  });
});

describe("each language's file", () => {
  it("has every key the code uses, and no other", () => {
    const used = new Set(KEYS);
    for (const code of CODES.filter(c => c !== "en")) {
      const have = Object.keys(CATALOGS[code]);
      expect(have.filter(k => !used.has(k)), `${code}: keys the code no longer uses`).toEqual([]);
      expect(KEYS.filter(k => !(k in CATALOGS[code])).map(k => `${k}  (${WHERE[k]})`), `${code}: keys not translated`).toEqual([]);
    }
    expect(Object.keys(CATALOGS.en).filter(k => !used.has(k)), "en.json: keys the code no longer uses").toEqual([]);
  });
  it("keeps every {value} of the key, in every form", () => {
    const bad = [];
    for (const code of CODES) for (const [k, v] of Object.entries(CATALOGS[code])) {
      const forms = typeof v === "object" ? Object.entries(v) : [["", v]];
      for (const [form, text] of forms) {
        if (typeof text !== "string" || !text.trim()) { bad.push(`${code} ${k} ${form}: empty`); continue; }
        // A count's one-form may say the number in words ("1 comment")
        const want = names(k).filter(n => !(form === "one" && n === "n")), got = names(text).filter(n => !(form === "one" && n === "n"));
        if (want.join() !== got.join()) bad.push(`${code} ${k} ${form}: ${text}`);
      }
    }
    expect(bad).toEqual([]);
  });
  it("gives a count its forms where English has two", () => {
    const bad = [];
    for (const [k, v] of Object.entries(CATALOGS.en)) {
      expect(typeof v, k).toBe("object");
      for (const code of CODES) {
        const x = CATALOGS[code][k];
        if (x != null && (typeof x !== "object" || !x.other)) bad.push(`${code}: ${k}`);
      }
    }
    expect(bad).toEqual([]);
  });
  it("names the stored keys and the page script's keys among them", () => {
    for (const k of [...STORED, ...CLIENT]) expect(KEYS).toContain(k);
  });
});

describe("words the Board stored in English", () => {
  it("read back in a language, the name in them as written", () => {
    const k = STORED.find(x => /^\{name\} /.test(x) && names(x).join() === "name");
    if (!k) return;
    const pt = trIn("pt-BR", k, { name: "Sami" });
    expect(trStored(trIn("en", k, { name: "Sami" }), "pt-BR")).toBe(pt);
    expect(trStored("Words nobody stored", "pt-BR")).toBe("Words nobody stored");
    expect(trStored(trIn("en", k, { name: "Sami" }), "en")).toBe(trIn("en", k, { name: "Sami" }));
  });
});
