#!/usr/bin/env python3
"""The developer docs in each of the site's languages.

mk/docs.py builds the English pages, /docs/..., and then calls build() here,
which writes every page again for each other language of
site/i18n/languages.json, /<dir>/docs/..., the way the posts are
(mk/blog_i18n.py): the same page, with each text that has a translation put
in its place. The addresses' own words and the ids of headings stay English,
so a link and a #part reach the same place in every language.

The translations, English text to translation, one file a language:

    site/i18n/docs/frame/<code>.json          what every page shows: the
                                               books, the groups and each
                                               page's title (docs/nav.txt),
                                               the builder's own words, and
                                               the words site/docs.js writes
    site/i18n/docs/home/<code>.json           the first page's texts
    site/i18n/docs/<book>/<slug>/<code>.json  a page's texts

A text is read as mk/site_i18n.py reads the home page: a block's words with
their marks (a, strong, code, kbd...), a loose run of words, an alt, an
aria-label, a title or a placeholder. A <pre> stays as it is, and so does
anything inside translate="no": what is made from the code (the table of
the checks) reads the same in every language.

A page is never held back by a translation:

  - a text with no translation shows in English, marked lang="en", and a
    page with no table at all says at its top, in the reader's language,
    that it is in English for now, with a link to the page on translating;
  - a translation whose English text changed is not used: that part shows
    in English until someone translates it again.

So a change to one English sentence touches no table. What each language
lacks, and what it no longer uses, is a list, and one command takes the
unused rows out; that pass is a step of a release (docs/releases/README.md).

    python3 mk/site_docs_i18n.py --todo [--lang CODE]   what each table lacks
                                                         and no longer uses
    python3 mk/site_docs_i18n.py --source NAME           the English texts of
                                                         one table, as JSON
                                                         (frame, home,
                                                         <book>/<slug>)
    python3 mk/site_docs_i18n.py --prune                 take the unused rows
                                                         out of every table

`make check-docs` fails on what is wrong and not on what is missing: a table
that is not a list of texts, a translation whose code, key, link or place
for a value is not the English text's, a tag that does not close, a name
that must stay and is gone (NAMES).
"""
import argparse
import html
import importlib.util
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / 'site' / 'i18n' / 'docs'

# Names that read the same in every language (res/strings/GLOSSARY.md, "Never
# translated", and the names of what ZyperOS is made of). A translation of a
# text with one of them has it too. Wi-Fi is not here: German writes WLAN.
NAMES = ('ZyperOS', 'Diatom', 'plastron', 'PortMaster', 'GitHub', 'Discord', 'Linux', 'Ubuntu', 'Debian', 'Homebrew',
         'Xcode', 'PICO-8', 'Buildroot', 'BusyBox', 'U-Boot', 'GKD Pixel 2', 'TrimUI', 'R36S', 'Anbernic', 'BatleXP',
         'RetroAchievements', 'SDL2', 'OpenGL')


def _module(name):
    spec = importlib.util.spec_from_file_location(name, ROOT / 'mk' / f'{name}.py')
    module = importlib.util.module_from_spec(spec)
    sys.modules.setdefault(name, module)
    spec.loader.exec_module(module)
    return module


_site = None


def site():
    """mk/site_i18n.py: the languages and the reader of a page's texts"""
    global _site
    if _site is None:
        _site = _module('site_i18n')
    return _site


def langs():
    """The languages a docs page is written in besides English"""
    return [L for L in site().LANGS if L['dir']]


def skip():
    return site().SKIP | {'pre'}


def table_name(entry):
    return 'home' if entry['kind'] == 'home' else f'{entry["book"]}/{entry["slug"]}'


def table_file(name, code):
    return DATA / name / f'{code}.json'


def table(name, code):
    """A table's rows that can be used. A file that is not a list of texts
    gives none, so its page shows English; `make check-docs` says what is
    wrong with it, and with each row left out here."""
    f = table_file(name, code)
    if not f.is_file():
        return {}
    try:
        rows = json.loads(f.read_text(encoding='utf-8'))
    except ValueError:
        return {}
    if not isinstance(rows, dict) or not all(isinstance(v, str) for v in rows.values()):
        return {}
    # A row that is not sound is not used either: nothing but the tags its
    # English text has can reach a page from a table
    return {k: v for k, v in rows.items() if not unsound(k, v)}


