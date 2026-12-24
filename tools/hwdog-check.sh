#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# plastron's hwdog (package/hwdog), against a plain file for /dev/watchdog
# and one for the kernel's log: from init's first line it is in the
# background at once, armed, and at a shutdown's TERM it stops the watchdog
# (the magic close, a "V") and says so; with no device it says so and ends;
# zytest=hang holds init and never opens the device; zytest=stall arms it and
# never pets it. And the launcher's heartbeat (ZyperOS's src/wdog.h), with
# short times: one that changes is left alone, as is none, or one that goes
# away (the launcher ended on purpose); one that stands still gets sysrq w,
# said, and no more petting, which a TERM no longer undoes. And its note
# across a reset (-n, the A133's RTC registers, here a plain file): the
# session before's said first at a -b start, then this one's kept at each of
# its three moments. And POWER held (-p): the card written, read-only and
# off past the time, nothing for a shorter press, one whose release another
# program took among it. The ioctls fail on a plain file, so the petting itself
# is the device's to show (docs/building.md). Linux only: linux/watchdog.h.
set -u
if [ "$(uname -s)" != Linux ]; then
	echo "skipped: hwdog builds on Linux (check-linux, CI)"
	exit 0
fi
T=$(mktemp -d "${TMPDIR:-/tmp}/hwdog-check.XXXXXX")
pids=
trap 'for p in $pids; do kill -9 $p 2> /dev/null; done; rm -rf "$T"' EXIT
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -DHWDOG_CHECK -o "$T/hwdog" \
	plastron/buildroot/package/hwdog/src/hwdog.c || exit 1
# Never the computer's own heartbeat or sysrq, in any case below
export HWDOG_BEAT="$T/no-beat" HWDOG_SYSRQ="$T/sysrq"
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
said() { grep -q "$1" "$T/kmsg" 2> /dev/null; }
# The daemon's pid, by the files it was given (its parent has gone): one
# grep over every process's environment, which says nothing of one that
# ended or is not ours while it reads
daemon() {
	grep -lzx "HWDOG_DEVICE=$T/$1" /proc/[0-9]*/environ 2> /dev/null | sed 's|^/proc/\([0-9]*\)/environ$|\1|'
}
wait_for() { i=0; while [ $i -lt 40 ] && ! said "$1"; do sleep 0.05; i=$((i + 1)); done; said "$1"; }

echo "from init's first line, with a device"
: > "$T/dev"; : > "$T/kmsg"
t0=$(date +%s)
HWDOG_DEVICE=$T/dev HWDOG_KMSG=$T/kmsg "$T/hwdog" -b
rc=$?
[ $rc = 0 ] && [ $(( $(date +%s) - t0 )) -le 1 ] && ok "init goes on at once" || bad "init waited, or $rc"
wait_for "hwdog: $T/dev armed" && ok "armed, said in the kernel's log" || bad "not armed: $(cat "$T/kmsg")"
p=$(daemon dev)
pids="$pids $p"
[ -n "$p" ] && ok "in the background ($p)" || bad "no daemon left"
[ -n "$p" ] && kill -TERM $p
wait_for "hwdog: stopped at the shutdown" && ok "a shutdown's TERM: stopped, said" || bad "no stop said"
[ "$(cat "$T/dev")" = V ] && ok "the magic close: a V" || bad "the device got \"$(cat "$T/dev")\", not V"
sleep 0.1
[ -n "$p" ] && [ ! -d /proc/$p ] && ok "and it ended" || bad "it is still there"

echo "no device"
: > "$T/kmsg"
HWDOG_DEVICE=$T/none HWDOG_KMSG=$T/kmsg "$T/hwdog" -b
wait_for "hwdog: no $T/none" && ok "said, nothing to pet" || bad "nothing said: $(cat "$T/kmsg")"
sleep 0.1
[ -z "$(daemon none)" ] && ok "and nothing left running" || bad "a daemon left with no device"

