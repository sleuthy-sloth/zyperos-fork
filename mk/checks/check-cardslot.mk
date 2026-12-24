CHECKS += check-cardslot
#| The second card slot's owner (plastron's cardslot, src/card.c): exFAT, FAT32, FAT16, ext4 and ext2
#| cards made by the real mkfs tools read as their tools say (filesystem, label, serial; an exFAT
#| label past ASCII), each dirty mark (exFAT's VolumeDirty, FAT's state byte and FAT[1]'s clean bit,
#| ext's state and a journal to replay), an empty card, NTFS and an external journal read as none;
#| the disk's add and remove and nothing else (a partition, mmcblk10, the MMC bus, udev's own); the
#| board's facts; the start's look, which takes a disk only once it opens (its partitions read);
#| the largest partition chosen; and the machine with stand-in system calls: mounted,
#| or checked first; a pull while mounted detaches it, during a check stops it; Eject done, refused
#| while busy, or kept for a check's end; Flash Drive's hold and release (a dirty card checked at the
#| release); an unreadable card still lent; a failed mount said; every write counted; each check read only
#| (-n), a damaged card (a folder's cluster free in the bitmap) read; the asked repair: refused while a file
#| is open or with no filesystem, unmounted first, then fsck -p/-a, a read-only check of what is left, the
#| mount again and both statuses said, Eject refused meanwhile, stopped when the card is pulled; a
#| mount the kernel refuses with EIO (a stock card a Mac indexed): failed with its filesystem said,
#| repaired from there with nothing to unmount, refused again after it with both statuses, mended,
#| and a repair that cannot start leaving it failed
