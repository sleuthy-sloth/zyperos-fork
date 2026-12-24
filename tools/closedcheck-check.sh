#!/bin/sh
# make check-brick-closed: the Brick's closed files, from the one list of them
# (plastron/buildroot/board/brick/closed-files.txt), as everything that reads
# it reads it.
#
#   - The Brick's start checking them (board/brick/rootfs-overlay/etc/init.d/
#     brick, closed_check) against the lists its image carries, over a
#     made-up card: all there passes; one missing, one cut short, an empty
#     folder or no list fails and names what is wrong. And why, for the
#     card: closed_report's lines, and ZyperOS's init putting them on the
#     games partition (no_start_note).
#   - The list itself well made (closed-files.sh verify): its names on the
#     card are their sums', its URLs https; a list that breaks a rule is
#     refused.
#   - The packages' side (closed-files.sh check, link, list): their check,
#     the system's links, and the image's lists, which are what init.d/brick
#     reads and what System Update's list carries (tools/update-pack.py
#     --closed): each file's name, sum and URL as the list has them, in a
#     format-2 list.
#   - make brick-fetch (plastron/scripts/fetch-brick-inputs.sh), with a
#     stand-in for curl: it asks each file's URL, puts it at its path in its
#     package's folder, and stops on one that is not the list's.
#   - The log pack's count of them (src/device/brick_hw.c, closed_count) over
#     the image's lists, whose lines are longer than a short line buffer.
# The installer reads the image's own lists, which the packages write from
# it (installer/src-tauri/src/closed.rs; its tests run this closed_check on
# a card it filled).
ROOT=$(cd "$(dirname "$0")/.." && pwd)
CL=$ROOT/plastron/buildroot/board/brick/closed-files.sh
INIT=$ROOT/plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/brick
T=$(mktemp -d "${TMPDIR:-/tmp}/closedcheck.XXXXXX")
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
check() { (BRICK_INIT_TEST=1 CLOSED_LISTS=$T/lists CLOSED_DIR=$T/closed; . "$INIT"; closed_check); }
sum() { if command -v sha256sum > /dev/null; then sha256sum "$@"; else shasum -a 256 "$@"; fi; }
rows() { grep -v '^[[:space:]]*\(#\|$\)' "$1"; }

# --- the start's check ---------------------------------------------------------
mkdir -p "$T/lists" "$T/closed"
printf 'egl' > "$T/closed/libEGL.so"
printf 'firmware' > "$T/closed/rgx.fw.22.102.54.38"
printf 'wifi!' > "$T/closed/fw_xr829.bin"
printf '3 libEGL.so\n8 rgx.fw.22.102.54.38\n' > "$T/lists/pvr-ge8300.list"
printf '5 fw_xr829.bin\n' > "$T/lists/xr829-firmware.list"

out=$(check) && [ -z "$out" ] && ok "all there: it passes, quietly" || bad "all there: '$out'"

printf 'fir' > "$T/closed/rgx.fw.22.102.54.38"
out=$(check); [ $? -ne 0 ] && [ "$out" = "rgx.fw.22.102.54.38" ] && ok "one cut short: it fails, naming it" ||
	bad "cut short: '$out'"
printf 'firmware' > "$T/closed/rgx.fw.22.102.54.38"

rm "$T/closed/fw_xr829.bin"
out=$(check); [ $? -ne 0 ] && [ "$out" = "fw_xr829.bin" ] && ok "one missing: it fails, naming it" ||
	bad "missing: '$out'"

rm -r "$T/closed"
out=$(check); [ $? -ne 0 ] && [ "$out" = "libEGL.so" ] && ok "no folder: it fails at the first file" ||
	bad "no folder: '$out'"

rm "$T/lists/"*.list
out=$(check); [ $? -ne 0 ] && [ "$out" = "(no list of them)" ] && ok "no lists in the image: it fails, and says so" ||
	bad "no lists: '$out'"

# The lists as the packages write them now: size, name on the card, sum, URL
mkdir -p "$T/closed"
printf 'egl' > "$T/closed/0123456789abcdef-libEGL.so"
printf '3 0123456789abcdef-libEGL.so 0123456789abcdef%s https://example.invalid/libEGL.so\n' \
	"$(printf '0%.0s' $(seq 48))" > "$T/lists/pvr-ge8300.list"
