// Claims: who works on a request. Activity (a PR, a developer comment,
// "Still on it") keeps a claim; 14 days without any ends it, after a warning
// at day 11. A claim on a "Needs design" request waits for a maintainer: when
// the design is agreed, a maintainer's own starts at once, and anyone else's
// shows in To review until a maintainer approves it.
import { remind } from "./asks.js";
import { expireTickets } from "./tickets.js";
import { html, redirect, done } from "./http.js";
import { now, requestById, setStatus, addEvent } from "./db.js";
import { currentPerson } from "./auth/session.js";
import { notify } from "./notify.js";
import { page, notFound } from "./pages/layout.js";
import { tr, en, tk, lang, locale } from "./i18n.js";

const DAY = 86400000, WARN = 11 * DAY, END = 14 * DAY;

// Activity by someone on the claim, or by anyone when personId is null (a PR)
export async function touch(db, requestId, personId = null) {
  const on = personId == null ? true : await db.prepare("SELECT 1 FROM claim_people WHERE request_id = ? AND person_id = ?").bind(requestId, personId).first();
  // To the hour: a claim runs out after days, and each write makes every kept page old
  if (on) await db.prepare("UPDATE claims SET last_activity = ?1, warned = 0 WHERE request_id = ?2 AND (warned = 1 OR last_activity < ?1 - 3600000)").bind(now(), requestId).run();
}

const refuse = (id, msg, status = 403) => page({ title: tr("Claim"), status, body: html`<h1>${msg}</h1><p><a href="${`/board/${id}`}">${tr("Back to the request")}</a></p>` });
async function dev(req, env, id) {
  const p = await currentPerson(req, env);
  const r = p && await requestById(env.DB, id, p.id);
  return [p, r];
}
const isDev = p => !!p && !p.blocked && (p.roles.has("dev") || p.roles.has("maint"));
const WORKABLE = ["accepted", "progress"];

export async function claim(req, env, ctx, id) {
  const [p, r] = await dev(req, env, id);
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(`/board/${id}`));
  if (!isDev(p)) return refuse(id, tr("Developers sign in with GitHub to work on a request."));
  if (!r || r.status !== "accepted") return refuse(id, tr("This request cannot be claimed now."));
  const db = env.DB, t = now();
  const asked = await db.prepare("SELECT c.created_at AS at FROM claims c JOIN claim_people cp ON cp.request_id = c.request_id AND cp.person_id = ? WHERE c.request_id = ? AND c.approved = 0").bind(p.id, id).first();
  if (asked) return refuse(id, tr("Your request from {date} waits for a maintainer's approval.", { date: new Date(asked.at).toLocaleDateString(locale(lang()), { day: "numeric", month: "short", timeZone: "UTC" }) }), 409);
  // A developer holds 5 claims at a time; a maintainer runs the Board and
  // works on as many as the release needs
  if (!p.roles.has("maint")) {
    const mine = await db.prepare("SELECT COUNT(*) AS n FROM claim_people WHERE person_id = ?").bind(p.id).first();
    if (mine.n >= 5) return refuse(id, tr("You can work on 5 at a time. Finish or let go of one first."));
  }
  const wait = r.needs_design ? 0 : 1;
  // One claim a request, even for two taps at once
  const took = await db.prepare("INSERT OR IGNORE INTO claims (request_id, approved, last_activity, created_at) VALUES (?, ?, ?, ?)").bind(id, wait, t, t).run();
  if (!took.meta.changes) return redirect(`/board/${id}`);
  await db.batch([db.prepare("INSERT OR IGNORE INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, p.id),
    db.prepare("DELETE FROM interest WHERE request_id = ? AND person_id = ?").bind(id, p.id)]);
  if (wait) {
    await setStatus(db, id, "progress", en("{name} works on it", { name: p.name }), {}, p.id);
    await notify(env, ctx, id, en("{name} is working on it.", { name: p.name }), { to: "followers", actor: p.id });
  } else await addEvent(db, id, en("{name} asked to work on it", { name: p.name }), p.id);
  return done(`/board/${id}`, wait ? "claimed" : "asked");
}

