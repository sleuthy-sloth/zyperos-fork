#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A start U-Boot refuses, on every board: its whole script, put together as
# post-image-slots.sh does it, run with stand-ins for U-Boot's commands on a
# made-up boot partition. booti here refuses what U-Boot's refuses (a kernel
# that is none, a device tree fdt apply gave up on) and comes back; on a good
# pair it is where the script stops.
#
# What it holds: a good slot starts at once and nothing is written; a slot
# that does not start (no kernel, no device tree, one of them damaged, one
# the panel's overlay cannot go on) is tried twice, then the other slot
# starts, with its own root and slot on the kernel's line and bootstate.txt
# saying which one fell, on trial or not; never one slot's kernel on the other
# slot's root; with no system in the other slot, or neither that starts, or
# on a slot a fallback chose, the handheld turns off and never ends at
# U-Boot's prompt with a prompt's dark screen.
#
#   tools/refused-start-check.sh [BOARD...]
set -u
cd "$(dirname "$0")/.." || exit 1
B=$(pwd)/plastron/buildroot/board
ALL="px2 r36s g350 qemu brick smartpro smartpros rg35xxsp"
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
if [ $# = 0 ]; then # every board, each on its own
	for BOARD in $ALL; do sh tools/refused-start-check.sh $BOARD > "$T/$BOARD" 2>&1 || : > "$T/bad" & done
	wait
	for BOARD in $ALL; do cat "$T/$BOARD"; done
	[ ! -e "$T/bad" ]
	exit
fi
fails=0 n=0

# start CARD: the board's script, as U-Boot would run it on that partition
start() {
	(
		CARD=$1 MEM=$T/mem
		rm -rf "$MEM"
		mkdir -p "$MEM"
		devtype=mmc devnum=0 distro_bootpart=1 scriptaddr=script fdtcontroladdr=control
		kernel_addr_r=kernel kernel_comp_addr_r=packed ramdisk_addr_r=ramdisk fdt_addr_r=tree filesize=0
		zy_panel= zy_clone= zy_board= zy_board_id= zy_own_board= zy_light= zy_audio= zy_charge= zy_reset= zy_handheld=
		zy_pmicrst= zy_panel_default= zy_off=
		echo 'tree of the machine' > "$MEM/control"
		setenv() { k=$1; shift; eval "$k=\$*"; }
		load() { # DEV PART ADDR PATH
			[ -f "$CARD$4" ] || return 1
			cp "$CARD$4" "$MEM/$3"
			filesize=$(wc -c < "$MEM/$3" | tr -d ' ')
		}
		size() { [ -f "$CARD$3" ]; }
		mw_l() { :; }
		setexpr_l() { eval "$1=0"; } # a register: no charger's start here
		unlz4() { case $(cat "$MEM/$1") in packed*) sed 's/^packed //' "$MEM/$1" > "$MEM/$2" ;; *) return 1 ;; esac; }
		setexpr() { case $2 in *[!0-9]*) eval "$1=\"$2$3$4\"" ;; *) eval "$1=\$(($2 $3 $4))" ;; esac; } # an address stays a name
		itest() { case $2 in ==) [ "$1" = "$3" ] ;; -ge) [ "$1" -ge "$3" ] ;; *) [ "$1" "$2" "$3" ] ;; esac; }
		env() {
			case $1 in
			import)
				at=$3; shift 4
				while IFS='=' read -r k v; do
					case $k in '' | '#'*) continue ;; esac
					[ $# = 0 ] || case " $* " in *" $k "*) ;; *) continue ;; esac
					eval "$k=\$v"
				done < "$MEM/$at" ;;
			export)
				at=$3; shift 3
				for k in "$@"; do eval "echo \"$k=\$$k\""; done > "$MEM/$at"
				filesize=$(wc -c < "$MEM/$at" | tr -d ' ') ;;
			*) exit 9 ;;
			esac
		}
		fatwrite() { cp "$MEM/$3" "$CARD$4"; echo "wrote $4"; }
		zypmicrst() { :; }
		fdt() {
			case $1 in
			addr) at=$2 ;;
			# U-Boot takes the tree's magic away when an overlay did not go on
			apply) case $(cat "$MEM/$at") in *nosymbols*) echo damaged > "$MEM/$at"; return 1 ;; esac ;;
			esac
		}
		booti() {
			case $(cat "$MEM/$1") in kernel*) ;; *) echo "refused: no kernel"; return 1 ;; esac
			[ "$2" = - ] || [ "$(cat "$MEM/${2%%:*}")" = "ramdisk $slot" ] || { echo "ANOTHER SLOT'S INITRAMFS"; exit 0; }
			case $(cat "$MEM/$3") in tree*) ;; *) echo "refused: no tree"; return 1 ;; esac
			echo "started $(cat "$MEM/$1"), $(cat "$MEM/$3"), $bootargs"
			exit 0
		}
		run() { eval "eval \"\$$1\""; }
		poweroff() { echo "turned off"; exit 0; }
		pmic() { case "$*" in "dev pmic@20") PMIC=1 ;; "write 0xf4 0x21") [ -z "${PMIC:-}" ] || poweroff ;; esac; }
		. "$T/boot.cmd"
		echo "AT THE PROMPT"
	) 2>&1
}

