// "Planned for": the version a maintainer plans a request for. Everyone sees
// it on the request, on the board's rows and on the version's own page, which
// lists what is planned for that version and how much of it is done.
import { html, done } from "./http.js";
import { now, addEvent, MERGED, AUTHOR, BY, mostVoted } from "./db.js";
import { currentPerson } from "./auth/session.js";
import { versions } from "./requests.js";
import { page, notFound } from "./pages/layout.js";
import { row } from "./pages/parts.js";
import { zyper } from "./pages/zyper.js";
import { tr, tk, en } from "./i18n.js";

// A version as people type it ("1.1.3", "v1.2.0"); test builds are not plans
const VERSION = /^v?(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/;
export const planVersion = s => { const m = String(s || "").trim().match(VERSION); return m ? m.slice(1).map(Number).join(".") : null; };
const parts = v => v.split(/[.-]/).slice(0, 3).map(Number);
export const cmpVersion = (a, b) => { const x = parts(a), y = parts(b); for (let i = 0; i < 3; i++) if (x[i] !== y[i]) return x[i] - y[i]; return 0; };

// The newest final release, from the versions the release webhook keeps
export async function newestFinal(env) {
  return (await versions(env)).filter(v => !v.includes("-")).sort(cmpVersion).at(-1) || null;
}

// Every version with something planned. Each step finds the next one in the
// index, so it reads a few rows a version, where DISTINCT read every planned item
const plansOf = async (db, where = "1") => (await db.prepare(`WITH RECURSIVE plans(v) AS (SELECT MIN(planned_for) FROM requests WHERE planned_for IS NOT NULL
    UNION ALL SELECT (SELECT MIN(planned_for) FROM requests WHERE planned_for > v) FROM plans WHERE v IS NOT NULL)
  SELECT v FROM plans WHERE v IS NOT NULL AND ${where}`).all()).results.map(r => r.v);

// What the maintainer's field offers: the next two patches and the next minor
// after the newest release, then every version already planned
export async function planChoices(env) {
  const vs = await versions(env), fin = vs.filter(v => !v.includes("-")).sort(cmpVersion).at(-1);
  const out = [];
  if (fin) { const [a, b, c] = parts(fin); out.push(`${a}.${b}.${c + 1}`, `${a}.${b}.${c + 2}`, `${a}.${b + 1}.0`); }
  else { const rc = vs.find(v => v.includes("-")); if (rc) { const [a, b, c] = parts(rc); out.push(`${a}.${b}.${c}`, `${a}.${b}.${c + 1}`, `${a}.${b + 1}.0`); } }
  const used = await plansOf(env.DB);
  for (const v of used) if (!out.includes(v)) out.push(v);
  return out.sort(cmpVersion);
}

export async function setPlan(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const r = await env.DB.prepare("SELECT planned_for FROM requests WHERE id = ?").bind(id).first();
  if (!r) return notFound();
  const typed = String((await req.formData()).get("planned_for") || "").trim();
  const v = typed ? planVersion(typed) : null;
  if (typed && !v) return done(`/board/${id}`, "not-version");
  if (v === r.planned_for) return done(`/board/${id}`, "saved");
  await env.DB.prepare("UPDATE requests SET planned_for = ?, updated_at = ? WHERE id = ?").bind(v, now(), id).run();
  await addEvent(env.DB, id, !v ? en("No longer planned for {v}", { v: r.planned_for }) : r.planned_for ? en("Moved from {v} to {to}", { v: r.planned_for, to: v }) : en("Planned for {v}", { v }));
  return done(`/board/${id}`, "saved");
}

// Shown while the request is still on its way; a release says its own version
export function planChip(r) {
  if (!r.planned_for || !["new", "accepted", "progress", "ready"].includes(r.status)) return "";
  return html`<p><a class="chip plan" href="${`/board/v/${r.planned_for}`}">${tr("Planned for {v}", { v: r.planned_for })}</a></p>`;
}

// The maintainer's field: type a version or pick one; empty takes it off
export function planField(r, choices) {
  return html`<form method="post" action="${`/board/${r.id}/plan`}" class="row2"><label for="plan">${tr("Planned for")}</label>
<input id="plan" name="planned_for" list="plans" value="${r.planned_for || ""}" placeholder="${tr("None")}" inputmode="decimal" autocomplete="off" maxlength="12">
<datalist id="plans">${choices.map(v => html`<option value="${v}"></option>`)}</datalist><button class="btn">${tr("Set")}</button></form>`;
}

// The versions the board's filter offers: those with something planned
export const plannedVersions = async db =>
  (await plansOf(db, "EXISTS (SELECT 1 FROM requests r WHERE r.planned_for = v AND r.status IN ('accepted', 'progress', 'ready', 'released'))")).sort(cmpVersion);

// The version that comes next: the first one with something planned that is
// not out yet. None between a release and the next plan
export async function nextVersion(env, plans) {
  if (!plans.length) return null;
  const fin = await newestFinal(env);
  return plans.find(v => !fin || cmpVersion(v, fin) > 0) || null;
}

const GROUPS = [["ready", tk("Ready to test")], ["main", tk("In main")], ["progress", tk("In progress")], ["accepted", tk("Accepted")], ["new", tk("New")]];
const COUNTS = "r.votes_n AS votes";

// Everything of a version: planned for it, or in its release. As on the board:
// New only to signed-in people; never closed, merged or hidden
// (+status: found by the version, not by every item of those steps)
export async function versionItems(env, v, p) {
  const shown = p ? "('new', 'accepted', 'progress', 'ready', 'released')" : "('accepted', 'progress', 'ready', 'released')";
  return (await env.DB.prepare(`SELECT r.id, r.kind, r.title, r.status, r.handheld, r.asked, r.ready_in, r.released_in, r.needs_design, r.planned_for, ${COUNTS}, ${MERGED},
      ${AUTHOR}, ${p ? "EXISTS (SELECT 1 FROM votes WHERE request_id = r.id AND person_id = ?)" : "0"} AS voted, r.comments_n AS comments
    FROM requests r ${BY} WHERE (r.planned_for = ? OR r.released_in = ?) AND +r.status IN ${shown}`).bind(...(p ? [p.id] : []), v, v).all()).results.sort(mostVoted);
}
// Where an item is on its way to a version: its step, or "main" when its work
// is in main and no build has it yet. A New post is not on the board: it stays New
export const stepOf = r => ((r.status === "accepted" || r.status === "progress") && r.merged ? "main" : r.status);
// How far a version that is not out is: what is built, of what is planned. A
// New post is in neither number, so everyone reads the same two
export function builtOf(rows) {
  const on = rows.filter(r => r.status !== "new"), at = on.map(stepOf);
  return { built: at.filter(s => ["main", "ready", "released"].includes(s)).length, total: on.length, main: on.filter((r, i) => at[i] === "main") };
}

// One entry of the release notes, short: its first sentence, without its
// "Asked for by" and "(above)"
export function noteTitle(item) {
  let t = String(item || "").replace(/\s*\((?:above|below)\)/g, "").replace(/\.?\s*(?:Asked for|Reported|Ported)\s+by\s[\s\S]*$/, "").trim();
  const dot = t.search(/\.\s/);
  if (dot > 0) t = t.slice(0, dot);
  t = t.replace(/[.:;,\s]+$/, "");
  return t.length > 90 ? t.slice(0, 90).replace(/\s+\S*$/, "") + "…" : t;
}
const VERB = { idea: tk("Asked for by"), bug: tk("Reported by"), code: tk("By") };
const NOTE_KIND = { idea: tk("Idea"), bug: tk("Bug"), code: tk("Code") };
const and = list => list.length < 2 ? list.join("") : tr("{names} and {name}", { names: list.slice(0, -1).join(", "), name: list.at(-1) });
// What the release notes credited for a version (src/founding.js imports
// them), one line per entry with everyone it names
async function fromNotes(env, v) {
  // A credit linked to an item that shows on the page is that item's line
  const rows = (await env.DB.prepare(`SELECT name, kind, item FROM past_credits WHERE release = ?
      AND (request_id IS NULL OR request_id NOT IN (SELECT id FROM requests WHERE status IN ('accepted', 'progress', 'ready', 'released'))) ORDER BY id`).bind(v).all()).results;
  const lines = new Map();
  for (const r of rows) {
    const title = noteTitle(r.item);
    if (!title) continue;
    const k = r.kind + ":" + title.toLowerCase();
    if (!lines.has(k)) lines.set(k, { kind: r.kind, title, names: [] });
    const l = lines.get(k);
    if (!l.names.includes(r.name)) l.names.push(r.name);
  }
  const order = { idea: 0, bug: 1, code: 2 };
  return [...lines.values()].sort((a, b) => order[a.kind] - order[b.kind] || a.title.localeCompare(b.title));
}

export async function versionPage(req, env, ver) {
  const v = planVersion(ver);
  if (!v || v !== ver) return notFound();
  const p = await currentPerson(req, env);
  const rows = await versionItems(env, v, p);
  const fin = await newestFinal(env);
  const out = !!fin && cmpVersion(fin, v) >= 0;
  // A notes line that has its own item shows once, as the item
  const have = new Set(rows.map(r => r.title.toLowerCase()));
  const notes = out ? (await fromNotes(env, v)).filter(l => !have.has(l.title.toLowerCase())) : [];
  const doneRows = rows.filter(r => r.status === "released"), left = rows.filter(r => r.status !== "released");
  const list = (title, rs) => rs.length ? html`<section class="vgroup"><h2>${title} <span class="n">${rs.length}</span></h2><ol class="rows">${rs.map(row)}</ol></section>` : "";
  const notesPart = notes.length ? html`<section class="vnotes" aria-label="${tr("From the release notes")}"><h2>${tr("From the release notes")} <span class="n">${notes.length}</span></h2>
<p class="small">${tr("What people asked for and reported before the Board, as the {notes} thank them.", { notes: html`<a href="${`https://github.com/tarikbc/ZyperOS/releases/tag/v${v}`}">${tr("{v} release notes", { v })}</a>` })}</p>
<ul class="notes">${notes.map(l => html`<li><span class="chip">${tr(NOTE_KIND[l.kind])}</span><span class="nt"><b>${l.title}</b><span class="small">${tr(VERB[l.kind])} ${and(l.names)}</span></span></li>`)}</ul></section>` : "";
  const body = !rows.length && notes.length ? "" : !rows.length
    ? html`<ol class="rows"><li class="empty">${zyper("", "small")}<span>${tr("Nothing is planned for {v} yet.", { v })}</span></li></ol>`
    : out
      ? html`${list(tr("In {v}", { v }), doneRows)}${list(tr("Not in {v}", { v }), left)}`
      : html`${GROUPS.map(([k, t]) => list(tr(t), left.filter(r => stepOf(r) === k)))}${list(tr("Released"), doneRows)}`;
  // Out: what came in it. Before that: what is built
  const { built, total } = builtOf(rows), n = out ? doneRows.length : built, of = out ? rows.length : total;
  const pct = of ? Math.round(n * 100 / of) : 0, says = out ? tr("{done} of {total} done", { done: n, total: of }) : tr("{built} of {total} built", { built: n, total: of });
  return page({ title: tr("Planned for {v}", { v }), person: p || null, crumb: v, description: tr("What is planned for ZyperOS {v}, and how much of it is done.", { v }), body: html`<a class="back" href="/board">${tr("‹ Bugs and ideas")}</a>
<div class="vhead"><h1>${v}</h1><p class="sub">${out ? tr("Released. What was planned for {v}, and what came in it.", { v }) : tr("What is planned for {v}. Plans can change before the release.", { v })}</p>
${of ? html`<p class="vdone"><span class="bar" role="img" aria-label="${says}"><i style="${`width:${pct}%`}"></i></span><b>${says}</b></p>` : ""}</div>
${body}
${notesPart}` });
}