def needs(text):
    """Whether a text has words to translate: letters outside its code and
    its keys"""
    bare = re.sub(r'<(code|kbd)\b[^>]*>.*?</\1>', ' ', text, flags=re.S)
    return site().letters(re.sub(r'<[^>]+>', ' ', bare))


def key(text):
    """A text as a table has it: its spaces single, and a title's hyphen that
    does not break (mk/docs.py's NBHY) a plain one"""
    return site().key(text).replace('\u2011', '-')


OWN = ((r'<div class="prose">', '</div>\n<p class="page-source">', True), (r'<main class="home">', '</main></div>', True),
       (r'<p class="lead">', '</p>', True), (r'<dl class="facts">', '</dl>', True),
       (r'<aside class="toc"', '</aside>', False), (r'<details class="toc-inline">', '</details>', False))


def ranges(page):
    """(start, end, prose) of each part of a built page that is the page's
    own. prose: an article's running text, where a link is a part of its
    sentence; elsewhere (a list of the page's parts) a link is a text alone"""
    out = []
    for start, end, prose in OWN:
        at = 0
        while True:
            a = page.find(start, at)
            b = page.find(end, a) if a >= 0 else -1
            if b < 0:
                break
            out.append((a, b, prose))
            at = b
    return out


_SEGS = {}


def segs(page):
    """Every text of a built page: (kind, start, end, English, own). own:
    the text is the page's own and not the frame's. In the frame a link, a
    label and a small word are each a text alone, so that a title has one
    row whatever is around it; the page's <title> is left out (localize
    writes it from the title's own row)."""
    got = _SEGS.get(id(page))
    if got is not None and got[0] is page:
        return got[1]
    S = site()
    rs = ranges(page)
    title = re.search(r'<title>.*?</title>', page, re.S)
    lone = S.INLINE - {'a', 'span', 'small'}

    def where(start):
        for a, b, prose in rs:
            if a <= start < b:
                return True, prose
        return False, False
    out = []
    for inline, want_prose in ((S.INLINE, True), (lone, False)):
        for kind, start, end, english in S.segments(page, skip(), inline):
            own, prose = where(start)
            if prose != want_prose or (title and title.start() <= start < title.end()):
                continue
            if kind == 'block':
                opened = page.rfind('<', 0, start)
                if re.match(r'<(code|kbd|samp)\b', page[opened:opened + 6]):
                    continue
            if kind == 'attr' and re.search(r'(name="description"|property="og:description") content="$', page[max(0, start - 60):start]):
                own = True
            out.append((kind, start, end, english, own))
    _SEGS.clear()
    _SEGS[id(page)] = (page, out)
    return out


def texts(page, own=None):
    """The texts of a built page that a translation is for, in their order,
    each one time. own: only the page's own (True) or only the frame's (False)"""
    seen, out = set(), []
    for _, start, _, english, mine in sorted(segs(page), key=lambda s: s[1]):
        k = key(english)
        if (own is None or own == mine) and k and k not in seen and needs(k):
            seen.add(k)
            out.append(k)
    return out


def say(page, words, mark=True):
    """page with each text that has a translation put in its place. A text
    of the body with none stays, and with mark says that it is English; the
    count of those is returned too."""
    body_at = page.find('<body')
    left = 0
    for kind, start, end, english, _ in sorted(segs(page), key=lambda s: s[1], reverse=True):
        k = key(english)
        if words.get(k):
            said = words[k]
            page = page[:start] + (html.escape(said, quote=True) if kind == 'attr' else said) + page[end:]
            continue
        if not needs(k):
            continue
        left += 1
        if not mark or kind == 'attr' or start < body_at:
            continue
        if kind == 'text':
            page = page[:start] + '<span lang="en">' + page[start:end] + '</span>' + page[end:]
            continue
        close = page.rfind('>', 0, start)
        opened = page.rfind('<', 0, close)
        if close < 0 or opened < 0 or page[opened + 1] == '/' or ' lang=' in page[opened:close]:
            continue
        page = page[:close] + ' lang="en"' + page[close:]
    return page, left


