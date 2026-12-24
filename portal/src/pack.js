// The pack: a person's rank, bones and toy box (their page and a public
// one), and the season's list with the rc's fetch quests.
import { html, raw, redirect, done } from "./http.js";
import { currentPerson } from "./auth/session.js";
import { page, notFound } from "./pages/layout.js";
import { RANKS, TOYS, rankOf, totals, facts, takeBack } from "./bones.js";
import { latestRun, quests } from "./runs.js";
import { planChoices } from "./plans.js";
import { TOY_ART } from "./gen/pixel.js";
import { unclaimed } from "./founding.js";
import { ASSET_V } from "./gen/assets.js";
import { tr, tk, en, trStored } from "./i18n.js";
import { tones } from "./pages/pixel.js";

// Zyper's things on the Board's pixel grid: design/pixel/toys/ ("x": the shade
// along an edge), shared with the launcher and the site
const ART = TOY_ART;
export function mark(name, size = 16) {
  const rows = ART[name], h = rows.length, w = rows[0].length;
  return raw(`<svg class="pxm" viewBox="0 0 ${w} ${h}" width="${Math.round(size * w / h)}" height="${size}" shape-rendering="crispEdges" aria-hidden="true">${tones(rows)}</svg>`);
}
const bone = s => mark("bone", s);
// Each rank's pixel mark (design/pixel/ranks/, design/tools/board-art.py), in RANKS' order
const RANK_ART = ["pup", "barker", "fetcher", "tracker", "guard", "leader"];
export const rankMark = i => html`<img class="rkm" src="${`/board/rank-${RANK_ART[i]}.svg?v=${ASSET_V.rank}`}" alt="">`;
const TAG = raw(`<svg class="t" viewBox="0 0 74 86" aria-hidden="true"><path fill="currentColor" d="M37 2c6 0 10 4 10 9v4h17c4 0 8 4 8 8v52c0 4-4 8-8 8H10c-4 0-8-4-8-8V23c0-4 4-8 8-8h17v-4c0-5 4-9 10-9z"/><circle cx="37" cy="11" r="4" fill="var(--ground)"/></svg>`);

// What a bone was for, in words
function said(b) {
  // Help from before the Board: the release notes' item and release
  if (b.item) {
    switch (b.kind) {
      case "bug_ok": return tr("You reported \"{item}\" ({release} release notes)", { item: b.item, release: b.release });
      case "idea_ok": return tr("You asked for \"{item}\" ({release} release notes)", { item: b.item, release: b.release });
      case "pr_merged": return tr("You built \"{item}\" ({release} release notes)", { item: b.item, release: b.release });
      case "bug_fixed": return tr("\"{item}\" was fixed in {release}", { item: b.item, release: b.release });
      default: return tr("\"{item}\" shipped in {release}", { item: b.item, release: b.release });
    }
  }
  const id = (b.ref.match(/^req:(\d+)/) || [])[1], pr = (b.ref.match(/^pr:(\d+)/) || [])[1];
  switch (b.kind) {
    case "bug_ok": return tr("Your bug #{id} was accepted", { id });
    case "bug_fixed": return tr("Your bug #{id} was fixed in a release", { id });
    case "idea_ok": return tr("Your idea #{id} was accepted", { id });
    case "idea_shipped": return tr("Your idea #{id} shipped", { id });
    case "answer": return tr("A test report ({n} answers)", { n: b.n });
    case "verify": return tr("You tested the fix for #{id}", { id });
    case "logs_helped": return tr("Your logs helped find a cause");
    case "pr_merged": return tr("Your PR #{id} was merged", { id: pr });
    case "pr_released": return tr("Your PR #{id} shipped", { id: pr });
    case "merged_second": return tr("Your report #{id} joined another", { id });
    case "problem_bug": return tr("A problem you found became bug #{id}", { id });
    case "founding": return tr("Thanked in the {v} release notes", { v: b.ref.replace(/^rel:/, "") });
    default: return tr("Help that counted");
  }
}
// The latest bones, a test report's answers as one line
async function latest(db, personId) {
  const rows = (await db.prepare(`SELECT b.id, b.kind, b.ref, b.status, b.reason, b.created_at, CASE WHEN b.kind = 'answer' THEN substr(b.ref, 1, instr(substr(b.ref, 8), ':') + 6) ELSE b.ref END AS g,
      SUM(b.amount) AS amount, COUNT(*) AS n, pc.item, pc.release FROM bones b LEFT JOIN past_credits pc ON b.ref = 'past:' || pc.id
      WHERE b.person_id = ? GROUP BY b.kind, g, b.status ORDER BY MAX(b.created_at) DESC, MAX(b.id) DESC LIMIT 12`).bind(personId).all()).results;
  return rows;
}

