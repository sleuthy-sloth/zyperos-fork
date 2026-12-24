# SPDX-License-Identifier: MIT
# bash reads this before each script a port starts (BASH_ENV, port-runtimes.sh):
# the port's patch script, and only that, runs through port-patch.sh.
if [[ ${PATCHER_FILE-} && $0 == */* && ! ${BASH_EXECUTION_STRING+x} && ( $PATCHER_FILE == *"$0" || $PATCHER_FILE == *"$0\"" ) ]]; then . /mnt/SDCARD/ZyperOS/portmaster/port-patch.sh; fi
