// Requests: posting, the similar ones, votes and follows, who may see what.
import { award } from "./bones.js";
import { html, redirect, done } from "./http.js";
import { now, createRequest, firstStatus, requestById, countSince, freesAt, addEvent, getSetting, setStatus } from "./db.js";
import { notify } from "./notify.js";
import { page } from "./pages/layout.js";
import { zyper } from "./pages/zyper.js";
import { currentPerson } from "./auth/session.js";
import { HANDHELDS } from "./gen/devices.js";
import { claimTicket, TICKET } from "./tickets.js";
import { BOARD_HANDHELDS, BOARD_GROUPS } from "./gen/boards.js";
import { tr, en, tk } from "./i18n.js";

export { BOARD_HANDHELDS, BOARD_GROUPS };
const BOARD_NAMES = new Set(BOARD_GROUPS.flatMap(g => g.names));
// The handheld as written: a listed one, or the name typed for Another handheld
export function pickHandheld(f, kind) {
  const picked = String(f.get("handheld") || "");
  if (picked === "Another handheld") {
    const other = [...String(f.get("handheld_other") || "").replace(/\s+/g, " ").trim()].slice(0, 40).join("");
    return other ? { hh: other } : { error: kind === "bug" ? tr("Write which handheld you have.") : null, hh: "Every handheld" };
  }
  if (handhelds().includes(picked)) return { hh: picked };
  return kind === "bug" ? { error: tr("Pick your handheld.") } : { hh: "Every handheld" };
}
// A board only for a handheld that has boards, and only one of the Installer's names
// How a bug's version got onto the card: the Installer's three ways, or System Update
export const INSTALLS = [tk("Installer: Erase and install"), tk("Installer: Update card"), tk("Installer: Update over Flash Drive"), tk("System Update on the handheld")];
// A test build's version as a handheld names it (1.1.2-r36sfeat.1), and the
// Last Restart code ("K1W · 0.6 s"): checked, so a link cannot put anything else on a request
export const TEST_VERSION = /^\d{1,3}\.\d{1,3}\.\d{1,3}(-[0-9a-z]{1,16}(\.[0-9a-z]{1,8}){0,3})?$/i;
export const cleanRestart = s => { const v = String(s || "").replace(/\u00a0/g, " ").trim(); return /^[A-Z][A-Z0-9]{1,3}( · \d{1,6}(\.\d{1,2})? s)?$/.test(v) ? v : null; };
export const pickBoard = (f, hh) => BOARD_HANDHELDS.includes(hh) && BOARD_NAMES.has(String(f.get("board") || "")) ? String(f.get("board")) : null;

export const TITLE_MAX = 120, BODY_MAX = 5000;
const DAY = 86400000;
export const ON_BOARD = ["accepted", "progress", "ready", "released"];

// At most 120 characters, cut at a word, never through an emoji
export function cutTitle(t) {
  const s = [...String(t || "").replace(/\s+/g, " ").trim()];
  if (s.length <= TITLE_MAX) return s.join("");
  const cut = s.slice(0, TITLE_MAX + 1);
  const sp = cut.lastIndexOf(" ");
  return (sp > 60 ? cut.slice(0, sp) : s.slice(0, TITLE_MAX)).join("").trim();
}

// The versions a bug can be found on: the newest stable and rc (kept by the
// release webhook), else the VERSIONS var
export async function versions(env) {
  const v = (await getSetting(env.DB, "versions")) || env.VERSIONS || "";
  return v.split(",").map(s => s.trim()).filter(Boolean);
}
// The site's handhelds, then "Another handheld" and "Every handheld"
export const handhelds = () => [...HANDHELDS.filter(h => h !== "Every handheld"), "Another handheld", "Every handheld"];
export const votesLabel = n => tr("{n} votes", { n });
const capital = s => s ? s.charAt(0).toUpperCase() + s.slice(1) : s;

