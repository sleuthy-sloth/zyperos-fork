import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, person } from "./helpers.js";
import { parseLinks } from "../src/github.js";

const SECRET = "hooksecret";
let releases, contains, delivery = 0;
beforeEach(async () => {
  await wipe();
  releases = []; contains = {};
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url) => {
    const u = String(url);
    let m = u.match(/^https:\/\/api\.github\.com\/repos\/tarikbc\/ZyperOS\/compare\/(\w+)\.\.\.(.+)$/);
    if (m) return Response.json({ status: (contains[decodeURIComponent(m[2])] || []).includes(m[1]) ? "ahead" : "diverged" });
    if (u.startsWith("https://api.github.com/repos/tarikbc/ZyperOS/releases")) return Response.json(releases);
    throw new Error("unexpected fetch " + u);
  });
});
afterEach(() => vi.restoreAllMocks());

async function sign(body) {
  const k = await crypto.subtle.importKey("raw", new TextEncoder().encode(SECRET), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  const s = await crypto.subtle.sign("HMAC", k, new TextEncoder().encode(body));
  return "sha256=" + [...new Uint8Array(s)].map(b => b.toString(16).padStart(2, "0")).join("");
}
async function hook(event, payload, { id = "d" + (++delivery), sig } = {}) {
  const body = JSON.stringify(payload);
  const worker = (await import("../src/index.js")).default;
  const waits = [];
  const r = await worker.fetch(new Request("https://zyperos.com/board/hooks/github", { method: "POST", body,
    headers: { "X-GitHub-Event": event, "X-GitHub-Delivery": id, "X-Hub-Signature-256": sig || await sign(body), "content-type": "application/json" } }),
    { ...env, ORIGIN: "https://zyperos.com", GITHUB_WEBHOOK_SECRET: SECRET, GITHUB_TOKEN: "t", REPO: "tarikbc/ZyperOS" }, { waitUntil: p => waits.push(p) });
  await Promise.all(waits);
  return r;
}
const pr = (number, body, o = {}) => ({ action: o.action || "opened", pull_request: { number, body, draft: !!o.draft, merged: !!o.merged, state: o.merged || o.closed ? "closed" : "open", merge_commit_sha: o.sha || null, merged_at: o.merged_at || null, user: { id: o.author || 7, login: "someone" } } });
const rel = (tag, prerelease) => ({ action: "published", release: { tag_name: tag, prerelease, draft: false, published_at: new Date().toISOString() } });
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const told = async id => (await env.DB.prepare("SELECT text FROM updates WHERE person_id = ? ORDER BY id").bind(id).all()).results.map(r => r.text);
async function followedRequest(o = {}) {
  const fan = await person("fan");
  const id = await request({ status: "progress", ...o });
  await env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, fan).run();
  return [id, fan];
}

describe("what GitHub tells again", () => {
  const count = async () => (await one("SELECT n FROM changes")).n;
  it("writes nothing when the pull request says the same: the count that makes kept pages old stays", async () => {
    const id = await request({ status: "progress" }), who = await person("dev"), by = await request({ status: "progress" });
    await env.DB.batch([env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id, login) VALUES ('github', '7', ?, 'someone')").bind(who), env.DB.prepare("INSERT INTO claims (request_id, last_activity, created_at) VALUES (?, 1, 1)").bind(id), env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, who),
      env.DB.prepare("INSERT INTO prs (number, request_id, rel, state, manual) VALUES (31, ?, 'part', 'open', 1)").bind(by)]);
    const body = `Fixes zyperos.com/board/${id}`;
    await hook("pull_request", pr(31, body));
    const n = await count();
    for (const action of ["synchronize", "labeled", "edited"]) await hook("pull_request", pr(31, body, { action }));
    expect(await count()).toBe(n);
    // What is another is written, on both
    await hook("pull_request", pr(31, body, { draft: true }));
    expect(await count()).toBeGreaterThan(n);
    expect((await env.DB.prepare("SELECT state FROM prs WHERE number = 31").all()).results).toEqual([{ state: "draft" }, { state: "draft" }]);
    await hook("pull_request", pr(31, `Part of zyperos.com/board/${id}`, { draft: true }));
    expect((await one("SELECT rel FROM prs WHERE request_id = ?", id)).rel).toBe("part");
    // Work on a claim is kept to the hour; one that was warned is written at once
    const at = async () => one("SELECT last_activity AS at, warned FROM claims WHERE request_id = ?", id), first = await at();
    expect(first.at).toBeGreaterThan(Date.now() - 60000);
    await env.DB.prepare("UPDATE claims SET last_activity = ?, warned = 1").bind(first.at - 1000).run();
    await hook("pull_request", pr(31, body, { draft: true }));
    expect(await at()).toMatchObject({ warned: 0 });
    await env.DB.prepare("UPDATE claims SET last_activity = ?").bind(Date.now() - 3700000).run();
    await hook("pull_request", pr(31, body, { draft: true }));
    expect((await at()).at).toBeGreaterThan(Date.now() - 60000);
  });
});

