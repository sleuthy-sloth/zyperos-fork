#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-full-card: a card with no room for the image's newer ZyperOS
# keeps its own and starts it (plastron's package/zyperos/zyperos.init). It
# used to lose launch.sh to a copy that then found the card full, and stayed
# on the boot animation at every start after.
#
# The init as it ships, its paths moved to a scratch folder, with a card of a
# set size: df says what is left of it, and a cp that goes past the end leaves
# its file cut short and fails, as on a full card. update/apply.sh is the real
# one. Each version's launch.sh writes down that it started, and with which
# launcher.
set -u

ROOT=$(cd "$(dirname "$0")/.." && pwd)
INIT=$ROOT/plastron/buildroot/package/zyperos/zyperos.init
D=$ROOT/build-native/full-card
CARD=$D/card
SEED=$D/seed
fails=0
fail() { echo "  FAIL $*"; fails=$((fails + 1)); }

rm -rf "$D"
mkdir -p "$D/bin" "$D/tmp" "$D/lib" || exit 1
cp "$ROOT/update/apply.sh" "$D/lib/update-apply.sh"
printf 'device pixel2\nversion 1.1.3\n' > "$D/system"
export ZYPEROS_UPDATE_SYSTEM="$D/system" ZYPEROS_UPDATE_CMDLINE=/dev/null
export FULL_CARD="$CARD" FULL_SIZE="$D/size" FULL_SAYS="$D/says" REAL_PATH="$PATH"

# The card's end: $D/size in KB; $D/says, when there, is what df says is free
cat > "$D/bin/df" <<'S'
#!/bin/sh
if [ -f "$FULL_SAYS" ]; then free=$(cat "$FULL_SAYS"); else
	free=$(($(cat "$FULL_SIZE") - $(PATH=$REAL_PATH du -sk "$FULL_CARD" | awk '{ print $1 }')))
	[ $free -ge 0 ] || free=0
fi
echo "Filesystem 1K-blocks Used Available Use% Mounted on"
echo "card 1 1 $free 1% $FULL_CARD"
S
cat > "$D/bin/cp" <<'S'
#!/bin/sh
PATH=$REAL_PATH
cp "$@" || exit 1
for to; do :; done
case $to in "$FULL_CARD"*) ;; *) exit 0 ;; esac
[ "$(du -sk "$FULL_CARD" | awk '{ print $1 }')" -gt "$(cat "$FULL_SIZE")" ] || exit 0
echo "cp: $to: No space left on device" >&2
[ -f "$to" ] && : > "$to"
exit 1
S
chmod +x "$D/bin/df" "$D/bin/cp"

eval "$(sed -n '/^version_of()/,/^}/p' "$INIT")"
version() { # DIR VERSION KB-OF-ITS-LAUNCHER KB-OF-A-CORE
	mkdir -p "$1/cores" "$1/res/two words"
	echo "$2" > "$1/VERSION"
	echo "device $2" > "$1/device.sh"
	echo "systems $2" > "$1/systems.cfg"
	echo "text $2" > "$1/res/two words/a b.txt"
	{ echo "launcher $2"; dd if=/dev/zero bs=1024 count="$3" 2> /dev/null; } > "$1/zyperos.elf"
	{ echo "core $2"; dd if=/dev/zero bs=1024 count="$4" 2> /dev/null; } > "$1/cores/a.so"
	printf 'echo "launch %s, $(head -1 "%s/ZyperOS/zyperos.elf"), $(cat "%s/ZyperOS/systems.cfg")" >> "%s/ran"\n' \
		"$2" "$CARD" "$CARD" "$D" > "$1/launch.sh"
}
version "$SEED/ZyperOS" 1.1.3 700 1200
mkdir -p "$SEED/Licenses" "$SEED/Roms/GB"
echo notice > "$SEED/Licenses/A notice.txt"
version_of "$SEED/ZyperOS/VERSION" || exit 1
# /tmp first: the scratch folder may be in it
sed -e "s|/tmp/|$D/tmp/|g" -e "s|^CARD=.*|CARD=$CARD|" -e "s|^SEED=.*|SEED=$SEED|" -e "s|^SEED_V=.*|SEED_V=$v|" \
	-e "s|/usr/lib/zyperos/|$D/lib/|g" -e "s|/dev/kmsg|$D/kmsg|g" \
	-e "s|/usr/sbin/|$D/none/|g" -e "s|/etc/default/|$D/none/|g" -e "s|/run/|$D/tmp/|g" \
	"$INIT" > "$D/init"

