#!/usr/bin/env python3
"""Write the home page's part about the YouTube videos: four quotes, the popup they play in, and
the list of every video, in each of ZyperOS's languages, from site/videos.json.

python3 mk/site_videos.py --out OUT

mk/site.sh runs it last, on the home page of every language, where site/index.html has
<!--videos-->. Nothing of the part is written by hand in the page.

Who stands in the section
- The four channels with the most subscribers that have a quote, each once, with its best quote
  (the one a picked order names; else the one of its most viewed video). Views decide a tie.
- "picked" in site/videos.json is an order chosen for a page's language, the large quote first. It
  holds only while it names those same four channels. When another channel comes in, the four stand
  by size, in every language, until a new order is picked.
- The large quote, when no picked order holds: the biggest channel that speaks the page's language;
  if none does, the picked large one while it is one of the four; else the biggest.
- A language with no picked order of its own has the English page's.
- Under a quote in another language than the page's stands its translation, marked as one.

The list has every video, the most viewed first. A video that plays on YouTube only (embed false)
is a plain link and opens no popup.

A video starts five seconds before its quote, in the popup and in its link; the words and
site/videos.json have the quote's own second. A link is a real one, to YouTube: it works with no
script, in a new tab, and when the popup cannot load. Nothing of YouTube is asked for before a
press: no script, no picture, no connection. videos.js and videos.css load when a pointer, a
finger or the focus first comes to the section.

The words are in site/i18n/videos/<code>.json, by their English; a quote's translations are
beside the quote. The section has data-own-words, so mk/site_i18n.py leaves its texts alone.
Python's standard library only, as on Cloudflare Pages.
"""
import argparse
import hashlib
import html
import json
import re
import sys
from datetime import date
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "mk"))
import blog_i18n  # noqa: E402

DATA = ROOT / "site/videos.json"
WORDS = ROOT / "site/i18n/videos"
TOKEN = "<!--videos-->"
SHOWN = 4
LEAD = 5  # seconds: a video starts this long before its quote
# The words the part uses, by their English; a video's language is one of the last
TEXTS = ["What creators say", "{n} subscribers", "Watch at {time}", "Translation", "Subscribers as YouTube showed them on {day}.",
         "{name} clone board", "{name} clone", "No test", "All videos", "{n} views", "Views as YouTube showed them on {day}.",
         "The quote starts at {time}", "Watch on YouTube", "Close the video", "The video does not play here. Watch it on YouTube.",
         "Video by {name}", "English", "Portuguese", "French"]
SPOKEN = {"en": "English", "pt-BR": "Portuguese", "fr": "French"}
# A number's thousands and decimal marks, and the short word for a thousand where the language has one
NUMBERS = {"en": (",", ".", "K"), "pt-BR": (".", ",", " mil"), "es": (".", ",", " mil"), "fr": ("\u202f", ",", ""), "de": (".", ",", ""),
           "it": (".", ",", ""), "vi": (".", ",", ""), "ja": (",", ".", ""), "ko": (",", ".", ""), "zh-Hans": (",", ".", "")}
# The popup's code, at the first sign that it is wanted; a plain press opens it, and anything else is the link's
LOADER = """<script>(s=>{let p;const load=()=>p||(p=Promise.all([import('JS'),new Promise((ok,no)=>{const l=document.createElement('link');l.rel='stylesheet';l.href='CSS';l.onload=ok;l.onerror=no;document.head.append(l)})]).then(m=>m[0],e=>{p=null;throw e}));
for(const t of ['pointerover','touchstart','focusin'])s.addEventListener(t,()=>load().catch(()=>{}),{once:true,passive:true});
s.addEventListener('click',e=>{if(e.button||e.metaKey||e.ctrlKey||e.shiftKey||e.altKey||!window.HTMLDialogElement)return;
const a=e.target.closest('a[data-yt]')||(e.target.closest('.yt-big')&&!String(getSelection())&&s.querySelector('.yt-big a[data-yt]'));
if(!a)return;e.preventDefault();load().then(m=>m.open(a)).catch(()=>{location.href=a.href})})})(document.currentScript.parentElement)</script>"""
ICON = '<img class="yt-icon" src="/pixel/icons/youtube.png" width="80" height="80" alt="" loading="lazy">'
esc = html.escape


def fail(message):
    sys.exit("site_videos: " + message)