def say_fragment(htm, words):
    """A piece of a page (an article's body, a lead) in a language, for the
    search rows: its texts as running text, nothing marked"""
    S = site()
    for kind, start, end, english in sorted(S.segments(htm, skip(), S.INLINE), key=lambda s: s[1], reverse=True):
        said = words.get(key(english))
        if said:
            htm = htm[:start] + (html.escape(said, quote=True) if kind == 'attr' else said) + htm[end:]
    return htm


def address(L, path):
    """A docs address in a language: /docs/x/ is /<dir>/docs/x/"""
    return ('/' + L['dir'] if L['dir'] else '') + path


def written(name, L):
    """Whether a page is written in a language: English, or a language that
    has the page's table. Only then is the page announced in that language
    (its own canonical address, a line of the sitemap, a place among the
    page's languages); with no table it is still there, for a reader who
    came in that language, and says that the English page is the one."""
    return not L['dir'] or table_file(name, L['code']).is_file()


def alternates(name, path):
    """The links from a page to itself in each language it is written in"""
    return site().alternates({L['code']: address(L, path) for L in site().LANGS if written(name, L)})


LINK = re.compile(r'href="/docs/((?:[a-z0-9-]+/)*)(#[^"]*)?"')


def localize(page, L, words, path, script_words, own=True):
    """An English page as language L's: its texts, its links to the other
    docs pages, its share picture, the words and the search list its script
    uses and, where the page is written in L (own), its own address"""
    out, left = say(page, words)
    site_root = site().SITE
    title = re.search(r'<title>(.*?) \| ZyperOS Docs</title>', page)
    if title and words.get(key(html.unescape(title.group(1)))):
        out = out.replace(title.group(0), '<title>%s | ZyperOS Docs</title>' % html.escape(words[key(html.unescape(title.group(1)))], quote=False), 1)
    out = out.replace('<html lang="en">', f'<html lang="{L["hreflang"]}">', 1)
    if own:
        out = out.replace(f'<link rel="canonical" href="{site_root}{path}">', f'<link rel="canonical" href="{site_root}{address(L, path)}">', 1)
        out = out.replace(f'<meta property="og:url" content="{site_root}{path}">', f'<meta property="og:url" content="{site_root}{address(L, path)}">', 1)
        out = out.replace(f'"url": "{site_root}{path}"', f'"url": "{site_root}{address(L, path)}"', 1)
        out = out.replace('"inLanguage": "en"', f'"inLanguage": "{L["hreflang"]}"', 1)
    if (ROOT / 'site' / 'og' / L['dir'] / 'home.jpg').is_file():
        out = out.replace(f'{site_root}/og/en/home.jpg', f'{site_root}/og/{L["dir"]}/home.jpg')
    if not own:
        now, help_ = (words.get(w) or w for w in ENGLISH_NOW)
        note = f'<span class="in-english">{html.escape(now)} <a href="{TRANSLATE}">{html.escape(help_)}</a></span>'
        out = KIND_ROW.sub(lambda m: m.group(1) + note + m.group(2), out, count=1)
    out = LINK.sub(lambda m: f'href="/{L["dir"]}/docs/{m.group(1)}{m.group(2) or ""}"', out)
    out = out.replace('<dialog class="search" data-search ', f'<dialog class="search" data-search data-search-index="/{L["dir"]}/docs/search.json" ', 1)
    said = {w: words[w] for w in script_words if words.get(w)}
    if said:
        block = '<script type="application/json" id="docs-words">%s</script>\n' % json.dumps(
            said, ensure_ascii=False, separators=(',', ':')).replace('</', '<\\/')
        out = out.replace('</head>', block + '</head>', 1)
    return out, left


