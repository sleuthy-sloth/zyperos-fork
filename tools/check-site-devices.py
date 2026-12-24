#!/usr/bin/env python3
"""Check that zyperos.com takes any number of handhelds from site/devices.json.

python3 tools/check-site-devices.py [--shots DIR] [--chrome PATH]

Builds the site twice with made-up handhelds added to the real list (one,
then three), with no other change to the page, and
opens each build in headless Chrome at a computer's width (1440) and a
phone's (375). It fails on a script or console error, a picture that does not
load, any sideways scroll, a name under the hero's handheld that does not fit,
the hero's words over its handhelds, a card or a poster missing for a
handheld, or a choice the page does not follow: R1 in the hero's legend must
bring each handheld to the middle of the fan with its title and "In testing"
for a test handheld, and put it in Player 2's demo (drawn there: its poster,
or its own model once loaded) and in the music section,
its captures in the tour in its screen's shape, its own words wherever the
page has them (no element or mark for another handheld shown), and its id in
the address (?device=, none for the first); and ?device=<id> must open the
page on it, in the middle of the fan. The Board's live picture and its
community numbers are served by the check (the Board is another program); the
numbers must fill the buttons under the title. --shots keeps a picture of
each hero. The made-up handhelds reuse the Brick's model and captures (one of
them a test handheld): they test the page, not a device.
"""
import argparse
import base64
import copy
import functools
import http.server
import importlib.util
import json
import os
import socket
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("readme_shots", ROOT / "tools/readme-shots.py")
shots_tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(shots_tool)
DevTools = shots_tool.DevTools
end_chrome = shots_tool.end_chrome

FAKE_NAMES = [("testone", "Test Handheld One", "Test One", [80, 128]),
              ("testtwo", "Test Two", "Test Two", [58, 92]),
              ("testthree", "Test Handheld Three XL", "Three", [96, 150])]

# Errors as the page meets them: scripts, the console, pictures and files
WATCH = """window.__errs = [];
addEventListener('error', e => __errs.push(e.message ? 'script: ' + e.message
  : 'load: ' + (e.target && (e.target.currentSrc || e.target.src || e.target.href))), true);
addEventListener('unhandledrejection', e => __errs.push('promise: ' + e.reason));
const __ce = console.error; console.error = (...a) => { __errs.push('console: ' + a.join(' ')); __ce.apply(console, a); };"""

