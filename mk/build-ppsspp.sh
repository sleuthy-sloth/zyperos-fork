#!/bin/sh
# Build the PSP shelf's core, ppsspp_libretro.so, and the files it reads from
# Bios/PPSSPP (PPSSPP's assets/: the PSP's fonts in flash0, the VFPU tables,
# the game fixes in compat.ini, the system dialogs' languages and atlas).
#
# PPSSPP v1.20.4, the release ROCKNIX's libretro core (ppsspp-lr) and ArkOS's
# standalone PPSSPP pin, and the base Deadstation Portable (the Brick's PSP
# emulator) is cut from, so its speedups can come over as patches later.
# Every RK3326 system runs the PSP on PPSSPP; ROGUE OS, ROCKNIX, Knulli and
# ArkOS each run it standalone by default. ZyperOS runs its libretro core in
# Diatom, which gives a core OpenGL ES in its GPU frames (diatom/src/hw.c).
# The notes on the four systems are in this change's PR.
#
# The flags are ROCKNIX's ppsspp-lr OpenGL ES set without its Wayland:
# USING_GLES2, the one OpenGL ES build PPSSPP has (it uses OpenGL ES 3 when
# the context is 3.x, and Mesa's Mali is allowed it at this release,
# Common/GPU/OpenGL/GLFeatures.cpp), FBDEV without EGL, the libretro core.
# And ROCKNIX's two build patches as compiler flags: -Ofast
# -fno-tree-slp-vectorize, -mno-outline-atomics (the inline atomics, LL/SC
# loops on a CPU with no LSE and LSE's own where -mcpu has it). FFmpeg (the
# PSP's movies and some of its sound) is the static aarch64 build in
# PPSSPP's own ffmpeg submodule, as Knulli and ArkOS link it: plastron has no
# FFmpeg.
#
# One build for each CPU the handhelds have (config/device/<device>.mk's
# ZYDEV_CPU), each with that CPU's -mcpu, into vendor/cores-<cpu>/, which
# mk/vendor-cores.sh puts in each handheld's payload:
#   cortex-a35  the RK3326's (Pixel 2, R36S, G350), with Vulkan: Diatom runs
#               the core on PanVK there (diatom/src/vkhw.c), where Tekken 6
#               ran at 100% of its speed against 76% on OpenGL ES, and GTA
#               Vice City Stories at 95% against 72% (2026-12-20)
#   cortex-a55  the A523's (Smart Pro S), with Vulkan, not yet used: Diatom
#               offers Vulkan there once it is tried on its Mali-G57
#   cortex-a53  the A133's and the H700's (Brick, Smart Pro, RG35XX SP),
#               OpenGL ES only
# A build with Vulkan has USE_VULKAN_DISPLAY_KHR too: in a libretro build it
# is what has the core ask for a surface on Linux with no X11 or Wayland, and
# there it only asks the frontend for the one it made (VulkanContext.cpp,
# WINDOWSYSTEM_DISPLAY under __LIBRETRO__).
#
# The source is PPSSPP's git tree at the release's commit with its
# submodules, at the commits the tree records: git checks every object by its
# hash, so the commit names all of it. The build itself reads nothing from
# the network. Nineteen patches of ours, and mk/core-stamp.sh holds the core
# to them (each patch says why):
#   mk/patches/ppsspp-serialize-size.patch  the emulation thread runs again
#                                           after the core measures a state,
#                                           and is paused for the state that
#                                           follows (no state written while a
#                                           frame runs)
#   mk/patches/ppsspp-audio-thread.patch    the sound the emulation thread
#                                           mixes is no longer lost while
#                                           retro_run hands it over
#   mk/patches/ppsspp-context-null.patch    no ContextDestroy on the context
#                                           retro_unload_game deleted (every
#                                           PSP quit crashed Diatom)
#   mk/patches/ppsspp-gl-draw-range.patch   indexed draws give OpenGL their
#                                           index range, so Panfrost does not
#                                           read every draw's indices back
#   mk/patches/ppsspp-panfrost-blit.patch   framebuffer copies are blits on
#                                           Panfrost, which copies images on
#                                           the CPU after waiting for the GPU
# and four of Deadstation Portable's CPU speedups (the ARM64 code only: its
# Vulkan, its GE thread and its Brick panel code have no place in a libretro
# core on OpenGL ES), each the same results as before:
#   mk/patches/ppsspp-vertex-pairs.patch    the vertex decoder JIT decodes
#                                           two vertices a loop
#   mk/patches/ppsspp-vfpu-jit.patch        vsge, vslt, vf2i and a single
#                                           vsin, vcos or vasin compiled, not
#                                           interpreted
#   mk/patches/ppsspp-vfpu-dot.patch        the VFPU's exact dot product in
#                                           NEON
#   mk/patches/ppsspp-jit-blocks.patch      the JIT's rarely run code out of
#                                           the way of its blocks, and a
#                                           jump's dispatch in place
#   mk/patches/ppsspp-tc-float-bounds.patch the vertex decoder JIT keeps the
#                                           texture bounds for through-mode
#                                           float UVs (MotorStorm: Arctic
#                                           Edge, 2.8 to 19 frames a second)
# and the late skip the Nintendo DS has, from the same signal of Diatom's:
#   mk/patches/ppsspp-frontend-frameskip.patch
#                                           a frame the frontend will not
#                                           show (late, under frameskip=late,
#                                           or passed over in fast forward)
#                                           is left undrawn, never two in a
#                                           row (ppsspp_frontend_frameskip,
#                                           auto by default)
# and a fix of PPSSPP's own, backported:
#   mk/patches/ppsspp-boot-unload.patch     a game unloaded while it boots
#                                           joins the loader thread, so the
#                                           next PSP game starts (it failed
#                                           an assert in a resident Diatom)
# and the OpenGL ES 3 calls on the TrimUI Smart Pro and Brick, whose EGL
# (Imagination's 1.4, for the GE8300) has none of them, so every PSP game
# crashed at address 0 there:
#   mk/patches/ppsspp-gl3-frontend-procs.patch
#                                           the core asks the frontend
#                                           (hw_render.get_proc_address) for
#                                           its OpenGL ES 3 calls, not EGL
#   mk/patches/ppsspp-gl3-fallback.patch    with them missing, an ES 3
#                                           context is used as ES 2.0 (a fix
#                                           of PPSSPP's own, backported)
# and the framebuffer copy there, which that driver names
# glCopyImageSubDataEXT (its GL_EXT_copy_image), not the OES name the core
# loads, so PSP games that copy a framebuffer crashed at address 0:
#   mk/patches/ppsspp-copy-caps.patch       a copy is offered only with
#                                           GL_OES_copy_image, else it is a
#                                           blit (a fix of PPSSPP's own,
#                                           backported)
# and mk/ppsspp-copy-check.py, after cmake, refuses a tree that offers the
# copy with an extension whose call it does not load. And Vulkan in Diatom:
#   mk/patches/ppsspp-shared-swapchain.patch
#                                           the Vulkan backend's swapchain
#                                           images shared with Diatom, which
#                                           shows them with no copy; Vulkan
#                                           offered only where Diatom's
#                                           handheld draws with it
# And for the achievements:
#   mk/patches/ppsspp-memory-null.patch     no address for the PSP's memory
#                                           until the boot has mapped it (a
#                                           game with a set could crash at
#                                           its start)
#   mk/patches/ppsspp-vulkan-start-fails.patch  no device, no shared images or
#                                           no swapchain is told to Diatom,
#                                           which starts the game on OpenGL ES
# And for the two God of War games, which the RK3326 cannot keep at 60:
#   mk/patches/ppsspp-gow-half-rate.patch   a core option that has them draw
#                                           30 pictures a second
#
# In mk/cmake-cores.Dockerfile, Debian bullseye's g++ 10 and CMake.
# SOURCE_DATE_EPOCH is the release's date: the libpng PPSSPP bundles writes
# the time it was built into the core (__DATE__ and __TIME__, which GCC takes
# from it), and two builds an hour apart differed in nothing else. Checked
# as the other OpenGL ES cores are: no unversioned undefined symbol but
# OpenGL ES's and EGL's own (it would not dlopen), then against the sha256s
# here, the core's and the assets' (every file's sha256, in path order).
#
#   vendor/cores-<cpu>/ppsspp_libretro.so   one for each CPU built (and
#                                   vendor/cores/ppsspp_libretro.so removed)
#   vendor/ppsspp/                  assets/, as PPSSPP ships it; mk/payload.sh
#                                   ships it as ZyperOS/ppsspp and launch.sh
#                                   puts it in Bios/PPSSPP
#
# Usage: mk/build-ppsspp.sh [--cpu cortex-a35|cortex-a53|cortex-a55] [work dir]
#        (every CPU when --cpu is not given)
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
CPUS="cortex-a35 cortex-a53 cortex-a55"
if [ "${1:-}" = --cpu ]; then
	case ${2:-} in
	cortex-a35|cortex-a53|cortex-a55) CPUS=$2 ;;
	*) echo "build-ppsspp: --cpu takes cortex-a35, cortex-a53 or cortex-a55" >&2; exit 2 ;;
	esac
	shift 2
