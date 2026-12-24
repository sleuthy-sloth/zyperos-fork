// Tips: Stripe takes the payment on its own page (site/tip/ links to it), and
// this keeps the thank-you: a name for the site's list and a role on Discord.
//
// Whose tip it is: before Stripe opens, start() puts a random secret in the
// payer's browser, in a cookie no script can read, and the payment carries
// only the secret's SHA-256 (client_reference_id). The thank-you page asks
// for the cookie, so its address says nothing and a copied one opens nothing.
//
// Nothing shows by itself: the person asks for it, then the repository's
// owner says yes. A tip works with none of this: no cookie, no page.
import { html, json, redirect, cookies, setCookie } from "./http.js";
import { now } from "./db.js";
import { randomToken, sha256, currentPerson } from "./auth/session.js";
import { gate } from "./auth/email.js";
import { page, notFound } from "./pages/layout.js";
import { zyper, zyperSide } from "./pages/zyper.js";
import { cash, major, tipsBody } from "./pages/tips.js";
import { zone } from "./zone.js";
import { giveTreat, makeTreat, treatRole } from "./discord.js";
import { tr } from "./i18n.js";

// The page a payer sees has an address of its own. The role's stays under
// /board: it needs the Board's sign-in, whose cookie goes only there. The
// tip's cookie goes to both, so its path is the whole site.
export const THANKS = "/tips/thanks";
const COOKIE = "zb_tip", ROLE = "/board/tips/role";
// Nothing left to do: the browser forgets the secret, so the next person at it sees nothing
const DONE = setCookie(COOKIE, "", { maxAge: 0, path: "/" });
// Beside the secret, a cookie that says only "ask": a script can read it, so
// the site's pages (site/header.js) ask the Board about a tip in a browser that
// opened Stripe, and in no other. It goes with the answer, or when the note is closed
const asks = maxAge => `zb_tip_ask=${maxAge ? 1 : ""}; Path=/; Secure; SameSite=Lax; Max-Age=${maxAge}`;
const forget = (res, secret) => { res.headers.append("set-cookie", asks(0)); if (secret) res.headers.append("set-cookie", DONE); return res; };
const SECRET = /^[\w-]{43}$/;
const DAY = 86400000;
const OPEN_FOR = 2 * DAY;          // how long the thank-you page can be answered
export const SHOW_FROM = 4;        // fewer tips to show than this: no list
const COUNT_FROM = 10;             // fewer tips in all than this: the site says no number
const PROJECT = "zyperos-tip";     // the Payment Links' metadata; the Stripe account sells other things too
const NAME_MAX = 24, WORDS_MAX = 80;

// Never kept by a browser or a proxy, never framed, never in a search
const PRIVATE = { "cache-control": "no-store", "referrer-policy": "same-origin", "x-robots-tag": "noindex, nofollow", "content-security-policy": "frame-ancestors 'none'" };

// The tip page, as Stripe is about to open: the secret stays in the cookie,
// its fingerprint goes along with the payment. The same secret for a browser
// that has one: a tip paid in a tab opened earlier stays its own
export async function start(req) {
  const has = cookies(req)[COOKIE], token = SECRET.test(has || "") ? has : randomToken();
  const res = json({ ref: await sha256(token) }, 200, { ...PRIVATE, "set-cookie": setCookie(COOKIE, token, { maxAge: OPEN_FOR / 1000, path: "/" }) });
  res.headers.append("set-cookie", asks(OPEN_FOR / 1000));
  return res;
}

// For the site's note: does this browser hold a paid tip with no answer? Not
// yet paid keeps the cookie, so the next page asks again
export async function waitingForAnswer(req, env) {
  const { held, tip } = await mine(req, env), ask = !!tip && !tip.answered_at;
  const res = json({ ask }, 200, PRIVATE);
  return !held || (tip && !ask) ? forget(res) : res;
}

// --- Stripe's webhook ---