def script_words():
    """The words site/docs.js writes: its t('...') calls"""
    text = (ROOT / 'site' / 'docs.js').read_text(encoding='utf-8')
    words = []
    for m in site().WORDS.finditer(text):
        w = m.group(2).encode().decode('unicode_escape') if '\\' in m.group(2) else m.group(2)
        if w not in words:
            words.append(w)
    return words


# The builder's own words inside an article: a code block's button and the
# name of what a command printed (mk/docs.py). They are the frame's.
BUILDER = ('Copy', 'It prints', 'On this page')

# What a page with no table in a language says at its top, in that language,
# beside its kind: its text is English for now, and where to help. Without
# it a translated frame around an English page looks like a fault.
ENGLISH_NOW = ('This page is in English for now.', 'Help translate it')
TRANSLATE = '/docs/contributing/translate/#translate-these-pages'
KIND_ROW = re.compile(r'(<p class="kinds">.*?)(</p>)', re.S)


def frame_texts(pages):
    """What every page shows, the builder's words and the script's. pages:
    {table name: (path, html)}"""
    seen, out = set(), []
    for _, page in pages.values():
        for k in texts(page, own=False):
            if k not in seen:
                seen.add(k)
                out.append(k)
    for w in (*BUILDER, *ENGLISH_NOW, *script_words()):
        if w not in seen:
            seen.add(w)
            out.append(w)
    return out


def sources(pages):
    """{table name: the English texts it is for}. A text of the frame is the
    frame's alone: a page's table has only what the frame lacks."""
    frame = frame_texts(pages)
    out = {'frame': frame}
    in_frame = set(frame)
    for name, (_, page) in pages.items():
        out[name] = [k for k in texts(page, own=True) if k not in in_frame]
    return out


def build(out, pages, index_for):
    """Every page in every other language. pages: {table name: (path, html)};
    index_for(say_fragment, say_word, L): the search rows of a language"""
    words_js = script_words()
    counts = {}
    for L in langs():
        frame = table('frame', L['code'])
        left = 0
        for name, (path, page) in pages.items():
            words = {**table(name, L['code']), **frame}
            text, n = localize(page, L, words, path, words_js, written(name, L))
            left += n
            where = out / L['dir'] / path.strip('/')
            where.mkdir(parents=True, exist_ok=True)
            (where / 'index.html').write_text(text, encoding='utf-8')

        def fragment(name, htm, L=L, frame=frame):
            return say_fragment(htm, {**table(name, L['code']), **frame})

        def word(name, text, L=L, frame=frame):
            return {**table(name, L['code']), **frame}.get(key(text), text)
        rows = index_for(fragment, word, L)
        (out / L['dir'] / 'docs' / 'search.json').write_text(
            json.dumps(rows, ensure_ascii=False, separators=(',', ':')), encoding='utf-8')
        counts[L['code']] = left
    return counts


# ---------------------------------------------------------------------- check

def marks(text):
    """What a translation must keep of its English text: each code and key as
    it is, each tag whole (so each link's address and each picture), each
    place for a value"""
    return sorted(re.findall(r'<code\b[^>]*>(.*?)</code>', text, flags=re.S)
                  + ['kbd:' + k for k in re.findall(r'<kbd\b[^>]*>(.*?)</kbd>', text, flags=re.S)]
                  + ['tag:' + t for t in re.findall(r'<[a-zA-Z][^<>]*>', text)]
                  + re.findall(r'\{[a-z_]+\}', text))


def closes(text):
    """Whether every tag of a text that is opened is closed, in order"""
    void = site().VOID
    stack = []
    for m in re.finditer(r'<(/?)([a-zA-Z][a-zA-Z0-9]*)\b[^>]*?(/?)>', text):
        end, tag, selfclose = m.group(1), m.group(2).lower(), m.group(3)
        if tag in void or selfclose:
            continue
        if not end:
            stack.append(tag)
        elif not stack or stack.pop() != tag:
            return False
    return not stack


