// What happened on a person's items (claimed, marked Interested, followed or
// posted): comments, logs and pictures, steps, new people interested. Others'
// doings only, with hidden comments and blocked people left out. For the tool
// activity (src/mcp/tools.js) and the event board.activity (src/mcp/events.js).
//
// It is found in one of two ways, which give the same:
// - by time, for the last SOON_MS, as a tool that asks often needs: what
//   happened since on the whole Board, less what is not on this person's items;
// - by item, for a longer look back: the person's items once, then each one's
//   own, by its index with the time in it.
// Each part is cut by its own time and limit, and they are joined here: SQLite
// would build the whole union before it cuts, and D1 counts each row it sorts.
const SOON_MS = 6 * 3600000;

const HUMAN = "CROSS JOIN people pe ON pe.id = x.person_id", SHOWN = "x.person_id != ?1 AND pe.blocked = 0";
const PARTS = [
  { table: "comments", byTime: "comments_at", byItem: "comments_request", sid: "'c' || x.id", kind: "'comment'", who: "pe.name", text: "x.body", join: HUMAN, where: `${SHOWN} AND x.hidden = 0` },
  { table: "media", byTime: "media_at", byItem: "media_request", sid: "'m' || x.key", kind: "CASE x.kind WHEN 'log' THEN 'logs' ELSE 'picture' END", who: "pe.name", text: "CASE x.kind WHEN 'log' THEN 'Added logs' ELSE 'Added a picture or video' END", join: HUMAN, where: `${SHOWN} AND (x.comment_id IS NULL OR x.kind = 'log')` },
  { table: "events", byTime: "events_at", byItem: "events_request", sid: "'e' || x.id", kind: "'step'", who: "NULL", text: "x.text", join: "", where: "(x.person_id IS NULL OR x.person_id != ?1)" },
  // Its key is the item and the person, and an item has few
  { table: "interest", byTime: "interest_at", byItem: "sqlite_autoindex_interest_1", sid: "'i' || x.request_id || '.' || x.person_id", kind: "'interested'", who: "pe.name", text: "'Marked Interested'", join: HUMAN, where: SHOWN },
];
const MINE = `SELECT request_id AS id FROM claim_people WHERE person_id = ?1 UNION ALL SELECT request_id FROM interest WHERE person_id = ?1
  UNION ALL SELECT request_id FROM follows WHERE person_id = ?1 UNION ALL SELECT id FROM requests WHERE person_id = ?1`;
const IS_MINE = `(EXISTS (SELECT 1 FROM follows WHERE request_id = x.request_id AND person_id = ?1) OR EXISTS (SELECT 1 FROM requests WHERE id = x.request_id AND person_id = ?1)
  OR EXISTS (SELECT 1 FROM interest WHERE request_id = x.request_id AND person_id = ?1) OR EXISTS (SELECT 1 FROM claim_people WHERE request_id = x.request_id AND person_id = ?1))`;

// [{ sid, rid, at, kind, who, text }]: what came after `from`, at most max.
// Newest first; or oldest first with a cursor { t, s } (after that moment, or
// in it and after that sid) up to the moment `until`, of the items that are
// shown, each with its title
export async function happened(db, personId, { from, cursor = null, until = 0, max }) {
  const at = cursor ? cursor.t : from, soon = Date.now() - at <= SOON_MS;
  const ids = soon ? null : [...new Set((await db.prepare(MINE).bind(personId).all()).results.map(r => r.id))].sort((a, b) => a - b);
  if (ids && !ids.length) return [];
  const mine = soon ? IS_MINE : `x.request_id IN (${ids.join(",")})`;
  const time = cursor ? "x.created_at >= ?2 AND x.created_at <= ?4 AND (x.created_at > ?2 OR sid > ?5)" : "x.created_at > ?2";
  const order = cursor ? "x.created_at, sid" : "x.created_at DESC";
  const parts = await db.batch(PARTS.map(p => db.prepare(`SELECT ${p.sid} AS sid, x.request_id AS rid, x.created_at AS at, ${p.kind} AS kind, ${p.who} AS who, ${p.text} AS text${cursor ? ", r.title" : ""}
      FROM ${p.table} x INDEXED BY ${soon ? p.byTime : p.byItem} ${p.join} ${cursor ? "CROSS JOIN requests r ON r.id = x.request_id" : ""}
      WHERE ${time} AND ${p.where} AND ${mine}${cursor ? " AND r.status NOT IN ('hidden', 'draft')" : ""} ORDER BY ${order} LIMIT ?3`).bind(personId, at, max, ...(cursor ? [until, cursor.s] : []))));
  const all = parts.flatMap(r => r.results);
  return all.sort(cursor ? (a, b) => a.at - b.at || (a.sid < b.sid ? -1 : 1) : (a, b) => b.at - a.at).slice(0, max);
}
