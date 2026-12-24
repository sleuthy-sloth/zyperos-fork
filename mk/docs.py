#!/usr/bin/env python3
"""The developer docs, zyperos.com/docs/: the pages docs/nav.txt lists, made
from the Markdown files it names, with python3's standard library alone.

    python3 mk/docs.py --out OUT             the pages into OUT/docs/
    python3 mk/docs.py --check               what `make check-docs` holds

mk/site.sh runs it before the shared header is put in (mk/site_header.py),
so a page here has the site's own header, with its Developers entry as the
current one, and after mk/blog.py, whose sitemap.xml it adds its pages to. A
book that docs/nav.txt calls unannounced is built and opens by its address,
but its pages ask search engines not to list them (noindex) and stay out of
the sitemap: pages for something no release has yet.

Each page is built in every language of the site too, /<language>/docs/...,
from the tables of site/i18n/docs/ (mk/site_docs_i18n.py): a text with a
translation is put in its place, and one with none shows in English.

One text, one place. A page is a Markdown file of the repository, the same
file GitHub shows: its first heading is its title and its first paragraph
its lead. docs/nav.txt has the books, the order and each page's kind; a
page's facts row is there too, so a Markdown file carries nothing GitHub
would show as clutter. A link between pages is written as a link between
the files, and becomes the page's address here.

What Markdown is read: headings, paragraphs, lists of one level, tables,
fenced code with a language and an optional title="...", pictures, notes
(a quote that starts with [!NOTE], [!IMPORTANT] or [!WARNING], as GitHub
has them), and HTML as it is. A button's name in bold (**A**, **MENU**) is
drawn as the launcher draws a key. Three comments mean something here and
nothing on GitHub: <!-- time: About 2 minutes --> under a numbered heading,
<!-- wide --> where a numbered part's long code begins, and
<!-- checks-table --> where the table of checks goes.

The look is site/docs.css. Its colors are the site's, value for value:
--check fails when a token there is not site/blog.css's, or, for the three
blog.css does not have, not design/tools/designdef.py's.
"""
import argparse
import datetime
import hashlib
import html
import json
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import types
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'mk'))
import site_docs_i18n as i18n  # noqa: E402 (beside this file; each page in each language)
SITE = 'https://zyperos.com'
SOURCE = 'https://github.com/tarikbc/ZyperOS/blob/main/'
NAV = ROOT / 'docs/nav.txt'
esc = html.escape
NBHY = '\u2011'    # a hyphen a line does not break at: "power-on" stays whole in a title

KINDS = {'tutorial': 'Tutorial', 'guide': 'Guide', 'reference': 'Reference', 'system': 'How it works', 'home': 'Docs'}
ROUND = {'A', 'B', 'X', 'Y'}
PILL = {'L1', 'R1', 'L2', 'R2', 'L3', 'R3', 'MENU', 'START', 'SELECT', 'POWER', 'FN', 'HOME'}


OUTSIDE = set()     # docs/nav.txt's `outside` names: files of another repository that a page names


class Fault(Exception):
    """Something a page's writer has to see: the build stops on it."""


# ------------------------------------------------------------------- the list

def read_nav():
    """docs/nav.txt as books of groups of pages. A page is a dict: slug, kind,
    file (a path in the repository), facts, and its book's id."""
    books, book, group, page = [], None, None, None
    home = None
    OUTSIDE.clear()
    for n, raw in enumerate(NAV.read_text(encoding='utf-8').split('\n'), 1):
        line = raw.split('#', 1)[0].strip() if raw.lstrip().startswith('#') else raw.strip()
        if not line:
            continue
        try:
            word, *rest = shlex.split(line)
        except ValueError as e:
            raise Fault(f'docs/nav.txt:{n}: {e}')
        if word == 'home' and len(rest) == 1:
            home = {'slug': '', 'kind': 'home', 'file': rest[0], 'facts': [], 'book': None}
            page = home
        elif word == 'book' and (len(rest) == 3 or rest[3:] == ['unannounced']):
            book = {'id': rest[0], 'tab': rest[1], 'title': rest[2], 'groups': [], 'announced': len(rest) == 3}
            books.append(book)
        elif word == 'group' and len(rest) == 1 and book:
            group = (rest[0], [])
            book['groups'].append(group)
        elif word == 'page' and len(rest) == 3 and group:
            if rest[1] not in KINDS:
                raise Fault(f'docs/nav.txt:{n}: "{rest[1]}" is no kind of page: ' + ', '.join(k for k in KINDS if k != 'home'))
            page = {'slug': rest[0], 'kind': rest[1], 'file': rest[2], 'facts': [], 'book': book['id']}
            group[1].append(page)
        elif word == 'outside' and rest:
            OUTSIDE.update(rest)
        elif word == 'fact' and page is not None and '=' in line:
            key, _, value = line[len('fact'):].partition('=')
            page['facts'].append((key.strip(), value.strip()))
        else:
            raise Fault(f'docs/nav.txt:{n}: not a line of this file: {line}')
    if not home:
        raise Fault('docs/nav.txt: no "home FILE" line')
    return home, books


def pages_of(books):
    return [p for b in books for _, pages in b['groups'] for p in pages]


def address(page):
    """A page's address on the site, with its last slash."""
    if page['kind'] == 'home':
        return '/docs/'
    return f'/docs/{page["book"]}/{page["slug"]}/'


