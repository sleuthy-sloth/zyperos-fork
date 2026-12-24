#!/usr/bin/env python3
"""Build the landing page's device parts from site/devices.json.

python3 mk/site_devices.py --out OUT [--devices FILE]

mk/site.sh runs it on OUT/index.html after copying the site, before it
versions the page's addresses. Every handheld in the list gets:

- its model, poster, thumbnail and music picture copied to OUT/models (from
  design/handhelds/models, where the list's models/<name> are kept), and
  its captures (res/readme/<captures>/, by the first handheld's names, all
  of one size: its screen's) to OUT/img/<captures>/
- a poster in the hero's fan (site/hero.js turns the middle one in 3D, and
  L1, R1 or a click on a poster chooses it: the page follows the chosen one,
  kept in the address as ?device=<id>), its title and line under it when it
  is in the middle, and "In testing" for a test handheld ("test": true, a
  handheld with no release yet); "home" gives its title, line and place
- its card in Made for yours, to its own page ("page": its slug in
  site/handhelds/)
- its own handheld in Player 2's demo and in the music section
- a mark wherever the page offers something it doesn't have yet (an
  element's data-needs="<key>", the key in its "missing"; only the chosen
  handheld's shows), on the systems it
  hides (data-system), and its own words for a data-line element ("lines",
  or {short} and {name} filled in)
- {{device_names}}, {{device_names_or}} and {{device_list}} in the page, the
  names joined ("A, B and C", "A, B or C", "A, B, C"): the handhelds a
  release carries, not the test ones
- its name on the download page's card image button (download/index.html's
  #device-names, which downloads.js reads), for any release that carries it,
  and how its image is written (#image-writers, image_writers: from ZyperOS
  Installer's own table, android/app/src/main/assets/installer-data.json),
  and the same {{device_names}} and {{device_names_or}} in that page

A title or description too long for every name names none of them: the
names become "Retro Handhelds" in a title and "your retro handheld" in a
description, so no "the" or "your" goes before a name token there.

Then the CSS that shows one handheld's lines at a time (:has(), and
html[data-device] for the page's script), its screen's shape (--screen) for
the frames its captures stand in, and the list the page's scripts read
(#device-data). Python's standard library only, as on Cloudflare Pages.
"""
import argparse
import hashlib
import html
import json
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# The page's tour and the 3D screen: the first handheld's capture names
TOUR = ["systems", "shelf-n64", "theme", "mp4", "menu"]
TITLE_MAX, DESCRIPTION_MAX = 65, 160


def esc(text):
    return html.escape(text, quote=True)


def fail(message):
    sys.exit("site_devices: " + message)


def joined(names, word="and"):
    if len(names) < 3:
        return f" {word} ".join(names)
    return ", ".join(names[:-1]) + f" {word} " + names[-1]


def version(out, rel):
    return rel + "?v=" + hashlib.sha256((out / rel).read_bytes()).hexdigest()[:12]


def load(path):
    devices = json.loads(path.read_text(encoding="utf-8"))["devices"]
    if not devices:
        fail("no handhelds in " + str(path))
    seen = set()
    for d in devices:
        for key in ("id", "name", "short", "size_mm", "model"):
            if key not in d:
                fail(f"{d.get('id', '?')}: no {key}")
        if not re.fullmatch(r"[a-z][a-z0-9]*", d["id"]) or d["id"] in seen:
            fail(f"{d['id']}: an id is lower-case letters and digits, once")
        seen.add(d["id"])
        for key in ("glb", "poster", "thumb", "music", "poster_px", "frame_mm", "label"):
            if key not in d["model"]:
                fail(f"{d['id']}: its model has no {key}")
        # Its card on the home page and its name under the hero's handheld:
        # a title (its name, unless the card names more), one line, and an
        # order (the list's own, unless it says)
        home = d.setdefault("home", {})
        home.setdefault("title", d["name"])
        home.setdefault("line", "")
        home.setdefault("order", 1000 + len(seen))
        d.setdefault("captures", "")
        d.setdefault("test", False)
        for key, empty in (("swap", {}), ("alts", {}), ("missing", {}), ("lines", {}),
                           ("hidden_systems", []), ("faq", [])):
            d.setdefault(key, empty)
        if d.get("page") and not (ROOT / "site/handhelds" / (d["page"] + ".html")).is_file():
            fail(f"{d['id']}: page {d['page']} has no site/handhelds/{d['page']}.html")
    return devices


