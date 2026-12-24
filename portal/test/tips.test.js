// Tips: Stripe's webhook, the thank-you page that only the payer's browser
// opens, the site's list, the Discord role, and the owner's page.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call as raw, signedIn } from "./helpers.js";
import { sha256 } from "../src/auth/session.js";
import { putSetting } from "../src/db.js";
import { meter } from "./rows.js";

const SECRET = "whsec_test";
const E = { STRIPE_WEBHOOK_SECRET: SECRET, REPO: "tarikbc/ZyperOS", DISCORD_GUILD_ID: "G", DISCORD_TOKEN: "b" };
const call = (path, o = {}) => raw(path, { ...o, envOver: { ...E, ...o.envOver } });
const T = "/tips/thanks", ROLE = "/board/tips/role";
let given, taken, member;
beforeEach(async () => {
  await wipe(); given = []; taken = []; member = true;
  await putSetting(env.DB, "discord_treat", JSON.stringify("TREAT"));
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => {
    if (init.method === "PUT") { if (member === "down") return new Response(null, { status: 500 });
      if (!member) return Response.json({ code: 10007 }, { status: 404 });
      given.push(String(url)); return new Response(null, { status: 204 }); }
    if (init.method === "DELETE") { taken.push(String(url)); return new Response(null, { status: 204 }); }
    return Response.json({ roles: ["TREAT"] });
  });
});
afterEach(() => vi.restoreAllMocks());