def text_copy(page):
    """The address of a page's own text: the page's address with .md at its
    end, /docs.md for the first page. build() writes the file there, and a
    page's links to it are made from this too."""
    return address(page).rstrip('/') + '.md'


# --------------------------------------------------------------- highlighting

C_WORDS = set('''if else while for return switch case break default const static struct enum typedef sizeof void int
char float bool unsigned size_t true false NULL long continue do define include'''.split())


def hl_c(src):
    out, i = [], 0
    token = re.compile(r'''(/\*.*?\*/|//[^\n]*)|("(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')|(\#\s*\w+)|(\b\d[\w.]*\b)|(\b[A-Za-z_]\w*\b)''', re.S)
    for m in token.finditer(src):
        out.append(esc(src[i:m.start()]))
        i = m.end()
        text = esc(m.group(0))
        if m.group(1):
            out.append(f'<span class="t-com">{text}</span>')
        elif m.group(2):
            out.append(f'<span class="t-str">{text}</span>')
        elif m.group(3) or (m.group(5) and m.group(5) in C_WORDS):
            out.append(f'<span class="t-key">{text}</span>')
        elif m.group(4):
            out.append(f'<span class="t-num">{text}</span>')
        else:
            out.append(text)
    out.append(esc(src[i:]))
    return ''.join(out)


def hl_sh(src):
    lines, goes_on = [], False
    for line in src.split('\n'):
        m = re.match(r'^(.*?)(\s+#\s.*|^#.*)$', line)
        body, com = (m.group(1), m.group(2)) if m else (line, '')
        first = not goes_on
        goes_on = body.rstrip().endswith('\\')
        body = esc(body, quote=False)
        body = re.sub(r'("[^"]*")', r'<span class="t-str">\1</span>', body)
        body = re.sub(r'(?<![\w-])(--?[a-z][\w-]*)', r'<span class="t-num">\1</span>', body)
        if first:
            body = re.sub(r'^(\s*)([\w./-]+)', r'\1<span class="t-key">\2</span>', body, count=1)
        lines.append(body + (f'<span class="t-com">{esc(com)}</span>' if com else ''))
    return '\n'.join(lines)


def hl_keys(src):
    """A file of `key value` or `key=value` lines: the key marked."""
    lines = []
    for line in src.split('\n'):
        m = re.match(r'^([\w.-]+)([ =].*)?$', line)
        lines.append(f'<span class="t-key">{esc(m.group(1))}</span>{esc(m.group(2) or "")}' if m else esc(line))
    return '\n'.join(lines)


def code_block(lang, title, src):
    src = src.rstrip('\n')
    body = {'c': hl_c, 'sh': hl_sh, 'keys': hl_keys}.get(lang, esc)(src)
    if lang == 'out':
        return (f'<div class="code out"><div class="code-head"><span>{esc(title or "It prints")}</span></div>'
                f'<pre><code>{body}</code></pre></div>')
    label = title or {'sh': 'Terminal', 'c': 'C'}.get(lang, '')
    kind = 'term' if lang == 'sh' else 'file'
    head = (f'<div class="code-head"><span>{esc(label)}</span><button type="button" class="copy" data-copy>Copy</button></div>'
            if label else '')
    return f'<div class="code {kind}">{head}<pre><code>{body}</code></pre></div>'


# ------------------------------------------------------------------- Markdown

def slug(text):
    """A heading's anchor, made as GitHub makes it, so a link to a part of a
    file leads to the same part here: letters, digits, hyphens and
    underscores stay, a space is a hyphen, the rest goes."""
    text = html.unescape(re.sub(r'<[^>]+>', '', text)).lower()
    return re.sub(r'[^\w\- ]', '', text).replace(' ', '-')


