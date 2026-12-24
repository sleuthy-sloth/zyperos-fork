// "For you", the Control Room's first lane: one row for each thing that waits
// for the maintainer who looks. This file gathers the rows and puts them in
// order; the words and the buttons are src/pages/for-you.js.
//
// A row is there while its source has it, and goes when the source does not.
// Only a decision is a record made for this lane (src/decisions.js). The
// sources:
// - decision: what a session of theirs asked them, with its answers. It stays,
//   quiet, once it is answered, until the day after it is done. Quiet rows
//   wait for nobody, so the page has them in a fold of their own.
// - pull: a contributor's pull request that waits for us (waitsOf in
//   src/github.js), one row for each pull request. One that this maintainer
//   said "Not yet" to (src/pull-holds.js) is quiet while that counts, and
//   after it the row says why it is back: "new", "old", or "undone".
// - session: an open question of a coding session on this maintainer's own
//   machine, or one that stopped after a step was refused (src/machines.js), when it did not post it as a decision. Level
//   3: only its session takes the answer. After a minute: a permission that
//   is given at once is no row. What it posted as a decision does not wait.
// - draft: the Board changes of this maintainer's tools that wait for an OK,
//   one row for each item, the boxes of /board/inbox/sessions.
// - posts: the new posts that ZyperBot left for a maintainer, one row with
//   their count. A post with a step that waits as a draft is that draft's row.
// - close: a reporter's ask to close an item that others share.
// - alarm: an alarm that is on, whose last note asks this maintainer by name.
//
// A maintainer can have a coordinator: one long-running session that runs
// their other sessions. Their machine says which, and when it last had that
// duty (src/machines.js). While it is on duty the routine rows wait with it
// first (with: "coordinator"), and the rest with the maintainer (with: "you"):
// - a decision and an alarm's note, which are how a row is put to them;
// - a session that asks for a permission or shows a form, which only a person
//   at the machine can answer;
// - the coordinator's own session;
// - a row that waited longer than UP_MS, with up: true.
// With no coordinator on duty every row is the maintainer's.
//
// A new post whose reporter was asked something waits for the reporter, so it
// is in neither list until the answer, or for the days that ZyperBot gives a
// reporter. A draft on it is a step that waits for an OK now, so it is a row.
import { waitingDrafts, boxesOf } from "./mcp/drafts.js";
import { decisionsOf } from "./decisions.js";
import { lapsed } from "./pull-holds.js";
import { waitsFor, ALARM } from "./control-room.js";
import { REPORTER_DAYS } from "./zyperbot-queue.js";

// Who waits, the first thing the order goes by: a contributor, then what
// holds the line, then the rest. Inside each the oldest is first.
export const RANK = { contributor: 0, line: 1, rest: 2 };
export const RANKS = Object.keys(RANK);
// The alarms with the same limit as a red lamp, and a red lamp is what the
// page calls a line that is held. The others are red or amber beside a line
// that moves
const HOLDS = ["queue", "held", "gates"];
// A waiting draft of one of these decides a new post, so To review has no
// second question about it
const DECIDES = ["accept", "merge", "close", "ask_reporter"];
// A coordinator is on duty for this long after its last beat, so a restart of
// the machine or of its watch moves no row
export const DUTY_MS = 90 * 60000;
// A row waits with the coordinator for this long at most
export const UP_MS = 24 * 3600000;
const ROUTINE = ["draft", "posts", "close", "pull", "session"];
// What a session waits for that nobody can answer from another session
const IN_PERSON = ["permission", "form"];

// This maintainer's coordinator on duty now, or null: the newest beat that one
// of their own machines told, silent or not
export function dutyOf(me, machines, t) {
  const c = machines.filter(m => m.person_id === me.id && m.state && m.state.coordinator).map(m => m.state.coordinator).sort((a, b) => Date.parse(b.beat) - Date.parse(a.beat))[0];
  const until = c ? Date.parse(c.beat) + DUTY_MS : 0;
  return until >= t ? { session: c.session, host: c.host, until } : null;
}
const asksReporter = (it, t) => !!it.asked && it.askedAt + REPORTER_DAYS * 24 * 3600000 > t;

// +r.status: found by the few asks (requests_close_ask), not by every open item
export async function forYouSources(env, person, t) {
  const [drafts, closes, decisions] = await Promise.all([
    waitingDrafts(env.DB, person.id),
    env.DB.prepare(`SELECT r.id, r.kind, r.title, r.close_ask, r.close_ask_note, r.close_ask_at, COALESCE(p.name, r.origin_name) AS name FROM requests r LEFT JOIN people p ON p.id = r.person_id
      WHERE r.close_ask IS NOT NULL AND +r.status IN ('new', 'accepted', 'progress')`).all(),
    decisionsOf(env, person, t),
  ]);
  return { drafts, closes: closes.results, decisions };
}

// What a note asks of this person: "needs <their first name>: the decision",
// or with their GitHub login. "" when it asks nothing of them
export function asksFor(note, person) {
  const said = String(note || "").trim();
  for (const name of [String(person.name || "").trim().split(/\s+/)[0], person.login]) {
    const start = `needs ${name}`;
    if (!name || said.slice(0, start.length).toLowerCase() !== start.toLowerCase()) continue;
    const rest = said.slice(start.length);
    if (/^[\p{L}\p{N}_-]/u.test(rest)) continue;
    return /^\s*[:,.]?\s+\S/.test(rest) ? rest.replace(/^[\s:,.]+/, "") : said;
  }
  return "";
}

