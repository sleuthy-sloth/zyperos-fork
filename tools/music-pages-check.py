#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""check-music-pages: MP4's music pages walked on the real launcher (DESIGN.md
11.92): desk mode in SDL's dummy window, as check-mp4quit runs it, on the
README's media card against check-pico8-mp4's stand-in daemon.

SELECT opens MP4 on its Library; Artists opens the artists, an artist its
page (All Songs, then its albums), an album its songs. A on a song plays the
album from it and opens Now Playing; Up there opens Lyrics, the song's words
from the .lrc file beside it, and Down goes back; B goes back to the album. X on another
song opens its details, and Play Next puts it after the song playing: SELECT
opens Now Playing from the page, R1 there plays the song put next, and R1
again the song that was next before. X there opens the song's details, whose
Sleep Timer A turns from Off to End of Song. Down on Now Playing opens Up Next;
SELECT there, and on Now Playing, closes that screen alone
(back to the album's page, not out of MP4). Search in the Library takes words on
the keyboard and lists the songs they find. MENU on a page is MP4's menu,
whatever system SELECT was pressed on. Y on a song makes it a favorite,
written to Music/Playlists/Favorites.m3u8 as a line a computer's player
reads, and Playlists lists the favorites with that song. B from page to page
leaves MP4 to the home. Playlists has Menu Music where the card's Menu Music
folder has songs, and A on it plays them. A song's details on a playlist's page moves it up, and X on one
of the card's own playlists deletes it after a question.

Every wait is for an event, never a time: a string drawn (src/ui.c's "fit:
drawn: "), a screen's foot the same in two shots or the same as its earlier
shot, what the stand-in daemon was sent. build-native/zyperos must be built
(make native)."""
import importlib.machinery
import importlib.util
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / 'build-native/zyperos'
fails = []


def check(ok, what):
    print(f'  {"ok  " if ok else "FAIL"} {what}')
    if not ok:
        fails.append(what)


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    spec = importlib.util.spec_from_loader(name, loader)
    mod = importlib.util.module_from_spec(spec)
    loader.exec_module(mod)
    return mod


quit_check = module('mp4quit_check', ROOT / 'tools/mp4quit-check.py')
walk = quit_check.walk
CEILING = walk.CEILING
FOOT = quit_check.FOOT
NAME_BAD = 'That name cannot be used. Try another.'   # res/strings/mp4.txt, mp4.pl_name_bad


def run(desk, tmp, card):
    short = Path(tempfile.gettempdir())
    msock = short / f'zymp-m-{os.getpid()}.sock'
    dsock = short / f'zymp-d-{os.getpid()}.sock'
    cdir = short / f'zymp-c-{os.getpid()}'
    cdir.mkdir(mode=0o700, exist_ok=True)
    flags = tmp / 'flags'
    flags.mkdir(exist_ok=True)
    daemon = quit_check.Daemon(str(msock), str(card / 'Music/none.mp3'))
    daemon.state = 'stopped'
    env = desk.card_env(card, None)
    env.update(SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', ZYPEROS_DESK_FORCE='1',
               ZYPEROS_DESK_SOCK=str(dsock), ZYPEROS_FLAG_DIR=str(flags), ZYPEROS_CTL_DIR=str(cdir),
               ZYPEROS_MP4_SOCKET=str(msock), ZYPEROS_EQ_FILE=str(tmp / 'eq'))
    env.pop('ZYPEROS_HEADLESS', None)
    logp = tmp / 'launcher.log'
    shots = {}

    def log():
        return logp.read_text(errors='replace')

    def drawn(text):
        return text in walk.drawn_lines(log())

    def shot(tag):
        path = tmp / f'{tag}.png'
        walk.ask(dsock, f'shot {path}')
        shots[tag] = path
        return path

    def on_screen(tag):
        seen = []

        def ok():
            seen.append(quit_check.rows(shot(tag), *FOOT))
            return any(seen[-1]) and len(seen) > 1 and seen[-2] == seen[-1]
        return ok

    def on_screen_not(tag, was):
        """As on_screen, and its foot is no longer `was`: the screen before
        the key went, and the next one stands"""
        seen = []

        def ok():
            seen.append(quit_check.rows(shot(tag), *FOOT))
            return any(seen[-1]) and seen[-1] != was and len(seen) > 1 and seen[-2] == seen[-1]
        return ok

    def foot_of(tag):
        want = quit_check.rows(shots[tag], *FOOT)
        return lambda: all(abs(a - b) <= quit_check.NEAR for a, b in zip(quit_check.rows(shot('now'), *FOOT), want))

    def waited(ok, what):
        if walk.until(ok):
            return True
        check(False, f'{what}, within {CEILING} s')
        keep = [l for l in log().splitlines() if 'fit: drawn: ' in l or l.startswith('mp4')]
        print('    ' + '\n    '.join(keep[-30:]))
        return False

    def key(k):
        walk.ask(dsock, f'press {k}')
        walk.ask(dsock, f'release {k}')

    def plays():
        """The songs the daemon was told to play, in order, by their files' names"""
        out = []
        for line in list(daemon.got):
            f = line.split('\t')
            if f[0] == 'PLAY':
                path = next((x[5:] for x in f[1:] if x.startswith('path=')), '')
                out.append(path.rsplit('/', 1)[-1])
        return out

    def keep(tag):
        """The screen as it is, kept as a picture where MUSIC_PAGES_SHOTS says (a look at the pages)"""
        if os.environ.get('MUSIC_PAGES_SHOTS'):
            walk.ask(dsock, f'shot {Path(os.environ["MUSIC_PAGES_SHOTS"]) / (tag + ".png")}')

    def played(n, name):
        return lambda: len(plays()) >= n and plays()[n - 1] == name

    with open(logp, 'w') as out:
        p = subprocess.Popen([str(BINARY), '--device', 'pixel2'], env=env, stdout=out, stderr=subprocess.STDOUT)
        try:
            ok = (waited(lambda: dsock.exists() or p.poll() is not None, 'the launcher up') and
                  dsock.exists() and waited(lambda: drawn('Open games'), 'the home drawn') and
                  waited(on_screen('home'), 'the home on the screen'))
            if ok:
                key('select')
                ok = waited(lambda: drawn('MP4 / Library'), 'SELECT: MP4 opens on its Library')
            check(ok, 'SELECT from the home opens the Library')
            if ok:
                # No song plays: the rows are Playlists, then Artists
                key('down')
                key('a')
                ok = waited(lambda: drawn('Music / Artists'), 'A on Artists: the artists')
            if ok:
                key('a')
                ok = waited(lambda: drawn('All Songs'), 'A on an artist: its page, All Songs first')
            check(ok, 'Artists, then an artist: All Songs and its albums')
            if ok:
                key('down')
                key('a')
                ok = waited(lambda: drawn('Open Road'), 'A on its first album: the album\'s songs')
            check(ok and not plays(), 'an album opens on its songs, and plays nothing yet')
            if ok:
                key('a')
                ok = (waited(played(1, '01 First Light.mp3'), 'A on the first song: PLAY sent for it') and
                      waited(lambda: drawn('Pause'), 'Now Playing drawn, playing'))
            check(ok, 'A on a song plays the album from it and opens Now Playing')
            if ok:
                # Up: the song's words, from the .lrc file beside it; Down goes back to the tape
                key('up')
                ok = waited(lambda: drawn('Kettle on, the street is still'), 'Up on Now Playing: the Lyrics page')
            check(ok, 'Up on Now Playing opens Lyrics, read from the song\'s .lrc file')
            keep('lyrics')
            if ok:
                key('down')
                key('b')
                ok = waited(on_screen('album'), 'B: the album\'s page again')
            if ok:
                # The third song put next: it plays before the second
                key('down')
                key('down')
                key('x')
                ok = waited(lambda: drawn('Play Next'), 'X on a song: its details')
            if ok:
                key('a')
                ok = waited(lambda: drawn('Plays next'), 'Play Next: said in the pill')
            check(ok and len(plays()) == 1, 'X opens a song\'s details, and Play Next plays nothing by itself')
            keep('said-next')
            if ok:
                ok = waited(foot_of('album'), 'the album\'s page under its details again')
            if ok:
                key('select')
                # Now Playing draws when it changes: its foot is not the album's
                ok = waited(lambda: not foot_of('album')(), 'SELECT: Now Playing over the page')
            check(ok, 'SELECT opens Now Playing from a page')
            if ok:
                key('r1')
                ok = waited(played(2, '03 Home Again.mp3'), 'R1: the song put next plays')
            check(ok, 'the song put next plays after the one playing')
            if ok:
                key('r1')
                ok = waited(played(3, '02 Open Road.mp3'), 'R1 again: the song that was next before')
            check(ok, 'then the album goes on from where it was')
            if ok:
                # X on Now Playing: the song's details, the Sleep Timer its last row, which A turns
                key('x')
                ok = waited(lambda: drawn('Sleep Timer'), 'X on Now Playing: Details, with the Sleep Timer')
            if ok:
                key('up')              # round from the top to the last row
                key('a')
                ok = waited(lambda: drawn('15 min'), 'A on Sleep Timer: 15 min')
            if ok:
                for _ in range(3):
                    key('a')
                ok = waited(lambda: drawn('End of Song'), 'A three times more: End of Song')
            check(ok and drawn('30 min') and drawn('60 min'),
                  'the Sleep Timer in Now Playing\'s details turns from Off through 15, 30 and 60 minutes to End of Song')
            keep('sleep')
            if ok:
                key('a')               # Off again
                key('b')
                ok = waited(lambda: not foot_of('album')(), 'B: Now Playing again')
            if ok:
                key('down')
                ok = waited(lambda: drawn('Now Playing / Up Next'), 'Down on Now Playing: Up Next')
            check(ok, 'Down on Now Playing opens Up Next')
            keep('up-next')
            if ok:
                # X on a song that waits: its details, Remove from Up Next its first row
                key('down')
                key('x')
                ok = waited(lambda: drawn('Remove from Up Next'), 'X on Up Next: the song\'s details')
            if ok:
                key('a')
                ok = waited(lambda: drawn('Removed from Up Next'), 'A on its first row: said so')
            check(ok, 'X on Up Next opens the song\'s details, and Remove from Up Next takes it out')
            if ok:
                key('select')      # Up Next closes, back to the tape
                key('select')      # Now Playing closes, back to the album's page
                ok = waited(foot_of('album'), 'SELECT twice: the album\'s page, MP4 still open')
            check(ok, 'SELECT on Up Next and on Now Playing closes that screen alone')
            if ok:
                # Y on the page's song (the third, where the cursor was left): a favorite,
                # kept as a playlist a computer reads
                key('x')
                for _ in range(3):     # Play Next, Add to Up Next, Add to Playlist: Favorite
                    key('down')
                key('a')
                fav = card / 'Music/Playlists/Favorites.m3u8'
                ok = (waited(lambda: drawn('Added to Favorites'), 'Favorite in a song\'s details: said in the pill') and
                      waited(lambda: fav.is_file() and '../Demo Library/' in fav.read_text() and
                             '03 Home Again.mp3' in fav.read_text(), 'the favorite written to Favorites.m3u8'))
            check(ok, 'Favorite in a song\'s details makes it one, a line of Music/Playlists/Favorites.m3u8')
            if ok:
                for _ in range(3):     # the album, the artist, the artists: the Library
                    key('b')
                # A song plays: Now Playing, Playlists, Artists (the cursor's row)
                key('up')
                key('a')
                ok = waited(lambda: drawn('Music / Playlists'), 'A on Playlists: the playlists')
            if ok:
                key('a')               # its first row, the favorites
                ok = (waited(lambda: drawn('Playlists / Favorites'), 'A on Favorites: its page') and
                      waited(lambda: drawn('1 song'), 'the favorites: one song'))
            check(ok, 'Playlists lists the favorites, and they hold the song')
            if ok:
                # Menu Music, the row over New Playlist: Up from the favorites goes round to it.
                # A plays the Menu Music folder's songs, which are no songs of the library
                key('b')
                ok = waited(on_screen('lists'), 'B: the playlists again')
            if ok:
                # New Playlist, the last row: Up from the favorites goes round to it. A name a
                # file cannot have, here none at all, is said, and the name is asked for again:
                # MENU on that keyboard gives the playlist up. No list was read for such a
                # name, and what was not read must not be freed
                key('up')
                key('a')
                ok = waited(lambda: drawn('Playlist Name'), 'A on New Playlist: the keyboard')
            if ok:
                asked = quit_check.rows(shot('name'), *FOOT)
                key('start')
                ok = (waited(lambda: drawn(NAME_BAD), 'START with no name: said') and
                      waited(on_screen_not('name-bad', asked), 'the message over the keyboard'))
            check(ok, 'New Playlist says a name a file cannot have')
            if ok:
                said = quit_check.rows(shots['name-bad'], *FOOT)
                key('a')
                ok = waited(on_screen_not('name-again', said), 'A on the message: the keyboard again')
            if ok:
                again = quit_check.rows(shots['name-again'], *FOOT)
                key('menu')
                ok = waited(on_screen_not('lists-again', again), 'MENU on the keyboard: the playlists again')
            if ok:
                key('up')
                key('a')
                ok = waited(played(4, 'Tune A.mp3'), 'A on Menu Music: PLAY sent for its first song')
                sent = [l for l in daemon.got if l.startswith('PLAY') and 'Tune A.mp3' in l]
                if ok:
                    key('r1')          # the folder's next song
                    ok = waited(played(5, 'Tune B.mp3'), 'R1: Menu Music\'s second song')
                check(ok and sent and '/Menu Music/Tune A.mp3' in sent[-1],
                      'Playlists has Menu Music, which plays the Menu Music folder\'s songs in the player (Board 18)')
            if ok:
                key('select')          # Now Playing closes: the playlists
                ok = waited(foot_of('lists'), 'SELECT: the playlists again')
            if ok:
                # Road Trip, one of the card's own, the row over Menu Music: its second song moved
                # up by its details, then the playlist deleted by X on its row, its songs untouched
                road = card / 'Music/Playlists/Road Trip.m3u8'
                key('up')
                key('a')
                ok = waited(lambda: drawn('Playlists / Road Trip'), 'A on Road Trip: its page')
            if ok:
                key('down')
                key('x')
                ok = waited(lambda: drawn('Move Up'), 'X on its second song: Details, with Move Up')
                check(ok and not drawn('Move Down'), 'a playlist\'s last song can move up, and not down')
            if ok:
                for _ in range(5):     # Play Next, Add to Up Next, Add to Playlist, Favorite, Remove: Move Up
                    key('down')
                key('a')
                ok = waited(lambda: road.read_text().split('\n')[1].endswith('02 Open Road.mp3'),
                            'Move Up: the song first in the playlist\'s file')
            check(ok, 'Move Up in a song\'s details moves it a place up in its playlist')
            if ok:
                key('b')
                # Its foot has X Details here, the row being one of the card's own
                ok = waited(on_screen('lists-own'), 'B: the playlists again')
            if ok:
                key('x')
                ok = waited(lambda: drawn('Delete Playlist') and drawn('Rename Playlist'), 'X on Road Trip: Rename and Delete')
            if ok:
                key('down')
                key('a')
                ok = waited(lambda: drawn('Delete Road Trip? Its songs stay on the card.'), 'Delete Playlist asks first')
            if ok:
                key('right')           # from Cancel to Delete
                key('a')
                ok = waited(lambda: not road.exists(), 'Delete: the playlist\'s file gone')
            check(ok and (card / 'Music/Demo Library/First Light/02 Open Road.mp3').exists(),
                  'X on a playlist of the card\'s own deletes it after a question, and never a song')
            if ok:
                ok = waited(on_screen('lists2'), 'the playlists again, without it')
            if ok:
                key('b')
                ok = waited(on_screen('library'), 'B: the Library')
            if ok:
                # MENU on a page is MP4's menu, over the page: SELECT was pressed on a games
                # system, whose rows (its Core) are not these
                key('menu')
                ok = waited(lambda: drawn('Player Look'), 'MENU on the Library: MP4\'s rows')
                check(ok and not drawn('Core'),
                      'MENU on a page of the Library is MP4\'s menu, whatever system SELECT was pressed on')
                keep('menu')
                if ok:
                    key('b')
                    ok = waited(foot_of('library'), 'B: the Library again')
            if ok:
                # Search, the row over Shuffle All: Up from Playlists goes round to it. The keyboard
                # opens on Q, and Q typed finds the songs of the album Quiet Hours
                for _ in range(3):
                    key('up')
                key('a')
                ok = waited(lambda: drawn('Search'), 'A on Search: the keyboard')
            if ok:
                key('a')
                key('start')
                ok = waited(lambda: drawn('Music / Search'), 'Q typed, START: what it found')
            check(ok and drawn('q'), 'Search in the Library finds songs by what is typed, their album\'s name too')
            keep('search')
            if ok:
                key('b')               # the list: the keyboard again, the words still in it
                key('menu')            # the keyboard: the Library
                ok = waited(foot_of('library'), 'B, then MENU on the keyboard: the Library again')
            if ok:
                key('b')
                ok = waited(foot_of('home'), 'B from the Library: the home')
            check(ok, 'B from page to page leaves MP4 to the home')
            check(not any(l.split('\t')[0] == 'STOP' for l in daemon.got), 'and the song plays on behind it')
            walk.ask(dsock, 'quit')
            p.wait(timeout=CEILING)
        except (OSError, subprocess.TimeoutExpired, ValueError) as e:
            check(False, f'the launcher answered its socket ({e})')
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
            daemon.close()
            if dsock.exists():
                dsock.unlink()
            shutil.rmtree(cdir, ignore_errors=True)


def main():
    if not BINARY.is_file():
        print('check-music-pages: build-native/zyperos missing (make native)')
        return 1
    desk = module('desk', ROOT / 'tools/desk')
    rs = module('readme_shots', ROOT / 'tools/readme-shots.py')
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-musicpages-'))
    try:
        card = tmp / 'card'
        rs.media_card(card)
        desk.card_sounds(card)
        quit_check.no_song_popup(card)
        # The first song's words, as a computer's player keeps them: a line a time
        # A playlist of the card's own, as a computer's player writes one
        (card / 'Music/Playlists').mkdir(parents=True, exist_ok=True)
        (card / 'Music/Playlists/Road Trip.m3u8').write_text(
            '#EXTM3U\n../Demo Library/First Light/01 First Light.mp3\n../Demo Library/First Light/02 Open Road.mp3\n')
        # Two songs for the menus, in the folder of their own
        (card / 'Menu Music').mkdir(exist_ok=True)
        for tune in ('Tune A.mp3', 'Tune B.mp3'):
            shutil.copy(card / 'Music/Demo Library/First Light/01 First Light.mp3', card / 'Menu Music' / tune)
        (card / 'Music/Demo Library/First Light/01 First Light.lrc').write_text(
            '[ar:Demo Library]\n[00:08.00]Kettle on, the street is still\n[00:14.50]Blue behind the window sill\n')
        subprocess.run([str(BINARY), '--set', 'tour.done=1'], env=desk.card_env(card, None), check=True,
                       stdout=subprocess.DEVNULL)
        run(desk, tmp, card)
    finally:
        if not fails:
            shutil.rmtree(tmp, ignore_errors=True)
    if fails:
        print(f'check-music-pages: {len(fails)} failed (logs and shots in {tmp})')
        return 1
    print('check-music-pages: the Library, an artist, an album, a song played, Lyrics, Play Next, the Sleep Timer, '
          'Up Next, SELECT closing one screen, a favorite, Menu Music, MP4\'s menu on a page, Search, and B back to the home')
    return 0


if __name__ == '__main__':
    sys.exit(main())
