import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, sessionOf, mailbox } from "./helpers.js";
import { netOf } from "../src/auth/email.js";

let box, turnstile;
beforeEach(async () => {
  await wipe();
  box = mailbox();
  turnstile = true;
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url) => {
    if (String(url).includes("challenges.cloudflare.com/turnstile")) return Response.json({ success: turnstile });
    throw new Error("unexpected fetch " + url);
  });
});
afterEach(() => vi.restoreAllMocks());

let nonce = null;
const ask = async (email = "Dario@Example.com", ret = "/board/new") => {
  const r = await call("/board/signin/email", { method: "POST", form: { email, "cf-turnstile-response": "tok", return: ret }, envOver: { EMAIL: box } });
  const m = (r.headers.get("set-cookie") || "").match(/zb_e=[^;]+/);
  if (m) nonce = m[0];
  return r;
};
const open = path => call(path, { cookie: nonce });
const linkIn = m => m.text.match(/https:\/\/zyperos\.com(\/board\/signin\/email\/[\w-]+\?return=[^\s]*)/)[1];
const codeIn = m => m.text.match(/\b(\d{6})\b/)[1];

describe("asking for a link", () => {
  it("sends one email with a link and a 6-digit code", async () => {
    const r = await ask();
    expect(r.status).toBe(200);
    expect(await r.text()).toContain("Check your email");
    expect(box.sent).toHaveLength(1);
    const m = box.sent[0];
    expect(m.to).toBe("dario@example.com");
    expect(m.subject).toBe("Sign in to the ZyperOS Board");
    expect(m.from).toEqual({ email: "board@zyperos.com", name: "ZyperOS Board" });
    expect(linkIn(m)).toMatch(/^\/board\/signin\/email\//);
    expect(codeIn(m)).toMatch(/^\d{6}$/);
  });
  it("goes through Resend when its key is set; one that could not go says so, and can be asked for again at once", async () => {
    let status = 429; const sent = [], log = vi.spyOn(console, "error").mockImplementation(() => {});
    globalThis.fetch.mockImplementation(async (url, init) => {
      if (String(url).includes("turnstile")) return Response.json({ success: true });
      sent.push(JSON.parse(init.body)); return Response.json({ name: "daily_quota_exceeded", id: "e" }, { status });
    });
    const go = () => call("/board/signin/email", { method: "POST", form: { email: "dario@example.com", "cf-turnstile-response": "tok" }, envOver: { SEND_EMAIL: "", RESEND_KEY: "k", EMAIL: box } });
    let r = await go();
    expect(r.status).toBe(400);
    expect(await r.text()).toContain("The email could not be sent.");
    expect(log.mock.calls.flat().join(" ")).not.toContain("@");
    status = 200; r = await go();
    expect(await r.text()).toContain("Check your email");
    expect(sent).toHaveLength(2);
    expect(sent[1].html).toContain(">Sign in</a>");
    expect(box.sent).toHaveLength(0);
  });
  it("one place asks for a few a day, and keeps nobody else out of their own address", async () => {
    const from = (email, ip) => call("/board/signin/email", { method: "POST", form: { email, "cf-turnstile-response": "tok" }, headers: { "CF-Connecting-IP": ip }, envOver: { EMAIL: box } });
    const later = () => env.DB.prepare("UPDATE login_links SET created_at = created_at - 120000").run();
    for (let i = 0; i < 8; i++) { expect((await from("dario@example.com", "203.0.113.7")).status).toBe(200); await later(); }
    expect((await from("dario@example.com", "203.0.113.7")).status).toBe(400);
    expect((await from("dario@example.com", "203.0.113.8")).status).toBe(200);
    expect(box.sent).toHaveLength(9);
    // Kept as a hash, never the address itself
    expect(JSON.stringify((await env.DB.prepare("SELECT k FROM hits").all()).results)).not.toMatch(/203\.0|@/);
    // A home's whole IPv6 network is one place
    expect(netOf("2001:db8::a:b:c:d")).toBe(netOf("2001:db8:0:0:1:2:3:4"));
    expect(netOf("2001:db8:0:1::1")).not.toBe(netOf("2001:db8::1"));
  });
  it("leaves the updates their share of Resend's day, with one answer whether the address is known or not", async () => {
    for (let i = 0; i < 40; i++) await env.DB.prepare("INSERT INTO login_links (token_hash, code_hash, nonce_hash, email, expires_at, created_at) VALUES (?, 'c', 'n', ?, 0, ?)").bind("t" + i, `p${i}@example.com`, Date.now() - 3600000).run();
    await env.DB.prepare("INSERT INTO people (name, email, created_at) VALUES ('rui', 'rui@example.com', 1)").run();
    const go = async email => { const r = await call("/board/signin/email", { method: "POST", form: { email, "cf-turnstile-response": "tok" }, envOver: { SEND_EMAIL: "", RESEND_KEY: "k" } }); return [r.status, (await r.text()).replaceAll(email, "")]; };
    const known = await go("rui@example.com");
    expect(known[0]).toBe(400);
    expect(known[1]).toContain("The email could not be sent.");
    expect(await go("new@example.com")).toEqual(known);
  });
  it("sends nothing more within a minute, and says the same", async () => {
    await ask();
    const r = await ask();
    expect(await r.text()).toContain("Check your email");
    expect(box.sent).toHaveLength(1);
  });
  it("refuses when Turnstile says no", async () => {
    turnstile = false;
    const r = await ask();
    expect(r.status).toBe(400);
    expect(await r.text()).toContain("The human check did not finish. Send again.");
    expect(box.sent).toHaveLength(0);
  });
  it("refuses an address that is not one", async () => {
    const r = await ask("not-an-email");
    expect(r.status).toBe(400);
    expect(box.sent).toHaveLength(0);
  });
});

describe("the link", () => {
  it("signs a new person in and asks for a name, prefilled", async () => {
    await ask("dario.r+x@example.com");
    const r = await open(linkIn(box.sent[0]));
    expect(r.status).toBe(303);
    expect(r.headers.get("location")).toBe("/board/signin/name?return=%2Fboard%2Fnew");
    const s = sessionOf(r);
    expect(s).toBeTruthy();
    const page = await (await call("/board/signin/name?return=%2Fboard%2Fnew", { cookie: s })).text();
    expect(page).toContain('value="dariorx"');
    const done = await call("/board/signin/name", { method: "POST", cookie: s, form: { name: "  Dario  R ", return: "/board/new" } });
    expect(done.headers.get("location")).toBe("/board/new");
    const p = await env.DB.prepare("SELECT name, email FROM people").first();
    expect(p).toEqual({ name: "Dario R", email: "dario.r+x@example.com" });
  });
  it("signs a known person straight in", async () => {
    await ask();
    await open(linkIn(box.sent[0]));
    await env.DB.prepare("DELETE FROM login_links").run();
    await ask();
    const r = await open(linkIn(box.sent[1]));
    expect(r.headers.get("location")).toBe("/board/new");
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM people").first()).n).toBe(1);
  });
  it("works once", async () => {
    await ask();
    await open(linkIn(box.sent[0]));
    const r = await open(linkIn(box.sent[0]));
    expect(r.status).toBe(400);
    expect(await r.text()).toContain("This link was used. Ask for a new one.");
  });
  it("is too old after 15 minutes", async () => {
    await ask();
    await env.DB.prepare("UPDATE login_links SET expires_at = ?").bind(Date.now() - 1).run();
    const r = await open(linkIn(box.sent[0]));
    expect(await r.text()).toContain("This link is too old");
  });
  it("never sends anyone off the Board", async () => {
    await ask("a@example.com", "https://evil.example/");
    const r = await open(linkIn(box.sent[0]));
    expect(r.headers.get("location")).toMatch(/^\/board/);
  });
});

describe("the code, for a link opened on another device", () => {
  it("signs the waiting browser in once", async () => {
    await ask();
    const code = codeIn(box.sent[0]);
    const r = await call("/board/signin/code", { method: "POST", form: { email: "dario@example.com", code, return: "/board/new" } });
    expect(r.status).toBe(303);
    expect(sessionOf(r)).toBeTruthy();
    const again = await call("/board/signin/code", { method: "POST", form: { email: "dario@example.com", code, return: "/board/new" } });
    expect(again.status).toBe(400);
  });
  it("stops taking guesses after 5 wrong codes", async () => {
    await ask();
    const code = codeIn(box.sent[0]);
    const wrong = code === "000000" ? "111111" : "000000";
    for (let i = 0; i < 5; i++) await call("/board/signin/code", { method: "POST", form: { email: "dario@example.com", code: wrong } });
    const r = await call("/board/signin/code", { method: "POST", form: { email: "dario@example.com", code } });
    expect(r.status).toBe(400);
  });
  it("is drawn again from 2^32's last, partial million, so each code is as likely", async () => {
    // 4294000000 % 1000000 would give 000000, and 4294967295 would give 967295
    const draws = [4294000000, 4294967295, 1234567];
    const real = crypto.getRandomValues.bind(crypto);
    vi.spyOn(crypto, "getRandomValues").mockImplementation(a => {
      if (a instanceof Uint32Array && draws.length) { a[0] = draws.shift(); return a; }
      return real(a);
    });
    await ask();
    expect(draws).toEqual([]);
    expect(codeIn(box.sent[0])).toBe("234567");
  });
});

describe("hardening", () => {
  it("a link opened in another browser asks first, and a look does not use it up", async () => {
    await ask();
    const look = await call(linkIn(box.sent[0]));
    expect(look.status).toBe(200);
    expect(await look.text()).toContain("Sign in as dario@example.com?");
    expect(sessionOf(look)).toBeNull();
    const token = linkIn(box.sent[0]).match(/email\/([\w-]+)/)[1];
    const r = await call("/board/signin/email/" + token, { method: "POST", form: { return: "/board/new" } });
    expect(r.status).toBe(303);
    expect(sessionOf(r)).toBeTruthy();
  });
  it("a new link ends the older ones", async () => {
    await ask();
    await env.DB.prepare("UPDATE login_links SET created_at = created_at - 120000").run();
    await ask();
    const r = await open(linkIn(box.sent[0]));
    expect(r.status).toBe(400);
  });
  it("10 wrong codes in a day lock codes for that address, new links included", async () => {
    await ask();
    for (let i = 0; i < 5; i++) await call("/board/signin/code", { method: "POST", form: { email: "dario@example.com", code: "999999" } });
    await env.DB.prepare("UPDATE login_links SET created_at = created_at - 120000").run();
    await ask();
    for (let i = 0; i < 5; i++) await call("/board/signin/code", { method: "POST", form: { email: "dario@example.com", code: "999999" } });
    await env.DB.prepare("UPDATE login_links SET created_at = created_at - 120000").run();
    await ask();
    const r = await call("/board/signin/code", { method: "POST", form: { email: "dario@example.com", code: codeIn(box.sent[2]) } });
    expect(r.status).toBe(400);
  });
});
