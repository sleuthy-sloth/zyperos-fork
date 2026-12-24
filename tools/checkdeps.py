#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""What each check reads, from make's own database, and the checks a change
touches.

    python3 tools/checkdeps.py touched [BASE]    the checks the files changed
                                                 since BASE (origin/main) touch
    python3 tools/checkdeps.py inputs CHECK...   what each reads, a line each

A check reads its prerequisites, and theirs for what it builds under
build-native/ (make -pnq lists them whole: src/ files, headers, tools); the
files of the repository its recipes name (tools/, plastron/, diatom/, mk/,
config/, res/, design/, src/, the paths as written); its own mk/checks file;
the host launcher's sources when it builds or runs build-native/zyperos (make
native: src/, res/, design/, config/systems.cfg, mk/native.mk), its tools'
too; and Diatom's when it makes diatom/. A changed file a check reads, or one
under a folder it reads, touches it.

make preflight runs, beside every quick check, the checks the change
touches, however long they take: a pull request is ready for a train once
the checks the train will run for what it changed have passed, and the
quick ones (tools/check-run.py --preflight --touched).
"""
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
DECL_DIR = ROOT / 'mk' / 'checks'
# A path of the repository as a recipe writes it
PATH = re.compile(r'(?<![\w/.-])((?:tools|plastron|diatom|mk|config|res|design|src|docs|installer|site|simulator|android)'
                  r'/[\w.@+-]+(?:/[\w.@+-]+)*/?)')
# What the host launcher (make native) and Diatom's own build read
NATIVE = ('src/', 'res/', 'design/', 'config/systems.cfg', 'mk/native.mk')
# A tool that runs the host launcher, however it names it
RUNS_NATIVE = re.compile(r'build-native/zyperos\b|["\']build-native["\']\s*[/,)]\s*["\']zyperos["\']|'
                         r'["\']build-native/zyperos["\']')
DIATOM = ('diatom/',)


def rules():
    """make's database: each target's prerequisites and recipe lines"""
    env = {k: v for k, v in os.environ.items() if k not in ('MAKEFLAGS', 'MFLAGS', 'MAKELEVEL')}
    r = subprocess.run(['make', '-pnq', '--no-print-directory', 'no-such-target-here'], cwd=ROOT, env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    got, cur = {}, None
    for line in r.stdout.splitlines():
        if line.startswith('\t'):
            if cur is not None:
                got[cur][1].append(line[1:])
            continue
        m = re.match(r'^([^\s#:=%][^\s:=]*):(?![:=])\s*(.*)$', line)
        if m:
            cur = m.group(1)
            got.setdefault(cur, ([], []))[0].extend(m.group(2).split('|')[0].split())
        elif not line.startswith('#'):
            cur = None
    return got


# A path built from its parts in a tool (ROOT / "src" / "flacdec.c",
# os.path.join(ROOT, "tools", "x.py"))
SPLIT = re.compile(r'["\'](src|tools|res|design|config|diatom|plastron|mk)["\']\s*[/,]\s*["\']([\w.@+-]+)["\']')


def inputs(check, db, targets=None):
    """What check reads: paths of the repository, a folder ending in /;
    the make targets it goes through added to targets"""
    got, seen, todo = {f'mk/checks/{check}.mk'}, set(), [check]
    while todo:
        t = todo.pop()
        if t in seen or t not in db:
            continue
        seen.add(t)
        pre, recipe = db[t]
        text = '\n'.join(recipe)
        for p in pre:
            if p == 'native' or p == 'build-native/zyperos':
                got.update(NATIVE)
            elif p.startswith('build-native/'):
                todo.append(p)
            elif (ROOT / p).exists():
                got.add(p)
            elif p in db:
                todo.append(p)
        got.update(PATH.findall(text))
        if re.search(r'build-native/zyperos\b|\bnative\b', text):
            got.update(NATIVE)
        if re.search(r'-C diatom\b|diatom/build', text):
            got.update(DIATOM)
    if targets is not None:
        targets.update(seen)
    # A tool of its own: what it runs or loads (the launcher, Diatom's
    # build, the files it names, written whole or built from their parts)
    for f in [g for g in got if g.startswith('tools/') and (ROOT / g).is_file()]:
        try:
            text = (ROOT / f).read_text(errors='replace')
        except OSError:
            continue
        if RUNS_NATIVE.search(text) or re.search(r'BINARY\s*=.*zyperos', text):
            got.update(NATIVE)
        if re.search(r'diatom/build|["\']diatom["\']\s*/\s*["\']build', text):
            got.update(DIATOM)
        got.update(q for q in PATH.findall(text) + ['%s/%s' % m for m in SPLIT.findall(text)]
                   if (ROOT / q.rstrip('/')).exists())
    return got


def reads(paths, path):
    return any(path == p or (p.endswith('/') and path.startswith(p)) or path.startswith(p.rstrip('/') + '/')
               for p in paths)


def changed(base):
    """The files changed since base's common commit with HEAD, and the ones
    not committed yet (new ones too)"""
    def git(*a):
        r = subprocess.run(['git', *a], cwd=ROOT, capture_output=True, text=True)
        return r.stdout.split('\n') if r.returncode == 0 else None
    mb = git('merge-base', 'HEAD', base)
    if not mb or not mb[0]:
        return None
    files = set()
    for out in (git('diff', '--name-only', mb[0]), git('ls-files', '--others', '--exclude-standard')):
        files.update(f for f in out or [] if f)
    return sorted(files)


def makefile_targets(base):
    """The Makefile's rules a change since base touched: the rule each
    changed line of the Makefile is in (the last rule line above it)"""
    r = subprocess.run(['git', 'merge-base', 'HEAD', base], cwd=ROOT, capture_output=True, text=True)
    if r.returncode:
        return set()
    d = subprocess.run(['git', 'diff', '-U0', r.stdout.strip(), '--', 'Makefile'], cwd=ROOT,
                       capture_output=True, text=True).stdout
    lines = (ROOT / 'Makefile').read_text(errors='replace').splitlines()
    rule_at, cur = [], None
    for line in lines:
        m = re.match(r'^([\w./$()%-]+(?:\s+[\w./$()%-]+)*)\s*:(?![=])', line)
        if m and not line.startswith('\t'):
            cur = m.group(1).split()
        rule_at.append(cur or [])
    got = set()
    for m in re.finditer(r'^@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@', d, re.M):
        start, n = int(m.group(1)), int(m.group(2) or 1)
        for i in range(max(1, start), start + max(n, 1)):
            if 0 < i <= len(rule_at):
                got.update(rule_at[i - 1])
    return got


def touched(checks, files, db=None, targets_changed=()):
    """The checks that read a file of files, or go through a make rule
    in targets_changed"""
    db = db if db is not None else rules()
    out = []
    for c in checks:
        t = set()
        got = inputs(c, db, t)
        if any(reads(got, f) for f in files) or t & set(targets_changed):
            out.append(c)
    return out


def all_checks():
    return sorted(f.stem for f in DECL_DIR.glob('*.mk')
                  if re.search(r'^CHECKS\s*\+=\s*%s\s*$' % re.escape(f.stem), f.read_text(), re.M))


def main(argv):
    what = argv[1] if len(argv) > 1 else ''
    if what == 'touched':
        base = argv[2] if len(argv) > 2 else 'origin/main'
        files = changed(base)
        if files is None:
            print(f'checkdeps: no common commit with {base}', file=sys.stderr)
            return 2
        print('\n'.join(touched(all_checks(), files, targets_changed=makefile_targets(base))))
        return 0
    if what == 'inputs':
        db = rules()
        for c in argv[2:]:
            print(c + ': ' + ' '.join(sorted(inputs(c, db))))
        return 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
