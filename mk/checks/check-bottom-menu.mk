CHECKS += check-bottom-menu
#| the bottom menu (src/ds/bottom_menu.h, DESIGN.md 11.3), what it draws written down on five
#| canvases with 0 to 3 lines and 1 to 9 rows: its foot the screen's and its corners under the
#| edge, everything in the panel and in order, the fill the cursor's row's alone, a row that does
#| nothing in another color, a value clear of its words, six rows in sight with the cursor's
#| among them and a more mark where there are others, and its rise (skips without SDL2)
check-bottom-menu:
	@if pkg-config --exists sdl2 SDL2_image SDL2_ttf 2>/dev/null; then \
		$(MAKE) --no-print-directory build-native/bottom-menu-check && ./build-native/bottom-menu-check; \
	else \
		echo "check-bottom-menu: no SDL2 here, skipped"; \
	fi

build-native/bottom-menu-check: tools/bottom-menu-check.c src/ds/bottom_menu.c src/ds/bottom_menu.h src/ds/layout.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -D_GNU_SOURCE -O1 -g $$(pkg-config --cflags sdl2 SDL2_image SDL2_ttf) -Isrc \
	      -o $@ tools/bottom-menu-check.c src/ds/bottom_menu.c -lm
