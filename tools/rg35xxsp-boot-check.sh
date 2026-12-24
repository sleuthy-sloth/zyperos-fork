#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The RG35XX SP's boot script, run the way U-Boot runs it: the handful of
# commands the script uses are stubbed, the slot's files come from a made-up
# card, and a boot is where the script stops (in U-Boot it transfers control
# and never comes back). No board is needed, which is the only way this script
# gets run at all here.
#
# What it holds: the prelude reads rg35xxsp-boot.txt from the card's boot
# partition and picks one of the two panel device trees (plus by default, v2
# when the file says so); a slot with its files loads and boots. A slot that
# does not start is refused-start-check.sh's, for every board.
#
#   tools/rg35xxsp-boot-check.sh [SCRIPT]
#
# SCRIPT is another copy of the script to run instead (a boot.scr's own text,
# dumped with `tail -c +65`), so what the card carries can be checked too.
#
# The stubs are exactly the script's vocabulary: setenv, run, load, unlz4,
# env import, booti, and sh's test/echo/if. A command the script gains that
# this does not know makes the run fail loudly, never pass.
set -u
cd "$(dirname "$0")/.."
BOARD=plastron/buildroot/board/rg35xxsp
SCRIPT=${1:-$BOARD/boot-slot.cmd}
[ -f "$SCRIPT" ] || { echo "check-rg35xxsp-boot: no $SCRIPT" >&2; exit 1; }
SCRIPT=$(cd "$(dirname "$SCRIPT")" && pwd)/$(basename "$SCRIPT")
PRELUDE=$BOARD/boot-prelude.cmd
[ -f "$PRELUDE" ] || { echo "check-rg35xxsp-boot: no $PRELUDE" >&2; exit 1; }
PRELUDE=$(cd "$(dirname "$PRELUDE")" && pwd)/$(basename "$PRELUDE")

fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# stage DIR FILE...: a card with those files in it, empty
stage() {
	d=$1
	shift
	mkdir -p "$d"
	for f in "$@"; do
		mkdir -p "$d/$(dirname "$f")"
		: > "$d/$f"
	done
}

# dry CARD SLOT: run the script as U-Boot would, bootstate's slot in place.
# The prelude runs first, unless SCRIPT is a whole boot.scr, which carries it.
dry() {
	(
		cd "$1" || exit 1
		CARD=$(pwd)
		slot=$2
		case $slot in
		a) zy_part=2 ;;
		b) zy_part=4 ;;
		esac
		trial=0
		zy_panel= zy_dtb=
		zy_theme='zytheme=- zyzone=- zylang=- zybright=-'
		devtype=mmc devnum=0 distro_bootpart=1
		kernel_comp_addr_r=0x44000000 kernel_addr_r=0x40200000
		ramdisk_addr_r=0x4FF00000 fdt_addr_r=0x4FA00000
		filesize=0
		MEM=$T/mem
		rm -rf "$MEM"
		mkdir -p "$MEM"
		setenv() {
			if [ $# -eq 1 ]; then unset "$1"; return 0; fi
			eval "$1=\$2"
		}
		load() {
			if [ -f "$CARD$4" ]; then
				filesize=$(wc -c < "$CARD$4" | tr -d ' ')
				cp "$CARD$4" "$MEM/$3"
				echo "load $4 ($filesize bytes)"
				return 0
			fi
			echo "load $4: no such file"
			return 1
		}
		unlz4() { echo "unlz4 $1 -> $2 (at most $3)"; return 0; }
		# env import -t ADDR LEN: the KEY=VALUE lines at ADDR, as U-Boot's
		env() {
			case $1 in
			import)
				echo "env import -t $3 $4"
				while IFS= read -r line; do
					case $line in
					'' | '#'*) continue ;;
					esac
					case $line in
					*=*) setenv "${line%%=*}" "${line#*=}" ;;
					esac
				done < "$MEM/$3"
				;;
			*) return 1 ;;
			esac
		}
		booti() {
			echo "booti $1 $2 $3"
			echo "bootargs $bootargs"
			exit 0
		}
		run() {
			eval "v=\$$1"
			eval "$v"
		}
		if ! grep -q 'rg35xxsp-boot.txt' "$SCRIPT"; then
			. "$PRELUDE"
		fi
		. "$SCRIPT"
		echo "no boot"
	)
}

