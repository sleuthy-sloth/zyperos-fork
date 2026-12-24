// The Board's emails (DESIGN.md 11.87): an ink band with the wordmark and
// Zyper, then the news with its step's art, the post with its five marks, and
// one lime button. The colors are the design system's two themes (THEMES,
// from design/tools/designdef.py). Made for the weakest mail programs first:
// - tables, bgcolor and padding on cells only (Outlook on Windows, GMX)
// - Beard written on each element; Salt & Pepper is a style sheet of its own
//   for the programs that keep one, so one they refuse takes nothing with it
// - no picture carries meaning: with pictures off it reads the same
import { html, raw } from "./http.js";
import { THEMES } from "./gen/readme-art.js";
import { ASSET_V } from "./gen/assets.js";
import { STATUS, STEPS, versionOf } from "./pages/parts.js";
import { trIn } from "./i18n.js";

const L = THEMES.light, D = THEMES.dark, INK = L["on-accent"], WIDTH = 560;
const FONT = "Lexend,'Avenir Next',-apple-system,'Segoe UI',Roboto,Helvetica,Arial,sans-serif";
const PHONE = raw("@media (max-width:480px){.pad{padding:24px 20px 28px!important}.band{padding-left:20px!important}.news{font-size:23px!important}}");
const DARK = raw(`@media (prefers-color-scheme:dark){.ground{background:${D.ground}!important}.card{background:${D.surface}!important;border-color:${D.edge}!important}.top{background:${D.raised}!important}.post{background:${D.ground}!important;border-color:${D.edge}!important}.text{color:${D.text}!important}.soft{color:${D["text-soft"]}!important}.dim{color:${D["text-dim"]}!important}.tick{border-color:${D["text-dim"]}!important}.ink{color:${D["accent-ink"]}!important}.off{background:${D.track}!important}.btn{border-color:${D["accent-ink"]}!important}}`);
// Outlook on Windows: its own font (it takes Times for a list it cannot
// read), lines as high as written, and pictures at their size on any screen
const MSO_HEAD = raw(`<!--[if mso]><xml><o:OfficeDocumentSettings><o:AllowPNG/><o:PixelsPerInch>96</o:PixelsPerInch></o:OfficeDocumentSettings></xml><style>td,p,h1,a,span,b{font-family:'Segoe UI',Arial,sans-serif!important;mso-line-height-rule:exactly}</style><![endif]-->`);
// It knows no max-width either: a table as wide as the letter around it
const MSO_OPEN = raw(`<!--[if mso]><table role="presentation" width="${WIDTH}" align="center" cellpadding="0" cellspacing="0" border="0"><tr><td><![endif]-->`);
const MSO_CLOSE = raw("<!--[if mso]></td></tr></table><![endif]-->");
const TABLE = raw(`role="presentation" cellpadding="0" cellspacing="0" border="0"`);
const ART = { new: "new", accepted: "board", progress: "progress", ready: "test", released: "released" };

const s = v => raw(`style="${v}"`);
// A fill that stays itself where a program turns the colors round (Gmail on
// iPhone turns colors, never pictures): only where no words stand on it
const fill = c => `background:${c};background-image:linear-gradient(${c},${c})`;
const bg = c => raw(`bgcolor="${c}"`);
const type = (size, line, weight, color) => `font-family:${FONT};font-size:${size}px;line-height:${line}px;font-weight:${weight};color:${color}`;
const picture = (origin, name, alt, more = "") => {
  const p = ASSET_V.mail[name];
  return html`<img src="${`${origin}/board/mail-${name}.png?v=${p.v}`}" width="${p.w}" height="${p.h}" alt="${alt}" ${s(`display:block;border:0;width:${p.w}px;height:${p.h}px;${more}`)}>`;
};

// The sentence that is the news, and what comes after it
export function split(text) {
  const m = String(text).match(/^(.{8,}?)(?:[.!?]\s+|[。！？]\s*)(\S[\s\S]*)$/);
  return m ? [m[1], m[2]] : [String(text).replace(/[.。]$/, ""), ""];
}

