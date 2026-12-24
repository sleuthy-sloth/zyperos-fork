// Sign in with an email link: no password. The email carries a link that
// works once for 15 minutes, and a 6-digit code for the browser that is
// still waiting when the link was opened on another device.
import { DISCORD, GITHUB, GOOGLE, APPLE } from "../pages/brands.js";
import { ready } from "./oauth.js";
import { px } from "../pages/pixel.js";
import { html, redirect, cookies, setCookie } from "../http.js";
import { now, identity, createPerson, addIdentity, personById, reservedName } from "../db.js";
import { randomToken, sha256, startSession, currentPerson, safeReturn } from "./session.js";
import { page } from "../pages/layout.js";
import { zyper } from "../pages/zyper.js";
import { tr, lang } from "../i18n.js";
import { letter } from "../letter.js";
import { mailOn, sendMail } from "../mail.js";
import { over } from "../limits.js";

const MINUTES_15 = 15 * 60 * 1000;
const LINKS_EACH = 8, LINKS_A_DAY = 40;
// A place on the internet: an IPv4 address, or the /64 a home has in IPv6
export function netOf(ip) {
  if (!ip.includes(":")) return ip;
  const [a, b] = ip.split("::"), head = a ? a.split(":") : [], tail = b ? b.split(":") : [];
  return (b === undefined ? head : [...head, ...Array(Math.max(0, 8 - head.length - tail.length)).fill("0"), ...tail]).slice(0, 4).join(":");
}
const EMAIL_RE = /^[^@\s]+@[^@\s]+\.[^@\s]+$/;
const FROM = { email: "board@zyperos.com", name: "ZyperOS Board" };
// The six-digit code, each one as likely as the next: 2^32 is no multiple of
// a million, so a draw in its last, partial million is drawn again (as Node's
// crypto.randomInt does); a plain % 1000000 makes codes under 967296 likelier.
const LAST_WHOLE_MILLION = 4294 * 1000000;
function sixDigits() {
  let n;
  do n = crypto.getRandomValues(new Uint32Array(1))[0]; while (n >= LAST_WHOLE_MILLION);
  return String(n % 1000000).padStart(6, "0");
}

async function turnstileOk(env, token, ip) {
  if (!token) return false;
  const f = new FormData();
  f.append("secret", env.TURNSTILE_SECRET);
  f.append("response", token);
  if (ip) f.append("remoteip", ip);
  try {
    const r = await fetch("https://challenges.cloudflare.com/turnstile/v0/siteverify", { method: "POST", body: f });
    return (await r.json()).success === true;
  } catch { return false; }
}

// Every sign-in page is one card, Zyper on top
export const gate = (top, inner = "") => html`<div class="gate"><div class="gatecard"><div class="gatetop">${top}</div>${inner}</div></div>`;

function waiting(email, ret, headers = {}) {
  return page({ title: tr("Check your email"), body: gate(html`${zyper("hop", "", "letter")}<h1>${tr("Check your email")}</h1>
<p class="sub">${tr("We sent a sign-in link to {email}. It works once, for 15 minutes. Keep this page open: it signs you in here when you open the link.", { email: html`<b>${email}</b>` })}</p>`, html`
<div data-wait="${ret}" hidden></div>
<form method="post" action="/board/signin/code" class="stack">
  <input type="hidden" name="email" value="${email}"><input type="hidden" name="return" value="${ret}">
  <label for="code" class="small">${tr("Opened the email on another device? Type its code here.")}</label>
  <input id="code" class="codein" name="code" inputmode="numeric" autocomplete="one-time-code" pattern="[0-9]{6}" maxlength="6" placeholder="000000">
  <button class="btn full" type="submit">${tr("Sign in with the code")}</button>
</form>
<p class="small center">${tr("Wrong address? {link}", { link: html`<a href="${"/board/signin?return=" + encodeURIComponent(ret)}">${tr("Use another email")}</a>` })}</p>`), headers: { "x-board-wait": "1", ...headers } });
}