def png_size(path):
    """A PNG's width and height, from its header"""
    head = path.read_bytes()[:24]
    if head[:8] != b"\x89PNG\r\n\x1a\n":
        fail(f"{path}: not a PNG")
    return int.from_bytes(head[16:20], "big"), int.from_bytes(head[20:24], "big")


def copy_assets(out, devices):
    for d in devices:
        for key in ("glb", "poster", "music"):
            rel = d["model"][key]
            src = ROOT / "design/handhelds" / rel
            if not src.is_file():
                fail(f"{d['id']}: no design/handhelds/{rel}")
            (out / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src, out / rel)
        d["shots"], d["dark"] = [], []
        sizes = set()
        if d["captures"]:
            src = ROOT / "res/readme" / d["captures"]
            if not src.is_dir():
                fail(f"{d['id']}: no res/readme/{d['captures']}/")
            for sub, names in (("", d["shots"]), ("dark/", d["dark"])):
                dest = out / "img" / d["captures"] / sub
                dest.mkdir(parents=True, exist_ok=True)
                for png in sorted((src / sub).glob("*.png")) if (src / sub).is_dir() else []:
                    shutil.copyfile(png, dest / png.name)
                    names.append(png.stem)
                    sizes.add(png_size(png))
        # Its screen, as its captures have it; the page's own are 4:3
        if len(sizes) > 1:
            fail(f"{d['id']}: its captures are not all one size: {sorted(sizes)}")
        d["screen"] = list(sizes.pop()) if sizes else [1024, 768]


def home_order(devices):
    """The handhelds in the order the home page shows them"""
    return sorted(devices, key=lambda d: d["home"]["order"])


def hero(out, devices):
    """The hero's handhelds: their posters in a fan, the middle one turned in
    3D by site/hero.js, its name under it, and the launcher's own legend (L1
    and R1 to switch, Pause). The page shows the first one in its order."""
    ordered = home_order(devices)
    fan = []
    for n, d in enumerate(ordered):
        m = d["model"]
        pw, ph = m["poster_px"]
        fan.append(
            f'<img class="fan-item" data-model="{d["id"]}" src="{version(out, m["poster"])}" width="{pw}" height="{ph}" style="--ratio:{pw}/{ph}"'
            + (' fetchpriority="high"' if n == 0 else ' loading="lazy" decoding="async"')
            + f' alt="{esc(m["label"])} running ZyperOS." draggable="false">')
    first = ordered[0]
    fw, fh = first["model"]["poster_px"]
    test = '<span class="hero-test">In testing</span>' if first["test"] else ""
    # ?device=<id> opens the page on it (site/landing.js keeps it there),
    # then #<id>, then the choice kept from the last visit; else the list's first
    ids = json.dumps([d["id"] for d in devices])
    restore = ("<script>try { var d = " + ids + ", h = document.documentElement, p = new URLSearchParams(location.search).get('device'), k = location.hash.slice(1); "
               "var s = localStorage.getItem('zyperos-device'), c = d.indexOf(p) >= 0 ? p : d.indexOf(k) >= 0 ? k : d.indexOf(s) >= 0 ? s : ''; "
               "h.dataset.device = c || d[0]; if (c) h.dataset.deviceChosen = ''; "
               "} catch (x) { document.documentElement.dataset.device = " + json.dumps(devices[0]["id"]) + "; }</script>")
    return (restore + '<div class="hero-flow" data-hero>'
            '<div class="hero-fan">' + "".join(fan)
            + f'<div class="fan-box" style="--ratio:{fw}/{fh}"><canvas tabindex="0" role="img" aria-label="The handheld in the middle, in 3D. Drag it, or use the left and right arrow keys, to turn it." hidden></canvas></div></div>'
            '<div class="hero-under">'
            f'<p class="hero-name"><b>{esc(first["home"]["title"])}</b><span>{esc(first["home"]["line"])}</span>{test}</p>'
            f'<p class="hero-count">1 / {len(ordered)}</p>'
            '<div class="legend" role="group" aria-label="The handhelds" hidden>'
            '<span class="legend-item"><button class="hero-prev" type="button" aria-label="The handheld before"><i class="kg" aria-hidden="true">L1</i></button>'
            '<button class="hero-next" type="button" aria-label="The next handheld"><i class="kg" aria-hidden="true">R1</i></button>'
            '<span class="legend-word" aria-hidden="true">Switch</span></span>'
            '<button class="legend-item hero-pause" type="button" aria-pressed="false"><i class="kg round" aria-hidden="true"></i><span class="legend-word">Pause</span></button>'
            '</div></div></div>')


