"""The PSP's Frame Rate on Auto, end to end against the stub core.

The rule by itself is test/framerate_test.c's. Here it is in the frame loop:
the stub as ZyperOS's PPSSPP (STUBCORE_RATE: what a picture costs drawn and
left out, from each of the game's refreshes on) asks Diatom for diatom_rate
(src/diatom_rate.h) and holds itself at 30 as Diatom says. On Diatom's test
clock (port/desktop.c), so minutes of play take seconds and every machine
sees the same frames. The GPU's time comes from a /proc made here
(src/gpubusy.h), or is not known.

Over each change: the game's speed, by the refreshes it ran against the
clock, and its sound, by what the port refused and what ran dry.

Needs build/desktop (diatom and stubcore.so) and SKIPS without it, as
check-hotkeys does. SDL's dummy drivers: no window, no sound.

    python3 test/framerate.py
"""
import os, re, shutil, socket, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = f"{ROOT}/build/desktop/diatom"
STUB = f"{ROOT}/build/desktop/stubcore.so"
if not (os.path.exists(BIN) and os.path.exists(STUB)):
    print("skipped: no build/desktop/diatom and stubcore.so (make; make stub)")
    sys.exit(0)

TMP = tempfile.mkdtemp(prefix="diatom-framerate-")
fails = []
def check(name, ok, got=None):
    print(("  ok   " if ok else "  FAIL ") + name + ("" if ok else f"\n         got  {got}"))
    if not ok: fails.append(name)

FPS = 59.7275          # the stub's
def at(s): return int(s * FPS)

# A game's pictures, (kind, us drawn, us left out). A fight at 60 takes 21 ms
# a picture and 13 ms one left out: 0.8x with every one drawn
FIGHT, EASY = (60, 21000, 13000), (60, 9000, 5000)
MIDDLE = (60, 15000, 6000)          # keeps 60, with no room to spare
FILM, OWN30 = (30, 3000, 2000), (30, 40000, 12000)

def gpu_root():
    """A /proc with a GPU that has counted a little and works no more"""
    r = f"{TMP}/gpu"
    if not os.path.exists(r):
        os.makedirs(f"{r}/proc/self/fd"); os.makedirs(f"{r}/proc/self/fdinfo")
        os.symlink("/dev/dri/renderD128", f"{r}/proc/self/fd/5")
        with open(f"{r}/proc/self/fdinfo/5", "w") as f:
            f.write("drm-client-id:\t1\ndrm-engine-fragment:\t1000000 ns\n")
    return r
gpu_root()

