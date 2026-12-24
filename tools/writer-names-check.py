#!/usr/bin/env python3
"""make check-writer-names: other disk image writers are named only where the
answer is No.

ZyperOS points people to ZyperOS Installer. balenaEtcher, Raspberry Pi Imager
and Rufus may appear in a TrimUI handheld page's question whose answer starts
"No" or "Not on its own" (site/handhelds/trimui-*.html, and that question in
its translations), so a search for a writer's name finds the No; in the
comparison posts, which quote other projects' own docs (site/blog/zyperos-vs-*
and their translations); and in the notes of releases already out
(docs/releases/v*.md). Anywhere else in the tracked text, a line naming one
fails, with its file and line. Python's standard library only.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NAMES = re.compile(r"balenaEtcher|Raspberry Pi Imager|\bRufus\b")
ALLOWED = [re.compile(p) for p in (r"^site/blog/zyperos-vs-[^/]+\.html$", r"^site/i18n/blog/zyperos-vs-[^/]+/",
                                   r"^docs/releases/v[^/]+\.md$", r"^tools/writer-names-check\.py$")]
QUESTION = re.compile(r"^<h3>Can I write [^<]*\?</h3>$")
ANSWER_NO = re.compile(r"^<p>(No\b|Not on its own)")

files = subprocess.run(["git", "ls-files"], cwd=ROOT, capture_output=True, text=True, check=True).stdout.split("\n")
bad = []
for rel in filter(None, files):
    if any(p.search(rel) for p in ALLOWED):
        continue
    path = ROOT / rel
    try:
        text = path.read_text(encoding="utf-8")
    except (UnicodeDecodeError, IsADirectoryError, FileNotFoundError):
        continue
    if not NAMES.search(text):
        continue
    lines = text.split("\n")
    trimui_page = re.match(r"^site/handhelds/trimui-[^/]+\.html$", rel)
    trimui_table = re.match(r"^site/i18n/handhelds/trimui-[^/]+/[^/]+\.json$", rel)
    for n, line in enumerate(lines):
        if not NAMES.search(line):
            continue
        if trimui_page and QUESTION.match(line.strip()) and n + 1 < len(lines) and ANSWER_NO.match(lines[n + 1].strip()):
            continue
        if trimui_table and re.match(r'^\s*"Can I write [^"]*\?":', line):
            continue
        bad.append(f"{rel}:{n + 1}: {line.strip()[:120]}")

for b in bad:
    print("  FAIL " + b)
print("check-writer-names: " + (f"{len(bad)} lines name another disk image writer" if bad else
                                 "other disk image writers named only where the answer is No"))
sys.exit(1 if bad else 0)
