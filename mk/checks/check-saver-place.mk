CHECKS += check-saver-place
#@ slots: 1
#@ handhelds
#| the screensaver's cover never under its two boxes and its snap over the whole screen (DESIGN.md
#| 11.37, src/saver.h's saver_art_place and saver_fit), read off the real launcher's frames: tall,
#| wide and square covers and 4:3, 16:9 and tall snaps on every handheld in
#| `config/handhelds`, the tall cover and the 4:3 snap in every language and both themes, with a long name in the
#| game's box (needs Pillow)
