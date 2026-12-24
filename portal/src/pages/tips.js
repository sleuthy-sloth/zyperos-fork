// The owner's tips page (src/tips.js reads the tables and says who may look):
// what came in, how it moves, and every tip. Pure: rows in, HTML out. A
// payment is a tip, or a later month of a monthly one: the money counts each
// payment, the number of tips does not.
//
// No sum ever adds two currencies: each has its own figure and its own graph,
// on its own scale. A refunded tip is in the list and in no sum. A tip whose
// day is not known is in the sums and in no graph. Days and months are those of
// the zone z, the reader's (src/zone.js).
import { html, raw } from "../http.js";
import { zyperSide } from "./zyper.js";
import { dayStart, monthStart, yearOf, monthOf, dateOf } from "../zone.js";

const DAY = 86400000;
export const DAYS = 31;            // the graph by days: a month and today
const MONTHS = 24, LIST = 40;      // the graph by months at most; the list before "Show all"
const PLOT = 132;                  // px, a graph's height (board.css .td-plot)

// Yen, won and dong have no smaller unit
const WHOLE = new Set(["jpy", "krw", "vnd", "clp"]);
export const major = (amount, currency) => WHOLE.has(currency) ? amount : amount / 100;
// "R$20", "$12.50": cents only where there are some
export const cash = (amount, currency) => {
  const v = major(amount, currency), d = Number.isInteger(v) ? 0 : 2;
  return new Intl.NumberFormat("en", { style: "currency", currency: currency.toUpperCase(), minimumFractionDigits: d, maximumFractionDigits: d }).format(v);
};
const nameOf = c => new Intl.DisplayNames(["en"], { type: "currency" }).of(c.toUpperCase());
const date = (t, z, o) => new Date(t).toLocaleDateString("en-GB", { timeZone: z, ...o });
const day = (t, z) => date(t, z, { day: "numeric", month: "short" }), monthName = (t, z) => date(t, z, { month: "long" });
const many = (n, one, more = one + "s") => `${n.toLocaleString("en")} ${n === 1 ? one : more}`;
const sum = l => l.reduce((n, r) => n + r.amount, 0);
// The middle one: one big tip does not move it. Fewer than three say nothing
export const usual = l => { if (l.length < 3) return null; const v = l.map(r => r.amount).sort((a, b) => a - b), m = v.length >> 1; return v.length % 2 ? v[m] : Math.round((v[m - 1] + v[m]) / 2); };

// Every number of the page, from the rows. The currency with the most tips is
// first: amounts of two currencies cannot be put in order
export function tipNumbers(rows, now, z) {
  const live = rows.filter(r => !r.refunded_at), dated = live.filter(r => r.day_known), tips = live.filter(r => !r.later);
  const start = monthStart(now, z), before = monthStart(now, z, -1);
  // The same days of last month: up to this time of the same day in it, or its end
  const same = Math.min(dayStart(before, z, dateOf(now, z) - 1) + (now - dayStart(now, z)), start);
  const by = new Map();
  for (const r of rows) by.set(r.currency, [...(by.get(r.currency) || []), r]);
  const currencies = [...by].map(([code, all]) => {
    const l = all.filter(r => !r.refunded_at), own = l.filter(r => !r.later), d = l.filter(r => r.day_known), last = d.filter(r => r.paid_at >= before && r.paid_at < start);
    return { code, n: own.length, total: sum(l), usual: usual(own), most: Math.max(0, ...own.map(r => r.amount)), refunded: sum(all.filter(r => r.refunded_at)),
      month: sum(d.filter(r => r.paid_at >= start)), last: sum(last), same: sum(last.filter(r => r.paid_at < same)) };
  }).sort((a, b) => b.n - a.n || (a.code < b.code ? -1 : 1));
  const stripe = tips.filter(r => r.stripe);
  return { currencies, n: tips.length, monthly: tips.filter(r => r.monthly).length, later: live.length - tips.length, refunded: rows.length - live.length, noDay: live.length - dated.length,
    first: dated.length ? Math.min(...dated.map(r => r.paid_at)) : null,
    monthN: tips.filter(r => r.day_known && r.paid_at >= start).length,
    // An answered page was opened. seen_at 0: from before the openings were kept
    page: { n: stripe.length, opened: stripe.filter(r => r.seen_at > 0 || r.answered_at).length, answered: stripe.filter(r => r.answered_at).length,
      unknown: stripe.filter(r => r.seen_at === 0 && !r.answered_at).length, none: stripe.filter(r => r.no_ref && r.seen_at !== 0).length } };
}

