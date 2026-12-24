#!/usr/bin/env python3
"""Write zyperos.com's home page, and its download page, in each of ZyperOS's languages.

python3 mk/site_i18n.py --out OUT          the pages, from OUT/index.html
python3 mk/site_i18n.py --out OUT --check  what a language lacks or keeps unused
python3 mk/site_i18n.py --out OUT --source the English texts, for a translator
python3 mk/site_i18n.py --out OUT --lost   the 404 page in each language

mk/site.sh runs it after the shared header is in, on the English page as it
is served. English is the source: site/index.html and the words its scripts
pass to t(). site/i18n/languages.json lists the languages (ZyperOS's own
ten); site/i18n/<code>.json maps each English text to that language. A text
is one of:

- a block's words: an element that holds only words and inline marks (b, a,
  span, br...), whole, its marks kept (the translation keeps them too)
- a loose run of words beside a picture or a control
- an alt, aria-label, title or placeholder, and the page's title, description
  and social card texts
- a handheld's title, line and screenshot descriptions in #device-data
- a word the page's scripts pass to t() (site/*.js), which the page gets in
  #page-words

Each language's page is /<dir>/index.html: its lang, canonical address and
social card locale, a <base> so its pictures and scripts are the home page's,
links to its own sections, hreflang links to every language (on the English
page too), and the language list (<!--i18n:languages-->). A text with no
translation stays English on the page; --check (and mk/blog.py --check)
fails on it, and on a translation no text uses any more. An element with
data-own-words brings its own in each language (mk/site_videos.py): its texts
are not the page's.

The download page (PAGES) is in each language too, at /<dir>/download/, from
its own table, site/i18n/download/<code>.json, and the t() words of
downloads.js and header.js. Its links are texts of their own, so a
download's address (which names its release) is in none, and the release it
offers is {version} in its texts: a new release needs no new translation.
"""
import argparse
import html
import json
import re
import sys
from html.parser import HTMLParser
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SITE = "https://zyperos.com"
DATA = ROOT / "site" / "i18n"
LANGS = json.loads((DATA / "languages.json").read_text(encoding="utf-8"))["languages"]
INLINE = {"a", "b", "strong", "i", "em", "span", "br", "small", "sup", "sub", "code", "kbd", "abbr", "s", "u", "mark", "q", "time"}
SKIP = {"script", "style", "svg", "noscript", "template", "textarea"}
VOID = {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "source", "track", "wbr"}
ATTRS = ("alt", "aria-label", "title", "placeholder")
META = {"description", "og:title", "og:description", "og:image:alt", "twitter:title", "twitter:description", "twitter:image:alt"}
SCRIPTS = ("landing.js", "hero.js", "player-two.js", "music.js", "header.js")
# t('...') in SCRIPTS: an escape, or any other character that is not the quote;
# [^\\] keeps a backslash to the escape alone, so a run of them cannot be split
# two ways (which backtracked exponentially on a string that never closes)
WORDS = re.compile(r"""\bt\((['"])((?:\\.|(?!\1)[^\\])*)\1\s*[,)]""")


def fail(message):
    print("site_i18n:", message, file=sys.stderr)
    sys.exit(1)


def key(text):
    return re.sub(r"\s+", " ", text).strip()


def letters(text):
    return re.search(r"[^\W\d_]", html.unescape(text)) is not None


class Tree(HTMLParser):
    """The page's elements with their places in the text: where each start tag
    begins and ends, and where its end tag begins and ends"""

    def __init__(self, text):
        super().__init__(convert_charrefs=False)
        self.text, self.lines = text, [0] + [m.end() for m in re.finditer("\n", text)]
        self.root = {"tag": "#root", "attrs": {}, "children": []}
        self.stack = [self.root]
        self.feed(text)
        self.close()

    def at(self):
        line, col = self.getpos()
        return self.lines[line - 1] + col

    def handle_starttag(self, tag, attrs, closed=False):
        start = self.at()
        node = {"tag": tag, "attrs": dict(attrs), "start": start, "open_end": start + len(self.get_starttag_text()), "children": []}
        self.stack[-1]["children"].append(node)
        if tag in VOID or closed:
            node["close_start"] = node["close_end"] = node["open_end"]
        else:
            self.stack.append(node)

    def handle_startendtag(self, tag, attrs):
        self.handle_starttag(tag, attrs, closed=True)

    def handle_endtag(self, tag):
        start = self.at()
        for i in range(len(self.stack) - 1, 0, -1):
            if self.stack[i]["tag"] == tag:
                for open_node in self.stack[i + 1:]:
                    open_node["close_start"] = open_node["close_end"] = start
                self.stack[i]["close_start"], self.stack[i]["close_end"] = start, self.text.index(">", start) + 1
                del self.stack[i:]
                return

    def _text(self, raw):
        self.stack[-1]["children"].append({"tag": "#text", "start": self.at(), "raw": raw})

    def handle_data(self, data):
        self._text(data)

    def handle_entityref(self, name):
        self._text(f"&{name};")

    def handle_charref(self, name):
        self._text(f"&#{name};")


