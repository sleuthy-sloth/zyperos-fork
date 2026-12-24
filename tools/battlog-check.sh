#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# plastron's battery log (package/zyperos/zyperos-battlog) on a stand-in
# board: the power-off's line with the level, the voltage, the status, the
# cable, whether it came from a game (the launcher's .playing with its "off"
# line) and the power chip's registers; the start's lines at their times and
# a line at a jump of the level and at a change of the charger's status; a
# line as a game starts and as it ends, with its system's tag and the time it
# ran, never its name, and none for the record a power-off leaves; the log
# kept to its last lines; nothing at all on a board with no settings
# file. And the register file's one danger: only two hex digits from the
# board's lists ever reach its reader (from 0x100 on, the AXP2202's file
# writes the chip), every other word said "refused" and given to nothing,
# the Brick's own lists two digits each. And the order on the Brick: the
# start's line after crashlog's, the power-off's in zyperos.init's stop
# before anything there touches the card, and that stop before the card's
# unmount in the shutdown. Runs with the computer's sh; the device's is
# busybox 1.37's ash.
set -u
BATTLOG=${BATTLOG:-plastron/buildroot/package/zyperos/zyperos-battlog}
CONF=plastron/buildroot/board/brick/rootfs-overlay/etc/default/battlog
INITTAB=plastron/buildroot/board/brick/rootfs-overlay/etc/inittab
INIT=plastron/buildroot/package/zyperos/zyperos.init
T=$(mktemp -d "${TMPDIR:-/tmp}/battlog-check.XXXXXX")
WATCH=
trap '[ -n "$WATCH" ] && kill $WATCH 2> /dev/null; rm -rf "$T"' EXIT
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# The stand-in board: the battery's and the cable's files, the system's
# version, the uptime, and a reader for the chip's file that writes down
# each register it is given and answers with its own number
mkdir -p "$T/sys"
echo 78 > "$T/sys/capacity"
echo 3912000 > "$T/sys/voltage"
echo Discharging > "$T/sys/status"
echo 0 > "$T/sys/online"
echo "version 1.1.3" > "$T/system"
echo "100.50 80.00" > "$T/uptime"
cat > "$T/pmic" << 'EOF'
#!/bin/sh
echo "$1" >> "$PMIC_ASKED"
echo "0x$1"
EOF
chmod +x "$T/pmic"
# The card's mount, as mountpoint says it: up while $T/card-up is there
printf '#!/bin/sh\n[ -e "%s/card-up" ]\n' "$T" > "$T/mountpoint"
chmod +x "$T/mountpoint"
touch "$T/card-up"
# A lock someone else holds, as flock says it: -n refused, waiting given
printf '#!/bin/sh\n[ "$1" = -n ] && exit 1\nexit 0\n' > "$T/flock-held"
chmod +x "$T/flock-held"
conf() {
	cat > "$T/conf" << EOF
LOG=$T/logs/battery.log
CARD=$T/card
CAPACITY=$T/sys/capacity
VOLTAGE=$T/sys/voltage
STATUS=$T/sys/status
CABLE=$T/sys/online
PMIC_REG=$T/axp_reg
REGS_START="$1"
REGS_OFF="$2"
EOF
}
run() {
	BATTLOG_CONF=$T/conf FLOCK=${FLOCK_T:-true} MOUNTPOINT=$T/mountpoint LOCK=$T/lock PMIC_READ=$T/pmic \
		PMIC_ASKED=$T/asked UPTIME=$T/uptime PLAYING=$T/playing SYSTEM=$T/system STARTS=${STARTS_T:-1 2} \
		EVERY=1 JUMP=3 KEEP_LINES=${KEEP_LINES:-600} GAME_EVERY=0.1 sh "$BATTLOG" "$@"
}
# The same, the script in place of this subshell, so its pid is $! here
run_exec() {
	exec env BATTLOG_CONF=$T/conf FLOCK=true MOUNTPOINT=$T/mountpoint LOCK=$T/lock PMIC_READ=$T/pmic \
		PMIC_ASKED=$T/asked UPTIME=$T/uptime PLAYING=$T/playing SYSTEM=$T/system STARTS="${STARTS_T:-1 2}" \
		EVERY=1 JUMP=3 KEEP_LINES=${KEEP_LINES:-600} GAME_EVERY=0.1 sh "$BATTLOG" "$@"
}
last() { tail -n 1 "$T/logs/battery.log" 2> /dev/null; }
asked() { tr '\n' ' ' < "$T/asked" 2> /dev/null | sed 's/ $//'; }

