/* The tip page. The checkouts are plain links and the currency choice works by
   CSS alone; this picks a first currency, puts one button with amounts in the
   links' place and shows the latest tips. */
(() => {
  // The first currency, from the visitor's first language: Brazil pays with
  // Pix, Europe in euros, everyone else in US dollars. A region decides when
  // the tag has one (pt-PT euros, fr-CA dollars); a bare language goes by
  // where most of its speakers are (pt Brazil, the EU's own languages euros).
  // ?currency=usd|eur|brl in the address picks one outright.
  const EUROPE = new Set(('AT BE BG HR CY CZ DK EE FI FR DE GR HU IE IT LV LT LU MT NL PL PT RO SK SI ES SE '
    + 'AD MC SM VA ME XK CH LI').split(' '));
  const EU_LANGUAGES = new Set('bg hr cs da nl et fi fr de el hu ga it lv lt mt pl ro sk sl es sv ca eu gl lb'.split(' '));
  const firstCurrency = () => {
    const asked = new URLSearchParams(location.search).get('currency');
    if (asked && /^(usd|eur|brl)$/i.test(asked)) return asked.toLowerCase();
    const tag = (navigator.languages && navigator.languages[0]) || navigator.language || '';
    const [language = '', ...rest] = tag.split('-');
    const region = rest.find(part => /^[A-Za-z]{2}$/.test(part));
    if (region) {
      const r = region.toUpperCase();
      return r === 'BR' ? 'brl' : EUROPE.has(r) ? 'eur' : 'usd';
    }
    const l = language.toLowerCase();
    return l === 'pt' ? 'brl' : EU_LANGUAGES.has(l) ? 'eur' : 'usd';
  };
  // The page's words in its language (mk/site_i18n.py writes #page-words on
  // /<dir>/tip/; English has none, so each word stays as it is)
  const words = (() => { try { return JSON.parse(document.getElementById('page-words')?.textContent || '{}'); } catch { return {}; } })();
  const t = (text, values = {}) => (words[text] || text).replace(/\{(\w+)\}/g, (all, name) => name in values ? values[name] : all);

  const choice = document.querySelector(`.tip-currency input[value="${firstCurrency()}"]`);
  if (choice) choice.checked = true;

  // One button in place of each currency's links: how often, how much, pay
  const card = document.querySelector('.tip-card');
  const go = card.querySelector('.tip-go');
  const often = card.querySelector('.tip-often');
  const amounts = card.querySelector('.tip-amounts');
  const note = card.querySelector('.tip-often-note');
  const title = document.getElementById('tip-card-title');
  const pays = [...card.querySelectorAll('.tip-pay')];
  let monthly = false, amount = null; // null: the currency's first; 0: Other
  const press = (group, on) => { for (const b of group.children) b.setAttribute('aria-pressed', on(b)); };

  const show = () => {
    const currency = card.querySelector('input[name=currency]:checked').value;
    const pay = pays.find(p => p.dataset.currency === currency), sign = pay.dataset.sign;
    const months = [...pay.querySelectorAll('[data-month]')];
    const list = monthly ? months.map(a => +a.dataset.month) : (pay.dataset.amounts || '').split(' ').filter(Boolean).map(Number);
    if (!list.includes(amount) && !(amount === 0 && !monthly)) amount = monthly ? list[0] : +pay.dataset.first;
    for (const p of pays) p.hidden = true;
    amounts.hidden = go.hidden = false;
    amounts.replaceChildren(...list.concat(monthly ? [] : 0).map(n => {
      const b = document.createElement('button');
      b.type = 'button';
      b.textContent = n ? sign + n : t('Other');
      b.setAttribute('aria-pressed', n === amount);
      b.addEventListener('click', () => { amount = n; press(amounts, x => x === b); link(); });
      return b;
    }));
    press(often, b => (b.dataset.often === 'month') === monthly);
    title.textContent = monthly ? t('A little each month.') : t('A little support.');
    const brl = currency === 'brl';
    note.textContent = monthly ? (brl ? t('Stop any time. Monthly tips use a card. Pix is for one time.') : t('Stop any time.'))
      : brl ? t('One time. No account. Pix asks for your CPF and adds a small tax, the IOF.') : t('One time. No account.');
    note.hidden = false;
    const link = () => {
      const url = new URL(monthly ? months.find(a => +a.dataset.month === amount).href : pay.querySelector('.tip-checkout').href);
      if (!monthly && amount) url.searchParams.set('prefilled_amount', amount * 100);
      go.href = url;
      go.textContent = monthly ? t('Give {amount} a month', { amount: sign + amount }) : amount ? t('Leave a {amount} tip', { amount: sign + amount }) : t('Choose the amount on Stripe');
    };
    link();
  };
  often.hidden = false;
  often.addEventListener('click', e => {
    const b = e.target.closest('button');
    if (b) { monthly = b.dataset.often === 'month'; amount = null; show(); }
  });
  card.addEventListener('change', e => { if (e.target.name === 'currency') { amount = null; show(); } });
  show();

  // The thank-you page opens only in the browser that paid: the Board leaves
  // a secret in a cookie here, and Stripe gets its fingerprint alone. With no
  // answer in a moment the tip goes on without it.
  let leaving = false;
  addEventListener('pageshow', () => { leaving = false; });
  go.addEventListener('click', async e => {
    if (e.metaKey || e.ctrlKey || e.shiftKey || e.altKey) return;
    e.preventDefault();
    if (leaving) return;
    leaving = true;
    const url = new URL(go.href);
    try {
      const r = await fetch('/board/tips/start', { method: 'POST', signal: AbortSignal.timeout(1500) });
      const { ref } = await r.json();
      if (r.ok && /^[0-9a-f]{64}$/.test(ref)) url.searchParams.set('client_reference_id', ref);
    } catch { /* no thank-you page this time */ }
    location.href = url;
  });

  // The latest tips, one moving row. Every text is set as text, never as HTML
  const wall = document.querySelector('.tip-wall');
  const ICONS = ['cassette', 'heart', 'pad', 'cart', 'star', 'floppy'];
  const SIGNS = { USD: '$', EUR: '€', BRL: 'R$ ' };
  const add = (to, tag, text) => { const e = to.appendChild(document.createElement(tag)); if (text) e.textContent = text; return e; };
  const DAY = 86400000;
  // A tip's day is its reader's: by the moment the Board gives for it (at), a
  // tip late in the evening is today's until the reader's own midnight. With no
  // moment there is only its day of UTC (day), and it is compared with UTC's
  const dayOf = d => Date.UTC(d.getFullYear(), d.getMonth(), d.getDate());
  const when = (tip, now) => {
    const at = new Date(tip.at || NaN), own = !Number.isNaN(at.getTime());
    const n = Math.round(own ? (dayOf(now) - dayOf(at)) / DAY : (Date.parse(now.toISOString().slice(0, 10)) - Date.parse(tip.day)) / DAY);
    return n <= 0 ? t('today') : n === 1 ? t('yesterday')
      : (own ? at : new Date(tip.day)).toLocaleDateString(document.documentElement.lang, { month: 'short', day: 'numeric', ...(own ? {} : { timeZone: 'UTC' }) });
  };
  const fill = (tips, count) => {
    const now = new Date(), today = Date.parse(now.toISOString().slice(0, 10));
    const days = tips.map(t => t.day).filter(Boolean).sort();
    // A quiet month: the names stay, the days go
    const dated = days.length && today - Date.parse(days[days.length - 1]) <= 30 * DAY;
    const row = document.createElement('ul');
    tips.forEach((tip, i) => {
      const li = add(row, 'li'), icon = add(li, 'img'), who = add(li, 'div');
      icon.src = `/pixel/icons/${ICONS[i % ICONS.length]}.png`;
      icon.alt = '';
      add(who, 'b', tip.anonymous ? t('Anonymous') : tip.name);
      const small = [tip.monthly && t('each month'), dated && tip.day && when(tip, now)].filter(Boolean).join(', ');
      if (small) add(who, 'small', small);
      add(li, 'strong', (SIGNS[tip.currency] || tip.currency + ' ') + (Number.isInteger(tip.amount) ? tip.amount : tip.amount.toFixed(2)));
      if (tip.words) add(li, 'q', tip.words);
    });
    if (count) {
      const b = document.createElement('b');
      b.textContent = t('{count} tips so far.', { count: count.toLocaleString(document.documentElement.lang) });
      wall.querySelector('.tip-wall-head p').prepend(b, ' ');
    }
    const belt = wall.querySelector('.tip-belt');
    belt.replaceChildren(row);
    wall.hidden = false;
    // The row again until it is wider than the widest window, then all of it
    // once more: the belt moves by half and starts over with no gap
    const again = Math.max(1, Math.ceil(Math.max(screen.width, innerWidth) / row.scrollWidth)) * 2;
    for (let i = 1; i < again; i++) { const c = row.cloneNode(true); c.setAttribute('aria-hidden', 'true'); belt.append(c); }
    // 48px a second, the pace Zyper walks at on it (tip.css, .walks)
    const pace = () => { belt.style.animationDuration = `${belt.scrollWidth / 2 / 48}s`; };
    pace();
    addEventListener('resize', pace);
    const hold = wall.querySelector('.tip-hold');
    hold.addEventListener('click', () => {
      const held = belt.classList.toggle('held');
      hold.setAttribute('aria-pressed', held);
    });
  };
  fetch('/board/tips/latest.json').then(r => r.ok ? r.json() : null).then(d => { if (d && d.tips.length) fill(d.tips, d.count); }).catch(() => {});
})();
