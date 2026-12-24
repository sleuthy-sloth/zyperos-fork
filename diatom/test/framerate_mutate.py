"""Each number of Frame Rate's rule (src/framerate.h) taken out in turn: test/framerate_test.c must fail
without it, or the number is not checked. Compiles the rule and its test a dozen times, in a folder of its own.

    python3 test/framerate_mutate.py [cc]
"""
import os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CC = (sys.argv[1] if len(sys.argv) > 1 else os.environ.get("CC", "cc")).split()
H, C = open(f"{ROOT}/src/framerate.h").read(), open(f"{ROOT}/src/framerate.c").read()

def define(name, to):
    out, n = re.subn(rf"(#define {name}\s+)\S+", rf"\g<1>{to}", H, count=1)
    assert n, name
    return out, C

def code(old, new):
    assert C.count(old) == 1, old
    return H, C.replace(old, new)

MUTANTS = {
    "as it is": (H, C),
    "the minute of room before a climb": define("FR_UP_S", "5.0"),
    "the most climbs, two": define("FR_CLIMBS", "99"),
    "the 35 a second a game may show itself": define("FR_OWN_FPS", "0.0"),
    "a failed climb ends climbing": define("FR_FAIL_S", "0.0"),
    "8 bad seconds, not 2": define("FR_BAD", "2"),
    "5 slow seconds, not 2": define("FR_SLOW", "2"),
    "a share of pictures left out": define("FR_BAD_SHARE", "0.05"),
    "the margin of the room": define("FR_ROOM", "1.0"),
    "light pictures prove nothing": define("FR_LIGHT", "0.0"),
    "the seconds after a state": define("FR_SETTLE_S", "0.0"),
    "a turn slept in": define("FR_STALL_US", "1e12"),
    "the GPU's part of a picture": code(" || gpu > room", ""),
    "no climb with the GPU not known": code("gpu_us < 0 || ", ""),
    "a 30 of the game's own": code("if (!f->own_wait && !f->limited) return false;", ""),
}
tmp = tempfile.mkdtemp(prefix="diatom-framerate-")
wrong = []
try:
    for name, (h, c) in MUTANTS.items():
        for f, text in (("framerate.h", h), ("framerate.c", c)):
            with open(f"{tmp}/{f}", "w") as o: o.write(text)
        subprocess.run(CC + ["-std=gnu11", "-O1", f"-I{tmp}", "-o", f"{tmp}/t",
                             f"{ROOT}/test/framerate_test.c", f"{tmp}/framerate.c", "-lm"], check=True)
        r = subprocess.run([f"{tmp}/t"], capture_output=True, text=True)
        ok = (r.returncode == 0) == (name == "as it is")
        print(("  ok   " if ok else "  FAIL ") + (name if name == "as it is" else f"without {name}: the test fails"))
        if not ok: wrong.append(name)
finally:
    shutil.rmtree(tmp, ignore_errors=True)
if wrong: sys.exit(f"{len(wrong)} not checked: {', '.join(wrong)}")
print("ok: every number of Frame Rate's rule is checked")
