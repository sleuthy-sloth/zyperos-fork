// When the database refuses (D1's rows of the day are used): every page and
// call answers softly, visitors see the last copy, a handheld's logs are kept
// and reach the table once, and no other error is hidden by it.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import worker, { ROUTES } from "../src/index.js";
import { wipe, call, signedIn, request } from "./helpers.js";
import { toolToken, rpc } from "./oauth-helpers.js";
import { tarGz } from "./fixtures.js";
import { newMachine } from "../src/machines.js";
import { takeHeld, dropHeld } from "../src/tickets.js";
import { expireClaims } from "../src/claims.js";
import { act } from "../src/mcp/act.js";
import * as maint from "../src/maint.js";
import { dropMarks, lastRemoved, putPending } from "../src/removed.js";
import { midnight } from "../src/soft.js";

const said = kind => new Error(`D1_ERROR: Your account has exceeded D1's free tier daily row ${kind} limit. Upgrade to a paid plan or wait.`);
// A database that refuses: every query, or the writes only
function refusing({ reads = true, error = said(reads ? "read" : "write") } = {}) {
  const raw = Symbol("raw"), bad = s => reads || !/^\s*(SELECT|WITH)/i.test(s), no = async () => { throw error; };
  const wrap = (st, sql) => ({ [raw]: st, sql, bind: (...b) => wrap(st.bind(...b), sql), ...Object.fromEntries(["first", "all", "run", "raw"].map(k => [k, bad(sql) ? no : (...a) => st[k](...a)])) });
  return { prepare: sql => wrap(env.DB.prepare(sql), sql), batch: l => (l.some(s => bad(s.sql)) ? no() : env.DB.batch(l.map(s => s[raw]))) };
}
const DOWN = { DB: refusing(), PAGE_CACHE_SECONDS: "300" }, UP = { PAGE_CACHE_SECONDS: "300" };
// R2 that answers nothing
const NO_R2 = Object.fromEntries(["put", "get", "head", "list", "delete"].map(k => [k, async () => { throw new Error("R2 " + k); }]));
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
let n = 0;
const fresh = () => `?f=open&t=${Date.now()}${++n}`;
const keys = async prefix => (await env.MEDIA.list({ prefix })).objects.map(o => o.key);
beforeEach(async () => {
  await wipe();
  for (const p of ["removed/", "held/", "heldby/", "pages/", "t/", "readme/"]) { const k = await keys(p); if (k.length) await env.MEDIA.delete(k); }
});
afterEach(() => { vi.restoreAllMocks(); vi.useRealTimers(); });


describe("a page", () => {
  it("comes back as it was last shown to a visitor, and says from when it is and until when", async () => {
    const id = await request({ status: "accepted", title: "First one" }), q = fresh();
    for (const path of ["/board" + q, `/board/${id}${q}`, "/board/pack" + q]) {
      const live = await (await call(path, { envOver: UP })).text();
      const r = await call(path, { envOver: DOWN }), t = await r.text();
      expect([r.status, r.headers.get("x-board-cache"), r.headers.get("cache-control")], path).toEqual([200, "last", "no-store"]);
      expect(t).toMatch(/<main class="[^"]*"><div class="notice last" role="status">.*This page is not current: it is from <time datetime="[^"]+" data-clock>\d+ \w+, \d\d:\d\d UTC<\/time>\. The Board shows changes again after <time [^>]+>\d+ \w+, 00:00 UTC<\/time>/s);
      expect(t.replace(/<div class="notice last".*?<\/div><\/div>/s, "")).toBe(live);
    }
  });
  it("is in the visitor's language, and one language's copy is not another's", async () => {
    const q = fresh(), de = { headers: { "Accept-Language": "de" } };
    await call("/board" + q, { envOver: UP, ...de });
    const r = await call("/board" + q, { envOver: DOWN, ...de });
    expect(await r.text()).toContain("Diese Seite ist nicht aktuell");
    const none = await call("/board" + q, { envOver: DOWN });
    expect([none.status, await none.text().then(t => t.includes('<html lang="en">'))]).toEqual([503, true]);
  });
  it("with no copy is a small page: 503, how long, and that nothing was lost", async () => {
    for (const path of ["/board" + fresh(), "/board/999", "/board/u/5", "/board/pack" + fresh()]) {
      const r = await call(path, { envOver: DOWN }), t = await r.text(), wait = Number(r.headers.get("retry-after"));
      expect(r.status, path).toBe(503);
      expect(Math.abs(wait - (midnight(Date.now()) - Date.now()) / 1000)).toBeLessThan(5);
      expect(t).toMatch(/cannot use its database until <time [^>]+>\d+ \w+, 00:00 UTC<\/time>/);
      expect(t).toContain("Nothing was lost.");
      expect(t).not.toContain("handheld are kept");
    }
    expect(await (await call("/board/999", { envOver: DOWN, headers: { "Accept-Language": "ja" } })).text()).toContain("データベース");
  });
  it("the list is in the file store too, once in 10 minutes for each language, for a data centre with no copy", async () => {
    await request({ status: "accepted", title: "First one" });
    const put = vi.spyOn(env.MEDIA, "put"), at = async () => Number((await env.MEDIA.head("pages/board-en.html")).customMetadata.at);
    await call("/board", { envOver: UP });
    const first = await at();
    await request({ status: "accepted", title: "Second one" });
    await call("/board", { envOver: UP });
    expect(await at()).toBe(first);
    await call("/board", { envOver: UP, headers: { "Accept-Language": "it" } });
    expect(await keys("pages/")).toEqual(["pages/board-en.html", "pages/board-it.html"]);
    vi.spyOn(Date, "now").mockReturnValue(first + 11 * 60000);
    await request({ status: "accepted", title: "Third one" });
    await call("/board", { envOver: UP });
    expect(await at()).toBe(first + 11 * 60000);
    expect(put.mock.calls.filter(c => c[0] === "pages/board-en.html").length).toBeLessThanOrEqual(2);
    vi.spyOn(caches.default, "match").mockResolvedValue(undefined);
    const r = await call("/board", { envOver: DOWN });
    expect([r.status, r.headers.get("x-board-cache")]).toEqual([200, "last"]);
    expect(await r.text()).toContain("Third one");
  });
  it("only a visitor's is ever kept: a maintainer's never comes back, to anybody", async () => {
    const [m] = await signedIn("Moe Maintainer", { github: "tarikbc", maint: true });
    const id = await request({ status: "accepted", title: "Shared one" });
    const mine = /Moe Maintainer|Control Room|\/board\/inbox|needs-design|\/urgent/;
    for (const path of ["/board", `/board/${id}`]) {
      const put = vi.spyOn(caches.default, "put"), q = fresh();
      // The maintainer first: nothing is kept
      expect(await (await call(path + q, { envOver: UP, cookie: m })).text(), path).toMatch(mine);
      expect(put).not.toHaveBeenCalled();
      expect((await call(path + q, { envOver: DOWN })).status).toBe(503);
      // Then a visitor, and the maintainer again
      await call(path + q, { envOver: UP });
      await call(path + q, { envOver: UP, cookie: m });
      for (const cookie of [undefined, m, "zb_s=somebody"]) {
        const r = await call(path + q, { envOver: DOWN, cookie }), t = await r.text();
        expect([r.status, r.headers.get("x-board-cache")]).toEqual([200, "last"]);
        expect(t).toContain("Shared one");
        expect(t).not.toMatch(mine);
      }
      put.mockRestore();
    }
    // Any cookie of the Board's is somebody
    const q = fresh();
    for (const cookie of ["zb_o=x", "zb_tip=x", "zb_ok=saved"]) await call("/board" + q, { envOver: UP, cookie });
    expect((await call("/board" + q, { envOver: DOWN })).status).toBe(503);
    // The list's copy in the file store the same
    await call("/board", { envOver: UP, cookie: m });
    expect(await keys("pages/")).toEqual([]);
  });
  it("of an item that is gone for visitors goes when the next one asks for it", async () => {
    const id = await request({ status: "accepted", title: "Spam" });
    await call(`/board/${id}`, { envOver: UP });
    await env.DB.prepare("UPDATE requests SET status = 'hidden' WHERE id = ?").bind(id).run();
    expect((await call(`/board/${id}`, { envOver: UP })).status).toBe(404);
    expect((await call(`/board/${id}`, { envOver: DOWN })).status).toBe(503);
  });
});

