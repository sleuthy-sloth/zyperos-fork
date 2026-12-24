// Decisions: what a maintainer's coding session asks that maintainer, and the
// answer that goes back to it. The session posts one with the MCP's ask, the
// row waits in the Control Room's For you lane (src/for-you.js), and the
// session reads the answer.
//
// The rules of an answer, each kept by the statement that writes it:
// 1. Only the person's own browser answers: a signed-in maintainer, on the
//    Board's own form (the session cookie and sameOrigin). A tool acts through
//    a grant, and answerPage and undoPage refuse a grant.
// 2. An answer is for one exact thing: the form sends the version it showed,
//    and a change of what is asked is a new version, so an older answer counts
//    no more. A reply's answer keeps the exact text that was in the form. One
//    that goes out as several messages has one box for each, and its answer is
//    the list of them, in order, less the boxes left empty.
//    The person may add their thoughts to an answer, or send only those: then
//    there is no answer, nothing is approved, and no session can take it. The
//    session reads them and asks again (a new version, always) or withdraws.
// 3. An answer is used once: its session takes it ("in work"), and after that
//    it can be neither taken back nor given again. One that no session took
//    within a day has expired.
// 4. A session takes the answer before it acts, and acts on what taking it
//    returned. Taking checks that it is the session's own decision, answered,
//    for the version it has now, and less than a day old. It gives the answer
//    to one caller: a second one hears that it is taken.
//
// A tool's own decisions are those asked through the same sign-in (tool.id,
// the OAuth client), not those of a tool with the same name: a tool names
// itself. Only withdraw goes by the name, so what a sign-in that ended left
// open can be cleared; it lets nobody act.
//
// The first answer is the one the session suggests, and why says why, in one
// line. The page has it picked, and nothing is written until it is confirmed.
//
// The levels: 1 is answered with one press. 2 changes production or cannot be
// undone: its facts are shown first and its button is held. 3 is answered in
// its session. Level 2 is answered here only while DECISIONS_LEVEL_2 is "1"
// (wrangler.toml); without it, it is shown as level 3 is.
import { now } from "./db.js";
import { context } from "./ctx.js";
import { done, redirect } from "./http.js";
import { currentPerson } from "./auth/session.js";
import { notFound } from "./pages/layout.js";
import { tk } from "./i18n.js";

const HOUR = 3600000, DAY = 24 * HOUR;
export const KINDS = ["reply", "approve", "choice", "board", "session"];
export const RANK_WORDS = ["contributor", "line", "rest"];
export const FACTS = ["changes", "breaks", "touches", "undo"];
export const LIMITS = { who: 80, question: 200, fact: 600, more: 6, label: 40, answers: 4, answer: 40, to: 120, text: 10000, messages: 10, exchange: 20, message: 4000, name: 80, note: 300, why: 200, thoughts: 1000, url: 500, session: 80, open: 60, bytes: 60000 };
// An answer counts for a day. Its row says that it expired for one more, then
// it leaves the page
export const EXPIRES_MS = DAY;
const SHOWN_MS = DAY, LEFT_MS = 7 * DAY, KEEP_MS = 90 * DAY;
// A reply's answers when its session names none
export const SENDS = [{ key: "send", label: tk("Send it") }, { key: "ignore", label: tk("Do not send") }];

// What shows as nothing: controls, direction marks, zero-width characters. The
// joiner and the picture form stay, since emoji are made with them. A question
// with one is refused, so what the person reads is all there is
const UNSEEN = /(?![\n\t\u200d\ufe0f])[\p{Cc}\p{Cf}\p{Zl}\p{Zp}\u034f\u115f\u1160\u3164\uffa0\ufe00-\ufe0e\u{e0000}-\u{e007f}\u{e0100}-\u{e01ef}]/u;
const code = c => "U+" + c.codePointAt(0).toString(16).toUpperCase().padStart(4, "0");
// A browser sends a text field's lines with CR LF; they are kept as LF
export const lines = s => String(s).replace(/\r\n?/g, "\n").trim();
const length = list => list.reduce((n, m) => n + m.length, 0);
const isUrl = s => { try { return new URL(s).protocol === "https:"; } catch { return false; } };

