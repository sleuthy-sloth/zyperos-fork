// The launch import: requests moved here from Discord and GitHub arrive as
// drafts only maintainers see; a maintainer edits each, then publishes or
// discards it. Their authors own them when they sign in with that account.
import { html, json, redirect, done } from "./http.js";
import { editRow } from "./history.js";
import { context } from "./ctx.js";
import { now, addEvent, setStatus } from "./db.js";
import { currentPerson } from "./auth/session.js";
import { cutTitle, BODY_MAX, handhelds, versions } from "./requests.js";
import { planVersion } from "./plans.js";
import { page, notFound } from "./pages/layout.js";
import { KIND, itemNo } from "./pages/parts.js";
import { tr, en } from "./i18n.js";

const FROM = { discord: "Discord", github: "GitHub" };
// Where an item started, as a link while that page is there: the repository's
// GitHub issues are turned off, so an issue's address would not open
export const sourceUrl = r => r.origin_url && !(r.origin_provider === "github" && /\/issues\/\d+/.test(r.origin_url)) ? r.origin_url : "";
// The tracker's own items: no link, never shown as a source
const TRACKER = "tracker";

export function tokenOk(req, env) {
  const want = env.IMPORT_TOKEN || "";
  const got = (req.headers.get("Authorization") || "").replace(/^Bearer /, "");
  if (!want || got.length !== want.length) return false;
  let d = 0;
  for (let i = 0; i < want.length; i++) d |= want.charCodeAt(i) ^ got.charCodeAt(i);
  return d === 0;
}

export async function importDrafts(req, env) {
  if (!tokenOk(req, env)) return json({ error: "no" }, 401);
  let items;
  try { items = await req.json(); } catch { return json({ error: "not JSON" }, 400); }
  if (!Array.isArray(items)) return json({ error: "an array, please" }, 400);
  for (const x of items) {
    if (x.origin_provider === TRACKER) {
      if (!["bug", "idea"].includes(x.kind) || !cutTitle(x.title) || !/^[\w-]{1,20}$/.test(String(x.origin_id || ""))) return json({ error: "a tracker item needs kind, title and origin_id", item: x.title || null }, 400);
      continue;
    }
    if (!["bug", "idea"].includes(x.kind) || !cutTitle(x.title) || !FROM[x.origin_provider] || !x.origin_id || !/^https:\/\//.test(x.origin_url || ""))
      return json({ error: "each item needs kind, title, origin_provider, origin_id and an https origin_url", item: x.title || null }, 400);
    // An item from a release's notes comes in released in that version
    if (x.released_in !== undefined && !planVersion(x.released_in)) return json({ error: "released_in is a version, such as 1.1.2", item: x.title || null }, 400);
    // GitHub logins change hands; only the account's number is kept
    if (x.origin_provider === "github" && !/^\d+$/.test(String(x.origin_id))) return json({ error: "a GitHub origin_id is the account's number", item: x.title }, 400);
  }
  for (const x of items) for (const w of [...(x.voters || []), ...(x.followers || [])])
    if (!w || !FROM[w.provider] || !/^\d{1,25}$/.test(String(w.id))) return json({ error: "voters and followers are {provider: discord or github, id: the account's number}", item: x.title || null }, 400);
  let created = 0, skipped = 0;
  for (const x of items) {
    const t = now();
    if (x.origin_provider === TRACKER && await env.DB.prepare("SELECT 1 FROM requests WHERE origin_provider = 'tracker' AND origin_id = ?").bind(String(x.origin_id)).first()) { skipped++; continue; }
    const rel = x.released_in !== undefined ? planVersion(x.released_in) : null;
    const r = await env.DB.prepare(`INSERT OR IGNORE INTO requests (kind, title, body, status, released_in, area, handheld, origin_provider, origin_id, origin_name, origin_url, created_at, updated_at)
      VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) RETURNING id`).bind(x.kind, cutTitle(x.title), String(x.body || "").slice(0, BODY_MAX), rel ? "released" : "draft", rel,
      ["firmware", "site", "discord"].includes(x.area) ? x.area : "firmware", handhelds().includes(x.handheld) ? x.handheld : "Every handheld",
      x.origin_provider, String(x.origin_id), String(x.origin_name || "").slice(0, 60), x.origin_provider === TRACKER ? null : x.origin_url, t, t).first();
    if (r) {
      created++;
      if (rel) { await addEvent(env.DB, r.id, en("From the {v} release notes", { v: rel })); await addEvent(env.DB, r.id, en("Released in {v}", { v: rel })); }
      else if (FROM[x.origin_provider]) await addEvent(env.DB, r.id, en("Moved here from {where}", { where: FROM[x.origin_provider] }));
    } else skipped++;
    // The thread's votes and follows, for the item made now or before (a second run adds new people)
    const rid = r ? r.id : FROM[x.origin_provider] ? (await env.DB.prepare("SELECT id FROM requests WHERE origin_provider = ? AND origin_url = ?").bind(x.origin_provider, x.origin_url).first() || {}).id : null;
    if (rid) await addInterest(env.DB, rid, x);
  }
  return json({ created, skipped });
}

// Who reacted (a vote and a follow) and who replied (a follow) in the old
// thread; the author is left out, as the item is theirs. Each waits for the
// person's first sign-in with that account, or is given now if they are here.
async function addInterest(db, rid, x) {
  const author = `${x.origin_provider}:${x.origin_id}`;
  const rows = [...(x.voters || []).map(w => [w, 1]), ...(x.followers || []).map(w => [w, 0])].filter(([w]) => `${w.provider}:${w.id}` !== author);
  for (const [w, vote] of rows)
    await db.prepare("INSERT INTO pending_interest (request_id, provider, provider_id, vote) VALUES (?, ?, ?, ?) ON CONFLICT DO UPDATE SET vote = MAX(vote, excluded.vote)")
      .bind(rid, w.provider, String(w.id), vote).run();
  for (const [w] of rows) {
    const who = await db.prepare("SELECT person_id FROM identities WHERE provider = ? AND provider_id = ?").bind(w.provider, String(w.id)).first();
    if (who) await applyInterest(db, who.person_id, w.provider, String(w.id));
  }
}
export async function applyInterest(db, personId, provider, providerId) {
  const rows = (await db.prepare("DELETE FROM pending_interest WHERE provider = ? AND provider_id = ? RETURNING request_id, vote").bind(provider, String(providerId)).all()).results;
  if (!rows.length) return;
  await db.batch(rows.flatMap(r => [
    db.prepare("INSERT OR IGNORE INTO follows (request_id, person_id) VALUES (?, ?)").bind(r.request_id, personId),
    ...(r.vote ? [db.prepare("INSERT INTO votes (request_id, person_id, imported) VALUES (?, ?, 1) ON CONFLICT DO UPDATE SET imported = 1").bind(r.request_id, personId)] : []),
  ]));
}

// A merge moves the waiting votes and follows too, a person's vote kept once
export async function mergeInterest(db, from, into) {
  await db.batch([
    db.prepare(`INSERT INTO pending_interest (request_id, provider, provider_id, vote) SELECT ?, provider, provider_id, vote FROM pending_interest WHERE request_id = ?
      ON CONFLICT DO UPDATE SET vote = MAX(vote, excluded.vote)`).bind(into, from),
    db.prepare("DELETE FROM pending_interest WHERE request_id = ?").bind(from),
  ]);
}

export async function draftsPage(req, env) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const rows = (await env.DB.prepare("SELECT id, kind, title, body, origin_provider, origin_name, origin_url FROM requests WHERE status = 'draft' ORDER BY id").all()).results;
  // Most of what is waiting shipped in the newest release
  const fin = (await versions(env)).filter(v => !v.includes("-"))[0] || "";
  return page({ title: tr("Drafts"), person: p, body: html`<a class="back" href="/board/inbox">${tr("‹ To review")}</a><h1>${tr("Drafts")}</h1>
<p class="sub">${tr("{n} moved here from Discord and GitHub. Edit each one, then publish it or discard it. Nobody else sees them.", { n: rows.length })}</p>
${rows.map(r => html`<form method="post" action="${`/board/inbox/${r.id}/draft`}" class="ibx stack">
<p class="meta">${itemNo(r.id)} ${tr(KIND[r.kind === "bug" ? "bug" : "idea"])} · ${FROM[r.origin_provider] ? html`${tr("from {name} on {site}", { name: r.origin_name || tr("someone"), site: FROM[r.origin_provider] })}${sourceUrl(r) ? html` · <a href="${sourceUrl(r)}">${tr("source")}</a>` : ""}` : tr("from the tracker")}</p>
<label for="${"t" + r.id}">${tr("Title")}</label><input id="${"t" + r.id}" name="title" value="${r.title}" maxlength="120">
<label for="${"b" + r.id}">${tr("Text")}</label><textarea id="${"b" + r.id}" name="body" class="short">${r.body}</textarea>
<div class="ibtn"><button class="btn pri" name="action" value="publish">${tr("Publish")}</button>
<span class="relas"><button class="btn" name="action" value="released">${tr("Publish as released in")}</button><label class="sr" for="${"v" + r.id}">${tr("Version")}</label><input id="${"v" + r.id}" name="version" value="${fin}" size="7" maxlength="12"></span>
<button class="btn" name="action" value="save">${tr("Save")}</button>
<button class="btn quiet" name="action" value="discard">${tr("Discard")}</button></div></form>`)}` });
}

