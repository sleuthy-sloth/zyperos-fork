// What the Board keeps, and how to delete your account.
import { revokeAllGrants } from "../oauth/consent.js";
import { syncRole } from "../discord.js";
import { html, redirect, setCookie } from "../http.js";
import { now } from "../db.js";
import { currentPerson } from "../auth/session.js";
import { page } from "./layout.js";
import { tr } from "../i18n.js";
import { listChanged } from "../tips.js";

export function privacyPage() {
  return page({ title: tr("Privacy"), body: html`<h1>${tr("Privacy")}</h1>
<p class="sub">${tr("The board keeps only what it needs to work, and there is no tracking: no ads and no analytics. The email sign-in uses Cloudflare Turnstile to keep bots out.")}</p>
<h2>${tr("What it keeps")}</h2>
<ul class="list">
<li>${tr("Your name on the board, which everyone sees.")}</li>
<li>${tr("How you sign in: your Discord, GitHub, Google or Apple account id, and the email address Google or GitHub gives (Apple gives none). Nobody else sees these.")}</li>
<li>${tr("Your email address, to send you a sign-in link and, if you want them, messages about what you follow.")} ${tr("Resend sends those messages.")}</li>
<li>${tr("What you post: requests, comments, pictures, votes and follows. Cloudflare Workers AI reads the text of requests and comments to find similar ones and to show text in other languages in English; your words as written stay beside the English.")} ${tr("Claude (Anthropic's API) reads a new request's title, text and fields once, as ZyperBot, for a first review; never your logs, pictures, videos or account.")}</li>
<li>${tr("Your test reports and their logs, and the bones you earn.")}</li>
<li>${tr("When your Discord and GitHub accounts were made, and when you joined our Discord, so new accounts wait before their votes count.")}</li>
<li>${tr("If you leave a tip: the amount, the day, Stripe's number for the payment, and when your browser first opened the thank-you page. Stripe keeps the payment itself; your email and card never reach us.")} ${tr("Your name and words only if you choose to show them. As Anonymous, only the amount and the day show. A private tip shows nowhere: it only counts in the number of tips.")}</li>
<li>${tr("Two cookies for two days when you go to pay a tip: one opens your thank-you page, the other lets the site remind you of it.")}</li>
<li>${tr("A cookie that keeps you signed in for 90 days.")}</li>
<li>${tr("When you are signed in, a cookie with the name of your browser's time zone, for example Europe/Rome, so the days on a page are yours. It is not kept with your account.")}</li>
</ul>
<p>${tr("On zyperos.com, a video loads from YouTube only when you press it. YouTube then sees your visit.")}</p>
<h2>${tr("Messages")}</h2>
<p>${tr("You get a message when something you follow moves. Turn them off on {page}.", { page: html`<a href="/board/me">${tr("your page")}</a>` })}</p>
<h2>${tr("Deleting your account")}</h2>
<p>${tr("On {page}, Delete my account removes your email and your sign-ins. Your requests, comments and their history stay, under \"deleted user\", so the work they started stays readable. Your votes and bones go, and Zyper takes back your roles on Discord.", { page: html`<a href="/board/me">${tr("your page")}</a>` })}</p>` });
}

export async function deletePage(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=%2Fboard%2Fme");
  return page({ title: tr("Delete your account"), person: p, body: html`<a class="back" href="/board/me">‹ ${tr("Your page")}</a><h1>${tr("Delete your account?")}</h1>
<p class="sub">${tr("Your email and your sign-ins go. Your requests and comments stay, under \"deleted user\". This cannot be undone.")}</p>
<form method="post" action="/board/me/delete"><button class="btn warn full">${tr("Delete my account")}</button></form>` });
}

export async function deleteAccount(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board");
  // A block stays with the accounts it was given to
  if (p.blocked) return page({ title: tr("Delete your account"), status: 403, body: html`<h1>${tr("This account is blocked")}</h1><p class="sub">${tr("A blocked account cannot be deleted here.")}</p>` });
  const db = env.DB;
  // Zyper takes the Discord roles back while it still knows the account
  await db.prepare("UPDATE people SET rank_role = NULL, deleted_at = ? WHERE id = ?").bind(now(), p.id).run();
  await syncRole(env, null, p.id);
  await db.batch([
    db.prepare("DELETE FROM login_links WHERE email = ?").bind(p.email || ""),
    // A new sign-in later is a new person: these must not count twice
    db.prepare("DELETE FROM votes WHERE person_id = ?").bind(p.id),
    db.prepare("UPDATE bones SET status = 'revoked', reason = 'Account deleted' WHERE person_id = ?").bind(p.id),
    // A tip's name and words go too; the amount stays, with nobody's name
    db.prepare("UPDATE tips SET name = NULL, words = NULL, state = 'private', person_id = NULL WHERE person_id = ?").bind(p.id),
    db.prepare("DELETE FROM identities WHERE person_id = ?").bind(p.id),
    db.prepare("DELETE FROM sessions WHERE person_id = ?").bind(p.id),
    // Their machines stop reporting to the Control Room (src/machines.js)
    db.prepare("DELETE FROM machines WHERE person_id = ?").bind(p.id),
    // What their tools asked them, with the words of others in it
    db.prepare("DELETE FROM decision_steps WHERE person_id = ?").bind(p.id),
    db.prepare("DELETE FROM decisions WHERE person_id = ?").bind(p.id),
    db.prepare("DELETE FROM pull_holds WHERE person_id = ?").bind(p.id),
    db.prepare("DELETE FROM updates WHERE person_id = ?").bind(p.id),
    db.prepare("DELETE FROM follows WHERE person_id = ?").bind(p.id),
    db.prepare("DELETE FROM claim_people WHERE person_id = ?").bind(p.id),
    db.prepare("UPDATE events SET text = REPLACE(text, ?, 'deleted user') WHERE person_id = ?").bind(p.name, p.id),
    db.prepare(`UPDATE people SET name = 'deleted user', email = NULL, discord_created_at = NULL, github_created_at = NULL, discord_joined_at = NULL,
      seasoned_at = NULL, rank_role = NULL, deleted_at = ? WHERE id = ?`).bind(now(), p.id),
  ]);
  // Their name leaves the site's list of tips now, not when its copy ends
  await listChanged(env);
  // Tools last: storage trouble here must not leave a half-deleted account
  try { await revokeAllGrants(env, p.id); } catch {}
  return redirect("/board", { "set-cookie": setCookie("zb_s", "", { maxAge: 0 }) });
}
