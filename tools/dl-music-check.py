#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""MENU > Downloads' music lane on a card of music alone (src/musicdl.h,
src/dl_screen.c): the one Download press gets what the songs lack.

    python3 tools/dl-music-check.py        (make check-dl-music, after make native)

The real launcher headless, with ZYPEROS_DOWNLOADS_TEST's steps
(`music-counted`, `music`, `hub`, `A`, `run`), on a card with no game and one
album of two songs that has its cover, so Album Art has nothing to
ask about and no request leaves this machine: LRCLIB is a server of the
check's own (ZYPEROS_LRCLIB_URL), which has the words of one song and a 404
for the other.

It fails unless:
  - the page is not the empty state (a card of songs alone has its rows), the
    Music row's count is whole in a bounded time, 0 covers and 2 lyrics, and
    Download says "2 to look up";
  - A on Download starts a run with the music lane alone, which ends by
    itself, 2 of 2 asked about and 1 set of lyrics got;
  - the song's words are beside it as its .lrc, the other song has none and
    is remembered (Music/.media/lyrics-asked.tsv), each asked about once,
    by the launcher's own User-Agent;
  - after it the count is 0 and Download says there is nothing to get;
  - with Music turned off (LEFT on its row) the count is 0, Download gets
    nothing, and no request is made.

Passed over, and said so, on a machine with no network to ask on: the page
says Needs Wi-Fi there (src/net.c's net_online)."""
import http.server
import importlib.util
import json
import re
import subprocess
import sys
import tempfile
import threading
import urllib.parse
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("rs", ROOT / "tools" / "readme-shots.py")
R = importlib.util.module_from_spec(spec)
spec.loader.exec_module(R)

HUB = re.compile(r"downloads-test: hub empty=(\d) sub=(.*?)\|download=(.*?)\|0=")
MUSIC = re.compile(r"downloads-test: music in=(\d) known=(\d) covers=(\d+) lyrics=(\d+) live=(\d) done=(\d+) of=(\d+) "
                   r"got_covers=(\d+) got_lyrics=(\d+) why=(.*)$")
ALBUM = "Music/Low Tide/First Light"
SONGS = ("01 First Light.mp3", "02 Open Road.mp3")
WORDS = "[00:08.00] Kettle on, the street is still\n[00:14.50] Blue behind the window sill\n"


class Lyrics(http.server.BaseHTTPRequestHandler):
    asked = []

    def do_GET(self):
        q = urllib.parse.parse_qs(urllib.parse.urlparse(self.path).query)
        title = q.get("track_name", [""])[0]
        Lyrics.asked.append((title, q.get("artist_name", [""])[0], self.headers.get("User-Agent", "")))
        if title == "First Light":
            body, code = {"trackName": title, "instrumental": False, "plainLyrics": None, "syncedLyrics": WORDS}, 200
        else:
            body, code = {"code": 404, "name": "TrackNotFound", "message": "Failed to find specified track"}, 404
        data = json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *a):
        pass


def make_card(card):
    R.card_dirs(card)
    R.set_settings(card, {"tour.done": "1"}, True)
    album = card / ALBUM
    album.mkdir(parents=True)
    for name in SONGS:
        (album / name).write_bytes(b"\0" * 4096)
    # The album's cover where MP4 keeps one (src/mp4lib.c's ml_cover_base), larger than Album Art
    # asks for: nothing for it to get
    (album.parent / ".media").mkdir()
    R.png_rgb(album.parent / ".media" / "First Light.png", 512, 512, [[(52, 96, 148)] * 512] * 512)