const claimers = async (db, id) => (await db.prepare("SELECT pe.id, pe.name FROM claim_people cp JOIN people pe ON pe.id = cp.person_id WHERE cp.request_id = ?").bind(id).all()).results;
// The design is agreed (toggleDesign in src/maint.js). A claim that waited for
// it and is a maintainer's own, whichever maintainer agreed the design, has
// nobody left to ask: it is approved, and the item is in progress, as one step
// in its history. Anyone else's still waits for a maintainer (waitingClaims)
const MAINT = "EXISTS (SELECT 1 FROM claim_people cp JOIN identities i ON i.person_id = cp.person_id AND i.provider = 'github' JOIN role_cache rc ON rc.github_id = i.provider_id WHERE cp.request_id = claims.request_id AND rc.role = 'maint')";
export async function designAgreed(env, ctx, id, by) {
  const own = await env.DB.prepare(`UPDATE claims SET approved = 1, last_activity = ? WHERE request_id = ? AND approved = 0 AND ${MAINT}
    AND EXISTS (SELECT 1 FROM requests r WHERE r.id = claims.request_id AND r.status = 'accepted') RETURNING request_id`).bind(now(), id).first();
  if (!own) return addEvent(env.DB, id, en("Design is agreed"), by.id);
  const [who] = await claimers(env.DB, id);
  await setStatus(env.DB, id, "progress", en("Design is agreed. {name} works on it", { name: who.name }), {}, who.id);
  await notify(env, ctx, id, en("{name} is working on it.", { name: who.name }), { to: ["followers", "claimers"], actor: by.id });
}
// The asks to work on an item that wait for a maintainer's OK and for nothing
// else: its design is agreed. The oldest first. CROSS JOIN: from the claims,
// which are fewer than the accepted items
export const waitingClaims = async db => (await db.prepare(`SELECT r.id, r.title, c.created_at AS at, (SELECT group_concat(pe.name, ', ') FROM claim_people cp JOIN people pe ON pe.id = cp.person_id WHERE cp.request_id = c.request_id) AS names
  FROM claims c CROSS JOIN requests r ON r.id = c.request_id WHERE c.approved = 0 AND r.needs_design = 0 AND r.status = 'accepted' ORDER BY c.created_at`).all()).results;

export async function approve(req, env, ctx, id) {
  const [p, r] = await dev(req, env, id);
  if (!p || !p.roles.has("maint") || !r || !WORKABLE.includes(r.status)) return notFound();
  const c = await env.DB.prepare("SELECT approved FROM claims WHERE request_id = ?").bind(id).first();
  if (!c || c.approved) return redirect(`/board/${id}`);
  await env.DB.prepare("UPDATE claims SET approved = 1, last_activity = ? WHERE request_id = ?").bind(now(), id).run();
  const who = await claimers(env.DB, id);
  const names = who.map(x => x.name).join(", ");
  await setStatus(env.DB, id, "progress", null);
  for (const w of who) await addEvent(env.DB, id, en("{name} works on it", { name: w.name }), w.id);
  await notify(env, ctx, id, en("{names} is working on it.", { names }), { to: ["followers", "claimers"], actor: p.id });
  return done(`/board/${id}`, "approved");
}

