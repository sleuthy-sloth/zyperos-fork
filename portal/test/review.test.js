// The whole-branch review's findings, each pinned by a test
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, sessionOf, mailbox, signedIn, request, person } from "./helpers.js";
import { cutTitle } from "../src/requests.js";
import { deliver } from "../src/notify.js";

const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const told = async id => (await env.DB.prepare("SELECT text FROM updates WHERE person_id = ? ORDER BY id").bind(id).all()).results.map(r => r.text);
let box, releases, contains, compares, dms;
beforeEach(async () => {
  await wipe();
  box = mailbox(); releases = []; contains = {}; compares = 0; dms = [];
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init) => {
    const u = String(url);
    if (u.includes("challenges.cloudflare.com/turnstile")) return Response.json({ success: true });
    let m = u.match(/\/compare\/(\w+)\.\.\.(.+)$/);
    if (m) { compares++; return Response.json({ status: (contains[decodeURIComponent(m[2])] || []).includes(m[1]) ? "ahead" : "diverged" }); }
    if (u.includes("/releases")) return Response.json(releases);
    if (u === "https://discord.com/api/v10/users/@me/channels") return Response.json({ id: "dm" });
    if (u === "https://discord.com/api/v10/channels/dm/messages") { dms.push(JSON.parse(init.body).content); return Response.json({}); }
    throw new Error("unexpected fetch " + u);
  });
});
afterEach(() => vi.restoreAllMocks());

// --- email ---
let nonce = null;
const ask = async email => {
  const r = await call("/board/signin/email", { method: "POST", form: { email, "cf-turnstile-response": "t", return: "/board/new" }, envOver: { EMAIL: box } });
  const m = (r.headers.get("set-cookie") || "").match(/zb_e=[^;]+/); if (m) nonce = m[0];
  return r;
};
const linkIn = m => m.text.match(/https:\/\/zyperos\.com(\/board\/signin\/email\/[\w-]+)\?/)[1];
const codeIn = m => m.text.match(/\b(\d{6})\b/)[1];

describe("1: the code still works after the link was used on the phone", () => {
  it("phone uses the link, laptop types the code", async () => {
    await ask("d@example.com");
    const phone = await call(linkIn(box.sent[0]), { method: "POST", form: { return: "/board/new" } });
    expect(sessionOf(phone)).toBeTruthy();
    const laptop = await call("/board/signin/code", { method: "POST", form: { email: "d@example.com", code: codeIn(box.sent[0]), return: "/board/new" } });
    expect(laptop.status).toBe(303);
    expect(sessionOf(laptop)).toBeTruthy();
  });
});

describe("2: an email link for someone who signed in with GitHub", () => {
  it("joins that person instead of failing", async () => {
    const p = await person("kai", { email: "k@example.com" });
    await ask("k@example.com");
    const r = await call(linkIn(box.sent[0]), { cookie: nonce });
    expect(r.status).toBe(303);
    expect(await one("SELECT person_id FROM identities WHERE provider = 'email'")).toEqual({ person_id: p });
  });
});

// --- webhook ---
const SECRET = "s";
let delivery = 0;
async function sign(body) {
  const k = await crypto.subtle.importKey("raw", new TextEncoder().encode(SECRET), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  return "sha256=" + [...new Uint8Array(await crypto.subtle.sign("HMAC", k, new TextEncoder().encode(body)))].map(b => b.toString(16).padStart(2, "0")).join("");
}
async function hook(event, payload) {
  const body = JSON.stringify(payload), waits = [];
  const r = await worker.fetch(new Request("https://zyperos.com/board/hooks/github", { method: "POST", body,
    headers: { "X-GitHub-Event": event, "X-GitHub-Delivery": "r" + (++delivery), "X-Hub-Signature-256": await sign(body) } }),
    { ...env, ORIGIN: "https://zyperos.com", GITHUB_WEBHOOK_SECRET: SECRET, GITHUB_TOKEN: "t", REPO: "tarikbc/ZyperOS" }, { waitUntil: p => waits.push(p) });
  await Promise.all(waits);
  return r;
}
const T0 = Date.parse("2026-12-10T00:00:00Z");
const at = d => new Date(T0 + d * 86400000).toISOString();
const pr = (n, body, o = {}) => ({ action: o.action || "closed", pull_request: { number: n, body, merged: o.merged !== false && o.action !== "opened", state: o.action === "opened" ? "open" : "closed",
  merge_commit_sha: o.sha || null, merged_at: o.merged_at || at(5), draft: false, user: { id: 1 } } });
const rel = (tag, pre, d) => ({ tag_name: tag, prerelease: pre, draft: false, published_at: at(d) });
async function followed(o = {}) {
  const fan = await person("fan");
  const id = await request({ status: "progress", ...o });
  await env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, fan).run();
  return [id, fan];
}

