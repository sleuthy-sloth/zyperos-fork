#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-checksync: no check flushes the disks of the computer it runs on.
#
#   - The `sync` a check's scripts find is tools/checkbin/sync, which does
#     nothing: the Makefile puts it first in every check's PATH.
#   - The programs the checks run that sync, the launcher and the updater as
#     a computer builds them, have their own sync() (tools/hostsync.c), and
#     no other program built in build-native/ by then calls the C library's.
#   - The handhelds' builds have neither.
#
# Two merge trains stopped on 2026-12-21 at a check whose `sync` waited more
# than two minutes for a network share.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT" || exit 1
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

got=$(command -v sync)
if [ "$got" = "$ROOT/tools/checkbin/sync" ]; then ok "a check's sync is tools/checkbin/sync"
else bad "a check's sync is '$got', not tools/checkbin/sync: run it by make (make check-checksync)"; fi

# Whether a program takes sync from the C library: "_sync" on a Mac, "sync"
# or "sync@GLIBC_2.2.5" on Linux
syncs() { nm -u "$1" 2> /dev/null | grep -qE '(^|[[:space:]])_?sync(@.*)?$'; }

# nm reads this computer's programs, and sees a call of the C library's sync
B=build-native/checksync
mkdir -p "$B" || exit 1
printf '#include <unistd.h>\nint main(void) { sync(); return 0; }\n' > "$B/calls.c"
"${CC:-cc}" -D_GNU_SOURCE -o "$B/calls" "$B/calls.c" || exit 1
"${CC:-cc}" -D_GNU_SOURCE -o "$B/own" "$B/calls.c" tools/hostsync.c || exit 1
if syncs "$B/calls" && ! syncs "$B/own"; then ok "a program linked with tools/hostsync.c calls its own"
else bad "tools/hostsync.c does not take the place of the C library's sync"; fi

seen=0
for p in build-native/*; do
	[ -f "$p" ] && [ -x "$p" ] || continue
	seen=$((seen + 1))
	if syncs "$p"; then bad "$p calls the computer's sync: link tools/hostsync.c"; fi
done
if [ "$seen" -gt 0 ]; then ok "of the $seen programs built here, looked at each"
else bad "no program in build-native/ to look at"; fi

if grep -nE 'hostsync|checkbin' mk/cross.mk mk/payload.sh; then bad "a handheld's build names a check's sync"
else ok "the handhelds' builds have neither"; fi

[ $fails -eq 0 ] || { echo "check-checksync: $fails failed"; exit 1; }
echo "check-checksync: all passed"
