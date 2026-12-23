// What the try-out walk-through found for reporters, each pinned by a test
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import "../public/board/board.js";
import { wipe, call, signedIn, request, person, vote, mailbox } from "./helpers.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());
const ZB = globalThis.ZB;
const text = async r => (await r).text();
const bug = (cookie, f) => call("/board/new", { method: "POST", cookie, form: { kind: "bug", handheld: "R36S", found_on: "1.1.1", confirm: "new", ...f } });
async function aged(name, o) { const [c, p] = await signedIn(name, o); await env.DB.prepare("UPDATE people SET created_at = 1 WHERE id = ?").bind(p).run(); return [c, p]; }

describe("1: your page lists your requests and what you follow", () => {
  it("shows both, each with its status", async () => {
    const [c, p] = await aged("sami");
    const mine = await request({ title: "My own bug", person_id: p, status: "accepted" });
    const other = await request({ title: "Somebody's idea", status: "ready" });
    await env.DB.prepare("UPDATE requests SET ready_in = '1.1.2-rc.3' WHERE id = ?").bind(other).run();
    await env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(other, p).run();
    const t = await text(call("/board/me", { cookie: c }));
    expect(t).toContain("Your requests");
    expect(t).toContain(`href="/board/${mine}"`);
    expect(t).toContain("You follow");
    expect(t).toContain("Ready to test · 1.1.2-rc.3");
  });
});

describe("2: a sent request says so, and how you will hear", () => {
  it("Discord people hear from Zyper", async () => {
    const [c, p] = await aged("sami");
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', '1', ?)").bind(p).run();
    const r = await bug(c, { title: "Black screen" });
    expect(r.headers.get("location")).toMatch(/^\/board\/\d+\?sent=1$/);
    const t = await text(call(r.headers.get("location"), { cookie: c }));
    expect(t).toContain("Sent.");
    expect(t).toContain("a Discord message from Zyper");
  });
  it("email people hear by email", async () => {
    const [c, p] = await aged("dario", { email: "d@example.com" });
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('email', 'd@example.com', ?)").bind(p).run();
    const r = await bug(c, { title: "Black screen" });
    expect(await text(call(r.headers.get("location"), { cookie: c }))).toContain("an email");
  });
});

describe("3: the sign-in page says why", () => {
  it("after Send", async () => {
    expect(await text(call("/board/signin?return=%2Fboard%2Fnew%3Fkind%3Dbug"))).toContain("Sign in to send your bug. What you typed is kept.");
  });
  it("from a request", async () => {
    expect(await text(call("/board/signin?return=%2Fboard%2F5"))).toContain("Sign in to vote, follow or comment.");
  });
});

describe("4: handheld and version are a real choice", () => {
  it("nothing is picked for you, another handheld is offered, and the version says where to look", async () => {
    const t = await text(call("/board/new?kind=bug"));
    expect(t).toMatch(/<option value="" selected disabled>Pick your handheld<\/option>/);
    expect(t).toContain("Another handheld");
    expect(t).toMatch(/<option value="" selected disabled>Pick the version<\/option>/);
    expect(t).toContain("MENU &gt; About ZyperOS");
  });
  it("a bug without a handheld or version is asked again, with the text kept", async () => {
    const [c] = await aged("sami");
    const r = await bug(c, { title: "Black screen", body: "kept text", handheld: "", found_on: "" });
    expect(r.status).toBe(400);
    const t = await r.text();
    expect(t).toContain("Pick your handheld");
    expect(t).toContain("kept text");
  });
  it("an idea needs no version, and Another handheld is taken", async () => {
    const [c] = await aged("sami");
    const r = await call("/board/new", { method: "POST", cookie: c, form: { kind: "idea", title: "Thing", handheld: "Another handheld", confirm: "new" } });
    expect(r.status).toBe(303);
  });
});

describe("5: a missed human check keeps the form", () => {
  it("says to send again, keeps the email and the way back", async () => {
    vi.spyOn(globalThis, "fetch").mockImplementation(async () => Response.json({ success: false }));
    const r = await call("/board/signin/email", { method: "POST", form: { email: "d@example.com", "cf-turnstile-response": "", return: "/board/7" }, envOver: { EMAIL: mailbox() } });
    expect(r.status).toBe(400);
    const t = await r.text();
    expect(t).toContain("The human check did not finish");
    expect(t).toContain('value="d@example.com"');
    expect(t).toContain('value="/board/7"');
  });
});

describe("10, 11: plurals and the confirm page", () => {
  it("1 vote, links to compare, and a way back", async () => {
    const id = await request({ title: "Swap A/B buttons for the whole system", status: "accepted" });
    await vote(id, await person("x"));
    const [c] = await aged("sami");
    const t = await text(call("/board/new", { method: "POST", cookie: c, form: { kind: "idea", title: "Swap buttons", handheld: "R36S" } }));
    expect(t).toContain("<span>1 vote</span>");
    expect(t).not.toContain("1 votes");
    expect(t).toMatch(new RegExp(`<a class="t" href="/board/${id}" target="_blank"`));
    expect(t).toContain("Back to edit");
    expect(ZB.similarHtml([{ id: 1, title: "x", votes: 1, status: "new" }])).toContain("1 vote ·");
  });
});

describe("12: the kept draft keeps the handheld and version", () => {
  it("round trip", () => {
    const m = new Map(), s = { getItem: k => m.get(k) ?? null, setItem: (k, v) => m.set(k, v), removeItem: k => m.delete(k) };
    ZB.saveDraft(s, "bug", { title: "t", body: "b", handheld: "R36S", found_on: "1.1.1" });
    expect(ZB.loadDraft(s, "bug")).toEqual({ title: "t", body: "b", handheld: "R36S", found_on: "1.1.1" });
  });
});

describe("15: your page says how messages arrive, and you can change your name", () => {
  it("names the way, and saves a new name", async () => {
    const [c, p] = await aged("sami");
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', '1', ?)").bind(p).run();
    expect(await text(call("/board/me", { cookie: c }))).toContain("as a Discord message from Zyper");
    await call("/board/me/name", { method: "POST", cookie: c, form: { name: "  Sami  K " } });
    expect((await env.DB.prepare("SELECT name FROM people WHERE id = ?").bind(p).first()).name).toBe("Sami K");
  });
});

describe("16: pictures are offered plainly", () => {
  it("the post form says pictures come after; the request page has a picture button", async () => {
    expect(await text(call("/board/new?kind=bug"))).toContain("Your logs and pictures, after you send");
    expect(await text(call("/board/new?kind=idea"))).toContain("Pictures, videos and files, after you send");
    const [c, p] = await aged("sami");
    const id = await request({ person_id: p, status: "accepted" });
    expect(await text(call(`/board/${id}`, { cookie: c }))).toContain("Add a picture or a video");
  });
});

describe("17: an empty board invites the first post", () => {
  it("says so", async () => {
    expect(await text(call("/board"))).toContain("No requests here yet. Be the first:");
  });
});

describe("20: titles start with a capital", () => {
  it("on save", async () => {
    const [c] = await aged("sami");
    const r = await bug(c, { title: "black screen after sleep" });
    const id = r.headers.get("location").match(/\/board\/(\d+)/)[1];
    expect((await env.DB.prepare("SELECT title FROM requests WHERE id = ?").bind(id).first()).title).toBe("Black screen after sleep");
  });
});