out=$(check) && [ -z "$out" ] && ok "a list with sums and URLs: it reads the size and the name" ||
	bad "a list with sums and URLs: '$out'"

# Why, for the card's zyperos-no-start.txt (closed_report): each listed file
# with its listed size and the card's, and the boot partition's mount as the
# start saw it
report() { (BRICK_INIT_TEST=1 CLOSED_LISTS=$T/lists CLOSED_DIR=$T/boot/closed; . "$ROOT/plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/brick"; closed_report "$@"); }
mkdir -p "$T/boot/closed"
printf 'egl' > "$T/boot/closed/libEGL.so"
printf 'fir' > "$T/boot/closed/rgx.fw.22.102.54.38"
printf '3 libEGL.so\n8 rgx.fw.22.102.54.38\n' > "$T/lists/pvr-ge8300.list"
printf '5 fw_xr829.bin\n' > "$T/lists/xr829-firmware.list"
out=$(report rgx.fw.22.102.54.38 32 "mount: mounting /dev/mmcblk0p1 on /boot failed: Invalid argument")
has() { printf '%s\n' "$out" | grep -q -F -x -- "$1"; }
has "ZyperOS could not start: the closed files check failed at rgx.fw.22.102.54.38." &&
	ok "report: names the file the check stopped at" || bad "report: no first line in '$out'"
has "status 32: mount: mounting /dev/mmcblk0p1 on /boot failed: Invalid argument" &&
	ok "report: the boot partition's mount, its status and message" || bad "report: no mount line in '$out'"
has "  libEGL.so: 3, 3 ok" && has "  rgx.fw.22.102.54.38: 8, 3" && has "  fw_xr829.bin: 5, not there" &&
	ok "report: every listed file, whole, cut short and not there" || bad "report: file lines in '$out'"
has "--- $T/boot/closed ---" && has "--- end ---" &&
	ok "report: the folder's listing, to its end" || bad "report: no listing or end in '$out'"
out=$(report libEGL.so 0)
has "status 0" && ok "report: a mount that worked, no message" || bad "report: status 0 in '$out'"

# ...opened with what the player reads first: what the card lacks, the three
# steps of ZyperOS Installer's Update card and the help page, in the
# handheld's own words (its /etc/default/closed, the Brick's without one)
[ "$(printf '%s\n' "$out" | head -n 1)" = "This card needs ZyperOS Installer." ] &&
	ok "report: opens with what the card needs" || bad "report: first line '$(printf '%s\n' "$out" | head -n 1)'"
has "It lacks the Brick's graphics and Wi-Fi files, which the TrimUI Brick needs to start." &&
	has "  2. Pick your handheld, then this card, then Update card." && has "Help: https://zyperos.com/fix/" &&
	ok "report: the Brick's words, the steps and the help page" || bad "report: the plain words in '$out'"
printf 'CLOSED_WHAT="ARM'"'"'s graphics library"\nCLOSED_HANDHELD="TrimUI Smart Pro S"\n' > "$T/closed-default"
out=$(CLOSED_DEFAULT=$T/closed-default report libEGL.so 0)
has "It lacks ARM's graphics library, which the TrimUI Smart Pro S needs to start." &&
	has "ZyperOS could not start: the closed files check failed at libEGL.so." &&
	ok "report: a handheld's own words from its defaults, the report after them" ||
	bad "report: the Smart Pro S's words in '$out'"

# ...and the lists as the packages write them now (size, name on the card,
# sum, URL): each file by its name on the card, not the rest of the line
printf 'egl' > "$T/boot/closed/0123456789abcdef-libEGL.so"
printf '3 0123456789abcdef-libEGL.so %s https://example.invalid/libEGL.so\n' "$(printf '0%.0s' $(seq 64))" > "$T/lists/pvr-ge8300.list"
rm "$T/lists/xr829-firmware.list"
out=$(report 0123456789abcdef-libEGL.so 0)
has "  0123456789abcdef-libEGL.so: 3, 3 ok" && ok "report: a list with sums and URLs, by the name on the card" ||
	bad "report: a list with sums and URLs in '$out'"

