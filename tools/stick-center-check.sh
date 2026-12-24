#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A stick held while the handheld starts (Board 378): the joypad driver's own
# code, out of the kernel patches laid on each other in the order the build
# takes them, run over readings of a stick. Its center is found when it is let
# go; a stick at rest, one that never rests near the ADC's middle and one that
# is moved about keep the center they had. Host compiler only, no kernel.
#
#   tools/stick-center-check.sh
set -eu
cd "$(dirname "$0")/.."
P=$(pwd)/plastron/buildroot/board/px2/patches/linux
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
F=drivers/input/joystick/rocknix-singleadc-joypad.c
mkdir -p "$T/$(dirname $F)"
# The driver's file alone out of each patch: the first makes it, the others change it
n=0
for p in "$P"/*.patch; do
	awk -v f="$F" '/^diff --git /{on = index($0, " b/" f) > 0} on' "$p" > "$T/one.patch"
	[ -s "$T/one.patch" ] || continue
	(cd "$T" && patch -p1 -s -F0 --batch < one.patch) || { echo "stick-center-check: ${p##*/} does not go on" >&2; exit 1; }
	n=$((n + 1))
done
[ $n -ge 5 ] || { echo "stick-center-check: only $n patches touch the driver" >&2; exit 1; }
{
	sed -n '/^struct bt_adc {/,/^};/p' "$T/$F"
	sed -n '/^#define JOYPAD_ADC_MID/p; /^#define JOYPAD_REST_/p' "$T/$F"
	sed -n '/^static bool joypad_off_center(/,/^}/p; /^static bool joypad_find_center(/,/^}/p' "$T/$F"
} > "$T/center.h"
# joypad_open's own loop and the lines of joypad_adc_check that take the center off, as they are
{
	echo 'static void open_loop(struct joypad *joypad) { int nbtn;'
	sed -n '/^static int joypad_open(/,/^}/p' "$T/$F" | sed -n '/nbtn < joypad->amux_count/,/^	}/p'
	echo '}'
	echo 'static void check_pair(struct joypad *joypad, struct bt_adc *adcx, struct bt_adc *adcy) { int nbtn = 0; (void)nbtn; do {'
	sed -n '/^static void joypad_adc_check(/,/^}/p' "$T/$F" | sed -n '/Read first joystick axis/,/Scaled Radial Deadzone/p' | sed '$d'
	echo '} while (0); }'
} > "$T/driver.h"
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -I"$T" -o "$T/check" tools/stick-center-check.c -lm
"$T/check"
