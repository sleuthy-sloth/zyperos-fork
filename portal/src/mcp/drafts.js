// "From your sessions": a maintainer's tools' public changes, waiting for
// that maintainer. Approve runs the stored call with every check, as if it
// were made now; a call the item no longer allows is refused and stays.
import { html, done, redirect } from "../http.js";
import { currentPerson } from "../auth/session.js";
import { page, notFound } from "../pages/layout.js";
import { runCall, DEFS, clean } from "./writes.js";
import { px } from "../pages/pixel.js";
import { STATUS } from "../pages/parts.js";
import { now } from "../db.js";
import { tr, tk } from "../i18n.js";

const TEXT = { comment: ["body"], ask_reporter: ["note"], post: ["title", "body"], done_item: ["add"] };
const LIMIT = { body: 3000, note: 300, title: 120, add: 200 };

// A tool's name on one line, short: it comes from the tool itself
export const toolName = s => String(s || "a tool").replace(/[\u0000-\u001f\u007f\u2028\u2029]+/g, " ").trim().slice(0, 60) || "a tool";

// The whole change, every word that will run (a summary can be cut short)
// Anything that shows as nothing (controls, format and direction marks,
// zero-width and tag characters, soft hyphens, variation selectors, blank
// fillers) is shown as its code, never acted on; line breaks and tabs stay
const HIDDEN = /(?![\n\t])[\p{Cc}\p{Cf}\p{Zl}\p{Zp}\u034f\u115f\u1160\u3164\uffa0\ufe00-\ufe0f\u{e0000}-\u{e007f}\u{e0100}-\u{e01ef}]/gu;
const VISIBLE = s => s.replace(HIDDEN, c => { const n = c.codePointAt(0); return n > 0xffff ? `\\u{${n.toString(16)}}` : "\\u" + n.toString(16).padStart(4, "0"); });
// Each value that will run: [label, text, long]. Long ones show as a quoted block
function changeFields(tool, raw) {
  const a = clean(tool, raw);
  const f = [];
  if (Number.isInteger(a.id)) f.push([tk("Item"), `#${a.id}`]);
  if (Number.isInteger(a.into)) f.push([tk("Into"), `#${a.into}`]);
  for (const [k, label, long] of [["kind", tk("Kind")], ["handheld", tk("Handheld")], ["title", tk("Title"), 1], ["body", tk("Text"), 1], ["reason", tk("Reason"), 1], ["other", tk("Reason"), 1], ["note", tk("Note"), 1], ["version", tk("Version")]])
    if (typeof a[k] === "string" && a[k] !== "") f.push([label, a[k], long]);
  if (a.add) f.push([tk("Done means line"), a.add, 1]);
  if (Number.isInteger(a.tick)) f.push([tk("Ticks line"), String(a.tick)]);
  if (Array.isArray(a.needs) && a.needs.length) f.push([tk("Asks for"), a.needs.join(", ")]);
  return { a, f };
}
// The whole draft for the tool that reads it: every field that will run, as it
// will run, under the name the change has it. exact, when a text has a character
// that does not show: the same with each such one as its code, as the approve
// page has it
export function draftContent(d) {
  const { a, f } = changeFields(d.tool, JSON.parse(d.args));
  return { tool: d.tool, content: a, ...(f.some(([, v]) => VISIBLE(v) !== v) ? { exact: exactChange(d.tool, a) } : {}) };
}
export function exactChange(tool, raw) {
  // Numbers as numbers; every text value quoted, so a line break inside it shows as \n
  const { f } = changeFields(tool, raw);
  const lines = f.map(([label, v]) => label === "Item" || label === "Into" || label === "Ticks line" ? `${label}: ${v}` : `${label}: ${VISIBLE(JSON.stringify(v))}`);
  return `${(DEFS[tool] && DEFS[tool].title) || "Post"}\n${lines.join("\n")}`;
}