# The page's own checks, in the page; a list of problems
CHECK = r"""(async () => {
  const P = [], wait = ms => new Promise(r => setTimeout(r, ms));
  const shown = e => e && getComputedStyle(e).display !== 'none' && e.getClientRects().length > 0;
  if (scrollY > 0) P.push(`the page opened scrolled to ${scrollY}, not its top`);
  const W = innerWidth, data = JSON.parse(document.querySelector('#device-data').textContent).devices;
  if (document.documentElement.scrollWidth > W) P.push(`sideways scroll: ${document.documentElement.scrollWidth} > ${W}`);
  const items = [...document.querySelectorAll('.hero-fan .fan-item')];
  if (items.length !== data.length) P.push(`${items.length} posters in the hero for ${data.length} handhelds`);
  const cards = [...document.querySelectorAll('.hh-grid .hh-card')];
  if (cards.length !== data.length) P.push(`${cards.length} cards in Made for yours for ${data.length} handhelds`);
  const order = items.map(el => data.find(d => d.id === el.dataset.model));
  if (!shown(document.querySelector('.hero-flow .legend'))) P.push("the hero's legend is not shown");
  const copyBox = document.querySelector('.hero-copy').getBoundingClientRect();
  const product = document.querySelector('.hero-fan').getBoundingClientRect();
  const overlap = Math.min(copyBox.right, product.right) - Math.max(copyBox.left, product.left) > 1
               && Math.min(copyBox.bottom, product.bottom) - Math.max(copyBox.top, product.top) > 1;
  if (overlap) P.push("the hero's words and its handhelds overlap");
  const stars = document.querySelector('.cta [data-count="stars"]');
  if (!stars || stars.textContent !== '93' || stars.closest('.count').hidden) P.push(`the GitHub button's number is ${stars ? JSON.stringify(stars.textContent) : 'missing'}`);
  for (const button of document.querySelectorAll('.cta .button')) {
    const r = button.getBoundingClientRect();
    if ([...button.querySelectorAll('*')].some(c => c.getBoundingClientRect().right > r.right + 0.5)) P.push(`a button's content runs out of it: ${button.textContent.trim()}`);
  }
  // Player 2's handheld loads its model once the section is near: look at it
  // once, so each choice below must move that model to the chosen handheld
  document.querySelector('#player-two').scrollIntoView({ block: 'center' });
  await wait(1500);
  scrollTo(0, 0);
  await wait(300);
  const next = document.querySelector('.hero-next');
  const middle = () => items.find(el => el.dataset.o === '0')?.dataset.model;
  let at = order.findIndex(d => d.id === middle());
  for (let k = 0; k < order.length; k++) {
    const d = order[(at + 1 + k) % order.length];
    const y = scrollY;
    next.click();
    await wait(700);
    if (scrollY !== y) P.push(`${d.id}: choosing it scrolled the page`);
    if (middle() !== d.id) { P.push(`${d.id}: R1 put ${middle()} in the middle`); continue; }
    if (document.documentElement.dataset.device !== d.id) P.push(`${d.id}: the page follows ${document.documentElement.dataset.device}`);
    const name = document.querySelector('.hero-name b');
    if (name.textContent !== d.title) P.push(`${d.id}: the hero names ${name.textContent}`);
    if (name.scrollWidth > name.clientWidth + 1) P.push(`${d.id}: its name does not fit under the hero`);
    if (Boolean(document.querySelector('.hero-test')) !== Boolean(d.test)) P.push(`${d.id}: the hero ${d.test ? 'does not say' : 'says'} In testing`);
    const tour = document.querySelector('#tour-image').getAttribute('src');
    if (d.captures && !tour.startsWith(`img/${d.captures}/`)) P.push(`${d.id}: the tour shows ${tour}`);
    if (document.documentElement.scrollWidth > W) P.push(`${d.id}: sideways scroll`);
    const address = new URLSearchParams(location.search).get('device');
    if (address !== (d === data[0] ? null : d.id)) P.push(`${d.id}: the address says ?device=${address}`);
    const marks = [...document.querySelectorAll('.not-yet')]
      .filter(e => !e.dataset.devices.split(' ').includes(d.id) && getComputedStyle(e).display !== 'none');
    if (marks.length) P.push(`${d.id}: another handheld's mark shown: ${marks[0].textContent}`);
    const others = [...document.querySelectorAll('[data-for]')]
      .filter(e => !e.dataset.for.split(' ').includes(d.id) && getComputedStyle(e).display !== 'none');
    if (others.length) P.push(`${d.id}: another handheld's part shown: ${others.slice(0, 3).map(e => e.dataset.for + ' ' + e.className + ' ' + e.textContent.trim().slice(0, 40)).join(' | ')}`);
    for (const [what, selector] of [['Player 2', '.p2-device'], ['the music section', '.music-device']]) {
      const own = [...document.querySelectorAll(selector)].filter(e => getComputedStyle(e).display !== 'none');
      if (own.length !== 1 || own[0].dataset.for !== d.id) P.push(`${d.id}: ${what} shows ${own.map(e => e.dataset.for).join(',') || 'nothing'}`);
    }
    // ... and draws it there: its poster, or its own model once ready
    const p2 = document.querySelector(`.p2-device[data-model="${d.id}"]`);
    const p2Poster = p2 && getComputedStyle(p2.querySelector('.p2-model-poster')).visibility === 'visible';
    const p2Model = p2 && document.querySelector('.p2-handheld').dataset.p2Model === 'ready' && !p2.querySelector('[data-p2-model-view]').hasAttribute('aria-hidden');
    if (!p2Poster && !p2Model) P.push(`${d.id}: Player 2 draws no handheld (no poster, and its model is not the one loaded)`);
    const frame = document.querySelector('#tour-image').getBoundingClientRect();
    if (Math.abs(frame.width / frame.height - d.screen[0] / d.screen[1]) > 0.02) P.push(`${d.id}: the tour's frame is ${frame.width}x${frame.height}, not its screen's shape ${d.screen.join('x')}`);
  }
  await wait(500);
  return P.concat(window.__errs);
})()"""


def fakes(count):
    real = json.loads((ROOT / "site/devices.json").read_text())
    brick = next(d for d in real["devices"] if d["id"] == "brick")
    for ident, name, short, size in FAKE_NAMES[:count]:
        d = copy.deepcopy(brick)
        d.update(id=ident, name=name, short=short, size_mm=size, lines={},
                 hidden_systems=["PSP"], hidden_note="one comes later.",
                 missing={"player2": None},
                 home={"line": "Made up, for this check, with a line long enough to wrap"}, test=ident == "testtwo")
        d.pop("page", None)
        real["devices"].append(d)
    return real


# The Board is another program (portal/): the check serves its live picture
# and its community numbers as it would
COMMUNITY = json.dumps({"cards": "3.7k", "discord": 379, "stars": 93, "contributors": 10, "at": 0}).encode()


class Server(http.server.ThreadingHTTPServer):
    # Python lets five connections wait to be taken. Chrome opens six at once,
    # each picture a new one, and macOS resets a connection past the line's end:
    # the picture then does not load. As long a line as the system gives.
    request_queue_size = socket.SOMAXCONN


