#!/usr/bin/env python3
"""make check-fix-page: zyperos.com/fix/, the page a card that did not start
leads to (the TrimUI handhelds' missing-files screen has a QR code to it in
the boot screen's language, and ZyperOS Installer's last page names it).

The site built as Cloudflare Pages builds it (mk/site.sh): the page at /fix/
and at /<dir>/fix/ in each of ZyperOS's languages (site/i18n/languages.json),
every one of its texts translated (mk/site_i18n.py's check), in the sitemap,
and linked from each TrimUI handheld's page and the R36S's. Python's standard
library only.
"""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
fails = 0


def check(ok, what):
    global fails
    print(("  ok   " if ok else "  FAIL ") + what)
    fails += not ok


langs = json.loads((ROOT / "site/i18n/languages.json").read_text(encoding="utf-8"))["languages"]
with tempfile.TemporaryDirectory() as tmp:
    out = Path(tmp) / "site"
    built = subprocess.run(["sh", str(ROOT / "mk/site.sh"), str(out)], capture_output=True, text=True)
    check(built.returncode == 0, "the site builds" + ("" if built.returncode == 0 else ": " + built.stderr[-300:]))
    for L in langs:
        page = out / (L["dir"] + "/fix/index.html" if L["dir"] else "fix/index.html")
        check(page.is_file(), f"/{L['dir'] + '/' if L['dir'] else ''}fix/ is built")
    english = (out / "fix/index.html").read_text(encoding="utf-8") if (out / "fix/index.html").is_file() else ""
    check('href="/download/"' in english and 'href="/board/211"' in english,
          "the page leads to the download page and to the Smart Pro S's Board item")
    check("Taking longer than usual" in english,
          "the page names what a Smart Pro S on 1.1.2 shows with such a card (the boot animation, then Taking longer than usual)")
    tables = {L["code"]: json.loads((ROOT / f"site/i18n/fix/{L['code']}.json").read_text(encoding="utf-8"))
              for L in langs if L["dir"]}
    step2 = [k for k in tables[next(iter(tables))] if "<strong>Update card</strong>" in k]
    check(len(step2) == 1 and all("<strong>Update card</strong>" in t[step2[0]] for t in tables.values()),
          "Update card as ZyperOS Installer prints it, in every language (its desktop window is in English)")
    fresh = [k for k in tables[next(iter(tables))] if "<strong>Erase and install</strong>" in k]
    check(len(fresh) == 1 and "erases the whole card" in fresh[0] and fresh[0] in english
          and all("<strong>Erase and install</strong>" in t[fresh[0]] for t in tables.values()),
          "what to do when the card can't be updated, Erase and install as printed, and that it erases the card, in every language")
    i18n = subprocess.run([sys.executable, str(ROOT / "mk/site_i18n.py"), "--out", str(out), "--check"],
                          capture_output=True, text=True)
    lines = [x for x in (i18n.stdout + i18n.stderr).splitlines() if "/fix" in x]
    check(not lines, "every text of the page in every language" + ("" if not lines else ": " + " | ".join(lines)[:400]))
    sitemap = (out / "sitemap.xml").read_text(encoding="utf-8") if (out / "sitemap.xml").is_file() else ""
    check(all(f"https://zyperos.com/{L['dir'] + '/' if L['dir'] else ''}fix/" in sitemap for L in langs),
          "every language's page in the sitemap")
    for slug in ("trimui-brick", "trimui-brick-pro", "trimui-smart-pro", "trimui-smart-pro-s", "r36s"):
        src = (ROOT / f"site/handhelds/{slug}.html").read_text(encoding="utf-8")
        check('href="/fix/"' in src, f"{slug}'s page links /fix/")

print("check-fix-page: " + ("%d failed" % fails if fails else "all passed"))
sys.exit(1 if fails else 0)
