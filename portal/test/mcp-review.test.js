// Fixes from the MCP security review.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { toolToken, rpc, session, tool } from "./oauth-helpers.js";
import { exactChange, runDraft } from "../src/mcp/drafts.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
async function maintTool() {
  const [m, mid] = await signedIn("tarik", { github: "tarikbc", maint: true });
  const tok = await toolToken(m); const s = await session(tok);
  return { m, mid, tok, sid: s.id };
}

describe("the confirmation text", () => {
  it("escapes invisible line and direction characters", () => {
    const t = exactChange("comment", { id: 1, body: "a\u2028b\u202ec\u0085d" });
    expect(t).not.toMatch(/[\u2028\u202e\u0085]/);
    expect(t).toContain("\\u2028");
  });
  it("shows every hidden character as a code: zero-width, soft hyphen, variation selectors, controls, tag characters", () => {
    const t = exactChange("comment", { id: 1, body: "a\u200bb\u00adc\ufe0fd\u0007e\u{E0041}\u{E0042}f\u2060g\u034fh\r" });
    expect(t).not.toMatch(/[\u200b\u00ad\ufe0f\u0007\u2060\u034f\r]|[\u{E0000}-\u{E007F}]/u);
    for (const c of ["\\u200b", "\\u00ad", "\\ufe0f", "\\u0007", "\\u{e0041}", "\\u2060", "\\u034f", "\\r"]) expect(t).toContain(c);
  });
  it("keeps line breaks and tabs as they are on the card", async () => {
    const { mid, m } = await maintTool();
    const id = await request({ status: "accepted" });
    const d = (await env.DB.prepare("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, request_id, created_at) VALUES (?, 'x', 'comment', ?, 's', ?, 1) RETURNING id")
      .bind(mid, JSON.stringify({ id, body: "One\n\tTwo\u200b" }), id).first()).id;
    const page = await (await call(`/board/inbox/sessions/${d}/approve`, { cookie: m })).text();
    expect(page).toContain('<blockquote class="exact">One\n\tTwo\\u200b</blockquote>');
  });
  it("a Done means line and a tick in one call are refused: the tick would run unseen", async () => {
    const { tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    const r = await tool(tok, sid, "done_item", { id, add: "Boots on the R36S", tick: 1 });
    expect(JSON.stringify(r)).toContain("one call each");
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM mcp_drafts").first()).n).toBe(0);
  });
  it("a waiting draft with a tick shows it", () => {
    expect(exactChange("done_item", { id: 3, add: "Boots", tick: 2 })).toContain("Ticks line: 2");
  });
  it("the drafts list shows each draft's short values too (what it asks for, the line it ticks)", async () => {
    const { mid, m } = await maintTool();
    const id = await request({ status: "accepted" });
    await env.DB.prepare("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, request_id, created_at) VALUES (?, 'x', 'ask_reporter', ?, 's', ?, 1)")
      .bind(mid, JSON.stringify({ id, needs: ["logs", "board"], note: "Which board?" }), id).run();
    const page = await (await call("/board/inbox/sessions", { cookie: m })).text();
    expect(page).toContain('<p class="small">Asks for: logs, board</p>');
  });
  it("an old draft with a value that does not clean runs nothing it did not show", async () => {
    const { mid } = await maintTool();
    const id = await request({ status: "accepted" });
    const d = (await env.DB.prepare("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, request_id, created_at) VALUES (?, 'x', 'comment', ?, 's', ?, 1) RETURNING id")
      .bind(mid, JSON.stringify({ id: `${id}e0`, body: "Hi" }), id).first()).id;
    expect(exactChange("comment", { id: `${id}e0`, body: "Hi" })).toContain(`Item: #${id}`);
  });
});

describe("Done means", () => {
  it("a maintainer's tool adding a line makes a draft; ticking by number is quiet and ticks that line", async () => {
    const { tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    for (const [t, pos] of [["First", 1], ["Second", 2]]) await env.DB.prepare("INSERT INTO done_items (request_id, text, pos) VALUES (?, ?, ?)").bind(id, t, pos).run();
    const add = await tool(tok, sid, "done_item", { id, add: "Get it at evil.example" });
    expect(add.data.waiting).toBeTruthy();
    expect((await one("SELECT COUNT(*) AS n FROM done_items")).n).toBe(2);
    await tool(tok, sid, "done_item", { id, tick: 2 });
    expect((await one("SELECT ok FROM done_items WHERE text = 'Second'")).ok).toBe(1);
    expect((await one("SELECT ok FROM done_items WHERE text = 'First'")).ok).toBe(0);
  });
});

describe("running drafts", () => {
  it("two approvals at once run a draft once", async () => {
    const { mid, tok, sid } = await maintTool();
    const id = await request({ status: "accepted" });
    await tool(tok, sid, "comment", { id, body: "Once." });
    const d = (await one("SELECT id FROM mcp_drafts")).id;
    const p = { id: mid, roles: new Set(["maint", "dev"]) };
    await Promise.all([runDraft(env, { waitUntil() {} }, p, d), runDraft(env, { waitUntil() {} }, p, d)]);
    expect((await one("SELECT COUNT(*) AS n FROM comments")).n).toBe(1);
  });
});

describe("refusals are refusals", () => {
  it("claiming what someone already claimed says so, not Done", async () => {
    const [a] = await signedIn("dev1", { github: "dev1" }); const [b] = await signedIn("dev2", { github: "dev2" });
    const id = await request({ status: "accepted" });
    const ta = await toolToken(a); const sa = await session(ta);
    await tool(ta, sa.id, "claim", { id });
    const tb = await toolToken(b); const sb = await session(tb);
    expect((await tool(tb, sb.id, "claim", { id })).isError).toBe(true);
  });
  it("Works on an item not ready to test is refused", async () => {
    const [c] = await signedIn("joshua");
    const id = await request({ status: "accepted" });
    const t = await toolToken(c); const s = await session(t);
    expect((await tool(t, s.id, "works", { id })).isError).toBe(true);
  });
});

describe("limits everywhere", () => {
  it("initialize counts toward the minute's calls", async () => {
    const [c] = await signedIn("joshua");
    const t = await toolToken(c);
    let last;
    for (let i = 0; i < 61; i++) last = await rpc(t, "initialize", { protocolVersion: "2025-06-18", capabilities: {} });
    expect(JSON.stringify(await last.json())).toMatch(/Too many calls/);
  });
  it("one address registers at most 20 tools an hour", async () => {
    let last;
    for (let i = 0; i < 21; i++) last = await call("/board/oauth/register", { method: "POST", headers: { "content-type": "application/json", Origin: "", "cf-connecting-ip": "203.0.113.9" },
      body: JSON.stringify({ client_name: "t" + i, redirect_uris: ["http://localhost:5/cb"], token_endpoint_auth_method: "none", grant_types: ["authorization_code"], response_types: ["code"] }) });
    expect(last.status).toBe(400);
  });
});

describe("reaching the session drafts", () => {
  const addDraft = (mid, id) => env.DB.prepare("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, request_id, created_at) VALUES (?, 'Claude Code', 'comment', ?, 'Comment on it', ?, 1)")
    .bind(mid, JSON.stringify({ id, body: "Hi" }), id).run();
  it("To review links them with their count, and the top bar counts them", async () => {
    const { m, mid } = await maintTool();
    const id = await request({ status: "accepted" });
    await addDraft(mid, id);
    const h = await (await call("/board/inbox", { cookie: m })).text();
    expect(h).toContain('<a class="btn pri" href="/board/inbox/sessions">From your sessions · 1</a>');
    expect(h).not.toContain("Nothing to review");
    expect(h).toMatch(/<a class="pill" href="\/board\/inbox" aria-current="page">To review <b>1<\/b><\/a>/);
  });
  it("with none waiting, a quiet link still opens the page", async () => {
    const { m } = await maintTool();
    const h = await (await call("/board/inbox", { cookie: m })).text();
    expect(h).toContain('<a class="small" href="/board/inbox/sessions">From your sessions</a>');
    expect(h).toContain("Nothing to review");
  });
  it("a moderator without drafts of their own sees no sessions link", async () => {
    const [c, id] = await signedIn("mod");
    await env.DB.prepare("UPDATE people SET is_mod = 1, mod_checked_at = ? WHERE id = ?").bind(Date.now(), id).run();
    expect(await (await call("/board/inbox", { cookie: c })).text()).not.toContain("/board/inbox/sessions");
  });
});