async function signed(req, env, body) {
  if (!env.STRIPE_WEBHOOK_SECRET) return false;
  const parts = (req.headers.get("Stripe-Signature") || "").split(",").map(p => p.trim().split("="));
  const t = (parts.find(([k]) => k === "t") || [])[1];
  if (!/^\d+$/.test(t || "") || Math.abs(now() / 1000 - Number(t)) > 300) return false;
  const k = await crypto.subtle.importKey("raw", new TextEncoder().encode(env.STRIPE_WEBHOOK_SECRET), { name: "HMAC", hash: "SHA-256" }, false, ["verify"]);
  const data = new TextEncoder().encode(`${t}.${body}`);
  for (const [name, v] of parts) {
    if (name !== "v1" || !/^[0-9a-f]{64}$/.test(v || "")) continue;
    if (await crypto.subtle.verify("HMAC", k, Uint8Array.from(v.match(/../g), h => parseInt(h, 16)), data)) return true;
  }
  return false;
}

const text = v => typeof v === "string" && v ? v : null;
export async function hook(req, env) {
  const body = await req.text();
  if (!(await signed(req, env, body))) return json({ error: "signature" }, 401);
  let e;
  try { e = JSON.parse(body); } catch { return json({ error: "body" }, 400); }
  const o = e && e.data && e.data.object;
  if (!o) return json({ ok: true });
  if (e.type === "checkout.session.completed" || e.type === "checkout.session.async_payment_succeeded") {
    // Pix can finish after the page does: only a paid one counts
    if (!o.metadata || o.metadata.project !== PROJECT || o.payment_status !== "paid" || !(o.amount_total > 0)) return json({ ok: true });
    const ref = /^[0-9a-f]{64}$/.test(o.client_reference_id || "") ? o.client_reference_id : null;
    // Stripe sends an event again when it is not sure: one row for a session
    await env.DB.prepare("INSERT OR IGNORE INTO tips (session_id, payment_id, customer_id, subscription_id, ref, amount, currency, monthly, paid_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)")
      .bind(String(o.id), text(o.payment_intent), o.mode === "subscription" ? text(o.customer) : null, o.mode === "subscription" ? text(o.subscription) : null, ref, o.amount_total, String(o.currency).toLowerCase(), o.mode === "subscription" ? 1 : 0, now()).run();
    await listChanged(env); // the count
  } else if (e.type === "invoice.paid") {
    await laterMonth(env, o);
  } else if ((e.type === "charge.refunded" && o.refunded === true) || e.type === "charge.dispute.created") {
    await refunded(env, o);
    await listChanged(env);
  }
  return json({ ok: true });
}

// A monthly tip's payments after the first, which its checkout told of. A
// subscription that is no tip here is another thing the account sells
async function laterMonth(env, o) {
  if (o.billing_reason === "subscription_create" || !(o.amount_paid > 0)) return;
  const of = o.parent && o.parent.subscription_details, sub = text(of ? of.subscription : o.subscription);
  const tip = await env.DB.prepare("SELECT id FROM tips WHERE monthly = 1 AND (subscription_id = ? OR (subscription_id IS NULL AND customer_id = ?)) ORDER BY id DESC LIMIT 1").bind(sub, text(o.customer)).first();
  if (tip) await env.DB.prepare("INSERT OR IGNORE INTO tip_months (invoice_id, tip_id, payment_id, amount, currency, paid_at) VALUES (?, ?, ?, ?, ?, ?)")
    .bind(String(o.id), tip.id, text(o.payment_intent), o.amount_paid, String(o.currency).toLowerCase(), now()).run();
}