// Another person's words, with what does not show as its code
export const visible = s => String(s).replace(new RegExp(UNSEEN.source, "gu"), code);

class Refused extends Error {}
const no = m => { throw new Refused(m); };
// A text of the call: one line unless many, checked for its length and for
// characters that do not show
function text(v, name, max, { many = false, need = false } = {}) {
  if (v == null || v === "") return need ? no(`Give ${name}.`) : "";
  if (typeof v !== "string") no(`${name} is a text.`);
  const s = many ? lines(v) : lines(v).replace(/\s+/g, " ");
  if (!s && need) no(`Give ${name}.`);
  if (s.length > max) no(`${name} is at most ${max} characters.`);
  const bad = s.match(UNSEEN);
  if (bad) no(`${name} has a character that does not show (${code(bad[0])}). Take it out.`);
  return s;
}
const object = (v, name) => (v && typeof v === "object" && !Array.isArray(v) ? v : no(`${name} is an object.`));
const known = (v, keys, name) => { const k = Object.keys(v).find(k => !keys.includes(k)); if (k) no(`${name} has no "${k}". It has ${keys.join(", ")}.`); return v; };

// What a decision asks, checked: the whole of it, also after a revise
function checked(a, t) {
  if (!KINDS.includes(a.kind)) no(`kind is one of ${KINDS.join(", ")}.`);
  if (![1, 2, 3].includes(a.level)) no("level is 1, 2 or 3.");
  if (a.kind === "session" && a.level !== 3) no("A decision of the kind session is level 3.");
  const rank = RANK_WORDS.indexOf(a.rank == null ? "rest" : a.rank);
  if (rank < 0) no(`rank is one of ${RANK_WORDS.join(", ")}.`);
  let since = t;
  if (a.since != null) { since = typeof a.since === "string" ? Date.parse(a.since) : NaN; if (!Number.isFinite(since) || since > t + 60000) no("since is an ISO time, not in the future."); }
  const f = known(object(a.facts == null ? {} : a.facts, "facts"), [...FACTS, "more"], "facts"), facts = {};
  for (const k of FACTS) { const s = text(f[k], `facts.${k}`, LIMITS.fact, { many: true }); if (s) facts[k] = s; }
  const missing = FACTS.filter(k => !facts[k]);
  if (a.level === 2 && missing.length) no(`A decision of level 2 says all four facts. Missing: ${missing.join(", ")}.`);
  if (f.more != null) {
    if (!Array.isArray(f.more) || f.more.length > LIMITS.more) no(`facts.more is a list of at most ${LIMITS.more}.`);
    facts.more = f.more.map((m, i) => ({ label: text(known(object(m, `facts.more ${i + 1}`), ["label", "value"], "A fact").label, `The label of facts.more ${i + 1}`, LIMITS.label, { need: true }), value: text(m.value, `The value of facts.more ${i + 1}`, LIMITS.fact, { need: true, many: true }) }));
  }
  let answers = a.answers == null ? (a.kind === "reply" ? SENDS : []) : a.answers;
  if (!Array.isArray(answers) || answers.length > LIMITS.answers) no(`answers is a list of at most ${LIMITS.answers}.`);
  answers = answers.map((x, i) => {
    known(object(x, `Answer ${i + 1}`), ["key", "label"], "An answer");
    if (typeof x.key !== "string" || !/^[a-z0-9_-]{1,24}$/.test(x.key)) no(`The key of answer ${i + 1} is 1 to 24 of a-z, 0-9, _ and -.`);
    return { key: x.key, label: text(x.label, `The label of answer ${i + 1}`, LIMITS.answer, { need: true }) };
  });
  if (new Set(answers.map(x => x.key)).size !== answers.length) no("Two answers have the same key.");
  if (a.level !== 3 && answers.length < 2) no("Give at least two answers, each a key and a label, the one you suggest first.");
  const why = text(a.why, "why", LIMITS.why) || null;
  if (a.level !== 3 && !why) no("Give why: one line that says why you suggest the first answer.");
  let reply = null;
  if (a.kind === "reply") {
    const r = known(object(a.reply == null ? no("Give reply: to, url and text.") : a.reply, "reply"), ["to", "url", "text", "messages", "exchange"], "reply");
    if (a.level !== 1) no("A reply is level 1.");
    if (r.text != null && r.messages != null) no("Give reply.text or reply.messages, not both: messages for a place where each is sent alone, text for one text.");
    const many = r.messages;
    if (many != null && (!Array.isArray(many) || !many.length || many.length > LIMITS.messages)) no(`reply.messages is a list of 1 to ${LIMITS.messages} texts.`);
    const said = many == null ? { text: text(r.text, "reply.text", LIMITS.text, { need: true, many: true }) } : { messages: many.map((m, i) => text(m, `reply.messages ${i + 1}`, LIMITS.text, { need: true, many: true })) };
    if (said.messages && length(said.messages) > LIMITS.text) no(`reply.messages are at most ${LIMITS.text} characters together.`);
    const x = r.exchange == null ? [] : r.exchange;
    if (!Array.isArray(x) || x.length > LIMITS.exchange) no(`reply.exchange is a list of at most ${LIMITS.exchange} messages.`);
    reply = { to: text(r.to, "reply.to", LIMITS.to, { need: true }), ...said,
      // Others' words: kept as they are, and the page shows what does not show
      exchange: x.map((m, i) => {
        known(object(m, `Message ${i + 1}`), ["name", "at", "text", "me"], "A message");
        const at = m.at == null ? null : Date.parse(m.at);
        if (at !== null && !Number.isFinite(at)) no(`The time of message ${i + 1} is an ISO time.`);
        if (typeof m.name !== "string" || !m.name.trim() || typeof m.text !== "string") no(`Message ${i + 1} has a name and a text.`);
        if (m.text.length > LIMITS.message) no(`Message ${i + 1} is at most ${LIMITS.message} characters.`);
        return { name: m.name.trim().slice(0, LIMITS.name), at, text: lines(m.text), me: m.me === true };
      }) };
  } else if (a.reply != null) no("Only a decision of the kind reply has a reply.");
  const url = a.kind === "reply" ? a.reply.url : a.url;
  if (url != null && url !== "" && (typeof url !== "string" || url.length > LIMITS.url || !isUrl(url))) no("url is a link that starts with https://.");
  if (a.session != null && (typeof a.session !== "string" || !new RegExp(`^[A-Za-z0-9_-]{1,${LIMITS.session}}$`).test(a.session))) no(`session is at most ${LIMITS.session} letters, digits, _ and -.`);
  const d = { session: a.session || null, kind: a.kind, level: a.level, rank, who: text(a.who, "who", LIMITS.who, { need: true }), since, question: text(a.question, "question", LIMITS.question, { need: true }), facts, answers, why, reply, url: url || null };
  if (new TextEncoder().encode(JSON.stringify(d)).length > LIMITS.bytes) no(`A decision is at most ${LIMITS.bytes} bytes.`);
  return d;
}
// What an answer is an answer to. The order of the lane is no part of it
const asked = d => JSON.stringify([d.kind, d.level, d.who, d.question, FACTS.map(k => d.facts[k] || ""), (d.facts.more || []).map(m => [m.label, m.value]), d.answers.map(x => [x.key, x.label]), d.why, d.reply && [d.reply.to, d.reply.messages || d.reply.text, d.reply.exchange.map(m => [m.name, m.at, m.text, m.me])], d.url]);
const caught = async f => { try { return await f(); } catch (e) { if (e instanceof Refused) return { error: e.message }; throw e; } };