def load(path=DATA):
    """site/videos.json, checked: every channel, handheld, language, date and picture it names is there"""
    d = json.loads(Path(path).read_text(encoding="utf-8"))
    channels = {c["id"]: c for c in d["channels"]}
    videos = {v["id"]: v for v in d["videos"]}
    names = {x["id"]: x["short"] for x in json.loads((ROOT / "site/devices.json").read_text(encoding="utf-8"))["devices"]}
    if len(channels) != len(d["channels"]) or len(videos) != len(d["videos"]):
        fail("a channel or a video is there twice")
    date.fromisoformat(d["read"])
    for c in channels.values():
        if not (ROOT / "site" / c["picture"]).is_file():
            fail(f"{c['name']}: no site/{c['picture']}")
    for i, v in videos.items():
        date.fromisoformat(v["date"])
        if not re.fullmatch(r"[\w-]{11}", i) or v["channel"] not in channels:
            fail(f"{i}: no such video id, or its channel is not in the list")
        if v["handheld"] is not None and v["handheld"] not in names:
            fail(f"{i}: {v['handheld']} is not in site/devices.json")
        if v["language"] not in SPOKEN:
            fail(f"{i}: say {v['language']} in SPOKEN and TEXTS (mk/site_videos.py) and in site/i18n/videos/")
        if v["quote"] and not 0 <= v["quote"]["second"] < v["seconds"]:
            fail(f"{i}: its quote is past its end")
        for L in blog_i18n.LANGS if v["quote"] else ():
            if L["code"] != v["language"] and not v["quote"]["translations"].get(L["code"]):
                fail(f"{i}: its quote has no {L['code']} translation")
        if i in d["not_listed"]:
            fail(f"{i} is in the list and in not_listed")
    for code, order in d["picked"].items():
        if len(order) != SHOWN or any(i not in videos or not videos[i]["quote"] for i in order):
            fail(f"picked {code}: {SHOWN} videos with a quote")
        if len({videos[i]["channel"] for i in order}) != SHOWN:
            fail(f"picked {code}: a channel is there twice")
    d["names"] = names
    return d


def shown(d, code):
    """The videos whose quotes the page in this language has, the large one first"""
    channels, videos = {c["id"]: c for c in d["channels"]}, {v["id"]: v for v in d["videos"]}
    picked = [videos[i] for i in d["picked"].get(code) or d["picked"].get("en") or ()]
    named = {v["id"] for v in picked}
    best = {}
    for v in sorted((v for v in videos.values() if v["quote"]), key=lambda v: (v["id"] not in named, -v["views"])):
        best.setdefault(v["channel"], v)
    four = sorted(best.values(), key=lambda v: (-channels[v["channel"]]["subscribers"], -v["views"]))[:SHOWN]
    if {v["channel"] for v in four} == {v["channel"] for v in picked}:
        return picked
    large = next((v for v in four if channels[v["channel"]]["language"] == code), None) or \
        next((v for v in four if picked and v["channel"] == picked[0]["channel"]), four[0])
    return [large] + [v for v in four if v is not large]


