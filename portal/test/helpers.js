// Test helpers: an empty database before each test, and quick people and requests.
import { env } from "cloudflare:workers";
import { createPerson, createRequest, setStatus } from "../src/db.js";
import { newIsolate } from "../src/reads.js";
import { forgetWords } from "../src/words.js";

const TABLES = ["pull_holds", "decision_steps", "decisions", "urgent_marks", "alarm_notes", "alarms", "machines", "tip_months", "tips", "bot_sent", "bot_batches", "bot_tries", "bot_reviews", "edits", "mcp_activity", "interest", "log_links", "log_reads", "unlinked_prs", "past_credits", "pending_interest", "mcp_grants", "hits", "comment_votes", "mcp_elicits", "mcp_drafts", "mcp_sessions", "mcp_rate", "tickets", "answers", "reports", "tests", "runs", "bones", "toys", "shouts", "founding", "works", "updates", "events", "prs", "claim_people", "claims", "done_items", "media", "comments", "follows", "votes",
  "requests", "login_links", "sessions", "identities", "role_cache", "settings", "webhook_deliveries", "people"];
export async function wipe() {
  newIsolate();
  await forgetWords();
  await env.DB.batch(TABLES.map(t => env.DB.prepare(`DELETE FROM ${t}`)));
}
// A person whose votes and bones count, unless o.young (src/trust.js)
export async function person(name = "sami", o = {}) {
  const id = await createPerson(env.DB, { name, ...o });
  if (!o.young) await env.DB.prepare("UPDATE people SET seasoned_at = 0 WHERE id = ?").bind(id).run();
  return id;
}
export async function request(o = {}) {
  const id = await createRequest(env.DB, { kind: "idea", title: "A request", body: "", handheld: "GKD Pixel 2", ...o });
  if (o.status && o.status !== "new") await setStatus(env.DB, id, o.status, "Set by the test");
  return id;
}
export async function vote(requestId, personId) {
  await env.DB.prepare("INSERT INTO votes (request_id, person_id) VALUES (?, ?)").bind(requestId, personId).run();
}

// Call the Worker as Cloudflare would, with bindings the test can replace
import worker from "../src/index.js";
export function call(path, { method = "GET", form, body: raw, headers = {}, cookie, cf, envOver = {} } = {}) {
  const h = new Headers(headers);
  if (method !== "GET" && !h.has("Origin")) h.set("Origin", "https://zyperos.com");
  if (cookie) h.set("Cookie", cookie);
  let body = raw;
  if (form) { body = new URLSearchParams(form); h.set("content-type", "application/x-www-form-urlencoded"); }
  const waits = [];
  const ctx = { waitUntil: p => waits.push(p), passThroughOnException() {} };
  const e = { ...env, ORIGIN: "https://zyperos.com", TURNSTILE_SECRET: "t", ...envOver };
  return worker.fetch(new Request("https://zyperos.com" + path, { method, headers: h, body, redirect: "manual", ...(cf ? { cf } : {}) }), e, ctx)
    .then(async r => { await Promise.all(waits); return r; });
}
// The session cookie a response sets, ready for the next call
export const sessionOf = r => { const m = (r.headers.get("set-cookie") || "").match(/zb_s=([^;]+)/); return m ? "zb_s=" + m[1] : null; };
// A stand-in for the send_email binding that keeps what it was asked to send
export function mailbox() { const sent = []; return { sent, send: async m => { sent.push(m); return { messageId: "m" + sent.length }; } }; }

// A signed-in person: [cookie, id]
import { startSession } from "../src/auth/session.js";
export async function signedIn(name = "sami", o = {}) {
  const id = await person(name, o);
  if (o.github) {
    // A GitHub account a year old, as most are, unless the test says how old
    await env.DB.prepare("UPDATE people SET github_created_at = ? WHERE id = ?").bind(Date.now() - (o.githubDays ?? 365) * 86400000, id).run();
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id, login) VALUES ('github', ?, ?, ?)").bind("gh" + id, id, o.github).run();
    await env.DB.prepare("INSERT INTO role_cache (github_id, role, checked_at) VALUES (?, ?, ?)").bind("gh" + id, o.maint ? "maint" : "dev", Date.now()).run();
  }
  const c = await startSession(env, id);
  return ["zb_s=" + c.match(/zb_s=([^;]+)/)[1], id];
}