const read = r => (r ? { ...r, facts: JSON.parse(r.facts), answers: JSON.parse(r.answers), reply: r.reply ? JSON.parse(r.reply) : null, answer_messages: r.answer_messages ? JSON.parse(r.answer_messages) : null } : null);
// The state now: an answer that no session took within a day has expired, and
// one that is only the person's thoughts is "noted"
export const stateOf = (d, t) => (d.state !== "answered" ? d.state : t - d.answered_at > EXPIRES_MS ? "expired" : d.answer ? "answered" : "noted");
// Level 2 as it is shown: as level 3 until the maintainer turned it on
export const shownLevel = (env, d) => (d.level === 2 && env.DECISIONS_LEVEL_2 !== "1" ? 3 : d.level);

const step = (db, d, name, via, t, { note = null } = {}) => db.prepare(`INSERT INTO decision_steps (decision_id, person_id, step, via, version, answer, note, created_at)
  SELECT id, person_id, ?, ?, version, ${["answer", "work", "done"].includes(name) ? "answer" : "NULL"}, ?, ? FROM decisions WHERE id = ? AND changes() = 1`).bind(name, via, note, t, d);
// One change and its step. The step is written only when the change was made
async function change(db, statement, id, name, via, t, more) {
  const [r] = await db.batch([statement, step(db, id, name, via, t, more)]);
  return read(r.results[0]);
}
const STATE_WORDS = { work: "in work", noted: "answered with a note" };
const iso = t => (t ? new Date(t).toISOString() : null);

