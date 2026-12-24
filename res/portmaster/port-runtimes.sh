#!/bin/bash
# SPDX-License-Identifier: MIT
#
# The runtimes a port needs and does not have. control.txt sources this, so
# every port's start script has it.
#
# A runtime is a file in PortMaster/libs (mono-6.12.0.122-aarch64.squashfs)
# that a port mounts. PortMaster downloads the ones a port's port.json lists
# as it installs the port. That leaves two ways to be without one:
#   - the port's patch script, which makes the game's files ready at the
#     first start, uses one port.json does not list (Hotline Sanzu's needs
#     DotNet 8.0.12 and GMToolkit: nine ports in 2026-12). It ended there,
#     and the game never started;
#   - the start script mounts a listed one without looking (31 ports), and
#     the file is gone, or a copy by hand did not bring it, or half of it is
#     there from a download that was cut.
# Which moment a port needs one differs from port to port (a patched port
# needs GMToolkit no more), so nothing looks before the port starts. It is
# looked for where the port asks for it: here, as it mounts one, and before
# its patch script runs, which bash does for us with BASH_ENV
# (port-env.sh, port-patch.sh). port-runtimes.py downloads what is missing.
export BASH_ENV=/mnt/SDCARD/ZyperOS/portmaster/port-env.sh

# What a download that was killed left (the handheld turned off in the
# middle): it goes at the next port's start, whichever that is
for pm_part in "$controlfolder"/libs/.*.squashfs.part; do
  [ ! -f "$pm_part" ] || rm -f "$pm_part"
done
unset pm_part

# mount, for the port's script: a runtime that is not there, or not all of
# it, comes first. Everything else goes to the system's mount as it is.
# PortMaster's scripts run it as "$ESUDO mount FILE FOLDER", and $ESUDO is
# empty here, so the shell finds this one.
mount() {
  local pm_arg
  for pm_arg in "$@"; do
    case $pm_arg in
    */libs/*.squashfs) pm_runtime_whole "$pm_arg" || pm_runtime_fetch "$pm_arg" ;;
    esac
  done
  command mount "$@"
}

# Is the runtime $1 there, and all of it? A squashfs file says its own
# length, 8 bytes at 40; one without its last byte is a download that was cut
pm_runtime_whole() {
  local need
  [ -s "$1" ] || return 1
  need=$(od -An -tu8 -j40 -N8 "$1" 2> /dev/null)
  need=${need//[!0-9]/}
  [ "${need:-0}" -gt 0 ] || return 1
  [ -n "$(od -An -tu1 -j$((need - 1)) -N1 "$1" 2> /dev/null)" ]
}

# Download the runtime $1, and the port's others that are missing too (the
# ones its port.json lists, and its patch script's when this mount is part of
# that step), with PortMaster's own message on the screen. When it does
# not come, its message box says why, and the port ends: it cannot run. A
# name PortMaster has no download for is left to the port, as before.
pm_runtime_fetch() {
  local line why=
  while IFS= read -r line; do
    case $line in
    "say "*) pm_message "${line#say }" ;;
    "stop "*) why=${line#stop } ;;
    esac
  done < <(python3 -I /mnt/SDCARD/ZyperOS/portmaster/port-runtimes.py start \
    "${controlfolder:-/roms/ports/PortMaster}" "$1" "${GAMEDIR:-}" "$0" "${BASH_LINENO[1]:-0}")
  # Its message goes before the game draws (or the message box does):
  # PortMaster's own pm_platform_helper closes it, in every release that
  # has a window to close
  if declare -F pm_platform_helper > /dev/null; then
    pm_platform_helper "$0"
  fi
  [ -n "$why" ] || return 0
  if declare -F pm_show_error > /dev/null; then
    pm_show_error "$why"
  else
    pm_message "$why"
    sleep 6
  fi
  exit 1
}