const sign = async (body, t, secret = SECRET) => {
  const k = await crypto.subtle.importKey("raw", new TextEncoder().encode(secret), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  return [...new Uint8Array(await crypto.subtle.sign("HMAC", k, new TextEncoder().encode(`${t}.${body}`)))].map(b => b.toString(16).padStart(2, "0")).join("");
};
async function stripe(type, object, { secret, age = 0, header } = {}) {
  const body = JSON.stringify({ type, data: { object } }), t = Math.floor(Date.now() / 1000) - age;
  return call("/board/hooks/stripe", { method: "POST", body, headers: { Origin: "https://stripe.example", "Stripe-Signature": header ?? `t=${t},v1=${await sign(body, t, secret)}` } });
}
const session = (o = {}) => ({ id: "cs_1", mode: "payment", payment_status: "paid", payment_intent: "pi_1", amount_total: 1000, currency: "usd", metadata: { project: "zyperos-tip" }, ...o });
const paid = (o, how) => stripe("checkout.session.completed", session(o), how);
const rows = async () => (await env.DB.prepare("SELECT * FROM tips ORDER BY id").all()).results;
// A browser that opened Stripe from the tip page: its cookie and what went with the payment
async function browser() {
  const r = await call("/board/tips/start", { method: "POST" });
  const [set, ask] = r.headers.getSetCookie();
  return { set, ask, cookie: set.split(";")[0], ref: (await r.json()).ref };
}
const discordPerson = async (name = "sami") => { const [c, id] = await signedIn(name); await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', ?, ?)").bind("D" + id, id).run(); return [c, id]; };
const show = (n, o = {}) => env.DB.prepare("INSERT INTO tips (amount, currency, paid_at, name, words, state, day_known) VALUES (?, ?, ?, ?, ?, ?, ?)").bind(o.amount || 500, o.currency || "usd", Date.UTC(2026, 11, n), o.name || "P" + n, o.words || null, o.state || "shown", o.day ?? 1).run();

describe("Stripe's webhook", () => {
  it("keeps a paid tip, once, with no name or email", async () => {
    const o = { customer_details: { name: "Real Name", email: "a@b.c" } };
    expect((await paid(o)).status).toBe(200);
    await paid(o);
    const r = await rows();
    expect(r).toHaveLength(1);
    expect(r[0]).toMatchObject({ amount: 1000, currency: "usd", monthly: 0, state: "private", name: null });
    expect(JSON.stringify(r)).not.toMatch(/Real Name|a@b\.c/);
  });
  it("refuses a wrong, old or missing signature, and everything with no secret set", async () => {
    expect((await paid({}, { secret: "other" })).status).toBe(401);
    expect((await paid({}, { age: 900 })).status).toBe(401);
    expect((await paid({}, { header: "" })).status).toBe(401);
    expect((await call("/board/hooks/stripe", { method: "POST", body: "{}", envOver: { STRIPE_WEBHOOK_SECRET: "" } })).status).toBe(401);
    expect(await rows()).toHaveLength(0);
  });
  it("passes over the account's other payments, and one not paid yet", async () => {
    await paid({ metadata: {} });
    await paid({ metadata: { project: "another" } });
    await paid({ payment_status: "unpaid" });
    expect(await rows()).toHaveLength(0);
    // Pix, paid a moment later
    await stripe("checkout.session.async_payment_succeeded", session({ currency: "brl" }));
    expect((await rows())[0].currency).toBe("brl");
  });
  it("knows a monthly tip, and takes a refunded or disputed one off the list", async () => {
    await paid({ mode: "subscription", payment_intent: null });
    expect((await rows())[0].monthly).toBe(1);
    for (let n = 1; n <= 5; n++) await show(n);
    await env.DB.prepare("UPDATE tips SET payment_id = 'pi_' || name WHERE name IS NOT NULL").run();
    await stripe("charge.refunded", { payment_intent: "pi_P5", refunded: false });
    expect((await (await call("/board/tips/latest.json")).json()).tips).toHaveLength(5);
    await stripe("charge.refunded", { payment_intent: "pi_P5", refunded: true });
    expect((await (await call("/board/tips/latest.json")).json()).tips.map(t => t.name)).toEqual(["P4", "P3", "P2", "P1"]);
    await stripe("charge.dispute.created", { object: "dispute", payment_intent: "pi_P4" });
    expect((await (await call("/board/tips/latest.json")).json()).tips).toEqual([]);
  });
});

describe("a monthly tip's later months", () => {
  const DAY = 86400000, first = o => paid({ id: "cs_m", mode: "subscription", payment_intent: null, customer: "cus_1", subscription: "sub_1", ...o });
  const invoice = (o = {}) => stripe("invoice.paid", { id: "in_2", billing_reason: "subscription_cycle", amount_paid: 1000, currency: "usd", customer: "cus_1", parent: { type: "subscription_details", subscription_details: { subscription: "sub_1" } }, ...o });
  const months = async () => (await env.DB.prepare("SELECT * FROM tip_months ORDER BY paid_at").all()).results;
  const refund = (o = {}) => stripe("charge.refunded", { object: "charge", payment_intent: "pi_x", customer: "cus_1", amount: 1000, currency: "usd", refunded: true, created: Math.floor(Date.now() / 1000), ...o });
  it("are kept once each, and are not one more tip", async () => {
    await first();
    // The first month's invoice is the checkout's own payment
    await invoice({ id: "in_1", billing_reason: "subscription_create" });
    await invoice(); await invoice();
    await invoice({ id: "in_0", amount_paid: 0 });
    expect(await months()).toMatchObject([{ invoice_id: "in_2", tip_id: (await rows())[0].id, amount: 1000, currency: "usd", refunded_at: null }]);
    expect(await rows()).toHaveLength(1);
  });
  it("are known by the subscription, and nothing else that the account sells is", async () => {
    await first();
    await paid({ id: "cs_o", customer: "cus_2" });
    await invoice({ id: "in_a", parent: { subscription_details: { subscription: "sub_shop" } } });
    await invoice({ id: "in_b", customer: "cus_2", parent: { subscription_details: { subscription: "sub_2" } } });
    await invoice({ id: "in_c", customer: null, parent: null });
    expect(await months()).toEqual([]);
    // An older API version says the subscription at the top
    await invoice({ id: "in_d", parent: undefined, subscription: "sub_1" });
    expect(await months()).toHaveLength(1);
    // A tip from before the subscription was kept is known by its customer
    await env.DB.prepare("UPDATE tips SET subscription_id = NULL").run();
    await invoice({ id: "in_e" });
    expect(await months()).toHaveLength(2);
  });
  it("one refunded month leaves the others and the tip", async () => {
    await first();
    for (const id of ["in_2", "in_3"]) await invoice({ id });
    const t0 = Date.now() - 60 * DAY;
    await env.DB.batch([env.DB.prepare("UPDATE tips SET paid_at = ?").bind(t0), env.DB.prepare("UPDATE tip_months SET paid_at = ? WHERE invoice_id = 'in_2'").bind(t0 + 30 * DAY)]);
    const second = { created: Math.floor((t0 + 30 * DAY) / 1000) - 5 };
    await refund({ ...second, amount: 500 }); await refund({ ...second, customer: "cus_9" }); await refund({ ...second, refunded: false });
    expect((await months()).map(m => !!m.refunded_at)).toEqual([false, false]);
    await refund(second); await refund(second);
    expect((await months()).map(m => !!m.refunded_at)).toEqual([true, false]);
    expect((await rows())[0].refunded_at).toBeNull();
    // A month that Stripe never told of is no other month
    await refund({ created: Math.floor((t0 - 30 * DAY) / 1000) });
    expect((await rows())[0].refunded_at).toBeNull();
    await refund({ created: Math.floor(t0 / 1000) });
    expect((await rows())[0].refunded_at).toBeGreaterThan(0);
    expect((await months()).map(m => !!m.refunded_at)).toEqual([true, false]);
  });
  it("a refund goes to the payment that the invoice named, and to no one-time tip of that person", async () => {
    await first();
    await paid({ id: "cs_o", customer: "cus_1" });
    await paid({ id: "cs_n", mode: "subscription", payment_intent: null, customer: null });
    await invoice({ payment_intent: "pi_2" });
    await refund({ payment_intent: "pi_2" });
    expect((await months())[0].refunded_at).toBeGreaterThan(0);
    expect((await rows()).map(r => !!r.refunded_at)).toEqual([false, false, false]);
    await refund({ payment_intent: "pi_first" });
    await refund({ payment_intent: null, customer: null });
    await stripe("charge.dispute.created", { object: "dispute", payment_intent: "pi_unknown", amount: 1000, currency: "usd" });
    expect((await rows()).map(r => !!r.refunded_at)).toEqual([true, false, false]);
  });
});

describe("the thank-you page is the payer's alone", () => {
  it("puts the secret in a cookie no script reads, and sends out only its fingerprint", async () => {
    const b = await browser();
    expect(b.set).toMatch(/^zb_tip=[\w-]{43}; Path=\/; HttpOnly; Secure; SameSite=Lax; Max-Age=172800$/);
    expect(b.ref).toBe(await sha256(b.cookie.slice(7)));
    expect((await call("/board/tips/start", { method: "POST", headers: { Origin: "https://evil.example" } })).status).toBe(403);
  });
  it("keeps a browser's secret when it opens Stripe again", async () => {
    const b = await browser(), again = await call("/board/tips/start", { method: "POST", cookie: b.cookie });
    expect((await again.json()).ref).toBe(b.ref);
    expect(again.headers.get("set-cookie")).toContain(b.cookie);
  });
  it("shows the form in the browser that paid, and nothing in any other", async () => {
    const b = await browser(), other = await browser();
    await paid({ client_reference_id: b.ref });
    const mine = await call(T, { cookie: b.cookie }), t = await mine.text();
    expect(t).toContain("$10");
    expect(t).toContain('name="role"');
    expect(mine.headers.get("cache-control")).toBe("no-store");
    expect(mine.headers.get("x-robots-tag")).toContain("noindex");
    // The same address elsewhere: no cookie, another tip's cookie, the
    // fingerprint in place of the secret, Stripe's own ids in the address
    for (const [path, cookie] of [[T, undefined], [T, other.cookie], [T, "zb_tip=" + b.ref], [T, "zb_tip=" + b.ref.slice(0, 43)], [T + "?s=cs_1&ref=" + b.ref, undefined]]) {
      const x = await (await call(path, { cookie })).text();
      expect(x).not.toContain("$10");
      expect(x).not.toContain('name="role"');
    }
  });
  it("takes no answer and gives no role to a browser that did not pay", async () => {
    const b = await browser(), other = await browser(), [c] = await discordPerson();
    await paid({ client_reference_id: b.ref });
    for (const cookie of [c, `${c}; ${other.cookie}`]) {
      await call(T, { method: "POST", form: { how: "name", name: "Thief", role: "1" }, cookie });
      expect((await call(ROLE, { cookie })).headers.get("location")).toBe(T);
    }
    expect((await rows())[0]).toMatchObject({ answered_at: null, name: null, person_id: null });
    expect(given).toEqual([]);
  });
  it("is answered once, and closes after two days and at a refund", async () => {
    const b = await browser();
    await paid({ client_reference_id: b.ref });
    await call(T, { method: "POST", form: { how: "name", name: "Ana" }, cookie: b.cookie });
    await call(T, { method: "POST", form: { how: "name", name: "Bob", role: "1" }, cookie: b.cookie });
    expect((await rows())[0]).toMatchObject({ name: "Ana", state: "asked", want_role: 0 });
    const r = await call(T, { cookie: b.cookie });
    expect(r.headers.get("set-cookie")).toContain("zb_tip=; Path=/; HttpOnly; Secure; SameSite=Lax; Max-Age=0");
    await env.DB.prepare("UPDATE tips SET answered_at = NULL, paid_at = paid_at - 172800001").run();
    expect(await (await call(T, { cookie: b.cookie })).text()).not.toContain("<form class=\"tipform\"");
    await env.DB.prepare("UPDATE tips SET paid_at = paid_at + 172800001, refunded_at = 1").run();
    expect(await (await call(T, { cookie: b.cookie })).text()).not.toContain("<form class=\"tipform\"");
  });
  it("has an address of its own, without the Board's bar, and comes back to it after a language pick", async () => {
    const x = await (await call(T)).text();
    expect(x).not.toContain('class="bbar"');
    expect(x).not.toContain('data-site-link="Board" aria-current');
    expect(await (await call("/board")).text()).toContain('data-site-link="Board" aria-current');
    expect(x).toContain(`name="return" value="${T}"`);
    const l = await call("/board/lang", { method: "POST", form: { l: "fr", return: T } });
    expect(l.headers.get("location")).toBe(T);
    for (const bad of ["/tips/thanks/../../x", "/tips/thanksx", "/tips//evil.example", "//evil.example"])
      expect((await call("/board/lang", { method: "POST", form: { l: "fr", return: bad } })).headers.get("location")).toBe("/board");
  });
  it("waits for Stripe's message, then stops asking", async () => {
    const b = await browser();
    expect((await call(T, { cookie: b.cookie })).headers.get("refresh")).toBe(`2; url=${T}?n=1`);
    expect((await call(T + "?n=8", { cookie: b.cookie })).headers.get("refresh")).toBeNull();
  });
  it("asks how to show it: none picked before, and nothing is kept without a pick", async () => {
    const b = await browser();
    await paid({ client_reference_id: b.ref });
    const first = await (await call(T, { cookie: b.cookie })).text();
    expect([...first.matchAll(/<input type="radio"[^>]*name="how" value="(\w+)" required(>| checked>)/g)].map(m => [m[1], m[2]])).toEqual([["name", ">"], ["anonymous", ">"], ["private", ">"]]);
    // The old form's answer, from a page opened before this one, is no pick
    for (const form of [{}, { name: "Ana", show: "1" }, { how: "other" }]) {
      const t = await (await call(T, { method: "POST", form, cookie: b.cookie })).text();
      expect(t).toContain("Choose one of the three.");
      if (form.name) expect(t).toContain('value="Ana"');
    }
    expect((await rows())[0]).toMatchObject({ answered_at: null, state: "private", name: null });
  });
  it("never drops a typed name without a word: the same answer twice is meant", async () => {
    for (const how of ["private", "anonymous"]) {
      const b = await browser(), id = "cs_" + how;
      await paid({ id, client_reference_id: b.ref });
      const row = async () => (await rows()).find(r => r.session_id === id);
      const t = await (await call(T, { method: "POST", form: { how, name: "Ana <b>", role: "1" }, cookie: b.cookie })).text();
      expect(t).toContain("You wrote &quot;Ana &lt;b&gt;&quot;.");
      expect(t).toContain(`name="sure" value="${how}"`);
      expect(t).toMatch(new RegExp(`value="${how}" required checked>`));
      expect((await row()).answered_at).toBeNull();
      // Another answer than the one asked about is asked about again
      await call(T, { method: "POST", form: { how, name: "Ana", sure: how === "private" ? "anonymous" : "private" }, cookie: b.cookie });
      expect((await row()).answered_at).toBeNull();
      await call(T, { method: "POST", form: { how, name: "Ana", words: "Hi", sure: how }, cookie: b.cookie });
      expect(await row()).toMatchObject({ name: null, words: null, state: how === "private" ? "private" : "shown", anonymous: how === "private" ? 0 : 1 });
    }
  });
  it("keeps when the form first opened in the browser that paid, once", async () => {
    const b = await browser(), other = await browser(), seen = async () => (await rows())[0].seen_at;
    await paid({ client_reference_id: b.ref });
    await call(T); await call(T, { cookie: other.cookie });
    await call("/board/tips/ask.json", { cookie: b.cookie });
    expect(await seen()).toBeNull();
    await call(T, { cookie: b.cookie });
    const at = await seen();
    expect(at).toBeGreaterThan(0);
    await env.DB.prepare("UPDATE tips SET seen_at = 5").run();
    await call(T, { cookie: b.cookie });
    expect(await seen()).toBe(5);
  });
});

it("asks for a name when there is none to show, and keeps what was typed", async () => {
  const b = await browser();
  await paid({ client_reference_id: b.ref });
  const t = await (await call(T, { method: "POST", form: { how: "name", name: " ", words: 'Hi "you" <b>', role: "1" }, cookie: b.cookie })).text();
  expect(t).toContain("Write a name, or choose Anonymous.");
  expect(t).toContain('value="Hi &quot;you&quot; &lt;b&gt;"');
  expect(t).toMatch(/value="name" required checked>[^]*id="tr"[^>]* checked>/);
  expect((await rows())[0].answered_at).toBeNull();
});

describe("the role", () => {
  const ask = async () => { const b = await browser(); await paid({ client_reference_id: b.ref }); await call(T, { method: "POST", form: { how: "private", role: "1" }, cookie: b.cookie }); return b; };
  it("asks for Discord first, then gives the role to one account only", async () => {
    const b = await ask();
    expect((await call(ROLE, { cookie: b.cookie })).headers.get("location")).toBe("/board/signin/discord?return=%2Fboard%2Ftips%2Frole");
    const [c, id] = await discordPerson(), [c2] = await discordPerson("second");
    expect(await (await call(ROLE, { cookie: `${c}; ${b.cookie}` })).text()).toContain("Treat Giver");
    expect(given).toEqual([`https://discord.com/api/v10/guilds/G/members/D${id}/roles/TREAT`]);
    expect((await call(ROLE, { cookie: `${c2}; ${b.cookie}` })).headers.get("location")).toBe(T);
    expect(given).toHaveLength(1);
  });
  it("links Discord to someone signed in another way", async () => {
    const b = await ask(), [c] = await signedIn("gh", { github: "gh" });
    expect((await call(ROLE, { cookie: `${c}; ${b.cookie}` })).headers.get("location")).toContain("&link=1");
  });
  it("can be tried again after joining the server", async () => {
    const b = await ask(), [c] = await discordPerson();
    member = false;
    expect(await (await call(ROLE, { cookie: `${c}; ${b.cookie}` })).text()).toContain("Join our Discord");
    expect((await rows())[0].person_id).toBeNull();
    member = true;
    await call(ROLE, { cookie: `${c}; ${b.cookie}` });
    expect(given).toHaveLength(1);
  });
});

describe("the role is made by the owner, and offered from then on", () => {
  it("makes that one role and no rank, once", async () => {
    await env.DB.prepare("DELETE FROM settings WHERE key = 'discord_treat'").run();
    const b = await browser(); await paid({ client_reference_id: b.ref });
    expect(await (await call(T, { cookie: b.cookie })).text()).not.toContain('name="role"');
    let made = [];
    globalThis.fetch.mockImplementation(async (url, init = {}) => {
      if (init.method === "POST") { const r = { id: "NEW", ...JSON.parse(init.body) }; made.push(r); return Response.json(r); }
      return Response.json([{ id: "G", name: "@everyone" }, ...made]);
    });
    const [other] = await signedIn("dev", { github: "dev", maint: true }), [owner] = await signedIn("tarikbc", { github: "tarikbc", maint: true });
    expect((await call("/board/inbox/tips/role", { method: "POST", cookie: other })).status).toBe(404);
    expect(made).toEqual([]);
    expect(await (await call("/board/inbox/tips", { cookie: owner })).text()).toContain("Make the role");
    for (let i = 0; i < 2; i++) await call("/board/inbox/tips/role", { method: "POST", cookie: owner });
    expect(made.map(r => [r.name, r.permissions])).toEqual([["Treat Giver", "0"]]);
    expect(await env.DB.prepare("SELECT 1 FROM settings WHERE key = 'discord_roles'").first()).toBeNull();
    expect(await (await call(T, { cookie: b.cookie })).text()).toContain('name="role"');
  });
});

describe("the role's edges", () => {
  const ask = async () => { const b = await browser(); await paid({ client_reference_id: b.ref }); await call(T, { method: "POST", form: { how: "private", role: "1" }, cookie: b.cookie }); return b; };
  it("keeps the claim when Discord does not answer, so no second account takes it", async () => {
    const b = await ask(), [c, id] = await discordPerson(), [c2] = await discordPerson("second");
    member = "down";
    expect(await (await call(ROLE, { cookie: `${c}; ${b.cookie}` })).text()).toContain("Discord did not answer");
    expect((await rows())[0]).toMatchObject({ person_id: id, granted_at: null });
    member = true;
    expect((await call(ROLE, { cookie: `${c2}; ${b.cookie}` })).headers.get("location")).toBe(T);
    expect(given).toEqual([]);
    await call(ROLE, { cookie: `${c}; ${b.cookie}` });
    expect(given).toHaveLength(1);
    // Given once: opening the page again asks Discord nothing, whatever it says now
    member = false;
    expect(await (await call(ROLE, { cookie: `${c}; ${b.cookie}` })).text()).toContain("Treat Giver");
    expect((await rows())[0].person_id).toBe(id);
  });
  it("gives a blocked account nothing", async () => {
    const b = await ask(), [c, id] = await discordPerson();
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(id).run();
    await call(ROLE, { cookie: `${c}; ${b.cookie}` });
    expect(given).toEqual([]);
    expect((await rows())[0].person_id).toBeNull();
  });
});

describe("the site's list", () => {
  it("appears at four, newest first, ten at most, and never with a private one", async () => {
    const get = async () => (await (await call("/board/tips/latest.json")).json()).tips;
    for (let n = 1; n <= 3; n++) await show(n);
    await show(20, { state: "asked", name: "Not yet" });
    await show(21, { state: "private", name: "Never" });
    expect(await get()).toEqual([]);
    await show(5, { currency: "brl", amount: 5000, words: "Valeu!", day: 0 });
    expect((await get())[0]).toEqual({ name: "P5", anonymous: false, words: "Valeu!", amount: 50, currency: "BRL", monthly: false, day: null });
    for (let n = 6; n <= 14; n++) await show(n);
    const l = await get();
    expect(l).toHaveLength(10);
    expect(l[0]).toMatchObject({ name: "P14", day: "2026-12-14" });
  });
  it("says of a tip its day and never its time, named or anonymous", async () => {
    const t = Date.parse("2026-12-20T01:07:42.123Z");
    for (let n = 1; n <= 4; n++) await show(n);
    await env.DB.prepare("UPDATE tips SET paid_at = ?, session_id = 'cs_' || id, answered_at = ?, seen_at = ?").bind(t, t, t).run();
    await env.DB.prepare("UPDATE tips SET anonymous = 1, name = NULL WHERE name = 'P4'").run();
    const said = await (await call("/board/tips/latest.json")).text(), l = JSON.parse(said).tips;
    expect(l.map(x => x.anonymous)).toEqual([false, false, false, true]);
    for (const x of l) expect(Object.keys(x)).toEqual(["name", "anonymous", "words", "amount", "currency", "monthly", "day"]);
    expect(l.map(x => x.day)).toEqual(Array(4).fill("2026-12-20"));
    // No clock, and no number of milliseconds or seconds
    expect(said).not.toMatch(/\d:\d|T\d\d|\d{9}/);
  });
});

describe("anonymous tips and the count", () => {
  const get = async () => (await call("/board/tips/latest.json")).json();
  const anon = async (id, how = "anonymous") => { const b = await browser(); await paid({ id, client_reference_id: b.ref }); await call(T, { method: "POST", form: { how }, cookie: b.cookie }); return b; };
  it("shows an anonymous tip at once, the names first and three of the others at most", async () => {
    for (let n = 1; n <= 3; n++) await show(n);
    const b = await anon("cs_a");
    expect(await (await call(T, { cookie: b.cookie })).text()).toContain("Your tip shows on the page as Anonymous.");
    const l = (await get()).tips;
    expect(l.map(t => t.name)).toEqual(["P3", "P2", "P1", null]);
    expect(l[3]).toMatchObject({ anonymous: true, words: "", amount: 10, currency: "USD" });
    for (let i = 0; i < 4; i++) await anon("cs_b" + i);
    expect((await get()).tips.map(t => t.anonymous)).toEqual([false, false, false, true, true, true]);
  });
  it("never calls a private tip Anonymous", async () => {
    for (let n = 1; n <= 4; n++) await show(n);
    await anon("cs_p", "private");
    await paid({ id: "cs_never" });
    expect((await get()).tips.some(t => t.anonymous)).toBe(false);
  });
  it("counts every tip but the refunded, private ones too, and says it from ten on", async () => {
    for (let n = 1; n <= 5; n++) await show(n);
    for (let n = 1; n <= 4; n++) await show(n, { state: "private", name: null });
    expect((await get()).count).toBeNull();
    await paid({ id: "cs_10", payment_intent: "pi_10" });
    expect((await get()).count).toBe(10);
    await stripe("charge.refunded", { payment_intent: "pi_10", refunded: true });
    expect((await get()).count).toBeNull();
  });
});

describe("the note on the site", () => {
  const ask = b => call("/board/tips/ask.json", { cookie: b.cookie }), gone = "zb_tip_ask=; Path=/; Secure; SameSite=Lax; Max-Age=0";
  it("goes by a cookie that says nothing else, and only a paid tip with no answer asks", async () => {
    const b = await browser(), other = await browser();
    expect(b.ask).toBe("zb_tip_ask=1; Path=/; Secure; SameSite=Lax; Max-Age=172800");
    let r = await ask(b);
    expect(await r.json()).toEqual({ ask: false });
    expect(r.headers.getSetCookie()).toEqual([]);
    await paid({ client_reference_id: b.ref });
    r = await ask(b);
    expect(await r.json()).toEqual({ ask: true });
    expect(r.headers.get("cache-control")).toBe("no-store");
    expect(await (await ask(other)).json()).toEqual({ ask: false });
    r = await call("/board/tips/ask.json");
    expect(await r.json()).toEqual({ ask: false });
    expect(r.headers.getSetCookie()).toEqual([gone]);
  });
  it("ends with the answer, and keeps the secret for the role", async () => {
    const b = await browser();
    await paid({ client_reference_id: b.ref });
    await call(T, { method: "POST", form: { how: "private", role: "1" }, cookie: b.cookie });
    let r = await ask(b);
    expect(await r.json()).toEqual({ ask: false });
    expect(r.headers.getSetCookie()).toEqual([gone]);
    expect((await call(T, { cookie: b.cookie })).headers.getSetCookie()).toEqual([gone]);
  });
});

describe("the site's list, kept for a minute", () => {
  const envOver = { PAGE_CACHE_SECONDS: "60" }, get = () => call("/board/tips/latest.json", { envOver });
  it("answers the next visitor with no database, and drops the copy when I hide or add one", async () => {
    await caches.default.delete(new Request(`${env.ORIGIN || "https://zyperos.com"}/board/tips/latest.json`));
    for (let n = 1; n <= 5; n++) await show(n);
    const a = await get();
    expect(a.headers.get("x-board-cache")).toBe(null);
    expect((await a.json()).tips).toHaveLength(5);
    await show(6);
    const b = await get();
    expect(b.headers.get("x-board-cache")).toBe("hit");
    expect(b.headers.get("cache-control")).toBe("public, max-age=60");
    expect((await b.json()).tips).toHaveLength(5);
    const [me] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await call(`/board/inbox/tips/${(await rows())[0].id}`, { method: "POST", form: { to: "hidden" }, cookie: me, envOver });
    expect((await (await get()).json()).tips.map(t => t.name)).toEqual(["P6", "P5", "P4", "P3", "P2"]);
    await call("/board/inbox/tips", { method: "POST", form: { name: "New", amount: "5", currency: "USD", day: "2026-12-20", agreed: "1" }, cookie: me, envOver });
    expect((await (await get()).json()).tips[0].name).toBe("New");
  });
  it("a deleted account's name leaves the kept list at once", async () => {
    await caches.default.delete(new Request(`${env.ORIGIN || "https://zyperos.com"}/board/tips/latest.json`));
    for (let n = 1; n <= 5; n++) await show(n);
    const [c, id] = await signedIn("sami");
    await env.DB.prepare("UPDATE tips SET person_id = ? WHERE name = 'P5'").bind(id?.id ?? id).run();
    expect((await (await get()).json()).tips.map(t => t.name)).toContain("P5");
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM tips WHERE person_id IS NOT NULL").first()).n).toBe(1);
    await call("/board/me/delete", { method: "POST", cookie: c, envOver });
    expect((await (await get()).json()).tips.map(t => t.name)).toEqual(["P4", "P3", "P2", "P1"]);
  });
});

describe("the owner's page", () => {
  it("counts the tips whose page opened and was answered, and says where nobody knows", async () => {
    const [me] = await signedIn("tarik", { github: "tarikbc", maint: true }), read = async () => (await call("/board/inbox/tips", { cookie: me })).text();
    await show(1);
    expect(await read()).toContain("No tip came through Stripe yet.");
    await paid({ id: "cs_old" });
    await env.DB.prepare("UPDATE tips SET seen_at = 0").run();
    const a = await browser(), b = await browser();
    await paid({ id: "cs_a", client_reference_id: a.ref }); await paid({ id: "cs_b", client_reference_id: b.ref }); await paid({ id: "cs_c" });
    await call(T, { cookie: a.cookie }); await call(T, { cookie: b.cookie });
    await call(T, { method: "POST", form: { how: "anonymous" }, cookie: a.cookie });
    const t = await read();
    expect(t).toContain("<span>Opened it</span><b>2 of 4</b>");
    expect(t).toContain("<span>Answered it</span><b>1 of 4</b>");
    expect(t).toContain("For 1 of them nobody knows");
    expect(t).toContain("1 came without this site&#39;s cookie");
    expect(t).toContain("<b>Anonymous</b>");
  });
  it("has a place in the bar on every page, for the owner alone, with the names that wait", async () => {
    const [me] = await signedIn("tarik", { github: "tarikbc", maint: true }), [maint] = await signedIn("m", { github: "other", maint: true });
    const read = async (cookie, path = "/board/control-room") => { const r = await call(path, { cookie }); expect(r.status).toBe(200); return r.text(); };
    for (const at of ["/board/control-room", "/board", "/board/inbox", "/board/me"]) expect(await read(me, at), at).toContain('<a class="pill" href="/board/inbox/tips">Tips</a></div>');
    await show(1, { state: "asked", name: "Ana" });
    const room = await read(me);
    expect(room).toContain('<a class="pill" href="/board/inbox/tips">Tips <b>1</b></a>');
    // Not in the page as well, and not in To review's count as well
    expect(room.split("/board/inbox/tips")).toHaveLength(2);
    expect(room).toContain('<a class="pill" href="/board/inbox">To review</a>');
    for (const at of ["/board/control-room", "/board"]) expect(await read(maint, at)).not.toContain("/board/inbox/tips");
  });
  it("is his alone: not another maintainer's, not a visitor's", async () => {
    await show(1, { state: "asked", name: "Ana" });
    const [me] = await signedIn("tarik", { github: "tarikbc", maint: true }), [maint] = await signedIn("m", { github: "other", maint: true }), [fake] = await signedIn("x", { github: "tarikbc2" });
    const id = (await rows())[0].id;
    for (const cookie of [undefined, maint, fake]) {
      expect((await call("/board/inbox/tips", { cookie })).status).toBe(404);
      expect((await call(`/board/inbox/tips/${id}`, { method: "POST", form: { to: "shown" }, cookie })).status).toBe(404);
      expect((await call("/board/inbox/tips", { method: "POST", form: { name: "x", amount: "5", currency: "USD", agreed: "1" }, cookie })).status).toBe(404);
    }
    expect(await (await call("/board/inbox/tips", { cookie: me })).text()).toContain("Ana");
    await call(`/board/inbox/tips/${id}`, { method: "POST", form: { to: "shown" }, cookie: me });
    expect((await rows())[0].state).toBe("shown");
  });
  it("never lets a private tip show on the site, and writes names as text", async () => {
    await show(1, { state: "private", name: null });
    const [me] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await call(`/board/inbox/tips/${(await rows())[0].id}`, { method: "POST", form: { to: "shown" }, cookie: me });
    expect((await rows())[0].state).toBe("private");
    await call("/board/inbox/tips", { method: "POST", form: { name: "<img src=x>\u202e", amount: "20", currency: "BRL", agreed: "1" }, cookie: me });
    expect((await rows())[1]).toMatchObject({ name: "<img src=x>", amount: 2000, currency: "brl", day_known: 0 });
    expect(await (await call("/board/inbox/tips", { cookie: me })).text()).not.toContain("<img src=x>");
  });
});

describe("the owner's page, as a dashboard", () => {
  const DAY = 86400000, NOW = Date.UTC(2026, 11, 23, 16);
  const add = (o = {}) => env.DB.prepare("INSERT INTO tips (id, amount, currency, monthly, paid_at, day_known, name, state, refunded_at, session_id, customer_id) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)")
    .bind(o.id ?? null, o.amount ?? 500, o.currency || "usd", o.monthly || 0, o.at ?? NOW - DAY, o.day ?? 1, o.name ?? null, o.state || "private", o.refunded || null, o.session || null, o.customer || null).run();
  const month = (invoice, tip, at, o = {}) => env.DB.prepare("INSERT INTO tip_months (invoice_id, tip_id, amount, currency, paid_at, refunded_at) VALUES (?, ?, ?, ?, ?, ?)").bind(invoice, tip, o.amount ?? 1000, "usd", at, o.refunded || null).run();
  const read = async (q = "") => { const [me] = await signedIn("tarik", { github: "tarikbc", maint: true }), r = await call("/board/inbox/tips" + q, { cookie: me }); expect(r.status).toBe(200); return { r, t: await r.text() }; };
  // The big figures of a cell of the strip
  const cell = (t, title) => { const c = t.split(`<h2>${title}</h2>`)[1].split("</div>")[0]; return [...c.matchAll(/<b>([^<]*)/g)].map(m => m[1].trim()); };
  beforeEach(() => { vi.spyOn(Date, "now").mockReturnValue(NOW); });

  it("shows a private tip to the owner, and never on the site", async () => {
    for (let n = 1; n <= 4; n++) await add({ name: "P" + n, state: "shown" });
    await add({ amount: 7700, session: "cs_p" });
    const { r, t } = await read();
    expect(t).toMatch(/<b>Private<\/b><small>Did not answer the thank-you page\.<\/small>[^]*?<b>\$77<\/b>/);
    expect(cell(t, "All money in")).toEqual(["$97"]);
    expect(r.headers.get("cache-control")).toBe("no-store");
    expect(r.headers.get("x-robots-tag")).toContain("noindex");
    const site = await (await call("/board/tips/latest.json")).text();
    expect(JSON.parse(site).tips).toHaveLength(4);
    expect(site).not.toContain("77");
  });
  it("is nobody else's: a maintainer, a player and a visitor get the page that is not there", async () => {
    await add({ amount: 7700 });
    const [maint] = await signedIn("m", { github: "other", maint: true }), [player] = await signedIn("p");
    for (const cookie of [undefined, player, maint]) for (const q of ["", "?by=months", "?all=1"]) {
      const r = await call("/board/inbox/tips" + q, { cookie });
      expect(r.status).toBe(404);
      expect(await r.text()).not.toContain("$77");
    }
  });
  it("adds no currency to another, and gives each its own graph", async () => {
    await add({ amount: 2000, currency: "brl" }); await add({ amount: 550, currency: "brl" }); await add({ amount: 1250 }); await add({ amount: 3000, currency: "jpy" });
    const { t } = await read();
    expect(cell(t, "All money in")).toEqual(["R$25.50", "¥3,000", "$12.50"]);
    expect([...t.matchAll(/<figcaption><b>([^<]*)<\/b>/g)].map(m => m[1])).toEqual(["Brazilian Real", "Brazilian Real, running total", "Japanese Yen", "Japanese Yen, running total", "US Dollar", "US Dollar, running total"]);
  });
  it("leaves a refund out of every sum, and in the list", async () => {
    await add({ amount: 1000, name: "Ana", state: "shown" });
    await add({ amount: 9000, name: "Bob", state: "shown", refunded: 5 });
    await add({ amount: 4000, currency: "eur", name: "Cid", state: "asked", refunded: 5 });
    const { t } = await read();
    expect(cell(t, "All money in")).toEqual(["$10"]);
    expect(cell(t, "December so far")).toEqual(["$10"]);
    expect(cell(t, "Tips")).toEqual(["1"]);
    expect(t).toContain("2 refunds left out");
    expect(t).toMatch(/<b>Bob<\/b>[^]*?<span class="chip new">Refunded<\/span>/);
    expect(t).not.toContain("waits for you");
    expect(t).not.toContain("<figcaption><b>Euro");
  });
  it("compares this month with the same days of the last one", async () => {
    await add({ amount: 3000, at: Date.UTC(2026, 11, 2) });
    await add({ amount: 1000, at: Date.UTC(2026, 10, 23, 15) });
    await add({ amount: 5000, at: Date.UTC(2026, 10, 23, 17) });
    await add({ amount: 200, at: Date.UTC(2026, 9, 31, 23) });
    const { t } = await read("?by=months");
    expect(cell(t, "December so far")).toEqual(["$30"]);
    expect(t).toContain('aria-label="more than last month"');
    expect(t).toContain("November by the 23rd: $10");
    expect(t).toContain("All of November: $60");
    expect(t).toContain("$92 in this graph");
  });
  it("counts a tip with no known day in the sum, and puts it in no graph", async () => {
    await add({ amount: 1000 }); await add({ amount: 4000, day: 0, at: Date.UTC(2026, 11, 5) });
    const { t } = await read();
    expect(cell(t, "All money in")).toEqual(["$50"]);
    expect(cell(t, "December so far")).toEqual(["$10"]);
    expect(t).toContain("$10 in this graph");
    expect(t).toContain("1 tip with no known day");
  });
  it("counts each later month as money and not as a tip", async () => {
    await add({ id: 1, amount: 1000, monthly: 1, at: NOW - 70 * DAY, name: "Ana", state: "shown" });
    let { t } = await read();
    expect(t).toContain("until Stripe sends invoice.paid to the Board");
    await month("in_2", 1, NOW - 40 * DAY); await month("in_3", 1, NOW - 10 * DAY); await month("in_4", 1, NOW - 5 * DAY, { refunded: 5 });
    ({ t } = await read("?by=months"));
    expect(cell(t, "All money in")).toEqual(["$30"]);
    expect(cell(t, "Tips")).toEqual(["1"]);
    expect(t).toContain("2 later months paid so far.");
    expect(t).not.toContain("invoice.paid");
    // No button for a month: what shows on the site is the tip
    expect(t.match(/action="\/board\/inbox\/tips\/1"/g)).toHaveLength(1);
  });
  it("says how to begin when there is no tip, and keeps its forms", async () => {
    const { t } = await read();
    expect(t).toContain("No tip yet");
    expect(t).toContain('action="/board/inbox/tips"');
    expect(t).toContain("Check the role");
    expect(t).not.toContain("td-graphs");
  });
  it("reads each table once, and shows the newest 40 until asked for all", async () => {
    await env.DB.batch(Array.from({ length: 60 }, (_, i) => env.DB.prepare("INSERT INTO tips (amount, currency, paid_at, state, name) VALUES (500, 'usd', ?, 'shown', ?)").bind(NOW - i * DAY, "N" + i)));
    const m = meter(), [me] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await call("/board/inbox/tips", { cookie: me, envOver: { DB: m.DB } });
    expect(m.rows(), m.top()).toBeLessThan(60 + 40);
    let { t } = await read();
    expect(t).toContain("Show all 60");
    expect(t).not.toContain("<b>N40</b>");
    ({ t } = await read("?all=1"));
    expect(t).toContain("<b>N59</b>");
    expect(t).not.toContain("Show all");
  });
});

it("a deleted account takes its name and words off its tip, and loses the role", async () => {
  const [c, id] = await discordPerson();
  await show(1, { name: "Ana", words: "Hi" });
  await env.DB.prepare("UPDATE tips SET person_id = ?").bind(id).run();
  await call("/board/me/delete", { method: "POST", cookie: c });
  expect((await rows())[0]).toMatchObject({ name: null, words: null, state: "private", person_id: null });
  expect(taken).toEqual([`https://discord.com/api/v10/guilds/G/members/D${id}/roles/TREAT`]);
});