class Page:
    """One Markdown file as a page: its title, its lead, its body as HTML,
    its h2 headings, and what it links to and names (for --check)."""

    def __init__(self, entry, by_file):
        self.entry = entry
        self.file = entry['file']
        self.by_file = by_file
        self.links, self.named = [], []
        path = ROOT / self.file
        if not path.is_file():
            raise Fault(f'docs/nav.txt names {self.file}, and there is no such file')
        self.source = path.read_text(encoding='utf-8')
        text = re.sub(r'\A(\s*<!--.*?-->\s*)+', '', self.source, flags=re.S)
        m = re.match(r'# (.+)\n', text)
        if not m:
            raise Fault(f'{self.file}: its first line is not its title ("# Title")')
        self.title = m.group(1).strip()
        rest = text[m.end():].lstrip('\n')
        first, _, more = rest.partition('\n\n')
        if entry['kind'] != 'home' and not first.startswith(('#', '|', '```', '<', '-', '>')):
            self.lead_md, rest = ' '.join(first.split('\n')), more
        else:
            self.lead_md = ''
        self.toc = []
        self.lead = self.inline(self.lead_md)
        self.body = self.blocks(rest)

    # a link as written between files, as the site has it
    def href(self, target):
        if re.match(r'(https?:|mailto:|#|/)', target):
            return target
        path, _, frag = target.partition('#')
        here = (ROOT / self.file).parent
        full = (here / path).resolve()
        try:
            rel = full.relative_to(ROOT).as_posix()
        except ValueError:
            raise Fault(f'{self.file}: the link {target} leaves the repository')
        self.links.append((rel, frag))
        if rel in self.by_file:
            return address(self.by_file[rel]) + (f'#{frag}' if frag else '')
        return SOURCE + rel + (f'#{frag}' if frag else '')

    def inline(self, text):
        held = []

        def link(m):
            held.append(f'<a href="{esc(self.href(m.group(2)))}">{self.inline(m.group(1))}</a>')
            return f'\x00{len(held) - 1}\x00'
        text = re.sub(r'\[((?:[^\]`]|`[^`]*`)+)\]\(([^)\s]+)\)', link, text)

        # code is held as a link is, so that bold words around it are found
        # in the whole line (a line cut at its code had no bold across it)
        def code(m):
            self.named.append(m.group(1))
            keep = ' class="nb"' if len(m.group(0)) <= 30 else ''
            held.append(f'<code{keep}>{esc(m.group(1))}</code>')
            return f'\x00{len(held) - 1}\x00'
        text = re.sub(r'`([^`]+)`', code, text)
        s = esc(text, quote=False)
        s = re.sub(r'&lt;(/?kbd)&gt;', r'<\1>', s)

        def bold(m):
            word = m.group(1)
            if word in ROUND:
                return f'<kbd class="key round">{word}</kbd>'
            if word in PILL:
                return f'<kbd class="key">{word}</kbd>'
            return f'<strong>{word}</strong>'
        s = re.sub(r'\*\*([^*]+)\*\*', bold, s)
        s = re.sub(r'(?<![\w*])\*([^*\s][^*]*)\*(?!\w)', r'<em>\1</em>', s)
        return re.sub(r'\x00(\d+)\x00', lambda m: held[int(m.group(1))], s)

    def blocks(self, src):
        lines = src.split('\n')
        out, para, i = [], [], 0

        def flush():
            if para:
                out.append('<p>' + self.inline(' '.join(para)) + '</p>')
                para.clear()

        while i < len(lines):
            line = lines[i]
            m = re.match(r'^<!-- (time|wide|checks-table)(?:: (.+?))? -->$', line.strip())
            if m:
                flush()
                if m.group(1) == 'time':
                    out.append(f'<p class="step-time">{esc(m.group(2) or "")}</p>')
                elif m.group(1) == 'wide':
                    out.append('<!--wide-->')
                else:
                    out.append(checks_table(self))
                i += 1
                continue
            m = re.match(r'^```(\w*)\s*(?:title="([^"]*)")?\s*$', line)
            if m:
                flush()
                j = i + 1
                while j < len(lines) and not lines[j].startswith('```'):
                    j += 1
                if j == len(lines):
                    raise Fault(f'{self.file}: a code block that begins and never ends')
                out.append(code_block(m.group(1), m.group(2), '\n'.join(lines[i + 1:j])))
                i = j + 1
                continue
            m = re.match(r'^(#{2,4}) (.+)$', line)
            if m:
                flush()
                level, text = len(m.group(1)), m.group(2).strip()
                step = re.match(r'^(\d+)\. (.+)$', text) if level == 2 and self.entry['kind'] == 'tutorial' else None
                body = self.inline(step.group(2) if step else text)
                ident = slug(re.sub(r'[`*]', '', text))
                if level == 2:
                    self.toc.append((ident, re.sub(r'<[^>]+>', '', body)))
                if step:
                    out.append(f'<h2 id="{ident}" class="step-head" data-step="{step.group(1)}">{body}</h2>')
                else:
                    out.append(f'<h{level} id="{ident}">{body}</h{level}>')
                i += 1
                continue
            if line.startswith('>'):
                flush()
                block = []
                while i < len(lines) and lines[i].startswith('>'):
                    block.append(lines[i][1:].strip())
                    i += 1
                kind = 'note'
                m = re.match(r'^\[!(NOTE|IMPORTANT|WARNING|TIP|CAUTION)\]$', block[0])
                if m:
                    kind, block = m.group(1).lower(), block[1:]
                out.append(f'<div class="note {kind}">' + self.inline(' '.join(block)) + '</div>')
                continue
            if line.startswith('|') and i + 1 < len(lines) and re.match(r'^\|[\s:|-]+\|\s*$', lines[i + 1]):
                flush()
                head = [c.strip() for c in line.strip().strip('|').split('|')]
                rows = []
                i += 2
                while i < len(lines) and lines[i].startswith('|'):
                    rows.append([c.strip().replace('\\|', '|') for c in re.split(r'(?<!\\)\|', lines[i].strip().strip('|'))])
                    i += 1
                t = ['<div class="table-wrap"><table><thead><tr>' + ''.join(f'<th>{self.inline(c)}</th>' for c in head) + '</tr></thead><tbody>']
                for row in rows:
                    t.append('<tr>' + ''.join((f'<th scope="row">{self.inline(c)}</th>' if k == 0 else f'<td>{self.inline(c)}</td>')
                                              for k, c in enumerate(row)) + '</tr>')
                out.append(''.join(t) + '</tbody></table></div>')
                continue
            m = re.match(r'^([-*]|\d+\.) (.+)$', line)
            if m:
                flush()
                ordered = m.group(1)[0].isdigit()
                items = []
                while i < len(lines):
                    m = re.match(r'^([-*]|\d+\.) (.+)$', lines[i])
                    if m:
                        items.append([m.group(2)])
                    elif lines[i].startswith('  ') and lines[i].strip() and items:
                        items[-1].append(lines[i].strip())
                    else:
                        break
                    i += 1
                tag = 'ol' if ordered else 'ul'
                out.append(f'<{tag}>' + ''.join('<li>' + self.inline(' '.join(it)) + '</li>' for it in items) + f'</{tag}>')
                continue
            m = re.match(r'^!\[([^\]]*)\]\((\S+)(?: "([^"]*)")?\)$', line)
            if m:
                flush()
                alt, src_, cap = m.groups()
                rel = ((ROOT / self.file).parent / src_).resolve().relative_to(ROOT).as_posix()
                self.links.append((rel, ''))
                fig = f'<figure class="screen"><img src="/docs/img/{esc(Path(rel).name)}" alt="{esc(alt)}" loading="lazy">'
                self.pictures = getattr(self, 'pictures', []) + [rel]
                out.append(fig + (f'<figcaption>{self.inline(cap)}</figcaption>' if cap else '') + '</figure>')
                i += 1
                continue
            if line.startswith('<') and not line.startswith('<!--'):
                flush()
                block = []
                while i < len(lines) and lines[i].strip():
                    block.append(lines[i])
                    i += 1
                out.append(re.sub(r'href="([^"]+)"', lambda m: 'href="%s"' % esc(self.href(html.unescape(m.group(1)))),
                                  '\n'.join(block)))
                continue
            if line.startswith('<!--'):
                while i < len(lines) and '-->' not in lines[i]:
                    i += 1
                i += 1
                continue
            if not line.strip():
                flush()
            else:
                para.append(line.strip())
            i += 1
        flush()
        body = '\n'.join(out)
        return wrap_steps(body) if self.entry['kind'] == 'tutorial' else body


