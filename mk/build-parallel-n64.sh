#!/bin/sh
# Build the Nintendo 64's default core, parallel_n64 (libretro's ParallelN64,
# Glide64 for the picture), for OpenGL ES 2.
#
# ROGUE OS runs the N64 on it, in RetroArch with Glide64 at medium accuracy
# and its "fullspeed" frame rate, and Super Mario 64 and Mario Kart 64 ran
# smoothly there. Under Diatom on the Pixel 2 they ran at their full speed
# too, where Mupen64Plus-Next's GLideN64 crashed Mesa's panfrost at that
# speed (config/systems.cfg says more). This is the commit ROGUE's core says
# it is ("2.0-rc2 334998e").
#
# libretro's buildbot has an aarch64 Linux build, but for desktop OpenGL,
# which Diatom does not give a core (its GPU frames are OpenGL ES, src/hw.c).
# So it is built here: platform=unix-gles (GLES 2, libGLESv2), with the
# CPUFLAGS of the core's own armv8 target, which that target cannot be asked
# for directly: it turns GLES off. -DCLASSIC makes 320x240 the first
# resolution, the N64's own. The aarch64 dynarec comes from the machine the
# image runs on (uname -m).
#
# In the image mk/build-flycast2021.sh builds the Dreamcast core in
# (mk/flycast2021.Dockerfile): Debian bullseye's GCC 10 and libGLESv2.
#
# The result is checked before it is installed, as build-flycast2021.sh does:
# no unversioned undefined symbol (it would not dlopen) but OpenGL ES's own.
#
# Four patches of ours. mk/patches/parallel-n64-andimm64-genimm.patch: the
# aarch64 dynarec encoded an AND's immediate inside assert(), which this
# release build (NDEBUG) drops, so SDL/SDR stored through a broken address
# and Conker's Bad Fur Day crashed. mk/patches/parallel-n64-free-rom-on-unload.patch:
# retro_unload_game never freed the ROM image, so every N64 game left its
# ROM's size behind in Diatom (parallel-n64's master, 352e808c).
# mk/patches/parallel-n64-glide64-joined-draws.patch: Glide64 drew every
# polygon with a draw call of its own and set the whole GL state before each;
# now the triangles are joined while the state stays, which takes an eighth
# of a core off Diatom's main thread in F-Zero X on an RK3326. The patches
# say more. mk/core-stamp.sh stamps the core with them, so a core built
# without them is never put on a card.
#
# mk/patches/parallel-n64-crc32-armv8.patch: Glide64's CRC-32 of every
# texture with the CPU's own CRC32 instructions, where a table took a tenth
# of the emulation thread on the RK3326 (the patch says more).
#
# And the libco every cothread core here is built with (mk/libco-aarch64.sh,
# mk/patches/libco-aarch64-fpregs.patch): the dynarec needs libco (the core
# stops its build without it), and the emulation, the HLE RSP and Glide64 run
# on its cothread, switched to at every retro_run and back at every new
# picture. The core's own copy of libretro-common's libco/aarch64.c saved
# x8-x15 and none of d8-d15, and no FPCR, at each switch, so they went across
# between the frontend and the cothread: Super Mario 64's round-toward-zero
# reached the frontend. Stamped with that patch as well.
#
# Glide64 embeds __DATE__ ("G64 Mk2Date: …"), so the sha256 would change every
# day. SOURCE_DATE_EPOCH freezes that to the day the pin below was first
# produced (Nov 8 2026 UTC).
#
# Usage: mk/build-parallel-n64.sh [work dir]
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC=${1:-/tmp/zyperos-parallel-n64}
PIN=334998e6129debe50f7ef9c5cd1e995460ae2da8   # libretro/parallel-n64, ROGUE OS's "2.0-rc2 334998e"
TAR_SHA=8fa8b47f718c8f8d003108c22c67b906995c8315aa9dd385eb413bb70b68d7d7
SOURCE_DATE_EPOCH=1794096000   # 2026-11-08T00:00:00Z; __DATE__ "Nov  8 2026"
SHA=3c983b18f4ececc4f23a9661217f05327ff0437f1b15800c5a703ed006d256b6

command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
command -v curl   >/dev/null || { echo "need curl" >&2; exit 1; }
docker build --platform linux/arm64 -q -f "$ROOT/mk/flycast2021.Dockerfile" -t zyperos-flycast2021 "$ROOT/mk" >/dev/null

mkdir -p "$SRC"
TAR="$SRC/parallel-n64-$PIN.tar.gz"
[ -f "$TAR" ] || curl -sSfL -o "$TAR" "https://github.com/libretro/parallel-n64/archive/$PIN.tar.gz"
GOT=$(shasum -a 256 "$TAR" | cut -d' ' -f1)
[ "$GOT" = "$TAR_SHA" ] || { echo "!! source sha256 $GOT, expected $TAR_SHA" >&2; exit 1; }
rm -rf "$SRC/parallel-n64-$PIN"
tar -xzf "$TAR" -C "$SRC"
(cd "$SRC/parallel-n64-$PIN" &&
 patch -s -p1 < "$ROOT/mk/patches/parallel-n64-andimm64-genimm.patch" &&
 patch -s -p1 < "$ROOT/mk/patches/parallel-n64-free-rom-on-unload.patch" &&
 patch -s -p1 < "$ROOT/mk/patches/parallel-n64-crc32-armv8.patch" &&
 patch -s -p1 < "$ROOT/mk/patches/parallel-n64-glide64-joined-draws.patch")
sh "$ROOT/mk/libco-aarch64.sh" install "$SRC/parallel-n64-$PIN/libretro-common/libco/aarch64.c"

docker run --rm --platform linux/arm64 -v "$SRC/parallel-n64-$PIN:/src" -w /src \
	-e SOURCE_DATE_EPOCH="$SOURCE_DATE_EPOCH" zyperos-flycast2021 bash -c '
set -e
make -j3 platform=unix-gles GIT_VERSION=" 334998e" \
	CPUFLAGS="-DNO_ASM -DARM -DARM_ASM -DDONT_WANT_ARM_OPTIMIZATIONS -DARM_FIX -DCLASSIC -DARM64 -march=armv8-a+crc" >/dev/null 2>&1
so=parallel_n64_libretro.so
strip --strip-unneeded $so
# OpenGL ES functions are unversioned and come from libGLESv2, which the
# core names (NEEDED); anything else unversioned would not resolve
[ "$(nm -D -u $so | grep -v " w " | grep -v "@" | grep -vc " gl[A-Z]")" = 0 ] \
  || { nm -D -u $so | grep -v " w " | grep -v "@" | grep -v " gl[A-Z]" >&2;
       echo "!! undefined symbols - the core will not dlopen" >&2; exit 1; }
'
SO="$SRC/parallel-n64-$PIN/parallel_n64_libretro.so"
GOT=$(shasum -a 256 "$SO" | cut -d' ' -f1)
if [ "$GOT" != "$SHA" ]; then
	echo "!! parallel_n64 sha256 $GOT, expected $SHA" >&2
	echo "  The toolchain image or the source changed. Verify the core, then" >&2
	echo "  update SHA here." >&2
	exit 1
fi
mkdir -p "$ROOT/vendor/cores"
cp "$SO" "$ROOT/vendor/cores/parallel_n64_libretro.so"
echo "  built  parallel_n64 ($PIN)"
echo "  sha256 $GOT"
# Which patch is in it, for mk/payload.sh to hold it to (mk/core-stamp.sh)
sh "$ROOT/mk/core-stamp.sh" write parallel_n64
