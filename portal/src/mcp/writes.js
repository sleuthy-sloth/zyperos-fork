// The write tools. Each goes through the website's own handler as the
// person (src/mcp/act.js). A maintainer's public change (words people read,
// or a step that messages them) becomes a draft that waits for that
// maintainer's OK (src/mcp/drafts.js); a contributor's goes live, exactly as
// on the website.
import { findSimilar } from "../meaning.js";
import { now, createRequest, addEvent } from "../db.js";
import { similar, handhelds, cutTitle, addVote, TITLE_MAX, BODY_MAX } from "../requests.js";
import { act } from "./act.js";
import * as claims from "../claims.js";
import * as maint from "../maint.js";
import * as asks from "../asks.js";
import { postComment, COMMENT_MAX } from "../comments.js";
import { works, broken } from "../requests.js";
import { setPlan } from "../plans.js";
import { sendNew } from "../pages/new.js";
import { NEEDS } from "../asks.js";
import { unlimited } from "../limits.js";
import { STATUS } from "../pages/parts.js";
import { saveDraft } from "../imports.js";
import { markUrgent, WHY_MAX } from "../urgent.js";
import { recount } from "../kept.js";

const MAX_WAITING = 200;
const OPEN = ["new", "accepted", "progress", "ready"];
const STEP = { works: ["ready", "released"], still_broken: ["ready", "released"], accept: ["new", "draft"], close: OPEN, merge: [...OPEN, "draft"], ask_reporter: ["new", "accepted", "progress"], comment: [...OPEN, "released", "closed"],
  claim: ["accepted", "progress"], join: ["accepted", "progress"], plan_version: OPEN, done_item: [...OPEN, "released"] };
const n = v => { const x = Number(v); return Number.isInteger(x) && x > 0 && x < 1e9 ? x : 0; };
const s = (v, max) => String(v ?? "").slice(0, max);
// How long a text of a change may be: for a comment and a post, what the page
// that runs it keeps. One place for the tool, its draft and the approve page,
// so a draft never shows words that are not saved
export const maxOf = (name, k) => k === "body" ? (name === "post" ? BODY_MAX : COMMENT_MAX) : { title: TITLE_MAX, reason: 120, note: 300, version: 40, add: 200 }[k];
// A longer comment or post is refused, never cut with no word
const tooLong = (name, a) => { const max = maxOf(name, "body"), len = typeof a.body === "string" ? a.body.trim().length : 0;
  return len > max ? { error: `The text has ${len} characters, and a ${name === "post" ? "post" : "comment"} keeps ${max}. Shorten it${name === "post" ? "" : ", or send it as two comments"}.` } : null; };
const ID = { id: { type: "integer", minimum: 1 } };
const obj = (props, req = ["id"]) => ({ type: "object", properties: props, required: req, additionalProperties: false });

// name, who may, input, and how it maps to the website: [handler, path, form fields]
// close's reasons by key, in the order maint.closeReasons gives their words
const CLOSE_KEYS = ["not_zyperos", "not_enough", "not_planned", "already_done"];
const OTHER_MAX = 200;
const oneLine = v => String(v ?? "").replace(/\s+/g, " ").trim().slice(0, OTHER_MAX);
// The reason as the close page takes it, checked when the draft is made:
// a key's words, the words themselves, or the maintainer's own line
async function closeArgs(env, a) {
  const words = await maint.closeReasons(env);
  if (a.reason === "other") {
    const other = oneLine(a.other);
    return other ? { a: { id: a.id, other } } : { error: "With reason other, put your own words in other (one line)." };
  }
  const i = CLOSE_KEYS.indexOf(a.reason);
  if (i >= 0) return { a: { id: a.id, reason: words[i] } };
  if (words.includes(a.reason)) return { a: { id: a.id, reason: a.reason } };
  return { error: `Pick one reason: ${CLOSE_KEYS.map((k, j) => `${k} (${words[j]})`).join(", ")}, or other with your own words in other.` };
}