export async function packBlock(env, personId, { own = false, maint = false } = {}) {
  const db = env.DB;
  const t = await totals(db, personId), f = await facts(db, personId);
  const i = rankOf(t.all, f), r = RANKS[i], next = RANKS[i + 1];
  const toys = new Set((await db.prepare("SELECT toy FROM toys WHERE person_id = ?").bind(personId).all()).results.map(x => x.toy));
  const rows = await latest(db, personId);
  const gates = next && next.needs ? [[tr("{n} bones", { n: next.at }), t.all >= next.at], [tr(next.needs), rankOf(1e9, f) > i]] : next ? [[tr("{n} bones", { n: next.at }), t.all >= next.at]] : [];
  return html`<section class="pack" aria-label="${tr("Rank and bones")}">
<div class="me"><div class="tagb">${TAG}<div class="in">${rankMark(i)}${tr(r.name)}</div></div>
<div class="counts"><div><b>${bone(18)} ${t.all}</b> <span>${tr("bones in all")}</span></div><div><b>${bone(18)} ${t.season}</b> <span>${tr("this season")}</span></div></div></div>
${own && t.held ? html`<p class="small">${bone(12)} ${tr("{n} more on the way: they count once they are confirmed.", { n: t.held })}</p>` : ""}
${next ? html`<div class="next"><p>${tr("Next: {rank} at {n} bones", { rank: html`<b>${tr(next.name)}</b>`, n: next.at })}</p><span class="bar" role="img" aria-label="${tr("{n} of {total} bones", { n: t.all, total: next.at })}"><i style="${`width:${Math.min(100, Math.round(t.all * 100 / next.at))}%`}"></i></span>
<ul>${gates.map(([w, ok]) => html`<li class="${ok ? "y" : ""}">${mark(ok ? "gold" : "lock", 12)} ${w}</li>`)}</ul></div>` : html`<p class="small">${tr("The top rank. Thank you for all of it.")}</p>`}
<h2 class="sm">${tr("Toy box")}</h2><div class="toys">${Object.entries(TOYS).filter(([k, x]) => !x.hidden || toys.has(k)).map(([k, x]) => {
    const got = toys.has(k);
    return html`<div class="${got ? "toy got" : "toy"}" title="${got || !x.secret ? tr(x.why) : tr("A secret toy")}">${mark(got ? k : "lock", 22)}<b>${got || !x.secret ? tr(x.name) : "???"}</b><span>${got || !x.secret ? tr(x.why) : tr("A secret toy")}</span></div>`;
  })}</div>
${rows.length ? html`<h2 class="sm">${own ? tr("Your latest bones") : tr("Latest bones")}</h2><ul class="earn">${rows.map(b => html`<li><span>${said(b)}${b.status === "revoked" ? html`<small>${tr("Taken back: {reason}", { reason: b.reason ? trStored(b.reason) : tr("no reason given") })}</small>` : b.status === "held" ? html`<small>${b.reason === "young" ? tr("They count when your account is a little older") : tr("Waiting to be confirmed")}</small>` : ""}</span>
<span class="${b.status === "ok" ? "b" : "b later"}">${bone(13)} ${b.status === "revoked" ? html`<s>${b.amount}</s>` : `+${b.amount}`}${b.status === "held" ? " " + tr("on the way") : ""}</span>
${maint && b.status !== "revoked" ? html`<form method="post" action="${`/board/u/${personId}/takeback`}" class="takeback"><input type="hidden" name="id" value="${b.id}"><label class="sr" for="${"why" + b.id}">${tr("Why")}</label><input id="${"why" + b.id}" name="reason" placeholder="${tr("Why take it back?")}" maxlength="120" required><button class="btn small quiet">${tr("Take back")}</button></form>` : ""}</li>`)}</ul>` : ""}
</section>`;
}

export async function profilePage(req, env, id) {
  const p = await currentPerson(req, env);
  const who = await env.DB.prepare("SELECT id, name FROM people WHERE id = ? AND blocked = 0 AND deleted_at IS NULL").bind(id).first();
  if (!who) return notFound();
  if (p && p.id === who.id) return redirect("/board/me");
  return page({ title: who.name, person: p || null, crumb: who.name, description: tr("{name} on the ZyperOS Board", { name: who.name }), body: html`<a class="back" href="/board/pack">‹ ${tr("The pack")}</a><h1>${who.name}</h1>
${await packBlock(env, who.id, { maint: !!(p && p.roles.has("maint")) })}` });
}

