CHECKS += check-n64-crc32
#| ParallelN64's CRC-32 of each texture with the CPU's CRC32 instructions
#| (`mk/patches/parallel-n64-crc32-armv8.patch`) gives the table's sums: the patch is one hunk
#| with both files whole, its side before is the pinned core's own file, the build script
#| applies it and the core is stamped with it, and `tools/n64-crc32-check.c`, built with both
#| sides, holds every length from 0 to 600 bytes at 16 alignments to a CRC-32 made a bit at a
#| time. On an aarch64 computer the side after runs the instructions; elsewhere it is the table
#| again and the check says so

check-n64-crc32:
	@sh tools/n64-crc32-check.sh
