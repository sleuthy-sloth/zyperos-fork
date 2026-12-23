# SPDX-License-Identifier: GPL-3.0-only
"""The R36S family's boards as drawings, for the Devices page: what an owner
sees with the back cover off, and above all where the print is. Each is made
here from shapes, from what the boards' photos show (the list of them, and what
each gave, is in the pull request): no photo is copied. A board with no good
photo has no drawing.

    svg(kind, lines)          the board, its print as `lines`
    KINDS                     the boards there are
    of(slug, typed)           the board of a handheld page, for what was typed

The real boards are black (the Y3506 dark blue) with white print, gold pads
and silver stick modules, and so are these."""
import html

W, H = 200, 300

# What differs from board to board. Positions are in the drawing's own units,
# 200 by 300, the handheld's top up.
KINDS = {
    # The genuine R36S, as the V12: two memory chips left of the Rockchip chip, the print at the bottom
    "v12": dict(mask="#17191b", ram=[(30, 42, 34, 24), (30, 70, 34, 24)], soc=(72, 44, 50, 50), pmic=(138, 50, 24, 24),
                top="pads", prints=[("bottom", "bold")], esd=True, labels=True, says=["R36S-V12", "2023-08-18", "2429"]),
    # The V21 and V22: the print at the top too, gold dashes along the top edge, a WIFI box at the lower left
    "v21": dict(mask="#17191b", ram=[(30, 50, 34, 23), (30, 77, 34, 23)], soc=(72, 52, 48, 48), pmic=(138, 58, 24, 24),
                top="dashes", prints=[("top", "bold"), ("bottom", "small")], wifi=True, labels=True, says=["R36S-V21", "2024-12-18"]),
    # A clone with the V12's print: one memory chip
    "v12clone": dict(mask="#17191b", ram=[(30, 54, 34, 30)], soc=(72, 44, 50, 50), pmic=(138, 50, 24, 24),
                     top="pads", prints=[("bottom", "bold")], esd=True, labels=True, says=["R36S-V12", "2023-08-18", "2452"]),
    # G80C-MB and G80CA-MB: one memory chip, narrower below the side buttons, thin print on two lines
    "g80": dict(mask="#17191b", ram=[(38, 46, 30, 26)], soc=(74, 42, 46, 46), pmic=(140, 50, 22, 22), step=True,
                top="hole", prints=[("bottom", "thin")], marks=(24, 206), spk=True, labels=True, says=["G80CA-MB", "V1.2-20250422"]),
    # Y3506: dark blue, the memory right of the Rockchip chip, the print under the speaker
    "y3506": dict(mask="#141b2a", ram=[(128, 40, 36, 23), (128, 67, 36, 23)], soc=(76, 42, 46, 46), pmic=(36, 50, 22, 22),
                  top="none", prints=[("middle", "thin")], lcd=True, says=["Y3506_V05_20251215", "2551"]),
}

SILK, GOLD, CHIP, METAL, PLUG, RIBBON, ACCENT = "#f1f2ec", "#d2a548", "#0a0b0c", "#b7babd", "#e8e6de", "#d98a2e", "#bef23c"


def of(slug, typed=""):
    """The board to draw for a handheld's page and what was typed, or None"""
    t = typed.upper().replace(" ", "")
    if slug == "r36s":
        return "v12" if "V12" in t else "v21" if "V21" in t or "V22" in t else None
    return {"r36s-v12-clone": "v12clone", "g80ca-mb": "g80", "r36s-clones": "y3506"}.get(slug)


def esc(t):
    return html.escape(t, quote=True)