def wrap_steps(body):
    """A tutorial's numbered parts, each a section. A part's picture stands
    beside its first words on a wide screen; what comes after <!-- wide -->
    (long code) takes the whole width."""
    cut = re.split(r'(?=<h2 id="[^"]+" class="step-head")', body)
    out = [cut[0]]
    for part in cut[1:]:
        fig = ''
        m = re.search(r'<figure class="screen">.*?</figure>', part, re.S)
        if m:
            fig, part = m.group(0), part[:m.start()] + part[m.end():]
        top, _, rest = part.partition('<!--wide-->')
        out.append(f'<section class="{"step" if fig else "step no-screen"}">\n<div class="step-top"><div class="step-words">\n{top}\n</div>{fig}</div>\n'
                   + (f'<div class="step-rest">\n{rest}\n</div>\n' if rest.strip() else '') + '</section>')
    return '\n'.join(out)


def checks_table(page):
    """docs/building.md's table of the checks (tools/building-doc.py writes it
    from mk/checks/*.mk), as this page's own table: nothing is copied into a
    second file."""
    text = (ROOT / 'docs/building.md').read_text(encoding='utf-8')
    m = re.search(r'<!-- The checks:.*?-->\n(.*?)<!-- The end of the checks -->', text, re.S)
    if not m:
        raise Fault('docs/building.md: the table of the checks has lost its two marks')
    rows = []
    for line in m.group(1).split('\n'):
        cells = [c.strip() for c in re.split(r'(?<!\\)\|', line.strip().strip('|'))]
        if len(cells) >= 2 and cells[0].startswith('`'):
            rows.append((cells[0].strip('`'), ' '.join(cells[1:]).replace('\\|', '|')))
    if not rows:
        raise Fault('docs/building.md: the table of the checks has no row')
    page.checks = rows
    out = ['<p class="filter"><input type="search" placeholder="Filter the checks" aria-label="Filter the checks" data-filter>'
           f'<span data-filter-count translate="no">{len(rows)} checks</span></p>',
           '<div class="table-wrap checks"><table><thead><tr><th>Check</th><th>What it holds</th></tr></thead><tbody data-filter-rows translate="no">']
    plain = Page.__new__(Page)
    plain.file, plain.by_file, plain.links, plain.named = 'docs/building.md', page.by_file, [], []
    for name, what in rows:
        out.append(f'<tr id="{name}"><th scope="row"><code>{esc(name)}</code></th><td>{plain.inline(what)}</td></tr>')
    return '\n'.join(out) + '</tbody></table></div>'


# --------------------------------------------------------------------- layout

DESC_MAX = 155  # as mk/blog.py holds every page of the site to


def describe(lead):
    """A page's description for a search engine and a shared link: the whole
    sentences of its lead that fit in DESC_MAX characters"""
    text = html.unescape(lead).strip()
    if len(text) <= DESC_MAX:
        return text
    kept = ''
    for sentence in re.split(r'(?<=[.!?])\s+', text):
        if len(kept) + len(sentence) + (1 if kept else 0) > DESC_MAX:
            break
        kept += (' ' if kept else '') + sentence
    if not kept:
        kept = text[:DESC_MAX - 3].rsplit(' ', 1)[0] + '...'
    return kept


