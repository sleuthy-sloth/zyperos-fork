import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, person, mailbox } from "./helpers.js";
import { notify, mailUpdates } from "../src/notify.js";
import { letter, split } from "../src/letter.js";

let box, dms, dmFail;
beforeEach(async () => {
  await wipe();
  box = mailbox(); dms = []; dmFail = false;
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init) => {
    const u = String(url);
    if (u === "https://discord.com/api/v10/users/@me/channels") {
      if (dmFail) return Response.json({ code: 50007, message: "Cannot send messages to this user" }, { status: 403 });
      return Response.json({ id: "dm" + JSON.parse(init.body).recipient_id });
    }
    const m = u.match(/^https:\/\/discord\.com\/api\/v10\/channels\/(\w+)\/messages$/);
    if (m) { dms.push({ channel: m[1], content: JSON.parse(init.body).content }); return Response.json({ id: "x" }); }
    throw new Error("unexpected fetch " + u);
  });
});
afterEach(() => vi.restoreAllMocks());

const E = () => ({ ...env, ORIGIN: "https://zyperos.com", EMAIL: box, DISCORD_TOKEN: "bot" });
async function run(fn) { const waits = []; await fn({ waitUntil: p => waits.push(p) }); await Promise.all(waits); }
const ident = (p, provider, id) => env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES (?, ?, ?)").bind(provider, id, p).run();

