#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""make check-site-videos: the home page's YouTube part, in every language, is what site/videos.json
says, and mk/site_videos.py chooses the four quotes as its first lines tell.

It builds the site and reads the ten pages as a browser would, with its own count of who stands
where, then gives the choice made-up channels. Python's standard library only.
"""
import copy
import json
import subprocess
import sys
import tempfile
from html.parser import HTMLParser
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "mk"))
import blog_i18n  # noqa: E402
import site_videos  # noqa: E402

bad = []


def same(what, got, want):
    if got != want:
        bad.append(f"{what}:\n    has   {got}\n    wants {want}")


class Part(HTMLParser):
    """The part's links, quotes and translations, in the page's order"""

    def __init__(self):
        super().__init__()
        self.depth, self.tags, self.zone, self.text, self.seen = 0, [], "", None, 0
        self.links = {"big": [], "small": [], "list": []}
        self.quotes, self.translations, self.pictures, self.tokens = [], [], [], 0

    def handle_comment(self, data):
        self.tokens += data == "videos"

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        kind = a.get("class", "").split()
        if tag == "section":
            self.depth = 1 if "yt-section" in kind else 0
            self.seen += self.depth
        if not self.depth:
            return
        self.zone = {"yt-big": "big", "yt-small": "small", "yt-all": "list", "yt-pop": ""}.get(kind[0] if kind else "", self.zone)
        if tag == "a" and self.zone:
            self.links[self.zone].append(a)
        elif tag == "img" and a.get("src"):
            self.pictures.append(a["src"])
        elif tag == "blockquote":
            self.quotes.append([a.get("lang"), ""])
            self.text = self.quotes[-1]
        elif tag == "p" and "yt-tr" in kind:
            self.translations.append([len(self.quotes) - 1, ""])
            self.text = self.translations[-1]

    def handle_endtag(self, tag):
        if tag == "section":
            self.depth = 0
        if tag in ("blockquote", "p"):
            self.text = None

    def handle_data(self, data):
        if self.text is not None:
            self.text[1] += data


def expected(d, code):
    """The four, counted in a second way: channel by channel"""
    order = d["picked"].get(code) or d["picked"]["en"]
    size = {c["id"]: c["subscribers"] for c in d["channels"]}
    quoted = [v for v in d["videos"] if v["quote"]]
    four = sorted({v["channel"] for v in quoted}, key=lambda c: (-size[c], -max(v["views"] for v in quoted if v["channel"] == c)))[:4]
    if sorted(four) == sorted(v["channel"] for i in order for v in quoted if v["id"] == i):
        return order
    speaks = {c["id"]: c["language"] for c in d["channels"]}
    first = next((v["channel"] for v in quoted if v["id"] == order[0]))
    large = [c for c in four if speaks[c] == code] or [c for c in four if c == first] or four
    four.sort(key=lambda c: c != large[0])
    best = []
    for c in four:
        own = [v for v in quoted if v["channel"] == c]
        best.append(([v["id"] for v in own if v["id"] in order] or [max(own, key=lambda v: v["views"])["id"]])[0])
    return best


def pages(d, out):
    videos = {v["id"]: v for v in d["videos"]}
    by_views = [v["id"] for v in sorted(d["videos"], key=lambda v: -v["views"])]
    for L in blog_i18n.LANGS:
        code, name = L["code"], f"/{L['dir']}" if L["dir"] else "/"
        p = Part()
        p.feed((out / L["dir"] / "index.html").read_text(encoding="utf-8"))
        four = expected(d, code)
        same(f"{name} parts, tokens left", (p.seen, p.tokens), (1, 0))
        starts = [max(0, videos[i]["quote"]["second"] - 5) for i in four]
        address = lambda i, at: f"https://www.youtube.com/watch?v={i}" + (f"&t={at}s" if at else "")
        got = p.links["big"] + p.links["small"]
        same(f"{name} quotes' links", [a["href"] for a in got], [address(i, at) for i, at in zip(four, starts)])
        same(f"{name} quotes' popups", [(a.get("data-yt"), a.get("data-at")) for a in got],
             [(i, str(at)) if videos[i]["embed"] else (None, None) for i, at in zip(four, starts)])
        same(f"{name} quotes", [tuple(q) for q in p.quotes], [(videos[i]["language"], f"“{videos[i]['quote']['text']}”") for i in four])
        word = site_videos.Page(d, blog_i18n.Lang(L), str).words["Translation"]
        same(f"{name} translations", [tuple(t) for t in p.translations],
             [(n, f"{word} {videos[i]['quote']['translations'][code]}") for n, i in enumerate(four) if videos[i]["language"] != code])
        same(f"{name} list", [a["href"] for a in p.links["list"]], [address(i, 0) for i in by_views])
        for src in {s.split("?")[0] for s in p.pictures} | {a["data-face"].split("?")[0] for a in got if "data-face" in a}:
            if not (out / src.lstrip("/")).is_file():
                bad.append(f"{name}: {src} is not in the site")


def choice(d):
    """The rule on made-up changes of the data"""
    order = lambda x, code: [v["id"] for v in site_videos.shown(x, code)]
    en, pt = d["picked"]["en"], d["picked"]["pt-BR"]
    channel = {v["id"]: v["channel"] for v in d["videos"]}
    same("picked, while the four are the same", [order(d, "en"), order(d, "pt-BR"), order(d, "de")], [en, pt, en])
    # Subscribers that change places among the same four change nothing
    x = copy.deepcopy(d)
    for n, i in enumerate(reversed(en)):
        next(c for c in x["channels"] if c["id"] == channel[i])["subscribers"] = 10 ** 7 - n
    same("picked, when the four only change places", order(x, "en"), en)
    # A new channel, bigger than every other, comes in by size and the smallest goes
    x = copy.deepcopy(d)
    x["channels"].append(dict(x["channels"][0], id="new", name="New", subscribers=10 ** 8, language="fr"))
    quote = next(v for v in d["videos"] if v["quote"])["quote"]
    x["videos"].append(dict(d["videos"][0], id="newnewnew01", channel="new", views=1, quote=quote))
    size = {c["id"]: c["subscribers"] for c in x["channels"]}
    ranked = ["newnewnew01"] + sorted(en, key=lambda i: -size[channel[i]])
    speaks = {c["id"]: c["language"] for c in x["channels"]}
    for code in ("en", "pt-BR", "fr", "de"):
        four = ranked[:4]
        own = [i for i in four if speaks[channel.get(i, "new")] == code]
        large = (own or [i for i in four if i == d["picked"].get(code, en)[0]] or four)[0]
        same(f"a bigger channel comes in, {code}", order(x, code), [large] + [i for i in four if i != large])
        same(f"a bigger channel comes in, {code}, both counts", expected(x, code), order(x, code))
    # A second quote of a channel adds no second place, and a channel with no quote has none
    x["videos"].append(dict(x["videos"][-1], id="newnewnew02", views=2))
    same("two quotes of one channel", [i for i in order(x, "de") if i.startswith("new")], ["newnewnew02"])
    x = copy.deepcopy(d)
    x["channels"].append(dict(x["channels"][0], id="new", subscribers=10 ** 8))
    x["videos"].append(dict(d["videos"][0], id="newnewnew01", channel="new", quote=None))
    same("a bigger channel with no quote", order(x, "en"), en)


d = site_videos.load()
choice(d)
with tempfile.TemporaryDirectory() as tmp:
    out = Path(tmp) / "site"
    subprocess.run(["sh", str(ROOT / "mk/site.sh"), str(out)], check=True, stdout=subprocess.DEVNULL)
    pages(d, out)
if bad:
    sys.exit("check-site-videos: the page and site/videos.json differ (mk/site_videos.py)\n  " + "\n  ".join(bad))
print(f"check-site-videos: ok, {len(blog_i18n.LANGS)} pages have the quotes and the {len(d['videos'])} videos of site/videos.json")
