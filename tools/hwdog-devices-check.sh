#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-hwdog-devices: every handheld's image pets its chip's hardware
# watchdog with plastron's hwdog, and that watchdog is there to pet.
#
# A freeze with no panic (a launcher stuck in the kernel, a driver that never
# answers) leaves a handheld frozen for good with its backlight on unless
# the chip's watchdog resets it. hwdog pets it from init on and stops when
# the launcher's heartbeat stands still (its package's hwdog.c). Up to now
# only the Pixel 2, the R36S and the G350 had it: the Brick and the Smart
# Pro ran BusyBox's watchdog from /etc/init.d/brick, which pets on whatever
# the launcher does, so a Brick whose launcher was stuck in the USB driver
# after a cable pull stayed frozen.
#
# Each handheld in config/handhelds (its image's, for a line "id image"),
# from its flavor (plastron's board/<board>/*.flavor with that DEVICE), as
# plastron's scripts read it:
# - its Buildroot config (DEFCONFIG, then FRAGMENTS, the last word) has
#   BR2_PACKAGE_HWDOG=y;
# - the inittab its image carries (the last of its BR2_ROOTFS_OVERLAY with
#   etc/inittab) starts "hwdog -b" on a sysinit line and "hwdog" on a
#   respawn line, with the same note (-n) if any; a note under /sys comes
#   after the mounts (mount -a), and nothing else in its overlays' etc/
#   writes /dev/watchdog (BusyBox's watchdog would pet on for a stuck
#   launcher);
# - its kernel config (SOC=a133: <board>_defconfig as the A133's kernel
#   patches leave it; SOC=a523: the board's linux/<board>_defconfig; else the
#   custom config and fragments its Buildroot config names) has
#   CONFIG_WATCHDOG and the SoC's driver built in, and no
#   CONFIG_WATCHDOG_NOWAYOUT=y (a shutdown's magic close must stop it); a
#   note in an nvmem file needs CONFIG_NVMEM and a kernel patch that
#   registers that name;
# - the device tree it boots (the board's boot-prelude.cmd's zy_dtb, else
#   each .dts of the board) has the SoC's watchdog on: the A133's BSP tree
#   carries the node itself, on unless its status says otherwise; px30.dtsi
#   has it off, so an RK3326 board's tree turns &wdt on; the A523's board
#   tree is built on the BSP's sun55iw3p1.dtsi, which is not here to read, so
#   it turns &wdt on itself.
# A handheld with no flavor, or a SoC this check has no rule for, fails.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot
PLASTRON_BOARDS=$B/board
. plastron/scripts/flavor.sh
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# The SoC's watchdog: its kernel option, and how its device tree has it on
soc_driver() {
	case $1 in
	a133) echo SUNXI_WATCHDOG ;;    # drivers/watchdog/sunxi_wdt.c, "allwinner,sun50i-wdt"
	a523) echo AW_WATCHDOG ;;       # the BSP's bsp/drivers/watchdog/sunxi_wdt.c, "allwinner,wdt-v103"
	rk3326) echo DW_WATCHDOG ;;     # drivers/watchdog/dw_wdt.c, px30.dtsi's wdt
	h616) echo SUNXI_WATCHDOG ;;   # the H700's, as the A133's (drivers/watchdog/sunxi_wdt.c)
	esac
}

# last OPTION FILES...: the last line that sets OPTION in the files, in order
last() {
	o=$1
	shift
	cat "$@" | grep -E "^(${o}=|# ${o} is not set)" | tail -n 1
}

# a133 BOARD DIR: <BOARD>_defconfig as the A133's kernel patches leave it,
# made in DIR (the Brick's patches, then the board's own). Prints its path.
a133() {
	dirs=$B/board/brick/linux/patches
	[ "$1" = brick ] || dirs="$dirs $B/board/$1/linux/patches"
	mkdir -p "$2"
	for d in $dirs; do
		for p in "$PWD/$d/"*.patch; do
			[ -f "$p" ] || continue
			(cd "$2" && git apply --include='arch/arm64/configs/*' "$p") || return 1
		done
	done
	[ -f "$2/arch/arm64/configs/$1_defconfig" ] || return 1
	echo "$2/arch/arm64/configs/$1_defconfig"
}

