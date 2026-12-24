// Logs from the handheld: Report a Bug sends them (Wi-Fi on) to the Board
// with no sign-in and gets a one-time ticket; the code carries the ticket,
// and the report sent with it gets those logs. An hour to claim, once.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn } from "./helpers.js";
import { tarGz, zip } from "./fixtures.js";
import { expireClaims } from "../src/claims.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const send = (bytes, ip = "203.0.113.7") => worker.fetch(new Request("https://zyperos.com/board/tickets", { method: "POST", body: bytes,
  headers: { "content-type": "application/gzip", "CF-Connecting-IP": ip } }), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
const logs = () => tarGz(["zyperos-logs/about.txt", "zyperos-logs/zyperos.log"]);
const report = (cookie, t, extra = {}) => call("/board/new", { method: "POST", cookie, form: { kind: "bug", title: "Froze after sleep", handheld: "GKD Pixel 2", found_on: "1.1.1", t, confirm: "new", ...extra } });
const idOf = r => Number(r.headers.get("location").match(/\/board\/(\d+)/)[1]);

describe("sending logs from the handheld", () => {
  it("takes a Download logs file with no sign-in and answers with a ticket", async () => {
    const r = await send(await logs());
    expect(r.status).toBe(201);
    const t = (await r.text()).trim();
    expect(t).toMatch(/^[a-z2-9]{10}$/);
    const row = await one("SELECT key, size, request_id FROM tickets WHERE id = ?", t);
    expect(row.request_id).toBe(null);
    expect(await env.MEDIA.get(row.key)).not.toBe(null);
  });
  it("refuses what is not a log archive, an archive with a program, and more than 10 MB", async () => {
    expect((await send(new TextEncoder().encode("hello"))).status).toBe(400);
    expect((await send(await tarGz(["logs/boot.log", "logs/run.sh"]))).status).toBe(400);
    expect((await send(zip(["logs/boot.log"]))).status).toBe(400);
    expect((await send(new Uint8Array(11 * 1048576))).status).toBe(413);
    expect((await one("SELECT COUNT(*) AS n FROM tickets")).n).toBe(0);
  });
  it("takes 10 an hour from one address", async () => {
    for (let i = 0; i < 10; i++) expect((await send(await logs())).status).toBe(201);
    expect((await send(await logs())).status).toBe(429);
    expect((await send(await logs(), "198.51.100.9")).status).toBe(201);
  });
});

describe("the report that carries the ticket", () => {
  it("gets the logs, as the reporter's own, once", async () => {
    const t = (await (await send(await logs())).text()).trim();
    const [c, p] = await signedIn("sami");
    // An account older than a day may post more than once
    await env.DB.prepare("UPDATE people SET created_at = ? WHERE id = ?").bind(Date.now() - 3 * 86400000, p).run();
    const id = idOf(await report(c, t));
    const m = await one("SELECT person_id, kind, key FROM media WHERE request_id = ?", id);
    expect(m.person_id).toBe(p); expect(m.kind).toBe("log"); expect(m.key).toMatch(new RegExp(`^l/${id}/`));
    expect(await env.MEDIA.get(m.key)).not.toBe(null);
    expect((await one("SELECT request_id FROM tickets WHERE id = ?", t)).request_id).toBe(id);
    const id2 = idOf(await report(c, t, { title: "Another one" }));
    expect((await one("SELECT COUNT(*) AS n FROM media WHERE request_id = ?", id2)).n).toBe(0);
  });
  it("an hour old, it is not taken, and the daily clean-up removes it", async () => {
    const t = (await (await send(await logs())).text()).trim();
    await env.DB.prepare("UPDATE tickets SET created_at = ? WHERE id = ?").bind(Date.now() - 61 * 60000, t).run();
    const [c] = await signedIn("sami");
    const id = idOf(await report(c, t));
    expect((await one("SELECT COUNT(*) AS n FROM media WHERE request_id = ?", id)).n).toBe(0);
    const key = (await one("SELECT key FROM tickets WHERE id = ?", t)).key;
    await expireClaims(env, { waitUntil() {} });
    expect(await one("SELECT 1 AS x FROM tickets WHERE id = ?", t)).toBe(null);
    expect(await env.MEDIA.get(key)).toBe(null);
  });
  it("the form from the code says the logs come with it", async () => {
    const t = (await (await send(await logs())).text()).trim();
    const page = await (await call(`/board/r?h=pixel2&v=1.1.1&t=${t}`, {})).headers.get("location");
    const html = await (await call(page)).text();
    expect(html).toContain(`<input type="hidden" name="t" value="${t}">`);
    expect(html).toContain("Your logs come with it");
    expect(html).not.toContain("zyperos-logs.tar.gz");
  });
  it("a code with no ticket says where the handheld keeps its logs", async () => {
    const page = await (await call("/board/r?h=pixel2&v=1.1.1", {})).headers.get("location");
    const html = await (await call(page)).text();
    expect(html).not.toContain("Your logs come with it");
    expect(html).toContain("add <code>zyperos-logs.tar.gz</code> once you have sent this");
  });
});