def svg(kind, lines=None, style="solid", mark=True):
    """lines: the print, a line each (the name first). style: solid, as the
    board looks, or line, an outline on the page's own ground. mark: a ring
    round the print"""
    k, solid = KINDS[kind], style == "solid"
    lines = lines or k["says"]
    ink = SILK if solid else "currentColor"
    out = []
    add = out.append

    def box(x, y, w, h, r=0, fill="none", stroke="none", sw=1.2, extra=""):
        add('<rect x="%g" y="%g" width="%g" height="%g" rx="%g" fill="%s" stroke="%s" stroke-width="%g"%s/>' % (x, y, w, h, r, fill, stroke, sw, extra))

    def part(x, y, w, h, r, fill, edge=None):
        """A part: its own color on the board, an outline in the line style"""
        box(x, y, w, h, r, fill if solid else "none", (edge or "none") if solid else ink, 1 if solid else 1.3)

    def text(x, y, s, size, weight=600, anchor="middle", fill=None, extra=""):
        add('<text x="%g" y="%g" font-size="%g" font-weight="%d" text-anchor="%s" fill="%s" font-family="Lexend,sans-serif"%s>%s</text>'
            % (x, y, size, weight, anchor, fill or ink, extra, esc(s)))

    # The board: on the G80 boards it is narrower below the side buttons
    lo = 22 if k.get("step") else 15
    path = ("M25 10H175Q185 10 185 20V%s H%d V236 H142 V292 H58 V236 H%d V%s H15 V20 Q15 10 25 10Z"
            % ("98" if k.get("step") else "236", 200 - lo, lo, "98" if k.get("step") else "236"))
    add('<path d="%s" fill="%s" stroke="%s" stroke-width="%g" stroke-linejoin="round"/>'
        % (path, k["mask"] if solid else "none", "#4d5359" if solid else ink, 1.5 if solid else 1.8))
    # Screw holes
    for x, y in ((25, 21), (175, 21), (lo + 9, 116), (191 - lo, 116)):
        add('<circle cx="%g" cy="%g" r="3.4" fill="%s" stroke="%s" stroke-width="1.3"/>' % (x, y, "#0c0d0e" if solid else "none", "#6d7278" if solid else ink))
    # Along the top edge
    if k["top"] == "pads":
        for x in (40, 58, 76, 112, 130, 148):
            part(x, 17, 13, 5, 1, GOLD)
        add('<circle cx="100" cy="19.500" r="3.2" fill="none" stroke="%s" stroke-width="1.6"/>' % (GOLD if solid else ink))
    elif k["top"] == "dashes":
        add('<path d="M38 15H162" fill="none" stroke="%s" stroke-width="2.4" stroke-dasharray="9 6"/>' % (GOLD if solid else ink))
    elif k["top"] == "hole":
        add('<circle cx="100" cy="19" r="3.4" fill="none" stroke="%s" stroke-width="1.8"/>' % (GOLD if solid else ink))
    # The side keys: volume on the left edge, power and reset on the right
    for x in (11, 182):
        for y in (48, 70):
            part(x, y, 7, 12, 1.5, METAL)
    # The memory, the Rockchip chip in its white frame, and the power chip
    for x, y, w, h in k["ram"]:
        part(x, y, w, h, 2, CHIP, "#3b4045")
    x, y, w, h = k["soc"]
    box(x - 3, y - 3, w + 6, h + 6, 2, "none", ink, 1)
    part(x, y, w, h, 2, CHIP, "#3b4045")
    text(x + w / 2, y + h / 2 + 2.4, "RK3326", 6.5, 500, fill="#8d9399" if solid else ink)
    x, y, w, h = k["pmic"]
    part(x, y, w, h, 2, CHIP, "#3b4045")
    # The screen's connector with its ribbon, and the circle printed beside it
    if k.get("lcd"):
        text(100, 100, "MIPI/LVDS_LCD", 5.5, 500)
    part(76, 104, 52, 9, 1.5, PLUG)
    part(83, 115, 38, 14, 2, RIBBON)
    add('<circle cx="151" cy="110" r="14" fill="none" stroke="%s" stroke-width="1"/>' % ink)
    # The serial pads
    if k.get("labels"):
        for i, s in enumerate(("GND", "RX", "TX", "VCC")):
            add('<circle cx="%g" cy="%g" r="1.9" fill="%s"/>' % (lo + 10, 127 + i * 6.5, GOLD if solid else ink))
            text(lo + 15, 129 + i * 6.5, s, 5, 600, "start")
    # Four keys in a row
    for x in (30, 68, 120, 158):
        part(x, 151, 12, 12, 2, "#26292c", METAL)
    # The speaker in its opening, and its wire to its plug
    box(62, 170, 76, 42, 21, "#0a0b0c" if solid else "none", "#3b4045" if solid else ink, 1.2)
    add('<circle cx="100" cy="191" r="12.500" fill="%s" stroke="%s" stroke-width="1.2"/>' % ("#c5c8cb" if solid else "none", "none" if solid else ink))
    add('<path d="M90 188C78 206 120 218 132 198S150 182 152 182" fill="none" stroke="%s" stroke-width="1.5" stroke-linecap="round"/>' % ("#d0403c" if solid else ink))
    part(150, 177, 12, 9, 1.5, PLUG)
    if k.get("spk"):
        text(171, 185, "SPK", 6.5, 500)
    # The battery's plug
    part(lo + 9, 182, 18, 10, 1.5, PLUG)
    text(lo + 18, 201, "BAT", 7.5 if not k.get("marks") else 9, 600 if not k.get("marks") else 500)
    if k.get("marks"):  # the small approval marks
        x, y = k["marks"]
        for i, w in enumerate((30, 24, 34)):
            add('<path d="M%g %gh%g" stroke="%s" stroke-width="1.1" opacity=".7"/>' % (x + 8, y + 5 + i * 4, w, ink))
    if k.get("wifi"):
        add('<path d="M24 226h7v-9h6v9h6v-9h6" fill="none" stroke="%s" stroke-width="1.6"/>' % (GOLD if solid else ink))
        text(70, 226, "WIFI", 9, 700, extra=' font-style="italic"')
    if k.get("esd"):
        add('<path d="M64 230l8-13 8 13z" fill="none" stroke="%s" stroke-width="1.2" stroke-linejoin="round"/>' % ink)
    # The stick modules in the lower corners, and their plugs
    for x in (15, 147):
        part(x, 240, 38, 44, 3, METAL, "#8d9195")
        add('<path d="M%g 255h38M%g 269h38M%g 240v44M%g 240v44" fill="none" stroke="%s" stroke-width=".9" opacity=".7"/>'
            % (x, x, x + 12.7, x + 25.3, "#7d8185" if solid else ink))
    part(60, 246, 9, 7, 1.2, PLUG)
    part(131, 246, 9, 7, 1.2, PLUG)
    # The ports along the bottom
    add('<circle cx="100" cy="284" r="4.6" fill="%s" stroke="%s" stroke-width="1.2"/>' % ("#0a0b0c" if solid else "none", "#3b4045" if solid else ink))
    text(80, 288, "OTG", 4.2, 600)
    text(120, 288, "DC", 4.2, 600)
    # The print: the loudest thing here. Each line is set to a width this
    # knows (textLength), whatever font draws it, so the ring always holds it
    for where, look in k["prints"]:
        y = {"top": 27, "middle": 226, "bottom": 252}[where]
        small, per = look == "small", .58 if look == "thin" else .64
        shown = lines[:1] if small else lines
        rel = [1 if i == 0 else .74 for i in range(len(shown))]
        room = {"top": 112, "middle": 124, "bottom": 50}[where]
        size = 5.4 if small else min(11 if look == "bold" else 9.5, room / (per * max(len(s) * f for s, f in zip(shown, rel))))
        step = size * 1.12
        wide = max(len(s) * f for s, f in zip(shown, rel)) * size * per
        if mark and not small:
            box(100 - wide / 2 - 4.5, y - size - 3, wide + 9, step * len(shown) + 5, 4, "none", ACCENT if solid else "currentColor", 1.8)
        for i, (s, f) in enumerate(zip(shown, rel)):
            text(100, y + i * step, s, size * f, ((700 if look == "bold" else 400) if i == 0 else 500),
                 extra=' textLength="%.1f" lengthAdjust="spacingAndGlyphs" data-line="%d" data-per="%.2f" data-max="%.1f"'
                 % (len(s) * size * f * per, i, size * f * per, wide))
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" role="img" aria-label="%s">%s</svg>'
            % (W, H, esc(" ".join(lines)), "".join(out)))
