// The Control Room's alarms over time. Which alarm is on is the line's own
// rule (src/control-room.js, line()); this file keeps when each went on and
// off, who handles it, and what they wrote. The Board's timer and each
// accepted machine report write the changes (recordAlarms, there).
//
// A maintainer's tool takes an alarm, writes notes on it and lets it go
// (src/mcp/alarms.js). The holder is a person and their tool's name; only
// the holder writes on it, so a note is always a sign that the holder is at
// work. After 30 minutes with no note another may take it.
import { now, putSetting } from "./db.js";

export const ALARM_KEYS = ["queue", "held", "gates", "checks", "conflicts", "contributors", "review", "flaky", "bot", "reporter", "disk", "machine", "label", "unplanned", "asks", "lost", "device", "kept", "reads"];
// An alarm that comes on again this soon is the same one: a queue that goes
// between 19 and 20 jobs must not lose its holder each time
export const AGAIN_MS = 15 * 60000;
export const QUIET_MS = 30 * 60000, NOTE_MAX = 300, KEEP_DAYS = 90;
const NOTES_SHOWN_MS = 7 * 86400000;
const NEWEST = "SELECT id FROM alarms WHERE key = ? ORDER BY id DESC LIMIT 1";

// The alarms that are on, by key, each with who handles it
export async function openAlarms(db) {
  const rows = (await db.prepare(`SELECT a.*, p.name AS taken_name, m.name AS machine FROM alarms a LEFT JOIN people p ON p.id = a.taken_by
    LEFT JOIN machines m ON m.id = a.machine_id WHERE a.off_at IS NULL`).all()).results;
  return new Map(rows.map(r => [r.key, r]));
}
// The last week's notes, newest first, those of an alarm that is off now too:
// what was done is read after it worked. Kept until there is a newer one, since
// the page reads them each minute and a few are written in a day
const NOTES = "control_room_notes";
export async function alarmNotes(db, t = now()) {
  const r = await db.prepare("SELECT (SELECT MAX(id) FROM alarm_notes) AS id, (SELECT value FROM settings WHERE key = ?) AS value").bind(NOTES).first();
  let kept = null;
  try { kept = JSON.parse(r.value); } catch {}
  if (!kept || kept.id !== r.id) { kept = { id: r.id, notes: await readNotes(db, t) }; await putSetting(db, NOTES, JSON.stringify(kept)); }
  return kept.notes.filter(n => n.at > t - NOTES_SHOWN_MS);
}
async function readNotes(db, t) {
  const notes = (await db.prepare("SELECT alarm_id, step, via, note, created_at AS at FROM alarm_notes WHERE created_at > ? ORDER BY created_at DESC, id DESC LIMIT 200").bind(t - NOTES_SHOWN_MS).all()).results;
  if (!notes.length) return [];
  // Their alarms once each, not one for every note
  const keys = new Map((await db.prepare(`SELECT id, key FROM alarms WHERE id IN (${[...new Set(notes.map(n => n.alarm_id))].join(",")})`).all()).results.map(a => [a.id, a.key]));
  return notes.map(({ alarm_id, ...n }) => ({ ...n, key: keys.get(alarm_id) }));
}

// Write what changed: list is every alarm as the line has it, read at t.
// Two reads can end in the other order (the timer and a report, two
// machines): one never undoes what a later one wrote.
export async function writeAlarms(db, list, open, t) {
  const steps = [];
  for (const a of list) {
    if (a.on && !open.has(a.key)) steps.push(db.prepare(`UPDATE alarms SET off_at = NULL WHERE id = (${NEWEST}) AND off_at BETWEEN ? AND ?`).bind(a.key, t - AGAIN_MS, t), db.prepare(`INSERT INTO alarms (key, machine_id, on_since) SELECT ?1, (SELECT id FROM machines WHERE id = ?2), ?3
      WHERE NOT EXISTS (SELECT 1 FROM alarms WHERE key = ?1 AND (off_at IS NULL OR off_at > ?3))`).bind(a.key, a.machine ?? null, t));
    if (!a.on && open.has(a.key)) steps.push(db.prepare("UPDATE alarms SET off_at = ?1 WHERE key = ?2 AND off_at IS NULL AND on_since <= ?1").bind(t, a.key));
  }
  if (steps.length) await db.batch(steps);
}