def walk(binary, card, script, url):
    env = dict(R.env_for(card), ZYPEROS_DOWNLOADS_TEST=script, ZYPEROS_LRCLIB_URL=url)
    p = subprocess.run([str(binary), "--lang", "en"], cwd=ROOT, env=env, text=True, errors="replace",
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
    hubs = [m.groups() for m in map(HUB.match, p.stdout.splitlines()) if m]
    music = [dict(zip(("on", "known", "covers", "lyrics", "live", "done", "of", "got_covers", "got_lyrics", "why"),
                      [int(x) if x.isdigit() else x for x in m.groups()]))
             for m in map(MUSIC.match, p.stdout.splitlines()) if m]
    return p.returncode, hubs, music, p.stdout


def main():
    binary = ROOT / "build-native" / "zyperos"
    if subprocess.call(["pkg-config", "--exists", "sdl2", "SDL2_image", "SDL2_ttf"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) != 0:
        print("skipped: no SDL2 here to build the launcher with")
        return 0
    if not binary.is_file():
        print("FAIL no build-native/zyperos: make native first")
        return 1
    fails, logs = [], []

    def need(cond, what):
        if not cond:
            fails.append(what)
        return cond

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Lyrics)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = "http://127.0.0.1:%d/api/get" % server.server_address[1]
    try:
        with tempfile.TemporaryDirectory(prefix="zyperos-dl-music-") as tmp:
            card = Path(tmp) / "card"
            make_card(card)
            lrc = card / ALBUM / "01 First Light.lrc"
            other = card / ALBUM / "02 Open Road.lrc"
            asked = card / "Music/.media/lyrics-asked.tsv"

            # The count alone, before anything is pressed: no cover to ask about, or the run
            # below would ask MusicBrainz
            code, hubs, music, log = walk(binary, card, "counted,music-counted,music,hub", url)
            logs.append(log)
            if hubs and hubs[0][1] == "Needs Wi-Fi":
                print("skipped: this machine has no network to ask on (the page says Needs Wi-Fi)")
                return 0
            ok = need(code == 0 and len(hubs) == 1 and len(music) == 1, "the count: the walk did not get through (%d)" % code)
            if ok:
                need(hubs[0][0] == "0", "a card of songs alone is the empty state")
                need(music[0]["known"] == 1 and music[0]["covers"] == 0 and music[0]["lyrics"] == 2,
                     "the Music row's count is %s, not 0 covers and 2 lyrics" % music[0])
                need(hubs[0][2] == "2 to look up", "Download says %r, not 2 to look up" % hubs[0][2])
            need(not Lyrics.asked, "a request was made before Download was pressed")
            if fails:
                raise SystemExit

            # A on Download: the music lane alone, to its end
            code, hubs, music, log = walk(binary, card, "counted,music-counted,A,run,music,music-counted,music,hub", url)
            logs.append(log)
            if need(code == 0 and len(music) == 2 and len(hubs) == 1, "the run: the walk did not get through (%d)" % code):
                need("downloads: music: 2 songs to ask about" in log, "the music lane did not start with its two songs")
                need(music[0]["live"] == 0 and music[0]["done"] == 2 and music[0]["of"] == 2 and
                     music[0]["got_lyrics"] == 1 and music[0]["got_covers"] == 0 and not music[0]["why"],
                     "the run ended as %s, not 2 of 2 with 1 set of lyrics" % music[0])
                need(music[1]["known"] == 1 and music[1]["covers"] + music[1]["lyrics"] == 0,
                     "after the run the count is %s, not nothing" % music[1])
                need(hubs[0][2] != "2 to look up" and "to look up" not in hubs[0][2],
                     "after the run Download still says %r" % hubs[0][2])
            need(lrc.is_file() and lrc.read_text() == WORDS, "the song's words are not beside it as its .lrc")
            need(not other.exists(), "a song LRCLIB has no words for got a file")
            need(asked.is_file() and "02 Open Road.mp3" in asked.read_text() and "01 First Light" not in asked.read_text(),
                 "the song with no words was not remembered (lyrics-asked.tsv)")
            titles = sorted(a[0] for a in Lyrics.asked)
            need(titles == ["First Light", "Open Road"], "LRCLIB was asked %s, not once about each song" % titles)
            need(all(a[1] == "Low Tide" for a in Lyrics.asked), "the artist asked by is not the album's folder's")
            need(all(a[2].startswith("ZyperOS/") for a in Lyrics.asked), "a request without the launcher's User-Agent")

            # Music turned off: nothing counted, nothing got, nothing asked
            lrc.unlink(missing_ok=True)
            asked.unlink(missing_ok=True)
            del Lyrics.asked[:]
            code, hubs, music, log = walk(binary, card, "counted,music-counted,UP,LEFT,music-counted,music,UP,A,run,hub", url)
            logs.append(log)
            if need(code == 0 and len(music) == 1 and len(hubs) == 1, "Music off: the walk did not get through (%d)" % code):
                need(music[0]["on"] == 0, "LEFT on the Music row did not turn it off")
                need("to look up" not in hubs[0][2], "Music off: Download says %r" % hubs[0][2])
            need(not Lyrics.asked and not lrc.exists(), "Music off: a request was made all the same")
    except SystemExit:
        pass
    finally:
        server.shutdown()
        server.server_close()
    (ROOT / "build-native" / "dl-music-check.log").write_text("\n----\n".join(logs))
    if fails:
        for f in fails:
            print("FAIL", f)
        print("(the launcher's output: build-native/dl-music-check.log)")
        return 1
    print("ok: Download gets a card's lyrics with its one press, the music lane alone to its end, and nothing with Music off")
    return 0


if __name__ == "__main__":
    sys.exit(main())
