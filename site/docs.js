/* The developer docs' script (mk/docs.py's pages): the search, the Copy
 * buttons, the book's pages on a phone, the part of the page that is in view,
 * the filter over the table of checks, and the arrow keys for the pages
 * before and after. No library. The search reads one static file,
 * /docs/search.json, the first time it opens, and asks no server. Every
 * text from that file and from the field is escaped before it goes in. */
(function () {
  'use strict';
  var doc = document, root = doc.documentElement;

  /* The words this script writes, in the page's language: the builder puts
     them in the page (mk/site_docs_i18n.py); with none, English. A word is
     text: where one goes into HTML it goes through esc() */
  var W = {};
  try { W = JSON.parse(doc.getElementById('docs-words').textContent); } catch (e) { W = {}; }
  function t(s) { return W[s] || s; }

  /* Copy */
  doc.querySelectorAll('[data-copy]').forEach(function (button) {
    button.addEventListener('click', function () {
      var text = button.closest('.code').querySelector('pre').innerText;
      var done = function () {
        button.textContent = t('Copied');
        button.classList.add('done');
        setTimeout(function () { button.textContent = t('Copy'); button.classList.remove('done'); }, 1400);
      };
      if (navigator.clipboard) navigator.clipboard.writeText(text).then(done, done); else done();
    });
  });

  /* The book's pages on a phone */
  var side = doc.querySelector('[data-nav]'), opener = doc.querySelector('[data-nav-open]');
  if (opener) opener.addEventListener('click', function () {
    if (!side) { location.href = '/docs/'; return; }
    var open = side.classList.toggle('open');
    opener.setAttribute('aria-expanded', open);
  });

  /* On this page: the part in view */
  var links = [].slice.call(doc.querySelectorAll('.toc a'));
  if (links.length && 'IntersectionObserver' in window) {
    var byId = {};
    links.forEach(function (a) { byId[a.getAttribute('href').slice(1)] = a; });
    var seen = new IntersectionObserver(function (entries) {
      entries.forEach(function (e) {
        if (!e.isIntersecting) return;
        links.forEach(function (a) { a.removeAttribute('aria-current'); });
        var a = byId[e.target.id];
        if (a) a.setAttribute('aria-current', 'true');
      });
    }, { rootMargin: '-80px 0px -70% 0px' });
    Object.keys(byId).forEach(function (id) { var el = doc.getElementById(id); if (el) seen.observe(el); });
    if (links[0]) links[0].setAttribute('aria-current', 'true');
  }

  /* ---- The search ---- */
  var dialog = doc.querySelector('[data-search]');
  var input = doc.querySelector('[data-search-input]');
  var list = doc.querySelector('[data-search-results]');
  var filters = doc.querySelector('[data-search-filters]');
  var count = doc.querySelector('[data-search-count]');
  var index = null;
  var kind = '', at = 0, shown = [];
  var KINDS = [t('Tutorial'), t('Guide'), t('Reference'), t('How it works')];
  var TRY = [t('start'), t('slot'), 'preflight', t('pull request'), t('card')];

  function esc(s) { return s.replace(/[&<>"]/g, function (c) { return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]; }); }

  function score(entry, words) {
    var t = entry.t.toLowerCase(), x = entry.x.toLowerCase(), total = 0;
    for (var i = 0; i < words.length; i++) {
      var w = words[i], s = 0;
      if (t === w) s = 100;
      else if (t.indexOf(w) === 0) s = 60;
      else if (new RegExp('(^|[^a-z0-9])' + w.replace(/[^a-z0-9_]/g, '')).test(t)) s = 40;
      else if (t.indexOf(w) > 0) s = 25;
      else if (x.indexOf(w) >= 0) s = 8;
      else if (entry.p.toLowerCase().indexOf(w) >= 0) s = 3;
      if (!s) return 0;
      total += s;
    }
    return total * (entry.w || 1) / 2 + (entry.u === '#' ? -6 : 0);
  }

  function mark(text, words) {
    var out = esc(text);
    words.forEach(function (w) {
      if (w.length < 2) return;
      out = out.replace(new RegExp('(' + w.replace(/[.*+?^${}()|[\]\\]/g, '\\$&') + ')', 'ig'), '<mark>$1</mark>');
    });
    return out;
  }

  function excerpt(text, words) {
    var low = text.toLowerCase(), where = -1;
    words.forEach(function (w) { var k = low.indexOf(w); if (k >= 0 && (where < 0 || k < where)) where = k; });
    if (where > 90) {
      var from = text.lastIndexOf(' ', where - 50);
      text = text.slice(from < 0 ? 0 : from + 1);
    }
    return text.slice(0, 190);
  }

  function run() {
    var q = input.value.trim().toLowerCase();
    var words = q.split(/\s+/).filter(Boolean);
    if (!words.length) {
      filters.innerHTML = '';
      count.textContent = '';
      list.innerHTML = '<div class="search-empty"><b>' + esc(t('Search every page')) + '</b>' + esc(t('Type a word, or the name of a check.')) + '<ul>' +
        TRY.map(function (w) { return '<li><button type="button" data-try="' + esc(w) + '">' + esc(w) + '</button></li>'; }).join('') + '</ul></div>';
      shown = [];
      return;
    }
    var all = [];
    index.forEach(function (e) { var s = score(e, words); if (s > 0) all.push({ e: e, s: s }); });
    all.sort(function (a, b) { return b.s - a.s; });
    var per = {};
    all.forEach(function (r) { per[r.e.k] = (per[r.e.k] || 0) + 1; });
    if (kind && !per[kind]) kind = '';
    filters.innerHTML = '<button type="button" data-kind="" aria-pressed="' + (!kind) + '">' + esc(t('All')) + '<span>' + all.length + '</span></button>' +
      KINDS.filter(function (k) { return per[k]; }).map(function (k) {
        return '<button type="button" data-kind="' + esc(k) + '" aria-pressed="' + (kind === k) + '">' + esc(k) + '<span>' + per[k] + '</span></button>';
      }).join('');
    shown = all.filter(function (r) { return !kind || r.e.k === kind; }).slice(0, 30);
    if (at >= shown.length) at = 0;
    count.textContent = all.length + ' ' + (all.length === 1 ? t('result') : t('results'));
    if (!shown.length) {
      list.innerHTML = '<div class="search-empty"><b>' + esc(t('Nothing for')) + ' "' + esc(input.value.trim()) + '"</b>' + esc(t('Try one word, or fewer letters.')) + '</div>';
      return;
    }
    list.innerHTML = shown.map(function (r, i) {
      var e = r.e, cls = (e.c ? 'is-code' : '') + (e.u === '#' && !e.c ? ' later' : '');
      var href = e.u;
      return '<a href="' + esc(href) + '" class="' + cls + '" role="option" aria-selected="' + (i === at) + '">' +
        '<b>' + mark(e.t, words) + '</b><span class="where">' + esc(e.k + ' / ' + e.p) + '</span>' +
        (e.x ? '<span class="x">' + mark(excerpt(e.x, words), words) + '</span>' : '') + '</a>';
    }).join('');
  }

  function select(n) {
    var rows = list.querySelectorAll('a');
    if (!rows.length) return;
    at = (n + rows.length) % rows.length;
    rows.forEach(function (a, i) { a.setAttribute('aria-selected', i === at); });
    rows[at].scrollIntoView({ block: 'nearest' });
  }

  function open(q) {
    if (!dialog) return;
    if (!dialog.open) dialog.showModal();
    if (q != null) input.value = q;
    at = 0;
    input.focus();
    if (index) { run(); return; }
    index = [];
    fetch(dialog.getAttribute('data-search-index') || '/docs/search.json').then(function (r) { return r.json(); }).then(function (rows) { index = rows; run(); }, function () {
      list.innerHTML = '<div class="search-empty"><b>' + esc(t('The search did not load')) + '</b>' + esc(t('Check the connection, then open the search again.')) + '</div>';
      index = null;
    });
  }

  if (dialog) {
    doc.querySelectorAll('[data-search-open]').forEach(function (b) { b.addEventListener('click', function () { open(); }); });
    input.addEventListener('input', function () { at = 0; run(); });
    input.addEventListener('keydown', function (ev) {
      if (ev.key === 'ArrowDown') { ev.preventDefault(); select(at + 1); }
      else if (ev.key === 'ArrowUp') { ev.preventDefault(); select(at - 1); }
      else if (ev.key === 'Enter') {
        ev.preventDefault();
        var a = list.querySelectorAll('a')[at];
        if (a && a.getAttribute('href') !== '#') location.href = a.href;
      }
    });
    filters.addEventListener('click', function (ev) {
      var b = ev.target.closest('[data-kind]');
      if (!b) return;
      kind = b.dataset.kind; at = 0; run(); input.focus();
    });
    list.addEventListener('click', function (ev) {
      var t = ev.target.closest('[data-try]');
      if (t) { input.value = t.dataset.try; run(); input.focus(); }
    });
    dialog.addEventListener('click', function (ev) { if (ev.target === dialog) dialog.close(); });
    var params = new URLSearchParams(location.search);
    if (params.has('q')) open(params.get('q'));
  }

  /* The table of checks: only the rows that have the typed words */
  var filter = doc.querySelector('[data-filter]');
  if (filter) {
    var rows = [].slice.call(doc.querySelectorAll('[data-filter-rows] tr'));
    var said = doc.querySelector('[data-filter-count]');
    /* The count in the page's language: a number has its place in the words */
    var count = function (n) { return n === 1 ? t('1 check') : t('{n} checks').replace('{n}', n); };
    said.textContent = count(rows.length);
    filter.addEventListener('input', function () {
      var words = filter.value.trim().toLowerCase().split(/\s+/).filter(Boolean), n = 0;
      rows.forEach(function (tr) {
        var text = tr.textContent.toLowerCase();
        var show = words.every(function (w) { return text.indexOf(w) >= 0; });
        tr.hidden = !show;
        if (show) n++;
      });
      said.textContent = count(n);
    });
  }

  doc.addEventListener('keydown', function (ev) {
    var typing = /^(INPUT|TEXTAREA|SELECT)$/.test(ev.target.tagName) || ev.target.isContentEditable;
    if (ev.metaKey || ev.ctrlKey || ev.altKey) {
      if ((ev.metaKey || ev.ctrlKey) && ev.key.toLowerCase() === 'k') { ev.preventDefault(); open(); }
      return;
    }
    if (typing || (dialog && dialog.open)) return;
    if (ev.key === '/') { ev.preventDefault(); open(); }
    else if (ev.key === 'ArrowLeft') { var p = doc.querySelector('[data-prev]'); if (p) location.href = p.href; }
    else if (ev.key === 'ArrowRight') { var n = doc.querySelector('[data-next]'); if (n) location.href = n.href; }
  });
})();