export async function askLink(req, env) {
  const f = await req.formData();
  const email = String(f.get("email") || "").trim().toLowerCase();
  const ret = safeReturn(String(f.get("return") || ""));
  if (!EMAIL_RE.test(email) || email.length > 254) return signinForm(env, ret, { email, error: tr("That email address does not look right.") });
  if (!(await turnstileOk(env, String(f.get("cf-turnstile-response") || ""), req.headers.get("CF-Connecting-IP"))))
    return signinForm(env, ret, { email, error: tr("The human check did not finish. Send again.") });
  const recent = await env.DB.prepare("SELECT 1 FROM login_links WHERE email = ? AND created_at > ?").bind(email, now() - 60000).first();
  if (recent) return waiting(email, ret);
  // One place asks for a few a day, and all of them for no more than their part
  // of Resend's day (100 emails, the updates' too). Never counted by address,
  // which anyone can type to keep its owner out, and the answer never tells
  // whether an address has an account.
  const from = netOf(req.headers.get("CF-Connecting-IP") || ""), day = 86400000;
  if ((from && await over(env.DB, "link-ip:" + (await sha256(from)).slice(0, 24), LINKS_EACH, day))
    || (env.RESEND_KEY && (await env.DB.prepare("SELECT COUNT(*) AS n FROM login_links WHERE created_at > ?").bind(now() - day).first()).n >= LINKS_A_DAY))
    return signinForm(env, ret, { email, error: tr("The email could not be sent. Try again later, or sign in another way.") });
  const token = randomToken(), nonce = randomToken(16);
  // A new link ends the older ones
  await env.DB.prepare("UPDATE login_links SET used_at = COALESCE(used_at, ?), code_used_at = COALESCE(code_used_at, ?) WHERE email = ? AND (used_at IS NULL OR code_used_at IS NULL)").bind(now(), now(), email).run();
  const code = sixDigits();
  await env.DB.prepare("INSERT INTO login_links (token_hash, code_hash, nonce_hash, email, expires_at, created_at) VALUES (?, ?, ?, ?, ?, ?)")
    .bind(await sha256(token), await sha256(email + ":" + code), await sha256(nonce), email, now() + MINUTES_15, now()).run();
  const link = `${env.ORIGIN}/board/signin/email/${token}?return=${encodeURIComponent(ret)}`;
  const mail = {
    to: email, from: FROM, subject: tr("Sign in to the ZyperOS Board"),
    text: `${tr("Here is your link to sign in to the ZyperOS Board. It works once, for 15 minutes.")}\n\n${link}\n\n` +
      `${tr("Opened this on another device? Type this code on the page that is waiting: {code}", { code })}\n\n${tr("If you did not ask for it, do nothing.")}\n`,
    html: letter({
      code: lang(), origin: env.ORIGIN, art: "new", title: tr("Sign in to the ZyperOS Board"), news: tr("Sign in to the ZyperOS Board"),
      body: tr("Here is your link to sign in to the ZyperOS Board. It works once, for 15 minutes."),
      button: { href: link, label: tr("Sign in") },
      after: tr("Opened this on another device? Type this code on the page that is waiting: {code}", { code: html`<br><b class="text" style="font-size:30px;line-height:44px;letter-spacing:4px">${code}</b>` }),
      foot: tr("If you did not ask for it, do nothing."),
    }),
  };
  try { await sendMail(env, mail); }
  catch (e) {
    console.error("sign-in link not sent:", e.message);
    // Never sent: it must not hold back the next try
    await env.DB.prepare("DELETE FROM login_links WHERE token_hash = ?").bind(await sha256(token)).run();
    return signinForm(env, ret, { email, error: tr("The email could not be sent. Try again later, or sign in another way.") });
  }
  return waiting(email, ret, { "set-cookie": setCookie("zb_e", nonce, { maxAge: 900 }) });
}

const linkError = msg => page({ title: tr("Sign in"), status: 400, body: gate(html`${zyper("tilt")}<h1>${msg}</h1>`, html`
<a class="btn pri full" href="/board/signin">${tr("Ask for a new link")}</a>`) });

// The person for an email: found, or made with a name to confirm
async function signInEmail(env, email, ret) {
  const found = await identity(env.DB, "email", email);
  let id = found && found.person_id, fresh = false;
  // Someone who gave this address another way (GitHub) is the same person
  const same = !id && await env.DB.prepare("SELECT id FROM people WHERE email = ? AND deleted_at IS NULL").bind(email).first();
  if (same) { id = same.id; await addIdentity(env.DB, "email", email, id, null); }
  if (!id) {
    const prefill = email.split("@")[0].replace(/[^A-Za-z0-9_-]/g, "").slice(0, 20) || "player";
    id = await createPerson(env.DB, { name: prefill, email });
    await addIdentity(env.DB, "email", email, id, null);
    fresh = true;
  }
  const cookie = await startSession(env, id);
  return redirect(fresh ? "/board/signin/name?return=" + encodeURIComponent(ret) : ret, { "set-cookie": cookie });
}