def head(page, title, lead, live, assets):
    """live: the page may be listed by search engines"""
    url = SITE + address(page.entry)
    robots = '' if live else '<meta name="robots" content="noindex">\n'
    desc = describe(re.sub(r'<[^>]+>', '', lead)) or 'The developer documentation of ZyperOS: how the system works, contributing, porting, and the reference.'
    ld = {"@context": "https://schema.org", "@type": "TechArticle", "headline": title, "description": desc,
          "url": url, "inLanguage": "en", "isPartOf": {"@type": "WebSite", "name": "ZyperOS", "url": SITE + "/"}}
    return f'''<!doctype html>
<!-- Written by mk/docs.py from {page.file}: change that file, docs/nav.txt, or the script. -->
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<title>{esc(title)} | ZyperOS Docs</title>
<meta name="description" content="{esc(desc)}">
{robots}<link rel="canonical" href="{url}">
{i18n.alternates(i18n.table_name(page.entry), address(page.entry))}
<link rel="alternate" type="text/markdown" href="{SITE}{text_copy(page.entry)}">
<meta property="og:title" content="{esc(title)}">
<meta property="og:description" content="{esc(desc)}">
<meta property="og:url" content="{url}">
<meta property="og:type" content="article">
<meta property="og:site_name" content="ZyperOS">
<meta property="og:image" content="{SITE}/og/en/home.jpg">
<meta property="og:image:width" content="1200">
<meta property="og:image:height" content="630">
<meta name="twitter:card" content="summary_large_image">
<meta name="color-scheme" content="light dark">
<meta name="theme-color" content="#e6e4da" media="(prefers-color-scheme: light)">
<meta name="theme-color" content="#111310" media="(prefers-color-scheme: dark)">
<link rel="icon" href="/favicon.ico" sizes="48x48">
<link rel="icon" href="/favicon.svg" type="image/svg+xml">
<link rel="apple-touch-icon" href="/apple-touch-icon.png">
<link rel="manifest" href="/site.webmanifest">
<script type="application/ld+json">
{json.dumps(ld, indent=1, ensure_ascii=False)}
</script>
<link rel="preload" href="/fonts/lexend-v26-latin.woff2" as="font" type="font/woff2" crossorigin>
<link rel="stylesheet" href="/docs.css?v={assets["css"]}">
<script src="/docs.js?v={assets["js"]}" defer></script>
</head>
<body>
<a class="skip" href="#content">Skip to the page</a>
<!-- site-header active="Developers" current="{'page' if page.entry['kind'] == 'home' else 'true'}" -->
'''


def docs_bar(books, current, first):
    tabs = ''.join(f'<a href="{first[b["id"]]}"{" aria-current=\"true\"" if b["id"] == current else ""}>{esc(b["tab"])}</a>'
                   for b in books if b['id'] in first)
    name = next((b['tab'] for b in books if b['id'] == current), 'All docs')
    return f'''<div class="docsbar">
  <div class="docsbar-in">
    <a class="docsbar-home" href="/docs/">Docs</a>
    <button class="docsbar-menu" type="button" data-nav-open aria-expanded="false"><span class="docsbar-menu-icon" aria-hidden="true"></span><span>{esc(name)}</span></button>
    <nav class="docsbar-tabs" aria-label="The books">{tabs}</nav>
    <button class="search-open" type="button" data-search-open><span class="search-icon" aria-hidden="true"></span><span class="search-word">Search the docs</span><kbd>/</kbd></button>
  </div>
</div>
'''


def side_nav(book, built, current):
    out = [f'<nav class="side" aria-label="{esc(book["title"])}" data-nav><p class="side-book">{esc(book["title"])}</p>']
    for group, pages in book['groups']:
        rows = [p for p in pages if p['file'] in built]
        if not rows:
            continue
        out.append(f'<p class="side-group">{esc(group)}</p><ul>')
        for p in rows:
            cur = ' aria-current="page"' if p is current else ''
            out.append(f'<li><a href="{address(p)}"{cur}>{esc(built[p["file"]].title)}</a></li>')
        out.append('</ul>')
    return '\n'.join(out) + '</nav>'


SEARCH = '''<dialog class="search" data-search aria-label="Search the docs">
  <form method="dialog" class="search-box">
    <span class="search-icon" aria-hidden="true"></span>
    <input type="search" name="q" placeholder="Search the docs" autocomplete="off" spellcheck="false" aria-label="Search the docs" data-search-input>
    <button type="submit" class="search-close">Close</button>
  </form>
  <div class="search-filters" data-search-filters></div>
  <div class="search-results" data-search-results></div>
  <div class="search-legend"><span><kbd>&uarr;</kbd><kbd>&darr;</kbd>Move</span><span><kbd>Enter</kbd>Open</span><span><kbd>Esc</kbd>Close</span><span class="search-count" data-search-count></span></div>
</dialog>
'''
FOOT = ('<footer class="foot"><div class="foot-in"><p>Every page here is a file of the ZyperOS repository.</p>'
        '<p><a href="https://github.com/tarikbc/ZyperOS">GitHub</a><a href="/board">The Board</a>'
        '<a href="https://discord.gg/Ust8sE22Tm">Discord</a></p></div></footer>\n')