echo "zytest=hang: init held, the device never opened"
: > "$T/dev2"; : > "$T/kmsg"
zytest=hang HWDOG_DEVICE=$T/dev2 HWDOG_KMSG=$T/kmsg "$T/hwdog" -b &
h=$!
pids="$pids $h"
sleep 0.5
[ -d /proc/$h ] && ok "init still held after 0.5 s" || bad "init went on"
said "zytest=hang: init held here" && ok "said" || bad "not said"
[ ! -s "$T/dev2" ] && ! said "armed" && ok "the device never opened" || bad "the device was used"
kill -9 $h 2> /dev/null

echo "zytest=stall: armed, never petted"
: > "$T/dev3"; : > "$T/kmsg"
zytest=stall HWDOG_DEVICE=$T/dev3 HWDOG_KMSG=$T/kmsg "$T/hwdog" -b
wait_for "zytest=stall: never petted" && said "armed" && ok "armed and said never petted" ||
	bad "not said: $(cat "$T/kmsg")"
pids="$pids $(daemon dev3)"

# Up to $2 tenths of a second for $1 in the kernel's log
wait_long() { i=0; while [ $i -lt "$2" ] && ! said "$1"; do sleep 0.1; i=$((i + 1)); done; said "$1"; }
beat() { printf '%010d\n' "$1" > "$T/beat"; }
# The launcher, beating every half second in the background from before
# hwdog arms until the case stops it (unbeat): so what the check does
# meanwhile (daemon's walk of /proc, a few seconds on a busy computer) is
# never a heartbeat standing still
beater() { b=1; while :; do beat $b; sleep 0.5; b=$((b + 1)); done; }
unbeat() { kill "$bp" 2> /dev/null; wait "$bp" 2> /dev/null; }
STUCK="the launcher's heartbeat has not changed for 3 s"

echo "the launcher's heartbeat (petted every 1 s, 3 s unchanged is stuck)"
: > "$T/dev4"; : > "$T/kmsg"; : > "$T/sysrq"; beat 0
beater & bp=$!; pids="$pids $bp"
HWDOG_DEVICE=$T/dev4 HWDOG_KMSG=$T/kmsg HWDOG_BEAT=$T/beat HWDOG_PET_S=1 HWDOG_BEAT_S=3 "$T/hwdog" -b
wait_for "hwdog: $T/dev4 armed" || bad "not armed: $(cat "$T/kmsg")"
p=$(daemon dev4)
pids="$pids $p"
sleep 5
unbeat
wait_for "watching the launcher's heartbeat, $T/beat" && ok "watching it, said once" || bad "not said"
! said "$STUCK" && [ ! -s "$T/sysrq" ] && ok "a heartbeat that changes for 5 s: petted on" ||
	bad "a heartbeat that changes taken for a stuck launcher"
wait_long "$STUCK" 70 && ok "one that stands still: said" || bad "one that stands still, nothing said: $(cat "$T/kmsg")"
[ "$(cat "$T/sysrq")" = w ] && ok "the blocked tasks asked for (sysrq w)" || bad "sysrq got \"$(cat "$T/sysrq")\", not w"
said "no longer petted" && ok "no more petting, said" || bad "the petting's end not said"
[ -n "$p" ] && kill -TERM $p
sleep 0.5
[ -n "$p" ] && [ -d /proc/$p ] && [ ! -s "$T/dev4" ] && ! said "stopped at the shutdown" &&
	ok "a TERM after it: still there, no magic close" || bad "a TERM after it stopped the watchdog"
[ -n "$p" ] && kill -9 $p 2> /dev/null

echo "the launcher ended on purpose: its heartbeat gone"
: > "$T/dev5"; : > "$T/kmsg"; : > "$T/sysrq"; beat 0
beater & bp=$!; pids="$pids $bp"
HWDOG_DEVICE=$T/dev5 HWDOG_KMSG=$T/kmsg HWDOG_BEAT=$T/beat HWDOG_PET_S=1 HWDOG_BEAT_S=3 "$T/hwdog" -b
wait_for "hwdog: $T/dev5 armed" || bad "not armed: $(cat "$T/kmsg")"
p=$(daemon dev5)
pids="$pids $p"
sleep 2
unbeat
rm -f "$T/beat"
sleep 5
! said "$STUCK" && [ ! -s "$T/sysrq" ] && ok "no file for 5 s: petted on" || bad "no file taken for a stuck launcher"
beat 1
sleep 2
beat 2
sleep 2
! said "$STUCK" && ok "a new launcher's file: its count starts afresh" || bad "a new file judged by the old one's time"
rm -f "$T/beat"
[ -n "$p" ] && kill -TERM $p
wait_for "hwdog: stopped at the shutdown" && [ "$(cat "$T/dev5")" = V ] && ok "then a shutdown's TERM: the magic close" ||
	bad "no magic close after the heartbeat went"

