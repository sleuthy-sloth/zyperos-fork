import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, person, vote } from "./helpers.js";
import { cutTitle } from "../src/requests.js";
import { similar } from "../src/words.js";

beforeEach(wipe);
const post = (cookie, form) => call("/board/new", { method: "POST", cookie, form: { kind: "bug", handheld: "GKD Pixel 2", found_on: "1.1.1", ...form } });
const text = r => r.text();
const one = sql => env.DB.prepare(sql).first();

describe("the post form", () => {
  it("asks Bug or Idea first", async () => {
    const t = await text(await call("/board/new"));
    expect(t).toContain('href="/board/new?kind=bug"');
    expect(t).toContain('href="/board/new?kind=idea"');
    expect(t).toContain("A bug");
    expect(t).toContain("An idea");
  });
  it("both forms take any language", async () => {
    for (const k of ["bug", "idea"]) expect(await text(await call(`/board/new?kind=${k}`))).toContain("Write in any language: the Board shows it in English for everyone, with your words below.");
  });
  it("a bug's form has the handheld and the version", async () => {
    const t = await text(await call("/board/new?kind=bug"));
    expect(t).toContain('name="handheld"');
    expect(t).toContain("GKD Pixel 2");
    expect(t).toContain('name="found_on"');
    expect(t).toContain("1.1.2-rc.3");
    expect(t).toContain("I don&#39;t know");
  });
  it("an idea's form has no version", async () => {
    expect(await text(await call("/board/new?kind=idea"))).not.toContain('name="found_on"');
  });
});