def render(page, books, built, order, live, assets):
    e = page.entry
    first = {b['id']: address(next(p for p in pages_of([b]) if p['file'] in built))
             for b in books if any(p['file'] in built for p in pages_of([b]))}
    top = head(page, page.title, page.lead, live, assets) + docs_bar(books, e['book'], first)
    if e['kind'] == 'home':
        return top + f'<div id="content"><main class="home">\n{page.body}\n</main></div>\n' + FOOT + SEARCH + '</body>\n</html>\n'
    book = next(b for b in books if b['id'] == e['book'])
    crumbs = f'<li><a href="/docs/">Docs</a></li><li><a href="{first[book["id"]]}">{esc(book["title"])}</a></li><li aria-current="page">{esc(page.title)}</li>'
    facts = ''
    if e['facts']:
        facts = '<dl class="facts">' + ''.join(f'<div><dt>{esc(k)}</dt><dd>{page.inline(v)}</dd></div>' for k, v in e['facts']) + '</dl>'
    items = ''.join(f'<li><a href="#{i}">{esc(html.unescape(t))}</a></li>' for i, t in page.toc)
    toc = f'<aside class="toc" aria-label="On this page"><b>On this page</b><ol>{items}</ol></aside>' if len(page.toc) > 1 else ''
    toc_in = f'<details class="toc-inline"><summary>On this page</summary><ol>{items}</ol></details>' if len(page.toc) > 1 else ''
    k = order.index(e)
    prev = order[k - 1] if k > 0 and order[k - 1]['book'] == e['book'] else None
    nxt = order[k + 1] if k + 1 < len(order) and order[k + 1]['book'] == e['book'] else None
    a = (f'<a class="legend-prev" href="{address(prev)}" rel="prev" data-prev><kbd class="key round">&larr;</kbd><span><small>Previous</small>{esc(built[prev["file"]].title)}</span></a>'
         if prev else '<span></span>')
    b = (f'<a class="legend-next" href="{address(nxt)}" rel="next" data-next><span><small>Next</small>{esc(built[nxt["file"]].title)}</span><kbd class="key round">&rarr;</kbd></a>'
         if nxt else '<span></span>')
    lead = f'<p class="lead">{page.lead}</p>' if page.lead else ''
    twin = text_copy(e)
    return top + f'''<div id="content">
<div class="shell kind-{e["kind"]}">
{side_nav(book, built, e)}
<main>
<article>
<nav class="crumbs" aria-label="Where you are"><ol>{crumbs}</ol></nav>
<header class="page-head">
<p class="kinds"><span class="chip kind">{KINDS[e["kind"]]}</span></p>
<h1>{esc(page.title).replace('-', NBHY)}</h1>
{lead}
{facts}
</header>
{toc_in}
<div class="prose">
{page.body}
</div>
<p class="page-source"><span><span>This page is</span> <code>{esc(page.file)}</code></span><a href="{SOURCE}{esc(page.file)}">Change this page</a><a href="{twin}">Read it as text</a></p>
<nav class="legend" aria-label="Pages">{a}{b}</nav>
</article>
</main>
{toc}
</div>
</div>
''' + FOOT + SEARCH + '</body>\n</html>\n'


def text_of(htm):
    return re.sub(r'\s+', ' ', html.unescape(re.sub(r'<[^>]+>', ' ', htm))).strip()


def search_entries(page, book_title, kind=None, base=''):
    """kind and base: a language's word for the page's kind, and the folder
    its pages are under"""
    body = re.sub(r'<div class="code[^"]*">.*?</pre></div>', ' ', page.body, flags=re.S)
    body = re.sub(r'<div class="(cardstrip|table-wrap checks)".*?</div>\n?</div>', ' ', body, flags=re.S)
    body = re.sub(r'<p class="(step-time|where|filter)">.*?</p>', ' ', body, flags=re.S)
    cut = re.split(r'<h2[^>]*id="([^"]+)"[^>]*>(.*?)</h2>', body, flags=re.S)
    kind, url = kind or KINDS[page.entry['kind']], base + address(page.entry)
    out = [{'k': kind, 't': page.title, 'p': book_title, 'u': url, 'x': (text_of(page.lead) + ' ' + text_of(cut[0]))[:400], 'w': 3}]
    for k in range(1, len(cut), 3):
        out.append({'k': kind, 't': text_of(cut[k + 1]), 'p': page.title, 'u': f'{url}#{cut[k]}', 'x': text_of(cut[k + 2])[:400], 'w': 2})
    for name, what in getattr(page, 'checks', []):
        out.append({'k': kind, 't': name, 'p': page.title, 'u': f'{url}#{name}', 'x': text_of(what)[:160], 'w': 2, 'c': 1})
    return out


def load():
    home, books = read_nav()
    entries = [home] + pages_of(books)
    by_file = {}
    for e in entries:
        if e['file'] in by_file:
            raise Fault(f'docs/nav.txt names {e["file"]} two times')
        by_file[e['file']] = e
    built = {e['file']: Page(e, by_file) for e in entries}
    return home, books, built


def announced(entry, books):
    """Whether a page may be listed: the first page, and a page of a book
    that docs/nav.txt does not call unannounced"""
    return entry['kind'] == 'home' or next(b for b in books if b['id'] == entry['book'])['announced']


def day_of(file):
    """The day a page's file last changed, as git has it, for the sitemap;
    today for a file git does not know yet or a clone with no history"""
    got = subprocess.run(['git', '-C', str(ROOT), 'log', '-1', '--format=%cs', '--', file], capture_output=True, text=True)
    return got.stdout.strip() if got.returncode == 0 and got.stdout.strip() else datetime.date.today().isoformat()


