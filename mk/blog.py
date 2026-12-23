#!/usr/bin/env python3
"""zyperos.com's blog: every post in site/blog/, laid out as pages under /blog/.

A post is one file, site/blog/<slug>.html: a few `key: value` lines, a line of
three dashes, then the article as plain HTML. The slug is the file's name and
the page's address, https://zyperos.com/blog/<slug>/. The keys:

    title        the page's title and its heading, 60 characters at most
    description  for search results and shared links, 155 characters at most
    summary      the line under the title on the blog's index and in llms.txt
    topic        compare, guide, or story
    published    the first day it was on the site, YYYY-MM-DD
    updated      the day its facts last changed, YYYY-MM-DD (the sitemap's lastmod)
    image        a screenshot in res/readme/, by name without .png: the index's card
    image_alt    what that screenshot shows
    crumb        optional: a shorter name for the breadcrumb
    related      optional: up to three slugs for Read next, comma-separated
    share        optional: a share picture of its own (tools/site-og.py), and the
                 three i18n-shots its Brick, its Pixel 2 and its R36S show;
                 share_headline is what it says
    weight       optional: lower comes first among posts of the same day (50)
    device       optional: the handheld a guide is for, an id in site/devices.json
                 (pixel2); its side box points to that handheld's install guide.
                 A post with none is for every handheld: its side box points
                 to the download page and the handhelds' hub

In the article, the first paragraph is the lead, and the ZyperOS box goes
after it. Every <h2> is a line in On this page. An <img src="/img/NAME.png">
is a screenshot from res/readme/, light theme only, copied beside the page,
with its size filled in. In a table cell, [yes: what it has], [no: what it
lacks] and [unk] (or [unk: why]) become the landing page's tick, cross and
dash, the words as the mark's tooltip. Comparison posts end with a Sources section.
First-party guides can explain the product without a research section.
A post written ahead of the release it describes waits in site/blog/drafts/,
which nothing here reads; it goes live when it moves up to site/blog/ with
its days set.

It also writes a page for each handheld a release carries, from
site/handhelds/ (the keys are at "The handheld pages" below), and their hub,
/handhelds/, each page with its share card from site/og/.

Every page here is written in each of ZyperOS's languages too, under the
language's folder (/pt-br/blog/<slug>/), from the translations in site/i18n/
(mk/blog_i18n.py says how they are kept).

mk/site.sh runs this with --out after it lays out the landing page, so
Cloudflare Pages builds the blog with it: python3's standard library only, as
the build image has nothing else. It writes the posts, the index, the RSS
feed, the handheld pages and each one's llms.txt, the sitemap (the landing
page's line included), Handhelds and Blog sections at the end of llms.txt,
and llms-full.txt, which is llms.txt's own top and then every handheld page
and every post's article as text, all from the same files, so none of them
can miss a page.

    python3 mk/blog.py --out DIR [--home-lastmod YYYY-MM-DD]
    python3 mk/blog.py --check    builds the whole site in a scratch folder and
                                  checks it (make check-blog)
"""

import argparse
import hashlib
import importlib.util
import html
from html.parser import HTMLParser
import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from datetime import date, datetime, timezone
from email.utils import format_datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "mk"))
import blog_i18n  # noqa: E402 (beside this file; python3's standard library only)

SRC = ROOT / "site" / "blog"
SHOTS = ROOT / "res" / "readme"
# The lockups every page's header shows: ZyperOS's own, beside the screenshots
# in /img/ but kept in design/brand
BRAND = {"lockup": ROOT / "design" / "brand" / "lockup.png",
         "lockup-light": ROOT / "design" / "brand" / "lockup-light.png",
         # the Board's card (design/tools/site-art.sh), its post's picture
         "board-card": ROOT / "design" / "brand" / "board-card.png"}
# the Board's five steps of an item, drawn on cells (design/tools/export.py)
BRAND.update({"board-step-" + s: ROOT / "design" / "export" / "web" / "things" / ("step-%s.png" % s)
              for s in ("new", "board", "progress", "test", "released")})


def shot(name):
    """A picture by name: ZyperOS's own from design/brand, else a screenshot"""
    return BRAND.get(name) or SHOTS / (name + ".png")
SITE = "https://zyperos.com"
AUTHOR = {"@type": "Person", "@id": SITE + "/#tarik", "name": "Tarik Caramanico", "url": "https://github.com/tarikbc"}
TOPICS = {"compare": ("Comparison", "Comparisons"), "guide": ("Guide", "Guides"), "story": ("Story", "Stories")}
REQUIRED = ("title", "description", "summary", "topic", "published", "updated", "image", "image_alt")
TITLE_MAX, DESC_MAX = 60, 155
INDEX_TITLE = "Guides for the R36S, TrimUI and GKD Pixel 2 | ZyperOS Blog"
INDEX_DESC = ("Guides for ZyperOS on the R36S family, TrimUI and the GKD Pixel 2: installing, Wi-Fi, "
              "adding games, Sync, PortMaster, box art, and how it compares.")

TICK = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M5 12.5l4.5 4.5L19 7.5"/></svg>'
CROSS = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M7 7l10 10M17 7L7 17"/></svg>'
UNKNOWN = "No source I read says either way."


class Fail(Exception):
    pass


def esc(text):
    return html.escape(text, quote=True)


def long_day(day):
    d = date.fromisoformat(day)
    return "%d %s %d" % (d.day, d.strftime("%B"), d.year)


def version(path):
    """?v= of a file's content; styles, scripts and screenshots keep their names."""
    return hashlib.sha1(path.read_bytes()).hexdigest()[:8]


def png_size(path):
    head = path.read_bytes()[:24]
    if head[:8] != b"\x89PNG\r\n\x1a\n":
        raise Fail("%s is not a PNG" % path)
    return struct.unpack(">II", head[16:24])


# --- Reading the posts ------------------------------------------------------

def keys_and_body(path, required):
    """A post's or a handheld page's key lines, checked, and its article."""
    raw = path.read_text(encoding="utf-8")
    head, sep, body = raw.partition("\n---\n")
    if not sep:
        raise Fail("%s: no line of three dashes after the keys" % path.name)
    meta = {}
    for line in head.splitlines():
        if not line.strip():
            continue
        key, colon, value = line.partition(":")
        if not colon:
            raise Fail("%s: %r is not a key: value line" % (path.name, line))
        meta[key.strip()] = value.strip()
    for key in required:
        if not meta.get(key):
            raise Fail("%s: no %s" % (path.name, key))
    for key in ("published", "updated"):
        if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", meta[key]):
            raise Fail("%s: %s is not YYYY-MM-DD" % (path.name, key))
    if meta["updated"] < meta["published"]:
        raise Fail("%s: updated is before published" % path.name)
    if len(meta["title"]) > TITLE_MAX:
        raise Fail("%s: the title has %d characters, %d at most" % (path.name, len(meta["title"]), TITLE_MAX))
    if len(meta["description"]) > DESC_MAX:
        raise Fail("%s: the description has %d characters, %d at most" % (path.name, len(meta["description"]), DESC_MAX))
    meta["own"] = set(meta)
    meta["slug"] = path.stem
    meta["body"] = body.strip()
    return meta


def parse(path):
    meta = keys_and_body(path, REQUIRED)
    for key in REQUIRED:
        if not meta.get(key):
            raise Fail("%s: no %s" % (path.name, key))
    if meta["topic"] not in TOPICS:
        raise Fail("%s: unknown topic %s" % (path.name, meta["topic"]))
    if not shot(meta["image"]).is_file():
        raise Fail("%s: no res/readme/%s.png" % (path.name, meta["image"]))
    if meta.get("device") and meta["device"] not in INSTALL:
        raise Fail("%s: device %s has no install guide in INSTALL" % (path.name, meta["device"]))
    meta["url"] = "%s/blog/%s/" % (SITE, path.stem)
    meta["weight"] = int(meta.get("weight", "50"))
    meta["related"] = [s.strip() for s in meta.get("related", "").split(",") if s.strip()]
    return meta


def load_posts():
    posts = [parse(p) for p in sorted(SRC.glob("*.html"))]
    slugs = {p["slug"] for p in posts}
    for p in posts:
        for s in p["related"]:
            if s not in slugs:
                raise Fail("%s: related names %s, which is not a post" % (p["slug"], s))
    # Newest first; among a day's posts, the lower weight first
    posts.sort(key=lambda p: (-int(p["published"].replace("-", "")), p["weight"], p["slug"]))
    return posts


# --- The article's own HTML -------------------------------------------------

def mark(kind, words, I):
    if kind == "unk":
        words = words or I.tr(UNKNOWN)
        return ('<span class="ic unk" tabindex="0" role="img" aria-label="%s. %s" data-tip="%s">–</span>'
                % (I.tr("Unknown"), words, words))
    said = I.tr("Yes") if kind == "yes" else I.tr("No")
    words = words or said
    return ('<span class="ic %s" tabindex="0" role="img" aria-label="%s. %s" data-tip="%s">%s</span>'
            % (kind, said, words, words, TICK if kind == "yes" else CROSS))


def expand_marks(body, I):
    return re.sub(r"\[(yes|no|unk)(?::\s*([^\]]*))?\]", lambda m: mark(m.group(1), (m.group(2) or "").strip(), I), body)


def text_of(fragment):
    return html.unescape(re.sub(r"<[^>]+>", "", fragment)).strip()


def slugify(text):
    return re.sub(r"[^a-z0-9]+", "-", text.lower()).strip("-")


