// The Discord threads show it often: a "bug" was the card, the setup or a
// setting. The reporter takes it down. When nobody else shares it (no one else
// voted, commented, works on it, or merged into it), it closes at once and can
// open again for 30 days. Otherwise it is an ask: those who share it hear it,
// and a maintainer decides.
import { html, redirect, done } from "./http.js";
import { now, requestById, setStatus, addEvent } from "./db.js";
import { currentPerson } from "./auth/session.js";
import { notify } from "./notify.js";
import { dropClaim } from "./claims.js";
import { page, notFound } from "./pages/layout.js";
import { tr, en, tk } from "./i18n.js";
import { unlimited } from "./limits.js";

const WHY = {
  bug: { setup: [tk("It was my card, setup or settings"), tk("it was their card, setup or settings")], works: [tk("It works now"), tk("it works now")], mistake: [tk("I posted it by mistake"), tk("they posted it by mistake")] },
  idea: { mind: [tk("I do not need it now"), tk("they do not need it now")], exists: [tk("ZyperOS does it already"), tk("ZyperOS does it already")], mistake: [tk("I posted it by mistake"), tk("they posted it by mistake")] },
};
const OPEN = ["new", "accepted", "progress"], AGAIN = 30 * 86400000, NOTE_MAX = 300;
const words = (r, k) => (WHY[r.kind][k] || WHY.bug[k] || WHY.idea[k] || ["", k])[1];

// Why the reporter asks, for the Control Room's For you lane
export { words as closeWords };

// Someone else is in it: a vote, a comment, a claim, or a request merged into it
async function shared(env, r) {
  return !!(await env.DB.prepare(`SELECT 1 WHERE EXISTS (SELECT 1 FROM votes WHERE request_id = ?1 AND person_id != ?2)
    OR EXISTS (SELECT 1 FROM comments WHERE request_id = ?1 AND person_id != ?2 AND hidden = 0)
    OR EXISTS (SELECT 1 FROM claim_people WHERE request_id = ?1) OR EXISTS (SELECT 1 FROM requests WHERE merged_into = ?1)`).bind(r.id, r.person_id).first());
}
const no = (id, status, msg) => page({ title: tr("Take it down"), status, body: html`<h1>${msg}</h1><p><a href="${`/board/${id}`}">${tr("Back to the request")}</a></p>` });

export async function takeDown(req, env, ctx, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(`/board/${id}`));
  if (p.blocked) return no(id, 403, tr("You cannot do this."));
  const r = await requestById(env.DB, id);
  if (!r || r.person_id !== p.id || !OPEN.includes(r.status) || r.close_ask) return no(id, 403, tr("Only the person who posted it can take it down, before it is ready to test."));
  const f = await req.formData();
  const k = String(f.get("why") || "");
  if (!WHY[r.kind][k]) return no(id, 400, tr("Pick one of the reasons."));
  const note = String(f.get("note") || "").replace(/\s+/g, " ").trim().slice(0, NOTE_MAX);
  if (!(await shared(env, r))) {
    await setStatus(env.DB, id, "closed", note ? en('{name} took it down: {why}. "{note}"', { name: p.name, why: words(r, k), note }) : en("{name} took it down: {why}.", { name: p.name, why: words(r, k) }), { close_reason: en("The reporter took it down: {why}", { why: words(r, k) }), taken_down_from: r.status }, p.id);
    return done(`/board/${id}`, "taken-down");
  }
  // A maintainer kept it open: the same ask waits 7 days, so it cannot become a flood of messages
  if (!unlimited(p) && await env.DB.prepare("SELECT 1 FROM events WHERE request_id = ? AND text LIKE '% kept it open' AND created_at > ?").bind(id, now() - 7 * 86400000).first())
    return no(id, 429, tr("A maintainer kept it open, as others still have it. You can ask again in a week."));
  await env.DB.prepare("UPDATE requests SET close_ask = ?, close_ask_note = ?, close_ask_at = ? WHERE id = ?").bind(k, note || null, now(), id).run();
  await addEvent(env.DB, id, note ? en('{name} asks to close it: {why}. "{note}"', { name: p.name, why: words(r, k), note }) : en("{name} asks to close it: {why}.", { name: p.name, why: words(r, k) }), p.id);
  const voters = (await env.DB.prepare("SELECT person_id AS id FROM votes WHERE request_id = ?").bind(id).all()).results.map(x => x.id);
  await notify(env, ctx, id, en("{name}, who posted #{id}, thinks {why}. If it still happens to you, say so in a comment.", { name: p.name, id, why: words(r, k) }), { to: ["followers", "claimers", ...voters], actor: p.id });
  return done(`/board/${id}`, "close-asked");
}

