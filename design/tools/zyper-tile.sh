# Zyper's head on a tile, the app and site icons' picture, for design/tools/site-art.sh
# and installer/tools/icons.sh, which source this. Chrome draws each size on
# its own, so the head's cells are whole pixels at every size that has room
# for them.
#
#   zyper_tile SIZE INSET RADIUS HEAD OUT.png
#   zyper_tile_svg SIZE INSET RADIUS HEADSVG SIDE   the tile's SVG, on stdout
#
# INSET, RADIUS and HEAD are 1024ths of the side: the tile's margin and its
# corners' radius (0 0: a full-bleed square), and the most of the side the
# head's square may take. The head is design/brand/icon.svg's (32 cells) where
# its cells can be 2 pixels or more; else res/web/icon.svg's (16 cells) where
# a pixel or more a cell fills 85% of that room; else, where no whole cell
# fits (16 and 24 pixels), the 16 cells' tile drawn at 1024 and brought down
# by Lanczos. OUT may say its format, as magick takes it (PNG32:x.png).
#
# Needs ZYPER_ROOT (the repository), ZYPER_TILE (the tile's color), TMP (a
# folder of its own), CHROME and ImageMagick's magick.

# zyper_svg_parts FILE: its viewBox, its side in cells and what is inside it
zyper_svg_parts() {
	zt_svg=$(cat "$1")
	zt_vb=$(printf '%s' "$zt_svg" | sed -n 's/.*viewBox="\([^"]*\)".*/\1/p')
	zt_cells=$(printf '%s' "$zt_vb" | awk '{ print $3 }')
	zt_inner=$(printf '%s' "$zt_svg" | sed 's/^<svg[^>]*>//; s/<\/svg>[[:space:]]*$//')
}

zyper_tile_svg() {
	zyper_svg_parts "$4"
	if [ "$2" = 0 ] && [ "$3" = 0 ]; then
		zt_rect="<rect width=\"$1\" height=\"$1\" fill=\"$ZYPER_TILE\"/>"
	else
		zt_rect=$(awk -v s="$1" -v i="$2" -v r="$3" -v f="$ZYPER_TILE" 'BEGIN {
			x = s * i / 1024
			printf "<rect x=\"%g\" y=\"%g\" width=\"%g\" height=\"%g\" rx=\"%g\" fill=\"%s\"/>",
				x, x, s - 2 * x, s - 2 * x, s * r / 1024, f }')
	fi
	zt_at=$(( ($1 - $5) / 2 ))
	printf '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d">%s<svg x="%d" y="%d" width="%d" height="%d" viewBox="%s" shape-rendering="crispEdges">%s</svg></svg>\n' \
		"$1" "$1" "$1" "$1" "$zt_rect" "$zt_at" "$zt_at" "$5" "$5" "$zt_vb" "$zt_inner"
}

# zyper_shot SVG SIZE PNG: the SVG at SIZE x SIZE on a clear ground. Chrome
# draws nothing in a window much under 100 pixels, so a small one is drawn in
# the corner of a 256 one and cut out.
zyper_shot() {
	zt_win=$2
	[ "$zt_win" -ge 256 ] || zt_win=256
	cat >"$TMP/page.html" <<EOF
<!doctype html><style>html,body{margin:0;width:${zt_win}px;height:${zt_win}px;overflow:hidden;background:transparent}img{display:block}</style>
<img src="file://$1" width="$2" height="$2">
EOF
	rm -f "$3" "$TMP/shot.png"
	"$CHROME" --headless=new --disable-gpu --hide-scrollbars --default-background-color=00000000 \
		--allow-file-access-from-files --force-device-scale-factor=1 \
		--virtual-time-budget=4000 --user-data-dir="$TMP/profile" \
		--window-size="$zt_win,$zt_win" --screenshot="$TMP/shot.png" "file://$TMP/page.html" >/dev/null 2>&1
	[ -s "$TMP/shot.png" ] || { echo "zyper-tile: Chrome drew nothing for $1" >&2; exit 1; }
	magick "$TMP/shot.png" -crop "$2x$2+0+0" +repage "$3"
}

zyper_tile() {
	zt_big=$ZYPER_ROOT/design/brand/icon.svg
	zt_small=$ZYPER_ROOT/res/web/icon.svg
	zt_room=$(( $1 * $4 / 1024 ))
	zt_draw=$1
	zyper_svg_parts "$zt_big"
	zt_c=$(( zt_room / zt_cells ))
	if [ "$zt_c" -ge 2 ]; then
		zt_head=$zt_big zt_kind=32
	else
		zt_head=$zt_small zt_kind=16
		zyper_svg_parts "$zt_small"
		zt_c=$(( zt_room / zt_cells ))
		if [ "$zt_c" -lt 1 ] || [ $(( zt_c * zt_cells * 100 )) -lt $(( zt_room * 85 )) ]; then
			zt_draw=1024
			zt_c=$(( $4 / zt_cells ))
		fi
	fi
	zt_png=$TMP/tile-$zt_draw-$2-$3-$4-$zt_kind.png
	if [ ! -s "$zt_png" ]; then
		zyper_tile_svg "$zt_draw" "$2" "$3" "$zt_head" $(( zt_c * zt_cells )) >"$TMP/tile.svg"
		zyper_shot "$TMP/tile.svg" "$zt_draw" "$zt_png"
	fi
	# No time in the file (PNG32 writes one past -strip), so a run that draws
	# the same writes the same
	if [ "$zt_draw" = "$1" ]; then
		magick "$zt_png" -strip -define png:exclude-chunks=date,time "$5"
	else
		magick "$zt_png" -filter Lanczos -resize "$1x$1" -strip -define png:exclude-chunks=date,time "$5"
	fi
}
