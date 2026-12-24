#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The BatleXP G350's part of ZyperOS's card script: sourced by launch.sh
# (sd/zyperos/launch.sh) before anything else, never run. mk/payload.sh puts
# it beside launch.sh as ZyperOS/device.sh.
#
# Shares the RK3326/Pixel 2 system with G350-specific hardware paths and
# bring-up diagnostics (docs/devices/g350.md). It has no built-in radio; a
# USB Wi-Fi adapter on its top USB-C port is followed as on the Pixel 2 and
# R36S.

export USERDATA_PATH=$SDCARD/.userdata/g350

# What it has of launch.sh's features (launch.sh lists them all):
HAS_PORTS=1        # bash and the rest in its image (plastron's board/zyperos/ports.config)
HAS_PORTMASTER=1   # its files in this payload (ZyperOS/portmaster, src/device/g350_build.c)
HAS_PORTKEYS=1     # portkeys in this payload: its M from its profile, tools/pkdev_g350.c
HAS_PORT_STILL=1   # the loading screen held by plastron's splash, at the panel's own 640x480
HAS_PORT_TURN=0    # its panel is landscape (640x480), not turned
HAS_ZYHOME=1       # MENU+START held: zyhome reads its M from src/device/g350_input.h
HAS_USBDRIVE=1     # plastron's usbdrive with board/g350/usbdrive.h
HAS_OFF_PENDING=1  # its power-off has the Pixel 2's last step (plastron's lastoff)
# Your PICO-8 (ZyperOS/pico8/PICO-8.sh): retrogame_joypad as SDL knows it,
# matching src/device/g350_input.h's G350_SDL_PAD
export ZYPEROS_SDL_PAD="19009b4d4b4800000111000000010000,retrogame_joypad," ZYPEROS_SDL_PAD_CRC=4d9b \
	ZYPEROS_SDL_PAD_DPAD=13 ZYPEROS_SDL_PAD_A=1
# The equalizer over a port's sound, as on the Pixel 2 (the same RK817 dmix)
EQ_SLAVE=mixed
EQ_SLAVE_USB=usb

# The boot partition, read-only: the card's first partition, mmcblk0p1, the
# G350's TF1 boot card being mmcblk0 (plastron's board/g350/dts)
device_boot_mount() {
	mkdir -p /tmp/zyperos-boot &&
		mount -t vfat -o ro,noatime,nosuid,nodev /dev/mmcblk0p1 /tmp/zyperos-boot 2> /dev/null &&
		BOOT_DIR=/tmp/zyperos-boot
}
device_boot_unmount() { umount /tmp/zyperos-boot 2> /dev/null; }

WIFI_DOWN="no adapter, or it did not come up"

# Wi-Fi follows a USB adapter as it comes and goes, as on the Pixel 2 and R36S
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

# Bring-up telemetry for the BatleXP G350: model, cmdline, SD cards, SARADC
# ch0 (hardware revision), DMC rate/governor, panel/joypad/battery/audio
# kernel lines, power supplies, USB role/extcon, and U-Boot bootstage.
# Runs in the background so nothing waits on it.
device_log() {
	{
		echo "g350: model $(tr -d '\0' < /proc/device-tree/model 2> /dev/null)"
		echo "g350: cmdline $(cat /proc/cmdline 2> /dev/null)"
		ls /dev/mmcblk* 2> /dev/null | sed 's/^/g350: card /'
		for f in /sys/bus/iio/devices/iio:device*/in_voltage0_raw; do
			[ -e "$f" ] && echo "g350: saradc0 $(cat "$f" 2> /dev/null)"
		done
		if [ -d /sys/class/devfreq/dmc ]; then
			echo "g350: dmc freq=$(cat /sys/class/devfreq/dmc/cur_freq 2> /dev/null) gov=$(cat /sys/class/devfreq/dmc/governor 2> /dev/null)"
		fi
		dmesg 2> /dev/null | grep -iE 'panel|dsi|st7703|generic-dsi|mmc[0-9]|battery at start|joypad|rk817|rumble|dmc|frame buffer device' |
			sed 's/^/kernel: /'
		grep -E '^(N|H):' /proc/bus/input/devices 2> /dev/null | sed 's/^/g350: input /'
		for f in /sys/class/power_supply/*/uevent; do
			sed "s|^|g350: $(basename "$(dirname "$f")") |" "$f"
		done 2> /dev/null
		for f in /sys/class/usb_role/*/role /sys/class/extcon/*/state; do
			[ -e "$f" ] && echo "g350: $f $(tr '\n' ' ' < "$f")"
		done 2> /dev/null
		cat /run/usbrole/state 2> /dev/null | sed 's/^/g350: usbrole /'
		dmesg 2> /dev/null | grep -iE 'jackswitch' | sed 's/^/kernel: /'
		device_bootstage
	} >> "$LOG" 2>&1 &
	device_jack_follow >> "$LOG" 2>&1 &
}

device_bootstage() {
	for kind in mark accum; do
		for d in /proc/device-tree/bootstage/*; do
			[ -f "$d/$kind" ] || continue
			set -- $(od -An -tu1 "$d/$kind" 2> /dev/null)
			[ $# -eq 4 ] || continue
			echo "$((($1 << 24) | ($2 << 16) | ($3 << 8) | $4)) $(tr -d '\0' < "$d/name" 2> /dev/null)"
		done | sort -n | while read -r us name; do
			printf 'g350: u-boot %s %d.%06d s %s\n' "$kind" $((us / 1000000)) $((us % 1000000)) "$name"
		done
	done
}

# Watch the headphone jack GPIO (gpio2 PC6 = gpio2-22) and interrupt count
# for the first ten minutes so a bring-up card proves jack detection behavior.
device_jack_follow() {
	grep -q ' /sys/kernel/debug ' /proc/mounts || mount -t debugfs debugfs /sys/kernel/debug 2> /dev/null
	pin=$(grep -h '(gpio2-22)' /sys/kernel/debug/pinctrl/*/pinconf-pins 2> /dev/null | head -n 1)
	[ -n "$pin" ] || pin="none in the pinctrl debugfs"
	echo "g350: jack pin: $pin"
	last=
	n=0
	while [ $n -lt 600 ]; do
		line=$(grep -h -i -E 'headphone|hp-det' /sys/kernel/debug/gpio 2> /dev/null | tr -s ' ')
		irq=$(grep 'Headphone detection' /proc/interrupts 2> /dev/null | tr -s ' ')
		now="gpio [${line:-none}] irq [${irq:-none}]"
		if [ "$now" != "$last" ]; then
			echo "g350: jack at $(cut -d' ' -f1 /proc/uptime) s: $now"
			last=$now
		fi
		n=$((n + 1))
		sleep 1
	done
}
