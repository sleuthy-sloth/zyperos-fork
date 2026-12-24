// The popup the home page's YouTube videos play in (mk/site_videos.py writes
// the section and its links). The page's small loader gets this file and
// videos.css when a pointer, a finger or the focus first comes to the section,
// and calls open() for a plain press of a video's link. Nothing of YouTube is
// asked for before that press.
const pop = document.querySelector('.yt-pop');
const find = name => pop.querySelector(name);
let from = null;

function empty() { pop.querySelectorAll('iframe').forEach(frame => frame.remove()); }

export function open(link) {
  const { yt, at, name, line, face } = link.dataset;
  from = link;
  find('.yt-by b').textContent = name;
  find('.yt-by span').textContent = line;
  find('.yt-by img').src = face;
  find('.yt-out').href = link.href;
  find('.yt-no').hidden = true;
  empty();
  const frame = document.createElement('iframe');
  frame.title = pop.dataset.title.replace('{name}', name);
  frame.allow = 'autoplay; encrypted-media; fullscreen; picture-in-picture';
  // YouTube plays nothing for a page that does not say which site it is
  frame.referrerPolicy = 'strict-origin-when-cross-origin';
  frame.src = `https://www.youtube-nocookie.com/embed/${yt}?autoplay=1&playsinline=1&rel=0&start=${at}&hl=${pop.dataset.hl}`;
  find('.yt-screen').append(frame);
  if (!pop.open) pop.showModal();
}

pop.addEventListener('click', event => {
  // Beside the handheld, its X, and the way to YouTube
  if (event.target === pop || event.target.closest('.yt-x, .yt-out')) { empty(); pop.close(); }
});
// Escape, or Back on an Android phone: the frame goes at once, and its sound with it
pop.addEventListener('cancel', empty);
pop.addEventListener('close', () => {
  if (pop.open) return; // opened again before the browser said it closed
  empty();
  from?.focus({ preventScroll: true });
  from = null;
});
// Where a page may not show YouTube, the screen says so
document.addEventListener('securitypolicyviolation', event => {
  if (!pop.open || !/^(frame|child|default)-src/.test(event.effectiveDirective)) return;
  empty();
  find('.yt-no').hidden = false;
});
