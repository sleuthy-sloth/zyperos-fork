# Pixel 2 product asset

`pixel2.glb` is the website's static product model. It uses the supplied GKD
Pixel II dimensioned drawing (63 x 81 x 17 mm body) and matching six-view
reference. It is a visual reconstruction, not manufacturer CAD or a printable
part. Controls and screw heads extend beyond the body dimensions.

The rear pixel logo traces the supplied drawing, including its connected
frame and detached square.

The model includes a cut screen recess, cross-shaped D-pad bore, round button
bores, separate plastic caps, unequal shoulder keys with thin rear lips,
rounded outer corners and open lower cutouts, a round
three-dot MENU key, a separate diagonal POWER key, a two-ended volume rocker,
a card slit with a finger scallop, bottom ports, and fourteen recessed rear grooves. Material primitives separate green
anodized aluminium, plastic, glass, steel, markings and battery lenses.

## Rebuild

With Blender 5.2:

```sh
blender --background --python-exit-code 1 --python design/tools/build-pixel2-model.py -- --render
```

The script writes:

- `design/handhelds/models/pixel2.glb`: self-contained glTF 2.0, metres, Y up, front +Z.
  No compression decoder or external textures are required.
- `design/handhelds/models/pixel2-poster.webp`: transparent fallback render using the same
  rest pose and the `systems.png` screenshot. Every poster is WebP: its alpha
  lossless, its colours at quality 90, about a twentieth of the PNG's bytes.
- `design/handhelds/models/pixel2-thumb.png`: a quarter of the poster, for its card in Made for yours.
- `design/handhelds/models/pixel2-music.png`: the launcher's Now Playing in the Cassette look,
  `res/readme/nowplaying-cassette.png`, on the same product.
- `build/pixel2-model/pixel2.blend`: editable parts, materials and studio setup.
- `build/pixel2-model/{front,back,left,right,top,bottom,hero,music}.png`: review renders.

The GLB combines the housing and controls into material primitives to reduce
render calls. The Blender scene keeps each part separate. Its named `Screen`
mesh has 4:3 UVs; `site/pixel2.js` supplies the screenshot texture at runtime.

The preview uses a perspective camera and a slow turntable rotation. The
camera is 3.7 times the handheld's longest side from its middle, the same
camera as the launcher's tutorial handheld, the poster, thumbnail and music
renders, and the videos' handhelds (DESIGN.md 11.10, "One camera"). A turned
handheld's near side is larger than its far side. The six review renders stay
orthographic, to compare with the drawings.
A full turn takes about 42 seconds after a gentle speed ramp. The first turn
adds a small tilt over 1.4 seconds. Fixed studio lights and narrow reflection
strips create a moving glint on the metal. The model does not orbit or bob.
Hover, drag, and visible keyboard focus pause the turn and screenshot changes.
Dragging and the arrow keys rotate the product. The turn resumes from that
angle, with a gentle speed ramp, after pointer or keyboard focus leaves.
Touch release also resumes the turn unless visible keyboard focus remains.
There is no automatic return to the rest pose after user input.
Reduced motion and the page's Pause motion control stop all automatic motion.
Hidden pages and off-screen canvases stop it too. Each stop keeps the current
angle. Manual rotation remains available while automatic motion is off.
One animation loop controls the turn and the four-second screenshot changes.
The loop starts when the model becomes visible, including after a later scroll.
When automatic motion stops, rendering only occurs after input or resize.
The first screen always shows `systems.png` before the other screens load.

## Review