echo "no heartbeat at all (a launcher from before it, a port)"
: > "$T/dev6"; : > "$T/kmsg"; : > "$T/sysrq"
HWDOG_DEVICE=$T/dev6 HWDOG_KMSG=$T/kmsg HWDOG_BEAT=$T/none HWDOG_PET_S=1 HWDOG_BEAT_S=3 "$T/hwdog" -b
wait_for "hwdog: $T/dev6 armed" || bad "not armed: $(cat "$T/kmsg")"
p=$(daemon dev6)
pids="$pids $p"
sleep 5
! said "$STUCK" && ! said "watching" && [ ! -s "$T/sysrq" ] && ok "5 s with none: petted on, nothing said" ||
	bad "no heartbeat taken for a stuck launcher"
[ -n "$p" ] && kill -TERM $p
wait_for "hwdog: stopped at the shutdown" && ok "and stopped at a shutdown" || bad "not stopped"

# The note across a reset (-n FILE:OFFSET): a 32-byte file stands for the
# A133's RTC registers (/sys/bus/nvmem/devices/sunxi-rtc-gpdata0/nvmem), the
# note in word 7, bytes 28 to 31, the other words never touched
NOTE=$T/note
note_set() { printf '%s' "$1" | dd of="$NOTE" bs=1 seek=28 count=4 conv=notrunc 2> /dev/null; }
note_get() { dd if="$NOTE" bs=1 skip=28 count=4 2> /dev/null; }
others() { dd if="$NOTE" bs=1 count=28 2> /dev/null | od -An -tx1 | tr -d ' \n'; }
printf '0123456789abcdefghijklmnopqr0000' > "$NOTE"
OTHERS=$(others)
BEFORE="hwdog: the session before ended"

echo "the note across a reset: the session before's said at the start, then this one's kept"
: > "$T/dev7"; : > "$T/kmsg"; note_set hwdS
HWDOG_DEVICE=$T/dev7 HWDOG_KMSG=$T/kmsg "$T/hwdog" -b -n "$NOTE:28"
wait_for "hwdog: $T/dev7 armed" || bad "not armed: $(cat "$T/kmsg")"
p=$(daemon dev7)
pids="$pids $p"
said "$BEFORE with a shutdown (the note in $NOTE)" && ok "a shutdown's note (hwdS): said as a shutdown" ||
	bad "a shutdown's note not said: $(cat "$T/kmsg")"
grep -n "$BEFORE" "$T/kmsg" | grep -q '^1:' && ok "said first, before the arming" ||
	bad "the session before not said first: $(cat "$T/kmsg")"
[ "$(note_get)" = hwdA ] && ok "armed: the note is hwdA" || bad "armed, the note is \"$(note_get)\", not hwdA"
said "armed: 0 s, petted every 10 s" && ok "a device that says no timeout: petted every 10 s" ||
	bad "no timeout from the device, not petted every 10 s: $(grep armed "$T/kmsg")"
[ -n "$p" ] && kill -TERM $p
wait_for "hwdog: stopped at the shutdown" && [ "$(note_get)" = hwdS ] && ok "a shutdown's TERM: the note is hwdS" ||
	bad "after a shutdown's TERM the note is \"$(note_get)\", not hwdS"
[ "$(others)" = "$OTHERS" ] && ok "the other words untouched" || bad "the other words changed: $(others)"