// Use a link once: only a row that is still unused and fresh comes back
async function consume(env, tokenHash) {
  return env.DB.prepare("UPDATE login_links SET used_at = ? WHERE token_hash = ? AND used_at IS NULL AND expires_at > ? RETURNING email")
    .bind(now(), tokenHash, now()).first();
}

async function linkRow(env, token) {
  const row = await env.DB.prepare("SELECT * FROM login_links WHERE token_hash = ?").bind(await sha256(token)).first();
  if (!row) return [null, linkError(tr("This link does not work"))];
  if (row.used_at) return [null, linkError(tr("This link was used. Ask for a new one."))];
  if (row.expires_at < now()) return [null, linkError(tr("This link is too old. Ask for a new one."))];
  return [row, null];
}

// Opened in the browser that asked for it: in at once. Anywhere else (another
// browser, or a mail scanner that opens links), a button first, so a look
// never uses the link and nobody is signed in to an account they did not ask for.
export async function openLink(req, env, token, url) {
  const [row, err] = await linkRow(env, token);
  if (err) return err;
  const ret = safeReturn(url.searchParams.get("return") || "");
  const nonce = cookies(req).zb_e;
  if (nonce && row.nonce_hash && row.nonce_hash === await sha256(nonce)) {
    const used = await consume(env, row.token_hash);
    return used ? signInEmail(env, used.email, ret) : linkError(tr("This link was used. Ask for a new one."));
  }
  return page({ title: tr("Sign in"), body: gate(html`${zyper()}<h1>${tr("Sign in as {email}?", { email: row.email })}</h1>`, html`
<form method="post" action="${"/board/signin/email/" + token}" class="stack"><input type="hidden" name="return" value="${ret}">
<button class="btn pri full" type="submit">${tr("Sign in")}</button></form>`) });
}

export async function confirmLink(req, env, token) {
  const [row, err] = await linkRow(env, token);
  if (err) return err;
  const f = await req.formData();
  const used = await consume(env, row.token_hash);
  return used ? signInEmail(env, used.email, safeReturn(String(f.get("return") || ""))) : linkError(tr("This link was used. Ask for a new one."));
}

export async function useCode(req, env) {
  const f = await req.formData();
  const email = String(f.get("email") || "").trim().toLowerCase();
  const code = String(f.get("code") || "").replace(/\D/g, "");
  const ret = safeReturn(String(f.get("return") || ""));
  // At most 10 tries a day for an address, across all its links
  const day = await env.DB.prepare("SELECT COALESCE(SUM(attempts), 0) AS n FROM login_links WHERE email = ? AND created_at > ?").bind(email, now() - 86400000).first();
  if (day.n >= 10) return linkError(tr("That code does not work"));
  // The code works once on its own: a link used on a phone leaves it for the waiting browser
  const row = await env.DB.prepare("SELECT token_hash FROM login_links WHERE email = ? AND code_used_at IS NULL AND expires_at > ? ORDER BY created_at DESC LIMIT 1")
    .bind(email, now()).first();
  if (!row) return linkError(tr("That code does not work"));
  // Count the try first, in one statement, so parallel tries cannot pass the limit
  const counted = await env.DB.prepare("UPDATE login_links SET attempts = attempts + 1 WHERE token_hash = ? AND attempts < 5 AND code_used_at IS NULL RETURNING attempts")
    .bind(row.token_hash).first();
  if (!counted) return linkError(tr("That code does not work"));
  const used = await env.DB.prepare("UPDATE login_links SET code_used_at = ? WHERE token_hash = ? AND code_used_at IS NULL AND expires_at > ? AND code_hash = ? RETURNING email")
    .bind(now(), row.token_hash, now(), await sha256(email + ":" + code)).first();
  if (!used) return linkError(tr("That code does not work"));
  return signInEmail(env, used.email, ret);
}

// The name a new person has until they pick one (Apple gives no name): the
// name page shows an empty box for it
export const NEW_NAME = "New member";