def headings(body):
    """Ids for every <h2> without one; the list of (id, text) for On this page."""
    toc = []
    seen = set()

    def one(m):
        attrs, inner = m.group(1), m.group(2)
        found = re.search(r'\bid="([^"]+)"', attrs)
        hid = found.group(1) if found else slugify(text_of(inner))
        if hid in seen:
            raise Fail("two headings have the id %s" % hid)
        seen.add(hid)
        toc.append((hid, text_of(inner)))
        if found:
            return m.group(0)
        return '<h2 id="%s"%s>%s</h2>' % (hid, attrs, inner)
    body = re.sub(r"<h2([^>]*)>(.*?)</h2>", one, body, flags=re.S)
    return body, toc


def captures():
    """The folders of handhelds' own captures in res/readme/ (site/devices.json's
    captures), light theme; mk/site_devices.py copies them beside the page."""
    data = json.loads((ROOT / "site" / "devices.json").read_text(encoding="utf-8"))
    return {d["captures"] for d in data["devices"] if d.get("captures")}


def images(body, used):
    """Size, lazy loading and a copy beside the page, for each screenshot: one
    of res/readme/ itself, or of a handheld's own captures there (NAME or
    CAPTURES/NAME, light theme both)."""
    def one(m):
        tag = m.group(0)
        src = re.search(r'\bsrc="/img/([^"?#]+)\.png"', tag)
        if not src:
            raise Fail("an image that is not a screenshot from res/readme/: %s" % tag[:80])
        name = src.group(1)
        if "/" in name and name.split("/")[0] not in captures() or name.count("/") > 1:
            raise Fail("/img/%s.png: screenshots are light theme, from res/readme/ itself or a handheld's captures" % name)
        path = shot(name)
        if not path.is_file():
            raise Fail("no res/readme/%s.png" % name)
        if not re.search(r'\balt="', tag):
            raise Fail("/img/%s.png has no alt text" % name)
        used.add(name)
        w, h = png_size(path)
        extra = ""
        if "width=" not in tag:
            extra += ' width="%d" height="%d"' % (w, h)
        if "loading=" not in tag:
            extra += ' loading="lazy"'
        if "decoding=" not in tag:
            extra += ' decoding="async"'
        tag = tag.replace(src.group(0), 'src="/img/%s.png?v=%s"' % (name, version(path)), 1)
        return tag[:-1].rstrip("/").rstrip() + extra + ">"
    return re.sub(r"<img\b[^>]*>", one, body)


def words(fragment):
    return len(re.findall(r"\w+", text_of(fragment)))


# --- Pieces every page shares -----------------------------------------------

def lockup(cls, href=None, eager=False, I=None):
    pic = ('<picture><source media="(prefers-color-scheme: dark)" srcset="/img/lockup.webp">'
           '<img src="/img/lockup-light.webp" width="1405" height="400" alt="ZyperOS"%s></picture>'
           % ("" if eager else ' loading="lazy"'))
    if href:
        return '<a class="%s" href="%s" aria-label="%s">%s</a>' % (cls, href, esc(I.tr("ZyperOS home")), pic.replace('alt="ZyperOS"', 'alt=""'))
    return '<span class="%s">%s</span>' % (cls, pic)


# The share picture every page has unless it has its own, in each language
# (tools/site-og.py draws them), and its words: the picture's line, after the name
LINE = "ZyperOS. Custom firmware for retro handhelds. Free and open source."


def og_file(name, folder):
    """A share picture's address in the language of a folder of the site"""
    return "/og/%s/%s.jpg" % (folder or "en", name)


def home_card(I):
    return (og_file("home", I.dir), I.tr(LINE))


def head(title, desc, url, og_type, graph, assets, I, path, extra="", og=None):
    """path: the page's address in English (/blog/<slug>/); it has one in
    every language, so each gets an hreflang link"""
    og = og or home_card(I)
    alts = blog_i18n.I18N.alternates({L.code: L.path(path) for L in blog_i18n.languages()})
    return """<!doctype html>
<!-- Written by mk/blog.py: change the post in site/blog/, or the script. -->
<html lang="{lang}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<title>{t}</title>
<meta name="description" content="{d}">
<link rel="canonical" href="{u}">
{alts}
<meta property="og:title" content="{t}">
<meta property="og:description" content="{d}">
<meta property="og:url" content="{u}">
<meta property="og:type" content="{ot}">
<meta property="og:site_name" content="ZyperOS">
<meta property="og:locale" content="{locale}">
<meta property="og:image" content="{s}{og}">
<meta property="og:image:width" content="1200">
<meta property="og:image:height" content="630">
<meta property="og:image:alt" content="{oa}">
{extra}<meta name="twitter:card" content="summary_large_image">
<meta name="twitter:title" content="{t}">
<meta name="twitter:description" content="{d}">
<meta name="twitter:image" content="{s}{og}">
<meta name="twitter:image:alt" content="{oa}">
<meta name="color-scheme" content="light dark">
<meta name="theme-color" content="#e6e4da" media="(prefers-color-scheme: light)">
<meta name="theme-color" content="#111310" media="(prefers-color-scheme: dark)">
<link rel="icon" href="/favicon.ico" sizes="48x48">
<link rel="icon" href="/favicon.svg" type="image/svg+xml">
<link rel="icon" href="/favicon-96.png" type="image/png" sizes="96x96">
<link rel="apple-touch-icon" href="/apple-touch-icon.png">
<link rel="manifest" href="/site.webmanifest">
<link rel="alternate" type="application/rss+xml" title="{feed_title}" href="{feed}">
<script type="application/ld+json">
{ld}
</script>
<link rel="preload" href="/fonts/lexend-v26-latin.woff2" as="font" type="font/woff2" crossorigin>
<link rel="stylesheet" href="/blog.css?v={cv}">
<script src="/blog.js?v={jv}" defer></script>
</head>
<body>
""".format(t=esc(title), d=esc(desc), u=url, ot=og_type, s=SITE, extra=extra, og=og[0], oa=esc(og[1]),
           ld=json.dumps({"@context": "https://schema.org", "@graph": graph}, indent=1, ensure_ascii=False),
           cv=assets["css"], jv=assets["js"], lang=I.hreflang, alts=alts, locale=I.og,
           feed_title=esc(I.tr("ZyperOS Blog")), feed=I.path("/blog/feed.xml"))


def nav(active="Blog", current="page"):
    # mk/site_header.py renders this same component for every site page.
    return '<!-- site-header active="%s" current="%s" -->\n' % (active, current)


def footer(I, path):
    """path: the page's address in English, for its language list"""
    langs = blog_i18n.I18N.languages_list(I.code, {L.code: L.path(path) for L in blog_i18n.languages()})
    return I.links("""<footer>
  <div class="in">
    %s
    <span class="meta">%s</span>
    <span class="links">
      <a href="/">%s</a>
      <a href="/handhelds/">%s</a>
      <a href="/blog/">%s</a>
      <a href="/blog/about-zyperos/">%s</a>
      <a href="/blog/zyperos-guide/">%s</a>
      <a href="/blog/zyperos-guide/#license-and-name">%s</a>
      <a href="/blog/zyperos-guide/#license-and-name">%s</a>
    </span>
    <nav class="langs" aria-label="%s">%%LANGS%%</nav>
  </div>
</footer>
</body>
</html>
""" % (lockup("lockup"), I.tr("ZyperOS is free and open source, under GPL-3.0."), I.tr("Home"), I.tr("Handhelds"),
       I.tr("Blog"), I.tr("About"), I.tr("Guide"), I.tr("License"), I.tr("Trademark"), esc(I.tr("Language")))).replace("%LANGS%", langs)


def crumb_graph(trail):
    return {"@type": "BreadcrumbList", "itemListElement": [
        {"@type": "ListItem", "position": i + 1, "name": name, "item": url} for i, (name, url) in enumerate(trail)]}


# --- The pages --------------------------------------------------------------

def zbox(I):
    return """<aside class="zbox" aria-label="%s">
  <img src="/img/zyper.svg" width="90" height="87" alt="">
  <div>
    <p>%s</p>
    <span class="row"><a class="btn go" href="/blog/zyperos-guide/">%s</a><a class="btn alt" href="/">%s</a></span>
  </div>
</aside>""" % (esc(I.tr("ZyperOS guides")), I.tr("<b>Your handheld, made yours.</b> Find the next step in the ZyperOS guide."),
                I.tr("Open the guide"), I.tr("Explore ZyperOS"))


ZMINI = """<div class="zmini">
  <img src="/img/zyper.svg" width="60" height="58" alt="">
  <b>ZyperOS</b>
  <p>{ready}</p>
  <a class="btn go" href="{install}">{guide}</a>{page}
</div>"""

# Each handheld's install guide, for the side box of a post with that device
INSTALL = {"pixel2": "install-custom-firmware-gkd-pixel-2/#installing-zyperos",
           "r36s": "install-custom-firmware-r36s/#write-zyperos-to-the-card"}


def handhelds():
    """site/devices.json's handhelds that a release carries: {id: (name, short)}."""
    data = json.loads((ROOT / "site" / "devices.json").read_text(encoding="utf-8"))
    return {d["id"]: (d["name"], d["short"]) for d in data["devices"] if not d.get("test")}


def zmini(post, I):
    device = post.get("device")
    if not device:
        return ZMINI.format(ready=I.tr("Ready to start? Install ZyperOS on your handheld."), install="/download/",
                            guide=I.tr("Download"),
                            page='\n  <a href="/handhelds/">%s</a>' % I.tr("The handhelds ZyperOS runs on"))
    card = og_card(device, I)
    short = esc(handhelds()[device][1])
    link = ""
    page = Path(card[0]).stem
    if page != "home":
        link = '\n  <a href="/handhelds/%s/">%s</a>' % (page, I.tr("What works on the {short}", short=short))
    return ZMINI.format(ready=I.tr("Ready to start? Install ZyperOS on your {short}.", short=short), install="/blog/" + INSTALL[device],
                        guide=I.tr("Installation guide"), page=link)


