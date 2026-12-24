#!/usr/bin/env python3
"""Build the TrimUI Smart Pro S in Blender: the Smart Pro's body and parts.

blender --background --python design/tools/build-smartpros-model.py -- [--render]

TrimUI keeps the Smart Pro's body and layout, so this runs
design/tools/build-smartpro-model.py with --smartpros: the same script, with what
the S changes on the outside (HOME on the top edge, a shorter POWER, the
fan's exhaust and intake on the back) and its own colour, into
build/smartpros-model/ and design/handhelds/models/smartpros.glb, its poster, thumbnail
and music picture (res/readme/smartpros/systems.png and nowplaying-cassette.png on its
screen, or SMARTPROS_SCREEN).
"""
import runpy
import sys
from pathlib import Path

sys.argv.append('--smartpros')
runpy.run_path(str(Path(__file__).with_name('build-smartpro-model.py')), run_name='__main__')