// ---- what a session's tool may do: post, read, change, withdraw, and say how
// far it is, on the decisions of its own person and its own sign-in. tool is
// { id, name }
const mine = (db, person, tool, id, by = "id") => db.prepare(`SELECT * FROM decisions WHERE id = ? AND person_id = ? AND ${by === "name" ? "client" : "client_id"} = ?`).bind(Number.isInteger(id) ? id : 0, person.id, tool[by]).first().then(read);
const NONE = "No such decision of yours.";
const live = (db, personId) => db.prepare("SELECT * FROM decisions WHERE person_id = ? AND closed_at IS NULL ORDER BY id").bind(personId).all().then(r => r.results.map(read));

// The answer as its session sees it, when one counts, and the person's
// thoughts. note is the session's own word on its progress, so these have
// another name
const answerOf = (d, t) => (!["answered", "noted", "work", "done"].includes(stateOf(d, t)) ? {} : { ...(d.answer_note ? { maintainer_note: d.answer_note } : {}), ...(d.answer ? { answer: { key: d.answer, label: (d.answers.find(x => x.key === d.answer) || {}).label || d.answer, ...(!d.reply ? {} : d.reply.messages ? { messages: d.answer_messages, count: d.answer_messages.length, text: d.answer_text, edited: JSON.stringify(d.answer_messages) !== JSON.stringify(d.reply.messages) } : { text: d.answer_text, edited: d.answer_text !== d.reply.text }), version: d.answer_version, at: iso(d.answered_at) } } : {}) });
const NEXT = {
  work: "It is taken. Go on only if you are the one that took it: another session may be acting on it now.",
  answered: 'Call decision_progress with state "in work" before you act, and act only on the answer that it returns: this one can still be taken back.',
  noted: "Not approved: the maintainer sent only their thoughts. Read maintainer_note, then call revise to ask again, or withdraw.",
  expired: "The answer does not count any more: it is more than a day old. Call revise to ask again, or withdraw.",
};
const seen = (env, d, t) => { const s = stateOf(d, t); return { id: d.id, state: STATE_WORDS[s] || s, kind: d.kind, level: d.level, question: d.question, version: d.version, ...answerOf(d, t),
  ...(d.state === "open" && d.answer && d.answer_version < d.version ? { voided: "It was answered before it changed. That answer does not count." } : {}), ...(d.note ? { note: d.note } : {}), ...(NEXT[s] ? { next: NEXT[s] } : {}),
  ...(s === "open" && shownLevel(env, d) === 3 ? { answered_in: "session" } : {}), url: `${env.ORIGIN}/board/control-room?row=decision-${d.id}` }; };

