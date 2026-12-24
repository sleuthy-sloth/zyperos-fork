/* The Devices page (mk/devices_page.py): the search over the list in the page,
 * and two or three handhelds side by side. It reads nothing from the network,
 * and has no words of its own: they are the page's templates. ?q= and ?vs=
 * hold the answer and the pair, so a link sent in a chat opens on them. */
(() => {
  const $ = id => document.getElementById(id);
  const names = JSON.parse($('dv-names').textContent);
  const q = $('dv-q'), box = $('dv-answer'), which = $('board');
  const url = new URL(location.href);
  const key = s => s.toLowerCase().replace(/[^a-z0-9]/g, '');
  const make = id => $('dv-t-' + id).content.cloneNode(true);
  const all = names.filter(e => e.k !== 'same').map(e => ({ ...e, keys: [...new Set([...e.a, ...(e.p || []), e.n].map(key))] }));
  const same = names.filter(e => e.k === 'same');
  // What may follow a board's print and still be that board: its version and date.
  // One way to read each letter, so a long number that ends wrong is refused at once
  const tail = /^(?:v?\d|board)+(?:(?:panel|rev)\w*)?$|^(?:panel|rev)\w*$/;

  // A print stays in one piece at its dashes
  const whole = s => s.replace(/-/g, '\u2060-\u2060');

  function apart(a, b) { // letters to change to get from one to the other, two swapped as one
    let last = [], row = [...Array(b.length + 1).keys()];
    for (let i = 1; i <= a.length; i++) {
      const next = [i];
      for (let j = 1; j <= b.length; j++) {
        next[j] = Math.min(row[j] + 1, next[j - 1] + 1, row[j - 1] + (a[i - 1] !== b[j - 1]));
        if (i > 1 && j > 1 && a[i - 1] === b[j - 2] && a[i - 2] === b[j - 1]) next[j] = Math.min(next[j], last[j - 2] + 1);
      }
      last = row; row = next;
    }
    return row[b.length];
  }
  const alike = (a, b) => { let i = 0; while (i < a.length && a[i] === b[i]) i++; return i; };
  // 3 it is that one, 2 typed so far, 1 close: never more than close for a
  // name with other words after it, as RG35XX Plus is no RG35XX
  function match(e, k) {
    let best = [0, 0];
    for (const n of e.keys) {
      let m = [0, 0];
      if (n === k) m = [3, 99];
      else if (n.length > 4 && k.startsWith(n) && /\d/.test(n) && tail.test(k.slice(n.length))) m = [3, n.length];
      else if (n.startsWith(k)) m = [2, 50 - n.length];
      else if (k.length > 2 && n.includes(k)) m = [2, 20 - n.length];
      else if (k.length > 3 && (k.startsWith(n) && n.length > 3 || alike(k, n) > 5 || apart(k, n) <= (k.length > 7 ? 2 : 1))) m = [1, 0];
      if (m[0] > best[0] || m[0] === best[0] && m[1] > best[1]) best = m;
    }
    return best;
  }
  const state = k => make('states').querySelector(`[data-k="${k}"]`).textContent;
  function rowOf(e) {
    const li = document.createElement('li'), b = document.createElement('button');
    b.type = 'button'; b.dataset.find = e.n; b.textContent = e.n;
    const s = document.createElement('span'); s.className = 'dv-s-' + e.k; s.textContent = state(e.k);
    b.append(s); li.append(b); return li;
  }
  const cardOf = slug => document.querySelector(`.dv-card a[href$="/handhelds/${slug}/"]`)?.parentNode;
  function answer(e, typed) {
    const f = make(e.k);
    // By the print they typed, when it is one: it is what they have before them
    const said = [...e.a, ...(e.p || [])].filter(n => key(typed).startsWith(key(n)) && key(n) !== 'r36s' && /\d/.test(n) && /[a-z]/i.test(n)).sort((a, b) => key(a).length - key(b).length)[0];
    for (const n of f.querySelectorAll('[data-n]')) n.textContent = whole(e.k === 'runs' && e.b.length && said ? said : e.n);
    const w = f.querySelector('[data-w]'); if (w) w.textContent = e.w || '';
    const item = f.querySelector('[data-item]'); if (item) item.href = 'https://zyperos.com/board/' + e.i;
    const stage = document.createElement('div'); stage.className = 'dv-stage';
    if (e.k !== 'runs') return f;
    // The handheld beside its answer, so an owner sees it is theirs; a board shows its print
    const card = cardOf(e.s) || (e.b.length ? cardOf('r36s') : null);
    // A print that was typed shows its board, with that print on it, where a drawing of it exists
    const tk = key(typed), fit = (e.bd || []).filter(([p]) => p ? tk.startsWith(p) : !cardOf(e.s)).sort((a, b) => b[0].length - a[0].length)[0];
    if (fit) {
      stage.classList.add('dv-on-board'); stage.append($('dv-board-' + fit[1]).content.cloneNode(true));
      if (fit[0]) {
        const name = [...e.a, ...(e.p || [])].find(n => key(n) === fit[0]) || said;
        let i = 0, n = 0; while (i < typed.length && n < fit[0].length) { if (/[a-z0-9]/i.test(typed[i])) n++; i++; }
        // The name is the print's first word; what follows it, in the name or typed after it, is its second line
        const words = name.split(' '), rest = [words.slice(1).join(' '), typed.slice(i).trim().replace(/^[-_·\s]+/, '')].filter(Boolean).join(' ');
        // Each line keeps a width the drawing knows, so the ring holds what was typed too
        const put = (t, v) => { t.textContent = v; t.setAttribute('textLength', Math.min(+t.dataset.max, +t.dataset.per * v.length).toFixed(1)); };
        for (const t of stage.querySelectorAll('[data-line]')) { const at = +t.dataset.line; if (at === 0) put(t, words[0]); else if (at === 1 && rest) put(t, rest); else t.remove(); }
      }
    } else if (card) {
      const i = card.querySelector('.dv-pic img').cloneNode(); i.loading = 'eager'; stage.append(i);
      if (!cardOf(e.s)) { const tag = document.createElement('b'); tag.textContent = whole(said || e.n); stage.append(tag); }
    }
    if (card) {
      // What it does, as its card says it
      const does = (cardOf(e.s) || document.querySelector('.dv-clones')).querySelector('.dv-does').cloneNode(true);
      does.hidden = false; f.querySelector('[data-does]').replaceWith(does);
    }
    f.prepend(stage);
    for (const p of f.querySelectorAll('[data-pick]')) p.textContent = e.pick;
    // Its page in the visitor's language: the address the page's own link to it has
    f.querySelector('[data-page]').href = document.querySelector(`.dv a[href$="/handhelds/${e.s}/"]`)?.getAttribute('href') || '/handhelds/' + e.s + '/';
    // The rows the typed print names, by the longest of it a row has; every row for a name
    const k = key(typed), number = /^\d{4}$/.test(k);
    const fits = r => number ? 4 * r.n.includes(k) : k === 'r36s' ? 0 : Math.max(...r.n.split(' · ')[0].split(' or ').map(key).map(y => y.startsWith(k) ? k.length : y.length > 4 && k.startsWith(y) ? y.length : 0));
    const best = Math.max(0, ...e.b.map(fits)), rows = best ? e.b.filter(r => fits(r) === best) : e.b;
    // An R36S by its name alone has too many boards to list: the board below asks which
    const mode = !rows.length ? 'plain' : !best && rows.length > 6 && !rows[0].c ? 'print' : 'board';
    for (const m of ['plain', 'board', 'print']) if (m !== mode) f.querySelector(`[data-${m}]`).remove();
    const ul = f.querySelector('[data-rows]'), clone = mode === 'board' && rows.length > 1 && rows.every(r => r.c);
    if (mode === 'board') for (const r of rows) { const li = document.createElement('li'); li.textContent = r.n; ul.append(li); } else ul.remove();
    if (!clone) f.querySelector('[data-many-clone]').remove();
    if (clone || mode !== 'board' || rows.length < 2) f.querySelector('[data-many]').remove();
    if (mode !== 'print') f.querySelector('[data-open-board]').remove();
    return f;
  }
  function more(list, close) {
    const f = make('more');
    f.querySelector(close ? '[data-also]' : '[data-close]').remove();
    f.querySelector('ul').append(...list.slice(0, 6).map(rowOf));
    return f;
  }
  function find(typed, asked) {
    const k = key(typed);
    box.replaceChildren(); box.hidden = !k; box.removeAttribute('data-k');
    // An R36S by its name alone: which board is the next question
    if (k && asked) which.open = ['r36s', 'r36sclone', 'faker36s'].includes(k);
    if (!k) return;
    const hits = all.map(e => ({ e, m: match(e, k) })).filter(x => x.m[0]).sort((a, b) => b.m[0] - a.m[0] || b.m[1] - a.m[1]);
    let sure = hits.filter(x => x.m[0] === 3 && x.m[1] === hits[0].m[1]).map(x => x.e);
    const typing = hits.filter(x => x.m[0] === 2).map(x => x.e);
    if (!sure.length && typing.length === 1) sure = typing;
    const rest = hits.map(x => x.e).filter(e => !sure.includes(e));
    if (sure.length > 1) {
      const s = same.find(x => x.a.some(a => k.startsWith(key(a)))), f = make('same');
      const w = f.querySelector('[data-w]'); if (s) w.textContent = s.w; else w.remove();
      const ul = document.createElement('ul'); ul.className = 'dv-more'; ul.append(...sure.map(rowOf)); f.append(ul);
      box.append(f); box.dataset.k = 'runs';
    } else if (sure.length) {
      box.append(answer(sure[0], typed)); box.dataset.k = sure[0].k;
      const near = rest.filter(e => match(e, k)[0] > 1);
      if (near.length) box.append(more(near, false));
    } else if (typing.length) {
      const ul = document.createElement('ul'); ul.className = 'dv-more'; ul.append(...typing.slice(0, 8).map(rowOf)); box.append(ul); box.dataset.k = 'typing';
    } else {
      const f = make('none'); f.querySelector('[data-n]').textContent = typed.trim();
      f.querySelector('[data-search]').href = 'https://zyperos.com/board?q=' + encodeURIComponent(typed.trim());
      box.append(f); box.dataset.k = 'none';
      if (rest.length) box.append(more(rest, true));
    }
  }
  function keep(name, value) {
    if (value) url.searchParams.set(name, value); else url.searchParams.delete(name);
    history.replaceState(null, '', url.pathname + url.search.replace(/%2C/g, ',') + url.hash);
  }
  const ask = t => { q.value = t; find(t, true); keep('q', t.trim()); };
  q.addEventListener('input', () => { find(q.value, true); keep('q', q.value.trim()); });
  q.form.addEventListener('submit', e => { e.preventDefault(); find(q.value, true); q.blur(); });
  document.addEventListener('click', e => {
    if (e.target.closest('[data-open-board]')) { which.open = true; which.scrollIntoView({ block: 'start' }); return; }
    const b = e.target.closest('[data-find]'); if (!b) return;
    ask(b.dataset.find); q.form.scrollIntoView({ block: 'start' });
    // Pressed with the keyboard (a click that no pointer made): the button is gone with the old answer, or shut
    // away with the board, so the field takes the focus, with the name in it. Not for a finger: a phone would open its keyboard
    if (!e.detail) q.focus({ preventScroll: true });
  });

  // ---- the families' chips
  const filter = document.querySelector('.dv-filter'), chips = [...filter.querySelectorAll('button')];
  filter.hidden = false;
  for (const c of chips) c.addEventListener('click', () => {
    for (const x of chips) x.setAttribute('aria-pressed', String(x === c));
    for (const x of document.querySelectorAll('.dv-card, .dv-clones')) x.hidden = !!c.dataset.family && x.dataset.family !== c.dataset.family;
  });

  // ---- side by side: each column under its handheld's picture and its picker
  const table = document.querySelector('.dv-table table'), picks = [...document.querySelectorAll('select[data-pick]')];
  const diff = $('dv-diff'), entire = $('dv-whole'), plus = $('dv-plus');
  const heads = new Map([...table.querySelectorAll('thead [data-h]')].map(h => [h.dataset.h, h])), known = [...heads.keys()];
  for (const [, h] of heads) { // the card's own picture
    const img = cardOf(h.querySelector('a').getAttribute('href').match(/handhelds\/([^/]+)/)[1])?.querySelector('.dv-pic img');
    if (img) { const i = img.cloneNode(); i.loading = 'lazy'; h.prepend(i); }
  }
  let chosen = (url.searchParams.get('vs') || '').split(',').filter(h => known.includes(h)).slice(0, 3), every = false;
  if (chosen.length < 2) chosen = [...new Set([...chosen, 'brick', 'r36s'].filter(h => known.includes(h)))].slice(0, 2);
  const labels = [entire.textContent, entire.dataset.few];
  function draw() {
    entire.textContent = labels[+every]; table.classList.toggle('dv-every', every);
    diff.parentNode.hidden = every; plus.hidden = every || chosen.length > 2;
    document.querySelector('.dv-legend-table').hidden = !every;
    picks.forEach((s, i) => { s.value = chosen[i] || ''; s.hidden = every || !chosen[i]; if (chosen[i] && !every) heads.get(chosen[i]).append(s); });
    // Under a picker the handheld's link is there for a screen reader alone: Tab passes what shows nothing
    for (const h of heads.values()) { const a = h.querySelector('a'); if (every) a.removeAttribute('tabindex'); else a.tabIndex = -1; }
    // The columns stand in the order picked
    for (const tr of table.rows) {
      if (tr.classList.contains('dv-group')) { tr.cells[0].colSpan = every ? known.length + 1 : chosen.length + 1; continue; }
      const cells = new Map([...tr.querySelectorAll('[data-h]')].map(c => [c.dataset.h, c]));
      for (const h of every ? known : [...chosen, ...known.filter(h => !chosen.includes(h))]) { const c = cells.get(h); c.hidden = !every && !chosen.includes(h); tr.append(c); }
      if (tr.parentNode.tagName === 'TBODY') tr.hidden = !every && diff.checked && new Set(chosen.map(h => cells.get(h).textContent)).size < 2;
    }
    let group = null, any = false;
    const close = () => { if (group) group.hidden = !any; };
    for (const tr of table.tBodies[0].rows) if (tr.classList.contains('dv-group')) { close(); group = tr; any = false; } else any = any || !tr.hidden;
    close();
    $('dv-same').hidden = ![...table.tBodies[0].rows].every(r => r.hidden);
    hide(); fit();
    if (!tab || !seen(tab)) rove([...table.querySelectorAll('tbody td')].find(seen));
  }
  picks.forEach((s, i) => s.addEventListener('change', () => {
    const was = chosen[i], twin = chosen.indexOf(s.value);
    if (!s.value) chosen.splice(i, 1);
    else { if (twin >= 0 && twin !== i) chosen[twin] = was; chosen[i] = s.value; }
    keep('vs', chosen.join(',')); draw();
    // draw() moved the picker with its column, which takes the focus from it; one that was removed leaves it to the button that adds
    (s.hidden ? plus : s).focus();
  }));
  plus.addEventListener('click', () => { chosen.push(known.find(h => !chosen.includes(h))); keep('vs', chosen.join(',')); draw(); picks[2].focus(); });
  diff.addEventListener('change', draw);
  entire.addEventListener('click', () => { every = !every; draw(); });
  document.querySelector('.dv-picks').hidden = false;

  // ---- a cell pointed at: its row and its column light up to their names, and
  // a label says the three in words. By the pointer, by the keyboard (one cell
  // takes Tab, the arrows move from it) and by a tap, which a second tap or a
  // tap elsewhere takes back
  const frame = table.parentNode, tip = document.createElement('div'), band = document.createElement('i');
  const full = new Map([...picks[0].options].map(o => [o.value, o.textContent]));
  tip.className = 'dv-say'; tip.id = 'dv-tip'; tip.hidden = true; tip.setAttribute('role', 'tooltip');
  tip.append(document.createElement('b'), document.createElement('span'));
  band.className = 'dv-band'; band.hidden = true;
  frame.append(band, tip);
  table.style.setProperty('--dv-n', known.length);
  for (const c of table.querySelectorAll('tbody td')) c.tabIndex = -1;
  let at = null, lit = [], tab = null, was = null, touch = false;
  const cellOf = t => (t && t.closest ? t.closest('.dv-table tbody td') : null);
  const seen = c => !c.hidden && !c.parentNode.hidden;
  const rove = c => { if (tab) tab.tabIndex = -1; tab = c || null; if (c) c.tabIndex = 0; };
  // The names stay at the top only in a table that fits its frame: one that scrolls sideways cannot
  const fit = () => frame.classList.toggle('dv-fits', table.offsetWidth <= frame.clientWidth);
  function place() { // over the cell, or under it where the names or the screen's top are too near; never out of the frame
    if (!at) return;
    const c = at.getBoundingClientRect(), f = frame.getBoundingClientRect(), w = tip.offsetWidth, h = tip.offsetHeight;
    const top = Math.max(0, heads.get(at.dataset.h).getBoundingClientRect().bottom);
    const x = Math.max(8, Math.min(c.left + c.width / 2 - w / 2 - f.left - frame.clientLeft, frame.clientWidth - w - 8));
    tip.style.left = x + frame.scrollLeft + 'px';
    tip.style.top = (c.top - h - 8 >= top ? c.top - h - 8 : c.bottom + 8) - f.top - frame.clientTop + 'px';
  }
  function hide() {
    if (!at) return;
    for (const x of lit) x.classList.remove('dv-row', 'dv-col', 'dv-at');
    at.removeAttribute('aria-describedby'); at = null; lit = []; tip.hidden = band.hidden = true;
  }
  function show(c) {
    if (c === at) return;
    hide();
    const row = c.parentNode, head = heads.get(c.dataset.h), body = table.tBodies[0];
    tip.firstChild.textContent = full.get(c.dataset.h) + frame.dataset.sep + row.cells[0].textContent;
    tip.lastChild.className = c.className; tip.lastChild.textContent = c.textContent;
    at = c; lit = [row, head, c];
    row.classList.add('dv-row'); head.classList.add('dv-col'); c.classList.add('dv-at');
    // The column's band is one piece from its name to the table's end, under the groups' titles too
    band.style.cssText = `left:${table.offsetLeft + c.offsetLeft}px;width:${c.offsetWidth}px;top:${table.offsetTop + body.offsetTop}px;height:${body.offsetHeight}px`;
    c.setAttribute('aria-describedby', 'dv-tip'); tip.hidden = band.hidden = false; place();
  }
  table.addEventListener('pointerover', e => { if (e.pointerType === 'mouse') { const c = cellOf(e.target); if (c) show(c); else hide(); } });
  table.addEventListener('pointerleave', e => { if (e.pointerType === 'mouse') hide(); });
  table.addEventListener('focusin', e => { const c = cellOf(e.target); if (c) { rove(c); show(c); } });
  table.addEventListener('focusout', e => { if (cellOf(e.target) && !cellOf(e.relatedTarget)) hide(); });
  table.addEventListener('keydown', e => {
    const c = cellOf(e.target), d = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1], Home: [-99, 0], End: [99, 0] }[e.key];
    if (!c || e.altKey || e.ctrlKey || e.metaKey) return;
    if (e.key === 'Escape') return hide();
    if (!d) return;
    const rows = [...table.tBodies[0].rows].filter(r => !r.hidden && !r.classList.contains('dv-group')), line = r => [...r.cells].filter(x => x.tagName === 'TD' && !x.hidden);
    const to = line(rows[Math.max(0, Math.min(rows.indexOf(c.parentNode) + d[1], rows.length - 1))]);
    e.preventDefault();
    to[Math.max(0, Math.min(line(c.parentNode).indexOf(c) + d[0], to.length - 1))].focus();
  });
  addEventListener('pointerdown', e => { touch = e.pointerType !== 'mouse'; was = at; if (touch && !table.contains(e.target)) hide(); }, true);
  table.addEventListener('click', e => { if (!touch) return; const c = cellOf(e.target); if (c && c !== was) show(c); else hide(); });
  const stick = () => { frame.classList.toggle('dv-stuck', table.tHead.rows[0].cells[0].getBoundingClientRect().top > table.getBoundingClientRect().top + 1); place(); };
  addEventListener('scroll', stick, { passive: true });
  addEventListener('resize', () => { fit(); stick(); });
  frame.addEventListener('scroll', place, { passive: true });
  draw();
  if (url.searchParams.get('q')) { q.value = url.searchParams.get('q').slice(0, 60); find(q.value, true); }
})();
