CHECKS += check-dl-music
#@ slots: 1
#| MENU > Downloads' music lane on a card of music alone (src/musicdl.h), the real launcher headless
#| against an LRCLIB of the check's own: the Music row counts 0 covers and 2 lyrics, A on Download runs
#| the lane alone to its end, the song's words are beside it as its .lrc and the other song is
#| remembered, each asked about once; after it nothing is left, and with Music off nothing is asked
#| (passed over on a machine with no network; needs SDL2)

check-dl-music: native
	@python3 tools/dl-music-check.py
