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
#   UNIX_DIAG             the program's local sockets, and INET_UDP_DIAG and
#                         NETLINK_DIAG its UDP and netlink ones, written as
#                         closed or bound to nothing without them
#   PROC_PAGE_MONITOR     which of its pages to write
#   SYSVIPC               its shared memory
#   TIME_NS               the program's clocks go on from where they stood,
#                         not from the new start (Linux 5.6; not the A133's
#                         4.9, which has no such thing)
# USER_NS stays off: nothing here makes one.
#
# Read for every handheld in config/handhelds, whether it saves a port or a
# Java game yet or not: a kernel is the part that cannot come later without a
# new image. A kernel of another line than the A133's 4.9 has the arm64 vDSO's mremap (Linux 4.14);
# there it is a patch, and without it a loaded program dies at its first
# signal. Then the RK3326's config with these off, as it was before, fails,
# and so do the A133's kernels as they were before these patches.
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

NEEDS="CHECKPOINT_RESTORE NAMESPACES CGROUPS FHANDLE UNIX_DIAG INET_UDP_DIAG NETLINK_DIAG SYSVIPC"
# On by themselves where NAMESPACES and /proc are (init/Kconfig,
# fs/proc/Kconfig): a config may leave them out, never say no
DEFAULTS="PID_NS UTS_NS IPC_NS NET_NS PROC_PAGE_MONITOR"

# lacks SOC CONFIGS...: what CRIU needs and they have not, each after a space
lacks() {
	_more=TIME_NS
	[ "$1" != a133 ] || _more=
	shift
	# shellcheck disable=SC2086 # one option a word
	kernel_unset $NEEDS $_more -- "$@"
	for o in $DEFAULTS; do
		[ "$(cat "$@" | grep -E "^(CONFIG_$o=|# CONFIG_$o is not set)" | tail -n 1)" = "# CONFIG_$o is not set" ] &&
			printf ' %s' "$o"
	done
	[ "$(cat "$@" | grep -E "^(CONFIG_USER_NS=|# CONFIG_USER_NS is not set)" | tail -n 1)" = CONFIG_USER_NS=y ] &&
		printf ' USER_NS=n'
	return 0
}

echo "a kernel that can save a program whole has all that takes ($NEEDS $DEFAULTS, and TIME_NS but on the A133)"
seen=0
for name in $(kernel_handhelds); do
	fl=$(flavor_of_device "$(handheld_image "$name")")
	soc=
	[ -f "$fl" ] && soc=$(flavor_get "$fl" SOC)
	if ! kernel_configs "$name" "$T"; then
		bad "$name: $KWHY"
		continue
	fi
	seen=$((seen + 1))
	# shellcheck disable=SC2086 # paths of plastron's, no spaces
	miss=$(lacks "$soc" $KCFG)
	if [ -z "$miss" ]; then
		ok "$name's kernel ($KWHAT) can write a program to files and make it again"
	else
		bad "$name's kernel ($KWHAT) lacks:$miss"
	fi
done
[ "$seen" -gt 0 ] || bad "no handheld in config/handhelds: this check read no kernel"

# The RK3326's config as it was before states
C=plastron/buildroot/board/px2/linux.config
W="CHECKPOINT_RESTORE NAMESPACES CGROUPS UNIX_DIAG INET_UDP_DIAG NETLINK_DIAG TIME_NS"
sed -E "s/^CONFIG_($(echo "$W" | tr ' ' '|'))=y\$/# CONFIG_\\1 is not set/" "$C" > "$T/nostates"
miss=$(lacks '' "$T/nostates")
if [ "$miss" = " $W" ]; then
	ok "the RK3326's kernel with these off fails on$miss"
else
	bad "the RK3326's kernel with these off lacks '$miss', not ' $W'"
fi

# before BOARD PATCH: that board's A133 kernel as it was before PATCH
before() {
	if f=$(kernel_a133 "$1" "$T/before-$1-$2" "$2"); then
		miss=$(lacks a133 "$f")
		if [ "$miss" = " CHECKPOINT_RESTORE NAMESPACES CGROUPS FHANDLE UNIX_DIAG INET_UDP_DIAG NETLINK_DIAG PROC_PAGE_MONITOR" ]; then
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