# The power-off's line, not from a game
conf "20 21 a4 a2 0b 19 e3 e7" "a4 a2 0b 19 e3 e7"
rm -f "$T/asked" "$T/playing"
run off
l=$(last)
case $l in
*" up 100 off capacity=78 voltage=3912000 status=Discharging cable=0 game=no version=1.1.3 a4=0xa4 a2=0xa2 0b=0x0b 19=0x19 e3=0xe3 e7=0xe7")
	ok "the power-off's line: level, voltage, status, cable, no game, version, the six registers" ;;
*) bad "the power-off's line: $l" ;;
esac
[ "$(asked)" = "a4 a2 0b 19 e3 e7" ] && ok "  ...the reader given those six registers and nothing else" \
	|| bad "  ...the reader was given: $(asked)"
case $(head -c 20 "$T/logs/battery.log") in
[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]\ [0-9][0-9]:*) ok "  ...dated" ;;
*) bad "  ...dated: $(head -n 1 "$T/logs/battery.log")" ;;
esac

# From a game: the launcher's record of it, with "off" as its third line
printf 'GBA\n/mnt/SDCARD/Roms/GBA/game.gba\noff\n' > "$T/playing"
run off
case $(last) in *" game=yes "*) ok "a power-off asked for over a game says game=yes" ;; *) bad "over a game: $(last)" ;; esac
printf 'GBA\n/mnt/SDCARD/Roms/GBA/game.gba\n' > "$T/playing"
run off
case $(last) in *" game=no "*) ok "  ...a game's record without its \"off\" line says game=no" ;; *) bad "  ...no off line: $(last)" ;; esac
rm -f "$T/playing"

# The register file's danger: anything but two hex digits refused, never
# given to the reader
conf "20" "a4 a404 100 1 zz A4 -1 1a 0x19"
rm -f "$T/asked"
run off
l=$(last)
case $l in
*" a4=0xa4 a404=refused 100=refused 1=refused zz=refused A4=refused -1=refused 1a=0x1a 0x19=refused")
	ok "a register that is not two lowercase hex digits is refused, in the line" ;;
*) bad "refused registers: $l" ;;
esac
[ "$(asked)" = "a4 1a" ] && ok "  ...and never given to the reader (a404 would write the chip)" \
	|| bad "  ...the reader was given: $(asked)"

# The Brick's own lists: two digits each (read, not sourced: the file sources
# the device's /etc/default/crashlog)
REGS_START=$(sed -n 's/^REGS_START="\(.*\)"$/\1/p' "$CONF")
REGS_OFF=$(sed -n 's/^REGS_OFF="\(.*\)"$/\1/p' "$CONF")
for r in $REGS_START $REGS_OFF; do
	case $r in
	[0-9a-f][0-9a-f]) ;;
	*) bad "the Brick's list has $r, not two hex digits" ;;
	esac
done
[ -n "$REGS_START" ] && [ -n "$REGS_OFF" ] && ok "the Brick's register lists: two hex digits each ($REGS_START / $REGS_OFF)" \
	|| bad "the Brick's register lists are empty"

# No settings file: nothing
rm -rf "$T/logs"
BATTLOG_CONF=$T/none sh "$BATTLOG" off
BATTLOG_CONF=$T/none sh "$BATTLOG" start
[ ! -e "$T/logs" ] && ok "a board with no settings file has no log" || bad "a board with no settings file wrote a log"

# The start's lines at their times, then a jump and a status change, from
# the watch in the foreground here (start puts it in the background)
conf "20 21 a4" "a4"
rm -rf "$T/logs" "$T/asked"
( run_exec watch ) > /dev/null 2>&1 &
WATCH=$!
n=0
while [ "$(grep -c ' start-' "$T/logs/battery.log" 2> /dev/null)" != 2 ] && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done
grep -q " start-1s capacity=78 .* 20=0x20 21=0x21 a4=0xa4$" "$T/logs/battery.log" 2> /dev/null &&
	grep -q " start-2s " "$T/logs/battery.log" && ok "the start's lines, with 20 and 21" \
	|| bad "the start's lines: $(cat "$T/logs/battery.log" 2> /dev/null)"
echo 72 > "$T/sys/capacity"
n=0
while ! grep -q " jump " "$T/logs/battery.log" 2> /dev/null && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done
grep -q " jump capacity=72 .* from=78 version=" "$T/logs/battery.log" && ok "a jump of 6 points: a line, from=78" \
	|| bad "the jump: $(tail -n 2 "$T/logs/battery.log")"
echo 71 > "$T/sys/capacity"
echo Charging > "$T/sys/status"
n=0
while ! grep -q " status " "$T/logs/battery.log" 2> /dev/null && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done
grep -q " status capacity=71 voltage=3912000 status=Charging .* was=Discharging " "$T/logs/battery.log" &&
	ok "the charger's status changing: a line, was=Discharging" || bad "the status: $(tail -n 2 "$T/logs/battery.log")"