class Game:
    """One game on the test clock: `plan` is (second it starts, picture)...,
    until the game ran `secs`. `acts`: (second, lines to send)..., sent as the
    game gets there by its log. `gpu`: whether the kernel says its time."""
    def __init__(self, tag, plan, secs, start="", acts=(), gpu=True, own=False, ask=True):
        sock, self.log, out = f"{TMP}/{tag}.sock", f"{TMP}/{tag}.log", f"{TMP}/{tag}.out"
        rate = ",".join(f"{at(s)}:{k}:{d}:{u}" for s, (k, d, u) in plan)
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                   SDL_AUDIODRIVER="dummy", DIATOM_TEST_CLOCK="0", STUBCORE_NAME="PPSSPP",
                   STUBCORE_SKIPPABLE="1", STUBCORE_RATE=rate, STUBCORE_RATE_LOG=self.log,
                   DIATOM_TEST_ROOT=gpu_root() if gpu else f"{TMP}/none")
        if own: env["STUBCORE_RATE_OWN"] = "1"
        save = f"{TMP}/{tag}"; os.makedirs(save)
        with open(out, "w") as f:
            p = subprocess.Popen([BIN, "--socket", sock, "--save", save, "--system", save],
                                 env=env, stdout=f, stderr=subprocess.STDOUT)
        end = time.monotonic() + 30
        while not os.path.exists(sock) and time.monotonic() < end: time.sleep(0.05)
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.s.connect(sock); self.s.settimeout(0.02)
        self.said = b""
        self.send(f"RUN\tcore={STUB}\tframeskip=late{start}")
        acts = list(acts)
        end = time.monotonic() + 240
        while time.monotonic() < end and p.poll() is None:
            self.hear()
            now = self.period()
            while acts and now >= at(acts[0][0]):
                for line in acts.pop(0)[1]:
                    if callable(line): line(self)
                    else: self.send(line)
            if now >= at(secs): break
        self.send("STOP")
        end = time.monotonic() + 60
        while time.monotonic() < end and "frames in" not in open(out, errors="replace").read(): self.hear()
        self.send("QUIT")
        try: p.wait(60)
        except subprocess.TimeoutExpired: p.kill()
        self.hear()
        self.out = open(out, errors="replace").read()
        self.rows = [(int(a), int(b), c, int(d)) for a, b, c, d in
                     (l.split() for l in open(self.log) if l.count(" ") == 3)]
        self.changes = [(int(a), int(b), int(c), d) for a, b, c, d in
                        re.findall(r"frame rate: at (\d+) s, from (\d+) to (\d+): (.*)", self.out)]
        self.told = re.findall(r"RATE\tfps=(\d+)", self.said.decode(errors="replace"))

    def send(self, line): self.s.sendall(line.encode() + b"\n")
    def hear(self):
        try:
            got = self.s.recv(65536)
            if not got: time.sleep(0.02)
            self.said += got
        except (TimeoutError, OSError): pass
    def wait_for(self, what, secs=30):
        end = time.monotonic() + secs
        while what not in self.said and time.monotonic() < end: self.hear()
        return what in self.said
    def period(self):
        try:
            with open(self.log, "rb") as f:
                f.seek(0, 2); f.seek(max(0, f.tell() - 200))
                return int(f.read().split(b"\n")[-2].split()[0])
        except (OSError, IndexError, ValueError): return 0
    def part(self, a, b): return [r for r in self.rows if at(a) <= r[0] < at(b)]
    def rates(self): return [c[2] for c in self.changes]

def menu(g):
    """The menu opened, and closed after a moment"""
    n = g.said.count(b"PAUSED")
    g.send("PAUSE")
    end = time.monotonic() + 30
    while g.said.count(b"PAUSED") == n and time.monotonic() < end: g.hear()
    g.send("RESUME")

STATE = f"{TMP}/a.state"
GAMES = {
    "fight":  dict(plan=[(0, EASY), (20, FIGHT)], secs=60),
    "own":    dict(plan=[(0, EASY), (20, FIGHT)], secs=60, own=True),
    "climb":  dict(plan=[(0, EASY)], secs=90, start="\tframerate=30"),
    "failed": dict(plan=[(0, EASY), (75, FIGHT), (110, EASY)], secs=260, start="\tframerate=30"),
    "nogpu":  dict(plan=[(0, EASY)], secs=120, start="\tframerate=30", gpu=False),
    "middle": dict(plan=[(0, MIDDLE)], secs=120),
    "film":   dict(plan=[(0, FIGHT), (30, FILM), (60, FIGHT)], secs=90),
    "own30":  dict(plan=[(0, OWN30)], secs=60),
    "menu":   dict(plan=[(0, EASY), (20, FIGHT)], secs=60,
                   acts=[(t, [menu]) for t in (15, 22, 24, 26, 45)]),
    "states": dict(plan=[(0, EASY), (10, FIGHT)], secs=50,
                   acts=[(5, [f"SAVE\tpath={STATE}"]), (12, [f"SAVE\tpath={STATE}.b"]),
                         (40, [f"SAVE\tpath={STATE}.c"])]),
    "fast":   dict(plan=[(0, EASY)], secs=60, acts=[(10, ["SETFFWD\ton=1"]), (40, ["SETFFWD\ton=0"])]),
    "sleep":  dict(plan=[(0, EASY), (10, (60, 9000000, 0)), (10.02, EASY)], secs=40),
}
with ThreadPoolExecutor(4) as pool:
    G = dict(zip(GAMES, pool.map(lambda k: Game(k, **GAMES[k]), GAMES)))

