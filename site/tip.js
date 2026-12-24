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
  // A tip's date. The list has each tip's day of UTC and no time, so the page
  // cannot tell its reader's today from yesterday, and says neither. Where UTC
  // is a day ahead of the reader, a tip of this evening has tomorrow's day: it
  // came on the reader's own today, and has that date
  const dateOf = d => `${d.getFullYear()}-${String(d.getMonth() + 1).padStart(2, '0')}-${String(d.getDate()).padStart(2, '0')}`;
  const when = (day, now) => {
    const own = dateOf(now);
    return new Date(day > own ? own : day).toLocaleDateString(document.documentElement.lang, { month: 'short', day: 'numeric', timeZone: 'UTC' });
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
      const small = [tip.monthly && t('each month'), dated && tip.day && when(tip.day, now)].filter(Boolean).join(', ');
      if (small) add(who, 'small', small);
      add(li, 'strong', (SIGNS[tip.currency] || tip.currency + ' ') + (Number.isInteger(tip.amount) ? tip.amount : tip.amount.toFixed(2)));
      if (tip.words) add(li, 'q', tip.words);
    });
    if (count) {
      const b = document.createElement('b');
      b.textContent = t('{count} tips so far.', { count: count.toLocaleString(document.documentElement.lang) });
      wall.querySelector('.tip-wall-head p').prepend(b, ' ');
    }
    const belt = wall.querySelector('.tip-belt'), track = document.createElement('div');
    track.append(row);
    belt.replaceChildren(track);
    wall.hidden = false;
    treadmill(belt, track, row, tips.length);
  };

  // The row is a belt that goes round, by itself or by hand, and Zyper walks on
  // it. One number moves both, the px the belt goes in a frame (to the left is
  // more), so his paws stay where they are on the cards
  const treadmill = (belt, track, row, cards) => {
    const zyper = wall.querySelector('.tip-wall-head .zyper-side'), strip = add(zyper, 'i');
    const hold = wall.querySelector('.tip-hold');
    const calm = matchMedia('(prefers-reduced-motion: reduce)');
    const OWN = 48; // px a second, the belt by itself
    // How he goes, slow to fast: his strip (tip.css) and its frames, one for
    // each cell of ground in a whole step; the cells a second where he changes
    // up from it, and down to the one before; how fast his legs keep up with the
    // belt, and the most they go on a faster one: no more than the 60 frames a
    // second a screen shows, so every one of a step is seen, in order
    const GAITS = [['stands', 8, 2], ['walks', 12, 45, 1, 45, 54], ['runs', 26, Infinity, 32, 50, 60]];
    for (const name of ['stand', 'run']) new Image().src = `/pixel/zyper-side/${name}.png`; // there before he needs them
    let turn = 0, at = 0, cell = 3;     // one row's width, where the belt is in it, px in a cell
    let speed = OWN, pace = OWN;        // px a second: let go, and as it really moves
    let pull = 0, push = 0, soft = .08; // px still to go from a wheel or a key, how fast, over how long
    let grip = null, over = false, keyed = false, held = false;
    let way = 1, since = 0, step = 0, shown = -1; // his place in GAITS, less than 0 to the left
    let legs = OWN / 3, owed = 0;                 // cells a second they go, and still to go of his first whole step in a run
    let going = 0, last = 0, seen = false;

    // How much of the way to go in dt seconds, to get there softly in about t
    const near = (dt, t) => 1 - Math.exp(-dt / t);
    const draw = () => { track.style.transform = `translate3d(${-at}px, 0, 0)`; };
    const face = to => {
      const [was, frames] = GAITS[Math.abs(way)], [name, next] = GAITS[Math.abs(to)];
      // On from the same part of the step, or the frame most like him standing
      step = way ? step / frames * next : next / 4;
      legs *= Math.sign(to * way); // from a stand, from nothing; turned round, the other way
      if (Math.abs(to) !== 2) owed = 0;
      else if (Math.abs(way) !== 2) owed = next;
      way = to;
      shown = -1;
      zyper.classList.replace(was, name);
      if (to) zyper.style.transform = to < 0 ? 'scaleX(-1)' : '';
    };
    const walk = (now, dt, move) => {
      pace += (move / dt - pace) * near(dt, .04);
      // He sets off at once. He changes, turns or stops only when the belt has
      // gone so for a moment, and until then he steps back with it
      const cells = Math.abs(pace) / cell;
      let to = Math.abs(way);
      while (cells > GAITS[to][2]) to++;
      while (to && cells < GAITS[to][3]) to--;
      to *= Math.sign(pace);
      const early = owed > 0 && Math.abs(to) !== 2; // too soon to stop running
      const change = to !== way && !early && (!way || now - since > (!to ? 200 : to * way < 0 ? 120 : 80));
      if (change) face(to);
      if (change || to === way) since = now;
      if (!way) return;
      const [, frames, , , keep, most] = GAITS[Math.abs(way)], on = Math.sign(way);
      let go;
      if (cells <= keep && !early) {
        go = move * on / cell;
        legs = pace * on / cell;
      } else {
        // More than his legs can do, or his first step in a run to end: their
        // own pace, up to it and down from it softly
        const own = keep + (most - keep) * near(cells - keep, most - keep);
        legs += ((early ? GAITS[1][2] : own * Math.sign(pace) * on) - legs) * near(dt, .1);
        go = legs * dt;
      }
      step += go;
      owed -= go;
      const frame = (Math.floor(step) % frames + frames) % frames;
      if (frame !== shown) strip.style.transform = `translateX(${-100 * frame / frames}%)`;
      shown = frame;
    };
    const frame = now => {
      // After a stop or a hidden tab it goes on from where it was
      const dt = Math.max(.001, Math.min(last ? .05 : .016, (now - last) / 1000));
      const goal = held || over || keyed || grip ? 0 : OWN;
      let move = pull;
      last = now;
      if (grip && grip.moved) pull = push = speed = 0;
      else {
        speed += (goal - speed) * near(dt, grip ? .08 : .4);
        if (!goal && Math.abs(speed) < 1) speed = 0;
        push += (pull / soft - push) * near(dt, soft / 4);
        if (Math.abs(pull) < .3 && Math.abs(push) < 3) pull = push = 0;
        pull -= push * dt;
        move = (speed + push) * dt;
      }
      at = ((at + move) % turn + turn) % turn;
      draw();
      walk(now, dt, move);
      going = 0;
      if (goal || speed || pull || way) run();
      else last = pace = 0;
    };
    const run = () => {
      if (!seen || calm.matches) last = 0;
      else if (!going) going = requestAnimationFrame(frame);
    };

    // The row again until a window's width of it is left at the end of the
    // first: there the belt starts over, with no gap
    const measure = () => {
      const before = turn;
      turn = row.getBoundingClientRect().width || 1;
      at = before ? at / before * turn : 0;
      while ((track.children.length - 1) * turn < innerWidth) {
        const copy = row.cloneNode(true);
        copy.setAttribute('aria-hidden', 'true');
        track.append(copy);
      }
      cell = +getComputedStyle(zyper).getPropertyValue('--k') || cell;
      draw();
    };
    // Reduced motion: a plain row that scrolls (tip.css), and he stands
    const settle = () => {
      belt.scrollLeft = 0;
      if (calm.matches) { grip = null; speed = pull = push = pace = 0; belt.classList.remove('pulled'); if (way) face(0); }
      run();
    };
    measure();
    settle();
    addEventListener('resize', measure);
    calm.addEventListener('change', settle);
    new IntersectionObserver(seens => { seen = seens[seens.length - 1].isIntersecting; run(); }).observe(wall);

    hold.addEventListener('click', () => { held = !held; hold.setAttribute('aria-pressed', held); run(); });
    belt.addEventListener('pointerenter', e => { over = e.pointerType !== 'touch'; run(); });
    belt.addEventListener('pointerleave', () => { over = false; run(); });
    belt.addEventListener('focus', () => { keyed = belt.matches(':focus-visible'); run(); });
    belt.addEventListener('blur', () => { keyed = false; run(); });

    belt.addEventListener('pointerdown', e => {
      if (calm.matches || e.button || !e.isPrimary) return;
      grip = { id: e.pointerId, x: e.clientX, y: e.clientY, moved: false };
      pull = 0;
      belt.setPointerCapture(e.pointerId);
      run();
    });
    belt.addEventListener('pointermove', e => {
      if (!grip || e.pointerId !== grip.id) return;
      const x = grip.x - e.clientX;
      if (grip.moved) pull += x;
      else {
        if (Math.abs(x) < 4 || Math.abs(x) < Math.abs(grip.y - e.clientY)) return;
        grip.moved = true;
        pull = 0;
        belt.classList.add('pulled');
        getSelection().removeAllRanges();
      }
      grip.x = e.clientX;
      run();
    });
    const letGo = e => {
      if (!grip || e.pointerId !== grip.id) return;
      if (grip.moved) speed = Math.max(-4000, Math.min(4000, pace));
      grip = null;
      belt.classList.remove('pulled');
      run();
    };
    for (const end of ['pointerup', 'pointercancel', 'lostpointercapture']) belt.addEventListener(end, letGo);
    // A press pulls the belt and selects nothing; two still select a word
    belt.addEventListener('mousedown', e => { if (!calm.matches && !e.button && e.detail < 2) e.preventDefault(); });
    belt.addEventListener('dragstart', e => e.preventDefault());

    // Sideways, or Shift and a wheel. Up and down is the page's
    belt.addEventListener('wheel', e => {
      const x = e.deltaX || (e.shiftKey ? e.deltaY : 0);
      if (calm.matches || e.ctrlKey || Math.abs(x) <= (e.shiftKey ? 0 : Math.abs(e.deltaY))) return;
      e.preventDefault();
      pull += x * [1, 16, innerWidth][e.deltaMode];
      soft = .08;
      run();
    }, { passive: false });
    // A card for each press, and on and on while the key is down
    belt.addEventListener('keydown', e => {
      const to = { ArrowRight: 1, ArrowLeft: -1 }[e.key];
      if (!to || calm.matches || e.altKey || e.ctrlKey || e.metaKey || e.shiftKey) return;
      e.preventDefault();
      pull = (e.repeat ? 0 : pull) + to * turn / cards;
      soft = .25;
      run();
    });
  };
  fetch('/board/tips/latest.json').then(r => r.ok ? r.json() : null).then(d => { if (d && d.tips.length) fill(d.tips, d.count); }).catch(() => {});
})();
