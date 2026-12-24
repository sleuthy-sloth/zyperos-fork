#!/usr/bin/env python3
"""zyperos.com's share pictures (og:image, 1200 x 630), in every language.

    python3 tools/i18n-shots.py --device pixel2 --keep SHOTS/pixel2 systems nowplaying-cassette
    ... the same for each handheld of site/devices.json
    python3 tools/site-og.py --shots SHOTS [--lang pt-BR] [NAME ...]

Writes site/og/<language>/<NAME>.jpg: home, the one every page wears, and one
for each handheld's page (site/handhelds/<NAME>.html), with its name and that
handheld, and one for each post with a share: line (site/blog/<NAME>.html: the
shots its Brick, its Pixel 2 and its R36S show). tools/site-og.html lays it out.
Its words are the site's own: the headline from site/i18n/<code>.json, and the
line under it from site/i18n/pages/<code>.json (LINE in mk/blog.py).

Needs Google Chrome (CHROME= names another) and ImageMagick's magick. Run it
again when a poster, the home or one of those words changes, and commit what
it writes: Cloudflare Pages' build has neither tool. make check-blog fails
when a page's picture is missing in a language."""
import argparse, json, os, subprocess, sys, tempfile, urllib.parse
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "mk"))
import blog  # noqa: E402
import site_i18n  # noqa: E402

CHROME = os.environ.get("CHROME", "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
HEADLINE = "Pick up.<br>Play on."
DEVICES = {d["id"]: d for d in json.loads((ROOT / "site/devices.json").read_text(encoding="utf-8"))["devices"]}


def said(folder, code, text):
    if code == "en":
        return text
    words = json.loads((ROOT / "site/i18n" / folder / (code + ".json")).read_text(encoding="utf-8"))
    return words[text]


def device(id, shots, code, shot, x, y, w):
    m = DEVICES[id]["model"]
    screen = shots / id / code / (shot + ".png")
    if not screen.is_file():
        sys.exit("site-og: no %s (tools/i18n-shots.py --device %s --keep %s %s)" % (screen, id, shots / id, shot))
    (a, b, _, d) = m["screen_px"]
    return {"poster": m["poster"], "poster_px": m["poster_px"], "screen_px": m["screen_px"], "screen": screen.as_uri(),
            "wide": (b[0] - a[0]) / (d[1] - a[1]) > 1.5, "x": x, "y": y, "w": w}


def pictures(shots, code):
    """name -> what tools/site-og.html draws"""
    base = {"lang": code, "headline": said("", code, HEADLINE), "line": said("pages", code, blog.LINE)[len("ZyperOS. "):]}
    show = lambda id, shot, x, y, w: device(id, shots, code, shot, x, y, w)
    yield "home", dict(base, edge=584, devices=[show("smartpros", "systems", 600, 14, 580),
                                                show("rg35xxsp", "nowplaying-cassette", 590, 196, 310),
                                                show("r36s", "systems", 742, 262, 290),
                                                show("pixel2", "nowplaying-cassette", 890, 300, 300)])
    posts = blog.load_posts()
    for post in posts:
        if post.get("share"):
            brick, pixel2, r36s = post["share"].split()
            yield post["slug"], dict(base, label=post["crumb"], headline=said("pages", code, post["share_headline"]), edge=584,
                                     devices=[show("brick", brick, 600, 26, 290), show("pixel2", pixel2, 900, 26, 280),
                                              show("r36s", r36s, 752, 306, 290)])
    for page in blog.load_handhelds(posts):
        # A handheld with no model of its own wears the R36S's poster, as on its page
        id = page.get("device") if page.get("device") in DEVICES else "r36s"
        pw, ph = DEVICES[id]["model"]["poster_px"]
        w = min(570, round(540 * pw / ph))
        x = 1180 - w if pw > ph else 890 - w // 2
        yield page["slug"], dict(base, label=page["name"], edge=min(x - 20, 660),
                                 devices=[show(id, "systems", x, 315 - round(w * ph / pw / 2), w)])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--shots", type=Path, required=True, help="tools/i18n-shots.py's frames: SHOTS/<handheld>/<code>/<shot>.png")
    ap.add_argument("--lang", action="append", help="only this language (its code)")
    ap.add_argument("name", nargs="*", help="only these pictures")
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        for lang in site_i18n.LANGS:
            if a.lang and lang["code"] not in a.lang:
                continue
            for name, what in pictures(a.shots.resolve(), lang["code"]):
                if a.name and name not in a.name:
                    continue
                png, out = Path(tmp) / "og.png", ROOT / "site" / blog.og_file(name, lang["dir"])[1:]
                png.unlink(missing_ok=True)
                url = (ROOT / "tools/site-og.html").as_uri() + "#" + urllib.parse.quote(json.dumps(what))
                subprocess.run([CHROME, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--allow-file-access-from-files",
                                "--force-device-scale-factor=1", "--virtual-time-budget=8000", "--user-data-dir=" + tmp + "/profile",
                                "--window-size=1200,630", "--screenshot=" + str(png), url],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
                if not png.is_file():
                    sys.exit("site-og: Chrome drew nothing for %s in %s" % (name, lang["code"]))
                out.parent.mkdir(parents=True, exist_ok=True)
                subprocess.run(["magick", str(png), "-strip", "-sampling-factor", "4:4:4", "-interlace", "JPEG", "-quality", "86", str(out)], check=True)
                print("site-og:", out.relative_to(ROOT))


if __name__ == "__main__":
    main()
