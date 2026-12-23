// The Control Room's feature table: every feature on every handheld, from the
// repository's own docs/feature-matrix.json (tools/feature-matrix.py writes it
// and make check-feature-matrix keeps it true). Nothing of it is typed here: a
// new handheld, a new feature or a proven test shows when main has it.
//
// It costs no read of the database. The file is asked of GitHub once for each
// merge to main and kept in the Worker's cache, by the newest merge's number,
// which the page has already; what is in work comes from the open pull
// requests and the items the page has read for its line.
import { html, raw } from "./http.js";
import { cmpVersion } from "./plans.js";
import { tr } from "./i18n.js";
import { ASSET_V } from "./gen/assets.js";
import { view } from "../public/board/features.mjs";

const FORM = 1, DAY = 86400;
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

// A link's address, its words and how it stands. live: work goes on there
function linkOf(link, env, open, items) {
  const [where, n] = link.split("/");
  if (where === "pull") {
    const p = open.get(Number(n));
    return { href: `https://github.com/${env.REPO || "tarikbc/ZyperOS"}/pull/${n}`, text: tr("Pull request #{n}", { n }), live: !!p, says: p ? (p.draft ? tr("draft") : tr("open")) : "" };
  }
  const it = items.get(Number(n)), live = !!it && (it.status === "progress" || it.prs.some(p => p.state === "open" || p.state === "draft"));
  return { href: `/board/${n}`, text: tr("Item #{n}", { n }), live, says: live ? tr("in progress") : "" };
}
// The file and the Board's own state as what the page draws. room is the
// Control Room's (src/control-room.js)
export function model(file, room, env = {}) {
  const open = new Map(room.pulls.map(p => [p.n, p])), items = new Map(room.items.map(it => [it.id, it]));
  // A version that somebody can have on a card: a release, or its test build
  const out = v => !v || (room.final && cmpVersion(v, room.final) <= 0) || (v === room.version && !!room.by.tests.f.rc);
  const since = new Map(file.handhelds.map(h => [h.id, h.since]));
  const kindOf = (c, waits, links) => {
    switch (c.state) {
      case "works": case "part": return "works";
      case "none": case "choice": return "no";
      case "untried": return waits ? "build" : "today";
    }
    return links.some(l => l.live) ? "work" : c.state === "waiting" ? "build" : "unbuilt";
  };
  const rows = file.rows.map(r => ({ id: r.id, group: r.group, name: r.name, rule: r.rule, cells: r.cells.flatMap(c => {
    const links = (c.links || []).map(l => linkOf(l, env, open, items)), sets = new Map();
    // The handhelds of one entry can wait for different versions
    for (const h of c.on) { const v = [r.since, since.get(h)].find(x => !out(x)) || "", k = c.state === "untried" ? v : ""; sets.set(k, [...(sets.get(k) || []), h]); }
    return [...sets].map(([v, on]) => ({ on, state: c.state, kind: kindOf(c, v, links), text: c.text || "", why: c.why || "", ...(v ? { since: v } : {}), links }));
  }) }));
  return { handhelds: file.handhelds.map(({ id, name, short }) => ({ id, name, short })), rows, words: words() };
}
const words = () => ({
  open: tr("Open work"), today: tr("Ready to test"), build: tr("Needs a test build"), work: tr("In work"), unbuilt: tr("Not built yet"), works: tr("Works"), no: tr("Hardware cannot, or left out"), cannot: tr("The hardware cannot"), choice: tr("Left out on purpose"),
  filter: tr("Show"), pick: tr("Handheld"), hint: tr("Press a square for its reason, or a handheld for its list."), rest: tr("{n} more features have no open work."), every: tr("Show every feature"), onlyOpen: tr("Show open work only"),
  all: tr("All handhelds"), of: tr("{a} of the {b} features it can have work."), nothing: tr("Nothing here."), others: tr("The other handhelds"), elsewhere: tr("It works on every other handheld."), rule: tr("How the table knows"),
  closeToday: tr("It is on. Anyone who has the handheld can try it and say so on the Board."), closeSince: tr("It comes with {v}. Anyone who has the handheld can try it on that test build."),
  closeBuild: tr("It needs a test build. Then somebody who has the handheld tries it."), closeWork: tr("Somebody works on it. Then somebody who has the handheld tries it."), closeUnbuilt: tr("It has to be built first. Then somebody who has the handheld tries it."),
});

const START = { show: "open", h: "", row: "", cell: "", folds: [] };
export async function featuresPanel(room, env) {
  const file = await featureFile(env, room.newestMerge);
  const head = html`<h2>${tr("Features")}</h2>`;
  if (!file) return html`<section class="panel feats" id="features">${head}<p class="none">${tr("GitHub did not give the feature table.")}</p></section>`;
  const m = model(file, room, env);
  return html`<section class="panel feats" id="features"><div class="fhd">${head}<p>${tr("{a} features on {b} handhelds, as main has them.", { a: m.rows.length, b: m.handhelds.length })}</p></div>
<div class="fbody">${raw(view(m, START))}</div>
<script type="application/json" id="features-data">${raw(JSON.stringify(m).replace(/</g, "\\u003c"))}</script></section>`;
}
// Outside what the page reads again each minute
export const featuresAssets = () => html`<link rel="stylesheet" href="${"/board/features.css?v=" + ASSET_V.featuresCss}"><script type="module" src="${"/board/features.mjs?v=" + ASSET_V.featuresJs}"></script>`;
