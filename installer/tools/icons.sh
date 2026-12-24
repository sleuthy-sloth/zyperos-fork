#!/bin/sh
# Draw the installer's app icons from Zyper's head as ZyperOS keeps it
# (design/brand/icon.svg and, for the small sizes, res/web/icon.svg;
# design/tools/genzyper.py writes both), on a lime tile:
#
#   src-tauri/icons/source.svg        Windows and Linux: the tile fills the canvas
#   src-tauri/icons/source-macos.svg  macOS: Apple's 824 of 1024, a clear margin
#   src-tauri/icons/32x32.png 128x128.png 128x128@2x.png icon.png  source.svg's tile
#   src-tauri/icons/icon.ico          16 to 256, source.svg's tile
#   src-tauri/icons/icon.icns         16 to 1024, source-macos.svg's tile
#
# and the Android app's (../android/app/src/main/res), the same head on the
# same lime:
#
#   mipmap-*/ic_launcher.png          48 to 192, source.svg's tile
#   mipmap-*/ic_launcher_round.png    the same on a round tile
#   drawable-nodpi/ic_launcher_foreground.png   the adaptive icon's head
#             alone, on 432 (108 dp), in the circle every launcher's mask
#             keeps; its tile is the lime of @color/zy_accent
#   drawable-nodpi/ic_launcher_monochrome.png   its shape, for themed icons
#
#   sh tools/icons.sh            all of them
#   sh tools/icons.sh android    the Android app's alone
#
# The head is pixel art, so each size is drawn on its own with its cells whole
# pixels (../design/tools/zyper-tile.sh says how). Needs Google Chrome (CHROME= names
# another) and ImageMagick's magick; the desktop's also a Python with Pillow
# (PYTHON= names it) and macOS's iconutil. Run it again after the head
# changes, and commit what it writes.
set -eu
cd "$(dirname "$0")/.."
ICONS=src-tauri/icons
CHROME=${CHROME:-"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"}
PYTHON=${PYTHON:-python3}
TILE='#bef23c'
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

ZYPER_ROOT=$(cd .. && pwd)
ZYPER_TILE=$TILE
. ../design/tools/zyper-tile.sh
big=../design/brand/icon.svg
cells=$(sed -n 's/.*viewBox="0 0 \([0-9]*\) .*/\1/p' "$big")

# The tiles, in 1024ths of the side: Windows and Linux fill the canvas (a
# margin of 8, corners of 226, the head in 760); macOS keeps Apple's 824 of
# 1024 (a margin of 100, corners of 185, the head in 600)
WIN='8 226 760'
MAC='100 185 600'

# source.svg and source-macos.svg: the 1024 tiles, the head on 32 cells
source_svg() { # source_svg <comment> <inset> <radius> <head>
	zyper_tile_svg 1024 "$2" "$3" "$big" $(( $4 / cells * cells )) |
		awk -v c="$1" '{ sub(/^<svg[^>]*>/, "&\n<!-- " c " -->\n"); print }'
}
# shellcheck disable=SC2086
source_svg "ZyperOS Installer icon for Windows and Linux: Zyper (ZyperOS design/brand/icon.svg, from design/tools/genzyper.py) on a lime tile filling the canvas; tools/icons.sh writes it" $WIN >"$ICONS/source.svg"
# shellcheck disable=SC2086
source_svg "ZyperOS Installer icon for macOS: Zyper (ZyperOS design/brand/icon.svg, from design/tools/genzyper.py) on a lime tile, in Apple's 824 of 1024 with a transparent margin; tools/icons.sh writes it" $MAC >"$ICONS/source-macos.svg"

# Every size drawn on its own (design/tools/zyper-tile.sh): the 32 cells from 128,
# the 16 cells below, brought down where no whole cell fits
# shellcheck disable=SC2086
win() { zyper_tile "$1" $WIN "PNG32:$2"; }
# shellcheck disable=SC2086
mac() { zyper_tile "$1" $MAC "PNG32:$2"; }

# The Android app's: each density's icon on the Windows tile and on a round
# one (a margin of 8, a full radius, the head in 640), and the adaptive
# icon's head on a clear 432, in 456 of 1024 so its 32 cells are 6 pixels
android_icons() {
	RES=../android/app/src/main/res
	for d in mdpi:48 hdpi:72 xhdpi:96 xxhdpi:144 xxxhdpi:192; do
		mkdir -p "$RES/mipmap-${d%%:*}"
		win "${d##*:}" "$RES/mipmap-${d%%:*}/ic_launcher.png"
		zyper_tile "${d##*:}" 8 512 640 "PNG32:$RES/mipmap-${d%%:*}/ic_launcher_round.png"
	done
	mkdir -p "$RES/drawable-nodpi"
	ZYPER_TILE=none
	zyper_tile 432 0 0 456 "PNG32:$RES/drawable-nodpi/ic_launcher_foreground.png"
	ZYPER_TILE=$TILE
	magick "$RES/drawable-nodpi/ic_launcher_foreground.png" -channel RGB -evaluate set 0 +channel \
		-strip -define png:exclude-chunks=date,time "PNG32:$RES/drawable-nodpi/ic_launcher_monochrome.png"
	echo "icons: the Android app's in $RES"
}
if [ "${1:-}" = android ]; then
	android_icons
	exit 0
fi
win 32 "$ICONS/32x32.png"
win 128 "$ICONS/128x128.png"
win 256 "$ICONS/128x128@2x.png"
win 512 "$ICONS/icon.png"
# The .ico by Pillow, which keeps each size a PNG inside it (magick writes
# the 256 one as a 300 KB bitmap)
for s in 16 24 32 48 64 256; do win $s "$TMP/ico-$s.png"; done
"$PYTHON" - "$TMP" "$ICONS/icon.ico" <<'EOF'
import sys
from PIL import Image
sizes = (16, 24, 32, 48, 64, 256)
ims = [Image.open("%s/ico-%d.png" % (sys.argv[1], s)) for s in sizes]
ims[-1].save(sys.argv[2], format="ICO", sizes=[(s, s) for s in sizes], append_images=ims[:-1])
EOF

set=$TMP/icon.iconset
mkdir -p "$set"
for s in 16 32 128 256 512; do
	mac $s "$set/icon_${s}x$s.png"
	mac $((s * 2)) "$set/icon_${s}x$s@2x.png"
done
iconutil -c icns "$set" -o "$ICONS/icon.icns"
echo "icons: source.svg, source-macos.svg and the app icons in $ICONS"
android_icons