def cards(out, devices):
    """Made for yours: a card for each handheld, its render (the hero's own
    poster, so nothing more to load), its title and one line, to its page"""
    parts = []
    for d in home_order(devices):
        m = d["model"]
        tw, th = round(m["poster_px"][0] / 4), round(m["poster_px"][1] / 4)
        href = f'/handhelds/{d["page"]}/' if d.get("page") else "/handhelds/"
        test = ' <span class="hh-test">In testing</span>' if d["test"] else ""
        parts.append(
            f'<li><a class="hh-card" href="{href}"><figure><img src="{version(out, m["poster"])}" width="{tw}" height="{th}" alt="" loading="lazy" decoding="async"></figure>'
            f'<div><strong>{esc(d["home"]["title"])}{test}</strong><span>{esc(d["home"]["line"])}</span></div><i aria-hidden="true">→</i></a></li>')
    return "".join(parts)


def player_two(out, devices):
    """Player 2's handheld: each one's poster and its canvas, the chosen one shown"""
    parts = []
    for d in devices:
        m = d["model"]
        pw, ph = m["poster_px"]
        parts.append(
            f'<span class="p2-device" data-for="{d["id"]}" data-model="{d["id"]}" style="--ratio:{pw}/{ph}">'
            f'<img class="p2-model-poster" src="{version(out, m["poster"])}" width="{pw}" height="{ph}" alt="{esc(m["label"])}." loading="lazy" decoding="async">'
            f'<canvas class="p2-model-canvas" data-p2-model-view width="640" height="800" role="img" '
            f'aria-label="{esc(d["name"])} running Star Trail. Its screen shows the same game as the phone." aria-hidden="true"></canvas></span>')
    return "".join(parts)


def music(out, devices):
    """The music section's handheld: each one's own, its Now Playing on its screen"""
    return "".join(
        f'<img class="music-device" data-for="{d["id"]}" src="{version(out, d["model"]["music"])}" width="{d["model"]["poster_px"][0]}" '
        f'height="{d["model"]["poster_px"][1]}" alt="The {esc(d["name"])} as a pocket music player, beside wired earbuds and a handwritten mix CD." loading="lazy">'
        for d in devices)


def element_end(page, start, tag):
    """The end of the element whose start tag begins at start: tags of the
    same name counted, as the page writes them (no self-closing ones)"""
    depth, pos = 0, start
    pattern = re.compile(rf"<(/?){tag}\b[^>]*>")
    for m in pattern.finditer(page, start):
        depth += -1 if m.group(1) else 1
        if depth == 0:
            return m.start(), m.end()
    fail(f"an unclosed <{tag}> at {start}")


def marks(page, devices):
    total = len(re.findall(r'<li data-system="', page))
    def mark(key):
        if key == "systems":
            # Its own: how many of the page's systems each handheld shows
            return "".join(f' <span class="not-yet" data-devices="{d["id"]}">{esc(d["short"])}: {total - len(d["hidden_systems"])} for now</span>'
                           for d in devices if d["hidden_systems"])
        # One mark a handheld, its name in it: the chosen one's shows (rules)
        return "".join(f' <span class="not-yet" data-devices="{d["id"]}">'
                       + esc(f'Not on the {d["short"]} yet' if d["missing"][key] is None else f'{d["short"]}: {d["missing"][key]}')
                       + "</span>" for d in devices if key in d["missing"])
    known = set()
    for m in reversed(list(re.finditer(r'<(\w+)\b[^>]*\bdata-needs="([\w-]+)"[^>]*>', page))):
        tag, key = m.group(1), m.group(2)
        known.add(key)
        close, _ = element_end(page, m.start(), tag)
        page = page[:close] + mark(key) + page[close:]
    for d in devices:
        for key in d["missing"]:
            if key not in known:
                fail(f"{d['id']}: missing names {key}, which no data-needs on the page has")
    return page