g = G["fight"]
check("a game that cannot keep 60 goes to 30, once", g.rates() == [30], g.changes)
check("within ten seconds of play", g.changes and 23 <= g.changes[0][0] <= 36, g.changes)
check("the log says when, from what, to what and why",
      g.changes and g.changes[0][1] == 60 and len(g.changes[0][3]) > 10, g.changes)
check("the launcher is told, once", g.told == ["30"], g.told)
last = g.part(45, 60)
check("at 30: every second picture left out for the limit, none by the late skip",
      last and all(r[1:] == (2, "l", 1) for r in last), last[-6:])
g = G["own"]
check("God of War goes to 30 by its own wait", g.rates() == [30] and
      all(r[1:] == (2, "-", 1) for r in g.part(45, 60)) and g.part(45, 60), g.changes)
g = G["climb"]
check("started at 30: no picture at 60 before the climb", g.rows and all(r[3] == 1 for r in g.part(0, 60)), g.rows[:4])
check("a minute of room: up to 60, told", g.rates() == [60] and g.told == ["60"] and 60 <= g.changes[0][0] <= 70, g.changes)
check("after the climb every picture is drawn", g.part(80, 90) and all(r[1:] == (1, "-", 0) for r in g.part(80, 90)),
      g.part(80, 90)[-4:])
g = G["failed"]
check("a climb that fails goes back, and there is no other", g.rates() == [60, 30], g.changes)
check("the GPU's time not known: no climb", G["nogpu"].rates() == [], G["nogpu"].changes)
check("a game that keeps 60 stays there", G["middle"].rates() == [], G["middle"].changes)
g = G["film"]
film = g.part(35, 58)
check("a film in a game held at 30 keeps every picture", g.rates()[:1] == [30] and film and
      all(r[1:3] == (2, "-") for r in film), film[:5])
check("the film changes nothing", g.rates() == [30], g.changes)
check("a game that shows 30 by itself and is slow is not held", G["own30"].rates() == [], G["own30"].changes)
g = G["menu"]
check("the menu opened and closed five times: one change", g.rates() == [30] and
      g.said.count(b"PAUSED") == 5, (g.changes, g.said.count(b"PAUSED")))
check("held at 30 after the menu too", g.part(48, 60) and all(r[3] == 1 for r in g.part(48, 60)), g.part(48, 60)[:4])
g = G["states"]
check("states saved: one change, and each saved", g.rates() == [30] and g.said.count(b"SAVED\t") == 3,
      (g.changes, g.said.count(b"SAVED\t")))
check("fast forward changes nothing", G["fast"].rates() == [] and "more frames fast" in G["fast"].out, G["fast"].changes)
check("nine seconds asleep in one turn change nothing", G["sleep"].rates() == [], G["sleep"].changes)

# A state loaded a few seconds into a fight: what was judged before is dropped
g = Game("load", plan=[(0, FIGHT)], secs=30, acts=[(6, [f"LOAD\tpath={STATE}"])])
base = Game("noload", plan=[(0, FIGHT)], secs=30)
check("a state loaded starts the judging again", g.said.count(b"LOADED") == 1 and base.changes and g.changes and
      g.changes[0][0] >= base.changes[0][0] + 3, (g.changes, base.changes))

# Sound and speed over a change: nothing the port refused, a queue that never
# ran dry, and the game's own refreshes against the clock
def whole(g):
    secs = float(re.search(r"frames in ([\d.]+)s", g.out).group(1))
    return (int(re.search(r"audio dropped (\d+)", g.out).group(1)),
            int(re.search(r"audio queued min (\d+)", g.out).group(1)),
            sum(r[1] for r in g.rows) / FPS / secs)
for name, what in (("climb", "up to 60"), ("own", "down to 30, by the game's own wait"), ("fight", "down to 30")):
    dropped, least, speed = whole(G[name])
    check(f"{what}: no sound dropped, none missing", dropped == 0 and least > 0, (dropped, least))
    check(f"{what}: the game's speed is whole", speed > (0.995 if name == "climb" else 0.97), round(speed, 4))

shutil.rmtree(TMP, ignore_errors=True)
if fails:
    print(f"{len(fails)} failed")
    sys.exit(1)
print("ok: Frame Rate's Auto in the frame loop, on the test clock")