def inline_only(node, inline=INLINE):
    for c in node["children"]:
        if c["tag"] == "#text":
            continue
        if c["tag"] in SKIP or c["tag"] not in inline or not inline_only(c, inline):
            return False
    return True


def segments(page, skip=SKIP, inline=INLINE):
    """Every text of the page: (kind, start, end, English) by its place. A
    post's article leaves its <pre> out too (mk/blog_i18n.py): a command
    reads the same in every language."""
    tree, out = Tree(page), []

    def attrs(node):
        a = node["attrs"]
        raw = page[node["start"]:node["open_end"]]
        names = list(ATTRS)
        if node["tag"] == "meta" and (a.get("name") in META or a.get("property") in META):
            names.append("content")
        for name in names:
            value = a.get(name)
            if not value or not letters(value):
                continue
            m = re.search(rf'\s{name}="([^"]*)"', raw)
            if m:
                out.append(("attr", node["start"] + m.start(1), node["start"] + m.end(1), html.unescape(m.group(1))))

    def walk(node):
        if node["tag"] in skip or node["attrs"].get("translate") == "no" or "data-own-words" in node["attrs"]:
            return
        if node["tag"] != "#root":
            attrs(node)
        if node["tag"] not in ("#root", "#text") and node["children"] and inline_only(node, inline):
            inner = page[node["open_end"]:node["close_start"]]
            if letters(inner):
                lead = len(inner) - len(inner.lstrip())
                body = inner.strip()
                out.append(("block", node["open_end"] + lead, node["open_end"] + lead + len(body), body))
                return
        for c in node["children"]:
            if c["tag"] in skip:
                continue
            if c["tag"] == "#text":
                body = c["raw"].strip()
                if body and letters(body):
                    lead = len(c["raw"]) - len(c["raw"].lstrip())
                    out.append(("text", c["start"] + lead, c["start"] + lead + len(body), body))
            else:
                walk(c)

    walk(tree.root)
    return out


def device_texts(data):
    for d in data["devices"]:
        for field in ("title", "line"):
            if d.get(field):
                yield d[field]
        yield from (v for v in d.get("alts", {}).values() if v)


# Pages beside the home page in every language too: /<dir>/<name>/, each from
# its own table, site/i18n/<name>/<code>.json, with the t() words of its scripts
PAGES = {"download": ("downloads.js", "header.js"), "tip": ("tip.js", "header.js"), "fix": ("header.js",)}
# The parts of the site with an address in every language: a page's links to
# them, and its header's, stay in its language
LOCAL = "|".join(["blog", "handhelds", "docs", *PAGES])


def script_words(names=SCRIPTS):
    words = []
    for name in names:
        f = ROOT / "site" / name
        if f.is_file():
            for m in WORDS.finditer(f.read_text(encoding="utf-8")):
                w = m.group(2).encode().decode("unicode_escape") if "\\" in m.group(2) else m.group(2)
                if w not in words:
                    words.append(w)
    return words


DEVICE_DATA = re.compile(r'(<script type="application/json" id="device-data">)(.*?)(</script>)', re.S)
LINKED_DATA = re.compile(r'(<script type="application/ld\+json">)(.*?)(</script>)', re.S)
SAID_IN_DATA = ("description", "applicationSubCategory")


def data_texts(data):
    """The words a search engine reads in the page's structured data"""
    for node in data.get("@graph", []):
        if node.get("@type") == "SoftwareApplication":
            yield from (node[f] for f in SAID_IN_DATA if node.get(f))


QUESTION = re.compile(r"<details\b[^>]*\bdata-faq\b[^>]*>(.*?)</details>", re.S)