Compare all six face renders to the supplied orthographic drawings. Check
screen and control positions before evaluating lighting. On the right, the
three-dot circle is MENU; the black capsule below it is POWER. Check both
shoulder projections: thin lips at the rear, deeper wraps on the outer sides.
L1/R1 use a 3.1 mm outside corner radius and a 0.7 mm inside corner radius.
The curved housing pockets follow their L-shaped outlines with 0.2 mm clearance.
Each shoulder keeps a 2.6 mm main pad, then steps down underneath to a
1.25 mm rear lip over the last 1.8 mm of depth. L1/R1 also use the thinner
rear lip along the outer arm. The ledge is abrupt, with only a 0.12 mm
molded edge break. It is not a gradual thickness taper.
The case retains its original shape. The generator checks the underside
height on both sides of the step for all four caps before exporting.
L2/R2 use 0.81 mm upper corner radii and 0.405 mm lower corner radii.
Each L2/R2 cap is 7.4 mm wide and 9.6 mm deep. L1/R1 follow the longer outer
arms in the supplied photo reference.
The [TortOS Pixel 2 manual](https://tortos.games/manual#pixel-2) and its rear
photo supply the shoulder shape reference. The generator creates original
geometry; it does not copy the reference model or its photo textures.
On the left, check both chevrons, the vertical TF CARD label and finger scallop.
On the bottom, check separate diagonal speaker slots, both ports and screw crosses. Check the hero on
both website backgrounds, then check desktop and phone layouts, drag,
keyboard operation, and the fallback with WebGL unavailable. A Blender render
proves the asset's appearance in that renderer, not browser lighting parity.

Rebuild the poster when the model, rest pose, or `systems.png` changes. The
regular static site build copies the checked-in assets without requiring
Blender:

```sh
sh mk/site.sh
```

## The page's handhelds

The landing page shows the handhelds in `site/devices.json`; `mk/site_devices.py`
builds the page's parts for them, and `make check-site-devices` builds the page
with made-up ones added. Each handheld here has its `.glb`, its poster, a
quarter-size thumbnail for its card in Made for yours (`<id>-thumb.png`) and the music
section's picture (`<id>-music.png`, the poster's pose with its own Now Playing,
in the Cassette look, on the screen), all written by its `tools/build-<id>-model.py`.

ZyperOS Installer shows the same handhelds, with the same files: its Handheld
step's cards show each poster, the chosen card and the side after it the
`.glb` through `site/pixel2.js`. `installer/tools/design-files.py` copies
them, `site/pixel2.js` and `site/devices.json` into `installer/ui/3d` before
every build of the installer; nothing there is kept in git.

Every script lights the product the same way: Blender's own studio light
(`studio.exr`, Poly Haven's studio_small_01, CC0) for its reflections, the
area lights for clean highlights, and a broad softbox behind the camera that a
metal face mirrors back. The colours are the makers' own, sampled from their
product photos: the Pixel 2's green face `#9bba4d` (GKD's six-view, as its
sellers show it), the Brick's purple `#564f78` (TrimUI's photo on trimui.com).
On the page, three.js lights the `.glb` with its own studio, and each
handheld's `model.studio` in `site/devices.json` (reflections, a tone on the
colours, the softbox, the clear coat) holds its face near that colour.
Those values are set for three.js 0.187.0, the version in `site/index.html`'s
import map and in `installer/ui/vendor/three`. A new three.js can light the
same values differently (r181's reflections are lighter, r183 moved the room):
after an update, set them again until each face, light and dark, matches the
old version's.

## TrimUI Brick

`brick.glb`, `brick-poster.webp` and `brick-thumb.png` are the TrimUI Brick, built by
`tools/build-brick-model.py` from the published outline (73.2 x 109.9 mm; 11.8
deep above the back ledge, 19.9 below) and the key places measured for `src/device/brick_model.c`, the numbers it
draws the launcher's own Brick with. The product images those were measured on are reference
only: nothing is traced from them, and none of TrimUI's marks is on the model.
It is the purple Brick: the shell and keys purple, F1 and F2 light grey, as
TrimUI's photo shows them. Its shell is plastic, so no metal: a satin finish
under a clear coat gives it its highlights.

```sh
blender --background --python-exit-code 1 --python tools/build-brick-model.py -- --render
```

The poster uses the Pixel 2 poster's pose, studio and scale (8.807 px a
millimetre), 800 x 1100 for the taller Brick, with `res/readme/brick/systems.png`
on its screen. Its `Screen` mesh has the same 4:3 UVs; `site/pixel2.js` draws
the Brick's own captures on it.

## R36S

