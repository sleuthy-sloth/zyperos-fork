// The items' words kept outside the database (src/words.js): each search gives
// what it gave when it read every item, whatever changed, and asks the database
// for the changed items alone.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, vote, person } from "./helpers.js";
import { meter, bigBoard } from "./rows.js";
import { similar, words, items, flat, forgetWords } from "../src/words.js";
import { searchBoard, findSimilar } from "../src/meaning.js";
import { setStatus } from "../src/db.js";

const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results;
// As it was: every item that may be seen, scored one by one
async function before(text, handheld, { exclude = 0, includeNew = true } = {}) {
  const ws = words(text);
  if (!ws.length) return [];
  const rows = await all(`SELECT r.id, r.title, r.body, r.status, r.handheld, r.votes_n AS votes FROM requests r
    WHERE r.status IN ('new', 'accepted', 'progress', 'ready', 'released') AND (? OR r.status != 'new') AND r.id != ? ORDER BY r.id DESC LIMIT 1000`, includeNew ? 1 : 0, exclude);
  return rows.map(r => {
    const t = flat(r.title), b = flat(r.body);
    let score = 0;
    for (const w of ws) { if (t.includes(w)) score += 2; else if (b.includes(w)) score += 1; }
    if (score && handheld && r.handheld === handheld) score += 1;
    return { id: r.id, title: r.title, status: r.status, votes: r.votes, handheld: r.handheld, score };
  }).filter(r => r.score >= 2).sort((a, b) => b.score - a.score || b.votes - a.votes).slice(0, 5).map(({ score, ...r }) => r);
}
async function boardBefore(text, exclude) {
  const rows = await all("SELECT id, kind, title, body, status, handheld, close_reason FROM requests WHERE status IN ('new', 'accepted', 'progress', 'ready', 'released', 'closed') AND id != ?", exclude), ws = words(text);
  return rows.map(r => { let n = 0; for (const w of ws) { if (flat(r.title).includes(w)) n += 2; else if (flat(r.body).includes(w)) n += 1; } return { r, n }; }).filter(x => x.n >= 2).sort((a, b) => b.n - a.n || b.r.id - a.r.id).slice(0, 10)
    .map(({ r, n }) => ({ id: r.id, kind: r.kind, title: r.title, status: r.status, handheld: r.handheld || "Every handheld", ...(r.close_reason ? { close_reason: r.close_reason } : {}), words: n }));
}
beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());

