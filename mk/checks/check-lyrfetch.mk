CHECKS += check-lyrfetch
#| a song's words from LRCLIB (src/lyrfetch.h): the request as a URL, its names escaped and its album
#| and length only where known, and the words out of a reply as LRCLIB gives one: the synced before
#| the plain (and read as an .lrc), an instrumental, a reply with no words, a 404's body

check-lyrfetch: build-native/lyrfetch-check
	@./build-native/lyrfetch-check

build-native/lyrfetch-check: tools/lyrfetch-check.c src/lyrfetch.c src/lyrfetch.h src/lyrics.c src/rajson.c src/urlenc.c FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g \
	      -o $@ tools/lyrfetch-check.c src/lyrfetch.c src/lyrics.c src/rajson.c src/urlenc.c