describe("parseLinks", () => {
  it("reads Fixes and Part of lines, any case, https optional, several", () => {
    expect(parseLinks("Fixes zyperos.com/board/12\npart of https://zyperos.com/board/7.\nFIXES https://zyperos.com/board/9 and more\nfixes #3")).toEqual(
      [{ n: 12, rel: "fixes" }, { n: 7, rel: "part" }, { n: 9, rel: "fixes" }]);
    expect(parseLinks(null)).toEqual([]);
  });
});

describe("the webhook", () => {
  it("refuses a bad signature", async () => {
    expect((await hook("ping", {}, { sig: "sha256=00" })).status).toBe(401);
  });
  it("does nothing twice for one delivery", async () => {
    const [id] = await followedRequest();
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${id}`, { action: "closed", merged: true, sha: "aaa" }), { id: "same" });
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${id}`, { action: "closed", merged: true, sha: "aaa" }), { id: "same" });
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM events WHERE text = '#5 merged'").first()).n).toBe(1);
  });
  it("a PR links its requests and counts as claim activity", async () => {
    const [id] = await followedRequest();
    const kai = await person("kai");
    await env.DB.batch([env.DB.prepare("INSERT INTO claims (request_id, approved, last_activity, created_at) VALUES (?, 1, 1, 1)").bind(id),
      env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, kai),
      env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('github', '77', ?)").bind(kai)]);
    await hook("pull_request", pr(7, `Part of zyperos.com/board/${id}`, { draft: true, author: 9 }));
    expect((await one("SELECT last_activity FROM claims")).last_activity).toBe(1);
    await hook("pull_request", pr(7, `Part of zyperos.com/board/${id}`, { draft: true, author: 77, action: "synchronize" }));
    expect(await one("SELECT rel, state FROM prs WHERE number = 7")).toEqual({ rel: "part", state: "draft" });
    expect((await one("SELECT last_activity FROM claims")).last_activity).toBeGreaterThan(1);
    await hook("pull_request", pr(7, "no link now", { action: "edited" }));
    expect(await one("SELECT COUNT(*) AS n FROM prs")).toEqual({ n: 0 });
  });
  it("firmware: merged waits for the next build", async () => {
    const [id] = await followedRequest();
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${id}`, { action: "closed", merged: true, sha: "aaa" }));
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    expect(await (await call(`/board/${id}`)).text()).toContain("Merged · in the next build");
  });
  it("site or Discord: merged is released, with no version", async () => {
    const [id, fan] = await followedRequest();
    await env.DB.prepare("UPDATE requests SET area = 'site' WHERE id = ?").bind(id).run();
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${id}`, { action: "closed", merged: true, sha: "aaa" }));
    expect(await one("SELECT status, released_in FROM requests WHERE id = ?", id)).toEqual({ status: "released", released_in: null });
    expect(await told(fan)).toEqual(["Released: it is live now."]);
  });
  it("merged under Firmware, then moved to Site: released, told once; with a fix still open it waits", async () => {
    const [id, fan] = await followedRequest(), [held] = await followedRequest();
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const area = (n, a) => call(`/board/${n}/area`, { method: "POST", cookie: m, form: { area: a } });
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${id}\nFixes zyperos.com/board/${held}`, { action: "closed", merged: true, sha: "aaa" }));
    await hook("pull_request", pr(6, `Fixes zyperos.com/board/${held}`));
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    for (const n of [id, held]) { await area(n, "site"); await area(n, "site"); }
    expect(await one("SELECT status, area, released_in FROM requests WHERE id = ?", id)).toEqual({ status: "released", area: "site", released_in: null });
    expect(await told(fan)).toEqual(["Released: it is live now."]);
    expect(await one("SELECT status, area FROM requests WHERE id = ?", held)).toEqual({ status: "progress", area: "site" });
  });
  it("an rc that has the fix: ready to test; the final: released", async () => {
    const [id, fan] = await followedRequest();
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${id}`, { action: "closed", merged: true, sha: "aaa" }));
    releases = [rel("v1.1.2-rc.4", true).release];
    contains["v1.1.2-rc.4"] = ["aaa"];
    await hook("release", rel("v1.1.2-rc.4", true));
    expect(await one("SELECT status, ready_in FROM requests WHERE id = ?", id)).toEqual({ status: "ready", ready_in: "1.1.2-rc.4" });
    releases.unshift(rel("v1.1.2", false).release);
    contains["v1.1.2"] = ["aaa"];
    await hook("release", rel("v1.1.2", false));
    expect(await one("SELECT status, released_in FROM requests WHERE id = ?", id)).toEqual({ status: "released", released_in: "1.1.2" });
    expect(await told(fan)).toEqual(["Ready to test in 1.1.2-rc.4. Install it, then tell us if it works.", "Released in 1.1.2."]);
    expect(await one("SELECT value FROM settings WHERE key = 'versions'")).toEqual({ value: "1.1.2" });
  });
  it("the release before the merge: the merge still finds it", async () => {
    const [id] = await followedRequest();
    releases = [rel("v1.1.2-rc.4", true).release];
    contains["v1.1.2-rc.4"] = ["aaa"];
    await hook("release", rel("v1.1.2-rc.4", true));
    // GitHub sent the merge late: it merged a minute before the release
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${id}`, { action: "closed", merged: true, sha: "aaa", merged_at: new Date(Date.now() - 60000).toISOString() }));
    expect(await one("SELECT status, ready_in FROM requests WHERE id = ?", id)).toEqual({ status: "ready", ready_in: "1.1.2-rc.4" });
  });
  it("a Fixes PR still open holds it back; test and cores tags do nothing", async () => {
    const [id] = await followedRequest();
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${id}`, { action: "closed", merged: true, sha: "aaa" }));
    await hook("pull_request", pr(6, `Fixes zyperos.com/board/${id}`));
    releases = [rel("v1.1.2-rc.4", true).release];
    contains["v1.1.2-rc.4"] = ["aaa"];
    await hook("release", rel("v1.1.2-rc.4", true));
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    await hook("pull_request", pr(6, `Fixes zyperos.com/board/${id}`, { action: "closed", merged: true, sha: "bbb" }));
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    for (const t of ["test/v1.1.3", "cores-2026-12"]) { releases = [rel(t, true).release]; contains[t] = ["aaa", "bbb"]; await hook("release", rel(t, true)); }
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
  });
});