def unsound(english, said):
    """What makes a translation unfit for a page, or None: its tags are not
    exactly its English text's, one does not close, or a < or > stands
    outside a whole tag (the start of a tag that the page's next > would
    end). A word the script writes (no tag in English) has no quote either."""
    if not said.strip():
        return 'is empty; take the row out'
    if marks(english) != marks(said):
        return 'changes a code, a key, a link, a tag or a place for a value'
    if not closes(said):
        return 'has a tag that does not close'
    bare = re.sub(r'</?[a-zA-Z][^<>]*>', '', said)
    if '<' in bare or '>' in bare:
        return 'has a < or a > outside a tag; write &lt; or &gt;'
    if '<' not in english and '"' in said and '"' not in english:
        return 'has a " that its English text has not; use the language\'s own quotes'
    return None


def table_faults(name, code, rows):
    rel = f'site/i18n/docs/{name}/{code}.json'
    if not isinstance(rows, dict) or not all(isinstance(k, str) and isinstance(v, str) for k, v in rows.items()):
        return [f'{rel}: not a list of English text to translation']
    out = []
    for k, v in rows.items():
        short = k if len(k) < 60 else k[:57] + '...'
        why = unsound(k, v)
        if why:
            out.append(f'{rel}: the translation of "{short}" {why}')
        else:
            gone = [n for n in NAMES if n in k and n not in v]
            if gone:
                out.append(f'{rel}: the translation of "{short}" lost the name {gone[0]}')
    return out


def faults(names):
    """What is wrong in the tables: never what is missing. names: the tables
    there may be"""
    out = []
    codes = {L['code'] for L in langs()}
    if DATA.is_dir():
        for f in sorted(DATA.rglob('*.json')):
            name, code = f.parent.relative_to(DATA).as_posix(), f.stem
            rel = f.relative_to(ROOT).as_posix()
            if code not in codes:
                out.append(f'{rel}: {code} is no language of site/i18n/languages.json')
                continue
            if name not in names:
                out.append(f'{rel}: no page of docs/nav.txt is {name}')
                continue
            try:
                rows = json.loads(f.read_text(encoding='utf-8'))
            except ValueError as e:
                out.append(f'{rel}: not JSON ({e})')
                continue
            out += table_faults(name, code, rows)
    return out


def todo(pages, only=None):
    """{code: {table name: (missing texts, unused texts)}}"""
    src = sources(pages)
    out = {}
    for L in langs():
        if only and L['code'] != only:
            continue
        per = {}
        for name, want in src.items():
            rows = table(name, L['code'])
            missing = [k for k in want if not rows.get(k)]
            unused = [k for k in rows if k not in set(want)]
            if missing or unused:
                per[name] = (missing, unused)
        out[L['code']] = per
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--todo', action='store_true', help='what each table lacks and no longer uses')
    ap.add_argument('--lang', help='with --todo: one language')
    ap.add_argument('--source', metavar='NAME', help='the English texts of one table, as JSON')
    ap.add_argument('--prune', action='store_true', help='take the unused rows out of every table')
    args = ap.parse_args()
    docs = _module('docs')
    pages = docs.english_pages()
    if args.source:
        src = sources(pages)
        if args.source not in src:
            print(f'site_docs_i18n: no table {args.source}: ' + ' '.join(src), file=sys.stderr)
            return 1
        print(json.dumps(src[args.source], ensure_ascii=False, indent=1))
        return 0
    if args.prune:
        gone = 0
        for code, per in todo(pages).items():
            for name, (_, unused) in per.items():
                if not unused:
                    continue
                rows = table(name, code)
                for k in unused:
                    del rows[k]
                f = table_file(name, code)
                f.write_text(json.dumps(rows, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
                gone += len(unused)
        print(f'site_docs_i18n: {gone} unused rows taken out')
        return 0
    if args.todo:
        for code, per in todo(pages, args.lang).items():
            lack = sum(len(m) for m, _ in per.values())
            spare = sum(len(u) for _, u in per.values())
            print(f'{code}: {lack} texts with no translation, {spare} rows no text uses')
            for name, (missing, unused) in per.items():
                for k in missing:
                    print(f'  {name}: no translation: {k[:90]}')
                for k in unused:
                    print(f'  {name}: not used: {k[:90]}')
        return 0
    ap.error('--todo, --source NAME or --prune')


if __name__ == '__main__':
    sys.exit(main())
