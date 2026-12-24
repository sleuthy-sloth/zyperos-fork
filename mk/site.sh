#!/bin/sh
# Lay out ZyperOS's web page, site/index.html and its 3D Pixel 2 (pixel2.js),
# and its blog (site/blog/, made into pages by mk/blog.py), beside the
# pictures they show, ready to serve. Cloudflare Pages runs it on
# every change to main that touches one of its build watch paths (build
# command `sh mk/site.sh _site`, output `_site`) and serves the result at
# https://zyperos.com. mk/site-paths.txt lists every path this script and its
# programs read: the watch paths must hold them all, and a new path read here
# is a new line there (make check-site-paths). Run it by hand to look at the
# page first:
#
#   sh mk/site.sh [OUT]        OUT defaults to build/site
#   npx http-server build/site -a 127.0.0.1 -c-1
# Use a server with HTTP Range support to seek through the music previews.
#
# The pictures stay where the README keeps them: the lockups that
# design/tools/genzyper.py writes (design/brand), Zyper (res/web), the
# handhelds' models (design/handhelds/models) and the screenshots. One copy
# of each in the repository, so the page and the README never show
# different ones.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=${1:-$ROOT/build/site}
rm -rf "$OUT"
mkdir -p "$OUT/img/dark" "$OUT/models" "$OUT/art"
mkdir -p "$OUT/legal"
for name in LICENSE NOTICE TRADEMARK.md THIRD-PARTY-LICENSES.md; do
	cp "$ROOT/$name" "$OUT/legal/${name%.md}.txt"
done
cp -R "$ROOT/site/music" "$OUT/music"
cp -R "$ROOT/site/scenes" "$OUT/scenes"
cp -R "$ROOT/site/tip" "$OUT/tip"
cp -R "$ROOT/site/download" "$OUT/download"
cp -R "$ROOT/site/fix" "$OUT/fix"
# The pixel art: the icons design/tools/site-pixel-icons.py draws, and the handhelds'
# shelf and the night room the videos draw (video/src/site-art)
cp -R "$ROOT/site/pixel" "$OUT/pixel"
# The YouTube creators' pictures, and the X of the popup their videos play in
cp -R "$ROOT/site/creators" "$OUT/creators"
mkdir -p "$OUT/pixel/glyphs"
cp "$ROOT/design/export/web/glyphs/x@3x.png" "$OUT/pixel/glyphs/"
# Lexend, with its licence
mkdir -p "$OUT/fonts"
cp "$ROOT"/design/fonts/web/*.woff2 "$OUT/fonts/"
cp "$ROOT/design/fonts/OFL.txt" "$OUT/fonts/"
# Zyper from the side, as the launcher draws him (design/tools/genzyperside.py)
cp -R "$ROOT/design/illustrations/zyper-side" "$OUT/pixel/zyper-side"
# Every file at the top of site/: the page, its script, the 404 page, the
# icons design/tools/site-art.sh draws, robots.txt, llms.txt, the
# web manifest, the IndexNow key, Cloudflare's _headers, and the blog's
# style sheet and script (site/blog/, the posts, is a folder: mk/blog.py
# reads it; devices.json, release.json and videos.json are data
# the scripts read)
for f in "$ROOT"/site/*; do
	case "${f##*/}" in devices.json|release.json|videos.json) continue ;; esac
	if [ -f "$f" ]; then cp "$f" "$OUT/"; fi