// ---- the graph

// The columns: [start, end, label under it, name in full]
function spans(by, now, first, z) {
  if (by === "days") {
    return Array.from({ length: DAYS }, (_, i) => { const back = DAYS - 1 - i, at = dayStart(now, z, -back); return { at, end: dayStart(now, z, 1 - back), label: back % 7 ? "" : back ? day(at, z) : "Today", name: date(at, z, { weekday: "long", day: "numeric", month: "long" }) }; });
  }
  const since = first ?? now, has = (yearOf(now, z) - yearOf(since, z)) * 12 + monthOf(now, z) - monthOf(since, z) + 1;
  const n = Math.min(MONTHS, Math.max(6, has));
  return Array.from({ length: n }, (_, i) => { const back = n - 1 - i, at = monthStart(now, z, -back), jan = monthOf(at, z) === 0;
    return { at, end: monthStart(now, z, 1 - back), label: n > 8 && back % 2 ? "" : date(at, z, { month: "short" }).slice(0, 3) + (jan ? ` ${date(at, z, { year: "numeric" })}` : ""), name: date(at, z, { month: "long", year: "numeric" }) + (back ? "" : ", so far") }; });
}
// The scale's top: a round number, with a round half
const roundTop = v => { const p = 10 ** Math.floor(Math.log10(v)); return [1, 2, 4, 6, 8, 10].map(k => k * p).find(k => k >= v); };