// Who may see a request
export function canSee(r, viewer) {
  if (!r) return false;
  if (r.status === "hidden" || r.status === "draft") return !!viewer && viewer.roles.has("maint");
  if (r.status === "new") return !!viewer;
  return true;
}

const STOP = new Set(["with", "that", "this", "when", "after", "from", "have", "does", "what", "they", "there", "would", "could", "should", "please", "also", "just", "like", "some", "into", "your", "about"]);
export const words = t => [...new Set(String(t || "").toLowerCase().normalize("NFKD").replace(/[^\p{L}\p{N}\s]/gu, "").split(/\s+/)
  .filter(w => w.length >= 4 && !STOP.has(w)))];

// Requests that look like this text: title words count twice, body words
// once, the same handheld one more; the best 5
export async function similar(db, text, handheld, { exclude = 0, includeNew = true } = {}) {
  const ws = words(text);
  if (!ws.length) return [];
  const rows = (await db.prepare(`SELECT r.id, r.title, r.body, r.status, r.handheld,
      r.votes_n AS votes
    FROM requests r WHERE r.status IN ('new', 'accepted', 'progress', 'ready', 'released') AND (? OR r.status != 'new') AND r.id != ? ORDER BY r.id DESC LIMIT 1000`).bind(includeNew ? 1 : 0, exclude).all()).results;
  const flat = s => String(s || "").toLowerCase().normalize("NFKD").replace(/[^\p{L}\p{N}\s]/gu, "");
  return rows.map(r => {
    const t = flat(r.title), b = flat(r.body);
    let score = 0;
    for (const w of ws) { if (t.includes(w)) score += 2; else if (b.includes(w)) score += 1; }
    if (score && handheld && r.handheld === handheld) score += 1;
    return { id: r.id, title: r.title, status: r.status, votes: r.votes, handheld: r.handheld, score };
  }).filter(r => r.score >= 2).sort((a, b) => b.score - a.score || b.votes - a.votes).slice(0, 5)
    .map(({ score, ...r }) => r);
}

// How many requests a person may post in a day
export function dayLimit(p) {
  // Maintainers post imports and drafts. (A GitHub sign-in alone is anyone's, so it gets no more.)
  if (p.roles && p.roles.has("maint")) return Infinity;
  const young = now() - p.created_at < DAY || (p.discord_created_at && now() - p.discord_created_at < 7 * DAY);
  return young ? YOUNG_DAY : DAY_POSTS;
}
// New posts in 24 hours: a new account (a day on the Board, or a Discord
// account under 7 days) gets a few, enough for a tester's first bugs
export const YOUNG_DAY = 3, DAY_POSTS = 10;
// The words when the day's posts are used, with the real time to wait
export async function dayFullWords(db, p, lim) {
  const { waitWords } = await import("./limits.js");
  return tr("You posted {n} in the last 24 hours. Try again {when}.", { n: lim, when: waitWords(await freesAt(db, "requests", p.id, lim, DAY) - now()) });
}

// One row, also for someone who follows it already
export const follow = (db, requestId, personId) => db.prepare("INSERT OR IGNORE INTO follows (request_id, person_id) VALUES (?, ?)").bind(requestId, personId);
export async function addVote(db, requestId, personId) {
  await db.batch([
    db.prepare("INSERT OR IGNORE INTO votes (request_id, person_id) VALUES (?, ?)").bind(requestId, personId),
    follow(db, requestId, personId),
  ]);
}

const back = id => "/board/signin?return=" + encodeURIComponent(`/board/${id}`);

export async function toggleVote(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect(back(id));
  const r = await requestById(env.DB, id, p.id);
  if (!canSee(r, p)) return redirect("/board");
  const f = await req.formData().catch(() => new FormData());
  if (f.get("same") === "1") { await addVote(env.DB, id, p.id); return done(`/board/${id}`, "voted"); }
  if (r.voted) await env.DB.prepare("DELETE FROM votes WHERE request_id = ? AND person_id = ?").bind(id, p.id).run();
  else await addVote(env.DB, id, p.id);
  return done(f.get("return") === "board" ? "/board" : `/board/${id}`, r.voted ? "unvoted" : "voted");
}