// The one payment that went back. A monthly tip's checkout and invoices do not
// name their payment (Stripe's API since 2025), so it is known by its customer,
// its amount and when it was made: the month nearest to the charge, and none
// when half a month lies between them (that one was never kept). A dispute
// names no customer: such a monthly one is hidden by hand
async function refunded(env, o) {
  const at = now(), pay = text(o.payment_intent);
  const [a, b] = await env.DB.batch(["tips", "tip_months"].map(t => env.DB.prepare(`UPDATE ${t} SET refunded_at = COALESCE(refunded_at, ?) WHERE payment_id = ?`).bind(at, pay)));
  if (a.meta.changes || b.meta.changes || !text(o.customer) || o.object === "dispute") return;
  const one = await env.DB.prepare(`SELECT * FROM (SELECT id, NULL AS invoice_id, paid_at FROM tips WHERE monthly = 1 AND customer_id = ?1 AND payment_id IS NULL AND amount = ?2 AND currency = ?3
    UNION ALL SELECT t.id, m.invoice_id, m.paid_at FROM tip_months m JOIN tips t ON t.id = m.tip_id WHERE t.customer_id = ?1 AND m.payment_id IS NULL AND m.amount = ?2 AND m.currency = ?3)
    WHERE ABS(paid_at - ?4) < ?5 ORDER BY ABS(paid_at - ?4) LIMIT 1`).bind(o.customer, Number(o.amount) || 0, String(o.currency).toLowerCase(), (Number(o.created) || 0) * 1000, 14 * DAY).first();
  if (!one) return;
  await (one.invoice_id ? env.DB.prepare("UPDATE tip_months SET refunded_at = COALESCE(refunded_at, ?) WHERE invoice_id = ?").bind(at, one.invoice_id)
    : env.DB.prepare("UPDATE tips SET refunded_at = COALESCE(refunded_at, ?) WHERE id = ?").bind(at, one.id)).run();
}

// --- The site's list ---

// The names first, the newest ten, then the three newest anonymous ones; and
// how many tips there are in all, private ones too
const listed = async env => {
  const some = (anonymous, n) => env.DB.prepare("SELECT amount, currency, monthly, paid_at, day_known, name, words, anonymous FROM tips WHERE state = 'shown' AND refunded_at IS NULL AND anonymous = ? ORDER BY paid_at DESC, id DESC LIMIT ?").bind(anonymous, n);
  const [names, others, all] = await env.DB.batch([some(0, 10), some(1, 3), env.DB.prepare("SELECT COUNT(*) AS n FROM tips WHERE refunded_at IS NULL")]);
  return { rows: [...names.results, ...others.results], count: all.results[0].n };
};

// Its days are UTC's, for everybody: it is one list for all. The day is all it
// says of when: that is what a person agreed to show, and a time beside the
// amount could point to who paid.
// Kept at Cloudflare for a minute, and a minute in a browser, so a crowd reads
// the database once a minute; a change here drops the copy nearest to it, the
// others end by themselves
const LATEST = env => new Request(`${env.ORIGIN || "https://zyperos.com"}/board/tips/latest.json`);
const keeps = env => Number(env.PAGE_CACHE_SECONDS) > 0;
export const listChanged = async env => { if (keeps(env)) await caches.default.delete(LATEST(env)); };

export async function latest(env) {
  const kept = keeps(env) && await caches.default.match(LATEST(env));
  if (kept) return new Response(kept.body, { headers: { "content-type": kept.headers.get("content-type"), "cache-control": "public, max-age=60", "x-board-cache": "hit" } });
  const { rows, count } = await listed(env);
  const tips = rows.length < SHOW_FROM ? [] : rows.map(r => ({ name: r.name, anonymous: !!r.anonymous, words: r.words || "", amount: major(r.amount, r.currency), currency: r.currency.toUpperCase(), monthly: !!r.monthly,
    day: r.day_known ? new Date(r.paid_at).toISOString().slice(0, 10) : null }));
  const res = json({ tips, count: count < COUNT_FROM ? null : count }, 200, { "cache-control": "public, max-age=60" });
  if (keeps(env)) await caches.default.put(LATEST(env), res.clone());
  return res;
}

// --- The thank-you page ---

const money = r => cash(r.amount, r.currency);
// Letters as typed, without line breaks, controls or marks that turn text around
const clean = (v, max) => [...String(v || "").replace(/[\p{Cc}\p{Cf}\p{Zl}\p{Zp}]+/gu, " ").replace(/\s+/g, " ").trim()].slice(0, max).join("");
const card = (title, top, rest = "", status = 200, headers = {}) => page({ title, status, headers: { ...PRIVATE, ...headers }, body: gate(top, rest), board: false });

