#!/bin/sh
# A port's latest output on its loading screen (DESIGN.md 11.11).
#
#     make check-portout
#     sh tools/portout-check.sh --shots DIR    and the screen as the lines change
#
# While a port starts, plastron's splash holds the loading screen the launcher
# saved and draws the latest line the port prints at its foot
# (plastron/buildroot/package/splash/src/portout.h), with letters and a box
# the launcher writes beside the screen (src/portload.c, port_out_write).
#
# First the reader and the drawing on their own, with letters made in the
# check (build-native/portout-check): a carriage return, "\r\n", backspace,
# tabs, escapes, UTF-8 and ZyperOS's own lines read as a terminal shows them;
# the box restored before each line, a line too wide cut at a whole letter
# with an ellipsis inside it, and the box turned as the Pixel 2's panel is.
#
# Then the letters the launcher writes, in English and German, Beard and Salt
# & Pepper, shot with the host build (--portload with ZYPEROS_PORTLOAD_OUT):
# each reads, sits on the picture's foot under Zyper's frame, and has every
# printable ASCII letter. And the same on every panel splash holds the screen
# on (panels, below): the file says that panel's size, or splash draws none of
# it, as it did on every panel but a 640x480 one until 1.1.3. Skipped cleanly
# without SDL2, as check-portload is.
#
# --shots DIR: each of those screens as splash shows it while a stand-in port
# (tools/portout-standin.sh) prints a line a second, the screen saved as the
# device saves it (the panel's size, turned where it is) and followed every
# 250 ms by splash's own code (portout-check --follow): no line until the
# screen has been up 5 s, each change of the line after that a PNG, the screen
# at 4 s and at 6 s, one sheet of them, DIR/sheet.png, and one of every panel
# at 6 s, DIR/panels.png. It needs Pillow.
set -u

D=build-native/portout-check.d
BIN=build-native/zyperos
CHECK=build-native/portout-check
SHOTS=
[ "${1:-}" = --shots ] && SHOTS=${2:?--shots needs a folder}

"$CHECK" || exit 1

if ! pkg-config --exists sdl2 SDL2_image SDL2_ttf 2>/dev/null; then
	echo "skipped the launcher's letters: no SDL2 here to build the launcher with"
	exit 0
fi
if [ ! -x "$BIN" ]; then
	echo "FAIL no $BIN: make native first" >&2
	exit 1
fi

rm -rf "$D"
mkdir -p "$D/root" "$D/Roms/Ports" "$D/userdata" "$D/shared" || exit 1
cp config/systems.cfg "$D/root/systems.cfg" || exit 1
printf '#!/bin/sh\n' >"$D/Roms/Ports/Star Farm.sh" || exit 1

# What the launcher runs on, and the panel it is on, landscape: a handheld of
# each panel splash holds the screen on (sd/*/device.sh, HAS_PORT_STILL=1),
# and the R36S's profile on a clone's 720x720, its 4:3 canvas in the panel's
# middle with a band above and below
panels='pixel2:640x480 r36s:640x480 r36splus:720x720 r46h:1024x768 smartpros:1280x720 r36s:720x720'

# shot NAME DEVICE PANEL [--shot's own...]: the screen and its letters
shot() {
	name=$1 dev=$2 panel=$3
	shift 3
	ZYPEROS_HEADLESS=1 SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software \
	ZYPEROS_ROOT="$D/root" ZYPEROS_CARD="$D" ZYPEROS_ROMS="$D/Roms" \
	ZYPEROS_USERDATA="$D/userdata" ZYPEROS_SHARED="$D/shared" ZYPEROS_WEB="$D" \
	ZYPEROS_FONT=design/fonts/menu.ttf ZYPEROS_PORTLOAD_OUT="$D/$name.out" \
	ZYPEROS_PORTLOAD_PANEL=$panel \
		"$BIN" --shot "$D/$name.png" --device "$dev" "$@" \
		--portload "Star Farm" >"$D/$name.log" 2>&1
	st=$?
	if [ "$st" -ne 0 ] || [ ! -s "$D/$name.png" ]; then
		echo "  FAIL $name: the shot failed, exit $st (see $D/$name.log)"
		grep "short\|could not\|Zyper" "$D/$name.log" | sed 's/^/    /'
		return 1
	fi
	# The canvas is the picture's own size: a PNG's width and height
	set -- $(od -An -tu1 -j16 -N8 "$D/$name.png")
	"$CHECK" --atlas "$D/$name.out" "${panel%x*}" "${panel#*x}" \
		$(($3 * 256 + $4)) $(($7 * 256 + $8))
}

fails=0
echo "the launcher's letters for splash, in English and German, light and dark:"
for lang in en de; do
	for theme in light dark; do
		for later in "" --portload-later; do
			shot "$lang-$theme${later:+-later}" pixel2 640x480 --theme "$theme" --lang "$lang" $later ||
				fails=$((fails + 1))
		done
	done
done
# The first shot drew the letters and kept them on the card (.userdata's
# portout-letters.bin); the others read them back. The same letters either way
if ! grep -q "drawn and kept" "$D/en-light.log" || ! grep -q "the kept ones" "$D/de-dark.log"; then
	echo "  FAIL the first shot did not draw and keep the letters, or a later one did not read them back"
	fails=$((fails + 1))
elif ! { tail -c +25 "$D/en-light.out" >"$D/drawn.letters" &&
          tail -c +25 "$D/de-dark.out" >"$D/kept.letters" &&
          cmp -s "$D/drawn.letters" "$D/kept.letters"; }; then
	echo "  FAIL the letters read back are not the ones drawn"
	fails=$((fails + 1))