# --- the one list --------------------------------------------------------------
LIST=$ROOT/plastron/buildroot/board/brick/closed-files.txt
sh "$CL" verify && ok "closed-files.txt is well made" || bad "closed-files.txt: closed-files.sh verify fails"
bad_list() { # bad_list WHAT SED: the real list changed by SED is refused
	rows "$LIST" | sed "$2" > "$T/bad.txt"
	CLOSED_FILES=$T/bad.txt sh "$CL" verify 2> /dev/null && bad "a list with $1 passes" || ok "a list with $1 is refused"
}
bad_list "a name on the card that is not its sum's" '1s/ [0-9a-f]\{16\}-/ 0000000000000000-/'
bad_list "an http URL" '1s|https://|http://|'
bad_list "a line twice" '2p'
bad_list "four fields" '1s/ [^ ]*$//'

# --- the packages, the image's lists, the start and System Update ------------------
# Made-up files (the real ones are never here), in a list as closed-files.txt
# has them
mkdir -p "$T/site/gpu/lib64/firmware" "$T/site/xr" "$T/one"
printf 'egl' > "$T/site/gpu/lib64/libEGL.so"
printf 'gpu firmware' > "$T/site/gpu/lib64/firmware/rgx.fw.22.102.54.38"
printf 'wifi' > "$T/site/xr/fw_xr829.bin"
row() { # row PACKAGE PATH FILE
	s=$(sum "$3" | cut -c1-64)
	echo "$1 $2 $s $(echo "$s" | cut -c1-16)-${2##*/} https://example.invalid/$1/$2"
}
{
	echo "# a made-up list"
	row pvr-ge8300 lib64/libEGL.so "$T/site/gpu/lib64/libEGL.so"
	row pvr-ge8300 lib64/firmware/rgx.fw.22.102.54.38 "$T/site/gpu/lib64/firmware/rgx.fw.22.102.54.38"
	row xr829-firmware fw_xr829.bin "$T/site/xr/fw_xr829.bin"
} > "$T/one/closed-files.txt"
export CLOSED_FILES=$T/one/closed-files.txt

sh "$CL" check pvr-ge8300 "$T/site/gpu" && ok "the package's check passes its own files" ||
	bad "the package's check fails its own files"
printf 'not egl' > "$T/site/gpu/lib64/libEGL.so"
sh "$CL" check pvr-ge8300 "$T/site/gpu" 2> /dev/null && bad "the package's check passes another file" ||
	ok "the package's check stops on a file that is not the list's"
printf 'egl' > "$T/site/gpu/lib64/libEGL.so"

mkdir -p "$T/image" "$T/card/closed"
{ sh "$CL" list pvr-ge8300 "$T/site/gpu" > "$T/image/pvr-ge8300.list" &&
  sh "$CL" list xr829-firmware "$T/site/xr" > "$T/image/xr829-firmware.list"; } || bad "the image's lists"
fwname=$(rows "$CLOSED_FILES" | awk '$2 == "fw_xr829.bin" { print $4 }')
sh "$CL" link xr829-firmware fw_xr829.bin "$T/image/fw_xr829.bin" &&
	[ "$(readlink "$T/image/fw_xr829.bin")" = "/boot/closed/$fwname" ] &&
	ok "the system's link goes to the file's name on the card" || bad "the link: $(readlink "$T/image/fw_xr829.bin")"
sh "$CL" link xr829-firmware nothing.bin "$T/image/nothing" 2> /dev/null && bad "a link for a file the list does not have" ||
	ok "no link for a file the list does not have"

# The card as the installer or System Update fills it: the start passes it
rows "$CLOSED_FILES" | while read -r pkg path s name url; do
	case $pkg in
	pvr-ge8300) cp "$T/site/gpu/$path" "$T/card/closed/$name" ;;
	*) cp "$T/site/xr/$path" "$T/card/closed/$name" ;;
	esac
done
out=$(BRICK_INIT_TEST=1 CLOSED_LISTS=$T/image CLOSED_DIR=$T/card/closed; . "$INIT"; closed_check) && [ -z "$out" ] &&
	ok "init.d/brick passes a card filled by the list's names" || bad "init.d/brick on the list's card: '$out'"

