#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-n64-joined-draws: mk/patches/parallel-n64-glide64-joined-draws.patch
# changes how many draw calls ParallelN64's Glide64 makes, never what a
# triangle is drawn with (the patch's own text says how).
#
# - the patch fits the pinned source, and mk/build-parallel-n64.sh applies it
#   (mk/core-stamp.sh stamps the core with every parallel-n64- patch);
# - tools/n64-joined-draws-check.c built with the pin's geometry.c and with
#   the patched one, in the image the core is built in: 16 seeds of 200,000
#   random calls each, both logs equal line for line, and the patched side
#   with fewer draw calls.
#
# Needs what the core's build needs and already left on this computer:
# docker with the zyperos-flycast2021 image, and the pin's source archive
# (mk/build-parallel-n64.sh fetches it to /tmp/zyperos-parallel-n64, or
# N64_SRC names its folder). Without one of them it says it skipped: nothing
# is fetched and no image is built here.
set -u
cd "$(dirname "$0")/.."

P=mk/patches/parallel-n64-glide64-joined-draws.patch
PIN=334998e6129debe50f7ef9c5cd1e995460ae2da8
TAR_SHA=8fa8b47f718c8f8d003108c22c67b906995c8315aa9dd385eb413bb70b68d7d7
TAR=${N64_SRC:-/tmp/zyperos-parallel-n64}/parallel-n64-$PIN.tar.gz
D=build-native/n64-joined-draws-check
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
sha() {
	if command -v sha256sum > /dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}

grep -q 'patch -s -p1 < "$ROOT/mk/patches/parallel-n64-glide64-joined-draws.patch"' mk/build-parallel-n64.sh &&
	ok "mk/build-parallel-n64.sh applies it" || bad "mk/build-parallel-n64.sh does not apply $P"
sh mk/core-stamp.sh list | awk '/^parallel_n64 /{f=1; next} /^[^ ]/{f=0} f' | grep -q 'parallel-n64-glide64-joined-draws.patch' &&
	ok "mk/core-stamp.sh stamps parallel_n64 with it" || bad "mk/core-stamp.sh's list for parallel_n64 does not name the patch"
[ "$fails" = 0 ] || { echo "check-n64-joined-draws: $fails failed"; exit 1; }

[ -f "$TAR" ] || { echo "check-n64-joined-draws: skipped the run: no $TAR here (mk/build-parallel-n64.sh fetches it)"; exit 0; }
[ "$(sha "$TAR")" = "$TAR_SHA" ] || { echo "  FAIL $TAR is not the pin's archive"; echo "check-n64-joined-draws: 1 failed"; exit 1; }
command -v docker > /dev/null 2>&1 && docker image inspect zyperos-flycast2021 > /dev/null 2>&1 ||
	{ echo "check-n64-joined-draws: skipped the run: no docker with the zyperos-flycast2021 image here"; exit 0; }

# The pin's tree twice: as it is, and with the patch
rm -rf "$D"
mkdir -p "$D/pin" "$D/patched" || exit 1
for t in pin patched; do
	tar -xzf "$TAR" -C "$D/$t" --strip-components 1 \
		"parallel-n64-$PIN/glide2gl" "parallel-n64-$PIN/mupen64plus-core/src" \
		"parallel-n64-$PIN/include" "parallel-n64-$PIN/libretro-common/include" "parallel-n64-$PIN/libretro" "parallel-n64-$PIN/Graphics" ||
		{ bad "the pin's archive did not unpack"; break; }
done
if [ "$fails" = 0 ] && (cd "$D/patched" && patch -s -p1 < "../../../$P"); then
	ok "the patch fits parallel-n64 334998e"
else
	bad "$P does not fit parallel-n64 334998e"
fi

if [ "$fails" = 0 ]; then
	docker run --rm --platform linux/arm64 -v "$PWD/$D:/w" -v "$PWD/tools:/t:ro" zyperos-flycast2021 bash -c '
set -e
F="-O1 -w -DINLINE=inline -fcommon -D__LIBRETRO__ -DM64P_PLUGIN_API -DM64P_CORE_PROTOTYPES -DHAVE_OPENGLES -DHAVE_OPENGLES2 -DHAVE_GLIDE64"
inc() { echo "-I$1/glide2gl/src/Glitch64 -I$1/glide2gl/src/Glitch64/inc -I$1/mupen64plus-core/src -I$1/mupen64plus-core/src/api -I$1/include -I$1/libretro-common/include -I$1/libretro"; }
gcc $F -DORIG $(inc /w/pin) -o /tmp/orig /t/n64-joined-draws-check.c /w/pin/glide2gl/src/Glitch64/geometry.c
gcc $F $(inc /w/patched) -o /tmp/joined /t/n64-joined-draws-check.c /w/patched/glide2gl/src/Glitch64/geometry.c
bad=0; to=0; tj=0
for seed in 1 3 5 7 9 11 13 15 17 19 21 23 25 27 29 31; do
	o=$(/tmp/orig /tmp/o.$seed $seed 200000); j=$(/tmp/joined /tmp/j.$seed $seed 200000)
	if cmp -s /tmp/o.$seed /tmp/j.$seed; then
		to=$((to + $(echo "$o" | sed "s/.* in \([0-9]*\) draw calls/\1/"))); tj=$((tj + $(echo "$j" | sed "s/.* in \([0-9]*\) draw calls/\1/")))
	else
		bad=1; L=$(cmp /tmp/o.$seed /tmp/j.$seed | sed "s/.*line //")
		echo "seed $seed: the logs differ at line $L"; sed -n "${L}p" /tmp/o.$seed | sed "s/^/  pin     /"; sed -n "${L}p" /tmp/j.$seed | sed "s/^/  patched /"
	fi
done
echo "draws $to $tj"
[ $tj -lt $to ] || { echo "the patched side made no fewer draw calls"; bad=1; }
exit $bad' > "$D/run.out" 2>&1
	if [ $? = 0 ]; then
		set -- $(grep '^draws ' "$D/run.out")
		ok "16 seeds: every triangle with the same state and in the same order; draw calls $2 -> $3"
	else
		cat "$D/run.out"
		bad "the patched geometry.c does not draw what the pin's does"
	fi
fi

[ "$fails" = 0 ] || { echo "check-n64-joined-draws: $fails failed"; exit 1; }
echo "check-n64-joined-draws: ok"
