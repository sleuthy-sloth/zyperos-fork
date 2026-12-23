#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-n64-crc32: mk/patches/parallel-n64-crc32-armv8.patch changes how
# ParallelN64 computes a CRC-32, never the sum (tools/n64-crc32-check.c says
# why a sum must not move). With no network:
#
# - the patch is one hunk with both files whole, and its side before is
#   libretro/parallel-n64 334998e's own libretro-common/encodings/
#   encoding_crc32.c (its sha256), so the patch still fits the pin;
# - mk/build-parallel-n64.sh applies it, and mk/core-stamp.sh stamps the
#   core with it;
# - tools/n64-crc32-check.c built with both sides: every length from 0 to
#   600 bytes at 16 alignments, both sides against a CRC-32 made a bit at a
#   time.
#
# The CRC32 instructions are aarch64's. On an aarch64 computer (a Mac with
# Apple silicon, CI's macOS job) the side after is built with them, as the
# core is (-march=armv8-a+crc), and the last line says "instructions".
# Elsewhere it is built as that computer builds it, which is the table
# again: the sums are still compared, and the line says "table".
set -u
cd "$(dirname "$0")/.."

P=mk/patches/parallel-n64-crc32-armv8.patch
# libretro/parallel-n64 334998e: libretro-common/encodings/encoding_crc32.c
PIN_FILE_SHA=3e3870ecaa8b17686cbc8c338bfe816eed271e0194389eedd7f61d0d9e2c64c2
D=build-native/n64-crc32-check
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
sha() {
	if command -v sha256sum > /dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}

rm -rf "$D"
mkdir -p "$D" || exit 1

# The patch's two files: one hunk from line 1 of each side, every line in it
if awk -v b="$D/before.c" -v a="$D/after.c" '
	/^@@ / { n++; if ($2 !~ /^-1,/ || $3 !~ /^\+1,/) bad = 1; inh = 1; next }
	!inh { next }
	/^ / { s = substr($0, 2); print s > b; print s > a; next }
	/^-/ { print substr($0, 2) > b; next }
	/^\+/ { print substr($0, 2) > a; next }
	/^\\/ { next }
	{ bad = 1 }
	END { exit (n == 1 && !bad) ? 0 : 1 }' "$P"; then
	ok "the patch is one hunk with both files whole"
else
	bad "$P is not one whole-file hunk (diff -U 9999)"
fi
[ -f "$D/before.c" ] && [ "$(sha "$D/before.c")" = "$PIN_FILE_SHA" ] &&
	ok "its side before is parallel-n64 334998e's encoding_crc32.c" ||
	bad "its side before is not parallel-n64 334998e's encoding_crc32.c"

grep -q 'patch -s -p1 < "$ROOT/mk/patches/parallel-n64-crc32-armv8.patch"' mk/build-parallel-n64.sh &&
	ok "mk/build-parallel-n64.sh applies it" || bad "mk/build-parallel-n64.sh does not apply $P"
sh mk/core-stamp.sh list | awk '/^parallel_n64 /{f=1; next} /^[^ ]/{f=0} f' | grep -q 'parallel-n64-crc32-armv8.patch' &&
	ok "mk/core-stamp.sh stamps parallel_n64 with it" || bad "mk/core-stamp.sh's list for parallel_n64 does not name the patch"

# Both sides in one program, each under its own name. encodings/crc32.h is
# the one header the file takes from libretro-common: its one declaration.
mkdir -p "$D/inc/encodings"
echo '#include <stdint.h>
#include <stddef.h>
uint32_t encoding_crc32(uint32_t crc, const uint8_t *buf, size_t len);' > "$D/inc/encodings/crc32.h"
CC=${CC:-cc}
case $(uname -m) in arm64|aarch64) ARCH=-march=armv8-a+crc ;; *) ARCH= ;; esac
if [ "$fails" = 0 ] &&
   $CC -O2 $ARCH -I"$D/inc" -Dencoding_crc32=crc_before -c -o "$D/before.o" "$D/before.c" 2> "$D/cc.out" &&
   $CC -O2 $ARCH -I"$D/inc" -Dencoding_crc32=crc_after -c -o "$D/after.o" "$D/after.c" 2>> "$D/cc.out" &&
   $CC -O2 -Wall -Wextra -Werror -o "$D/check" tools/n64-crc32-check.c "$D/before.o" "$D/after.o" 2>> "$D/cc.out"; then
	if "$D/check" > "$D/run.out" 2>&1; then
		ok "the sums: $(tail -1 "$D/run.out")"
	else
		cat "$D/run.out"
		bad "the patched CRC-32 gives other sums than the table"
	fi
elif [ "$fails" = 0 ]; then
	cat "$D/cc.out"
	bad "tools/n64-crc32-check.c did not build"
fi

[ "$fails" = 0 ] || { echo "check-n64-crc32: $fails failed"; exit 1; }
echo "check-n64-crc32: ok"
