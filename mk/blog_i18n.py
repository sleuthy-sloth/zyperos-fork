#!/usr/bin/env python3
"""zyperos.com's posts and handheld pages in each of ZyperOS's languages.

mk/blog.py writes every post, handheld page, the blog's list, its feed and
the handhelds' hub in each language of site/i18n/languages.json: English at
/blog/ and /handhelds/, every other one in its folder, /<dir>/blog/<slug>/
and /<dir>/handhelds/<slug>/, beside its home page /<dir>/ (mk/site_i18n.py).
One language is one folder, so a link in it only gets the prefix. The slugs
and the headings' ids stay English: a link and a #part reach the same place
in every language.

The translations, English text to translation, one file per language:

    site/i18n/pages/<code>.json             the words mk/blog.py writes around
                                             the articles; {name} is where a
                                             value goes (a version, a date)
    site/i18n/blog/<slug>/<code>.json       a post's title, description,
                                             summary, crumb, and every text
                                             of its article
    site/i18n/handhelds/<slug>/<code>.json  a handheld page's, with its name,
                                             short and crumb

An article's texts are read as mk/site_i18n.py reads the home page: a
block's words with their marks (a, strong, code...), a loose run of words, an
alt, aria-label or title. A <pre> stays as it is. A translation keeps the
English text's marks and links as they are (it may move them in its
sentence, never cross two), its [yes:], [no:] and [unk] in the same order,
and a page word's {places}. A text with no translation shows
in English, and make check-blog fails on it, and on a translation no text
uses any more: a change to an English post brings its translations with it.

    python3 mk/blog_i18n.py --source pages|blog/<slug>|handhelds/<slug>
                            the English texts of one table, as JSON
    python3 mk/blog_i18n.py --todo [--lang CODE]
                            what each table lacks, keeps unused or changes
"""

import argparse
import html
import importlib.util
import json
import re
import sys
from datetime import date
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SITE = "https://zyperos.com"
DATA = ROOT / "site" / "i18n"
MONTHS = ("January", "February", "March", "April", "May", "June", "July", "August", "September",
          "October", "November", "December")