describe("what was removed never comes back from a copy", () => {
  const it2 = { headers: { "Accept-Language": "it" } }, MIN = 60000;
  let t0, m, mid, c, who, id, other, cid;
  // The time goes on a minute with each step, so no two are the same moment
  const later = (ms = MIN) => { t0 += ms; Date.now.mockReturnValue(t0); };
  const PAGES = () => ["/board", "/board?f=open", `/board/${id}`];
  const all = async envOver => { const out = []; for (const path of PAGES()) for (const o of [{}, it2]) { const r = await call(path, { envOver, ...o }); out.push([r.status, await r.text()]); } return out; };
  const shown = async () => (await all(DOWN)).map(x => x[0]);
  const KEPT = Array(6).fill(200), GONE = Array(6).fill(503);
  beforeEach(async () => {
    t0 = Date.now() + (n += 1) * 3600000 * 30;
    vi.spyOn(Date, "now").mockReturnValue(t0);
    [m, mid] = await signedIn("tarik", { github: "tarikbc", maint: true }); [c, who] = await signedIn("sami");
    id = await request({ status: "accepted", title: "Secret title", body: "Secret words", person_id: who }); other = await request({ status: "accepted", title: "Other one" });
    cid = (await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, lang, created_at) VALUES (?, ?, 'Secret comment', 'en', 1) RETURNING id").bind(id, mid).first()).id;
    // Copies are looked for at their addresses again in each test
    for (const path of PAGES()) for (const l of ["en", "it"]) { const k = new URL("https://zyperos.com" + path); k.searchParams.set("__last", "1"); k.searchParams.set("__l", l); await caches.default.delete(k.toString()); }
    later(); await all(UP); later();
  });
  const post = (path, cookie, form = {}) => call(path, { method: "POST", cookie, form, envOver: UP });
  const STEPS = {
    "an item hidden": () => post(`/board/inbox/${id}/hide`, m),
    "closed with a reason": () => post(`/board/inbox/${id}/close`, m, { other: "It says too much" }),
    "merged": () => post(`/board/inbox/${id}/merge/${other}`, m),
    "a person blocked": () => post(`/board/inbox/${id}/block`, m),
    "a comment hidden": () => post(`/board/comment/${cid}/hide`, m),
    "an item edited": () => post(`/board/${id}/edit`, m, { title: "Clean title", body: "Clean" }),
    "a Done means line removed": async () => { const d = await env.DB.prepare("INSERT INTO done_items (request_id, text, pos) VALUES (?, 'Secret', 1) RETURNING id").bind(id).first(); return post(`/board/${id}/done`, m, { remove: String(d.id) }); },
    "a take-down": async () => { await env.DB.prepare("DELETE FROM comments").run(); return post(`/board/${id}/take-down`, c, { why: "mistake" }); },
    "a take-down decided": async () => { await env.DB.prepare("UPDATE requests SET close_ask = 'mistake', close_ask_at = 1 WHERE id = ?").bind(id).run(); return post(`/board/${id}/close-ask`, m, { decide: "close" }); },
    "a name changed": () => post("/board/me/name", c, { name: "Another" }),
    "an account deleted": () => post("/board/me/delete", c),
    "a claim let go": async () => { await post(`/board/${id}/claim`, m); return post(`/board/${id}/letgo`, m); },
    "a draft discarded": async () => { await env.DB.prepare("UPDATE requests SET status = 'draft' WHERE id = ?").bind(id).run(); return post(`/board/inbox/${id}/draft`, m, { action: "discard" }); },
    "closed by ZyperBot, on the timer": () => maint.closeItem({ ...env, ...UP }, { waitUntil() {} }, { id: mid }, id, "Not planned"),
    "merged by ZyperBot": () => maint.mergeItem({ ...env, ...UP }, { waitUntil() {} }, { id: mid }, id, { id: other, title: "Other one" }),
    "hidden by a tool": () => act({ ...env, ...UP, ORIGIN: "https://zyperos.com" }, { waitUntil() {} }, mid, "a tool", (r, e, x) => maint.hide(r, e, x, id), `/board/inbox/${id}/hide`),
  };
  for (const [what, step] of Object.entries(STEPS)) it(`${what}: the older copies are refused, in each language, and a newer one is shown`, async () => {
    expect(await shown()).toEqual(KEPT);
    later();
    const r = await step();
    if (r instanceof Response) expect([r.status, r.headers.get("location")], what).toEqual([303, expect.not.stringContaining("/signin")]);
    later();
    expect(await shown()).toEqual(GONE);
    // Drawn again within the 10 minutes: the list's copy in the file store too
    const now = await all(UP);
    later();
    vi.spyOn(caches.default, "match").mockResolvedValue(undefined);
    expect((await call("/board", { envOver: DOWN })).status).toBe(200);
    caches.default.match.mockRestore();
    expect(await shown()).toEqual(now.map(x => (x[0] === 200 ? 200 : 503)));
  });
  it("two accounts made one at a sign-in, which is a GET", async () => {
    // sami's GitHub joins the account of the Discord sign-in, and sami's name goes
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id, login) VALUES ('github', '42', ?, 'kai')").bind(who).run();
    vi.spyOn(globalThis, "fetch").mockImplementation(async u => {
      u = String(u);
      return Response.json(u.endsWith("/access_token") ? { access_token: "g" } : u.endsWith("/user") ? { id: 42, login: "kai", name: "Kai" } : u.endsWith("/emails") ? [] : { permission: "read" });
    });
    const [d] = await signedIn("ana"), envOver = { ...UP, GITHUB_CLIENT_ID: "gc", GITHUB_CLIENT_SECRET: "gs", GITHUB_TOKEN: "t" };
    const start = await call("/board/signin/github?return=%2Fboard&link=1", { cookie: d, envOver }), state = new URL(start.headers.get("location")).searchParams.get("state");
    const r = await call(`/board/signin/github/callback?code=c&state=${state}`, { cookie: `${start.headers.get("set-cookie").match(/zb_o=[^;]+/)[0]}; ${d}`, envOver });
    expect([r.status, (await one("SELECT name FROM people WHERE id = ?", who)).name]).toEqual([303, "deleted user"]);
    later();
    expect(await shown()).toEqual(GONE);
  });
  it("the README's picture with items' titles is not the older one either; the numbers' is", async () => {
    Date.now.mockRestore();
    const status = async () => [(await call("/board/readme.png", { envOver: DOWN })).status, (await call("/board/readme-community.png", { envOver: DOWN })).status];
    await call("/board/readme.png", { envOver: UP }); await call("/board/readme-community.png", { envOver: UP });
    expect(await status()).toEqual([200, 200]);
    await STEPS["an item edited"]();
    expect(await status()).toEqual([503, 200]);
  });
  it("a step that fails halfway marks too", async () => {
    // The hide is written; the step after it is refused
    const DB = { prepare: sql => (/mcp_drafts/.test(sql) && /UPDATE/.test(sql) ? { bind: () => ({ run: async () => { throw said("write"); } }) } : env.DB.prepare(sql)), batch: l => env.DB.batch(l) };
    const r = await call(`/board/inbox/${id}/hide`, { method: "POST", cookie: m, form: {}, envOver: { ...UP, DB } });
    expect([r.status, (await one("SELECT status FROM requests WHERE id = ?", id)).status]).toEqual([503, "hidden"]);
    later();
    expect(await shown()).toEqual(GONE);
  });
  it("a page that was being drawn while it was removed is as old as its beginning", async () => {
    await env.DB.prepare("UPDATE requests SET title = 'Drawn late' WHERE id = ?").bind(id).run();
    // The mark comes while the page's reads run
    const DB = { prepare: sql => { if (/FROM comments/.test(sql) && t0 > 0) Date.now.mockReturnValue(t0 + 2 * MIN); return env.DB.prepare(sql); }, batch: l => env.DB.batch(l) };
    const put = vi.spyOn(caches.default, "put"), start = t0;
    await call(`/board/${id}`, { envOver: { ...UP, DB } });
    expect(put.mock.calls.map(x => x[1].headers.get("x-board-at")).filter(Boolean)).toEqual([String(start)]);
  });
  it("what only adds leaves the copies: a vote, a comment", async () => {
    await post(`/board/${other}/vote`, c); await post(`/board/${other}/comment`, c, { body: "Hello" });
    expect(await keys("removed/")).toEqual([]);
    expect(await shown()).toEqual(KEPT);
  });
  it("no copy is shown when the marks cannot be read, or when it is older than a day", async () => {
    const MEDIA = new Proxy(env.MEDIA, { get: (b, k) => (k === "list" ? async () => { throw new Error("R2"); } : b[k].bind(b)) });
    expect((await all({ ...DOWN, MEDIA })).map(x => x[0])).toEqual(GONE);
    expect(await shown()).toEqual(KEPT);
    later(25 * 3600000);
    expect(await shown()).toEqual(GONE);
  });
  it("the newest mark counts, and the timer keeps two days of them", async () => {
    await STEPS["an item edited"](); const first = t0; later(); await STEPS["a comment hidden"]();
    expect(await lastRemoved(env)).toBe(first + MIN);
    await dropMarks(env, first + 47 * 3600000);
    expect((await keys("removed/")).length).toBe(2);
    await dropMarks(env, first + 49 * 3600000);
    expect(await keys("removed/")).toEqual([]);
  });
});

