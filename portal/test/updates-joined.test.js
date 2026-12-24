// Updates that come again and again are one line: a person's logs on a post,
// one file at a time or several at once, while the reader has not seen them
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn, request, vote } from "./helpers.js";
import { tarGz } from "./fixtures.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results;
const send = (path, cookie, files) => { const fd = new FormData(); for (const f of files) fd.append("file", f);
  return worker.fetch(new Request("https://zyperos.com" + path, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: cookie } }), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} }); };
const log = async (name = "crash.tar.gz") => new File([await tarGz(["zyperos-logs/about.txt"])], name);
// A post a developer works on, and a tester who voted for it
async function setUp() {
  const id = await request({ status: "progress", kind: "bug" });
  const [dc, dev] = await signedIn("kai", { github: "kai-dev" });
  await env.DB.batch([env.DB.prepare("INSERT INTO claims (request_id, approved, last_activity, created_at) VALUES (?, 1, 1, 1)").bind(id),
    env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, dev)]);
  const [tc, tom] = await signedIn("Tom");
  await vote(id, tom);
  return { id, dev, dc, tc, tom };
}

describe("a person's logs, one file at a time", () => {
  it("are one line for the developer, with the count and the newest time; the bell counts it once", async () => {
    const { id, dev, dc, tc } = await setUp();
    const other = await request({ status: "progress", kind: "bug" });
    await env.DB.prepare("INSERT INTO updates (person_id, request_id, text, created_at) VALUES (?, ?, 'An older line.', ?)").bind(dev, other, Date.now() - 1000).run();
    for (let i = 0; i < 3; i++) expect((await send(`/board/${id}/logs`, tc, [await log(`crash${i}.tar.gz`)])).status).toBe(303);
    const rows = await all("SELECT text, n, seen FROM updates WHERE person_id = ? AND request_id = ?", dev, id);
    expect(rows).toEqual([{ text: `Tom added 3 log files to #${id}.`, n: 3, seen: 0 }]);
    expect(await one("SELECT COUNT(*) AS n FROM media WHERE request_id = ? AND kind = 'log'", id)).toEqual({ n: 3 });
    // The page lists it first, at its newest time
    const page = await (await call("/board/updates", { cookie: dc })).text();
    expect(page.indexOf(`Tom added 3 log files to #${id}.`)).toBeGreaterThan(-1);
    expect(page.indexOf(`Tom added 3 log files to #${id}.`)).toBeLessThan(page.indexOf("An older line."));
  });
  it("once seen, or an hour later, the next logs are a new line; another person's are their own", async () => {
    const { id, dev, tc } = await setUp();
    await send(`/board/${id}/logs`, tc, [await log()]);
    await env.DB.prepare("UPDATE updates SET seen = 1 WHERE person_id = ?").bind(dev).run();
    await send(`/board/${id}/logs`, tc, [await log("b.tar.gz")]);
    await env.DB.prepare("UPDATE updates SET created_at = created_at - 3700000 WHERE person_id = ? AND seen = 0").bind(dev).run();
    await send(`/board/${id}/logs`, tc, [await log("c.tar.gz")]);
    const [oc, other] = await signedIn("Ana");
    await vote(id, other);
    await send(`/board/${id}/logs`, oc, [await log("d.tar.gz")]);
    expect((await all("SELECT text FROM updates WHERE person_id = ? ORDER BY id", dev)).map(r => r.text))
      .toEqual([`Tom added logs to #${id}.`, `Tom added logs to #${id}.`, `Tom added logs to #${id}.`, `Ana added logs to #${id}.`]);
  });
});

describe("several log files in one go", () => {
  it("more files than the day takes are refused before any is read", async () => {
    const { id, tc, tom } = await setUp();
    const other = await request({ status: "accepted", kind: "bug" });
    await env.DB.batch(Array.from({ length: 28 }, (_, i) => env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, created_at) VALUES (?, ?, ?, 'image/png', 10, ?, ?)").bind(`x/${i}`, other, tom, i, Date.now())));
    const r = await send(`/board/${id}/logs`, tc, [await log("a.tar.gz"), await log("b.tar.gz"), await log("c.tar.gz")]);
    expect(r.status).toBe(429);
    expect(await one("SELECT COUNT(*) AS n FROM media WHERE request_id = ?", id)).toEqual({ n: 0 });
  });
  it("the form takes several; all are kept, and the developer hears it once", async () => {
    const { id, dev, tc } = await setUp();
    expect(await (await call(`/board/${id}`, { cookie: tc })).text()).toContain('name="file" accept=".gz,.tgz,.zip,.txt,.log,.dtb,.dtbo,application/gzip,application/zip,text/plain" multiple required>');
    expect((await send(`/board/${id}/logs`, tc, [await log("a.tar.gz"), await log("b.tar.gz"), await log("c.tar.gz")])).status).toBe(303);
    expect(await one("SELECT COUNT(*) AS n FROM media WHERE request_id = ? AND kind = 'log'", id)).toEqual({ n: 3 });
    expect(await all("SELECT text, n FROM updates WHERE person_id = ?", dev)).toEqual([{ text: `Tom added 3 log files to #${id}.`, n: 3 }]);
    // and joins the next one
    await send(`/board/${id}/logs`, tc, [await log("d.tar.gz")]);
    expect(await all("SELECT text, n FROM updates WHERE person_id = ?", dev)).toEqual([{ text: `Tom added 4 log files to #${id}.`, n: 4 }]);
  });
  it("a bad one keeps none of them, and the page names it", async () => {
    const { id, tc } = await setUp();
    const r = await send(`/board/${id}/logs`, tc, [await log("good.tar.gz"), new File([new Uint8Array([1, 2, 3, 4])], "photo.png")]);
    expect(r.status).toBe(400);
    expect(await r.text()).toContain("photo.png: Logs can be");
    expect(await one("SELECT COUNT(*) AS n FROM media WHERE request_id = ?", id)).toEqual({ n: 0 });
  });
  it("past a request's 10, none of them is kept and the page says the limit, before any is read", async () => {
    const { id, dev, tc } = await setUp();
    for (let i = 0; i < 8; i++) await send(`/board/${id}/logs`, tc, [await log(`x${i}.tar.gz`)]);
    const r = await send(`/board/${id}/logs`, tc, [await log("y1.tar.gz"), await log("y2.tar.gz"), await log("y3.tar.gz")]);
    expect(r.status).toBe(400);
    expect(await r.text()).toContain("There is room for 2 more log files here, and you picked 3.");
    expect(await one("SELECT COUNT(*) AS n FROM media WHERE request_id = ? AND kind = 'log'", id)).toEqual({ n: 8 });
    expect(await all("SELECT text, n FROM updates WHERE person_id = ?", dev)).toEqual([{ text: `Tom added 8 log files to #${id}.`, n: 8 }]);
    // Two more still fit
    expect((await send(`/board/${id}/logs`, tc, [await log("z1.tar.gz"), await log("z2.tar.gz")])).status).toBe(303);
    expect(await one("SELECT COUNT(*) AS n FROM media WHERE request_id = ? AND kind = 'log'", id)).toEqual({ n: 10 });
  });
});