export async function join(req, env, ctx, id) {
  const [p, r] = await dev(req, env, id);
  if (!isDev(p) || !r || !WORKABLE.includes(r.status)) return refuse(id, tr("Developers sign in with GitHub to work on a request."));
  if (!(await env.DB.prepare("SELECT 1 FROM claims WHERE request_id = ? AND approved = 1").bind(id).first())) return redirect(`/board/${id}`);
  await env.DB.batch([env.DB.prepare("INSERT OR IGNORE INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, p.id),
    env.DB.prepare("DELETE FROM interest WHERE request_id = ? AND person_id = ?").bind(id, p.id)]);
  await touch(env.DB, id, p.id);
  await notify(env, ctx, id, en("{name} joined the work on #{id}.", { name: p.name, id }), { to: "claimers", actor: p.id });
  return done(`/board/${id}`, "joined");
}

// Interested: a developer's public "I'd like to work on this", with no limit
// and no change to the item; pressed again, it goes
const LOOKABLE = ["accepted", "progress", "ready"];
export async function interest(req, env, ctx, id) {
  const [p, r] = await dev(req, env, id);
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(`/board/${id}`));
  if (!isDev(p)) return refuse(id, tr("Developers sign in with GitHub to mark what they would like to work on."));
  if (!r || !LOOKABLE.includes(r.status)) return refuse(id, tr("This request is not open for work now."));
  const gone = await env.DB.prepare("DELETE FROM interest WHERE request_id = ? AND person_id = ? RETURNING person_id").bind(id, p.id).first();
  if (!gone) await env.DB.prepare("INSERT OR IGNORE INTO interest (request_id, person_id, created_at) VALUES (?, ?, ?)").bind(id, p.id, now()).run();
  const f = await req.formData().catch(() => null);
  return done(f && f.get("return") === "board" ? "/board" : `/board/${id}`, gone ? "uninterested" : "interested");
}
const names = list => list.length < 2 ? list.join("") : tr("{list} and {last}", { list: list.slice(0, -1).join(", "), last: list.at(-1) });

export async function still(req, env, ctx, id) {
  const [p, r] = await dev(req, env, id);
  if (!isDev(p) || !r || !WORKABLE.includes(r.status)) return notFound();
  await touch(env.DB, id, p.id);
  return done(`/board/${id}`, "still");
}

// A claim's rows go, and nothing else changes (the request is closing anyway)
export async function dropClaim(db, id) {
  await db.batch([db.prepare("DELETE FROM claim_people WHERE request_id = ?").bind(id), db.prepare("DELETE FROM claims WHERE request_id = ?").bind(id)]);
}

// A blocked person leaves every claim; a claim left with nobody opens again
export async function leaveAllClaims(env, personId) {
  const mine = (await env.DB.prepare("SELECT request_id FROM claim_people WHERE person_id = ?").bind(personId).all()).results;
  await env.DB.prepare("DELETE FROM claim_people WHERE person_id = ?").bind(personId).run();
  for (const c of mine) {
    const left = await env.DB.prepare("SELECT COUNT(*) AS n FROM claim_people WHERE request_id = ?").bind(c.request_id).first();
    if (!left.n) await endClaim(env, c.request_id);
  }
}

// A maintainer ends anyone's claim (someone who holds one and does nothing)
export async function endByMaintainer(req, env, ctx, id) {
  const [p] = await dev(req, env, id);
  if (!p || !p.roles.has("maint")) return notFound();
  if (await env.DB.prepare("SELECT 1 FROM claims WHERE request_id = ?").bind(id).first()) {
    await notify(env, ctx, id, en("A maintainer opened #{id} again for others.", { id }), { to: "claimers", actor: p.id });
    await endClaim(env, id);
  }
  return done(`/board/${id}`, "ended");
}

export async function decline(req, env, ctx, id) {
  const [p] = await dev(req, env, id);
  if (!p || !p.roles.has("maint")) return notFound();
  const c = await env.DB.prepare("SELECT c.approved, r.needs_design FROM claims c JOIN requests r ON r.id = c.request_id WHERE c.request_id = ?").bind(id).first();
  if (c && !c.approved) {
    // With the design agreed, the design is not what the ask waits for
    await notify(env, ctx, id, c.needs_design ? en("Not yet: #{id} needs its design agreed before work starts.", { id }) : en("Not yet: a maintainer did not approve the ask to work on #{id}.", { id }), { to: "claimers", actor: p.id });
    await dropClaim(env.DB, id);
    await addEvent(env.DB, id, en("The ask to work on it ended"));
  }
  return done(`/board/${id}`, "declined");
}

async function endClaim(env, id) {
  const db = env.DB;
  await db.batch([db.prepare("DELETE FROM claim_people WHERE request_id = ?").bind(id), db.prepare("DELETE FROM claims WHERE request_id = ?").bind(id)]);
  const r = await db.prepare("SELECT status FROM requests WHERE id = ?").bind(id).first();
  if (r && r.status === "progress") await setStatus(db, id, "accepted", en("Open again"));
  else await addEvent(db, id, en("Open again"));
}

