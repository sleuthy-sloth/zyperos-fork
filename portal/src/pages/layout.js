// The frame of every Board page: the site's header, the Board's style sheet.
import { html, raw, htmlResponse } from "../http.js";
import { HEADER_HTML, HEADER_CSS, HEADER_WORDS, HEADER_LANGS, HEADER_PAGES } from "../gen/header.js";
import { CLIENT } from "../gen/i18n-keys.js";
import { zyper } from "./zyper.js";
import { ASSET_V } from "../gen/assets.js";
import { context } from "../ctx.js";
import { px } from "./pixel.js";
import { tr, tk, lang, CATALOGS } from "../i18n.js";

// The Board's own header under the site's: Zyper and Board, where you are,
// then the Control Room (maintainers) and To review (the team), Updates and
// you, or Sign in; Zyper at the
// right end, as at the right of the menus' heading (DESIGN.md 10): he hops
// when something works. Board is the site's name, in every language.
function bar(person, crumb) {
  const { waiting = 0, path = "/board" } = context();
  const back = encodeURIComponent(/^\/board\/signin/.test(path) ? "/board" : path);
  // The team's own links, together: a phone gives them a row of their own
  // under the bar (board.css), since two pills do not fit beside the rest
  const roles = person && person.roles, tools = roles && (roles.has("maint") || roles.has("mod")) ? html`${roles.has("maint") ? html`<a class="${path.startsWith("/board/control-room") ? "pill crp on" : "pill crp"}" href="/board/control-room">${tr("Control Room")}</a>` : ""}${roles.has("mod") ? html`<a class="pill" href="/board/inbox">${tr("To review")}${waiting ? html` <b>${waiting}</b>` : ""}</a>` : ""}` : "";
  return html`<nav class="bbar" aria-label="Board"><a href="/board" class="home">Board</a>${crumb ? html`<span class="crumb" aria-hidden="true">/</span><span class="here">${crumb}</span>` : ""}<span class="sp"></span>
${tools ? html`<span class="mtools">${tools}</span>` : ""}
${person ? html`<a href="/board/updates" class="bell" aria-label="${person.unread ? tr("Updates, {n} new", { n: person.unread }) : tr("Updates")}">${px("bell")}${person.unread ? html`<b class="count-dot">${person.unread}</b>` : ""}</a>
<a class="me" href="/board/me"><i class="av" aria-hidden="true">${[...person.name][0].toUpperCase()}</i><span>${person.name}</span></a>`
  : html`<a class="btn small" href="${"/board/signin?return=" + back}">${tr("Sign in")}</a>`}
<span class="corner">${zyper("", "tiny")}</span></nav>`;
}

// The site's header in a language, in the site's own words (HEADER_WORDS,
// from site/i18n by tools/gen-header.mjs): its links, its labels, and the
// menu button's two words and the tip's note, which site/header.js reads from #page-words. Its
// links go to the site's pages in that language
const headers = new Map();
const esc = s => s.replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);
const OWN_PAGES = new RegExp(`href="https://zyperos\\.com/(?=(?:${HEADER_PAGES.join("|")})/|["#])`, "g");
function siteHeader(code) {
  const words = HEADER_WORDS[code];
  if (!words) return HEADER_HTML.replace("<!--site-header:languages-->", () => globe(code));
  if (!headers.has(code)) {
    let h = HEADER_HTML.replace(OWN_PAGES, `$&${HEADER_LANGS.find(l => l.code === code).dir}/`);
    for (const [w, to] of Object.entries(words))
      h = h.split(`>${w}<`).join(`>${esc(to)}<`).split(`>${w} <`).join(`>${esc(to)} <`).split(`aria-label="${w}"`).join(`aria-label="${esc(to)}"`);
    const page = JSON.stringify(Object.fromEntries(["Menu", "Close", "Your tip arrived. Show your name?"].map(k => [k, words[k]]))).replace(/</g, "\\u003c");
    headers.set(code, `${h}\n<script type="application/json" id="page-words">${page}</script>`);
  }
  return headers.get(code).replace("<!--site-header:languages-->", () => globe(code));
}