describe("logs from File Transfer's page, through a computer", () => {
  it("answers the browser's preflight from the handheld's own address", async () => {
    const r = await worker.fetch(new Request("https://zyperos.com/board/tickets", { method: "OPTIONS",
      headers: { Origin: "http://10.42.2.1", "Access-Control-Request-Method": "POST", "Access-Control-Request-Headers": "content-type" } }),
      { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
    expect(r.status).toBe(204);
    expect(r.headers.get("access-control-allow-origin")).toBe("*");
    expect(r.headers.get("access-control-allow-methods")).toContain("POST");
    expect(r.headers.get("access-control-allow-headers")).toContain("content-type");
  });
  it("lets the page read the ticket, and the limit's answer too", async () => {
    const r = await send(await logs());
    expect(r.status).toBe(201);
    expect(r.headers.get("access-control-allow-origin")).toBe("*");
    for (let i = 0; i < 9; i++) await send(await logs());
    const over = await send(await logs());
    expect(over.status).toBe(429);
    expect(over.headers.get("access-control-allow-origin")).toBe("*");
  });
});

describe("the day's post limit", () => {
  it("does not hold a maintainer back; a GitHub sign-in alone gets no more", async () => {
    const { dayLimit } = await import("../src/requests.js");
    const young = { created_at: Date.now(), roles: new Set() };
    expect(dayLimit(young)).toBe(3);
    expect(dayLimit({ ...young, roles: new Set(["dev"]) })).toBe(3);
    expect(dayLimit({ created_at: Date.now() - 30 * 86400000, roles: new Set() })).toBe(10);
    expect(dayLimit({ ...young, roles: new Set(["maint"]) })).toBe(Infinity);
  });
});

describe("what the review found", () => {
  it("logs sent at the same moment stop at 10 an hour", async () => {
    const b = await logs();
    await Promise.all(Array.from({ length: 14 }, () => send(b, "192.0.2.44")));
    expect((await one("SELECT COUNT(*) AS n FROM tickets")).n).toBe(10);
  });
  it("counts the bytes as they come: a body with no length stops at 10 MB", async () => {
    const big = new Uint8Array(11 * 1048576); big[0] = 0x1f; big[1] = 0x8b;
    const stream = new ReadableStream({ start(c) { for (let o = 0; o < big.length; o += 1048576) c.enqueue(big.subarray(o, o + 1048576)); c.close(); } });
    const r = await worker.fetch(new Request("https://zyperos.com/board/tickets", { method: "POST", body: stream, duplex: "half", headers: { "CF-Connecting-IP": "192.0.2.45" } }), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
    expect(r.status).toBe(413);
  });
  it("a claim counts against the claimer's day of uploads", async () => {
    const t = (await (await send(await logs())).text()).trim();
    const [c, p] = await signedIn("sami");
    const old = await env.DB.prepare("INSERT INTO requests (kind, title, body, status, person_id, created_at, updated_at) VALUES ('bug', 'x', '', 'accepted', ?, 1, 1) RETURNING id").bind(p).first();
    await env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, created_at) VALUES ('l/x/full', ?, ?, 'x', ?, 100, 'log', ?)").bind(old.id, p, 60 * 1048576, Date.now()).run();
    const id = idOf(await report(c, t));
    expect((await one("SELECT COUNT(*) AS n FROM media WHERE request_id = ?", id)).n).toBe(0);
    expect((await one("SELECT request_id FROM tickets WHERE id = ?", t)).request_id).toBe(null);
  });
});

describe("the review's second round", () => {
  it("reports sent at once with two tickets stop at the day's 30 files", async () => {
    const [c, p] = await signedIn("sami");
    await env.DB.prepare("UPDATE people SET created_at = ? WHERE id = ?").bind(Date.now() - 3 * 86400000, p).run();
    const old = await env.DB.prepare("INSERT INTO requests (kind, title, body, status, person_id, created_at, updated_at) VALUES ('bug', 'x', '', 'accepted', ?, 1, 1) RETURNING id").bind(p).first();
    for (let i = 0; i < 29; i++) await env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, created_at) VALUES (?, ?, ?, 'x', 1, ?, 'log', ?)").bind("l/x/" + i, old.id, p, 200 + i, Date.now()).run();
    const t1 = (await (await send(await logs(), "192.0.2.50")).text()).trim(), t2 = (await (await send(await logs(), "192.0.2.51")).text()).trim();
    await Promise.all([report(c, t1, { title: "One froze" }), report(c, t2, { title: "Two froze" })]);
    expect((await one("SELECT COUNT(*) AS n FROM media WHERE person_id = ?", p)).n).toBeLessThanOrEqual(30);
    expect((await one("SELECT COUNT(*) AS n FROM tickets WHERE request_id IS NULL")).n).toBeGreaterThanOrEqual(1);
  });
  it("refuses an address over its hour before reading what it sends", async () => {
    for (let i = 0; i < 10; i++) await send(await logs(), "192.0.2.60");
    const r = await send(new TextEncoder().encode("not even gzip"), "192.0.2.60");
    expect(r.status).toBe(429);
  });
});
