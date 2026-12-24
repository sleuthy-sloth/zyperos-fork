CHECKS += check-coreopts-x
#@ slots: 1
#@ handhelds
#| X is Quit on the in-game menu's Core Settings, Player 2 and Link Cable pages, as on its rows
#| (DESIGN.md 11.28, 11.43, 11.65, 11.72): the real launcher in desk mode's dummy window with
#| Diatom's desktop build and its stub core as the NES's and the Game Boy's Gambatte, as every
#| handheld in config/handhelds (the NES's Same Buttons gives each a Player 2 row; the Link Cable as the Pixel 2 alone, the USB-C cable's joiner in desk
#| mode). Each page opens from the menu, B goes back to the menu with the game still paused, X
#| closes the page and ends the game as Quit does. Then the NES's own pick of an option with an
#| every-system default (the stub as mGBA's Super Game Boy borders, ON over OFF): the core runs it and
#| the page shows it, not the default, and Left back to the default forgets it. Then Reset Core
#| Settings: quiet with no pick, live
#| after one, A asks first (Cancel keeps it), Reset forgets the NES's row in the library and sends
#| the option's default to the running core at once. Then the same Reset with no game running, from
#| the NES shelf's own menu (quiet with no pick, live after one, A asks first, Reset forgets it), and
#| the shelf's question after a start that ended before its first frame (the stub's test setting
#| dies as the game loads): asked on Cancel, not again for the same picks, again for changed ones;
#| Reset forgets them and the game starts. And once, as the Pixel 2, the options a core hides: no
#| row, the cursor staying on the option that was changed as rows over it come and go, a hidden
#| option's pick kept, sent at the next start and forgotten by Reset

# X on the in-game menu's pages end to end (tools/coreopts-x-check.py): Diatom
# and its stub built first. Skipped without SDL2.
check-coreopts-x: native
	@if pkg-config --exists sdl2 2>/dev/null; then \
		$(MAKE) --no-print-directory -C diatom $(NATIVE_J) all stub >/dev/null && \
		python3 tools/coreopts-x-check.py; \
	else echo "check-coreopts-x: skipped, no SDL2"; fi