// A note is one line; past the limit it is refused, not cut
function oneNote(v) {
  const note = String(v ?? "").replace(/[\s\u0000-\u001f\u007f]+/g, " ").trim();
  if (!note) return { error: "Write a note: what you found, or what you do." };
  return [...note].length > NOTE_MAX ? { error: `A note is at most ${NOTE_MAX} characters.` } : { note };
}
const newest = (db, key) => db.prepare(`SELECT a.*, p.name AS taken_name FROM alarms a LEFT JOIN people p ON p.id = a.taken_by WHERE a.id = (${NEWEST})`).bind(key).first();
const mins = ms => { const m = Math.max(0, Math.floor(ms / 60000)); return m === 1 ? "1 minute" : `${m} minutes`; };
const heldBy = (a, t) => `${a.taken_client} (${a.taken_name}) holds this alarm. Its last note is ${mins(t - a.note_at)} old: "${a.note}".`;
const checked = (key, raw) => (ALARM_KEYS.includes(key) ? oneNote(raw) : { error: `No such alarm. The keys: ${ALARM_KEYS.join(", ")}.` });
const shown = a => ({ key: a.key, on: a.off_at == null, since: new Date(a.on_since).toISOString(), taken_by: a.taken_name || null, taken_client: a.taken_client || null, note: a.note });

export async function takeAlarm(env, person, client, key, raw, t = now()) {
  const c = checked(key, raw), db = env.DB;
  if (c.error) return c;
  // One statement decides, so of two tools that take it together one gets it
  const [got] = await db.batch([
    db.prepare(`UPDATE alarms SET taken_at = CASE WHEN taken_by = ?1 AND taken_client = ?2 THEN taken_at ELSE ?3 END, taken_by = ?1, taken_client = ?2, note = ?4, note_at = ?3
      WHERE key = ?5 AND off_at IS NULL AND (taken_client IS NULL OR (taken_by = ?1 AND taken_client = ?2) OR note_at <= ?6) RETURNING id`).bind(person.id, client, t, c.note, key, t - QUIET_MS),
    db.prepare(`INSERT INTO alarm_notes (alarm_id, step, person_id, via, note, created_at)
      SELECT id, 'take', ?1, ?2, ?4, ?3 FROM alarms WHERE key = ?5 AND off_at IS NULL AND taken_by = ?1 AND taken_client = ?2 AND note_at = ?3`).bind(person.id, client, t, c.note, key),
  ]);
  const a = await newest(db, key);
  if (got.results.length) return shown(a);
  if (!a || a.off_at != null || !a.taken_client) return { error: "This alarm is not on." };
  return { error: `${heldBy(a, t)} You can take it after 30 minutes with no note.` };
}

// A note, or the last one as it is let go. The alarm may be off by now: the
// holder still says what was done
async function write(env, person, client, key, raw, step, t) {
  const c = checked(key, raw), db = env.DB;
  if (c.error) return c;
  const MINE = `id = (${NEWEST}) AND taken_by = ? AND taken_client = ?`;
  const [, got] = await db.batch([
    db.prepare(`INSERT INTO alarm_notes (alarm_id, step, person_id, via, note, created_at) SELECT id, ?, taken_by, taken_client, ?, ? FROM alarms WHERE ${MINE}`).bind(step, c.note, t, key, person.id, client),
    db.prepare(`UPDATE alarms SET note = ?, note_at = ?${step === "release" ? ", taken_by = NULL, taken_client = NULL, taken_at = NULL" : ""} WHERE ${MINE} RETURNING id`).bind(c.note, t, key, person.id, client),
  ]);
  const a = await newest(db, key);
  if (got.results.length) return shown(a);
  return { error: a && a.taken_client ? heldBy(a, t) : "You do not hold this alarm. Take it first, with take_alarm." };
}
export const noteAlarm = (env, person, client, key, raw, t = now()) => write(env, person, client, key, raw, "note", t);
export const releaseAlarm = (env, person, client, key, raw, t = now()) => write(env, person, client, key, raw, "release", t);

// Once a day: what went off long ago goes, with its notes
export const dropOldAlarms = (db, t = now()) => db.batch([
  db.prepare("DELETE FROM alarm_notes WHERE alarm_id IN (SELECT id FROM alarms WHERE off_at < ?)").bind(t - KEEP_DAYS * 86400000),
  db.prepare("DELETE FROM alarms WHERE off_at < ?").bind(t - KEEP_DAYS * 86400000),
]);