describe("what is not the database's refusal", () => {
  it("shows as it did: another fault of D1, and a fault of the code", async () => {
    await call("/board", { envOver: UP });
    for (const m of ["D1_ERROR: no such column: nope: SQLITE_ERROR", "D1_ERROR: Network connection lost.", "x is not a function"])
      for (const [path, o] of [["/board", {}], ["/board/tickets", { method: "POST", body: await tarGz(["a/about.txt"]) }]])
        await expect(call(path, { ...o, envOver: { ...DOWN, DB: refusing({ error: new Error(m) }) } }), m).rejects.toThrow(m);
    expect(await keys("held/")).toEqual([]);
  });
});

describe("a step or a program's call", () => {
  it("a form's step says it was not saved, signed in or not", async () => {
    const [c] = await signedIn("sami"), id = await request({ status: "accepted" });
    for (const path of [`/board/${id}/vote`, `/board/${id}/comment`, "/board/new", "/board/me/name", "/board/lang"]) {
      const r = await call(path, { method: "POST", cookie: c, form: { body: "Words", l: "de" }, envOver: DOWN }), t = await r.text();
      expect([r.status, r.headers.get("location")], path).toEqual([503, null]);
      expect(t).toContain("was not saved: do it again");
      expect(Number(r.headers.get("retry-after"))).toBeGreaterThan(0);
    }
    expect((await one("SELECT (SELECT COUNT(*) FROM votes) + (SELECT COUNT(*) FROM comments) AS n")).n).toBe(0);
  });
  it("a comment's gives its words back, and says that its files were not saved; one that was written says so", async () => {
    const [c] = await signedIn("sami"), id = await request({ status: "accepted" }), NOT = "Your comment was not saved, nor any file picked with it. This is what you wrote:";
    const say = (DB, files = [], cookie = c) => { const f = new FormData(); f.append("body", " My <long> words\r\nof an hour "); for (const x of files) f.append("pics", x); return call(`/board/${id}/comment`, { method: "POST", cookie, body: f, envOver: { DB, PAGE_CACHE_SECONDS: "300" } }); };
    const zipped = new File([await tarGz(["a/about.txt"])], "logs.tar.gz");
    // Every query refused, and the writes only: the request was read by then
    for (const DB of [refusing(), refusing({ reads: false })]) for (const files of [[], [zipped]]) {
      const r = await say(DB, files), t = await r.text();
      expect(r.status).toBe(503);
      expect(t).toContain(NOT);
      expect(t).toMatch(/<blockquote class="exact unsaved">My &lt;long&gt; words\r?\nof an hour<\/blockquote>/);
      expect(t).toContain("was not saved: do it again");
    }
    expect((await one("SELECT (SELECT COUNT(*) FROM comments) + (SELECT COUNT(*) FROM media) AS n")).n).toBe(0);
    // Refused between the comment and its files
    const until = re => { const no = refusing(); return { prepare: sql => (re.test(sql) ? no : env.DB).prepare(sql), batch: l => env.DB.batch(l) }; };
    const r = await say(until(/^INSERT INTO media/), [zipped]), t = await r.text();
    expect([r.status, t.includes(NOT)]).toEqual([503, false]);
    expect(t).toContain("Your comment was saved. Not all of its files may be: look after that, and add what is missing.");
    expect((await one("SELECT COUNT(*) AS n FROM comments")).n).toBe(1);
    // Another form's page has no such words
    expect(await (await call(`/board/${id}/vote`, { method: "POST", cookie: c, form: { body: "Words" }, envOver: DOWN })).text()).not.toContain("unsaved");
  });
  it("programs get JSON with 503: a tool, a machine, the stamp, the webhooks, a form in the background", async () => {
    const [m, p] = await signedIn("tarik", { github: "tarikbc", maint: true }), tok = await toolToken(m), { token } = await newMachine(env, p, "Mac");
    const body = '{"action":"opened"}', key = await crypto.subtle.importKey("raw", new TextEncoder().encode("gh"), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
    const sig = "sha256=" + [...new Uint8Array(await crypto.subtle.sign("HMAC", key, new TextEncoder().encode(body)))].map(b => b.toString(16).padStart(2, "0")).join("");
    const all = { tool: await rpc(tok, "tools/list", {}, { envOver: DOWN }),
      machine: await call("/board/machine", { method: "POST", body: '{"lanes":[]}', headers: { Authorization: "Bearer " + token }, envOver: DOWN }),
      stamp: await call("/board/control-room/stamp", { cookie: m, envOver: DOWN }),
      github: await call("/board/hooks/github", { method: "POST", body, headers: { "X-Hub-Signature-256": sig, "X-GitHub-Event": "pull_request", "X-GitHub-Delivery": "d1" }, envOver: { ...DOWN, GITHUB_WEBHOOK_SECRET: "gh" } }),
      similar: await call("/board/api/similar?q=sleep", { envOver: DOWN }), numbers: await call("/board/community.json", { envOver: DOWN }),
      register:
        // An address of its own: the sign-in for tools is made once for each, with the database it had then
        await worker.fetch(new Request("https://down.example/board/oauth/register", { method: "POST", headers: { "content-type": "application/json" }, body: JSON.stringify({ client_name: "x", redirect_uris: ["http://localhost:1/cb"], token_endpoint_auth_method: "none" }) }), { ...env, ...DOWN, ORIGIN: "https://down.example" }, { waitUntil() {} }),
      background: await call("/board/inbox/1/accept", { method: "POST", cookie: m, form: {}, headers: { "x-zb-async": "1" }, envOver: DOWN }) };
    for (const [name, r] of Object.entries(all)) {
      expect([r.status, r.headers.get("content-type")], name).toEqual([503, "application/json"]);
      expect(JSON.stringify(await r.json()), name).toContain("until 00:00 UTC");
      // The sign-in library's answer has no such header
      if (name !== "register") expect(Number(r.headers.get("retry-after")), name).toBeGreaterThan(0);
    }
    const j = await (await rpc(tok, "tools/call", { name: "search", arguments: { query: "x" } }, { envOver: DOWN })).json();
    expect(j).toMatchObject({ jsonrpc: "2.0", id: null, error: { code: -32003 } });
  });
  it("the README's pictures stay the last ones drawn, never dashes", async () => {
    await env.DB.prepare("INSERT INTO settings (key, value) VALUES ('community', ?)").bind(JSON.stringify({ cards: "3.5k", stars: 9, at: 1 })).run();
    for (const path of ["/board/readme.png", "/board/readme-community.png", "/board/readme-community-cards-dark.png"]) {
      const none = await call(path, { envOver: DOWN });
      expect([none.status, none.headers.get("content-type")], path).toEqual([503, "text/plain; charset=utf-8"]);
      const was = new Uint8Array(await (await call(path, { envOver: UP })).arrayBuffer()), put = vi.spyOn(env.MEDIA, "put");
      const r = await call(path, { envOver: DOWN });
      expect([r.status, r.headers.get("content-type")], path).toEqual([200, "image/png"]);
      expect(new Uint8Array(await r.arrayBuffer())).toEqual(was);
      expect(put).not.toHaveBeenCalled();
      put.mockRestore();
    }
  });
});

describe("every route", () => {
  // An address for each pattern of the route table
  const paths = re => re.source.replace(/^\^|\$$/g, "").replace(/\\\//g, "/").replace("/?", "").replace("(l/\\d+/[\\w.-]+)", "l/1/a.txt").replace("(r/\\d+/[\\w-]+\\.(?:jpg|png|webp|mp4))", "r/1/a.png")
    .replace("(-dark)?", "").replace(/\((\w+)\|[\w|]+\)/, "$1").replace(/\(\\d\+\)/g, "1").replace("([\\w.]+)", "1.1.3").replace("([\\w-]+)", "abc").replace("([\\w.-]+)", "1.1.2-rc.3").replace(/\\\./g, ".");
  const form = { kind: "bug", title: "x y z", body: "b", l: "de", email: "a@b.co", name: "x" };
  // Each route's status, and what it did outside the database
  async function ask(cookie, DB, did, MEDIA) {
    const out = {};
    MEDIA ||= new Proxy(env.MEDIA, { get: (t, k) => (["put", "delete"].includes(k) ? async x => { did.push(`${k} ${x}`); } : typeof t[k] === "function" ? t[k].bind(t) : t[k]) });
    for (const [method, re] of ROUTES) {
      const path = paths(re);
      expect(path).toMatch(re);
      const r = await call(path, { method, cookie, envOver: { DB, MEDIA }, form: method === "POST" ? form : undefined }).catch(e => { throw new Error(`${method} ${path}: ${e.message}`); });
      out[`${method} ${path}`] = r.status;
      if (r.status === 503 && path !== "/board/tickets") expect(r.headers.get("retry-after"), path).toBeTruthy();
    }
    return out;
  }
  it("answers softly and writes nothing, when every query is refused", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true }), did = [];
    await request({ status: "accepted" });
    const web = vi.spyOn(globalThis, "fetch").mockImplementation(async u => { did.push("fetch " + (u.url || u)); return new Response("{}", { status: 500 }); });
    // Somebody signed in is never taken for somebody signed out
    expect([...new Set(Object.values(await ask(m, DOWN.DB, did)))]).toEqual([503]);
    // A visitor: what needs no database answers as ever; no step says it is done
    const v = await ask(undefined, DOWN.DB, did);
    expect(Object.entries(v).filter(([k, s]) => s === 200).map(([k]) => k)).toEqual(["POST /board/tips/start", "GET /board/tips/ask.json", "GET /tips/thanks", "GET /board/new", "GET /board/api/me", "GET /board/signin", "GET /board/privacy", "GET /board/developers"]);
    expect(Object.entries(v).filter(([k, s]) => s === 503 && k.startsWith("GET")).length).toBeGreaterThan(15);
    for (const s of Object.values(v)) expect([200, 204, 302, 303, 400, 401, 403, 404, 503]).toContain(s);
    expect(did.filter(x => !x.startsWith("fetch https://api.stripe.com"))).toEqual([]);
    expect(web).toBeDefined();
  });
  it("answers 503, never an error, when R2 does not answer either", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    vi.spyOn(globalThis, "fetch").mockImplementation(async () => new Response("{}", { status: 500 }));
    expect([...new Set(Object.values(await ask(m, DOWN.DB, [], NO_R2)))]).toEqual([503]);
    await ask(undefined, DOWN.DB, [], NO_R2);
    // The last copy too: its marks cannot be read
    const q = fresh();
    await call("/board" + q, { envOver: UP });
    vi.spyOn(Date, "now").mockReturnValue(Date.now() + 5 * 60000);
    for (const path of ["/board", "/board" + q, "/board/r?h=pixel2&t=abcdefghjk"]) expect((await call(path, { envOver: { ...DOWN, MEDIA: NO_R2 } })).status, path).toBe(503);
    const logs = await call("/board/tickets", { method: "POST", body: await tarGz(["a/about.txt"]), envOver: { ...DOWN, MEDIA: NO_R2 } });
    expect([logs.status, await logs.text()]).toEqual([503, "The Board is busy. Try again later.\n"]);
    // And when the soft answer itself has a fault
    vi.spyOn(Intl, "PluralRules").mockImplementation(() => { throw new Error("x"); });
    vi.spyOn(Date.prototype, "toLocaleString").mockImplementation(() => { throw new Error("x"); });
    expect((await call("/board/u/5", { envOver: DOWN })).status).toBe(503);
  });
  it("answers softly when only the writes are refused", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true }), did = [];
    await request({ status: "accepted" });
    vi.spyOn(globalThis, "fetch").mockImplementation(async () => new Response("{}", { status: 500 }));
    for (const c of [undefined, m]) {
      const a = await ask(c, refusing({ reads: false }), did);
      expect([a["GET /board"], a["GET /board/1"], a["POST /board/1/vote"]]).toEqual([200, 200, c ? 503 : 303]);
    }
    expect(did.filter(x => !/^put (cards|readme)\//.test(x))).toEqual([]);
  });
});