def plain(fragment):
    """A piece of the page as the words a reader sees, its marks hidden from screen readers left out"""
    fragment = re.sub(r'<span aria-hidden="true">.*?</span>', "", fragment, flags=re.S)
    text = re.sub(r"<[^>]+>", "", re.sub(r"</(p|span|li|div)>", r"</\1> ", fragment))
    return re.sub(r"\s+", " ", html.unescape(text)).strip()


def questions(page):
    """The page's questions (<details data-faq>) and their answers (its paragraphs; a line each
    handheld has its own of joins them all, since each names its handheld)"""
    for m in QUESTION.finditer(page):
        asked = re.search(r"<summary>(.*?)</summary>", m.group(1), re.S)
        if not asked:
            fail("a question of the page has no summary")
        answer = " ".join(plain(p) for p in re.findall(r"<p\b[^>]*>(.*?)</p>", m.group(1)[asked.end():], re.S))
        if not answer:
            fail(f"the page's question '{plain(asked.group(1))}' has no answer")
        yield plain(asked.group(1)), answer


def linked_data(page, lang, say=None):
    """The structured data in this language: the firmware's words in it, and the page itself as a
    WebPage in it (the site is English; this page is in its own language)"""
    m = LINKED_DATA.search(page)
    if not m:
        fail("the home page has no structured data")
    data = json.loads(m.group(2))
    for node in data["@graph"]:
        if say and node.get("@type") == "SoftwareApplication":
            for f in SAID_IN_DATA:
                if node.get(f) and say(node[f]) is not None:
                    node[f] = say(node[f])
    title = re.search(r"<title>(.*?)</title>", page, re.S)
    url = f'{SITE}/{lang["dir"]}/' if lang["dir"] else f"{SITE}/"
    data["@graph"].append({"@type": "WebPage", "@id": f"{url}#webpage", "url": url,
                           "name": html.unescape(title.group(1)) if title else "ZyperOS",
                           "inLanguage": lang["hreflang"], "isPartOf": {"@id": f"{SITE}/#website"},
                           "about": {"@id": f"{SITE}/#software"}})
    asked = [{"@type": "Question", "name": q, "acceptedAnswer": {"@type": "Answer", "text": a}}
             for q, a in questions(page)]
    if asked:
        data["@graph"].append({"@type": "FAQPage", "@id": f"{url}#questions", "url": url,
                               "inLanguage": lang["hreflang"], "isPartOf": {"@id": f"{SITE}/#website"},
                               "mainEntity": asked})
    text = json.dumps(data, ensure_ascii=False, indent=1).replace("</", "<\\/")
    return page[:m.start(2)] + "\n" + text + "\n" + page[m.end(2):]


def source_texts(page):
    texts = [key(s[3]) for s in segments(page)]
    m = DEVICE_DATA.search(page)
    if m:
        texts += [key(t) for t in device_texts(json.loads(m.group(2).replace("<\\/", "</")))]
    m = LINKED_DATA.search(page)
    if m:
        texts += [key(t) for t in data_texts(json.loads(m.group(2)))]
    texts += script_words()
    seen, out = set(), []
    for t in texts:
        if t and t not in seen:
            seen.add(t)
            out.append(t)
    return out


def say_all(page, words, skip=SKIP, inline=INLINE):
    """page with every text that has a translation in words put in its place,
    and the set of texts that have none (they stay English)"""
    missing, out = set(), page
    for kind, start, end, english in sorted(segments(page, skip, inline), key=lambda s: s[1], reverse=True):
        k = key(english)
        if words.get(k):
            out = out[:start] + (html.escape(words[k], quote=True) if kind == "attr" else words[k]) + out[end:]
        else:
            missing.add(k)
    return out, missing


# A page of PAGES: a link is a text of its own (a download's address names
# its release), and the release it offers is {version} in its texts, so a
# new release needs no new translation
PAGE_INLINE = INLINE - {"a"}
RELEASE = re.compile(r"data-download-version>([^<]+)<")


def release_of(page):
    m = RELEASE.search(page)
    return m.group(1).strip() if m else None


def unversioned(text, version):
    return text.replace(version, "{version}") if version else text


def page_texts(page, name):
    """A page of PAGES: every text of it, and its scripts' words"""
    version = release_of(page)
    seen, out = set(), []
    for t in [unversioned(key(seg[3]), version) for seg in segments(page, inline=PAGE_INLINE)] + script_words(PAGES[name]):
        if t and t not in seen:
            seen.add(t)
            out.append(t)
    return out


