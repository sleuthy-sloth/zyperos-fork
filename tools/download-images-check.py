#!/usr/bin/env python3
"""make check-download-images: the download page's card images, grouped by
how each is written (mk/site_devices.py, image_writers, from ZyperOS
Installer's own table, android/app/src/main/assets/installer-data.json).

- An image needs ZyperOS Installer when any handheld written with it (its
  own, or one it carries: the Brick Pro on the Brick's) has closed files, a
  board to pick or a panel to pick; the GKD Pixel 2's alone needs none. A
  made-up handheld with closed files joins the Installer's group and is asked
  about; one the table does not know goes to the Installer's group too.
- The page as written, before any script: the Installer's images in their
  group, each with closed files wearing "Needs ZyperOS Installer", the Pixel
  2's in the other group with SHA256SUMS, the question's dialog with its two
  ways, and the token the build fills.
- The build's step: the token becomes the facts downloads.js reads.
Python's standard library only.
"""
import copy
import html.parser
import json
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "mk"))
import site_devices  # noqa: E402

fails = 0


def check(ok, what):
    global fails
    print(("  ok   " if ok else "  FAIL ") + what)
    fails += not ok


data = json.loads((ROOT / "android/app/src/main/assets/installer-data.json").read_text(encoding="utf-8"))
w = site_devices.image_writers(data)
check(w["pixel2"] == {"installer": False, "closed": False, "names": ["GKD Pixel 2"]}, "the GKD Pixel 2's image: any writer")
check(w["brick"]["installer"] and w["brick"]["closed"] and w["brick"]["names"] == ["TrimUI Brick", "TrimUI Brick Pro"],
      "the Brick's image: the Installer, closed files, and the Brick Pro it carries")
check(all(w[i]["installer"] and w[i]["closed"] for i in ("smartpro", "smartpros")), "the Smart Pro's and the Smart Pro S's: closed files")
check(all(w[i]["installer"] and not w[i]["closed"] for i in ("r36s", "g350", "rg35xxsp")),
      "the R36S's (boards), the G350's and the RG35XX SP's (panels): the Installer, no closed files")
check("brickpro" not in w and "rgb20s" not in w, "a handheld on another's image has no image of its own")
fake = copy.deepcopy(data)
fake["handhelds"].append({"id": "newone", "name": "New One", "closed": True, "boards": False, "carried_by": ""})
check(site_devices.image_writers(fake)["newone"] == {"installer": True, "closed": True, "names": ["New One"]},
      "a made-up handheld with closed files: the Installer's group, asked about")


class Links(html.parser.HTMLParser):
    """The card image links, the group each is in, and whether it wears the chip"""
    def __init__(self):
        super().__init__()
        self.group, self.link, self.links, self.dialog, self.ways = None, None, {}, False, set()

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if "data-image-group" in a:
            self.group = a["data-image-group"]
        if tag == "a" and a.get("data-download", "").startswith(("image-", "checksums")):
            self.link = a["data-download"]
            self.links[self.link] = {"group": self.group, "chip": False}
        if self.link and "image-chip" in a.get("class", ""):
            self.links[self.link]["chip"] = True
        if tag == "dialog" and a.get("id") == "image-ask":
            self.dialog = True
        for k in ("data-ask-get", "data-ask-image"):
            if k in a:
                self.ways.add(k)

    def handle_endtag(self, tag):
        if tag == "a":
            self.link = None
        if tag == "div" and self.group and self.link is None:
            pass


page = (ROOT / "site/download/index.html").read_text(encoding="utf-8")
p = Links()
p.feed(page)
images = {k[len("image-"):]: v for k, v in p.links.items() if k.startswith("image-")}
check(bool(images), "the page has card image links")
for i, v in sorted(images.items()):
    want = "installer" if w.get(i, {"installer": True})["installer"] else "any"
    check(v["group"] == want, f"{i}: in the {want} group (it is in {v['group']})")
    check(v["chip"] == w.get(i, {"closed": False})["closed"], f"{i}: the chip only with closed files")
check(p.links.get("checksums", {}).get("group") == "any", "SHA256SUMS beside the Pixel 2's image")
check(p.dialog and p.ways == {"data-ask-get", "data-ask-image"}, "the question's dialog, with Get ZyperOS Installer and Download the image")
check(page.count("<!--devices:writers-->") == 1, "one token for the build to fill")

with tempfile.TemporaryDirectory() as tmp:
    (Path(tmp) / "download").mkdir()
    (Path(tmp) / "download/index.html").write_text(page, encoding="utf-8")
    site_devices.download_writers(Path(tmp), data)
    built = (Path(tmp) / "download/index.html").read_text(encoding="utf-8")
    start = built.find('<script type="application/json" id="image-writers">')
    ok = start >= 0 and "<!--devices:writers-->" not in built
    if ok:
        body = built[start:].split(">", 1)[1].split("</script>", 1)[0]
        ok = json.loads(body) == w
    check(ok, "the build writes the facts downloads.js reads")

print("check-download-images: " + ("%d failed" % fails if fails else "all passed"))
sys.exit(1 if fails else 0)
