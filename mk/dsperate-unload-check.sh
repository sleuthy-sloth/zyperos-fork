#!/bin/sh
# What a DS game leaves in a built DSperate core once it is unloaded:
# tools/dsperate-unload-check.c loads the core as Diatom does, with the JIT,
# and plays a ROM it writes itself (4096 JIT blocks in a loop) six times on
# it. After each game it reads the heap in use and how much of the JIT's code
# arena is in memory: every game after the first must leave no arena page
# more than the first, and less heap than one JIT block's record. The core
# built before mk/patches/dsperate-lr-unload-jit.patch fails it: each game
# left its blocks and their code behind.
#
#   sh mk/dsperate-unload-check.sh [core.so]    default vendor/cores/dsperate_libretro.so
#
# mk/build-dsperate.sh runs it on each core it builds, before installing it.
# Compiled and run as mk/dsperate-rtc-check.sh is: the build's own image
# (dsperate-lr-cross) compiles, ubuntu:24.04 for arm64 runs it (an Arm Mac
# runs it natively, so the JIT runs). A few seconds.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SO=${1:-$ROOT/vendor/cores/dsperate_libretro.so}
IMAGE=dsperate-lr-cross

command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
[ -f "$SO" ] || { echo "no core at $SO" >&2; exit 1; }
docker image inspect $IMAGE >/dev/null 2>&1 ||
	{ echo "no $IMAGE image: mk/build-dsperate.sh builds it" >&2; exit 1; }
W=$(mktemp -d "${TMPDIR:-/tmp}/dsperate-unload.XXXXXX")
trap 'rm -rf "$W"' EXIT
cp "$SO" "$W/core.so"
docker run --rm --platform linux/amd64 -v "$ROOT:/src:ro" -v "$W:/w" $IMAGE \
	aarch64-linux-gnu-gcc -std=gnu11 -O1 -Wall -Wextra -Werror -I/src/diatom/src \
	-o /w/check /src/tools/dsperate-unload-check.c -ldl
docker run --rm --platform linux/arm64 -v "$W:/w" ubuntu:24.04 \
	/w/check /w/core.so /w