echo "the note: a reset while petted (hwdA left), then a stuck launcher's (hwdL)"
: > "$T/dev8"; : > "$T/kmsg"; : > "$T/sysrq"; note_set hwdA; beat 0
HWDOG_DEVICE=$T/dev8 HWDOG_KMSG=$T/kmsg HWDOG_BEAT=$T/beat HWDOG_PET_S=1 HWDOG_BEAT_S=3 "$T/hwdog" -b -n "$NOTE:28"
wait_for "hwdog: $T/dev8 armed" || bad "not armed: $(cat "$T/kmsg")"
p=$(daemon dev8)
pids="$pids $p"
said "$BEFORE with no shutdown while the watchdog was petted" && ok "hwdA left: said as no shutdown while petted" ||
	bad "hwdA left, not said: $(cat "$T/kmsg")"
wait_long "$STUCK" 70 && [ "$(note_get)" = hwdL ] && ok "a heartbeat that stands still: the note is hwdL" ||
	bad "a stuck launcher, the note is \"$(note_get)\", not hwdL"
[ -n "$p" ] && kill -TERM $p
sleep 0.5
[ "$(note_get)" = hwdL ] && ok "a TERM after it: still hwdL" || bad "a TERM after it wrote \"$(note_get)\" over hwdL"
[ -n "$p" ] && kill -9 $p 2> /dev/null
: > "$T/dev9"; : > "$T/kmsg"
HWDOG_DEVICE=$T/dev9 HWDOG_KMSG=$T/kmsg "$T/hwdog" -b -n "$NOTE:28"
wait_for "hwdog: $T/dev9 armed" || bad "not armed: $(cat "$T/kmsg")"
p=$(daemon dev9)
pids="$pids $p"
said "$BEFORE in the watchdog's reset: the launcher's heartbeat had stood still" &&
	ok "the start after: said as the watchdog's reset of a stuck launcher" || bad "hwdL not said: $(cat "$T/kmsg")"
[ -n "$p" ] && kill -9 $p 2> /dev/null
[ "$(others)" = "$OTHERS" ] && ok "the other words untouched" || bad "the other words changed: $(others)"

echo "the note: none yet, none to read, and the respawn line's copy"
: > "$T/dev10"; : > "$T/kmsg"; note_set '0000'
HWDOG_DEVICE=$T/dev10 HWDOG_KMSG=$T/kmsg "$T/hwdog" -b -n "$NOTE:28"
wait_for "hwdog: $T/dev10 armed" || bad "not armed: $(cat "$T/kmsg")"
pids="$pids $(daemon dev10)"
said "no note from the session before in $NOTE:28 (30303030)" && ok "no note yet: said, with its bytes" ||
	bad "no note yet, not said: $(cat "$T/kmsg")"
: > "$T/dev11"; : > "$T/kmsg"
HWDOG_DEVICE=$T/dev11 HWDOG_KMSG=$T/kmsg "$T/hwdog" -b -n "$T/no-note:28"
wait_for "hwdog: $T/dev11 armed" && said "no note across a reset: $T/no-note" &&
	ok "no note's file: said, and armed all the same" || bad "no note's file: $(cat "$T/kmsg")"
pids="$pids $(daemon dev11)"
: > "$T/dev12"; : > "$T/kmsg"; note_set hwdS
HWDOG_DEVICE=$T/dev12 HWDOG_KMSG=$T/kmsg "$T/hwdog" -n "$NOTE:28" &
h=$!
pids="$pids $h"
wait_for "hwdog: $T/dev12 armed" && ! said "$BEFORE" && [ "$(note_get)" = hwdA ] &&
	ok "the respawn line's copy: says nothing of the session before, and writes hwdA once armed" ||
	bad "the respawn line's copy: $(cat "$T/kmsg"), the note \"$(note_get)\""
kill -9 $h 2> /dev/null

