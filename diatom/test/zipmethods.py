"""Zipped games by every method a zip tool offers, read by src/zip.c: stored,
Deflate and LZMA (7-Zip's method 14) give the ROM whole; bzip2 (12), which
the system has no library for, is refused - never the readme beside it, which
is the largest file this can read. Each zip as a No-Intro set comes: the ROM
and a small readme. Python's zipfile writes them (its LZMA is the APPNOTE's,
with the end marker), so nothing here is a file someone else made.

And a damaged one is refused, and said to be damaged: a byte turned anywhere
in the game (stored, where every size stays right, Deflate and LZMA), a zip
cut short, one that is no zip. Never the wrong bytes (#305: half of the
Deflate ones and every stored one were handed to the core). An empty zip and
a file that is gone are refused, and not called damaged.

    python3 test/zipmethods.py BUILD/zipload
"""
import os, random, subprocess, sys, tempfile, zipfile

tool = sys.argv[1]
rom = bytes(random.Random(7).randrange(256) for _ in range(40000)) + b"\0" * 25536
readme = b"A game, one ROM per archive.\n" * 4


def fnv(data):
    h = 2166136261
    for b in data:
        h = ((h ^ b) * 16777619) & 0xffffffff
    return "%08x" % h


fails = []
with tempfile.TemporaryDirectory(prefix="diatom-zip-") as tmp:
    zips = []
    for name, method in (("stored", zipfile.ZIP_STORED), ("deflate", zipfile.ZIP_DEFLATED),
                         ("lzma", zipfile.ZIP_LZMA), ("bzip2", zipfile.ZIP_BZIP2)):
        path = os.path.join(tmp, name + ".zip")
        with zipfile.ZipFile(path, "w") as z:
            z.writestr(zipfile.ZipInfo("readme.txt"), readme, compress_type=zipfile.ZIP_DEFLATED)
            z.writestr(zipfile.ZipInfo("Pocket Quest (World).gb"), rom, compress_type=method)
        zips.append(path)
    out = subprocess.run([tool] + zips, capture_output=True, text=True).stdout.splitlines()
    want = "Pocket Quest (World).gb %d %s" % (len(rom), fnv(rom))
    for got, (label, expect) in zip(out, (("stored", want), ("Deflate", want), ("LZMA", want),
                                          ("bzip2, refused, not its readme", "refused"))):
        ok = got == expect
        print(("  ok   " if ok else "  FAIL ") + label + ("" if ok else "\n         got  " + got))
        if not ok:
            fails.append(label)
    if len(out) != 4:
        fails.append("one line a zip")
        print("  FAIL one line a zip, got %d" % len(out))

    # ---- damaged ----
    def entry(path):
        """Where the ROM's compressed bytes are in the zip, and how many"""
        with zipfile.ZipFile(path) as z:
            i = z.getinfo("Pocket Quest (World).gb")
        with open(path, "rb") as f:
            f.seek(i.header_offset + 26)
            n = int.from_bytes(f.read(2), "little") + int.from_bytes(f.read(2), "little")
        return i.header_offset + 30 + n, i.compress_size

    def made(name, data):
        path = os.path.join(tmp, name)
        with open(path, "wb") as f:
            f.write(data)
        return path

    def answers(paths):
        return subprocess.run([tool] + paths, capture_output=True, text=True).stdout.splitlines()

    def check(label, got, expect):
        ok = got and all(g == expect for g in got)
        print(("  ok   " if ok else "  FAIL ") + label + ("" if ok else "\n         got  %s" % sorted(set(got))))
        if not ok:
            fails.append(label)

    # A game with something in it all through: the one above is nearly all
    # zeros, 83 bytes deflated, where a turned bit often changes nothing
    dice = random.Random(305)
    full = bytes(dice.choice(b"ZyperOS plays it") for _ in range(65536))
    whole_want = "Pocket Quest (World).gb %d %s" % (len(full), fnv(full))
    full_zips = []
    for name, method in (("stored", zipfile.ZIP_STORED), ("deflate", zipfile.ZIP_DEFLATED), ("lzma", zipfile.ZIP_LZMA)):
        path = os.path.join(tmp, "full-" + name + ".zip")
        with zipfile.ZipFile(path, "w") as z:
            z.writestr(zipfile.ZipInfo("Pocket Quest (World).gb"), full, compress_type=method)
        full_zips.append(path)
    check("a full game, stored, Deflate and LZMA", answers(full_zips), whole_want)
    for path, label in zip(full_zips, ("stored", "Deflate", "LZMA")):
        whole = open(path, "rb").read()
        at, size = entry(path)
        turned = []
        for k in range(60):
            data = bytearray(whole)
            data[at + dice.randrange(size)] ^= 1 << dice.randrange(8)
            turned.append(made("%s-%d.zip" % (label, k), data))
        got = answers(turned)
        # A bit that changes nothing in the game is no damage: LZMA's end
        # and Deflate's last bits have a few
        check("%s: 60 with one bit turned, never the wrong bytes" % label,
              [g for g in got if g != whole_want] or ["damaged"], "damaged")
        check("%s: and nearly every one is refused" % label, [str(got.count("damaged") >= 55)], "True")
        check("%s: cut short" % label, answers([made("cut-" + label + ".zip", whole[:at + size // 2])]), "damaged")
    check("a file that is no zip", answers([made("none.zip", bytes(4000))]), "damaged")
    empty = os.path.join(tmp, "empty.zip")
    with zipfile.ZipFile(empty, "w"):
        pass
    check("an empty zip: refused, not damaged", answers([empty]), "refused")
    check("a file that is gone: refused, not damaged", answers([os.path.join(tmp, "gone.zip")]), "refused")

if fails:
    print("\n%d zip check(s) failed" % len(fails))
    sys.exit(1)
print("\nok: stored, Deflate and LZMA read; bzip2 refused, not its readme; a damaged zip refused and said")
