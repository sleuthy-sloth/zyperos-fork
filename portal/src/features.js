// The Control Room's feature table: every feature on every handheld, from the
// repository's own docs/feature-matrix.json (tools/feature-matrix.py writes it
// and make check-feature-matrix keeps it true). Nothing of it is typed here: a
// new handheld, a new feature or a proven test shows when main has it.
//
// It costs no read of the database. The file is asked of GitHub once for each
// merge to main and kept in the Worker's cache, by the newest merge's number,
// which the page has already; what is in work comes from the open pull
// requests and the items the page has read for its line.
//
// The Control Room's page has the panel's frame only, with the table's
// address and its version: the page and its alarms never wait for GitHub, and
// the page's read of itself each minute does not carry the table. The table
// comes from its own address (featuresData), and an open page asks for it
// again only when its version moved: a merge to main, a pull request opened or
// merged, an item's state, a press of Works, a new test build.
import { html } from "./http.js";
import { cmpVersion } from "./plans.js";
import { tr, lang } from "./i18n.js";
import { ASSET_V } from "./gen/assets.js";

const FORM = 2, DAY = 86400;
const PATH = "/contents/docs/feature-matrix.json?ref=main";
export async function featureFile(env, merge) {
  const repo = env.REPO || "tarikbc/ZyperOS", key = `https://zyperos.com/board/kept/feature-matrix?form=${FORM}&merge=${merge || 0}`;
  try {
    const kept = await caches.default.match(key);
    if (kept) return await kept.json();
    // GitHub's API, not its raw files: those are minutes behind a merge
    const r = await fetch((env.FEATURES_AT || `https://api.github.com/repos/${repo}`) + PATH, { signal: AbortSignal.timeout(Number(env.GITHUB_TIMEOUT_MS) || 5000),
      headers: { ...(env.GITHUB_TOKEN ? { Authorization: "Bearer " + env.GITHUB_TOKEN } : {}), Accept: "application/vnd.github.raw+json", "User-Agent": "zyper-board" } });
    if (!r.ok) return null;
    const text = await r.text(), file = JSON.parse(text);
    if (file.form !== FORM) return null;
    await caches.default.put(key, new Response(text, { headers: { "content-type": "application/json", "cache-control": `max-age=${DAY}` } }));
    return file;
  } catch (e) { console.error("control room: the feature table", e && e.message || e); return null; }
}

// A link's address, its words and how it stands. live: work goes on there;
// said: how many pressed Works on the item
function linkOf(link, env, open, items, said) {
  const [where, n] = link.split("/");
  // A feature with no pull request yet is made on a branch, which nothing here can ask about: it is in work
  if (where === "branch") { const name = link.slice(7); return { href: `https://github.com/${env.REPO || "tarikbc/ZyperOS"}/tree/${name}`, text: name, live: true, says: tr("in progress") }; }
  if (where === "pull") {
    const p = open.get(Number(n));
    return { href: `https://github.com/${env.REPO || "tarikbc/ZyperOS"}/pull/${n}`, text: tr("Pull request #{n}", { n }), live: !!p, says: p ? (p.draft ? tr("draft") : tr("open")) : "" };
  }
  const it = items.get(Number(n)), live = !!it && (it.status === "progress" || it.prs.some(p => p.state === "open" || p.state === "draft"));
  const yes = said.get(Number(n)) || 0;
  return { href: `/board/${n}`, text: tr("Item #{n}", { n }), live, said: yes, says: yes ? tr("{n} say it works", { n: yes }) : live ? tr("in progress") : "" };
}
// The file and the Board's own state as what the page draws. room is the
// Control Room's (src/control-room.js)
export function model(file, room, env = {}) {
  const open = new Map(room.pulls.map(p => [p.n, p])), items = new Map(room.items.map(it => [it.id, it])), said = new Map(room.said || []);
  // A version that somebody can have on a card: a release, or its test build
  const out = v => !v || (room.final && cmpVersion(v, room.final) <= 0) || (v === room.version && !!room.by.tests.f.rc);
  const since = new Map(file.handhelds.map(h => [h.id, h.since]));
  const kindOf = (c, waits, links) => {
    switch (c.state) {
      case "works": case "part": return "works";
      case "none": case "choice": return "no";
      // Somebody tried it and said so on its item: a person reads it and changes the table
      case "untried": return links.some(l => l.said) ? "said" : waits ? "build" : "today";
      case "waiting": if (links.some(l => l.said)) return "said"; break;
      // A feature that is not in main yet (config/feature-coming): somebody tried it on this handheld and
      // its record says so; or it is in work while its pull request is open or it is on a branch, and
      // once that is merged it waits for a build
      case "tried": return "said";
      case "coming": return links.some(l => l.live) ? "work" : "build";
    }
    return links.some(l => l.live) ? "work" : c.state === "waiting" ? "build" : "unbuilt";
  };
  const rows = file.rows.map(r => ({ id: r.id, group: r.group, name: r.name, rule: r.rule, how: r.how || [], ...(r.keep ? { keep: true } : {}), ...(r.coming ? { coming: true } : {}), cells: r.cells.flatMap(c => {
    const links = (c.links || []).map(l => linkOf(l, env, open, items, said)), sets = new Map();
    // The handhelds of one entry can wait for different versions
    for (const h of c.on) { const v = [r.since, since.get(h)].find(x => !out(x)) || "", k = c.state === "untried" ? v : ""; sets.set(k, [...(sets.get(k) || []), h]); }
    return [...sets].map(([v, on]) => ({ on, state: c.state, kind: kindOf(c, v, links), text: c.text || "", why: c.why || "", ...(v ? { since: v } : {}), links }));
  }) }));
  return { handhelds: file.handhelds.map(({ id, name, short }) => ({ id, name, short })), rows, words: words() };
}
const words = () => ({
  open: tr("Open work"), said: tr("A tester says it works"), today: tr("Ready to test"), build: tr("Needs a test build"), work: tr("In work"), unbuilt: tr("Not built yet"), works: tr("Works"), no: tr("Hardware cannot, or left out"), cannot: tr("The hardware cannot"), choice: tr("Left out on purpose"),
  filter: tr("Show"), pick: tr("Handheld"), hint: tr("Press a square for its reason, or a handheld for its list."), rest: tr("{n} more features have no open work."), every: tr("Show every feature"), onlyOpen: tr("Show open work only"),
  all: tr("All handhelds"), of: tr("{a} of the {b} features it can have work."), nothing: tr("Nothing here."), others: tr("The other handhelds"), elsewhere: tr("It works on every other handheld."), rule: tr("How the table knows"),
  closeSaid: tr("Somebody pressed Works on its item. Read what they wrote, then change the table."), closeTried: tr("Somebody tried it on this handheld. It joins the table when it is in main."), folded: tr("No open work:"),
  closeToday: tr("It is on. Anyone who has the handheld can try it and say so on the Board."), closeSince: tr("It comes with {v}. Anyone who has the handheld can try it on that test build."),
  closeBuild: tr("It needs a test build. Then somebody who has the handheld tries it."), closeWork: tr("Somebody works on it. Then somebody who has the handheld tries it."), closeUnbuilt: tr("It has to be built first. Then somebody who has the handheld tries it."),
});