def serve(folder):
    class Quiet(http.server.SimpleHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def do_GET(self):
            path = self.path.split("?")[0]
            if path == "/board/community.json":
                body, kind = COMMUNITY, "application/json"
            elif path.startswith("/board/") and path.endswith(".png"):
                body, kind = (ROOT / "design/brand/board-card.png").read_bytes(), "image/png"
            else:
                return super().do_GET()
            self.send_response(200)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
    server = Server(("127.0.0.1", 0), functools.partial(Quiet, directory=str(folder)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


def chrome_session(chrome, profile):
    browser = subprocess.Popen([chrome, "--headless=new", "--remote-debugging-port=0", f"--user-data-dir={profile}",
                                "--no-first-run", "--no-default-browser-check", "--hide-scrollbars",
                                "--disable-background-networking", "--disable-component-update", "--disable-sync",
                                "--no-pings", "about:blank"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(100):
        port_file = profile / "DevToolsActivePort"
        if port_file.is_file() and port_file.read_text().strip():
            break
        time.sleep(0.1)
    debug = (profile / "DevToolsActivePort").read_text().split()[0]
    target = next(t for t in json.load(urllib.request.urlopen(f"http://127.0.0.1:{debug}/json/list")) if t["type"] == "page")
    return browser, DevTools(target["webSocketDebuggerUrl"])


def run(chrome, extra, shots):
    problems = []
    with tempfile.TemporaryDirectory(prefix="zyperos-devices-") as temporary:
        base = Path(temporary)
        listed = fakes(extra)
        count = len(listed["devices"])
        (base / "devices.json").write_text(json.dumps(listed))
        out = base / "site"
        build = subprocess.run(["sh", str(ROOT / "mk/site.sh"), str(out)], cwd=ROOT, text=True,
                               env={**os.environ, "SITE_DEVICES": str(base / "devices.json")},
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if build.returncode:
            return [f"{count} handhelds: the site does not build:\n{build.stdout[-2000:]}"]
        server = serve(out)
        browser, dt = chrome_session(chrome, base / "chrome")
        try:
            dt.call("Page.enable")
            dt.call("Page.addScriptToEvaluateOnNewDocument", source=WATCH)
            dt.call("Emulation.setEmulatedMedia", features=[{"name": "prefers-color-scheme", "value": "light"},
                                                           {"name": "prefers-reduced-motion", "value": "reduce"}])
            for width, height, phone in ((1440, 900, False), (375, 812, True)):
                dt.call("Emulation.setDeviceMetricsOverride", width=width, height=height, deviceScaleFactor=1, mobile=phone)
                dt.call("Page.navigate", url=f"http://127.0.0.1:{server.server_port}/?check={width}")
                for _ in range(200):
                    state = dt.call("Runtime.evaluate", returnByValue=True, expression="document.readyState")
                    if state.get("result", {}).get("value") == "complete":
                        break
                    time.sleep(0.1)
                time.sleep(2.5)
                if shots:
                    clip = dt.call("Runtime.evaluate", returnByValue=True, expression=
                                   "(() => { const r = document.querySelector('.hero').getBoundingClientRect(); return r.bottom + scrollY; })()")["result"]["value"]
                    dt.call("Emulation.setDeviceMetricsOverride", width=width, height=int(clip) + 10, deviceScaleFactor=1, mobile=phone)
                    time.sleep(0.8)
                    shot = dt.call("Page.captureScreenshot", format="png")["data"]
                    Path(shots, f"hero-{count}-{width}.png").write_bytes(base64.b64decode(shot))
                    dt.call("Emulation.setDeviceMetricsOverride", width=width, height=height, deviceScaleFactor=1, mobile=phone)
                    time.sleep(0.3)
                found = dt.call("Runtime.evaluate", returnByValue=True, awaitPromise=True, expression=CHECK)
                if "exceptionDetails" in found:
                    problems.append(f"{count} handhelds at {width}: the check itself failed: {found['exceptionDetails']}")
                    continue
                problems += [f"{count} handhelds at {width}: {p}" for p in found["result"]["value"]]
                # A link with ?device= opens the page on that handheld
                last = listed["devices"][-1]["id"]
                dt.call("Page.navigate", url=f"http://127.0.0.1:{server.server_port}/?device={last}&check={width}")
                time.sleep(2.5)
                opened = dt.call("Runtime.evaluate", returnByValue=True, expression=
                                 "document.querySelector('.fan-item[data-o=\"0\"]')?.dataset.model === document.documentElement.dataset.device"
                                 " && document.documentElement.dataset.device")["result"].get("value")
                if opened != last:
                    problems.append(f"{count} handhelds at {width}: ?device={last} opened {opened}")
        finally:
            end_chrome(browser, base / "chrome")
            server.shutdown()
    return problems


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--shots", type=Path, help="keep a picture of each hero here")
    ap.add_argument("--chrome", default=shots_tool.CHROME)
    a = ap.parse_args()
    if not Path(a.chrome).is_file():
        sys.exit(f"check-site-devices: no Chrome at {a.chrome} (--chrome)")
    if a.shots:
        a.shots.mkdir(parents=True, exist_ok=True)
    problems = run(a.chrome, 1, a.shots) + run(a.chrome, 3, a.shots)
    for p in problems:
        print("check-site-devices:", p)
    if problems:
        sys.exit(1)
    real = len(fakes(0)["devices"])
    print(f"check-site-devices: {real + 1} and {real + 3} handhelds, at 1440 and 375, every choice followed, no error")


if __name__ == "__main__":
    main()