`r36s.glb`, `r36s-poster.webp` and `r36s-thumb.png` are the R36S, built by
`tools/build-r36s-model.py` from the maker's product sheet (80 x 119 x 35 mm,
the sticks included) and the key places measured on straight-on photos of a
real one for `src/device/r36s_model.c` (`docs/devices/r36s.md` names them).
The photos are reference only: nothing is traced from them, and no maker's
mark is on the model. It is a visual reconstruction, not CAD: every number
the script marks GUESS was not measured, and a caliper's number replaces it.
It is the white R36S of the maker's product photos: a white shell, glossy
black keys and d-pad, A B X Y's letters in their four colours, the sticks
as Nintendo Switch-style sticks in light grey rings (a black collar, the
cap with a raised rim and a dished top, as the Smart Pro's), the seam under the glass, the grille's dot
and the microphone's hole, one volume rocker, the ribs down the sides' lower
part, the panel and the ribbed grip on the back, and the shoulders, the
R36S family's caps (below). 1.1.1 is its first release.

```sh
R36S_SCREEN=SHOT.png blender -t 4 --background --python-exit-code 1 --python tools/build-r36s-model.py -- --render
```

The poster's screen is `res/readme/r36s/systems.png`, the Pixel 2 poster's
home as the R36S draws it (`tools/readme-shots.py`'s `systems` shot with its
DEVICE set to `r36s`); `R36S_SCREEN` puts another 1024x768 shot there. The video's
straight-on render: `blender --background build/r36s-model/r36s.blend
--python video/device/render-device.py -- OUT_DIR 2000`, which writes
`r36s-front.png` and its `.json` at the Pixel 2's and the Brick's 22 px a
millimetre.

## TrimUI Smart Pro

`smartpro.glb`, `smartpro-poster.webp`, `smartpro-thumb.png` and
`smartpro-music.png` are the TrimUI Smart Pro, built by
`design/tools/build-smartpro-model.py` from the published outline (188 x 80 x 17
mm) and the key places measured on the line drawing in TrimUI's user manual,
the numbers `src/device/smartpro_model.c` and `src/tourdevice.c`'s Smart Pro
art draw the launcher's own Smart Pro with. The drawing is reference only:
nothing is traced from it, and none of TrimUI's marks is on the model. Like
the launcher's art, the body is one block with rounded ends, r 27: its back's
grips are not measured, so they are not drawn. Its screen is 113.3 x 63.7 mm,
16:9; its `Screen` mesh's UVs fill it, and `site/pixel2.js` draws a picture of
any shape into it whole. It is the black Smart Pro, sampled from a seller's
product photo of it (Data Frog's listing of the original Smart Pro, which
came in white, black and grey): the shell dark grey (`#333333` on its flat
face), the keys darker (`#1f1f1f`) with their letters raised in the same
plastic, the caps dark grey, the sticks' light rings frosted white. The shoulders' heights and depths and
the sticks' shape are measured on TrimUI's six-view product image (the white
Smart Pro, 5.54 px a millimetre): L and R 1 mm proud down the corner, L2
and R2 no taller but triggers reaching behind the back, and Switch-style
sticks, a cap 11.6 across with a raised rim and a dished top on a collar.

```sh
blender --background --python-exit-code 1 --python design/tools/build-smartpro-model.py -- --render
```

The poster uses the Pixel 2 poster's pose, studio and scale (8.807 px a
millimetre), 1720 x 880 for the wide Smart Pro, with
`res/readme/smartpro/systems.png` (1368 x 768, the launcher's 16:9 canvas)
on its screen, or `SMARTPRO_SCREEN`.

## BatleXP G350

`g350.glb`, `g350-poster.webp`, `g350-thumb.png` and `g350-music.png` are the
BatleXP G350, built by `tools/build-g350-model.py` from the published outline
(81 x 128 x 22 mm; 14.5 mm deep above the back ledge, 22.0 mm below) and the
key places measured on orthographic six-view product images (4.0 px/mm front,
1.61 px/mm sides and back) for `src/device/g350_model.c` (`docs/devices/g350.md`).
The images are reference only: nothing is traced from them, and no maker's mark
or vendor logo is on the model. It is a visual reconstruction, not CAD: every
number the script marks GUESS was not measured on the orthographic images, and
a caliper measurement replaces it.

It is the DMG retro grey BatleXP G350 (`#c5bdb3` on its flat face): warm grey
plastic shell with the asymmetric curved Game Boy-style bottom-right corner
(`r = 12.5 mm`) and six diagonal speaker slots, recessed screen bezel groove,
circular grooves framing the charcoal D-pad and A/B/X/Y diamond (glossy black
X and Y, glossy burgundy A and B, white letters), small round M button level
with X, angled SELECT and START pills with printed labels below them, dual
concave analog sticks in molded circular dish wells, left volume rocker and
TF2 slot, right POWER pill, round RESET button and TF1 slot, top USB-C port,
two LED lenses and 3.5 mm jack, bottom centered USB-C port surround, and
the R36S family's four shoulder caps (below) flanking the central arch above three
horizontal grip ribs, six recessed screws and a plain upper back plate.

```sh
G350_SCREEN=SHOT.png blender -t 4 --background --python-exit-code 1 --python tools/build-g350-model.py -- --render
```

The poster uses the Pixel 2 poster's pose, studio and scale (8.807 px a
millimetre), 880 x 1280 for the 128 mm tall G350 (`frame_mm = 145.33`), with
`res/readme/g350/systems.png` on its screen (or `G350_SCREEN`), and
`res/readme/g350/nowplaying-cassette.png` for `g350-music.png`.