def page_table(name, code):
    f = DATA / name / f"{code}.json"
    return json.loads(f.read_text(encoding="utf-8")) if f.is_file() else {}


def table(code):
    f = DATA / f"{code}.json"
    return json.loads(f.read_text(encoding="utf-8")) if f.is_file() else {}


def home(L):
    return "/" + (L["dir"] + "/" if L["dir"] else "")


def languages_list(current, hrefs=None):
    """The footer's list: each language in its own words, to this page in it
    (hrefs: {code: address}; the home pages when none)"""
    return "".join(
        f'<a href="{(hrefs or {}).get(L["code"], home(L))}" hreflang="{L["hreflang"]}" lang="{L["hreflang"]}" translate="no"'
        + (' aria-current="page"' if L["code"] == current else "") + f'>{html.escape(L["name"])}</a>' for L in LANGS)


LANG_MENU = re.compile(r'<li class="zy-site-header__lang"[^>]*>.*?</details></li>', re.S)


def lang_menu(current, hrefs, word):
    """The shared header's globe (mk/site_header.py): this page in each
    language, each in its own words, and the offer each makes to a browser
    that asks for it (site/header.js). word is "Language" in the page's own."""
    here = next(L for L in LANGS if L["code"] == current)
    items = "".join(
        f'<li><a href="{hrefs.get(L["code"], home(L))}" hreflang="{L["hreflang"]}" lang="{L["hreflang"]}"'
        + (' aria-current="page"' if L["code"] == current else "")
        + f' data-offer="{html.escape(L["offer"], quote=True)}" data-close="{html.escape(L["close"], quote=True)}">{html.escape(L["name"])}</a></li>'
        for L in LANGS)
    return (f'<li class="zy-site-header__lang" translate="no"><details class="zy-lang">'
            f'<summary aria-label="{html.escape(word, quote=True)}: {html.escape(here["name"], quote=True)}">'
            f'<img src="/pixel/icons/globe.png" width="80" height="80" alt=""><span>{html.escape(here["short"])}</span></summary>'
            f'<ul>{items}</ul></details></li>')


# First in the head, before anything is drawn: a visitor who comes from a page
# of ours goes on in the language they picked (the zy_lang cookie; before it,
# localStorage: site/header.js), when this page has a copy in it. The page
# stays hidden on the way, so its own language is never seen, and shows again
# if the other page does not come. Any other way in opens the page as it is.
PICKED = '''<script>(function(p){try{var d=document,r=d.documentElement,k=(d.cookie.match(/(?:^|; )zy_lang=([\\w-]+)/)||[])[1];
if(!k)try{k=localStorage.getItem('zyperos-language')}catch(e){}
k=String(k||'').toLowerCase();if(!p[k]||k===r.lang.toLowerCase()||d.referrer.indexOf(location.origin+'/'))return;
var show=function(){r.style.visibility=''};r.style.visibility='hidden';setTimeout(show,4000);addEventListener('pageshow',function(e){if(e.persisted)show()});
location.replace(p[k]+location.search+location.hash)}catch(e){}})(%s)</script>
'''


def picked_first(page, hrefs):
    """The page with PICKED first in its head, after its charset. hrefs:
    {code: path} of the page in each language it has"""
    script = PICKED % json.dumps({L["hreflang"].lower(): hrefs[L["code"]] for L in LANGS if L["code"] in hrefs}, separators=(",", ":"))
    return re.sub(r"<head>\n?(\s*<meta charset[^>]*>\n?)?", lambda m: m.group(0) + script, page, count=1)


def alternates(hrefs=None):
    """hreflang links to each language's address of a page (hrefs: {code:
    path}; the home pages when none), and English as the default"""
    hrefs = hrefs or {L["code"]: home(L) for L in LANGS}
    tags = [f'<link rel="alternate" hreflang="{L["hreflang"]}" href="{SITE}{hrefs[L["code"]]}">' for L in LANGS if L["code"] in hrefs]
    return "\n".join(tags + [f'<link rel="alternate" hreflang="x-default" href="{SITE}{hrefs[LANGS[0]["code"]]}">'])


def head_and_links(page, lang):
    """The parts every language's page gets: the list, the alternates"""
    if page.count("<!--i18n:languages-->") != 1:
        fail("site/index.html needs one <!--i18n:languages--> (the footer's language list)")
    page = page.replace("<!--i18n:languages-->", languages_list(lang["code"]))
    canonical = re.search(r'<link rel="canonical" href="[^"]*">', page)
    if not canonical:
        fail("the home page has no canonical link")
    return page[:canonical.end()] + "\n" + alternates() + page[canonical.end():]