export const DEFS = {
  claim: { dev: true, input: obj(ID), title: "Claim it", description: "Say you work on it (developers).", web: a => [(r, e, c) => claims.claim(r, e, c, a.id), `/board/${a.id}/claim`, {}] },
  join: { dev: true, input: obj(ID), title: "Join the claim", description: "Work on it with whoever claimed it.", web: a => [(r, e, c) => claims.join(r, e, c, a.id), `/board/${a.id}/join`, {}] },
  let_go: { dev: true, input: obj(ID), title: "Let it go", description: "Stop working on it.", web: a => [(r, e, c) => claims.letGo(r, e, c, a.id), `/board/${a.id}/letgo`, {}] },
  still_on_it: { dev: true, input: obj(ID), title: "Still on it", description: "Keep your claim from running out.", web: a => [(r, e, c) => claims.still(r, e, c, a.id), `/board/${a.id}/still`, {}] },
  done_item: { maint: true, public: a => !!a.add, input: obj({ ...ID, add: { type: "string", maxLength: 200 }, tick: { type: "integer", minimum: 1 } }), title: "Done means", description: "Add a Done means line (people read it, so a maintainer's waits as a draft), or tick one by its number in the list (1 is the first).",
    web: a => [(r, e) => maint.editDone(r, e, a.id), `/board/${a.id}/done`, { ...(a.add ? { add: s(a.add, 200) } : {}), ...(a.tick ? { tick: String(n(a.tick)) } : {}) }] },
  plan_version: { maint: true, input: obj({ ...ID, version: { type: "string", maxLength: 12 } }), title: "Plan for a version", description: "Plan it for a version (1.1.3), or clear with an empty version.",
    web: a => [(r, e) => setPlan(r, e, a.id), `/board/${a.id}/plan`, { planned_for: s(a.version, 12) }] },
  set_area: { maint: true, input: obj({ ...ID, area: { type: "string", enum: ["firmware", "site", "discord"] } }), title: "Area", description: "Firmware, site or Discord. An item whose fix is merged shows as released at once when it moves to site or Discord, and its followers are told.",
    web: a => [(r, e, c) => maint.setArea(r, e, c, a.id), `/board/${a.id}/area`, { area: s(a.area, 10) }] },
  needs_design: { maint: true, input: obj(ID), title: "Needs design", description: "Turn Needs design on or off. Off, the claim of a maintainer that waited for it starts at once, and the item is in progress.", web: a => [(r, e, c) => maint.toggleDesign(r, e, c, a.id), `/board/${a.id}/needs-design`, {}] },
  // Public: people read these, or they message people
  comment: { public: true, input: obj({ ...ID, body: { type: "string", maxLength: COMMENT_MAX } }, ["id", "body"]), title: "Comment", description: "Comment on it.",
    web: a => [(r, e, c) => postComment(r, e, a.id, c), `/board/${a.id}/comment`, { body: s(a.body, COMMENT_MAX) }], text: ["body"] },
  works: { public: true, input: obj(ID), title: "Works for me", description: "The test build fixed it for you.", web: a => [(r, e) => works(r, e, a.id), `/board/${a.id}/works`, {}] },
  still_broken: { public: true, input: obj(ID), title: "Still broken", description: "The test build did not fix it for you.", web: a => [(r, e, c) => broken(r, e, c, a.id), `/board/${a.id}/broken`, {}] },
  accept: { public: true, maint: true, input: obj(ID), title: "Accept", description: "Put a New request on the board. On a Draft (moved here from Discord or GitHub) it publishes it, as the Drafts page does.", web: a => [(r, e, c) => maint.accept(r, e, c, a.id), `/board/inbox/${a.id}/accept`, {}] },
  close: { public: true, maint: true, input: obj({ ...ID, reason: { type: "string", enum: [...CLOSE_KEYS, "other"] }, other: { type: "string", maxLength: OTHER_MAX } }, ["id", "reason"]), title: "Close",
    description: "Close it with one of the Board's reasons: not_zyperos (Not a ZyperOS thing: a game or a core's own bug), not_enough (Not enough to go on: please post again with steps), not_planned (Not planned: it does not fit ZyperOS), already_done (Already done in the last release), or other with your own words in one line in other.",
    web: a => [(r, e, c) => maint.close(r, e, c, a.id), `/board/inbox/${a.id}/close`, a.other ? { other: a.other } : { reason: s(a.reason, 120) }] },
  merge: { public: true, maint: true, input: obj({ ...ID, into: { type: "integer", minimum: 1 } }, ["id", "into"]), title: "Merge", description: "Merge it into another item: votes and followers move. Works on a Draft too.",
    web: a => [(r, e, c) => maint.merge(r, e, c, a.id, n(a.into)), `/board/inbox/${a.id}/merge/${n(a.into)}`, {}] },
  ask_reporter: { public: true, maint: true, input: obj({ ...ID, needs: { type: "array", items: { type: "string", enum: Object.keys(NEEDS) } }, note: { type: "string", maxLength: 300 } }, ["id", "needs"]),
    title: "Ask the reporter", description: "Ask the reporter for logs, the board, the version or more.",
    web: a => [(r, e, c) => asks.ask(r, e, c, a.id), `/board/${a.id}/ask`, { need: (Array.isArray(a.needs) ? a.needs : []).filter(k => NEEDS[k]).join(","), ...(a.note ? { note: s(a.note, 300) } : {}) }], text: ["note"] },
};

