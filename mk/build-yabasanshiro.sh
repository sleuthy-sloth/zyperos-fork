#!/bin/sh
# Build the Sega Saturn core, yabasanshiro_libretro.so: YabaSanshiro, the
# Saturn emulator with an ARM64 dynarec for its two SH-2s and an OpenGL ES 3
# renderer, which is what makes the Saturn run on an RK3326 at all. Beetle
# Saturn, the other libretro Saturn core, interprets everything and wants a
# desktop CPU several times this one's speed. Both need the Saturn's BIOS:
# this YabaSanshiro has a high-level one, but refuses to start a disc
# without the real file (config/systems.cfg).
#
# libretro/yabause at 39535a6 (its yabasanshiro branch, 2024-05-23, gcc 14
# fixes), ROCKNIX's yabasanshiro-lr pin, GPL-2.0-or-later. libretro's buildbot
# builds it for aarch64 with desktop OpenGL, which the devices do not have, so
# it is built here for OpenGL ES 3, drawn in Diatom's GPU frames as the N64
# core is: platform=arm64_cortex_a53_gles3, the core's own target for a small
# ARM64 device (a Cortex-A35 runs what an A53 does), with the aarch64 dynarec
# (USE_AARCH64_DRC, DYNAREC_DEVMIYAX). ROCKNIX's speed flags too: -Ofast
# -ffast-math where the Makefile says -O3, link-time optimization, and no
# outline atomics (gcc 10's default on aarch64, a call per atomic).
#
# In mk/flycast2021.Dockerfile: bullseye's gcc 10 on arm64, libGLESv2 to link
# against. Checked as build-mupen64plus-next.sh checks its core: no unversioned
# undefined symbol but OpenGL ES's and EGL's own. Then against the sha256 here.
#
# Usage: mk/build-yabasanshiro.sh [work dir]
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC=${1:-/tmp/zyperos-yabasanshiro}
PIN=39535a6abcad5abf9f71c8b2a7975f005ee12ed6   # libretro/yabause, ROCKNIX's yabasanshiro-lr pin
TAR_SHA=56aa4dc17f1c9e61e60274a66c71b33371786688df001ac0ca56569d94cc8b3b
SHA=36bac20e272bb57d361cc5b508614e29d24c399613cd025fabe1c76300d33141

command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
command -v curl   >/dev/null || { echo "need curl" >&2; exit 1; }
docker build --platform linux/arm64 -q -f "$ROOT/mk/flycast2021.Dockerfile" -t zyperos-flycast2021 "$ROOT/mk" >/dev/null

mkdir -p "$SRC"
TAR="$SRC/yabause-$PIN.tar.gz"
[ -f "$TAR" ] || curl -sSfL -o "$TAR" "https://github.com/libretro/yabause/archive/$PIN.tar.gz"
GOT=$(shasum -a 256 "$TAR" | cut -d' ' -f1)
[ "$GOT" = "$TAR_SHA" ] || { echo "!! source sha256 $GOT, expected $TAR_SHA" >&2; exit 1; }
rm -rf "$SRC/yabause-$PIN"
tar -xzf "$TAR" -C "$SRC"
# And one of ours, mk/patches/yabasanshiro-unload.patch (1.0.6). The core's
# retro_unload_game takes its renderer down (YabauseDeInit, VIDCore NULL)
# but leaves renderer_running set, so the context_destroy a frontend calls
# after it ran VIDCore->DeInit through NULL: every Saturn quit crashed the
# resident Diatom (SIGSEGV at 0x18, the Pixel 2, 2026-11-15), after the auto
# state was written, and the next game ran without its in-game menu. And the
# core set its emulator up only on the first context_reset of the library
# (first_ctx_reset), so a second Saturn game in one resident Diatom would
# have started on an emulator the last unload took down. The unload now says
# both: the renderer is down, and the next context_reset starts afresh.
# patch, not git apply: git apply in a work dir inside a repository skips
# what is outside its folder and says nothing
patch -d "$SRC/yabause-$PIN" -p1 --forward --quiet < "$ROOT/mk/patches/yabasanshiro-unload.patch"
grep -q "first_ctx_reset = 1;" "$SRC/yabause-$PIN/yabause/src/libretro/libretro.c" \
  || { echo "!! yabasanshiro-unload.patch did not apply" >&2; exit 1; }