def related_for(post, posts):
    by_slug = {p["slug"]: p for p in posts}
    picks = [by_slug[s] for s in post["related"]][:3]
    for p in sorted(posts, key=lambda p: (p["topic"] != post["topic"], p["weight"], p["slug"])):
        if len(picks) == 3:
            break
        if p["slug"] != post["slug"] and p not in picks:
            picks.append(p)
    return picks


def article(item, I, used):
    """An article in I's language: the English headings' ids first, so a
    #part is the same in every language, then its texts, marks and pictures"""
    body, _ = headings(item["body"])
    body = item["T"].article(body)
    body = expand_marks(body, I)
    body = images(body, used)
    return headings(body)


def topic(name, I, many=False):
    return I.tr(TOPICS[name][1 if many else 0])


def render_post(post, posts, assets, used, I):
    body, toc = article(post, I, used)
    if post["topic"] == "compare" and "sources" not in [hid for hid, _ in toc]:
        raise Fail("%s: no <h2>Sources</h2>" % post["slug"])
    lead = re.match(r"\s*<p>(.*?)</p>", body, re.S)
    if not lead:
        raise Fail("%s: the article does not start with its lead paragraph" % post["slug"])
    rest = body[lead.end():].strip()
    # Reading time and length from the English article: the same text in every language
    english = words(expand_marks(post["body"], blog_i18n.languages()[0]))
    minutes = max(1, round(english / 220))
    label = topic(post["topic"], I)
    crumb = post.get("crumb") or post["title"]
    toc_items = "".join('<li><a href="#%s">%s</a></li>' % (hid, esc(t)) for hid, t in toc)
    when = '<time datetime="%s">%s</time>' % (post["published"], I.day(post["published"]))
    if post["updated"] != post["published"]:
        when += ' · ' + I.tr("Updated {date}", date='<time datetime="%s">%s</time>' % (post["updated"], I.day(post["updated"])))
    rel = "".join('<li><a href="/blog/%s/"><span class="topic">%s</span><b>%s</b></a></li>'
                  % (p["slug"], topic(p["topic"], I), esc(p["title"])) for p in related_for(post, posts))
    blog_url = I.url("/blog/")
    graph = [
        {"@type": "BlogPosting", "@id": post["url"] + "#article", "headline": post["title"],
         "description": post["description"], "datePublished": post["published"],
         "dateModified": post["updated"], "author": AUTHOR, "publisher": AUTHOR,
         "image": "%s/img/%s.png" % (SITE, post["image"]), "mainEntityOfPage": post["url"],
         "inLanguage": I.hreflang, "articleSection": label, "wordCount": english,
         "isPartOf": {"@type": "Blog", "@id": blog_url + "#blog", "name": I.tr("ZyperOS Blog"), "url": blog_url},
         "about": {"@type": "SoftwareApplication", "@id": SITE + "/#software", "name": "ZyperOS",
                   "operatingSystem": ", ".join(n for n, _ in handhelds().values()),
                   "applicationCategory": "GameApplication"}},
        crumb_graph([("ZyperOS", I.url("/")), (I.tr("Blog"), blog_url), (crumb, post["url"])]),
    ]
    extra = ('<meta property="article:published_time" content="%s">\n'
             '<meta property="article:modified_time" content="%s">\n'
             '<meta property="article:section" content="%s">\n' % (post["published"], post["updated"], label))
    if 'data-downloads' in body:
        extra += '<script src="/downloads.js?v=%s" defer></script>\n' % version(ROOT / 'site/downloads.js')
    path = "/blog/%s/" % post["slug"]
    page = head(post["title"], post["description"], post["url"], "article", graph, assets, I, path, extra, post_card(post, I))
    active = "Guide" if post["topic"] == "guide" else "Blog"
    exact_page = post["slug"] == "zyperos-guide"
    page += nav(active, "page" if exact_page else "true")
    page += """<main class="in post">
<article>
  <nav class="crumbs" aria-label="{crumbs}"><ol><li><a href="/">ZyperOS</a></li><li><a href="/blog/">{blog}</a></li><li aria-current="page">{crumb}</li></ol></nav>
  <header class="post-head">
    <span class="topic">{label}</span>
    <h1>{title}</h1>
    <p class="meta">{by} · {when} · {mins}</p>
  </header>
  <p class="lead">{lead}</p>
{zbox}
  <details class="toc-inline"><summary>{on_page}</summary><ol>{toc}</ol></details>
  <div class="prose">
{rest}
  </div>
  <section class="related" aria-labelledby="read-next"><h2 id="read-next">{next}</h2><ul>{rel}</ul></section>
</article>
<aside class="side" aria-label="{on_page}">
  <nav class="toc"><b>{on_page}</b><ol>{toc}</ol></nav>
{zmini}
</aside>
</main>
""".format(crumb=esc(crumb), label=label, title=esc(post["title"]), when=when, mins=I.tr("{minutes} min read", minutes=minutes),
           lead=lead.group(1).strip(), zbox=zbox(I) if post["topic"] == "compare" else "",
           toc=toc_items, rest=rest, rel=rel, zmini="" if post["topic"] == "story" else zmini(post, I),
           crumbs=esc(I.tr("Breadcrumb")), blog=I.tr("Blog"), by=I.tr("By Tarik Caramanico"), on_page=I.tr("On this page"),
           next=I.tr("Read next"))
    return I.links(page) + footer(I, path)


def render_index(posts, assets, I):
    url = I.url("/blog/")
    cards = []
    for i, p in enumerate(posts):
        w, h = png_size(shot(p["image"]))
        lazy = "" if i < 3 else ' loading="lazy"'
        fit = ' class="image-contain"' if p.get("image_fit") == "contain" else ""
        cards.append('<li data-topic="%s"><a class="card" href="/blog/%s/"><img src="/img/%s.png?v=%s" width="%d" height="%d" alt=""%s%s decoding="async">'
                     '<span class="topic">%s</span><b>%s</b><span class="soft">%s</span>'
                     '<span class="meta"><time datetime="%s">%s</time></span></a></li>'
                     % (p["topic"], p["slug"], p["image"], version(shot(p["image"])), w, h, fit, lazy, topic(p["topic"], I), esc(p["title"]),
                        esc(p["summary"]), p["published"], I.day(p["published"])))
    chips = '<button type="button" data-topic="all" aria-pressed="true">%s</button>' % I.tr("All") + "".join(
        '<button type="button" data-topic="%s" aria-pressed="false">%s</button>' % (t, topic(t, I, many=True)) for t in TOPICS)
    title, desc = I.tr(INDEX_TITLE), I.tr(INDEX_DESC)
    graph = [
        {"@type": "Blog", "@id": url + "#blog", "name": I.tr("ZyperOS Blog"), "url": url,
         "description": desc, "inLanguage": I.hreflang, "publisher": AUTHOR,
         "blogPost": [{"@type": "BlogPosting", "headline": p["title"], "url": p["url"],
                       "datePublished": p["published"], "dateModified": p["updated"]} for p in posts]},
        crumb_graph([("ZyperOS", I.url("/")), (I.tr("Blog"), url)]),
    ]
    page = head(title, desc, url, "website", graph, assets, I, "/blog/")
    page += nav()
    page += """<main class="in">
  <header class="blog-head">
    <h1>{h1}</h1>
    <p class="soft">{soft}</p>
    <div class="chips" role="group" aria-label="{show}" hidden>{chips}</div>
  </header>
  <ul class="cards">
{cards}
  </ul>
</main>
<script>document.querySelector(".chips").hidden = false;</script>
""".format(chips=chips, cards="\n".join(cards), show=esc(I.tr("Show")),
           h1=I.tr("Guides and comparisons for every handheld ZyperOS runs on"),
           soft=I.tr("How to set up ZyperOS on your handheld, and how it compares with the other systems for it, with a source for every claim about them."))
    return I.links(page) + footer(I, "/blog/")


def render_feed(posts, I):
    items = []
    for p in posts:
        when = datetime.fromisoformat(p["published"] + "T12:00:00").replace(tzinfo=timezone.utc)
        items.append("""  <item>
    <title>{t}</title>
    <link>{u}</link>
    <guid isPermaLink="true">{u}</guid>
    <pubDate>{d}</pubDate>
    <category>{c}</category>
    <description>{s}</description>
  </item>""".format(t=esc(p["title"]), u=p["url"], d=format_datetime(when), c=esc(topic(p["topic"], I)),
                    s=esc(p["description"])))
    newest = max(p["updated"] for p in posts)
    build = datetime.fromisoformat(newest + "T12:00:00").replace(tzinfo=timezone.utc)
    return """<?xml version="1.0" encoding="UTF-8"?>
<rss version="2.0" xmlns:atom="http://www.w3.org/2005/Atom">
<channel>
  <title>{t}</title>
  <link>{u}</link>
  <atom:link href="{f}" rel="self" type="application/rss+xml"/>
  <description>{d}</description>
  <language>{l}</language>
  <lastBuildDate>{b}</lastBuildDate>
{items}
</channel>
</rss>
""".format(t=esc(I.tr("ZyperOS Blog")), u=I.url("/blog/"), f=I.url("/blog/feed.xml"), d=esc(I.tr(INDEX_DESC)),
           l=I.hreflang, b=format_datetime(build), items="\n".join(items))