# card DIR STATE: both slots whole, bootstate.txt as said
card() {
	rm -rf "$1"
	mkdir -p "$1/a" "$1/b" "$1/overlays"
	for s in a b; do
		echo "kernel $s" > "$1/$s/Image"
		[ -z "$DTB" ] || echo "tree $s" > "$1/$s/$DTB"
		[ -z "$LZ4" ] || { echo "packed kernel $s" > "$1/$s/Image.lz4"; echo "ramdisk $s" > "$1/$s/initramfs.cpio.gz"; }
	done
	echo overlay > "$1/overlays/panel-4.dtbo"
	echo overlay > "$1/overlays/panel-0.dtbo"
	# shellcheck disable=SC2086 # a word a line
	printf '%s\n' $2 > "$1/bootstate.txt"
}

is() { # WHAT OUTPUT PATTERN...: each is there; one with ! in front is not
	what=$1 out=$2
	shift 2
	n=$((n + 1))
	for p in "$@"; do
		case $p in
		!*) case $out in *"${p#!}"*) ;; *) continue ;; esac ;;
		*) case $out in *"$p"*) continue ;; esac ;;
		esac
		echo "  FAIL $BOARD: $what: '$p'"
		echo "$out" | sed 's/^/       /'
		fails=$((fails + 1))
		return
	done
}