export const ask = (env, person, tool, args, t = now()) => caught(async () => {
  const db = env.DB, d = checked(args, t), open = await live(db, person.id);
  // The same question again, such as after an answer that did not arrive, is the one that is there
  const same = open.find(x => x.client_id === tool.id && x.state === "open" && (x.session || null) === d.session && asked(x) === asked(d));
  if (same) return { ...seen(env, same, t), already: true };
  if (open.length >= LIMITS.open) no(`${LIMITS.open} decisions are open. Withdraw some first.`);
  const [r] = await db.batch([
    db.prepare(`INSERT INTO decisions (person_id, client, client_id, session, kind, level, rank, who, since, question, facts, answers, why, reply, url, created_at, changed_at)
      VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) RETURNING *`).bind(person.id, tool.name, tool.id, d.session, d.kind, d.level, d.rank, d.who, d.since, d.question, JSON.stringify(d.facts), JSON.stringify(d.answers), d.why, d.reply && JSON.stringify(d.reply), d.url, t, t),
    db.prepare("INSERT INTO decision_steps (decision_id, person_id, step, via, version, created_at) VALUES (last_insert_rowid(), ?, 'ask', ?, 1, ?)").bind(person.id, tool.name, t),
  ]);
  return seen(env, read(r.results[0]), t);
});

export async function decision(env, person, tool, id, t = now()) {
  const d = await mine(env.DB, person, tool, id);
  return d ? seen(env, d, t) : { error: NONE };
}
export async function myDecisions(env, person, tool, session, t = now()) {
  const list = (await live(env.DB, person.id)).filter(d => d.client_id === tool.id && (!session || d.session === session));
  return { decisions: list.map(d => ({ ...seen(env, d, t), ...(d.session ? { session: d.session } : {}) })) };
}

// Changes what is asked. An answer that waited for its session counts no more.
// After thoughts with no answer it is asked again, also with the same words
export const revise = (env, person, tool, args, t = now()) => caught(async () => {
  const db = env.DB, d = await mine(db, person, tool, args.id);
  if (!d) no(NONE);
  if (!["open", "answered"].includes(d.state)) no(d.state === "work" ? "Its answer is in work. Ask a new one." : "It is closed. Ask a new one.");
  const { id, ...given } = args, before = { session: d.session, kind: d.kind, level: d.level, rank: RANK_WORDS[d.rank], who: d.who, since: iso(d.since), question: d.question, facts: d.facts, answers: d.answers, why: d.why, ...(d.reply ? { reply: { ...d.reply, url: d.url || undefined, exchange: d.reply.exchange.map(m => ({ ...m, at: m.at === null ? undefined : iso(m.at) })) } } : { url: d.url || undefined }) };
  if (given.reply && d.reply) {
    // One text or several messages are one field: the one given takes the other's place
    const { text: one, messages: many, ...rest } = before.reply, now = object(given.reply, "reply");
    given.reply = { ...rest, ...(now.text == null && now.messages == null ? many ? { messages: many } : { text: one } : {}), ...now };
  }
  const n = checked({ ...before, ...given }, t), fresh = asked(n) !== asked(d) || ["expired", "noted"].includes(stateOf(d, t));
  const got = await change(db, db.prepare(`UPDATE decisions SET session = ?, kind = ?, level = ?, rank = ?, who = ?, since = ?, question = ?, facts = ?, answers = ?, why = ?, reply = ?, url = ?${fresh ? ", version = version + 1, state = 'open', changed_at = ?, closed_at = NULL" : ""}
    WHERE id = ? AND version = ? AND state IN ('open', 'answered') RETURNING *`).bind(n.session, n.kind, n.level, n.rank, n.who, n.since, n.question, JSON.stringify(n.facts), JSON.stringify(n.answers), n.why, n.reply && JSON.stringify(n.reply), n.url, ...(fresh ? [t] : []), d.id, d.version), d.id, "revise", tool.name, t);
  if (!got) no("It changed meanwhile. Read it again.");
  return seen(env, got, t);
});