function summary(name, a) {
  const t = { comment: `Comment on #${a.id}: ${s(a.body, 200)}`, works: `Works for you on #${a.id}`, still_broken: `Still broken on #${a.id}`, accept: `Accept #${a.id}`,
    close: `Close #${a.id}: ${a.other || s(a.reason, 120)}`, merge: `Merge #${a.id} into #${n(a.into)}`, ask_reporter: `Ask #${a.id}'s reporter for ${(a.needs || []).join(", ")}${a.note ? `: ${s(a.note, 200)}` : ""}`, post: `Post ${a.kind === "bug" ? "a bug" : "an idea"}${a.for ? ` for ${a.for.name}` : ""}: ${s(a.title, 120)}` };
  return t[name] || `${name} #${a.id}`;
}

// Run a call as the person; the tool's name goes into the history
export async function runCall(env, ctx, person, client, name, a) {
  if (name === "post" && a.for) return postFor(env, person, a);
  if (name === "post") {
    const r = await act(env, ctx, person, client, (rq, e) => sendNew(rq, e, new URL(env.ORIGIN + "/board/new")), "/board/new",
      { kind: a.kind === "bug" ? "bug" : "idea", title: s(a.title, TITLE_MAX), body: s(a.body, BODY_MAX), handheld: handhelds().includes(a.handheld) ? a.handheld : "Every handheld",
        found_on: s(a.version || "I don't know", 40), confirm: "new" }, loc => /^\/board\/\d+\?sent=1$/.test(loc));
    const id = r.ok && (r.location.match(/^\/board\/(\d+)/) || [])[1];
    return id ? { done: true, url: `${env.ORIGIN}/board/${id}` } : { error: r.error || "It could not be posted." };
  }
  const d = DEFS[name];
  if (!d || !n(a.id)) return { error: "Not a valid call." };
  // The item must still be where the change makes sense (a draft may be old)
  if (STEP[name]) {
    const r = await env.DB.prepare("SELECT status FROM requests WHERE id = ?").bind(n(a.id)).first();
    if (!r || !STEP[name].includes(r.status)) return { error: r ? `#${n(a.id)} is ${STATUS[r.status] || r.status} now, so this no longer applies.` : "Not found." };
    // Accepting a Draft (moved here from Discord or GitHub) is the Drafts page's Publish
    if (name === "accept" && r.status === "draft") {
      const pub = await act(env, ctx, person, client, (rq, e) => saveDraft(rq, e, n(a.id)), `/board/inbox/${n(a.id)}/draft`, { action: "publish" });
      return pub.ok ? { done: true, url: `${env.ORIGIN}/board/${n(a.id)}` } : { error: pub.error };
    }
  }
  // Done means: the number in the list, as get_item shows it, to that line's id
  if (name === "done_item" && a.tick) {
    const row = await env.DB.prepare("SELECT id FROM done_items WHERE request_id = ? ORDER BY pos, id LIMIT 1 OFFSET ?").bind(n(a.id), n(a.tick) - 1).first();
    if (!row) return { error: "No such line in Done means." };
    a = { ...a, tick: row.id };
  }
  const [fn, path, fields] = d.web(a);
  const r = await act(env, ctx, person, client, fn, path, fields);
  return r.ok ? { done: true, url: `${env.ORIGIN}/board/${n(a.id)}` } : { error: r.error };
}

// Only the values that will run: numbers as numbers, text cut to what runs
export function clean(name, a) {
  const o = {};
  if (a.id !== undefined) o.id = n(a.id);
  if (a.into !== undefined) o.into = n(a.into);
  for (const k of ["title", "body", "reason", "note", "version", "add"]) if (a[k] !== undefined) o[k] = s(a[k], maxOf(name, k));
  if (a.other !== undefined) o.other = oneLine(a.other);
  if (a.tick !== undefined) o.tick = n(a.tick);
  if (Array.isArray(a.needs)) o.needs = a.needs.filter(k => NEEDS[k]);
  if (a.kind !== undefined) o.kind = a.kind === "bug" ? "bug" : "idea";
  if (a.handheld !== undefined) o.handheld = handhelds().includes(a.handheld) ? a.handheld : "Every handheld";
  if (a.for && typeof a.for === "object") o.for = { provider: String(a.for.provider), id: String(a.for.id), name: s(a.for.name, 60), url: s(a.for.url, 300) };
  return o;
}