describe("a handheld's logs", () => {
  const logs = () => tarGz(["zyperos-logs/about.txt", "zyperos-logs/zyperos.log"]);
  const send = async (o = {}) => call("/board/tickets", { method: "POST", body: o.body || await logs(), headers: { "CF-Connecting-IP": o.ip || "203.0.113.7" }, envOver: o.up ? UP : o.env || DOWN });
  const tick = (e = {}) => worker.scheduled({ scheduledTime: Date.UTC(2026, 11, 20, 0, 0) }, { ...env, ORIGIN: "https://zyperos.com", ...e }, { waitUntil() {} });
  const id = async r => (await r.text()).trim();

  const rows = async () => (await env.DB.prepare("SELECT * FROM tickets").all()).results;
  const HOUR = 3600000, link = t => `/board/r?h=pixel2&v=1.1.1&t=${t}`;

  it("are kept, with the same answer, and get their row when the link is opened, a day later too", async () => {
    const r = await send(), t = await id(r);
    expect([r.status, r.headers.get("access-control-allow-origin")]).toEqual([201, "*"]);
    expect(t).toMatch(/^[a-z2-9]{10}$/);
    const m = await (await env.MEDIA.get(`held/${t}`)).json(), at = Date.now();
    expect([await keys("held/"), await keys("heldby/")]).toEqual([[`held/${t}`], [`heldby/${m.ip}/${t}`]]);
    expect([m.id, m.size > 0, Math.abs(m.at - at) < 5000]).toEqual([t, true, true]);
    expect(m.key).toMatch(new RegExp(`^t/${t}-`));
    expect((await env.MEDIA.head(m.key)).size).toBe(m.size);
    // The timer makes no row, refused or not
    await tick({ DB: DOWN.DB }); await tick();
    expect(await rows()).toEqual([]);
    const [c, p] = await signedIn("sami");
    vi.spyOn(Date, "now").mockReturnValue(at + 40 * HOUR);
    const go = await call(link(t), { envOver: UP });
    expect([go.status, go.headers.get("location")]).toEqual([302, expect.stringContaining(`t=${t}`)]);
    expect(await rows()).toEqual([expect.objectContaining({ id: t, key: m.key, size: m.size, ip_hash: m.ip, created_at: at + 40 * HOUR, request_id: null })]);
    expect([await keys("held/"), await keys("heldby/")]).toEqual([[], []]);
    expect(await (await call(go.headers.get("location"), { cookie: c, envOver: UP })).text()).toContain("Your logs come with it");
    // Opened again, nothing more; and the report takes them 50 minutes later
    await call(link(t), { envOver: UP });
    expect((await rows())[0].created_at).toBe(at + 40 * HOUR);
    Date.now.mockReturnValue(at + 40 * HOUR + 50 * 60000);
    expect((await call("/board/new", { method: "POST", cookie: c, envOver: UP, form: { kind: "bug", title: "Froze after sleep", handheld: "GKD Pixel 2", found_on: "1.1.1", t, confirm: "new" } })).status).toBe(303);
    expect(await one("SELECT kind, name, person_id FROM media")).toEqual({ kind: "log", name: "zyperos-logs.tar.gz", person_id: p });
  });
  it("opened twice at once, the link makes one row", async () => {
    const t = await id(await send());
    expect((await Promise.all([1, 2, 3].map(() => call(link(t), { envOver: UP })))).map(r => r.status)).toEqual([302, 302, 302]);
    expect((await rows()).map(r => r.id)).toEqual([t]);
    expect([await keys("held/"), await keys("heldby/"), (await keys("t/")).length]).toEqual([[], [], 1]);
  });
  it("a ticket that was never kept makes nothing, and its link goes on", async () => {
    expect((await call(link("abcdefghjk"), { envOver: UP })).status).toBe(302);
    expect(await takeHeld(env, "abcdefghjk")).toBe(false);
    expect(await rows()).toEqual([]);
  });
  it("nobody came for are removed after 48 hours, never before", async () => {
    const t = await id(await send()), at = Date.now();
    vi.spyOn(Date, "now").mockReturnValue(at + 47 * HOUR);
    await tick();
    expect([await keys("held/"), (await keys("heldby/")).length, (await keys("t/")).length]).toEqual([[`held/${t}`], 1, 1]);
    Date.now.mockReturnValue(at + 49 * HOUR);
    await tick({ DB: DOWN.DB });
    expect((await keys("t/")).length).toBe(1);
    await call(link(t), { envOver: UP });
    expect(await rows()).toEqual([]);
    await tick(); await tick();
    expect([await keys("held/"), await keys("heldby/"), await keys("t/")]).toEqual([[], [], []]);
  });
  it("are kept too when only the write is refused", async () => {
    expect((await send({ env: { ...UP, DB: refusing({ reads: false }) } })).status).toBe(201);
    expect((await keys("held/")).length).toBe(1);
  });
  it("pass every check that needs no database", async () => {
    expect((await send({ body: new TextEncoder().encode("hello") })).status).toBe(400);
    expect((await send({ body: await tarGz(["logs/run.sh"]) })).status).toBe(400);
    expect((await send({ body: new Uint8Array(11 * 1048576) })).status).toBe(413);
    expect([...await keys("held/"), ...await keys("t/")]).toEqual([]);
  });
  it("stop at 5 from one address, also when sent at once", async () => {
    for (let i = 0; i < 5; i++) expect((await send()).status).toBe(201);
    const r = await send();
    expect([r.status, await r.text()]).toEqual([429, "Too many logs from here. Try again later.\n"]);
    expect((await send({ ip: "198.51.100.9" })).status).toBe(201);
    const at = await Promise.all(Array.from({ length: 9 }, () => send({ ip: "192.0.2.44" })));
    expect(at.filter(x => x.status === 201).length).toBeLessThanOrEqual(5);
    expect([(await keys("held/")).length, (await keys("heldby/")).length]).toEqual(Array(2).fill((await keys("t/")).length));
  });
  it("stop at 100 in all", async () => {
    for (let i = 0; i < 100; i++) await env.MEDIA.put(`held/${i}`, "{}");
    const r = await send();
    expect([r.status, await r.text()]).toEqual([503, "The Board is busy. Try again later.\n"]);
    expect([(await keys("held/")).length, (await keys("t/")).length]).toEqual([100, 0]);
  });
  it("a try that could not write, or could not remove the markers, is done again and adds nothing", async () => {
    const t = await id(await send());
    await expect(takeHeld({ ...env, DB: refusing({ reads: false }) }, t)).rejects.toThrow("daily row write limit");
    expect([await keys("held/"), await rows()]).toEqual([[`held/${t}`], []]);
    const stuck = { ...env, MEDIA: new Proxy(env.MEDIA, { get: (b, k) => (k === "delete" ? async () => { throw new Error("R2"); } : b[k].bind(b)) }) };
    expect(await takeHeld(stuck, t)).toBe(true);
    expect(await keys("held/")).toEqual([`held/${t}`]);
    const [row] = await rows();
    await takeHeld(env, t);
    expect([await rows(), await keys("held/"), await keys("heldby/")]).toEqual([[row], [], []]);
    expect(await env.MEDIA.head(row.key)).not.toBe(null);
  });
  it("with a row are the row's: a marker left behind goes alone", async () => {
    const t = await id(await send()), marker = await (await env.MEDIA.get(`held/${t}`)).text();
    await takeHeld(env, t);
    await env.MEDIA.put(`held/${t}`, marker);
    await dropHeld(env, Date.now() + 49 * HOUR);
    expect([await keys("held/"), (await keys("t/")).length, (await rows()).length]).toEqual([[], 1, 1]);
  });
  it("are not removed by the daily clean-up while they wait, and have their hour after", async () => {
    const t = await id(await send());
    vi.spyOn(Date, "now").mockReturnValue(Date.now() + 9 * HOUR);
    await expireClaims(env, { waitUntil() {} });
    await takeHeld(env, t);
    await expireClaims(env, { waitUntil() {} });
    expect((await keys("t/")).length).toBe(1);
  });
  it("the code's link says they are kept, and works again after", async () => {
    const t = await id(await send()), [c] = await signedIn("sami");
    for (const [path, cookie] of [[link(t)], [link(t), c], [`/board/t?h=pixel2&v=1.1.2-rc.3&t=${t}`], [`/board/new?kind=bug&from=hh&t=${t}`, c], [`/board/signin/name?return=${encodeURIComponent(`/board/new?kind=bug&t=${t}`)}`, c]]) {
      const r = await call(path, { cookie, envOver: DOWN }), text = await r.text();
      expect(r.status, path).toBe(503);
      expect(text, path).toMatch(/The logs from your handheld are kept for 2 days\. The link you opened works again after <time [^>]+>\d+ \w+, 00:00 UTC/);
    }
    const sent = await call("/board/new", { method: "POST", cookie: c, form: { kind: "bug" }, headers: { Referer: `https://zyperos.com/board/new?kind=bug&t=${t}` }, envOver: DOWN });
    expect(await sent.text()).toMatch(/was not saved.*are kept for 2 days/s);
    // Sent before the database refused: its hour will have run out
    expect(await (await call("/board/r?h=pixel2&v=1.1.1&t=abcdefghjk", { envOver: DOWN })).text()).toContain("send them again with Report a Bug on the handheld");
    // A form that was open already: the report takes them itself
    const r = await call("/board/new", { method: "POST", cookie: c, envOver: UP, form: { kind: "bug", title: "Froze after sleep", handheld: "GKD Pixel 2", found_on: "1.1.1", t, confirm: "new" } });
    expect(r.status).toBe(303);
    expect(await one("SELECT kind, name FROM media")).toEqual({ kind: "log", name: "zyperos-logs.tar.gz" });
    expect(await keys("held/")).toEqual([]);
  });
});