// The change card: what it does as the title, the item (or both, for a
// merge) with its status, then every word that will run, marks made visible
const ACT = { comment: a => tr("Comment on #{id}", { id: a.id }), merge: a => tr("Merge #{id} into #{into}", { id: a.id, into: a.into }), close: a => tr("Close #{id}", { id: a.id }), ask_reporter: a => tr("Ask the reporter of #{id}", { id: a.id }),
  accept: a => tr("Accept #{id}", { id: a.id }), works: a => tr("Works for me on #{id}", { id: a.id }), still_broken: a => tr("Still broken on #{id}", { id: a.id }), done_item: a => tr("Add a Done means line to #{id}", { id: a.id }),
  post: a => {
    const bug = a.kind === "bug", site = a.for && (a.for.provider === "github" ? "GitHub" : "Discord");
    return !a.for ? (bug ? tr("Post a bug") : tr("Post an idea")) : bug ? tr("Post a bug for {name} ({site} {id})", { name: a.for.name, site, id: a.for.id }) : tr("Post an idea for {name} ({site} {id})", { name: a.for.name, site, id: a.for.id });
  } };
const GLYPH = { merge: "merge", close: "x", ask_reporter: "bug", post: "idea" };
async function changeCard(env, d) {
  const { a, f } = changeFields(d.tool, JSON.parse(d.args));
  const ids = [a.id, a.into].filter(Number.isInteger);
  const items = ids.length ? (await env.DB.prepare(`SELECT id, title, status FROM requests WHERE id IN (${ids.map(() => "?").join(",")})`).bind(...ids).all()).results : [];
  const item = id => { const r = items.find(x => x.id === id); return r ? html`<a href="${`/board/${r.id}`}">${r.title}</a><span class="${`chip ${r.status}`}">${tr(STATUS[r.status] || r.status)}</span>` : html`#${id}`; };
  const merge = d.tool === "merge" && Number.isInteger(a.into);
  const act = (ACT[d.tool] || (() => (DEFS[d.tool] && DEFS[d.tool].title) || "Post"))(a);
  const long = f.filter(x => x[2]), short = f.filter(x => !x[2] && x[0] !== "Item" && x[0] !== "Into");
  const body = merge ? html`<div class="twoitems"><p><b>#${a.id}</b> ${item(a.id)}</p><p class="arrow">${px("merge")} ${tr("goes into")}</p><p><b>#${a.into}</b> ${item(a.into)}</p></div><p class="small" style="margin:0">${tr("Its votes and followers move to #{into}.", { into: a.into })}</p>`
    : html`${long.map(([label, v]) => html`<p class="lbl">${tr("{label}: every word that will run", { label: tr(label) })}</p><blockquote class="exact">${VISIBLE(v)}</blockquote>`)}`;
  return html`<article class="chg"><div class="hd"><span class="tooltile sm">${px(GLYPH[d.tool] || "term")}</span><div><p class="act">${act}</p><p class="item">${merge ? tr("Two items") : Number.isInteger(a.id) ? item(a.id) : tr("A new post")}</p></div></div>
<div class="bd">${body}${short.map(([label, v]) => html`<p class="small" style="margin:0">${tr(label)}: ${VISIBLE(v)}</p>`)}${d.why ? html`<p class="small" style="margin:0">${tr("Why: {why}", { why: VISIBLE(d.why) })}</p>` : ""}<p class="by">${px("term")} ${tr("Drafted by the tool {name}", { name: toolName(d.client) })}</p></div></article>`;
}

// Run one waiting draft of this person; edited: new text for its text fields;
// shown: the args the person confirmed (refused if the draft changed since)
export async function runDraft(env, ctx, person, draftId, edited = {}, shown = null, via = "browser") {
  // Claimed first (marked done), so two approvals at once run it once
  const d = await env.DB.prepare("UPDATE mcp_drafts SET status = 'done', result = 'running' WHERE id = ? AND person_id = ? AND status = 'waiting' RETURNING *").bind(draftId, person.id).first();
  if (!d) return { ok: false, error: "No such waiting draft." };
  const back = async error => { await env.DB.prepare("UPDATE mcp_drafts SET status = 'waiting', result = ? WHERE id = ?").bind(error, d.id).run(); return { ok: false, error }; };
  if (shown !== null && d.args !== shown) return back("The draft changed after the confirmation was shown.");
  const args = clean(d.tool, JSON.parse(d.args));
  for (const k of TEXT[d.tool] || []) if (typeof edited[k] === "string" && edited[k].trim()) args[k] = edited[k].slice(0, LIMIT[k] || 3000);
  let out;
  try { out = await runCall(env, ctx, person, d.client, d.tool, args); } catch { return back("That did not work."); }
  if (out.error) return back(out.error);
  await env.DB.prepare("UPDATE mcp_drafts SET status = 'done', result = ?, args = ?, approved_via = ?, approved_at = ? WHERE id = ?").bind(out.url || "", JSON.stringify(args), via, now(), d.id).run();
  return { ok: true, url: out.url };
}

