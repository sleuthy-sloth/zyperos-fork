// The Board's MCP endpoint (/board/mcp): MCP over HTTP, without a stream
// except to ask for a confirmation (src/mcp/approve.js). OAuth checked the
// token before a request reaches it: ctx.props holds { personId, client },
// ctx.auth the granted scopes. Every call loads the person again, so a block
// or a lost role counts at once.
import { now, dbRefused } from "../db.js";
import { withContext } from "../ctx.js";
import { currentPerson } from "../auth/session.js";
import { TOOLS, NOTE } from "./tools.js";
import { answerElicit } from "./approve.js";
import { EVENTS_EXT, eventsList, eventsPoll, eventsStream } from "./events.js";
import { unlimited } from "../limits.js";
import { saving, SAVES } from "../reads.js";

const MAX_BODY = 256 * 1024;
const VERSIONS = ["2025-06-18", "2025-11-25", "2025-03-26"];
// 2026-07-28: no handshake; each request carries its version and the
// client's capabilities in _meta (modern(), below)
const MODERN = ["2026-07-28"];
const SERVER_INFO = { name: "zyperos-board", title: "ZyperOS Board", version: "1.0.0" };
const PER_MINUTE = 60, WRITES_PER_HOUR = 30;

const reply = (id, result, extra = {}) => Response.json({ jsonrpc: "2.0", id, result }, extra);
const fail = (id, code, message, status = 200) => Response.json({ jsonrpc: "2.0", id: id ?? null, error: { code, message } }, { status });

// The person behind the token, as the website sees them now
export const personFor = (env, id) => withContext({ actAs: id }, () => currentPerson(new Request(env.ORIGIN + "/board"), env));

// Counts in D1: one key a window
const bump = (db, k, until) => db.prepare("INSERT INTO mcp_rate (k, n, until) VALUES (?, 1, ?) ON CONFLICT(k) DO UPDATE SET n = n + 1 RETURNING n, until").bind(k, until).first();
export async function limit(env, who, write) {
  const t = now(), minute = Math.floor(t / 60000), hour = Math.floor(t / 3600000);
  const c = await bump(env.DB, `c:${who}:${minute}`, (minute + 1) * 60000);
  if (c.n > PER_MINUTE) return `Too many calls. Try again in ${Math.ceil((c.until - t) / 1000)} s.`;
  if (write) {
    const w = await bump(env.DB, `w:${who}:${hour}`, (hour + 1) * 3600000);
    if (w.n > WRITES_PER_HOUR) return `Too many changes this hour. Try again in ${Math.ceil((w.until - t) / 60000)} min.`;
  }
  return null;
}

function allowed(t, person, scope) {
  if (!scope.includes(t.scope === "read" ? "board:read" : t.scope === "approve" ? "board:approve" : "board:write")) return false;
  if (t.maint && !person.roles.has("maint")) return false;
  if (t.dev && !person.roles.has("dev")) return false;
  return true;
}

