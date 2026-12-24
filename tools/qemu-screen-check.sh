#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A QEMU image's home on its screen: the image DIR (Image, sdcard.img,
# u-boot.bin, as tools/qemu-run.sh takes one) started as a new card with no
# window, and held to a launcher whose frames the display takes.
#
#   tools/qemu-screen-check.sh DIR
#
# From 1.1.0 to 1.1.2 the launcher was dark in QEMU and nothing said so: SDL
# made its frames ARGB8888, virtio-gpu's plane has XRGB8888 alone, and the
# kernel refused the mode set and every flip (plastron's SDL2 patch
# 0005-kmsdrm-a-surface-format-the-display-s-plane-takes). So: the display
# is on, the launcher's log has no refused mode set or flip, and px2-shot's
# picture of the home is more than one color. tools/release.sh runs it on
# the image it built. Skips (exit 0, saying so) on a computer with no
# qemu-system-aarch64. About 20 s.
set -eu
DIR=${1:?usage: tools/qemu-screen-check.sh DIR}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
if ! command -v qemu-system-aarch64 > /dev/null 2>&1; then
	echo "check-qemu-screen: skipped, no qemu-system-aarch64 here"
	exit 0
fi
[ -f "$DIR/sdcard.img" ] && [ -f "$DIR/Image" ] || { echo "check-qemu-screen: no image in $DIR" >&2; exit 2; }
HOME_DIR=$(mktemp -d)
NAME=screen-check
export ZYPEROS_QEMU_HOME="$HOME_DIR"
run() { sh "$ROOT/tools/qemu-run.sh" "$@"; }
fails=0
bad() { echo "  FAIL $*"; fails=$((fails + 1)); }
cleanup() {
	run kill -n $NAME > /dev/null 2>&1 || true
	rm -rf "$HOME_DIR"
}
trap cleanup EXIT INT TERM

run start -n $NAME --fresh --no-test-rom --image "$DIR" > "$HOME_DIR/start.log" 2>&1 ||
	{ cat "$HOME_DIR/start.log"; echo "check-qemu-screen: the VM did not start" >&2; exit 1; }
LOG=/mnt/SDCARD/.userdata/pixel2/logs/zyperos.log
# The launcher's first frame, said by the launcher to the kernel's log
n=0
until run ssh -n $NAME 'dmesg | grep -q "zyperos: first frame"' 2> /dev/null; do
	n=$((n + 1))
	[ $n -lt 30 ] || { bad "no first frame from the launcher in 30 s"; break; }
	sleep 1
done
sleep 2
on=$(run ssh -n $NAME 'cat /sys/class/drm/card0-Virtual-1/enabled' 2> /dev/null || true)
[ "$on" = enabled ] || bad "the display is $on: nothing scans out"
refused=$(run ssh -n $NAME "grep -c -E 'Could not set videomode on CRTC|Could not queue pageflip' $LOG" 2> /dev/null || true)
[ "${refused:-x}" = 0 ] || bad "the display refused the launcher's frames ($refused lines in its log)"
if run shot -n $NAME "$HOME_DIR/home.png" > /dev/null 2>&1; then
	# More than one color: a lit but blank screen is no home. sips, as
	# qemu-run.sh's shot: a BMP's pixels, 16 bytes a line, and whether the lines differ
	sips -s format bmp "$HOME_DIR/home.png" --out "$HOME_DIR/home.bmp" > /dev/null 2>&1
	colors=$(tail -c +55 "$HOME_DIR/home.bmp" | od -An -v -tx1 | sort -u | head -3 | wc -l | tr -d ' ')
	[ "$colors" -gt 1 ] || bad "the picture of the home is one color"
else
	bad "no picture of the home (px2-shot)"
fi
if [ $fails = 0 ]; then
	echo "check-qemu-screen: ok, the home is on QEMU's screen"
else
	echo "check-qemu-screen: $fails failed"
	exit 1
fi
