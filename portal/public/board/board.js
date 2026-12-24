/* The Board's page script. Every page works without it; it adds: the typed
 * post kept through sign-in, similar requests while you type, votes and
 * follows without a reload, and the waiting page that notices the email
 * link was opened elsewhere. */
(() => {
  const ESC = { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" };
  const esc = v => String(v).replace(/[&<>"']/g, c => ESC[c]);
  // The page's words in its language (src/pages/layout.js puts them in
  // #zb-t, with English's counts); a word not there stays in English
  const WORDS = (() => { try { return JSON.parse(document.getElementById("zb-t").textContent) || {}; } catch { return {}; } })();
  const LANG = (() => { try { return document.documentElement.lang || "en"; } catch { return "en"; } })();
  // English's one-forms, for the helpers run with no page (the tests)
  const ONE = { "{n} votes": "1 vote" };
  function T(key, params = {}) {
    let v = WORDS[key];
    if (v == null) v = (Number(params.n) === 1 && ONE[key]) || key;
    if (v && typeof v === "object") { try { v = v[new Intl.PluralRules(LANG === "en" ? "en-GB" : LANG).select(Number(params.n) || 0)] ?? v.other; } catch { v = v.other; } }
    return String(v).replace(/\{(\w+)\}/g, (m, k) => (k in params ? String(params[k]) : m));
  }
  const STATUS = { new: T("New"), accepted: T("Accepted"), progress: T("In progress"), ready: T("Ready to test"), released: T("Released") };
  const KEY = "zb-draft";

  const ZB = {
    saveDraft(store, kind, fields) {
      try { store.setItem(KEY, JSON.stringify({ kind, fields, at: Date.now() })); } catch {}
    },
    loadDraft(store, kind) {
      try {
        const d = JSON.parse(store.getItem(KEY) || "null");
        return d && d.kind === kind && Date.now() - d.at < 7 * 864e5 ? d.fields : null;
      } catch { return null; }
    },
    clearDraft(store) { try { store.removeItem(KEY); } catch {} },
    // The height that shows all of a text box's words, or null when the box
    // is not drawn: in a row that is closed it has no size to measure, and its
    // text would count as 0 high, which hides the box when the row opens
    boxHeight(x) { return x.getClientRects().length ? x.scrollHeight + x.offsetHeight - x.clientHeight + "px" : null; },
    similarHtml(list) {
      if (!list || !list.length) return "";
      return `<p class="small">${esc(T("Is it one of these? Your vote counts more than a second post."))}</p><ul class="simlist">${list.map(s =>
        `<li><span><a href="/board/${Number(s.id)}" target="_blank" rel="noopener"><b>${esc(s.title)}</b></a><small>${esc(T("{n} votes", { n: Number(s.votes) }))} · ${esc(STATUS[s.status] || "")} · #${Number(s.id)}</small></span></li>`).join("")}</ul>`;
    },
    // A Helpful press: the pill's next state, shown at once
    helpfulNext(pressed, count) {
      const c = Math.max(0, count + (pressed ? -1 : 1));
      return { pressed: !pressed, count: c, text: ` ${T("Helpful")} · ${c}`, label: T("Helpful, {n}", { n: c }) };
    },
    // The comment box's pictures and video: how many, and the ones kept (3 and 1)
    picCount(pics, vids = 0, logs = 0) {
      if (!pics && !vids && !logs) return T("Up to 3 pictures, 1 video, and logs");
      return [logs ? T("{n} log files", { n: logs }) : "", pics ? T("{n} of 3 pictures", { n: pics }) : "", vids ? T("1 video") : ""].filter(Boolean).join(", ");
    },
    keepPics(list, drop) {
      let p = 0, v = 0;
      return Array.from(list).filter((x, i) => i !== drop && (ZB.isLogFile(x) || (ZB.isVideoFile(x) ? ++v <= 1 : ++p <= 3)));
    },
    // Videos: told by their type or name; sent as they are only when the
    // browser cannot make them smaller, and only an MP4 or MOV the Board takes
    // By the name, as the Board tells them (fileKind in src/media.js)
    isLogFile(f) { return !!f && /\.(zip|t?gz|txt|log|dtbo?)$/i.test(f.name || ""); },
    // Why a file picked for a comment is not taken, or "": before it is sent,
    // in the Board's own words
    whyNot(f) {
      if (ZB.isLogFile(f)) return f.size > 10 * 1024 * 1024 ? T("A log file can be 10 MB at most.") : "";
      if (ZB.isVideoFile(f)) return "";
      if (!/^image\/(jpeg|png|webp)$/.test(f.type || "") && !/\.(jpe?g|png|webp)$/i.test(f.name || "")) return T("Files here can be pictures (JPEG, PNG, WebP), a video (MP4, MOV) or logs (.zip, .tar.gz, .txt, .log, .dtb, .dtbo).");
      return f.size > 5 * 1024 * 1024 ? T("Pictures can be 5 MB at most.") : "";
    },
    isVideoFile(f) { return !!f && typeof f === "object" && (/^video\//.test(f.type || "") || /\.(mp4|m4v|mov|webm|mkv)$/i.test(f.name || "")); },
    asIs(f) { return f.size <= 25 * 1024 * 1024 && (/^video\/(mp4|quicktime)$/.test(f.type || "") || /\.(mp4|m4v|mov)$/i.test(f.name || "")); },
    // A clock time in the reader's own time zone, as src/when.js writes it in
    // UTC, with the zone's short name; "" when the browser cannot
    localTime(iso, lang = LANG, zone, today = new Date()) {
      const d = new Date(iso);
      if (Number.isNaN(d.getTime())) return "";
      const say = o => new Intl.DateTimeFormat(lang === "en" ? "en-GB" : lang, { timeZone: zone, ...o });
      try {
        const year = say({ year: "numeric" }), other = year.format(d) !== year.format(today);
        return say({ day: "numeric", month: "short", ...(other ? { year: "numeric" } : {}), hour: "2-digit", minute: "2-digit", timeZoneName: "short" }).format(d);
      } catch { return ""; }
    },
    // Each clock time of a page, or of a part put in it later: the reader's
    // time in the text, the UTC one on its title. A day in words has its time there
    clocks(root, lang, zone) {
      for (const el of root.querySelectorAll("time[data-clock]")) {
        const own = !el.title && ZB.localTime(el.getAttribute("datetime"), lang, zone);
        if (own) { el.title = el.textContent; el.textContent = own; }
      }
      for (const el of root.querySelectorAll("time[data-day]")) {
        const iso = el.getAttribute("datetime"), own = ZB.dayWords(iso, zone);
        if (own) { el.title = ZB.localTime(iso, lang, zone); el.textContent = own; }
      }
    },
    // A day in words, by the reader's own days, as dayTag() in src/when.js
    dayWords(iso, zone, now = new Date()) {
      try {
        const say = new Intl.DateTimeFormat("en-US", { timeZone: zone, year: "numeric", month: "numeric", day: "numeric" });
        const at = d => { const p = Object.fromEntries(say.formatToParts(d).map(x => [x.type, Number(x.value)])); return Date.UTC(p.year, p.month - 1, p.day); };
        const n = Math.round((at(now) - at(new Date(iso))) / 864e5);
        return Number.isNaN(n) ? "" : n <= 0 ? T("today") : n === 1 ? T("yesterday") : T("{n} days ago", { n });
      } catch { return ""; }
    },
    // The browser's zone, for the pages of a person who is signed in
    // (src/zone.js): its cookie, when that does not say the zone yet. Only the
    // name is in it. This page stays as it is: the next one has the days of
    // the zone. A visitor's pages have no days of a zone, so they get no cookie
    zoneCookie(signedIn, kept, zone) {
      return !signedIn || !zone || !/^[\w+/-]+$/.test(zone) || `; ${kept}; `.includes(`; zy_zone=${zone}; `) ? "" : `zy_zone=${zone}; Path=/board; Max-Age=31536000; Secure; SameSite=Lax`;
    },
    // A part that scrolls, kept where it was while it is moved or put in place
    // again: find gives it before and after
    keepScroll(find, change) {
      const was = find(), top = was ? was.scrollTop : 0;
      change();
      const now = find();
      if (now && top) now.scrollTop = top;
    },
    // A part that overflows takes the keyboard's focus, so its keys can scroll
    // it in every browser; one that does not is no stop on the way
    scrollStop(el, name) {
      if (el.scrollHeight > el.clientHeight + 1) { el.setAttribute("tabindex", "0"); el.setAttribute("role", "region"); el.setAttribute("aria-label", name); }
      else for (const a of ["tabindex", "role", "aria-label"]) el.removeAttribute(a);
    },
    // An open page kept live. Each tick, while the page shows: ask for the
    // Board's stamp, and swap when it is not the page's; with none, or the
    // same for a minute, swap once a minute as before. Never two at once.
    // until(): the time to which the Board asks for nothing (it saves its reads)
    watcher({ hidden, busy, stamp, ask, swap, until = () => 0, now = Date.now, every = 60000 }) {
      let last = now(), at = false;
      return async () => {
        if (at || hidden() || busy() || now() < until()) return;
        at = true;
        try {
          const s = await ask().catch(() => null);
          if (hidden() || busy() || now() < until()) return;
          if ((s && s !== stamp()) || now() - last >= every) { last = now(); await swap(); }
        } finally { at = false; }
      };
    },
    videoSize(w, h) {
      const s = Math.min(1, 1280 / Math.max(w, h)), even = n => Math.max(2, Math.floor(n * s / 2) * 2);
      return [even(w), even(h)];
    },
  };
  ZB.T = T;
  globalThis.ZB = ZB;
  if (typeof document === "undefined") return;
  ZB.clocks(document);
  try {
    // Only a signed-in person's page has the bell (src/pages/layout.js)
    const own = ZB.zoneCookie(!!document.querySelector(".bbar .bell"), document.cookie, Intl.DateTimeFormat().resolvedOptions().timeZone);
    if (own) document.cookie = own;
  } catch { /* the connection's zone stands */ }

  const store = (() => { try { return window.localStorage; } catch { return null; } })();
  const flags = (() => { try { return window.sessionStorage; } catch { return null; } })();

  // A post that reached its page: the kept text is no longer needed
  if (/^\/board\/\d+$/.test(location.pathname) && flags && flags.getItem("zb-sent")) { flags.removeItem("zb-sent"); if (store) ZB.clearDraft(store); }

  const form = document.querySelector("form[data-draft]");
  if (form && store) {
    const kind = form.elements.kind.value;
    const sel = n => form.elements[n];
    const val = n => (sel(n) ? sel(n).value : "");
    const fields = () => ({ title: val("title"), body: val("body"), handheld: val("handheld"), handheld_other: val("handheld_other"), board: val("board"), found_on: val("found_on") });
    const kept = ZB.loadDraft(store, kind);
    if (kept && !sel("title").value && !sel("body").value) {
      sel("title").value = kept.title || ""; sel("body").value = kept.body || "";
      if (sel("handheld_other")) sel("handheld_other").value = kept.handheld_other || "";
      for (const n of ["handheld", "found_on", "board"]) if (sel(n) && kept[n] && [...sel(n).options].some(o => o.value === kept[n])) sel(n).value = kept[n];
    }
    form.addEventListener("input", () => ZB.saveDraft(store, kind, fields()));
    form.addEventListener("change", () => ZB.saveDraft(store, kind, fields()));
    form.addEventListener("submit", () => { ZB.saveDraft(store, kind, fields()); if (flags) flags.setItem("zb-sent", "1"); });

    // the title's count, n/120
    const count = form.querySelector("[data-count]");
    const tally = () => { if (count) { const n = sel("title").value.length, max = sel("title").maxLength; count.textContent = `${n}/${max}`; count.classList.toggle("near", n > max - 15); } };
    sel("title").addEventListener("input", tally); tally();
    const box = form.querySelector("[data-similar]");
    let t = 0, last = "";
    const look = async () => {
      const q = form.elements.title.value.trim();
      if (q === last) return;
      last = q;
      if (q.length < 4) { box.innerHTML = ""; return; }
      try {
        const r = await fetch(`/board/api/similar?q=${encodeURIComponent(q)}&handheld=${encodeURIComponent(form.elements.handheld.value)}`);
        if (q === last) box.innerHTML = ZB.similarHtml(await r.json());
      } catch {}
    };
    form.elements.title.addEventListener("input", () => { clearTimeout(t); t = setTimeout(look, 250); });
    look();
  }

  // Votes without a reload; the form still works on its own
  document.addEventListener("submit", async e => {
    const f = e.target.closest(".voteform");
    if (!f) return;
    e.preventDefault();
    const b = f.querySelector(".vote"), n = b.querySelector("span");
    const on = !b.classList.contains("on");
    b.classList.toggle("on", on);
    b.setAttribute("aria-pressed", String(on));
    n.textContent = String(Number(n.textContent) + (on ? 1 : -1));
    b.classList.remove("bump"); void b.offsetWidth; b.classList.add("bump");
    say(on ? "voted" : "unvoted");
    try {
      const r = await fetch(f.action, { method: "POST", body: new FormData(f), redirect: "follow" });
      // The database refuses: the page the form gets says it was not saved
      if (r.status === 503 && !r.redirected) { f.submit(); return; }
      if (new URL(r.url).pathname === "/board/signin") location.href = r.url;
      document.cookie = "zb_ok=; Path=/board; Max-Age=0; Secure; SameSite=Lax";
    } catch { f.submit(); }
  });

  // Interested without a reload, as votes; the form still works on its own
  document.addEventListener("submit", async e => {
    const f = e.target.closest(".ribform");
    if (!f) return;
    e.preventDefault();
    const b = f.querySelector(".ribbon"), n = b.querySelector("span");
    const on = !b.classList.contains("on");
    const count = Math.max(0, (Number(n.textContent) || 0) + (on ? 1 : -1));
    b.classList.toggle("on", on);
    b.classList.toggle("zero", !on && !count);
    b.setAttribute("aria-pressed", String(on));
    b.setAttribute("aria-label", on ? T("Not interested anymore") : T("I'm interested"));
    b.title = on ? T("In your Picked. Press to remove.") : T("Save to Picked: show others you are interested");
    n.textContent = count ? String(count) : "+";
    b.classList.remove("bump"); void b.offsetWidth; b.classList.add("bump");
    say(on ? "interested" : "uninterested");
    try {
      const r = await fetch(f.action, { method: "POST", body: new FormData(f), redirect: "follow" });
      // The database refuses: the page the form gets says it was not saved
      if (r.status === 503 && !r.redirected) { f.submit(); return; }
      if (new URL(r.url).pathname === "/board/signin") location.href = r.url;
      document.cookie = "zb_ok=; Path=/board; Max-Age=0; Secure; SameSite=Lax";
    } catch { f.submit(); }
  });

  // Helpful without a reload, as votes; the form still works on its own
  document.addEventListener("submit", async e => {
    const f = e.target.closest(".hpf");
    if (!f) return;
    e.preventDefault();
    const b = f.querySelector(".hp"), t = [...b.childNodes].reverse().find(x => x.nodeType === 3);
    const next = ZB.helpfulNext(b.getAttribute("aria-pressed") === "true", Number((b.textContent.match(/(\d+)\s*$/) || [0, 0])[1]));
    b.setAttribute("aria-pressed", String(next.pressed));
    b.setAttribute("aria-label", next.label);
    if (t) t.textContent = next.text;
    b.classList.remove("bump"); void b.offsetWidth; b.classList.add("bump");
    try {
      const r = await fetch(f.action, { method: "POST", body: new FormData(f), redirect: "follow" });
      // The database refuses: the page the form gets says it was not saved
      if (r.status === 503 && !r.redirected) { f.submit(); return; }
      if (new URL(r.url).pathname === "/board/signin") location.href = r.url;
    } catch { f.submit(); }
  });

  // To review, the drafts page and the Control Room's For you act in the
  // background: each card (or draft, or ZyperBot's step) shows its own
  // result, and several can run at once. The forms still work on their own;
  // index.js answers these as JSON
  const IBX = ".ibx, .zbrow, .fy";
  document.addEventListener("submit", async e => {
    const f = e.target, sub = e.submitter;
    const drafts = f.matches(".drafts");
    const row = f.closest(".fy");
    const cards = drafts ? String(sub && sub.value || "").replace(/^\w+:/, "").split(",").map(id => document.getElementById("draft" + id)).filter(Boolean)
      : [f.closest(IBX)].filter(Boolean);
    if (!cards.length) return;
    e.preventDefault();
    if (cards.some(c => c.classList.contains("busy"))) return;
    const body = new FormData(f);
    if (sub && sub.name) body.append(sub.name, sub.value);
    for (const c of cards) { c.classList.add("busy"); c.setAttribute("aria-busy", "true"); c.querySelectorAll(":scope > .ibres").forEach(x => x.remove()); }
    let code = null, ok = false;
    try {
      // Not f.action: the drafts' buttons are named "action", and a form's
      // control hides the form's own property of that name
      const r = await fetch(f.getAttribute("action"), { method: "POST", body, headers: { "x-zb-async": "1" } });
      const j = r.ok && /json/.test(r.headers.get("content-type") || "") ? await r.json() : null;
      if (j && /^\/board\/signin/.test(j.to || "")) { location.href = j.to; return; }
      code = j && j.ok; ok = !!j && !/^not-/.test(code || "");
    } catch {}
    // In For you a draft says which it was: approved or dropped
    const ran = row && drafts ? (/^drop:/.test(sub && sub.value || "") ? T("Dropped.") : T("Approved. It ran.")) : SAY[code];
    // A row of For you with nothing left to answer goes at once: the lane comes
    // from the Board again, with the row among the answered ones or gone. So
    // does one whose answer was refused, with what it asks now
    const own = row && /\/(decisions|pulls)\//.test(f.getAttribute("action"));
    if (row && (own ? code : ok && ![...row.querySelectorAll(".draft:not(.did)")].some(x => !cards.includes(x)))) {
      row.classList.add("busy");
      if (ok) tell(ran || T("Done."));
      document.dispatchEvent(new CustomEvent("zb-reread", { detail: { row: row.id, open: !ok, warn: ok ? "" : SAY[code] || T("It did not go through. Try again.") } }));
      return;
    }
    for (const c of cards) {
      c.classList.remove("busy"); c.removeAttribute("aria-busy");
      const res = document.createElement("p");
      res.className = ok ? "ibres" : "ibres warn"; res.setAttribute("role", "status");
      res.textContent = ok ? ran || T("Done.") : SAY[code] || T("It did not go through. Try again.");
      c.append(res);
      if (ok) { c.classList.add("did"); c.querySelectorAll("details[open]").forEach(d => d.open = false); }
    }
    if (ok) hop();
  });

  // A decision that changes production: its button says the answer that is
  // picked, and only holding it for one and a half seconds sends the form
  const HOLD_MS = 1500;
  let holding = null;
  const letGo = () => { if (!holding) return; clearTimeout(holding.timer); holding.b.classList.remove("go"); holding = null; };
  function hold(b) {
    if (holding) return;
    b.classList.add("go");
    holding = { b, timer: setTimeout(() => { const f = b.form; letGo(); f.elements.held.value = "1"; f.requestSubmit(); f.elements.held.value = ""; }, HOLD_MS) };
  }
  const holdSays = () => document.querySelectorAll("[data-hold]").forEach(b => { b.querySelector("span").textContent = T("Hold: {answer}", { answer: b.form.querySelector(".opt :checked + span > b").textContent }); });
  document.addEventListener("change", e => { if (e.target.closest(".opt")) holdSays(); });
  // A browser can bring back what was picked before a reload
  addEventListener("pageshow", holdSays);
  document.addEventListener("pointerdown", e => { const b = e.target.closest("[data-hold]"); if (b && !e.button) hold(b); });
  for (const t of ["pointerup", "pointercancel", "blur"]) addEventListener(t, letGo);
  document.addEventListener("pointerout", e => { if (holding && holding.b === e.target.closest("[data-hold]") && !holding.b.contains(e.relatedTarget)) letGo(); });
  document.addEventListener("focusout", letGo);
  document.addEventListener("contextmenu", e => { if (e.target.closest("[data-hold]")) e.preventDefault(); });
  document.addEventListener("keydown", e => { if ((e.key === " " || e.key === "Enter") && e.target.matches("[data-hold]")) { e.preventDefault(); if (!e.repeat) hold(e.target); } });
  document.addEventListener("keyup", letGo);

  // A reply of several messages (src/pages/for-you.js): over each box its place
  // among them and the buttons that move and remove it, and one button under
  // the last that adds one there. The form sends the boxes in their order
  const boxesIn = g => [...g.querySelectorAll("textarea")], valuesOf = g => boxesIn(g).map(x => x.value);
  // The height of its text, where the styles cannot say so (field-sizing). A
  // box that is not drawn keeps the rows the Board gave it (ZB.boxHeight)
  const grow = x => { if (CSS.supports("field-sizing", "content")) return; x.style.height = "auto"; const h = ZB.boxHeight(x); if (h) x.style.height = h; };
  let boxN = 0;
  function newBox(g, value = "") {
    const m = document.createElement("div"), x = document.createElement("textarea");
    m.className = "msg"; x.name = "message"; x.id = `${g.id}-n${++boxN}`; x.rows = 2; x.maxLength = Number(g.dataset.long); x.value = value;
    m.append(x);
    return m;
  }
  function msgButton(act, words, name = "") {
    const b = document.createElement("button");
    b.type = "button"; b.dataset.msg = act; b.textContent = words;
    if (name) b.setAttribute("aria-label", name);
    return b;
  }
  // The names and the buttons, after each change. One message alone has no
  // place to say and nothing to press, and is named as the group is
  function named(g) {
    const all = [...g.querySelectorAll(".msg")], alone = all.length === 1;
    all.forEach((m, i) => {
      const n = i + 1, x = m.querySelector("textarea"), head = document.createElement("div"), l = document.createElement("label");
      m.querySelectorAll(".msgh").forEach(h => h.remove());
      if (alone) { x.setAttribute("aria-labelledby", `${g.id}-l`); return; }
      x.removeAttribute("aria-labelledby");
      head.className = "msgh"; l.htmlFor = x.id; l.textContent = T("Message {n} of {all}", { n, all: all.length });
      head.append(l, ...[i > 0 && msgButton("up", T("Up"), T("Move message {n} up", { n })), n < all.length && msgButton("down", T("Down"), T("Move message {n} down", { n })), msgButton("remove", T("Remove"), T("Remove message {n}", { n }))].filter(Boolean));
      m.prepend(head);
    });
    g.querySelectorAll("[data-msg=add]").forEach(b => b.remove());
    if (all.length < Number(g.dataset.max)) g.append(msgButton("add", T("Add a message")));
  }
  const messageGroups = root => root.querySelectorAll(".msgs").forEach(g => { g.asked = JSON.stringify(valuesOf(g)); named(g); boxesIn(g).forEach(grow); });
  // The boxes as they were left, in place of the ones the Board sent
  function putMessages(g, list) {
    g.querySelectorAll(".msg").forEach(m => m.remove());
    g.append(...list.map(v => newBox(g, v)));
    named(g); boxesIn(g).forEach(grow);
  }
  messageGroups(document);
  document.addEventListener("input", e => { if (e.target.matches(".msg textarea")) grow(e.target); });
  // A row that was closed had no height to measure
  document.addEventListener("toggle", e => { if (e.target.matches(".fy") && e.target.open) e.target.querySelectorAll(".msg textarea").forEach(grow); }, true);
  document.addEventListener("click", e => {
    const b = e.target.closest("[data-msg]");
    if (!b) return;
    const g = b.closest(".msgs"), m = b.closest(".msg"), act = b.dataset.msg;
    let to = m;
    if (act === "add") g.append(to = newBox(g));
    else if (act === "up") m.previousElementSibling.before(m);
    else if (act === "down") m.nextElementSibling.after(m);
    else { const all = [...g.querySelectorAll(".msg")], i = all.indexOf(m); to = all[i + 1] || all[i - 1]; m.remove(); }
    named(g);
    to.querySelector("textarea").focus();
  });

  // Pictures and videos in a viewer on the page: a picture of the request
  // or of a comment opens there, and the counter, Previous and Next, the
  // arrow keys or a swipe step through all of the page's pictures and videos
  // in its order. A picture zooms (a double click or a double tap, a pinch,
  // + and -, 0 back) and pans while zoomed. Esc, Back, the close button or a
  // tap beside the picture closes it, and the focus goes back where it was.
  // The links still open the file itself with no script.
  const MV = { d: null, list: [], i: 0, from: null, z: { s: 1, x: 0, y: 0 } };
  function mvItem(el) {
    const video = el.tagName === "VIDEO";
    const img = video ? null : el.querySelector("img");
    return { video, src: video ? el.getAttribute("src") : el.getAttribute("href"), label: video ? el.getAttribute("aria-label") || "" : (img && img.alt) || "" };
  }
  function mvZoom(s, x = MV.z.x, y = MV.z.y) {
    const m = MV.d && MV.d.querySelector(".mvstage img");
    if (!m) return;
    s = Math.min(4, Math.max(1, s));
    // Held so the picture's edge never passes the stage's middle
    const lx = (s - 1) * m.offsetWidth / 2, ly = (s - 1) * m.offsetHeight / 2;
    MV.z = { s, x: s === 1 ? 0 : Math.max(-lx, Math.min(lx, x)), y: s === 1 ? 0 : Math.max(-ly, Math.min(ly, y)) };
    m.style.transform = `translate(${MV.z.x}px, ${MV.z.y}px) scale(${MV.z.s})`;
    MV.d.classList.toggle("zoomed", MV.z.s > 1);
  }
  // Zoom toward a point of the stage (a tap's, a click's), or its middle
  function mvZoomAt(s, cx, cy) {
    const st = MV.d.querySelector(".mvstage").getBoundingClientRect();
    const px = cx - st.left - st.width / 2, py = cy - st.top - st.height / 2, k = s / MV.z.s;
    mvZoom(s, px - (px - MV.z.x) * k, py - (py - MV.z.y) * k);
  }
  function mvShow(i) {
    const n = MV.list.length;
    MV.i = (i + n) % n;
    const it = mvItem(MV.list[MV.i]), stage = MV.d.querySelector(".mvstage");
    stage.querySelectorAll("video").forEach(v => v.pause());
    stage.replaceChildren();
    MV.z = { s: 1, x: 0, y: 0 };
    MV.d.classList.remove("zoomed");
    if (it.video) {
      const v = document.createElement("video");
      v.controls = true; v.playsInline = true; v.preload = "metadata"; v.src = it.src;
      if (it.label) v.setAttribute("aria-label", it.label);
      stage.append(v);
    } else {
      const m = new Image();
      m.src = it.src; m.alt = it.label; m.draggable = false;
      stage.append(m);
    }
    MV.d.querySelector(".mvcount").textContent = n > 1 ? T("{n} of {total}", { n: MV.i + 1, total: n }) : "";
    MV.d.querySelector(".mvorig").href = it.src;
    MV.d.querySelectorAll(".mvnav").forEach(b => { b.hidden = n < 2; });
    // The next and the last pictures load meanwhile
    for (const j of [MV.i + 1, MV.i - 1]) { const x = mvItem(MV.list[(j + n) % n]); if (!x.video) new Image().src = x.src; }
  }
  function mvClose(fromBack) {
    if (!MV.d || !MV.d.open) return;
    MV.d.querySelectorAll("video").forEach(v => v.pause());
    MV.d.close();
    MV.d.querySelector(".mvstage").replaceChildren();
    if (!fromBack && history.state && history.state.mview) history.back();
    if (MV.from && document.contains(MV.from)) MV.from.focus();
  }
  function mvMake() {
    const d = document.createElement("dialog");
    d.className = "mview";
    d.setAttribute("aria-label", T("Pictures and videos"));
    d.innerHTML = `<div class="mvstage"></div><div class="mvbar"><span class="mvcount" aria-live="polite"></span><a class="mvorig" target="_blank" rel="noopener">${esc(T("Open the original"))}</a><button type="button" class="mvclose" aria-label="${esc(T("Close"))}"><span aria-hidden="true">\u00d7</span></button></div><button type="button" class="mvnav mvprev" aria-label="${esc(T("Previous"))}"><span aria-hidden="true">\u2039</span></button><button type="button" class="mvnav mvnext" aria-label="${esc(T("Next"))}"><span aria-hidden="true">\u203a</span></button>`;
    document.body.append(d);
    const stage = d.querySelector(".mvstage");
    d.querySelector(".mvclose").addEventListener("click", () => mvClose(false));
    d.querySelector(".mvprev").addEventListener("click", () => mvShow(MV.i - 1));
    d.querySelector(".mvnext").addEventListener("click", () => mvShow(MV.i + 1));
    // Esc is the dialog's own cancel: closed here, so Back's step goes too
    d.addEventListener("cancel", e => { e.preventDefault(); mvClose(false); });
    d.addEventListener("keydown", e => {
      if (e.key === "ArrowRight") { e.preventDefault(); mvShow(MV.i + 1); }
      else if (e.key === "ArrowLeft") { e.preventDefault(); mvShow(MV.i - 1); }
      else if (e.key === "Home") { e.preventDefault(); mvShow(0); }
      else if (e.key === "End") { e.preventDefault(); mvShow(MV.list.length - 1); }
      else if (e.key === "+" || e.key === "=") mvZoom(MV.z.s * 1.5);
      else if (e.key === "-") mvZoom(MV.z.s / 1.5);
      else if (e.key === "0") mvZoom(1);
    });
    // A tap beside the picture or the video closes; on it, nothing
    d.addEventListener("click", e => { if (e.target === d || e.target === stage) mvClose(false); });
    d.addEventListener("dblclick", e => { if (e.target.tagName === "IMG") mvZoomAt(MV.z.s > 1 ? 1 : 2.5, e.clientX, e.clientY); });
    // The trackpad's pinch (a wheel with ctrl)
    stage.addEventListener("wheel", e => { if (e.ctrlKey && stage.querySelector("img")) { e.preventDefault(); mvZoomAt(MV.z.s * Math.exp(-e.deltaY / 100), e.clientX, e.clientY); } }, { passive: false });
    // Touch and pen: a swipe steps, a pinch zooms, a drag pans while zoomed,
    // a double tap zooms in or back
    const pts = new Map();
    let start = null, pinch = null, lastTap = 0;
    stage.addEventListener("pointerdown", e => {
      if (e.pointerType === "mouse" && e.button !== 0) return;
      pts.set(e.pointerId, { x: e.clientX, y: e.clientY });
      if (pts.size === 1) start = { x: e.clientX, y: e.clientY, zx: MV.z.x, zy: MV.z.y, moved: false };
      if (pts.size === 2) { const [a, b] = [...pts.values()]; pinch = { d: Math.hypot(a.x - b.x, a.y - b.y), s: MV.z.s }; }
    });
    stage.addEventListener("pointermove", e => {
      if (!pts.has(e.pointerId)) return;
      pts.set(e.pointerId, { x: e.clientX, y: e.clientY });
      if (pinch && pts.size === 2) {
        const [a, b] = [...pts.values()];
        mvZoomAt(pinch.s * Math.hypot(a.x - b.x, a.y - b.y) / pinch.d, (a.x + b.x) / 2, (a.y + b.y) / 2);
      } else if (start) {
        const dx = e.clientX - start.x, dy = e.clientY - start.y;
        if (Math.abs(dx) + Math.abs(dy) > 8) start.moved = true;
        if (MV.z.s > 1) mvZoom(MV.z.s, start.zx + dx, start.zy + dy);
      }
    });
    const up = e => {
      if (!pts.has(e.pointerId)) return;
      pts.delete(e.pointerId);
      if (pts.size < 2) pinch = null;
      if (pts.size || !start) return;
      const dx = e.clientX - start.x, dy = e.clientY - start.y, was = start;
      start = null;
      if (e.type === "pointercancel") return;
      if (MV.z.s === 1 && was.moved && Math.abs(dx) > 60 && Math.abs(dx) > Math.abs(dy) * 1.5) { mvShow(MV.i + (dx < 0 ? 1 : -1)); return; }
      if (e.pointerType !== "mouse" && !was.moved && e.target.tagName === "IMG") {
        const t = Date.now();
        if (t - lastTap < 300) { mvZoomAt(MV.z.s > 1 ? 1 : 2.5, e.clientX, e.clientY); lastTap = 0; } else lastTap = t;
      }
    };
    stage.addEventListener("pointerup", up);
    stage.addEventListener("pointercancel", up);
    window.addEventListener("popstate", () => mvClose(true));
    return d;
  }
  // A reload while the viewer was open leaves its step in the history: no
  // viewer is open now, so the step goes, and Back leaves the page as it should
  try { if (history.state && history.state.mview) history.replaceState(null, ""); } catch {}
  document.addEventListener("click", e => {
    const a = e.target.closest("a[data-view]");
    if (!a || e.defaultPrevented || e.button !== 0 || e.metaKey || e.ctrlKey || e.shiftKey || e.altKey) return;
    e.preventDefault();
    MV.d = MV.d || mvMake();
    MV.list = [...document.querySelectorAll("[data-view]")];
    MV.from = a;
    document.querySelectorAll("video").forEach(v => v.pause());
    MV.d.showModal();
    history.pushState({ mview: true }, "");
    mvShow(MV.list.indexOf(a));
    MV.d.querySelector(".mvclose").focus();
  });

  // Zyper blinks at rest, every three to six seconds (zyper-blink-gap), as
  // on the File Transfer page; he shuts his eyes while a code is typed
  const ms = n => parseFloat(getComputedStyle(document.documentElement).getPropertyValue("--t-" + n)) || 0;
  const still = matchMedia("(prefers-reduced-motion: reduce)").matches;
  for (const zy of document.querySelectorAll(".zy")) {
    if (still) break;
    const blink = () => {
      if (!zy.classList.contains("tilt") && !zy.classList.contains("typing")) { zy.classList.add("shut"); setTimeout(() => zy.classList.remove("shut"), ms("zyper-blink") || 134); }
      setTimeout(blink, (ms("zyper-blink-gap") || 3000) * (1 + Math.random()));
    };
    setTimeout(blink, (ms("zyper-blink-gap") || 3000) * (1 + Math.random()));
  }
  const code = document.getElementById("code"), gz = document.querySelector(".gatehead .zy");
  if (code && gz) {
    code.addEventListener("focus", () => gz.classList.add("shut", "typing"));
    code.addEventListener("blur", () => gz.classList.remove("shut", "typing"));
  }

  // A form sent once: its button says so and takes no second press
  // The board's finder: a changed select shows its list at once
  const finder = document.querySelector("form.finder");
  if (finder) finder.querySelectorAll("select").forEach(x => x.addEventListener("change", () => finder.requestSubmit ? finder.requestSubmit() : finder.submit()));
  // Email sign-in: Cloudflare's human check runs when Send is pressed, out of
  // sight; only if it needs a click does it open, in a popup over the page
  const hf = document.querySelector("form[data-human]");
  if (hf) {
    const dlg = document.querySelector("dialog.human"), box = dlg.querySelector(".human-box");
    const err = dlg.querySelector("[data-human-err]"), tok = hf.querySelector("[name=cf-turnstile-response]");
    const btn = hf.querySelector("button:not([type=button])");
    let wid = null, tries = 0;
    const idle = () => btn.removeAttribute("aria-busy");
    const fail = () => { err.hidden = false; if (!dlg.open) dlg.showModal(); idle(); };
    dlg.querySelector("[data-human-close]").addEventListener("click", () => { dlg.close(); idle(); if (wid !== null) window.turnstile.reset(wid); });
    dlg.addEventListener("cancel", idle);
    const run = () => {
      if (!window.turnstile) { if (++tries > 40) return fail(); return setTimeout(run, 150); }
      err.hidden = true;
      if (wid === null) wid = window.turnstile.render(box, {
        sitekey: hf.dataset.human, execution: "execute", appearance: "interaction-only", size: "flexible", "response-field": false,
        callback: t => { tok.value = t; if (dlg.open) dlg.close(); hf.submit(); },
        "before-interactive-callback": () => { if (!dlg.open) dlg.showModal(); },
        "error-callback": fail, "timeout-callback": fail, "expired-callback": () => { tok.value = ""; },
      });
      window.turnstile.execute(box);
    };
    hf.addEventListener("submit", e => {
      if (tok.value) return;
      e.preventDefault();
      btn.setAttribute("aria-busy", "true");
      run();
    });
  }

  document.addEventListener("submit", e => {
    const b = e.target.querySelector("button[type=submit], button:not([type])");
    if (b && !e.defaultPrevented) setTimeout(() => b.setAttribute("aria-busy", "true"), 0);
  });

  // One-line messages (DESIGN.md 11.8): the action's word, held for
  // hold-short and gone in fade-out, while Zyper in the header hops
  const SAY = {
    voted: T("Voted. You follow it now."), unvoted: T("Vote taken back."), followed: T("Following. You hear when it moves."), unfollowed: T("Not following now."),
    commented: T("Comment posted."), claimed: T("It's yours. Put the PR line in your PR."), asked: T("Asked. A maintainer OKs it once the design is agreed."),
    approved: T("Approved. The work can start."), joined: T("You joined the work."), interested: T("Saved to Picked. Others see you are interested."), uninterested: T("Unmarked."), still: T("Thanks. The 14 days start again."), letgo: T("It's open for others again."),
    ended: T("The claim ended."), declined: T("Not yet: the design comes first."), edited: T("Saved."), saved: T("Saved."), "not-version": T("Not a version. Type it as 1.1.3."), "commented-no-logs": T("Commented. A log file did not save. Add it again under Logs."), "commented-no-pics": T("Commented. Its pictures or video did not save: that is a day's uploads."), "not-done": T("It could not run now. The draft still waits; see why on it."), accepted: T("Accepted. It's on the board."), linked: T("Linked. The item shows the pull request now."), noitem: T("No item with that number on the board."), dismissed: T("Set aside."),
    closed: T("Closed. The reporter sees why."), merged: T("Merged. Votes and followers moved."), hidden: T("Hidden."), "hidden-comment": T("Comment hidden."),
    blocked: T("Hidden and blocked."), picture: T("Picture added."), video: T("Video added."), logs: T("Logs added. Thank you."), "asked-reporter": T("Asked. You hear when they answer."), "review-again": T("ZyperBot reviews it again in the next 15 minutes."), undone: T("Undone. It is back in To review."), "not-undone": T("Not undone: it changed since ZyperBot's step."), "taken-down": T("Taken down. You can open it again for 30 days."), "close-asked": T("Asked. A maintainer decides."), reopened: T("Open again."), kept: T("Kept open."),
    works: T("Thanks for testing it."), broken: T("Sent to the developers."), sent: T("Sent."), name: T("Name saved."), "not-name": T("That name is the Board's own. Pick another."),
    "machine-name": T("Give the machine a name."), "machine-max": T("That is the most machines for one person. Remove one first."), "machine-removed": T("Removed. Its token stopped."),
    "urgent-why": T("Say why, in 1 to 300 characters."), "messages-on": T("Messages on."), "messages-off": T("Messages off."),
    answered: T("Sent."), undone: T("Taken back."), "not-same": T("It changed since you read it. Read it again."), "not-open": T("It is not open any more."), "not-undone": T("Its session took the answer already."),
    "not-here": T("Answer it in its session."), "not-held": T("Hold the button until it is full."), "not-long": T("The text is too long."), "not-empty": T("Write the reply first."), "not-thoughts": T("Write your thoughts first."), "not-many": T("At most 10 messages."), held: T("Out of your lists until something new comes."), "not-waiting": T("It does not wait for you now."), copied: T("Copied."),
  };
  // The bar's places on a phone: the one you are in is in view, and the line
  // fades on each side that has more
  const line = document.querySelector(".bbar .places");
  if (line) {
    const place = line.querySelector("[aria-current]");
    const edges = () => { line.classList.toggle("more-l", line.scrollLeft > 1); line.classList.toggle("more-r", line.scrollLeft + line.clientWidth < line.scrollWidth - 1); };
    if (place) line.scrollLeft = place.offsetLeft - (line.clientWidth - place.offsetWidth) / 2;
    edges();
    line.addEventListener("scroll", edges, { passive: true });
    addEventListener("resize", edges);
  }
  const headZy = document.querySelector(".bbar .zy");
  function hop() {
    if (!headZy || still) return;
    headZy.classList.remove("hop"); void headZy.offsetWidth; headZy.classList.add("hop");
    setTimeout(() => headZy.classList.remove("hop"), (ms("zyper-hop") || 280) + (ms("hold-zyper-open") || 80) + 40);
  }
  let toastT = 0;
  const say = code => { if (SAY[code]) tell(SAY[code]); };
  function tell(text) {
    let t = document.querySelector(".toast");
    if (!t) { t = document.createElement("div"); t.className = "toast"; t.setAttribute("role", "status"); document.body.append(t); }
    t.innerHTML = '<svg class="px" viewBox="0 0 7 7" aria-hidden="true" shape-rendering="crispEdges"><path fill="currentColor" d="M6 0h1v1h-1zM5 1h2v1h-2zM0 2h1v1h-1zM4 2h2v1h-2zM0 3h2v1h-2zM3 3h2v1h-2zM1 4h3v1h-3zM2 5h1v1h-1z"/></svg><span></span>';
    t.querySelector("span").textContent = text;
    t.classList.remove("out"); t.classList.add("in");
    clearTimeout(toastT);
    toastT = setTimeout(() => { t.classList.add("out"); }, ms("hold-short") || 1600);
    hop();
  }
  const ok = (document.cookie.match(/(?:^|; )zb_ok=([\w-]+)/) || [])[1];
  if (ok) { document.cookie = "zb_ok=; Path=/board; Max-Age=0; Secure; SameSite=Lax"; say(ok); }
  ZB.say = say;

  // Copy buttons (the line a developer puts in a PR)
  document.addEventListener("click", async e => {
    const b = e.target.closest("[data-copy]");
    if (!b) return;
    try { await navigator.clipboard.writeText(b.getAttribute("data-copy")); b.textContent = T("Copied"); say("copied"); setTimeout(() => { b.textContent = T("Copy"); }, ms("hold-short") || 1600); } catch {}
  });

  // The waiting page: once the link was opened in another tab, carry on here
  const wait = document.querySelector("[data-wait]");
  if (wait) {
    const go = wait.getAttribute("data-wait") || "/board";
    const tick = async () => {
      try { if ((await (await fetch("/board/api/me", { cache: "no-store" })).json()).signedIn) { location.href = go; return; } } catch {}
      setTimeout(tick, 3000);
    };
    setTimeout(tick, 3000);
  }

  // Videos are made smaller here before they go: 60 seconds at most, 1280
  // px on the long side, about 1.5 Mbit/s, an MP4 with nothing about the
  // phone in it. The encoder is the browser's own (WebCodecs); the part of
  // Mediabunny that drives it loads only now. Null: this browser cannot.
  async function shrink(file, progress, ctl) {
    if (typeof VideoEncoder !== "function") return null;
    let mb;
    const lib = "/board/vendor/video.mjs";
    try { mb = await import(/* @vite-ignore */ lib); } catch { return null; }
    const input = new mb.Input({ formats: [mb.MP4, mb.QTFF, mb.WEBM, mb.MATROSKA], source: new mb.BlobSource(file) });
    try {
      const track = await input.getPrimaryVideoTrack();
      if (!track) return null;
      const long = await input.computeDuration() > 60;
      const [width, height] = ZB.videoSize(track.displayWidth, track.displayHeight);
      const target = new mb.BufferTarget();
      const output = new mb.Output({ format: new mb.Mp4OutputFormat({ fastStart: "in-memory" }), target });
      const conv = await mb.Conversion.init({ input, output, tracks: "primary", tags: {},
        video: { width, height, fit: "contain", forceTranscode: true, quality: new mb.Quality({ bitrate: 1500000 }) },
        audio: { quality: new mb.Quality({ bitrate: 96000 }) },
        ...(long ? { trim: { start: 0, end: 60 } } : {}) });
      if (!conv.isValid) return null;
      ctl.cancel = () => { ctl.cancelled = true; conv.cancel(); };
      conv.onProgress = progress;
      await conv.execute();
      return { file: new File([target.buffer], file.name.replace(/\.[^.]*$/, "") + ".mp4", { type: "video/mp4" }), long };
    } catch { return ctl.cancelled ? { cancelled: true } : null; }
    finally { input.dispose(); }
  }
  // One video at a time: progress in the given line, Cancel beside it, and
  // the form's buttons wait. Gives the file to send, or null (with a reason said)
  async function prepare(file, say, cancelBtn, form) {
    const ctl = {}, buttons = [...form.querySelectorAll("button[type=submit], button:not([type])")];
    buttons.forEach(b => { b.disabled = true; });
    cancelBtn.hidden = false;
    cancelBtn.onclick = () => ctl.cancel && ctl.cancel();
    say(T("Making the video smaller…"));
    try {
      const out = await shrink(file, p => say(`${T("Making the video smaller…")} ${Math.round(p * 100)}%`), ctl);
      if (out && out.cancelled) return { note: T("Video taken off.") };
      if (out && out.file.size > 25 * 1024 * 1024) return { note: T("That video is still over 25 MB. Try a shorter clip.") };
      if (out) return { file: out.file, note: out.long ? T("Kept the first 60 seconds.") : "" };
      if (ZB.asIs(file)) return { file, note: "" };
      return { note: T("Your browser cannot make this video smaller. Try a shorter clip, or Chrome, Edge, Safari or Firefox.") };
    } finally {
      buttons.forEach(b => { b.disabled = false; });
      cancelBtn.hidden = true;
    }
  }

  // The comment box: each chosen picture as a thumbnail you can take off,
  // the video made smaller first. The file input itself holds what is kept,
  // so the form sends it; a second choice adds to the first.
  const pics = document.getElementById("cpics");
  const thumbs = document.querySelector("[data-thumbs]"), pcount = document.querySelector("[data-pcount]");
  if (pics && thumbs && pcount && typeof DataTransfer === "function") {
    const form = pics.form, cancelBtn = form.querySelector("[data-vcancel]"), fnote = form.querySelector("[data-fnote]");
    const kb = n => n < 1024 * 1024 ? `${Math.max(1, Math.round(n / 1024))} KB` : `${(n / 1048576).toFixed(1)} MB`;
    let urls = [], kept = [], note = "", busy = false;
    const set = list => { kept = list; const dt = new DataTransfer(); list.forEach(f => dt.items.add(f)); pics.files = dt.files; draw(); };
    // Each thumbnail is made of nodes, so a file's name is only ever text
    const part = (tag, cls, ...kids) => { const n = document.createElement(tag); if (cls) n.className = cls; n.append(...kids); return n; };
    const off = (i, label) => { const b = part("button", "x", "\u00d7"); b.type = "button"; b.dataset.drop = i; b.setAttribute("aria-label", label); return b; };
    const draw = () => {
      urls.forEach(u => u && URL.revokeObjectURL(u));
      urls = kept.map(f => ZB.isLogFile(f) ? "" : URL.createObjectURL(f));
      thumbs.hidden = !kept.length;
      thumbs.replaceChildren(...kept.map((f, i) => {
        if (ZB.isLogFile(f)) return part("span", "logf", part("span", "", `${f.name} · ${kb(f.size)}`), off(i, T("Take {file} off", { file: f.name })));
        if (!ZB.isVideoFile(f)) return part("span", "thumb", Object.assign(new Image(), { src: urls[i], alt: T("Picture {n}", { n: i + 1 }) }), off(i, T("Take picture {n} off", { n: i + 1 })));
        const vid = document.createElement("video");
        vid.muted = true; vid.preload = "metadata"; vid.src = urls[i];
        vid.setAttribute("aria-label", T("Your video"));
        return part("span", "thumb vid", vid, off(i, T("Take the video off")));
      }));
      const v = kept.filter(ZB.isVideoFile).length, l = kept.filter(ZB.isLogFile).length;
      pcount.textContent = [ZB.picCount(kept.length - v - l, v, l), note].filter(Boolean).join(". ");
    };
    pics.addEventListener("change", async () => {
      const all = [...pics.files], bad = all.find(ZB.whyNot), chosen = all.filter(f => !ZB.whyNot(f));
      if (fnote) { fnote.hidden = !bad; fnote.textContent = bad ? T("{file}: {why}", { file: bad.name, why: ZB.whyNot(bad) }) : ""; }
      const vids = chosen.filter(ZB.isVideoFile), shots = chosen.filter(f => !ZB.isVideoFile(f));
      // One video a comment, and one being made smaller at a time
      const hasVideo = busy || kept.some(ZB.isVideoFile);
      note = vids.length && (hasVideo || vids.length > 1) ? T("A comment can have 1 video.") : "";
      set(ZB.keepPics([...kept, ...shots], -1));
      if (busy) { pcount.textContent = T("Making the video smaller…"); return; }
      if (!vids.length || hasVideo || !cancelBtn) return;
      busy = true;
      let r;
      try { r = await prepare(vids[0], t => { pcount.textContent = t; }, cancelBtn, form); } finally { busy = false; }
      note = r.note;
      set(ZB.keepPics(r.file ? [...kept, r.file] : kept, -1));
    });
    thumbs.addEventListener("click", e => { const b = e.target.closest("[data-drop]"); if (b) { note = ""; if (fnote) fnote.hidden = true; set(ZB.keepPics(kept, Number(b.dataset.drop))); } });
  }

  // The Control Room (src/pages/control-room.js): a station opens beside the
  // line, or under its own card on a phone, with no reload; the address keeps
  // which one is open. While the tab shows, the page asks each 15 seconds if
  // the Board has something new (its stamp), and then, or each minute, it is
  // read again and its content put in place, the open station kept open.
  const cr = document.getElementById("cr");
  if (cr) {
    const narrow = matchMedia("(max-width: 760px)");
    const sheetOf = id => cr.querySelector(`.xp[data-sheet="${id}"]`), cardOf = id => cr.querySelector(`.st[data-st="${id}"]`);
    const current = () => { const x = cr.querySelector(".xp:not([hidden])"); return x ? x.dataset.sheet : ""; };
    // The open sheet's content: it scrolls, under the sheet's head
    const content = () => { const id = current(); return id ? sheetOf(id).querySelector(".xpg") : null; };
    // On a phone the open sheet sits in the line, after its station's cell
    function place() {
      const id = current(), el = id && sheetOf(id), cell = id && cardOf(id) && cardOf(id).closest(".c"), home = cr.querySelector(".sheets");
      if (!el || !home) return;
      ZB.keepScroll(content, () => {
        if (narrow.matches && cell) { el.style.order = cell.style.order; if (cell.nextElementSibling !== el) cell.after(el); }
        else if (el.parentNode !== home) { el.style.order = ""; home.append(el); }
      });
      fit();
    }
    // How far down the page the sheets start, for their greatest height
    function fit() {
      cr.style.setProperty("--cr-top", Math.round(cr.getBoundingClientRect().top + scrollY) + "px");
      const x = content();
      if (x) ZB.scrollStop(x, x.closest(".xp").getAttribute("aria-label"));
    }
    addEventListener("resize", fit);
    function show(id, moved) {
      const home = cr.querySelector(".sheets");
      cr.querySelectorAll(".xp").forEach(x => { x.hidden = x.dataset.sheet !== id; x.classList.toggle("in", !!moved && x.dataset.sheet === id); if (x.hidden && home && x.parentNode !== home) { x.style.order = ""; home.append(x); } });
      cr.querySelectorAll(".st").forEach(c => { const on = c.dataset.st === id; c.classList.toggle("sel", on); c.setAttribute("aria-expanded", String(on)); c.setAttribute("href", on ? "/board/control-room" : "/board/control-room?open=" + c.dataset.st); });
      place();
      try { history.replaceState(null, "", id ? "/board/control-room?open=" + id : "/board/control-room"); } catch {}
    }
    cr.addEventListener("click", e => {
      if (e.metaKey || e.ctrlKey || e.shiftKey || e.button) return;
      if (e.target.closest("[data-close]")) { e.preventDefault(); const was = current(); show(""); const c = cardOf(was); if (c) c.focus({ preventScroll: true }); return; }
      if (e.target.closest(".xp")) return;
      const st = e.target.closest("[data-st]");
      if (!st) return;
      e.preventDefault();
      const id = current() === st.dataset.st && st.classList.contains("st") ? "" : st.dataset.st;
      show(id, true);
      const x = id && sheetOf(id).querySelector("[data-close]");
      if (x) x.focus({ preventScroll: !narrow.matches });
    });
    document.addEventListener("keydown", e => { if (e.key === "Escape" && current()) { const was = current(); show(""); const c = cardOf(was); if (c) c.focus({ preventScroll: true }); } });
    narrow.addEventListener("change", place);
    place();
    // told: a row whose answer was sent just now, with what the Board said. It
    // is busy until its lane is here again, and quiet if that did not come
    const folded = x => !!x.parentElement.closest("details:not([open])");
    const swap = async told => {
      const stale = () => { const s = cr.querySelector(".crsrc .stale"); if (s) s.hidden = false; };
      try {
        // Not location.href: a ?row= in it would open that row's fold each time
        const r = await fetch(location.pathname + (told ? "?kept" : ""), { credentials: "same-origin", headers: { accept: "text/html" } });
        const next = r.ok && new DOMParser().parseFromString(await r.text(), "text/html").getElementById("cr");
        // An answer can start while the page is read
        if (!next || [...cr.querySelectorAll(told ? ".busy" : "form:focus-within, .busy")].some(x => !told || !x.closest(`#${CSS.escape(told.row)}`))) return next ? undefined : stale();
        // After an answer the focus goes to the next row that waits
        const waiting = told ? [...cr.querySelectorAll(".fy:not(.did)")].map(x => x.id) : [], at = told ? waiting.indexOf(told.row) : 0, nextRows = [...waiting.slice(at + 1), ...waiting.slice(0, Math.max(0, at)).reverse()];
        const open = current(), had = document.activeElement && cr.contains(document.activeElement) ? document.activeElement.closest("[data-st], [data-close], .xpg, .fy > summary") : null;
        // For you keeps its open row, a draft's words that were edited and not
        // sent, the answer picked in place of the suggested one, and a reply's
        // messages as they were left
        const row = told ? told.open && told.row : (cr.querySelector(".fy[open]") || {}).id, folds = [...cr.querySelectorAll(".fold[open]")].map(x => x.id), words = [...cr.querySelectorAll(".fy textarea")].filter(x => x.name !== "message" && x.value !== x.defaultValue).map(x => [x.id, x.value, x.closest(".fy").id])
          .concat([...cr.querySelectorAll(".msgs")].filter(g => JSON.stringify(valuesOf(g)) !== g.asked).map(g => [g.id, valuesOf(g), g.closest(".fy").id])), picked = [...cr.querySelectorAll(".opt :checked")].map(x => x.id);
        const hadRow = told ? told.row : had && had.matches("summary") ? had.parentNode.id : "";
        ZB.keepScroll(content, () => {
          cr.innerHTML = next.innerHTML;
          cr.dataset.stamp = next.dataset.stamp || "";
          cr.dataset.until = next.dataset.until || "";
          ZB.clocks(cr);
          messageGroups(cr);
          show(open);
        });
        cr.querySelectorAll(".fy").forEach(x => { x.open = x.id === row; });
        for (const id of folds) { const x = document.getElementById(id); if (x) x.open = true; }
        for (const id of picked) { const x = document.getElementById(id); if (x) x.checked = true; }
        holdSays();
        for (const [id, value, from] of words) {
          const x = document.getElementById(id), now = x ? null : document.getElementById(from), form = now && now.querySelector("form.dec");
          if (x && Array.isArray(value)) putMessages(x, value);
          else if (x) x.value = value;
          // The session changed the text meanwhile: what was typed is not lost
          else if (form) {
            const was = document.createElement("details"), head = document.createElement("summary"), text = document.createElement("blockquote");
            was.className = "fold"; head.textContent = T("What you had typed"); text.className = "exact"; text.textContent = [].concat(value).join("\n\n");
            was.append(head, text); form.before(was);
          }
        }
        if (told && told.warn) {
          const x = document.getElementById(told.row), p = document.createElement("p");
          if (x) { p.className = "ibres warn"; p.setAttribute("role", "status"); p.textContent = told.warn; x.append(p); const f = x.closest(".fold"); if (f) f.open = true; }
        }
        const waits = x => x && !x.classList.contains("did") && !folded(x), target = told && [told.row, ...nextRows].map(id => document.getElementById(id)).find(waits);
        const again = told && !told.warn ? (target || cr.querySelector("#fy-answered") || cr).querySelector(":scope > summary") : hadRow ? cr.querySelector(`#${CSS.escape(hadRow)} > summary`) : had && (had.matches(".xpg") ? content() : had.hasAttribute("data-close") ? open && sheetOf(open).querySelector("[data-close]") : cardOf(had.dataset.st));
        if (again) again.focus({ preventScroll: true });
      } catch { stale(); }
      finally {
        const x = told && document.getElementById(told.row);
        if (x) for (const b of [x, ...x.querySelectorAll(".busy")]) if (b.classList.contains("busy")) { b.classList.remove("busy"); b.removeAttribute("aria-busy"); if (b === x && !told.warn) { x.classList.add("did"); x.open = false; } }
      }
    };
    const tick = ZB.watcher({
      hidden: () => document.hidden,
      // Not under a name being typed, and not under an answer on its way
      busy: () => !!cr.querySelector("form:focus-within, .busy"),
      stamp: () => cr.dataset.stamp,
      until: () => Number(cr.dataset.until) || 0,
      ask: async () => {
        const r = await fetch("/board/control-room/stamp", { credentials: "same-origin", cache: "no-store" }), until = r.headers.get("x-board-paused-until");
        if (until) { cr.dataset.until = until; cr.querySelector("[data-paused]").hidden = false; cr.querySelector("[data-live]").hidden = true; }
        return r.ok ? r.text() : null;
      },
      swap,
    });
    setInterval(tick, 15000);
    document.addEventListener("zb-reread", e => swap(e.detail));
    // The tab shows again: at once
    document.addEventListener("visibilitychange", tick);
  }

  // The item's upload: a video is made smaller before Upload sends it
  const one = document.querySelector("form[data-media] input[type=file]");
  if (one && typeof DataTransfer === "function") {
    const form = one.form, state = form.querySelector("[data-vstate]"), cancelBtn = form.querySelector("[data-vcancel]");
    one.addEventListener("change", async () => {
      const f = one.files[0];
      if (!f || !ZB.isVideoFile(f) || !state || !cancelBtn) return;
      const r = await prepare(f, t => { state.textContent = t; }, cancelBtn, form);
      const dt = new DataTransfer();
      if (r.file) dt.items.add(r.file);
      one.files = dt.files;
      state.textContent = r.file ? [T("Ready: {mb} MB", { mb: (r.file.size / 1048576).toFixed(1) }), r.note].filter(Boolean).join(". ") : r.note;
    });
  }
})();
