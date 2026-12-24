// The item page as one stream: a head row with Manage, a work card, the
// text, one logs line, then Activity (history and comments together).
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, person, signedIn } from "./helpers.js";

beforeEach(wipe);
const page = async (id, cookie, q = "") => (await call(`/board/${id}${q}`, { cookie })).text();
const manage = t => { const m = t.match(/<details class="manage">([\s\S]*?)<\/details>\s*<\/div>/); return m ? m[1] : ""; };
const tarik = () => signedIn("tarik", { github: "tarikbc", maint: true });

describe("item page", () => {
  it("has its number before the title, in the heading and no second time under it", async () => {
    const id = await request({ status: "accepted", title: "A photo viewer" }), t = await page(id), art = t.split('<article class="rq1">')[1];
    expect(art).toContain(`<h1 class="title">A photo viewer</h1>`);
    expect(art).toContain(` · #${id}</p>\n<h1 class="title">`);
    expect(art.split('<div class="head">')[0].split(`#${id}`)).toHaveLength(2);
    expect(t).toContain("<title>A photo viewer");
  });
  it("the page has no aside", async () => {
    const id = await request({ status: "accepted" });
    const [c] = await tarik();
    expect(await page(id, c)).not.toContain("<aside");
  });
  it("Manage holds every maintainer control", async () => {
    const id = await request({ status: "accepted", kind: "bug" });
    const [c] = await tarik();
    const m = manage(await page(id, c));
    for (const a of [`/board/${id}/edit`, `/board/inbox/${id}/close?back=1`, `/board/inbox/${id}/merge?back=1`, `/board/inbox/${id}/hide`,
      `/board/${id}/needs-design`, `/board/${id}/crash`, `/board/${id}/area`, `/board/${id}/plan`, `/board/${id}/ask`]) expect(m).toContain(a);
  });
  it("a moderator's Manage has only close, merge and hide", async () => {
    const id = await request({ status: "accepted", kind: "bug" });
    const [c, mid] = await signedIn("mona");
    await env.DB.prepare("UPDATE people SET is_mod = 1, mod_checked_at = ? WHERE id = ?").bind(Date.now(), mid).run();
    const m = manage(await page(id, c));
    expect(m).toContain(`/board/inbox/${id}/close?back=1`);
    expect(m).toContain(`/board/inbox/${id}/hide`);
    expect(m).not.toContain(`/board/${id}/edit`);
  });
  it("a voter sees no Manage", async () => {
    const id = await request({ status: "accepted" });
    const [c] = await signedIn("vic");
    expect(await page(id, c)).not.toContain('class="manage"');
  });
  it("the work card shows who works on it, the PR and the Fixes line", async () => {
    const id = await request({ status: "progress" });
    const [c, tid] = await tarik();
    await env.DB.prepare("INSERT INTO claims (request_id, approved, last_activity, created_at) VALUES (?, 1, ?, ?)").bind(id, Date.now(), Date.now()).run();
    await env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, tid).run();
    await env.DB.prepare("INSERT INTO prs (number, request_id, rel, state) VALUES (982, ?, 'fixes', 'open')").bind(id).run();
    const t = await page(id, c);
    const w = t.match(/<section class="work work-full">([\s\S]*?)<\/section>/)[1];
    expect(w).toContain("tarik");
    expect(w).toContain("#982");
    expect(w).toContain(`Fixes zyperos.com/board/${id}`);
    expect(t).toMatch(/<details class="work work-fold"><summary>/);
  });
  it("the switch shows comments only", async () => {
    const id = await request({ status: "accepted" });
    const v = await person("vieira");
    await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, 'It works now', ?)").bind(id, v, Date.now()).run();
    const all = await page(id, null), only = await page(id, null, "?show=comments");
    expect(all).toContain("Set by the test");
    expect(only).not.toContain("Set by the test");
    expect(only).toContain("It works now");
    expect(only).toMatch(/<a href="\?show=comments"[^>]*aria-current="page"/);
  });
  it("an edit shows Show the change to the author, not to a voter", async () => {
    const [ac, aid] = await signedIn("vieira");
    const [vc] = await signedIn("vic");
    const id = await request({ status: "accepted", person_id: aid });
    await env.DB.prepare("INSERT INTO edits (request_id, field, old, new, kind, created_at) VALUES (?, 'body', 'His speaker', 'The speaker', 'edit', ?)").bind(id, Date.now()).run();
    expect(await page(id, ac)).toContain("Show the change");
    const t = await page(id, vc);
    expect(t).toContain("edited the text");
    expect(t).not.toContain("Show the change");
    expect(t).not.toContain("His speaker");
  });
  it("via MCP, and the tool's name only as hover for the team", async () => {
    const id = await request({ status: "accepted" });
    await env.DB.prepare("INSERT INTO events (request_id, text, created_at, step, via) VALUES (?, 'Tarik works on it', ?, 'progress', 'Claude Code (zyper-board)')").bind(id, Date.now()).run();
    const [c] = await tarik();
    const pub = await page(id, null), team = await page(id, c);
    expect(pub).toContain("via MCP");
    expect(pub).not.toContain("Claude Code");
    expect(team).toContain('title="Claude Code (zyper-board)"');
  });
  it("works with no script: Manage, the fold and the switch are details and links", async () => {
    const id = await request({ status: "accepted" });
    const [c] = await tarik();
    const t = await page(id, c);
    expect(t).toContain('<details class="manage">');
    expect(t).toMatch(/<a href="\?show=all"/);
  });
});

describe("item page polish", () => {
  it("someone who is not a developer reads how developers work on it", async () => {
    const id = await request({ status: "accepted" });
    const [c] = await signedIn("vic");
    const [t] = [await page(id, c)];
    expect(t).toContain("Developers sign in with GitHub to work on it.");
  });
  it("the folded card says asked to work on it while the claim waits", async () => {
    const id = await request({ status: "accepted" });
    const [c, tid] = await tarik();
    await env.DB.prepare("INSERT INTO claims (request_id, approved, last_activity, created_at) VALUES (?, 0, ?, ?)").bind(id, Date.now(), Date.now()).run();
    await env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, tid).run();
    expect(await page(id, c)).toMatch(/<details class="work work-fold"><summary>tarik asked to work on it<\/summary>/);
  });
});

describe("times on the Board", () => {
  const y = new Date().getUTCFullYear();
  it("a comment shows its day and time", async () => {
    const id = await request({ status: "accepted" });
    const v = await person("vieira");
    await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, 'Hi', ?)").bind(id, v, Date.UTC(y, 0, 5, 9, 7)).run();
    expect(await page(id, null)).toMatch(/<b>vieira<\/b>(?:<span class="tag">Developer<\/span>)?<small><time datetime="[^"]+" data-clock>5 Jan, 09:07 UTC<\/time><\/small>/);
  });
  it("Updates shows each update's day and time", async () => {
    const id = await request({ status: "accepted" });
    const [c, pid] = await signedIn("vic");
    await env.DB.prepare("INSERT INTO updates (person_id, request_id, text, created_at, seen) VALUES (?, ?, 'Accepted', ?, 0)").bind(pid, id, Date.UTC(y, 1, 2, 18, 30)).run();
    expect(await (await call("/board/updates", { cookie: c })).text()).toContain("2 Feb, 18:30 UTC");
  });
});