// This browser's own tip: the cookie's secret, never anything in the address
async function mine(req, env) {
  const token = cookies(req)[COOKIE];
  if (!SECRET.test(token || "")) return { held: false, tip: null };
  const tip = await env.DB.prepare("SELECT * FROM tips WHERE ref = ? AND paid_at > ? AND refunded_at IS NULL ORDER BY answered_at IS NOT NULL, id DESC LIMIT 1").bind(await sha256(token), now() - OPEN_FOR).first();
  return { held: true, tip };
}

const plainThanks = () => card(tr("Thank you"), html`${zyper()}<h1>${tr("Thank you")}</h1><p class="sub">${tr("If you left a tip, it arrived safely with Stripe. The page for your name and your Discord role opens only in the browser that paid.")}</p>`,
  html`<a class="btn full" href="https://zyperos.com/tip/">${tr("Back to ZyperOS")}</a>`);

export async function thanksPage(req, env, url) {
  const { held, tip } = await mine(req, env);
  if (!held) return plainThanks();
  if (!tip) {
    // Stripe's message is often a second behind the person
    const n = Math.min(Number(url.searchParams.get("n")) || 0, 9);
    if (n >= 8) return plainThanks();
    return card(tr("Thank you"), html`${zyper()}<h1>${tr("One moment")}</h1><p class="sub">${tr("Your tip is on its way from Stripe.")}</p>`, "", 200, { refresh: `2; url=${THANKS}?n=${n + 1}` });
  }
  if (tip.answered_at) return answeredPage(tip);
  // Once: the form opened in the browser that paid (the owner's page counts them)
  if (tip.seen_at === null) await env.DB.prepare("UPDATE tips SET seen_at = ? WHERE id = ? AND seen_at IS NULL").bind(now(), tip.id).run();
  return formPage(tip, { offer: await treatRole(env) });
}

// How a tip shows on the tip page: one of three, and none is picked before.
// ask: the form comes back with a word on what is missing ("pick", "name"), or
// ("lose") because a typed name would go nowhere with the answer picked: the
// same answer sent again is meant (sure). The name's fields show with their own
// answer, by board.css alone. The role is offered once it is made (the owner's page)
const HOW = new Set(["name", "anonymous", "private"]);
const formPage = (tip, f = {}) => {
  const how = (id, value, label, hint, more = "") => html`<li><input type="radio" id="${id}" name="how" value="${value}" required${f.how === value ? " checked" : ""}><div><label for="${id}">${label}</label><p class="small">${hint}</p>${more}</div></li>`;
  const err = f.ask === "pick" ? tr("Choose one of the three.") : f.ask === "name" ? tr("Write a name, or choose Anonymous.")
    : f.ask === "lose" ? tr("You wrote \"{text}\". With this choice it does not show, and we do not keep it. If that is right, send again.", { text: f.name || f.words }) : "";
  return card(tr("Thank you"), html`${zyperSide("fly")}<h1>${tr("Thank you. Really.")}</h1><p class="sub">${tr("Your tip of {amount} arrived.", { amount: money(tip) })}</p>`, html`<form class="tipform" method="post" action="${THANKS}">
${err ? html`<p class="err" role="alert">${err}</p>` : ""}${f.ask === "lose" ? html`<input type="hidden" name="sure" value="${f.how}">` : ""}
<fieldset class="tiphow"><legend>${tr("How should it show on the tip page?")}</legend><ul>
${how("hn", "name", tr("Show my name"), tr("With {amount} and your words, after a quick check.", { amount: money(tip) }), html`<div class="tipname"><div class="field"><label for="tn">${tr("Your name or nickname")}</label><input id="tn" name="name" maxlength="${NAME_MAX}" autocomplete="off" value="${f.name || ""}"></div>
<div class="field"><label for="tw">${tr("A few words")} <span class="opt">${tr("Optional")}</span></label><input id="tw" name="words" maxlength="${WORDS_MAX}" autocomplete="off" value="${f.words || ""}"></div></div>`)}
${how("ha", "anonymous", tr("Show as Anonymous"), tr("Only {amount} and the day.", { amount: money(tip) }))}
${how("hp", "private", tr("Keep it private"), tr("It only adds one to the number of tips."))}</ul></fieldset>
${f.offer ? html`<ul class="checks tipchecks"><li><input type="checkbox" id="tr" name="role" value="1"${f.role ? " checked" : ""}><label for="tr">${tr("Give me the Treat Giver role on Discord")}</label></li></ul>` : ""}
<button class="btn pri full">${tr("Send")}</button></form>`);
};

