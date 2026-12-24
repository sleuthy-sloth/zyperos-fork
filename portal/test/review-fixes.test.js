// Fixes from the whole-branch review.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, person } from "./helpers.js";
import { createRun } from "../src/runs.js";
import { award } from "../src/bones.js";
import { queueShout, deliverShouts } from "../src/discord.js";
import { applyD1Migrations } from "cloudflare:test";

const V = "1.1.3-rc.1";
const NOTES = "## Please test\n\n1. **Install and start.** It starts.\n2. **Battery.** Play to 5%.\n3. **Sound.** It plays.\n4. **Sleep.** It wakes.\n5. **Wi-Fi.** It joins.\n6. **Saves.** They load.\n";
let m;
beforeEach(async () => { await wipe(); [m] = await signedIn("tarik", { github: "tarikbc", maint: true }); await createRun(env, V, NOTES); });
afterEach(() => vi.restoreAllMocks());
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const all = (sql, ...b) => env.DB.prepare(sql).bind(...b).all().then(r => r.results);
const testId = n => one("SELECT id FROM tests WHERE version = ? AND n = ?", V, n).then(r => r.id);
const ans = async (c, n, a, o = {}) => call(`/board/t/${V}/answer`, { method: "POST", cookie: c, form: { hh: o.hh || "GKD Pixel 2", test: String(await testId(n)), answer: a, note: o.note || "", same: o.same || "" } });
const send = (c, hh = "GKD Pixel 2") => call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh } });
async function ticket(id, text) {
  const gz = await new Response(new Blob([new TextEncoder().encode(text)]).stream().pipeThrough(new CompressionStream("gzip"))).arrayBuffer();
  await env.MEDIA.put("tk/" + id, gz);
  await env.DB.prepare("INSERT INTO tickets (id, key, size, ip_hash, created_at) VALUES (?, ?, ?, 'x', ?)").bind(id, "tk/" + id, gz.byteLength, Date.now()).run();
}

describe("report logs", () => {
  it("only the tester and maintainers read them, not any GitHub account", async () => {
    const [c, p] = await signedIn("joshua");
    await ans(c, 1, "ok");
    await ticket("abcdefghjk", `Version: ${V}\nDevice: pixel2`);
    await call(`/board/t?h=pixel2&v=${V}&t=abcdefghjk`, { cookie: c });
    const rep = (await one("SELECT id FROM reports WHERE person_id = ?", p)).id;
    const [dev] = await signedIn("newdev", { github: "newdev" });
    expect((await call(`/board/t/logs/${rep}`, { cookie: dev })).status).toBe(404);
    expect((await call(`/board/t/${V}/report/${rep}`, { cookie: dev })).status).toBe(404);
    expect((await call(`/board/t/logs/${rep}`, { cookie: c })).status).toBe(200);
    expect((await call(`/board/t/logs/${rep}`, { cookie: m })).status).toBe(200);
  });
  it("count as proof only when they name the rc and the handheld", async () => {
    const [c, p] = await signedIn("joshua");
    await ans(c, 1, "ok");
    await ticket("abcdefghjk", `${V}\n`);
    await call(`/board/t?h=pixel2&v=${V}&t=abcdefghjk`, { cookie: c });
    expect((await one("SELECT logs_ok FROM reports WHERE person_id = ?", p)).logs_ok).toBe(0);
  });
});

describe("quests", () => {
  it("the first tester on a handheld earns no double; the one who fills a test a sent report left open does", async () => {
    const [a, pa] = await signedIn("first"); const [b, pb] = await signedIn("second");
    await ans(a, 1, "ok"); await ans(a, 2, "skip");
    await send(a);
    await ans(b, 1, "ok"); await ans(b, 2, "ok");
    await send(b);
    expect((await all("SELECT amount FROM bones WHERE person_id = ? ORDER BY ref", pa)).map(x => x.amount)).toEqual([2]);
    expect((await all("SELECT ref, amount FROM bones WHERE person_id = ? ORDER BY ref", pb)).map(x => x.amount)).toEqual([2, 4]);
  });
});