done
# The Pixel 2 for pixel2.js's own default;
# every handheld's model, poster, thumbnail and music picture come with the
# list (mk/site_devices.py, below)
cp "$ROOT/design/handhelds/models/pixel2.glb" "$ROOT/design/handhelds/models/pixel2-poster.webp" "$OUT/models/"
cp "$ROOT/res/web/icon.svg" "$ROOT/res/web/zyper.svg" "$OUT/img/"
cp "$ROOT/design/brand/lockup.png" "$ROOT/design/brand/lockup-light.png" "$OUT/img/"
# ...and as the pages show them, every pixel kept in a third of the bytes
cp "$ROOT/design/export/web/art/lockup.webp" "$ROOT/design/export/web/art/lockup-light.webp" "$OUT/img/"
cp "$ROOT/design/export/web/art/lineup.webp" "$OUT/pixel/"
# The systems' logos on the download page
mkdir -p "$OUT/img/platforms"
cp "$ROOT"/design/platforms/*.svg "$OUT/img/platforms/"
cp "$ROOT/design/export/web/art/favorites.webp" "$OUT/art/"
# Every screenshot in the light theme; dark/ only for the light-and-dark section
for f in systems gallery shelf shelf-n64 shelf-snes favorites info cheevos cheevo-notice menu scraper \
         mp4 storage nowplaying portal portmaster battery gamemenu-shader controls-tab controls-hotkeys achtab media folders list grid-favorites home-grid es-shelf info-rename display theme \
         shaders screensaver play-phone-side player2-hotspot hare charging heat tour-language tour-home \
         rename usb-ask update ports-controls cheevos-waiting topbar storage-system storage-music eric-reinsmidt sync; do
	cp "$ROOT/res/readme/$f.png" "$OUT/img/"
done
for f in shelf-n64 systems menu; do
	cp "$ROOT/res/readme/dark/$f.png" "$OUT/img/dark/"
done
# Zyper's photo, in The name
cp "$ROOT/res/readme/zyper-photo.jpg" "$OUT/img/"
# The Board's five steps, in Stuck? Found a bug?
for step in new board progress test released; do
	cp "$ROOT/design/export/web/things/step-$step.png" "$OUT/img/board-step-$step.png"
done
# The handhelds the page shows (site/devices.json, or SITE_DEVICES for a
# check's list): their models and captures, and the page's parts for them
python3 "$ROOT/mk/site_devices.py" --out "$OUT" --devices "${SITE_DEVICES:-$ROOT/site/devices.json}"
# Reuse the original art and its exact frame timings. Keep the full source
# catalogue and unselected atlases out of the deployed site.
python3 - "$ROOT" "$OUT" <<'PY'
import json
import hashlib
import re
import shutil
import sys
from pathlib import Path
root, out = map(Path, sys.argv[1:])
source = root / 'design/systems/original/animations'
keys = set(re.findall(r'data-art="([A-Z0-9]+)"', (root / 'site/index.html').read_text()))
fields = ('key', 'atlas', 'cols', 'duration_ms', 'frames')
assets = [a for a in json.loads((source / 'catalogue.json').read_text())['assets'] if a['key'] in keys]
assert {a['key'] for a in assets} == keys
for asset in assets:
    for name in (asset['atlas'], asset['still']):
        shutil.copyfile(source / name, out / 'art' / name)
for name in ('MP4-still.png',):
    shutil.copyfile(source / name, out / 'art' / name)
(out / 'art/catalogue.json').write_text(json.dumps([{k: a[k] for k in fields} for a in assets], separators=(',', ':')) + '\n')
# Returning visitors must receive the device code with the motion control,
# even while the CDN/browser still caches the previous unversioned module.
def version(path):
    return hashlib.sha256((out / path).read_bytes()).hexdigest()[:12]
device_script = out / 'pixel2.js'
device_script.write_text(device_script.read_text().replace('"./models/pixel2.glb"',
                         '"./models/pixel2.glb?v=' + version('models/pixel2.glb') + '"'))
for filename in ('hero.js', 'player-two.js'):
    script = out / filename
    script.write_text(script.read_text().replace("import('./pixel2.js')", "import('./pixel2.js?v=" + version('pixel2.js') + "')"))
# The tip page cuts handhelds out of the line-up by their place in it, so its
# style and that picture go together: an older picture would be cut wrong
tip_css = out / 'tip.css'
tip_css.write_text(tip_css.read_text().replace('url(/pixel/lineup.webp)', 'url(/pixel/lineup.webp?v=' + version('pixel/lineup.webp') + ')'))
page = out / 'index.html'
page.write_text(re.sub(r'(?:landing\.(?:css|js)|features\.(?:css|js)|music\.js|hero\.js|player-two\.(?:css|js)|models/pixel2-poster\.webp|pixel/lineup\.webp|img/[\w/-]+\.png)(?=")',
                       lambda match: match[0] + '?v=' + version(match[0]), page.read_text()))
tip = out / 'tip/index.html'
tip_text = tip.read_text().replace('href="/blog.css"',
    'href="/blog.css?v=' + hashlib.sha1((out / 'blog.css').read_bytes()).hexdigest()[:8] + '"')
tip.write_text(re.sub(r'/(?:tip\.(?:css|js)|models/[a-z0-9]+-poster\.webp)(?=")',
                     lambda match: match[0] + '?v=' + version(match[0][1:]), tip_text))
for name in ('download', 'fix'):
    page = out / name / 'index.html'
    page.write_text(re.sub(r'/(?:download\.css|downloads\.js|models/[a-z0-9]+-poster\.webp)(?=")',
                           lambda match: match[0] + '?v=' + version(match[0][1:]), page.read_text()))
PY
# The blog (mk/blog.py, python3's standard library): the posts in site/blog/
# as pages under /blog/, its index and RSS feed, the sitemap, a Blog
# section at the end of llms.txt, and llms-full.txt, llms.txt's own top with
# every post's article as text after it. The landing page's sitemap line is dated by
# its last commit (a shallow clone may only know the newest commit; today's
# date if git knows none); each post by its own updated date.
day=$(git -C "$ROOT" log -1 --format=%cs -- site/index.html 2>/dev/null || true)
[ -n "$day" ] || day=$(date -u +%Y-%m-%d)
python3 "$ROOT/mk/blog.py" --out "$OUT" --home-lastmod "$day"
# The developer docs (mk/docs.py, python3's standard library): the pages
# docs/nav.txt lists, under /docs/, added to the sitemap that mk/blog.py just
# wrote. They take the shared header below, whose Developers entry leads to
# them.
python3 "$ROOT/mk/docs.py" --out "$OUT"
# The 404 page in each language, before the header: each gets it in its words
python3 "$ROOT/mk/site_i18n.py" --out "$OUT" --lost
# One shared, static header on the landing page, standalone pages and blog.
python3 "$ROOT/mk/site_header.py" --out "$OUT"
# The home page in each of ZyperOS's languages, /<dir>/ (site/i18n/), from
# the English one as it is served, its header in
python3 "$ROOT/mk/site_i18n.py" --out "$OUT"
# The YouTube videos on the home page of each language (site/videos.json)
python3 "$ROOT/mk/site_videos.py" --out "$OUT"
# A share picture's address carries a version of its content (?v=), so apps
# that keep one for an address (Discord, X) fetch the new one when it changes
python3 - "$OUT" <<'PY'
import hashlib, pathlib, re, sys
out = pathlib.Path(sys.argv[1])
def versioned(m):
    f = out / m.group(1)
    return m.group(0) + ('?v=' + hashlib.sha256(f.read_bytes()).hexdigest()[:12] if f.is_file() else '')
for page in out.rglob('*.html'):
    text = page.read_text()
    new = re.sub(r'https://zyperos\.com/(og/[\w-]+/[\w-]+\.jpg)(?=")', versioned, text)
    if new != text:
        page.write_text(new)
PY
echo "site: $OUT"