class Page:
    """The part in one language"""

    def __init__(self, d, lang, version):
        self.d, self.lang, self.code, self.version = d, lang, lang.code, version
        self.channels = {c["id"]: c for c in d["channels"]}
        f = WORDS / f"{self.code}.json"
        self.words = {t: t for t in TEXTS} if lang.english else json.loads(f.read_text(encoding="utf-8"))
        if set(self.words) != set(TEXTS) or not all(self.words.values()):
            fail(f"{f.name}: {sorted(set(self.words) ^ set(TEXTS)) or 'an empty text'}")

    def say(self, text, **values):
        return self.words[text].format(**values)

    def day(self, iso):
        d = date.fromisoformat(iso)
        return f"{blog_i18n.MONTHS[d.month - 1]} {d.day}, {d.year}" if self.lang.english else self.lang.day(iso)

    def number(self, n):
        return format(n, ",").replace(",", NUMBERS[self.code][0])

    def subscribers(self, n):
        """As YouTube rounds them: 115K, 16.9K, 5.62K"""
        _, mark, thousand = NUMBERS[self.code]
        short = 1000 <= n < 1000000 and thousand
        return self.say("{n} subscribers", n=("%.3g" % (n / 1000)).replace(".", mark) + thousand if short else self.number(n))

    def handheld(self, v, clone="{name} clone board"):
        if v["handheld"] is None:
            return self.say("No test")
        name = self.d["names"][v["handheld"]]
        return self.say(clone, name=name) if v.get("clone") else name

    def picture(self, c):
        return "/" + self.version(c["picture"])

    def link(self, v, said=0):
        """The link's address, LEAD seconds before what is said at that second, and for the popup: the
        video, its start, its creator, a line and a picture"""
        c, start = self.channels[v["channel"]], max(0, said - LEAD)
        address = f'href="https://www.youtube.com/watch?v={v["id"]}' + (f"&amp;t={start}s" if start else "") + '"'
        if not v["embed"]:
            return address
        line = self.say("The quote starts at {time}", time=clock(said)) if said else f'{self.handheld(v)} · {self.day(v["date"])}'
        return address + f' data-yt="{v["id"]}" data-at="{start}" data-name="{esc(c["name"])}" data-line="{esc(line)}" data-face="{self.picture(c)}"'

    def quote(self, v):
        q, out = v["quote"], f'<blockquote lang="{v["language"]}">“{esc(v["quote"]["text"], quote=False)}”</blockquote>'
        if v["language"] != self.code:
            out += f'<p class="yt-tr"><span>{self.say("Translation")}</span> {esc(q["translations"][self.code], quote=False)}</p>'
        return out

    def creator(self, v):
        c = self.channels[v["channel"]]
        return (f'<div class="yt-by"><img src="{self.picture(c)}" width="176" height="176" alt="" loading="lazy" decoding="async"><div><b translate="no">{esc(c["name"])}</b>'
                f'<span>{self.subscribers(c["subscribers"])} · {self.handheld(v)}</span></div></div>')

    def watch(self, v):
        return self.say("Watch at {time}", time=clock(v["quote"]["second"]))

    def row(self, v):
        about = [self.handheld(v, "{name} clone"), self.say(SPOKEN[v["language"]]), self.day(v["date"]), self.say("{n} views", n=self.number(v["views"]))]
        return (f'<li><a {self.link(v)}>{ICON}<span class="yt-who"><b translate="no">{esc(self.channels[v["channel"]]["name"])}</b> '
                f'<span lang="{v["language"]}">{esc(v.get("shown_title") or v["title"], quote=False)}</span></span> '
                f'<span class="yt-m">{" ".join(f"<span>{x}</span>" for x in about)}</span></a></li>')

    def popup(self):
        return (f'<dialog class="yt-pop" aria-labelledby="yt-name" data-title="{esc(self.words["Video by {name}"])}" data-hl="{self.lang.hreflang}"><div class="yt-device">'
                f'<button class="yt-x yt-px" type="button" aria-label="{esc(self.say("Close the video"))}"><i class="yt-glyph" aria-hidden="true"></i></button>'
                f'<i class="yt-grille" aria-hidden="true"></i><div class="yt-screen"><i class="yt-wait" aria-hidden="true"></i>'
                f'<p class="yt-no" hidden>{self.say("The video does not play here. Watch it on YouTube.")}</p></div>'
                f'<div class="yt-plate yt-px"><div class="yt-by"><img width="176" height="176" alt=""><div><b id="yt-name" translate="no"></b><span></span></div></div>'
                f'<a class="yt-out yt-px">{ICON}<span>{self.say("Watch on YouTube")}</span></a></div></div></dialog>')

    def section(self):
        large, *rest = shown(self.d, self.code)
        read, second = self.day(self.d["read"]), lambda v: v["quote"]["second"]
        small = "\n".join(f'      <li><a {self.link(v, second(v))}>{self.quote(v)}<div class="yt-foot">{self.creator(v)}<span class="yt-go">{ICON}{self.watch(v)}</span></div></a></li>' for v in rest)
        rows = "\n".join("        " + self.row(v) for v in sorted(self.d["videos"], key=lambda v: -v["views"]))
        loader = LOADER.replace("JS", "/" + self.version("videos.js")).replace("CSS", "/" + self.version("videos.css"))
        return f'''<section class="yt-section" id="creators" aria-labelledby="creators-title" data-own-words>
    <div class="in">
    <h2 class="visually-hidden" id="creators-title">{self.say("What creators say")}</h2>
    <figure class="yt-big"><i class="yt-zyper" aria-hidden="true"></i>{self.quote(large)}<figcaption>{self.creator(large)}<a class="button yt-watch" {self.link(large, second(large))}>{ICON}{self.watch(large)}</a></figcaption></figure>
    <ul class="yt-small">
{small}
    </ul>
    <div class="yt-end"><p class="small yt-note">{self.say("Subscribers as YouTube showed them on {day}.", day=read)}</p>
      <details class="yt-all"><summary>{self.say("All videos")} <span>{len(self.d["videos"])}</span></summary><ul>
{rows}
      </ul><p class="small">{self.say("Views as YouTube showed them on {day}.", day=read)}</p></details></div>
    </div>
    {self.popup()}
    {loader}
  </section>'''


def clock(second):
    return f"{second // 60}:{second % 60:02d}"


def build(out, data=DATA):
    d = load(data)

    def version(rel):
        return rel + "?v=" + hashlib.sha256((out / rel).read_bytes()).hexdigest()[:12]

    for L in blog_i18n.LANGS:
        lang = blog_i18n.Lang(L)
        page = out / lang.dir / "index.html"
        text = page.read_text(encoding="utf-8")
        if text.count(TOKEN) != 1:
            fail(f"{page.relative_to(out)} needs one {TOKEN} (site/index.html)")
        page.write_text(text.replace(TOKEN, Page(d, lang, version).section()), encoding="utf-8")
    print(f"videos: {len(d['videos'])}, {len(d['channels'])} channels")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--data", type=Path, default=DATA)
    a = ap.parse_args()
    build(a.out, a.data)