# --- The handheld pages -------------------------------------------------------
#
# One page for each handheld ZyperOS runs on, at /handhelds/<slug>/, from
# site/handhelds/<slug>.html: key lines, three dashes and the article, as a
# post. Its keys:
#
#     title, description, summary, published, updated   as a post's
#     device     optional: its id in site/devices.json, for its poster and
#                captures; a handheld with none there (a board the R36S's
#                image carries) names itself with name and short, and wears
#                the R36S's poster until it has a model of its own
#     name, short   its name and short name, when it has no device
#     crumb      its short name, for the breadcrumb
#     family     its group on the hub: TrimUI, R36S, GKD or More
#     since      the first release that runs it, X.Y.Z
#     version    the release the page describes, X.Y.Z
#     image      the card image that carries it (R36S, TrimUI Brick, or its own)
#     guides     the blog's posts for it, by slug, comma-separated (may be empty)
#     weight     optional: its place among its family's on the hub, lower first (50)
#     install    optional: its install guide's slug, for the side box
#
# site/release.json says which release is out (latest, and its day once it
# is known), which is in testing (candidate, or null), and which is being made
# with no release candidate yet (next, or null). A page about a release
# candidate says so under its lead, with where it is; one about the next
# release says that it is not out yet.
#
# In the article: the first paragraph is the lead; the <ol class="steps">
# under an <h2> is that heading's HowTo, its steps; and <h2 id="questions">
# holds the questions, each an <h3> with its answer after it, the FAQPage.

HSRC = ROOT / "site" / "handhelds"
HREQUIRED = ("title", "description", "summary", "published", "updated", "crumb", "family",
             "since", "version", "image")
# The hub's groups, in the site's order of handhelds: TrimUI, the R36S, GKD, the rest
FAMILIES = (("TrimUI", "TrimUI"), ("R36S", "The R36S family"), ("GKD", "GKD"), ("More", "More handhelds"))
HUB_TITLE = "Handhelds ZyperOS Runs On: TrimUI, R36S Family, GKD Pixel 2"
HUB_DESC = ("Every handheld ZyperOS runs on: TrimUI Brick and Smart Pro, the R36S, its clones, R36S Plus and R36H, "
            "GKD Pixel 2, BatleXP G350, RGB20S and RG35XX SP.")
# The hub's own order of those groups: the R36S family last
HUB_ORDER = ("TrimUI", "GKD", "More", "R36S")
# A handheld with no model of its own wears this one's poster
PLACEHOLDER = "r36s"
RELEASES = "https://github.com/tarikbc/ZyperOS/releases"


def vkey(v):
    return tuple(int(n) for n in v.split("."))


def release():
    """site/release.json: the release that is out, its day, the one in testing, and the next."""
    r = json.loads((ROOT / "site" / "release.json").read_text(encoding="utf-8"))
    if not re.fullmatch(r"\d+\.\d+\.\d+", r["latest"]) or (r.get("day") and not re.fullmatch(r"\d{4}-\d{2}-\d{2}", r["day"])):
        raise Fail("site/release.json: latest is X.Y.Z and day YYYY-MM-DD or null")
    if r.get("candidate") and vkey(r["candidate"]) <= vkey(r["latest"]):
        raise Fail("site/release.json: the candidate is not newer than the latest release")
    if r.get("next") and vkey(r["next"]) <= vkey(r.get("candidate") or r["latest"]):
        raise Fail("site/release.json: next is not newer than the latest release and the candidate")
    return r


def device_model(device):
    data = json.loads((ROOT / "site" / "devices.json").read_text(encoding="utf-8"))
    return next((d for d in data["devices"] if d["id"] == device), None)


def load_handhelds(posts):
    rel = release()
    slugs = {p["slug"] for p in posts}
    pages = []
    for path in sorted(HSRC.glob("*.html")):
        if path.name.startswith("_"):
            continue
        page = keys_and_body(path, HREQUIRED)
        for key in ("since", "version"):
            if not re.fullmatch(r"\d+\.\d+\.\d+", page[key]):
                raise Fail("%s: %s is X.Y.Z" % (path.name, key))
        if vkey(page["version"]) > vkey(rel["latest"]) and page["version"] not in (rel.get("candidate"), rel.get("next")):
            raise Fail("%s: version %s is not the latest release, the one in testing or the next" % (path.name, page["version"]))
        if page["family"] not in dict(FAMILIES):
            raise Fail("%s: family is one of %s" % (path.name, ", ".join(dict(FAMILIES))))
        if page.get("device"):
            d = device_model(page["device"])
            if not d:
                raise Fail("%s: device %s is not in site/devices.json" % (path.name, page["device"]))
            page.setdefault("name", d["name"])
            page.setdefault("short", d["short"])
            page["model"] = d["model"]
        elif not page.get("name") or not page.get("short"):
            raise Fail("%s: no device, so name and short" % path.name)
        else:
            page["model"] = device_model(PLACEHOLDER)["model"]
            page["placeholder"] = True
        page["guides"] = [s.strip() for s in page.get("guides", "").split(",") if s.strip()]
        for s in page["guides"] + ([page["install"]] if page.get("install") else []):
            if s not in slugs:
                raise Fail("%s: %s is not a post" % (path.name, s))
        page["url"] = "%s/handhelds/%s/" % (SITE, page["slug"])
        page["out"] = vkey(page["version"]) <= vkey(rel["latest"])
        page["next"] = not page["out"] and page["version"] != rel.get("candidate")
        page["new"] = vkey(page["since"]) > vkey(rel["latest"])
        pages.append(page)
    if len({p["device"] for p in pages if p.get("device")}) != len([p for p in pages if p.get("device")]):
        raise Fail("two handheld pages for one handheld")
    order = [f for f, _ in FAMILIES]
    pages.sort(key=lambda p: (order.index(p["family"]), int(p.get("weight", "50")), p["slug"]))
    return pages


def og_card(device, I):
    """A handheld's own share card (tools/site-og.py draws it), if a
    page for it has one, else the site's."""
    for path in sorted(HSRC.glob("*.html")) if device else ():
        head = path.read_text(encoding="utf-8").partition("\n---\n")[0]
        if re.search(r"^device:\s*%s\s*$" % re.escape(device), head, re.M):
            name = re.search(r"^crumb:\s*(.+)$", head, re.M).group(1).strip()
            return (og_file(path.stem, I.dir), I.tr("ZyperOS, custom firmware for the {name}", name=name))
    return home_card(I)


def post_card(post, I):
    """A release's post has a share picture of its own: share: names what its three
    handhelds show and share_headline: what it says (tools/site-og.py)"""
    if post.get("share"):
        I.tr(post["share_headline"])
        return (og_file(post["slug"], I.dir), post["title"])
    return og_card(post.get("device"), I)


def page_card(page, I):
    return (og_file(page["slug"], I.dir), I.tr("ZyperOS, custom firmware for the {name}", name=page["name"]))


def howto(body, page):
    """The steps of the article's one <ol class="steps">, and the heading over it."""
    lists = list(re.finditer(r'<ol class="steps">(.*?)</ol>', body, re.S))
    if len(lists) != 1:
        raise Fail("%s: one <ol class=\"steps\"> for its install steps, not %d" % (page["slug"], len(lists)))
    over = re.findall(r'<h2[^>]*\bid="([^"]+)"[^>]*>(.*?)</h2>', body[:lists[0].start()], re.S)
    if not over:
        raise Fail("%s: its steps have no heading over them" % page["slug"])
    steps = [text_of(s) for s in re.findall(r"<li>(.*?)</li>", lists[0].group(1), re.S)]
    if len(steps) < 2:
        raise Fail("%s: its steps have fewer than two items" % page["slug"])
    return over[-1][0], text_of(over[-1][1]), steps


def questions(body, page):
    """The questions under <h2 id="questions">, each its <h3> and the answer after it."""
    m = re.search(r'<h2 id="questions">.*?</h2>(.*?)(?=<h2\b|\Z)', body, re.S)
    if not m:
        raise Fail('%s: no <h2 id="questions">' % page["slug"])
    parts = re.split(r"<h3[^>]*>(.*?)</h3>", m.group(1), flags=re.S)
    pairs = [(text_of(parts[i]), " ".join(text_of(parts[i + 1]).split())) for i in range(1, len(parts) - 1, 2)]
    if not pairs or any(not q or not a for q, a in pairs):
        raise Fail("%s: a question with no answer, or no questions" % page["slug"])
    return pairs


def testing_note(page, I):
    """The page's top note while the release it describes is in testing, or
    not out yet. Its words are asked of every language even while there is no
    such release, so they are there when one is."""
    rel = release()
    runs = {"new": I.tr("ZyperOS {latest}, the latest release, does not run on the {short} yet.", latest=rel["latest"], short=page["short"]),
            "old": I.tr("ZyperOS {latest}, the latest release, runs on it already, as the page's install steps say.", latest=rel["latest"])}
    note = '<p class="note">%s</p>' % I.tr(
        '<strong>ZyperOS {version} is in testing.</strong> {runs} Until {version} is out, its release candidate '
        'is on <a href="{releases}">the releases page</a>: there, download ZyperOS Installer and the {image} card image, and '
        'choose that image at the installer\'s <strong>Which ZyperOS?</strong> step. A handheld on ZyperOS '
        'already gets it from <strong>MENU &gt; System Update</strong> with <strong>MENU &gt; System &gt; '
        'Update Channel</strong> on Test.', version=page["version"], runs=runs["new" if page["new"] else "old"],
        releases=RELEASES, image=esc(page["image"]))
    soon = '<p class="note">%s</p>' % I.tr("<strong>ZyperOS {version} is not out yet.</strong> {runs}", version=page["version"],
                                          runs=runs["new" if page["new"] else "old"])
    return "" if page["out"] else soon if page["next"] else note


