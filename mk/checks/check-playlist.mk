CHECKS += check-playlist
#| MP4's playlists (src/playlist.h): an .m3u8 line as a song of the card and a song as its line, a
#| list written and read back, a computer's .m3u with notes, backslashes and a path off the card, the
#| favorites kept apart, and the names a playlist's file can have

check-playlist: build-native/playlist-check
	@./build-native/playlist-check

build-native/playlist-check: tools/playlist-check.c src/playlist.c src/playlist.h src/atomic.c FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g \
	      -o $@ tools/playlist-check.c src/playlist.c src/atomic.c
