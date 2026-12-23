CHECKS += check-mp4sleep
#| MP4's Sleep Timer (src/mp4sleep.h): a timed one due once at its time, its minutes left rounded up,
#| the clock wrapping under it; End of Song due in the song's last moments and never before, waiting
#| through a song changed by hand; nothing due with nothing playing

check-mp4sleep: build-native/mp4sleep-check
	@./build-native/mp4sleep-check

build-native/mp4sleep-check: tools/mp4sleep-check.c src/mp4sleep.c src/mp4sleep.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -O1 -g -o $@ tools/mp4sleep-check.c src/mp4sleep.c