// One currency: what came in at each step, or the running total
function graph(cur, live, cols, total) {
  const mine = live.filter(r => r.currency === cur.code && r.day_known), from = cols[0].at;
  let run = sum(mine.filter(r => r.paid_at < from));
  const c = cols.map(s => { const l = mine.filter(r => r.paid_at >= s.at && r.paid_at < s.end).sort((a, b) => a.paid_at - b.paid_at); run += sum(l); return { ...s, l, v: sum(l), run }; });
  const shown = sum(c.flatMap(x => x.l)), unit = WHOLE.has(cur.code) ? 1 : 100;
  const top = roundTop(Math.max(...c.map(x => total ? x.run : x.v), unit) / unit) * unit;
  // Each tip its own block while the smallest is tall enough to see
  const blocks = Math.min(...c.flatMap(x => x.l.map(r => r.amount))) / top * PLOT >= 6;
  const pct = v => +(v / top * 100).toFixed(2), axis = v => major(v, cur.code) < 10000 ? cash(v, cur.code) : new Intl.NumberFormat("en", { style: "currency", currency: cur.code.toUpperCase(), notation: "compact", maximumFractionDigits: 1 }).format(major(v, cur.code));
  const tip = x => html`<span class="tip"><b>${cash(total ? x.run : x.v, cur.code)}</b> ${x.name}${x.l.length ? html`<br>${total ? `${cash(x.v, cur.code)} came in, ` : ""}${many(x.l.length, "payment")}${x.l.length > 1 && x.l.length < 7 ? `: ${x.l.map(r => cash(r.amount, cur.code)).join(", ")}` : ""}` : ""}</span>`;
  const stack = x => blocks ? x.l.map(r => html`<i${r.monthly ? raw(' class="m"') : ""} style="flex:${r.amount} 0 0"></i>`)
    : [["m", x.l.filter(r => r.monthly)], ["", x.l.filter(r => !r.monthly)]].filter(([, l]) => l.length).map(([k, l]) => html`<i${k ? raw(' class="m"') : ""} style="flex:${sum(l)} 0 0"></i>`);
  const col = (x, i) => html`<li${i < cols.length / 4 ? raw(' class="s"') : i > cols.length * .75 ? raw(' class="e"') : ""}>${x.v || total ? html`<span class="td-c" tabindex="${x.v ? 0 : -1}">${total ? html`<b style="bottom:${pct(x.run)}%"></b>` : html`<span style="height:${pct(x.v)}%">${stack(x)}</span>`}</span>${tip(x)}` : ""}${x.label ? html`<small>${x.label}</small>` : ""}</li>`;
  const line = () => { const w = 100 / c.length; let d = ""; c.forEach((x, i) => { d += `${i ? "V" : "M0 "}${100 - pct(x.run)}H${+((i + 1) * w).toFixed(3)}`; });
    return html`<svg class="td-line" viewBox="0 0 100 100" preserveAspectRatio="none" aria-hidden="true"><path class="a" d="${d}V100H0z"/><path class="l" d="${d}"/></svg>`; };
  return html`<figure class="td-g"><figcaption><b>${nameOf(cur.code)}${total ? ", running total" : ""}</b><span>${total ? `${cash(c[c.length - 1].run, cur.code)} in all` : shown ? `${cash(shown, cur.code)} in this graph` : "None in this graph"}</span></figcaption>
<div class="td-plot"><div class="y" style="bottom:100%"><span>${axis(top)}</span></div><div class="y" style="bottom:50%"><span>${axis(top / 2)}</span></div><div class="y" style="bottom:0"><span>${axis(0)}</span></div>${total ? line() : ""}<ol class="${cols.length > 24 ? "td-cols thin" : "td-cols"}">${c.map(col)}</ol></div></figure>`;
}

// The same numbers as rows, for who reads no graph
const table = (have, live, cols) => html`<details class="td-table"><summary>As a table</summary><div class="scroll"><table><thead><tr><th scope="col">When</th>${have.map(c => html`<th scope="col">${c.code.toUpperCase()}</th>`)}<th scope="col">Payments</th></tr></thead>
<tbody>${cols.map(s => ({ s, l: live.filter(r => r.day_known && r.paid_at >= s.at && r.paid_at < s.end) })).filter(x => x.l.length).reverse().map(({ s, l }) => html`<tr><th scope="row">${s.name}</th>${have.map(c => { const v = sum(l.filter(r => r.currency === c.code)); return html`<td>${v ? cash(v, c.code) : ""}</td>`; })}<td>${l.length}</td></tr>`)}</tbody></table></div></details>`;

// ---- the page's parts