// One box an item, its changes in the order they were drafted (a new post is
// a box of its own). The item heads the box, so a change's row leads with
// what it does; its words show once, in their edit box, and words that
// cannot be edited (a close's reason) as a quote. Two or more: Approve all.
const EDIT = { body: tk("Text"), note: tk("Note"), add: tk("Done means line"), title: tk("Title") };
const ROW = { merge: a => tr("Merge into #{into}", { into: a.into }), done_item: () => tr("Add a Done means line") };
const rowAct = (d, a) => !d.request_id ? (ACT[d.tool] || ACT.post)(a) : ROW[d.tool] ? ROW[d.tool](a) : tr((DEFS[d.tool] && DEFS[d.tool].title) || "Post");
function draftRow(d, many) {
  const a = JSON.parse(d.args), { f } = changeFields(d.tool, a);
  const edit = (TEXT[d.tool] || []).filter(k => a[k] !== undefined), editing = new Set(edit.map(k => EDIT[k]));
  return html`<div class="draft" id="${"draft" + d.id}"><p><b>${rowAct(d, a)}</b></p>
${d.why ? html`<p class="small">${toolName(d.client)}: ${VISIBLE(d.why)}</p>` : ""}
${f.filter(x => !x[2] && x[0] !== "Item" && x[0] !== "Into").map(([label, v]) => html`<p class="small">${tr(label)}: ${VISIBLE(v)}</p>`)}
${f.filter(x => x[2] && !editing.has(x[0])).map(([label, v]) => html`<p class="lbl">${tr(label)}</p><blockquote class="exact">${VISIBLE(v)}</blockquote>`)}
${edit.map(k => html`<label for="${k + d.id}">${tr(EDIT[k])}</label><textarea id="${k + d.id}" name="${`${k}:${d.id}`}" class="short" maxlength="${LIMIT[k]}">${a[k] || ""}</textarea>`)}
${d.result ? html`<p class="small warn">${tr("Last try: {result}", { result: d.result })}</p>` : ""}
<div class="btns"><button class="${many ? "btn" : "btn pri"}" name="action" value="${"approve:" + d.id}">${tr("Approve")}</button><button class="btn quiet" name="action" value="${"drop:" + d.id}">${tr("Drop")}</button></div></div>`;
}
// In the Control Room's For you lane (lane: true) the row names the tool and
// the item, and the answer goes back there
export function draftBox(b, { lane = false } = {}) {
  const d = b.drafts[0], many = b.drafts.length > 1;
  return html`<form method="post" action="/board/inbox/sessions" class="${lane ? "stack drafts" : "box stack drafts"}">
${lane ? html`<input type="hidden" name="back" value="control-room">` : html`<p class="meta">${[...new Set(b.drafts.map(x => toolName(x.client)))].join(", ")}</p>
<p class="item">${b.id ? html`<a href="${`/board/${b.id}`}"><b>#${b.id}</b> ${d.item_title || ""}</a>${d.item_status ? html`<span class="${`chip ${d.item_status}`}">${tr(STATUS[d.item_status] || d.item_status)}</span>` : ""}` : tr("A new post")}</p>`}
${b.drafts.map(x => draftRow(x, many))}
${many ? html`<div class="btns all"><button class="btn pri" name="action" value="${"all:" + b.drafts.map(x => x.id).join(",")}">${b.drafts.length === 2 ? tr("Approve both") : tr("Approve all {n}", { n: b.drafts.length })}</button></div>` : ""}</form>`;
}
// A person's drafts that wait, in the order they were made, and the same as
// boxes: one an item, a new post alone
export const waitingDrafts = async (db, personId) => (await db.prepare(`SELECT d.*, r.title AS item_title, r.status AS item_status FROM mcp_drafts d LEFT JOIN requests r ON r.id = d.request_id
    WHERE d.person_id = ? AND d.status = 'waiting' ORDER BY d.id`).bind(personId).all()).results;
