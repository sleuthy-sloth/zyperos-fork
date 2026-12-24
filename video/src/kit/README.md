# The video kit

Parts the ZyperOS videos share, made for the 1.1.2 videos (`src/r112`, the
r/SBCGaming and YouTube video, and `src/r36-112`, the R36S 1.1.2 video) and
kept here so the next video starts from them. Every part draws in the pixel
style of the R36S and TrimUI launch videos (`src/r36s`, `src/trimui`).

| File | What it is |
|---|---|
| `hands.ts` | The handhelds ZyperOS runs on, in pixel art at one art pixel a millimetre: the Pixel 2 and R36S (the R36S video's sprites), the Brick and Smart Pro (the TrimUI video's), and the G350, RGB20S, Brick Pro, RG35XX SP, R36S Plus, R36H, R46H and R36H Pro Max drawn the same way from their `src/device/<id>_model.c` millimetres, keys and colours; the Smart Pro S is the Smart Pro in its yellow. `HANDS[id]` gives the sprite, its size and its screen's rectangle. |
| `shelves.ts` | The handhelds on pixel shelves: the night wall, shelf boards, `rowSlots` (a row spread evenly at one scale, a hop per handheld), `put`, `screenOf` (where to lay the handheld's own home), centred names. |
| `icons.ts` | Pixel icons for the caption band: the trophy, the microSD card, the upright USB drive and the padlock (a signed update). Outlined in their own dark shade, as an ink outline vanishes on the band. A video's `pixel.ts` spreads `KIT_ICONS` into its `ICONS`. |
| `songs.ts` | Every song a ZyperOS video has used, measured: the file in `public/music/`, the artist and license, the tempo, bar 0, the level, the length in bars and the sections, and the cuts made from them (Interstellar Fleet 1's long cut, 2:21, and short cut, 67 s). `BEAT(song)` is a beat in frames. |

## Using it in a new video

1. Copy the closest video's folder (`src/r112` for a room with two handhelds,
   `src/r36-112` for the R36S room), rename the composition and register it in
   `Root.tsx`, as `video/README.md` says for each.
2. Pick a song from `songs.ts` (or measure a new one with the skill's
   `measure_track.py`, add it to `songs.ts` and to `scripts/prepare-assets.sh`)
   and lay the scenes on its sections, every scene whole bars.
3. For handhelds on shelves, use `rowSlots` and `put`, and lay each one's home
   over `screenOf(slot)`: `img/hh/home-<id>.png`, shot with the host build as
   `build-native/zyperos --shot OUT.png --theme light --status '10:08 24h batt=82'
   --device <id> --home spotlight --phase 3200` on the takes' card
   (`video/footage/card.py`'s `env_for`, with `.last` on the PlayStation).
4. A handheld not in `hands.ts`: draw its sprite there from its model file
   (`video/device/flat-dump.c` prints each model's flat drawing as JSON:
   body, glass, screen, keys and sticks in millimetres from the body's middle,
   up positive), and add it to `HANDS`.
5. 1.1.2's own screens that need stand-ins (Sync's devices, the second card,
   the R36S's light) are taken from `tools/i18n-shots.py`'s shots by
   `footage/r112-shots.py`; add a take there by the shots' names.
   `ZYPEROS_SHOT_SYNC_PEER` names the other handheld on Sync's pages.

## What Tarik asked of these videos (2026-12-18)

- Every handheld in pixel art, never a 3D render.
- Pixel icons readable at the band's size; a picture that reads as a blob goes.
- The devices first, but short: the poster's handhelds hop from the first
  frame, and the whole device part stays under 5 s.
- Words that fit the pixel font: it draws a 2 like an 8 and a Z like a 2
  ("Multiplayer", not "Player 2"); use the launcher's own font (`res/fonts/menu.ttf`,
  loaded as `ZyMenu`) for small words, and the real lockup for the name.
- A thumbnail for a vertical video keeps every word in the middle 9:16 band
  (a YouTube Short shows only that).
