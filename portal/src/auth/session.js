// Sessions: a random token in the zb_s cookie; the database keeps only its
// SHA-256, so a copy of the database signs nobody in.
import { context } from "../ctx.js";
import { refreshMod } from "../discord.js";
import { cookies, setCookie } from "../http.js";
import { now } from "../db.js";
import { refreshRole } from "./oauth.js";

const DAYS_90 = 90 * 24 * 3600;
const b64url = bytes => btoa(String.fromCharCode(...bytes)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
export const randomToken = (n = 32) => b64url(crypto.getRandomValues(new Uint8Array(n)));
export async function sha256(s) {
  const d = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(s));
  return [...new Uint8Array(d)].map(b => b.toString(16).padStart(2, "0")).join("");
}

export async function startSession(env, personId) {
  const token = randomToken();
  await env.DB.prepare("INSERT INTO sessions (token_hash, person_id, expires_at) VALUES (?, ?, ?)")
    .bind(await sha256(token), personId, now() + DAYS_90 * 1000).run();
  return setCookie("zb_s", token, { maxAge: DAYS_90 });
}

export async function endSession(req, env) {
  const t = cookies(req).zb_s;
  if (t) await env.DB.prepare("DELETE FROM sessions WHERE token_hash = ?").bind(await sha256(t)).run();
  return setCookie("zb_s", "", { maxAge: 0 });
}

// The signed-in person, with roles: 'dev' for a GitHub sign-in, 'maint' for
// one with write access to the repository (role_cache, kept by oauth.js)
export async function currentPerson(req, env) {
  // A tool acting through its OAuth grant (src/mcp/act.js): its person, set in
  // this call's context by the MCP code only, never read from the request
  const c = context(), as = c.actAs;
  if (as) return personBy(env, "p.id = ? AND p.deleted_at IS NULL", [as]);
  // Found once for this request in index.js: no second read
  if (c.req === req && "person" in c) return c.person;
  const t = cookies(req).zb_s;
  if (!t) return null;
  return personBy(env, "s.token_hash = ? AND s.expires_at > ? AND p.deleted_at IS NULL", [await sha256(t), now()], true);
}
async function personBy(env, where, binds, viaSession = false) {
  const p = await env.DB.prepare(`SELECT p.id, p.name, p.email, p.lang, p.created_at, p.discord_created_at, p.github_created_at, p.logs_ok, p.seasoned_at, p.shoutouts, p.blocked, p.notify, p.is_mod, p.mod_checked_at,
        (SELECT i.login FROM identities i WHERE i.person_id = p.id AND i.provider = 'github') AS github,
        (SELECT i.provider_id FROM identities i WHERE i.person_id = p.id AND i.provider = 'github') AS github_id,
        (SELECT rc.role FROM identities i JOIN role_cache rc ON rc.github_id = i.provider_id WHERE i.person_id = p.id AND i.provider = 'github') AS role,
        (SELECT rc.checked_at FROM identities i JOIN role_cache rc ON rc.github_id = i.provider_id WHERE i.person_id = p.id AND i.provider = 'github') AS role_checked,
        (SELECT COUNT(*) FROM updates u WHERE u.person_id = p.id AND u.seen = 0) AS unread
      FROM ${viaSession ? "sessions s JOIN people p ON p.id = s.person_id" : "people p"}
      WHERE ${where}`).bind(...binds).first();
  if (!p) return null;
  const roles = new Set();
  if (p.github) roles.add("dev");
  // A maintainer's role is asked again once a day, so lost access ends it
  let role = p.role;
  if (p.github && role === "maint" && (!p.role_checked || p.role_checked < now() - 86400000)) role = await refreshRole(env, p.github_id, p.github);
  if (role === "maint") roles.add("maint");
  // A Discord moderator: asked again once a day, so a removed role ends it
  let mod = p.is_mod;
  if (mod && (!p.mod_checked_at || p.mod_checked_at < now() - 86400000)) { await refreshMod(env, p.id); mod = (await env.DB.prepare("SELECT is_mod FROM people WHERE id = ?").bind(p.id).first()).is_mod; }
  if (p.blocked) { roles.delete("maint"); roles.delete("dev"); }
  else if (mod || roles.has("maint")) roles.add("mod");
  return { ...p, roles };
}

// Only paths of the Board itself: never a way to send someone elsewhere
export function safeReturn(v) {
  return typeof v === "string" && /^\/(?:board(?:[/?#]|$)|tips\/thanks(?:[?#]|$))/.test(v) && !v.includes("//") && !v.includes("\\") ? v : "/board";
}