// The session takes the answer, then says that it is done. Both are one
// statement each, so an answer is taken once, and one taken back is never
// taken. Thoughts with no answer approve nothing, so there is nothing to take
const TAKES = "state = 'answered' AND answer IS NOT NULL AND answer_version = version AND answered_at >= ?";
export const progress = (env, person, tool, args, t = now()) => caught(async () => {
  const db = env.DB, note = text(args.note, "note", LIMITS.note) || null;
  if (!["in work", "done"].includes(args.state)) no('state is "in work" or "done".');
  const d = await mine(db, person, tool, args.id);
  if (!d) no(NONE);
  const work = args.state === "in work";
  const r = await change(db, work ? db.prepare(`UPDATE decisions SET state = 'work', note = ? WHERE id = ? AND ${TAKES} RETURNING *`).bind(note, d.id, t - EXPIRES_MS)
    // An answer with nothing to do after it ("not now") is taken and done at once
    : db.prepare(`UPDATE decisions SET state = 'done', note = ?, closed_at = ? WHERE id = ? AND ((${TAKES}) OR state = 'work') RETURNING *`).bind(note, t, d.id, t - EXPIRES_MS), d.id, work ? "work" : "done", tool.name, t, { note });
  if (r) return { ...seen(env, r, t), ...(work ? { next: "The answer is yours. Act on exactly this one, once, then say done." } : {}) };
  // Taken before: the note is kept, and the answer is given to nobody again
  const noted = work && await change(db, db.prepare("UPDATE decisions SET note = COALESCE(?, note) WHERE id = ? AND state = 'work' RETURNING *").bind(note, d.id), d.id, "work", tool.name, t, { note });
  if (noted) { const { answer, maintainer_note, ...rest } = seen(env, noted, t); return { ...rest, already: true, next: NEXT.work }; }
  const s = stateOf(await mine(db, person, tool, args.id), t);
  return no(s === "open" ? "It has no answer that counts. Do not act." : ["expired", "noted"].includes(s) ? NEXT[s] : `It is ${s} already.`);
});

export const withdraw = (env, person, tool, args, t = now()) => caught(async () => {
  const db = env.DB, why = text(args.why, "why", LIMITS.note, { need: true }), d = await mine(db, person, tool, args.id, "name");
  if (!d) no(NONE);
  const r = await change(db, db.prepare("UPDATE decisions SET state = 'withdrawn', note = ?, closed_at = ? WHERE id = ? AND state IN ('open', 'answered') RETURNING *").bind(why, t, d.id), d.id, "withdraw", tool.name, t, { note: why });
  return r ? seen(env, r, t) : no(d.state === "work" ? "Its answer is in work. Say done when it is." : "It is closed already.");
});

