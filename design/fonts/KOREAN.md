# Korean UI faces

The Regular and Bold TrueType subsets retain all 11,172 modern Hangul
syllables, available jamo, and Korean UI characters. They are derived from
Noto Sans KR v2.002 and named ZyperOS Korean UI. See OFL-NotoSansKR.txt for
the license and korean-fonts.json for the exact source and output hashes.

To regenerate with the licensed variable font and fontTools, run
`python3 design/tools/korean-font.py /path/to/NotoSansKR-VF.ttf`. The fontTools
dependency is build-only; the runtime opens the committed TrueType files.