// Sent once: the update asks that nobody answered before. An anonymous tip has
// no text to check, so it shows at once; a named one waits for the owner
export async function sendThanks(req, env) {
  const { tip } = await mine(req, env);
  if (!tip) return redirect(THANKS);
  const f = await req.formData().catch(() => null);
  if (!f) return redirect(THANKS);
  const how = HOW.has(f.get("how")) ? f.get("how") : null, role = f.get("role") === "1";
  const name = clean(f.get("name"), NAME_MAX), words = clean(f.get("words"), WORDS_MAX), named = how === "name";
  const ask = !how ? "pick" : named ? (name ? null : "name") : (name || words) && f.get("sure") !== how ? "lose" : null;
  if (ask && !tip.answered_at) return formPage(tip, { ask, how, name, words, role, offer: await treatRole(env) });
  if (!ask) {
    await env.DB.prepare("UPDATE tips SET answered_at = ?, name = ?, words = ?, state = ?, anonymous = ?, want_role = ? WHERE id = ? AND answered_at IS NULL")
      .bind(now(), named ? name : null, named ? words || null : null, named ? "asked" : how === "anonymous" ? "shown" : "private", how === "anonymous" ? 1 : 0, role ? 1 : 0, tip.id).run();
    if (how === "anonymous") await listChanged(env);
  }
  return redirect(role ? ROLE : THANKS);
}

const answeredPage = tip => {
  const role = tip.want_role && !tip.granted_at;
  return forget(card(tr("Thank you"), html`${zyperSide("stand")}<h1>${tr("Got it. Thank you!")}</h1><p class="sub">${tip.state === "private" ? tr("Your tip stays private.") : tip.anonymous ? tr("Your tip shows on the page as Anonymous.") : tr("Your tip shows on the page after a quick check.")}</p>`,
    html`${role ? html`<a class="btn pri full" href="${ROLE}">${tr("Get the Discord role")}</a>` : ""}<a class="btn full" href="https://zyperos.com/tip/">${tr("Back to ZyperOS")}</a>`), !role);
};

// The role goes to one Discord account for each payment, from the browser that paid
export async function rolePage(req, env) {
  const { tip } = await mine(req, env);
  if (!tip || !tip.want_role) return redirect(THANKS);
  const p = await currentPerson(req, env);
  if (p && p.blocked) return plainThanks();
  const did = p && await env.DB.prepare("SELECT 1 FROM identities WHERE person_id = ? AND provider = 'discord'").bind(p.id).first();
  if (!did) return redirect(`/board/signin/discord?return=${encodeURIComponent(ROLE)}${p ? "&link=1" : ""}`);
  // Taken before Discord is asked, so two accounts at once get one role
  if (!tip.person_id && await env.DB.prepare("UPDATE tips SET person_id = ? WHERE id = ? AND person_id IS NULL RETURNING id").bind(p.id, tip.id).first()) tip.person_id = p.id;
  if (tip.person_id !== p.id) return redirect(THANKS);
  const got = tip.granted_at ? "given" : await giveTreat(env, p.id);
  if (got === "given") {
    await env.DB.prepare("UPDATE tips SET granted_at = COALESCE(granted_at, ?) WHERE id = ?").bind(now(), tip.id).run();
    return card(tr("Thank you"), html`${zyperSide("fly")}<h1>${tr("You are a Treat Giver")}</h1><p class="sub">${tr("The role is beside your name on Discord now. Thank you!")}</p>`, html`<a class="btn full" href="https://zyperos.com/tip/">${tr("Back to ZyperOS")}</a>`, 200, { "set-cookie": DONE });
  }
  // Given back only when Discord says this account is not in the server, so
  // another one can take it. No answer keeps it: the role may be there already
  if (got === "absent") await env.DB.prepare("UPDATE tips SET person_id = NULL WHERE id = ? AND person_id = ? AND granted_at IS NULL").bind(tip.id, p.id).run();
  else return card(tr("Thank you"), html`${zyper()}<h1>${tr("Discord did not answer")}</h1><p class="sub">${tr("Your role is waiting for you. Try again in a moment.")}</p>`, html`<a class="btn pri full" href="${ROLE}">${tr("Try again")}</a>`);
  return card(tr("Thank you"), html`${zyper()}<h1>${tr("Join our Discord first")}</h1><p class="sub">${tr("Zyper could not find you on our Discord. Join it, then try again.")}</p>`,
    html`<a class="btn pri full" href="https://discord.gg/Ust8sE22Tm" target="_blank" rel="noopener">${tr("Join our Discord")}</a><a class="btn full" href="${ROLE}">${tr("Try again")}</a>`);
}