describe("posting", () => {
  it("signed out: to sign-in, coming back to the same form", async () => {
    const r = await post(null, { title: "Black screen after sleep", body: "x" });
    expect(r.status).toBe(303);
    expect(r.headers.get("location")).toBe("/board/signin?return=%2Fboard%2Fnew%3Fkind%3Dbug");
  });
  it("makes a New request with the author's vote, follow and history", async () => {
    const [c, p] = await signedIn("dario");
    const r = await post(c, { title: "Black screen after sleep", body: "Sound still plays." });
    expect(r.status).toBe(303);
    const id = Number(r.headers.get("location").match(/\/board\/(\d+)(\?sent=1)?$/)[1]);
    expect(await one(`SELECT status, kind, title, found_on, person_id FROM requests WHERE id = ${id}`))
      .toEqual({ status: "new", kind: "bug", title: "Black screen after sleep", found_on: "1.1.1", person_id: p });
    expect(await one(`SELECT COUNT(*) AS n FROM votes WHERE request_id = ${id}`)).toEqual({ n: 1 });
    expect(await one(`SELECT COUNT(*) AS n FROM follows WHERE request_id = ${id}`)).toEqual({ n: 1 });
    expect(await one(`SELECT text FROM events WHERE request_id = ${id}`)).toEqual({ text: "Posted by dario" });
  });
  it("with similar requests, asks first; That's mine votes; No, mine is new posts", async () => {
    const old = await request({ title: "Swap A/B buttons for the whole system", status: "accepted" });
    const [c] = await signedIn();
    const r = await post(c, { kind: "idea", title: "Swap buttons please", body: "" });
    expect(r.status).toBe(200);
    const t = await r.text();
    expect(t).toContain("Is it one of these?");
    expect(t).toContain("Swap A/B buttons for the whole system");
    expect(t).toContain("No, mine is new");
    expect(await one("SELECT COUNT(*) AS n FROM requests")).toEqual({ n: 1 });
    const mine = await call(`/board/${old}/vote`, { method: "POST", cookie: c, form: { same: "1" } });
    expect(mine.headers.get("location")).toBe(`/board/${old}`);
    expect(await one(`SELECT COUNT(*) AS n FROM follows WHERE request_id = ${old}`)).toEqual({ n: 1 });
    const fresh = await post(c, { kind: "idea", title: "Swap buttons please", body: "", confirm: "new" });
    expect(fresh.status).toBe(303);
    expect(await one("SELECT COUNT(*) AS n FROM requests")).toEqual({ n: 2 });
  });
  it("shows each similar item as a card with a primary This is mine too", async () => {
    const old = await request({ title: "Swap A/B buttons for the whole system", status: "accepted", handheld: "TrimUI Brick" });
    const [c] = await signedIn();
    const t = await (await post(c, { kind: "idea", title: "Swap buttons please", body: "" })).text();
    expect(t).toContain('<ul class="simc">');
    expect(t.split('<ul class="simc">')[1].split("</li>")[0].match(/<span>#\d+<\/span>/g)).toHaveLength(1);
    expect(t).toContain("Your post: <b>Swap buttons please</b>");
    expect(t).toContain(`#${old}`);
    expect(t).toContain("TrimUI Brick");
    expect(t).toContain('<button class="btn pri full" type="submit">This is mine too</button>');
    expect(t).toContain("Adds your vote and your details");
    expect(t).toContain('<div class="orline">or</div>');
  });
  it("shows how close a match is as a meter", async () => {
    const { simCard } = await import("../src/pages/new.js");
    const card = String(simCard({ id: 4, title: "Black screen", status: "progress", votes: 3, handheld: "", match: 92 }, "<form></form>", true));
    expect(card).toContain("92% like yours");
    expect(card.match(/<b class="on"><\/b>/g)).toHaveLength(5);
    expect(card).toContain("Adds your vote, your details and your logs");
    expect(String(simCard({ id: 4, title: "B", status: "new", votes: 1, handheld: "", match: 50 }, "", false))).toMatch(/(<b class="on"><\/b>){3}<b class=""><\/b>/);
    expect(String(simCard({ id: 4, title: "B", status: "new", votes: 1, handheld: "" }, "", false))).not.toContain("like yours");
  });
  it("needs a title", async () => {
    const [c] = await signedIn();
    expect((await post(c, { title: "  ", body: "x" })).status).toBe(400);
  });
  it("takes 10 a day", async () => {
    const [c, p] = await signedIn();
    await env.DB.prepare("UPDATE people SET created_at = ? WHERE id = ?").bind(Date.now() - 30 * 86400000, p).run();
    for (let i = 0; i < 10; i++) expect((await post(c, { title: "Thing number " + i, confirm: "new" })).status).toBe(303);
    const r = await post(c, { title: "One more", confirm: "new" });
    expect(r.status).toBe(429);
    expect(await r.text()).toMatch(/You posted 10 in the last 24 hours\. Try again in (23|24) h\./);
  });
  it("takes 3 a day from a Discord account younger than 7 days", async () => {
    const [c, p] = await signedIn("new", { discordCreatedAt: Date.now() - 3 * 86400000 });
    await env.DB.prepare("UPDATE people SET created_at = ? WHERE id = ?").bind(Date.now() - 30 * 86400000, p).run();
    for (const t of ["First thing", "Second thing", "Third thing"]) expect((await post(c, { title: t, confirm: "new" })).status).toBe(303);
    expect((await post(c, { title: "Fourth thing", confirm: "new" })).status).toBe(429);
  });
  it("says when the oldest post of the 24 hours leaves them, not 'tomorrow'", async () => {
    const [c, p] = await signedIn("fresh");
    for (const t of ["First thing", "Second thing", "Third thing"]) expect((await post(c, { title: t, confirm: "new" })).status).toBe(303);
    await env.DB.prepare("UPDATE requests SET created_at = ? WHERE person_id = ? AND title = 'First thing'").bind(Date.now() - 20 * 3600000, p).run();
    const r = await post(c, { title: "Fourth thing", confirm: "new" });
    expect(r.status).toBe(429);
    expect(await r.text()).toContain("You posted 3 in the last 24 hours. Try again in 4 h.");
  });
  it("shows text as typed: no HTML, long titles cut at a word", async () => {
    const [c] = await signedIn();
    const long = ("word ".repeat(40) + "end").trim();
    const r = await post(c, { title: long, body: "<img src=x onerror=alert(1)> **bold**", confirm: "new" });
    const id = r.headers.get("location").match(/\/board\/(\d+)/)[1];
    const row = await one(`SELECT title FROM requests WHERE id = ${id}`);
    expect(row.title.length).toBeLessThanOrEqual(120);
    expect(row.title.endsWith("word")).toBe(true);
    const t = await text(await call(`/board/${id}`, { cookie: c }));
    expect(t).toContain("&lt;img src=x onerror=alert(1)&gt; **bold**");
    expect(t).not.toContain("<img src=x");
  });
});

describe("who sees what", () => {
  it("New: its author and signed-in people; not signed-out visitors", async () => {
    const id = await request({ title: "Fresh" });
    expect((await call(`/board/${id}`)).status).toBe(404);
    const [c] = await signedIn();
    expect((await call(`/board/${id}`, { cookie: c })).status).toBe(200);
  });
  it("hidden and draft: maintainers only", async () => {
    const h = await request({ status: "hidden" }), d = await request({ status: "draft" });
    const [c] = await signedIn();
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    for (const id of [h, d]) {
      expect((await call(`/board/${id}`, { cookie: c })).status).toBe(404);
      expect((await call(`/board/${id}`, { cookie: m })).status).toBe(200);
    }
  });
});

describe("the board", () => {
  it("lists by votes and filters by status", async () => {
    const a = await person("a"), b = await person("b");
    const x = await request({ title: "Two votes", status: "progress" }); await vote(x, a); await vote(x, b);
    const y = await request({ title: "One vote", status: "accepted" }); await vote(y, a);
    await request({ title: "Done one", status: "released" });
    await request({ title: "Brand new" });
    const top = await text(await call("/board"));
    expect(top.indexOf("Two votes")).toBeLessThan(top.indexOf("One vote"));
    expect(top).not.toContain("Done one");
    expect(top).not.toContain("Brand new");
    expect(await text(await call("/board?f=released"))).toContain("Done one");
    expect(await text(await call("/board?f=new"))).not.toContain("Brand new");
    const [c] = await signedIn();
    expect(await text(await call("/board?f=new", { cookie: c }))).toContain("Brand new");
  });
});

describe("a request's page", () => {
  it("shows the five steps, the versions, and what happened in each step", async () => {
    const id = await request({ title: "Sync saves", status: "released" });
    await env.DB.prepare("UPDATE requests SET ready_in = '1.1.2-rc.3', released_in = '1.1.2' WHERE id = ?").bind(id).run();
    const t = await text(await call(`/board/${id}`));
    expect(t).toContain("<b>Released 1.1.2</b>");
    expect(t).toContain("step 5 of 5");
    expect(t).toContain("Released in 1.1.2. Get it with System Update.");
        expect(t).toContain("Set by the test");
  });
  it("a merged request sends you to the one it joined", async () => {
    const into = await request({ status: "accepted" }), id = await request();
    await env.DB.prepare("UPDATE requests SET status = 'merged', merged_into = ? WHERE id = ?").bind(into, id).run();
    const r = await call(`/board/${id}`);
    expect(r.status).toBe(303);
    expect(r.headers.get("location")).toBe(`/board/${into}?merged=${id}`);
  });
});

describe("votes and follows", () => {
  it("a vote toggles and follows", async () => {
    const id = await request({ status: "accepted" });
    const [c, p] = await signedIn();
    await call(`/board/${id}/vote`, { method: "POST", cookie: c });
    expect(await one(`SELECT COUNT(*) AS n FROM votes WHERE request_id = ${id}`)).toEqual({ n: 1 });
    expect(await one(`SELECT person_id FROM follows WHERE request_id = ${id}`)).toEqual({ person_id: p });
    await call(`/board/${id}/vote`, { method: "POST", cookie: c });
    expect(await one(`SELECT COUNT(*) AS n FROM votes WHERE request_id = ${id}`)).toEqual({ n: 0 });
  });
  it("follow toggles", async () => {
    const id = await request({ status: "accepted" });
    const [c] = await signedIn();
    await call(`/board/${id}/follow`, { method: "POST", cookie: c });
    expect(await one(`SELECT COUNT(*) AS n FROM follows`)).toEqual({ n: 1 });
    await call(`/board/${id}/follow`, { method: "POST", cookie: c });
    expect(await one(`SELECT COUNT(*) AS n FROM follows`)).toEqual({ n: 0 });
  });
  it("signed out: to sign-in", async () => {
    const id = await request({ status: "accepted" });
    const r = await call(`/board/${id}/vote`, { method: "POST" });
    expect(r.headers.get("location")).toBe(`/board/signin?return=%2Fboard%2F${id}`);
  });
});

describe("similar", () => {
  it("scores title words over body words, same handheld a little more", async () => {
    const a = await request({ title: "Wi-Fi drops after sleep", status: "accepted", handheld: "TrimUI Brick" });
    const b = await request({ title: "Battery icon", body: "after sleep the wifi drops", status: "accepted" });
    await request({ title: "Hidden sleep", status: "hidden" });
    const r = await similar(env.DB, "wifi drops after sleep on the brick", "TrimUI Brick");
    expect(r.map(x => x.id)).toEqual([a, b]);
  });
  it("finds nothing in nothing", async () => {
    expect(await similar(env.DB, "a b c", "")).toEqual([]);
  });
  it("cutTitle keeps whole words", () => {
    expect(cutTitle("  many   spaces  ")).toBe("many spaces");
    expect(cutTitle("x".repeat(200)).length).toBe(120);
  });
});

describe("the similar search", () => {
  it("shows New requests only to signed-in people", async () => {
    await request({ title: "Secret new thing about sleep" });
    const out = await (await call("/board/api/similar?q=secret%20sleep")).json();
    expect(out).toEqual([]);
    const [c] = await signedIn();
    const signed = await (await call("/board/api/similar?q=secret%20sleep", { cookie: c })).json();
    expect(signed.map(x => x.title)).toEqual(["Secret new thing about sleep"]);
  });
});
