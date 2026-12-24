// The ZyperOS Board, a Cloudflare Worker at https://zyperos.com/board.
//
// It draws every page on the server and keeps everything in one D1
// database (migrations/). GitHub's webhook moves a request's status when its
// PR merges and when a release has it. Setup, secrets and deploy: README.md.
import { findSimilar, indexMissing } from "./meaning.js";
import { over, unlimited } from "./limits.js";
import { withBoardHeader, sameOrigin, redirect, cookies } from "./http.js";
import { withContext } from "./ctx.js";
import { ASSET_V } from "./gen/assets.js";
import { guard, saving, writeReads, dayColumn, dropOldReads, midnight, PAUSED } from "./reads.js";
import { pagesChanged, putSetting, dbRefused } from "./db.js";
import { markRemoved, dropMarks, putPending, onlyAdds } from "./removed.js";
import { softAnswer, keepLast, CACHED, cacheSeconds, SAYS } from "./soft.js";
import * as asks from "./asks.js";
import * as takedown from "./takedown.js";
import { shortReport } from "./pages/new.js";
import { postTicket, ticketsPreflight, dropHeld, askTicket } from "./tickets.js";
import { askLink, openLink, confirmLink, useCode, namePage, saveName, signinPage, emailOn } from "./auth/email.js";
import { endSession, currentPerson, safeReturn } from "./auth/session.js";
import { pickLang, langCookie, CODES, LANG_COOKIE, tr } from "./i18n.js";
import { start as oauthStart, callback as oauthCallback } from "./auth/oauth.js";
import { mePage, setNotify, saveName as saveMyName } from "./pages/me.js";
import { boardPage } from "./pages/board.js";
import { newPage, sendNew } from "./pages/new.js";
import { requestPage } from "./pages/request.js";
import { toggleVote, toggleFollow, similar, works, broken } from "./requests.js";
import { postComment, toggleHelpful } from "./comments.js";
import * as maint from "./maint.js";
import * as claims from "./claims.js";
import { webhook } from "./github.js";
import { updatesPage, mailUpdates } from "./notify.js";
import * as media from "./media.js";
import { importDrafts, draftsPage, saveDraft } from "./imports.js";
import { setPlan, versionPage } from "./plans.js";
import { setUrgent } from "./urgent.js";
import * as runs from "./runs.js";
import * as pack from "./pack.js";
import * as discord from "./discord.js";
import * as founding from "./founding.js";
import { refreshJoined, backfillSeasoned, countSeasoned } from "./trust.js";
import { confirmHeld } from "./bones.js";
import { privacyPage, deletePage, deleteAccount } from "./pages/privacy.js";
import { developersPage } from "./pages/developers.js";
import { json } from "./http.js";
import { OAuthProvider } from "@cloudflare/workers-oauth-provider";
import { mcp } from "./mcp/server.js";
import * as consent from "./oauth/consent.js";
import * as drafts from "./mcp/drafts.js";
import { notFound, page } from "./pages/layout.js";
import { html } from "./http.js";
import { cardImage } from "./card.js";
import * as readme from "./readme.js";
import { WorkerEntrypoint } from "cloudflare:workers";
import { discordPost } from "./discordpost.js";
import { translateRequest, translatePending } from "./translate.js";
import * as zyperbot from "./zyperbot.js";
import * as tips from "./tips.js";
import { reviewStates } from "./zyperbot-queue.js";
import * as machines from "./machines.js";
import { recordAlarms } from "./control-room.js";
import { checkKept } from "./kept.js";
import { dropOldAlarms } from "./alarms.js";
import { controlRoomPage, stampPage } from "./pages/control-room.js";
import { answerPage, undoPage, dropOldDecisions } from "./decisions.js";
import { holdPage, unholdPage, dropOldHolds } from "./pull-holds.js";