# kconfigs FLAVOR: the kernel config files a Buildroot-built kernel takes,
# its custom config file and then its fragments, one a line
kconfigs() {
	# shellcheck disable=SC2086 # the system's config files, no spaces
	k=$(cat $BRFILES | sed -n 's/^BR2_LINUX_KERNEL_CUSTOM_CONFIG_FILE="\(.*\)"$/\1/p' | tail -n 1)
	# shellcheck disable=SC2086
	f=$(cat $BRFILES | sed -n 's/^BR2_LINUX_KERNEL_CONFIG_FRAGMENT_FILES="\(.*\)"$/\1/p' | tail -n 1)
	[ -n "$k" ] || return 1
	for x in $k $f; do
		# shellcheck disable=SC2016 # Buildroot's own $(...), written as it is
		x=$(printf '%s\n' "$x" | sed 's#^$(BR2_EXTERNAL_PX2_PATH)#'"$B"'#')
		[ -f "$x" ] || return 1
		echo "$x"
	done
}

# The node watchdog@... in a device tree, its block: from its line to the
# "};" at its own indent
wdt_node() {
	awk '
		!on && /^[ \t]*([a-z0-9_]+: *)?watchdog@[0-9a-fA-F]+ *\{/ {
			on = 1; ind = $0; sub(/[^ \t].*/, "", ind)
		}
		on { print }
		on && $0 == ind "};" { exit }
	' "$1"
}

# &wdt's block in a device tree
wdt_ref() {
	awk '/^&wdt *\{/ { on = 1 } on { print } on && /^\};/ { on = 0 }' "$1"
}

echo "every handheld's image pets its watchdog with hwdog"
seen=0
for id in $(sed -e 's/#.*//' config/handhelds |
	sed -n 's/^\([a-z0-9][a-z0-9]*\)\([[:space:]][[:space:]]*\([a-z0-9][a-z0-9]*\)\)\{0,1\}[[:space:]]*$/\1:\3/p'); do
	name=${id%%:*}
	image=${id#*:}
	note1=
	nv=
	[ -n "$image" ] || image=$name
	seen=$((seen + 1))
	fl=$(flavor_of_device "$image")
	if [ "$(printf '%s\n' "$fl" | grep -c .)" != 1 ]; then
		bad "$name: not one of plastron's flavors says DEVICE=$image: no image to read"
		continue
	fi
	board=${fl%/*}
	board=${board##*/}
	soc=$(flavor_get "$fl" SOC)
	BRFILES=$B/configs/$(flavor_get "$fl" DEFCONFIG)
	for f in $(flavor_get "$fl" FRAGMENTS); do BRFILES="$BRFILES $B/board/$f"; done
	# shellcheck disable=SC2086
	if [ "$(last BR2_PACKAGE_HWDOG $BRFILES)" = BR2_PACKAGE_HWDOG=y ]; then
		ok "$name: hwdog in its image (BR2_PACKAGE_HWDOG=y, ${fl#"$B"/board/})"
	else
		bad "$name: its image has no hwdog: BR2_PACKAGE_HWDOG=y not in $(echo $BRFILES | sed "s#$B/##g")"
	fi

	# The inittab, and the overlays' etc/
	# shellcheck disable=SC2086,SC2016
	ovl=$(cat $BRFILES | sed -n 's/^BR2_ROOTFS_OVERLAY="\(.*\)"$/\1/p' | tail -n 1 |
		sed 's#$(BR2_EXTERNAL_PX2_PATH)#'"$B"'#g')
	tab=
	for o in $ovl; do [ -f "$o/etc/inittab" ] && tab=$o/etc/inittab; done
	if [ -z "$tab" ]; then
		bad "$name: no etc/inittab in its overlays ($ovl)"
	else
		first=$(grep -n -E '^[^#]*::sysinit:/usr/sbin/hwdog -b( |$)' "$tab" | head -n 1)
		again=$(grep -E '^[^#]*::respawn:/usr/sbin/hwdog( |$)' "$tab" | head -n 1)
		note1=$(printf '%s\n' "$first" | sed -n 's/.* -n \([^ ]*\).*/\1/p')
		note2=$(printf '%s\n' "$again" | sed -n 's/.* -n \([^ ]*\).*/\1/p')
		hold1=$(printf '%s\n' "$first" | sed -n 's/.* -p \([0-9]*\).*/\1/p')
		hold2=$(printf '%s\n' "$again" | sed -n 's/.* -p \([0-9]*\).*/\1/p')
		if [ -z "$first" ] || [ -z "$again" ]; then
			bad "$name: ${tab#"$B"/} starts no hwdog (a sysinit line with -b and a respawn line)"
		elif [ "$note1" != "$note2" ]; then
			bad "$name: ${tab#"$B"/}: the respawn line's note ($note2) is not the first's ($note1)"
		elif [ "$hold1" != "$hold2" ]; then
			bad "$name: ${tab#"$B"/}: the respawn line's POWER hold (${hold2:-none}) is not the first's (${hold1:-none})"
		else
			ok "$name: ${tab#"$B"/} starts hwdog -b and its respawn line${note1:+, note $note1}"
		fi
		case $note1 in
		/sys/*)
			m=$(grep -n -E '^[^#]*::sysinit:/bin/mount -a( |$)' "$tab" | head -n 1 | cut -d: -f1)
			if [ -n "$m" ] && [ "$m" -lt "${first%%:*}" ]; then
				ok "$name: its note in /sys is read after the mounts"
			else
				bad "$name: hwdog -b reads its note in /sys before mount -a mounts /sys"
			fi
			;;
		esac
	fi
	others=
	for o in $ovl; do
		[ -d "$o/etc" ] || continue
		others="$others$(grep -r -n -E '^[^#]*(/dev/watchdog|(^|[;&|[:space:]])watchdog[[:space:]]+-)' "$o/etc" 2> /dev/null |
			grep -v '/usr/sbin/hwdog' | sed "s#^$B/##")"
	done
	if [ -z "$others" ]; then
		ok "$name: no other petter in its overlays' etc/"
	else
		bad "$name: something else pets the watchdog, which would pet on for a stuck launcher: $others"
	fi

	# The kernel
	drv=$(soc_driver "$soc")
	if [ -z "$drv" ]; then
		bad "$name: SOC=$soc: no watchdog rule for it in tools/hwdog-devices-check.sh"
		continue
	fi
	if [ "$soc" = a133 ]; then
		if ! kc=$(a133 "$board" "$T/$name"); then
			bad "$name: ${board}_defconfig does not come out of the A133's kernel patches"
			continue
		fi
		what="${board}_defconfig after its patches"
	elif [ "$soc" = a523 ]; then
		kc=$B/board/$board/linux/${board}_defconfig
		if [ ! -f "$kc" ]; then
			bad "$name: no board/$board/linux/${board}_defconfig"
			continue
		fi
		what="board/$board/linux/${board}_defconfig"
	else
		if ! kc=$(kconfigs); then
			bad "$name: no kernel config file in its Buildroot config that this check reads"
			continue
		fi
		what=$(printf '%s\n' "$kc" | sed "s#^$B/##" | tr '\n' ' ' | sed 's/ $//')
	fi
	miss=
	for o in WATCHDOG $drv; do
		# shellcheck disable=SC2086 # paths of plastron's, no spaces
		[ "$(last CONFIG_$o $kc)" = "CONFIG_$o=y" ] || miss="$miss, no CONFIG_$o=y"
	done
	# shellcheck disable=SC2086
	[ "$(last CONFIG_WATCHDOG_NOWAYOUT $kc)" = CONFIG_WATCHDOG_NOWAYOUT=y ] &&
		miss="$miss, CONFIG_WATCHDOG_NOWAYOUT=y (a shutdown could not stop it)"
	case $note1 in
	/sys/bus/nvmem/devices/*)
		# shellcheck disable=SC2086
		[ "$(last CONFIG_NVMEM $kc)" = CONFIG_NVMEM=y ] || miss="$miss, no CONFIG_NVMEM=y for its note"
		nv=${note1#/sys/bus/nvmem/devices/}
		nv=${nv%%/*}
		nv=$(printf '%s\n' "$nv" | sed 's/[0-9]*$//')
		pd=$B/board/brick/linux/patches
		[ "$board" = brick ] || pd="$pd $B/board/$board/linux/patches"
		# shellcheck disable=SC2086
		grep -h -E "^\+[[:space:]]*\.name[[:space:]]*= \"$nv\"," $(for d in $pd; do ls "$d"/*.patch 2> /dev/null; done) \
			> /dev/null 2>&1 || miss="$miss, no kernel patch registers its note's nvmem, $nv"
		;;
	esac
	if [ -z "$miss" ]; then
		ok "$name: its kernel ($what) has the watchdog's driver, CONFIG_$drv, built in, no NOWAYOUT${nv:+, and the nvmem of the note}"
	else
		bad "$name: its kernel ($what): ${miss#, }"
	fi

	# The device trees it boots: the board's boot-prelude.cmd's zy_dtb, else
	# every .dts of the board (the A133's are built from board/<board>/dts)
	dtb=$(sed -n 's/^setenv zy_dtb \([^ ]*\)\.dtb$/\1/p' "$B/board/$board/boot-prelude.cmd" 2> /dev/null | head -n 1)
	if [ -n "$dtb" ]; then
		trees=$B/board/$board/dts/$dtb.dts
	else
		trees=$(ls "$B/board/$board/dts/"*.dts 2> /dev/null)
	fi
	[ -n "$trees" ] || bad "$name: no device tree found for it (boot-prelude.cmd's zy_dtb, or a .dts in board/$board/dts)"
	for dts in $trees; do
		if [ ! -f "$dts" ]; then
			bad "$name: ${dts#"$B"/}, its boot-prelude.cmd's zy_dtb, is not there"
			continue
		fi
		case $soc in
		a133)
			node=$(wdt_node "$dts")
			st=$(printf '%s\n' "$node" | sed -n 's/^[[:space:]]*status = "\([a-z]*\)";.*/\1/p' | tail -n 1)
			if printf '%s\n' "$node" | grep -q 'compatible = "allwinner,sun50i-wdt"' &&
			   { [ -z "$st" ] || [ "$st" = okay ]; }; then
				ok "$name: ${dts#"$B"/}: the watchdog's node is on"
			else
				bad "$name: ${dts#"$B"/}: no watchdog@ node for sunxi_wdt that is on (status \"${st:-}\")"
			fi
			;;
		rk3326 | a523)
			st=$(wdt_ref "$dts" | sed -n 's/^[[:space:]]*status = "\([a-z]*\)";.*/\1/p' | tail -n 1)
			if [ "$st" = okay ]; then
				ok "$name: ${dts#"$B"/}: &wdt is on"
			else
				bad "$name: ${dts#"$B"/}: &wdt is not turned on (px30.dtsi has it off; the A523's dtsi is not here to read)"
			fi
			;;
		esac
	done
done
[ "$seen" -gt 0 ] || bad "config/handhelds names no handheld: this check read nothing"

echo "hwdog-devices: $fails failed"
[ "$fails" = 0 ]
