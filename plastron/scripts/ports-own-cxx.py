#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Whether the image's own graphics driver and OpenAL load beside the C++
library a port brings, and its OpenGL ES library offers what ports link:

    python3 ports-own-cxx.py TARGET_DIR CONFIG

TARGET_DIR: a built root (Buildroot's target/). CONFIG: its .config.
scripts/release.sh and scripts/release-qemu.sh run it before the image is
packed; ZyperOS's make check-portlibs runs it over roots of its own making.

A port that brings an old libstdc++.so.6 puts its folder first in the
library path, so everything in its process gets that one. Mesa's driver
(libgallium) asked it for GLIBCXX_3.4.29, the loader refused the driver,
and the port had no OpenGL at all: Dead Space, Modern Combat 3, Real
Racing 3 and Trial Xtreme 3 stopped at their start on 1.1.2. So neither the
driver nor OpenAL may ask for a libstdc++.so.6: each has the C++ library
linked in (package/mesa3d-px2, external.mk's OpenAL lines). And neither may
offer a C++ name of its own, or the port would get ours for its own code.
Mesa's Vulkan driver, where an image has it, is held to the same.
Mesa with LLVM (llvmpipe, QEMU's image) is the exception: LLVM's library
speaks C++ with it, so both must use one libstdc++.so.6.

glMapBufferOES, glUnmapBufferOES and glGetBufferPointervOES
(GL_OES_mapbuffer) are in OpenGL ES 2's library by name on the systems the
ports were made on. Asphalt 7 links the first two so ("UNRESOLVED import" on
1.1.2, exit 2), and Need for Speed: Most Wanted all three ("3 relocations are
unresolved"). The patches in package/mesa3d-px2 and
board/zyperos/patches/libglvnd add them.

Each is read from the file itself (its dynamic section and symbols), in
/usr/lib, and in /usr/lib32 where the root has the 32-bit ARM loader.
Exits 1 and says each fault; 2 if it cannot look.
"""
import glob
import os
import struct
import sys

CXX = "libstdc++.so.6"
GLES = ("glGetBufferPointervOES", "glMapBufferOES", "glUnmapBufferOES")
SHT_DYNAMIC, SHT_DYNSYM, DT_NEEDED = 6, 11, 1


def read(path):
    """(libraries it asks for, names it offers) of a shared library"""
    with open(path, "rb") as f:
        b = f.read()
    if b[:4] != b"\x7fELF" or b[5] != 1:
        raise ValueError("not a little-endian ELF file")
    wide = b[4] == 2
    if wide:
        at, = struct.unpack_from("<Q", b, 40)
        size, count = struct.unpack_from("<HH", b, 58)
    else:
        at, = struct.unpack_from("<I", b, 32)
        size, count = struct.unpack_from("<HH", b, 46)
    sections = []
    for i in range(count):
        o = at + i * size
        if wide:
            kind, = struct.unpack_from("<I", b, o + 4)
            off, length, link = struct.unpack_from("<QQI", b, o + 24)
        else:
            kind, = struct.unpack_from("<I", b, o + 4)
            off, length, link = struct.unpack_from("<III", b, o + 16)
        sections.append((kind, off, length, link))

    def text(table, n):
        o = sections[table][1] + n
        return b[o:b.index(b"\0", o)].decode("ascii", "replace")

    needs, offers, dynamic = [], [], False
    for kind, off, length, link in sections:
        if kind == SHT_DYNAMIC:
            dynamic = True
            step = "<qQ" if wide else "<iI"
            for o in range(off, off + length, struct.calcsize(step)):
                tag, value = struct.unpack_from(step, b, o)
                if tag == 0:
                    break
                if tag == DT_NEEDED:
                    needs.append(text(link, value))
        elif kind == SHT_DYNSYM:
            for o in range(off, off + length, 24 if wide else 16):
                name, = struct.unpack_from("<I", b, o)
                home, = struct.unpack_from("<H", b, o + (6 if wide else 14))
                if home and name:
                    offers.append(text(link, name))
    if not dynamic:
        raise ValueError("no dynamic section")
    return needs, offers


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: ports-own-cxx.py TARGET_DIR CONFIG")
    target, config = sys.argv[1:]
    try:
        with open(config, encoding="utf-8") as f:
            on = {line.split("=")[0] for line in f if line.rstrip("\n").endswith("=y")}
    except OSError as e:
        print("ports-own-cxx: %s" % e, file=sys.stderr)
        return 2
    if not os.path.isdir(os.path.join(target, "usr/lib")):
        print("ports-own-cxx: no %s/usr/lib" % target, file=sys.stderr)
        return 2
    mesa = "BR2_PACKAGE_MESA3D_PX2" in on
    faults, looked = [], []

    def look(rel):
        try:
            return read(os.path.join(target, rel))
        except (OSError, ValueError, IndexError, struct.error) as e:
            faults.append("/%s: cannot read it: %s" % (rel, e))
            return None

    def own(rel, name, llvm):
        got = look(rel)
        if not got:
            return
        needs, offers = got
        if CXX in needs and not (llvm and any(n.startswith("libLLVM") for n in needs)):
            faults.append("/%s (%s) asks for %s: a port that brings an old one cannot load it" % (rel, name, CXX))
        cxx = [n for n in offers if n.startswith(("_ZS", "_ZNS", "_ZNKS", "__cxa_", "__gxx_"))]
        if cxx:
            faults.append("/%s (%s) offers the C++ library's own names (%s and %d more): a port would get them" %
                          (rel, name, cxx[0], len(cxx) - 1))
        looked.append("/" + rel)

    folders = ["usr/lib"]
    if os.path.lexists(os.path.join(target, "lib/ld-linux-armhf.so.3")):
        folders.append("usr/lib32")
    for folder in folders:
        if mesa:
            drivers = sorted(glob.glob(os.path.join(glob.escape(target), folder, "libgallium-*.so")))
            if not drivers:
                faults.append("/%s has no libgallium: where is Mesa's driver now?" % folder)
            for d in drivers:
                own("%s/%s" % (folder, os.path.basename(d)), "Mesa's driver",
                    "BR2_PACKAGE_MESA3D_PX2_LLVMPIPE" in on)
            for d in sorted(glob.glob(os.path.join(glob.escape(target), folder, "libvulkan_*.so"))):
                own("%s/%s" % (folder, os.path.basename(d)), "Mesa's Vulkan driver", False)
            rel = folder + "/libGLESv2.so.2"
            got = look(rel)
            if got:
                looked.append("/" + rel)
                for name in GLES:
                    if name not in got[1]:
                        faults.append("/%s does not offer %s: a port that links it stops at its start" % (rel, name))
        if os.path.lexists(os.path.join(target, folder, "libopenal.so.1")):
            own(folder + "/libopenal.so.1", "OpenAL", False)
    for fault in faults:
        print("ports-own-cxx: " + fault, file=sys.stderr)
    if faults:
        return 1
    if looked:
        print("ports-own-cxx: load beside any port's C++ library, and OpenGL ES offers what ports link: "
              + ", ".join(looked))
    else:
        print("ports-own-cxx: no Mesa of plastron's and no OpenAL in this image")
    return 0


if __name__ == "__main__":
    sys.exit(main())