# And two for its speed on the Pixel 2 (1.1.0), each timed in the core on
# Virtua Fighter 2 and Panzer Dragoon II (the patches' preambles have it):
#   mk/patches/yabasanshiro-fastforward.patch  the auto frame skip on again
#                                              when fast forward ends (it
#                                              stayed off: 0.30x -> 0.20x)
#   mk/patches/yabasanshiro-atlas.patch        the texture atlas in the CPU's
#                                              own memory, uploaded from there
#                                              (Panfrost read the pixel buffer
#                                              back from uncached memory)
patch -d "$SRC/yabause-$PIN" -p1 --forward --quiet < "$ROOT/mk/patches/yabasanshiro-fastforward.patch"
grep -q "ff_was = fastforward;" "$SRC/yabause-$PIN/yabause/src/libretro/libretro.c" \
  || { echo "!! yabasanshiro-fastforward.patch did not apply" >&2; exit 1; }
patch -d "$SRC/yabause-$PIN" -p1 --forward --quiet < "$ROOT/mk/patches/yabasanshiro-atlas.patch"
grep -q "Fail to grow the atlas" "$SRC/yabause-$PIN/yabause/src/ygles.c" \
  || { echo "!! yabasanshiro-atlas.patch did not apply" >&2; exit 1; }
# And mk/patches/yabasanshiro-chd-close.patch (1.1.0): a CHD's two files
# closed when its game ends. LoadCHD left open the file ISOCDInit read the
# header from, and nothing closed the CHD itself, so a resident Diatom kept
# two descriptors of every Saturn .chd played until it quit (the Pixel 2,
# 1.1.0-rc.8, 2026-11-20: four deleted games held 1.3 GB of the card).
# Checked after the build, below (mk/yabasanshiro-chd-check.c).
patch -d "$SRC/yabause-$PIN" -p1 --forward --quiet < "$ROOT/mk/patches/yabasanshiro-chd-close.patch"
grep -q "CloseCHD();" "$SRC/yabause-$PIN/yabause/src/cd-libretro.c" \
  || { echo "!! yabasanshiro-chd-close.patch did not apply" >&2; exit 1; }

# The source goes in read-only and is built in a copy inside the container,
# and only the core comes out, to $SRC/out. Built where it was mounted, the
# sed -i below failed on Docker Desktop's shared folders: sed makes its
# temporary file beside the Makefile, and there that open is refused
# ("couldn't open temporary file ./sedXXXXXX: Permission denied", 2026-11-15)
# although plain writes work. The copy builds the same core, byte for byte.
rm -rf "$SRC/out"
mkdir -p "$SRC/out"
# The commit goes into the core's version ("v3.4.2 39535a6"), as in the cores
# mk/build-small-cores.sh builds. The Makefile asks git for it and says
# nothing without a repository, which a source archive is not: every build was
# "v3.4.2", and Diatom, which refuses a state another version wrote, could not
# tell a state of an older build after an update of this core. The states of
# the releases before it load on: diatom/src/save.c, STATE_READS, whose row
# goes when PIN moves.
VER=$(printf %.7s "$PIN")
# The CD reader is checked after the build, against the same patched tree:
# mk/yabasanshiro-chd-check.c built with it alone (cd-libretro.c, libchdr and
# the libretro-common files they read with), loading a CHD and putting it
# down three times, as a resident Diatom plays three games; it fails when a
# game leaves a file open. The disc is check-rahash's one-track CD.
docker run --rm --platform linux/arm64 -e VER="$VER" -v "$SRC/yabause-$PIN:/src:ro" -v "$SRC/out:/out" \
	-v "$ROOT/mk/yabasanshiro-chd-check.c:/chd-check.c:ro" \
	-v "$ROOT/tools/fixtures/rahash/ps1-cd.chd:/disc.chd:ro" \
	zyperos-flycast2021 bash -c '
