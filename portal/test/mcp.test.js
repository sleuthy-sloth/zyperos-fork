// The MCP endpoint: sessions, the tool list by scope and role, the read
// tools with the website's visibility, limits, and bad requests.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, signedIn, request } from "./helpers.js";
import { toolToken, rpc, session, tool } from "./oauth-helpers.js";

beforeEach(wipe);
const names = async (tok, sid) => (await (await rpc(tok, "tools/list", {}, { session: sid })).json()).result.tools.map(t => t.name);

describe("a session", () => {
  it("initialize answers who it is, and keeps whether the tool shows confirmation forms", async () => {
    const [c, p] = await signedIn("joshua");
    const tok = await toolToken(c);
    const s = await session(tok, { elicitation: {} });
    expect(s.id).toMatch(/^[\w-]{20,}$/);
    expect(s.body.result.serverInfo.name).toBe("zyperos-board");
    expect(s.body.result.protocolVersion).toBe("2025-06-18");
    expect(s.body.result.capabilities.tools).toBeTruthy();
    expect((await env.DB.prepare("SELECT elicitation, person_id FROM mcp_sessions WHERE id = ?").bind(s.id).first())).toEqual({ elicitation: 1, person_id: p });
  });
  it("lists what the person may do: no maintainer tools for a reporter, no approve without its permission", async () => {
    const [c] = await signedIn("joshua");
    const tok = await toolToken(c);
    const s = await session(tok);
    const list = await names(tok, s.id);
    expect(list).toEqual(expect.arrayContaining(["search", "get_item", "my_work", "version", "test_run", "comment", "post"]));
    expect(list).not.toContain("accept");
    expect(list).not.toContain("inbox");
    expect(list).not.toContain("approve");
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const mt = await toolToken(m, { approve: true });
    const ms = await session(mt);
    expect(await names(mt, ms.id)).toEqual(expect.arrayContaining(["accept", "close", "inbox", "approve"]));
  });
});

describe("reading", () => {
  it("search finds what the person sees on the website, and people's words come marked as data", async () => {
    const [c] = await signedIn("joshua");
    await request({ status: "accepted", title: "Wi-Fi drops after sleep" });
    await request({ status: "hidden", title: "Wi-Fi spam hidden" });
    const tok = await toolToken(c); const s = await session(tok);
    const r = await tool(tok, s.id, "search", { q: "wi-fi" }), one = r.data.items[0].id;
    expect((await tool(tok, s.id, "search", { q: `#${one}`, status: "released" })).data.items.map(x => x.id)).toEqual([one]);
    expect(r.data.items.map(i => i.title)).toEqual(["Wi-Fi drops after sleep"]);
    expect(r.data.note).toContain("written by people");
  });
  it("get_item refuses a hidden item to a reporter", async () => {
    const [c] = await signedIn("joshua");
    const id = await request({ status: "hidden" });
    const tok = await toolToken(c); const s = await session(tok);
    const r = await tool(tok, s.id, "get_item", { id });
    expect(r.isError).toBe(true);
  });
  it("a person blocked after allowing the tool is refused on every call", async () => {
    const [c, p] = await signedIn("joshua");
    const tok = await toolToken(c); const s = await session(tok);
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(p).run();
    const r = await tool(tok, s.id, "search", {});
    expect(r.isError || r.error).toBeTruthy();
  });
  it("the 61st call in a minute waits", async () => {
    const [c] = await signedIn("joshua");
    const tok = await toolToken(c); const s = await session(tok);
    let last;
    for (let i = 0; i < 61; i++) last = await tool(tok, s.id, "my_work", {});
    expect(JSON.stringify(last)).toMatch(/Too many calls/);
  });
});

describe("bad requests get a JSON-RPC error, never a crash", () => {
  it("a batch, an unknown method, a body too large, an unknown tool", async () => {
    const [c] = await signedIn("joshua");
    const tok = await toolToken(c); const s = await session(tok);
    const batch = await rpc(tok, null, null, { session: s.id, raw: "[]" });
    expect(batch.status).toBeLessThan(500);
    expect((await batch.json()).error.code).toBe(-32600);
    expect((await (await rpc(tok, "nope", {}, { session: s.id })).json()).error.code).toBe(-32601);
    const big = await rpc(tok, null, null, { session: s.id, raw: JSON.stringify({ jsonrpc: "2.0", id: 1, method: "tools/list", params: { x: "a".repeat(300000) } }) });
    expect(big.status).toBe(413);
    const unknown = await tool(tok, s.id, "drop_tables", {});
    expect(unknown.error || unknown.isError).toBeTruthy();
    expect((await rpc(tok, null, null, { session: s.id, raw: "{not json" })).status).toBe(400);
  });
});
