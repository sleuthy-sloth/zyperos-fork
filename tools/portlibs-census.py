#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Which libraries PortMaster's ports load that an image does not have.

    python3 tools/portlibs-census.py LIBS [CACHE]

LIBS: a built root folder (plastron's target/), or a file with the names in
its /lib and /usr/lib, one a line. CACHE: a folder kept between runs
(build-native/portlibs-census), so a second run reads only new files.

By hand, before a library is added to plastron's
board/zyperos/ports-libs.txt: a tester's log names the first library one
port stops at, this names every one for every port. It needs the network and
is no part of make check. Nothing is run and no port is downloaded whole:
the file names come from a clone of PortMaster-New with no files in it, and
of each file that may be a program or a library only the parts that say what
it loads are read (the ELF header, PT_DYNAMIC and its strings).

Each arm64 program is followed through the libraries its port carries, as
the loader does; a library neither the port nor LIBS has is counted once a
port. A program with a RUNPATH elsewhere, a library loaded by name
(dlopen), a runtime's own (Mono, Java, Westonpack) and a port outside that
repository are not seen: a list of ports at risk, and each one's log has the
last word.
"""
import collections
import concurrent.futures
import json
import os
import re
import struct
import subprocess
import sys
import urllib.error
import urllib.parse
import urllib.request

REPO = "https://github.com/PortsMaster/PortMaster-New"
RAW = "https://raw.githubusercontent.com/PortsMaster/PortMaster-New/%s/"
# Other systems' files, and Android's, which the so-loader ports carry
OTHER = re.compile(r"x86|armhf|arm32|i386|armeabi|\.armv7|android|arm64-v8a", re.I)
NAMED = re.compile(r"\.so(\.|$)|aarch64|arm64", re.I)


def candidates(clone):
    """{blob: [(port, path)]} of the files that may be programs or libraries"""
    out = collections.defaultdict(list)
    tree = subprocess.run(["git", "-C", clone, "ls-tree", "-r", "-z", "HEAD", "ports"],
                          check=True, capture_output=True).stdout.decode("utf-8", "replace")
    for entry in tree.split("\0"):
        if not entry:
            continue
        meta, path = entry.split("\t", 1)
        mode, _, blob = meta.split()
        base = path.rsplit("/", 1)[-1]
        if mode == "120000" or path.count("/") < 2 or OTHER.search(path):
            continue
        if NAMED.search(base) or "." not in base or ("/bin/" in path and mode == "100755"):
            out[blob].append((path.split("/")[1], path))
    return out


def part(url, start, end):
    req = urllib.request.Request(url, headers={"Range": "bytes=%d-%d" % (start, end - 1)})
    try:
        with urllib.request.urlopen(req, timeout=60) as f:
            return f.read(end - start)
    except urllib.error.HTTPError as e:
        if e.code == 416:       # an empty file
            return b""
        raise


def loads(url):
    """{"needed": [...], "soname": str or None, "program": bool} of an arm64 ELF, or {}"""
    head = part(url, 0, 4096)
    if head[:6] != b"\x7fELF\x02\x01" or len(head) < 64 or struct.unpack_from("<H", head, 18)[0] != 183:
        return {}
    phoff, = struct.unpack_from("<Q", head, 32)
    size, count = struct.unpack_from("<HH", head, 54)
    if phoff + size * count > len(head):
        head = part(url, 0, phoff + size * count)
    segments, dynamic, program = [], None, False
    for i in range(count):
        kind, _, offset, vaddr, _, filesz = struct.unpack_from("<IIQQQQ", head, phoff + i * size)
        if kind == 1:
            segments.append((vaddr, offset, filesz))
        elif kind == 2:
            dynamic = (offset, filesz)
        elif kind == 3:
            program = True
    if not dynamic:
        return {"needed": [], "soname": None, "program": program}
    tags = collections.defaultdict(list)
    data = part(url, dynamic[0], sum(dynamic))
    for i in range(0, len(data) - 15, 16):
        tag, value = struct.unpack_from("<qQ", data, i)
        if tag == 0:
            break
        tags[tag].append(value)
    at = next((tags[5][0] - v + o for v, o, n in segments if v <= tags[5][0] < v + n), None)
    if at is None:
        return {}
    strings = part(url, at, at + tags[10][0])

    def name(offset):
        return strings[offset:strings.index(b"\0", offset)].decode("utf-8", "replace")
    return {"needed": [name(v) for v in tags[1]], "soname": name(tags[14][0]) if tags[14] else None,
            "program": program}


def image(libs):
    if not os.path.isdir(libs):
        with open(libs) as f:
            return set(f.read().split())
    return {n for d in ("lib", "usr/lib") if os.path.isdir(os.path.join(libs, d))
            for n in os.listdir(os.path.join(libs, d)) if ".so" in n}


def missing(files, have):
    """What a port's programs load, through what it carries, and nobody has"""
    carried, out = {}, set()
    for path, elf in files:
        carried[path.rsplit("/", 1)[-1]] = elf
        if elf["soname"]:
            carried.setdefault(elf["soname"], elf)
    for path, elf in files:
        if not elf["program"] or ".so" in path.rsplit("/", 1)[-1]:
            continue
        seen, todo = set(), list(elf["needed"])
        while todo:
            lib = todo.pop()
            if lib in seen:
                continue
            seen.add(lib)
            if lib in carried:
                todo += carried[lib]["needed"]
            elif lib not in have:
                out.add(lib)
    return out


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    have = image(sys.argv[1])
    if not have:
        sys.exit("portlibs-census: no library in " + sys.argv[1])
    cache = sys.argv[2] if len(sys.argv) == 3 else "build-native/portlibs-census"
    clone, known = os.path.join(cache, "PortMaster-New"), os.path.join(cache, "elf.json")
    os.makedirs(cache, exist_ok=True)
    if os.path.isdir(clone):
        subprocess.run(["git", "-C", clone, "fetch", "-q", "--depth", "1", "origin", "HEAD"], check=True)
        subprocess.run(["git", "-C", clone, "update-ref", "--no-deref", "HEAD", "FETCH_HEAD"], check=True)
    else:
        subprocess.run(["git", "clone", "-q", "--depth", "1", "--filter=blob:none", "--no-checkout",
                        REPO, clone], check=True)
    head = subprocess.run(["git", "-C", clone, "rev-parse", "HEAD"], check=True, capture_output=True,
                          text=True).stdout.strip()
    elfs = {}
    if os.path.exists(known):
        with open(known) as f:
            elfs = json.load(f)
    files = candidates(clone)
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(16) as pool:
        jobs = {pool.submit(loads, RAW % head + urllib.parse.quote(places[0][1])): blob
                for blob, places in files.items() if blob not in elfs}
        for job in concurrent.futures.as_completed(jobs):
            try:
                elfs[jobs[job]] = job.result()
            except (OSError, struct.error, ValueError, IndexError) as e:
                failed += 1
                print("portlibs-census: %s: %s" % (files[jobs[job]][0][1], e), file=sys.stderr)
    with open(known, "w") as f:
        json.dump(elfs, f)
    ports = collections.defaultdict(list)
    for blob, places in files.items():
        if elfs.get(blob):
            for port, path in places:
                ports[port].append((path, elfs[blob]))
    lacks = collections.defaultdict(set)
    for port, found in ports.items():
        for lib in missing(found, have):
            lacks[lib].add(port)
    for lib, who in sorted(lacks.items(), key=lambda x: (-len(x[1]), x[0])):
        names = sorted(who)
        print("%-28s %3d  %s" % (lib, len(names), " ".join(names[:8]) + (" ..." if len(names) > 8 else "")))
    print("%d of %d ports with an arm64 program of their own lack a library (%d files could not be read)"
          % (len(set().union(*lacks.values())), sum(any(e["program"] for _, e in f) for f in ports.values()),
             failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
