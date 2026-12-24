#!/usr/bin/env python3
"""Render the shared header in every HTML page after the site build.

A page in another language (mk/blog.py writes them under /<dir>/) gets the
header in its words, from the home page's table (site/i18n/<code>.json: the
home page has the same header), its links to that language's pages, and the
words site/header.js writes. Every page's globe lists the page in each
language, or that language's home page where the page has no copy in it.
"""

import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parent.parent
MARKER = re.compile(r'<!-- site-header active="([A-Za-z]*)" current="(page|true|location)" -->')
LANGUAGES = '<!--site-header:languages-->'


def site_i18n():
    spec = importlib.util.spec_from_file_location("site_i18n", ROOT / "mk" / "site_i18n.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def render(out):
    i18n = site_i18n()
    langs = i18n.LANGS
    by_dir = {L["dir"]: L for L in langs if L["dir"]}
    template = (ROOT / 'site/_includes/header.html').read_text(encoding='utf-8')
    if template.count(LANGUAGES) != 1:
        raise ValueError('site/_includes/header.html needs one %s (the globe)' % LANGUAGES)
    labels = set(re.findall(r'data-site-link="([^"]+)"', template))
    versions = {kind: hashlib.sha256((out / ('header.' + kind)).read_bytes()).hexdigest()[:12]
                for kind in ('css', 'js')}
    assets = ('<link rel="stylesheet" href="/header.css?v=%s">\n'
              '<script src="/header.js?v=%s" defer></script>') % (versions['css'], versions['js'])
    # The words header.js writes (its t() calls), for a page in another language
    script_words = [m.group(2) for m in i18n.WORDS.finditer((ROOT / 'site/header.js').read_text(encoding='utf-8'))]
    # The home page's header has Explore as its current link: its words are
    # looked up with no aria-current, so they fit every page's header
    plain = lambda s: re.sub(r' aria-current="[^"]*"', '', s)
    tables = {L["code"]: {plain(k): plain(v) for k, v in i18n.table(L["code"]).items()} for L in langs if L["dir"]}
    pages = sorted(out.rglob('*.html'))
    for page in pages:
        text = page.read_text(encoding='utf-8')
        markers = list(MARKER.finditer(text))
        if len(markers) != 1 or text.count('</head>') != 1:
            raise ValueError('%s needs one site-header marker and one head' % page.relative_to(out))
        active, current = markers[0].groups()
        if active and active not in labels:
            raise ValueError('%s: unknown active header link %s' % (page.relative_to(out), active))
        # The page's language and its address without the language's folder
        parts = page.relative_to(out).parts
        lang = by_dir.get(parts[0]) if len(parts) > 1 else None
        rest = "/".join(parts[1:] if lang else parts)
        path = rest[:-len('index.html')] if rest.endswith('index.html') else rest
        lost = path == '404.html'
        if lost:
            path = ''  # the globe leads out of here, to each language's home page
        hrefs = {}
        for L in langs:
            there = (out / L["dir"] / path) if L["dir"] else (out / path)
            if path == '' or (there / 'index.html').is_file() or (there.is_file() and there.suffix == '.html'):
                hrefs[L["code"]] = i18n.home(L) + path
        lang = lang or langs[0]
        words = tables.get(lang["code"], {})
        header = template
        extra = ''
        if lang["dir"]:
            header, _ = i18n.say_all(header, words)
            here = i18n.home(lang)
            header = re.sub(r'href="/(#[^"]*)?"', lambda m: 'href="%s%s"' % (here, m.group(1) or ''), header)
            header = re.sub(r'href="/(%s)/' % i18n.LOCAL, r'href="%s\1/' % here, header)
            said = {w: words[w] for w in script_words if words.get(w)}
            extra = '<script type="application/json" id="page-words">%s</script>\n' % json.dumps(
                said, ensure_ascii=False, separators=(',', ':')).replace('</', '<\\/')
        header = header.replace(LANGUAGES, i18n.lang_menu(lang["code"], hrefs, words.get("Language") or "Language"))
        if active:
            header = header.replace('data-site-link="%s"' % active,
                                    'data-site-link="%s" aria-current="%s"' % (active, current))
        text = MARKER.sub(lambda match: header, text)
        if len(hrefs) > 1 and not lost:
            text = i18n.picked_first(text, hrefs)
        page.write_text(text.replace('</head>', extra + assets + '\n</head>'), encoding='utf-8')
    print('header: %d pages' % len(pages))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--out', type=Path, required=True)
    render(parser.parse_args().out)