# System Update's list: a closed line each, its sum, name and URL the list's
mkdir -p "$T/sys/boot"
printf 'root' > "$T/sys/root.squashfs"
printf 'kernel' > "$T/sys/boot/Image"
pack() { python3 "$ROOT/tools/update-pack.py" --kind system --payload "$T/sys" --version 0.1.0 --device brick \
	--min-system 0.1.0 --out "$T/rel" --closed "$T/image" > /dev/null 2>&1; }
pack || bad "update-pack with the image's lists"
want=$(rows "$CLOSED_FILES" | awk '{ print $3, $4, $5 }' | sort)
got=$(sed -n 's/^closed \([^ ]*\) [0-9]* \(.*\)$/\1 \2/p' "$T/rel/ZyperOS-brick-system.txt.unsigned" | sort)
[ "$got" = "$want" ] && [ "$(head -1 "$T/rel/ZyperOS-brick-system.txt.unsigned")" = "zyperos-update 2" ] &&
	ok "System Update's list names each file as the list does, in format 2" || bad "System Update's list: '$got'"
printf '3 0123456789abcdef-libEGL.so %s https://example.invalid/x\n' "$(printf 'f%.0s' $(seq 64))" > "$T/image/bad.list"
pack && bad "update-pack packs a name that is not its sum's" || ok "update-pack refuses a name that is not its sum's"
rm "$T/image/bad.list"

# --- make brick-fetch ----------------------------------------------------------------
# With a stand-in for curl: each list URL served from the made-up files, the
# Khronos headers as anything
mkdir -p "$T/bin" "$T/pub/pvr-ge8300/lib64/firmware" "$T/pub/xr829-firmware"
cp "$T/site/gpu/lib64/libEGL.so" "$T/pub/pvr-ge8300/lib64/"
cp "$T/site/gpu/lib64/firmware/rgx.fw.22.102.54.38" "$T/pub/pvr-ge8300/lib64/firmware/"
cp "$T/site/xr/fw_xr829.bin" "$T/pub/xr829-firmware/"
cat > "$T/bin/curl" <<'CURL'
#!/bin/sh
# A stand-in for curl -fsSL --retry 3 -o OUT URL
for url; do :; done
while [ $# -gt 0 ]; do [ "$1" = -o ] && out=$2; shift; done
echo "$url" >> "$ASKED"
case $url in
https://example.invalid/*) cp "$PUB/${url#https://example.invalid/}" "$out" ;;
*) echo header > "$out" ;;
esac
CURL
chmod +x "$T/bin/curl"
fetch() { PATH=$T/bin:$PATH ASKED=$T/asked PUB=$T/pub BRICK_GPU=$T/gpu BRICK_XR829=$T/xr \
	sh "$ROOT/plastron/scripts/fetch-brick-inputs.sh" > /dev/null 2>&1; }
fetch && cmp -s "$T/gpu/lib64/firmware/rgx.fw.22.102.54.38" "$T/site/gpu/lib64/firmware/rgx.fw.22.102.54.38" &&
	cmp -s "$T/xr/fw_xr829.bin" "$T/site/xr/fw_xr829.bin" && ok "make brick-fetch puts each file in its package's folder" ||
	bad "make brick-fetch did not get the files"
[ "$(grep -c '^https://example.invalid/' "$T/asked")" = 3 ] && ok "  ...from each one's own URL" ||
	bad "  ...it asked: $(tr '\n' ' ' < "$T/asked")"
printf 'other wifi' > "$T/pub/xr829-firmware/fw_xr829.bin"
rm -rf "$T/gpu" "$T/xr"
fetch && bad "make brick-fetch takes a file that is not the list's" || ok "make brick-fetch stops on a file that is not the list's"
unset CLOSED_FILES

# --- the log pack's count --------------------------------------------------------
# src/device/brick_hw.c's closed_count over the image's lists as the packages
# write them from the real list (its URLs make lines longer than a short line
# buffer), and a card with each file, then one short of them
HW=$ROOT/src/device/brick_hw.c
mkdir -p "$T/hw/closed" "$T/hw/lists"
rows "$LIST" | while read -r pkg fpath s name url; do
	mkdir -p "$T/hw/site/$pkg/$(dirname "$fpath")"
	printf 'made up %s' "$fpath" > "$T/hw/site/$pkg/$fpath"
	cp "$T/hw/site/$pkg/$fpath" "$T/hw/closed/$name"
