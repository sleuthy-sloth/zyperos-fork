#!/usr/bin/env python3
"""The names GitHub shows for a release's files.

    python3 tools/release-labels.py VERSION < NAMES     each file's label, a tab between
    python3 tools/release-labels.py VERSION --apply TAG [--repo OWNER/NAME]
                                                     label the release's files (gh api)
    python3 tools/release-labels.py VERSION --which-file   the table over the notes

GitHub shows an asset's label in place of its file name; the name stays, and
every ZyperOS Installer, the site's download page and the Board's card count
find the files by it. Each ZyperOS Installer says it is where to start. Each
card image (ZyperOS-v<version>-<id>.img.xz) says the handhelds it is for and,
when one of them needs ZyperOS Installer (closed files, a board or a panel to
pick: mk/site_devices.py's image_writers, from the Installer's own table,
android/app/src/main/assets/installer-data.json), that it is written only
through ZyperOS Installer; the GKD Pixel 2's, that any disk image writer
writes it. The rest (lists, packs, sources, sums) keep their names.
tools/release.sh labels a release's card images on its draft, and the
release workflow its Installers once it adds them.
"""
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "mk"))
import site_devices  # noqa: E402

INSTALLERS = {"Windows.exe": "Windows", "macOS.zip": "macOS", "amd64.deb": "Debian and Ubuntu",
              "x86_64.rpm": "Fedora", "Android.apk": "Android phones"}


def labels(version, names, data):
    """{file name: label} for the release's files that get one"""
    writers = site_devices.image_writers(data)
    out = {}
    for name in names:
        for end, system in INSTALLERS.items():
            if name == f"ZyperOS-Installer-{version}-{end}":
                out[name] = f"ZyperOS Installer for {system} (start here)"
        prefix = f"ZyperOS-v{version}-"
        if name.startswith(prefix) and name.endswith(".img.xz"):
            image = name[len(prefix):-len(".img.xz")]
            if image not in writers:
                continue
            w = writers[image]
            who = " and ".join(w["names"])
            out[name] = (f"{who} card image: only through ZyperOS Installer" if w["installer"]
                         else f"{who} card image (any disk image writer)")
    return out


def which_file(version, data):
    """The table at the top of the release's page (tools/release.sh puts it
    over the notes): which file to download, for a computer, a phone, and the
    handhelds any disk image writer writes"""
    plain = [(i, w) for i, w in site_devices.image_writers(data).items() if not w["installer"]]
    who = " or a ".join(n for _, w in plain for n in w["names"])
    files = " or ".join(f"`ZyperOS-v{version}-{i}.img.xz`" for i, _ in plain)
    rows = [f"| A computer | **ZyperOS Installer**: `ZyperOS-Installer-{version}-Windows.exe`, "
            f"`-macOS.zip`, `-amd64.deb` or `-x86_64.rpm` |",
            f"| An Android phone and a USB card reader | `ZyperOS-Installer-{version}-Android.apk` |"]
    if plain:
        rows.append(f"| A {who} and your own disk image writer | {files} |")
    return ("## Which file?\n\n| You have | Download |\n|---|---|\n" + "\n".join(rows) + "\n\n"
            "Every other `.img.xz` is for ZyperOS Installer, which adds what the handheld needs as it writes "
            "the card: the TrimUI handhelds' graphics files, the R36S's board lines, a screen panel. Written by "
            "another tool, a TrimUI card does not start.\n")


def gh(*args):
    return subprocess.run(["gh", *args], check=True, capture_output=True, text=True).stdout


def apply(version, tag, repo, data):
    """Label the files of the release tagged tag, a draft too (listed, as
    GitHub's releases/tags/<tag> leaves drafts out)"""
    releases = json.loads(gh("api", "--paginate", "--slurp", f"repos/{repo}/releases?per_page=100"))
    found = [r for page in releases for r in page if r.get("tag_name") == tag]
    if not found:
        sys.exit(f"release-labels: no release {tag} in {repo}")
    assets = found[0]["assets"]
    want = labels(version, [a["name"] for a in assets], data)
    for a in assets:
        label = want.get(a["name"])
        if label and a.get("label") != label:
            gh("api", "-X", "PATCH", f"repos/{repo}/releases/assets/{a['id']}", "-f", f"label={label}")
            print(f"{a['name']}: {label}")


def main():
    data = json.loads((ROOT / "android/app/src/main/assets/installer-data.json").read_text(encoding="utf-8"))
    if len(sys.argv) == 3 and sys.argv[2] == "--which-file":
        print(which_file(sys.argv[1], data), end="")
        return 0
    if len(sys.argv) >= 4 and sys.argv[2] == "--apply":
        repo = sys.argv[5] if len(sys.argv) >= 6 and sys.argv[4] == "--repo" else "tarikbc/ZyperOS"
        apply(sys.argv[1], sys.argv[3], repo, data)
        return 0
    if len(sys.argv) != 2:
        print(__doc__.split("\n\n")[1], file=sys.stderr)
        return 2
    for name, label in labels(sys.argv[1], sys.stdin.read().split(), data).items():
        print(f"{name}\t{label}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
