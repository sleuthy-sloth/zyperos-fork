#!/bin/sh
# The R36S's part of ZyperOS's card script: sourced by launch.sh
# (sd/zyperos/launch.sh) before anything else, never run. mk/payload.sh puts
# it beside launch.sh as ZyperOS/device.sh.
#
# The GKD Pixel 2's (sd/pixel2/device.sh), whose system it runs, with what
# tells the R36S apart (docs/devices/r36s.md). It has no radio of its own
# either; a USB Wi-Fi adapter on its OTG port is followed as on the Pixel 2.

export USERDATA_PATH=$SDCARD/.userdata/r36s

# What it has of launch.sh's features (launch.sh lists them all):
HAS_PORTS=1        # bash and the rest in its image (plastron's board/zyperos/ports.config)
HAS_PORTMASTER=1   # its files in this payload (ZyperOS/portmaster, src/device/r36s_build.c)
HAS_PORTKEYS=1     # portkeys in this payload: its FN from its profile, its hardware tools/pkdev_r36s.c
HAS_PORT_STILL=1   # the loading screen held by plastron's splash, at the panel's own 640x480
HAS_PORT_TURN=0    # its panel is not turned
HAS_ZYHOME=1       # MENU+START held: zyhome reads its FN from src/device/r36s_input.h
# Flash Drive: the image's usbdrive with the R36S's facts (plastron's
# board/r36s/usbdrive.h). Its OTG port is a host from the boot on, so nothing
# asks Computer Connected at a plug (src/device/r36s.c): File Transfer's way
# in over the cable has Y for it, hands the port's hold on to this script,
# which becomes usbdrive, and usbdrive reads the cable's end from the bus
HAS_USBDRIVE=1
HAS_OFF_PENDING=1  # its power-off has the Pixel 2's last step (plastron's lastoff)
# Your PICO-8 (ZyperOS/pico8/PICO-8.sh): the joypad as SDL knows it, for the
# mapping line that puts O and X where fake08 has them (src/p8pad.h): its
# GUID with its name, the name's CRC-16, the d-pad's four from SDL's button
# 13 (after MODE, FN, and the sticks' clicks), and its A cap SDL's b1 (it
# sends BTN_EAST, the B cap BTN_SOUTH: the Pixel 2's other way round), as
# src/device/r36s_input.h's R36S_SDL_PAD
export ZYPEROS_SDL_PAD="19003982010000008811000088010000,r36s_Gamepad," ZYPEROS_SDL_PAD_CRC=8239 \
	ZYPEROS_SDL_PAD_DPAD=13 ZYPEROS_SDL_PAD_A=1
# The equalizer over a port's sound, as on the Pixel 2 (the same RK817 dmix)
EQ_SLAVE=mixed
EQ_SLAVE_USB=usb

# The boot partition, read-only: the card's first partition, mmcblk0p1, the
# R36S's boot card being mmcblk0 (plastron's board/r36s/dts says why)
device_boot_mount() {
	mkdir -p /tmp/zyperos-boot &&
		mount -t vfat -o ro,noatime,nosuid,nodev /dev/mmcblk0p1 /tmp/zyperos-boot 2> /dev/null &&
		BOOT_DIR=/tmp/zyperos-boot
}
device_boot_unmount() { umount /tmp/zyperos-boot 2> /dev/null; }

WIFI_DOWN="no adapter, or it did not come up"

# Wi-Fi follows a USB adapter as it comes and goes, as on the Pixel 2
wifi_follow() {
	i=0
	while [ $i -lt 200 ] && pidof splash > /dev/null; do
		sleep 0.1
		i=$((i + 1))
	done
	had=
	while : ; do
		if [ -d /sys/class/net/wlan0 ]; then
			if [ -z "$had" ]; then
				had=1
				wifi_adapter_on &
			fi
		elif [ -n "$had" ]; then
			had=
			/etc/init.d/wpa_supplicant stop > /dev/null 2>&1
		fi
		sleep 2
	done
}
device_radios() { wifi_follow; }

