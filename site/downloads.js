/* Resolve official release assets without sending visitors through GitHub UI.
 * Verified links in the HTML remain useful without scripts or API access.
 * Each device with a card image in the release, ZyperOS-v<version>-<id>.img.xz,
 * gets its own card image button, made from the first one in the HTML:
 * a device with none in the release has none. */
(() => {
  const panel = document.querySelector('[data-downloads]');
  if (!panel) return;
  const versionLabel = panel.querySelector('[data-download-version]');
  const status = panel.querySelector('[data-download-status]');
  const retry = panel.querySelector('[data-download-retry]');
  const endpoint = 'https://api.github.com/repos/tarikbc/ZyperOS/releases/latest';
  // A device's name on its button, as site/devices.json names it (mk/site_devices.py
  // writes them into the page); an id with none shows as it is
  let deviceNames = {};
  try {
    deviceNames = JSON.parse(document.querySelector('#device-names')?.textContent || '{}');
  } catch (error) {
    deviceNames = {};
  }
  // The page's words in its language (mk/site_i18n.py writes #page-words on
  // /<dir>/download/; English has none, so each word stays as it is)
  const words = (() => {
    try { return JSON.parse(document.getElementById('page-words')?.textContent || '{}'); } catch { return {}; }
  })();
  const t = (text, values = {}) => (words[text] || text).replace(/\{(\w+)\}/g, (all, name) => name in values ? values[name] : all);
  // How each card image is written, from ZyperOS Installer's own table
  // (mk/site_devices.py writes #image-writers): which need the Installer, and
  // which have closed files, so the page asks before they download
  let writers = {};
  try {
    writers = JSON.parse(document.getElementById('image-writers')?.textContent || '{}');
  } catch (error) {
    writers = {};
  }
  const writer = id => writers[id] || { installer: true, closed: false, names: [] };
  // The visitor's own system comes first and stands out. A browser on Linux
  // names the distribution only at times: with no name, both Linux cards come
  // first and neither stands out. An iPhone, an iPad (which says it is a Mac,
  // with a touch screen) or anything else has no card, so nothing moves
  const grid = panel.querySelector('.platform-grid');
  const agent = navigator.userAgent;
  const own = /Android/.test(agent) ? ['android']
    : /Windows NT/.test(agent) ? ['windows']
    : /Macintosh/.test(agent) && !(navigator.maxTouchPoints > 1) ? ['macos']
    : /Fedora/.test(agent) ? ['rpm']
    : /Ubuntu|Debian|Linux Mint/.test(agent) ? ['deb']
    : /X11; .*Linux/.test(agent) ? ['deb', 'rpm'] : [];
  const cards = own.map(key => grid?.querySelector(`[data-download="${key}"]`)).filter(Boolean);
  if (cards.length) grid.prepend(...cards);
  if (cards.length === 1) cards[0].classList.add('platform-own');
  let pending = false;

  function releaseFiles(release) {
    if (!release || release.draft || release.prerelease || !Array.isArray(release.assets)
      || !/^v?\d+\.\d+\.\d+(?:[-+][\w.-]+)?$/.test(release.tag_name)) throw new Error('Invalid release');
    const version = release.tag_name.replace(/^v/, '');
    const names = {
      macos: `ZyperOS-Installer-${version}-macOS.zip`,
      windows: `ZyperOS-Installer-${version}-Windows.exe`,
      deb: `ZyperOS-Installer-${version}-amd64.deb`,
      rpm: `ZyperOS-Installer-${version}-x86_64.rpm`,
      android: `ZyperOS-Installer-${version}-Android.apk`,
      checksums: 'SHA256SUMS'
    };
    // Every device's card image in the release, keyed image-<id>
    const imagePrefix = `ZyperOS-v${version}-`;
    for (const asset of release.assets) {
      const name = asset && typeof asset.name === 'string' ? asset.name : '';
      if (!name.startsWith(imagePrefix) || !name.endsWith('.img.xz')) continue;
      const id = name.slice(imagePrefix.length, -'.img.xz'.length);
      if (/^[a-z0-9]+$/.test(id)) names[`image-${id}`] = name;
    }
    const files = new Map();
    for (const [key, name] of Object.entries(names)) {
      const asset = release.assets.find(item => item.name === name);
      if (!asset || typeof asset.browser_download_url !== 'string') continue;
      const url = new URL(asset.browser_download_url);
      const expectedPath = `/tarikbc/ZyperOS/releases/download/${release.tag_name}/${name}`;
      if (url.origin !== 'https://github.com' || url.username || url.password || url.search || url.hash
        || decodeURIComponent(url.pathname) !== expectedPath) continue;
      files.set(key, { url: url.href, name, size: asset.size });
    }
    if (![...files.keys()].some(key => key !== 'checksums')) throw new Error('No recognized downloads');
    return files;
  }
  // A button for each device's card image the release has and the page
  // doesn't, at the end of its group's images: the Installer's (marked when
  // it has closed files) or the one for any writer, before SHA256SUMS
  function addImageLinks(files) {
    const template = panel.querySelector('[data-download^="image-"]');
    const chip = panel.querySelector('.image-chip');
    if (!template) return;
    for (const key of [...files.keys()].sort()) {
      if (!key.startsWith('image-') || panel.querySelector(`[data-download="${key}"]`)) continue;
      const id = key.slice('image-'.length);
      const how = writer(id);
      const group = panel.querySelector(`[data-image-group="${how.installer ? 'installer' : 'any'}"]`);
      if (!group) continue;
      const link = template.cloneNode(true);
      link.dataset.download = key;
      link.querySelector('strong').textContent = t('{name} card image', { name: deviceNames[id] || id });
      link.querySelector('.image-chip')?.remove();
      if (how.closed && chip) link.querySelector('strong').after(chip.cloneNode(true));
      const images = group.querySelectorAll('[data-download^="image-"]');
      if (images.length) images[images.length - 1].after(link);
      else group.prepend(link);
    }
  }
  // Before a card image with closed files downloads: it needs ZyperOS
  // Installer, which also writes a downloaded image. Download the image goes
  // on to the file; a modified click (a new tab, save as) is not asked
  const ask = document.getElementById('image-ask');
  if (ask && typeof ask.showModal === 'function') {
    const title = ask.querySelector('[data-ask-title]');
    const image = ask.querySelector('[data-ask-image]');
    panel.addEventListener('click', event => {
      const link = event.target.closest('[data-download^="image-"]');
      if (!link || !link.href || event.button || event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
      const id = link.dataset.download.slice('image-'.length);
      if (!writer(id).closed) return;
      event.preventDefault();
      title.textContent = t('{name} needs ZyperOS Installer', { name: deviceNames[id] || writer(id).names[0] || id });
      image.href = link.href;
      if (link.hasAttribute('download')) image.setAttribute('download', link.getAttribute('download'));
      else image.removeAttribute('download');
      ask.showModal();
    });
    ask.addEventListener('click', event => {
      if (event.target === ask || event.target.closest('[data-ask-get], [data-ask-image]')) ask.close();
    });
  }
  function applyRelease(release, files) {
    addImageLinks(files);
    let missing = false;
    for (const link of panel.querySelectorAll('[data-download]')) {
      const file = files.get(link.dataset.download);
      const size = link.querySelector('[data-download-size]');
      link.classList.toggle('download-unavailable', !file);
      if (file) {
        link.href = file.url;
        link.setAttribute('download', file.name);
        link.removeAttribute('aria-disabled');
        if (size) size.textContent = Number.isFinite(file.size) && file.size > 0
          ? `${(file.size / 1048576).toFixed(1)} MB` : '';
      } else {
        missing = true;
        link.removeAttribute('href');
        link.removeAttribute('download');
        link.setAttribute('aria-disabled', 'true');
        if (size) size.textContent = t('Not available in this release yet');
      }
    }
    versionLabel.textContent = release.tag_name;
    status.textContent = missing
      ? t('Some files are not available in this release yet. Check again shortly.')
      : t('Latest release checked. Choose your computer or phone above.');
    retry.hidden = !missing;
  }
  async function checkRelease() {
    if (pending) return;
    pending = true;
    retry.disabled = true;
    panel.setAttribute('aria-busy', 'true');
    status.textContent = t('Checking the latest release…');
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 8000);
    try {
      const response = await fetch(endpoint, {
        headers: { Accept: 'application/vnd.github+json' },
        cache: 'no-cache', signal: controller.signal
      });
      if (!response.ok) throw new Error('Release request failed');
      const release = await response.json();
      applyRelease(release, releaseFiles(release));
    } catch {
      status.textContent = t('Could not check for a newer release. These buttons still download {version}.', { version: versionLabel.textContent });
      retry.hidden = false;
    } finally {
      clearTimeout(timeout);
      panel.removeAttribute('aria-busy');
      pending = false;
      retry.disabled = false;
    }
  }
  retry.addEventListener('click', checkRelease);
  checkRelease();
})();
