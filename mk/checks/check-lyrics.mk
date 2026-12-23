CHECKS += check-lyrics
#| a song's words (src/lyrics.h): an .lrc's lines each at its time, a line with several times sung
#| at each, its notes and its offset, a line out of order put in its place, plain words in their
#| order with their pauses, the line sung at a moment, no words is no text, a song's .lrc name

check-lyrics: build-native/lyrics-check
	@./build-native/lyrics-check

build-native/lyrics-check: tools/lyrics-check.c src/lyrics.c src/lyrics.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g \
	      -o $@ tools/lyrics-check.c src/lyrics.c
