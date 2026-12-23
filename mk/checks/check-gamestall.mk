CHECKS += check-gamestall
#| a game whose emulator stopped, recorded where it stopped (src/gamestall.h): Diatom's CPU time
#| unchanged for 10 s while its game runs said once, never for one that moves, started again after
#| an unreadable look; utime and stime read past a name with spaces and parentheses; the record of
#| each thread, its state, wchan and kernel stack, then sysrq w, against a /proc of its own

check-gamestall: build-native/gamestall-check
	@./build-native/gamestall-check

build-native/gamestall-check: tools/gamestall-check.c src/gamestall.c src/gamestall.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -O1 -g \
	      -o $@ tools/gamestall-check.c src/gamestall.c