def render_handheld(page, pages, posts, assets, used, I):
    rel = release()
    body, toc = article(page, I, used)
    lead = re.match(r"\s*<p>(.*?)</p>", body, re.S)
    if not lead:
        raise Fail("%s: the article does not start with its lead paragraph" % page["slug"])
    rest = body[lead.end():].strip()
    steps_id, steps_name, steps = howto(body, page)
    faq = questions(body, page)
    by_slug = {p["slug"]: p for p in posts}
    shots = ["%s/img/%s.png" % (SITE, s) for s in re.findall(r'src="/img/([^"?]+)\.png', body)]
    card = page_card(page, I)
    software = {
        "@type": "SoftwareApplication", "@id": page["url"] + "#software", "name": "ZyperOS",
        "description": page["description"], "applicationCategory": "GameApplication",
        "applicationSubCategory": I.tr("Custom firmware for retro handhelds"), "operatingSystem": page["name"],
        "softwareVersion": page["version"], "downloadUrl": SITE + "/download/",
        "installUrl": page["url"] + "#" + steps_id,
        "license": "https://www.gnu.org/licenses/gpl-3.0.html", "isAccessibleForFree": True,
        "offers": {"@type": "Offer", "price": "0", "priceCurrency": "USD"},
        "author": AUTHOR, "url": page["url"], "image": SITE + card[0],
        "sameAs": ["https://github.com/tarikbc/ZyperOS"]}
    if page["out"]:
        software["releaseNotes"] = "https://github.com/tarikbc/ZyperOS/releases/tag/v" + page["version"]
        if page["version"] == rel["latest"] and rel.get("day"):
            software["datePublished"] = rel["day"]
    if shots:
        software["screenshot"] = shots
    graph = [
        {"@type": "WebPage", "@id": page["url"] + "#page", "url": page["url"], "name": page["title"],
         "description": page["description"], "inLanguage": I.hreflang, "datePublished": page["published"],
         "dateModified": page["updated"], "author": AUTHOR, "mainEntity": {"@id": software["@id"]},
         "breadcrumb": {"@id": page["url"] + "#crumbs"},
         "isPartOf": {"@type": "WebSite", "@id": SITE + "/#website", "name": "ZyperOS", "url": SITE + "/"}},
        software,
        {"@type": "HowTo", "@id": page["url"] + "#install", "name": steps_name,
         "step": [{"@type": "HowToStep", "position": i + 1, "text": s} for i, s in enumerate(steps)]},
        {"@type": "FAQPage", "@id": page["url"] + "#questions", "mainEntity": [
            {"@type": "Question", "name": q, "acceptedAnswer": {"@type": "Answer", "text": a}} for q, a in faq]},
        dict(crumb_graph([("ZyperOS", I.url("/")), (I.tr("Handhelds"), I.url("/handhelds/")), (page["crumb"], page["url"])]),
             **{"@id": page["url"] + "#crumbs"}),
    ]
    if page["out"] and page["version"] == rel["latest"] and rel.get("day"):
        when = I.tr("For ZyperOS {version}, released {date}", version=page["version"],
                    date='<time datetime="%s">%s</time>' % (rel["day"], I.day(rel["day"])))
    else:
        when = I.tr("For ZyperOS {version}", version=page["version"])
    when += ' · ' + I.tr("Updated {date}", date='<time datetime="%s">%s</time>' % (page["updated"], I.day(page["updated"])))
    toc_items = "".join('<li><a href="#%s">%s</a></li>' % (hid, esc(t)) for hid, t in toc)
    guides = ""
    if page["guides"]:
        guides = ('<section class="related" aria-labelledby="guides"><h2 id="guides">%s</h2><ul>%s</ul></section>'
                  % (I.tr("Guides for the {short}", short=esc(page["short"])),
                     "".join('<li><a href="/blog/%s/"><span class="topic">%s</span><b>%s</b></a></li>'
                             % (s, topic(by_slug[s]["topic"], I), esc(by_slug[s]["title"])) for s in page["guides"])))
    family = [p for p in pages if p["slug"] != page["slug"] and p["family"] == page["family"]]
    others = [p for p in pages if p["slug"] != page["slug"] and p["family"] != page["family"]]
    elsewhere = ""
    # Each sentence's own "the {name}": a language may say it another way in each
    if family:
        elsewhere += '<p class="meta">%s</p>' % I.tr("On the same card or family: {list}.", list=joined(
            ['<a href="/handhelds/%s/">%s</a>' % (p["slug"], I.tr("the {name}", "On the same card or family", name=esc(p["name"]))) for p in family], I))
    if others:
        elsewhere += '<p class="meta">%s</p>' % I.tr("ZyperOS also runs on {list}.", list=joined(
            ['<a href="/handhelds/%s/">%s</a>' % (p["slug"], I.tr("the {name}", "ZyperOS also runs on", name=esc(p["name"]))) for p in others], I))
    side_install = ('<a class="btn go" href="/blog/%s/">%s</a>' % (page["install"], I.tr("Installation guide"))) if page.get("install") \
        else '<a class="btn go" href="#%s">%s</a>' % (steps_id, I.tr("Install it"))
    pw, ph = page["model"]["poster_px"]
    poster = ('<img class="handheld-poster" src="/%s" width="%d" height="%d" alt="%s" fetchpriority="high">'
              % (page["model"]["poster"], pw, ph, esc(I.tr("{name} running ZyperOS", name=page["model"]["label"]))))
    head_class = "post-head handheld-head"
    path = "/handhelds/%s/" % page["slug"]
    out = head(page["title"], page["description"], page["url"], "website", graph, assets, I, path, og=card)
    out += nav("Handhelds")
    out += """<main class="in post">
<article>
  <nav class="crumbs" aria-label="{crumbs}"><ol><li><a href="/">ZyperOS</a></li><li><a href="/handhelds/">{handhelds}</a></li><li aria-current="page">{crumb}</li></ol></nav>
  <header class="{head_class}">
    <div>
      <span class="topic">{label}</span>
      <h1>{h1}</h1>
      <p class="meta">{by} · {when}</p>
    </div>
    {poster}
  </header>
  <p class="lead">{lead}</p>
  {note}
  <details class="toc-inline"><summary>{on_page}</summary><ol>{toc}</ol></details>
  <div class="prose">
{rest}
  </div>
  {guides}
  {elsewhere}
</article>
<aside class="side" aria-label="{on_page}">
  <nav class="toc"><b>{on_page}</b><ol>{toc}</ol></nav>
<div class="zmini">
  <img src="/img/zyper.svg" width="60" height="58" alt="">
  <b>ZyperOS {version}</b>
  <p>{free}</p>
  {side_install}
  <a class="btn alt" href="/download/">{download}</a>
</div>
</aside>
</main>
""".format(crumb=esc(page["crumb"]), when=when, head_class=head_class,
           label=I.tr("Handheld"), poster=poster, note=testing_note(page, I), lead=lead.group(1).strip(), toc=toc_items,
           rest=rest, guides=guides, elsewhere=elsewhere, version=page["version"], side_install=side_install,
           h1=I.tr("ZyperOS, custom firmware for the {name}", name=esc(page["name"])), by=I.tr("By Tarik Caramanico"),
           crumbs=esc(I.tr("Breadcrumb")), handhelds=I.tr("Handhelds"), on_page=I.tr("On this page"),
           free=I.tr("Free and open source, for your {short}.", short=esc(page["short"])), download=I.tr("Download"))
    return I.links(out) + footer(I, path)


def joined(items, I):
    """A list in words: "a, b and c" in English"""
    if len(items) == 1:
        return items[0]
    return I.tr("{list} and {last}", list=I.tr(", ").join(items[:-1]), last=items[-1])


def render_hub(pages, assets, I):
    rel = release()
    url = I.url("/handhelds/")
    sections = []
    for family in HUB_ORDER:
        title = I.tr(dict(FAMILIES)[family])
        cards = []
        for p in (p for p in pages if p["family"] == family):
            pw, ph = p["model"]["poster_px"]
            pic = '<img src="/%s" width="%d" height="%d" alt="" decoding="async" loading="lazy">' % (p["model"]["poster"], pw, ph)
            tag = "ZyperOS %s" % p["version"]
            if p["since"] == p["version"]:
                tag = I.tr("New in ZyperOS {version}", version=p["since"])
            cards.append('<li><a class="card handheld-card" href="/handhelds/%s/">%s'
                         '<span class="topic">%s</span><b>%s</b><span class="soft">%s</span></a></li>'
                         % (p["slug"], pic, esc(tag), esc(p["name"]), esc(p["summary"])))
        if cards:
            sections.append('<h2 class="hub-family">%s</h2>\n  <ul class="cards handheld-cards">\n%s\n  </ul>' % (esc(title), "\n".join(cards)))
    graph = [
        {"@type": "CollectionPage", "@id": url + "#page", "url": url, "name": I.tr(HUB_TITLE), "description": I.tr(HUB_DESC),
         "inLanguage": I.hreflang, "author": AUTHOR,
         "mainEntity": {"@type": "ItemList", "itemListElement": [
             {"@type": "ListItem", "position": i + 1, "name": p["name"], "url": p["url"]}
             for i, p in enumerate(sorted(pages, key=lambda p: HUB_ORDER.index(p["family"])))]}},
        crumb_graph([("ZyperOS", I.url("/")), (I.tr("Handhelds"), url)]),
    ]
    # Every intro asked of every language, so the one for a release in testing is there when one is
    testing = I.tr("Each page is about ZyperOS {candidate}, in testing now: until it is out, its release candidate is on "
                   '<a href="{releases}">the releases page</a>. ZyperOS {latest}, the latest release, runs on the GKD Pixel 2, the TrimUI '
                   "Brick, the TrimUI Smart Pro and the R36S. Pick yours for how to install it, what works on it and its "
                   "guides.", candidate=rel.get("candidate") or "", releases=RELEASES, latest=rel["latest"])
    every = I.tr("ZyperOS {latest}, the latest release, runs on every handheld below. Pick yours for how to install it, "
                 "what works on it and its guides.", latest=rel["latest"])
    most = I.tr("ZyperOS {latest}, the latest release, runs on every handheld below but the ones new in {next}, which is not out "
                "yet. Pick yours for how to install it, what works on it and its guides.", latest=rel["latest"], next=rel.get("next") or "")
    intro = testing if rel.get("candidate") else most if any(p["next"] and p["new"] for p in pages) else every
    out = head(I.tr(HUB_TITLE), I.tr(HUB_DESC), url, "website", graph, assets, I, "/handhelds/")
    out += nav("Handhelds")
    out += """<main class="in">
  <header class="blog-head">
    <nav class="crumbs" aria-label="{crumbs}"><ol><li><a href="/">ZyperOS</a></li><li aria-current="page">{handhelds}</li></ol></nav>
    <h1>{h1}</h1>
    <p class="soft">{intro}</p>
  </header>
  {sections}
</main>
""".format(intro=intro, sections="\n  ".join(sections), crumbs=esc(I.tr("Breadcrumb")), handhelds=I.tr("Handhelds"),
           h1=I.tr("The handhelds ZyperOS runs on"))
    return I.links(out) + footer(I, "/handhelds/")


