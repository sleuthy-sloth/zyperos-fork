# SPDX-License-Identifier: GPL-3.0-only
"""The Pillow a generator's committed files are drawn with, for the
generators whose files are drawn text (design/tools/genbootslow.py,
genfirststart.py, genloading.py, genclosed.py).

Another Pillow draws other pixels at the letters' edges with the same
widths: the R36S Plus's slow start strips came from one and the drift check
failed until they were drawn again (2026-12-13). So each generator names the
Pillow its files are drawn with (its DRAWN_WITH: Pillow's version and those
of Raqm, HarfBuzz and FreeType, which lay out and draw the text), and with
another it writes nothing and says which it needs. The Makefile runs each
with PYIMG, the Python whose Pillow has Raqm. A move to another Pillow is a
generator's DRAWN_WITH changed and every file of it drawn again, in one
commit.
"""
import sys


def this_pillow():
    """This Python's Pillow as a DRAWN_WITH says one"""
    import PIL
    from PIL import features

    def v(name):
        try:
            return features.version(name) or "none"
        except (AttributeError, ValueError):
            return "none"
    return "Pillow %s, Raqm %s, HarfBuzz %s, FreeType %s" % (
        PIL.__version__, v("raqm"), v("harfbuzz"), v("freetype2"))


def other(tool, drawn_with, what):
    """None with drawn_with's Pillow, else why not (tool: its make target)"""
    have = this_pillow()
    if have == drawn_with:
        return None
    return ("%s: %s: these files are drawn with %s, and this Python's is %s (%s): make %s uses the "
            "Makefile's PYIMG, the Python whose Pillow has Raqm; a move to another Pillow changes the "
            "tool's DRAWN_WITH and draws every file again" % (tool, what, drawn_with, have, sys.executable, tool))
