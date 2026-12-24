CHECKS += check-checksync
#| no check flushes the disks of the computer it runs on: the `sync` its scripts find does nothing
#| (`tools/checkbin/sync`, first in every check's PATH), and the launcher and the updater as a
#| computer builds them have their own (`tools/hostsync.c`); the handhelds' builds have neither
#| (`tools/checksync-check.sh`)

check-checksync: build-native/zyperos-update
	@CC="$(CC)" sh tools/checksync-check.sh