export async function takeBackRoute(req, env, ctx, personId) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const f = await req.formData();
  const reason = String(f.get("reason") || "").trim().slice(0, 120) || en("Taken back by a maintainer");
  // One row, or a whole test report's answers
  const b = await env.DB.prepare("SELECT id, kind, ref FROM bones WHERE id = ? AND person_id = ?").bind(Number(f.get("id")), personId).first();
  if (b) {
    const ids = b.kind === "answer" ? (await env.DB.prepare("SELECT id FROM bones WHERE person_id = ? AND kind = 'answer' AND ref LIKE ?").bind(personId, b.ref.replace(/:\d+$/, ":%")).all()).results.map(x => x.id) : [b.id];
    for (const x of ids) await takeBack(env, x, reason, ctx);
  }
  return done(`/board/u/${personId}`, "saved");
}

export async function setShoutouts(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=%2Fboard%2Fme");
  const on = (await req.formData()).get("on") === "1" ? 1 : 0;
  await env.DB.prepare("UPDATE people SET shoutouts = ? WHERE id = ?").bind(on, p.id).run();
  return done("/board/me", "saved");
}

// The season: this season's bones, most first; and the rc's fetch quests
export async function packPage(req, env) {
  const url = new URL(req.url);
  const p = await currentPerson(req, env);
  const db = env.DB;
  const next = (await planChoices(env))[0] || tr("the next release");
  // The tabs: which bones count. Shipped bones come at a release, which also
  // ends the season, so Testers and Shipped count all time
  const TABS = {
    season: { label: tr("This season"), where: "b.season IS NULL", sub: tr("This season's bones: they count from the last release to {next}. Ranks keep everything you ever earned; the season starts from zero each release, so anyone can top it.", { next }) },
    all: { label: tr("All time"), where: "1 = 1", sub: tr("Every bone ever earned, every season.") },
    testers: { label: tr("Testers"), where: "b.kind IN ('answer', 'verify', 'logs_helped')", sub: tr("Bones from test reports, fixes tried and logs that found a cause, all time.") },
    shipped: { label: tr("Shipped"), where: "b.kind IN ('bug_fixed', 'idea_shipped', 'pr_released')", sub: tr("Bones from bugs fixed, ideas shipped and pull requests released, all time.") },
  };
  const tab = TABS[url.searchParams.get("tab")] ? url.searchParams.get("tab") : "season";
  const all = (await db.prepare(`SELECT pe.id, pe.name, SUM(b.amount) AS n FROM bones b JOIN people pe ON pe.id = b.person_id
    WHERE ${TABS[tab].where} AND b.status = 'ok' AND pe.blocked = 0 AND pe.deleted_at IS NULL GROUP BY pe.id ORDER BY n DESC, MIN(b.created_at)`).all()).results;
  // Helpers from before the Board, waiting for their first sign-in
  all.push(...await unclaimed(db, tab));
  all.sort((x, y) => y.n - x.n);
  const rows = all.slice(0, 30);
  const ranks = [];
  for (const r of rows) ranks.push(r.unclaimed ? rankOf(r.all, r.facts) : rankOf((await totals(db, r.id)).all, await facts(db, r.id)));
  const rankLine = k => html`${rankMark(k)}${tr(RANKS[k].name)}`;
  const run = tab === "season" ? await latestRun(db) : null;
  const qs = run ? await quests(db, run.version) : [];
  // Your place: where you are, and the bones that pass the next person
  const at = p ? all.findIndex(r => r.id === p.id) : -2;
  const place = at === -2 ? "" : at === -1 ? html`<p class="place">${tab === "season" ? tr("No bones yet this season.") : tr("No bones here yet.")} ${tr("A bug or idea that goes on the board earns your first ones.")}</p>`
    : at === 0 ? html`<p class="place">${tr("You lead the pack with {n} bones", { n: all[0].n })} ${bone(14)}</p>`
    : html`<p class="place">${tr("You're #{place} with {n} bones. {more} more to pass {name}.", { place: at + 1, n: all[at].n, more: all[at - 1].n - all[at].n + 1, name: all[at - 1].name })}</p>`;
  // The podium: first in the middle, second on its left, third on its right
  const step = (i, cls) => rows[i] ? html`<a class="${`step ${cls}${p && p.id === rows[i].id ? " you" : ""}`}"${rows[i].id ? html` href="${`/board/u/${rows[i].id}`}"` : html` title="${tr("Joins at their first sign-in")}"`}><span class="medal">${mark("bone", 26)}</span><b>${rows[i].name}</b><span class="rk">${rankLine(ranks[i])}</span><span class="b">${bone(14)} ${rows[i].n}</span><span class="plinth">${i + 1}</span></a>` : html`<span class="${`step ${cls} empty`}"></span>`;
  const keep = k => k === "season" ? "/board/pack" : `/board/pack?tab=${k}`;
  return page({ title: tr("The pack"), person: p || null, crumb: tr("The pack"), body: html`<h1>${tr("The pack of {next}", { next })}</h1>
<nav class="chips" aria-label="${tr("Show")}">${Object.entries(TABS).map(([k, t]) => html`<a href="${keep(k)}"${k === tab ? html` aria-current="page"` : ""}>${t.label}</a>`)}</nav>
<p class="sub">${TABS[tab].sub}</p>${place}
${rows.length ? html`<div class="podium">${step(1, "second")}${step(0, "first")}${step(2, "third")}</div><!-- /podium -->
${rows.length > 3 ? html`<ol class="lead">${rows.slice(3).map((r, j) => html`<li class="${p && p.id === r.id ? "you" : ""}"><span class="pos">${j + 4}</span><a class="nm"${r.id ? html` href="${`/board/u/${r.id}`}"` : html` title="${tr("Joins at their first sign-in")}"`}><b>${r.name}</b><span>${rankLine(ranks[j + 3])}${r.unclaimed ? " · " + tr("from before the Board") : ""}</span></a><span class="b">${bone(14)} ${r.n}</span></li>`)}</ol>` : ""}`
  : html`<p class="small">${tab === "season" ? tr("Nobody has bones this season yet.") : tr("Nobody has bones here yet.")}</p>`}
<p class="small">${tr("At the release, everyone with bones this season goes into the release's thanks, and the top 3 get the Gold Ball.")}</p>
${run ? html`<h2 class="sm">${tr("Fetch quests for {v}", { v: run.version })}</h2>${qs.length ? html`<div class="quests">${qs.map(q => html`<a class="q" href="${`/board/t/${run.version}?hh=${encodeURIComponent(q.handheld)}`}"><b>${bone(14)}&times;2 ${tr("Test {n} on the {where}", { n: q.n, where: q.handheld })}</b><span>${q.title}. ${tr("Nobody ran it there yet.")}</span></a>`)}</div>`
  : html`<p class="small">${tr("Every test has an answer on each handheld tested so far.")}</p>`}` : ""}
<h2 class="sm">${tr("Ranks")}</h2><ul class="ranks">${RANKS.map((r, k) => html`<li>${rankMark(k)}<b>${tr(r.name)}</b> <span>${r.needs ? tr("{n} bones, and {needs}", { n: r.at, needs: tr(r.needs) }) : tr("{n} bones", { n: r.at })}</span></li>`)}</ul>
<p class="small">${tr("Bones come only from help that was confirmed: a bug or idea accepted, a fix shipped, a test report with logs. Votes, comments and posts give none.")}</p>` });
}

