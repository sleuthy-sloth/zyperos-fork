#!/usr/bin/env python3
"""Check the Devices page's table under a pointer, the keyboard and a finger.

python3 tools/check-devices-table.py [--chrome PATH]      make check-devices-table

Builds the site and opens /handhelds/ in headless Chrome, with real input
(no window). With every handheld shown, at a computer's width: the table fits
its frame; a cell pointed at marks its own row and its own handheld's name and
no other, the column's band is as wide as the cell, the label names the
handheld, the feature and the cell's words, stays in the table's frame and
covers neither the cell nor its row; no row changes its height; and at the
table's end the handhelds' names are still on screen. One cell takes Tab, and
the arrows from it give a focused cell the same marks. At a phone's width a
tap marks a cell, a second tap takes the marks back, and so does a tap
outside the table.

The keyboard on the rest of the page: a picker that was changed keeps the
focus, a removed one leaves it to the button that adds, no link in the table's
head takes Tab unseen, and a name or a board's print picked with the keyboard
puts the focus in the field (with a pointer it does not: a phone would open
its keyboard). A link with 40 digits after a board's print gets its answer at
once. Every page's script errors fail the check.
"""
import argparse
import importlib.util
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("site_devices", ROOT / "tools/check-site-devices.py")
site = importlib.util.module_from_spec(spec)
spec.loader.exec_module(site)