describe("the letter", () => {
  it("splits the news from the words after it, never inside a version", () => {
    expect(split("Ready to test in 1.1.2-rc.4. Install it, then tell us if it works.")).toEqual(["Ready to test in 1.1.2-rc.4", "Install it, then tell us if it works."]);
    expect(split("Released in 1.1.2.")).toEqual(["Released in 1.1.2", ""]);
    expect(split("已在 1.1.2-rc.4 中可供测试。请安装后告诉我们。")).toEqual(["已在 1.1.2-rc.4 中可供测试", "请安装后告诉我们。"]);
  });
  it("keeps to what every mail program takes", () => {
    const h = letter({ code: "en", title: "t", news: "n", body: "b", posts: [{ id: 1, title: "x", status: "ready", ready_in: "1.1.2" }], button: { href: "https://zyperos.com", label: "Open #1" }, foot: "f" });
    expect(h).not.toMatch(/display:\s*(flex|grid)|position:|<svg|var\(--|rgba?\(|margin:[^;"]*-\d/);
    // Every picture has its size and an alt, and a fill has its bgcolor for Outlook
    for (const i of h.match(/<img[^>]*>/g)) expect(i).toMatch(/width="\d+" height="\d+" alt="/);
    for (const t of h.match(/<t[dr][^>]*[;"]background:[^>]*>/g)) expect(t).toContain("bgcolor=");
    // Gmail drops a style sheet past 8192 characters, and a letter past 102 KB is cut
    expect(h.match(/<style>[\s\S]*?<\/style>/g).join("").length).toBeLessThan(8192);
    expect(h.length).toBeLessThan(20000);
    expect((h.match(/<table/g) || []).length).toBe((h.match(/<\/table>/g) || []).length);
  });
});

// The timer, a quarter of an hour after what was said
const LATER = 15 * 60000, H = 3600000;
const tick = (e = E(), after = LATER) => mailUpdates(e, Date.now() + after);
const mailer = async (name, email) => { const p = await person(name, { email }); await ident(p, "email", email); return p; };

describe("updates by email never flood", () => {
  const say = (id, text, p) => run(ctx => notify(E(), ctx, id, text, { to: p }));
  it("wait to be joined, then go as one email that lists each post with its news", async () => {
    const p = await mailer("dario", "d@example.com");
    const a = await request({ title: "Black screen after sleep", status: "ready", ready_in: "1.1.2-rc.4" }), b = await request({ title: "Volume resets", status: "progress" });
    await say(b, "kai is working on it.", p); await say(a, "kai is working on it.", p); await say(a, "Ready to test in 1.1.2-rc.4. Install it, then tell us if it works.", p);
    await tick(E(), 0);
    expect(box.sent).toHaveLength(0);
    await tick();
    expect(box.sent).toHaveLength(1);
    const m = box.sent[0];
    expect(m.subject).toBe(`3 updates on the Board: #${a} Black screen after sleep, #${b} Volume resets`);
    expect(m.html).toContain(">3 updates on the Board</h1>");
    expect((m.html.match(/<td class="post"/g) || []).length).toBe(2);
    expect(m.html.indexOf("Install it, then tell us")).toBeLessThan(m.html.indexOf("Volume resets"));
    for (const id of [a, b]) for (const k of ["html", "text"]) expect(m[k]).toContain(`https://zyperos.com/board/${id}`);
    expect(m.html).toContain('href="https://zyperos.com/board/updates"');
    await tick();
    expect(box.sent).toHaveLength(1);
  });
  it("one email in six hours at most; the next has all that came since", async () => {
    const p = await mailer("dario", "d@example.com"), id = await request({ title: "Volume resets", status: "accepted" });
    await say(id, "First.", p); await tick();
    await say(id, "Second.", p); await say(id, "Third.", p);
    await tick(E(), LATER + 5 * H);
    expect(box.sent).toHaveLength(1);
    await tick(E(), LATER + 6 * H);
    expect(box.sent).toHaveLength(2);
    expect(box.sent[1].text).toContain("Second.");
    expect(box.sent[1].text).toContain("Third.");
    expect(box.sent[1].text).not.toContain("First.");
  });
  it("what was seen on the bell, or turned off meanwhile, is not sent", async () => {
    const p = await mailer("dario", "d@example.com"), q = await mailer("rui", "r@example.com"), id = await request({ status: "accepted" });
    await say(id, "Released in 1.1.2.", [p, q]);
    await env.DB.prepare("UPDATE updates SET seen = 1 WHERE person_id = ?").bind(p).run();
    await env.DB.prepare("UPDATE people SET notify = 0 WHERE id = ?").bind(q).run();
    await tick();
    expect(box.sent).toHaveLength(0);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM updates WHERE sent = 0").first()).n).toBe(0);
  });
  const ask = (id, needs, note, by) => env.DB.prepare("UPDATE requests SET asked = ?, asked_note = ?, asked_by = ?, asked_at = 1 WHERE id = ?").bind(needs, note, by, id).run();
  it("a question says what is missing, where to find it and the note, with a button to answer", async () => {
    const p = await mailer("dario", "d@example.com"), k = await person("kai"), id = await request({ title: "Games stop", status: "accepted" });
    await ask(id, "logs,board", "Does it <b>also</b> stop in other games?", k);
    await say(id, `kai asks you about #${id}: your logs, your board. Open the page to answer.`, p);
    await tick();
    const m = box.sent[0];
    expect(m.subject).toBe(`Can you help us with #${id}? Games stop`);
    expect(m.html).toContain("kai needs your answer to go on.");
    expect(m.html).toContain("Does it &lt;b&gt;also&lt;/b&gt; stop in other games?");
    expect((m.html.match(/<td class="tick"/g) || []).length).toBe(2);
    expect(m.html).toContain(`href="https://zyperos.com/board/${id}#ask"`);
    expect(m.html).toContain(">Answer on the Board</a>");
    for (const w of ["Your logs", "Printed on the board under the back cover", "Does it", "add your logs under Logs", `/board/${id}#ask`]) expect(m.text).toContain(w);
    expect(m.html).not.toContain("this page says");
  });
  it("in a joined email the questions come first; one answered meanwhile is left out", async () => {
    const p = await mailer("dario", "d@example.com"), k = await person("kai");
    const a = await request({ title: "Games stop", status: "accepted" }), b = await request({ title: "Volume resets", status: "progress" }), c = await request({ title: "Old one", status: "accepted" });
    await ask(a, "card", null, k);
    await ask(c, null, null, k); // answered: who asked stays
    await say(a, `Still waiting for your answer on #${a}: your card.`, p); await say(b, "kai is working on it.", p); await say(c, `kai asks you about #${c}: your card. Open the page to answer.`, p);
    await tick();
    const m = box.sent[0];
    expect(m.html).toContain(">2 updates on the Board</h1>");
    expect(m.html).toContain("Waiting for your answer: 1.");
    expect(m.html).toContain("kai still waits for your answer.");
    expect(m.html.indexOf("Games stop")).toBeLessThan(m.html.indexOf("Volume resets"));
    expect(m.html).not.toContain("Old one");
  });
  it("a name or a title with a question's words is no question, and its news still goes out", async () => {
    const p = await mailer("dario", "d@example.com"), k = await person("kai"), id = await request({ title: "Games stop", status: "progress" });
    await env.DB.prepare("UPDATE requests SET asked_by = ? WHERE id = ?").bind(k, id).run();
    const said = [`kai asks you about #${id}: is working on it.`, `Merged into #9: kai asks you about #${id}: your card. Open the page to answer.`,
      `kai asks you about #${id}: evil.example. Open the page to answer.`, `kai asks you about #${id + 1}: your card. Open the page to answer.`, `Still waiting for your answer on #${id}: is working on it.`];
    for (const text of said) await say(id, text, p);
    await tick();
    expect(box.sent[0].html).toContain(">5 updates on the Board</h1>");
    expect(box.sent[0].html).not.toContain('class="tick"');
    expect(box.sent[0].html).not.toContain("Waiting for your answer:");
  });
  it("what Discord refuses goes by email to someone who has one, and never both ways", async () => {
    const p = await person("rui", { email: "r@example.com" }), q = await person("ana"), id = await request({ title: "Volume resets", status: "accepted" });
    await ident(p, "discord", "222222222222222222"); await ident(q, "discord", "333333333333333333");
    await say(id, "First.", p); await tick();
    expect([dms.length, box.sent.length]).toEqual([1, 0]);
    dmFail = true;
    await say(id, "Second.", p); await say(id, "Third.", p); await say(id, "Third.", q);
    await tick();
    expect(box.sent.map(m => m.to)).toEqual(["r@example.com"]);
    expect(box.sent[0].text).toContain("Second.");
    expect(box.sent[0].text).toContain("Third.");
    expect(box.sent[0].text).not.toContain("First.");
    await tick(E(), LATER + 6 * H);
    expect(box.sent).toHaveLength(1);
    // Open again before the email went: Discord has it, the email does not
    await say(id, "Fourth.", p); dmFail = false; await say(id, "Fifth.", p);
    expect(dms.slice(1).map(d => d.content.split("\n")[0])).toEqual(["Fourth.", "Fifth."]);
    await tick(E(), LATER + 12 * H);
    expect(box.sent).toHaveLength(1);
  });
  it("a maintainer has the bell only: no Discord message, no email", async () => {
    const m = await person("kai", { email: "k@example.com" }), id = await request({ title: "Volume resets", status: "accepted" });
    await ident(m, "github", "gh-kai"); await ident(m, "discord", "222222222222222222");
    await env.DB.prepare("INSERT INTO role_cache (github_id, role, checked_at) VALUES ('gh-kai', 'maint', ?)").bind(Date.now()).run();
    await say(id, "ana answered on #1.", m); await tick();
    expect([dms.length, box.sent.length]).toEqual([0, 0]);
    expect(await env.DB.prepare("SELECT seen, sent FROM updates WHERE person_id = ?").bind(m).first()).toEqual({ seen: 0, sent: 1 });
  });
  it("no answer from Discord in time is not told twice", async () => {
    const p = await person("rui", { email: "r@example.com" }), id = await request({ title: "Volume resets", status: "accepted" });
    await ident(p, "discord", "222222222222222222");
    globalThis.fetch.mockImplementation(async () => { throw new Error("timeout"); });
    await say(id, "First.", p); await tick();
    expect(box.sent).toHaveLength(0);
  });
  it("lists eight posts and says how many more", async () => {
    const p = await mailer("dario", "d@example.com");
    for (let i = 0; i < 10; i++) await say(await request({ title: "Post " + i, status: "accepted" }), "Accepted.", p);
    await tick();
    expect((box.sent[0].html.match(/<td class="post"/g) || []).length).toBe(8);
    expect(box.sent[0].html).toContain("More posts have news: 2.");
    expect(box.sent[0].subject.length).toBeLessThanOrEqual(120);
  });
});

describe("delivery", () => {
  it("email people get an email with the link and a way to stop", async () => {
    const p = await person("dario", { email: "d@example.com" }); await ident(p, "email", "d@example.com");
    const id = await request({ title: "Black screen after sleep", status: "accepted" });
    await run(ctx => notify(E(), ctx, id, "Ready to test in 1.1.2-rc.4. Install it, then tell us if it works.", { to: p }));
    await tick();
    expect(box.sent).toHaveLength(1);
    expect(box.sent[0].to).toBe("d@example.com");
    expect(box.sent[0].subject).toBe(`#${id} Black screen after sleep: Ready to test in 1.1.2-rc.4`);
    expect(box.sent[0].text).toContain(`https://zyperos.com/board/${id}`);
    expect(box.sent[0].text).toContain("https://zyperos.com/board/me");
    expect(dms).toHaveLength(0);
    // The letter (src/letter.js): the news, the post with its marks, one button
    const h = box.sent[0].html;
    expect(h).toContain(">Ready to test in 1.1.2-rc.4</h1>");
    expect(h).toContain(">Install it, then tell us if it works.</p>");
    expect(h).toMatch(/https:\/\/zyperos\.com\/board\/mail-board\.png\?v=/);
    expect(h).toContain("Black screen after sleep");
    expect((h.match(/<td class="on"/g) || []).length).toBe(2);
    expect((h.match(/<td class="off"/g) || []).length).toBe(3);
    expect(h).toContain(`>Open #${id}</a>`);
    expect(h).toContain('href="https://zyperos.com/board/me"');
    expect(h).toMatch(/https:\/\/zyperos\.com\/board\/mail-zyper\.png\?v=[0-9a-f]{10}/);
  });
  it("the email is in the person's language, and a title is text, never markup", async () => {
    const p = await person("dario", { email: "d@example.com" }); await ident(p, "email", "d@example.com");
    await env.DB.prepare("UPDATE people SET lang = 'pt-BR' WHERE id = ?").bind(p).run();
    const id = await request({ title: "<img src=x> & sleep", status: "closed" });
    await run(ctx => notify(E(), ctx, id, "Released in 1.1.2.", { to: p }));
    await tick();
    const h = box.sent[0].html;
    expect(h).toContain('<html lang="pt-BR"');
    expect(h).toContain(`>Abrir #${id}</a>`);
    expect(h).toContain("&lt;img src=x&gt; &amp; sleep");
    expect(h).not.toContain("<img src=x>");
    // Closed is no step: its name, no marks
    expect(h).not.toContain('<td class="on"');
    expect(h).toContain("Fechado");
  });
  it("with email off (SEND_EMAIL), no email goes: the update stays on the bell", async () => {
    const p = await person("dario", { email: "d@example.com" }); await ident(p, "email", "d@example.com");
    const id = await request({ title: "Black screen after sleep", status: "accepted" });
    await run(ctx => notify({ ...E(), SEND_EMAIL: "" }, ctx, id, "Ready to test in 1.1.2-rc.4.", { to: p }));
    expect(box.sent).toHaveLength(0);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM updates WHERE person_id = ?").bind(p).first()).n).toBe(1);
  });
  it("with Resend's key, the email goes through Resend, with SEND_EMAIL off", async () => {
    const sent = [];
    globalThis.fetch.mockImplementation(async (url, init) => { sent.push([String(url), init]); return Response.json({ id: "e1" }); });
    const p = await person("dario", { email: "d@example.com" }); await ident(p, "google", "g1");
    const id = await request({ title: "Black screen after sleep", status: "accepted" });
    await run(ctx => notify({ ...E(), SEND_EMAIL: "", RESEND_KEY: "k" }, ctx, id, "Ready to test in 1.1.2-rc.4.", { to: p }));
    await tick({ ...E(), SEND_EMAIL: "", RESEND_KEY: "k" });
    expect(box.sent).toHaveLength(0);
    expect(sent).toHaveLength(1);
    const [url, init] = sent[0], b = JSON.parse(init.body);
    expect(url).toBe("https://api.resend.com/emails");
    expect(init.headers.Authorization).toBe("Bearer k");
    expect(init.headers["User-Agent"]).toBeTruthy();
    expect([b.from, b.to]).toEqual(["ZyperOS Board <board@zyperos.com>", ["d@example.com"]]);
    expect(b.text).toContain(`https://zyperos.com/board/${id}`);
    expect(b.html).toContain(`https://zyperos.com/board/${id}`);
  });
  it("Resend's day being full keeps the updates for a later tick, a day at most, and the log names no address", async () => {
    let status = 429, n = 0; const log = vi.spyOn(console, "error").mockImplementation(() => {});
    globalThis.fetch.mockImplementation(async () => { n++; return Response.json({ name: "daily_quota_exceeded", message: "d@example.com" }, { status }); });
    const e = { ...E(), SEND_EMAIL: "", RESEND_KEY: "k" }, a = await mailer("dario", "d@example.com"), b = await mailer("rui", "r@example.com");
    const id = await request({ status: "accepted" }), left = async () => (await env.DB.prepare("SELECT COUNT(*) AS n FROM updates WHERE sent = 0").first()).n;
    await run(ctx => notify(e, ctx, id, "Released in 1.1.2.", { to: [a, b] }));
    await tick(e);
    expect([n, await left()]).toEqual([1, 2]);
    expect(log.mock.calls.flat().join(" ")).toContain("429 daily_quota_exceeded");
    expect(log.mock.calls.flat().join(" ")).not.toContain("@");
    status = 200; await tick(e, 2 * LATER);
    expect([n, await left()]).toEqual([3, 0]);
    await run(ctx => notify(e, ctx, id, "Closed.", { to: a }));
    await tick(e, 25 * H);
    expect([n, await left()]).toEqual([3, 0]);
  });
  it("Discord people get a message from Zyper", async () => {
    const p = await person("sami"); await ident(p, "discord", "123");
    const id = await request({ status: "accepted" });
    await run(ctx => notify(E(), ctx, id, "Accepted. Your request is on the board now.", { to: p }));
    expect(dms).toEqual([{ channel: "dm123", content: `Accepted. Your request is on the board now.\nhttps://zyperos.com/board/${id}` }]);
    expect(box.sent).toHaveLength(0);
  });
  it("a GitHub person with no email, and people with messages off, get the bell only", async () => {
    const g = await person("kai"); await ident(g, "github", "42");
    const off = await person("quiet", { email: "q@example.com" }); await ident(off, "email", "q@example.com");
    await env.DB.prepare("UPDATE people SET notify = 0 WHERE id = ?").bind(off).run();
    const id = await request({ status: "accepted" });
    await run(ctx => notify(E(), ctx, id, "Released in 1.1.2.", { to: [g, off] }));
    expect(box.sent).toHaveLength(0);
    expect(dms).toHaveLength(0);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM updates").first()).n).toBe(2);
  });
  it("a Discord message that cannot go stays on the site, once", async () => {
    const p = await person("sami"); await ident(p, "discord", "123");
    const id = await request({ status: "accepted" });
    dmFail = true;
    await run(ctx => notify(E(), ctx, id, "Accepted.", { to: p }));
    await run(ctx => notify(E(), ctx, id, "Second.", { to: p }));
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM updates WHERE sent = 1").first()).n).toBe(2);
    const calls = globalThis.fetch.mock.calls.filter(c => String(c[0]).includes("/users/@me/channels"));
    expect(calls).toHaveLength(2);
  });
  it("the person who did it is not told", async () => {
    const p = await person("kai", { email: "k@example.com" }); await ident(p, "email", "k@example.com");
    const id = await request({ status: "accepted" });
    await env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, p).run();
    await run(ctx => notify(E(), ctx, id, "kai is working on it.", { to: "followers", actor: p }));
    expect(box.sent).toHaveLength(0);
  });
});

describe("the bell", () => {
  it("counts unseen updates, lists them, and clears the count", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ title: "Sync saves", status: "accepted" });
    await run(ctx => notify(E(), ctx, id, "Accepted. Your request is on the board now.", { to: p }));
    expect(await (await call("/board", { cookie: c })).text()).toMatch(/aria-label="Updates, 1 new"[\s\S]*?class="count-dot">1<\/b>/);
    const list = await (await call("/board/updates", { cookie: c })).text();
    expect(list).toContain("Accepted. Your request is on the board now.");
    expect(list).toContain(`href="/board/${id}"`);
    expect(await (await call("/board", { cookie: c })).text()).not.toContain('class="count-dot"');
  });
});

// Each person reads an update in their own language (people.lang); the
// stored text stays English
describe("in the reader's language", () => {
  const READY = "Ready to test in {v}. Install it, then tell us if it works.";
  it("Zyper's message, the email and the bell", async () => {
    const { trIn } = await import("../src/i18n.js");
    const d = await person("dario", { email: "d@example.com" }); await ident(d, "email", "d@example.com");
    const s = await person("sami"); await ident(s, "discord", "123");
    await env.DB.prepare("UPDATE people SET lang = ? WHERE id = ?").bind("de", d).run();
    await env.DB.prepare("UPDATE people SET lang = ? WHERE id = ?").bind("pt-BR", s).run();
    const id = await request({ title: "Black screen after sleep", status: "accepted" });
    const text = trIn("en", READY, { v: "1.1.2-rc.4" });
    await run(ctx => notify(E(), ctx, id, text, { to: [d, s] }));
    await tick();
    const pt = trIn("pt-BR", READY, { v: "1.1.2-rc.4" }), de = trIn("de", READY, { v: "1.1.2-rc.4" });
    expect(pt).not.toBe(text);
    // Zyper's messages escape Discord's marks (the "-" in a version)
    expect(dms).toEqual([{ channel: "dm123", content: `${pt.replace("1.1.2-rc.4", "1.1.2\\-rc.4")}\nhttps://zyperos.com/board/${id}` }]);
    expect(box.sent[0].text.startsWith(de)).toBe(true);
    expect(box.sent[0].text).toContain(trIn("de", "To stop these messages: {link}", { link: "https://zyperos.com/board/me" }));
    expect((await env.DB.prepare("SELECT text FROM updates WHERE person_id = ?").bind(s).first()).text).toBe(text);
  });
  it("a reporter from Zyper's Discord forms, in the language they wrote in", async () => {
    const { trIn } = await import("../src/i18n.js");
    const id = await request({ status: "accepted", origin_provider: "discord", origin_id: "123456789012345678" });
    await env.DB.prepare("UPDATE requests SET person_id = NULL, origin_provider = 'discord', origin_id = '123456789012345678', lang = 'es' WHERE id = ?").bind(id).run();
    await run(ctx => notify(E(), ctx, id, "Accepted. Your request is on the board now.", { origin: true }));
    expect(dms).toHaveLength(1);
    expect(dms[0].content.startsWith(trIn("es", "Accepted. Your request is on the board now."))).toBe(true);
    expect(dms[0].content).toContain(trIn("es", "Sign in to the Board with Discord to follow it, or to turn these messages off: {link}", { link: "https://zyperos.com/board/signin" }));
  });
  it("the bell's page, in the page's language", async () => {
    const { trIn } = await import("../src/i18n.js");
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted" });
    await run(ctx => notify(E(), ctx, id, trIn("en", "{name} is working on it.", { name: "Kai" }), { to: p }));
    const t = await (await call("/board/updates", { cookie: c + "; zy_lang=ja" })).text();
    expect(t).toContain(`<b>${trIn("ja", "{name} is working on it.", { name: "Kai" })}</b>`);
  });
});