def systems(page, devices):
    total = len(re.findall(r'<li data-system="', page))
    def one(m):
        key, name = m.group(1), m.group(2)
        hiding = [d for d in devices if key in d["hidden_systems"]]
        if not hiding:
            return m.group(0)
        words = ", not on the " + joined([d["short"] for d in hiding], "or the") + " yet"
        return (f'<li data-system="{key}" class="later" data-devices="{" ".join(d["id"] for d in hiding)}">'
                f'{name}<span class="visually-hidden">{esc(words)}</span></li>')
    page = re.sub(r'<li data-system="(\w+)">(.*?)</li>', one, page)
    keys = set(re.findall(r'<li data-system="(\w+)"', page))
    for d in devices:
        for key in d["hidden_systems"]:
            if key not in keys:
                fail(f"{d['id']}: hides {key}, which no data-system on the page has")
    notes = "".join(f'<p class="small" data-for="{d["id"]}">On the {esc(d["short"])}, {total - len(d["hidden_systems"])} for now: {esc(d["hidden_note"])}</p>'
                    for d in devices if d["hidden_systems"])
    hiding = [d["short"] for d in devices if d["hidden_systems"]]
    legend = ('<span class="later-key" aria-hidden="true"></span>Not on the ' + esc(joined(hiding, "or the")) + " yet. ") if hiding else ""
    return page.replace("<!--devices:systems-->", notes).replace("<!--devices:systems-legend-->", legend)


def lines(page, devices):
    known = set()
    for m in reversed(list(re.finditer(r'<(\w+)\b([^>]*?)\s*data-line="([\w-]+)"([^>]*)>', page))):
        tag, key = m.group(1), m.group(3)
        known.add(key)
        close, end = element_end(page, m.start(), tag)
        inner = page[m.end():close]
        attrs = (m.group(2) + m.group(4)).strip()
        groups = {}
        for d in devices:
            text = d["lines"].get(key)
            text = esc(text) if text is not None else inner.replace("{short}", esc(d["short"])).replace("{name}", esc(d["name"]))
            groups.setdefault(text, []).append(d["id"])
        if len(groups) == 1:
            whole = f"<{tag}{' ' + attrs if attrs else ''}>{next(iter(groups))}</{tag}>"
        else:
            whole = f"<{tag}{' ' + attrs if attrs else ''}>" + "".join(
                f'<span data-for="{" ".join(ids)}">{text}</span>' for text, ids in groups.items()) + f"</{tag}>"
        page = page[:m.start()] + whole + page[end:]
    for d in devices:
        for key in d["lines"]:
            if key not in known:
                fail(f"{d['id']}: lines names {key}, which no data-line on the page has")
    return page


def rules(devices):
    css = []
    for d in devices:
        i = d["id"]
        chosen = (f'html[data-device="{i}"]',)
        css.append(", ".join(f'{c} [data-for]:not([data-for~="{i}"])' for c in chosen) + " { display: none !important; }")
        css.append(", ".join(f'{c} .not-yet[data-devices~="{i}"], {c} .later[data-devices~="{i}"]' for c in chosen)
                   + " { opacity: 1; border-color: color-mix(in srgb, currentColor 60%, transparent); }")
        css.append(", ".join(f'{c} .not-yet:not([data-devices~="{i}"])' for c in chosen) + " { display: none !important; }")
        if d["screen"] != [1024, 768]:
            css.append(", ".join(chosen) + f" {{ --screen: {d['screen'][0]} / {d['screen'][1]}; }}")
    return "<style>\n" + "\n".join(css) + "\n</style>"


def data(out, devices):
    rows = [{"id": d["id"], "name": d["name"], "short": d["short"], "test": d["test"], "captures": d["captures"],
             "shots": d["shots"], "dark": d["dark"], "screen": d["screen"], "swap": d["swap"], "alts": d["alts"],
             "glb": version(out, d["model"]["glb"]), "frame_mm": d["model"]["frame_mm"],
             "studio": d["model"].get("studio", {}),
             "poster": version(out, d["model"]["poster"]), "poster_px": d["model"]["poster_px"],
             "title": d["home"]["title"], "line": d["home"]["line"], "order": d["home"]["order"],
             "page": f'/handhelds/{d["page"]}/' if d.get("page") else ""} for d in devices]
    text = json.dumps({"tour": TOUR, "devices": rows}, separators=(",", ":")).replace("</", "<\\/")
    return f'<script type="application/json" id="device-data">{text}</script>'


def fill_names(page, names, where):
    """{{device_names}}, {{device_names_or}} and {{device_list}} in a page, then
    its title and description shortened when every name makes them too long"""
    for token, words in (("{{device_names}}", joined(names)), ("{{device_names_or}}", joined(names, "or")),
                         ("{{device_list}}", ", ".join(names))):
        page = page.replace(token, esc(words))
    title = re.search(r"<title>(.*?)</title>", page).group(1)
    if len(html.unescape(title)) > TITLE_MAX:
        short = title
        for words in (joined(names), joined(names, "or")):
            short = short.replace(esc(words), "Retro Handhelds")
        page = page.replace(f"<title>{title}</title>", f"<title>{short}</title>")
    description = re.search(r'<meta name="description" content="([^"]*)">', page).group(1)
    if len(html.unescape(description)) > DESCRIPTION_MAX:
        short = description
        for words in (joined(names), joined(names, "or")):
            short = short.replace(esc(words), "your retro handheld")
        page = page.replace(description, short)
    for tag, text in (("title", re.search(r"<title>(.*?)</title>", page).group(1)),
                      ("description", re.search(r'<meta name="description" content="([^"]*)">', page).group(1))):
        if re.search(r"\b(the|your) (your|Retro Handhelds)\b", text, re.I):
            fail(f"{where}: the short {tag} reads '{text}': no 'the' or 'your' before a name token")
    return page


