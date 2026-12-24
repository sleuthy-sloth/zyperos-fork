#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The fuzz targets' first inputs, written to OUT/TARGET/ (make check-fuzz).

    tools/fuzz/seeds.py OUT

Made here rather than kept as files, so each says what it is. An input that
found a bug goes in with the ones like it, named for what it broke.
"""
import io
import os
import shutil
import sys
import warnings
import zipfile

SHA = "0123456789abcdef" * 4
SIGN = "sign 0123456789abcdef " + "A" * 86 + "==\n"


def rajson():
    return {
        "patch": b'{"Success": true, "PatchData": {"ID": 1446, "Title": "Contra \\u00e9\\ud83d\\ude00", '
                 b'"Achievements": [{"ID": 1, "MemAddr": "0xH0010=1_\\"a\\"", "Points": "5"}, {"ID": -2}]}}',
        "hashes": b'{"MD5List": {"0123abcd": 12, "ffff": 3}}',
        "escapes": b'["\\n\\t\\/\\\\", "\\ud800x", "\\udc00", "\\u12", "\\uzzzz", null, false, 1e9]',
        "cut": b'{"a": [1, {"b": "c\\',
        "number at the end": b"12345",
        "number in a string cut": b'"77',
        "long number": b"[99999999999999999999999999, -99999999999999999999999999]",
        "edge numbers": b'[9223372036854775807, 9223372036854775808, -9223372036854775808, -9223372036854775809, " +7", -]',
        "deep": b"[" * 64 + b"]" * 64,
    }


def manifest():
    head = "zyperos-update 2\nkind system\ndevice pixel2\nversion 1.2.0-rc.1\nmin-system 1.0.0\n"
    pack = f"pack ZyperOS.zpk 1000 {SHA}\n"
    files = f"file {SHA} 20 0 10 g zyperos.elf\nfile {SHA} 5 10 5 r res/a b.png\n"
    closed = f"closed {SHA} 64 {SHA[:16]}-libmali.so https://example.com/libmali.so\n"
    whole = head + pack + "dir Roms/NES\nlater word\n" + files + closed + "end 2\n" + SIGN
    out = {
        "system": whole,
        "folder": f"zyperos-update 1\ndevice brick\nversion 1.1.0\n{pack}{files}end 2\n{SIGN}",
        "twice": whole.replace("res/a b.png", "zyperos.elf"),
        "outside the pack": whole.replace(" 20 0 10 g", " 20 18446744073709551615 10 g"),
        "up": whole.replace("res/a b.png", "../a"),
        "cut": whole[: len(whole) // 2] + "\n",
        "versions": "1.1.1-rc.10\n1.1.1-rc.9\n",
        "versions words": "1.0.0-beta.2\n1.0.0-beta\n",
        "versions plain": "0.10.0\n0.9.2\n",
    }
    return {k: v.encode() for k, v in out.items()}


def xfer():
    return {n: n.encode() for n in (
        "roms/NES/Contra%20(USA).zip", "roms//NES/./a", "roms/%2e%2e/%2e%2e/etc/passwd", "states/NES/a.cfg",
        "card2/roms/gba/a.gba", "card2/roms", "music/..", "/etc/passwd", "bios/%", "bios/%2", "saves/a%00b",
        "books/" + "a" * 254, "books/" + "a" * 255, "videos/" + "ab/" * 330, "nowhere/a", "")}


def zips():
    def one(*entries, comment=b""):
        b = io.BytesIO()
        with warnings.catch_warnings(), zipfile.ZipFile(b, "w") as z:
            warnings.simplefilter("ignore")
            for name, data, method in entries:
                z.writestr(zipfile.ZipInfo(name), data, compress_type=method)
            z.comment = comment
        return b.getvalue()

    rom = bytes(range(256)) * 4
    stored = one(("a.nes", rom, zipfile.ZIP_STORED))
    cd = stored.rindex(b"PK\x01\x02")

    def patch(at, value):
        return stored[:cd + at] + value.to_bytes(4, "little") + stored[cd + at + 4:]

    return {
        "stored": stored,
        "deflate": one(("readme.txt", b"hi", zipfile.ZIP_DEFLATED), ("a.gba", rom, zipfile.ZIP_DEFLATED)),
        "lzma": one(("a.sfc", rom, zipfile.ZIP_LZMA)),
        "bzip2": one(("a.sfc", rom, zipfile.ZIP_BZIP2)),
        "folder": one(("Roms/", b"", zipfile.ZIP_STORED), ("Roms/a.gb", rom, zipfile.ZIP_STORED), comment=b"c" * 40),
        "nothing in it": one(),
        "stored says more than it holds": patch(24, 0x00100000),
        "4 GB": patch(24, 0xFFFFFFFF),
        "header past the end": patch(42, 0x7FFFFFFF),
        "short": b"PK\x05\x06",
        "empty": b"",
    }


def httpd():
    get = b"GET /api/list?path=roms%2FNES&x=1 HTTP/1.1\r\nHost: zyperos.local\r\nCookie: pin=1234\r\n\r\n"
    put = b"PUT /api/upload?x=a HTTP/1.1\r\nContent-Length: 10\r\nHost: a\r\n\r\n0123456789"
    big = b"PUT /a HTTP/1.1\r\nContent-Length: 9223372036854775807\r\n\r\nabc"
    ws = b"GET /ws HTTP/1.1\r\nConnection: Upgrade\r\nUpgrade: websocket\r\n\r\n"
    wire = {
        "get": get,
        "two in a packet": get + get,
        "put": put,
        "put then get": put + get,
        "close": b"GET / HTTP/1.1\r\nConnection: close\r\n\r\n" + get,
        "upgrade": ws,
        "longest body": big,
        "minus": b"PUT /a HTTP/1.1\r\nContent-Length: -1\r\n\r\n",
        "chunked": b"PUT /a HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n0\r\n\r\n",
        "no headers": b"GET / HTTP/1.1\r\n\r\n",
        "NUL": b"GET /\0 HTTP/1.1\r\n\r\n",
        "headers too long": b"GET / HTTP/1.1\r\nA: " + b"a" * 8300 + b"\r\n\r\n",
        "body too long for memory": b"PUT / HTTP/1.1\r\nContent-Length: 5000\r\n\r\n" + b"a" * 5000,
        "path too long": b"GET /" + b"a" * 600 + b" HTTP/1.1\r\n\r\n",
    }
    # The handler's six answers, each in whole packets and byte by byte
    return {f"{n} {mode}{' bytes' if step else ''}": bytes([mode, step]) + w
            for n, w in wire.items() for mode in range(6) for step in ((0,) if len(w) > 1000 else (0, 1))}


def main():
    out = sys.argv[1]
    for target, seeds in (("rajson", rajson()), ("manifest", manifest()), ("xfer", xfer()),
                          ("zip", zips()), ("httpd", httpd())):
        d = os.path.join(out, target)
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d)
        for i, data in enumerate(seeds.values()):
            with open(os.path.join(d, f"{i:03}"), "wb") as f:
                f.write(data)


if __name__ == "__main__":
    main()