done
for pkg in pvr-ge8300 xr829-firmware; do
	CLOSED_FILES=$LIST sh "$CL" list $pkg "$T/hw/site/$pkg" > "$T/hw/lists/$pkg.list" || bad "the image's $pkg list from the real one"
done
{
	echo '#include <stdio.h>'
	echo '#include <string.h>'
	echo '#include <sys/stat.h>'
	echo 'typedef struct { int closed_present, closed_total; } hw_facts;'
	sed -n '/^static void closed_count(hw_facts \*f)$/,/^}$/p' "$HW" |
		sed -e "s|\"/usr/share/zyperos/closed/|\"$T/hw/lists/|" -e "s|\"/boot/closed/%s\"|\"$T/hw/closed/%s\"|"
	printf '%s\n' 'int main(void) { hw_facts f; closed_count(&f); printf("%d of %d\n", f.closed_present, f.closed_total); return 0; }'
} > "$T/hw/count.c"
grep -q "$T/hw/lists/" "$T/hw/count.c" && grep -q "$T/hw/closed/" "$T/hw/count.c" || bad "no closed_count with the lists' and closed/'s paths in $HW"
n=$(rows "$LIST" | wc -l | tr -d ' ')
if ${CC:-cc} -Wall -Wextra -o "$T/hw/count" "$T/hw/count.c"; then
	out=$("$T/hw/count")
	[ "$out" = "$n of $n" ] && ok "the log pack counts each closed file once, all there ($out)" ||
		bad "the log pack's count with them all: '$out', not '$n of $n'"
	rm "$T/hw/closed/$(rows "$LIST" | awk 'NR == 1 { print $4 }')"
	out=$("$T/hw/count")
	[ "$out" = "$((n - 1)) of $n" ] && ok "  ...and one short of them ($out)" ||
		bad "the log pack's count one short: '$out', not '$((n - 1)) of $n'"
else
	bad "closed_count from $HW does not build"
fi

# ZyperOS's init copies the report to the top of the card's games partition
# (package/zyperos/zyperos.init, no_start_note), once the card is mounted,
# and never deletes one there
ZINIT=$ROOT/plastron/buildroot/package/zyperos/zyperos.init
sed -n '/^no_start_note() {$/,/^}$/p' "$ZINIT" > "$T/note.sh"
grep -q '^no_start_note() {' "$T/note.sh" || bad "no no_start_note in $ZINIT"
note() { (CARD=$T/card ZYPEROS_NO_START_NOTE=$T/why.txt ZYPEROS_MOUNTS=$T/mounts; . "$T/note.sh"; no_start_note); }
mkdir -p "$T/card"
echo "the report" > "$T/why.txt"
echo "/dev/mmcblk0p5 $T/card exfat rw,noatime 0 0" > "$T/mounts"
note; [ "$(cat "$T/card/zyperos-no-start.txt" 2>/dev/null)" = "the report" ] && [ ! -e "$T/card/zyperos-no-start.new" ] &&
	ok "note: the report on the card, whole" || bad "note: not copied to the card"
rm -f "$T/card/zyperos-no-start.txt"
: > "$T/mounts"
note; [ ! -e "$T/card/zyperos-no-start.txt" ] && ok "note: a card not mounted gets nothing" ||
	bad "note: written to a card not mounted"
echo "/dev/mmcblk0p5 $T/card exfat rw,noatime 0 0" > "$T/mounts"
echo "an old report" > "$T/card/zyperos-no-start.txt"
rm "$T/why.txt"
note; [ "$(cat "$T/card/zyperos-no-start.txt")" = "an old report" ] &&
	ok "note: no report this start, the card's old one kept" || bad "note: the card's old report changed"

rm -rf "$T"
if [ $fails -gt 0 ]; then
	echo "check-brick-closed: $fails failed"
	exit 1
fi
echo "check-brick-closed: all passed"
