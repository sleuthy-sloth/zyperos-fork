#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A USB adapter's Wi-Fi at a start (launch.sh's wifi_adapter_on, with its
# boot_env, lifted out of the script, and wifi_follow of each handheld that
# has it): on when it was left on; left off, once, at the start after one that
# was reset as the adapter came up (crashlog's summary, wifi=usb), and on
# again when the adapter is pulled and put back; the setting never changed.
set -u
T=$(mktemp -d "${TMPDIR:-/tmp}/wifi-held-check.XXXXXX")
trap 'rm -rf "$T"' EXIT
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

for f in boot_env wifi_adapter_on; do
	sed -n "/^$f() {/,/^}/p" sd/zyperos/launch.sh >> "$T/funcs.sh"
done
grep -q '^wifi_adapter_on() {' "$T/funcs.sh" || { echo "wifi-held-check: no wifi_adapter_on in launch.sh"; exit 1; }
BOOT_ENV=$T/boot.env
LASTBOOT=$T/lastboot
WIFI_HELD=$T/held
LOG=$T/log
. "$T/funcs.sh"
wifi_on() { echo on >> "$T/turned"; }

start() {   # WIFI's setting, the summary's lines
	rm -f "$T/turned" "$WIFI_HELD" "$LASTBOOT" "$LOG"
	printf "WIFI='%s'\nBLUETOOTH='0'\n" "$1" > "$BOOT_ENV"
	cp "$BOOT_ENV" "$T/before"
	[ -n "$2" ] && printf "$2" > "$LASTBOOT"
	wifi_adapter_on
}
turned() { grep -c . "$T/turned" 2> /dev/null || true; }

start 1 ""
[ "$(turned)" = 1 ] && [ ! -e "$WIFI_HELD" ] && ok "left on, a clean start: on" || bad "left on, a clean start: turned on $(turned) times"
start 0 ""
[ -z "$(turned)" ] && ok "left off: off" || bad "left off, and turned on"
start 1 "reason=W\nstage=H\nkernel_time=900\ntime=2026-12-23 21:41:19\n"
[ "$(turned)" = 1 ] && ok "after a reset with nothing of the adapter's: on" || bad "after another reset: turned on $(turned) times"
start 1 "reason=W\nstage=H\nkernel_time=4.92\nwifi=usb\ntime=2026-12-23 21:41:19\n"
[ -z "$(turned)" ] && [ -e "$WIFI_HELD" ] && grep -q '^wifi: left off this start' "$LOG" &&
	ok "after a reset as the adapter came up: left off, and the log says why" ||
	bad "after a reset as the adapter came up: turned on $(turned) times, the log '$(cat "$LOG" 2> /dev/null)'"
cmp -s "$BOOT_ENV" "$T/before" && ok "the setting as it was" || bad "the setting changed"
wifi_adapter_on
[ "$(turned)" = 1 ] && ok "the adapter pulled and put back that start: on" || bad "put back: turned on $(turned) times"
start 0 "reason=W\nstage=H\nwifi=usb\n"
[ -z "$(turned)" ] && [ ! -e "$WIFI_HELD" ] && ok "left off, after such a reset: off, nothing held" || bad "left off, after such a reset: held or on"

for d in sd/*/device.sh; do
	grep -q '^wifi_follow() {' "$d" || continue
	sed -n '/^wifi_follow() {/,/^}/p' "$d" > "$T/follow"
	if grep -q 'wifi_adapter_on &' "$T/follow" && ! grep -q 'wifi_on &' "$T/follow"; then
		ok "$d follows the adapter through it"
	else
		bad "$d: wifi_follow turns Wi-Fi on some other way"
	fi
done

[ "$fails" = 0 ] && echo "ok: a USB adapter's Wi-Fi is left off once after a reset as it came up" && exit 0
exit 1