describe("a search for similar items", () => {
  const W = ["screen", "black", "sleep", "sound", "wifi", "drops", "battery", "icon", "theme", "crash", "Pokémon", "menü"], HH = ["R36S", "GKD Pixel 2", "Every handheld", null], ST = ["accepted", "progress", "new", "ready", "released", "closed", "hidden", "draft", "merged", "accepted"];
  const say = (i, n) => Array.from({ length: n }, (_, k) => W[(i * 7 + k * 5 + (i >> 2)) % W.length]).join(" ");
  const TEXTS = ["Screen stays black after sleep", "sound drops", "WI-FI drops!", "pokemon crash", "Pokémon theme icon", "menu battery", "a b c", "", "screen screen screen", "Nothing of the kind here", "sleep sound battery icon theme crash black", "the battery with this icon"];
  const same = async what => {
    for (const text of TEXTS) for (const handheld of ["", "R36S", "Every handheld"]) for (const o of [{}, { includeNew: false }, { exclude: 12 }, { exclude: 31, includeNew: false }])
      expect(await similar(env.DB, text, handheld, o), `${what}: ${text}, ${handheld}, ${JSON.stringify(o)}`).toEqual(await before(text, handheld, o));
    for (const text of TEXTS) expect(await searchBoard({ DB: env.DB }, text, 12), `${what}: ${text}`).toEqual(await boardBefore(text, 12));
  };
  async function board() {
    const list = [], people = []; for (let i = 0; i < 5; i++) people.push(await person("p" + i));
    for (let i = 1; i <= 120; i++) list.push(env.DB.prepare("INSERT INTO requests (id, kind, title, body, status, handheld, close_reason, created_at, updated_at) VALUES (?, ?, ?, ?, ?, ?, ?, 1, 1)").bind(i, i % 2 ? "bug" : "idea", say(i, 1 + (i % 3)), say(i + 3, i % 4), ST[i % 10], HH[i % 4], ST[i % 10] === "closed" ? "Not planned" : null));
    for (let i = 1; i <= 120; i++) for (let v = 0; v < i % 4; v++) list.push(env.DB.prepare("INSERT INTO votes (request_id, person_id) VALUES (?, ?)").bind(i, people[v]));
    await env.DB.batch(list);
    return people;
  }
  it("gives what it gave when it read every item, and still does after each kind of change", async () => {
    const people = await board();
    await same("at first");
    for (const [what, change] of [
      ["an edit of a title", () => run("UPDATE requests SET title = 'Black screen in the menü' WHERE id = 5")], ["an edit of a text", () => run("UPDATE requests SET body = 'the battery drops after sleep' WHERE id = 9")],
      ["a new item", () => request({ title: "Screen stays black", body: "after sleep", handheld: "R36S" })], ["another one, accepted at once", () => request({ title: "sound drops", status: "accepted" })],
      ["a New one accepted", () => setStatus(env.DB, 2, "accepted", "x")], ["one hidden", () => setStatus(env.DB, 10, "hidden", "x")], ["and shown again", () => setStatus(env.DB, 10, "accepted", "x")],
      ["one merged away", () => setStatus(env.DB, 11, "merged", "x", { merged_into: 10 })], ["one closed, with why", () => setStatus(env.DB, 20, "closed", "x", { close_reason: "Not enough to go on" })], ["one back to New", () => setStatus(env.DB, 13, "new", "x")],
      ["a vote", () => vote(9, people[4])], ["a vote taken back", () => run("DELETE FROM votes WHERE request_id = 3")], ["a person blocked", () => run("UPDATE people SET blocked = 1 WHERE id = ?", people[0])],
      ["another handheld", () => run("UPDATE requests SET handheld = 'R36S' WHERE id = 1")], ["another kind", () => run("UPDATE requests SET kind = 'idea' WHERE id = 1")], ["all at once", () => run("UPDATE requests SET title = title || ' theme' WHERE id % 3 = 0")]]) {
      await change();
      await same(what);
    }
    // The newest change taken out by hand: the next change has a number of its own, and is found
    await run("UPDATE requests SET title = 'sound sound' WHERE id = 119"); await items(env.DB);
    await run("DELETE FROM votes WHERE request_id = 119"); await run("DELETE FROM requests WHERE id = 119"); await run("UPDATE requests SET title = 'sound at night' WHERE id = 9");
    expect((await items(env.DB)).find(x => x.id === 9).title).toBe("sound at night");
  }, 30000);
  it("by meaning too: the nearest with their votes and step as they are now", async () => {
    await board();
    const E = { ...env, AI: { run: async () => ({ data: [[1]] }) }, VECTORIZE: { query: async () => ({ matches: [[4, .95], [2, .9], [6, .88], [5, .8], [40, .75], [41, .5]].map(([id, score]) => ({ id: String(id), score })) }) } };
    const want = async (o = {}) => { const shown = `('accepted', 'progress', 'ready', 'released'${o.includeNew === false ? "" : ", 'new'"})`, near = []; for (const [id, match] of [[4, 95], [2, 90], [6, 88], [5, 80], [40, 75]]) near.push(...(await all(`SELECT id, title, status, handheld, votes_n AS votes FROM requests WHERE id = ? AND status IN ${shown}`, id)).map(r => ({ ...r, match }))); return [...near, ...(await before("sound drops", "", o)).filter(w => !near.some(x => x.id === w.id))].slice(0, 5); };
    for (const o of [{}, { includeNew: false }]) expect(await findSimilar(E, "sound drops", "", o)).toEqual(await want(o));
  });
});

