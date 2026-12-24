"""A screen recording (src/rec.h; ZyperOS's DESIGN.md 11.61), end to end
against the stub core: MENU's screenshot chord by script
(DIATOM_INPUT_SCRIPT), and in the encoder's place (RUN rec=) test/fakerec.c,
which writes down what it is handed (src/recproto.h) and can be as slow, as
stuck or as broken as an encoder can.

  - The chord: let go before hold-record it is a screenshot, of the frame at
    the press; held that long it starts a recording and takes none; held again
    it ends it. A press while one runs is a screenshot. With RUN rec=off a
    hold is the screenshot and says so; with none the press is one at once.
  - What is handed over: every frame the panel gets, the core's own, and all
    the core's sound, each at its place on the sound's clock, evenly, also
    where the core hands its sound over in bursts, or changes its size.
  - The game never waits: with an encoder that takes four frames a second, or
    none at all for seconds, the frame loop runs at its rate, frames are
    dropped and counted, and no sound is.
  - It ends by itself: its file at 4 GB, the card nearly full, the menu, the
    game's end; and an encoder that dies, or that is not there, ends the
    recording and not the game.
  - Fast forward is its silence in the file, as long as it took.

On the wall clock, since that is what the encoder's slowness is on: what is
held to a number here is a count, a place on the sound's clock, or the rate of
a loop whose frames cost nothing.

Needs build/desktop (diatom, stubcore.so and fakerec) and SKIPS without it. SDL's dummy
drivers: no window, no sound.

    python3 test/rec.py [-k WORD]    only the runs whose name has WORD
"""
import glob, os, re, socket, struct, subprocess, sys, tempfile, time, zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = f"{ROOT}/build/desktop/diatom"
STUB = f"{ROOT}/build/desktop/stubcore.so"

FAKE = f"{ROOT}/build/desktop/fakerec"
if not (os.path.exists(BIN) and os.path.exists(STUB) and os.path.exists(FAKE)):
    print("skipped: no build/desktop/diatom, stubcore.so and fakerec (make; make stub check-rec)")
    sys.exit(0)

ONLY = sys.argv[2] if len(sys.argv) > 2 and sys.argv[1] == "-k" else ""
TMP = tempfile.mkdtemp(prefix="diatom-rec-")

FPS = 59.7275
RATE = 32040.0
HOLD = int(re.search(r"#define DS_MS_HOLD_RECORD (\d+)", open(f"{ROOT}/port/design.h").read()).group(1))
F = lambda ms: int(ms * FPS / 1000) + 1       # that long, in frames, and one more
HELD = F(HOLD) + 6                            # held past the hold, a loaded machine's turn or two more

fails = []
def check(name, ok, got=None):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok: fails.append(name)

class Run:
    pass

def came(path):
    """What fakerec wrote down"""
    g = {"argv": [], "frames": [], "sound": [], "end": None}
    for l in open(path):
        k, *v = l.rstrip("\n").split("\t")
        if k == "A": g["argv"] = v
        elif k == "F": g["frames"].append([int(x) for x in v])
        elif k == "S": g["sound"].append([int(v[0]), int(v[1]), v[2] == "1"])
        elif k == "E": g["end"] = int(v[0])
    return g