describe("the webhook holds", () => {
  it("refuses everything when no secret is set", async () => {
    const body = "{}";
    const worker = (await import("../src/index.js")).default;
    const r = await worker.fetch(new Request("https://zyperos.com/board/hooks/github", { method: "POST", body,
      headers: { "X-GitHub-Event": "ping", "X-GitHub-Delivery": "nosecret", "X-Hub-Signature-256": "sha256=" } }), { ...env, ORIGIN: "https://zyperos.com", GITHUB_WEBHOOK_SECRET: "" }, { waitUntil() {} });
    expect(r.status).toBe(401);
  });
  it("a merged PR's text edited later moves nothing", async () => {
    const [a] = await followedRequest(), [b] = await followedRequest();
    await env.DB.prepare("UPDATE requests SET area = 'site'").run();
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${a}`, { action: "closed", merged: true, sha: "aaa" }));
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${b}`, { action: "edited", merged: true, sha: "aaa" }));
    expect(await one("SELECT status FROM requests WHERE id = ?", b)).toEqual({ status: "progress" });
    expect(await one("SELECT COUNT(*) AS n FROM prs WHERE request_id = ?", b)).toEqual({ n: 0 });
  });
  it("a PR closed without a merge stops linking, and holds nothing back", async () => {
    const [id] = await followedRequest();
    await env.DB.prepare("UPDATE requests SET area = 'site'").run();
    await hook("pull_request", pr(6, `Fixes zyperos.com/board/${id}`));
    await hook("pull_request", pr(6, `Fixes zyperos.com/board/${id}`, { action: "closed", closed: true }));
    expect(await one("SELECT COUNT(*) AS n FROM prs")).toEqual({ n: 0 });
    await hook("pull_request", pr(8, `Fixes zyperos.com/board/${id}`, { action: "closed", merged: true, sha: "ccc" }));
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "released" });
  });
});

describe("pull request history", () => {
  it("a PR linked by its description, and closed without a merge, writes history lines", async () => {
    const id = await request({ status: "accepted" });
    await hook("pull_request", pr(982, `Fixes zyperos.com/board/${id}`));
    await hook("pull_request", pr(982, `Fixes zyperos.com/board/${id}`, { action: "edited" }));
    await hook("pull_request", pr(983, `Part of zyperos.com/board/${id}`));
    await hook("pull_request", pr(982, `Fixes zyperos.com/board/${id}`, { action: "closed", closed: true }));
    const ev = (await env.DB.prepare("SELECT text FROM events WHERE request_id = ? ORDER BY id").bind(id).all()).results.map(e => e.text).filter(t => t.startsWith("Pull request"));
    expect(ev).toEqual(["Pull request #982 fixes it", "Pull request #983 is part of it", "Pull request #982 was closed"]);
  });
});