# POWER held (-p): the power key's events from a FIFO (a struct input_event
# each, EV_KEY KEY_POWER), the mounts from a file that says read-only, and
# sysrq's file: held past the time, "u" (read-only) then "o" (off, the
# check's stand-in for the reboot), said, the note hwdP and the start after
# says so; let go before it, nothing; no key, said
key() {
	python3 -c 'import struct,sys; sys.stdout.buffer.write(struct.pack("<qqHHi", 0, 0, 1, 116, int(sys.argv[1])))' "$1" \
		> "$T/key"
}
echo "POWER held past -p: the card written, read-only, then off"
# The key's events, and its state as the kernel tells it (EVIOCGKEY) whoever
# holds the device
mkfifo "$T/key"; echo 0 > "$T/state"
sleep 600 > "$T/key" &
holder=$!
pids="$pids $holder"
printf '/dev/root / squashfs ro,relatime 0 0\n/dev/mmcblk0p3 /mnt/SDCARD exfat ro,relatime 0 0\nproc /proc proc rw 0 0\n' > "$T/mounts"
: > "$T/dev13"; : > "$T/kmsg"; : > "$T/sysrq"; note_set hwdA
HWDOG_DEVICE=$T/dev13 HWDOG_KMSG=$T/kmsg HWDOG_INPUT=$T/key HWDOG_KEYSTATE=$T/state HWDOG_MOUNTS=$T/mounts HWDOG_PET_S=1 \
	"$T/hwdog" -b -n "$NOTE:28" -p 400
wait_for "hwdog: POWER held 0 s: the card made safe" || bad "the hold not watched: $(cat "$T/kmsg")"
p=$(daemon dev13)
pids="$pids $p"
echo 1 > "$T/state"; key 1; sleep 0.1; echo 0 > "$T/state"; key 0; sleep 0.8
[ ! -s "$T/sysrq" ] && ok "a press let go before the time: nothing" || bad "a short press wrote \"$(cat "$T/sysrq")\""
# The launcher takes the key's events for itself over a stopped port
# (src/device/brick.c, plat_input_alone) between the press and the release
echo 1 > "$T/state"; key 1; sleep 0.1; echo 0 > "$T/state"; sleep 1
[ ! -s "$T/sysrq" ] && ok "a press whose release went to another program: nothing" ||
	bad "a release not seen wrote \"$(cat "$T/sysrq")\""
echo 1 > "$T/state"; key 1
wait_for "hwdog: POWER held 0 s: everything written to the card" && ok "held past it: said in the kernel's log" ||
	bad "held past it, nothing said: $(cat "$T/kmsg")"
# sync() first, which on a busy computer takes its time
i=0; while [ $i -lt 200 ] && [ "$(cat "$T/sysrq")" != uo ]; do sleep 0.05; i=$((i + 1)); done
[ "$(cat "$T/sysrq")" = uo ] && ok "sysrq u, then o: read-only, then off" || bad "sysrq got \"$(cat "$T/sysrq")\", not uo"
[ "$(note_get)" = hwdP ] && ok "the note is hwdP" || bad "the note is \"$(note_get)\", not hwdP"
[ -n "$p" ] && kill -9 $p 2> /dev/null
: > "$T/dev14"; : > "$T/kmsg"
HWDOG_DEVICE=$T/dev14 HWDOG_KMSG=$T/kmsg "$T/hwdog" -b -n "$NOTE:28"
wait_for "hwdog: $T/dev14 armed" || bad "not armed: $(cat "$T/kmsg")"
pids="$pids $(daemon dev14)"
said "$BEFORE with POWER held: the card written and made read-only" &&
	ok "the start after: said as POWER held, the card made safe" || bad "hwdP not said: $(cat "$T/kmsg")"
: > "$T/dev15"; : > "$T/kmsg"
HWDOG_DEVICE=$T/dev15 HWDOG_KMSG=$T/kmsg HWDOG_INPUT=$T/late HWDOG_PET_S=1 "$T/hwdog" -b -p 400
wait_for "hwdog: no power key yet" && ok "no power key: said, and armed all the same" ||
	bad "no power key: $(cat "$T/kmsg")"
pids="$pids $(daemon dev15)"
mkfifo "$T/late"
wait_for "hwdog: POWER held 0 s: the card made safe" && ok "a power key that comes later: found at a pet" ||
	bad "a later power key not found: $(cat "$T/kmsg")"
kill $holder 2> /dev/null

[ "$fails" = 0 ] && echo "ok: hwdog arms the watchdog at once, stops it at a shutdown, its two tests, the launcher's heartbeat, its note across a reset, and POWER held" && exit 0
exit 1