## TrimUI Smart Pro S

`smartpros.glb`, `smartpros-poster.webp`, `smartpros-thumb.png` and
`smartpros-music.png` are the TrimUI Smart Pro S. TrimUI keeps the Smart
Pro's body and layout (187.4 x 79.8 x 17.2 mm published, the Smart Pro's
188 x 80 x 17 within the model's precision), so `design/tools/build-smartpros-model.py`
runs `design/tools/build-smartpro-model.py` with `--smartpros`: the same body and
parts, with what the S changes on the outside. Those are measured on
TrimUI's six-view product image of the yellow Smart Pro S (5.54 px a
millimetre, the Smart Pro's six-view's scale) and on the key test picture in
its firmware 1.0.1, which is the Smart Pro's own drawing with one key added
(4.24 px a millimetre), the numbers `src/device/smartpros_model.c` draws the
launcher's Smart Pro S with:

- HOME, a round key 4.1 across on the top edge, its middle 20.8 mm left of
  the body's, between POWER and the USB-C port, as proud as POWER;
- POWER, 9.0 long, its middle 35.7 mm left (the Smart Pro's six-view shows
  its own 10.6 long);
- the fan's exhaust on the back under the top edge: two rows of round holes
  1.6 across and 2.2 apart, 12 over 13, their middle 38.9 mm right of the
  body's as the front faces you, 7.6 and 9.6 under the top edge;
- its intake lower on the back, under the exhaust, about (39.2, -1.1) and 24
  across. On the S its slots are cut in three discs that draw TrimUI's mark,
  which no model here carries: the model has one disc of slots with the
  three's area, 19.7 across.

Everything else is the Smart Pro's: TrimUI's key test pictures of the two
are one drawing but HOME, and the S's six-view shows the triggers reaching
as far behind the back. It is the yellow Smart Pro S of that image,
`#f5b34a` on its flat face below the glass, the keys, shoulders and d-pad
black, the sticks' caps dark grey in light grey rings. The posters' studio
and its AgX view wash a bright yellow toward white whatever the coat, so the
shell is `f0a000`, the photo's hue at full colour, and the poster's face
comes out about `#e8be86`, the nearest it keeps (`SMARTPROS_SHELL` sets
another). On the page its `model.studio` (less of the studio's reflections
and its softbox, a lighter tone, almost no clear coat) puts the face at
about `#e7bc54`, the nearest three.js keeps to the photo's with that shell.
The images are reference only: nothing is traced from them, and none of
TrimUI's marks is on the model.

```sh
blender --background --python-exit-code 1 --python design/tools/build-smartpros-model.py -- --render
```

The poster uses the Smart Pro's pose, studio and scale, 1720 x 880, with
`res/readme/smartpros/systems.png` on its screen (or `SMARTPROS_SCREEN`), and
`res/readme/smartpros/nowplaying-cassette.png` for `smartpros-music.png`.

## Powkiddy RGB20S

`rgb20s.glb`, `rgb20s-poster.webp`, `rgb20s-thumb.png` and `rgb20s-music.png`
are the Powkiddy RGB20S, built by `tools/build-rgb20s-model.py` from its
listings (120 x 83 x 20.8 mm) and the places `src/device/rgb20s_measures.h`
gives the launcher's own drawing of it, each with the published picture it
comes from: a review's photo of its front straight down, scaled row by row
by the body's 83 mm, and the maker's pictures of its back, its right side
straight on and its top straight on. The
pictures are reference only: nothing is traced from them, and no maker's mark
is on the model. It is a visual reconstruction, not CAD: every number the
script marks GUESS was not measured, and a caliper's number replaces it.

