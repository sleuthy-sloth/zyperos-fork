#!/bin/sh
# Draw zyperos.com's icons and the Board's social card from the art the README and
# the device already use, so the browser tab, a phone's home screen, a search
# result and a shared link all show the same Zyper:
#
#   site/favicon.svg         Zyper's head (res/web/icon.svg, 16 cells) on a
#                            full-bleed tile of the accent, the head inside the
#                            tile's inscribed circle: Google shows a favicon
#                            cut to a circle, so nothing may sit in the corners
#   site/favicon.ico         16, 32 and 48 px, for browsers that ask for it
#   site/favicon-96.png      the search-result size
#   site/apple-touch-icon.png  180 px; iOS rounds the corners itself
#   site/icon-192.png, site/icon-512.png  the web manifest's icons
#                            (these three on design/brand/icon.svg, 32 cells)
#   design/brand/board-card.png  the Board's, 1200 x 630, tools/board-og.html
#                            drawn: the Board serves it as /board/og.png
#                            (portal/tools/gen-header.mjs copies it there),
#                            and the blog's post about the Board shows it
#
#   sh design/tools/site-art.sh
#
# The site's own share pictures are tools/site-og.py's.
#
# Needs Google Chrome (CHROME= names another) and ImageMagick's magick. Run it
# again after the head, the lockup or the Spotlight screenshot changes, and
# commit what it writes: Cloudflare Pages' build has neither tool.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
CHROME=${CHROME:-"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"}
TILE='#bef23c'
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

shot() { # shot <html> <png> <width> <height>
	"$CHROME" --headless=new --disable-gpu --hide-scrollbars \
		--allow-file-access-from-files --force-device-scale-factor=1 \
		--virtual-time-budget=8000 --user-data-dir="$TMP/profile" \
		--window-size="$3,$4" --screenshot="$2" "file://$1" >/dev/null 2>&1
	[ -s "$2" ] || { echo "site-art: Chrome drew nothing for $1" >&2; exit 1; }
}

# The icons: the head on a full-bleed tile of the accent, in 720 of 1024 of
# the side at most, which keeps his ears inside the circle the tile holds.
# Each size drawn on its own by design/tools/zyper-tile.sh, with the most detailed
# head whose cells are whole pixels there: 32 cells for the home screen's and
# the manifest's, 16 for the search result's and the tab's 32, and the 16
# cells brought down where no whole cell fits (16 and 48).
ZYPER_ROOT=$ROOT
ZYPER_TILE=$TILE
. "$ROOT/design/tools/zyper-tile.sh"
cells=$(sed -n 's/.*viewBox="0 0 \([0-9]*\) .*/\1/p' "$ROOT/res/web/icon.svg")
zyper_tile_svg 512 0 0 "$ROOT/res/web/icon.svg" $(( 360 / cells * cells )) >"$ROOT/site/favicon.svg"
zyper_tile 512 0 0 720 "$ROOT/site/icon-512.png"
zyper_tile 192 0 0 720 "$ROOT/site/icon-192.png"
zyper_tile 180 0 0 720 "$ROOT/site/apple-touch-icon.png"
zyper_tile 96 0 0 720 "$ROOT/site/favicon-96.png"
for s in 16 32 48; do zyper_tile $s 0 0 720 "$TMP/favicon-$s.png"; done
magick "$TMP/favicon-16.png" "$TMP/favicon-32.png" "$TMP/favicon-48.png" "$ROOT/site/favicon.ico"

shot "$ROOT/tools/board-og.html" "$TMP/board-og.png" 1200 630
magick "$TMP/board-og.png" -strip "$ROOT/design/brand/board-card.png"

echo "site-art: favicons in site/, the Board's card in design/brand/board-card.png"