export async function toggleFollow(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect(back(id));
  const r = await requestById(env.DB, id, p.id);
  if (!canSee(r, p)) return redirect("/board");
  await (r.followed ? env.DB.prepare("DELETE FROM follows WHERE request_id = ? AND person_id = ?").bind(id, p.id) : follow(env.DB, id, p.id)).run();
  return done(`/board/${id}`, r.followed ? "unfollowed" : "followed");
}

// A new request. Returns {id} or {error, status} or {similar}
export async function postRequest(env, p, f) {
  const kind = f.get("kind") === "bug" ? "bug" : "idea";
  const title = capital(cutTitle(f.get("title")));
  const body = String(f.get("body") || "").trim().slice(0, BODY_MAX);
  const ph = pickHandheld(f, kind);
  if (ph.error) return { error: ph.error, status: 400 };
  const hh = ph.hh;
  const board = pickBoard(f, hh);
  const vs = await versions(env);
  const ver = String(f.get("found_on") || "");
  if (kind === "bug" && !vs.includes(ver) && !TEST_VERSION.test(ver) && ver !== "I don't know") return { error: tr("Pick the version (MENU > About ZyperOS shows it), or I don't know."), status: 400 };
  const found = kind === "bug" && (vs.includes(ver) || TEST_VERSION.test(ver)) ? ver : null;
  const restart = kind === "bug" ? cleanRestart(f.get("restart")) : null;
  const installed = kind === "bug" && INSTALLS.includes(String(f.get("installed"))) ? String(f.get("installed")) : null;
  if (!title) return { error: tr("Give it a title: one line that says what it is."), status: 400 };
  if (p.blocked) return { error: tr("You cannot post here."), status: 403 };
  const n = await countSince(env.DB, "requests", p.id, now() - DAY);
  const lim = dayLimit(p);
  if (n >= lim) return { error: await dayFullWords(env.DB, p, lim), status: 429 };
  if (f.get("confirm") !== "new") {
    const sim = await (await import("./meaning.js")).findSimilar(env, title + " " + body, hh);
    if (sim.length) return { similar: sim, draft: { kind, title, body, handheld: String(f.get("handheld") || ""), handheld_other: String(f.get("handheld_other") || ""), board: board || "", found_on: found || "", installed: installed || "", restart: restart || "", t: TICKET.test(String(f.get("t") || "")) ? String(f.get("t")) : "" } };
  }
  const id = await createRequest(env.DB, { kind, title, body, handheld: hh, board, found_on: found, installed, restart, person_id: p.id, status: firstStatus(p) });
  // The logs the handheld sent, when the report came from its code
  if (kind === "bug" && f.get("t")) await claimTicket(env, String(f.get("t")), id, p);
  await addVote(env.DB, id, p.id);
  await addEvent(env.DB, id, en("Posted by {name}", { name: p.name }), p.id);
  // Its meaning, for the next person's "Is it one of these?"
  await (await import("./meaning.js")).indexRequest(env, id);
  return { id };
}

// At Ready to test: "Works for me" counts once a person; "Still broken" comes
// from the reporter, people who voted or follow, and maintainers.
export async function works(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect(back(id));
  const r = await requestById(env.DB, id, p.id);
  if (!r || !["ready", "released"].includes(r.status)) return redirect(`/board/${id}`);
  await env.DB.prepare("INSERT OR IGNORE INTO works (request_id, person_id) VALUES (?, ?)").bind(id, p.id).run();
  // Testing a fix before its release, by someone who cares about it: the
  // release confirms it (src/bones.js onShipped)
  if (r.status === "ready" && (r.person_id === p.id || r.voted || r.followed)) await award(env, p.id, "verify", `req:${id}`, 5, { held: true });
  return done(`/board/${id}`, "works");
}

