#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A built FreeJ2ME-Plus, its core and its Java app, held to what a save state
# asks of it (tools/freej2me-states-check.c, mk/patches/freej2me-plus-
# states.patch): the app lets go of what a saved process cannot hold, and the
# game plays on after, its clock as if no time went by. The saving itself is
# CRIU's, on a handheld's kernel. The game is mk/freej2me-repeat-check.sh's
# KeyProbe, built and run the same way (its header says how).
#
#   sh mk/freej2me-states-check.sh [core.so] [app.jar] [runtime.tar.gz]
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SO=${1:-$ROOT/vendor/cores/freej2me_plus_libretro.so}
JAR=${2:-$ROOT/vendor/freej2me/freej2me_plus-lr.jar}
RT=${3:-$ROOT/vendor/freej2me/freej2me_plus_runtime_linux-arm64.tar.gz}
WORK=${WORK:-/tmp/zyperos-j2me}
IMAGE=zyperos-flycast2021
NAME=${FREEJ2ME_CHECK_NAME:-zy-freej2me-states-check}

for f in "$SO" "$JAR" "$RT"; do
	[ -f "$f" ] || { echo "freej2me-states-check: no $f" >&2; exit 1; }
done

# The JDK mk/build-freej2me.sh pins, read from it so there is one pin
pin() { sed -n "s/^$1=//p" "$ROOT/mk/build-freej2me.sh" | head -1; }
JDK=$(pin JDK)
JDK_SHA=$(pin JDK_SHA)
JDK_URL=$(pin JDK_URL | sed "s#\$JDK#$JDK#")
mkdir -p "$WORK"
[ -f "$WORK/$JDK" ] || curl -sSfL -o "$WORK/$JDK" "$JDK_URL"
got=$(shasum -a 256 "$WORK/$JDK" | cut -d' ' -f1)
[ "$got" = "$JDK_SHA" ] || { echo "freej2me-states-check: $JDK sha256 $got, expected $JDK_SHA" >&2; exit 1; }

docker image inspect $IMAGE >/dev/null 2>&1 ||
	docker build --platform linux/arm64 -q -f "$ROOT/mk/flycast2021.Dockerfile" -t $IMAGE "$ROOT/mk" >/dev/null

# The system directory as a card's Bios/ holds them, and a save directory
W=$(mktemp -d "${TMPDIR:-/tmp}/freej2me-states-check.XXXXXX")
trap 'rm -rf "$W"' EXIT
mkdir -p "$W/sys" "$W/save"
cp "$SO" "$W/core.so"
cp "$JAR" "$RT" "$W/sys/"
docker run --rm --platform linux/arm64 --name "$NAME" -v "$ROOT:/src:ro" -v "$W:/w" \
	-v "$WORK/$JDK:/jdk.tar.gz:ro" $IMAGE timeout 300 sh -c '
set -e
mkdir -p /tmp/jdk /w/kp
tar -xzf /jdk.tar.gz -C /tmp/jdk --strip-components=1
/tmp/jdk/bin/javac -nowarn --release 8 -Xlint:-options -cp /w/sys/freej2me_plus-lr.jar -d /w/kp \
	/src/tools/freej2me-repeat-check/KeyProbe.java
printf "%s\n" "MIDlet-1: KeyProbe, , KeyProbe" "MIDlet-Name: KeyProbe" "MIDlet-Vendor: ZyperOS" \
	"MIDlet-Version: 1.0" "MicroEdition-Profile: MIDP-2.0" "MicroEdition-Configuration: CLDC-1.1" > /w/manifest
/tmp/jdk/bin/jar cfm /w/KeyProbe.jar /w/manifest -C /w/kp .
gcc -std=gnu11 -O1 -Wall -Wextra -Werror -I/src/diatom/src \
	-o /w/check /src/tools/freej2me-states-check.c -ldl
# The app keeps its settings and its log in freej2me_system/ under the
# directory it starts in: here, so the log is there to read when it fails
cd /w
/w/check /w/core.so /w/sys /w/save /w/KeyProbe.jar ||
	{ echo "  the app'"'"'s log (freej2me_system/FreeJ2ME.log):"; tail -25 /w/freej2me_system/FreeJ2ME.log 2>/dev/null; exit 1; }'