const figures = l => html`<div class="td-fig">${l.map(x => html`<b>${x}</b>`)}</div>`;
const nth = d => d + (d % 10 === 1 && d !== 11 ? "st" : d % 10 === 2 && d !== 12 ? "nd" : d % 10 === 3 && d !== 13 ? "rd" : "th");
// This month beside the same days of the last one, to its last day when it is
// the shorter one, and all of it
const month = c => html`${cash(c.month, c.code)}${c.month === c.same ? "" : html` <i class="${c.month > c.same ? "up" : "down"}" role="img" aria-label="${c.month > c.same ? "more than last month" : "less than last month"}"></i>`}`;
const sums = (l, k) => l.map(c => cash(c[k], c.code)).join("\u00a0· ");
const strip = (n, now, have, z) => html`<section class="td-top">
<div class="cell"><h2>All money in</h2>${figures(have.map(c => cash(c.total, c.code)))}<p>${n.first ? `Since ${date(n.first, z, { day: "numeric", month: "long", year: "numeric" })}` : "No day is known"}${n.refunded ? `. ${many(n.refunded, "refund")} left out` : ""}.</p></div>
<div class="cell"><h2>${monthName(now, z)} so far</h2>${figures(have.map(month))}<p>${monthName(monthStart(now, z, -1), z)} by the ${nth(Math.min(dateOf(now, z), dateOf(monthStart(now, z) - 1, z)))}: ${sums(have, "same")}</p><p>All of ${monthName(monthStart(now, z, -1), z)}: ${sums(have, "last")}</p></div>
<div class="cell"><h2>Tips</h2>${figures([n.n.toLocaleString("en")])}<p>${n.monthN ? `${n.monthN} in ${monthName(now, z)}. ` : ""}${have.some(c => c.usual) ? `The usual one: ${have.filter(c => c.usual).map(c => cash(c.usual, c.code)).join(", ")}.` : "Too few yet to say what is usual."}</p></div>
<div class="cell"><h2>One-time and monthly</h2>${figures([html`${n.n - n.monthly} <small>one-time</small>`, html`${n.monthly} <small>monthly</small>`])}<span class="td-split" aria-hidden="true">${n.n - n.monthly ? html`<i style="flex:${n.n - n.monthly} 0 0"></i>` : ""}${n.monthly ? html`<i class="m" style="flex:${n.monthly} 0 0"></i>` : ""}</span><p>${!n.monthly ? "Nobody gives each month yet." : n.later ? `${many(n.later, "later month")} paid so far.` : "No later month is paid yet."}</p></div>
</section>`;

const level = (label, a, b) => html`<li><span>${label}</span><b>${a} of ${b}</b><span class="td-lv" aria-hidden="true">${Array.from({ length: 10 }, (_, i) => html`<i${b && i < Math.round(a / b * 10) ? raw(' class="f"') : ""}></i>`)}</span></li>`;
const thanks = p => html`<section class="panel"><h2>The thank-you page</h2>${p.n ? html`<ul class="td-levels">${level("Opened it", p.opened, p.n)}${level("Answered it", p.answered, p.n)}</ul>
<p class="small">Of ${many(p.n, "tip")} that came through Stripe.${p.unknown ? ` For ${p.unknown} of them nobody knows if the page was opened: that was not counted then.` : ""}${p.none ? ` ${p.none} came without this site's cookie, so the page could not open for them.` : ""}</p>` : html`<p class="small">No tip came through Stripe yet.</p>`}</section>`;

const byCurrency = n => html`<section class="panel"><h2>By currency</h2><div class="scroll"><table class="td-cur"><thead><tr><th scope="col">Currency</th><th scope="col">Tips</th><th scope="col">Usual</th><th scope="col">Biggest</th><th scope="col">In all</th></tr></thead><tbody>
${n.currencies.map(c => html`<tr><th scope="row">${c.code.toUpperCase()}</th><td>${c.n}</td><td>${c.usual ? cash(c.usual, c.code) : "–"}</td><td>${cash(c.most, c.code)}</td><td><b>${cash(c.total, c.code)}</b></td></tr>${c.refunded ? html`<tr class="r"><th scope="row" colspan="4">Refunded</th><td>${cash(c.refunded, c.code)}</td></tr>` : ""}`)}</tbody></table></div>${n.currencies.some(c => c.n && !c.usual) ? html`<p class="small">The usual one is the middle tip. It needs three.</p>` : ""}</section>`;