It is the black RGB20S of the maker's pictures (the orange one is a tiger
print): a black shell, light grey keys and d-pad with A B X Y's letters
moulded in their caps, the glass from near the top edge, the two sticks
under it on black bases (the R36S's sticks: a collar, the cap with a raised
rim and a dished top), the speaker's two columns of three slots between
them, SELECT and START round with their words over them, FN under them a
crescent, flat on top and round below, the d-pad and A B X Y low on the
face; on the left side POWER, the reset key and the TF2-GAME slot, on the
right the volume rocker, the TF1-OS slot and the Wi-Fi switch; DC, the jack
and OTG on the bottom edge. Its side is the right side's picture: the thin
part 14.1 deep, the grip 22.5, and between them, just over the middle, the
back curving in, the R36S family's cove; over it the four shoulders side by
side (L1 and R1 outside), the family's caps (below).

```sh
RGB20S_SCREEN=SHOT.png blender -t 4 --background --python-exit-code 1 --python tools/build-rgb20s-model.py -- --render
```

The poster uses the Pixel 2 poster's pose, studio and scale (8.807 px a
millimetre), 880 x 1200 for its 120 mm (`frame_mm = 136.25`, the R36S's),
with `res/readme/rgb20s/systems.png` on its screen (or `RGB20S_SCREEN`), and
`res/readme/rgb20s/nowplaying-cassette.png` for `rgb20s-music.png`. Its captures are
the R36S's (the same 640x480 screen, keys and words) but `controls-tab.png`,
which shows its own drawing.

## R36S Plus

`r36splus.glb`, `r36splus-poster.webp`, `r36splus-thumb.png` and
`r36splus-music.png` are the R36S Plus, built by
`tools/build-r36splus-model.py` from the measures of the launcher's own
drawing of it, `src/device/r36splus_measures.h`, which the script reads: an
inch tape on a tester's unit, and photos of it from every side beside an R36S.
The photos are reference only: nothing is traced from them, and no maker's
mark is on the model (the label on its back is blank). The same words on GUESS
hold.

It is that tester's yellow one with black keys and red stick caps, the colours
of the maker's own pictures too. What the drawing leaves out is in the script:
the back's swell behind each pair of shoulder keys (24.2 deep, where the thin
part is 13.9 and the grip 20.2) with the trough between them, the battery's
ribbed cover and its catch, the card slots, and the ports. All four corners
are 5.8 round, by the maker's straight view; the drawing's 3.0 at the top is a
guess.

```sh
blender -t 4 --background --python-exit-code 1 --python tools/build-r36splus-model.py -- --render
```

The poster is 960 x 1370 (`frame_mm = 155.55`), the same pose, studio and
scale, with `res/readme/r36splus/systems.png` on its square screen (or
`R36SPLUS_SCREEN`), and `res/readme/r36splus/nowplaying-cassette.png` for
`r36splus-music.png`. The posters' AgX view washes the yellow out, so the
shell is `c08000` in the model and comes out near the photos'
(`R36SPLUS_SHELL` and `R36SPLUS_STICKS` set others: `ecece8` and `121315` are
the white one).

## R36H

`r36h.glb`, `r36h-poster.webp`, `r36h-thumb.png` and `r36h-music.png` are the
R36H, built by `tools/build-r36h-model.py` from the measures of the launcher's
own drawing of it, `src/device/r36h_measures.h`, which the script reads from
there: an inch tape and straight photos of a tester's unit (board
HL-R36H-V21). The photos are reference only: nothing is traced from them, and
no maker's mark is on the model. It is a visual reconstruction, not CAD: every
number the script marks GUESS was not measured, and a caliper's number
replaces it.

It is that unit's green, drawn solid: the unit's shell is clear, and what
shows through it is not modelled. Black keys and sticks, SELECT and START with
leaning sides, L1 and R1 round the corners; on the back the two rubber pads,
the battery cover's line and its slanting stripes.

```sh
blender -t 4 --background --python-exit-code 1 --python tools/build-r36h-model.py -- --render
```

The poster uses the Smart Pro's pose, studio and scale, 1480 x 800
(`frame_mm = 90.83`), with `res/readme/r36h/systems.png` on its screen (or
`R36H_SCREEN`), and `res/readme/r36h/nowplaying-cassette.png` for
`r36h-music.png`. The posters' AgX view washes the green out, so the shell is
`00694f` in the model and comes out near the photos' (`R36H_SHELL` and
`R36H_KEYS` set others).

