CHECKS += check-lyrrun
#| Get Lyrics' run (src/lyrrun.h) against a network that answers by script: words found written beside
#| the song as its .lrc, a 404 and an instrumental said to the caller and no failure, a song with its
#| own file asked about by nobody, the gap between requests, a 429 given its time once and stopping the
#| run the second time, three failures in a row stopping it as no network

check-lyrrun: build-native/lyrrun-check
	@./build-native/lyrrun-check

build-native/lyrrun-check: tools/lyrrun-check.c src/lyrrun.c src/lyrrun.h src/lyrfetch.c src/rajson.c src/urlenc.c src/atomic.c FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g -Isrc \
	      -o $@ tools/lyrrun-check.c src/lyrrun.c src/lyrfetch.c src/rajson.c src/urlenc.c src/atomic.c