set -e
cp -a /src /build
cd /build/yabause/src/libretro
sed -i "s/-O[23]/-Ofast -ffast-math/" Makefile
export CFLAGS="-flto -fipa-pta -mno-outline-atomics"
export CXXFLAGS="$CFLAGS" LDFLAGS="-flto -fipa-pta"
make -j6 platform=arm64_cortex_a53_gles3 "GIT_VERSION=\" $VER\"" > build.log 2>&1 || { tail -30 build.log >&2; exit 1; }
so=yabasanshiro_libretro.so
strip --strip-unneeded $so
[ "$(nm -D -u $so | grep -v " w " | grep -v "@" | grep -vc " e\{0,1\}gl[A-Z]")" = 0 ] \
  || { nm -D -u $so | grep -v " w " | grep -v "@" | grep -v " e\{0,1\}gl[A-Z]" >&2;
       echo "!! undefined symbols - the core will not dlopen" >&2; exit 1; }
! readelf -d $so | grep -q "libGL\." \
  || { echo "!! $so links desktop OpenGL" >&2; exit 1; }
cp $so /out/
cd /build/yabause/src
L=libretro/libretro-common C=libchdr
F=$C/deps/flac-1.3.3 Z=$C/deps/zlib-1.2.11 M=$C/deps/lzma-19.00
gcc -O1 -std=gnu99 -w -D__LIBRETRO__ -D_7ZIP_ST -DFLAC__HAS_OGG=0 -DFLAC__NO_DLL -DHAVE_STDINT_H=1 \
  -DHAVE_SYS_TIME_H=1 -DHAVE_LROUND -DPACKAGE_VERSION=\"1.3.3\" -DHAVE_C99_VARIADIC_MACROS=1 -DARCH_IS_LINUX=1 \
  -I. -Ilibretro -I$L/include -I$C/include -I$M/include -I$F/include -I$F/src/include -I$Z \
  -o /tmp/chd-check /chd-check.c cd-libretro.c junzip.c \
  $L/compat/compat_posix_string.c $L/compat/compat_strl.c $L/compat/fopen_utf8.c $L/encodings/encoding_utf.c \
  $L/file/file_path.c $L/compat/compat_strcasestr.c $L/vfs/vfs_implementation.c $L/streams/file_stream.c \
  $L/streams/file_stream_transforms.c \
  $C/src/libchdr_chd.c $C/src/libchdr_bitstream.c $C/src/libchdr_huffman.c $C/src/libchdr_flac.c \
  $C/src/libchdr_cdrom.c $F/src/stream_decoder.c $F/src/format.c $F/src/bitreader.c $F/src/crc.c \
  $F/src/memory.c $F/src/lpc.c $F/src/cpu.c $F/src/md5.c $F/src/fixed.c \
  $M/src/LzmaEnc.c $M/src/LzFind.c $M/src/LzmaDec.c \
  $Z/adler32.c $Z/crc32.c $Z/inffast.c $Z/inflate.c $Z/inftrees.c $Z/zutil.c -lm
/tmp/chd-check /disc.chd || { echo "!! a CHD game leaves its files open" >&2; exit 1; }
'
SO="$SRC/out/yabasanshiro_libretro.so"
grep -aqF "v3.4.2 $VER" "$SO" || { echo "!! the core's version does not name its commit $VER" >&2; exit 1; }
GOT=$(shasum -a 256 "$SO" | cut -d' ' -f1)
if [ "$GOT" != "$SHA" ]; then
	echo "!! yabasanshiro sha256 $GOT, expected $SHA" >&2
	echo "  The toolchain image or the source changed. Verify the core, then" >&2
	echo "  update SHA here." >&2
	exit 1
fi
mkdir -p "$ROOT/vendor/cores"
cp "$SO" "$ROOT/vendor/cores/yabasanshiro_libretro.so"
echo "  built  yabasanshiro ($PIN)"
echo "  sha256 $GOT"
# Which patch is in it, for mk/payload.sh to hold it to (mk/core-stamp.sh)
sh "$ROOT/mk/core-stamp.sh" write yabasanshiro