def into_sitemap(out, pages):
    """The announced pages as lines of the site's sitemap, which mk/blog.py
    wrote before; a build of the docs alone has none, and gets none"""
    sitemap = out / 'sitemap.xml'
    if not sitemap.is_file():
        return
    text = sitemap.read_text(encoding='utf-8')
    lines = ''.join(f'  <url><loc>{SITE}{i18n.address(L, address(e))}</loc><lastmod>{day_of(e["file"])}</lastmod></url>\n'
                    for e in pages for L in i18n.site().LANGS if i18n.written(i18n.table_name(e), L))
    if text.count('</urlset>') != 1:
        raise Fault('sitemap.xml has no one </urlset> to put the docs\' pages before')
    sitemap.write_text(text.replace('</urlset>', lines + '</urlset>'), encoding='utf-8')


def asset_versions():
    return {kind: hashlib.sha256((ROOT / f'site/docs.{kind}').read_bytes()).hexdigest()[:12] for kind in ('css', 'js')}


def english_pages(loaded=None):
    """Every page as it is built in English: {its table's name: (its address,
    its HTML)}. mk/site_docs_i18n.py reads the texts to translate from these."""
    home, books, built = loaded or load()
    order, assets = pages_of(books), asset_versions()
    return {i18n.table_name(page.entry): (address(page.entry), render(page, books, built, order, announced(page.entry, books), assets))
            for page in built.values()}


def build(out):
    home, books, built = load()
    docs = out / 'docs'
    if docs.exists():
        shutil.rmtree(docs)
    (docs / 'img').mkdir(parents=True)
    for kind in ('css', 'js'):
        src = ROOT / f'site/docs.{kind}'
        shutil.copyfile(src, out / src.name)
    pages = english_pages((home, books, built))
    index = []
    titles = {b['id']: b['title'] for b in books}
    for page in built.values():
        e = page.entry
        where = docs if e['kind'] == 'home' else docs / e['book'] / e['slug']
        where.mkdir(parents=True, exist_ok=True)
        (where / 'index.html').write_text(pages[i18n.table_name(e)][1], encoding='utf-8')
        (out / text_copy(e).lstrip('/')).write_text(page.source, encoding='utf-8')
        for rel in getattr(page, 'pictures', []):
            shutil.copyfile(ROOT / rel, docs / 'img' / Path(rel).name)
        if e['kind'] != 'home':
            index += search_entries(page, titles[e['book']])
    (docs / 'search.json').write_text(json.dumps(index, ensure_ascii=False, separators=(',', ':')), encoding='utf-8')

    def index_for(fragment, word, L):
        """The search rows in a language: each page's texts as its tables say them"""
        rows = []
        for page in built.values():
            e = page.entry
            if e['kind'] == 'home':
                continue
            name = i18n.table_name(e)
            lead = fragment(name, f'<p>{page.lead}</p>')[3:-4] if page.lead else ''
            said = types.SimpleNamespace(body=fragment(name, page.body), title=word(name, page.title), lead=lead, entry=e,
                                         checks=getattr(page, 'checks', []))
            rows += search_entries(said, word(name, titles[e['book']]), word(name, KINDS[e['kind']]), '/' + L['dir'])
        return rows
    left = i18n.build(out, pages, index_for)
    listed = [page.entry for page in built.values() if announced(page.entry, books)]
    into_sitemap(out, listed)
    return len(built), len(index), len(built) - len(listed), left


# ---------------------------------------------------------------------- check

def tokens(css, dark):
    """A style sheet's color tokens of one theme: name to value."""
    if dark:
        m = re.search(r'@media \(prefers-color-scheme: dark\) \{\s*:root \{(.*?)\}', css, re.S)
    else:
        m = re.search(r'(?<![\w-]):root \{(.*?)\}', css, re.S)
    return dict(re.findall(r'--([\w-]+):\s*(#[0-9a-fA-F]{6})', m.group(1))) if m else {}