fi
echo "and on every panel splash holds the screen on:"
for p in $panels; do
	shot "panel-${p%:*}-${p#*:}" "${p%:*}" "${p#*:}" --theme dark || fails=$((fails + 1))
done
if [ "$fails" -ne 0 ]; then
	printf '\n%d FAILED\n' "$fails"
	exit 1
fi
echo "ok: the launcher's letters read, on the foot under Zyper's frame, every ASCII letter in them,"
echo "drawn once and read back the same, and at the panel's own size on every panel"
[ -n "$SHOTS" ] || exit 0

# The screens as splash shows them while the stand-in prints
PY=${PYIMG:-python3}
mkdir -p "$SHOTS" || exit 1
# follow NAME SECONDS turned|flat: the stand-in's lines on NAME's screen
follow() {
	"$PY" - "$D/$1.png" "$D/$1.out" "$D/$1.raw" "$3" <<'EOF' || return 1
import struct, sys
from PIL import Image
# As the device saves it (src/device/pixel2.c, plat_save_screen): the canvas
# on the panel, as large as it goes at its own shape, in the middle, black
# around it (src/canvasfit.h). Turned, a landscape pixel (x, y) is the
# panel's row W - 1 - x, column y
png, letters, raw, turned = sys.argv[1:]
w, h = struct.unpack("<HH", open(letters, "rb").read(10)[6:10])
im = Image.open(png).convert("RGB")
k = min(w / im.width, h / im.height)
size = (w, h) if abs(w / im.width - h / im.height) < 0.01 else (round(im.width * k), round(im.height * k))
panel = Image.new("RGB", (w, h))
panel.paste(im.resize(size, Image.BOX), ((w - size[0]) // 2, (h - size[1]) // 2))
if turned == "turned":
    panel = panel.transpose(Image.Transpose.ROTATE_90)
with open(raw, "wb") as f:
    f.write(panel.tobytes("raw", "BGRX"))
EOF
	: >"$D/$1.port.log"
	"$CHECK" --follow "$D/$1.out" "$D/$1.raw" "$D/$1.port.log" "$SHOTS/$1" "$3" "$2" \
		>"$SHOTS/$1.txt" &
	follow=$!
	sleep 0.4
	PORTOUT_STEP=1 sh tools/portout-standin.sh >>"$D/$1.port.log" 2>&1
	wait "$follow"
	echo "  $1: $(grep -c ppm "$SHOTS/$1.txt") frames"
}
# All at once: each is 15 s of waiting
for name in en-light de-light en-dark de-dark en-light-later de-dark-later; do
	follow "$name" 15 turned &
done
for p in $panels; do
	turn=flat
	case $p in pixel2:* | smartpros:*) turn=turned ;; esac
	follow "panel-${p%:*}-${p#*:}" 15 "$turn" &
done
wait
"$PY" - "$SHOTS" <<'EOF'
import glob, os, sys
from PIL import Image, ImageDraw, ImageFont
out = sys.argv[1]
for ppm in sorted(glob.glob(os.path.join(out, "*.ppm"))):
    Image.open(ppm).save(ppm[:-4] + ".png")
    os.remove(ppm)
rows = ["en-light", "de-light", "en-dark", "de-dark", "en-light-later", "de-dark-later"]
cols = []
for r in rows:
    frames = sorted(glob.glob(os.path.join(out, r + "-[0-9][0-9].png")))
    # at 4 s (no line yet) and 6 s (the line), the long line cut, the last
    pick = [os.path.join(out, r + "-at4s.png"), os.path.join(out, r + "-at6s.png")]
    pick += [f for f in frames[-3:-2] + frames[-1:] if f not in pick]
    cols.append((r, [p for p in pick if os.path.exists(p)]))
w, h, gap, strip = 640, 480, 12, 24
n = max(len(p) for _, p in cols)
sheet = Image.new("RGB", (n * (w + gap) - gap, len(cols) * (h + strip + gap) - gap), (128, 128, 128))
d = ImageDraw.Draw(sheet)
try:
    f = ImageFont.truetype("design/fonts/menu.ttf", 16)
except OSError:
    f = None
for j, (r, pick) in enumerate(cols):
    y = j * (h + strip + gap)
    for i, p in enumerate(pick):
        sheet.paste(Image.open(p), (i * (w + gap), y + strip))
        d.text((i * (w + gap) + 4, y + 4), "%s  %s" % (r, os.path.basename(p)[len(r) + 1:-4].replace("at", "")),
               font=f, fill=(255, 255, 255))
sheet.save(os.path.join(out, "sheet.png"))
# Every panel at 6 s, at its own size
panels = sorted(glob.glob(os.path.join(out, "panel-*-at6s.png")))
ims = [Image.open(p) for p in panels]
sheet = Image.new("RGB", (sum(i.width + gap for i in ims) - gap, max(i.height for i in ims) + strip), (128, 128, 128))
d = ImageDraw.Draw(sheet)
x = 0
for p, i in zip(panels, ims):
    sheet.paste(i, (x, strip))
    d.text((x + 4, 4), os.path.basename(p)[len("panel-"):-len("-at6s.png")], font=f, fill=(255, 255, 255))
    x += i.width + gap
sheet.save(os.path.join(out, "panels.png"))
print("  sheet: %s" % os.path.join(out, "sheet.png"))
EOF
