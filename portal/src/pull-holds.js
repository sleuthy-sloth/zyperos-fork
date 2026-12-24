// "Not yet": a maintainer's answer to a contributor's pull request that waits
// for us, in the Control Room's For you lane (src/for-you.js). It changes
// nothing on GitHub: it takes the row out of that one maintainer's lists until
// there is something new to look at, for HOLD_MS at most. While anyone's counts,
// the alarm Contributors wait, which is one for the whole Board, does not count
// that pull request either: somebody here decided about it.
//
// The rules, each kept by the statement that writes it:
// 1. Only the person's own browser says it or takes it back, as for a decision
//    (asker in src/decisions.js). A tool reads it, and never writes it.
// 2. It is about what the page showed: seen is the time of the read of GitHub
//    that the row was drawn from. What the contributor did after that time is
//    new, also when it came before the answer.
// 3. Only a pull request that waits now can be held, and one that is held
//    already is not held again.
import { now } from "./db.js";
import { asker, lines, LIMITS } from "./decisions.js";
import { keptGithub, STATE_KEY } from "./github.js";
import { done, redirect } from "./http.js";
import { currentPerson } from "./auth/session.js";
import { notFound } from "./pages/layout.js";

const DAY = 86400000;
export const HOLD_MS = 14 * DAY;
const KEEP_MS = 90 * DAY;

// Everyone's: a few rows, one for each open pull request that somebody said it to
export const allHolds = async db => (await db.prepare("SELECT person_id, pr, note, seen, at, undone FROM pull_holds").all()).results;
// The contributor's newest word among what a pull request waits for (waitsOf
// in src/github.js). A read kept from before it was told has only the oldest
export const newestOf = waits => Math.max(...waits.map(w => w.last ?? w.since));
// Why a hold counts no more: "undone", "new", "old", or "" while it does
export const lapsed = (h, newest, t) => (h.undone ? "undone" : newest > h.seen ? "new" : t - h.at >= HOLD_MS ? "old" : "");

// Each write takes the highest id, which is part of the page's stamp
const NEXT = "(SELECT COALESCE(MAX(id), 0) + 1 FROM pull_holds)";
const BACK = "/board/control-room", back = (n, said) => done(`${BACK}?row=pr-${n}`, said);
const away = async (req, env) => ((await currentPerson(req, env)) ? notFound() : redirect("/board/signin?return=" + encodeURIComponent(BACK)));
export async function holdPage(req, env, n) {
  const p = await asker(req, env);
  if (!p) return away(req, env);
  const f = await req.formData(), seen = Number(f.get("seen")), note = lines(f.get("thoughts") ?? "") || null, t = now();
  if (note && note.length > LIMITS.thoughts) return back(n, "not-long");
  const gh = await keptGithub(env), pr = gh && gh.open.find(x => x.n === n);
  if (!pr || !(pr.waits || []).length) return back(n, "not-waiting");
  const newest = newestOf(pr.waits);
  if (!Number.isInteger(seen) || seen > t || newest > seen) return back(n, "not-same");
  const r = await env.DB.prepare(`INSERT INTO pull_holds (id, person_id, pr, note, seen, at) VALUES (${NEXT}, ?1, ?2, ?3, ?4, ?5)
    ON CONFLICT (person_id, pr) DO UPDATE SET id = excluded.id, note = excluded.note, seen = excluded.seen, at = excluded.at, undone = 0 WHERE pull_holds.undone = 1 OR pull_holds.seen < ?6 OR pull_holds.at <= ?7 RETURNING pr`).bind(p.id, n, note, seen, t, newest, t - HOLD_MS).first();
  return back(n, r ? "held" : "not-waiting");
}
export async function unholdPage(req, env, n) {
  const p = await asker(req, env);
  if (!p) return away(req, env);
  const r = await env.DB.prepare(`UPDATE pull_holds SET id = ${NEXT}, undone = 1 WHERE person_id = ? AND pr = ? AND undone = 0 RETURNING pr`).bind(p.id, n).first();
  return back(n, r ? "undone" : "not-same");
}

// Once a day: the holds of pull requests that are open no more, by the kept
// read of GitHub, and those that nobody needs
export const dropOldHolds = (db, t = now()) => db.batch([
  db.prepare("DELETE FROM pull_holds WHERE at < ?").bind(t - KEEP_MS),
  db.prepare(`DELETE FROM pull_holds WHERE (SELECT json_type(value, '$.open') FROM settings WHERE key = ?1) = 'array'
    AND pr NOT IN (SELECT json_extract(o.value, '$.n') FROM settings s, json_each(s.value, '$.open') o WHERE s.key = ?1)`).bind(STATE_KEY),
]);
