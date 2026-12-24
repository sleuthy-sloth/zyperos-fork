#!/usr/bin/env python3
"""check-wipe's second half: a clear the compiler is free to drop.

A memset to 0 of a function's own buffer that nothing reads again (only
free() may name it after) is there to clear a secret, and at -O2 it is a dead
store: the compiler drops it. It has to be wipe() (src/wipe.h). Read from the
source, so it holds for each new one too.

usage: wipe-check.py            the launcher's sources
       wipe-check.py --selftest what it finds and what it leaves alone
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FUNC = re.compile(r"^(?P<head>[A-Za-z_][^;{}#]*\([^;{}]*\)[^;{}]*)\n?\{\n(?P<body>.*?)^\}", re.M | re.S)
CLEAR = re.compile(r"\bmemset\(\s*(\w+)\s*,\s*0\s*,")   # a buffer; not &a_struct, set to a start
BLANK = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)


def bare(text):
    """The text with comments and strings blanked, every line where it was."""
    return BLANK.sub(lambda m: re.sub(r"[^\n]", " ", m.group()), text)


def own(name, head, body):
    """`name` is declared in the function, and not static there."""
    if re.search(rf"\b{name}\b", head[head.index("("):]):
        return False
    decl = re.search(rf"^[ \t]*((?:\w+[ \t]+)+)[^;(]*?\b{name}\b", body, re.M)
    return bool(decl) and "static" not in decl.group(1).split() and decl.group(1).split()[0] not in ("return", "else")


def read_again(name, rest):
    """Something reads `name` after the clear, before the function returns."""
    depth, last = 0, ";"
    for m in re.finditer(r"\w+|\S", rest):
        word = m.group()
        if word == "{":
            depth += 1
        elif word == "}":
            depth -= 1
        elif word == "return" and depth <= 0 and last in ";{}":
            tail = rest[m.end():]
            return bool(re.search(rf"\b{name}\b", tail[:tail.index(";")]))
        elif word == name and not re.search(r"\bfree\(\s*$", rest[:m.start()]):
            return True
        last = word
    return False


def dead_clears(text):
    text = bare(text)
    for f in FUNC.finditer(text):
        body = f["body"]
        for m in CLEAR.finditer(body):
            end = body.index(";", m.end())
            if own(m[1], f["head"], body) and not read_again(m[1], body[end + 1:]):
                yield text.count("\n", 0, f.start("body") + m.start()) + 1, m[1]


def selftest():
    cases = [
        ("last", "void f(void)\n{\n\tchar pw[8];\n\n\tuse(pw);\n\tmemset(pw, 0, sizeof pw);\n}\n", 1),
        ("then free", "void f(void)\n{\n\tchar *sh = get();\n\n\tif (sh) memset(sh, 0, 8);\n\tfree(sh);\n}\n", 1),
        ("then return", "int f(void)\n{\n\tchar pw[8] = \"\";\n\n\tif (a) { memset(pw, 0, 8); off(); return 0; }\n"
                        "\tuse(pw);\n\treturn 1;\n}\n", 1),
        ("a start", "void f(void)\n{\n\tstruct s a;\n\n\tmemset(&a, 0, sizeof a);\n\tif (x) return;\n\tuse(&a);\n}\n", 0),
        ("the caller's", "void f(struct s *out)\n{\n\tmemset(out, 0, sizeof *out);\n}\n", 0),
        ("a static's", "void f(void)\n{\n\tmemset(g_pw, 0, sizeof g_pw);\n}\n", 0),
        ("wiped", "void f(void)\n{\n\tchar pw[8];\n\n\tuse(pw);\n\twipe(pw, sizeof pw);\n}\n", 0),
    ]
    bad = [name for name, text, want in cases if len(list(dead_clears(text))) != want]
    for name in bad:
        print(f"wipe-check: selftest: {name}: not as it should be")
    return bool(bad)


def main():
    if sys.argv[1:] == ["--selftest"]:
        return selftest()
    fails = files = 0
    for top in ("src", "update"):
        for path in sorted((ROOT / top).rglob("*.c")):
            if "third_party" in path.parts:
                continue
            files += 1
            for line, name in dead_clears(path.read_text(encoding="utf-8")):
                fails += 1
                print(f"wipe-check: {path.relative_to(ROOT)}:{line}: memset clears {name}, which nothing reads "
                      "again: the compiler drops it; use wipe() (src/wipe.h)")
    if not fails:
        print(f"wipe-check: no clear the compiler would drop in {files} files")
    return bool(fails)


if __name__ == "__main__":
    sys.exit(main())