def run(tag, script, frames, rec=FAKE, keys="", env=None, fake="", resume=0.0, until=None, stop=True, say=""):
    """One game: its lines, its log, and the recordings' own logs"""
    if ONLY and ONLY not in tag: return None
    print(f"{tag}:")
    r = Run()
    sock, base = f"{TMP}/s{len(os.listdir(TMP))}", f"{TMP}/{tag}/Screenshots/Stub/Game"
    inp = f"{TMP}/{tag}.input"
    e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software", SDL_AUDIODRIVER="dummy",
             DIATOM_INPUT_SCRIPT=script, STUBCORE_INPUT_LOG=inp, DIATOM_HOLD_LOG="1", FAKE_REC=fake)
    # Room for the whole of a recording, but where it is the encoder that is
    # slow: a busy machine can keep a quick one from its turn for longer than
    # the 0.8 s a handheld's has room for, and what is dropped then is right
    if fake not in ("slow", "stuck"): e["DIATOM_REC_RING"] = "600"
    e.update(env or {})
    logf = open(f"{TMP}/{tag}.log", "w")
    p = subprocess.Popen([BIN, "--socket", sock, "--save", TMP, "--system", TMP], env=e,
                         stdout=logf, stderr=subprocess.STDOUT)
    end = time.time() + 30
    while not os.path.exists(sock) and time.time() < end: time.sleep(0.02)
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.connect(sock)
    s.settimeout(0.05)
    r.got, buf = [], b""
    def pump(seconds, done):
        nonlocal buf
        end = time.time() + seconds
        while time.time() < end and not done():
            try:
                d = s.recv(65536)
                if not d: return
                buf += d
            except socket.timeout: pass
            while b"\n" in buf:
                l, buf = buf.split(b"\n", 1)
                l = l.decode().strip()
                r.got.append(l)
                if l.startswith("PAUSED"):
                    time.sleep(resume)
                    s.sendall(b"RESUME\n")
    def polls():
        try:
            with open(inp) as f: return sum(1 for _ in f)
        except OSError: return 0
    pump(30, lambda: any(l.startswith("READY") for l in r.got))
    extra = (f"\trec={rec}" if rec else "") + keys
    s.sendall(f"RUN\tcore={STUB}\tmenukeys=shot:l1,lock:l2\tshots={base}{extra}\n".encode())
    if say:
        pump(30, lambda: polls() >= frames // 2)
        s.sendall(f"{say}\n".encode())
    pump(90, lambda: polls() >= frames and (until is None or until(r.got)))
    r.polls = polls()
    if stop: s.sendall(b"STOP\n")
    pump(30, lambda: any(l.startswith("EXIT") for l in r.got))
    s.sendall(b"QUIT\n")
    try: p.wait(30)
    except subprocess.TimeoutExpired: p.kill()
    r.log = open(f"{TMP}/{tag}.log").read()
    r.shots = sorted(glob.glob(f"{glob.escape(os.path.dirname(base))}/*.png"))
    r.files = sorted(glob.glob(f"{glob.escape(os.path.dirname(base))}/*.mp4"))
    r.recs = [came(f) if rec == FAKE else f for f in sorted(glob.glob(f"{glob.escape(os.path.dirname(base))}/*.mp4"))]
    r.names = [os.path.basename(f) for f in sorted(glob.glob(f"{glob.escape(os.path.dirname(base))}/*.mp4"))]
    m = re.search(r"diatom: (\d+) frames in ([\d.]+)s = ([\d.]+) fps", r.log)
    r.fps = float(m.group(3)) if m else 0
    m = re.search(r"recording saved .*?: \d+x\d+, ([\d.]+) s, (\d+) frame\(s\), (\d+) dropped, (\d+) piece", r.log)
    r.saved = (float(m.group(1)), int(m.group(2)), int(m.group(3)), int(m.group(4))) if m else None
    m = re.search(r"recording saved .*?: (\d+x\d+), .* the game at ([\d.]+)% of its speed( \(and fast forward\))?,", r.log)
    r.said = (m.group(1), float(m.group(2)), bool(m.group(3))) if m else None
    m = re.search(r"recording saved .*, the encoder ([\d.]+) s of CPU", r.log)
    r.cpu = float(m.group(1)) if m else None
    return r

lines = lambda r, word: [l for l in r.got if l.startswith(word)]
said = lambda word: lambda got: any(l.startswith(word) for l in got)

def png(path):
    """The pixels of a PNG as Diatom writes it"""
    data, at, idat = open(path, "rb").read(), 8, b""
    while at < len(data):
        n, kind = struct.unpack(">I4s", data[at:at + 8])
        if kind == b"IDAT": idat += data[at + 8:at + 8 + n]
        at += 12 + n
    return zlib.decompress(idat)

def whole(r, i=0, dropped=False):
    """A recording as it came: its sound with nothing missing, its frames in
    their order and evenly on the clock"""
    g = r.recs[i]
    at, gaps = None, 0
    for a, n, _ in g["sound"]:
        if at is not None and a != at: gaps += 1
        at = a + n
    check("its sound whole, each piece where the last one ended", g["sound"] and not gaps, (len(g["sound"]), gaps))
    fr = [f[0] for f in g["frames"]]
    check("its frames in order, the first at the start", fr and fr[0] == 0 and all(b > a for a, b in zip(fr, fr[1:])), fr[:4])
    if not dropped:
        step = RATE / FPS
        off = [b - a - step for a, b in zip(fr[1:], fr[2:])]
        check("and evenly: each a frame after the last, within 2 ms", off and max(map(abs, off)) <= 2 * RATE / 1000,
              (min(off or [0]), max(off or [0])))
    check("the end where the sound ends", g["end"] == at, (g["end"], at))
    return g

M, ML = "menu", "menu+l1"

r = run("a press", f"40:{M};43:{ML};60:{M};63:;", 90, until=said("SHOT\t"))
if r:
    check("a screenshot, taken once it is let go, and no recording",
          lines(r, "HOTKEY") == ["HOTKEY\tkey=shot"] and len(r.shots) == 1 and not r.recs and "recording" not in r.log, r.got)
    check("MENU let go after it opens nothing", not lines(r, "PAUSED"), r.got)
    first = r.shots[0] if r.shots else None
    q = run("a press as long", f"40:{M};43:{ML};46:{M};49:;", 90, until=said("SHOT\t")) if not ONLY else None
    if q and first:
        check("of the frame at the press, however long the press is", png(first) == png(q.shots[0]), "another frame")

T0 = 40
r = run("held and held again", f"{T0}:{M};{T0+3}:{ML};{T0+3+HELD}:;200:{M};203:{ML};{203+HELD}:;", 203 + HELD + 10, until=said("REC\t"))
if r:
    check("HOTKEY key=rec as it starts, REC path= once it is saved, and no screenshot",
          lines(r, "HOTKEY") == ["HOTKEY\tkey=rec"] and len(lines(r, "REC\tpath=")) == 1 and not r.shots, r.got)
    check("the file is named as a screenshot is, .mp4",
          len(r.names) == 1 and re.fullmatch(r"Game \d{4}-\d\d-\d\d \d\d\.\d\d\.\d\d\.mp4", r.names[0]), r.names)
    g = whole(r)
    # It begins with the first hold's two buttons down and ends with the
    # second's. At which of their frames is the clock's to say (a hold is
    # 600 ms, however many frames a busy computer gets into it), and that none
    # between is lost is whole()'s
    least, most = 203 - (T0 + 3 + HELD), 203 + HELD - (T0 + 3)
    check("from the one hold to the other", least <= len(g["frames"]) <= most, (least, len(g["frames"]), most))
    check("the core's own frames, 256x224 RGB565, each another", all(f[1:4] == [256, 224, 0] and f[5] == 256 * 224 * 2 for f in g["frames"])
          and len({f[4] for f in g["frames"]}) >= 32, (g["frames"][:2], len({f[4] for f in g["frames"]})))
    a = g["argv"]
    check("the encoder is told the rate, the pictures a second and the shape",
          abs(float(a[3]) - RATE) < 1 and abs(float(a[5]) - FPS) < 0.01 and abs(float(a[7]) - 4 / 3) < 0.01, a)
    check("and to leave 200 MB on the card", a[8:10] == ["--min-free", "200000000"], a)
    check("none dropped", r.saved and r.saved[2] == 0 and r.saved[3] == 0, r.saved)
    check("the log says its size, and the speed of the game while it recorded",
          r.said and r.said[0] == "256x224" and abs(r.said[1] - 100 * r.fps / FPS) < 5 and not r.said[2], (r.said, r.fps))
    pill = re.findall(r"rec pill (on|off)", r.log)
    check("the pill is up from the one to the other", pill == ["on", "off"], pill)

r = run("a press while it records", f"40:{M};43:{ML};{43+HELD}:;130:{M};133:{ML};136:{M};139:;200:{M};203:{ML};{203+HELD}:;",
        203 + HELD + 10, until=said("REC\t"))
if r:
    check("a screenshot, and the recording goes on to its end",
          lines(r, "HOTKEY") == ["HOTKEY\tkey=rec", "HOTKEY\tkey=shot"] and len(r.shots) == 1 and len(r.recs) == 1
          and len(r.recs[0]["frames"]) > 140, r.got)

r = run("not this system's", f"40:{M};43:{ML};{43+HELD}:;", 120, rec="off", until=said("SHOT\t"))
if r:
    check("rec=off: a hold is the screenshot, and why", lines(r, "HOTKEY") == ["HOTKEY\tkey=norec", "HOTKEY\tkey=shot"] and
          len(r.shots) == 1 and not r.recs, r.got)

r = run("not this system's, and the whole screen can be", f"40:{M};43:{ML};{43+HELD}:;", 120, rec="off", keys="\trecwhole=1")
if r:
    check("recwhole=1: a hold is the launcher's, with no screenshot", lines(r, "HOTKEY") == ["HOTKEY\tkey=recwhole"] and
          not r.shots and not r.recs, r.got)

r = run("no rec= at all, and the whole screen can be", f"40:{M};43:{ML};46:{M};49:;80:{M};83:{ML};{83+HELD}:;", 160, rec="",
        keys="\trecwhole=1")
if r:
    check("a press is a screenshot, and a hold the launcher's", lines(r, "HOTKEY") == ["HOTKEY\tkey=shot", "HOTKEY\tkey=recwhole"] and
          len(r.shots) == 1, r.got)

r = run("this system's, and the whole screen can be", f"40:{M};43:{ML};{43+HELD}:;200:{M};203:{ML};{203+HELD}:;", 203 + HELD + 10,
        keys="\trecwhole=1", until=said("REC\t"))
if r:
    check("the hold is the game's own", lines(r, "HOTKEY") == ["HOTKEY\tkey=rec"] and len(r.recs) == 1, r.got)

r = run("this system's, and one of the whole screen runs", f"40:{M};43:{ML};{43+HELD}:;", 120, keys="\trecwhole=2")
if r:
    check("recwhole=2: the hold ends that one, and begins none", lines(r, "HOTKEY") == ["HOTKEY\tkey=recwhole"] and
          not r.shots and not r.recs, r.got)

r = run("the whole screen's, and its pill", f"40:{M};43:;", 120, keys="\trecwhole=2\trecms=65000")
if r:
    at = [int(x) for x in re.findall(r"rec pill beside the frame at=(\d+)", r.log)]
    check("beside the frame, from the time it has", at and 65000 <= at[0] < 95000 and not re.findall(r"rec pill on", r.log),
          r.log[-400:])
    check("and again after the game's menu, later", len(at) == 2 and at[1] > at[0], at)

words = f"{TMP}/words.dtov"
with open(words, "wb") as f: f.write(b"DTOV" + bytes([40, 0, 8, 0]) + b"\xff" * (40 * 8 * 4))
for again in (False, True):
    r = run(f"the whole screen's, and {'its second' if again else 'its first'} words", "", 120, keys="\trecwhole=2\trecms=100",
            say=f"SETREC\tpath={words}" + ("\trecagain=1" if again else ""))
    if r:
        got = re.findall(r"rec pill (on words=\d+x\d+|again)", r.log)
        check("SETREC: the words, and open again only for the second", got == ["on words=40x8"] + ["again"] * again, r.log[-400:])

r = run("no recording here", f"40:{M};43:{ML};140:;", 80, rec="", until=said("SHOT\t"))
if r:
    check("no rec=: the screenshot at the press, still held", lines(r, "HOTKEY") == ["HOTKEY\tkey=shot"] and r.polls < 140 and
          len(r.shots) == 1, (r.polls, r.got))

r = run("sound in bursts", f"40:{M};43:{ML};{43+HELD}:;260:{M};263:{ML};{263+HELD}:;", 263 + HELD + 10,
        env={"STUBCORE_SOUND_BURST": "6"}, until=said("REC\t"))
if r:
    g = r.recs[0] if r.recs else {"frames": [], "sound": []}
    fr = [f[0] for f in g["frames"]]
    off = [b - a for a, b in zip(fr[2:], fr[3:])]
    check("a core that hands its sound over every few frames: its frames still a frame apart",
          len(off) > 150 and max(off) < 2 * RATE / FPS and min(off) > RATE / FPS / 3, (min(off or [0]), max(off or [0])))
    s = g["sound"]
    check("and its sound whole", all(a[0] + a[1] == b[0] for a, b in zip(s, s[1:])), len(s))

r = run("frames drawn every third turn", f"40:{M};43:{ML};{43+HELD}:;200:{M};203:{ML};{203+HELD}:;", 203 + HELD + 10,
        env={"STUBCORE_DUPE": "3"}, until=said("REC\t"))
if r:
    g = whole(r, dropped=True)
    check("only new pictures are handed over", 48 <= len(g["frames"]) <= 60, len(g["frames"]))

r = run("a size that changes", f"250:{M};253:{ML};{253+HELD}:;350:{M};353:{ML};{353+HELD}:;", 353 + HELD + 10, until=said("REC\t"))
if r:
    g = whole(r)
    sizes = [tuple(f[1:3]) for f in g["frames"]]
    check("each frame is handed over at its own size", set(sizes) == {(256, 224), (512, 224)}, set(sizes))
    check("none dropped at the larger", r.saved and r.saved[2] == 0, r.saved)

r = run("a slow encoder", f"40:{M};43:{ML};{43+HELD}:;400:{M};403:{ML};{403+HELD}:;", 403 + HELD + 10, fake="slow", until=said("REC\t"))
if r:
    g = whole(r, dropped=True)
    check("the game runs at its rate", r.fps > FPS * 0.97, r.fps)
    check("frames are dropped, and said", r.saved and r.saved[2] > 200 and len(g["frames"]) + r.saved[2] in range(340, 380), r.saved)
    check("no sound is", r.saved and r.saved[3] == 0, r.saved)

r = run("an encoder that takes nothing for seconds", f"40:{M};43:{ML};{43+HELD}:;160:{M};163:{ML};{163+HELD}:;", 300, fake="stuck",
        until=said("REC\t"))
if r:
    check("the game runs at its rate, through the end of the recording too", r.fps > FPS * 0.97, r.fps)
    check("and the file is whole when it wakes", r.saved and r.saved[3] == 0 and len(r.recs) == 1, r.saved)

r = run("an encoder that dies", f"40:{M};43:{ML};{43+HELD}:;", 200, fake="dies", until=said("ERROR"))
if r:
    check("ERROR code=rec_failed, and the game goes on", len(lines(r, "ERROR\tcode=rec_failed")) == 1 and r.polls >= 200 and
          "EXIT\treason=user" in r.got, r.got)
    check("the pill goes", re.findall(r"rec pill (on|off)", r.log) == ["on", "off"], r.log[-400:])

r = run("an encoder that crashes in the middle", f"40:{M};43:{ML};{43+HELD}:;", 200, fake="crash", until=said("REC\t"))
if r:
    check("what it had is a recording, and said as one", len(lines(r, "REC\tpath=")) == 1 and not lines(r, "ERROR") and
          len(r.recs) == 1 and len(r.recs[0]["frames"]) == 30 and r.saved and r.saved[1] == 30, r.got)
    check("the pill goes, and the game goes on", re.findall(r"rec pill (on|off)", r.log) == ["on", "off"] and r.polls >= 200, r.log[-400:])

r = run("no encoder", f"40:{M};43:{ML};{43+HELD}:;", 150, rec=f"{TMP}/nothing", until=said("ERROR"))
if r: check("the same", len(lines(r, "ERROR\tcode=rec_failed")) == 1 and r.polls >= 150, r.got)

r = run("its file at 4 GB", f"40:{M};43:{ML};{43+HELD}:;", 200, fake="big", until=said("REC\t"))
if r:
    check("it ends when the encoder says so, and is saved", len(r.recs) == 1 and "ended by its file at 4 GB" in r.log, r.log[-300:])
    check("and the launcher hears why", len(lines(r, "REC\tend=size\tpath=")) == 1, r.got)

r = run("the card nearly full", f"40:{M};43:{ML};{43+HELD}:;", 200, fake="full", until=said("REC\t"))
if r:
    check("it ends when the encoder says so, and is saved", len(r.recs) == 1 and "the card nearly full" in r.log, r.log[-300:])
    check("and the launcher hears why", len(lines(r, "REC\tend=room\tpath=")) == 1, r.got)

r = run("a card with no room", f"40:{M};43:{ML};{43+HELD}:;", 200, fake="noroom", until=said("ERROR"))
if r: check("ERROR code=rec_failed with room=0, and the game goes on",
            len(lines(r, "ERROR\tcode=rec_failed\troom=0\tmsg=")) == 1 and r.polls >= 200, r.got)

r = run("the menu", f"40:{M};43:{ML};{43+HELD}:;150:{M};153:;", 220, resume=0.3, until=said("REC\t"))
if r:
    check("the menu opening ends it, and it is said once the game is back",
          len(r.recs) == 1 and "ended by a pause" in r.log and
          r.got.index("PAUSED") < [i for i, l in enumerate(r.got) if l.startswith("REC\t")][0], r.got)

r = run("the game's end", f"40:{M};43:{ML};{43+HELD}:;", 160)
if r:
    rec = [i for i, l in enumerate(r.got) if l.startswith("REC\t")]
    check("the game's end ends it: the file is there, and said, before EXIT",
          len(r.recs) == 1 and rec and rec[0] < [i for i, l in enumerate(r.got) if l.startswith("EXIT")][0], r.got)

# A core that takes 25 ms a frame: a handheld too slow for its game
r = run("a slow game", f"40:{M};43:{ML};{43+HELD}:;130:{M};133:{ML};{133+HELD}:;", 133 + HELD + 10, env={"STUBCORE_FRAME_US": "25000"}, until=said("REC\t"))
if r:
    g = whole(r)
    check("nothing is dropped, and the log says how slow the game was", r.said and r.said[1] < 75 and abs(r.said[1] - 100 * r.fps / FPS) < 6, (r.said, r.fps))

r = run("fast forward", f"40:{M};43:{ML};{43+HELD}:;130:select;133:select+r2;136:select;139:select+r2;142:;"
        f"400:select;403:select+l2;406:select;409:select+l2;412:;460:{M};463:{ML};{463+HELD}:;", 463 + HELD + 10, until=said("REC\t"))
if r:
    g = whole(r, dropped=True)
    quiet = sum(n for _, n, loud in g["sound"] if not loud)
    # 1.5x for 6 polls, then 2x: about 270 frames in half their time
    check("the fast part is silence, as long as it took", 1.5 < quiet / RATE < 3.2, quiet / RATE)
    check("the log says there was fast forward in it", r.said and r.said[2], r.said)
    check("and as fast in the file as on the screen", g["end"] / RATE < 1.3 + quiet / RATE + 1.6, g["end"] / RATE)

# The real one, where ZyperOS's check-zyrec built it: its file read back
if os.environ.get("ZYREC"):
    r = run("zyrec", f"40:{M};43:{ML};{43+HELD}:;280:{M};283:{ML};{283+HELD}:;", 283 + HELD + 10, rec=os.environ["ZYREC"], until=said("REC\t"))
    got = subprocess.run([os.environ["ZYREC_READ"], "--read", r.files[0]], capture_output=True, text=True).stdout if r.files else ""
    g = dict(x.split("=") for x in got.split())
    check("a game recorded through zyrec is a file", bool(g) and len(lines(r, "REC\t")) == 1, (got, r.got, r.log[-600:]))
    if g:
        n, v, a = int(g["frames"]), float(g["v"]), float(g["a"])
        check("the game's size, in the shape it is shown at", (g["w"], g["h"], g["sar"], g["cover"]) == ("256", "224", "7:6", "256x224"), got)
        check("every frame, as the game drew them: none longer than two", r.saved[2] == 0 and abs(n - 240) <= 4 and float(g["longest"]) < 2.5 / FPS, (r.saved, got))
        # Its processor's time and not the clock's: that is what says it keeps up
        check("and quick enough to keep up: under half of the time it records", r.cpu is not None and r.cpu < 2.0, r.cpu)
        check("four seconds, picture and sound the same within 50 ms", abs(v - 240 / FPS) < 0.1 and abs(v - a) < 0.05, got)
        left = [f for f in os.listdir(os.path.dirname(r.files[0])) if f.startswith(".")]
        check("and nothing beside it", not left, left)

if fails:
    print(f"FAIL: {len(fails)} recording check(s)")
    sys.exit(1)
print("ok: a recording is the game's own frames and sound, and the game never waits for it")