describe("what a search reads", () => {
  it("nothing when no item changed, the changed ones after a change, and every item once for a data centre", async () => {
    await bigBoard(); await forgetWords();
    const m = meter(), cost = async (f = () => similar(m.DB, "Words about an item", "")) => { m.reset(); await f(); return m.rows(); }, isolate = async () => { const c = await caches.default.match("https://zyperos.com/board/kept/words?form=1"); await forgetWords(); await caches.default.put("https://zyperos.com/board/kept/words?form=1", c); };
    const total = (await all("SELECT COUNT(*) AS n FROM requests"))[0].n;
    expect(await cost()).toBeLessThanOrEqual(total + 1);
    expect(await cost()).toBeLessThanOrEqual(1);
    // A new isolate has the copy
    await isolate(); expect(await cost()).toBeLessThanOrEqual(1);
    // What is no part of a search costs it nothing: an event, a claim, a plan
    await run("INSERT INTO events (request_id, text, created_at) VALUES (3, 'x', 1)"); await run("UPDATE requests SET planned_for = '1.2.0', updated_at = 5 WHERE id = 3");
    expect(await cost()).toBeLessThanOrEqual(1);
    await run("UPDATE requests SET title = 'New words' WHERE id = 3"); await run("UPDATE requests SET votes_n = votes_n + 1 WHERE id = 4");
    expect(await cost()).toBeLessThanOrEqual(3);
    // The copy is behind by those two, and a new isolate asks for them
    await isolate(); expect(await cost()).toBeLessThanOrEqual(3);
    expect(await cost(() => searchBoard({ DB: m.DB }, "Words about it"))).toBeLessThanOrEqual(1);
    expect((await similar(env.DB, "new words", ""))[0].id).toBe(3);
  });
  it("the copy is written again after enough changes, not for each", async () => {
    await bigBoard(); await forgetWords();
    const put = vi.spyOn(caches.default, "put"), go = () => similar(env.DB, "Words about an item", "");
    await go(); expect(put).toHaveBeenCalledTimes(1);
    for (let i = 1; i <= 19; i++) { await run("UPDATE requests SET title = 'Again' WHERE id = ?", i); await go(); }
    expect(put).toHaveBeenCalledTimes(1);
    await run("UPDATE requests SET title = 'Again' WHERE id = 20"); await go(); expect(put).toHaveBeenCalledTimes(2);
  });
  it("with no cache it works still, and the copy is on no page", async () => {
    const id = await request({ status: "accepted", title: "Black screen after sleep" });
    vi.spyOn(console, "error").mockImplementation(() => {});
    vi.spyOn(caches.default, "match").mockRejectedValue(new Error("no cache")); vi.spyOn(caches.default, "put").mockRejectedValue(new Error("no cache"));
    expect((await similar(env.DB, "black screen", "")).map(x => x.id)).toEqual([id]);
    vi.restoreAllMocks();
    await forgetWords(); await similar(env.DB, "black screen", "");
    expect((await call("/board/kept/words?form=1")).status).toBe(404);
  });
  it("an old answer never takes the place of a newer one", async () => {
    const id = await request({ status: "accepted", title: "Black screen after sleep" });
    await items(env.DB);
    await run("UPDATE requests SET title = 'Sound of rain' WHERE id = ?", id);
    // Its answer comes after the next change was read by another request
    let go; const held = new Promise(r => { go = r; });
    const slow = { prepare: sql => ({ bind: (...b) => ({ all: async () => { const r = await env.DB.prepare(sql).bind(...b).all(); await held; return r; } }) }) };
    const first = items(slow);
    await new Promise(r => setTimeout(r, 20));
    await run("UPDATE requests SET title = 'Battery icon' WHERE id = ?", id);
    await items(env.DB); go(); await first;
    expect((await items(env.DB)).find(x => x.id === id).title).toBe("Battery icon");
  });
});