// The board's pack card: who leads this season, your place, the way in
export async function packCard(env, p) {
  const all = (await env.DB.prepare(`SELECT pe.id, pe.name, SUM(b.amount) AS n FROM bones b JOIN people pe ON pe.id = b.person_id
    WHERE b.season IS NULL AND b.status = 'ok' AND pe.blocked = 0 AND pe.deleted_at IS NULL GROUP BY pe.id ORDER BY n DESC, MIN(b.created_at)`).all()).results;
  const next = (await planChoices(env))[0] || tr("the next release");
  const lead = all[0], at = p ? all.findIndex(r => r.id === p.id) : -1;
  const you = at === 0 ? tr("You lead") : at > 0 ? tr("You're #{place}, {more} to pass {name}", { place: at + 1, more: all[at - 1].n - all[at].n + 1, name: all[at - 1].name }) : "";
  return html`<a class="packcard" href="/board/pack"><span class="pcart">${mark("bone", 26)}</span><span class="pctx"><b>${tr("The pack of {next}", { next })}</b><span>${lead ? tr("{name} leads with {n} bones", { name: lead.name, n: lead.n }) : tr("Nobody leads yet. A bug or idea that goes on the board earns the first bones.")}</span></span>${you ? html`<span class="pcyou">${you}</span>` : ""}<span class="pcgo">${tr("See the pack")} ›</span></a>`;
}