// A maintainer's post in someone else's name (MCP post's "for"): the account
// it came from, as an import's. Their own at once, with their vote, when they
// signed in with that account; else theirs at their first sign-in. It runs
// only from an approved draft, so it goes on the board as Accepted.
const FOR = { discord: /^\d{15,25}$/, github: /^\d{1,20}$/ };
export function forError(f) {
  if (!f || typeof f !== "object" || !FOR[f.provider]) return "for.provider is discord or github: the accounts that can sign in to the Board.";
  if (!FOR[f.provider].test(String(f.id || ""))) return `for.id is the ${f.provider === "github" ? "GitHub" : "Discord"} account's number.`;
  if (!String(f.name || "").trim()) return "for.name is the name they go by there.";
  if (!/^https:\/\/\S+$/.test(String(f.url || ""))) return "for.url is an https link to where they asked for it.";
  return null;
}
async function postFor(env, person, a) {
  const err = forError(a.for);
  if (err) return { error: err };
  const db = env.DB, f = a.for;
  const who = await db.prepare("SELECT person_id FROM identities WHERE provider = ? AND provider_id = ?").bind(f.provider, f.id).first();
  const id = await createRequest(db, { kind: a.kind === "bug" ? "bug" : "idea", title: cutTitle(a.title), body: s(a.body, BODY_MAX), status: "accepted",
    handheld: handhelds().includes(a.handheld) ? a.handheld : "Every handheld", found_on: a.version ? s(a.version, 40) : undefined,
    person_id: who ? who.person_id : null, origin_provider: f.provider, origin_id: f.id, origin_name: s(f.name, 60), origin_url: s(f.url, 300) });
  if (who) await addVote(db, id, who.person_id);
  await addEvent(db, id, `Posted for ${s(f.name, 60)} by ${person.name}`, person.id);
  await (await import("../meaning.js")).indexRequest(env, id);
  return { done: true, url: `${env.ORIGIN}/board/${id}` };
}
// why: one line beside the draft (ZyperBot's reason), never run
export async function draftIt(env, person, client, name, raw, why = null) {
  let a = clean(name, raw);
  if (name === "close") {
    const c = await closeArgs(env, a);
    if (c.error) return { error: c.error };
    a = c.a;
  }
  // A draft runs only what its page shows: a line and a tick go in one call each
  if (name === "done_item" && a.add && a.tick !== undefined) return { error: "Add a line and tick a line in one call each." };
  if (name !== "post" && !a.id) return { error: "Give the item's number (id)." };
  const waiting = (await env.DB.prepare("SELECT COUNT(*) AS c FROM mcp_drafts WHERE person_id = ? AND status = 'waiting'").bind(person.id).first()).c;
  if (!unlimited(person) && waiting >= MAX_WAITING) return { error: `${MAX_WAITING} drafts already wait for your OK. Approve or drop some on the Board first.` };
  const r = await env.DB.prepare("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, request_id, why, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?) RETURNING id")
    .bind(person.id, client, name, JSON.stringify(a), summary(name, a), n(a.id) || null, why ? oneLine(why) : null, now()).first();
  return { draft: r.id, waiting: `Waiting for your OK: ${env.ORIGIN}/board/inbox/sessions`, summary: summary(name, a) };
}

const tool = (name, d) => ({ name, title: d.title, description: d.description + (d.public === true ? " A maintainer's change waits for their OK as a draft." : ""), input: d.input,
  scope: "write", maint: d.maint, dev: d.dev,
  async run({ env, ctx, person, client, args }) {
    if (!n(args.id)) return { error: "Give the item's number (id)." };
    const long = tooLong(name, args);
    if (long) return long;
    const pub = typeof d.public === "function" ? d.public(args) : d.public;
    if (pub && person.roles.has("maint")) return draftIt(env, person, client, name, args);
    return runCall(env, ctx, person, client, name, args);
  } });