## R46H

`r46h.glb`, `r46h-poster.webp`, `r46h-thumb.png` and `r46h-music.png` are the
R46H, built by `tools/build-r46h-model.py` from
`src/device/r46h_measures.h`, which the script reads: the maker's straight
view of its front, 5.778 px a millimetre at 162 mm, and published photos of
one beside an R36H. Nobody has measured one with a tape or calipers yet. The
pictures are reference only: nothing is traced from them, and no maker's mark
is on the model. The same words on GUESS hold.

It is the white one of the maker's picture with black keys: the grips' steps
on its top and bottom edges and 1.7 of depth more behind them, the volume
rocker, one speaker slot under each grip, and a plain back with four screws.

```sh
blender -t 4 --background --python-exit-code 1 --python tools/build-r46h-model.py -- --render
```

The poster is 1640 x 880 (`frame_mm = 99.92`), the same pose, studio and
scale, with `res/readme/r46h/systems.png` on its screen (or `R46H_SCREEN`;
`R46H_SHELL` and `R46H_KEYS` set other colours).

## R36H Pro Max

`r36hpromax.glb`, `r36hpromax-poster.webp`, `r36hpromax-thumb.png` and
`r36hpromax-music.png` are the R36H Pro Max, built by
`tools/build-r36hpromax-model.py` from its listings (172 mm across, a 4.2 in
4:3 screen) and the places `src/device/r36hpromax_measures.h` gives the
launcher's own drawing of it, which the script reads from there: the maker's
six straight views at that width, 3.552 px a millimetre. The pictures are
reference only: nothing is traced from them, and no maker's mark is on the
model. It is a visual reconstruction, not CAD: every number the script marks
GUESS was not measured, and a caliper's number replaces it.

It is the white one with red keys: a white shell with a wide curve at each
top corner and a rounder one at the bottom, the sides bowed between them, and
two grips behind it with a knurl on their outer side; the glass in the
middle, SELECT and START round beside its top corners, the d-pad and A B X Y
(each letter in its own colour) level with each other, a stick in a pale well
under each, five leaning slots under each stick, and the light beside the
glass. L1 and L2, R1 and R2 are bands round the top corners, one behind the
other, their names moulded in; POWER, the reset key, VOL-, VOL+ and the round
FN each sit in a shallow bed on the top edge; DC, TF1-OS, the jack, TF2-GAME
and OTG are on a plate on the bottom edge. The back has the row of vents, the
lattice of grooves and four screws.

```sh
R36HPROMAX_SCREEN=SHOT.png blender -t 4 --background --python-exit-code 1 --python tools/build-r36hpromax-model.py -- --render
```

The poster uses the Smart Pro's pose, studio and scale, 1720 x 880
(`frame_mm = 99.92`), with `res/readme/r36hpromax/systems.png` on its screen
(or `R36HPROMAX_SCREEN`), and `res/readme/r36hpromax/nowplaying-cassette.png`
for `r36hpromax-music.png`. The posters' AgX view washes a bright red toward
pink, so the keys are `9a0a10` in the model and come out near the picture's
red (`R36HPROMAX_KEYS` and `R36HPROMAX_SHELL` set others).

## TrimUI Brick Pro

`brickpro.glb`, `brickpro-poster.webp`, `brickpro-thumb.png` and
`brickpro-music.png` are the TrimUI Brick Pro (TG4040), built by
`tools/build-brickpro-model.py` from TrimUI's dimension picture (86 x 130 x
22 mm) and the places `src/device/brickpro_measures.h` measures on TrimUI's
six straight views at one scale, the numbers the launcher's own drawing of
it takes (`src/device/brickpro_model.c`). The views are reference only:
nothing is traced from them, and none of TrimUI's marks is on the model. It
is a visual reconstruction, not CAD: every number the script marks GUESS was
not measured, and a caliper's number replaces it.

It is the light grey Brick Pro of TrimUI's views: the Brick's two blocks,
larger, the thin part 12.0 deep and the grip to 22.0 under a ledge at z 5.3;
the glass nearly the whole top of the face, the d-pad and A B X Y under it
with F1 and F2 lit between them, the two sticks in light rings under those,
MENU, SELECT and START along the bottom between the two dot grilles; VOL+,
VOL- and HOME on the left side, the slide switch and POWER on the right; on
the ledge L1 and R1 outside, L2 and R2 beside the USB-C housing; the light
bar on the top edge, and ribs across the grip's back.

