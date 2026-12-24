// The time zone of who looks at a page, and the days, months and dates of a
// zone. A day on a page is the reader's: at 23:35 in Brasília it is still that
// day, though it is the next one in UTC.
//
// The zone is the browser's: when a person is signed in, the page's script keeps
// its name, and nothing else, in a cookie (public/board/board.js). With none, on
// the first page or for a visitor, it is the one that Cloudflare finds for the
// connection. Else UTC.
//
// A page that is kept for every visitor (cacheKey in src/index.js) is one for
// all zones, so there zone() is UTC. Such a page has no "today" in it: what
// depends on the zone is a <time> that the script writes (src/when.js).
import { context } from "./ctx.js";
import { cookies } from "./http.js";

export const ZONE_COOKIE = "zy_zone";
const DAY = 86400000;

// The runtime's own name for a zone, or null when it knows none by that name.
// What came in the cookie is only asked about: nothing shows it. A name begins
// with a letter: Intl takes "+05:00" too, which is not one
export function okZone(name) {
  if (typeof name !== "string" || name.length > 64 || !/^[A-Za-z][\w+/-]*$/.test(name)) return null;
  try { return new Intl.DateTimeFormat("en", { timeZone: name }).resolvedOptions().timeZone; } catch { return null; }
}
export const pickZone = req => okZone(cookies(req)[ZONE_COOKIE]) || okZone(req.cf && req.cf.timezone) || "UTC";
// This request's zone, found when a page first asks for it
export function zone() {
  const c = context();
  if (!c.req || c.kept) return "UTC";
  return c.zone ??= pickZone(c.req);
}

// What a clock of the zone shows at t, as UTC's milliseconds. One clock for
// each zone, by the runtime's own name, so there are only as many as there are zones
const clocks = new Map();
function wall(t, z) {
  if (!clocks.has(z)) clocks.set(z, new Intl.DateTimeFormat("en-US", { timeZone: z, calendar: "gregory", numberingSystem: "latn", hourCycle: "h23", year: "numeric", month: "numeric", day: "numeric", hour: "numeric", minute: "numeric", second: "numeric" }));
  const p = Object.fromEntries(clocks.get(z).formatToParts(t).map(x => [x.type, Number(x.value)]));
  return Date.UTC(p.year, p.month - 1, p.day, p.hour, p.minute, p.second);
}
// The first moment of a day of the zone. at: 00:00 of that day as UTC's
// milliseconds. The clock can change on the day, so both offsets around it are
// tried and the first moment that is in the day wins: 00:00 itself can be
// skipped, or come twice
function begins(at, z) {
  return Math.min(...[at - DAY, at + DAY].map(x => at - (wall(x, z) - x)).filter(x => wall(x, z) >= at));
}
const parts = (t, z) => { const d = new Date(wall(t, z)); return [d.getUTCFullYear(), d.getUTCMonth(), d.getUTCDate()]; };

// The day and the month that t is in, or one so many before or after it: when it begins
export const dayStart = (t, z, more = 0) => { const [y, m, d] = parts(t, z); return begins(Date.UTC(y, m, d + more), z); };
export const monthStart = (t, z, more = 0) => { const [y, m] = parts(t, z); return begins(Date.UTC(y, m + more, 1), z); };
export const yearOf = (t, z) => parts(t, z)[0];
export const monthOf = (t, z) => parts(t, z)[1];
export const dateOf = (t, z) => parts(t, z)[2];
// How many days of the zone lie between two times: 0 on one day, 1 for yesterday
export const daysAgo = (t, now, z) => { const d = x => Date.UTC(...parts(x, z)); return Math.round((d(now) - d(t)) / DAY); };
// How many of the times fall on each of the last n days, today's last: [{ d: "2026-12-23", n }]
export function byDay(times, now, z, n = 7) {
  const days = Array.from({ length: n }, (_, i) => dayStart(now, z, i + 1 - n)), out = days.map(at => ({ d: new Date(Date.UTC(...parts(at, z))).toISOString().slice(0, 10), n: 0 })), end = dayStart(now, z, 1);
  for (const t of times) { const i = t < end ? days.findLastIndex(at => t >= at) : -1; if (i >= 0) out[i].n++; }
  return out;
}