export async function letGo(req, env, ctx, id) {
  const [p, r] = await dev(req, env, id);
  if (!p || !r) return notFound();
  const gone = await env.DB.prepare("DELETE FROM claim_people WHERE request_id = ? AND person_id = ?").bind(id, p.id).run();
  if (!gone.meta.changes) return redirect(`/board/${id}`);
  const left = await env.DB.prepare("SELECT COUNT(*) AS n FROM claim_people WHERE request_id = ?").bind(id).first();
  if (!left.n) await endClaim(env, id);
  return done(`/board/${id}`, "letgo");
}

// The daily cron: warn at day 11, end at day 14
export async function expireClaims(env, ctx, t = now()) {
  const db = env.DB;
  await remind(env, ctx, t);
  await expireTickets(env, t);
  const ending = (await db.prepare("SELECT request_id FROM claims WHERE approved = 1 AND last_activity < ?").bind(t - END).all()).results;
  for (const c of ending) await endClaim(env, c.request_id);
  // An ask that waited 14 days for a design ends too
  const asks = (await db.prepare("SELECT request_id FROM claims WHERE approved = 0 AND last_activity < ?").bind(t - END).all()).results;
  for (const c of asks) { await dropClaim(db, c.request_id); await addEvent(db, c.request_id, en("The ask to work on it ended")); }
  const warn = (await db.prepare("SELECT request_id FROM claims WHERE approved = 1 AND warned = 0 AND last_activity < ?").bind(t - WARN).all()).results;
  for (const c of warn) {
    await db.prepare("UPDATE claims SET warned = 1 WHERE request_id = ?").bind(c.request_id).run();
    await notify(env, ctx, c.request_id, en("Your claim on #{id} ends in 3 days. A PR, a comment or Still on it keeps it.", { id: c.request_id }), { to: "claimers" });
  }
}

