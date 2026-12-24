// The Founding Pack: people the release notes thanked before the Board. A
// list (name, Discord id when known, the releases that name them) comes in
// with the import token; each person gets 20 bones a release, in that
// release's season, and the toy when their Discord account signs in (or at
// once, if it already has).
//
// Past credits: every "Reported by", "Asked for by" and "Ported by" in the
// release notes, with the person's Discord or GitHub account. Each counts as
// the Board counts that help today (accepted, then fixed or shipped), in its
// release's season, when its person signs in with that account.
import { html, json, done } from "./http.js";
import { currentPerson } from "./auth/session.js";
import { page, notFound } from "./pages/layout.js";
import { tokenOk } from "./imports.js";
import { planVersion } from "./plans.js";
import { giveToy, checkRank } from "./bones.js";
import { now } from "./db.js";
import { tr } from "./i18n.js";

const DID = /^\d{17,20}$/;

export async function giveFounding(env, ctx, personId, discordId) {
  if (!DID.test(String(discordId || ""))) return;
  const db = env.DB;
  const rows = (await db.prepare("SELECT name, releases FROM founding WHERE discord_id = ? AND (given_to IS NULL OR given_to = ?)").bind(discordId, personId).all()).results;
  if (!rows.length) return;
  for (const r of rows) {
    await pastBones(env, ctx, personId, JSON.parse(r.releases).map(v => ["founding", `rel:${v}`, 20, v]));
    await db.prepare("UPDATE founding SET given_to = ? WHERE name = ?").bind(personId, r.name).run();
  }
  await giveToy(env, ctx, personId, "founding");
}
async function creditKnown(env, discordId) {
  const who = await env.DB.prepare("SELECT person_id FROM identities WHERE provider = 'discord' AND provider_id = ?").bind(discordId).first();
  if (who) await giveFounding(env, null, who.person_id, discordId);
}

export async function importFounding(req, env) {
  if (!tokenOk(req, env)) return json({ error: "no" }, 401);
  let items;
  try { items = await req.json(); } catch { return json({ error: "not JSON" }, 400); }
  if (!Array.isArray(items)) return json({ error: "an array, please" }, 400);
  let saved = 0;
  for (const x of items) {
    const name = String(x.name || "").trim().slice(0, 60);
    const rels = [...new Set((Array.isArray(x.releases) ? x.releases : []).map(planVersion).filter(Boolean))];
    const did = DID.test(String(x.discord_id || "")) ? String(x.discord_id) : null;
    if (!name || !rels.length) continue;
    await env.DB.prepare(`INSERT INTO founding (name, discord_id, releases) VALUES (?, ?, ?)
      ON CONFLICT(name) DO UPDATE SET discord_id = COALESCE(excluded.discord_id, founding.discord_id), releases = excluded.releases`).bind(name, did, JSON.stringify(rels)).run();
    saved++;
    if (did) await creditKnown(env, did);
  }
  return json({ saved });
}

export async function foundingPage(req, env) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const rows = (await env.DB.prepare("SELECT name, discord_id, releases, given_to FROM founding ORDER BY discord_id IS NOT NULL, name").all()).results;
  const missing = rows.filter(r => !r.discord_id);
  return page({ title: tr("Founding Pack"), person: p, crumb: tr("Founding Pack"), body: html`<h1>${tr("The Founding Pack")}</h1>
<p class="sub">${tr("{n} people the release notes thanked.", { n: rows.length })} ${tr("{set} have a Discord account set; {given} got their bones.", { set: rows.length - missing.length, given: rows.filter(r => r.given_to).length })}</p>
${missing.length ? html`<h2 class="sm">${tr("No Discord account yet")}</h2><div class="stack">${missing.map(r => html`<form method="post" action="/board/founding" class="row2">
<input type="hidden" name="name" value="${r.name}"><label for="${"d-" + r.name}">${r.name} <span class="small">(${JSON.parse(r.releases).join(", ")})</span></label>
<input id="${"d-" + r.name}" name="discord_id" inputmode="numeric" pattern="[0-9]{17,20}" placeholder="${tr("Discord id")}" required><button class="btn">${tr("Set")}</button></form>`)}</div>` : ""}` });
}
export async function setFounding(req, env) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const f = await req.formData();
  const did = String(f.get("discord_id") || "");
  if (DID.test(did)) {
    await env.DB.prepare("UPDATE founding SET discord_id = ? WHERE name = ?").bind(did, String(f.get("name") || "")).run();
    await creditKnown(env, did);
  }
  return done("/board/founding", "saved");
}