// The header's globe, as on the site (mk/site_i18n.py's lang_menu). There each
// language is a page of its own; the Board keeps one address and remembers the
// pick, so each is a button of one small form, which needs no script.
function globe(code) {
  const { path = "/board" } = context();
  const here = HEADER_LANGS.find(l => l.code === code) || HEADER_LANGS[0];
  return String(html`<li class="zy-site-header__lang" translate="no"><details class="zy-lang"><summary aria-label="${tr("Language")}: ${here.name}"><img src="https://zyperos.com/pixel/icons/globe.png" width="80" height="80" alt=""><span>${here.short}</span></summary><form method="post" action="/board/lang"><input type="hidden" name="return" value="${path}"><ul>${HEADER_LANGS.map(l => html`<li><button name="l" value="${l.code}" lang="${l.code}"${l.code === here.code ? raw(' aria-current="true"') : ""}>${l.name}</button></li>`)}</ul></form></details></li>`);
}

// The page script's words in this language, for its T() (public/board/board.js),
// and English's counts where this language has none
const clientWords = new Map();
function clientDict(code) {
  if (!clientWords.has(code)) {
    const d = {};
    for (const k of CLIENT) {
      const v = CATALOGS[code][k];
      if (v != null && v !== "") d[k] = v;
      else if (typeof CATALOGS.en[k] === "object") d[k] = CATALOGS.en[k];
    }
    clientWords.set(code, Object.keys(d).length ? JSON.stringify(d).replace(/</g, "\\u003c") : "");
  }
  return clientWords.get(code);
}

const DESC = tk("Bugs and ideas for ZyperOS. Post, vote, and follow each one to its release.");

// wide: a page that needs the whole window (the Control Room's line of stations)
export function page({ title, body, status = 200, headers = {}, person, description, crumb = "", image = "", imageAlt = "", board = true, wide = false }) {
  if (person === undefined) person = context().person || null;
  const code = lang();
  const desc = String(description || tr(DESC)).replace(/\s+/g, " ").slice(0, 200);
  const words = clientDict(code);
  return htmlResponse(html`<!DOCTYPE html>
<html lang="${code}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>${title} · ZyperOS</title>
<meta name="color-scheme" content="light dark">
<meta name="description" content="${desc}">
<meta property="og:type" content="website">
<meta property="og:site_name" content="ZyperOS">
<meta property="og:title" content="${title} · ZyperOS">
<meta property="og:description" content="${desc}">
<meta property="og:image" content="${image || "https://zyperos.com/board/og.png?v=" + ASSET_V.og}">
<meta property="og:image:width" content="1200">
<meta property="og:image:height" content="630">
<meta property="og:image:alt" content="${imageAlt || tr("The ZyperOS Board: bugs and ideas, with votes and where each one stands")}">
<meta name="twitter:card" content="summary_large_image">
<meta name="twitter:image" content="${image || "https://zyperos.com/board/og.png?v=" + ASSET_V.og}">
<link rel="icon" href="https://zyperos.com/favicon.svg" type="image/svg+xml">
<link rel="preload" href="/fonts/lexend-v26-latin.woff2" as="font" type="font/woff2" crossorigin>
<style>${raw(HEADER_CSS)}</style>
<link rel="stylesheet" href="${"/board/board.css?v=" + ASSET_V.css}">
</head>
<body>
${raw(board ? siteHeader(code) : siteHeader(code).replace(' aria-current="page"', ""))}
${board ? html`<div class="${wide ? "wrap0 wide" : "wrap0"}">${bar(person, crumb)}</div>` : ""}
<main class="${wide ? "wrap wide" : "wrap"}">${body}</main>
<footer class="wrap foot"><span><a href="/board/developers">${tr("For developers")}</a> · <a href="/board/privacy">${tr("Privacy")}</a> · <a href="https://github.com/tarikbc/ZyperOS">${tr("Code")}</a></span></footer>
${words ? html`<script type="application/json" id="zb-t">${raw(words)}</script>` : ""}
<script src="/board/site-header.js" defer></script>
<script src="${"/board/board.js?v=" + ASSET_V.js}" defer></script>
</body>
</html>`, status, { "content-language": code, ...headers });
}

export const notFound = () => page({ title: tr("Not found"), status: 404, body: html`<div class="lone">${zyper("tilt")}<h1>${tr("Not found")}</h1><p class="sub">${tr("There is nothing here. {back}.", { back: html`<a href="/board">${tr("Back to the board")}</a>` })}</p></div>` });