expect() { # LABEL OUTPUT PATTERN...
	what=$1 out=$2
	shift 2
	for p in "$@"; do
		case $out in
		*"$p"*) ;;
		*) bad "$what: no '$p'"; echo "$out" | sed 's/^/       /'; return 1 ;;
		esac
	done
	ok "$what"
}

# 1. Slot a whole, and no rg35xxsp-boot.txt: the default panel, plus, and its
# device tree
D=$T/good
stage "$D" a/Image a/Image.lz4 a/initramfs.cpio.gz a/rg35xxsp.dtb a/rg35xxsp-v2panel.dtb b/Image
out=$(dry "$D" a)
expect "a card with no boot text gets the plus panel's device tree" "$out" \
	"load /rg35xxsp-boot.txt: no such file" \
	"load /a/Image.lz4" "unlz4 0x44000000 -> 0x40200000" "load /a/initramfs.cpio.gz" "load /a/rg35xxsp.dtb" \
	"zyperos.root=/dev/mmcblk0p2 zyperos.slot=a" "booti 0x40200000 0x4FF00000:"
case $out in
*"no boot"*) bad "a whole slot a boots at the first try" ;;
*) ok "a whole slot a boots at the first try" ;;
esac

# 2. rg35xxsp-boot.txt: the prelude loads it and imports it, and zy_panel=v2
# loads the v2 panel's device tree
D=$T/v2
stage "$D" rg35xxsp-boot.txt a/Image a/Image.lz4 a/initramfs.cpio.gz \
	a/rg35xxsp.dtb a/rg35xxsp-v2panel.dtb \
	b/Image b/rg35xxsp.dtb b/rg35xxsp-v2panel.dtb
printf '%s\n' '#zy_panel=plus' 'zy_panel=v2' > "$D/rg35xxsp-boot.txt"
out=$(dry "$D" a)
expect "zy_panel=v2 on the card loads the v2 panel's device tree" "$out" \
	"load /rg35xxsp-boot.txt" "env import -t 0x40200000" \
	"load /a/rg35xxsp-v2panel.dtb" "zyperos.root=/dev/mmcblk0p2 zyperos.slot=a" "booti"
case $out in
*"load /a/rg35xxsp.dtb"*) bad "zy_panel=v2 does not keep the plus panel's tree" ;;
*) ok "zy_panel=v2 does not keep the plus panel's tree" ;;
esac

# 3. An explicit plus, and a name the card does not know, are the plus panel's
# device tree
D=$T/plus
stage "$D" rg35xxsp-boot.txt a/Image a/Image.lz4 a/initramfs.cpio.gz \
	a/rg35xxsp.dtb a/rg35xxsp-v2panel.dtb
printf '%s\n' 'zy_panel=plus' > "$D/rg35xxsp-boot.txt"
out=$(dry "$D" a)
expect "zy_panel=plus on the card loads the plus panel's device tree" "$out" \
	"load /a/rg35xxsp.dtb" "booti"

D=$T/unknown
stage "$D" rg35xxsp-boot.txt a/Image a/Image.lz4 a/initramfs.cpio.gz \
	a/rg35xxsp.dtb a/rg35xxsp-v2panel.dtb
printf '%s\n' 'zy_panel=nonsense' > "$D/rg35xxsp-boot.txt"
out=$(dry "$D" a)
expect "an unknown zy_panel is the plus panel" "$out" \
	"load /a/rg35xxsp.dtb" "booti"

if [ $fails -gt 0 ]; then
	echo "check-rg35xxsp-boot: $fails failed"
	exit 1
fi
echo "check-rg35xxsp-boot: all passed"