describe("problems from a report", () => {
  it("a young account's report makes at most 5 bugs; the rest join one", async () => {
    const [c] = await signedIn("young", { young: true, discordCreatedAt: Date.now() - 86400000 });
    const { refreshSeasoned } = await import("../src/trust.js");
    await refreshSeasoned(env.DB, (await one("SELECT id FROM people WHERE name = 'young'")).id);
    for (const n of [1, 2, 3, 4, 5, 6]) await ans(c, n, "bad", { note: "Broken " + n });
    await send(c);
    const bugs = await all("SELECT title, body FROM requests ORDER BY id");
    expect(bugs.length).toBe(6);
    const more = await all("SELECT body FROM requests WHERE title LIKE 'More problems%'");
    expect(more.length).toBe(1);
  });
  it("a problem can only join a bug the Board offered as similar", async () => {
    const [c] = await signedIn("joshua");
    const other = (await env.DB.prepare("INSERT INTO requests (kind, title, status, created_at, updated_at) VALUES ('bug', 'Unrelated thing about colors', 'accepted', 1, 1) RETURNING id").first()).id;
    await ans(c, 1, "bad", { note: "It does not start", same: String(other) });
    expect((await one("SELECT request_id FROM answers")).request_id).toBe(null);
  });
});

describe("shout-outs", () => {
  const E = () => ({ ...env, DISCORD_GUILD_ID: "G", DISCORD_GENERAL_ID: "GEN", DISCORD_TOKEN: "b" });
  it("two deliveries at once post each shout once", async () => {
    let posted = 0;
    vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => { if ((init.method || "GET") === "POST") { posted++; await new Promise(r => setTimeout(r, 5)); } return Response.json({ id: "x" }); });
    const p = await person("joshua");
    await queueShout(E(), null, p, "rank", "Tracker", "is a **Tracker** now!");
    await Promise.all([deliverShouts(E()), deliverShouts(E())]);
    expect(posted).toBe(1);
  });
  it("a young account's shout-out waits until it is seasoned", async () => {
    vi.spyOn(globalThis, "fetch").mockImplementation(async () => Response.json({ id: "x" }));
    const y = await person("young", { young: true });
    await env.DB.prepare("UPDATE people SET seasoned_at = ? WHERE id = ?").bind(Date.now() + 86400000, y).run();
    await queueShout(E(), null, y, "toy", "tag", "got the **Collar Tag**!");
    await deliverShouts(E());
    expect((await one("SELECT sent_at FROM shouts")).sent_at).toBe(null);
  });
});

describe("seasons and toys", () => {
  it("a final release published twice ends its season once", async () => {
    const { endSeason } = await import("../src/bones.js");
    const p = await person("a");
    await award(env, p, "bug_fixed", "req:1", 50);
    await endSeason(env, null, "1.1.3");
    await endSeason(env, null, "1.1.3");
    expect(JSON.parse((await one("SELECT value FROM settings WHERE key = 'thanks:1.1.3'")).value)).toEqual(["a"]);
  });
  it("Rope and Stick need real answers with proof, not empty reports", async () => {
    const [c, p] = await signedIn("joshua");
    for (const h of ["GKD Pixel 2", "TrimUI Brick", "TrimUI Smart Pro", "R36S", "BatleXP G350"]) { await ans(c, 1, "skip", { hh: h }); await send(c, h); }
    expect(await all("SELECT toy FROM toys WHERE person_id = ?", p)).toEqual([]);
  });
  it("a maintainer's own PR earns no bones", async () => {
    const { onPrMerged } = await import("../src/bones.js");
    const mid = (await one("SELECT id FROM people WHERE name = 'tarik'")).id;
    await onPrMerged(env, null, mid, 5);
    expect(await all("SELECT * FROM bones WHERE person_id = ?", mid)).toEqual([]);
  });
});

describe("people who were here before", () => {
  it("the migration counts everyone's age, so old votes still count", async () => {
    const p = await person("old", { young: true, discordCreatedAt: Date.now() - 200 * 86400000 });
    await env.DB.prepare("UPDATE people SET seasoned_at = NULL WHERE id = ?").bind(p).run();
    const { backfillSeasoned } = await import("../src/trust.js");
    await backfillSeasoned(env.DB);
    expect((await one("SELECT seasoned_at FROM people WHERE id = ?", p)).seasoned_at).toBeLessThan(Date.now());
  });
});