describe("the timer", () => {
  it("sends nothing and writes nothing while the database refuses, reads or only writes", async () => {
    const id = await request({ title: "Waits", kind: "bug" });
    await env.DB.prepare("UPDATE requests SET lang = 'en', created_at = 1 WHERE id = ?").bind(id).run();
    const web = vi.spyOn(globalThis, "fetch").mockImplementation(async () => new Response("{}", { status: 200 })), AI = { run: vi.fn(async () => ({})) }, put = vi.spyOn(env.MEDIA, "put");
    for (const DB of [DOWN.DB, refusing({ reads: false })]) for (const h of [9, 12])
      await worker.scheduled({ scheduledTime: Date.UTC(2026, 11, 20, h) }, { ...env, DB, AI, ORIGIN: "https://zyperos.com", DISCORD_TOKEN: "x", ANTHROPIC_API_KEY: "x", GITHUB_TOKEN: "x" }, { waitUntil() {} });
    expect([web.mock.calls.length, AI.run.mock.calls.length, put.mock.calls.length]).toEqual([0, 0, 0]);
  });
});

describe("with the database there, none of this stops a request", () => {
  const logs = () => tarGz(["zyperos-logs/about.txt"]), waitUntil = () => {};
  const works = async (envOver, title) => {
    const [m] = await signedIn("tarik" + title, { github: "tarikbc", maint: true }), [c, p] = await signedIn("sami" + title), id = await request({ status: "accepted", title }), q = fresh();
    for (const path of ["/board" + q, "/board", `/board/${id}`, "/board/pack" + q]) { const r = await call(path, { envOver }); expect([r.status, (await r.text()).includes("</html>")], path).toEqual([200, true]); }
    for (const [path, cookie, form] of [[`/board/${id}/vote`, c], [`/board/${id}/comment`, c, { body: "Words" }], [`/board/${id}/edit`, m, { title: "Edited " + title }], [`/board/inbox/${id}/close`, m, { other: "Why" }], [`/board/inbox/${id}/hide`, m]])
      expect((await call(path, { method: "POST", cookie, form: form || {}, envOver })).status, path).toBe(303);
    expect(await one("SELECT r.title, r.status, (SELECT COUNT(*) FROM votes WHERE request_id = r.id) AS votes FROM requests r WHERE id = ?", id)).toEqual({ title: "Edited " + title, status: "hidden", votes: 1 });
    expect((await call("/board/r?h=pixel2&v=1.1.1&t=abcdefghjk", { envOver })).status).toBe(302);
    expect((await call("/board/new", { method: "POST", cookie: c, envOver, form: { kind: "bug", title: "Froze " + title, handheld: "GKD Pixel 2", found_on: "1.1.1", t: "abcdefghjk", confirm: "new" } })).status).toBe(303);
    expect(p).toBeGreaterThan(0);
  };
  it("R2 failing on every call", () => works({ ...UP, MEDIA: NO_R2 }, "one"));
  it("R2 that throws at once, or is not there", async () => {
    await works({ ...UP, MEDIA: Object.fromEntries(Object.keys(NO_R2).map(k => [k, () => { throw new Error("now"); }])) }, "two");
    await wipe();
    await works({ ...UP, MEDIA: undefined }, "three");
  });
  it("a fault in the copy's own steps", async () => {
    const real = caches.default.put.bind(caches.default), last = k => String(k.url || k).includes("__last");
    vi.spyOn(caches.default, "put").mockImplementation((k, r) => { if (last(k)) throw new Error("copy"); return real(k, r); });
    vi.spyOn(caches.default, "delete").mockImplementation(() => { throw new Error("copy"); });
    await works(UP, "four");
    expect((await call("/board/999", { envOver: UP })).status).toBe(404);
    // The statement that takes the turn, and the one that keeps a removal's time
    const DB = { prepare: sql => { if (/page_copy|removed_at|\?1, \?2 WHERE/.test(sql)) throw new Error("settings"); return env.DB.prepare(sql); }, batch: l => env.DB.batch(l) };
    await wipe();
    await works({ ...UP, DB }, "five");
  });
  it("logs from a handheld as today, with the kept ones' part failing", async () => {
    const MEDIA = new Proxy(env.MEDIA, { get: (b, k) => (["list", "get", "head", "delete"].includes(k) ? NO_R2[k] : b[k].bind(b)) });
    const send = envOver => logs().then(body => call("/board/tickets", { method: "POST", body, envOver }));
    const r = await send({ ...UP, MEDIA });
    expect(r.status).toBe(201);
    expect((await one("SELECT id FROM tickets")).id).toBe((await r.text()).trim());
    // With R2 down there is no place for logs: as before
    expect((await send({ ...UP, MEDIA: NO_R2 })).status).toBe(500);
    expect((await one("SELECT COUNT(*) AS n FROM tickets")).n).toBe(1);
  });
  it("the timer's other steps run, and a mark R2 did not take is written by a later tick", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true }), id = await request({ status: "accepted", title: "Secret" }), at = Date.now();
    const tick = (e, h = 12) => worker.scheduled({ scheduledTime: Date.UTC(2026, 11, 20, h) }, { ...env, ...UP, ORIGIN: "https://zyperos.com", ...e }, { waitUntil });
    vi.spyOn(Date, "now").mockReturnValue(at + 60000);
    expect((await call(`/board/inbox/${id}/hide`, { method: "POST", cookie: m, form: {}, envOver: { ...UP, MEDIA: NO_R2 } })).status).toBe(303);
    expect(await one("SELECT value FROM settings WHERE key = 'removed_pending'")).toEqual({ value: String(at + 60000) });
    Date.now.mockReturnValue(at + 20 * 60000);
    // R2 still down: it waits, and the tick goes on to its end
    await env.DB.prepare("INSERT INTO hits (k, n, until) VALUES ('old', 1, 1)").run();
    await tick({ MEDIA: NO_R2 }, 9);
    expect([await one("SELECT 1 AS x FROM hits WHERE k = 'old'"), (await one("SELECT value FROM settings WHERE key = 'removed_pending'")).value]).toEqual([null, String(at + 60000)]);
    await tick(); await tick();
    expect(await one("SELECT 1 AS x FROM settings WHERE key = 'removed_pending'")).toBe(null);
    expect((await keys("removed/")).length).toBe(1);
    // With the time of the removal, not of the tick
    expect(await lastRemoved(env)).toBe(at + 60000);
  });
});