export const WRITES = [
  ...Object.entries(DEFS).map(([k, d]) => tool(k, d)),
  // Only maintainers see the mark (src/urgent.js), so it is no public change:
  // it runs at once, with no draft, and is kept with the tool's name
  { name: "set_urgent", title: "Urgent", scope: "write", maint: true,
    description: `Maintainers: mark an open item urgent, with why, so that its work goes first in the build queue, or take the mark off. Only maintainers see the mark and the reason, in the item's history.`,
    input: obj({ ...ID, on: { type: "boolean", description: "true sets it, false takes it off" }, why: { type: "string", maxLength: WHY_MAX, description: "Why it goes first; needed when on is true" } }, ["id", "on"]),
    async run({ env, person, client, args }) {
      if (!n(args.id)) return { error: "Give the item's number (id)." };
      if (typeof args.on !== "boolean") return { error: "on is true or false." };
      return markUrgent(env, person, client, n(args.id), args.on, args.why);
    } },
  // Nothing that people read as words, and nobody is told: at once too
  { name: "recount", title: "Count an item again", scope: "write", maint: true,
    description: "Maintainers: count an item's votes and its step's date again from its votes and events, and keep the right numbers; for every item with no id. For the alarm kept. Note first what was wrong: the answer names each number that was mended (kept, counted), and a wrong one means a way to write that the triggers miss.",
    input: obj({ ...ID }, []),
    async run({ env, args }) {
      if (args.id !== undefined && !n(args.id)) return { error: "Give the item's number (id), or none for every item." };
      return recount(env.DB, n(args.id) || null);
    } },
  { name: "drop_draft", title: "Drop a draft", scope: "write", maint: true,
    description: "Maintainers: drop one of your tools' drafts that still waits for your OK (the id from drafts), so it never runs.",
    input: { type: "object", properties: { id: { type: "integer", minimum: 1 } }, required: ["id"], additionalProperties: false },
    async run({ env, person, args }) {
      const id = n(args.id);
      if (!id) return { error: "Give the draft's number (id)." };
      const d = await env.DB.prepare("UPDATE mcp_drafts SET status = 'dropped' WHERE id = ? AND person_id = ? AND status = 'waiting' RETURNING id").bind(id, person.id).first();
      if (d) return { dropped: id };
      const was = await env.DB.prepare("SELECT status FROM mcp_drafts WHERE id = ? AND person_id = ?").bind(id, person.id).first();
      return { error: was ? `Draft ${id} is not waiting: ${was.status === "done" ? "it already ran" : "it was dropped"}.` : "No such draft of yours." };
    } },
  { name: "post", title: "Post a bug or idea", scope: "write",
    description: "Post a bug or an idea to New. First call shows similar items; call again with confirm: true to post. A maintainer's post waits for their OK as a draft. A maintainer can post in someone else's name with for (their Discord or GitHub account): approved, it goes on the board as Accepted and is theirs when they sign in.",
    input: { type: "object", properties: { kind: { type: "string", enum: ["bug", "idea"] }, title: { type: "string", maxLength: TITLE_MAX }, body: { type: "string", maxLength: BODY_MAX },
      handheld: { type: "string" }, version: { type: "string", maxLength: 40 }, confirm: { type: "boolean" },
      for: { type: "object", description: "Maintainers only: post it in someone else's name, so it is theirs when they sign in.",
        properties: { provider: { type: "string", enum: ["discord", "github"] }, id: { type: "string", description: "Their account's number there" },
          name: { type: "string", maxLength: 60 }, url: { type: "string", description: "An https link to where they asked for it" } },
        required: ["provider", "id", "name", "url"], additionalProperties: false } }, required: ["kind", "title"], additionalProperties: false },
    async run({ env, ctx, person, client, args }) {
      const long = tooLong("post", args);
      if (long) return long;
      if (args.for) {
        if (!person.roles.has("maint")) return { error: "Only a maintainer posts in someone else's name." };
        const err = forError(args.for);
        if (err) return { error: err };
      }
      if (!args.confirm) {
        const sim = await findSimilar(env, `${s(args.title, TITLE_MAX)} ${s(args.body, BODY_MAX)}`, handhelds().includes(args.handheld) ? args.handheld : "");
        if (sim.length) return { similar: sim.map(x => ({ id: x.id, title: x.title, url: `${env.ORIGIN}/board/${x.id}` })), next: "If none of these is it, call post again with confirm: true." };
      }
      if (person.roles.has("maint")) return draftIt(env, person, client, "post", args);
      return runCall(env, ctx, person, client, "post", args);
    } },
];