const act = (r, to, word, cls = "") => html`<form method="post" action="${`/board/inbox/tips/${r.id}`}"><button class="btn small ${cls}" name="to" value="${to}">${word}</button></form>`;
const STATE = { asked: ["progress", "Waits for you"], shown: ["accepted", "Can show"], hidden: ["new", "Hidden"], refunded: ["new", "Refunded"] };
function row(r, z, asks) {
  const s = r.refunded_at ? "refunded" : r.state, who = r.anonymous ? "Anonymous" : r.state === "private" ? "Private" : r.name;
  const more = r.later ? "A later month of a monthly tip." : r.words || (r.state === "private" && r.stripe ? r.answered_at ? "Asked to keep it private, or sent no name." : "Did not answer the thank-you page." : "");
  return html`<li class="${r.name && !r.anonymous && r.state !== "private" ? "td-r" : "td-r q"}${r.refunded_at ? " gone" : ""}"><span class="d">${r.day_known ? day(r.paid_at, z) : "Day not known"}</span><span class="w"><b>${who}</b>${more ? html`<small>${more}</small>` : ""}</span>
<span class="a"><b>${cash(r.amount, r.currency)}</b>${r.monthly ? html`<small>monthly</small>` : ""}</span><span class="s">${s === "private" || (r.later && s !== "refunded") ? "" : html`<span class="chip ${STATE[s][0]}">${STATE[s][1]}</span>`}</span>
<span class="td-do">${r.refunded_at || r.later || r.state === "private" ? "" : r.state === "shown" ? act(r, "hidden", "Hide") : r.state === "hidden" ? act(r, "shown", "Show it") : asks === true ? html`${act(r, "shown", "Show it", "pri")}${act(r, "hidden", "Do not show")}` : ""}</span></li>`;
}

const waiting = (l, z) => l.length ? html`<section class="panel td-wait"><h2>${l.length === 1 ? "A name waits for you" : `${l.length} names wait for you`}</h2><ul class="td-list">${l.map(r => row(r, z, true))}</ul></section>` : "";

// Each month with its own sums; the tips with no known day are last
function list(rows, all, n, by, z) {
  const l = [...rows].sort((a, b) => b.day_known - a.day_known || b.paid_at - a.paid_at || b.id - a.id), shown = all ? l : l.slice(0, LIST), groups = [];
  for (const r of shown) { const k = r.day_known ? monthStart(r.paid_at, z) : 0; if (!groups.length || groups[groups.length - 1].k !== k) groups.push({ k, l: [] }); groups[groups.length - 1].l.push(r); }
  const total = k => n.currencies.map(c => [c.code, sum(rows.filter(r => !r.refunded_at && r.currency === c.code && (k ? r.day_known && monthStart(r.paid_at, z) === k : !r.day_known)))]).filter(([, v]) => v).map(([c, v]) => cash(v, c)).join("\u00a0· ");
  return html`<section class="panel" id="all"><h2>Every tip</h2>${groups.map(g => html`<h3><span>${g.k ? date(g.k, z, { month: "long", year: "numeric" }) : "Day not known"}</span><span>${total(g.k)}</span></h3><ul class="td-list">${g.l.map(r => row(r, z))}</ul>`)}
${shown.length < l.length ? html`<a class="btn small td-more" href="?by=${by}&amp;all=1#all">Show all ${l.length.toLocaleString("en")}</a>` : ""}</section>`;
}

const leaves = n => html`<section class="panel"><h2>What these numbers leave out</h2><ul class="td-notes">
<li>Stripe's fee. Every amount is what the person paid, not what reached your bank.</li>
${n.monthly && !n.later ? html`<li>The later months of a monthly tip, until Stripe sends invoice.paid to the Board.</li>` : ""}
${n.noDay ? html`<li>${many(n.noDay, "tip")} with no known day: in the sums, not in the graph.</li>` : ""}</ul></section>`;