fi
WORK=${1:-/tmp/zyperos-ppsspp}
PIN=fa50bb1976065c4f8b1b47af227d367fe9771555   # hrydgard/ppsspp v1.20.4
EPOCH=1778934711                               # v1.20.4's commit time
# The core's sha256 for each CPU's build
SHA_A35=d0caea5e0e8937a0d78b2ad82292074ff15b8163338378b573b1c3fd44fccac9
SHA_A53=7e24b0c7619b0339e23798a54e72411546b471bb00771803da415fb156b2732b
SHA_A55=06d4d8cfe9535f76436b4d6ce23f836147db2c5f2d7767917b38602af1db0ab0
DATA_SHA=28710ec72df453e824376c055b49d33197bb91bf4245c7c2fda6b59b287f4b30
# What the libretro core builds from (OpenXR's SDK and miniupnp for their
# headers alone: Common/VR and Core/Util/PortManager.h include them on every
# platform, UPnP off). Left out: the test suite, Discord's (off), macOS's
# SDL, the web debugger's page, Android's Adreno tools and MoltenVK
SUBMODULES='libretro/libretro-common ffmpeg ext/armips ext/glslang ext/SPIRV-Cross
ext/rapidjson ext/zstd ext/cpu_features ext/rcheevos ext/naett ext/libchdr
ext/lua ext/freetype ext/nanosvg ext/aemu_postoffice ext/OpenXR-SDK ext/miniupnp'