// --- The owner's page: nobody else sees who tipped, other maintainers included ---

export const isOwner = (p, env) => !!(p && p.roles.has("maint") && p.github && p.github.toLowerCase() === (env.REPO || "tarikbc/ZyperOS").split("/")[0].toLowerCase());
export const tipsWaiting = async env => (await env.DB.prepare("SELECT COUNT(*) AS n FROM tips WHERE state = 'asked' AND refunded_at IS NULL").first()).n;

// Every tip and every later month, read once: each number of the page is made
// from them (src/pages/tips.js). A private tip is here and nowhere else
export async function ownerPage(req, env, url) {
  const p = await currentPerson(req, env);
  if (!isOwner(p, env)) return notFound();
  const [tips, months] = await env.DB.batch([
    env.DB.prepare("SELECT id, amount, currency, monthly, paid_at, day_known, state, anonymous, name, words, answered_at, seen_at, refunded_at, session_id IS NOT NULL AS stripe, ref IS NULL AS no_ref FROM tips"),
    env.DB.prepare("SELECT tip_id, amount, currency, paid_at, refunded_at FROM tip_months")]);
  return page({ title: "Tips", person: p, crumb: "Tips", wide: true, headers: PRIVATE, body: tipsBody(tips.results, months.results, {
    now: now(), zone: zone(), by: url.searchParams.get("by"), all: url.searchParams.get("all") === "1",
    setup: { stripe: !!env.STRIPE_WEBHOOK_SECRET, role: !!(await treatRole(env)), nameMax: NAME_MAX, wordsMax: WORDS_MAX } }) });
}

export async function ownerAnswer(req, env, id) {
  if (!isOwner(await currentPerson(req, env), env)) return notFound();
  const to = String((await req.formData()).get("to"));
  // A private tip stays private: only one whose person asked can move
  if (["shown", "hidden"].includes(to)) await env.DB.prepare("UPDATE tips SET state = ? WHERE id = ? AND state != 'private'").bind(to, id).run();
  await listChanged(env);
  return redirect("/board/inbox/tips");
}

export async function ownerRole(req, env) {
  if (!isOwner(await currentPerson(req, env), env)) return notFound();
  await makeTreat(env);
  return redirect("/board/inbox/tips");
}

export async function ownerAdd(req, env) {
  if (!isOwner(await currentPerson(req, env), env)) return notFound();
  const f = await req.formData(), name = clean(f.get("name"), NAME_MAX), amount = Math.round(Number(f.get("amount")) * 100), cur = String(f.get("currency")).toLowerCase(), day = String(f.get("day") || "");
  if (f.get("agreed") !== "1" || !name || !(amount > 0) || !["usd", "eur", "brl"].includes(cur)) return redirect("/board/inbox/tips");
  // Noon in UTC is on that day from the Americas to Japan, and in the site's list
  const at = /^\d{4}-\d\d-\d\d$/.test(day) ? Date.parse(day + "T12:00:00Z") : NaN;
  await env.DB.prepare("INSERT INTO tips (amount, currency, paid_at, day_known, answered_at, name, words, state) VALUES (?, ?, ?, ?, ?, ?, ?, 'shown')")
    .bind(amount, cur, at || Date.UTC(2026, 10, 1), at ? 1 : 0, now(), name, clean(f.get("words"), WORDS_MAX) || null).run();
  await listChanged(env);
  return redirect("/board/inbox/tips");
}