def handheld_text(page, posts):
    """A handheld page as Markdown, for its own llms.txt and for llms-full.txt."""
    by_slug = {p["slug"]: p for p in posts}
    rel = release()
    if page["out"]:
        state = "for ZyperOS %s" % page["version"] + (", released %s" % long_day(rel["day"]) if rel.get("day") and page["version"] == rel["latest"] else "")
    elif page["next"]:
        state = "for ZyperOS %s, not out yet" % page["version"]
    else:
        state = "for ZyperOS %s, in testing (release candidates on %s)" % (page["version"], RELEASES)
    guides = "\n".join("- [%s](%s)" % (by_slug[s]["title"], by_slug[s]["url"]) for s in page["guides"])
    text = ("# ZyperOS, custom firmware for the %s\n\n> %s\n\n%s · %s · updated %s\n\n%s\n"
            % (page["name"], page["description"], page["url"], state, long_day(page["updated"]), plain(page["body"])))
    if guides:
        text += "\n#### Guides for the %s\n\n%s\n" % (page["short"], guides)
    return text


def render_sitemap(posts, home_day, pages=()):
    """Every page, each language's address of it too (the home page's
    languages: mk/site_i18n.py writes them; the blog's and the handhelds': here)"""
    langs = blog_i18n.languages()
    urls = [(L.url("/"), home_day) for L in langs]
    urls += [(L.url("/%s/" % name), home_day) for name in ("tip", "download", "fix") for L in langs]
    for L in langs:
        urls += [(L.url("/blog/"), max(p["updated"] for p in posts))]
        urls += [(L.url("/blog/%s/" % p["slug"]), p["updated"]) for p in posts]
        if pages:
            urls += [(L.url("/handhelds/"), max(p["updated"] for p in pages))]
            urls += [(L.url("/handhelds/%s/" % p["slug"]), p["updated"]) for p in pages]
    lines = "\n".join("  <url><loc>%s</loc><lastmod>%s</lastmod></url>" % u for u in urls)
    return ('<?xml version="1.0" encoding="UTF-8"?>\n'
            '<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n%s\n</urlset>\n' % lines)


def llms_order(posts):
    """The posts as llms.txt and llms-full.txt list them: by topic, then weight."""
    return [p for topic in TOPICS
            for p in sorted((p for p in posts if p["topic"] == topic), key=lambda p: (p["weight"], p["slug"]))]


def handhelds_section(pages):
    """llms.txt's Handhelds section: each handheld page, and its own llms.txt."""
    if not pages:
        return ""
    out = ["", "## Handhelds", "- [Every handheld](%s/handhelds/): the handhelds ZyperOS runs on." % SITE]
    for p in pages:
        out.append("- [ZyperOS for the %s](%s): %s As text: %sllms.txt" % (p["name"], p["url"], p["summary"], p["url"]))
    return "\n".join(out) + "\n"


def handhelds_full(pages, posts):
    """What llms-full.txt has before the blog: every handheld page as text."""
    if not pages:
        return ""
    return "\n## Handhelds\n\n" + "\n".join(handheld_text(p, posts).replace("# ZyperOS, custom", "### ZyperOS, custom", 1)
                                           for p in pages)


def llms_section(posts):
    out = ["", "## Blog", "- [Blog index](%s/blog/): guides and comparisons for the GKD Pixel 2, and installing on the R36S." % SITE]
    for p in llms_order(posts):
        out.append("- [%s](%s): %s" % (p["title"], p["url"], p["summary"]))
    return "\n".join(out) + "\n"


def languages_section():
    """llms.txt's Languages: where each language's pages are (the text in
    llms-full.txt is English)"""
    out = ["", "## Languages", "Every page above is also in each of ZyperOS's other languages, under the language's folder "
           "(%s/pt-br/blog/<slug>/, %s/pt-br/handhelds/<slug>/):" % (SITE, SITE)]
    for L in blog_i18n.languages()[1:]:
        out.append("- [%s](%s): the home page; the blog at %s and the handhelds at %s"
                   % (L.L["name"], L.url("/"), L.url("/blog/"), L.url("/handhelds/")))
    return "\n".join(out) + "\n"


class PlainText(HTMLParser):
    """A post's article as text for llms-full.txt: an <h2> or <h3> as a
    Markdown heading under the post's own, each paragraph, list item and
    table row a line of its own, a link as [words](address), code in
    backticks and a <pre> fenced; the pictures left out."""

    HEADS = {"h2": "#### ", "h3": "##### "}

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.blocks = []    # a paragraph, a list or a table each
        self.words = []     # the line being read
        self.prefix = ""    # its start: a heading's hashes, an item's mark
        self.tight = False  # the last block a list or a table, which the next line joins
        self.lists = []     # the open lists: [tag, items so far]
        self.cells = None   # the cells of the row being read
        self.rows = 0       # the table's rows so far
        self.hrefs = []
        self.pre = False

    def add(self, text, tight=False):
        if tight and self.tight:
            self.blocks[-1] += "\n" + text
        else:
            self.blocks.append(text)
        self.tight = tight

    def flush(self):
        text = re.sub(r"\s+", " ", "".join(self.words)).strip()
        self.words = []
        if text:
            self.add(self.prefix + text, tight=bool(self.lists))

    def handle_starttag(self, tag, attrs):
        if tag in ("p", "h2", "h3", "figcaption", "summary", "li", "ul", "ol", "table", "tr", "pre"):
            self.flush()
        if tag in ("ul", "ol"):
            self.lists.append([tag, 0])
        elif tag == "li" and self.lists:
            self.lists[-1][1] += 1
            kind, n = self.lists[-1]
            self.prefix = "  " * (len(self.lists) - 1) + ("%d. " % n if kind == "ol" else "- ")
        elif tag in self.HEADS:
            self.prefix = self.HEADS[tag]
        elif tag == "table":
            self.rows, self.tight = 0, False
        elif tag == "tr":
            self.cells = []
        elif tag in ("td", "th"):
            self.words = []
        elif tag == "a":
            href = dict(attrs).get("href") or ""
            href = SITE + href if href.startswith("/") else href if re.match(r"https?:", href) else ""
            self.hrefs.append(href)
            if href:
                self.words.append("[")
        elif tag == "code" and not self.pre:
            self.words.append("`")
        elif tag == "pre":
            self.pre = True
        elif tag == "br":
            self.words.append(" ")

    def handle_endtag(self, tag):
        if tag in ("p", "h2", "h3", "figcaption", "summary", "li"):
            self.flush()
            self.prefix = ""
        elif tag in ("ul", "ol"):
            self.flush()
            self.lists.pop()
            self.tight = self.tight and bool(self.lists)
        elif tag in ("td", "th") and self.cells is not None:
            self.cells.append(re.sub(r"\s+", " ", "".join(self.words)).strip().replace("|", "\\|"))
            self.words = []
        elif tag == "tr" and self.cells is not None:
            row = "| " + " | ".join(self.cells) + " |"
            if not self.rows:
                row += "\n|" + " --- |" * len(self.cells)
            self.add(row, tight=self.rows > 0)
            self.tight = True
            self.rows += 1
            self.cells = None
        elif tag == "table":
            self.tight = False
        elif tag == "a":
            href = self.hrefs.pop() if self.hrefs else ""
            if href:
                self.words.append("](%s)" % href)
        elif tag == "code" and not self.pre:
            self.words.append("`")
        elif tag == "pre":
            self.add("```\n%s\n```" % "".join(self.words).strip("\n"))
            self.words, self.pre = [], False

    def handle_data(self, data):
        self.words.append(data)


def plain(body):
    """A post's article as llms-full.txt has it: a mark as its words (Yes,
    No or Unknown, its tooltip after it), then PlainText."""
    def mark(m):
        words = (m.group(2) or "").strip()
        if m.group(1) == "unk":
            return "Unknown" + (" (%s)" % words if words else "")
        return ("Yes" if m.group(1) == "yes" else "No") + (" (%s)" % words if words else "")
    t = PlainText()
    t.feed(re.sub(r"\[(yes|no|unk)(?::\s*([^\]]*))?\]", mark, body))
    t.close()
    t.flush()
    return "\n\n".join(t.blocks)


def llms_full(posts):
    """What llms-full.txt has after llms.txt's own top: every post's whole
    article as text, in llms.txt's order, under its title, address and days."""
    out = ["", "## Blog", "", "Every post on %s/blog/, in full." % SITE]
    for p in llms_order(posts):
        when = "published " + long_day(p["published"])
        if p["updated"] != p["published"]:
            when += ", updated " + long_day(p["updated"])
        out += ["", "### " + p["title"], "", "%s · %s · %s" % (p["url"], TOPICS[p["topic"]][0], when),
                "", plain(p["body"])]
    return "\n".join(out) + "\n"


