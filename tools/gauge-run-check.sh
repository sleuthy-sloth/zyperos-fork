#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# plastron's gauge (package/gauge) run as the R36S runs it, against stand-in
# files: its board file is the R36S's own (board/r36s's etc/default/gauge)
# with each path moved under this run's folder, its light a plain file for
# red:status's brightness, beside a stand-in of the LED's device-tree node
# (device/of_node/led-1), its battery, charger and setting plain files too.
# What it writes to the light is what the kernel's gpio-leds puts on the
# line: "1" high, red, "0" low, green, on gpio2 PB5 active high in ZyperOS's
# R36S tree (make check-r36s-board), as the stock scripts write gpio 77
# ("Change LED to Red.sh" 1, "Change LED to Green.sh" 0).
#
# Per board, by the light's node: the R36S's tree names its two colours
# (led-high-color red, led-low-color green), so the setting's "one=red"
# (LED Lights' Color) makes it red at rest, from the start, and each part
# the other colour; the clone trees' one red LED names none, so it stays
# dark at rest whatever the card says. Linux only: signalfd, netlink.
#
# sh tools/gauge-run-check.sh GAUGE_SRC BOARD_FILE
set -u
if [ "$(uname -s)" != Linux ]; then
	echo "skipped: the gauge builds on Linux (check-linux, CI)"
	exit 0
fi
SRC=${1:-plastron/buildroot/package/gauge/src}
BOARD=${2:-plastron/buildroot/board/r36s/rootfs-overlay/etc/default/gauge}
T=$(mktemp -d "${TMPDIR:-/tmp}/gauge-run.XXXXXX")
pid=
trap '[ -n "$pid" ] && kill -9 $pid 2> /dev/null; rm -rf "$T"' EXIT
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -DGAUGE_CHECK -o "$T/gauge" "$SRC/gauge.c" "$SRC/lights.c" || exit 1
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

R=$T/root   # GAUGE_ROOT: its board file, FIFO, test file and kernel log
L=$T/sys/class/leds/red:status
B=$T/sys/class/leds/blue:status   # there on the R36 Ultra alone
mkdir -p "$R/etc/default" "$R/run" "$R/tmp" "$R/dev" "$L/device/of_node/led-0" "$L/device/of_node/led-1" \
	"$T/sys/dc" "$T/sys/battery" "$T/card"
# The R36S's board file, its paths moved here; BATTERY and STATUS (the
# Pixel 2's paths, which it keeps) too, after it, so nothing is the
# computer's
sed -e "s|/sys/class/leds/red:status/brightness|$L/brightness|" \
	-e "s|/sys/class/leds/blue:status/brightness|$B/brightness|" \
	-e "s|/sys/class/power_supply/dc-charger/online|$T/sys/dc/online|" \
	-e "s|/mnt/SDCARD/.userdata/r36s/side-lights|$T/card/side-lights|" "$BOARD" > "$R/etc/default/gauge"
printf 'BATTERY=%s\nSTATUS=%s\n' "$T/sys/battery/capacity" "$T/sys/battery/status" >> "$R/etc/default/gauge"
grep -q "^ONE_LIGHT=$L/brightness\$" "$R/etc/default/gauge" && grep -q "^MODE=$T/card/side-lights\$" "$R/etc/default/gauge" &&
	grep -q "^CHARGER=$T/sys/dc/online\$" "$R/etc/default/gauge" &&
	ok "the R36S's board file: its light, setting and charger, moved here" ||
	bad "board/r36s's etc/default/gauge does not name the light, setting and charger this check moves"
grep -v '^#' "$R/etc/default/gauge" | grep -q '=/sys\|=/mnt' && bad "a path in the board file is still the computer's"

# The tree's node as the kernel shows it: strings end in a NUL, a list's
# each. led-0, the blue heartbeat ROCKNIX's tree keeps, names nothing. As
# built, the R36S tree names green or blue low; a board's zy_light= overlay
# names one
tree() { printf '%s\0' "$2" > "$L/device/of_node/led-1/$1"; }
two() { tree led-high-color red; printf 'green\0blue\0' > "$L/device/of_node/led-1/led-low-color"; }
none() { rm -f "$L/device/of_node/led-1/led-high-color" "$L/device/of_node/led-1/led-low-color"; }
battery() { echo "$1" > "$T/sys/battery/capacity"; echo "$2" > "$T/sys/dc/online"; echo "$3" > "$T/sys/battery/status"; }
setting() { echo "$1" > "$T/card/side-lights"; }
light() { cat "$L/brightness"; }
# The light becomes $1 (each write is one byte at its start): up to 2 s
becomes() { i=0; while [ $i -lt 40 ] && [ "$(light)" != "$1" ]; do sleep 0.05; i=$((i + 1)); done; [ "$(light)" = "$1" ]; }
start() { printf x > "$L/brightness"; GAUGE_ROOT=$R "$T/gauge" & pid=$!; }
hup() { kill -HUP $pid; }
stop() { kill -TERM $pid; i=0; while [ $i -lt 40 ] && kill -0 $pid 2> /dev/null; do sleep 0.05; i=$((i + 1)); done
	kill -0 $pid 2> /dev/null && bad "it did not end at TERM"; wait $pid 2> /dev/null; pid=; }
