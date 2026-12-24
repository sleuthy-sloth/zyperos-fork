# design/

Everything of ZyperOS's design, in one place: the rules, the tokens, the
fonts, the sounds, Zyper and the lettering, the icons and pixel art, the
system art, the handhelds' models, the other pictures, the mock kit, and the
generators that make the rest from them.

No other folder keeps a design file by hand. Each part of ZyperOS takes what
it needs from here when it is built, and what it needs at another size or
under another name from `export/`, which `make design` writes.
`make check-design-files` fails on a copy kept anywhere else.

## What is here

| Folder | What it holds | Made by |
|---|---|---|
| `DESIGN.md` | the rules: principles, canvas, color, type, space, shape, motion, sound, Zyper, every component | by hand; its generated tables by `tools/designdef.py` |
| `tools/` | every design generator (below) | by hand |
| `fonts/` | Lexend (`menu.ttf`, `title.ttf`, and `web/`, the site's), the Chinese, Japanese and Korean cuts, Caveat (`hand.ttf`), their licences | as they come; the cuts by `tools/cjkfont.py` and `tools/korean-font.py` |
| `sounds/` | the interface sounds, one folder a voice | `tools/gensounds.py`, from the tones in `tools/designdef.py` |
| `brand/` | Zyper's head, the lockup (dark and light), the wordmark, the square icon, Zyper's photo | `tools/genzyper.py`, from `tools/zyperdef.py`; the photo as it is |
| `pixel/` | every sprite drawn on cells: glyphs, toys, things, ranks, and the palette | by hand, as text (its README says the format); drawn by `tools/pixelart.py` |
| `systems/original/` | the system and folder art: sources, animations, the PortMaster art in `utility/` | by hand; packed by `tools/systemart-original-pack.py` |
| `systems/system-icons/` | the launcher's atlases and stills | `tools/systemart.py` (`make system-art`) |
| `handhelds/models/` | each handheld's 3D model, poster, thumbnail and music screen | `tools/build-*-model.py` (Blender) and the launcher's own shots |
| `illustrations/` | Zyper from the side, Zyper saying thank you (the picture on Stripe's payment page), the loading loop, the boot and first start, the tutorial's Home previews, the PICO-8 art, Singles' cover | `tools/genzyperside.py`, `genzyperthanks.py`, `genloading.py`, `genboot.py`, `genfirststart.py`, `genbootslow.py`, `genclosed.py`, `genpico8-art.py`, `gensingles.py`; the previews by `make tour-previews` |
| `platforms/` | the logos of the systems ZyperOS Installer runs on, one color, on the download page | from Simple Icons (CC0 1.0); `windows.svg` by hand |
| `mock/` | the browser kit design labs are built on | `tokens.js` by `tools/designdef.py`; the rest by hand |
| `export/` | the pictures at the sizes and names each part wants (below) | `tools/export.py` (`make design`) |

## export/

`tools/export.py` draws these from the sources, fresh at each size (never a
bitmap resized), so every cell lands on whole pixels. `make design` writes
them; `make check-design-export` fails when one is stale, missing or extra.

| Folder | What | Sizes |
|---|---|---|
| `export/web/art/` | `lockup.webp`, `lockup-light.webp`, `lineup.webp`, `favorites.webp` | whole pictures at their own size, no pixel lost |
| `export/web/` | `lockup.png`, `lockup-light.png` | 162 x 46 at 1x (the site header's width), `@2x`, `@3x` |
| `export/web/` | `zyper.png`, Zyper's head | 90 x 87 at 1x (the PIN gate's box, as `res/web/zyper*.svg`), `@2x`, `@3x` |
| `export/web/` | `wordmark.png` | 110 x 31 at 1x (the word in the 1x lockup), `@2x`, `@3x` |
| `export/web/glyphs/`, `toys/` | every glyph and toy in `pixel/`, as masks (black with alpha, for `mask-image` over `currentColor`) | 1 px a cell (glyphs) and 2 px a cell (toys) at 1x, `@2x`, `@3x` |
| `export/web/ranks/`, `things/` | every rank and thing in `pixel/`, outlined, in color | 2 px a cell (ranks) and 3 px a cell (things) at 1x, `@2x`, `@3x` |
| `export/android/res/drawable-*/` | `zyper_lockup.png`, the word dark; `drawable-night-*` the word white | 56 dp tall (the About screen): mdpi, hdpi, xhdpi, xxhdpi, xxxhdpi (1, 1.5, 2, 3, 4 times) |
| `export/android/res/drawable-*/` | `zyper_lockup_small.png`, the same two | 40 dp tall (the header), at the same densities |

The Android build adds `export/android/res` to its resources; a web page asks
for `name.png` with `srcset` naming `name@2x.png 2x, name@3x.png 3x`.

## Generated files kept where a part reads them

A few files have to sit inside the part that reads them, because that part
is served or built from its own folder alone. They are written from the
sources here, never by hand, and their check fails when they differ:

| File | Written by | Why it is there |
|---|---|---|
| `src/design.h`, `src/ds/layout.h` | `tools/designdef.py` | the launcher's tokens in C |
| `diatom/port/design.h` | `tools/designdef.py` | plastron builds Diatom from `diatom/` alone |
| the token blocks in `res/web/app.css`, `res/web/play/play.css`, `portal/public/board/board.css`, `installer/ui/style.css`, `android/.../values*/design.xml`, `android/.../ui/Design.kt` | `tools/designdef.py` | each page's and app's own stylesheet |
| `res/web/*.svg` (Zyper, the mark, the icon) | `tools/genzyper.py` | the File Transfer page is served from `res/web` |
| `src/zypermark.h`, `src/hudglyphs.h`, `src/systemart_data.h` | `tools/genzyper.py`, `tools/genhudglyphs.py`, `tools/systemart.py` | the launcher draws them from C |

## Changing something

1. Change the source here (a token in `tools/designdef.py`, a sprite in
   `pixel/`, Zyper in `tools/zyperdef.py`...).
2. Run its generator: `make design` for the tokens and the exports, or the
   one its row above names.
3. `make check-design check-design-export check-design-files` and the generator's own check.

The launcher's device paths do not follow this folder: `mk/payload.sh` puts
each file where the handheld reads it (`res/sounds`, `res/loading`,
`system-icons`, the fonts beside the launcher).