def localize(item, kind, I):
    """A post or handheld page in I's language: its own words from its table
    (site/i18n/<kind>/<slug>/<code>.json), its address in that language"""
    loc = dict(item, T=blog_i18n.Texts(kind, item["slug"], I))
    for k in ("title", "description", "summary", "crumb", "name", "short"):
        if k in item["own"]:
            loc[k] = loc["T"].say(item[k])
    loc["url"] = I.url("/%s/%s/" % (kind, item["slug"]))
    return loc


def render_all(home_day=None):
    """Every page this writes, in every language: {path in the build: text},
    the posts, the handheld pages and the screenshots they use"""
    posts = load_posts()
    if not posts:
        raise Fail("no posts in site/blog/")
    pages = load_handhelds(posts)
    assets = {"css": version(ROOT / "site" / "blog.css"), "js": version(ROOT / "site" / "blog.js")}
    used = {p["image"] for p in posts} | set(BRAND)
    files = {}
    for I in blog_i18n.languages():
        at = I.dir + "/" if I.dir else ""
        lposts = [localize(p, "blog", I) for p in posts]
        for p in lposts:
            files["%sblog/%s/index.html" % (at, p["slug"])] = render_post(p, lposts, assets, used, I)
        files[at + "blog/index.html"] = render_index(lposts, assets, I)
        files[at + "blog/feed.xml"] = render_feed(lposts, I)
        if pages:
            lpages = [localize(p, "handhelds", I) for p in pages]
            files[at + "handhelds/index.html"] = render_hub(lpages, assets, I)
            for page in lpages:
                files["%shandhelds/%s/index.html" % (at, page["slug"])] = render_handheld(page, lpages, lposts, assets, used, I)
    for page in pages:
        files["handhelds/%s/llms.txt" % page["slug"]] = handheld_text(page, posts)
    return files, posts, pages, used


def build(out, home_day):
    files, posts, pages, used = render_all(home_day)
    for rel, text in files.items():
        (out / rel).parent.mkdir(parents=True, exist_ok=True)
        (out / rel).write_text(text, encoding="utf-8")
    download = out / "download" / "index.html"
    if download.is_file():
        rel, note = release(), ""
        if rel.get("candidate"):
            # English on every language's download page (translate="no", left out
            # of mk/site_i18n.py's texts): it is there only while a release is in testing
            note = ('<p class="release-candidate" translate="no">ZyperOS %s is in testing. Its release candidate, with its own ZyperOS '
                    'Installer and card images, is on <a href="%s">the releases page</a>, and a handheld on ZyperOS gets it '
                    'from <strong>MENU &gt; System Update</strong> with <strong>MENU &gt; System &gt; Update Channel</strong> '
                    'on Test.</p>' % (rel["candidate"], RELEASES))
        download.write_text(download.read_text(encoding="utf-8").replace("<!--release:candidate-->", note), encoding="utf-8")
    if (ROOT / "site" / "og").is_dir():
        shutil.copytree(ROOT / "site" / "og", out / "og", dirs_exist_ok=True)
    (out / "sitemap.xml").write_text(render_sitemap(posts, home_day, pages), encoding="utf-8")
    (out / "img").mkdir(exist_ok=True)
    for name in sorted(used):
        dest = out / "img" / (name + ".png")
        if not dest.exists():
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(shot(name), dest)
    llms = out / "llms.txt"
    if llms.exists():
        top = llms.read_text(encoding="utf-8").rstrip("\n") + "\n"
        llms.write_text(top + handhelds_section(pages) + llms_section(posts) + languages_section(), encoding="utf-8")
        (out / "llms-full.txt").write_text(top + handhelds_full(pages, posts) + llms_full(posts), encoding="utf-8")
    gaps = {c: n for c, n in blog_i18n.gaps().items() if n}
    if gaps:
        print("blog: shown in English for now: " + ", ".join("%s %d" % g for g in sorted(gaps.items())), file=sys.stderr)
    return posts


# --- make check-blog ----------------------------------------------------------

VOID = {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "source", "track", "wbr"}


class Balance(HTMLParser):
    """Every element a post opens, closed in order: a </td> for a <th> or a
    lost </li> is a page a browser repairs its own way."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.stack, self.errors = [], []

    def handle_starttag(self, tag, attrs):
        if tag not in VOID:
            self.stack.append((tag, self.getpos()[0]))

    def handle_endtag(self, tag):
        if tag in VOID:
            return
        if not self.stack or self.stack[-1][0] != tag:
            want = self.stack[-1] if self.stack else ("nothing", 0)
            self.errors.append("line %d: </%s> where <%s> from line %d is open"
                               % (self.getpos()[0], tag, want[0], want[1]))
            return
        self.stack.pop()


def balance(body):
    b = Balance()
    b.feed(body)
    b.close()
    return b.errors + ["<%s> from line %d never closed" % t for t in b.stack]


def tokens(css):
    """The custom properties of the first :root block and of the dark one."""
    light = re.search(r":root\s*\{(.*?)\}", css, re.S)
    dark = re.search(r"prefers-color-scheme:\s*dark\)\s*\{\s*:root\s*\{(.*?)\}", css, re.S)
    if not light or not dark:
        raise Fail("no light or dark :root block")
    read = lambda block: dict(re.findall(r"(--[\w-]+)\s*:\s*([^;]+);", block))
    return read(light.group(1)), read(dark.group(1))


def target(out, page, href, base=None):
    """The file an absolute or relative link on `page` reaches, and its #part;
    a relative one from the page's <base href> when it has one."""
    path, _, frag = href.partition("#")
    path = path.partition("?")[0]
    if base and not path.startswith("/"):
        path = base.rstrip("/") + "/" + path
    if not path:
        return page, frag
    if path.startswith("/"):
        f = out / path.lstrip("/")
    else:
        f = page.parent / path
    if path.endswith("/") or f.is_dir():
        f = f / "index.html"
    return f, frag


def redirects(out):
    """The paths Cloudflare's _redirects answers (its first field, such as
    /tip): a link to one reaches a page that is not a file in the build."""
    f = out / "_redirects"
    if not f.is_file():
        return set()
    return {line.split()[0] for line in f.read_text(encoding="utf-8").splitlines()
            if line.strip() and not line.lstrip().startswith("#")}