// What someone asks for: their note, as a quote, then a box to tick for each
// thing, with where to find it unless short
function askList(a, short) {
  return html`${a.note ? html`<table ${TABLE} width="100%" ${s("margin:14px 0 0")}><tr><td class="on" width="4" ${bg(L.accent)} ${s(`width:4px;${fill(L.accent)};font-size:1px;line-height:1px`)}>&nbsp;</td><td class="text" ${s(`padding:2px 0 2px 14px;${type(short ? 15 : 16, short ? 22 : 25, 400, L.text)};word-wrap:break-word`)}>${a.note}</td></tr></table>
` : ""}<table ${TABLE} width="100%" ${s("margin:6px 0 0")}>${a.needs.map(n => html`<tr><td width="30" valign="top" ${s(`width:30px;padding:${short ? 10 : 15}px 0 0`)}><table ${TABLE}><tr><td class="tick" width="14" height="14" ${s(`width:14px;height:14px;border:2px solid ${L["text-dim"]};border-radius:4px;font-size:1px;line-height:14px`)}>&nbsp;</td></tr></table></td>
<td valign="top" ${s(`padding:${short ? 8 : 12}px 0 0`)}><p class="text" ${s(`margin:0;${type(short ? 15 : 16, 23, 600, L.text)}`)}>${n.label}</p>${short ? "" : html`<p class="soft" ${s(`margin:0;${type(15, 22, 400, L["text-soft"])}`)}>${n.how}</p>`}</td></tr>
`)}</table>
`;
}

// The post as the Board shows it: its number and title, what happened to it
// (in a letter of several) or what is asked of it, and where it is; bare: its
// title alone
function postBox(r, code, first) {
  const cur = STEPS.indexOf(r.status), v = versionOf(r);
  const mark = i => html`<td class="${i <= cur ? "on" : "off"}" width="19%" height="8" ${bg(i <= cur ? L.accent : L.track)} ${s(`height:8px;${i <= cur ? fill(L.accent) : `background:${L.track}`};border-radius:2px;font-size:1px;line-height:8px`)}>&nbsp;</td>`;
  const gap = html`<td width="1%" ${s("font-size:1px;line-height:8px")}>&nbsp;</td>`;
  const line = html`<p class="text" ${s(`margin:0;${type(16, 23, 600, L.text)};word-wrap:break-word`)}><span class="dim" ${s(`font-weight:400;color:${L["text-dim"]}`)}>#${r.id}</span> ${r.title}</p>
`;
  const step = html`${trIn(code, STATUS[r.status] || STATUS.new)}${v ? " " + v : ""}`;
  return html`<table ${TABLE} width="100%"${first ? "" : raw(` style="margin:12px 0 0"`)}><tr><td class="post" ${bg(L.ground)} ${s(`padding:16px;background:${L.ground};border:1px solid ${L.edge};border-radius:9px`)}>
${line}${r.bare ? "" : html`${r.ask ? html`<p class="soft" ${s(`margin:6px 0 0;${type(15, 22, 400, L["text-soft"])}`)}>${r.ask.lead}</p>
${askList(r.ask, true)}` : ""}${(r.news || []).map(t => html`<p class="soft" ${s(`margin:6px 0 0;${type(15, 22, 400, L["text-soft"])};word-wrap:break-word`)}>${t}</p>
`)}${cur < 0 ? "" : html`<table ${TABLE} width="100%" ${s("margin:14px 0 0")}><tr>${STEPS.map((k, i) => html`${i ? gap : ""}${mark(i)}`)}</tr></table>
`}<table ${TABLE} width="100%"><tr><td class="text" ${s(`padding:10px 0 0;${type(14, 20, 600, L.text)}`)}>${step}</td>${r.open ? html`<td align="right" ${s("padding:10px 0 0 12px")}><a class="ink" href="${r.link}" ${s(type(14, 20, 600, L["accent-ink"]))}>${r.open}</a></td>`
    : cur < 0 ? "" : html`<td class="dim" align="right" ${s(`padding:10px 0 0 12px;${type(14, 20, 400, L["text-dim"])}`)}>${trIn(code, "step {n} of 5", { n: cur + 1 })}</td>`}</tr></table>
`}</td></tr></table>
`;
}

