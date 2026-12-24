#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-savekernel: a handheld's kernel can hold a port's save state.
#
# A port's save state is its process: CRIU writes it to files and makes it
# again from them, over a restart too. CHECKPOINT_RESTORE is the kernel's
# half of that and selects PROC_CHILDREN; CRIU also stops at its start, or
# at a program that uses it, without each of these:
#   NAMESPACES, PID_NS    the program's old process id back, beside the
#                         system's own; UTS_NS, IPC_NS and NET_NS, which
#                         come with NAMESPACES, it looks at
#   CGROUPS               it reads /proc/PID/cgroup
#   FHANDLE               a watched file (inotify) by its handle
#   UNIX_DIAG             the program's local sockets
#   PROC_PAGE_MONITOR     which of its pages to write
#   SYSVIPC               its shared memory
# USER_NS stays off: nothing here makes one.
#
# Read for every handheld whose kernel says CHECKPOINT_RESTORE, so half a
# set never ships, and for those on the A133 whatever they say. A kernel of
# another line than the A133's 4.9 has the arm64 vDSO's mremap (Linux 4.14);
# there it is a patch, and without it a loaded program dies at its first
# signal. Then the A133's kernels as they were before these patches fail.
set -u
cd "$(dirname "$0")/.." || exit 1
PLASTRON_BOARDS=plastron/buildroot/board
. plastron/scripts/flavor.sh
. tools/kernelcfg.sh
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

NEEDS="CHECKPOINT_RESTORE NAMESPACES CGROUPS FHANDLE UNIX_DIAG SYSVIPC"
# On by themselves where NAMESPACES and /proc are (init/Kconfig,
# fs/proc/Kconfig): a config may leave them out, never say no
DEFAULTS="PID_NS UTS_NS IPC_NS NET_NS PROC_PAGE_MONITOR"

# lacks CONFIGS...: what CRIU needs and they have not, each after a space
lacks() {
	# shellcheck disable=SC2086 # one option a word
	kernel_unset $NEEDS -- "$@"
	for o in $DEFAULTS; do
		[ "$(cat "$@" | grep -E "^(CONFIG_$o=|# CONFIG_$o is not set)" | tail -n 1)" = "# CONFIG_$o is not set" ] &&
			printf ' %s' "$o"
	done
	[ "$(cat "$@" | grep -E "^(CONFIG_USER_NS=|# CONFIG_USER_NS is not set)" | tail -n 1)" = CONFIG_USER_NS=y ] &&
		printf ' USER_NS=n'
	return 0
}

echo "a kernel that can save a program whole has all that takes ($NEEDS $DEFAULTS)"
seen=0
for name in $(kernel_handhelds); do
	fl=$(flavor_of_device "$(handheld_image "$name")")
	soc=
	[ -f "$fl" ] && soc=$(flavor_get "$fl" SOC)
	if ! kernel_configs "$name" "$T"; then
		bad "$name: $KWHY"
		continue
	fi
	# shellcheck disable=SC2086 # paths of plastron's, no spaces
	[ "$soc" = a133 ] || [ -z "$(kernel_unset CHECKPOINT_RESTORE -- $KCFG)" ] || continue
	seen=$((seen + 1))
	# shellcheck disable=SC2086
	miss=$(lacks $KCFG)
	if [ -z "$miss" ]; then
		ok "$name's kernel ($KWHAT) can write a program to files and make it again"
	else
		bad "$name's kernel ($KWHAT) lacks:$miss"
	fi
done
[ "$seen" -gt 0 ] || bad "no handheld's kernel says CHECKPOINT_RESTORE and none is on the A133: this check read none"

# before BOARD PATCH: that board's A133 kernel as it was before PATCH
before() {
	if f=$(kernel_a133 "$1" "$T/before-$1-$2" "$2"); then
		miss=$(lacks "$f")
		if [ "$miss" = " CHECKPOINT_RESTORE NAMESPACES CGROUPS FHANDLE UNIX_DIAG PROC_PAGE_MONITOR" ]; then
			ok "$1's kernel before its patch ${2%-} fails on$miss"
		else
			bad "$1's kernel before its patch ${2%-} lacks '$miss'"
		fi
	else
		bad "$1's kernel patches before ${2%-} do not apply"
	fi
}
before brick 0070-
before smartpro 0016-

# moved DIR...: the patches in DIR tell the kernel that a program moved its
# arm64 vDSO, as Linux 4.14 does
moved() {
	for d in "$@"; do cat "$d"/*.patch; done | awk '
		/^\+\+\+ / { v = $2 == "b/arch/arm64/kernel/vdso.c" }
		v && /^\+static int vdso_mremap\(/ { made = 1 }
		v && /^\+.*context\.vdso = \(void \*\)new_vma->vm_start;/ { kept = 1 }
		v && /^\+[ \t]*\.mremap = vdso_mremap,/ { used = 1 }
		END { exit !(made && kept && used) }'
}
A=$PLASTRON_BOARDS/brick/linux/patches
if moved "$A"; then
	ok "the A133's Linux 4.9 learns that CRIU moved a program's vDSO (Linux 4.14's fix), so a loaded program outlives its first signal"
else
	bad "the A133's Linux 4.9 has not Linux 4.14's vdso_mremap: a loaded program dies at its first signal"
fi
mkdir "$T/without"
cp "$A"/*.patch "$T/without/"
rm -f "$T"/without/0071-*
if moved "$T/without"; then
	bad "without patch 0071 this check still finds vdso_mremap"
else
	ok "and without patch 0071 it does not"
fi

echo "savekernel: $fails failed"
[ "$fails" = 0 ]