// ---- what the person's own page may do. Never a tool: a grant has no page
export async function asker(req, env) {
  if (context().actAs) return null;
  const p = await currentPerson(req, env);
  return p && p.roles.has("maint") ? p : null;
}
const BACK = "/board/control-room", back = (id, said) => done(`${BACK}?row=decision-${id}`, said);
// The answer to one version of one decision, with a reply's text as it was in
// the form and the person's thoughts, or only those: they approve nothing, so
// they need no held button
export async function answerPage(req, env, id) {
  const p = await asker(req, env);
  if (!p) return (await currentPerson(req, env)) ? notFound() : redirect("/board/signin?return=" + encodeURIComponent(BACK));
  const db = env.DB, d = read(await db.prepare("SELECT * FROM decisions WHERE id = ? AND person_id = ?").bind(id, p.id).first());
  if (!d) return notFound();
  const f = await req.formData(), only = f.get("only") === "thoughts", key = only ? null : String(f.get("answer") || ""), version = Number(f.get("version")), t = now();
  if (version !== d.version) return back(id, "not-same");
  if (d.state !== "open") return back(id, "not-open");
  const level = shownLevel(env, d);
  if (level === 3 || (!only && !d.answers.some(x => x.key === key))) return back(id, "not-here");
  if (level === 2 && !only && f.get("held") !== "1") return back(id, "not-held");
  const thoughts = lines(f.get("thoughts") ?? "") || null;
  if (thoughts && thoughts.length > LIMITS.thoughts) return back(id, "not-long");
  if (only && !thoughts) return back(id, "not-thoughts");
  let words = null, messages = null;
  if (d.reply && !only) {
    if (d.reply.messages) {
      // Its form always has a box: a post with none is not of what is asked
      if (!f.has("message")) return back(id, "not-same");
      messages = f.getAll("message").map(lines).filter(Boolean);
      if (messages.length > LIMITS.messages) return back(id, "not-many");
    }
    words = messages ? messages.join("\n\n") : lines(f.get("text") ?? "");
    if ((messages ? length(messages) : words.length) > LIMITS.text) return back(id, "not-long");
    // The first answer is the one that sends
    if (!words && key === d.answers[0].key) return back(id, "not-empty");
  }
  const r = await change(db, db.prepare("UPDATE decisions SET state = 'answered', answer = ?, answer_text = ?, answer_messages = ?, answer_note = ?, answer_version = version, answered_at = ?, note = NULL WHERE id = ? AND person_id = ? AND state = 'open' AND version = ? RETURNING *").bind(key, words, messages && JSON.stringify(messages), thoughts, t, id, p.id, version), id, "answer", "browser", t);
  return back(id, r ? "answered" : "not-same");
}
// Taken back, until its session took it
export async function undoPage(req, env, id) {
  const p = await asker(req, env);
  if (!p) return (await currentPerson(req, env)) ? notFound() : redirect("/board/signin?return=" + encodeURIComponent(BACK));
  const db = env.DB;
  if (!(await db.prepare("SELECT 1 FROM decisions WHERE id = ? AND person_id = ?").bind(id, p.id).first())) return notFound();
  const r = await change(db, db.prepare("UPDATE decisions SET state = 'open' WHERE id = ? AND person_id = ? AND state = 'answered' RETURNING *").bind(id, p.id), id, "undo", "browser", now());
  return back(id, r ? "undone" : "not-undone");
}

// ---- what the Control Room reads
// This maintainer's: what is not closed, and what closed in the last day
export async function decisionsOf(env, person, t = now()) {
  const rows = (await env.DB.prepare("SELECT * FROM decisions WHERE person_id = ?1 AND closed_at IS NULL UNION ALL SELECT * FROM decisions WHERE person_id = ?1 AND closed_at > ?2").bind(person.id, t - SHOWN_MS).all()).results.map(read);
  return rows.filter(d => stateOf(d, t) !== "expired" || t - d.answered_at <= EXPIRES_MS + SHOWN_MS).map(d => ({ ...d, now: stateOf(d, t), shown: shownLevel(env, d) }));
}
// The answers that wait for their session, for the answer to a machine's
// report: a watcher on the machine then tells the session. Not the words, which
// only the session's own tool reads
export async function answersWaiting(env, personId, t = now()) {
  return (await env.DB.prepare("SELECT id, session, client, answered_at FROM decisions WHERE person_id = ? AND closed_at IS NULL AND state = 'answered' AND answered_at >= ? ORDER BY answered_at").bind(personId, t - EXPIRES_MS).all()).results
    .map(d => ({ id: d.id, session: d.session || "", client: d.client, answered: iso(d.answered_at) }));
}
// Once a day: an answer that nobody took is closed, and so is one in work for a
// week, whose session is gone; what closed long ago goes
export const dropOldDecisions = (db, t = now()) => db.batch([
  db.prepare("UPDATE decisions SET closed_at = answered_at + ? WHERE closed_at IS NULL AND state = 'answered' AND answered_at < ?").bind(EXPIRES_MS, t - EXPIRES_MS - SHOWN_MS),
  db.prepare("UPDATE decisions SET closed_at = ?1 WHERE closed_at IS NULL AND state = 'work' AND answered_at < ?2").bind(t, t - LEFT_MS),
  db.prepare("DELETE FROM decision_steps WHERE decision_id IN (SELECT id FROM decisions WHERE closed_at < ?)").bind(t - KEEP_MS),
  db.prepare("DELETE FROM decisions WHERE closed_at < ?").bind(t - KEEP_MS),
]);