```sh
BRICKPRO_SCREEN=SHOT.png blender -t 4 --background --python-exit-code 1 --python tools/build-brickpro-model.py -- --render
```

The poster uses the Pixel 2 poster's pose, studio and scale (8.807 px a
millimetre), 880 x 1280 for its 130 mm (`frame_mm = 145.33`), with
`res/readme/brickpro/systems.png` on its screen (or `BRICKPRO_SCREEN`), and
`res/readme/brickpro/nowplaying-cassette.png` for `brickpro-music.png`. Its captures
are the Brick's (the same 1024x768 screen, its words and MENU) but
`controls-tab.png`, which shows its own drawing.

## Anbernic RG35XX SP

`rg35xxsp.glb`, `rg35xxsp-poster.webp`, `rg35xxsp-thumb.png` and
`rg35xxsp-music.png` are the Anbernic RG35XX SP as a hand holds it, its lid
standing open at 135 degrees and the whole SP leant back 50 degrees, built by `tools/build-rg35xxsp-model.py` from Anbernic's listing (8.9 x 8.5 x
2.7 cm closed) and the places `src/device/rg35xxsp_measures.h` gives the
launcher's own drawing of it, each with the published picture it comes from:
Anbernic's six views of the silver SP, all to one scale (4.99 px a mm by the
listing's 89 mm), and its product sheet's line drawing, which names each key
and port. The pictures are reference only: nothing is traced from them, and
no maker's mark is on the model. It is a visual reconstruction, not CAD:
every number the script marks GUESS was not measured, and a caliper's number
replaces it.

It is the silver SP of the maker's pictures: the base 17.8 deep, and the lid
8.4 deep standing in front of the base's face when open flat, as the side
views show it; the hinge a barrel across the front between them, the lid
turned about its axis 45 degrees toward the front (`LID_OPEN`), and then the
whole SP turned 50 degrees about its left-right axis, its bottom toward the
viewer (`HOLD`): the glass faces the camera nearly square, leant back 5
degrees, and the base's face shows every key at 50. In the lid
the glass over the 3.5 in screen; on the base the d-pad and A B X Y in round
shallow wells, MENU in a ring over them, the speaker's sixteen holes between
the wells, SELECT and START in rings at the bottom with their words over
them, and the two indicator lights at the right edge; on the left side the
volume key, on the right POWER and RESET; L1 L2 R2 R1 on the base's top
behind the lid with USB-C and mini HDMI between them; the headphone jack and
the two card slots on the bottom edge; the battery cover and its screws on
the back.

```sh
RG35XXSP_SCREEN=SHOT.png blender -t 4 --background --python-exit-code 1 --python tools/build-rg35xxsp-model.py -- --render
```

The poster uses the Pixel 2 poster's pose, studio and scale (8.807 px a
millimetre), 1040 x 1500 (`frame_mm = 170.31`) for its 152 mm tall as
held, with
`res/readme/rg35xxsp/systems.png` on its screen (or `RG35XXSP_SCREEN`), and
`res/readme/rg35xxsp/nowplaying-cassette.png` for `rg35xxsp-music.png`. Its captures
are its own (`DEVICE=rg35xxsp tools/readme-shots.py --art`): the R36S's
640x480 screen and canvas, its own battery icon and its own drawing on
`controls-tab.png`.

## The R36S family's shoulders

The R36S, the BatleXP G350 and the Powkiddy RGB20S share one shoulder key
design, and their three scripts build it from `tools/model_shoulders.py`:
numbers measured on a CAD model of a whole R36S (84 x 130 x 27.5 mm), sliced
across, nothing of it copied. Each key is a curved plate 3 mm thick lying
over the step from the grip to the thin part: its top end goes into the
body at the thin part's back, its free lower end rests just over the grip's
top, its crest 6.4 mm proud of the curve under it, and seen against its back
it is a shield, flat at the top end and a half circle at the lower one, as
wide as the key. On the RGB20S the back curves in under it as the
reference's does (its cove, 13.5 mm tall); on the R36S's and the G350's
models, whose backs step at once, the plate follows that cove scaled to
their step. Each case keeps its own measured places and widths for the four.