command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
command -v git    >/dev/null || { echo "need git" >&2; exit 1; }
docker build --platform linux/arm64 -q -f "$ROOT/mk/cmake-cores.Dockerfile" -t zyperos-cmake-cores "$ROOT/mk" >/dev/null

SRC="$WORK/ppsspp"
mkdir -p "$WORK"
[ -d "$SRC/.git" ] || git clone -q --no-checkout https://github.com/hrydgard/ppsspp.git "$SRC"
git -C "$SRC" cat-file -e "$PIN^{commit}" 2>/dev/null || git -C "$SRC" fetch -q origin "$PIN"
git -C "$SRC" -c advice.detachedHead=false checkout -q --force "$PIN"
git -C "$SRC" clean -q -dffx
[ "$(git -C "$SRC" rev-parse HEAD)" = "$PIN" ] || { echo "!! PPSSPP is not at $PIN" >&2; exit 1; }
# shellcheck disable=SC2086
git -C "$SRC" submodule update -q --init --force --depth 1 --recursive -- $SUBMODULES
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-serialize-size.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-audio-thread.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-context-null.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-gl-draw-range.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-panfrost-blit.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-vertex-pairs.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-vfpu-jit.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-vfpu-dot.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-jit-blocks.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-tc-float-bounds.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-frontend-frameskip.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-boot-unload.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-gl3-frontend-procs.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-gl3-fallback.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-copy-caps.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-shared-swapchain.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-memory-null.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-vulkan-start-fails.patch"
git -C "$SRC" apply "$ROOT/mk/patches/ppsspp-gow-half-rate.patch"

GOT_DATA=$(cd "$SRC/assets" && find . -type f ! -name .git | LC_ALL=C sort |
	while IFS= read -r f; do shasum -a 256 "$f"; done | shasum -a 256 | cut -d' ' -f1)
if [ "$GOT_DATA" != "$DATA_SHA" ]; then
	echo "!! ppsspp assets sha256 $GOT_DATA, expected $DATA_SHA" >&2
	exit 1
fi

for CPU in $CPUS; do
	case $CPU in
	cortex-a53) VK=OFF ;;
	*) VK=ON ;;
	esac
	docker run --rm --platform linux/arm64 -v "$SRC:/src" -v "$ROOT/mk:/mk:ro" -e SOURCE_DATE_EPOCH="$EPOCH" \
		-e CPU="$CPU" -e VK="$VK" zyperos-cmake-cores bash -c '
