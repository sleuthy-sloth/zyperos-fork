#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-kernel-inputs: an image never takes a kernel from the build
# volume that was built from other source (plastron/scripts/kernel-inputs.sh).
#
# plastron's build.sh itself, on a copy of its scripts and boards with /src
# and /work moved into a folder here. make is a stand-in that says it was
# called, which is build.sh's first step after its checks; flock, which a Mac
# lacks, one that always has the lock. The record a kernel's build leaves is
# made by that script's own lines.
set -u
cd "$(dirname "$0")/.." || exit 1
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
S=$T/src
mkdir -p "$S/buildroot" "$S/docker" "$T/work" "$T/bin"
cp -R plastron/scripts "$S/scripts"
cp -R plastron/buildroot/board "$S/buildroot/board"
cp -R plastron/docker/brick-kernel "$S/docker/brick-kernel"
sed "s#/src/#$S/#g; s#/work#$T/work#g" plastron/scripts/build.sh > "$S/scripts/build.sh"
for f in flavor.sh kernel-inputs.sh lock.sh; do
	sed "s#/src/#$S/#g; s#/work/#$T/work/#g" "plastron/scripts/$f" > "$S/scripts/$f"
done
for f in "$S"/buildroot/board/*/*.flavor; do
	sed "s#^OUTPUT=/work/#OUTPUT=$T/work/#" "$f" > "$T/flavor" && cp "$T/flavor" "$f"
done
mkdir -p "$T/work/buildroot-$(sed -n 's/^BUILDROOT_VERSION=//p' plastron/scripts/build.sh)"
printf '#!/bin/sh\necho called >> "%s/made"\nexit 7\n' "$T" > "$T/bin/make"
printf '#!/bin/sh\nexit 0\n' > "$T/bin/flock"
chmod +x "$T/bin/make" "$T/bin/flock"
PLASTRON_BOARDS=$S/buildroot/board
. plastron/scripts/flavor.sh

# image FLAVOR: build.sh for it, what it said in $T/said; true when it went on
# to its first step
image() {
	rm -f "$T/made"
	PATH=$T/bin:$PATH FLAVOR=$1 sh "$S/scripts/build.sh" > "$T/said" 2>&1
	[ -f "$T/made" ]
}
goes() { if image "$fl"; then ok "the $n's image goes on: $1"; else bad "the $n's image stops: $1 ($(cat "$T/said"))"; fi; }
stops() {
	if image "$fl"; then bad "the $n's image takes the old kernel: $1"
	elif [ "$(wc -l < "$T/said")" -ne 1 ] || ! grep -q "the $n's kernel .*make -C plastron $k\$" "$T/said"; then
		bad "the $n's image stops, but does not say in one line which kernel and what builds it: $1 ($(cat "$T/said"))"
	else ok "the $n's image stops: $1"; fi
}
# changed FILE WHAT: a line more in it stops the image; as it was, it goes on
changed() {
	cp "$1" "$T/kept"
	echo "# changed" >> "$1"
	stops "$2 changed"
	cp "$T/kept" "$1"
}

seen=0
for flavor in "$PLASTRON_BOARDS"/*/*.flavor; do
	fl=$(basename "$flavor" .flavor)
	n=$(flavor_get "$flavor" NAME)
	k=$(flavor_get "$flavor" KERNEL)
	if [ -z "$k" ]; then
		[ "$(flavor_get "$flavor" RELEASE)" != 1 ] ||
			grep -qx 'BR2_LINUX_KERNEL=y' "plastron/buildroot/configs/$(flavor_get "$flavor" DEFCONFIG)" ||
			bad "Buildroot does not build the $n's kernel, and $fl.flavor names no KERNEL"
		continue
	fi
	seen=$((seen + 1))
	dev=$(flavor_get "$flavor" DEVICE)
	inputs=$(flavor_get "$flavor" KERNEL_INPUTS)
	grep -q "^$k:" plastron/Makefile || bad "plastron has no make $k, which $fl.flavor names"
	script=
	for p in $inputs; do case $p in scripts/build-*) script=$p ;; esac; done
	[ -n "$script" ] || { bad "$fl.flavor's KERNEL_INPUTS has no build script"; continue; }

	# Each path the script reads, less what only helps it: the shell it
	# sources and the checks it runs on what it built
	board=$(sed -n 's/^BOARD=//p' "plastron/$script")
	missed=$(grep -v '^[[:space:]]*#\|^BOARD=' "plastron/$script" |
		sed "s#\"\{0,1\}\$BOARD\"\{0,1\}#$board#g; s#\${\{0,1\}DEV}\{0,1\}#$dev#g" |
		grep -o '/src/[A-Za-z0-9_./-]*' | sed 's#^/src/##; s#/$##' | sort -u |
		while read -r p; do
			case $p in (scripts/lock.sh | scripts/flavor.sh | scripts/kernel-inputs.sh | scripts/*-check.py) continue ;; esac
			for i in $inputs; do case $p in ("$i" | "$i"/*) continue 2 ;; esac; done
			echo "$p"
		done)
	if [ -z "$missed" ]; then ok "every path $script reads for the $n is in KERNEL_INPUTS"
	else bad "$script reads for the $n, and KERNEL_INPUTS lacks: $(echo $missed)"; fi

	# The script's own lines take the sum before it unpacks anything, and
	# write it as its last act
	images=$T/work/$k/images
	mkdir -p "$images"
	stops "no record of its source"
	from=$(grep -n 'kernel-inputs\.sh$' "plastron/$script" | tail -1 | cut -d: -f1)
	to=$(grep -n '^rm -f "\$IMAGES/inputs.sum"$' "plastron/$script" | cut -d: -f1)
	tar=$(grep -n '^tar ' "plastron/$script" | head -1 | cut -d: -f1)
	last=$(tail -1 "plastron/$script")
	if [ -n "$from" ] && [ -n "$to" ] && [ "$from" -lt "$to" ] && [ "$to" -lt "$tar" ] &&
		[ "$last" = 'echo "$INPUTS" > "$IMAGES/inputs.sum"' ]; then
		ok "the $n's kernel takes the sum first and writes it last"
	else
		bad "$script does not take the sum before it unpacks the kernel and write it last"
		continue
	fi
	{
		echo "set -eu; DEV=$dev; IMAGES=$images; . $S/scripts/flavor.sh"
		sed -n "${from},${to}p" "plastron/$script" | sed "s#/src/#$S/#g"
		echo "$last"
	} > "$T/record.sh"
	sh "$T/record.sh" || { bad "$script's lines leave no record"; continue; }

	goes "the kernel is this source's"
	for p in $inputs; do
		# One patch of a folder, and each other file in it
		for f in $(find "$S/$p" -type f ! -name '.*' ! -name '*.patch') \
			$(find "$S/$p" -type f -name '*.patch' | LC_ALL=C sort | head -1); do
			changed "$f" "${f#"$S"/}"
		done
	done
	goes "the files are back as they were"
	d=$PLASTRON_BOARDS/$(basename "$(dirname "$flavor")")/linux/patches
	echo new > "$d/9999-new.patch"
	stops "a patch came"
	rm "$d/9999-new.patch"
	p=$(ls "$d"/*.patch | head -1)
	mv "$p" "$T/patch"
	stops "a patch went"
	mv "$T/patch" "$p"
	find "$S" -type f -exec touch -t 203001010000 {} +
	goes "every file's time changed, no file did"
done
[ $seen -gt 0 ] || bad "no flavor names a KERNEL"
grep -q '^kernel_inputs_check "\$(flavor_of_device brick)" || exit 1$' plastron/scripts/build-brick-probe.sh &&
	ok "the Brick's panel probe asks the same of its kernel" ||
	bad "the Brick's panel probe takes the kernel without asking"

[ $fails = 0 ] || { echo "kernel-inputs: $fails failed" >&2; exit 1; }
echo "kernel-inputs: ok"