const first = s => [...String(s || "?")][0].toUpperCase();
const ago = t => { const d = Math.floor((now() - t) / DAY); return d <= 0 ? tr("today") : d === 1 ? tr("yesterday") : tr("{n} days ago", { n: d }); };
// The work on an item, for the card at the top of its page: who works on
// it, its PRs, Done means (done: from maint.js), who is Interested, the
// Fixes line and the buttons. interest: the Interested button for the head
// row; summary: one line for the card folded on a phone; card: "" when
// there is nothing to show
export async function workParts(env, r, p, done = "") {
  const c = await env.DB.prepare("SELECT * FROM claims WHERE request_id = ?").bind(r.id).first();
  const who = c ? (await env.DB.prepare("SELECT pe.id, pe.name FROM claim_people cp JOIN people pe ON pe.id = cp.person_id WHERE cp.request_id = ? ORDER BY pe.name").bind(r.id).all()).results : [];
  const mine = p && who.some(w => w.id === p.id);
  const a = what => `/board/${r.id}/${what}`;
  const PRSTATE = { open: tk("open"), draft: tk("draft"), merged: tk("merged"), closed: tk("closed") };
  const prs = (await env.DB.prepare("SELECT number, rel, state FROM prs WHERE request_id = ? ORDER BY number").bind(r.id).all()).results;
  const btn = (what, text, cls = "") => html`<form method="post" action="${a(what)}"><button class="btn ${cls}">${text}</button></form>`;
  let actions = "";
  if (isDev(p) && ["accepted", "progress"].includes(r.status)) {
    if (!c) actions = btn("claim", r.needs_design ? tr("Ask to work on it") : tr("Work on it"), "pri");
    else if (!c.approved && p.roles.has("maint")) actions = html`${btn("claim/approve", tr("Approve"), "pri")}${btn("claim/decline", tr("Not yet"), "quiet")}`;
    else if (c.approved && !mine) actions = btn("join", tr("Join {name}", { name: who[0] ? who[0].name : "" }));
    else if (mine && c.approved) actions = html`${btn("still", tr("Still on it"))}${btn("letgo", tr("Let it go"), "quiet")}`;
  }
  const looking = (await env.DB.prepare("SELECT pe.id, pe.name FROM interest i JOIN people pe ON pe.id = i.person_id WHERE i.request_id = ? AND pe.blocked = 0 AND pe.deleted_at IS NULL ORDER BY i.created_at").bind(r.id).all()).results;
  const interested = p && looking.some(w => w.id === p.id);
  const interest = isDev(p) && LOOKABLE.includes(r.status) && !mine
    ? html`<form method="post" action="${a("interest")}"><button class="btn${interested ? " on" : ""}" aria-pressed="${interested ? "true" : "false"}" title="${tr("Mark what you would like to work on, so others know. It does not claim it.")}">${interested ? tr("Not interested anymore") : tr("I'm interested")}</button></form>` : "";
  const fixes = isDev(p) && ["accepted", "progress", "ready"].includes(r.status);
  const devNote = !isDev(p) && ["accepted", "progress", "ready"].includes(r.status) ? html`<p class="small wk-note">${tr("Developers sign in with GitHub to work on it.")}</p>` : "";
  if (!c && !prs.length && !looking.length && !done && !(isDev(p) && ["accepted", "progress"].includes(r.status)))
    return { interest, summary: "", card: "", note: devNote ? html`<p class="small wk-note">${tr("Nobody works on it yet. Developers sign in with GitHub to work on it.")}</p>` : "" };
  const team = who.map(w => w.name).join(", ");
  const prList = prs.map(x => x.number).join(", #");
  const summary = c ? `${!c.approved ? tr("{names} asked to work on it", { names: team }) : who.length === 1 ? tr("{names} works on it", { names: team }) : tr("{names} work on it", { names: team })}${prs.length ? ` · #${prList}` : ""}`
    : prs.length ? `#${prList}` : tr("Nobody works on it yet");
  const card = html`<div class="wk-who">${c ? html`<p class="who2">${who.map(w => html`<span class="av" aria-hidden="true">${first(w.name)}</span>`)}<span>${who.length === 1 ? tr("{names} works on it", { names: html`<b>${team}</b>` }) : tr("{names} work on it", { names: html`<b>${team}</b>` })}${c.approved ? html`<span class="small"> · ${tr("last activity {when}", { when: ago(c.last_activity) })}</span>` : ""}</span></p>
${c.approved ? "" : html`<p class="wait">${r.needs_design ? tr("Asked to work on it. It needs design first, so it waits for a maintainer's OK.") : tr("Asked to work on it. It waits for a maintainer's OK.")}</p>`}`
  : html`<p class="small">${tr("Nobody works on it yet.")}${r.status === "new" ? html` ${tr("A maintainer accepts it first.")}` : ""}</p>${r.needs_design ? html`<p class="wait">${tr("Needs design: a maintainer OKs who works on it, after the design is agreed.")}</p>` : ""}`}
${prs.length ? html`<p class="prs">${prs.map(x => html`<span class="pr"><a href="${`https://github.com/tarikbc/ZyperOS/pull/${x.number}`}"><b>#${x.number}</b></a> ${x.rel === "fixes" ? tr("Fixes") : tr("Part of")} <span class="chip">${PRSTATE[x.state] ? tr(PRSTATE[x.state]) : x.state}</span></span>`)}</p>` : ""}</div>
${looking.length ? html`<p class="small wk-int">${tr("Interested: {names}", { names: names(looking.map(w => w.name)) })}</p>` : ""}
${done}
${fixes ? html`<p class="prline"><code>Fixes zyperos.com/board/${r.id}</code><button type="button" class="btn quiet" data-copy="${`Fixes zyperos.com/board/${r.id}`}">${tr("Copy")}</button></p>
<p class="small">${tr("Put this line in your PR's text. \"Part of zyperos.com/board/{id}\" links a PR that does only some of it.", { id: r.id })}</p>` : ""}
${actions || (c && p && p.roles.has("maint") && !mine) ? html`<div class="btns">${actions}${c && p && p.roles.has("maint") && !mine ? html`<form method="post" action="${a("claim/end")}"><button class="btn quiet">${tr("End this claim")}</button></form>` : ""}</div>` : ""}`;
  return { interest, summary, card: html`${card}${devNote}`, note: "" };
}