set -e
FLAGS="-Ofast -fno-tree-slp-vectorize -mno-outline-atomics -mcpu=$CPU"
mkdir -p /tmp/b && cd /tmp/b
cmake /src -DCMAKE_BUILD_TYPE=Release -DLIBRETRO=ON -DFORCED_CPU=aarch64 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
	-DCMAKE_C_FLAGS="$FLAGS" -DCMAKE_CXX_FLAGS="$FLAGS" \
	-DUSING_GLES2=ON -DUSING_FBDEV=ON -DUSING_EGL=OFF \
	-DVULKAN=$VK -DUSE_VULKAN_DISPLAY_KHR=$VK -DUSING_X11_VULKAN=OFF -DUSE_WAYLAND_WSI=OFF \
	-DUSE_FFMPEG=ON -DUSE_SYSTEM_FFMPEG=OFF -DBUILD_SHARED_LIBS=OFF \
	-DANDROID=OFF -DWIN32=OFF -DAPPLE=OFF -DUSING_QT_UI=OFF -DUNITTEST=OFF \
	-DSIMULATOR=OFF -DHEADLESS=OFF -DUSE_DISCORD=OFF -DUSE_MINIUPNPC=OFF \
	> cmake.log 2>&1 || { tail -30 cmake.log >&2; exit 1; }
python3 /mk/ppsspp-copy-check.py /tmp/b || exit 1
make -j3 ppsspp_libretro > make.log 2>&1 ||
	{ grep -E -B2 -A6 "error:|Error [0-9]|undefined reference" make.log | head -60 >&2; exit 1; }
so=$(find . -name ppsspp_libretro.so | head -1)
strip --strip-unneeded $so
# Vulkan comes from the frontend (its get_instance_proc_addr), so no vk*
# call is left undefined either
Z=" (gl|egl)[A-Z]| (adler32|crc32|deflate|inflate|gz|compress|uncompress|zError|zlibVersion)"
[ "$(nm -D -u $so | grep -v " w " | grep -v "@" | grep -Evc "$Z")" = 0 ] \
  || { nm -D -u $so | grep -v " w " | grep -v "@" | grep -Ev "$Z" >&2;
       echo "!! undefined symbols - the core will not dlopen" >&2; exit 1; }
! readelf -d $so | grep -q "libGL\." || { echo "!! $so links desktop OpenGL" >&2; exit 1; }
! readelf -d $so | grep -q "libvulkan" || { echo "!! $so links the Vulkan loader" >&2; exit 1; }
cp $so /src/ppsspp_libretro-$CPU.so
'
	SO="$SRC/ppsspp_libretro-$CPU.so"
	GOT=$(shasum -a 256 "$SO" | cut -d' ' -f1)
	VAR=SHA_$(echo "${CPU#cortex-}" | tr a-z A-Z)
	eval "WANT=\$$VAR"
	if [ "$GOT" != "$WANT" ]; then
		echo "!! ppsspp ($CPU) sha256 $GOT, expected $WANT" >&2
		echo "  The toolchain image or the source changed. Verify the core, then" >&2
		echo "  update $VAR here." >&2
		exit 1
	fi
	mkdir -p "$ROOT/vendor/cores-$CPU"
	cp "$SO" "$ROOT/vendor/cores-$CPU/ppsspp_libretro.so"
	echo "  built  ppsspp for $CPU ($PIN)"
	echo "  sha256 $GOT"
done
# No build for every handheld any more: each takes its CPU's
rm -f "$ROOT/vendor/cores/ppsspp_libretro.so" "$ROOT/vendor/cores/ppsspp_libretro.stamp"
rm -rf "$ROOT/vendor/ppsspp"
mkdir -p "$ROOT/vendor/ppsspp"
( cd "$SRC/assets" && find . -type f ! -name .git | LC_ALL=C sort |
	while IFS= read -r f; do mkdir -p "$ROOT/vendor/ppsspp/${f%/*}"; cp "$f" "$ROOT/vendor/ppsspp/$f"; done )
echo "$PIN" > "$ROOT/vendor/ppsspp/.pin"
# Only what was built now: the other CPUs' cores keep the stamp of theirs
# shellcheck disable=SC2086
sh "$ROOT/mk/core-stamp.sh" write ppsspp "$ROOT/vendor" $CPUS
