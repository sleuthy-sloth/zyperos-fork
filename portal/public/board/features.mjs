// The Control Room's feature table: every feature on every handheld, as HTML.
// The page comes with the panel's frame and the table's address (src/features.js);
// this asks for the table once, draws it, and draws the next views itself, so a
// click asks the Board nothing. The page reads itself again each minute: the
// table is asked for again only when its address, which holds its version, moved. No word of a feature or a handheld is here: they are
// docs/feature-matrix.json's, and the page's own words come with the data.
//
// A cell's kind (kindOf in src/features.js):
//   said     somebody pressed Works on its item: a person changes the table
//   today    on, and nobody has said it works: somebody with one can close it
//   build    waits for a test build that has it, or has it on
//   work     not there yet, and its pull request is open or its item is claimed
//   unbuilt  the handheld could have it, and nobody works on it
//   works    there, all of it or a part
//   no       the hardware cannot, or it is left out on purpose
export const OPEN = ["said", "today", "build", "work", "unbuilt"];
const KINDS = [...OPEN, "works", "no"];
const ESC = { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" };
const esc = v => String(v).replace(/[&<>"']/g, c => ESC[c]);
// The repository's words: `code` in them is code, and they start a sentence
const prose = v => esc(v.charAt(0).toUpperCase() + v.slice(1)).replace(/`([^`]+)`/g, '<code class="in">$1</code>');
const fill = (s, v) => s.replace(/\{(\w+)\}/g, (m, k) => (k in v ? v[k] : m));
const lamp = k => `<i class="fl k-${k}" aria-hidden="true"></i>`;
const fits = (k, show) => (show === "open" ? OPEN.includes(k) : show === "all" || k === show);

// The table by row and handheld, from the file's cells (one for all the
// handhelds that say the same)
function grid(m) {
  const at = new Map();
  for (const r of m.rows) for (const c of r.cells) c.on.forEach(h => at.set(r.id + "/" + h, c));
  return (r, h) => at.get(r.id + "/" + h.id);
}
const count = (m, cell, h, show) => m.rows.filter(r => fits(cell(r, h).kind, show)).length;

// What closes a cell, and who can
function closes(m, c) {
  const w = m.words;
  switch (c.kind) {
    case "said": return esc(c.state === "tried" ? w.closeTried : w.closeSaid);
    case "today": return esc(w.closeToday);
    case "build": return esc(c.since ? fill(w.closeSince, { v: c.since }) : w.closeBuild);
    case "work": return esc(w.closeWork);
    case "unbuilt": return esc(w.closeUnbuilt);
  }
  return "";
}
// A cell's state in the page's words
const says = (m, c) => (c.kind === "works" ? c.text || m.words.works : c.kind === "no" ? (c.state === "choice" ? m.words.choice : m.words.cannot) : m.words[c.kind]);
// The label of a cell pointed at: its handheld and its feature, its state, and
// the reason a press shows, in one line
export function label(m, row, hand) {
  const r = m.rows.find(x => x.id === row), h = m.handhelds.find(x => x.id === hand), c = r && h && grid(m)(r, h);
  return c ? `<div class="ftip" id="ftip" role="tooltip"><b>${esc(h.short)}, <span lang="en">${esc(r.name)}</span></b>${c.kind === "works" && c.text ? `<span lang="en">${prose(c.text)}</span>` : `<span>${esc(says(m, c))}</span>`}${c.why ? `<span class="fwhy" lang="en">${prose(c.why)}.</span>` : ""}</div>` : "";
}
const links = c => (c.links || []).map(l => `<a class="fk${l.live ? " live" : ""}" href="${esc(l.href)}">${esc(l.text)}${l.says ? ` <span>${esc(l.says)}</span>` : ""}</a>`).join("");

// The filters are the key too: each has its mark, its words and its number
function filters(m, u, cell) {
  const w = m.words, of = u.h ? m.handhelds.filter(h => h.id === u.h) : m.handhelds;
  const n = show => of.reduce((a, h) => a + count(m, cell, h, show), 0);
  const one = (show, text) => `<button type="button" class="ff" data-show="${show}" aria-pressed="${u.show === show}">${show === "open" ? "" : lamp(show)}<span>${esc(text)}</span><b>${n(show)}</b></button>`;
  return `<div class="ffs" role="group" aria-label="${esc(w.filter)}">${one("open", w.open)}${OPEN.map(k => one(k, w[k])).join("")}<span class="fgap"></span>${one("works", w.works)}${one("no", w.no)}</div>`;
}
// A handheld's open work, a block for each cell
const stack = (m, cell, h, show) => {
  const list = m.rows.map(r => cell(r, h).kind).filter(k => fits(k, show)).sort((a, b) => KINDS.indexOf(b) - KINDS.indexOf(a));
  return `<span class="fst" aria-hidden="true">${list.map(lamp).join("")}</span>`;
};

// What the files say of each handheld, behind "How the table knows": the
// repository's own words, with its file names
const how = (m, r) => (r.how && r.how.length ? `<dl lang="en">${r.how.map(x => `<dt>${esc(m.handhelds.filter(h => x.on.includes(h.id)).map(h => h.short).join(", "))}</dt><dd>${prose(x.text)}</dd>`).join("")}</dl>` : "");

// A row, opened: the cell that was pressed first, then the row's others
function detail(m, r, u, cell) {
  const w = m.words, picked = m.handhelds.find(h => h.id === u.cell), one = picked && cell(r, picked);
  const said = r.cells.filter(c => c !== one || c.on.length > 1).filter(c => c.kind !== "works" || c.text);
  const names = c => m.handhelds.filter(h => c.on.includes(h.id) && h !== picked).map(h => h.short).join(", ");
  const first = picked ? `<div class="fd1"><h4>${lamp(one.kind)}${esc(picked.name)}<span>${esc(says(m, one))}</span></h4>${one.why ? `<p lang="en">${prose(one.why)}.</p>` : ""}${closes(m, one) ? `<p class="fc">${closes(m, one)}</p>` : ""}${links(one) ? `<p class="fks">${links(one)}</p>` : ""}</div>` : "";
  return `<div class="fd">${first}<div class="fd2"><h4>${esc(picked ? w.others : r.name)}</h4><ul>${said.filter(names).map(c => `<li>${lamp(c.kind)}<div><b>${esc(names(c))}</b>${c.kind === "works" ? ` ${esc(c.text)}.` : c.why ? ` <span lang="en">${prose(c.why)}.</span>` : ""}${links(c) ? ` ${links(c)}` : ""}</div></li>`).join("") || `<li class="none">${esc(w.elsewhere)}</li>`}</ul><details class="fr"><summary>${esc(w.rule)}</summary><p lang="en">${prose(r.rule)}.</p>${how(m, r)}</details></div></div>`;
}

// Every handheld at once: its open work over its column, then the features
function table(m, u, cell) {
  // A row with open work, or one that is always in sight (a port's material); the others are folded,
  // and each group names its own, so that nobody takes a folded feature for a missing one
  const w = m.words, H = m.handhelds, shown = r => r.keep || H.some(h => fits(cell(r, h).kind, u.show)), rows = m.rows.filter(shown);
  const line = r => { const open = u.row === r.id; return `<tr class="${open ? "fo" : ""}"><th scope="row"><button type="button" class="fn" data-row="${r.id}" aria-expanded="${open}" lang="en">${esc(r.name)}</button></th>${H.map(h => {
    const c = cell(r, h), on = open && u.cell === h.id;
    return `<td><button type="button" class="fcell${fits(c.kind, u.show) ? "" : " off"}${on ? " on" : ""}" data-row="${r.id}" data-cell="${h.id}" aria-label="${esc(`${r.name}, ${h.short}: ${w[c.kind]}`)}">${lamp(c.kind)}</button></td>`; }).join("")}</tr>${open ? `<tr class="fx"><td colspan="${H.length + 1}">${detail(m, r, u, cell)}</td></tr>` : ""}`; };
  const body = [...new Set(m.rows.map(r => r.group))].map(g => {
    const all = m.rows.filter(r => r.group === g), away = all.filter(r => !shown(r));
    if (away.length === all.length && u.show !== "open") return "";
    return `<tr class="fg"><th colspan="${H.length + 1}" lang="en">${esc(g)}</th></tr>${all.filter(shown).map(line).join("")}${away.length && u.show === "open" ? `<tr class="fmore"><td colspan="${H.length + 1}"><button type="button" data-show="all"><span>${esc(w.folded)}</span> <span lang="en">${away.map(r => esc(r.name)).join(", ")}</span></button></td></tr>` : ""}`;
  }).join("");
  const rest = m.rows.length - rows.length;
  return `<div class="fmx"><table><thead><tr><th scope="col"><span class="fhint">${esc(w.hint)}</span></th>${H.map(h => `<th scope="col"><button type="button" class="fh" data-hand="${h.id}" title="${esc(h.name)}">${stack(m, cell, h, u.show)}<b>${count(m, cell, h, u.show)}</b><span>${esc(h.short)}</span></button></th>`).join("")}</tr></thead><tbody>${body}</tbody></table>
${rest ? `<p class="frest"><span>${esc(fill(w.rest, { n: rest }))}</span><button type="button" class="btn small" data-show="all">${esc(w.every)}</button></p>` : u.show === "all" ? `<p class="frest"><button type="button" class="btn small" data-show="open">${esc(w.onlyOpen)}</button></p>` : ""}</div>`;
}

// One handheld: what is open first, each with its reason and what closes it
function single(m, u, cell, h) {
  const w = m.words, of = k => m.rows.filter(r => cell(r, h).kind === k), show = u.show === "all" ? "open" : u.show;
  const name = (r, c) => `${esc(r.name)}${c.kind === "works" && c.text ? ` <span>${esc(c.text)}</span>` : ""}`;
  // What is not built is often the longest list: a line each, and its reason when pressed
  const line = r => { const c = cell(r, h); return `<li><details class="fln"><summary lang="en">${name(r, c)}</summary><p lang="en">${prose(c.why)}.</p>${links(c) ? `<p class="fks">${links(c)}</p>` : ""}</details></li>`; };
  const item = r => { const c = cell(r, h); if (c.why && ["unbuilt", "no"].includes(c.kind)) return line(r); return `<li><h5 lang="en">${name(r, c)}</h5>${c.why && c.kind !== "works" ? `<p lang="en">${prose(c.why)}.</p>` : ""}${links(c) ? `<p class="fks">${links(c)}</p>` : ""}</li>`; };
  const part = k => { const list = of(k); return list.length ? `<section class="fs"><h4>${lamp(k)}${esc(w[k])}<b>${list.length}</b></h4><p class="fc">${closes(m, list.every(r => cell(r, h).since === cell(list[0], h).since) ? cell(list[0], h) : { kind: k })}</p><ul>${list.map(item).join("")}</ul></section>` : ""; };
  const fold = k => { const list = of(k); return list.length ? `<details class="ffold fs" data-fold="${k}"${show === k || u.folds.includes(k) ? " open" : ""}><summary>${lamp(k)}${esc(w[k])}<b>${list.length}</b></summary><ul>${list.map(item).join("")}</ul></details>` : ""; };
  const open = OPEN.filter(k => fits(k, show)).map(part).join("");
  return `<div class="fone"><div class="fhead"><h3>${esc(h.name)}</h3><p>${esc(fill(w.of, { a: count(m, cell, h, "works"), b: m.rows.length - count(m, cell, h, "no") }))}</p>${u.h ? `<button type="button" class="btn small fall" data-hand="">${esc(w.all)}</button>` : ""}</div>
<div class="fcols">${open || (OPEN.includes(show) || show === "open" ? `<p class="none">${esc(w.nothing)}</p>` : "")}</div>${show === "open" ? fold("works") + fold("no") : OPEN.includes(show) ? "" : fold(show)}</div>`;
}
const tiles = (m, u, cell, h) => `<div class="ftiles" role="group" aria-label="${esc(m.words.pick)}">${m.handhelds.map(x => `<button type="button" class="ftile" data-hand="${x.id}" aria-pressed="${x === h}"><b>${count(m, cell, x, u.show)}</b><span>${esc(x.short)}</span></button>`).join("")}</div>`;

// u: { show, h, row, cell, folds }: the filter, the one handheld, the open row
// and its cell, and the lists that are unfolded
export function view(m, u) {
  const cell = grid(m), h = m.handhelds.find(x => x.id === u.h);
  // A phone shows one handheld at a time: the one with the most open, until one is picked
  const first = h || [...m.handhelds].sort((a, b) => count(m, cell, b, "open") - count(m, cell, a, "open"))[0];
  return `${h ? "" : `<div class="fmany">${filters(m, u, cell)}${table(m, u, cell)}</div>`}<div class="${h ? "" : "fphone"}">${filters(m, { ...u, h: first.id }, cell)}${tiles(m, u, cell, first)}${single(m, u, cell, first)}</div>`;
}

// ---- in the page: a click draws the next view
export function start(root = document) {
  let u = { show: "open", h: "", row: "", cell: "", folds: [] }, model, note = "", from = "", none = false;
  const box = () => root.getElementById("features");
  // The frame keeps the table's height while the page puts its new content in
  // place (board.js), which comes with an empty frame: the page does not move
  const hold = root.createElement("style");
  root.head.append(hold);
  const draw = focus => {
    const el = box();
    if (!el) return;
    if (!model) { if (none) el.querySelector(".fbody").innerHTML = `<p class="none">${esc(el.dataset.none || "")}</p>`; return; }
    const was = at;
    at = "";
    el.querySelector(".fhd p").textContent = note;
    el.querySelector(".fbody").innerHTML = view(model, u);
    hold.textContent = "";
    hold.textContent = `#features{min-height:${el.offsetHeight}px}`;
    names();
    const again = focus && [...el.querySelectorAll(focus)].find(x => x.offsetParent);
    if (again) again.focus({ preventScroll: true });
    // The cell that was pointed at is a new element now: its marks go to it
    const same = was && !at && el.querySelector(`.fcell[data-row="${was.split("/")[0]}"][data-cell="${was.split("/")[1]}"]`);
    if (same) point(same);
  };

  // ---- a cell pointed at, by the pointer, the keyboard's focus or a finger:
  // its row and its column in a band that meets at it, its handheld's name
  // bright, and a label with the three in words and the reason a press shows
  let at = "", touch = false;
  const frame = () => { const el = box(); return el && el.querySelector(".fmany .fmx"); };
  function clear() {
    const mx = frame();
    at = "";
    if (!mx) return;
    for (const x of mx.querySelectorAll(".fat, .frow, .fcol")) x.classList.remove("fat", "frow", "fcol");
    for (const x of mx.querySelectorAll(".ftip, .fband")) x.remove();
    for (const x of mx.querySelectorAll("[aria-describedby]")) x.removeAttribute("aria-describedby");
  }
  function place() { // over the cell, or under it where the names or the screen's top are too near; never out of the table
    const mx = frame(), b = mx && mx.querySelector(".fat"), tip = mx && mx.querySelector(".ftip");
    if (!b || !tip) return;
    const c = b.getBoundingClientRect(), f = mx.getBoundingClientRect(), top = Math.max(0, mx.querySelector("thead th").getBoundingClientRect().bottom);
    const x = Math.max(6, Math.min(c.left + c.width / 2 - tip.offsetWidth / 2 - f.left, f.width - tip.offsetWidth - 6));
    tip.style.left = x + "px";
    tip.style.top = (c.top - tip.offsetHeight - 6 >= top ? c.top - tip.offsetHeight - 6 : c.bottom + 6) - f.top + "px";
  }
  function point(b) {
    const key = b.dataset.row + "/" + b.dataset.cell, mx = frame();
    if (!mx || !mx.contains(b) || (at === key && b.classList.contains("fat"))) return;
    clear();
    const td = b.parentNode, table = mx.querySelector("table"), body = table.tBodies[0];
    at = key;
    b.classList.add("fat"); td.parentNode.classList.add("frow"); table.tHead.rows[0].cells[td.cellIndex].classList.add("fcol");
    // The column's band is one piece from its name to the table's end
    mx.insertAdjacentHTML("beforeend", `<i class="fband" style="left:${table.offsetLeft + td.offsetLeft}px;width:${td.offsetWidth}px;top:${table.offsetTop + body.offsetTop}px;height:${body.offsetHeight}px"></i>${label(model, b.dataset.row, b.dataset.cell)}`);
    b.setAttribute("aria-describedby", "ftip");
    place();
  }
  // The handhelds' names stay at the screen's top while the table passes under
  // them: what is over each number goes, the number and the name stay
  function names() {
    const mx = frame(), b = mx && mx.querySelector("thead .fh b");
    if (!b || !b.offsetParent) return;
    const table = mx.querySelector("table");
    // measured in the name's own cell, which moves with it once it is held at the top
    table.style.setProperty("--lift", Math.max(0, Math.round(b.getBoundingClientRect().top - b.closest("th").getBoundingClientRect().top - 8)) + "px");
    mx.classList.add("fstick");
    stuck();
  }
  function stuck() {
    const mx = frame();
    if (!mx || !mx.offsetParent) return;
    const table = mx.querySelector("table");
    mx.classList.toggle("fstuck", table.tHead.rows[0].cells[0].getBoundingClientRect().top > table.getBoundingClientRect().top + 1);
    place();
  }
  const cellOf = t => (t && t.closest ? t.closest("#features .fmany .fcell") : null);
  root.addEventListener("pointerover", e => { if (e.pointerType !== "mouse" || !at && !cellOf(e.target)) return; const b = cellOf(e.target); if (b) point(b); else clear(); });
  root.addEventListener("focusin", e => { const b = cellOf(e.target); if (b) point(b); });
  root.addEventListener("focusout", e => { if (cellOf(e.target) && !cellOf(e.relatedTarget)) clear(); });
  root.addEventListener("keydown", e => { if (e.key === "Escape" && at) clear(); });
  root.addEventListener("pointerdown", e => { touch = e.pointerType !== "mouse"; if (touch && at && !cellOf(e.target)) clear(); }, true);
  if (typeof addEventListener !== "undefined") { addEventListener("scroll", stuck, { passive: true }); addEventListener("resize", names); }
  // The table from its address, once for each version of it. With no answer the
  // frame says so, and the page's next read asks again
  async function load() {
    const el = box(), src = el && el.dataset.src;
    if (!src) return;
    draw();
    if (src === from) return;
    from = src;
    let got = null;
    try { const r = await fetch(src, { credentials: "same-origin" }); got = r.ok ? await r.json() : null; } catch {}
    if (got && got.model) { model = got.model; note = got.note || ""; none = false; } else { from = ""; none = !model; }
    draw();
  }
  load();
  root.addEventListener("click", e => {
    const b = e.target.closest && e.target.closest("#features button");
    if (!b || !model) return;
    const d = b.dataset;
    if (d.show) { u = { ...u, show: d.show, row: "" }; draw(`[data-show="${d.show}"]`); }
    else if (d.hand != null) { u = { ...u, h: d.hand, row: "" }; draw(d.hand ? `.ftile[data-hand="${d.hand}"]` : ".ff"); }
    else if (d.row) {
      const cell = d.cell || "", same = u.row === d.row && u.cell === cell;
      u = { ...u, row: same ? "" : d.row, cell: same ? "" : cell };
      draw(cell ? `[data-row="${d.row}"][data-cell="${cell}"]` : `.fn[data-row="${d.row}"]`);
      if (touch && same) clear();
    }
  });
  root.addEventListener("toggle", e => {
    const k = e.target.dataset && e.target.dataset.fold;
    if (k) u = { ...u, folds: e.target.open ? [...new Set([...u.folds, k])] : u.folds.filter(x => x !== k) };
  }, true);
  const cr = root.getElementById("cr");
  // The page's new content has the frame empty: the table is drawn in it again at once, from what is here
  if (cr) new MutationObserver(() => { if (box() && !box().querySelector(".fmany, .fone, .none")) load(); }).observe(cr, { childList: true });
}
if (typeof document !== "undefined") start();