// The rows of one snapshot, in the lane's order. All of it is what line() in
// src/control-room.js has already: theirs (what contributors wait for), the
// alarms with their notes, the sessions, the trains that wait, the open pull
// requests, the posts that are ready for review ({ id, at }), the open items,
// the coordinator on duty (dutyOf), and everyone's holds (src/pull-holds.js)
export function forYou({ now: t, me, duty, sources, holds, items, posts, theirs, alarms, notes, sessions, trains, prs, machines }) {
  const rows = [];
  // Rank: a contributor waits, by what the source is
  for (const w of theirs) {
    const row = rows.find(r => r.pr === w.pr) || rows[rows.push({ id: `pr-${w.pr}`, kind: "pull", rank: RANK.contributor, since: w.since, last: w.last, pr: w.pr, title: w.title, author: w.author, waits: [] }) - 1];
    row.waits.push({ what: w.waits_for, since: w.since });
    row.since = Math.min(row.since, w.since);
    row.last = Math.max(row.last, w.last);
  }
  for (const r of rows) {
    const hold = holds.find(h => h.person_id === me.id && h.pr === r.pr), back = hold && lapsed(hold, r.last, t);
    if (hold) Object.assign(r, { hold, ...(back ? { back } : { quiet: true }) });
  }
  // Rank: a contributor's when the session's branch is their pull request;
  // the line's when a train that waits is behind one of the session's jobs,
  // as the build queue says it (held_by); else the rest
  const mine = new Set(machines.filter(m => m.person_id === me.id).map(m => m.id)), outside = new Set(prs.filter(p => p.outside).map(p => p.n));
  const behind = new Set(trains.filter(r => r.state === "waiting" && r.held_by && r.held_by.session).map(r => r.held_by.session));
  const rankOf = s => (outside.has(s.pr) ? RANK.contributor : behind.has(s.host || s.session) ? RANK.line : RANK.rest);
  // What a session posted as a decision is that row, and the session's own
  // wait for it is no second one. Its wait for something else still is: a
  // permission, or a question that came after the answer
  const asks = new Set();
  for (const d of sources.decisions) {
    const s = d.session && sessions.find(s => mine.has(s.machine) && (s.host === d.session || s.session === d.session));
    if (s && s.state === "waits" && s.why === "answer" && (d.now === "open" || (["answered", "noted"].includes(d.now) && s.since <= d.answered_at))) asks.add(s);
    rows.push({ id: `decision-${d.id}`, kind: "decision", rank: s && !d.closed_at ? Math.min(d.rank, rankOf(s)) : d.rank, since: d.since, decision: d, session: s || null, quiet: d.now !== "open" });
  }
  for (const s of sessions) if (waitsFor(s, t, ALARM.rowMin) && mine.has(s.machine) && !asks.has(s))
    rows.push({ id: `session-${s.session}`, kind: "session", rank: rankOf(s), since: s.since, session: s });
  // Rank: the rest. A draft, a post and a close ask are about an item, and
  // the Board does not know that a contributor or a train waits for one
  const boxes = boxesOf(sources.drafts);
  for (const b of boxes) rows.push({ id: b.id ? `item-${b.id}` : `draft-${b.drafts[0].id}`, kind: "draft", rank: RANK.rest, since: Math.min(...b.drafts.map(d => d.created_at)), box: b });
  const withReporter = new Set(items.filter(it => asksReporter(it, t)).map(it => it.id));
  const decided = new Set(sources.drafts.filter(d => DECIDES.includes(d.tool)).map(d => d.request_id)), left = posts.filter(p => !decided.has(p.id) && !withReporter.has(p.id));
  if (left.length) rows.push({ id: "posts", kind: "posts", rank: RANK.rest, since: Math.min(...left.map(p => p.at)), n: left.length });
  for (const c of sources.closes) rows.push({ id: `close-${c.id}`, kind: "close", rank: RANK.rest, since: c.close_ask_at, ask: c });
  // Rank: by the alarm. "contributors" is a contributor who waits, one with
  // a red lamp's own limit holds the line, any other is the rest
  for (const a of alarms) {
    const says = a.on && asksFor(a.note, me);
    if (says) rows.push({ id: `alarm-${a.key}`, kind: "alarm", rank: a.key === "contributors" ? RANK.contributor : HOLDS.includes(a.key) ? RANK.line : RANK.rest, since: a.note_at, alarm: a, says, by: (notes.find(n => n.key === a.key && n.at === a.note_at) || {}).via || "" });
  }
  const own = s => (duty.host && s.host === duty.host) || s.session === duty.session;
  const routine = r => !!duty && !r.quiet && ROUTINE.includes(r.kind) && !(r.kind === "session" && (IN_PERSON.includes(r.session.why) || own(r.session)));
  return rows.map(r => (!routine(r) ? { ...r, with: "you" } : t - r.since > UP_MS ? { ...r, with: "you", up: true } : { ...r, with: "coordinator" })).sort((a, b) => a.rank - b.rank || a.since - b.since);
}
