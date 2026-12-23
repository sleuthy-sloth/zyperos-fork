#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-appkernel: the A133's kernels (TrimUI Brick, Brick Pro, Smart
# Pro) can hold an app in its box and mount its pack.
#
# An app from the store runs in a box: a root of its own, no capability, and
# a seccomp filter on the system calls that would still reach outside it.
# Without SECCOMP and SECCOMP_FILTER the kernel refuses the filter ("Invalid
# argument") and the app does not start. Its pack is one squashfs file on
# the card, compressed with xz, mounted through a loop device on a small
# tmpfs: BLK_DEV_LOOP, SQUASHFS, SQUASHFS_XZ, TMPFS. And an app the player
# gave the internet makes its socket with no capability and no group, which
# ANDROID_PARANOID_NETWORK refuses ("Permission denied"): said to be off, as
# TrimUI's Linux 4.9 has it on where a config says nothing. Each app gets a
# group with the most processes and threads it may have, cgroup v2's pids
# controller: CGROUPS, CGROUP_PIDS.
#
# Every handheld in config/handhelds whose image's flavor says SOC=a133,
# whether its system starts apps yet or not: a kernel is the part that cannot
# come later without a new image, and TrimUI's settings, which these kernels
# began from, have the filter off. Each option set in so many words, as
# check-portkernel reads them (tools/kernelcfg.sh). Then the same kernels as
# they were before the filter (the Brick's patches before 0067, the Smart
# Pro's own before 0014) fail on all of these but loop devices, squashfs and
# tmpfs; before 0068 and 0015 on Android's rule and the pids controller; and
# before 0070 and 0016 on the pids controller alone.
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

NEEDS="SECCOMP SECCOMP_FILTER BLK_DEV_LOOP SQUASHFS SQUASHFS_XZ TMPFS CGROUPS CGROUP_PIDS"
OFF=ANDROID_PARANOID_NETWORK

# lacks CONFIGS...: what of NEEDS is not on, and OFF where it is not said to
# be off, each after a space
lacks() {
	# shellcheck disable=SC2086 # NEEDS one option a word
	kernel_unset $NEEDS -- "$@"
	[ "$(cat "$@" | grep -E "^(CONFIG_$OFF=|# CONFIG_$OFF is not set)" | tail -n 1)" = "# CONFIG_$OFF is not set" ] ||
		printf ' %s' "$OFF=n"
}

echo "each A133 handheld's kernel holds an app's box and mounts its pack ($NEEDS, no $OFF)"
seen=0
for name in $(kernel_handhelds); do
	fl=$(flavor_of_device "$(handheld_image "$name")")
	[ -f "$fl" ] && [ "$(flavor_get "$fl" SOC)" = a133 ] || continue
	seen=$((seen + 1))
	if ! kernel_configs "$name" "$T"; then
		bad "$name: $KWHY"
		continue
	fi
	# shellcheck disable=SC2086 # paths of plastron's, no spaces
	miss=$(lacks $KCFG)
	if [ -z "$miss" ]; then
		ok "$name's kernel ($KWHAT) has the system call filter, loop devices, squashfs with xz, internet sockets for an app and the pids controller"
	else
		bad "$name's kernel ($KWHAT) lacks:$miss"
	fi
done
[ "$seen" -gt 0 ] || bad "no handheld in config/handhelds has an image with SOC=a133: this check read no kernel"

# before BOARD PATCH LACKS: that board's A133 kernel as it was before PATCH
before() {
	if f=$(kernel_a133 "$1" "$T/before-$1-$2" "$2"); then
		miss=$(lacks "$f")
		if [ "$miss" = "$3" ]; then
			ok "$1's kernel before its patch ${2%-} fails on$3"
		else
			bad "$1's kernel before its patch ${2%-} lacks '$miss', not '$3'"
		fi
	else
		bad "$1's kernel patches before ${2%-} do not apply"
	fi
}
before brick 0067- " SECCOMP SECCOMP_FILTER SQUASHFS_XZ CGROUPS CGROUP_PIDS $OFF=n"
before brick 0068- " CGROUPS CGROUP_PIDS $OFF=n"
before brick 0070- " CGROUPS CGROUP_PIDS"
before smartpro 0014- " SECCOMP SECCOMP_FILTER SQUASHFS_XZ CGROUPS CGROUP_PIDS $OFF=n"
before smartpro 0015- " CGROUPS CGROUP_PIDS $OFF=n"
before smartpro 0016- " CGROUPS CGROUP_PIDS"

echo "appkernel: $fails failed"
[ "$fails" = 0 ]