def check(out, posts):
    problems = []
    redirected = redirects(out)
    # Cloudflare counts every rule after the first with a :name or a * as one of
    # those, and drops all past 100
    rules = [line.split()[0] for line in (out / "_redirects").read_text(encoding="utf-8").splitlines() if line.startswith("/")]
    wild = [bool(re.search(r"\*|:[A-Za-z]", rule)) for rule in rules]
    if wild != sorted(wild):
        problems.append("_redirects: %s comes before plain rules; rules with a :name or a * go last" % rules[wild.index(True)])
    for src in sorted(SRC.glob("*.html")) + sorted(HSRC.glob("*.html")):
        text = src.read_text(encoding="utf-8")
        if "—" in text:
            problems.append("%s: an em dash; use a comma, a colon or two sentences" % src.name)
        # The license story names ZyperOS's first license on purpose, as history
        if re.search(r"polyform", text, re.I) and src.name != "zyperos-license-record.html":
            problems.append("%s: names PolyForm; ZyperOS is open source, under GPL-3.0" % src.name)
        if re.search(r"\b(?:is|are)\s+(?:not|no longer)\s+open[ -]source", text, re.I):
            problems.append("%s: says ZyperOS is not open source; it is, under GPL-3.0" % src.name)
        if re.search(r"\]\(https?://", text):
            problems.append("%s: a Markdown link; posts are HTML" % src.name)
        body = text.partition("\n---\n")[2]
        offset = text[:len(text) - len(body)].count("\n")
        for e in balance(body):
            problems.append("%s: %s" % (src.name, re.sub(r"line (\d+)", lambda m: "line %d" % (int(m.group(1)) + offset), e)))
    landing = (ROOT / "site" / "index.html").read_text(encoding="utf-8")
    css = (ROOT / "site" / "blog.css").read_text(encoding="utf-8")
    style = re.search(r"<style>(.*?)</style>", landing, re.S).group(1)
    for name, a, b in zip(("light", "dark"), tokens(style), tokens(css)):
        if a != b:
            diff = sorted(set(a.items()) ^ set(b.items()))
            problems.append("site/blog.css's %s colors differ from site/index.html's: %s" % (name, diff))
    sitemap = (out / "sitemap.xml").read_text(encoding="utf-8")
    locs = re.findall(r"<loc>([^<]+)</loc>", sitemap)
    for p in posts:
        if p["url"] not in locs:
            problems.append("sitemap.xml has no %s" % p["url"])
    for loc in locs:
        f, _ = target(out, out / "index.html", loc[len(SITE):] or "/")
        if not f.is_file():
            problems.append("sitemap.xml lists %s, which is not in the build" % loc)
    llms = (out / "llms.txt").read_text(encoding="utf-8")
    for p in posts:
        if p["url"] not in llms:
            problems.append("llms.txt has no line for %s" % p["slug"])
    pages = load_handhelds(posts)
    for p in pages:
        if p["url"] not in locs:
            problems.append("sitemap.xml has no %s" % p["url"])
        if "(%s)" % p["url"] not in llms:
            problems.append("llms.txt has no line for the %s's page" % p["name"])
        text = (out / "handhelds" / p["slug"] / "index.html").read_text(encoding="utf-8")
        found = set()
        for ld in re.findall(r'<script type="application/ld\+json">(.*?)</script>', text, re.S):
            found |= {n.get("@type") for n in json.loads(ld).get("@graph", [])}
        for kind in ("SoftwareApplication", "HowTo", "FAQPage", "BreadcrumbList"):
            if kind not in found:
                problems.append("handhelds/%s: no %s in its structured data" % (p["slug"], kind))
        if not (out / "handhelds" / p["slug"] / "llms.txt").is_file():
            problems.append("handhelds/%s: no llms.txt" % p["slug"])
        if 'href="/handhelds/%s/"' % p["slug"] not in (out / "handhelds" / "index.html").read_text(encoding="utf-8"):
            problems.append("handhelds/: no link to the %s's page" % p["name"])
    # Every page is shared with a picture in its own language (tools/site-og.py)
    folders = {L.dir for L in blog_i18n.languages()}
    drawn = set()
    for f in sorted(out.rglob("*.html")):
        rel = f.relative_to(out)
        folder = rel.parts[0] if rel.parts[0] in folders else ""
        for url in re.findall(r'<meta (?:property="og|name="twitter):image" content="([^"]*)"', f.read_text(encoding="utf-8")):
            path = url.partition("?")[0][len(SITE):]
            if not path.startswith(og_file("", folder)[:-4]):
                problems.append("%s: shared with %s, not a picture in its language" % (rel, path))
            elif path not in drawn and not (out / path[1:]).is_file():
                problems.append("%s: no site%s (python3 tools/site-og.py)" % (rel, path))
            drawn.add(path)
    full = (out / "llms-full.txt").read_text(encoding="utf-8")
    if not full.startswith(llms.partition("\n## Handhelds\n")[0].partition("\n## Blog\n")[0]):
        problems.append("llms-full.txt does not start with llms.txt's own top")
    for p in posts:
        if "\n### %s\n\n%s " % (p["title"], p["url"]) not in full:
            problems.append("llms-full.txt has no text for %s" % p["slug"])
    left = re.search(r"</?(?:a|p|li|ul|ol|table|thead|tbody|tr|td|th|h[1-6]|div|figure|figcaption|img"
                     r"|strong|em|code|kbd|pre|span|br)\b[^>]*>", full)
    if left:
        problems.append("llms-full.txt has HTML in it: %s" % left.group(0))
    pages = sorted(out.rglob("*.html"))
    ids = {}
    for page in pages:
        text = page.read_text(encoding="utf-8")
        ids[page] = set(re.findall(r'\bid="([^"]+)"', text))
    for page in pages:
        text = page.read_text(encoding="utf-8")
        rel = page.relative_to(out)
        if re.search(r'href="https://github\.com/tarikbc/ZyperOS/(?:blob|raw)/[^\"]+\.md(?:[#?][^\"]*)?"', text):
            problems.append("%s: a GitHub Markdown help link; use an on-site guide" % rel)
        for ld in re.findall(r'<script type="application/ld\+json">(.*?)</script>', text, re.S):
            try:
                json.loads(ld)
            except ValueError as e:
                problems.append("%s: its structured data is not JSON (%s)" % (rel, e))
        base = re.search(r'<base href="(/[^"]*)">', text)
        base = base.group(1) if base else None
        for href in re.findall(r'\b(?:href|src|srcset)="([^"]+)"', text):
            if re.match(r"(https?:|mailto:|data:)", href):
                continue
            if href.partition("#")[0].partition("?")[0] in redirected:
                continue
            # The ZyperOS Board is a Worker on zyperos.com/board (portal/), not a page here
            if re.match(r"/board(?:[/?#]|$)", href):
                continue
            f, frag = target(out, page, href, base)
            if not f.is_file():
                problems.append("%s: %s goes nowhere" % (rel, href))
            elif frag and f in ids and frag not in ids[f]:
                problems.append("%s: %s, no such id there" % (rel, href))
        if page.parent != out:
            m = re.search(r"<title>(.*?)</title>", text)
            if not m or len(html.unescape(m.group(1))) > TITLE_MAX:
                problems.append("%s: the title is missing or over %d characters" % (rel, TITLE_MAX))
            d = re.search(r'<meta name="description" content="([^"]*)"', text)
            if not d or len(html.unescape(d.group(1))) > DESC_MAX:
                problems.append("%s: the description is missing or over %d characters" % (rel, DESC_MAX))
    if 'href="/blog/"' not in landing:
        problems.append("site/index.html does not link to /blog/")
    # Every post and handheld page in every language, in the sitemap, with an
    # hreflang link to each language's copy
    langs = blog_i18n.languages()
    for kind, items in (("blog", posts), ("handhelds", load_handhelds(posts))):
        for p in items:
            for L in langs:
                f = out / (L.dir or ".") / kind / p["slug"] / "index.html"
                if not f.is_file():
                    problems.append("no %s/%s/%s/ in %s" % (L.dir or "", kind, p["slug"], L.code))
                    continue
                if L.url("/%s/%s/" % (kind, p["slug"])) not in locs:
                    problems.append("sitemap.xml has no %s" % L.url("/%s/%s/" % (kind, p["slug"])))
                text = f.read_text(encoding="utf-8")
                links = set(re.findall(r'<link rel="alternate" hreflang="([^"]+)" href="([^"]+)">', text))
                want = {(M.hreflang, M.url("/%s/%s/" % (kind, p["slug"]))) for M in langs}
                if not want <= links:
                    problems.append("%s: hreflang links missing for %s" % (f.relative_to(out), ", ".join(sorted(h for h, _ in want - links))))
                if '<html lang="%s"' % L.hreflang not in text:
                    problems.append("%s: not <html lang=\"%s\">" % (f.relative_to(out), L.hreflang))
    # The translations: no em dash, as the English
    for f in sorted((ROOT / "site" / "i18n").glob("*/**/*.json")):
        if "—" in f.read_text(encoding="utf-8"):
            problems.append("%s: an em dash; use a comma, a colon or two sentences" % f.relative_to(ROOT))
    return problems


def tip_problems(out):
    """The tip page's currencies: a choice of USD, EUR and BRL, each with its
    part of the card; a live Stripe Payment Link for each and for every monthly
    amount, no two the same (Stripe takes Pix on the one in reais); where to
    stop a monthly tip; and the note that a tip is not a donation."""
    rel = "tip/index.html"
    text = (out / rel).read_text(encoding="utf-8")
    problems = []
    for cur in ("usd", "eur", "brl"):
        if len(re.findall(r'<input type="radio" name="currency" value="%s"' % cur, text)) != 1:
            problems.append("%s: no one choice for %s" % (rel, cur.upper()))
        if not re.search(r'<div class="tip-pay[^"]*" data-currency="%s"' % cur, text):
            problems.append("%s: no part of the card for %s" % (rel, cur.upper()))
    links = {}
    for cur in ("usd", "eur", "brl"):
        part = re.search(r'<div class="tip-pay" data-currency="%s"[^>]*>(.*?)</div>' % cur, text, re.S)
        href = part and re.search(r'class="tip-checkout" href="([^"]+)"', part.group(1))
        links[cur] = href.group(1) if href else ""
        if "TODO" in links[cur]:
            problems.append("%s: the %s Payment Link is still a placeholder (%s)" % (rel, cur.upper(), links[cur]))
        elif not re.fullmatch(r"https://buy\.stripe\.com/[A-Za-z0-9]+", links[cur]):
            problems.append("%s: the %s checkout is not a Stripe Payment Link (%s)"
                            % (rel, cur.upper(), links[cur] or "none"))
    # A link for each monthly amount, and the page where a person stops one
    for cur, amounts in (("usd", "3 5 10 20"), ("eur", "3 5 10 20"), ("brl", "10 20 30 50")):
        part = re.search(r'<div class="tip-pay[^"]*" data-currency="%s".*?<p class="tip-monthly">(.*?)</p>' % cur, text, re.S)
        months = re.findall(r'<a data-month="(\d+)" href="([^"]+)"', part.group(1)) if part else []
        if " ".join(n for n, _ in months) != amounts:
            problems.append("%s: the %s monthly amounts are not %s" % (rel, cur.upper(), amounts))
        for n, link in months:
            links[cur + n] = link
            if not re.fullmatch(r"https://buy\.stripe\.com/[A-Za-z0-9]+", link):
                problems.append("%s: the %s %s a month checkout is not a live Stripe Payment Link (%s)" % (rel, cur.upper(), n, link))
    if len(set(links.values())) != len(links):
        problems.append("%s: two of the checkouts use the same Payment Link" % rel)
    if not re.search(r'href="https://billing\.stripe\.com/p/login/(?!TODO)[A-Za-z0-9]+"', text):
        problems.append("%s: no page to change or stop a monthly tip" % rel)
    if "This is a tip, not a charitable donation." not in text:
        problems.append("%s: the note that a tip is not a charitable donation is gone" % rel)
    return problems


def run_check():
    posts = load_posts()
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "site"
        subprocess.run(["sh", str(ROOT / "mk" / "site.sh"), str(out)], check=True, stdout=subprocess.DEVNULL)
        # The home page's languages: every text of the page in each (mk/site_i18n.py)
        spec = importlib.util.spec_from_file_location("site_i18n", ROOT / "mk" / "site_i18n.py")
        site_i18n = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(site_i18n)
        # The posts' and handheld pages' languages: every text of each in each
        render_all()
        problems = check(out, posts) + tip_problems(out) + site_i18n.check(out) + blog_i18n.problems()
    for p in problems:
        print("check-blog: " + p, file=sys.stderr)
    if problems:
        return 1
    print("check-blog: %d posts, their index, feed, sitemap, llms.txt lines and llms-full.txt text, "
          "every link reaching a page, the tip page's currencies, the home page, the posts and the handheld "
          "pages in each language" % len(posts))
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--out", type=Path, help="the site being built (mk/site.sh's OUT)")
    ap.add_argument("--home-lastmod", default=date.today().isoformat(), help="the landing page's lastmod")
    ap.add_argument("--check", action="store_true", help="build in a scratch folder and check it")
    args = ap.parse_args()
    try:
        if args.check:
            return run_check()
        if not args.out:
            ap.error("--out or --check")
        posts = build(args.out, args.home_lastmod)
        print("blog: %d posts" % len(posts))
        return 0
    except Fail as e:
        print("blog: %s" % e, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
