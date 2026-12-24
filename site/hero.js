/* The hero's handhelds (mk/site_devices.py writes them): their posters in a
 * fan, the middle one turned in 3D by pixel2.js once it is in the middle.
 * Every HOLD ms the fan moves one place on its own; that changes nothing
 * else on the page. L1, R1 and a click on a poster choose a handheld: the
 * fan stays on it, and the page follows it (site/landing.js, the
 * zyperos-pick event). The fan stops while the pointer is on it, off the
 * screen, and while motion is paused (the legend's Pause, landing.js) or
 * reduced. Under it: the middle one's name, its line and its place. */
const HOLD = 5200;
// The page's language's words for the ones this script writes (mk/site_i18n.py; none on the English page)
const t = (() => { let w = {}; try { w = JSON.parse(document.getElementById('page-words')?.textContent || '{}'); } catch { /* English */ } return s => w[s] || s; })();
const root = document.querySelector('[data-hero]');
const data = JSON.parse(document.querySelector('#device-data')?.textContent || '{"devices":[]}').devices;
if (root && data.length) {
  const fan = root.querySelector('.hero-fan'), box = root.querySelector('.fan-box'), canvas = box.querySelector('canvas');
  const items = [...fan.querySelectorAll('.fan-item')];
  const byId = Object.fromEntries(data.map(d => [d.id, d]));
  const order = items.map(el => byId[el.dataset.model]).filter(Boolean);
  const reduce = matchMedia('(prefers-reduced-motion: reduce)');
  const still = () => reduce.matches || document.documentElement.classList.contains('motion-paused');
  const ratio = d => `${d.poster_px[0]}/${d.poster_px[1]}`;
  // The screen it shows: its own home, where it has its own captures
  const screen = d => d.captures && d.shots.includes('systems') ? `img/${d.captures}/systems.png` : 'img/systems.png';
  const opts = d => ({ glb: d.glb, frameMm: d.frame_mm, studio: d.studio, shots: [screen(d)], motionAllowed: () => !still() });
  const chosen = 'deviceChosen' in document.documentElement.dataset ? order.findIndex(d => d.id === document.documentElement.dataset.device) : -1;
  let at = Math.max(0, chosen), pinned = chosen >= 0, view = null;

  function caption() {
    const d = order[at];
    root.querySelector('.hero-name b').textContent = d.title;
    root.querySelector('.hero-name span').textContent = d.line;
    root.querySelector('.hero-test')?.remove();
    if (d.test) {
      const tag = document.createElement('span');
      tag.className = 'hero-test';
      tag.textContent = t('In testing');
      root.querySelector('.hero-name').append(tag);
    }
    root.querySelector('.hero-count').textContent = `${at + 1} / ${order.length}`;
  }
  let settle = 0;
  function place() {
    const n = items.length;
    items.forEach((el, k) => {
      let o = (k - at + n) % n;
      if (o > n / 2) o -= n;
      el.dataset.o = Math.abs(o) > 2 ? 'far' : String(o);
      el.style.setProperty('--o', o);
    });
    root.classList.remove('live');
    clearTimeout(settle);
    // The new middle one turns in 3D once the fan has moved
    settle = setTimeout(async () => {
      if (!view) return;
      const k = at;
      await view.show(opts(order[k]));
      if (k !== at) return;
      box.style.setProperty('--ratio', ratio(order[k]));
      root.classList.add('live');
      view.preload(opts(order[(k + 1) % order.length]));
    }, still() ? 0 : 620);
  }
  function go(k, pick) {
    at = (k + order.length) % order.length;
    place(); caption();
    if (pick) {
      pinned = true; stop();
      document.dispatchEvent(new CustomEvent('zyperos-pick', { detail: order[at].id }));
    }
  }

  // On its own, every HOLD ms, while it may move
  let timer = 0, onScreen = true, hovered = false;
  const may = () => onScreen && !hovered && !pinned && !still() && !document.hidden;
  function stop() { clearTimeout(timer); timer = 0; }
  function run() { stop(); if (may()) timer = setTimeout(() => { go(at + 1, false); run(); }, HOLD); }
  root.addEventListener('pointerenter', e => { if (e.pointerType !== 'touch') { hovered = true; stop(); } });
  root.addEventListener('pointerleave', e => { if (e.pointerType !== 'touch') { hovered = false; run(); } });
  new IntersectionObserver(es => { onScreen = es[es.length - 1].isIntersecting; run(); }).observe(root);
  document.addEventListener('visibilitychange', run);
  document.addEventListener('zyperos-motion', run);
  reduce.addEventListener('change', run);

  // L1 and R1, as on the handheld; a poster brings itself to the middle
  root.querySelector('.hero-prev').addEventListener('click', () => go(at - 1, true));
  root.querySelector('.hero-next').addEventListener('click', () => go(at + 1, true));
  items.forEach((el, k) => el.addEventListener('click', () => { if (k !== at) go(k, true); }));
  root.querySelector('.legend').hidden = false;

  go(at, false);
  run();
  if (!navigator.connection?.saveData) {
    // The page first, then its 3D: three.js and the model come after all else
    const idle = window.requestIdleCallback ? f => requestIdleCallback(f, { timeout: 1500 }) : f => setTimeout(f, 200);
    const loaded = new Promise(r => { if (document.readyState === 'complete') r(); else addEventListener('load', r, { once: true }); });
    loaded.then(() => new Promise(idle)).then(() => import('./pixel2.js')).then(m => m.mount(canvas, opts(order[at]))).then(v => {
      view = v; canvas.hidden = false;
      box.style.setProperty('--ratio', ratio(order[at]));
      root.classList.add('live');
      view.preload(opts(order[(at + 1) % order.length]));
    }).catch(() => { canvas.hidden = true; });
  }
}