export const mcp = {
  async fetch(req, env, ctx) {
    if (req.method !== "POST") return new Response(null, { status: 405, headers: { allow: "POST" } });
    // Read at most MAX_BODY bytes, whatever the request says its length is
    const len = Number(req.headers.get("content-length") || 0);
    let text = null;
    if (len <= MAX_BODY && req.body) {
      const reader = req.body.getReader(), parts = [];
      let got = 0;
      for (;;) {
        const { done, value } = await reader.read();
        if (done) break;
        got += value.length;
        if (got > MAX_BODY) { reader.cancel(); parts.length = 0; got = -1; break; }
        parts.push(value);
      }
      if (got >= 0) {
        // One buffer, filled once
        const buf = new Uint8Array(got);
        let o = 0;
        for (const part of parts) { buf.set(part, o); o += part.length; }
        text = new TextDecoder().decode(buf);
      }
    } else if (!req.body) text = "";
    if (text === null) return fail(null, -32600, "The request is too large.", 413);
    let msg;
    try { msg = JSON.parse(text); } catch { return fail(null, -32700, "Not JSON.", 400); }
    if (Array.isArray(msg)) return fail(null, -32600, "Batches are not supported.");
    if (!msg || typeof msg !== "object" || msg.jsonrpc !== "2.0") return fail(null, -32600, "Not a JSON-RPC 2.0 message.");
    const { personId, client } = ctx.props || {};
    const scope = (ctx.auth && ctx.auth.scope) || [];
    const sid = req.headers.get("mcp-session-id") || "";
    // A response from the client: an answer to a confirmation this server asked
    if (msg.method === undefined && msg.id !== undefined && ("result" in msg || "error" in msg)) {
      await answerElicit(env, sid, personId, msg, (ctx.auth && ctx.auth.clientId) || "");
      return new Response(null, { status: 202 });
    }
    if (typeof msg.method !== "string") return fail(msg.id, -32600, "No method.");
    if (msg.id === undefined || msg.id === null) return new Response(null, { status: 202 });
    const person = await personFor(env, personId);
    if (!person || person.blocked) return fail(msg.id, -32001, "This account cannot use the Board's tools.", 403);
    const p = msg.params || {};
    const name = String(client || "a tool").slice(0, 60);
    // Every call counts toward the minute's limit; changes also toward the
    // hour's. A maintainer's tools have neither: their public changes wait as
    // drafts for their own OK
    const t0 = TOOLS.find(x => msg.method === "tools/call" && x.name === p.name);
    const busy = unlimited(person) ? null : await limit(env, `${person.id}:${(ctx.auth && ctx.auth.clientId) || name}`, !!(t0 && t0.scope !== "read"));
    if (busy) return msg.method === "tools/call" ? reply(msg.id, { isError: true, content: [{ type: "text", text: busy }] }) : fail(msg.id, -32002, busy);
    const meta = (p && typeof p._meta === "object" && p._meta) || {};
    if (meta["io.modelcontextprotocol/protocolVersion"] !== undefined || msg.method === "server/discover" || MODERN.includes(req.headers.get("mcp-protocol-version")))
      return modern(req, env, ctx, msg, p, meta, person, scope, name);
    switch (msg.method) {
      case "initialize": {
        const id = crypto.randomUUID();
        // 2: the tool opens links (approving needs one); 1: forms only; 0: none
        const el = p.capabilities && p.capabilities.elicitation;
        const asks = !el ? 0 : el.url ? 2 : 1;
        const version = VERSIONS.includes(p.protocolVersion) ? p.protocolVersion : VERSIONS[0];
        await env.DB.prepare("INSERT INTO mcp_sessions (id, person_id, client, client_id, elicitation, protocol, created_at, last_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?)")
          .bind(id, person.id, name, String((ctx.auth && ctx.auth.clientId) || ""), asks, version, now(), now()).run();
        return reply(msg.id, {
          protocolVersion: version,
          capabilities: { tools: { listChanged: false } },
          serverInfo: { name: "zyperos-board", title: "ZyperOS Board", version: "1.0.0" },
          instructions: `The ZyperOS Board at ${env.ORIGIN}/board. You act as ${person.name}, with their rights on the website. ${NOTE}`
            + (person.roles.has("maint") ? " Public changes (comments, posts, accept, close, merge, questions) become drafts that wait for this maintainer's OK." : ""),
        }, { headers: { "mcp-session-id": id } });
      }
      case "ping": return reply(msg.id, {});
      case "tools/list":
        return reply(msg.id, { tools: TOOLS.filter(t => allowed(t, person, scope)).map(t => ({ name: t.name, title: t.title, description: t.description, inputSchema: t.input, annotations: { readOnlyHint: t.scope === "read" } })) });
      case "tools/call": {
        const t = TOOLS.find(x => x.name === p.name);
        if (!t || !allowed(t, person, scope)) return fail(msg.id, -32602, "No such tool for this sign-in.");
        const s = sid ? await env.DB.prepare("SELECT * FROM mcp_sessions WHERE id = ? AND person_id = ?").bind(sid, person.id).first() : null;
        if (s) await env.DB.prepare("UPDATE mcp_sessions SET last_at = ? WHERE id = ?").bind(now(), sid).run();
        const out = await callTool(env, ctx, person, name, s, scope, t, p, msg.id);
        return out instanceof Response ? out : reply(msg.id, out);
      }
      default: return fail(msg.id, -32601, "No such method.");
    }
  },
};

