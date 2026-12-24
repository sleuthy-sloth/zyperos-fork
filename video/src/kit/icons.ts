/**
 * Pixel icons the videos share, drawn on a fine grid (about 20 art pixels a
 * side), lit from the left, shaded on the right, and outlined in a dark shade
 * of their own colour, not in ink: the caption band is near-black, and an ink
 * outline vanishes on it (reviewed and picked, 2026-12-18: the trophy, the
 * upright USB drive, and the padlock for a signed update over a shield; the
 * microSD card is the one zyperos.com draws, a faint circuit on its face,
 * design/tools/site-pixel-icons.py). Rows of characters, a colour each; "." is
 * clear. A video's own pixel.ts spreads KIT_ICONS into its ICONS, and its
 * icon() draws them as any other; q6 (a scale of 5 or 6 in the band) sizes them.
 */
export type KitIcon = [string[], Record<string, string>];

export const KIT_ICONS: Record<string, KitIcon> = {
  // a gold cup with handles, a star, a stem and a wooden base, outlined in its own dark gold (ink vanishes on the band)
  trophy: [[".....############.....", ".####AAAAAAAAAAAA####.", "#BBBBAAAAAAAAACCCBBBB#", "#B###AAAAAADAACCC###B#", "#B#.#AAAAADDDACCC#.#B#", "#B#.#AAAADDDDDCCC#.#B#", "#B###AAAAADADACCC###B#", "#BBBBAAAAAAAAACCCCCCC#", ".#####BBBBBBBCCC#####.", ".....#BBBBBBBCCC#.....", "......#BBBBBCCC#......", ".......#BBBBBB#.......", "........##BC##........", ".........#BC#.........", "........##BC##........", ".......#BBBBBB#.......", "......#EEEEEEEE#......", "......#FFBBBBFF#......", "......#FFFFFFFF#......", ".......########.......", "......................", "......................"],
    { "#": "#7a5208", "A": "#fff1a8", "B": "#f2c43c", "C": "#c9891c", "D": "#fffbe6", "E": "#a0643c", "F": "#7a4a2c" }],

  // a USB flash drive, upright: the silver plug and its two holes, a dark body, a lime label and light
  drive: [["....########....", "...#ABBBBBBC#...", "...#ABBBBBBC#...", "...#ADDBBDDC#...", "...#ADDBBDDC#...", "...#ABBBBBBC#...", "...#ABBBBBBC#...", "...#ABBBBBBC#...", "..##ABBBBBBC##..", ".#EEEEEEEEEEEE#.", ".#EFFFFFFFFFFG#.", ".#EFFFFFFFFFFG#.", ".#EFFFFFFFFFFG#.", ".#EFFHHHHHHFFG#.", ".#EFFIIIIIIFFG#.", ".#EFFIIIIIIFFG#.", ".#EFFIIIIIIFFG#.", ".#EFFIIIIIIFFG#.", ".#EFFIIIIIIFFG#.", ".#EFFIIIIIIFFG#.", ".#EFFFFFFFFFFG#.", ".#EFFFFFFFFFFG#.", ".#EFFFFJJFFFFG#.", ".#EFFFFFFFFFFG#.", "..#GGGGGGGGGG#..", "...##########..."],
    { "#": "#8f9396", "A": "#f1f0ea", "B": "#c9c7bc", "C": "#8f8d84", "D": "#3a3d40", "E": "#5a5e62", "F": "#3a3d40", "G": "#26282b", "H": "#dcff7a", "I": "#bef23c", "J": "#bef23c" }],

  // a microSD card: its gold contacts, the notch on its side, a circuit traced on its face
  sd: [["..##############..", ".#AAAAAAAAAAAAAA#.", ".#BCBCBCBCBCBCBB#.", ".#BDBDBDBDBDBDBB#.", ".#BDBDBDBDBDBDBB#.", ".#BDBDBDBDBDBDBB#.", ".#BDBDBDBDBDBDBB#.", ".#BBBBBBBBBBBB##..", ".#BBBBBBBBBBBB#...", ".#BBBBBBBBBBBB##..", ".#BTBTBBBBBBTBBB#.", ".#BTBTBBBBBBTBBB#.", ".#BTBTTTTTTBTBBB#.", ".#BTBBBBBBTBTBBB#.", ".#BTBBBBBBTBPBBB#.", ".#BTTTPBBBTBBBBB#.", ".#BBBBBBBBTBBBBB#.", ".#BBBBBBBBPBBBBB#.", ".#BBPTTTPBBBBBBB#.", ".#BBBBBBBBBBBBBB#.", ".#BBBBBBBBBBBBBB#.", "..##############.."],
    { "#": "#8f9396", "A": "#4a4d4b", "B": "#2b2d2c", "C": "#f2d27a", "D": "#d9a63e", "T": "#3a3d3b", "P": "#5a5e5b" }],

  // a padlock, for a signed update: the shackle, a lime body, its keyhole
  lock: [["....................", "....................", "........####........", "......##AAAA##......", ".....#AAAAAAAA#.....", "....#AAAAAAAAAA#....", "...#AAA######AAA#...", "...#AA#......#AA#...", "..#AAA#......#AAA#..", "..#AAA#......#AAA#..", "..#AA##########AA#..", ".#BBBBBBBBBBBBBBBB#.", ".#BCCCCCCCCCCCCCCD#.", ".#BCCCCCCCCCCCCCCD#.", ".#BCCCCCC##CCCCCCD#.", ".#BCCCCC####CCCCCD#.", ".#BCCCCC####CCCCCD#.", ".#BCCCCCC##CCCCCCD#.", ".#BCCCCCC##CCCCCCD#.", ".#BCCCCCC##CCCCCCD#.", ".#BCCCCCCCCCCCCCCD#.", ".#BCCCCCCCCCCCCCCD#.", ".#BDDDDDDDDDDDDDDD#.", "..################.."],
    { "#": "#3a2e08", "A": "#c9c7bc", "B": "#e2ff8a", "C": "#bef23c", "D": "#8fb82a" }],
};