def check():
    problems = []
    try:
        home, books, built = load()
    except Fault as e:
        return [str(e)]
    # the targets make knows: the Makefile's, and the ones its mk/ files define
    targets = set()
    for mk in [ROOT / 'Makefile', *sorted((ROOT / 'mk').glob('*.mk')), *sorted((ROOT / 'mk/checks').glob('*.mk'))]:
        targets.update(re.findall(r'^([A-Za-z0-9_.-]+):', mk.read_text(encoding='utf-8'), re.M))
    for file, page in built.items():
        text = page.source
        if '\u2014' in text:
            problems.append(f'{file}: it has an em dash; write a comma, a colon or two sentences')
        if not page.title:
            problems.append(f'{file}: no title')
        if page.entry['kind'] != 'home' and not page.lead:
            problems.append(f'{file}: no first paragraph under its title: that paragraph is the page\'s lead')
        if not text.endswith('\n'):
            problems.append(f'{file}: no line end at its end')
        for rel, frag in page.links:
            if not (ROOT / rel).exists():
                problems.append(f'{file}: it links to {rel}, and there is no such file')
            elif frag and rel in built and frag not in {i for i, _ in built[rel].toc} and f'id="{frag}"' not in built[rel].body:
                problems.append(f'{file}: it links to {rel}#{frag}, and that page has no such part')
        for name in page.named:
            m = re.fullmatch(r'make ((?:[A-Za-z0-9_.-]+ ?)+)', name)
            if m and ' -' not in name:
                for t in m.group(1).split():
                    if t not in targets and '=' not in t:
                        problems.append(f'{file}: it names `make {t}`, and the Makefile has no such target')
            elif re.fullmatch(r'(?:[\w.-]+/)+[\w.-]+', name) and not re.search(r'[<>*$]', name):
                top = name.split('/')[0]
                made = any(part.startswith('build') for part in name.split('/'))    # what a build writes
                if (ROOT / top).is_dir() and not (ROOT / name).exists() and not made and name not in OUTSIDE:
                    problems.append(f'{file}: it names `{name}`, and the repository has no such file')
    # the look's colors are the site's and the design's, value for value
    css = (ROOT / 'site/docs.css').read_text(encoding='utf-8')
    blog = (ROOT / 'site/blog.css').read_text(encoding='utf-8')
    design = (ROOT / 'design/tools/designdef.py').read_text(encoding='utf-8')
    for dark in (False, True):
        mine, theirs = tokens(css, dark), tokens(blog, dark)
        theme = 'dark' if dark else 'light'
        if not mine:
            problems.append(f'site/docs.css: no {theme} token block')
        for name, value in mine.items():
            if name in theirs:
                if theirs[name].lower() != value.lower():
                    problems.append(f'site/docs.css: --{name} is {value} in the {theme} theme, and site/blog.css has {theirs[name]}')
            else:
                m = re.search(r'\("%s",\s*"([0-9a-f]{6})",\s*"([0-9a-f]{6})"\)' % re.escape(name), design)
                if not m:
                    problems.append(f'site/docs.css: --{name} is no token of site/blog.css or of design/tools/designdef.py')
                elif '#' + m.group(2 if dark else 1) != value.lower():
                    problems.append(f'site/docs.css: --{name} is {value} in the {theme} theme, and the design has #{m.group(2 if dark else 1)}')
    rest = re.sub(r'(?<![\w-]):root \{.*?\}', '', re.sub(r'@media \(prefers-color-scheme: dark\) \{\s*:root \{.*?\}\s*\}', '', css, flags=re.S), flags=re.S)
    rest = re.sub(r'/\*.*?\*/', '', rest, flags=re.S)
    loose = sorted(set(re.findall(r'#[0-9a-fA-F]{3,8}\b', rest)))
    if loose:
        problems.append('site/docs.css: a color outside the two token blocks: ' + ' '.join(loose))
    # and every page builds, with a file behind each link to the docs' own
    # addresses: a page, a page's text, the style and the script. A link to
    # the rest of the site is followed where the whole site is built
    # (`make check-blog`, mk/blog.py)
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        try:
            build(out)
        except Fault as e:
            problems.append(str(e))
        else:
            problems += dead_links(out) + loose_marks(out)
    # the translations: what is wrong, never what is missing
    names = {'frame'} | {i18n.table_name(page.entry) for page in built.values()}
    for b in books:
        if b['id'] in ('frame', 'home'):
            problems.append(f'docs/nav.txt: a book cannot be called {b["id"]}: that is a table of site/i18n/docs/')
    problems += i18n.faults(names)
    return problems


def loose_marks(out):
    """A built page that still shows the marks of bold: a ** that made no
    bold word, which a reader would see as two stars"""
    problems = []
    for page in sorted(out.rglob('*.html')):
        text = page.read_text(encoding='utf-8')
        m = re.search(r'<article.*?</article>', text, re.S)
        body = re.sub(r'<(pre|code)\b.*?</\1>', '', m.group(0) if m else text, flags=re.S)
        for hit in re.findall(r'[^<>\n]{0,40}\*\*[^<>\n]{0,20}', body):
            problems.append(f'{page.relative_to(out).as_posix()}: two stars show in the page, a bold that did not form: "{html.unescape(hit).strip()}"')
    return problems


def dead_links(out):
    """Each link of a built page to an address of the docs, in any language,
    that no file of the build answers"""
    problems = []
    for page in sorted(out.rglob('*.html')):
        rel = page.relative_to(out).as_posix()
        for href in sorted(set(re.findall(r'\b(?:href|src)="([^"]+)"', page.read_text(encoding='utf-8')))):
            path = href[len(SITE):] if href.startswith(SITE + '/') else href
            path = path.partition('#')[0].partition('?')[0]
            if not re.match(r'(?:/[a-z]{2}(?:-[a-z]+)?)?/docs(?:[/.]|$)', path):
                continue
            file = out / path.lstrip('/')
            if path.endswith('/') or file.is_dir():
                file = file / 'index.html'
            if not file.is_file():
                problems.append(f'{rel}: it links to {href}, and the build has no such file')
    return problems


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', type=Path)
    ap.add_argument('--check', action='store_true')
    args = ap.parse_args()
    if args.check:
        problems = check()
        for p in problems:
            print('check-docs: ' + p, file=sys.stderr)
        if problems:
            return 1
        print('check-docs: ok')
        return 0
    if not args.out:
        ap.error('--out OUT, or --check')
    try:
        n, rows, quiet, left = build(args.out)
        print(f'docs: {n} pages, {rows} search entries' + (f' ({quiet} pages not announced: noindex, not in the sitemap)' if quiet else ''))
        if any(left.values()):
            print('docs: texts shown in English: ' + ', '.join(f'{code} {n}' for code, n in left.items() if n)
                  + ' (python3 mk/site_docs_i18n.py --todo)')
    except Fault as e:
        print(f'docs: {e}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