export async function broken(req, env, ctx, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect(back(id));
  const r = await requestById(env.DB, id, p.id);
  if (!r || !["ready", "released"].includes(r.status)) return redirect(`/board/${id}`);
  if (!(r.person_id === p.id || r.voted || r.followed || p.roles.has("maint")) || p.blocked) {
    return page({ title: tr("Still broken"), status: 403, body: html`<h1>${tr("Only people who follow it can say that")}</h1><p class="sub">${tr("Vote for it or follow it first, then try the test build.")}</p><p><a href="${`/board/${id}`}">${tr("Back")}</a></p>` });
  }
  if (r.status === "ready") {
    await award(env, p.id, "verify", `req:${id}`, 5, { held: true, ctx });
    await env.DB.prepare("DELETE FROM works WHERE request_id = ? AND person_id = ?").bind(id, p.id).run();
    // The fix that was tried no longer finishes it: a new Fixes PR has to
    await env.DB.prepare("UPDATE prs SET rel = 'part' WHERE request_id = ? AND rel = 'fixes'").bind(id).run();
    await setStatus(env.DB, id, "progress", en("Still broken on {v} ({name})", { v: r.ready_in, name: p.name }), {}, p.id);
    await notify(env, ctx, id, en("Still broken on {v}, says {name}.", { v: r.ready_in, name: p.name }), { to: "claimers", actor: p.id });
    return done(`/board/${id}`, "broken");
  }
  // One follow-up per person per request, inside the daily limit
  const before = await env.DB.prepare("SELECT id FROM requests WHERE person_id = ? AND body LIKE ?").bind(p.id, `It came back after #${id} was released%`).first();
  if (before) return redirect(`/board/${before.id}`);
  const lim = dayLimit(p);
  if (await countSince(env.DB, "requests", p.id, now() - DAY) >= lim) return page({ title: tr("Not now"), status: 429, body: html`<h1>${tr("Not now")}</h1><p class="sub">${await dayFullWords(env.DB, p, lim)}</p>` });
  const nid = await createRequest(env.DB, { kind: "bug", title: cutTitle(`Still broken in ${r.released_in}: ${r.title}`), body: `It came back after #${id} was released in ${r.released_in}.`,
    handheld: r.handheld, found_on: r.released_in, person_id: p.id, status: firstStatus(p) });
  await addVote(env.DB, nid, p.id);
  await addEvent(env.DB, nid, en("Posted by {name}, after #{id}", { name: p.name, id }), p.id);
  await addEvent(env.DB, id, en("Still broken in {v}: #{id}", { v: r.released_in, id: nid }));
  return done(`/board/${nid}`, "sent");
}

export async function readyBlock(env, r, p) {
  if (r.status !== "ready" && r.status !== "released") return "";
  const n = (await env.DB.prepare("SELECT COUNT(*) AS n FROM works WHERE request_id = ?").bind(r.id).first()).n;
  const said = p && await env.DB.prepare("SELECT 1 FROM works WHERE request_id = ? AND person_id = ?").bind(r.id, p.id).first();
  const people = tr("{n} people say it works", { n });
  const follows = p && (r.person_id === p.id || r.voted || r.followed);
  if (r.status === "released") return n ? html`<p class="small">${people}.</p>` : "";
  const tag = "v" + r.ready_in;
  return html`<section class="readybox">${zyper("hop", "small")}<h2>${tr("Ready to test in {v}", { v: r.ready_in })}</h2>
<p>${tr("Install the test build, try it, then tell us.")}${n ? html` ${people}.` : ""}</p>
<div class="btns"><a class="btn dl" href="${"https://github.com/tarikbc/ZyperOS/releases/tag/" + tag}">${tr("Get {v}", { v: r.ready_in })}</a>
${follows ? html`${said ? html`<span class="said">${tr("You said it works")}</span>` : html`<form method="post" action="${`/board/${r.id}/works`}"><button class="btn">${tr("Works for me")}</button></form>`}
<form method="post" action="${`/board/${r.id}/broken`}"><button class="btn">${tr("Still broken")}</button></form>` : ""}</div></section>`;
}