describe("3: GitHub's two events for one release", () => {
  it("tell followers once", async () => {
    const [id, fan] = await followed();
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${id}`, { sha: "aaa" }));
    releases = [rel("v1.1.2-rc.4", true, 6)]; contains["v1.1.2-rc.4"] = ["aaa"];
    await Promise.all([hook("release", { action: "published", release: releases[0] }), hook("release", { action: "prereleased", release: releases[0] }),
      hook("release", { action: "published", release: releases[0] })]);
    expect(await told(fan)).toEqual(["Ready to test in 1.1.2-rc.4. Install it, then tell us if it works."]);
  });
});

describe("4: Still broken waits for a new fix", () => {
  it("the next release with only the old fix does not call it ready again", async () => {
    const [c, p] = await signedIn("sami");
    const [id] = await followed({ person_id: p });
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${id}`, { sha: "aaa" }));
    releases = [rel("v1.1.2-rc.4", true, 6)]; contains["v1.1.2-rc.4"] = ["aaa"];
    await hook("release", { action: "published", release: releases[0] });
    await call(`/board/${id}/broken`, { method: "POST", cookie: c });
    releases.unshift(rel("v1.1.2-rc.5", true, 8)); contains["v1.1.2-rc.5"] = ["aaa"];
    await hook("release", { action: "published", release: releases[0] });
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    await hook("pull_request", pr(9, `Fixes zyperos.com/board/${id}`, { sha: "bbb", merged_at: at(9) }));
    releases.unshift(rel("v1.1.2-rc.6", true, 10)); contains["v1.1.2-rc.6"] = ["aaa", "bbb"];
    await hook("release", { action: "published", release: releases[0] });
    expect(await one("SELECT status, ready_in FROM requests WHERE id = ?", id)).toEqual({ status: "ready", ready_in: "1.1.2-rc.6" });
  });
});

describe("5: the webhook asks GitHub little, and a failed delivery can be sent again", () => {
  it("a merge checks only releases made after it", async () => {
    const [id] = await followed();
    releases = [1, 2, 3, 4].map(i => rel(`v1.1.${i}`, false, i - 5));
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${id}`, { sha: "aaa", merged_at: at(0) }));
    expect(compares).toBe(0);
  });
  it("a release checks only itself", async () => {
    const [id] = await followed();
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${id}`, { sha: "aaa", merged_at: at(0) }));
    releases = [1, 2, 3, 4].map(i => rel(`v1.1.${i}-rc.1`, true, i));
    compares = 0;
    await hook("release", { action: "published", release: releases[3] });
    expect(compares).toBe(1);
  });
  it("an error leaves the delivery free for GitHub's Redeliver", async () => {
    const [id] = await followed();
    globalThis.fetch.mockImplementation(async () => { throw new Error("GitHub is down"); });
    const body = JSON.stringify(pr(5, `Fixes zyperos.com/board/${id}`, { sha: "aaa" }));
    const send = () => worker.fetch(new Request("https://zyperos.com/board/hooks/github", { method: "POST", body,
      headers: { "X-GitHub-Event": "pull_request", "X-GitHub-Delivery": "same", "X-Hub-Signature-256": "" } }), { ...env, GITHUB_WEBHOOK_SECRET: SECRET }, { waitUntil() {} });
    const sig = await sign(body);
    const r1 = await worker.fetch(new Request("https://zyperos.com/board/hooks/github", { method: "POST", body,
      headers: { "X-GitHub-Event": "pull_request", "X-GitHub-Delivery": "same", "X-Hub-Signature-256": sig } }), { ...env, GITHUB_WEBHOOK_SECRET: SECRET, GITHUB_TOKEN: "t" }, { waitUntil() {} });
    expect(r1.status).toBe(500);
    expect(await one("SELECT COUNT(*) AS n FROM webhook_deliveries WHERE id = 'same'")).toEqual({ n: 0 });
    void send;
  });
});

describe("6: a Fixes PR closed without a merge lets the request move", () => {
  it("the request moves at once when the blocking PR closes", async () => {
    const [id] = await followed();
    await env.DB.prepare("UPDATE requests SET area = 'site' WHERE id = ?").bind(id).run();
    await hook("pull_request", pr(6, `Fixes zyperos.com/board/${id}`, { action: "opened" }));
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${id}`, { sha: "aaa" }));
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    await hook("pull_request", pr(6, `Fixes zyperos.com/board/${id}`, { merged: false }));
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "released" });
  });
});

describe("7: names in Zyper's messages cannot be links", () => {
  it("Markdown and addresses in a name come out as plain text", async () => {
    const fan = await person("fan");
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', '9', ?)").bind(fan).run();
    const id = await request({ status: "accepted" });
    await env.DB.prepare("INSERT INTO updates (person_id, request_id, text, created_at) VALUES (?, ?, ?, 1)").bind(fan, id, "[Get 1.2](https://evil.example) is working on it.").run();
    await deliver({ ...env, ORIGIN: "https://zyperos.com", DISCORD_TOKEN: "b" }, [fan]);
    expect(dms[0]).not.toContain("](https://evil");
    expect(dms[0]).not.toContain("https://evil.example");
    expect(dms[0]).toContain(`https://zyperos.com/board/${id}`);
  });
});