describe("a mark that R2 did not take", () => {
  // R2 that refuses the first so many writes of a mark, or all of them
  const refuses = (times, tried = []) => new Proxy(env.MEDIA, { get: (b, k) => (k === "put" ? async (key, ...a) => { if (key.startsWith("removed/") && tried.push(key) <= times) throw new Error("R2"); return b.put(key, ...a); } : b[k].bind(b)) });
  const waits = () => one("SELECT value FROM settings WHERE key = 'removed_pending'");
  let m, id, at;
  beforeEach(async () => { at = Date.now(); [m] = await signedIn("tarik", { github: "tarikbc", maint: true }); id = await request({ status: "accepted", title: "Secret" }); vi.spyOn(Date, "now").mockReturnValue(at); });
  const edit = MEDIA => call(`/board/${id}/edit`, { method: "POST", cookie: m, form: { title: "Clean" }, envOver: { ...UP, MEDIA } });

  it("is tried once more at once", async () => {
    const tried = [];
    expect((await edit(refuses(1, tried))).status).toBe(303);
    expect([tried.length, (await keys("removed/")).length, await waits()]).toEqual([2, 1, null]);
  });
  it("is written by the next page, with the removal's time", async () => {
    const tried = [];
    expect((await edit(refuses(99, tried))).status).toBe(303);
    expect([tried.length, await keys("removed/"), await waits()]).toEqual([2, [], { value: String(at) }]);
    Date.now.mockReturnValue(at + 90000);
    // R2 still down: the page is drawn, and it waits on
    expect((await call(`/board/${id}`, { envOver: { ...UP, MEDIA: NO_R2 } })).status).toBe(200);
    expect(await waits()).toEqual({ value: String(at) });
    // A kept page does it too
    const r = await call(`/board/${id}`, { envOver: UP });
    expect([r.status, r.headers.get("x-board-cache")]).toEqual([200, "hit"]);
    expect([(await keys("removed/")).length, await waits(), await lastRemoved(env)]).toEqual([1, null, at]);
  });
  it("two pages at once write one mark, and a newer one that waits is not cleared", async () => {
    await edit(refuses(99));
    const newer = String(at + 5);
    expect((await Promise.all([1, 2, 3].map(() => call("/board" + fresh(), { envOver: UP })))).map(r => r.status)).toEqual([200, 200, 200]);
    expect([(await keys("removed/")).length, await waits()]).toEqual([1, null]);
    await env.DB.prepare("INSERT INTO settings (key, value) VALUES ('removed_pending', ?)").bind(newer).run();
    await putPending(env, String(at));
    expect(await waits()).toEqual({ value: newer });
  });
  it("is written by the next removal, before its own", async () => {
    await edit(refuses(99));
    Date.now.mockReturnValue(at + 60000);
    expect((await call(`/board/inbox/${id}/hide`, { method: "POST", cookie: m, form: {}, envOver: UP })).status).toBe(303);
    expect([(await keys("removed/")).length, await waits(), await lastRemoved(env)]).toEqual([2, null, at + 60000]);
  });
});