def _site_i18n():
    spec = importlib.util.spec_from_file_location("site_i18n", ROOT / "mk" / "site_i18n.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


I18N = _site_i18n()
LANGS = I18N.LANGS
ARTICLE_SKIP = I18N.SKIP | {"pre"}

# Every table asked during a build: (path, language code) -> the texts asked,
# in the order the page has them
ASKED = {}


def read(path):
    return json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {}


class Lang:
    """One language of the site, as mk/blog.py writes its pages."""

    def __init__(self, L):
        self.L, self.code, self.dir, self.hreflang, self.og = L, L["code"], L["dir"], L["hreflang"], L["og"]
        self.english = not self.dir
        self.table = DATA / "pages" / ("%s.json" % self.code)
        self.words = {} if self.english else read(self.table)
        self.asked = ASKED.setdefault((self.table, self.code), {})

    def tr(self, text, ctx=None, **values):
        """A word or sentence mk/blog.py writes, in this language. ctx tells
        two uses of one English text apart (its key is "ctx|text")."""
        k = "%s|%s" % (ctx, text) if ctx else text
        self.asked[k] = None
        said = text if self.english else (self.words.get(k) or text)
        return said.format(**values) if values else said

    def day(self, iso):
        d = date.fromisoformat(iso)
        # Every month asked, not only this one: a post of another month needs no new words
        months = [self.tr(m) for m in MONTHS]
        return self.tr("{day} {month} {year}", day=d.day, month=months[d.month - 1],
                       month_number=d.month, year=d.year)

    def path(self, path):
        """A path of the site in this language: /blog/x/ is /pt-br/blog/x/"""
        return ("/" + self.dir if self.dir else "") + path

    def url(self, path):
        return SITE + self.path(path)

    def links(self, page):
        """The page's links to the blog, the handhelds, the home page and the
        other pages in every language, to this language's; the rest are one page"""
        if self.english:
            return page
        here = "/" + self.dir
        page = re.sub(r'\b(href|action)="/(%s)/' % I18N.LOCAL, r'\1="%s/\2/' % here, page)
        return re.sub(r'\bhref="/(#[^"]*)?"', lambda m: 'href="%s/%s"' % (here, m.group(1) or ""), page)


class Texts:
    """A post's or a handheld page's own table in one language."""

    def __init__(self, kind, slug, lang):
        self.lang = lang
        self.file = DATA / kind / slug / ("%s.json" % lang.code)
        self.words = {} if lang.english else read(self.file)
        self.asked = ASKED.setdefault((self.file, lang.code), {})

    def say(self, english):
        """One of its keys' values (plain text)"""
        k = I18N.key(english)
        self.asked[k] = None
        return english if self.lang.english else (self.words.get(k) or english)

    def article(self, body):
        """Its article with every text in this language"""
        for _, _, _, english in I18N.segments(body, ARTICLE_SKIP):
            self.asked[I18N.key(english)] = None
        if self.lang.english:
            return body
        return I18N.say_all(body, self.words, ARTICLE_SKIP)[0]


def languages():
    return [Lang(L) for L in LANGS]


def tags(text):
    return sorted(re.findall(r"<[^>]+>", text))


def marks(text):
    return re.findall(r"\[(yes|no|unk)\b", text)


VOID = {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "source", "track", "wbr"}


def nested(text):
    """Whether a text's marks close in the order they open: a translation may
    move a mark in its sentence, never cross two"""
    stack = []
    for m in re.finditer(r"<(/?)([a-zA-Z][\w-]*)[^>]*?(/?)>", text):
        close, tag, selfclosed = m.group(1), m.group(2).lower(), m.group(3)
        if tag in VOID or selfclosed:
            continue
        if not close:
            stack.append(tag)
        elif not stack or stack.pop() != tag:
            return False
    return not stack


def places(text):
    return sorted(set(re.findall(r"\{(\w+)\}", text)))


# A date may name its month by its number instead ({year}年{month_number}月{day}日)
DATE = "{day} {month} {year}"


def places_kept(english, said):
    """A page word's translation has the English text's {places}; the date
    has its day, its year, and its month by name or by number"""
    have = set(places(said))
    if english == DATE:
        return {"day", "year"} <= have <= {"day", "month", "month_number", "year"} and bool(have & {"month", "month_number"})
    return have == set(places(english))


def problems():
    """What each table asked in the last build lacks, keeps unused, or changes"""
    out = []
    for (path, code), asked in sorted(ASKED.items(), key=lambda a: (str(a[0][0]), a[0][1])):
        if code == LANGS[0]["code"]:
            continue
        words = read(path)
        rel = path.relative_to(ROOT)
        lacks = sorted(t for t in asked if not words.get(t))
        unused = sorted(w for w in words if w not in asked)
        page_words = path.parent.name == "pages"
        changed = sorted(t for t in asked if words.get(t) and (
            tags(t) != tags(words[t]) or marks(t) != marks(words[t]) or (nested(t) and not nested(words[t]))
            or (page_words and not places_kept(t.rpartition("|")[2], words[t]))))
        if lacks:
            out.append("%s lacks %d: %s" % (rel, len(lacks), " | ".join(t[:60] for t in lacks[:4])))
        if unused:
            out.append("%s keeps %d no text uses: %s" % (rel, len(unused), " | ".join(t[:60] for t in unused[:4])))
        if changed:
            out.append("%s changes the marks, links or {places} of %d, or crosses its marks: %s" % (rel, len(changed), " | ".join(t[:60] for t in changed[:4])))
    # A table for a post or page that is gone
    for kind in ("blog", "handhelds"):
        for d in sorted((DATA / kind).glob("*")) if (DATA / kind).is_dir() else ():
            if not (ROOT / "site" / kind / (d.name + ".html")).is_file():
                out.append("%s: no site/%s/%s.html any more" % (d.relative_to(ROOT), kind, d.name))
    return out


def gaps():
    """{code: texts shown in English} after a build"""
    n = {}
    for (path, code), asked in ASKED.items():
        if code != LANGS[0]["code"]:
            words = read(path)
            n[code] = n.get(code, 0) + sum(1 for t in asked if not words.get(t))
    return n


def _blog():
    sys.path.insert(0, str(ROOT / "mk"))
    import blog
    return blog


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--source", help="pages, blog/<slug> or handhelds/<slug>: its English texts")
    ap.add_argument("--todo", action="store_true", help="what each table lacks, keeps unused or changes")
    ap.add_argument("--lang", help="only this language (--todo)")
    a = ap.parse_args()
    blog = _blog()
    blog.render_all()
    if a.source:
        path = DATA / (a.source + "/en.json") if a.source != "pages" else DATA / "pages" / "en.json"
        asked = blog.blog_i18n.ASKED.get((path, "en"), {})
        if not asked:
            ap.error("no table %s" % a.source)
        print(json.dumps(list(asked), ensure_ascii=False, indent=1))
        return 0
    if a.todo:
        found = [p for p in blog.blog_i18n.problems() if not a.lang or "/%s.json" % a.lang in p]
        for p in found:
            print(p)
        return 1 if found else 0
    ap.print_help()
    return 0


if __name__ == "__main__":
    sys.exit(main())