// A tool's call, for both eras: its result, or a Response it made itself
async function callTool(env, ctx, person, name, session, scope, t, p, rpcId) {
  try {
    if (t.polled && await saving(env)) return { isError: true, content: [{ type: "text", text: SAVES }] };
    const out = await t.run({ env, ctx, person, client: name, session, scope, args: p.arguments && typeof p.arguments === "object" ? p.arguments : {}, rpcId });
    if (out instanceof Response) return out;
    if (out && out.error) return { isError: true, content: [{ type: "text", text: out.error }] };
    const data = { note: NOTE, ...out };
    return { content: [{ type: "text", text: JSON.stringify(data, null, 1) }], structuredContent: data };
  } catch (e) {
    // The whole Board's answer (src/soft.js), which says until when
    if (dbRefused(e)) throw e;
    return { isError: true, content: [{ type: "text", text: "That did not work. Try again later." }] };
  }
}

// MCP 2026-07-28 (SEP-2575): no initialize and no session. Each request
// names its version in _meta and in the MCP-Protocol-Version header, which
// must agree, and declares the client's capabilities; each result says
// resultType and the server. The Events extension (SEP-3415) is offered
// here only: board.activity by poll and by stream (src/mcp/events.js).
const failM = (id, code, message, status = 400, data) => Response.json({ jsonrpc: "2.0", id: id ?? null, error: { code, message, ...(data ? { data } : {}) } }, { status });
async function modern(req, env, ctx, msg, p, meta, person, scope, name) {
  const v = meta["io.modelcontextprotocol/protocolVersion"];
  if (typeof v !== "string") return failM(msg.id, -32602, "Each request names its protocol version in _meta.");
  if (req.headers.get("mcp-protocol-version") !== v) return failM(msg.id, -32020, "The MCP-Protocol-Version header does not match _meta.");
  if (!MODERN.includes(v)) return failM(msg.id, -32022, "Unsupported protocol version", 400, { supported: [...MODERN, ...VERSIONS], requested: v });
  const caps = meta["io.modelcontextprotocol/clientCapabilities"];
  if (!caps || typeof caps !== "object") return failM(msg.id, -32602, "Each request declares the client's capabilities in _meta.");
  const hm = req.headers.get("mcp-method"), hn = req.headers.get("mcp-name");
  if ((hm && hm !== msg.method) || (hn && p.name !== undefined && hn !== String(p.name))) return failM(msg.id, -32020, "The Mcp-Method or Mcp-Name header does not match the request.");
  const done = (result, extra) => reply(msg.id, { resultType: "complete", ...result, _meta: { "io.modelcontextprotocol/serverInfo": SERVER_INFO, ...(result._meta || {}) } }, extra);
  switch (msg.method) {
    case "server/discover":
      return done({ supportedVersions: [...MODERN, ...VERSIONS], capabilities: { tools: { listChanged: false }, extensions: { [EVENTS_EXT]: {} } },
        instructions: `The ZyperOS Board at ${env.ORIGIN}/board. You act as ${person.name}, with their rights on the website. ${NOTE}`
          + (person.roles.has("maint") ? " Public changes (comments, posts, accept, close, merge, questions) become drafts that wait for this maintainer's OK." : "")
          + " The event board.activity tells what others did on your items.",
        ttlMs: 3600000, cacheScope: "private" });
    case "ping": return done({});
    case "tools/list":
      return done({ tools: TOOLS.filter(t => allowed(t, person, scope)).map(t => ({ name: t.name, title: t.title, description: t.description, inputSchema: t.input, annotations: { readOnlyHint: t.scope === "read" } })) });
    case "tools/call": {
      const t = TOOLS.find(x => x.name === p.name);
      if (!t || !allowed(t, person, scope)) return failM(msg.id, -32602, "No such tool for this sign-in.", 200);
      const out = await callTool(env, ctx, person, name, null, scope, t, p, msg.id);
      return out instanceof Response ? out : done(out);
    }
    case "events/list":
      if (!scope.includes("board:read")) return failM(msg.id, -32024, "This sign-in cannot read the Board.", 403);
      return done(eventsList());
    case "events/poll": case "events/stream": {
      if (!scope.includes("board:read")) return failM(msg.id, -32024, "This sign-in cannot read the Board.", 403);
      const out = msg.method === "events/poll" ? await eventsPoll(env, person, p) : await eventsStream(env, person, p, msg.id);
      if (out instanceof Response) return out;
      if (out.error) return failM(msg.id, out.error.code, out.error.message, 200, out.error.data);
      return done(out);
    }
    default: return failM(msg.id, -32601, "No such method.", 404);
  }
}