// tips and months: every row of the two tables. by: "days" or "months"; none is
// the one that fits. all: the whole list. setup: what the forms under it need
export function tipsBody(tips, months, { now, zone: z = "UTC", by, all = false, setup }) {
  const of = new Map(tips.map(r => [r.id, r]));
  const rows = [...tips, ...months.map(m => { const t = of.get(m.tip_id); return { ...m, id: t.id, later: true, monthly: 1, day_known: 1, name: t.name, anonymous: t.anonymous, state: t.state }; })], extra = formsPart(setup);
  const n = tipNumbers(rows, now, z), live = rows.filter(r => !r.refunded_at), paid = n.currencies.filter(c => c.total), have = paid.length ? paid : n.currencies;
  if (!["days", "months"].includes(by)) by = n.first && now - n.first > 92 * DAY ? "months" : "days";
  const head = html`<div class="td-head"><div><h1>Tips</h1><p class="sub">Only you see this page.</p></div>${rows.length ? zyperSide("stand") : ""}</div>`;
  if (!rows.length) return html`<div class="td">${head}<section class="panel td-none">${zyperSide("fly")}<h2>No tip yet</h2><p class="sub">The first one shows here as soon as Stripe says that it is paid.</p><a class="btn" href="https://zyperos.com/tip/">See the tip page</a></section><div class="td-foot">${extra}</div></div>`;
  const cols = spans(by, now, n.first, z), older = live.filter(r => r.day_known && r.paid_at < cols[0].at).length, tab = (id, word) => html`<a href="?by=${id}"${by === id ? raw(' aria-current="true"') : ""}>${word}</a>`;
  const graphs = html`<div class="td-graphs">${have.map(c => [false, true].map(total => graph(c, live, cols, total)))}</div>`;
  return html`<div class="td">${head}${strip(n, now, have, z)}${waiting(tips.filter(r => r.state === "asked" && !r.refunded_at), z)}
<div class="td-grid"><section class="panel"><div class="td-gh"><h2>Money over time</h2>${live.some(r => r.monthly) ? html`<span class="td-key"><span><i></i>One-time</span><span><i class="m"></i>Monthly</span></span>` : ""}<nav class="td-by" aria-label="The graph's time">${tab("days", "31 days")}${tab("months", "Months")}</nav></div>
${graphs}
${older ? html`<p class="small">${many(older, "payment")} ${older === 1 ? "is" : "are"} older than this graph.${by === "days" ? ` Months has ${older === 1 ? "it" : "them"}.` : ""}</p>` : ""}${table(have, live, cols)}</section>
<div class="td-side">${byCurrency(n)}${thanks(n.page)}</div></div>
${list(rows, all, n, by, z)}
<div class="td-foot">${leaves(n)}${extra}</div></div>`;
}

// Under it all, small: adding a tip by hand, and what the page needs to work
const formsPart = ({ stripe, role, nameMax, wordsMax }) => html`<details class="panel td-add"><summary>Add an older tip</summary><p class="small">Only after the person agreed to show their name and the amount.</p>
<form class="tipform" method="post" action="/board/inbox/tips"><div class="field"><label for="n">Name</label><input id="n" name="name" maxlength="${nameMax}" required></div>
<div class="field"><label for="a">Amount</label><input id="a" name="amount" type="number" min="1" max="10000" step="0.01" required></div>
<div class="field"><label for="c">Currency</label><select id="c" name="currency"><option>USD</option><option>EUR</option><option>BRL</option></select></div>
<div class="field"><label for="d">Day <span class="opt">Optional</span></label><input id="d" name="day" type="date"></div>
<div class="field"><label for="w">Their words <span class="opt">Optional</span></label><input id="w" name="words" maxlength="${wordsMax}"></div>
<ul class="checks tipchecks"><li><input type="checkbox" id="ok" name="agreed" value="1" required><label for="ok">They agreed</label></li></ul>
<button class="btn pri">Add</button></form></details>
<section class="panel"><h2>Set up</h2><p class="small">Stripe: ${stripe ? "its messages are checked with the secret set here." : "no secret is set yet (STRIPE_WEBHOOK_SECRET), so no tip arrives."}</p>
<p class="small">Discord: ${role ? "the Treat Giver role is made, and the thank-you page offers it." : "the Treat Giver role is not made yet, so the thank-you page does not offer it."}</p>
<form method="post" action="/board/inbox/tips/role"><button class="btn small">${role ? "Check the role" : "Make the role"}</button></form></section>`;
