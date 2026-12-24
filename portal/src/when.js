// When something happened, as the Board shows it: the day and the time in
// UTC, with the year when it is not this one ("5 Jan, 09:07 UTC"), as the
// page's language writes a date. The page's script writes it again in the
// reader's own time zone (public/board/board.js, clocks); this is what a page
// with no script keeps
import { html } from "./http.js";
import { lang, locale, tr } from "./i18n.js";
import { context } from "./ctx.js";
import { zone, daysAgo } from "./zone.js";

export function when(t, code = lang()) {
  const d = new Date(t), year = d.getUTCFullYear() !== new Date().getUTCFullYear();
  return d.toLocaleString(locale(code), { day: "numeric", month: "short", ...(year ? { year: "numeric" } : {}), hour: "2-digit", minute: "2-digit", timeZone: "UTC" }) + " UTC";
}
// The same, in a <time> tag a browser and a screen reader can read. data-clock
// says that it holds a clock time: a tag with an age ("3 hours") has none
export const timeTag = t => html`<time datetime="${new Date(t).toISOString()}" data-clock>${when(t)}</time>`;
// A day only, with no clock ("23 Dec 2026"), in the reader's zone (src/zone.js)
export const dateSay = (t, o = {}) => new Date(t).toLocaleDateString(locale(lang()), { day: "numeric", month: "short", timeZone: zone(), ...o });
// How many days ago, by the reader's days: "today", "yesterday". A page that is
// kept for every visitor says the day and the time, which are true in any zone,
// and the script puts the words there (ZB.dayWords)
export const dayTag = t => { const d = daysAgo(t, Date.now(), zone());
  return html`<time datetime="${new Date(t).toISOString()}" data-day>${context().kept ? when(t) : d <= 0 ? tr("today") : d === 1 ? tr("yesterday") : tr("{n} days ago", { n: d })}</time>`; };