def translate(page, lang):
    words, missing = table(lang["code"]), set()
    menu = LANG_MENU.search(page)

    def say(english):
        k = key(english)
        if k in words and words[k]:
            return words[k]
        missing.add(k)
        return None

    out = page
    for kind, start, end, english in sorted(segments(page), key=lambda s: s[1], reverse=True):
        said = say(english)
        if said is not None:
            out = out[:start] + (html.escape(said, quote=True) if kind == "attr" else said) + out[end:]
    m = DEVICE_DATA.search(out)
    if m:
        data = json.loads(m.group(2).replace("<\\/", "</"))
        for d in data["devices"]:
            for field in ("title", "line"):
                if d.get(field) and say(d[field]) is not None:
                    d[field] = say(d[field])
            d["alts"] = {k: (say(v) or v) for k, v in d.get("alts", {}).items()}
        text = json.dumps(data, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")
        out = out[:m.start(2)] + text + out[m.end(2):]
    out = linked_data(out, lang, say)
    page_words = {w: words[w] for w in script_words() if words.get(w)}
    missing |= {w for w in script_words() if not words.get(w)}
    here = f'/{lang["dir"]}/'
    # The header's globe on this language's home
    if menu:
        out = LANG_MENU.sub(lambda m: lang_menu(lang["code"], {L["code"]: home(L) for L in LANGS}, words.get("Language") or "Language"), out, count=1)
    # The blog, the handheld pages (mk/blog.py) and PAGES are in this language too
    out = re.sub(rf'href="/({LOCAL})/', rf'href="{here}\1/', out)
    out = out.replace('<html lang="en"', f'<html lang="{lang["hreflang"]}"', 1)
    out = re.sub(r'(<link rel="canonical" href=")[^"]*(")', rf"\g<1>{SITE}{here}\2", out, count=1)
    out = re.sub(r'(<meta property="og:url" content=")[^"]*(")', rf"\g<1>{SITE}{here}\2", out, count=1)
    out = re.sub(r'(<meta property="og:locale" content=")[^"]*(")', rf'\g<1>{lang["og"]}\2', out, count=1)
    # Shared with the picture in its language (tools/site-og.py)
    out = out.replace(f'{SITE}/og/en/', f'{SITE}/og/{lang["dir"]}/')
    # Its other pictures, styles and scripts are the home page's; its own sections' links stay on it
    out = out.replace('<meta charset="utf-8">', '<meta charset="utf-8">\n<base href="/">', 1)
    out = re.sub(r'href="/?#', f'href="{here}#', out)
    # The header's home is this language's home
    out = re.sub(r'(class="zy-site-header__home" href=")/(")', rf"\g<1>{here}\2", out)
    words_json = json.dumps(page_words, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")
    out = out.replace("</head>", f'<script type="application/json" id="page-words">{words_json}</script>\n</head>', 1)
    return out, missing


def page_build(out, name):
    """A page of PAGES in every language: English at /<name>/, each other
    one at /<dir>/<name>/, from the English page as it is served, with its
    hreflang links, its globe to the page in each language, its own links
    (the blog, the handhelds, the home page) in its language, its scripts'
    words, and the page itself as a WebPage in its language"""
    f = out / name / "index.html"
    english = f.read_text(encoding="utf-8")
    hrefs = {L["code"]: f"{home(L)}{name}/" for L in LANGS}
    version = release_of(english)
    canonical = re.search(r'<link rel="canonical" href="[^"]*">', english)
    if not canonical:
        fail(f"/{name}/ has no canonical link")
    english = picked_first(english[:canonical.end()] + "\n" + alternates(hrefs) + english[canonical.end():], hrefs)
    gaps = {}
    for lang in LANGS:
        here = hrefs[lang["code"]]
        url = SITE + here
        said_table = {} if not lang["dir"] else page_table(name, lang["code"])
        # The page's texts with this release in them; its scripts' words keep their {version}
        words = {unversioned_back(k, version): unversioned_back(v, version) for k, v in said_table.items()}
        page = english
        if lang["dir"]:
            page, missing = say_all(page, words, inline=PAGE_INLINE)
            gaps[lang["code"]] = len(missing)
            prefix = "/" + lang["dir"]
            page = re.sub(rf'\b(href|action)="/({LOCAL})/', rf'\1="{prefix}/\2/', page)
            page = re.sub(r'\bhref="/(#[^"]*)?"', lambda m: f'href="{prefix}/{m.group(1) or ""}"', page)
            page = page.replace('<html lang="en"', f'<html lang="{lang["hreflang"]}"', 1)
            page = re.sub(r'(<link rel="canonical" href=")[^"]*(")', rf"\g<1>{url}\2", page, count=1)
            page = re.sub(r'(<meta property="og:url" content=")[^"]*(")', rf"\g<1>{url}\2", page, count=1)
            page = page.replace(f'{SITE}/og/en/', f'{SITE}/og/{lang["dir"]}/')
            said = {w: said_table[w] for w in script_words(PAGES[name]) if said_table.get(w)}
            said_json = json.dumps(said, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")
            page = page.replace("</head>", f'<script type="application/json" id="page-words">{said_json}</script>\n</head>', 1)
        if '<meta property="og:locale"' not in page:
            page = re.sub(r'(<meta property="og:url" content="[^"]*">)', rf'\1\n<meta property="og:locale" content="{lang["og"]}">', page, count=1)
        word = table(lang["code"]).get("Language") if lang["dir"] else "Language"
        page = LANG_MENU.sub(lambda m: lang_menu(lang["code"], hrefs, word or "Language"), page, count=1)
        title = re.search(r"<title>(.*?)</title>", page, re.S)
        desc = re.search(r'<meta name="description" content="([^"]*)"', page)
        data = {"@context": "https://schema.org", "@graph": [{
            "@type": "WebPage", "@id": f"{url}#webpage", "url": url,
            "name": html.unescape(title.group(1).strip()) if title else "ZyperOS",
            "description": html.unescape(desc.group(1)) if desc else "",
            "inLanguage": lang["hreflang"], "isPartOf": {"@id": f"{SITE}/#website"},
            "about": {"@id": f"{SITE}/#software"}}]}
        ld = json.dumps(data, ensure_ascii=False, indent=1).replace("</", "<\\/")
        page = page.replace("</head>", f'<script type="application/ld+json">\n{ld}\n</script>\n</head>', 1)
        target = out / lang["dir"] / name if lang["dir"] else out / name
        target.mkdir(parents=True, exist_ok=True)
        (target / "index.html").write_text(page, encoding="utf-8")
    gap = ", ".join(f"{c} {n} untranslated" for c, n in gaps.items() if n)
    print(f"i18n: /{name}/ in {len(LANGS)} languages" + (f" ({gap}, shown in English)" if gap else ""))


LOST_LANGS = "/*i18n:languages*/[]"
LOST_SCRIPT = re.compile(r"<script>.*?</script>\n", re.S)


def lost_pages(out):
    """The page for an address that is not there, in each language:
    /<dir>/404.html, which the host serves for an unknown address under
    /<dir>/, from site/i18n/404/<code>.json. The English one, for every other
    unknown address, gets the languages its script picks from. Run before
    mk/site_header.py, which gives each its header in its words."""
    f = out / "404.html"
    english = f.read_text(encoding="utf-8")
    if english.count(LOST_LANGS) != 1:
        fail(f"site/404.html needs one {LOST_LANGS} (the languages its script picks from)")
    for lang in LANGS[1:]:
        page, _ = say_all(english, page_table("404", lang["code"]), inline=PAGE_INLINE)
        page = LOST_SCRIPT.sub("", page, count=1)
        page = page.replace('<html lang="en"', f'<html lang="{lang["hreflang"]}"', 1).replace('href="/"', f'href="{home(lang)}"')
        (out / lang["dir"]).mkdir(exist_ok=True)
        (out / lang["dir"] / "404.html").write_text(page, encoding="utf-8")
    picks = json.dumps([[L["hreflang"], L["dir"]] for L in LANGS], separators=(",", ":"))
    f.write_text(english.replace(LOST_LANGS, picks), encoding="utf-8")


def lost_check(out):
    english = (ROOT / "site" / "404.html").read_text(encoding="utf-8")
    texts = {key(s[3]) for s in segments(english, inline=PAGE_INLINE)}
    problems = []
    for lang in LANGS[1:]:
        words = page_table("404", lang["code"])
        rel = f"site/i18n/404/{lang['code']}.json"
        problems += [f"{rel} lacks: {t[:60]}" for t in sorted(texts) if not words.get(t)]
        problems += [f"{rel} keeps a text no page uses: {t[:60]}" for t in sorted(words) if t not in texts]
        if not (out / lang["dir"] / "404.html").is_file():
            problems.append(f"no /{lang['dir']}/404.html in the build")
    return problems


def unversioned_back(text, version):
    return text.replace("{version}", version) if version else text


def build(out):
    for name in PAGES:
        page_build(out, name)
    index = out / "index.html"
    english = index.read_text(encoding="utf-8")
    lines = {}
    for lang in LANGS:
        page = head_and_links(english, lang)
        if not lang["dir"]:
            index.write_text(linked_data(page, lang), encoding="utf-8")
            continue
        page, missing = translate(page, lang)
        (out / lang["dir"]).mkdir(exist_ok=True)
        (out / lang["dir"] / "index.html").write_text(page, encoding="utf-8")
        lines[lang["code"]] = len(missing)
    gaps = ", ".join(f"{c} {n} untranslated" for c, n in lines.items() if n)
    print(f"i18n: {len(LANGS)} languages" + (f" ({gaps}, shown in English)" if gaps else ""))


def page_check(out, name):
    """The same for a page of PAGES, from its table site/i18n/<name>/<code>.json"""
    english = (out / name / "index.html").read_text(encoding="utf-8")
    texts = set(page_texts(english, name))
    problems = []
    for lang in LANGS[1:]:
        words = page_table(name, lang["code"])
        rel = f"site/i18n/{name}/{lang['code']}.json"
        lacks = sorted(t for t in texts if not words.get(t))
        unused = sorted(w for w in words if w not in texts)
        tags = lambda t: sorted(re.findall(r"<[^>]+>", t))
        changed = [t for t in texts if words.get(t) and tags(t) != tags(words[t])]
        if lacks:
            problems.append(f"{rel} lacks {len(lacks)}: " + " | ".join(t[:60] for t in lacks[:5]))
        if unused:
            problems.append(f"{rel} keeps {len(unused)} no text uses: " + " | ".join(t[:60] for t in unused[:5]))
        if changed:
            problems.append(f"{rel} changes the marks of {len(changed)}: " + " | ".join(t[:60] for t in changed[:5]))
        if not (out / lang["dir"] / name / "index.html").is_file():
            problems.append(f"no /{lang['dir']}/{name}/ page in the build")
    return problems


def check(out):
    """What each language lacks, and what it keeps that no text uses"""
    english = (out / "index.html").read_text(encoding="utf-8")
    texts = set(source_texts(english))
    problems = lost_check(out) + [p for name in PAGES for p in page_check(out, name)]
    for lang in LANGS[1:]:
        words = table(lang["code"])
        lacks = sorted(t for t in texts if not words.get(t))
        unused = sorted(w for w in words if w not in texts)
        if lacks:
            problems.append(f"site/i18n/{lang['code']}.json lacks {len(lacks)}: " + " | ".join(t[:60] for t in lacks[:5]))
        if unused:
            problems.append(f"site/i18n/{lang['code']}.json keeps {len(unused)} no text uses: " + " | ".join(t[:60] for t in unused[:5]))
        # A translation keeps the English text's marks and links, as they are
        tags = lambda t: sorted(re.findall(r"<[^>]+>", t))
        changed = [t for t in texts if words.get(t) and tags(t) != tags(words[t])]
        if changed:
            problems.append(f"site/i18n/{lang['code']}.json changes the marks of {len(changed)}: " + " | ".join(t[:60] for t in changed[:5]))
        if not (out / lang["dir"] / "index.html").is_file():
            problems.append(f"no /{lang['dir']}/ page in the build")
    return problems


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", type=Path, required=True, help="mk/site.sh's OUT")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--source", action="store_true", help="print the English texts as JSON")
    ap.add_argument("--lost", action="store_true", help="write the 404 page in each language")
    a = ap.parse_args()
    if a.lost:
        lost_pages(a.out)
    elif a.source:
        page = (a.out / "index.html").read_text(encoding="utf-8")
        print(json.dumps(source_texts(page), ensure_ascii=False, indent=1))
    elif a.check:
        found = check(a.out)
        for p in found:
            print("site_i18n:", p)
        sys.exit(1 if found else 0)
    else:
        build(a.out)