export function boxesOf(rows) {
  const boxes = [];
  for (const d of rows) { const b = d.request_id && boxes.find(x => x.id === d.request_id); if (b) b.drafts.push(d); else boxes.push({ id: d.request_id, drafts: [d] }); }
  return boxes;
}
// One change in a few words, and every word that will run, for a tool to read
export const draftAct = d => String(rowAct(d, JSON.parse(d.args)));
export const draftWords = d => changeFields(d.tool, JSON.parse(d.args)).f.filter(x => x[0] !== "Item").map(([label, v]) => `${tr(label)}: ${VISIBLE(v)}`).join("\n");
export async function draftsPage(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=%2Fboard%2Finbox%2Fsessions");
  const rows = await waitingDrafts(env.DB, p.id);
  return page({ title: tr("From your sessions"), person: p, crumb: tr("From your sessions"), body: html`<a class="back" href="/board/inbox">${tr("‹ To review")}</a><h1>${tr("From your sessions")}</h1>
<p class="sub">${tr("{n} changes wait for your OK. Approve runs it now, with every check; you can edit the words first.", { n: rows.length })}</p>
<div class="stack">${boxesOf(rows).map(b => draftBox(b))}</div>` });
}

// The list's answer: Approve or Drop one change, or Approve all of an item's
// in the order they were drafted, stopping at the first that does not run
// (it and the rest stay, with why)
export async function draftsAnswer(req, env, ctx) {
  const p = await currentPerson(req, env);
  if (!p) return notFound();
  const f = await req.formData();
  // From a card in To review (ZyperBot's step as its main button), or from
  // the Control Room's For you lane: back there
  const to = { inbox: "/board/inbox", "control-room": "/board/control-room" }[f.get("back")] || "/board/inbox/sessions";
  const [what, list] = String(f.get("action") || "").split(":");
  const ids = String(list || "").split(",").map(Number).filter(x => Number.isInteger(x) && x > 0).sort((x, y) => x - y);
  if (!ids.length || ids.length > 50 || !["approve", "drop", "all"].includes(what) || (what !== "all" && ids.length > 1)) return done(to, "not-done");
  if (what === "drop") {
    await env.DB.prepare("UPDATE mcp_drafts SET status = 'dropped' WHERE id = ? AND person_id = ? AND status = 'waiting'").bind(ids[0], p.id).run();
    return done(to, "saved");
  }
  for (const id of ids) {
    const edited = Object.fromEntries(Object.keys(EDIT).map(k => [k, f.get(`${k}:${id}`)]).filter(([, v]) => typeof v === "string"));
    if (!(await runDraft(env, ctx, p, id, edited)).ok) return done(to, "not-done");
  }
  return done(to, "saved");
}

// One draft's page, opened from the tool's link: every word, then Approve
export async function approvePage(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(`/board/inbox/sessions/${id}/approve`));
  const d = await env.DB.prepare("SELECT * FROM mcp_drafts WHERE id = ? AND person_id = ?").bind(id, p.id).first();
  if (!d) return notFound();
  if (d.status !== "waiting") return page({ title: tr("Draft"), person: p, body: html`<h1>${d.status === "done" ? tr("It already ran") : tr("It was dropped")}</h1><p><a href="/board/inbox/sessions">${tr("Your drafts")}</a></p>` });
  return page({ title: tr("Approve a change"), person: p, crumb: tr("Approve"), body: html`<a class="back" href="/board/inbox/sessions">${tr("‹ Your drafts")}</a><h1>${tr("Approve this change?")}</h1>
${await changeCard(env, d)}
<form method="post" action="${`/board/inbox/sessions/${d.id}`}"><div class="apart"><button class="btn textonly" name="action" value="drop">${tr("Drop it")}</button><button class="btn pri big" name="action" value="approve">${tr("Approve")}</button></div></form>` });
}

export async function draftAnswer(req, env, ctx, id) {
  const p = await currentPerson(req, env);
  if (!p) return notFound();
  const d = await env.DB.prepare("SELECT id FROM mcp_drafts WHERE id = ? AND person_id = ? AND status = 'waiting'").bind(id, p.id).first();
  if (!d) return notFound();
  const f = await req.formData();
  if (f.get("action") === "drop") {
    await env.DB.prepare("UPDATE mcp_drafts SET status = 'dropped' WHERE id = ?").bind(id).run();
    return done("/board/inbox/sessions", "saved");
  }
  const edited = Object.fromEntries(["body", "note", "title", "add"].map(k => [k, f.get(k)]).filter(([, v]) => typeof v === "string"));
  const r = await runDraft(env, ctx, p, id, edited);
  return done("/board/inbox/sessions", r.ok ? "saved" : "not-done");
}