[ "$(grep -c ' jump ' "$T/logs/battery.log")" = 1 ] && ok "  ...a step of 1 point is no jump" \
	|| bad "  ...jumps: $(grep -c ' jump ' "$T/logs/battery.log")"
kill $WATCH 2> /dev/null
wait $WATCH 2> /dev/null
WATCH=

# A game's start and end, from the games' watch in the foreground here
conf "20 21 a4" "a4 a2"
rm -rf "$T/logs" "$T/asked" "$T/playing"
echo 78 > "$T/sys/capacity"
echo Discharging > "$T/sys/status"
# the record the last power-off left, its "off" line there: no game yet
printf 'NDS\n/mnt/SDCARD/Roms/NDS/Secret Name.nds\noff\n' > "$T/playing"
echo "100.50 80.00" > "$T/uptime"
( run_exec games ) > /dev/null 2>&1 &
WATCH=$!
sleep 0.5
[ ! -s "$T/logs/battery.log" ] && ok "the record a power-off left is no game started" \
	|| bad "the power-off's record: $(cat "$T/logs/battery.log")"
# the launcher back into it, or a new game: its record without "off"
printf 'NDS\n/mnt/SDCARD/Roms/NDS/Secret Name.nds\n' > "$T/playing"
n=0
while ! grep -q " game " "$T/logs/battery.log" 2> /dev/null && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done
grep -q " up 100 game capacity=78 voltage=3912000 status=Discharging cable=0 system=NDS version=1.1.3 a4=0xa4 a2=0xa2$" \
	"$T/logs/battery.log" 2> /dev/null && ok "a game started: a line with its system, the level, the voltage and the gauge's registers" \
	|| bad "a game started: $(cat "$T/logs/battery.log" 2> /dev/null)"
echo 71 > "$T/sys/capacity"
echo 3801000 > "$T/sys/voltage"
echo "1480.75 900.00" > "$T/uptime"
rm -f "$T/playing"
n=0
while ! grep -q " game-end " "$T/logs/battery.log" 2> /dev/null && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done
grep -q " up 1480 game-end capacity=71 voltage=3801000 status=Discharging cable=0 system=NDS for=1380s version=1.1.3 a4=0xa4 a2=0xa2$" \
	"$T/logs/battery.log" 2> /dev/null && ok "  ...and ended: a line with the time it ran, 1380 s" \
	|| bad "  ...ended: $(tail -n 1 "$T/logs/battery.log" 2> /dev/null)"
# a power-off asked over a game: its record gets "off", and no end line
printf 'G B$A\n/mnt/SDCARD/Roms/GBA/x.gba\n' > "$T/playing"
n=0
while [ "$(grep -c ' game ' "$T/logs/battery.log" 2> /dev/null)" != 2 ] && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done
grep -q " game .* system=G_B_A version=" "$T/logs/battery.log" && ok "  ...a tag's other characters made _ (system=G_B_A)" \
	|| bad "  ...the odd tag: $(tail -n 1 "$T/logs/battery.log")"
printf 'off\n' >> "$T/playing"
sleep 0.5
[ "$(grep -c ' game-end ' "$T/logs/battery.log")" = 1 ] && ok "  ...a power-off asked over a game is no game's end (its own line says game=yes)" \
	|| bad "  ...the power-off over a game: $(tail -n 1 "$T/logs/battery.log")"
! grep -q 'Secret\|Roms\|x\.gba' "$T/logs/battery.log" && ok "  ...never the game's name or file" \
	|| bad "  ...a game's name in the log: $(grep 'Secret\|Roms\|x\.gba' "$T/logs/battery.log")"
kill $WATCH 2> /dev/null
wait $WATCH 2> /dev/null
WATCH=
rm -f "$T/playing"
echo 78 > "$T/sys/capacity"
echo 3912000 > "$T/sys/voltage"
echo "100.50 80.00" > "$T/uptime"

# The power-off never waits for the lock: held by another process, its line
# goes at once, without registers, and the reader is not asked
conf "20 21 a4" "a4 a2"
rm -f "$T/asked"
t0=$(date +%s)
FLOCK_T=$T/flock-held run off
t1=$(date +%s)
case $(last) in *" off capacity="*" game=no version=1.1.3 regs=busy") ok "the lock held: the power-off's line at once, regs=busy" ;;
*) bad "the lock held: $(last)" ;; esac
[ ! -s "$T/asked" ] && [ $((t1 - t0)) -le 2 ] && ok "  ...in $((t1 - t0)) s, the reader not asked" \
	|| bad "  ...took $((t1 - t0)) s, the reader asked: $(asked)"
