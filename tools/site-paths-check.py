#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-site-paths: mk/site-paths.txt names every path the website's build
reads.

The site is built twice: from this tree, and from a copy that holds only the
paths of mk/site-paths.txt. The two results must be the same, file for file.
A program of the build that reads a path the list lacks fails in the copy, or
writes something else there, and the check says which.

Cloudflare Pages builds the site only for a change to one of its build watch
paths, and that setting is kept equal to the list by hand (the list's own
comment says where). This check holds the half that the repository can see.
"""
import filecmp
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIST = ROOT / 'mk/site-paths.txt'


def listed():
    """The list's paths: the watch paths, and after them the ones that are
    read and not watched (a line that starts with "unwatched")"""
    lines = [l.strip() for l in LIST.read_text(encoding='utf-8').splitlines()]
    return [l.removeprefix('unwatched').strip() for l in lines if l and not l.startswith('#')]


def files_of(path):
    """The files a line names, a * standing for anything as in a build
    watch path: the ones git knows or would add (so no build output and
    nothing git ignores)"""
    out = subprocess.run(['git', '-C', str(ROOT), 'ls-files', '-co', '--exclude-standard', '-z', '--', path],
                         capture_output=True, check=True).stdout
    return [f for f in out.decode().split('\0') if f and (ROOT / f).is_file()]


def build(script, out, env=None):
    return subprocess.run(['sh', str(script), str(out)], capture_output=True, text=True, env=env)


def differences(a, b, rel=''):
    cmp = filecmp.dircmp(a / rel, b / rel)
    found = [f'{rel}{n}: only in the whole tree\'s build' for n in cmp.left_only]
    found += [f'{rel}{n}: only in the build from the listed paths' for n in cmp.right_only]
    _, differ, errors = filecmp.cmpfiles(a / rel, b / rel, cmp.common_files, shallow=False)
    found += [f'{rel}{n}: not the same in the two builds' for n in differ + errors]
    for d in cmp.common_dirs:
        found += differences(a, b, f'{rel}{d}/')
    return found


def main():
    problems = []
    paths = listed()
    for p in paths:
        if not files_of(p):
            problems.append(f'mk/site-paths.txt: {p} names no file; take the line out if the build no longer reads it')
        if p.rstrip('*').rstrip('/') in ('docs', '', 'mk', 'design', 'res'):
            problems.append(f'mk/site-paths.txt: {p} is a whole folder that most changes touch; name what the build reads in it')
    if len(set(paths)) != len(paths):
        problems.append('mk/site-paths.txt: a path is there twice')
    if problems:
        print('\n'.join('check-site-paths: ' + p for p in problems), file=sys.stderr)
        return 1
    with tempfile.TemporaryDirectory(prefix='zyperos-site-paths-') as tmp:
        tmp = Path(tmp)
        tree = tmp / 'tree'
        for p in paths:
            for f in files_of(p):
                (tree / f).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(ROOT / f, tree / f)
        whole = build(ROOT / 'mk/site.sh', tmp / 'whole')
        if whole.returncode != 0:
            print('check-site-paths: mk/site.sh fails on this tree:\n' + whole.stderr[-2000:], file=sys.stderr)
            return 1
        # The copy has no history of its own: mk/site.sh dates the home page's
        # line of the sitemap from git, so it reads this repository's
        git_dir = subprocess.run(['git', '-C', str(ROOT), 'rev-parse', '--absolute-git-dir'],
                                 capture_output=True, text=True, check=True).stdout.strip()
        env = dict(os.environ, GIT_DIR=git_dir, GIT_WORK_TREE=str(ROOT))
        part = build(tree / 'mk/site.sh', tmp / 'part', env)
        if part.returncode != 0:
            last = [l for l in part.stderr.strip().splitlines() if l.strip()][-1:]
            print('check-site-paths: the site does not build from the paths of mk/site-paths.txt alone. '
                  'The build reads a path the list lacks; add it (and to Cloudflare\'s build watch paths):\n  '
                  + '\n  '.join(l.replace(str(tree.resolve()) + '/', '').replace(str(tree) + '/', '') for l in last), file=sys.stderr)
            return 1
        found = differences(tmp / 'whole', tmp / 'part')
        if found:
            print('check-site-paths: the build from the paths of mk/site-paths.txt alone is not the whole tree\'s. '
                  'A program reads a path the list lacks when it is there; find it and add it:', file=sys.stderr)
            for f in found[:20]:
                print('  ' + f, file=sys.stderr)
            return 1
        n = sum(1 for _ in (tmp / 'whole').rglob('*') if _.is_file())
    print(f'check-site-paths: {len(paths)} paths, and the site built from them alone is the whole tree\'s, {n} files')
    return 0


if __name__ == '__main__':
    sys.exit(main())
