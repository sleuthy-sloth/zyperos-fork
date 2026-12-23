#!/usr/bin/env python3
"""check-deskcalls: no call into the desk outside its build.

src/device/desk.c is the Mac's stand-in handheld (tools/desk), and only the
host build links it. A call to one of its functions from a shared file links
on the Mac and fails on every handheld, and nothing on the Mac says so: the
gate compiles the device files and links none. So every `desk_...(` in a
shared file has to sit inside `#ifdef ZYPEROS_DESK`, or in a file's part that
`#ifndef ZYPEROS_DESK` leaves through its `#else`.

The desk's functions are the ones its own headers declare (src/device/desk*.h).
A file's own function of such a name (src/link_screen.c's desk_cable, with
its stand-in for a handheld) is that file's, and no call into the desk."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OWN = re.compile(r'^(desk[a-z_]*|[a-z0-9]+_desk)\.[ch]$')      # the desk's own files
CALL = re.compile(r'\bdesk_[a-z0-9_]+\s*\(')
COND = re.compile(r'^\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b(.*)')


def desk_only(kind, rest):
    """Whether the branch this line opens is built for the desk alone:
    True, False (never for the desk), or None (says nothing about it)"""
    rest = re.sub(r'/\*.*?\*/|//.*', '', rest).strip()
    if kind == 'ifdef':
        return True if rest == 'ZYPEROS_DESK' else None
    if kind == 'ifndef':
        return False if rest == 'ZYPEROS_DESK' else None
    if kind in ('if', 'elif'):
        if re.fullmatch(r'defined\s*\(?\s*ZYPEROS_DESK\s*\)?', rest):
            return True
        if re.fullmatch(r'!\s*defined\s*\(?\s*ZYPEROS_DESK\s*\)?', rest):
            return False
        # ZYPEROS_DESK and something more: for the desk when every part is
        if 'ZYPEROS_DESK' in rest and '||' not in rest and '!' not in rest:
            return True
    return None


def strip(text):
    """The code alone: no comments, no strings"""
    text = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.S)
    text = re.sub(r'//[^\n]*', '', text)
    return re.sub(r'"(?:\\.|[^"\\\n])*"', '""', text)


def api():
    """What the desk's own headers declare"""
    names = set()
    for h in (ROOT / 'src/device').glob('*.h'):
        if OWN.match(h.name):
            names |= {m.rstrip('( ') for m in CALL.findall(strip(h.read_text(errors='replace')))}
    return names


def loose(path, names):
    out, stack = [], []
    code = strip(path.read_text(errors='replace'))
    # the file's own functions of a desk's name: defined at a line's start
    own = set(re.findall(r'^(?:static\s+)?[A-Za-z_][\w \t\*]*?\b(desk_[a-z0-9_]+)\s*\([^;{]*\)\s*(?:\{|$)', code, flags=re.M))
    for n, line in enumerate(code.split('\n'), 1):
        m = COND.match(line)
        if m:
            kind, rest = m.group(1), m.group(2)
            if kind in ('ifdef', 'ifndef', 'if'):
                stack.append(desk_only(kind, rest))
            elif kind == 'elif' and stack:
                stack[-1] = desk_only(kind, rest)
            elif kind == 'else' and stack:
                stack[-1] = {True: False, False: True}.get(stack[-1])
            elif kind == 'endif' and stack:
                stack.pop()
            continue
        if True in stack or not line[:1].isspace():
            continue
        for m in CALL.findall(line):
            name = m.rstrip('( ')
            if name in names and name not in own:
                out.append((n, name))
    return out


def main():
    files = sorted(p for d in ('src', 'src/ds', 'src/mp4d', 'src/device') for p in (ROOT / d).glob('*.[ch]')
                   if not OWN.match(p.name))
    names = api()
    if not names:
        print('FAIL no desk function found in src/device/desk*.h: this check reads their names there')
        return 1
    fails, calls = [], 0
    for p in files:
        code = strip(p.read_text(errors='replace'))
        calls += len([m for m in CALL.findall(code) if m.rstrip('( ') in names])
        for n, name in loose(p, names):
            fails.append(f'FAIL {p.relative_to(ROOT)}:{n}: {name} is called outside #ifdef ZYPEROS_DESK: '
                         'src/device/desk.c is in the host build alone, so no handheld links this')
    for f in fails:
        print(f)
    if fails:
        return 1
    print(f'ok: {len(names)} functions of the desk\'s, named {calls} times in {len(files)} shared files, '
          'every call inside the desk\'s build')
    return 0


if __name__ == '__main__':
    sys.exit(main())
