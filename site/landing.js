/* Progressive enhancements. The page and first screenshots need no script. */
(() => {
  // The page's language's words for the ones this script writes (mk/site_i18n.py; none on the English page)
  const t = (() => { let w = {}; try { w = JSON.parse(document.getElementById('page-words')?.textContent || '{}'); } catch { /* English */ } return s => w[s] || s; })();
  const reduce = matchMedia('(prefers-reduced-motion: reduce)');
  // The hero's Pause (its legend, under its handhelds) pauses every motion
  // on the page: the handhelds, the systems' art, the tour's slides
  const motionButton = document.querySelector('.hero-pause');
  let userPaused = false;
  const paused = () => userPaused || reduce.matches;
  function updateMotion() {
    document.documentElement.classList.toggle('motion-paused', paused());
    motionButton.setAttribute('aria-pressed', String(paused()));
    motionButton.querySelector('.legend-word').textContent = reduce.matches ? t('Motion off') : userPaused ? t('Play') : t('Pause');
    motionButton.disabled = reduce.matches;
    if (paused()) document.getAnimations().forEach(animation => animation.cancel());
    document.dispatchEvent(new CustomEvent('zyperos-motion', { detail: { paused: paused() } }));
  }
  motionButton.hidden = false;
  motionButton.addEventListener('click', () => { userPaused = !userPaused; updateMotion(); });
  reduce.addEventListener('change', updateMotion);
  updateMotion();

  // The handhelds, from site/devices.json (mk/site_devices.py puts the list
  // in the page), and the one the page shows: the hero's choice. An inline
  // script there has already restored ?device=<id>, #<id> or the last one.
  const { devices: DEVICES } = JSON.parse(document.querySelector('#device-data').textContent);
  const device = () => DEVICES.some(d => d.id === document.documentElement.dataset.device) ? document.documentElement.dataset.device : DEVICES[0].id;
  const info = id => DEVICES.find(d => d.id === id) || DEVICES[0];
  // A capture by the first handheld's name, as the chosen one has it: its
  // own (img/<captures>/), its swap for that screen, or the page's own
  function shot(name, dark = false, which = device()) {
    const d = info(which);
    const own = d.swap[name] && d.shots.includes(d.swap[name]) ? d.swap[name] : name;
    if (d.captures && d.shots.includes(own)) {
      return { path: `img/${d.captures}/${dark && d.dark.includes(own) ? 'dark/' : ''}${own}.png`, alt: d.alts[own] };
    }
    return { path: `img/${dark ? 'dark/' : ''}${name}.png` };
  }
  document.documentElement.dataset.device = device();
  // The choice in the address, ?device=<id>, so a link opens the page on it;
  // the first handheld, the page's own, needs none. The rest of the address
  // (a section's #) stays, and no history entry is added.
  function keepInAddress(which) {
    try {
      const url = new URL(location.href);
      if (which === DEVICES[0].id) url.searchParams.delete('device');
      else url.searchParams.set('device', which);
      if (url.href !== location.href) history.replaceState(history.state, '', url);
    } catch { /* an address the page cannot rewrite, a file:// one */ }
  }
  keepInAddress(device());

  // Decode first, then replace. A slow previous request cannot win a later click.
  const screens = {
    home: { image: 'systems', dark: true, title: t('A familiar face. A whole new home.'), copy: t('Animated art for every system. A cartridge slides in. A handheld comes to life.'), alt: t('ZyperOS home with the new PlayStation illustration.') },
    library: { image: 'shelf-n64', dark: true, title: t('Your games, cover by cover.'), copy: t('Real box art. Video previews. All your favorites, ready for another round.'), alt: t('Nintendo 64 library with Super Mario 64, Mario Kart 64, and Ocarina of Time.') },
    theme: { image: 'theme', title: t('A little more you.'), copy: t('Choose your accent, background, and corners. See your new look before you leave the menu.'), alt: t('ZyperOS Theme settings with accent colors and light and dark previews.') },
    music: { image: 'mp4', title: t('Let the soundtrack follow.'), copy: t('Albums, audiobooks, and videos share a shelf of their own. One button opens it from anywhere.'), alt: t('MP4 shelf with an album, a film, and an audiobook.') },
    menu: { image: 'menu', dark: true, title: t('Everything in its place.'), copy: t('Six clear tabs. A menu that remembers where you left it. Less searching, more playing.'), alt: t('ZyperOS settings menu with six tabs.') }
  };
  const image = document.querySelector('#tour-image');
  const tabs = [...document.querySelectorAll('[data-screen]')];
  const themes = [...document.querySelectorAll('[data-theme]')];
  const themeControl = document.querySelector('.screen-theme');
  let selected = 'home', appearance = 'light', requested = 0;
  let wantedScreen = selected, wantedAppearance = appearance;
  const status = document.createElement('p');
  status.className = 'small';
  status.setAttribute('role', 'status');
  status.hidden = true;
  document.querySelector('.screen-description').append(status);
  async function chooseScreen(key, theme) {
    wantedScreen = key; wantedAppearance = theme;
    const ticket = ++requested, screen = screens[key];
    const own = shot(screen.image, screen.dark && theme === 'dark'), src = own.path;
    const next = new Image(); next.src = src;
    try { await next.decode(); }
    catch {
      if (ticket === requested) {
        status.hidden = false;
        status.textContent = t('This screen could not load. Select it to try again.');
      }
      return;
    }
    if (ticket !== requested) return;
    selected = key; appearance = theme;
    image.getAnimations().forEach(animation => animation.cancel());
    image.src = src; image.alt = own.alt || screen.alt;
    tabs.forEach(button => button.setAttribute('aria-pressed', String(button.dataset.screen === key)));
    themes.forEach(button => button.setAttribute('aria-pressed', String(button.dataset.theme === theme)));
    document.querySelector('#screen-title').textContent = screen.title;
    document.querySelector('#screen-copy').textContent = screen.copy;
    document.querySelector('.screen-index').textContent = `0${Object.keys(screens).indexOf(key) + 1} / 05`;
    themeControl.hidden = !screen.dark;
    document.querySelector('#music-link').hidden = key !== 'music';
    status.hidden = true;
    if (!paused()) image.animate([{ opacity: .35, transform: 'translateY(8px)' }, { opacity: 1, transform: 'translateY(0)' }], { duration: 420, easing: 'cubic-bezier(.22,1,.36,1)' });
  }
  document.querySelector('.screen-tabs').hidden = false;
  themeControl.hidden = false;
  tabs.forEach(button => button.addEventListener('click', () => chooseScreen(button.dataset.screen, wantedAppearance)));
  themes.forEach(button => button.addEventListener('click', () => chooseScreen(wantedScreen, button.dataset.theme)));

  // Only the selected illustration animates. Keep the original still visible
  // until its atlas decodes; load no atlases while motion is stopped/offscreen.
  const artButtons = [...document.querySelectorAll('[data-art]')];
  const artSection = document.querySelector('.system-art');
  const artCache = new Map();
  const visibleArt = new Set();
  let catalogue, currentArt = 'PS1', artVisible = false, frameRequest = 0;
  let elapsed = 0, previous = null, lastTile = -1, artTicket = 0;
  function stills() {
    artButtons.forEach(button => {
      button.querySelector('img').hidden = false;
      button.querySelector('canvas').hidden = true;
    });
  }
  function stopArt() {
    cancelAnimationFrame(frameRequest); frameRequest = 0; previous = null;
  }
  function tick(now) {
    if (paused() || !artVisible || !visibleArt.has(currentArt) || document.hidden) { stopArt(); return; }
    const asset = catalogue.find(item => item.key === currentArt);
    const atlas = artCache.get(currentArt);
    if (!atlas) return;
    if (previous !== null) elapsed += Math.min(now - previous, 100);
    previous = now;
    let time = elapsed % asset.duration_ms;
    let tile = asset.frames[0].tile;
    for (const frame of asset.frames) { tile = frame.tile; if (time < frame.ms) break; time -= frame.ms; }
    if (tile !== lastTile) {
      const button = artButtons.find(item => item.dataset.art === currentArt);
      const canvas = button.querySelector('canvas'), context = canvas.getContext('2d');
      context.clearRect(0, 0, 256, 256); context.imageSmoothingEnabled = false;
      context.drawImage(atlas, tile % asset.cols * 256, Math.floor(tile / asset.cols) * 256, 256, 256, 0, 0, 256, 256);
      canvas.hidden = false; button.querySelector('img').hidden = true; lastTile = tile;
    }
    frameRequest = requestAnimationFrame(tick);
  }
  async function playArt() {
    const ticket = ++artTicket;
    stopArt();
    if (paused()) { stills(); return; }
    if (!artVisible || !visibleArt.has(currentArt) || document.hidden) return;
    try {
      if (!catalogue) {
        const response = await fetch('art/catalogue.json');
        if (!response.ok) return;
        catalogue = await response.json();
      }
      if (ticket !== artTicket) return;
      const key = currentArt, asset = catalogue.find(item => item.key === key);
      if (!asset) return;
      if (!artCache.has(key)) {
        const atlas = new Image(); atlas.src = `art/${asset.atlas}`; await atlas.decode();
        if (ticket !== artTicket) return;
        artCache.set(key, atlas);
      }
      if (ticket !== artTicket || paused() || !artVisible || !visibleArt.has(currentArt) || document.hidden) return;
      // The full catalogue has 45 systems. Retain only the three latest atlases.
      const texture = artCache.get(key);
      artCache.delete(key); artCache.set(key, texture);
      while (artCache.size > 3) artCache.delete(artCache.keys().next().value);
      lastTile = -1; frameRequest = requestAnimationFrame(tick);
    } catch { /* The selected still remains useful if an animation fails. */ }
  }
  function chooseArt(key) {
    if (key === currentArt) return;
    currentArt = key; elapsed = 0; lastTile = -1; stills();
    artButtons.forEach(button => button.setAttribute('aria-pressed', String(button.dataset.art === key)));
    playArt();
  }
  artButtons.forEach(button => {
    button.disabled = false;
    button.addEventListener('click', () => chooseArt(button.dataset.art));
    button.addEventListener('focus', () => { if (button.matches(':focus-visible')) chooseArt(button.dataset.art); });
  });
  new IntersectionObserver(entries => { artVisible = entries[0].isIntersecting; playArt(); }, { threshold: .1 }).observe(artSection);
  const visibleButtons = new IntersectionObserver(entries => {
    entries.forEach(entry => {
      if (entry.isIntersecting && entry.intersectionRatio >= .3) visibleArt.add(entry.target.dataset.art);
      else visibleArt.delete(entry.target.dataset.art);
    });
    playArt();
  }, { root: artSection, threshold: [0, .3] });
  artButtons.forEach(button => visibleButtons.observe(button));
  document.addEventListener('visibilitychange', playArt);
  document.addEventListener('zyperos-motion', playArt);

  // A row that scrolls sideways: touch, a wheel and a trackpad scroll it as
  // the browser does, with its own momentum; a mouse drag scrolls it too,
  // starting only after horizontal intent, so a click still picks what is
  // under it (the systems' row here, and the row of handhelds below)
  function dragToScroll(scroller) {
    let drag = null, suppressClick = false;
    scroller.addEventListener('dragstart', event => event.preventDefault());
    scroller.addEventListener('pointerdown', event => {
      suppressClick = false;
      if (event.pointerType !== 'mouse' || event.button !== 0) return;
      drag = { id: event.pointerId, x: event.clientX, y: event.clientY, scroll: scroller.scrollLeft, active: false };
    });
    scroller.addEventListener('pointermove', event => {
      if (!drag || event.pointerId !== drag.id) return;
      const dx = event.clientX - drag.x, dy = event.clientY - drag.y;
      if (!drag.active) {
        if (Math.abs(dx) < 6 || Math.abs(dx) < Math.abs(dy)) return;
        drag.active = true;
        scroller.classList.add('dragging');
        scroller.setPointerCapture(event.pointerId);
      }
      event.preventDefault();
      scroller.scrollLeft = drag.scroll - dx;
    });
    function endDrag(event) {
      if (!drag || event.pointerId !== drag.id) return;
      suppressClick = drag.active;
      drag = null; scroller.classList.remove('dragging');
      if (scroller.hasPointerCapture(event.pointerId)) scroller.releasePointerCapture(event.pointerId);
    }
    scroller.addEventListener('pointerup', endDrag);
    scroller.addEventListener('pointercancel', endDrag);
    scroller.addEventListener('lostpointercapture', endDrag);
    scroller.addEventListener('pointerleave', event => { if (drag && !drag.active) endDrag(event); });
    scroller.addEventListener('click', event => {
      if (suppressClick && event.detail !== 0) {
        suppressClick = false;
        event.preventDefault(); event.stopImmediatePropagation();
      }
    }, true);
  }
  dragToScroll(artSection);
  const shelfSteps = [...document.querySelectorAll('[data-shelf-step]')];
  function moveShelf(direction) {
    artSection.scrollBy({ left: direction * Math.max(160, artSection.clientWidth * .75), behavior: paused() ? 'instant' : 'smooth' });
  }
  shelfSteps.forEach(button => button.addEventListener('click', () => moveShelf(Number(button.dataset.shelfStep))));
  artSection.addEventListener('keydown', event => {
    if (event.key !== 'ArrowLeft' && event.key !== 'ArrowRight') return;
    event.preventDefault();
    if (event.target === artSection) moveShelf(event.key === 'ArrowLeft' ? -1 : 1);
    else {
      const index = artButtons.indexOf(event.target);
      const next = Math.max(0, Math.min(artButtons.length - 1, index + (event.key === 'ArrowLeft' ? -1 : 1)));
      artButtons[next].focus();
    }
  });
  function shelfPosition() {
    const end = artSection.scrollWidth - artSection.clientWidth;
    shelfSteps[0].disabled = artSection.scrollLeft <= 2;
    shelfSteps[1].disabled = artSection.scrollLeft >= end - 2;
    const left = artSection.getBoundingClientRect().left;
    const visible = artButtons.map((button, index) => ({ index, rect: button.getBoundingClientRect() }))
      .filter(({ rect }) => rect.right > left + 10 && rect.left < left + artSection.clientWidth - 10);
    if (visible.length) document.querySelector('[data-shelf-count]').textContent = t('{from}–{to} of {count} systems')
      .replace('{from}', visible[0].index + 1).replace('{to}', visible.at(-1).index + 1).replace('{count}', artButtons.length);
  }
  artSection.addEventListener('scroll', shelfPosition, { passive: true });
  new ResizeObserver(shelfPosition).observe(artSection);
  document.querySelector('.shelf-navigation').hidden = false;
  shelfPosition();

  // Old inbound section links still lead to the relevant content. Native
  // details remain accessible without this convenience enhancement.
  function openLinkedDetails() {
    const target = document.getElementById(location.hash.slice(1));
    if (target?.tagName === 'DETAILS') target.open = true;
    if (location.hash === '#themes') chooseScreen('theme', wantedAppearance);
  }
  addEventListener('hashchange', openLinkedDetails); openLinkedDetails();

  // The page follows the chosen handheld: the tour's screens, Player 2's and
  // the music section's handheld (by the rules the build writes), its words.
  function showDevice() {
    const which = device();
    document.documentElement.dataset.device = which;
    keepInAddress(which);
    chooseScreen(wantedScreen, wantedAppearance);
  }
  // A pick, from the hero (L1, R1, a poster) or #<id> in the address: kept
  // for the next visit too
  function pick(which) {
    if (!DEVICES.some(d => d.id === which) || which === device()) return;
    document.documentElement.dataset.device = which;
    try { localStorage.setItem('zyperos-device', which); } catch { /* a private window */ }
    showDevice();
  }
  document.addEventListener('zyperos-pick', event => pick(event.detail));
  addEventListener('hashchange', () => pick(location.hash.slice(1)));

  // The page's own screenshots are the handheld with no captures of its own
  // (the Pixel 2's, res/readme/), wherever it is in the list: any other
  // handheld, the first one too, puts its own in at the start
  if (device() !== DEVICES[0].id || info(device()).captures) showDevice();

  // The community's numbers, as the Board counts them each hour: the buttons
  // under the title and Free, open, and moving fast. With no answer, the
  // buttons show none and the numbers a dash.
  fetch('/board/community.json').then(r => r.ok ? r.json() : null).then(n => {
    if (!n) return;
    const short = v => typeof v === 'string' ? v : Number.isFinite(v) ? (v >= 1000 ? `${(v / 1000).toFixed(v >= 10000 ? 0 : 1).replace(/\.0$/, '')}k` : String(v)) : null;
    document.querySelectorAll('[data-count]').forEach(el => {
      const v = short(n[el.dataset.count]);
      if (v === null) return;
      const k = v.endsWith('k');
      el.textContent = k ? v.slice(0, -1) : v;
      if (k && el.tagName === 'STRONG') el.insertAdjacentHTML('beforeend', '<span>k</span>');
      else if (k) el.textContent = v;
      el.closest('.count, .dl-count')?.removeAttribute('hidden');
    });
  }).catch(() => {});
})();