// Asked each 15 seconds by an open Control Room: no page is drawn for it
const STAMP = /^\/board\/control-room\/stamp$/;
export const ROUTES = [
  ["POST", /^\/board\/hooks\/github$/, (req, env, ctx) => webhook(req, env, ctx)],
  // Tips: Stripe's webhook, the thank-you page, the site's list, the owner's page (src/tips.js)
  ["POST", /^\/board\/hooks\/stripe$/, (req, env) => tips.hook(req, env)],
  ["POST", /^\/board\/tips\/start$/, req => tips.start(req)],
  ["GET", /^\/board\/tips\/latest\.json$/, (req, env) => tips.latest(env)],
  ["GET", /^\/board\/tips\/ask\.json$/, (req, env) => tips.waitingForAnswer(req, env)],
  ["GET", /^\/tips\/thanks$/, (req, env, ctx, m, url) => tips.thanksPage(req, env, url)],
  ["POST", /^\/tips\/thanks$/, (req, env) => tips.sendThanks(req, env)],
  ["GET", /^\/board\/tips\/role$/, (req, env) => tips.rolePage(req, env)],
  ["GET", /^\/board\/inbox\/tips$/, (req, env, ctx, m, url) => tips.ownerPage(req, env, url)],
  ["POST", /^\/board\/inbox\/tips$/, (req, env) => tips.ownerAdd(req, env)],
  ["POST", /^\/board\/inbox\/tips\/role$/, (req, env) => tips.ownerRole(req, env)],
  ["POST", /^\/board\/inbox\/tips\/(\d+)$/, (req, env, ctx, m) => tips.ownerAnswer(req, env, Number(m[0]))],
  ["GET", /^\/board\/?$/, (req, env, ctx, m, url) => boardPage(req, env, url)],
  ["GET", /^\/board\/new$/, (req, env, ctx, m, url) => newPage(req, env, url)],
  // The short link a handheld's QR code carries (fewer, larger squares on a small screen)
  ["POST", /^\/board\/tickets$/, (req, env) => postTicket(req, env)],
  ["OPTIONS", /^\/board\/tickets$/, () => ticketsPreflight()],
  ["GET", /^\/board\/r$/, async (req, env, ctx, m, url) => { await askTicket(env, url.searchParams.get("t")); return shortReport(url); }],
  ["POST", /^\/board\/new$/, (req, env, ctx, m, url) => sendNew(req, env, url, ctx)],
  // New requests show only to signed-in people, here as on the board. While the
  // day's reads are saved none shows as a title is typed: Post looks for them itself
  ["GET", /^\/board\/api\/similar$/, async (req, env, ctx, m, url) => await saving(env) === "careful" ? json([]) : await over(env.DB, `sim:${req.headers.get("cf-connecting-ip") || "?"}`, 20, 60000) && !unlimited(await currentPerson(req, env))
    ? json({ error: tr("Too many searches. Try again in a minute.") }, 429) : json(await findSimilar(env, (url.searchParams.get("q") || "").slice(0, 400),
    url.searchParams.get("handheld") || "", { includeNew: !!(await currentPerson(req, env)) }))],
  ["GET", /^\/board\/(\d+)$/, (req, env, ctx, m, url) => requestPage(req, env, Number(m[0]), {}, url)],
  ["GET", /^\/board\/(\d+)\/card\.png$/, (req, env, ctx, m) => cardImage(req, env, ctx, Number(m[0]))],
  // The README's live pictures, light and dark (src/readme.js)
  ["GET", /^\/board\/readme(-dark)?\.png$/, (req, env, ctx, m) => readme.boardNowImage(env, ctx, m[0] ? "dark" : "light")],
  ["GET", /^\/board\/readme-community(-dark)?\.png$/, (req, env, ctx, m) => readme.communityImage(env, ctx, m[0] ? "dark" : "light")],
  // ... and each of its tiles alone, so each card in the README has its own link
  ["GET", /^\/board\/readme-community-(cards|discord|stars|contributors)(-dark)?\.png$/,
    (req, env, ctx, m) => readme.communityImage(env, ctx, m[1] ? "dark" : "light", m[0])],
  // The same numbers as data, for the site's home page
  ["GET", /^\/board\/community\.json$/, (req, env) => readme.communityJson(env)],
  ["POST", /^\/board\/(\d+)\/vote$/, (req, env, ctx, m) => toggleVote(req, env, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/comment$/, (req, env, ctx, m) => postComment(req, env, Number(m[0]), ctx)],
  ["POST", /^\/board\/admin\/import$/, (req, env) => importDrafts(req, env)],
  // The Control Room (src/control-room.js): the page, a machine's token, and a machine's report
  ["GET", /^\/board\/control-room$/, (req, env, ctx, m, url) => controlRoomPage(req, env, url)],
  ["GET", STAMP, (req, env) => stampPage(req, env)],
  // A maintainer's answer to a decision, and taking it back (src/decisions.js)
  ["POST", /^\/board\/control-room\/decisions\/(\d+)$/, (req, env, ctx, m) => answerPage(req, env, Number(m[0]))],
  ["POST", /^\/board\/control-room\/decisions\/(\d+)\/undo$/, (req, env, ctx, m) => undoPage(req, env, Number(m[0]))],
  // "Not yet" on a contributor's pull request, and taking it back (src/pull-holds.js)
  ["POST", /^\/board\/control-room\/pulls\/(\d+)\/hold$/, (req, env, ctx, m) => holdPage(req, env, Number(m[0]))],
  ["POST", /^\/board\/control-room\/pulls\/(\d+)\/hold\/undo$/, (req, env, ctx, m) => unholdPage(req, env, Number(m[0]))],
  ["POST", /^\/board\/control-room\/machines$/, (req, env) => machines.addMachine(req, env)],
  ["POST", /^\/board\/control-room\/machines\/(\d+)\/remove$/, (req, env, ctx, m) => machines.removeMachine(req, env, Number(m[0]))],
  ["POST", /^\/board\/machine$/, (req, env) => machines.machineReport(req, env)],
  ["GET", /^\/board\/inbox$/, (req, env, ctx, m, url) => url.searchParams.get("drafts") === "1" ? draftsPage(req, env) : maint.inboxPage(req, env, url)],
  ["POST", /^\/board\/inbox\/(\d+)\/draft$/, (req, env, ctx, m) => saveDraft(req, env, Number(m[0]))],
  ["POST", /^\/board\/inbox\/pr\/(\d+)\/link$/, (req, env, ctx, m) => maint.prLink(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/inbox\/pr\/(\d+)\/make$/, (req, env, ctx, m) => maint.prMake(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/inbox\/pr\/(\d+)\/dismiss$/, (req, env, ctx, m) => maint.prDismiss(req, env, Number(m[0]))],
  ["POST", /^\/board\/inbox\/(\d+)\/accept$/, (req, env, ctx, m) => maint.accept(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/inbox\/(\d+)\/hide$/, (req, env, ctx, m) => maint.hide(req, env, ctx, Number(m[0]))],
  ["GET", /^\/board\/inbox\/(\d+)\/close$/, (req, env, ctx, m, url) => maint.closePage(req, env, Number(m[0]), url)],
  ["GET", /^\/board\/(\d+)\/edit$/, (req, env, ctx, m) => maint.editPage(req, env, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/edit$/, (req, env, ctx, m) => maint.saveEdit(req, env, Number(m[0]))],
  ["POST", /^\/board\/comment\/(\d+)\/helpful$/, (req, env, ctx, m) => toggleHelpful(req, env, Number(m[0]))],
  ["POST", /^\/board\/comment\/(\d+)\/hide$/, (req, env, ctx, m) => maint.hideComment(req, env, Number(m[0]))],
  ["POST", /^\/board\/inbox\/(\d+)\/close$/, (req, env, ctx, m) => maint.close(req, env, ctx, Number(m[0]))],
  ["GET", /^\/board\/inbox\/(\d+)\/merge$/, (req, env, ctx, m, url) => maint.mergeSearch(req, env, Number(m[0]), url)],
  ["GET", /^\/board\/inbox\/(\d+)\/merge\/(\d+)$/, (req, env, ctx, m, url) => maint.mergeConfirm(req, env, Number(m[0]), Number(m[1]), url)],
  ["POST", /^\/board\/inbox\/(\d+)\/merge\/(\d+)$/, (req, env, ctx, m) => maint.merge(req, env, ctx, Number(m[0]), Number(m[1]))],
  ["POST", /^\/board\/inbox\/(\d+)\/block$/, (req, env, ctx, m) => maint.block(req, env, ctx, Number(m[0]))],
  // ZyperBot's Review again (src/zyperbot.js)
  ["POST", /^\/board\/inbox\/(\d+)\/zyperbot$/, (req, env, ctx, m) => zyperbot.againRoute(req, env, Number(m[0]))],
  ["POST", /^\/board\/inbox\/(\d+)\/zyperbot\/undo$/, (req, env, ctx, m) => zyperbot.undoRoute(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/urgent$/, (req, env, ctx, m) => setUrgent(req, env, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/needs-design$/, (req, env, ctx, m) => maint.toggleDesign(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/area$/, (req, env, ctx, m) => maint.setArea(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/plan$/, (req, env, ctx, m) => setPlan(req, env, Number(m[0]))],
  ["GET", /^\/board\/v\/([\w.]+)$/, (req, env, ctx, m) => versionPage(req, env, m[0])],
  ["POST", /^\/board\/admin\/founding$/, (req, env) => founding.importFounding(req, env)],
  ["POST", /^\/board\/admin\/past$/, (req, env) => founding.importPast(req, env)],
  ["GET", /^\/board\/founding$/, (req, env) => founding.foundingPage(req, env)],
  ["POST", /^\/board\/founding$/, (req, env) => founding.setFounding(req, env)],
  ["GET", /^\/board\/discord$/, (req, env) => discord.discordPage(req, env)],
  ["POST", /^\/board\/discord\/roles$/, (req, env) => discord.makeRolesRoute(req, env)],
  ["POST", /^\/board\/discord\/welcome$/, (req, env) => discord.welcomeRoute(req, env)],
  ["GET", /^\/board\/inbox\/sessions$/, (req, env) => drafts.draftsPage(req, env)],
  ["GET", /^\/board\/inbox\/sessions\/(\d+)\/approve$/, (req, env, ctx, m) => drafts.approvePage(req, env, Number(m[0]))],
  ["POST", /^\/board\/inbox\/sessions$/, (req, env, ctx) => drafts.draftsAnswer(req, env, ctx)],
  ["POST", /^\/board\/inbox\/sessions\/(\d+)$/, (req, env, ctx, m) => drafts.draftAnswer(req, env, ctx, Number(m[0]))],
  ["GET", /^\/board\/oauth\/authorize$/, (req, env, ctx, m, url) => consent.consentPage(req, env, url)],
  ["POST", /^\/board\/oauth\/authorize$/, (req, env) => consent.consentAnswer(req, env)],
  ["POST", /^\/board\/me\/tools\/cancel$/, (req, env) => consent.cancelTool(req, env)],
  ["GET", /^\/board\/pack$/, (req, env) => pack.packPage(req, env)],
  ["GET", /^\/board\/u\/(\d+)$/, (req, env, ctx, m) => pack.profilePage(req, env, Number(m[0]))],
  ["POST", /^\/board\/u\/(\d+)\/takeback$/, (req, env, ctx, m) => pack.takeBackRoute(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/me\/shoutouts$/, (req, env) => pack.setShoutouts(req, env)],
  // rc test runs
  ["GET", /^\/board\/t$/, (req, env, ctx, m, url) => runs.link(req, env, ctx, url)],
  ["GET", /^\/board\/t\/logs\/(\d+)$/, (req, env, ctx, m) => runs.reportLogs(req, env, Number(m[0]))],
  ["GET", /^\/board\/t\/([\w.-]+)$/, (req, env, ctx, m, url) => runs.runPage(req, env, m[0], url)],
  ["POST", /^\/board\/t\/([\w.-]+)\/answer$/, (req, env, ctx, m) => runs.answer(req, env, m[0])],
  ["GET", /^\/board\/t\/([\w.-]+)\/review$/, (req, env, ctx, m, url) => runs.reviewPage(req, env, m[0], url)],
  ["POST", /^\/board\/t\/([\w.-]+)\/send$/, (req, env, ctx, m) => runs.send(req, env, ctx, m[0])],
  ["GET", /^\/board\/t\/([\w.-]+)\/grid$/, (req, env, ctx, m) => runs.gridPage(req, env, m[0])],
  ["GET", /^\/board\/t\/([\w.-]+)\/edit$/, (req, env, ctx, m) => runs.editPage(req, env, m[0])],
  ["POST", /^\/board\/t\/([\w.-]+)\/edit$/, (req, env, ctx, m) => runs.saveEdit(req, env, m[0])],
  ["GET", /^\/board\/t\/([\w.-]+)\/report\/(\d+)$/, (req, env, ctx, m) => runs.reportPage(req, env, m[0], Number(m[1]))],
  ["POST", /^\/board\/t\/([\w.-]+)\/report\/(\d+)\/count$/, (req, env, ctx, m) => runs.checkReport(req, env, ctx, m[0], Number(m[1]), true)],
  ["POST", /^\/board\/t\/([\w.-]+)\/report\/(\d+)\/reject$/, (req, env, ctx, m) => runs.checkReport(req, env, ctx, m[0], Number(m[1]), false)],
  ["POST", /^\/board\/(\d+)\/crash$/, (req, env, ctx, m) => maint.markCrash(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/logs\/helped$/, (req, env, ctx, m) => media.logsHelped(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/done$/, (req, env, ctx, m) => maint.editDone(req, env, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/logs\/allow$/, (req, env, ctx, m) => media.allowLogs(req, env, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/claim$/, (req, env, ctx, m) => claims.claim(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/claim\/approve$/, (req, env, ctx, m) => claims.approve(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/claim\/end$/, (req, env, ctx, m) => claims.endByMaintainer(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/claim\/decline$/, (req, env, ctx, m) => claims.decline(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/interest$/, (req, env, ctx, m) => claims.interest(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/join$/, (req, env, ctx, m) => claims.join(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/still$/, (req, env, ctx, m) => claims.still(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/letgo$/, (req, env, ctx, m) => claims.letGo(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/works$/, (req, env, ctx, m) => works(req, env, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/broken$/, (req, env, ctx, m) => broken(req, env, ctx, Number(m[0]))],
  ["GET", /^\/board\/api\/me$/, async (req, env) => json({ signedIn: !!(await currentPerson(req, env)) }, 200, { "cache-control": "no-store" })],
  ["POST", /^\/board\/(\d+)\/media$/, (req, env, ctx, m) => media.upload(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/logs$/, (req, env, ctx, m) => media.addLog(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/take-down$/, (req, env, ctx, m) => takedown.takeDown(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/reopen$/, (req, env, ctx, m) => takedown.reopen(req, env, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/close-ask$/, (req, env, ctx, m) => takedown.decide(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/ask$/, (req, env, ctx, m) => asks.ask(req, env, ctx, Number(m[0]))],
  ["POST", /^\/board\/(\d+)\/answered$/, (req, env, ctx, m) => asks.markAnswered(req, env, Number(m[0]))],
  ["GET", /^\/board\/media\/(l\/\d+\/[\w.-]+)$/, (req, env, ctx, m) => media.serve(req, env, m[0])],
  ["GET", /^\/board\/media\/(r\/\d+\/[\w-]+\.(?:jpg|png|webp|mp4))$/, (req, env, ctx, m) => media.serve(req, env, m[0])],
  ["POST", /^\/board\/(\d+)\/follow$/, (req, env, ctx, m) => toggleFollow(req, env, Number(m[0]))],
  ["GET", /^\/board\/signin$/, (req, env, ctx, m, url) => signinPage(req, env, url)],
  ["POST", /^\/board\/signin\/email$/, (req, env) => emailOn(env) ? askLink(req, env) : notFound()],
  ["GET", /^\/board\/signin\/email\/([\w-]+)$/, (req, env, ctx, m, url) => emailOn(env) ? openLink(req, env, m[0], url) : notFound()],
  ["POST", /^\/board\/signin\/email\/([\w-]+)$/, (req, env, ctx, m) => emailOn(env) ? confirmLink(req, env, m[0]) : notFound()],
  ["POST", /^\/board\/signin\/code$/, (req, env) => emailOn(env) ? useCode(req, env) : notFound()],
  ["GET", /^\/board\/signin\/name$/, (req, env, ctx, m, url) => namePage(req, env, url)],
  ["POST", /^\/board\/signin\/name$/, (req, env) => saveName(req, env)],
  ["GET", /^\/board\/signin\/(discord|github|google|apple)$/, (req, env, ctx, m, url) => oauthStart(req, env, m[0], url)],
  ["GET", /^\/board\/signin\/(discord|github|google|apple)\/callback$/, (req, env, ctx, m, url) => oauthCallback(req, env, m[0], url)],
  ["GET", /^\/board\/updates$/, (req, env) => updatesPage(req, env)],
  ["GET", /^\/board\/privacy$/, () => privacyPage()],
  ["GET", /^\/board\/developers$/, (r, e) => developersPage(e)],
  ["GET", /^\/board\/me\/delete$/, (req, env) => deletePage(req, env)],
  ["POST", /^\/board\/me\/delete$/, (req, env) => deleteAccount(req, env)],
  ["GET", /^\/board\/me$/, (req, env) => mePage(req, env)],
  ["POST", /^\/board\/me\/notify$/, (req, env) => setNotify(req, env)],
  ["POST", /^\/board\/me\/name$/, (req, env) => saveMyName(req, env)],
  ["POST", /^\/board\/lang$/, (req, env) => setLang(req, env)],
  ["POST", /^\/board\/signout$/, async (req, env) => redirect("/board", { "set-cookie": await endSession(req, env) })],
];

// The language switch (the footer's): the cookie for this browser, and the
// signed-in person's own, for Zyper's messages and emails to them. A POST,
// so only the Board's own pages can change it (sameOrigin)
async function setLang(req, env) {
  const f = await req.formData().catch(() => null);
  const code = f && String(f.get("l") || ""), back = safeReturn(String((f && f.get("return")) || "/board"));
  if (!CODES.includes(code)) return redirect(back);
  const p = await currentPerson(req, env);
  if (p) await env.DB.prepare("UPDATE people SET lang = ? WHERE id = ?").bind(code, p.id).run();
  return redirect(back, { "set-cookie": langCookie(code) });
}

// The Board's own files, and the video library in /board/vendor
const ASSET = /^\/board\/(?:vendor\/)?[\w.-]+\.(css|js|mjs|svg|png|webp|txt)$/;

// The pages most visitors open signed out (the list, an item, the Pack) are
// kept for PAGE_CACHE_SECONDS, so a visitor after another reads no database.
// Only with no Board cookie at all: a signed-in person, and one with a
// message to show (zb_ok), always gets a live page.
// The key carries what every change moves on, so a hidden item, a take-down or
// a block is gone for visitors at once, in the list and on its page: the count
// of writes to what these pages show of the items' own tables (changes,
// migrations/0038 and 0043), from any path, and the pages' version
// (settings.page_v, pagesChanged) for the rest, such as a comment. A deploy
// moves neither, so the versions of the styles and the script are in it as well
// (ASSET_V): a page and its styles are of one build. The time is a limit for
// what no write tells: a "Helpful" that begins to count as its person's account
// grows old enough. Nothing on these pages is of the minute or of one time zone: a
// time is a <time> that the script writes for its reader (src/when.js).
// The last one shown is kept a day more, for when the database refuses (src/soft.js).
async function cacheKey(req, env, ctx, url, lang) {
  if (!(cacheSeconds(env) > 0) || req.method !== "GET" || !CACHED.test(url.pathname)) return null;
  const c = cookies(req);
  if (c.zb_s || c.zb_ok) return null;
  const r = await env.DB.prepare("SELECT (SELECT n FROM changes WHERE id = 1) AS n, (SELECT value FROM settings WHERE key = 'page_v') AS v, (SELECT value FROM settings WHERE key = 'removed_pending') AS waits" + dayColumn(env)).first().catch(() => null);
  if (!r) return null;
  // A mark of a removal that R2 did not take: this request writes it (src/removed.js)
  if (r.waits) ctx.waitUntil(putPending(env, r.waits).catch(e => console.error("mark that waits", e.message)));
  // One copy for each language
  const k = new URL(url); k.searchParams.set("__pv", `${r.v || 0}.${r.n}.${ASSET_V.css}.${ASSET_V.js}`); k.searchParams.set("__l", lang);
  return new Request(k.toString(), { method: "GET" });
}

// A form board.js sent in the background (To review, the drafts page): the
// step's word (done()'s zb_ok) and where it would go, as JSON, so several
// can run at once and none reads another's cookie. Any other answer stays.
function asyncAnswer(res) {
  if (res.status !== 303) return res;
  const h = new Headers({ "x-board": "1", "cache-control": "no-store" });
  let code = null;
  for (const c of res.headers.getSetCookie ? res.headers.getSetCookie() : []) {
    const m = c.match(/^zb_ok=([\w-]+)/);
    if (m) code = m[1]; else h.append("set-cookie", c);
  }
  return Response.json({ ok: code, to: res.headers.get("location") }, { headers: h });
}

const board = {
  async fetch(req, env, ctx) {
    const url = new URL(req.url), began = Date.now();
    if ((req.method === "GET" || req.method === "HEAD") && ASSET.test(url.pathname)) {
      const r = await env.ASSETS.fetch(req);
      if (r.status !== 404) return withBoardHeader(r);
    }
    // The day's reads are saved (src/reads.js): an open Control Room asks nothing more until midnight UTC.
    // No stamp comes, so a page of an older script takes it as none, not as a new one that it must read the page for
    if (STAMP.test(url.pathname) && await saving(env) === "careful") return new Response("paused", { status: 503, headers: { "content-type": "text/plain; charset=utf-8", "cache-control": "no-store", "x-board": "1", [PAUSED]: String(midnight(began)) } });
    // The page's language: the switch's cookie, else the browser's
    let lang = pickLang(req);
    // GitHub's and Stripe's webhooks, the import and a machine's report carry their own proof (a signature, a token)
    if (!/^\/board\/(hooks\/(?:github|stripe)|admin\/import|admin\/founding|admin\/past|tickets|machine)$/.test(url.pathname) && !sameOrigin(req, env)) return withContext({ lang }, () => page({ title: tr("Not from the Board"), status: 403, person: null, body: html`<h1>${tr("That did not come from the Board")}</h1><p class="sub">${tr("Go back to the Board's page and try again from there.")}</p><p><a href="/board">${tr("Back to the Board")}</a></p>` }));
    // A signed-out visitor's page, kept for a moment (PAGE_CACHE_SECONDS)
    const key = await cacheKey(req, env, ctx, url, lang);
    if (key) {
      const hit = await caches.default.match(key);
      // Its max-age is for the copy; the browser's answer says what a new page's does (said, below)
      if (hit) { const r = new Response(hit.body, hit); r.headers.delete("cache-control"); r.headers.set("x-board-cache", "hit"); return r; }
    }
    let person = null, waiting = 0, tipsToCheck = null;
    try {
      person = await currentPerson(req, env);
      // New posts ready for review (ZyperBot's first: src/zyperbot-queue.js),
      // and asks to close (+status: found by the few asks, not by every open item)
      if (person && person.roles.has("mod") && !STAMP.test(url.pathname)) {
        const states = await reviewStates(env);
        waiting = [...states.values()].filter(s => s.state === "review").length
          + (await env.DB.prepare("SELECT COUNT(*) AS n FROM requests WHERE close_ask IS NOT NULL AND +status IN ('accepted', 'progress')").first()).n;
      }
      // and a maintainer's own session drafts
      if (person && person.roles.has("maint") && !STAMP.test(url.pathname)) waiting += (await env.DB.prepare("SELECT COUNT(*) AS n FROM mcp_drafts WHERE person_id = ? AND status = 'waiting'").bind(person.id).first()).n;
      // The owner's tips to check, which have a place and a count of their own
      if (tips.isOwner(person, env)) tipsToCheck = await tips.tipsWaiting(env);
      // A signed-in person reads the Board in their own language on every
      // browser: the switch's pick here changes it, and one with none yet
      // keeps the language this browser asked for
      if (person) {
        const picked = cookies(req)[LANG_COOKIE];
        if (CODES.includes(picked) || !CODES.includes(person.lang)) {
          if (person.lang !== lang) await env.DB.prepare("UPDATE people SET lang = ? WHERE id = ?").bind(lang, person.id).run();
        } else lang = person.lang;
      }
    } catch (e) {
      // Nobody known because the database refuses is not somebody signed out
      if (!person && dbRefused(e)) throw e;
    }
    const change = req.method !== "GET" && req.method !== "HEAD", adds = onlyAdds(url.pathname);
    const res = await withContext({ person, waiting, tipsToCheck, lang, path: url.pathname + url.search, req, kept: !!key }, async () => {
      for (const [method, re, handler] of ROUTES) {
        const m = req.method === method && url.pathname.match(re);
        if (m) return handler(req, env, ctx, m.slice(1), url);
      }
      return notFound();
    }).catch(async e => {
      // A step that ended halfway may have removed something already
      if (change && person && !adds) await markRemoved(env);
      throw e;
    });
    // A change that went through makes the kept pages old: a signed-in
    // person's, or GitHub's and an import's with their proof checked (a bad
    // one is a 401). A signed-out visitor's post, or one sent to sign in
    // first, changes nothing and moves nothing.
    // A language picked changes no page for anyone else, and neither does an
    // answer in the Control Room's own lane, a machine's report, which comes once a minute, or what GitHub tells for
    // the Control Room only (its checks come by the hundred).
    if (change && res.status < 400 && !/^\/board\/signin/.test(res.headers.get("location") || "") && url.pathname !== "/board/lang" && url.pathname !== "/board/machine" && !/^\/board\/control-room\/(decisions|pulls)\//.test(url.pathname)
      && !(url.pathname === "/board/hooks/github" && !["pull_request", "release"].includes(req.headers.get("X-GitHub-Event")))
      && (person || /^\/board\/(hooks\/github|admin\/(import|founding|past))$/.test(url.pathname))) await pagesChanged(env, { adds });
    if (key) keepLast(req, env, ctx, url, lang, res, began);
    if (key && res.status === 200 && !res.headers.has("set-cookie") && /^text\/html/.test(res.headers.get("content-type") || "")) {
      const copy = new Response(res.clone().body, res);
      copy.headers.set("cache-control", `max-age=${cacheSeconds(env)}`);
      ctx.waitUntil(caches.default.put(key, copy));
    }
    return req.headers.get("x-zb-async") === "1" ? asyncAnswer(res) : res;
  },

  // Daily: claims that ran out, and the 3-day warnings
  // One timer, every 15 minutes (the account's plan limits how many): each
  // tick lets ZyperBot read what is new, tells #mod-log what it could not
  // decide, and asks for the README's numbers when they are an hour old; the 09:00 UTC tick also runs the daily jobs
  async scheduled(event, env, ctx) {
    try { await this.tick(event, env, ctx); } finally { await writeReads(env); }
  },
  async tick(event, env, ctx) {
    // One small write first. When the database refuses it, the tick ends here:
    // a step that sends (to Discord, to Claude) and then cannot write that it
    // sent would send the same again at each tick
    try { await putSetting(env.DB, "timer_at", String(Date.now())); }
    catch (e) { console.error("timer", e.message); if (dbRefused(e)) return; }
    // Handhelds' logs kept while the database refused, that nobody came for (src/tickets.js)
    // once an hour: each look is a list, which R2 counts as a write
    if (new Date(event.scheduledTime || Date.now()).getUTCMinutes() < 15) {
      await dropHeld(env).catch(e => console.error("kept logs", e.message));
      await dropMarks(env).catch(e => console.error("marks of removals", e.message));
    }
    // A mark that R2 did not take when something was removed (src/removed.js)
    await putPending(env).catch(e => console.error("mark that waits", e.message));
    // The rest can wait a day, and does when the day's reads are saved: nobody
    // waits for it now, and each job takes up what is due when it runs again
    if (await saving(env)) return;
    await translatePending(env).catch(e => console.error("translate", e.message));
    // ZyperBot reads what is in English now (src/zyperbot.js)
    await zyperbot.reviewPending(env, ctx).catch(e => console.error("zyperbot", e.message));
    // What it could not decide, in the staff channel
    await discord.tellPending(env).catch(e => console.error("review notice", e.message));
    await mailUpdates(env).catch(e => console.error("updates by email", e.message));
    const at = new Date(event.scheduledTime || Date.now());
    await readme.refreshCommunity(env, at.getTime()).catch(e => console.error("community numbers", e.message));
    // The votes that begin to count with time (src/trust.js)
    await countSeasoned(env.DB).catch(e => console.error("votes", e.message));
    // Once a day, whether the numbers kept on some of the items are right (src/kept.js)
    const daily = at.getUTCHours() === 9 && at.getUTCMinutes() < 15;
    if (daily) await checkKept(env.DB).catch(e => console.error("kept numbers", e.message));
    // The Control Room's alarms that went on or off (src/alarms.js)
    // from tables read in the last 5 minutes when a page or a report did
    await recordAlarms(env, Date.now(), 5 * 60000).catch(e => console.error("alarms", e.message));
    if (!daily) return;
    await claims.expireClaims(env, ctx);
    await backfillSeasoned(env.DB);
    await refreshJoined(env);
    await confirmHeld(env, ctx);
    // ZyperBot's steps past their Undo window keep their points (src/zyperbot.js)
    await zyperbot.releaseSteps(env, ctx);
    await discord.deliverShouts(env);
    // Bones that count now, and badges: on the Pack and items, with no page's change
    await pagesChanged(env, { adds: true });
    // The MCP's old counters, sessions and finished drafts
    const t = Date.now();
    await env.DB.batch([
      env.DB.prepare("DELETE FROM mcp_rate WHERE until < ?").bind(t),
      env.DB.prepare("DELETE FROM mcp_sessions WHERE last_at < ?").bind(t - 30 * 86400000),
      env.DB.prepare("DELETE FROM mcp_elicits WHERE created_at < ?").bind(t - 86400000),
      env.DB.prepare("DELETE FROM mcp_drafts WHERE status != 'waiting' AND created_at < ?").bind(t - 90 * 86400000),
      // ZyperBot's failed tries count for a day (src/zyperbot.js); a post's stay while it is New
      env.DB.prepare("DELETE FROM bot_tries WHERE created_at < ? AND request_id NOT IN (SELECT id FROM requests WHERE status = 'new')").bind(t - 86400000),
    ]);
    await dropOldReads(env.DB, t);
    await dropOldAlarms(env.DB, t);
    await dropOldDecisions(env.DB, t);
    await dropOldHolds(env.DB, t);
    await indexMissing(env);
    await env.DB.prepare("DELETE FROM hits WHERE until < ?").bind(Date.now()).run();
  },
};

// Tools sign in with OAuth (@cloudflare/workers-oauth-provider): it answers
// the discovery documents, the token and registration addresses, and checks
// the token on /board/mcp; every other request reaches the Board as before.
// Its addresses are absolute, so there is one provider for each ORIGIN.
export const SCOPES = ["board:read", "board:write", "board:approve", "board:approve_now"];
const LOCAL = /^http:\/\/(localhost|127\.0\.0\.1)(:\d+)?\//;
const providers = new Map();
function provider(origin, env) {
  if (!providers.has(origin)) providers.set(origin, new OAuthProvider({
    apiRoute: "/board/mcp",
    apiHandler: mcp,
    defaultHandler: board,
    authorizeEndpoint: `${origin}/board/oauth/authorize`,
    tokenEndpoint: `${origin}/board/oauth/token`,
    clientRegistrationEndpoint: `${origin}/board/oauth/register`,
    scopesSupported: SCOPES,
    requiredScopes: ["board:read"],
    resourceMetadata: { resource: `${origin}/board/mcp`, authorization_servers: [origin] },
    accessTokenTTL: 3600,
    refreshTokenTTL: 2592000,
    refreshTokenIdleTTL: 1209600,
    clientRegistrationTTL: 7776000,
    allowPrivateUseRedirectUris: false,
    // Only https, or this computer's own address (a tool on the person's machine)
    clientRegistrationCallback: async ({ clientMetadata, request }) => {
      // 20 tools an hour from one address
      const ip = request.headers.get("cf-connecting-ip") || "unknown", hour = Math.floor(Date.now() / 3600000);
      // The provider is made once, with the first request's env: this one has a database of its own
      const r = await guard(env).DB.prepare("INSERT INTO mcp_rate (k, n, until) VALUES (?, 1, ?) ON CONFLICT(k) DO UPDATE SET n = n + 1 RETURNING n").bind(`reg:${ip}:${hour}`, (hour + 1) * 3600000).first()
        .catch(e => { if (dbRefused(e)) return null; throw e; });
      // The library answers for a fault here itself, so this one is said here
      if (!r) return { code: "temporarily_unavailable", description: SAYS, status: 503 };
      if (r.n > 20) return { code: "access_denied", description: "Too many tools registered from here. Try again later." };
      const uris = Array.isArray(clientMetadata.redirect_uris) ? clientMetadata.redirect_uris : [];
      if (!uris.length || uris.some(u => typeof u !== "string" || !(u.startsWith("https://") || LOCAL.test(u)))) return { code: "invalid_redirect_uri", description: "Use an https address or localhost." };
    },
  }));
  return providers.get(origin);
}

// Every answer says who may keep it. One that sets nothing is for this person
// and this moment only: a page, a download or data with no word on it could be
// kept by a cache on the way and given to somebody else.
async function said(res) {
  const r = await res;
  if (r.headers.has("cache-control")) return r;
  const out = new Response(r.body, r);
  out.headers.set("cache-control", "private, no-store");
  return out;
}

// Every request passes here, a tool's too: the one place that answers when
// the database refuses. Any other error goes on as it is
async function answer(req, env, ctx) {
  try { return await provider(env.ORIGIN, env).fetch(req, env, ctx); } catch (e) {
    if (!dbRefused(e)) throw e;
    console.error("the database refuses", req.method, new URL(req.url).pathname);
    return softAnswer(req, env, e).catch(e2 => {
      // The answer itself failed: still no error page of Cloudflare's
      console.error("the soft answer", e2 && e2.message);
      return new Response("The Board cannot use its database until 00:00 UTC.\n", { status: 503, headers: { "content-type": "text/plain; charset=utf-8", "cache-control": "no-store", "x-board": "1" } });
    });
  }
}

export default {
  fetch: (req, env, ctx) => said(answer(req, guard(env, ctx), ctx)),
  scheduled: (event, env, ctx) => board.scheduled(event, guard(env, ctx, { timer: true }), ctx),
};

// Zyper's /bug and /idea forms (discord/worker): a service binding's method,
// which nothing on the web can call
export class DiscordPosts extends WorkerEntrypoint {
  async post(form) {
    const env = guard(this.env, this.ctx), out = await discordPost(env, form);
    if (out && out.id) this.ctx.waitUntil(translateRequest(env, out.id).catch(() => {}));
    return out;
  }
}