# card VERSION: a card with that version and a game, at its full size
card() {
	rm -rf "$CARD" "$D/says" "$D/size"
	mkdir -p "$CARD/Roms/GB"
	echo "a game" > "$CARD/Roms/GB/game.gb"
	version "$CARD/ZyperOS" "$1" 600 1000
}
size() { echo $(($(du -sk "$CARD" | awk '{ print $1 }') + $1)) > "$D/size"; }  # KB left free
start() {
	rm -rf "$D/ran" "$D/kmsg" "$D/tmp"
	mkdir -p "$D/tmp"
	PATH="$D/bin:$PATH" sh "$D/init" start 2> "$D/err"
	for i in 1 2 3 4 5 6 7 8 9 10; do [ -f "$D/ran" ] && break; sleep 0.1; done
	ran=$(cat "$D/ran" 2> /dev/null)
}
sums() { (cd "$CARD/$1" && find . -type f ! -name '.*' -exec cksum {} + | sort -k 3); }
started() { # WHAT VERSION
	[ "$ran" = "launch $2, launcher $2, systems $2" ] || fail "$1: starts $2, not '$ran'"
	[ "$(cat "$CARD/Roms/GB/game.gb")" = "a game" ] || fail "$1: the player's game changed"
}
told() { [ -s "$D/tmp/zyperos-no-room" ]; }
as_image() {
	diff -r "$SEED/ZyperOS" "$CARD/ZyperOS" | grep -v '^Only in .*card/ZyperOS: \.' > "$D/diff"
	[ ! -s "$D/diff" ] || fail "$1: the card's ZyperOS is the image's: $(head -3 "$D/diff")"
}

for free in 0 100 1500; do
	card 1.1.2; size $free; was=$(sums ZyperOS)
	for n in first second; do
		what="a newer image, $free KB free, $n start"
		start; started "$what" 1.1.2
		[ "$(sums ZyperOS)" = "$was" ] || fail "$what: the card's ZyperOS changed"
		[ ! -e "$CARD/ZyperOS.next" ] || fail "$what: ZyperOS.next left"
		told || fail "$what: the launcher is not told"
	done
done
[ "$(cut -d' ' -f1 "$D/tmp/zyperos-no-room" 2> /dev/null)" = 1.1.3 ] || fail "the launcher is told the version"
size 20000; start; started "then room is made" 1.1.3
told && fail "then room is made: the launcher is still told"

card 1.1.2; size 5700; start
started "room for its files, not for a second folder" 1.1.3
as_image "room for its files, not for a second folder"
[ -f "$CARD/Licenses/A notice.txt" ] || fail "the other folders came along"
[ ! -e "$CARD/ZyperOS.prev" ] || fail "that was no second folder"

card 1.1.2; size 20000; start
started "room for a second folder" 1.1.3
[ "$(cat "$CARD/ZyperOS.prev/VERSION" 2> /dev/null)" = 1.1.2 ] || fail "room for a second folder: 1.1.2 kept for Roll Back"

# The card full after all, half way: whatever is on it, launch.sh is, and the
# next start does the rest
card 1.1.2; size 900; echo 5700 > "$D/says"; start
[ -f "$CARD/ZyperOS/launch.sh" ] || fail "a copy that failed half way: launch.sh is gone"
[ "$(cat "$CARD/ZyperOS/VERSION")" = 1.1.2 ] || fail "a copy that failed half way: VERSION says it is done"
[ -s "$CARD/ZyperOS/zyperos.elf" ] && [ -s "$CARD/ZyperOS/cores/a.so" ] || fail "a copy that failed half way: a file was cut short"
rm -f "$D/says"; size 5700; start
started "the start after it" 1.1.3; as_image "the start after it"

# The power cut while a file was being written: its half is not in the way of
# the next start, nor kept in what Roll Back goes to
card 1.1.2; size 5700
dd if=/dev/zero of="$CARD/ZyperOS/.seed-new" bs=1024 count=4000 2> /dev/null; start
started "the start after a power cut" 1.1.3; as_image "the start after a power cut"
card 1.1.2; size 20000; echo half > "$CARD/ZyperOS/.seed-new"; start
[ ! -e "$CARD/ZyperOS.prev/.seed-new" ] || fail "half a file went into the version kept for Roll Back"

for f in systems.cfg zyperos.elf; do
	card 1.1.2; rm -rf "$CARD/ZyperOS"; cp -R "$SEED/ZyperOS" "$CARD/ZyperOS"
	rm "$CARD/ZyperOS/$f"; size 800; start
	started "$f missing, room for it" 1.1.3; as_image "$f missing, room for it"
done
version "$CARD/ZyperOS.prev" 1.1.2 600 1000; rm "$CARD/ZyperOS/zyperos.elf"; size 0; start
started "zyperos.elf missing, no room but for the version before" 1.1.3
rm -rf "$CARD/ZyperOS.prev"; rm "$CARD/ZyperOS/zyperos.elf"; size 0; was=$(sums ZyperOS); start
[ -z "$ran" ] || fail "zyperos.elf missing, no room at all: started '$ran'"
[ "$(sums ZyperOS)" = "$was" ] || fail "zyperos.elf missing, no room at all: the card's ZyperOS changed"
size 800; start; started "and once there is room" 1.1.3

rm -rf "$CARD"; mkdir -p "$CARD"; size 20000; start
[ "$ran" = "launch 1.1.3, launcher 1.1.3, systems 1.1.3" ] || fail "a new card: '$ran'"
start; [ "$ran" = "launch 1.1.3, launcher 1.1.3, systems 1.1.3" ] || fail "a new card, its second start: '$ran'"

[ $fails = 0 ] || { echo "check-full-card: $fails failed"; exit 1; }
echo "ok: a card with no room for the image's ZyperOS keeps its own and starts it, and one with room gets the image's"
