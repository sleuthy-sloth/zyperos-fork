#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""plastron's scripts/ports-own-cxx.py over roots made here (make check-portlibs).

    python3 -I tools/portcxx-check.py FOLDER

Its release runs it over the built image: the graphics driver and OpenAL ask
for no libstdc++.so.6, which a port may bring in an old version, and the
OpenGL ES library offers glMapBufferOES and glUnmapBufferOES. Here each fault
is made once, in small 32- and 64-bit libraries that hold only what a
library asks for and offers, and must be found and named. No image is built.
"""
import os
import shutil
import struct
import subprocess
import sys

SCRIPT = "plastron/scripts/ports-own-cxx.py"
CXX = "libstdc++.so.6"
OES = ["glMapBufferOES", "glUnmapBufferOES"]
GL = ["glMapBufferRange", "glUnmapBuffer"]


def library(wide, needs, offers, wants=()):
    """The bytes of a shared library that asks for needs and offers offers"""
    names, at = b"\0", {}
    for n in [*needs, *offers, *wants]:
        at[n] = len(names)
        names += n.encode() + b"\0"
    if wide:
        def symbol(n, home): return struct.pack("<IBBHQQ", n, 0x12, 0, home, 0x1000 if home else 0, 0)
        word, head, row = "<qQ", 64, 64
    else:
        def symbol(n, home): return struct.pack("<IIIBBH", n, 0x1000 if home else 0, 0, 0x12, 0, home)
        word, head, row = "<iI", 52, 40
    symbols = symbol(0, 0) + b"".join(symbol(at[n], 1) for n in offers) + b"".join(symbol(at[n], 0) for n in wants)
    dynamic = b"".join(struct.pack(word, 1, at[n]) for n in needs) + struct.pack(word, 0, 0)
    body, table = b"", b"\0" * row
    for kind, data, link in ((3, names, 0), (11, symbols, 1), (6, dynamic, 1)):
        if wide:
            table += struct.pack("<IIQQQQIIQQ", 0, kind, 2, 0, head + len(body), len(data), link, 0, 8, 0)
        else:
            table += struct.pack("<IIIIIIIIII", 0, kind, 2, 0, head + len(body), len(data), link, 0, 4, 0)
        body += data
    ident = b"\x7fELF" + bytes([2 if wide else 1, 1, 1]) + b"\0" * 9
    fields = (3, 183 if wide else 40, 1, 0, 0, head + len(body), 0, head, 0, 0, row, 4, 0)
    return ident + struct.pack("<HHIQQQIHHHHHH" if wide else "<HHIIIIIHHHHHH", *fields) + body + table


def main():
    base = sys.argv[1]
    fails = 0
    shutil.rmtree(base, ignore_errors=True)

    def root(name, mesa=True, armhf=True, llvm=False, openal=True, vulkan=False, **change):
        """A root as the image has it, with change's files in place of its own
        (gallium64=None: not there) and its .config"""
        at = os.path.join(base, name)
        for folder, wide in (("usr/lib", True), ("usr/lib32", False)):
            if not wide and not armhf:
                continue
            bits = "64" if wide else "32"
            os.makedirs(os.path.join(at, folder))
            files = {}
            if mesa:
                files["libgallium-26.2.6.so", "gallium"] = library(wide, ["libdrm.so.2", "libc.so.6"], ["dri_loader_get_extensions"])
                files["libGLESv2.so.2", "gles"] = library(wide, ["libc.so.6"], GL + OES)
                if vulkan and wide:
                    files["libvulkan_panfrost.so", "vulkan"] = library(wide, ["libdrm.so.2"], ["vk_icdGetInstanceProcAddr"])
            if openal:
                # what it takes from the C library is C++'s by name, and not an offer
                files["libopenal.so.1", "openal"] = library(wide, ["libm.so.6"], ["alcOpenDevice"], ["__cxa_atexit"])
            for (so, short), data in files.items():
                data = change.pop(short + bits, data)
                if data is not None:
                    with open(os.path.join(at, folder, so), "wb") as f:
                        f.write(data)
        assert not change, change
        if armhf:
            os.makedirs(os.path.join(at, "lib"))
            open(os.path.join(at, "lib/ld-linux-armhf.so.3"), "w").close()
        with open(at + ".config", "w") as f:
            f.write("BR2_aarch64=y\n%s%s" % ("BR2_PACKAGE_MESA3D_PX2=y\n" if mesa else "# BR2_PACKAGE_MESA3D_PX2 is not set\n",
                                             "BR2_PACKAGE_MESA3D_PX2_LLVMPIPE=y\n" if llvm else ""))
        return at

    def run(at, config=None):
        r = subprocess.run([sys.executable, "-I", SCRIPT, at, config or at + ".config"],
                           capture_output=True, text=True)
        return r.returncode, r.stdout, r.stderr.splitlines()

    def say(good, what, got):
        nonlocal fails
        print("  %s %s" % ("ok  " if good else "FAIL", what if good else "%s: %s" % (what, got)))
        fails += not good

    def passes(what, at, *has):
        got = run(at)
        say(got[0] == 0 and all(h in got[1] for h in has), what + ": passes", got)

    def faults(what, at, *each):
        """It fails, with one line for each fault made and no other"""
        got = run(at)
        good = got[0] == 1 and len(got[2]) == len(each) and all(any(e in line for line in got[2]) for e in each)
        say(good, what + ": fails and names it", got)

    passes("all as built now, 64- and 32-bit", root("now"), "/usr/lib/libgallium-26.2.6.so",
           "/usr/lib32/libgallium-26.2.6.so", "/usr/lib/libopenal.so.1", "/usr/lib32/libGLESv2.so.2")
    passes("no 32-bit loader, not asked for the 32-bit ones", root("only64", armhf=False), "/usr/lib/libgallium")
    passes("no Mesa of plastron's (the A133 and A523 handhelds'), OpenAL alone", root("nomesa", mesa=False, armhf=False),
           "/usr/lib/libopenal.so.1")
    passes("with Mesa's Vulkan driver", root("vulkan", vulkan=True), "/usr/lib/libvulkan_panfrost.so")
    faults("the Vulkan driver asking for libstdc++.so.6",
           root("vulkan-old", vulkan=True, vulkan64=library(True, [CXX], ["vk_icdGetInstanceProcAddr"])),
           "/usr/lib/libvulkan_panfrost.so (Mesa's Vulkan driver) asks for libstdc++.so.6")
    passes("neither", root("neither", mesa=False, armhf=False, openal=False), "no Mesa")

    old = {}
    for bits, wide in (("64", True), ("32", False)):
        old["gallium" + bits] = library(wide, ["libdrm.so.2", CXX], ["dri_loader_get_extensions"])
        old["gles" + bits] = library(wide, ["libc.so.6"], GL)
        old["openal" + bits] = library(wide, [CXX], ["alcOpenDevice"])
    faults("1.1.2's image", root("v112", **old),
           *["%s/%s" % (d, w) for d in ("/usr/lib", "/usr/lib32") for w in (
               "libgallium-26.2.6.so (Mesa's driver) asks for libstdc++.so.6", "libopenal.so.1 (OpenAL) asks for libstdc++.so.6",
               "libGLESv2.so.2 does not offer glMapBufferOES", "libGLESv2.so.2 does not offer glUnmapBufferOES")])
    faults("the 32-bit driver alone asking for libstdc++.so.6", root("one32", gallium32=old["gallium32"]),
           "/usr/lib32/libgallium-26.2.6.so (Mesa's driver) asks for libstdc++.so.6")
    faults("glUnmapBufferOES alone missing", root("one-name", gles64=library(True, [], GL + OES[:1])),
           "/usr/lib/libGLESv2.so.2 does not offer glUnmapBufferOES")
    faults("a name asked for and not offered", root("wanted", gles32=library(False, [], GL + OES[1:], OES[:1])),
           "/usr/lib32/libGLESv2.so.2 does not offer glMapBufferOES")
    faults("OpenAL offering the C++ library it has inside", root("leak", openal64=library(
        True, ["libc.so.6"], ["alcOpenDevice", "_ZNSt6thread4joinEv", "__cxa_throw"])),
        "/usr/lib/libopenal.so.1 (OpenAL) offers the C++ library's own names (_ZNSt6thread4joinEv and 1 more)")
    faults("Mesa asked for and no driver", root("nodriver", gallium64=None), "/usr/lib has no libgallium")
    faults("no OpenGL ES library", root("nogles", gles64=None), "/usr/lib/libGLESv2.so.2: cannot read it")
    faults("a driver cut short", root("short", gallium64=library(True, ["libdrm.so.2"], ["x"])[:-70]),
           "/usr/lib/libgallium-26.2.6.so: cannot read it")

    llvm = library(True, ["libLLVM.so.21", CXX], ["dri_loader_get_extensions"])
    passes("QEMU's driver, with LLVM", root("qemu", llvm=True, armhf=False, gallium64=llvm), "/usr/lib/libgallium")
    faults("the same in an image without llvmpipe", root("llvm-not-asked", armhf=False, gallium64=llvm),
           "/usr/lib/libgallium-26.2.6.so (Mesa's driver) asks for libstdc++.so.6")
    got = run(os.path.join(base, "now"), os.path.join(base, "no.config"))
    say(got[0] == 2, "no .config: an error, not a pass", got)

    for script in ("release.sh", "release-qemu.sh"):
        with open("plastron/scripts/" + script, encoding="utf-8") as f:
            say('ports-own-cxx.py "$OUTPUT/target" "$OUTPUT/.config"' in f.read(), "scripts/%s runs it" % script, "it does not")
    shutil.rmtree(base)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
