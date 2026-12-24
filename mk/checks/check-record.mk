CHECKS += check-record
#| a screen recording end to end (tools/record-check.py): the real launcher in desk mode's dummy
#| window, Diatom with its stub core and an encoder (zyrec where this computer has FFmpeg and x264, else
#| Diatom's stand-in). On the Pixel 2 MENU and L1 held start one, the pill gets its words from the
#| launcher, held again they save it into Screenshots/SNES under the game's name and the pop-up says
#| so; a press is a screenshot; in a system not on the list the hold is the screenshot and the pop-up
#| says why; what a power-off left of one is off the card. The Brick records too, and its log line has
#| the size and the game's speed; on a card with no encoder, as on a handheld with no list, the
#| screenshot is at the press. With the capture on the card too, over a source made here, the hold in a
#| system not on the list records the whole screen into the game's folder, and one that runs is ended by
#| the hold in the next game, on the list or not (skips without SDL2)
check-record:
	@if pkg-config --exists sdl2 SDL2_image SDL2_ttf 2>/dev/null; then \
		$(MAKE) -s -f mk/native.mk && $(MAKE) -s -C diatom PORT=desktop all stub build/desktop/fakerec && \
		{ ! pkg-config --exists $(ZYREC_PKGS) || $(MAKE) -s build-native/zyrec build-native/zycap-fake; } && \
		python3 tools/record-check.py; \
	else echo "check-record: skipped, no SDL2"; fi
.PHONY: check-record
