// When something happened, as the Board shows it: the day and the time in
// UTC, with the year when it is not this one ("5 Jan, 09:07 UTC"), as the
// page's language writes a date. The page's script writes it again in the
// reader's own time zone (public/board/board.js, clocks); this is what a page
// with no script keeps
import { html } from "./http.js";
import { lang, locale } from "./i18n.js";

export function when(t, code = lang()) {
  const d = new Date(t), year = d.getUTCFullYear() !== new Date().getUTCFullYear();
  return d.toLocaleString(locale(code), { day: "numeric", month: "short", ...(year ? { year: "numeric" } : {}), hour: "2-digit", minute: "2-digit", timeZone: "UTC" }) + " UTC";
}
// The same, in a <time> tag a browser and a screen reader can read. data-clock
// says that it holds a clock time: a tag with an age ("3 hours") has none
export const timeTag = t => html`<time datetime="${new Date(t).toISOString()}" data-clock>${when(t)}</time>`;
