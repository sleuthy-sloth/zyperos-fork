#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# usbdrive's A, B and MENU (its package's src/device.h, or a board's
# usbdrive.h), read as its build reads them, are the codes the launcher's own
# key table has for the handheld (src/device/<id>_input.h). With another code
# for MENU, MENU and a volume key did nothing on Flash Drive's page.
set -eu
cd "$(dirname "$0")/.."
B=plastron/buildroot
CC=${CC:-cc}
fails=0

# One handheld: its launcher's id, usbdrive's build for it (its board's facts,
# brick for USBDRIVE_BRICK, or none for the Pixel 2's)
one() {
	case $2 in
	none)  flag= ;;
	brick) flag=-DUSBDRIVE_BRICK ;;
	*)     flag="-DUSBDRIVE_FACTS=\"$PWD/$B/board/$2/usbdrive.h\"" ;;
	esac
	facts=$($CC -E -dM ${flag:+"$flag"} "$B/package/usbdrive/src/device.h")
	# A handheld of the Brick's family has its keys in the Brick's file
	tables=src/device/$1_input.h
	if grep -q 'include "brick_input.h"' "$tables"; then tables=src/device/brick_input.h; fi
	for k in A:IN_ACCEPT B:IN_BACK FN:IN_MENU; do
		have=$(printf '%s\n' "$facts" | sed -n "s/^#define DEV_KEY_${k%%:*} //p")
		want=$(tr '{' '\n' < "$tables" | sed -n "s/^ *EVC_\([A-Z0-9_]*\), *${k#*:} *}.*/\1/p")
		if [ -n "$have" ] && [ "$have" = "$want" ]; then continue; fi
		echo "FAIL: $1: usbdrive's DEV_KEY_${k%%:*} is '$have', the launcher's ${k#*:} is '$want' ($tables)"
		fails=$((fails + 1))
	done
}

one pixel2 none
one brick brick
one smartpro brick
one r36s r36s
one g350 g350
one smartpros smartpros
[ $fails = 0 ] || exit 1
echo "usbdrive-keys-check: A, B and MENU as the launcher reads them on the Pixel 2, the Brick, the Smart Pro, the R36S, the G350 and the Smart Pro S"