# The launcher's line for a new card, and with Color on Red (src/sidelights.c)
NEW="auto level done cheer -battery"

echo "the R36S's tree: red, and green or blue"
two; : > "$R/dev/kmsg"
battery 60 0 Discharging; rm -f "$T/card/side-lights"
start
becomes 0 && ok "no setting on the card: green, the line low" || bad "no setting: the light is \"$(light)\", not 0"
grep -q 'gauge: showing the battery' "$R/dev/kmsg" && ok "said in the kernel's log" || bad "nothing said: $(cat "$R/dev/kmsg")"
setting "$NEW one=red"; hup
becomes 1 && ok "Color on Red (one=red), then SIGHUP: red, the line high" || bad "one=red: \"$(light)\", not 1"
battery 40 1 Charging; hup
becomes 0 && ok "red at rest, on the charger: green while it charges" || bad "charging: \"$(light)\", not 0"
battery 100 1 Full; hup
becomes 1 && ok "full: red again" || bad "full: \"$(light)\", not 1"
battery 60 0 Discharging; setting "$NEW"; hup
becomes 0 && ok "Color back on Green: green" || bad "back to green: \"$(light)\", not 0"
stop
[ "$(light)" = 0 ] && ok "green at rest, stopped: it leaves green" || bad "stopped green: \"$(light)\""
setting "$NEW one=red"
start
becomes 1 && ok "the card says Red at the start: red from the gauge's start" || bad "start on red: \"$(light)\", not 1"
# A part, from the launcher's FIFO: files moving, each run of the wave
# 400 ms in the other colour (its filling half), held 1.5 s past the line
echo "move 5000000 0" > "$R/run/gauge"
becomes 0 && ok "a part on a red rest (files moving): in green" || bad "files moving on red: never green"
echo "move 0 0" > "$R/run/gauge"
becomes 1 && ok "and back to red when they stop" || bad "after the wave: \"$(light)\", not 1"
stop
[ "$(light)" = 1 ] && ok "red at rest, stopped (a shutdown's TERM): it leaves red" || bad "stopped red: \"$(light)\", not 1"

echo "the R36S's tree with a board's colour (zy_light=blue)"
tree led-low-color blue; setting "$NEW one=red"
start
becomes 1 && ok "the card says Red: red from the start" || bad "zy_light=blue, red: \"$(light)\", not 1"
stop

echo "a clone's tree: one red LED, no colours named"
none; setting "$NEW one=red"
start
becomes 0 && ok "a card that says Red: dark at rest all the same, the line low" || bad "clone: \"$(light)\", not 0"
battery 40 1 Charging; hup
becomes 1 && ok "the charging lights it, as before" || bad "clone charging: \"$(light)\", not 1"
battery 60 0 Discharging; hup
becomes 0 && ok "and dark again" || bad "clone after: \"$(light)\", not 0"
stop
[ "$(light)" = 0 ] && ok "stopped: dark" || bad "clone stopped: \"$(light)\""

echo "the R36 Ultra's tree: red and blue, each an LED of its own"
mkdir -p "$B"; printf x > "$B/brightness"
tree led-high-color red; tree led-low-color blue; setting "$NEW"
blue() { i=0; while [ $i -lt 40 ] && [ "$(cat "$B/brightness")" != "$1" ]; do sleep 0.05; i=$((i + 1)); done; [ "$(cat "$B/brightness")" = "$1" ]; }
start
becomes 0 && blue 1 && ok "at rest: the blue lit, the red dark" || bad "at rest: red \"$(light)\", blue \"$(cat "$B/brightness")\""
battery 40 1 Charging; hup
becomes 1 && blue 0 && ok "it charges: the red lit, the blue dark" || bad "charging: red \"$(light)\", blue \"$(cat "$B/brightness")\""
battery 60 0 Discharging; setting "$NEW one=red"; hup
becomes 1 && blue 0 && ok "Color on Red: the red lit at rest" || bad "one=red: red \"$(light)\", blue \"$(cat "$B/brightness")\""
stop
setting "$NEW"; start; becomes 0; stop
[ "$(light)" = 0 ] && blue 1 && ok "stopped: the blue stays" || bad "stopped: red \"$(light)\", blue \"$(cat "$B/brightness")\""
none; rm -r "$B"

echo "a tree that names one colour only"
tree led-high-color red; setting "$NEW one=red"
start
becomes 0 && ok "not two colours: dark at rest" || bad "one colour named: \"$(light)\", not 0"
stop

if [ $fails -gt 0 ]; then
	echo "gauge-run-check: $fails failed"
	exit 1
fi
echo "gauge-run-check: ok"