// What the table is made of, in a few letters: an open page asks for the
// table again when this moves, and its address with it is kept by the browser
function version(room) {
  const of = JSON.stringify([room.newestMerge, room.pulls.map(p => [p.n, p.draft ? 1 : 0]), room.items.map(it => [it.id, it.status, (it.prs || []).map(p => p.state)]),
    room.said || [], room.final, room.version, !!room.by.tests.f.rc, ASSET_V.featuresJs, lang()]);
  let h = 2166136261, g = 3141592653;
  for (let i = 0; i < of.length; i++) { h = Math.imul(h ^ of.charCodeAt(i), 16777619); g = Math.imul(g ^ of.charCodeAt(i), 2246822519); }
  return (h >>> 0).toString(36) + (g >>> 0).toString(36);
}
export const FEATURES_AT = "/board/control-room/features";
// The panel's frame in the Control Room's page: public/board/features.mjs fills it
export function featuresPanel(room) {
  return html`<section class="panel feats" id="features" data-src="${FEATURES_AT + "?v=" + version(room)}" data-none="${tr("GitHub did not give the feature table.")}"><div class="fhd"><h2>${tr("Features")}</h2><p></p></div>
<div class="fbody"></div></section>`;
}
// The table as data, for the panel: its line under the heading and what the
// page draws. null where GitHub did not give the file
export async function featuresData(room, env) {
  const file = await featureFile(env, room.newestMerge);
  if (!file) return null;
  const m = model(file, room, env);
  return { v: version(room), note: tr("{a} features on {b} handhelds, as main has them.", { a: m.rows.length, b: m.handhelds.length }), model: m };
}
// For the Control Room's words (the MCP's tool): the squares a tester
// confirmed, which wait for a person to change the table
export async function confirmed(room, env) {
  const file = await featureFile(env, room.newestMerge);
  if (!file) return [];
  const m = model(file, room, env), short = new Map(m.handhelds.map(h => [h.id, h.short]));
  return m.rows.flatMap(r => r.cells.filter(c => c.kind === "said").map(c => ({ feature: r.name, handhelds: c.on.map(h => short.get(h)), items: c.links.filter(l => l.said).map(l => l.href) })));
}
// Outside what the page reads again each minute
export const featuresAssets = () => html`<link rel="stylesheet" href="${"/board/features.css?v=" + ASSET_V.featuresCss}"><script type="module" src="${"/board/features.mjs?v=" + ASSET_V.featuresJs}"></script>`;
