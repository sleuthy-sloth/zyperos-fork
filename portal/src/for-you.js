// "For you", the Control Room's first lane: one row for each thing that waits
// for the maintainer who looks. This file gathers the rows and puts them in
// order; the words and the buttons are src/pages/for-you.js.
//
// A row is there while its source has it, and goes when the source does not.
// Only a decision is a record made for this lane (src/decisions.js). The
// sources:
// - decision: what a session of theirs asked them, with its answers. It stays,
//   quiet, once it is answered, until the day after it is done.
// - pull: a contributor's pull request that waits for us (waitsOf in
//   src/github.js), one row for each pull request.
// - session: an open question of a coding session on this maintainer's own
//   machine, or one that stopped after a step was refused (src/machines.js), when it did not post it as a decision. Level
//   3: only its session takes the answer.
// - draft: the Board changes of this maintainer's tools that wait for an OK,
//   one row for each item, the boxes of /board/inbox/sessions.
// - posts: the new posts that ZyperBot left for a maintainer, one row with
//   their count. A post with a step that waits as a draft is that draft's row.
// - close: a reporter's ask to close an item that others share.
// - alarm: an alarm that is on, whose last note asks this maintainer by name.
import { waitingDrafts, boxesOf } from "./mcp/drafts.js";
import { decisionsOf } from "./decisions.js";
import { forPerson } from "./control-room.js";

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
// requests, and the posts that are ready for review ({ id, at })
export function forYou({ me, sources, posts, theirs, alarms, notes, sessions, trains, prs, machines }) {
  const rows = [];
  // Rank: a contributor waits, by what the source is
  for (const w of theirs) {
    const row = rows.find(r => r.pr === w.pr) || rows[rows.push({ id: `pr-${w.pr}`, kind: "pull", rank: RANK.contributor, since: w.since, pr: w.pr, title: w.title, author: w.author, waits: [] }) - 1];
    row.waits.push({ what: w.waits_for, since: w.since });
    row.since = Math.min(row.since, w.since);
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
    if (s && s.state === "waits" && s.why === "answer" && (d.now === "open" || (d.now === "answered" && s.since <= d.answered_at))) asks.add(s);
    rows.push({ id: `decision-${d.id}`, kind: "decision", rank: s && !d.closed_at ? Math.min(d.rank, rankOf(s)) : d.rank, since: d.since, decision: d, session: s || null, quiet: d.now !== "open" });
  }
  for (const s of sessions) if (forPerson(s) && mine.has(s.machine) && !asks.has(s))
    rows.push({ id: `session-${s.session}`, kind: "session", rank: rankOf(s), since: s.since, session: s });
  // Rank: the rest. A draft, a post and a close ask are about an item, and
  // the Board does not know that a contributor or a train waits for one
  const boxes = boxesOf(sources.drafts);
  for (const b of boxes) rows.push({ id: b.id ? `item-${b.id}` : `draft-${b.drafts[0].id}`, kind: "draft", rank: RANK.rest, since: Math.min(...b.drafts.map(d => d.created_at)), box: b });
  const decided = new Set(sources.drafts.filter(d => DECIDES.includes(d.tool)).map(d => d.request_id)), left = posts.filter(p => !decided.has(p.id));
  if (left.length) rows.push({ id: "posts", kind: "posts", rank: RANK.rest, since: Math.min(...left.map(p => p.at)), n: left.length });
  for (const c of sources.closes) rows.push({ id: `close-${c.id}`, kind: "close", rank: RANK.rest, since: c.close_ask_at, ask: c });
  // Rank: by the alarm. "contributors" is a contributor who waits, one with
  // a red lamp's own limit holds the line, any other is the rest
  for (const a of alarms) {
    const says = a.on && asksFor(a.note, me);
    if (says) rows.push({ id: `alarm-${a.key}`, kind: "alarm", rank: a.key === "contributors" ? RANK.contributor : HOLDS.includes(a.key) ? RANK.line : RANK.rest, since: a.note_at, alarm: a, says, by: (notes.find(n => n.key === a.key && n.at === a.note_at) || {}).via || "" });
  }
  return rows.sort((a, b) => a.rank - b.rank || a.since - b.since);
}