def download_names(out, devices, names):
    """The download page's names for the card image buttons: every handheld's,
    by id, so a release's image for any of them is named as the site names it;
    and the released handhelds' names in its words"""
    path = out / "download/index.html"
    page = path.read_text(encoding="utf-8")
    token = "<!--devices:names-->"
    if page.count(token) != 1:
        fail(f"site/download/index.html needs one {token}")
    text = json.dumps({d["id"]: d["name"] for d in devices}, separators=(",", ":")).replace("</", "<\\/")
    page = fill_names(page.replace(token, f'<script type="application/json" id="device-names">{text}</script>'),
                      names, "site/download/index.html")
    if "{{device" in page:
        fail("site/download/index.html: a device placeholder left in the page")
    path.write_text(page, encoding="utf-8")


INSTALLER_DATA = Path(__file__).resolve().parent.parent / "android/app/src/main/assets/installer-data.json"


def image_writers(data):
    """How each card image is written, from ZyperOS Installer's own table
    (installer-data.json, which tools/installer-data.py writes from the
    desktop installer's): {image id: {"installer", "closed", "names"}}. An
    image needs the Installer when a handheld written with it (its own, or
    one it carries, such as the Brick Pro on the Brick's) has closed files, a
    board to pick or a panel to pick; "closed" when one has closed files;
    "names" those handhelds in the table's order"""
    panels = set(data.get("panels") or {})
    out = {}
    for h in data["handhelds"]:
        image = h.get("carried_by") or h["id"]
        w = out.setdefault(image, {"installer": False, "closed": False, "names": []})
        w["installer"] = w["installer"] or bool(h.get("closed")) or bool(h.get("boards")) or h["id"] in panels
        w["closed"] = w["closed"] or bool(h.get("closed"))
        w["names"].append(h["name"])
    return out


def download_writers(out, data):
    """The download page's facts for downloads.js: which images need the
    Installer and which to ask about before they download"""
    path = out / "download/index.html"
    page = path.read_text(encoding="utf-8")
    token = "<!--devices:writers-->"
    if page.count(token) != 1:
        fail(f"site/download/index.html needs one {token}")
    text = json.dumps(image_writers(data), separators=(",", ":"), ensure_ascii=False).replace("</", "<\\/")
    path.write_text(page.replace(token, f'<script type="application/json" id="image-writers">{text}</script>'),
                    encoding="utf-8")


def build(out, devices_file):
    devices = load(devices_file)
    copy_assets(out, devices)
    page_path = out / "index.html"
    page = page_path.read_text(encoding="utf-8")
    ids = set(re.findall(r'\bid="([^"]+)"', page))
    for d in devices:
        if d["id"] in ids:
            fail(f"{d['id']}: the page already has an element with that id")
    # The handhelds a release carries; every one, if none is released yet
    names = [d["name"] for d in devices if not d["test"]] or [d["name"] for d in devices]
    page = fill_names(page, names, "site/index.html")
    for place, part in (("hero", hero(out, devices)), ("cards", cards(out, devices)),
                        ("player-two", player_two(out, devices)), ("music", music(out, devices)),
                        ("data", rules(devices) + "\n" + data(out, devices))):
        token = f"<!--devices:{place}-->"
        if page.count(token) != 1:
            fail(f"site/index.html needs one {token}")
        page = page.replace(token, part)
    page = marks(page, devices)
    page = systems(page, devices)
    page = lines(page, devices)
    if "{{device" in page or "<!--devices:" in page:
        fail("a device placeholder left in the page")
    page_path.write_text(page, encoding="utf-8")
    download_names(out, devices, names)
    download_writers(out, json.loads(INSTALLER_DATA.read_text(encoding="utf-8")))
    print(f"devices: {', '.join(d['id'] for d in devices)}")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--devices", type=Path, default=ROOT / "site/devices.json")
    a = ap.parse_args()
    build(a.out, a.devices)