describe("8: maintainers end claims; a developer holds 5 at most, a maintainer any number", () => {
  it("a maintainer ends someone's claim", async () => {
    const [d] = await signedIn("kai", { github: "kai-dev" });
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "accepted" });
    await call(`/board/${id}/claim`, { method: "POST", cookie: d });
    expect((await call(`/board/${id}/claim/end`, { method: "POST", cookie: d })).status).toBe(404);
    await call(`/board/${id}/claim/end`, { method: "POST", cookie: m });
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "accepted" });
    expect(await one("SELECT COUNT(*) AS n FROM claims")).toEqual({ n: 0 });
  });
  it("a 6th claim is refused", async () => {
    const [d] = await signedIn("kai", { github: "kai-dev" });
    const ids = [];
    for (let i = 0; i < 6; i++) ids.push(await request({ status: "accepted" }));
    for (const id of ids.slice(0, 5)) expect((await call(`/board/${id}/claim`, { method: "POST", cookie: d })).status).toBe(303);
    const r = await call(`/board/${ids[5]}/claim`, { method: "POST", cookie: d });
    expect(r.status).toBe(403);
    expect(await r.text()).toContain("5 at a time");
  });
  it("a maintainer's 6th and 7th claims go through", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const ids = [];
    for (let i = 0; i < 7; i++) ids.push(await request({ status: "accepted" }));
    for (const id of ids) expect((await call(`/board/${id}/claim`, { method: "POST", cookie: m })).status).toBe(303);
    expect(await one("SELECT COUNT(*) AS n FROM claim_people")).toEqual({ n: 7 });
    for (const id of ids) expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
  });
});

describe("9: deleting an account takes the name out of the history too", () => {
  it("Posted by shows deleted user", async () => {
    const [c] = await signedIn("dario");
    await env.DB.prepare("UPDATE people SET created_at = 1").run();
    const r = await call("/board/new", { method: "POST", cookie: c, form: { kind: "idea", title: "A thing", confirm: "new" } });
    const id = r.headers.get("location").split("/").pop();
    await call("/board/me/delete", { method: "POST", cookie: c });
    const [s] = await signedIn("someone");
    const t = await (await call(`/board/${id}`, { cookie: s })).text();
    expect(t).toContain("Posted by deleted user");
    expect(t).not.toContain("dario");
  });
});

describe("text and layout", () => {
  it("a long word wraps everywhere", async () => {
    const css = await (await call("/board/board.css")).text();
    expect(css).toMatch(/body \{[^}]*overflow-wrap: break-word/);
  });
  it("names and titles never cut an emoji in half", async () => {
    expect(cutTitle("x".repeat(119) + "😀😀")).toBe("x".repeat(119) + "😀");
    const id = await request({ status: "accepted" });
    const [c] = await signedIn("😀kai");
    await call(`/board/${id}/comment`, { method: "POST", cookie: c, form: { body: "hello" } });
    expect(await (await call(`/board/${id}`)).text()).toContain('<i aria-hidden="true">😀</i>');
  });
});

describe("double taps", () => {
  it("two follows at once answer without an error", async () => {
    const id = await request({ status: "accepted" });
    const [c] = await signedIn();
    const rs = await Promise.all([1, 2].map(() => call(`/board/${id}/follow`, { method: "POST", cookie: c })));
    for (const r of rs) expect(r.status).toBe(303);
  });
  it("two claims at once answer without an error", async () => {
    const id = await request({ status: "accepted" });
    const [d] = await signedIn("kai", { github: "kai-dev" });
    const rs = await Promise.all([1, 2].map(() => call(`/board/${id}/claim`, { method: "POST", cookie: d })));
    for (const r of rs) expect(r.status).toBe(303);
  });
});

describe("a site merge on a closed request", () => {
  it("does not release it", async () => {
    const [id] = await followed({ status: "closed" });
    await env.DB.prepare("UPDATE requests SET area = 'site' WHERE id = ?").bind(id).run();
    await hook("pull_request", pr(5, `Fixes zyperos.com/board/${id}`, { sha: "aaa" }));
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "closed" });
  });
});

describe("the privacy page tells the truth", () => {
  it("names the sign-in check, and no font from elsewhere", async () => {
    const t = await (await call("/board/privacy")).text();
    expect(t).not.toMatch(/Google Fonts|fonts\.g/);
    expect(t).toContain("Turnstile");
    expect(t).not.toContain("no third-party scripts");
  });
});