export async function reopen(req, env, id) {
  const p = await currentPerson(req, env);
  const r = p && !p.blocked && await requestById(env.DB, id);
  if (!r || r.person_id !== p.id || r.status !== "closed" || !r.taken_down_from || r.updated_at < now() - AGAIN) return no(id, 403, tr("It cannot open again now. Post it again if it still happens."));
  await setStatus(env.DB, id, r.taken_down_from, en("{name} opened it again", { name: p.name }), { close_reason: null, taken_down_from: null }, p.id);
  return done(`/board/${id}`, "reopened");
}

// A maintainer decides a shared request's ask
export async function decide(req, env, ctx, id) {
  const p = await currentPerson(req, env);
  const r = p && p.roles.has("maint") && await requestById(env.DB, id);
  if (!r || !r.close_ask) return notFound();
  const f = await req.formData(), to = f.get("back") === "control-room" ? "/board/control-room" : `/board/${id}`;
  await env.DB.prepare("UPDATE requests SET close_ask = NULL, close_ask_note = NULL, close_ask_at = NULL WHERE id = ?").bind(id).run();
  if (f.get("decide") === "close") {
    const reason = en("The reporter says {why}", { why: words(r, r.close_ask) });
    await dropClaim(env.DB, id);
    await setStatus(env.DB, id, "closed", en("Closed: {reason}", { reason }), { close_reason: reason }, p.id);
    await notify(env, ctx, id, en("Closed #{id}: {reason}.", { id, reason }), { to: ["reporter", "followers"], actor: p.id });
    return done(to, "closed");
  }
  await addEvent(env.DB, id, en("{name} kept it open", { name: p.name }), p.id);
  await notify(env, ctx, id, en("{name} kept #{id} open: others still have it.", { name: p.name, id }), { to: "reporter", actor: p.id });
  return done(to, "kept");
}

// "top": the ask's notice for everyone, or Open it again beside the closed note;
// "end": the reporter's quiet take-down form, below the comments
export async function takeBlock(env, r, p, where = "top") {
  if (r.close_ask) return where === "top" ? notice(r, p) : "";
  return (where === "top") === (r.status === "closed") ? form(env, r, p) : "";
}
function notice(r, p) {
  const mine = p && r.person_id === p.id, maint = p && p.roles.has("maint");
  return html`<section class="closeask" aria-label="${tr("Asked to close")}"><p><b>${tr("The reporter asks to close it:")}</b> ${tr(words(r, r.close_ask))}.</p>
${r.close_ask_note ? html`<p class="asknote">${r.close_ask_note}</p>` : ""}${mine ? html`<p class="small">${tr("Others share it, so a maintainer decides.")}</p>` : ""}
${maint ? html`<div class="row2"><form method="post" action="${`/board/${r.id}/close-ask`}"><input type="hidden" name="decide" value="close"><button class="btn pri">${tr("Close it")}</button></form><form method="post" action="${`/board/${r.id}/close-ask`}"><input type="hidden" name="decide" value="keep"><button class="btn">${tr("Keep it open")}</button></form></div>` : ""}</section>`;
}
async function form(env, r, p) {
  const mine = p && r.person_id === p.id;
  if (mine && r.status === "closed" && r.taken_down_from && r.updated_at >= now() - AGAIN)
    return html`<form method="post" action="${`/board/${r.id}/reopen`}" class="reopen"><span class="small">${tr("It still happens?")}</span><button class="btn">${tr("Open it again")}</button></form>`;
  if (!mine || !OPEN.includes(r.status)) return "";
  const alone = !(await shared(env, r));
  return html`<details class="how takedown"><summary>${r.kind === "idea" ? tr("Do not need it now?") : tr("Not a bug after all?")}</summary>
<form method="post" action="${`/board/${r.id}/take-down`}" class="stack"><fieldset><legend class="small">${alone ? tr("It closes now. You can open it again for 30 days.") : tr("Others share it, so a maintainer decides. They hear your reason.")}</legend>
<div class="whys">${Object.entries(WHY[r.kind]).map(([k, [t]], i) => html`<label><input type="radio" name="why" value="${k}"${i === 0 ? " checked" : ""}> ${tr(t)}</label>`)}</div></fieldset>
<label for="tdnote" class="small">${tr("What was it? (optional, it helps others)")}</label><textarea id="tdnote" name="note" maxlength="${NOTE_MAX}" rows="2"></textarea>
<button class="btn">${alone ? tr("Take it down") : tr("Ask to close it")}</button></form></details>`;
}