# In the page: what is marked now, and what should be for the cell that is given
LOOK = r"""window.dvLook = (c, how) => {
  const P = [], f = document.querySelector('.dv-table'), t = f.querySelector('table'), tip = document.getElementById('dv-tip'), band = f.querySelector('.dv-band');
  const rows = [...t.querySelectorAll('tr.dv-row')], cols = [...t.querySelectorAll('thead .dv-col')], at = [...t.querySelectorAll('.dv-at')];
  const name = c ? `${c.dataset.h} / ${c.parentNode.cells[0].textContent}` : 'no cell';
  if (!c) {
    if (rows.length || cols.length || at.length || !tip.hidden || !band.hidden) P.push(`${how}: marks are left with no cell chosen`);
    return P;
  }
  if (rows.length !== 1 || rows[0] !== c.parentNode) P.push(`${how}, ${name}: the row marked is ${rows.map(r => r.cells[0].textContent).join(' + ') || 'none'}`);
  if (cols.length !== 1 || cols[0].dataset.h !== c.dataset.h) P.push(`${how}, ${name}: the handheld marked is ${cols.map(h => h.dataset.h).join(' + ') || 'none'}`);
  if (at.length !== 1 || at[0] !== c) P.push(`${how}, ${name}: the cell outlined is not it`);
  if (getComputedStyle(c.parentNode.cells[0]).color !== getComputedStyle(t.querySelector('.dv-group th')).color) P.push(`${how}, ${name}: the feature's name is not bright`);
  const r = c.getBoundingClientRect(), b = band.getBoundingClientRect(), l = tip.getBoundingClientRect(), o = f.getBoundingClientRect(), line = c.parentNode.getBoundingClientRect();
  if (band.hidden || Math.abs(b.left - r.left) > 1 || Math.abs(b.width - r.width) > 1) P.push(`${how}, ${name}: the column's band is at ${b.left}+${b.width}, the cell at ${r.left}+${r.width}`);
  const words = [f.querySelector(`select option[value="${c.dataset.h}"]`).textContent, c.parentNode.cells[0].textContent, c.textContent];
  if (tip.hidden || words.some(w => !tip.textContent.includes(w))) P.push(`${how}, ${name}: the label says "${tip.textContent}", not ${words.join(', ')}`);
  if (l.left < o.left || l.right > o.right || l.top < o.top || l.bottom > o.bottom) P.push(`${how}, ${name}: the label leaves the table's frame`);
  if (l.bottom > line.top && l.top < line.bottom) P.push(`${how}, ${name}: the label covers the cell's row`);
  if (c.getAttribute('aria-describedby') !== tip.id) P.push(`${how}, ${name}: the cell does not name the label as its description`);
  return P;
};
window.dvCells = () => { const rows = [...document.querySelectorAll('.dv-table tbody tr')].filter(r => !r.hidden && !r.classList.contains('dv-group'));
  const of = (y, x) => { const c = [...rows[y].cells].filter(c => c.tagName === 'TD' && !c.hidden); return c[x < 0 ? c.length + x : Math.min(x, c.length - 1)]; };
  return [of(0, 0), of(rows.length >> 1, 4), of(rows.length - 1, -1)]; };"""


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--chrome", default=site.shots_tool.CHROME)
    a = ap.parse_args()
    if not Path(a.chrome).is_file():
        sys.exit(f"check-devices-table: no Chrome at {a.chrome} (--chrome)")
    problems = []
    with tempfile.TemporaryDirectory(prefix="zyperos-devices-table-") as temporary:
        out = Path(temporary) / "site"
        build = subprocess.run(["sh", str(ROOT / "mk/site.sh"), str(out)], cwd=ROOT, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if build.returncode:
            sys.exit(f"check-devices-table: the site does not build:\n{build.stdout[-2000:]}")
        server = site.serve(out)
        browser, dt = site.chrome_session(a.chrome, Path(temporary) / "chrome")

        def js(expression):
            got = dt.call("Runtime.evaluate", returnByValue=True, awaitPromise=True, expression=expression)
            if "exceptionDetails" in got:
                raise RuntimeError(f"{expression[:80]}: {got['exceptionDetails'].get('exception', {}).get('description', got['exceptionDetails'])}")
            return got["result"].get("value")

        def open_page(width, height, phone, more=""):
            # A page's errors go with the page: the one that is left says its own first
            problems.extend(js("window.__errs || []"))
            dt.call("Emulation.setDeviceMetricsOverride", width=width, height=height, deviceScaleFactor=1, mobile=phone)
            dt.call("Emulation.setTouchEmulationEnabled", enabled=phone)
            dt.call("Page.navigate", url=f"http://127.0.0.1:{server.server_port}/handhelds/?check={width}{more}")
            for _ in range(200):
                if js("document.readyState") == "complete" and js("!!document.querySelector('.dv-table td[tabindex=\"0\"]')"):
                    break
                time.sleep(0.1)
            js(LOOK)

        def middle(cell):
            return js(f"(() => {{ const c = {cell}; c.scrollIntoView({{ block: 'center', behavior: 'instant' }}); const r = c.getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2]; }})()")

        def key(name, code):
            for kind in ("rawKeyDown", "keyUp"):
                dt.call("Input.dispatchKeyEvent", type=kind, key=name, code=name, windowsVirtualKeyCode=code)
            time.sleep(0.1)

        def tap(x, y):
            dt.call("Input.dispatchTouchEvent", type="touchStart", touchPoints=[{"x": x, "y": y}])
            dt.call("Input.dispatchTouchEvent", type="touchEnd", touchPoints=[])
            time.sleep(0.3)

        try:
            dt.call("Page.enable")
            dt.call("Page.addScriptToEvaluateOnNewDocument", source=site.WATCH)
            dt.call("Emulation.setEmulatedMedia", features=[{"name": "prefers-reduced-motion", "value": "reduce"}])

            # A computer, every handheld: the pointer, then the keyboard
            open_page(1280, 800, False)
            js("document.getElementById('dv-whole').click()")
            if not js("document.querySelector('.dv-table').classList.contains('dv-fits')"):
                problems.append("at 1280 the table of every handheld does not fit its frame, so its names cannot stay at the top")
            heights = "JSON.stringify([...document.querySelectorAll('.dv-table tr')].map(r => r.offsetHeight))"
            before = js(heights)
            for i in range(3):
                x, y = middle(f"dvCells()[{i}]")
                dt.call("Input.dispatchMouseEvent", type="mouseMoved", x=x - 2, y=y - 2)
                dt.call("Input.dispatchMouseEvent", type="mouseMoved", x=x, y=y)
                time.sleep(0.1)
                problems += js(f"dvLook(dvCells()[{i}], 'pointer')")
                if js(heights) != before:
                    problems.append(f"pointer, cell {i}: a row changed its height")
            names = js("(() => { const r = document.querySelector('.dv-table thead .dv-col').getBoundingClientRect(); return [r.top, r.bottom]; })()")
            if not (names[1] > 20 and names[1] < 200):
                problems.append(f"at the table's end the handhelds' names are not on screen (their cell ends at {names[1]})")
            dt.call("Input.dispatchMouseEvent", type="mouseMoved", x=5, y=5)
            time.sleep(0.1)
            problems += js("dvLook(null, 'pointer gone')")
            stops = js("document.querySelectorAll('.dv-table td[tabindex=\"0\"]').length")
            if stops != 1:
                problems.append(f"{stops} cells take Tab, not one")
            js("document.querySelector('.dv-table td[tabindex=\"0\"]').focus()")
            for name, code in (("ArrowDown", 40), ("ArrowDown", 40), ("ArrowRight", 39), ("ArrowRight", 39), ("ArrowRight", 39), ("ArrowUp", 38), ("ArrowLeft", 37)):
                key(name, code)
            where = js("(() => { const c = document.activeElement, rows = [...document.querySelectorAll('.dv-table tbody tr:not(.dv-group)')]; return [rows.indexOf(c.parentNode), [...c.parentNode.cells].indexOf(c)]; })()")
            if where != [1, 3]:
                problems.append(f"the arrows (down, down, right x3, up, left) ended at row {where[0]}, cell {where[1]}, not row 1, cell 3")
            problems += js("dvLook(document.activeElement.closest('td'), 'keyboard')")
            key("Escape", 27)
            problems += js("dvLook(null, 'Escape')")

            # The label's class is the label's alone: the answer's hints have their own look
            others = js("document.querySelectorAll('.dv-say').length")
            if others != 1:
                problems.append(f"{others} elements wear the cell's label's class, not one")

            # The keyboard on the rest of the page: after each press the focus is on something that shows
            open_page(1280, 800, False)
            lost = "(document.activeElement === document.body || !document.activeElement.getClientRects().length)"
            if js("(() => { const all = [...document.querySelectorAll('select[data-pick]')], s = all[1]; s.focus();"
                  " s.value = [...s.options].map(o => o.value).find(v => v && !all.some(x => x.value === v));"
                  " s.dispatchEvent(new Event('change', { bubbles: true })); return document.activeElement !== s; })()"):
                problems.append("a handheld picked in the second picker: the focus left the picker")
            js("document.getElementById('dv-plus').click()")
            if js("(() => { const s = document.querySelector('select[data-pick=\"2\"]'); s.focus(); s.value = '';"
                  " s.dispatchEvent(new Event('change', { bubbles: true })); return " + lost + "; })()"):
                problems.append("the third handheld removed: the focus is on nothing")
            unseen = js("[...document.querySelectorAll('.dv-table thead th:not([hidden]) a')].filter(a => a.tabIndex >= 0 && a.getBoundingClientRect().width <= 1).length")
            if unseen:
                problems.append(f"{unseen} links in the table's head take Tab and show nothing")
            # A press by the keyboard is a click with no pointer (its detail is 0), as click() makes it
            js("(() => { const q = document.getElementById('dv-q'); q.value = 'R36'; q.dispatchEvent(new Event('input', { bubbles: true })); })()")
            if not js("!!document.querySelector('#dv-answer [data-find]')"):
                problems.append("typing R36 offers no names to pick")
            elif js("(() => { const b = document.querySelector('#dv-answer [data-find]'); b.focus(); b.click(); return " + lost + "; })()"):
                problems.append("a name picked under the field with the keyboard: the focus is on nothing")
            if js("(() => { const w = document.getElementById('board'); w.open = true; const b = [...w.querySelectorAll('[data-find]')].pop(); b.focus(); b.click(); return " + lost + "; })()"):
                problems.append("a board's print picked with the keyboard: the focus is on nothing")
            # With a pointer the field does not take the focus: a phone would open its keyboard
            js("(() => { const q = document.getElementById('dv-q'); q.value = 'R36'; q.dispatchEvent(new Event('input', { bubbles: true })); q.blur(); })()")
            x, y = middle("document.querySelector('#dv-answer [data-find]')")
            for kind in ("mousePressed", "mouseReleased"):
                dt.call("Input.dispatchMouseEvent", type=kind, x=x, y=y, button="left", clickCount=1)
            time.sleep(0.2)
            if js("document.activeElement === document.getElementById('dv-q')"):
                problems.append("a name picked with the pointer puts the focus in the field")

            # A phone, the two handhelds picked: a finger
            open_page(390, 800, True)
            x, y = middle("dvCells()[1]")
            tap(x, y)
            problems += js("dvLook(dvCells()[1], 'tap')")
            tap(x, y)
            problems += js("dvLook(null, 'second tap')")
            tap(x, y)
            problems += js("dvLook(dvCells()[1], 'third tap')")
            x, y = js("(() => { const r = document.getElementById('dv-c').getBoundingClientRect(); document.getElementById('dv-c').scrollIntoView({ block: 'center', behavior: 'instant' }); const s = document.getElementById('dv-c').getBoundingClientRect(); return [s.left + 20, s.top + s.height / 2]; })()")
            tap(x, y)
            problems += js("dvLook(null, 'tap outside')")

            # A link with a long number after a board's print: the answer comes at once. The last look,
            # as a page that does not answer takes the browser with it
            began = time.time()
            try:
                open_page(1280, 800, False, "&q=r36sv21" + "1" * 40 + "x")
                if time.time() - began > 3:
                    problems.append(f"a link with 40 digits after a board's print took {time.time() - began:.1f} s to answer")
                if js("document.getElementById('dv-answer').hidden"):
                    problems.append("a link with 40 digits after a board's print shows no answer")
                problems += js("window.__errs")
            except TimeoutError:
                problems.append(f"a link with 40 digits after a board's print: no answer from the page after {time.time() - began:.0f} s")
        finally:
            browser.terminate()
            browser.wait(timeout=10)
            server.shutdown()
    for p in problems:
        print("check-devices-table:", p)
    if problems:
        sys.exit(1)
    print("check-devices-table: a cell under the pointer, the keyboard and a finger marks its own row and handheld, the label stays in the table, the names stay on screen, the keyboard keeps its focus, a long link answers at once")


if __name__ == "__main__":
    main()
