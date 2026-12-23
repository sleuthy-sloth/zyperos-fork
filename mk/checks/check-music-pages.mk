CHECKS += check-music-pages
#@ slots: 1
#| MP4's music pages walked on the real launcher (DESIGN.md 11.92): desk mode's dummy window on the
#| README's media card against check-pico8-mp4's stand-in daemon: SELECT opens the Library, Artists an
#| artist and an album, A on a song plays the album from it, Up on Now Playing shows its words from
#| the .lrc file beside it, X's Play Next puts a song after the one
#| playing, Down on Now Playing opens Up Next, SELECT closes one screen alone, Y makes a favorite kept
#| in Music/Playlists/Favorites.m3u8 that Playlists lists, and B leaves to the home
#| The Sleep Timer in Details turns from Off to End of Song, Playlists' Menu Music plays that folder's songs,
#| MENU on a page of the Library is MP4's menu, and Search finds songs by the words typed

check-music-pages: native
	@python3 tools/music-pages-check.py