// news: the one thing it says, and body, the words after it. posts: the
// requests it is about; art: the picture, else the one post's step's. more:
// a line under the posts. ask: what someone asks for, under the post. button: { href, label }.
// after: under the button. foot: the small line under the card.
export function letter({ code, title, news, body = "", posts = [], art = posts.length === 1 && ART[posts[0].status], more = "", ask = null, button, after = "", foot = "", origin = "https://zyperos.com" }) {
  const zy = ASSET_V.mail.zyper;
  return String(html`<!DOCTYPE html>
<html lang="${code}" xmlns:o="urn:schemas-microsoft-com:office:office">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="x-apple-disable-message-reformatting">
<meta name="format-detection" content="telephone=no,date=no,address=no,email=no,url=no">
<meta name="color-scheme" content="light dark">
<meta name="supported-color-schemes" content="light dark">
<title>${title}</title>
${MSO_HEAD}
<style>${PHONE}</style>
<style>${DARK}</style>
</head>
<body class="ground" ${bg(L.ground)} ${s(`margin:0;padding:0;background:${L.ground};-webkit-text-size-adjust:100%`)}>
<table class="ground" ${TABLE} width="100%" ${bg(L.ground)} ${s(`background:${L.ground}`)}><tr><td align="center" ${s("padding:24px 12px 40px")}>
${MSO_OPEN}
<table ${TABLE} width="100%" ${s(`max-width:${WIDTH}px`)}>
<tr><td class="top" ${bg(INK)} ${s(`${fill(INK)};border-radius:14px 14px 0 0`)}><table ${TABLE} width="100%"><tr>
<td class="band" valign="middle" ${s("padding:16px 12px 16px 32px")}><a href="${origin}/board" ${s(`${type(22, 28, 600, D.text)};text-decoration:none`)}>${picture(origin, "wordmark", "ZyperOS")}</a></td>
<td width="${zy.w + 24}" valign="bottom" align="right" ${s(`width:${zy.w + 24}px;padding:16px 24px 0 0`)}>${picture(origin, "zyper", "")}</td>
</tr></table></td></tr>
<tr><td class="card pad" align="left" ${bg(L.surface)} ${s(`padding:32px;background:${L.surface};border:1px solid ${L.edge};border-top:0;border-radius:0 0 14px 14px`)}>
<table ${TABLE} width="100%"><tr>${art ? html`<td width="${ASSET_V.mail[art].w + 16}" valign="top" ${s(`width:${ASSET_V.mail[art].w + 16}px;padding:2px 0 0`)}>${picture(origin, art, "")}</td>` : ""}
<td valign="${art && !body ? "middle" : "top"}"><h1 class="text news" ${s(`margin:0;${type(26, 32, 600, L.text)};letter-spacing:-.4px;word-wrap:break-word`)}>${news}</h1>
${body ? html`<p class="soft" ${s(`margin:6px 0 0;${type(16, 25, 400, L["text-soft"])}`)}>${body}</p>` : ""}</td></tr></table>
<table ${TABLE} width="100%"><tr><td ${s("padding:24px 0 0")}>
${posts.map((p, i) => postBox(p, code, !i))}${more ? html`<p class="soft" ${s(`margin:12px 0 0;${type(15, 22, 400, L["text-soft"])}`)}>${more}</p>
` : ""}${ask ? askList(ask) : ""}<table ${TABLE} ${s(`margin:${ask ? 24 : posts.length ? 20 : 0}px 0 0`)}><tr><td class="btn" align="center" ${bg(L.accent)} ${s(`background:${L.accent};border:1px solid ${L["accent-ink"]};border-radius:12px;mso-padding-alt:14px 26px`)}><a href="${button.href}" ${s(`display:inline-block;padding:14px 26px;${type(16, 20, 600, INK)};text-decoration:none`)}>${button.label}</a></td></tr></table>
${after ? html`<p class="soft" ${s(`margin:24px 0 0;${type(15, 24, 400, L["text-soft"])}`)}>${after}</p>` : ""}</td></tr></table>
</td></tr>
${foot ? html`<tr><td class="dim" align="left" ${s(`padding:16px 4px 0;${type(13, 20, 400, L["text-dim"])}`)}>${foot}</td></tr>` : ""}
</table>
${MSO_CLOSE}
</td></tr></table>
</body>
</html>`);
}
