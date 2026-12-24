// The Events extension (SEP-3415, io.modelcontextprotocol/events) on MCP
// 2026-07-28: one event, board.activity, what others did on the person's
// items (claimed, marked Interested, followed or posted), by poll
// (events/poll) and by push (events/stream, an SSE stream). No webhooks.
// A cursor is the place after the last occurrence sent: its time and id,
// in the order the occurrences are sent.
import { NOTE } from "./tools.js";
import { unlimited } from "../limits.js";
import { saving, midnight } from "../reads.js";

export const EVENTS_EXT = "io.modelcontextprotocol/events";
const NAME = "board.activity";
const DAY = 86400000, MAX_BACK = 7 * DAY;
const EVENT = {
  name: NAME,
  description: "Something others did on your Board items (claimed, marked Interested, followed or posted): a comment, logs or a picture added, a status step or a pull request, a new person interested. " + NOTE,
  delivery: ["poll", "push"],
  inputSchema: { type: "object", properties: {}, additionalProperties: false },
  payloadSchema: { type: "object", required: ["itemId", "itemTitle", "url", "kind", "text"], properties: {
    itemId: { type: "integer" }, itemTitle: { type: "string" }, url: { type: "string" },
    kind: { type: "string", enum: ["comment", "logs", "picture", "step", "interested"] },
    who: { type: ["string", "null"] }, text: { type: "string" } } },
};

export const eventsList = () => ({ events: [EVENT] });

