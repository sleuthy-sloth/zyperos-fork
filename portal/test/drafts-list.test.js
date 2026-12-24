// The drafts list (From your sessions): one box an item, each change's words
// once, in their edit box; Approve all runs an item's changes in order.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
async function maintTool(name = "tarik", github = "tarikbc") {
  const [m, mid] = await signedIn(name, { github, maint: true });
  const tok = await toolToken(m); const s = await session(tok);
  return { m, mid, tok, sid: s.id };
}
const list = async m => (await call("/board/inbox/sessions", { cookie: m })).text();
const answer = (m, form) => call("/board/inbox/sessions", { method: "POST", cookie: m, form });
const times = (t, s) => t.split(s).length - 1;
const ids = async () => (await env.DB.prepare("SELECT id FROM mcp_drafts ORDER BY id").all()).results.map(r => r.id);

describe("the drafts list", () => {
  it("shows a change's words once, in its edit box", async () => {
    const { m, tok, sid } = await maintTool();
    const id = await request({ status: "accepted", kind: "bug" });
    await tool(tok, sid, "ask_reporter", { id, needs: ["logs"], note: "Please send the logs after a quick resume." });
    await tool(tok, sid, "comment", { id, body: "Thanks for testing the three presets." });
    const t = await list(m);
    expect(times(t, "Please send the logs after a quick resume.")).toBe(1);
    expect(times(t, "Thanks for testing the three presets.")).toBe(1);
    expect(t).toContain('<p class="small">Asks for: logs</p>');
    expect(t).toContain("<p><b>Ask the reporter</b></p>");
    expect(t).toContain("<p><b>Comment</b></p>");
  });
  it("puts an item's changes in one box under the item, and another item's in a box of its own", async () => {
    const { m, tok, sid } = await maintTool();
    const id = await request({ status: "new", title: "R36S V12 clone" }), other = await request({ status: "accepted", title: "Sound crackles" });
    await tool(tok, sid, "accept", { id });
    await tool(tok, sid, "comment", { id, body: "I will make a preset for your board." });
    await tool(tok, sid, "comment", { id: other, body: "Which game?" });
    const t = await list(m);
    expect(times(t, 'class="box stack drafts"')).toBe(2);
    expect(t).toContain(`<a href="/board/${id}"><b>#${id}</b> R36S V12 clone</a>`);
    const [first, second] = t.split('class="box stack drafts"').slice(1);
    expect(first).toContain("<p><b>Accept</b></p>");
    expect(first).toContain("I will make a preset for your board.");
    expect(first).toContain("Approve both");
    expect(second).toContain("Which game?");
    expect(second).not.toContain("Approve both");
  });
  it("Approve both runs the item's changes in order, with the edited words", async () => {
    const { m, tok, sid } = await maintTool();
    const id = await request({ status: "new" });
    await tool(tok, sid, "accept", { id });
    await tool(tok, sid, "comment", { id, body: "Draft words." });
    const [a, c] = await ids();
    expect((await answer(m, { action: `all:${a},${c}`, [`body:${c}`]: "Edited words." })).status).toBe(303);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "accepted" });
    expect((await one("SELECT body FROM comments")).body).toBe("Edited words.");
    expect((await env.DB.prepare("SELECT status FROM mcp_drafts ORDER BY id").all()).results.map(r => r.status)).toEqual(["done", "done"]);
  });
  it("Approve all stops at the first change that does not run; it and the rest stay, with why", async () => {
    const { m, tok, sid } = await maintTool();
    const id = await request({ status: "new" });
    await tool(tok, sid, "accept", { id });
    await tool(tok, sid, "comment", { id, body: "Accepted, thanks." });
    const [a, c] = await ids();
    await env.DB.prepare("UPDATE requests SET status = 'accepted' WHERE id = ?").bind(id).run();
    await answer(m, { action: `all:${a},${c}` });
    expect((await one("SELECT status, result FROM mcp_drafts WHERE id = ?", a)).status).toBe("waiting");
    expect((await one("SELECT result FROM mcp_drafts WHERE id = ?", a)).result).toContain("no longer applies");
    expect((await one("SELECT status FROM mcp_drafts WHERE id = ?", c)).status).toBe("waiting");
    expect((await one("SELECT COUNT(*) AS n FROM comments")).n).toBe(0);
    expect(await list(m)).toContain("Last try:");
  });
  it("one change in a box approves or drops alone, with its own edited words", async () => {
    const { m, tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    await tool(tok, sid, "comment", { id, body: "One." });
    await tool(tok, sid, "comment", { id, body: "Two." });
    const [c1, c2] = await ids();
    await answer(m, { action: `approve:${c2}`, [`body:${c1}`]: "Not this one.", [`body:${c2}`]: "Two, edited." });
    expect((await env.DB.prepare("SELECT body FROM comments").all()).results.map(r => r.body)).toEqual(["Two, edited."]);
    await answer(m, { action: `drop:${c1}` });
    expect((await one("SELECT status FROM mcp_drafts WHERE id = ?", c1)).status).toBe("dropped");
  });
  it("a close's reason, which cannot be edited, shows as a quote; with other, its own words", async () => {
    const { m, tok, sid } = await maintTool();
    const id = await request({ status: "accepted" }), id2 = await request({ status: "accepted" });
    await tool(tok, sid, "close", { id, reason: "not_planned" });
    await tool(tok, sid, "close", { id: id2, reason: "other", other: "Same as the panel fix in 1.1.2" });
    const t = await list(m);
    expect(t).toContain('<p class="lbl">Reason</p><blockquote class="exact">Not planned: it does not fit ZyperOS</blockquote>');
    expect(t).toContain('<blockquote class="exact">Same as the panel fix in 1.1.2</blockquote>');
    const [, d2] = await ids();
    expect(await (await call(`/board/inbox/sessions/${d2}/approve`, { cookie: m })).text()).toContain("Same as the panel fix in 1.1.2");
  });
  it("runs only the person's own drafts, whatever the form names", async () => {
    const { tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    await tool(tok, sid, "comment", { id, body: "Mine." });
    const [d] = await ids();
    const [m2] = await signedIn("other", { github: "othermaint", maint: true });
    await answer(m2, { action: `all:${d}` });
    await answer(m2, { action: `drop:${d}` });
    expect((await one("SELECT status FROM mcp_drafts WHERE id = ?", d)).status).toBe("waiting");
    expect((await one("SELECT COUNT(*) AS n FROM comments")).n).toBe(0);
  });
  it("is sent to the form's own address, which its buttons named action hide from the page's script", async () => {
    const { m, tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    await tool(tok, sid, "comment", { id, body: "Which game?" });
    expect(await list(m)).toMatch(/<form method="post" action="\/board\/inbox\/sessions"[^>]*>[\s\S]*<button [^>]*name="action" value="approve:/);
    const js = await (await call("/board/board.js")).text();
    expect(js).toContain('fetch(f.getAttribute("action"), { method: "POST", body, headers: { "x-zb-async": "1" } })');
  });
  it("names each change in the reader's language", async () => {
    const { m, tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    await tool(tok, sid, "comment", { id, body: "Which game?" });
    await tool(tok, sid, "close", { id, reason: "already_done" });
    const t = await list(`${m}; zy_lang=fr`);
    expect(t).toContain("<p><b>Commenter</b></p>");
    expect(t).toContain("<p><b>Fermer</b></p>");
  });
  it("refuses an answer it cannot read", async () => {
    const { m } = await maintTool();
    for (const action of ["", "approve", "approve:1,2", "run:1", "all:x"]) {
      const r = await answer(m, { action });
      expect(r.status, action).toBe(303);
      expect(r.headers.get("set-cookie"), action).toContain("zb_ok=not-done");
    }
  });
});
