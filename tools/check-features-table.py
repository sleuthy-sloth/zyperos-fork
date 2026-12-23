#!/usr/bin/env python3
"""Check the Control Room's feature table under a pointer, the keyboard and a finger.

python3 tools/check-features-table.py [--chrome PATH]      make check-features-table

Draws the Features panel from docs/feature-matrix.json with no Board behind
it (portal/tools/features-still.mjs) and opens it in headless Chrome, with
real input (no window). With every feature shown: a cell pointed at marks its
own row and its own handheld's name and no other, the column's band is as
wide as the cell, the label names the handheld and the feature, stays in the
table and covers neither the cell nor its row; no row changes its height; at
the table's end the handhelds' names are still on screen. A cell that takes
the keyboard's focus has the same marks, and a press still opens its row.
When the page puts its new content in place, as it does each minute, the
table is there again at once at its height, and is not asked for again. A
finger's press opens the row and marks the cell, a second press closes the
row and takes the marks back, and a press outside takes the marks back and
leaves the row open.
"""
import argparse
import importlib.util
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("site_devices", ROOT / "tools/check-site-devices.py")
site = importlib.util.module_from_spec(spec)
spec.loader.exec_module(site)

LOOK = r"""window.fLook = (b, how) => {
  const P = [], mx = document.querySelector('.fmany .fmx'), t = mx.querySelector('table'), tip = mx.querySelector('.ftip'), band = mx.querySelector('.fband');
  const rows = [...t.querySelectorAll('tr.frow')], cols = [...t.querySelectorAll('thead .fcol')], at = [...t.querySelectorAll('.fat')];
  if (!b) {
    if (rows.length || cols.length || at.length || tip || band) P.push(`${how}: marks are left with no cell chosen`);
    return P;
  }
  const row = b.closest('tr'), head = t.tHead.rows[0].cells[b.parentNode.cellIndex];
  const feature = row.querySelector('.fn').textContent, hand = head.querySelector('.fh span:last-child').textContent, name = `${hand} / ${feature}`;
  if (rows.length !== 1 || rows[0] !== row) P.push(`${how}, ${name}: the row marked is ${rows.map(r => r.cells[0].textContent).join(' + ') || 'none'}`);
  if (cols.length !== 1 || cols[0] !== head || head.querySelector('.fh').dataset.hand !== b.dataset.cell) P.push(`${how}, ${name}: the handheld marked is ${cols.map(h => h.textContent).join(' + ') || 'none'}`);
  if (at.length !== 1 || at[0] !== b) P.push(`${how}, ${name}: the cell outlined is not it`);
  if (!tip || !band) { P.push(`${how}, ${name}: no label or no band`); return P; }
  const r = b.parentNode.getBoundingClientRect(), bd = band.getBoundingClientRect(), l = tip.getBoundingClientRect(), o = mx.getBoundingClientRect(), line = row.getBoundingClientRect();
  if (Math.abs(bd.left - r.left) > 1 || Math.abs(bd.width - r.width) > 1) P.push(`${how}, ${name}: the column's band is at ${bd.left}+${bd.width}, the cell at ${r.left}+${r.width}`);
  if (![hand, feature].every(w => tip.textContent.includes(w)) || tip.children.length < 2 || !tip.children[1].textContent.trim()) P.push(`${how}, ${name}: the label says "${tip.textContent}"`);
  if (l.left < o.left || l.right > o.right || l.top < o.top || l.bottom > o.bottom) P.push(`${how}, ${name}: the label leaves the table`);
  if (l.bottom > line.top && l.top < line.bottom) P.push(`${how}, ${name}: the label covers the cell's row`);
  if (b.getAttribute('aria-describedby') !== tip.id) P.push(`${how}, ${name}: the cell does not name the label as its description`);
  return P;
};
window.fCells = () => { const rows = [...document.querySelectorAll('.fmany tbody tr')].filter(r => r.querySelector('.fcell'));
  const of = (y, x) => { const c = rows[y].querySelectorAll('.fcell'); return c[x < 0 ? c.length + x : x]; };
  return [of(0, 0), of(rows.length >> 1, 5), of(rows.length - 1, -1)]; };"""


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--chrome", default=site.shots_tool.CHROME)
    a = ap.parse_args()
    if not Path(a.chrome).is_file():
        sys.exit(f"check-features-table: no Chrome at {a.chrome} (--chrome)")
    problems = []
    with tempfile.TemporaryDirectory(prefix="zyperos-features-table-") as temporary:
        out = Path(temporary) / "page"
        out.mkdir()
        shutil.copytree(ROOT / "portal/public/board", out / "board")
        still = subprocess.run(["node", "tools/features-still.mjs", str(out / "index.html")], cwd=ROOT / "portal", text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if still.returncode:
            sys.exit(f"check-features-table: the panel is not drawn:\n{still.stdout[-2000:]}")
        server = site.serve(out)
        browser, dt = site.chrome_session(a.chrome, Path(temporary) / "chrome")

        def js(expression):
            got = dt.call("Runtime.evaluate", returnByValue=True, awaitPromise=True, expression=expression)
            if "exceptionDetails" in got:
                raise RuntimeError(f"{expression[:80]}: {got['exceptionDetails'].get('exception', {}).get('description', got['exceptionDetails'])}")
            return got["result"].get("value")

        def open_page(width, height, touch):
            dt.call("Emulation.setDeviceMetricsOverride", width=width, height=height, deviceScaleFactor=1, mobile=touch)
            dt.call("Emulation.setTouchEmulationEnabled", enabled=touch)
            dt.call("Page.navigate", url=f"http://127.0.0.1:{server.server_port}/?check={width}{'t' if touch else ''}")
            for _ in range(200):
                if js("document.readyState") == "complete" and js("!!document.querySelector('.fmx.fstick')"):
                    break
                time.sleep(0.1)
            js(LOOK)
            js("document.querySelector('.frest [data-show=\"all\"]').click()")

        def middle(cell):
            return js(f"(() => {{ const c = {cell}; c.scrollIntoView({{ block: 'center', behavior: 'instant' }}); const r = c.getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2]; }})()")

        def tap(x, y):
            dt.call("Input.dispatchTouchEvent", type="touchStart", touchPoints=[{"x": x, "y": y}])
            dt.call("Input.dispatchTouchEvent", type="touchEnd", touchPoints=[])
            time.sleep(0.4)

        try:
            dt.call("Page.enable")
            dt.call("Page.addScriptToEvaluateOnNewDocument", source=site.WATCH)
            dt.call("Emulation.setEmulatedMedia", features=[{"name": "prefers-reduced-motion", "value": "reduce"}])

            # A computer: the pointer, then the keyboard
            open_page(1400, 800, False)
            heights = "JSON.stringify([...document.querySelectorAll('.fmany tr')].map(r => r.offsetHeight))"
            before = js(heights)
            for i in range(3):
                x, y = middle(f"fCells()[{i}]")
                dt.call("Input.dispatchMouseEvent", type="mouseMoved", x=x - 2, y=y - 2)
                dt.call("Input.dispatchMouseEvent", type="mouseMoved", x=x, y=y)
                time.sleep(0.1)
                problems += js(f"fLook(fCells()[{i}], 'pointer')")
                if js(heights) != before:
                    problems.append(f"pointer, cell {i}: a row changed its height")
            names = js("(() => { const r = document.querySelector('.fmany thead .fcol .fh span:last-child').getBoundingClientRect(); return [r.top, r.bottom]; })()")
            if not (names[0] >= 0 and names[1] < 200):
                problems.append(f"at the table's end the handhelds' names are not on screen (the name is at {names[0]} to {names[1]})")
            dt.call("Input.dispatchMouseEvent", type="mouseMoved", x=3, y=3)
            time.sleep(0.1)
            problems += js("fLook(null, 'pointer gone')")
            js("fCells()[1].focus()")
            problems += js("fLook(document.activeElement, 'keyboard')")
            for kind in ("rawKeyDown", "char", "keyUp"):
                dt.call("Input.dispatchKeyEvent", type=kind, key="Enter", code="Enter", windowsVirtualKeyCode=13, text="\r")
            time.sleep(0.4)
            if js("document.querySelectorAll('.fmany tr.fx').length") != 1 or not js("document.activeElement.classList.contains('on')"):
                problems.append("keyboard: Enter on a cell did not open its row")
            problems += js("fLook(document.activeElement, 'keyboard, its row open')")

            # The page's own read of itself: the frame comes empty, and the table is in it again with no new ask
            asked = "performance.getEntriesByType('resource').filter(e => e.name.includes('features.json')).length"
            before_swap = js(f"[{asked}, document.getElementById('features').offsetHeight, document.querySelectorAll('.fmany tr.fx').length]")
            js("(() => { const cr = document.getElementById('cr'), f = document.getElementById('features').cloneNode(true); f.querySelector('.fbody').innerHTML = ''; f.querySelector('.fhd p').textContent = ''; cr.innerHTML = f.outerHTML; window.fEmpty = document.getElementById('features').offsetHeight; })()")
            time.sleep(0.3)
            after_swap = js(f"[{asked}, document.getElementById('features').offsetHeight, document.querySelectorAll('.fmany tr.fx').length]")
            if after_swap != before_swap:
                problems.append(f"the page's new content: the table was asked for {after_swap[0]} times (was {before_swap[0]}), is {after_swap[1]} high (was {before_swap[1]}), {after_swap[2]} rows open (was {before_swap[2]})")
            if js("window.fEmpty") != before_swap[1]:
                problems.append(f"the empty frame is {js('window.fEmpty')} high, the table was {before_swap[1]}: the page would move")

            # A tablet: a finger (a phone has one handheld at a time, and no table)
            open_page(1024, 768, True)
            x, y = middle("fCells()[1]")
            tap(x, y)
            if js("document.querySelectorAll('.fmany tr.fx').length") != 1:
                problems.append("finger: a press did not open the cell's row")
            problems += js("fLook(document.querySelector('.fmany .fcell.on'), 'finger')")
            x, y = middle("document.querySelector('.fmany .fcell.on')")
            tap(x, y)
            if js("document.querySelectorAll('.fmany tr.fx').length") != 0:
                problems.append("finger: a second press did not close the row")
            problems += js("fLook(null, 'second press')")
            x, y = middle("fCells()[1]")
            tap(x, y)
            x, y = middle("document.querySelector('.fhd h2')")
            tap(x, y)
            if js("document.querySelectorAll('.fmany tr.fx').length") != 1:
                problems.append("finger: a press outside closed the row")
            problems += js("fLook(null, 'press outside')")
            problems += js("window.__errs")
        finally:
            browser.terminate()
            browser.wait(timeout=10)
            server.shutdown()
    for p in problems:
        print("check-features-table:", p)
    if problems:
        sys.exit(1)
    print("check-features-table: a cell under the pointer, the keyboard and a finger marks its own row and handheld, the label stays in the table, the names stay on screen, a press opens its row as before")


if __name__ == "__main__":
    main()