export async function saveDraft(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const r = await env.DB.prepare("SELECT id, title, body FROM requests WHERE id = ? AND status = 'draft'").bind(id).first();
  if (!r) return notFound();
  const f = await req.formData();
  const title = cutTitle(f.get("title")), body = f.get("body");
  const who = { requestId: id, personId: p.id, via: context().via || null };
  if (title && title !== r.title) await env.DB.batch([
    env.DB.prepare("UPDATE requests SET title = ?, updated_at = ?, lang = NULL, orig_title = NULL, orig_body = NULL WHERE id = ?").bind(title, now(), id),
    editRow(env.DB, { ...who, field: "title", old: r.title, neu: title })]);
  const text = body == null ? null : String(body).trim().slice(0, BODY_MAX);
  if (text != null && text !== (r.body || "")) await env.DB.batch([
    env.DB.prepare("UPDATE requests SET body = ?, lang = NULL, orig_title = NULL, orig_body = NULL WHERE id = ?").bind(text, id),
    editRow(env.DB, { ...who, field: "body", old: r.body || "", neu: text })]);
  const action = f.get("action");
  if (action === "publish") await setStatus(env.DB, id, "accepted", en("Accepted"));
  if (action === "released") {
    const v = planVersion(f.get("version"));
    if (!v) return done(`/board/inbox?drafts=1`, "not-version");
    await setStatus(env.DB, id, "released", en("Released in {v}", { v }), { released_in: v });
  }
  if (action === "discard") await setStatus(env.DB, id, "hidden", en("Discarded"));
  return done("/board/inbox?drafts=1", "saved");
}

export function originLine(r) {
  if (!r.origin_provider || !FROM[r.origin_provider]) return "";
  return html`<p class="small">${tr("from {name} on {site}", { name: r.origin_name || tr("someone"), site: FROM[r.origin_provider] })}${sourceUrl(r) ? html` · <a href="${sourceUrl(r)}">${tr("where it started")}</a>` : ""}</p>`;
}