for BOARD; do
	P=$B/$BOARD/boot-prelude.cmd TAIL=$B/$BOARD/boot-slots.cmd
	[ -f "$TAIL" ] || TAIL=$B/$BOARD/boot-slot.cmd
	[ -f "$TAIL" ] || TAIL=$B/zyperos/boot-slots.cmd
	grep -q '^setenv zy_off ' "$P" || { echo "  FAIL $BOARD: its prelude does not say how it turns off"; fails=$((fails + 1)); continue; }
	if grep -q "^setenv zy_off 'pmic" "$P"; then # the RK3326's committed loader has the command and the chip's name
		for w in 'pmic write <reg> <byte>' 'pmic@20'; do
			grep -aqF "$w" "$B/px2/bootloader/u-boot-px2.bin" || { echo "  FAIL $BOARD: no \"$w\" in the loader"; fails=$((fails + 1)); }
		done
	fi
	cat "$P" "$B/zyperos/bootstate.cmd" "$B/zyperos/start-tries.cmd" "$TAIL" "$B/zyperos/start-refused.cmd" |
		sed -e 's/setexpr\.l/setexpr_l/g' -e 's/mw\.l/mw_l/g' > "$T/boot.cmd" # a dot is no letter of a name in sh
	DTB=$(sed -n "s/^\t*setenv zy_dtb \([a-z0-9-]*\.dtb\)$/\1/p" "$P" "$TAIL" | tail -1)
	case $BOARD in smartpros) DTB=smartpros.dtb ;; r36s) DTB=rk3326-gameconsole-r36s-zyperos.dtb ;; esac
	ROOT=$(sed -n 's/^setenv zy_root //p' "$P")
	LZ4=; ! grep -q 'Image\.lz4' "$TAIL" || { LZ4=1; ROOT=/dev/mmcblk0p; } # the packed kernel, with its initramfs
	C=$T/card
	KEPT='slot=b trial=0 try=0 fell=- a=1.1.2 b=1.1.3'
	NEW='slot=b trial=1 try=0 fell=- a=1.1.2 b=1.1.3'

	card "$C" "$KEPT"
	is "a good slot starts at once" "$(start "$C")" "started kernel b" "root=${ROOT}4 " "zyperos.slot=b" "!did not start" "!wrote"
	card "$C" "$NEW"
	is "a good new system starts on trial, its start counted" "$(start "$C"; cat "$C/bootstate.txt")" "started kernel b" "zyperos.trial=1" "try=1" "fell=-"

	for how in "no kernel" "a damaged kernel" "no tree" "a damaged tree" "a tree with no symbols"; do
		[ -n "$DTB" ] || case $how in *tree*) continue ;; esac
		for state in "$KEPT" "$NEW"; do
			card "$C" "$state"
			case $how in
			"no kernel") rm "$C/b/Image"* ;;
			"a damaged kernel") echo junk > "$C/b/Image"; [ -z "$LZ4" ] || echo junk > "$C/b/Image.lz4" ;;
			"no tree") rm "$C/b/$DTB" ;;
			"a damaged tree") echo junk > "$C/b/$DTB" ;;
			"a tree with no symbols")
				# only a board that lays an overlay on its tree
				grep -q 'fdt apply' "$TAIL" || continue
				echo "tree b nosymbols" > "$C/b/$DTB"
				case $BOARD in r36s) echo 'zy_panel=4' > "$C/r36s-boot.txt" ;; esac ;;
			esac
			case $state in *trial=1*) on="on trial" ;; *) on="kept" ;; esac
			is "$how in a slot $on: twice, then the other one" "$(start "$C"; cat "$C/bootstate.txt")" \
				"slot b did not start (first)" "slot b did not start (again)" "started kernel a" "root=${ROOT}2 " "zyperos.slot=a zyperos.trial=0" \
				"slot=a" "trial=0" "try=0" "fell=b" "a=1.1.2" "b=1.1.3" "!PROMPT"
			[ -z "$DTB" ] || is "$how in a slot $on: the other slot's own tree" "$(start "$C")" "tree a"
		done
	done

	if [ -n "$LZ4" ]; then
		card "$C" "$KEPT"
		rm "$C/b/initramfs.cpio.gz"
		is "no initramfs: the other slot, with its own" "$(start "$C")" "slot b did not start (again)" "started kernel a" "!ANOTHER"
		card "$C" "$KEPT"
		echo junk > "$C/b/Image.lz4"
		is "a damaged packed kernel: the plain one beside it" "$(start "$C")" "started kernel b" "!did not start"
	fi
	card "$C" "slot=a trial=0 try=0 fell=- a=1.1.3 b=1.1.2"
	rm "$C/a/Image"*
	is "slot a does not start: slot b does" "$(start "$C"; cat "$C/bootstate.txt")" "started kernel b" "root=${ROOT}4 " "fell=a" "slot=b"
	card "$C" "slot=a trial=0 try=0 fell=- a=1.1.3 b=-"
	rm "$C/a/Image"*
	is "no system in the other slot: off, nothing written" "$(start "$C"; cat "$C/bootstate.txt")" "turned off" "!started" "!PROMPT" "!wrote" "slot=a"
	card "$C" "$NEW"
	rm "$C/a/Image"* "$C/b/Image"*
	is "neither starts: off" "$(start "$C")" "slot b did not start (again)" "slot a did not start (other)" "turned off" "!started" "!PROMPT"
	is "and off again at the next start, no slot after slot" "$(start "$C")" "slot a did not start (again)" "turned off" "!slot b" "!PROMPT"
	# the third start of a trial, which goes back, on a card whose old system is gone too
	card "$C" "slot=b trial=1 try=2 fell=- a=1.1.2 b=1.1.3"
	rm "$C/a/Image"*
	is "a trial's third start, the old system gone: off" "$(start "$C"; cat "$C/bootstate.txt")" "slot a did not start (again)" "turned off" "!started" "fell=b"
	card "$C" "$KEPT"
	rm "$C/a/Image"* "$C/b/Image"*
	is "a U-Boot with no poweroff: no loop, it ends" "$(sed -i.bak 's/^setenv zy_off .*/setenv zy_off none-of-it/' "$T/boot.cmd"; start "$C")" "slot a did not start (other)" "PROMPT"
done
if [ $fails -gt 0 ]; then
	echo "refused-start-check: $fails of $n failed on $*"
	exit 1
fi
echo "refused-start-check: $n cases on $*, all as they should be"
