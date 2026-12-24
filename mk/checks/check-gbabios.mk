CHECKS += check-gbabios
#| a Game Boy Advance game's resume by the BIOS it was made with (src/gbabios.h): the checksum and
#| PC mGBA keeps in a state read back from Diatom's file (packed with LZ4 or not), none from another
#| core's state or a Game Boy one; the card's gba_bios.bin as mGBA loads it (16 KB, branch vectors,
#| not the broken one); and what a resume needs by mGBA's own rule, the BIOS it was made with for
#| the run or the game from its save

check-gbabios: build-native/gbabios-check
	@./build-native/gbabios-check

build-native/gbabios-check: tools/gbabios-check.c src/gbabios.c src/gbabios.h src/statepeek.c src/statepeek.h \
                            diatom/src/statefile.c diatom/src/statefile.h diatom/vendor/lz4/lz4.c FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -O1 -g -Idiatom/vendor/lz4 \
	      -o $@ tools/gbabios-check.c src/gbabios.c src/statepeek.c diatom/src/statefile.c diatom/vendor/lz4/lz4.c