// What a past credit is worth, as the Board pays that help today
const PAST = { bug: [["bug_ok", 10], ["bug_fixed", 20]], idea: [["idea_ok", 10], ["idea_shipped", 40]], code: [["pr_merged", 30], ["pr_released", 30]] };
export const PAST_ALL = Object.fromEntries(Object.entries(PAST).map(([k, v]) => [k, v.reduce((a, [, n]) => a + n, 0)]));
export const PAST_SHIPPED = { bug: 20, idea: 40, code: 30 };

// Bones for help the release notes already proved: counted at once, in the
// season of their release, past the day's caps and a new account's wait
async function pastBones(env, ctx, personId, rows) {
  const p = await env.DB.prepare("SELECT blocked, deleted_at FROM people WHERE id = ?").bind(personId).first();
  if (!p || p.blocked || p.deleted_at || !rows.length) return;
  await env.DB.batch(rows.map(([kind, ref, amount, season]) => env.DB.prepare(`INSERT OR IGNORE INTO bones (person_id, amount, kind, ref, status, season, created_at)
    VALUES (?, ?, ?, ?, 'ok', ?, ?)`).bind(personId, amount, kind, ref, season, now())));
  await checkRank(env, ctx, personId);
}

export async function givePast(env, ctx, personId, provider, providerId) {
  const rows = (await env.DB.prepare("SELECT id, release, kind FROM past_credits WHERE provider = ? AND provider_id = ? AND (given_to IS NULL OR given_to = ?)")
    .bind(provider, String(providerId), personId).all()).results;
  if (!rows.length) return;
  await pastBones(env, ctx, personId, rows.flatMap(r => PAST[r.kind].map(([kind, n]) => [kind, `past:${r.id}`, n, r.release])));
  await env.DB.prepare("UPDATE past_credits SET given_to = ? WHERE provider = ? AND provider_id = ? AND given_to IS NULL").bind(personId, provider, String(providerId)).run();
}

export async function importPast(req, env) {
  if (!tokenOk(req, env)) return json({ error: "no" }, 401);
  let items;
  try { items = await req.json(); } catch { return json({ error: "not JSON" }, 400); }
  if (!Array.isArray(items)) return json({ error: "an array, please" }, 400);
  let saved = 0;
  const accounts = new Set();
  for (const x of items) {
    const name = String(x.name || "").trim().slice(0, 60), item = String(x.item || "").trim().slice(0, 120);
    const prov = ["discord", "github"].includes(x.provider) ? x.provider : null, pid = String(x.provider_id || "");
    if (!name || !item || !prov || !/^\d{1,25}$/.test(pid) || !PAST[x.kind] || !planVersion(x.release)) continue;
    const r = await env.DB.prepare("INSERT OR IGNORE INTO past_credits (name, provider, provider_id, release, kind, item) VALUES (?, ?, ?, ?, ?, ?)")
      .bind(name, prov, pid, planVersion(x.release), x.kind, item).run();
    saved += r.meta.changes;
    accounts.add(prov + ":" + pid);
  }
  // Someone who already signed in with that account is credited now
  for (const a of accounts) {
    const [prov, pid] = a.split(":");
    const who = await env.DB.prepare("SELECT person_id FROM identities WHERE provider = ? AND provider_id = ?").bind(prov, pid).first();
    if (who) await givePast(env, null, who.person_id, prov, pid);
  }
  return json({ saved });
}

// The helpers whose past credits and thanks wait for their first sign-in: the
// All time board and Shipped show them by name, their rank from their credits
export async function unclaimed(db, tab) {
  if (tab !== "all" && tab !== "shipped") return [];
  const people = new Map();
  const add = (key, name) => people.get(key) || people.set(key, { key, name, all: 0, shipped: 0, kinds: new Set(), seasons: new Set(), fixed: false, deeds: 0 }).get(key);
  for (const c of (await db.prepare("SELECT name, provider, provider_id, release, kind FROM past_credits WHERE given_to IS NULL").all()).results) {
    const p = add(c.provider + ":" + c.provider_id, c.name);
    p.all += PAST_ALL[c.kind]; p.shipped += PAST_SHIPPED[c.kind]; p.kinds.add(c.kind); p.seasons.add(c.release); p.deeds += 2;
    if (c.kind === "bug") p.fixed = true;
  }
  for (const f of (await db.prepare("SELECT name, discord_id, releases FROM founding WHERE given_to IS NULL").all()).results) {
    const p = add(f.discord_id ? "discord:" + f.discord_id : "name:" + f.name, f.name);
    for (const v of JSON.parse(f.releases)) { p.all += 20; p.seasons.add(v); p.deeds++; }
  }
  return [...people.values()].map(p => ({ id: null, name: p.name, n: tab === "all" ? p.all : p.shipped, unclaimed: true,
    all: p.all, facts: { deeds: p.deeds, kinds: p.kinds.size, fixed: p.fixed, logs: false, seasons: p.seasons.size } })).filter(p => p.n > 0);
}