const enc = c => btoa(JSON.stringify(c)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
function dec(s) {
  try {
    const c = JSON.parse(atob(String(s).replace(/-/g, "+").replace(/_/g, "/")));
    return Number.isFinite(c.t) && typeof c.s === "string" ? c : null;
  } catch { return null; }
}

// The occurrences after a cursor, up to `until`, oldest first; others'
// doings only, hidden comments, blocked people and hidden items left out
async function after(env, personId, cur, until, max) {
  const MINE = `SELECT request_id FROM claim_people WHERE person_id = ?1 UNION SELECT request_id FROM interest WHERE person_id = ?1
    UNION SELECT request_id FROM follows WHERE person_id = ?1 UNION SELECT id FROM requests WHERE person_id = ?1`;
  return (await env.DB.prepare(`SELECT a.*, r.title FROM (
      SELECT 'c' || c.id AS sid, c.request_id AS rid, c.created_at AS at, 'comment' AS kind, pe.name AS who, c.body AS text FROM comments c JOIN people pe ON pe.id = c.person_id
        WHERE c.request_id IN (${MINE}) AND c.person_id != ?1 AND c.hidden = 0 AND pe.blocked = 0
      UNION ALL SELECT 'm' || m.key, m.request_id, m.created_at, CASE m.kind WHEN 'log' THEN 'logs' ELSE 'picture' END, pe.name,
          CASE m.kind WHEN 'log' THEN 'Added logs' ELSE 'Added a picture or video' END
        FROM media m JOIN people pe ON pe.id = m.person_id WHERE m.request_id IN (${MINE}) AND m.person_id != ?1 AND (m.comment_id IS NULL OR m.kind = 'log') AND pe.blocked = 0
      UNION ALL SELECT 'e' || e.id, e.request_id, e.created_at, 'step', NULL, e.text FROM events e
        WHERE e.request_id IN (${MINE}) AND (e.person_id IS NULL OR e.person_id != ?1)
      UNION ALL SELECT 'i' || i.request_id || '.' || i.person_id, i.request_id, i.created_at, 'interested', pe.name, 'Marked Interested'
        FROM interest i JOIN people pe ON pe.id = i.person_id WHERE i.request_id IN (${MINE}) AND i.person_id != ?1 AND pe.blocked = 0
    ) a JOIN requests r ON r.id = a.rid
    WHERE r.status NOT IN ('hidden', 'draft') AND (a.at > ?2 OR (a.at = ?2 AND a.sid > ?3)) AND a.at <= ?4
    ORDER BY a.at, a.sid LIMIT ?5`).bind(personId, cur.t, cur.s, until, max).all()).results;
}
const occurrence = (env, x) => ({ eventId: x.sid, name: NAME, timestamp: new Date(x.at).toISOString(), data: {
  itemId: x.rid, itemTitle: x.title, url: `${env.ORIGIN}/board/${x.rid}`, kind: x.kind, who: x.who || null,
  text: x.kind === "comment" ? String(x.text).split(/\r?\n/)[0].slice(0, 200) : String(x.text) } });

// Occurrences are read up to a moment in the past (MCP_EVENTS_SETTLE_MS),
// so one written in the same millisecond as a read is not skipped
const settled = env => Date.now() - (env.MCP_EVENTS_SETTLE_MS !== undefined ? Number(env.MCP_EVENTS_SETTLE_MS) : 1000);

// Checks shared by poll and stream: the event's name, its arguments and the
// cursor, as SEP-3415's errors
function start(p) {
  if (p.name !== NAME) return { error: { code: -32023, message: `No event called ${String(p.name).slice(0, 60)}.`, data: { kind: "event" } } };
  if (p.arguments !== undefined && (typeof p.arguments !== "object" || p.arguments === null || Object.keys(p.arguments).length))
    return { error: { code: -32602, message: "board.activity takes no arguments." } };
  const floor = Date.now() - Math.min(MAX_BACK, Number(p.maxAgeMs) > 0 ? Number(p.maxAgeMs) : MAX_BACK);
  if (p.cursor === null || p.cursor === undefined) return { fromNow: true, floor };
  const cur = dec(p.cursor);
  if (!cur) return { error: { code: -32602, message: "That cursor is not one of this server's." } };
  return cur.t < floor ? { cur: { t: floor, s: "" }, truncated: true } : { cur, truncated: false };
}

export async function eventsPoll(env, person, p) {
  const s = start(p);
  if (s.error) return s;
  const until = settled(env);
  // While the day's reads are saved (src/reads.js) nothing is looked for: the cursor stays, so nothing is missed
  if (!s.fromNow && await saving(env)) return { events: [], cursor: enc(s.cur), truncated: s.truncated, hasMore: false, nextPollMs: midnight(Date.now()) - Date.now() };
  if (s.fromNow) return { events: [], cursor: enc({ t: until, s: "" }), truncated: false, hasMore: false, nextPollMs: 60000 };
  const max = Math.min(100, Math.max(1, Number(p.maxEvents) || 50));
  const rows = await after(env, person.id, s.cur, until, max + 1);
  const more = rows.length > max, sent = rows.slice(0, max);
  const last = sent.at(-1);
  return { events: sent.map(x => occurrence(env, x)), cursor: enc(more ? { t: last.at, s: last.sid } : { t: until, s: "" }),
    truncated: s.truncated, hasMore: more, nextPollMs: more ? 0 : 60000 };
}

// A stream as SSE: active first, each occurrence as it is written (checked
// every MCP_EVENTS_TICK_MS), a heartbeat when nothing else went for the
// granted interval, and after MCP_STREAM_MS the closing result (the client
// opens a new one with the last cursor)
// At most MAX_STREAMS open at once a person (a maintainer has no count): each open stream is a row in
// mcp_rate with its end, so one that dies without closing frees its place
const MAX_STREAMS = 3;
export async function eventsStream(env, person, p, rpcId) {
  const s = start(p);
  if (s.error) return s;
  const tick = Number(env.MCP_EVENTS_TICK_MS) || 15000, life = Number(env.MCP_STREAM_MS) || 15 * 60000;
  const slot = `stream:${person.id}:${crypto.randomUUID()}`;
  // The count and the claim in one statement, so streams opened at once cannot both pass
  const got = await env.DB.prepare(`INSERT INTO mcp_rate (k, n, until) SELECT ?1, 1, ?2
      WHERE (SELECT COUNT(*) FROM mcp_rate WHERE k LIKE ?3 AND until > ?4) < ?5 RETURNING k`)
    .bind(slot, Date.now() + life + 60000, `stream:${person.id}:%`, Date.now(), unlimited(person) ? 1e9 : MAX_STREAMS).first();
  if (!got) return { error: { code: -32025, message: `${MAX_STREAMS} event streams are open for you already. Close one first.`, data: { limit: MAX_STREAMS } } };
  const minHb = Number(env.MCP_HEARTBEAT_MIN_MS) || 5000;
  const hb = Math.max(minHb, Math.min(60000, Number(p.heartbeatMs) || 30000));
  const meta = { "io.modelcontextprotocol/subscriptionId": rpcId };
  const { readable, writable } = new TransformStream();
  const w = writable.getWriter(), te = new TextEncoder();
  const send = o => w.write(te.encode(`event: message\ndata: ${JSON.stringify(o)}\n\n`));
  const note = (method, params) => send({ jsonrpc: "2.0", method, params: { ...params, _meta: meta } });
  (async () => {
    try {
      let cur = s.fromNow ? { t: settled(env), s: "" } : s.cur;
      await note("notifications/events/active", { cursor: enc(cur), truncated: !!s.truncated, heartbeatMs: hb });
      let quietSince = Date.now();
      const end = Date.now() + life;
      while (Date.now() < end) {
        await new Promise(r => setTimeout(r, Math.min(tick, Math.max(1, end - Date.now()))));
        const until = settled(env);
        // While the day's reads are saved it keeps its place, and tells of what came when they are not
        const paused = await saving(env), rows = paused ? [] : await after(env, person.id, cur, until, 100);
        for (const x of rows) {
          cur = { t: x.at, s: x.sid };
          await note("notifications/events/event", { ...occurrence(env, x), cursor: enc(cur) });
          quietSince = Date.now();
        }
        if (!paused && rows.length < 100) cur = { t: Math.max(cur.t, until), s: cur.t >= until ? cur.s : "" };
        if (Date.now() - quietSince >= hb) { await note("notifications/events/heartbeat", { cursor: enc(cur) }); quietSince = Date.now(); }
      }
      await send({ jsonrpc: "2.0", id: rpcId, result: { resultType: "complete", _meta: meta } });
    } catch {
      // The client went away: nothing more to send
    } finally {
      try { await w.close(); } catch {}
      await env.DB.prepare("DELETE FROM mcp_rate WHERE k = ?").bind(slot).run().catch(() => {});
    }
  })();
  return new Response(readable, { headers: { "content-type": "text/event-stream", "cache-control": "no-store" } });
}