describe("what R2 is asked on a normal day", () => {
  it("nothing by a page, except the list's copy; one write a removal; three looks an hour", async () => {
    const did = [], MEDIA = new Proxy(env.MEDIA, { get: (b, k) => (typeof b[k] === "function" ? (...a) => { did.push(k + " " + (typeof a[0] === "string" ? a[0] : a[0].prefix || "")); return b[k](...a); } : b[k]) });
    const took = () => did.splice(0).map(x => x.replace(/removed\/.+/, "removed/")), envOver = { ...UP, MEDIA }, [m] = await signedIn("tarik", { github: "tarikbc", maint: true }), id = await request({ status: "accepted" });
    for (let i = 0; i < 4; i++) { await request({ status: "accepted" }); await call("/board", { envOver }); await call(`/board/${id}`, { envOver }); await call("/board" + fresh(), { envOver }); await call("/board/pack", { envOver }); await call("/board", { envOver, cookie: m }); }
    expect(took()).toEqual(["put pages/board-en.html"]);
    await call(`/board/${id}/edit`, { method: "POST", cookie: m, form: { title: "New words" }, envOver });
    expect(took()).toEqual(["put removed/"]);
    await call(`/board/${id}/vote`, { method: "POST", cookie: m, form: {}, envOver });
    expect(took()).toEqual([]);
    vi.spyOn(Date, "now").mockReturnValue(Date.now() + 1000);
    await call("/board", { envOver }); await request({ status: "accepted" }); await call("/board", { envOver });
    expect(took()).toEqual(["put pages/board-en.html"]);
    const tick = min => worker.scheduled({ scheduledTime: Date.UTC(2026, 11, 20, 12, min) }, { ...env, ...envOver, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
    await tick(0);
    expect(took()).toEqual(["list held/", "list heldby/", "list removed/"]);
    for (const min of [15, 30, 45]) await tick(min);
    expect(took()).toEqual([]);
    // While the database refuses: the marks once a minute, whatever is asked
    for (let i = 0; i < 5; i++) await call(`/board/${id}`, { envOver: { ...envOver, DB: DOWN.DB } });
    expect(took().length).toBeLessThanOrEqual(1);
  });
});