export async function namePage(req, env, url) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin");
  const ret = safeReturn(url.searchParams.get("return") || "");
  return page({ title: tr("Your name"), body: gate(html`${zyper("hop")}<h1>${tr("Your name on the board")}</h1>
<p class="sub">${tr("People see this name. Your email stays hidden.")}</p>`, html`
<form method="post" action="/board/signin/name" class="stack">
  <input type="hidden" name="return" value="${ret}">
  <label for="name" class="small">${tr("Name")}</label><input id="name" name="name" value="${p.name === NEW_NAME ? "" : p.name}" placeholder="${tr("Your name or nickname")}" maxlength="32" required autofocus>
  <button class="btn pri full" type="submit">${tr("Done")}</button>
</form>`) });
}

export async function saveName(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin");
  const f = await req.formData();
  const name = [...String(f.get("name") || "").replace(/\s+/g, " ").trim()].slice(0, 32).join("");
  if (name && !reservedName(name)) await env.DB.prepare("UPDATE people SET name = ? WHERE id = ?").bind(name, p.id).run();
  return redirect(safeReturn(String(f.get("return") || "")));
}

// Why the person is asked to sign in, from where they were going
function reason(ret) {
  const m = ret.match(/^\/board\/new(?:\?kind=(bug|idea))?/);
  if (m) return m[1] === "idea" ? tr("Sign in to send your idea. What you typed is kept.") : m[1] === "bug" ? tr("Sign in to send your bug. What you typed is kept.") : tr("Sign in to send your post. What you typed is kept.");
  if (/^\/board\/\d+/.test(ret)) return tr("Sign in to vote, follow or comment.");
  return "";
}

// Signing in by email is offered when the Board can send one (src/mail.js)
export const emailOn = mailOn;
const SSO = { discord: [DISCORD, "Discord"], github: [GITHUB, "GitHub"], google: [GOOGLE, "Google"], apple: [APPLE, "Apple"] };

export async function signinPage(req, env, url) {
  return signinForm(env, safeReturn(url.searchParams.get("return") || ""));
}

function signinForm(env, ret, { email = "", error = "" } = {}) {
  const q = "?return=" + encodeURIComponent(ret);
  const why = reason(ret);
  return page({ title: tr("Sign in"), status: error ? 400 : 200, body: html`${gate(html`${zyper(error ? "tilt" : "")}<h1>${tr("Sign in")}</h1>
<p class="lead">${why || tr("Vote, post and follow what you care about.")}</p>`, html`
${ready(env).map(w => html`<a class="${`sso ${w}`}" href="${`/board/signin/${w}` + q}">${SSO[w][0]}<span>${tr("Continue with {name}", { name: SSO[w][1] })}</span>${w === "github" ? html`<em>${tr("Developers")}</em>` : ""}</a>`)}
${emailOn(env) ? html`<p class="or"><span>${tr("or with your email")}</span></p>
<form method="post" action="/board/signin/email" class="stack" data-human="${env.TURNSTILE_SITE_KEY || ""}">
  <input type="hidden" name="return" value="${ret}"><input type="hidden" name="cf-turnstile-response" value="">
  <label for="email" class="sr">${tr("Your email")}</label>
  <div class="mailin">${px("mail")}<input id="email" name="email" type="email" autocomplete="email" required placeholder="you@example.com" value="${email}"></div>
  ${error ? html`<p class="err" role="alert">${error}</p>` : ""}
  <button class="btn full" type="submit">${tr("Email me a sign-in link")}</button>
</form>` : ""}
<ul class="gatefacts"><li>${px("check")}${tr("No password")}</li><li>${px("check")}${tr("Your email stays hidden")}</li></ul>
<p class="small center gatelink"><a href="/board/privacy">${tr("What we keep, and why")}</a></p>`)}
<dialog class="human" aria-labelledby="human-t"><div class="humancard">${zyper("", "small")}<h2 id="human-t">${tr("One quick check")}</h2>
<p class="small">${tr("Cloudflare checks that a person asks for this email, not a program.")}</p>
<div class="human-box"></div><p class="err" data-human-err hidden>${tr("The check did not work. Close this and send again.")}</p>
<button type="button" class="btn quiet full" data-human-close>${tr("Cancel")}</button></div></dialog>
<script src="https://challenges.cloudflare.com/turnstile/v0/api.js?render=explicit" async defer></script>` });
}