# ...and with the real lock where the computer has flock (the device's
# busybox does): another process holding it, the power-off within 2 s
if command -v flock > /dev/null 2>&1; then
	# the holder is the sleep itself (exec), so killing it lets the lock go
	( flock 9 && exec sleep 30 ) 9>> "$T/lock" &
	holder=$!
	n=0
	while ! FLOCK_T=flock sh -c 'flock -n 9 && exit 1 || exit 0' 9>> "$T/lock" && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done
	t0=$(date +%s)
	FLOCK_T=flock run off
	t1=$(date +%s)
	kill $holder 2> /dev/null
	wait $holder 2> /dev/null
	case $(last) in *" regs=busy") [ $((t1 - t0)) -le 2 ] && ok "  ...with flock's own lock held by another process: back in $((t1 - t0)) s" \
		|| bad "  ...with flock: $((t1 - t0)) s" ;;
	*) bad "  ...with flock: $(last)" ;; esac
	FLOCK_T=flock run off
	case $(last) in *" a4=0xa4 a2=0xa2") ok "  ...and with it free, the registers read under it" ;; *) bad "  ...with flock free: $(last)" ;; esac
fi

# No card mounted: no line, and no folder made where it would be (every line
# goes through the same writer, the start's too)
rm -rf "$T/logs" "$T/card-up"
run off
[ ! -e "$T/logs" ] && ok "no card mounted: no line and no folder" || bad "no card mounted: $(ls -R "$T/logs")"
touch "$T/card-up"

# The log kept to its last lines by the start, never by the power-off
rm -rf "$T/logs"
conf "a4" "a4"
for i in 1 2 3 4 5 6 7; do KEEP_LINES=5 run off; done
n=$(wc -l < "$T/logs/battery.log" | tr -d ' ')
[ "$n" = 7 ] && ok "the power-off never trims the log (7 lines, KEEP_LINES=5)" || bad "the power-off trimmed: $n lines"
( KEEP_LINES=5 STARTS_T=1 run_exec watch ) > /dev/null 2>&1 &
WATCH=$!
n=0
while ! grep -q " start-1s " "$T/logs/battery.log" 2> /dev/null && [ $n -lt 100 ]; do sleep 0.05; n=$((n + 1)); done
kill $WATCH 2> /dev/null
wait $WATCH 2> /dev/null
WATCH=
n=$(wc -l < "$T/logs/battery.log" | tr -d ' ')
[ "$n" = 4 ] && ok "  ...the start trims it to its last lines, then writes its own (4)" || bad "  ...after the start: $n lines"

# The order on the Brick
c=$(grep -n '^::sysinit:/usr/sbin/crashlog$' "$INITTAB" | cut -d: -f1)
b=$(grep -n '^::sysinit:/usr/lib/zyperos/battlog start$' "$INITTAB" | cut -d: -f1)
[ -n "$c" ] && [ -n "$b" ] && [ "$b" -gt "$c" ] && ok "the inittab starts it after crashlog (line $b after $c)" \
	|| bad "the inittab's battlog start line ($b) is not after crashlog's ($c)"
z=$(grep -n '^::shutdown:/etc/init.d/zyperos stop$' "$INITTAB" | cut -d: -f1)
d=$(grep -n '^::shutdown:/etc/init.d/datapart stop$' "$INITTAB" | cut -d: -f1)
[ -n "$z" ] && [ -n "$d" ] && [ "$z" -lt "$d" ] && ok "zyperos stop comes before the card's unmount (line $z, $d)" \
	|| bad "zyperos stop ($z) is not before datapart stop ($d)"
o=$(grep -n '/usr/lib/zyperos/battlog off$' "$INIT" | head -n 1 | cut -d: -f1)
s=$(grep -n '/shutdown.txt"$' "$INIT" | head -n 1 | cut -d: -f1)
k=$(grep -n 'killall -TERM zyperos.elf mp4d diatom' "$INIT" | head -n 1 | cut -d: -f1)
[ -n "$o" ] && [ -n "$s" ] && [ -n "$k" ] && [ "$o" -gt "$k" ] && [ "$o" -lt "$s" ] &&
	ok "zyperos.init's stop writes it after Diatom's end and before shutdown.txt (line $o)" \
	|| bad "zyperos.init's battlog off line ($o) is not between Diatom's end ($k) and shutdown.txt ($s)"

[ "$fails" = 0 ] && echo "battlog-check: all passed" || { echo "battlog-check: $fails failed"; exit 1; }
