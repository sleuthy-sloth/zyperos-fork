// Sign in with Discord (people), GitHub (developers), Google or Apple. None
// sends an email, so the Board needs no paid plan for them. A second method can
// be added from the profile; when that method already has a person of its
// own, the two people become one.
import { gate, NEW_NAME } from "./email.js";
import { zyper } from "../pages/zyper.js";
import { html, redirect, cookies, setCookie } from "../http.js";
import { now, identity, addIdentity, createPerson, pagesChanged } from "../db.js";
import { randomToken, startSession, currentPerson, safeReturn } from "./session.js";
import { page } from "../pages/layout.js";
import { tr } from "../i18n.js";
import { refreshSeasoned, keepJoined } from "../trust.js";
import { syncRole, refreshMod } from "../discord.js";
import { giveFounding, givePast } from "../founding.js";
import { applyInterest } from "../imports.js";

// A Discord id holds the moment the account was made
export const discordCreatedAt = id => Number((BigInt(id) >> 22n) + 1420070400000n);

// An ID token comes straight from the provider's token endpoint (over TLS,
// for our own client secret), so its claims are read as they are; who it is
// for, who made it and that it is still good are checked
const fromB64u = s => Uint8Array.from(atob(s.replace(/-/g, "+").replace(/_/g, "/") + "===".slice((s.length + 3) % 4)), c => c.charCodeAt(0));
const b64u = bytes => btoa(String.fromCharCode(...bytes)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
const b64uJson = o => b64u(new TextEncoder().encode(JSON.stringify(o)));
function idClaims(token, issuers, aud) {
  let c;
  try { c = JSON.parse(new TextDecoder().decode(fromB64u(String(token).split(".")[1]))); } catch { return null; }
  return c && issuers.includes(c.iss) && c.aud === aud && Number(c.exp) * 1000 > Date.now() && typeof c.sub === "string" && c.sub ? c : null;
}
// Apple's client secret: a short JWT signed (ES256) with the Board's key from
// Apple, made for each sign-in, so it never needs renewing
async function appleSecret(env) {
  const der = fromB64u(String(env.APPLE_PRIVATE_KEY || "").replace(/-----[^-]+-----|\s/g, "").replace(/\+/g, "-").replace(/\//g, "_"));
  const key = await crypto.subtle.importKey("pkcs8", der, { name: "ECDSA", namedCurve: "P-256" }, false, ["sign"]);
  const t = Math.floor(Date.now() / 1000);
  const unsigned = `${b64uJson({ alg: "ES256", kid: env.APPLE_KEY_ID, typ: "JWT" })}.${b64uJson({ iss: env.APPLE_TEAM_ID, iat: t, exp: t + 300, aud: "https://appleid.apple.com", sub: env.APPLE_SERVICES_ID })}`;
  const sig = new Uint8Array(await crypto.subtle.sign({ name: "ECDSA", hash: "SHA-256" }, key, new TextEncoder().encode(unsigned)));
  return `${unsigned}.${b64u(sig)}`;
}
const form = body => ({ method: "POST", headers: { "content-type": "application/x-www-form-urlencoded" }, body: new URLSearchParams(body) });

// Google vouches for an email only on Gmail or a Workspace domain (the hd
// claim); any other address on a Google account may have changed hands, so it
// is not kept and never joins an account that has it
function googleEmail(c) {
  const e = typeof c.email === "string" ? c.email.toLowerCase() : "";
  const verified = c.email_verified === true || c.email_verified === "true";
  return e && verified && (/@(gmail|googlemail)\.com$/.test(e) || (typeof c.hd === "string" && e.endsWith("@" + c.hd.toLowerCase()))) ? e : null;
}

export const PROVIDERS = {
  discord: {
    authorize: (env, state, cb) => "https://discord.com/oauth2/authorize?" + new URLSearchParams({ client_id: env.DISCORD_CLIENT_ID, redirect_uri: cb, response_type: "code", scope: "identify", state, prompt: "none" }),
    async user(env, code, cb) {
      const t = await (await fetch("https://discord.com/api/oauth2/token", { method: "POST", headers: { "content-type": "application/x-www-form-urlencoded" },
        body: new URLSearchParams({ client_id: env.DISCORD_CLIENT_ID, client_secret: env.DISCORD_CLIENT_SECRET, grant_type: "authorization_code", code, redirect_uri: cb }) })).json();
      if (!t.access_token) return null;
      const u = await (await fetch("https://discord.com/api/users/@me", { headers: { Authorization: "Bearer " + t.access_token } })).json();
      return u && u.id ? { id: String(u.id), login: u.username, name: u.global_name || u.username, discordCreatedAt: discordCreatedAt(u.id) } : null;
    },
  },
  github: {
    authorize: (env, state, cb) => "https://github.com/login/oauth/authorize?" + new URLSearchParams({ client_id: env.GITHUB_CLIENT_ID, redirect_uri: cb, scope: "read:user user:email", state, allow_signup: "true" }),
    async user(env, code, cb) {
      const t = await (await fetch("https://github.com/login/oauth/access_token", { method: "POST", headers: { Accept: "application/json", "content-type": "application/json" },
        body: JSON.stringify({ client_id: env.GITHUB_CLIENT_ID, client_secret: env.GITHUB_CLIENT_SECRET, code, redirect_uri: cb }) })).json();
      if (!t.access_token) return null;
      const h = { Authorization: "Bearer " + t.access_token, Accept: "application/vnd.github+json", "User-Agent": "zyper-board" };
      const u = await (await fetch("https://api.github.com/user", { headers: h })).json();
      if (!u || !u.login) return null;
      let email = null;
      try { const es = await (await fetch("https://api.github.com/user/emails", { headers: h })).json(); const e = es.find(x => x.primary && x.verified); email = e ? e.email.toLowerCase() : null; } catch {}
      return { id: String(u.id), login: u.login, name: u.name || u.login, email, githubCreatedAt: Date.parse(u.created_at || "") || null };
    },
  },
  google: {
    ready: env => !!(env.GOOGLE_CLIENT_ID && env.GOOGLE_CLIENT_SECRET),
    authorize: (env, state, cb) => "https://accounts.google.com/o/oauth2/v2/auth?" + new URLSearchParams({ client_id: env.GOOGLE_CLIENT_ID, redirect_uri: cb, response_type: "code", scope: "openid email profile", state, prompt: "select_account" }),
    async user(env, code, cb) {
      const t = await (await fetch("https://oauth2.googleapis.com/token", form({ client_id: env.GOOGLE_CLIENT_ID, client_secret: env.GOOGLE_CLIENT_SECRET, grant_type: "authorization_code", code, redirect_uri: cb }))).json();
      const c = idClaims(t.id_token, ["https://accounts.google.com", "accounts.google.com"], env.GOOGLE_CLIENT_ID);
      // A first name only, to start from: the person picks the name people see
      return c ? { id: c.sub, login: null, name: c.given_name || "", email: googleEmail(c), picks: true } : null;
    },
  },
  apple: {
    ready: env => !!(env.APPLE_SERVICES_ID && env.APPLE_TEAM_ID && env.APPLE_KEY_ID && env.APPLE_PRIVATE_KEY),
    // No name or email asked: Apple then answers with a plain link back (a
    // form post from Apple's site would need cross-site cookies)
    authorize: (env, state, cb) => "https://appleid.apple.com/auth/authorize?" + new URLSearchParams({ client_id: env.APPLE_SERVICES_ID, redirect_uri: cb, response_type: "code", response_mode: "query", state }),
    async user(env, code, cb) {
      const t = await (await fetch("https://appleid.apple.com/auth/token", form({ client_id: env.APPLE_SERVICES_ID, client_secret: await appleSecret(env), grant_type: "authorization_code", code, redirect_uri: cb }))).json();
      const c = idClaims(t.id_token, ["https://appleid.apple.com"], env.APPLE_SERVICES_ID);
      return c ? { id: c.sub, login: null, name: "", email: null, picks: true } : null;
    },
  },
};
// The ways set up on this Board, in the order the sign-in page shows them
export const ready = env => ["discord", "github", "google", "apple"].filter(p => !PROVIDERS[p].ready || PROVIDERS[p].ready(env));

export function start(req, env, provider, url) {
  if (!ready(env).includes(provider)) return failed();
  const state = randomToken(16);
  const ret = safeReturn(url.searchParams.get("return") || "");
  const link = url.searchParams.get("link") === "1" ? "1" : "";
  const cb = `${env.ORIGIN}/board/signin/${provider}/callback`;
  return redirect(PROVIDERS[provider].authorize(env, state, cb), { "set-cookie": setCookie("zb_o", [state, provider, link, ret].join("|"), { maxAge: 600 }) });
}

// Write access to the repository makes a maintainer; asked once a day. Kept
// by the GitHub account's id: a login can change hands, an id cannot.
export async function refreshRole(env, githubId, login) {
  const c = await env.DB.prepare("SELECT role, checked_at FROM role_cache WHERE github_id = ?").bind(String(githubId)).first();
  if (c && c.checked_at > now() - 86400000) return c.role;
  let role = "dev";
  try {
    const r = await fetch(`https://api.github.com/repos/${env.REPO || "tarikbc/ZyperOS"}/collaborators/${encodeURIComponent(login)}/permission`,
      { headers: { Authorization: "Bearer " + env.GITHUB_TOKEN, Accept: "application/vnd.github+json", "User-Agent": "zyper-board" } });
    if (r.ok) role = ["admin", "maintain", "write"].includes((await r.json()).permission) ? "maint" : "dev";
  } catch {}
  await env.DB.prepare("INSERT INTO role_cache (github_id, role, checked_at) VALUES (?, ?, ?) ON CONFLICT(github_id) DO UPDATE SET role = excluded.role, checked_at = excluded.checked_at")
    .bind(String(githubId), role, now()).run();
  return role;
}

// Everything of `drop` moves to `keep`; a request both voted for keeps one vote
export async function mergePeople(db, keep, drop) {
  const both = sql => [db.prepare(`INSERT OR IGNORE INTO ${sql} SELECT request_id, ? FROM ${sql.split(" ")[0]} WHERE person_id = ?`).bind(keep, drop),
    db.prepare(`DELETE FROM ${sql.split(" ")[0]} WHERE person_id = ?`).bind(drop)];
  const dropRow = await db.prepare("SELECT email, blocked FROM people WHERE id = ?").bind(drop).first();
  // Bones and toys follow the person too
  await db.batch(["bones", "toys", "reports"].map(t => db.prepare(`UPDATE OR IGNORE ${t} SET person_id = ? WHERE person_id = ?`).bind(keep, drop)));
  await db.batch([
    ...both("votes (request_id, person_id)"), ...both("follows (request_id, person_id)"), ...both("claim_people (request_id, person_id)"), ...both("works (request_id, person_id)"),
    db.prepare("INSERT OR IGNORE INTO interest (request_id, person_id, created_at) SELECT request_id, ?, created_at FROM interest WHERE person_id = ?").bind(keep, drop),
    db.prepare("DELETE FROM interest WHERE person_id = ?").bind(drop),
    db.prepare("INSERT OR IGNORE INTO comment_votes (comment_id, person_id) SELECT comment_id, ? FROM comment_votes WHERE person_id = ?").bind(keep, drop),
    db.prepare("DELETE FROM comment_votes WHERE person_id = ?").bind(drop),
    ...["requests", "comments", "media", "updates", "identities", "edits", "tips"].map(t => db.prepare(`UPDATE ${t} SET person_id = ? WHERE person_id = ?`).bind(keep, drop)),
    db.prepare("DELETE FROM sessions WHERE person_id = ?").bind(drop),
    db.prepare("UPDATE people SET email = NULL, deleted_at = ?, name = 'deleted user' WHERE id = ?").bind(now(), drop),
    db.prepare("UPDATE people SET email = COALESCE(email, ?), blocked = MAX(blocked, ?) WHERE id = ?").bind(dropRow ? dropRow.email : null, dropRow ? dropRow.blocked : 0, keep),
    // The oldest account dates of both
    db.prepare(`UPDATE people SET discord_created_at = COALESCE(discord_created_at, (SELECT discord_created_at FROM people WHERE id = ?)),
      github_created_at = COALESCE(github_created_at, (SELECT github_created_at FROM people WHERE id = ?)),
      discord_joined_at = COALESCE(discord_joined_at, (SELECT discord_joined_at FROM people WHERE id = ?)) WHERE id = ?`).bind(drop, drop, drop, keep),
  ]);
  await refreshSeasoned(db, keep);
}

// Requests moved here from Discord or GitHub become theirs, with a follow
export async function linkOrigins(db, personId, provider, ids) {
  for (const oid of ids.filter(Boolean)) {
    await db.batch([
      db.prepare(`INSERT OR IGNORE INTO follows (request_id, person_id) SELECT id, ? FROM requests WHERE origin_provider = ? AND origin_id = ? AND person_id IS NULL`).bind(personId, provider, oid),
      db.prepare(`UPDATE requests SET person_id = ? WHERE origin_provider = ? AND origin_id = ? AND person_id IS NULL`).bind(personId, provider, oid),
    ]);
  }
}

const failed = () => page({ title: tr("Sign in"), status: 400, body: gate(html`${zyper("tilt")}<h1>${tr("That did not work")}</h1>`, html`<a class="btn pri full" href="/board/signin">${tr("Try again")}</a>`) });

export async function callback(req, env, provider, url) {
  const [state, prov, link, ret] = (cookies(req).zb_o || "").split("|");
  const code = url.searchParams.get("code");
  if (!state || state !== url.searchParams.get("state") || prov !== provider || !code) return failed();
  const cb = `${env.ORIGIN}/board/signin/${provider}/callback`;
  let u;
  try { u = await PROVIDERS[provider].user(env, code, cb); } catch { u = null; }
  if (!u) return failed();
  const db = env.DB, clear = setCookie("zb_o", "", { maxAge: 0 });
  const found = await identity(db, provider, u.id);
  const current = link ? await currentPerson(req, env) : null;
  let id, fresh = false;
  if (current) {
    id = current.id;
    // One GitHub account a person: its roles come from that one
    if (provider === "github" && !found && await db.prepare("SELECT 1 FROM identities WHERE person_id = ? AND provider = 'github'").bind(id).first()) return failed();
    if (!found) await addIdentity(db, provider, u.id, id, u.login);
    // One of the two accounts goes, with its name (a GET, so index.js does not say so)
    else if (found.person_id !== id) try { await mergePeople(db, id, found.person_id); } finally { await pagesChanged(env); }
  } else if (found) {
    id = found.person_id;
  } else {
    const sameEmail = u.email && await db.prepare("SELECT id FROM people WHERE email = ? AND deleted_at IS NULL").bind(u.email).first();
    fresh = !sameEmail && !!u.picks;
    id = sameEmail ? sameEmail.id : await createPerson(db, { name: [...(u.name || NEW_NAME)].slice(0, 32).join(""), email: u.email || null, discordCreatedAt: u.discordCreatedAt || null });
    await addIdentity(db, provider, u.id, id, u.login);
  }
  if (provider === "github") {
    await db.prepare("UPDATE identities SET login = ? WHERE provider = 'github' AND provider_id = ?").bind(u.login, u.id).run();
    await env.DB.prepare("DELETE FROM role_cache WHERE github_id = ?").bind(u.id).run();
    await refreshRole(env, u.id, u.login);
    if (u.githubCreatedAt) await db.prepare("UPDATE people SET github_created_at = MIN(COALESCE(github_created_at, ?), ?) WHERE id = ?").bind(u.githubCreatedAt, u.githubCreatedAt, id).run();
  }
  // Help the release notes credited to this account before the Board
  if (provider === "discord" || provider === "github") await givePast(env, null, id, provider, u.id);
  // How old the accounts are, and how long on our Discord: when votes and bones count
  if (provider === "discord") {
    await db.prepare("UPDATE people SET discord_created_at = COALESCE(discord_created_at, ?) WHERE id = ?").bind(u.discordCreatedAt || null, id).run();
    await keepJoined(env, id, u.id);
    // Thanked in past release notes: the Founding Pack's bones and toy
    await giveFounding(env, null, id, u.id);
    await refreshMod(env, id);
    // Bones earned before Discord was linked: the rank role now
    await syncRole(env, null, id);
  } else await refreshSeasoned(db, id);
  // Imports keep the GitHub account id, never the login (logins change hands)
  await linkOrigins(db, id, provider, [u.id]);
  // Votes and follows from the old Discord threads and GitHub issues
  if (provider === "discord" || provider === "github") await applyInterest(db, id, provider, u.id);
  // A new person from Google or Apple picks the name people see first
  const headers = new Headers({ location: fresh ? "/board/signin/name?return=" + encodeURIComponent(safeReturn(ret)) : safeReturn(ret), "x-board": "1" });
  headers.append("set-cookie", clear);
  if (!current) headers.append("set-cookie", await startSession(env, id));
  return new Response(null, { status: 303, headers });
}
