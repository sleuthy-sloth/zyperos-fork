#!/bin/sh
# A DS state's BIOS, as the launcher reads it (src/dsbios.h), against a built
# DSperate core: tools/dsperate-bios-check.c loads the core as Diatom does,
# boots a ROM it writes itself with no dumps and with made-up ones, and holds
# the launcher's reading of each state (packed as Diatom packs it) and of the
# card to the core's, and its refusals to the core's own.
#
#   sh mk/dsperate-bios-check.sh [core.so]    default vendor/cores/dsperate_libretro.so
#
# mk/build-dsperate.sh runs it on each core it builds, before installing it.
# Compiled and run as mk/dsperate-state-check.sh is. A few seconds.
set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SO=${1:-$ROOT/vendor/cores/dsperate_libretro.so}
IMAGE=dsperate-lr-cross

command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
[ -f "$SO" ] || { echo "no core at $SO" >&2; exit 1; }
docker image inspect $IMAGE >/dev/null 2>&1 ||
	{ echo "no $IMAGE image: mk/build-dsperate.sh builds it" >&2; exit 1; }

W=$(mktemp -d "${TMPDIR:-/tmp}/dsperate-bios.XXXXXX")
trap 'rm -rf "$W"' EXIT
cp "$SO" "$W/core.so"
docker run --rm --platform linux/amd64 -v "$ROOT:/src:ro" -v "$W:/w" $IMAGE \
	aarch64-linux-gnu-gcc -std=gnu11 -O1 -Wall -Wextra -Werror -I/src/diatom/src -I/src/diatom/vendor/lz4 \
	-o /w/check /src/tools/dsperate-bios-check.c /src/src/dsbios.c /src/src/statepeek.c /src/diatom/src/statefile.c \
	/src/diatom/vendor/lz4/lz4.c -ldl
docker run --rm --platform linux/arm64 -v "$W:/w" ubuntu:24.04 /w/check /w/core.so /w
