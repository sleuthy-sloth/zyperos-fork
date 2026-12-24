/* The build renders every link. JavaScript adds only the mobile disclosure. */
(() => {
  // The page's language's words for the ones this script writes (mk/site_i18n.py; none on the English page)
  const t = (() => { let w = {}; try { w = JSON.parse(document.getElementById('page-words')?.textContent || '{}'); } catch { /* English */ } return s => w[s] || s; })();
  const header = document.querySelector('[data-site-header]');
  if (!header) return;
  const toggle = header.querySelector('.zy-site-header__toggle');
  const menu = header.querySelector('.zy-site-header__links');
  const label = toggle.querySelector('[data-site-menu-label]');
  const nav = header.querySelector('.zy-site-header__nav');
  const mobile = matchMedia('(max-width: 900px)');
  // Above 900 px the links share one row with the logo. A language with
  // longer words may not fit in it: then the header takes the phone's menu
  // too (is-crowded in header.css), as the row itself measures.
  let crowded = false;
  const compact = () => mobile.matches || crowded;
  function measure() {
    header.classList.remove('is-crowded');
    const hidden = menu.hidden;
    menu.hidden = false;
    const was = crowded;
    crowded = !mobile.matches && nav.scrollWidth > nav.clientWidth;
    header.classList.toggle('is-crowded', crowded);
    menu.hidden = hidden;
    return crowded !== was;
  }
  let open = false;

  function setOpen(next, restoreFocus = false) {
    open = compact() && next;
    menu.hidden = compact() && !open;
    toggle.setAttribute('aria-expanded', String(open));
    label.textContent = open ? t('Close') : t('Menu');
    if (restoreFocus && compact()) toggle.focus();
  }
  function resize() {
    measure();
    const focusedLink = menu.contains(document.activeElement);
    const focusedToggle = document.activeElement === toggle;
    toggle.hidden = !compact();
    setOpen(false, compact() && focusedLink);
    if (!compact() && focusedToggle) menu.querySelector('a').focus();
  }
  toggle.addEventListener('click', () => setOpen(!open));
  header.addEventListener('keydown', event => {
    if (event.key === 'Escape' && open) {
      event.preventDefault();
      setOpen(false, true);
    }
  });
  menu.addEventListener('click', event => {
    if (event.target.closest('a') && open) setOpen(false, true);
  });
  document.addEventListener('click', event => {
    if (open && !header.contains(event.target)) setOpen(false, menu.contains(document.activeElement));
  });
  header.addEventListener('focusout', () => {
    setTimeout(() => {
      if (open && !header.contains(document.activeElement)) setOpen(false);
    }, 0);
  });
  mobile.addEventListener('change', resize);
  // A wider or narrower window above 900 px, or the web font arriving, can
  // change whether the row fits; a phone's own resizes (its address bar) never do
  let queued = false;
  addEventListener('resize', () => {
    if (mobile.matches || queued) return;
    queued = true;
    requestAnimationFrame(() => { queued = false; if (measure()) resize(); });
  });
  document.fonts?.ready.then(() => { if (measure()) resize(); });
  resize();

  // The globe: this page in each language (mk/site_i18n.py's lang_menu). It
  // works without this script, as a <details>; this closes it on a click
  // elsewhere and on Escape.
  const globe = header.querySelector('.zy-lang');
  if (globe) {
    document.addEventListener('click', event => { if (globe.open && !globe.contains(event.target)) globe.open = false; });
    globe.addEventListener('keydown', event => {
      if (event.key === 'Escape' && globe.open) { event.preventDefault(); globe.open = false; globe.querySelector('summary').focus(); }
    });
  }

  // A tip that arrived and has no answer yet: a note to its thank-you page. The
  // Board is asked only in a browser that opened Stripe from the tip page,
  // which the cookie zb_tip_ask says and nothing else (portal/src/tips.js)
  if (/(?:^|; )zb_tip_ask=1/.test(document.cookie) && !location.pathname.startsWith('/tips/')) {
    fetch('/board/tips/ask.json').then(r => r.ok ? r.json() : null).then(answer => {
      if (!answer || !answer.ask) return;
      const bar = document.createElement('aside'), heart = document.createElement('img'), go = document.createElement('a'), no = document.createElement('button');
      bar.className = 'lang-offer tip-ask';
      heart.src = '/pixel/icons/heart.png';
      heart.alt = '';
      go.href = '/tips/thanks';
      go.textContent = t('Your tip arrived. Show your name?');
      no.type = 'button';
      no.textContent = t('Close');
      no.addEventListener('click', () => { document.cookie = 'zb_tip_ask=; Path=/; Max-Age=0; Secure; SameSite=Lax'; bar.remove(); });
      bar.setAttribute('aria-label', go.textContent);
      bar.append(heart, go, no);
      // One bar at the foot at a time: the language's comes back on the next page
      document.querySelector('.lang-offer')?.remove();
      document.body.append(bar);
    }).catch(() => { /* the next page asks again */ });
  }

  // A visitor whose browser asks for another of the site's languages is
  // offered this page in it, in its own words, at the foot of the screen,
  // where it moves nothing. A pick in the globe or a footer's list, or No, is
  // kept: the offer does not come back. The pick is one for the whole site
  // and the Board (its cookie, zy_lang: portal/src/i18n.js), so it holds from
  // page to page: a link that still leads to another language is put right
  // before the page is drawn, by the script first in its head (mk/site_header.py).
  try {
    const list = [...header.querySelectorAll('.zy-lang a[hreflang]')];
    const here = document.documentElement.lang.toLowerCase();
    const of = w => list.find(a => {
      const c = a.hreflang.toLowerCase();
      if (w === c) return true;
      if (c === 'zh-hans') return /^zh(-cn|-sg|-hans.*)?$/.test(w);
      return w.split('-')[0] === c.split('-')[0];
    });
    const named = code => list.find(a => a.hreflang.toLowerCase() === String(code).toLowerCase());
    const keep = code => { if (named(code)) document.cookie = `zy_lang=${named(code).hreflang}; Path=/; Max-Age=31536000; Secure; SameSite=Lax`; };
    document.querySelectorAll('.zy-lang a[hreflang], .f-langs a[hreflang], footer .langs a[hreflang]').forEach(a => a.addEventListener('click', () => keep(a.hreflang)));
    const wanted = (navigator.languages || [navigator.language]).map(w => String(w).toLowerCase()).map(of).find(Boolean);
    let kept = (document.cookie.match(/(?:^|; )zy_lang=([\w-]+)/) || [])[1];
    if (!kept) {
      // A pick from before the site and the Board shared one
      try { kept = localStorage.getItem('zyperos-language'); } catch { /* a private window */ }
      if (kept) keep(kept);
    }
    // The Board has one address: a page read in a language takes it there
    if (list.length && here !== 'en') for (const type of ['click', 'auxclick']) document.addEventListener(type, event => {
      const link = event.target.closest?.('a[href]');
      if (link && link.origin === location.origin && /^\/(board(\/|$)|tips\/)/.test(link.pathname)) keep(here);
    }, true);
    if (wanted && wanted.hreflang.toLowerCase() !== here && !kept && !document.querySelector('meta[name=robots][content=noindex]')) {
      const bar = document.createElement('aside');
      bar.className = 'lang-offer';
      bar.lang = wanted.hreflang;
      bar.setAttribute('aria-label', wanted.textContent);
      const go = document.createElement('a');
      go.href = wanted.getAttribute('href') + location.search + location.hash;
      go.hreflang = wanted.hreflang;
      go.textContent = wanted.dataset.offer;
      go.addEventListener('click', () => keep(wanted.hreflang));
      const no = document.createElement('button');
      no.type = 'button';
      no.textContent = wanted.dataset.close;
      no.addEventListener('click', () => { keep(here); bar.remove(); });
      bar.append(go, no);
      document.body.append(bar);
    }
  } catch { /* the page in its own language */ }
})();
