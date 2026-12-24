// Where each New post is: with ZyperBot (src/zyperbot.js), waiting on its
// reporter's answer, or ready for review. To review, the MCP's inbox, the
// header's count and #mod-log's notice show a post only when it is ready:
// after ZyperBot's review, with its drafts or its flag. A post is never held
// back for good: when ZyperBot is off (no key, the key or
// model refused, the day's reviews spent) or a post has waited
// ZYPERBOT_WAIT_MAX for it, the post is ready as it was before ZyperBot.
// Kept apart from zyperbot.js so the pages read it without the API client.
import { now, getSetting } from "./db.js";

export const NAME = "ZyperBot";
const MIN = 60000, DAY = 86400000;
// The days a post waits on its reporter's answer to ZyperBot's ask
export const REPORTER_DAYS = 7;
const num = (v, d) => v === undefined || v === null || v === "" ? d : Math.max(0, Math.floor(Number(v)) || 0);
// The settings, in wrangler.toml (README.md): reviews in 24 hours; a batch
// goes when size posts wait, or when the oldest has waited wait; a batch
// not ended after limit is cancelled and its posts reviewed one at a time;
// a post waits max at most, then it is ready without ZyperBot
export const conf = env => ({ daily: num(env.ZYPERBOT_DAILY, 40), size: Math.max(1, num(env.ZYPERBOT_BATCH_SIZE, 5)),
  wait: num(env.ZYPERBOT_BATCH_WAIT, 120) * MIN, limit: num(env.ZYPERBOT_BATCH_LIMIT, 180) * MIN, max: num(env.ZYPERBOT_WAIT_MAX, 360) * MIN });

// ZyperBot is the Board's own: on with its key, for no one maintainer
export const isOn = async env => !!env.ANTHROPIC_API_KEY;

// The day's share used: reviews and failed tries in 24 hours, and the posts
// out in a batch now
export async function used(env) {
  const day = now() - DAY;
  return (await env.DB.prepare(`SELECT (SELECT COUNT(*) FROM bot_reviews WHERE created_at > ?) + (SELECT COUNT(*) FROM bot_tries WHERE created_at > ?)
    + (SELECT COUNT(*) FROM bot_sent) AS n`).bind(day, day).first()).n;
}
// ZyperBot takes posts now: on, its key and model not refused, reviews left today
export async function active(env) {
  if (!(await isOn(env)) || await getSetting(env.DB, "zyperbot_stopped")) return false;
  return (await used(env)) < conf(env).daily;
}

// Each New post by id: { state, since, at, lang, todo, sent, undecided }. state is "bot" (with
// ZyperBot: waiting for a batch, in one, or to be read alone), "reporter"
// (ZyperBot asked its reporter; it comes back to ZyperBot with the answer)
// or "review" (ready for the maintainer). since: when it began to wait for
// ZyperBot; at: when it is (or was) ready. todo: ZyperBot has not read it
// (or has an answer to read) and it is under ZYPERBOT_WAIT_MAX, whether or
// not ZyperBot takes posts now: a post that went to the maintainer while
// ZyperBot was stopped still gets its look when it comes back
// undecided: ready, and ZyperBot gives no step for it (its flag, a review that
// failed, or a post it did not read in time); not a maintainer's own post, one
// with a step waiting for an OK, or one whose reporter did not answer
export const byMaint = "EXISTS (SELECT 1 FROM identities i JOIN role_cache rc ON rc.github_id = i.provider_id WHERE i.person_id = r.person_id AND i.provider = 'github' AND rc.role = 'maint')";
// A maintainer's own post, on the board as Accepted from the start: for its
// first day, while nobody works on it, ZyperBot reads it once, for the same
// thing already on the Board and nothing else. SQL on requests r
export const ownCheck = t => `(r.status = 'accepted' AND r.created_at > ${Number(t) - DAY} AND ${byMaint})`;
export async function ownToCheck(env) {
  return (await env.DB.prepare(`SELECT r.id, r.created_at AS since FROM requests r LEFT JOIN bot_reviews b ON b.request_id = r.id LEFT JOIN bot_sent s ON s.request_id = r.id
    WHERE ${ownCheck(now())} AND r.lang IS NOT NULL AND b.request_id IS NULL AND s.request_id IS NULL ORDER BY r.created_at`).all()).results;
}
export async function reviewStates(env) {
  return statesOf(await reviewRows(env), { on: await active(env), bot: Number(await getSetting(env.DB, "zyperbot_person")) || 0, max: conf(env).max });
}
// The New posts as the database has them; where each is depends on the time
// too, so that is asked of statesOf when it is shown
export async function reviewRows(env) {
  return (await env.DB.prepare(`SELECT r.id, r.lang, r.created_at, r.asked, r.asked_by, r.asked_at,
      b.request_id AS reviewed, b.action, b.error, b.created_at AS reviewed_at, b.requeued_at, s.request_id AS sent,
      ${byMaint} AS own,
      EXISTS (SELECT 1 FROM mcp_drafts d WHERE d.request_id = r.id AND d.status = 'waiting' AND d.client != ?) AS drafted
    FROM requests r LEFT JOIN bot_reviews b ON b.request_id = r.id LEFT JOIN bot_sent s ON s.request_id = r.id WHERE r.status = 'new'`).bind(NAME).all()).results;
}
export function statesOf(rows, { on, bot, max, t = now() }) {
  const out = new Map();
  for (const x of rows) {
    const asked = !!(x.reviewed && !x.requeued_at && x.action === "ask_reporter" && x.asked && bot && x.asked_by === bot);
    const since = x.requeued_at || x.created_at;
    let state = "review", at, todo = false;
    if (asked) { at = x.asked_at + REPORTER_DAYS * DAY; if (at > t) state = "reporter"; }
    else if (x.reviewed && !x.requeued_at) at = x.reviewed_at;
    else if (x.own || x.drafted) at = x.created_at;
    // Not read yet: with ZyperBot while it takes posts (or holds this one in
    // a batch), for ZYPERBOT_WAIT_MAX at most
    else { at = since + max; todo = at > t; if ((on || x.sent) && todo) state = "bot"; else if (!on && !x.sent) at = since; }
    const undecided = state === "review" && !asked && !x.own && !x.drafted && (!x.reviewed || !!x.requeued_at || x.action === "flag" || !!x.error || !x.action);
    out.set(x.id, { state, since, at, lang: x.lang, sent: !!x.sent, todo, undecided });
  }
  return out;
}