# What a test card's log needs to say about the R36S it runs on: which tree
# booted, the kernel's lines about the panel, the cards and the battery (and
# fbdev's fb0, whose first mode-set powers the panel from the DRM bind on),
# the input devices with their names, and U-Boot's times (device_bootstage).
# In the background: nothing waits on it.
device_log() {
	{
		echo "r36s: model $(tr -d '\0' < /proc/device-tree/model 2> /dev/null)"
		echo "r36s: cmdline $(cat /proc/cmdline 2> /dev/null)"
		ls /dev/mmcblk* 2> /dev/null | sed 's/^/r36s: card /'
		dmesg 2> /dev/null | grep -iE 'panel|dsi|st7703|generic-dsi|mmc[0-9]|battery at start|joypad|rk817|frame buffer device' |
			sed 's/^/kernel: /'
		grep -E '^(N|H):' /proc/bus/input/devices 2> /dev/null | sed 's/^/r36s: input /'
		# The charger and the battery, the USB port's role and its PHY's
		# cables: what a report on charging or the OTG port needs
		for f in /sys/class/power_supply/*/uevent; do
			sed "s|^|r36s: $(basename "$(dirname "$f")") |" "$f"
		done 2> /dev/null
		for f in /sys/class/usb_role/*/role /sys/class/extcon/*/state; do
			[ -e "$f" ] && echo "r36s: $f $(tr '\n' ' ' < "$f")"
		done 2> /dev/null
		cat /run/usbrole/state 2> /dev/null | sed 's/^/r36s: usbrole /'
		dmesg 2> /dev/null | grep -iE 'jackswitch' | sed 's/^/kernel: /'
		device_bootstage
	} >> "$LOG" 2>&1 &
	device_jack_follow >> "$LOG" 2>&1 &
}

# The time before the kernel: U-Boot's record of its own stages, which it
# leaves in the device tree it hands Linux (plastron's board/px2/u-boot:
# px2.config's CONFIG_BOOTSTAGE_FDT, the room patches/0003 keeps for it),
# each mark in microseconds on the chip's timer, which already counts when
# U-Boot starts (its board_init_f came at 672 ms on a Pixel 2, 2026-10-01:
# the boot ROM's and Rockchip's loaders' time), start_kernel the last. With
# the kernel's own times (from 0 at start_kernel) and the kernel's lines that
# launch.sh's follow keeps (src/kfollow.h), the log has a start from the
# chip's reset to the home. The R36S has no serial console to say it.
device_bootstage() {
	for kind in mark accum; do
		for d in /proc/device-tree/bootstage/*; do
			[ -f "$d/$kind" ] || continue
			set -- $(od -An -tu1 "$d/$kind" 2> /dev/null)
			[ $# -eq 4 ] || continue
			echo "$((($1 << 24) | ($2 << 16) | ($3 << 8) | $4)) $(tr -d '\0' < "$d/name" 2> /dev/null)"
		done | sort -n | while read -r us name; do
			printf 'r36s: u-boot %s %d.%06d s %s\n' "$kind" $((us / 1000000)) $((us % 1000000)) "$name"
		done
	done
}

# The headphone jack's line as the kernel has it, for the first ten minutes:
# its GPIO (gpio2 PC6, named by simple-card's label) with its level and flags
# from debugfs, its pin's pull from pinctrl (pin 86, gpio2-22), and simple-card's interrupt count
# ("Headphone detection" in /proc/interrupts), each time one changes. test.8
# never saw the switch say "in", even booted with headphones in, and its log
# could not say whether the line moved, which way it reads, or whether its
# interrupt ever came. A plug in and out in those minutes answers all three.
device_jack_follow() {
	grep -q ' /sys/kernel/debug ' /proc/mounts || mount -t debugfs debugfs /sys/kernel/debug 2> /dev/null
	pin=$(grep -h '(gpio2-22)' /sys/kernel/debug/pinctrl/*/pinconf-pins 2> /dev/null | head -n 1)
	[ -n "$pin" ] || pin="none in the pinctrl debugfs"
	echo "r36s: jack pin: $pin"
	last=
	n=0
	while [ $n -lt 600 ]; do
		line=$(grep -h -i -E 'headphone|hp-det' /sys/kernel/debug/gpio 2> /dev/null | tr -s ' ')
		irq=$(grep 'Headphone detection' /proc/interrupts 2> /dev/null | tr -s ' ')
		now="gpio [${line:-none}] irq [${irq:-none}]"
		if [ "$now" != "$last" ]; then
			echo "r36s: jack at $(cut -d' ' -f1 /proc/uptime) s: $now"
			last=$now
		fi
		n=$((n + 1))
		sleep 1
	done
}
