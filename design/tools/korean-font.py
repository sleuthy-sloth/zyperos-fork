#!/usr/bin/env python3
"""Build static Korean Regular/Bold faces from a licensed Noto Sans KR VF.

python3 design/tools/korean-font.py /path/to/NotoSansKR-VF.ttf
Needs fontTools; the output fonts are shipped, no runtime dependency.
"""
import hashlib
import json
import sys
from pathlib import Path

from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from fontTools import subset

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import i18n


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    source = Path(sys.argv[1])
    chars = set(range(0x20, 0x180)) | set(range(0xAC00, 0xD7A4))
    for lo, hi in ((0x1100, 0x11FF), (0x2000, 0x206F), (0x3000, 0x318F),
                   (0xA960, 0xA97F), (0xD7B0, 0xD7FF), (0xFF00, 0xFFEF)):
        chars.update(range(lo, hi + 1))
    errors = []
    for string in i18n.parse(errors):
        for value in string.text.values():
            for text in value if isinstance(value, tuple) else (value,):
                chars.update(map(ord, text or ''))
    if errors:
        raise SystemExit('\n'.join(errors))
    for _, name, _, _ in i18n.LANGS:
        chars.update(map(ord, name))
    metadata = {'source_sha256': hashlib.sha256(source.read_bytes()).hexdigest(),
                'source_url': 'https://github.com/notofonts/noto-cjk', 'faces': {}}
    for name, weight in [('ko-menu.ttf', 400), ('ko-title.ttf', 700)]:
        font = TTFont(source)
        font = instantiateVariableFont(font, {'wght': weight}, inplace=True)
        options = subset.Options()
        options.hinting = False
        options.layout_features = ['kern', 'ccmp', 'ljmo', 'vjmo', 'tjmo']
        options.name_IDs = ['*']
        options.name_legacy = True
        options.name_languages = ['*']
        sub = subset.Subsetter(options=options)
        sub.populate(unicodes=chars)
        sub.subset(font)
        for record in font['name'].names:
            if record.nameID in (1, 4, 6, 16, 17):
                family = 'ZyperOS Korean UI'
                style = 'Regular' if weight == 400 else 'Bold'
                text = {1: family, 4: family + ' ' + style,
                        6: 'ZyperOSKoreanUI-' + style, 16: family, 17: style}[record.nameID]
                record.string = text.encode(record.getEncoding())
        font['head'].modified = 3406620153  # stable timestamp, not build wall clock
        font.recalcTimestamp = False
        path = ROOT / 'design/fonts' / name
        font.save(path)
        check = TTFont(path)
        cmap = check.getBestCmap()
        assert 'fvar' not in check and check['OS/2'].usWeightClass == weight
        assert all(c in cmap for c in range(0xAC00, 0xD7A4))
        metadata['faces'][name] = {'weight': weight, 'bytes': path.stat().st_size,
                                   'sha256': hashlib.sha256(path.read_bytes()).hexdigest()}
        print(name, weight, path.stat().st_size)
    (ROOT / 'design/fonts/korean-fonts.json').write_text(
        json.dumps(metadata, indent=2) + '\n', encoding='utf-8')


if __name__ == '__main__':
    main()
