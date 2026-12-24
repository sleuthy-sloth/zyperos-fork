// Urgent: a maintainer's mark on an open item. Its work goes first in the
// build queue (firstWork in src/control-room.js). Only maintainers see it:
// what everyone reads (the list, the item, a version's page, the card, the
// MCP's reads) never says it, and its history is a table of its own
// (urgent_marks), which src/history.js reads for a maintainer only.
import { html, done } from "./http.js";
import { now } from "./db.js";
import { context } from "./ctx.js";
import { currentPerson } from "./auth/session.js";
import { notFound } from "./pages/layout.js";
import { tr } from "./i18n.js";

export const WHY_MAX = 300;
const OPEN = ["new", "accepted", "progress", "ready"];
const OPEN_SQL = OPEN.map(s => `'${s}'`).join(", ");

// The reason is one line; past the limit it is refused, not cut
function reason(v) {
  const why = String(v ?? "").replace(/[\s\u0000-\u001f\u007f]+/g, " ").trim();
  return why && [...why].length <= WHY_MAX ? why : null;
}

// Set it with a reason, or take it off. Set again, it takes the new reason.
// Its updated_at stays: a new time there would show others that something
// changed
export async function markUrgent(env, person, via, id, on, raw, t = now()) {
  const db = env.DB, r = await db.prepare("SELECT status, urgent FROM requests WHERE id = ?").bind(id).first();
  if (!r) return { error: "Not found." };
  if (!on) {
    await db.batch([
      db.prepare("INSERT INTO urgent_marks (request_id, is_on, person_id, via, created_at) SELECT id, 0, ?, ?, ? FROM requests WHERE id = ? AND urgent = 1").bind(person.id, via, t, id),
      db.prepare("UPDATE requests SET urgent = 0 WHERE id = ?").bind(id),
    ]);
    return { id, urgent: false };
  }
  const why = reason(raw);
  if (!why) return { error: `Say why, in 1 to ${WHY_MAX} characters.`, code: "urgent-why" };
  const [got] = await db.batch([
    db.prepare(`UPDATE requests SET urgent = 1 WHERE id = ? AND status IN (${OPEN_SQL}) RETURNING id`).bind(id),
    db.prepare(`INSERT INTO urgent_marks (request_id, is_on, why, person_id, via, created_at) SELECT id, 1, ?, ?, ?, ? FROM requests WHERE id = ? AND status IN (${OPEN_SQL})`).bind(why, person.id, via, t, id),
  ]);
  return got.results.length ? { id, urgent: true, why } : { error: `#${id} is not open, so nothing on it can go first.` };
}

export async function setUrgent(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const f = await req.formData();
  const r = await markUrgent(env, p, context().via || null, id, f.get("on") === "1", f.get("why"));
  return r.error && !r.code ? notFound() : done(`/board/${id}`, r.code || "saved");
}

// The steps, for the item's history
export const urgentMarks = async (db, id) => (await db.prepare(`SELECT u.id, u.is_on, u.why, u.via, u.created_at, pe.name FROM urgent_marks u LEFT JOIN people pe ON pe.id = u.person_id
  WHERE u.request_id = ? ORDER BY u.created_at, u.id`).bind(id).all()).results;

// The maintainer's field in Manage: a reason sets it, a press takes it off
export function urgentField(r) {
  const act = `/board/${r.id}/urgent`;
  if (r.urgent) return html`<form method="post" action="${act}"><button class="mi">${tr("Not urgent any more")}</button></form>`;
  if (!OPEN.includes(r.status)) return "";
  return html`<form method="post" action="${act}" class="row2"><input type="hidden" name="on" value="1"><label for="urgent">${tr("Urgent")}</label>
<input id="urgent" name="why" maxlength="${WHY_MAX}" required placeholder="${tr("Why")}" title="${tr("Its work goes first in the build queue. Only maintainers see this.")}" autocomplete="off"><button class="btn">${tr("Set")}</button></form>`;
}
