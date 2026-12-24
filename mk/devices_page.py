# SPDX-License-Identifier: GPL-3.0-only
"""The Devices page, /handhelds/: does ZyperOS run on mine, the handhelds it
runs on, and two or three of them side by side. mk/blog.py writes it, a page a
language. All it says of a handheld is site/features.json's, the release's own
code; the names are config/handheld-names'. It asks nobody anything: the
search is site/devices.js over the list in the page."""
import html
import json
import re
from pathlib import Path

import board_art
import handheld_names

ROOT = Path(__file__).resolve().parents[1]
BOARD = "https://zyperos.com/board"
# A card's few words, by site/features.json's ids
FACTS = ("wi-fi", "bluetooth", "second-card-slot", "rumble", "portmaster-ports")
ORDER = ("TrimUI", "GKD", "More", "R36S")


def esc(t):
    return html.escape(t, quote=True)


def vkey(v):
    return [int(n) for n in v.split(".")]


def data():
    return json.loads((ROOT / "site" / "features.json").read_text(encoding="utf-8"))


def listed(pages, feats):
    """The pages of the handhelds the release runs on, each with its line of
    names and its profile's id: its own, or the R36S's for a board of its"""
    lines = {e["of"]: e for e in handheld_names.read() if e["kind"] == "runs"}
    byname = {h["name"]: h["id"] for h in feats["handhelds"]}
    out = []
    for p in pages:
        if vkey(p["since"]) > vkey(feats["version"]):
            continue
        own = p.get("device") or byname.get(p["name"])
        out.append(dict(p, line=lines[p["slug"]], own=own, wears=own or "r36s"))
    return out


def cell(feats, page, row):
    """(state, words) of a page's handheld: site/features.json's, and what its
    board has another way"""
    differs = page["line"]["differs"].get(row)
    if differs == "?":
        return None, None
    if differs:
        return ("cant", None) if differs == "cant" else ("works", differs)
    c = next(r for r in feats["rows"] if r["id"] == row)["cells"][page["wears"]]
    return c[0], c[1] if len(c) > 1 else None


def facts(feats, page, I):
    """Its five facts, one a line and each in the same place on every card.
    A mark says the state; its words are there for who cannot see it."""
    label = {"wi-fi": I.tr("Wi-Fi"), "bluetooth": I.tr("Bluetooth"), "second-card-slot": I.tr("Second card"),
             "rumble": I.tr("Rumble"), "portmaster-ports": I.tr("Ports")}
    say = {"works": I.tr("Works"), "not": I.tr("Not yet"), "cant": I.tr("This hardware can't")}
    out = []
    for f in FACTS:
        state, words = cell(feats, page, f)
        if not state:
            continue
        if state == "works" and f == "wi-fi":
            words = I.tr("USB adapter") if words == "USB adapter" else I.tr("Built in")
            out.append('<div><dt>%s</dt><dd class="dv-works dv-val">%s</dd></div>' % (esc(label[f]), esc(words)))
        else:
            out.append('<div><dt>%s</dt><dd class="dv-%s"><span class="dv-w">%s</span></dd></div>' % (esc(label[f]), state, esc(say[state])))
    return "".join(out)


def does(feats, page, I):
    """The same five in a sentence a state, for the answer"""
    word = {"wi-fi": I.tr("Wi-Fi"), "bluetooth": I.tr("Bluetooth"), "second-card-slot": I.tr("second card"),
            "rumble": I.tr("rumble"), "portmaster-ports": I.tr("ports")}
    out = {"works": [], "not": [], "cant": []}
    for f in FACTS:
        state, words = cell(feats, page, f)
        if state == "works" and f == "wi-fi":
            out["works"].append(I.tr("Wi-Fi with a USB adapter") if words == "USB adapter" else I.tr("Wi-Fi built in"))
        elif state:
            out[state].append(word[f])
    lead = {"works": I.tr("Works:"), "not": I.tr("Not yet:"), "cant": I.tr("This hardware can't:")}
    return '<ul class="dv-does" hidden>%s</ul>' % "".join(
        '<li class="dv-%s"><span><b>%s</b> %s</span></li>' % (s, esc(lead[s]), esc(I.tr(", ").join(v))) for s, v in out.items() if v)


def is_board(page, feats):
    """A clone board: no body of its own to show, and it does what the R36S
    does. They stand together, by what is printed on them."""
    group = {b["id"]: b["group"] for b in feats["boards"]}
    rows = [b for b in page["line"]["boards"] if b in group]  # the release's
    return (not page["own"] and rows and all(group.get(b) == "clone" for b in rows)
            and all(v == "?" for v in page["line"]["differs"].values()))


ROW = re.compile(r'<tr(?P<attrs>[^>]*)>\s*<th scope="row">(?P<title>.*?)</th>\s*<td>(?P<td>.*?)</td>\s*</tr>', re.S)
MARK = re.compile(r"\[(yes|no|unk)(?::[^\]]*)?\]")


def claims(pages, feats):
    """Each handheld page's own "what works" rows, held to site/features.json.
    A row with a tick, a cross or a dash names the features it speaks of, by
    their ids there: <tr data-feature="rumble">, more than one with spaces, or
    "-" for a row that is no feature of the table (the screen's size, the
    battery's capacity). A tick stands only where the release's own table says
    Works for every one of them, and a cross never where it says Works. A page
    of a handheld the release does not run on yet is read for its rows' ids
    alone. The problems found, a line each"""
    shown = {p["slug"]: p for p in listed(pages, feats)}
    ids = {r["id"] for r in feats["rows"]}
    name = {r["id"]: r["name"] for r in feats["rows"]}
    say = {"works": "Works", "not": "Not yet", "cant": "This hardware can't"}
    bad = []
    for p in pages:
        where = "site/handhelds/%s.html" % p["slug"]
        for m in ROW.finditer(p["body"]):
            mark = MARK.search(m["td"])
            if not mark:
                continue
            title = re.sub(r"<[^>]+>", "", m["title"])
            named = re.search(r'\bdata-feature="([^"]*)"', m["attrs"])
            if not named or not named[1].split():
                bad.append('%s: the row "%s" names no feature: <tr data-feature="..."> with the ids of site/features.json, '
                           'or "-" for a row that is none of them' % (where, title))
                continue
            for f in named[1].split():
                if f == "-":
                    continue
                if f not in ids:
                    bad.append('%s: the row "%s" names %s, which is no feature of site/features.json' % (where, title, f))
                    continue
                if p["slug"] not in shown:
                    continue
                state, _ = cell(feats, shown[p["slug"]], f)
                if state is None:
                    continue  # it depends on the unit (config/handheld-names): the page says which
                if (mark[1] == "yes" and state != "works") or (mark[1] == "no" and state == "works"):
                    bad.append('%s: the row "%s" has a %s, and ZyperOS %s\'s table says %s for "%s" on it: change the row, or the table '
                               '(config/feature-gaps, then make feature-matrix and make site-features)'
                               % (where, title, {"yes": "tick", "no": "cross"}[mark[1]], feats["version"], say[state], name[f]))
    return bad


def lists(pages, feats, latest):
    """README.md and site/llms.txt, the two texts read most, held to the
    release: the number of handhelds README.md gives, every handheld of the
    release named in each (the clone boards as the R36S's clones), and the
    release llms.txt names. The problems found, a line each"""
    shown = listed(pages, feats)
    own = [p for p in shown if not is_board(p, feats)]
    bad = []
    readme = (ROOT / "README.md").read_text(encoding="utf-8")
    llms = (ROOT / "site" / "llms.txt").read_text(encoding="utf-8")
    said = re.search(r"One system for (\d+) handhelds", readme)
    if not said:
        bad.append('README.md no longer says "One system for N handhelds": the count of the handhelds the release runs on')
    elif int(said[1]) != len(own):
        bad.append("README.md says One system for %s handhelds, and ZyperOS %s runs on %d (site/features.json and the pages of site/handhelds)"
                   % (said[1], feats["version"], len(own)))
    top = next((line for line in llms.splitlines() if line.startswith("> ")), "")
    release = re.search(r"The latest release, (\d+\.\d+\.\d+),", top)
    if not release or release[1] != latest:
        bad.append("site/llms.txt's first paragraph names the latest release as %s, and site/release.json says %s"
                   % (release[1] if release else "nothing", latest))
    for p in own:
        # "the TrimUI Brick, Brick Pro, Smart Pro and Smart Pro S" names four: a name's last words are enough
        names = {p["name"], p["short"], re.sub(r"^(TrimUI|Anbernic|BatleXP|Powkiddy|GKD) ", "", p["name"])}
        for where, text in (("README.md", readme), ("site/llms.txt's first paragraph", top)):
            if not any(re.search(r"(?<![\w-])%s(?![\w-]| Plus| Pro| S\b| Ultra)" % re.escape(n), text) for n in names):
                bad.append("%s does not name the %s, which ZyperOS %s runs on" % (where, p["name"], feats["version"]))
    return bad


# What a sentence says of a feature, for make site-claims: the words that name it
SAID = (("bluetooth", r"Bluetooth"), ("rumble", r"[Rr]umble|shakes"), ("charge-limit", r"Charge Limit|charge limit"),
        ("link-cable-over-wi-fi", r"Link Cable"), ("link-cable-over-one-usb-c-cable", r"one USB-C cable|USB-C to USB-C cable"),
        ("nes-player-2", r"Player 2"), ("flash-drive", r"Flash Drive"), ("hotspot", r"hotspot|its own network|own Wi-Fi network"),
        ("second-card-slot", r"second card|TF2"), ("led-lights", r"LED Lights|side lights"), ("fn-switch", r"FN [Ss]witch"),
        ("screen-colors-and-night-mode", r"Screen Colors|Night Mode"), ("a-phones-internet-over-usb", r"tethering|phone's internet"),
        ("sound-on-a-usb-c-dac", r"\bDAC\b|USB-C headphones"), ("sync", r"\bSync\b"), ("portmaster-ports", r"PortMaster"),
        ("32-bit-ports", r"32-bit"), ("gpu-shaders", r"shaders"), ("file-transfer-over-the-cable", r"USB File Transfer"),
        ("headphones-noticed-when-they-go-in", r"headphone mark"), ("stick-calibration", r"MENU &gt; System &gt; Sticks|measures each stick"))


def site_claims(pages, feats, everything=False):
    """Every sentence of the handheld pages, the posts and README.md that names
    a handheld of the release and a feature together, with what the release's
    table says of the two. For a person to read at each release: a sentence can
    say "not on the R36S" and be right, so this is a list and no check. The
    ones the table says Works for are counted, and listed with --all"""
    shown = listed(pages, feats)
    names = sorted(((n, p) for p in shown for n in {p["name"], p["short"]}), key=lambda x: -len(x[0]))
    state = {"works": "Works", "not": "Not yet", "cant": "This hardware can't"}
    row = {r["id"]: r["name"] for r in feats["rows"]}
    files = [(ROOT / "README.md", None)] + [(f, None) for f in sorted((ROOT / "site" / "blog").glob("*.html"))]
    files += [(ROOT / "site" / "handhelds" / (p["slug"] + ".html"), p) for p in shown]
    out, fine = [], 0
    for path, page in files:
        for n, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            for sentence in re.split(r"(?<=[.!?])\s+(?=[A-Z<\[])", re.sub(r"<[^>]+>", " ", line)):
                # "the R36S's card" names the card, not the R36S
                found = [p for name, p in names if re.search(r"(?<![\w-])%s(?![\w-]|'s| Plus| Pro| S\b| Ultra)" % re.escape(name), sentence)]
                # A sentence that says no agrees with a table that says no
                denies = re.search(r"\b(no|not|none|never|without|cannot|only)\b|n't\b|\[(no|unk)", sentence, re.I)
                who = list({p["slug"]: p for p in (found or ([page] if page else []))}.values())
                for f, words in SAID:
                    if f not in row or not re.search(words, sentence):
                        continue
                    for p in who:
                        st = cell(feats, p, f)[0]
                        if (st == "works" or denies) and not everything:
                            fine += 1
                        elif st:
                            out.append("%s:%d | %s | %s: %s | %s" % (path.relative_to(ROOT), n, p["short"], row[f], state[st],
                                                                    re.sub(r"\s+", " ", html.unescape(sentence)).strip()[:220]))
    return out, fine


def board_print(name):
    """What the installer's row says is printed on the board"""
    return name.split(" · ")[0]


def entries(shown, feats, I):
    """The search's list, in the page as JSON: no words of the page's own"""
    names = {b["id"]: b["name"] for b in feats["boards"]}
    group = {b["id"]: b["group"] for b in feats["boards"]}
    pick = {h["id"]: h["name"] for h in feats["installer"]}
    out, live = [], set()
    for p in shown:
        rows = [b for b in p["line"]["boards"] if b in names]
        all_names = list(p["line"]["names"])
        prints = []
        for b in rows:
            for x in board_print(names[b]).split(" or "):
                if x not in all_names + prints:
                    prints.append(x)
        own_row = p["own"] in pick
        # Which drawing shows its board, by the print typed: the longest that fits wins
        drawn = sorted({(handheld_names.key(n), board_art.of(p["slug"], n)) for n in all_names + prints} | {("", board_art.of(p["slug"]))})
        out.append({"k": "runs", "s": p["slug"], "n": p["name"], "a": all_names, "p": prints, "v": p["since"],
                    "bd": [list(x) for x in drawn if x[1]],
                    "pick": pick[p["own"]] if own_row else pick["r36s"],
                    "b": [] if own_row and p["own"] != "r36s" else
                    [{"n": names[b], "c": 1} if group[b] == "clone" else {"n": names[b]} for b in rows]})
        live |= {handheld_names.key(n) for n in all_names}
    for e in handheld_names.read():
        if e["kind"] in ("work", "ask", "no"):
            if e["kind"] == "work" and handheld_names.key(e["names"][0]) in live:
                continue
            x = {"k": e["kind"], "n": e["names"][0], "a": e["names"]}
            if e["of"] != "-":
                x["i"] = int(e["of"])
            if e.get("why"):
                x["w"] = I.tr(e["why"])
            out.append(x)
        elif e["kind"] == "same":
            out.append({"k": "same", "a": e["names"], "w": I.tr(e["why"])})
    return out


def picture(p, art):
    src, w, h = art(p)
    return '<img src="%s" width="%d" height="%d" alt="" loading="lazy" decoding="async">' % (src, w, h)


def render(pages, feats, I, art, families, shelf):
    """The page's <main>: art(page) gives its picture, (src, width, height);
    shelf is the handhelds' shelf in pixel art, (src, width, height)"""
    shown = listed(pages, feats)
    ver = feats["version"]
    say = {"works": I.tr("Works"), "not": I.tr("Not yet"), "cant": I.tr("This hardware can't")}
    legend = "".join('<span class="dv-%s">%s</span>' % (k, esc(v)) for k, v in say.items())
    own_row = {h["id"] for h in feats["installer"]} - {"r36s"}
    prints = []
    for p in shown:
        if p["own"] in own_row:
            continue  # a handheld of its own in the installer, no board of the R36S's step
        for x in p["line"]["boards"]:
            b = next((b for b in feats["boards"] if b["id"] == x), None)
            if b:
                for w in board_print(b["name"]).split(" or "):
                    w = re.sub(r" (Variant|EE).*| 25\d\d.*|_V0\d_.*|^(25\d\d)$", "", w)
                    if w and w not in prints:
                        prints.append(w)
    chips = "".join('<li><button type="button" data-find="%s">%s</button></li>' % (esc(x), esc(x)) for x in prints)
    shown.sort(key=lambda p: ORDER.index(p["family"]))  # sorted keeps each family's own order
    cards, boards = [], []
    for p in shown:
        if is_board(p, feats):
            boards.append(p)
            continue
        new = I.tr("New in {version}", version=p["since"]) if p["since"] == ver else I.tr("Since {version}", version=p["since"])
        cards.append('<li class="dv-card" data-family="%s"><a href="/handhelds/%s/"><span class="dv-pic">%s</span>'
                     '<span class="dv-name">%s</span><span class="dv-new">%s</span></a><dl class="dv-facts">%s</dl>%s</li>'
                     % (p["family"], p["slug"], picture(p, art), esc(p["name"]), esc(new), facts(feats, p, I), does(feats, p, I)))
    fams = [f for f in ORDER if any(p["family"] == f for p in shown)]
    filters = '<li><button type="button" data-family="" aria-pressed="true">%s</button></li>' % esc(I.tr("All")) + "".join(
        '<li><button type="button" data-family="%s" aria-pressed="false">%s</button></li>' % (f, esc(I.tr(dict(families)[f]))) for f in fams)
    clones = ""
    if boards:
        clones = ('<aside class="dv-clones" data-family="%s"><div class="dv-clones-say"><h3>%s</h3><p>%s</p><dl class="dv-facts">%s</dl>%s</div>'
                  '<ul class="dv-pcbs">%s</ul></aside>'
                  % (boards[0]["family"], esc(I.tr("R36S clones")),
                     esc(I.tr("Sold as the R36S, with another board inside. ZyperOS runs on these boards, and they do what the R36S does.")),
                     facts(feats, boards[0], I), does(feats, boards[0], I),
                     "".join('<li><a href="/handhelds/%s/"><span class="dv-pcb-art">%s</span><b>%s</b><span>%s</span></a></li>'
                             % (p["slug"], board_art.svg(board_art.of(p["slug"])) if board_art.of(p["slug"])
                                else "<i>%s</i><small>%s</small>" % (esc(p["short"]), esc(I.tr("No picture of its board yet"))),
                                esc(p["short"]), esc(I.tr("New in {version}", version=p["since"]) if p["since"] == ver
                                                     else I.tr("Since {version}", version=p["since"]))) for p in boards)))
    # A handheld with a page that the release does not run on yet: named, with its page, as work
    later = [p for p in pages if vkey(p["since"]) > vkey(ver)]
    soon = ('<p class="dv-soon">%s %s</p>' % (esc(I.tr("In work, and not in ZyperOS {version}:", version=ver)), I.tr(", ").join(
        '<a href="/handhelds/%s/">%s</a>' % (p["slug"], esc(p["name"])) for p in later))) if later else ""
    cols = [p for p in shown if p["own"]]
    head = '<th scope="col" class="dv-corner"><span class="dv-vh">%s</span></th>' % esc(I.tr("Feature")) + "".join(
        '<th scope="col" data-h="%s"><a href="/handhelds/%s/">%s</a></th>' % (p["own"], p["slug"], esc(p["short"])) for p in cols)
    body, group = [], None
    for r in feats["rows"]:
        if r["group"] != group:
            group = r["group"]
            body.append('<tr class="dv-group"><th scope="colgroup" colspan="%d">%s</th></tr>' % (len(cols) + 1, esc(I.tr(group))))
        tds = []
        for p in cols:
            c = r["cells"][p["own"]]
            # A size is the same in every language
            tds.append('<td class="dv-%s dv-val" data-h="%s">%s</td>'
                       % (c[0], p["own"], esc(c[1] if re.fullmatch(r"[\dx .]+", c[1]) else I.tr(c[1]))) if len(c) > 1 else
                       '<td class="dv-%s" data-h="%s"><span class="dv-w">%s</span></td>' % (c[0], p["own"], esc(say[c[0]])))
        body.append('<tr><th scope="row">%s</th>%s</tr>' % (esc(I.tr(r["name"])), "".join(tds)))
    opts = "".join('<option value="%s">%s</option>' % (p["own"], esc(p["name"])) for p in cols)
    picks = "".join('<select data-pick="%d" aria-label="%s" hidden>%s%s</select>'
                    % (i, esc(I.tr("Handheld {n}", n=i + 1)),
                       '<option value="">%s</option>' % esc(I.tr("Remove")) if i == 2 else "", opts) for i in range(3))
    def written(text, **values):
        """A translated text for the page: its own marks are escaped, as a translation changes and may bring a
        quote or an ampersand; the page's markup (a name's place) goes in after"""
        marks = {k: "\x00%d\x00" % n for n, k in enumerate(values)}
        out = esc(I.tr(text, **marks))
        for k, mark in marks.items():
            out = out.replace(mark, values[k])
        return out

    words = dict(
        h1=written("Does ZyperOS run on mine?"),
        hint=written("Type its name, or the text printed on its board."),
        placeholder=written("Brick, R36S, G80CA-MB"),
        about=written("For ZyperOS {version}, the latest release.", version=ver),
        tries=written("Try"),
        which=written("Which board is mine?"),
        which_body=written("Handhelds sold as the R36S have many boards inside, and each has its own screen. Turn yours off, open the back cover and read the name printed in white on the board. Then pick it here."),
        where_h=written("Where the name is"), prints_h=written("The names ZyperOS {version} knows", version=ver),
        clone=written("Genuine or clone?"),
        clone_1=written("G80C-MB, G80CA-MB, K36 and Y3506 are clone boards."),
        clone_2=written("R36S-V12 is on both. A genuine one has two memory chips beside the Rockchip chip. The clones that owners have opened have one."),
        clone_3=written("The card it came with has rk3326-r35s-linux.dtb on a genuine R36S, and rk3326-evb-lp3-v12-linux.dtb or rf3536k3ka.dtb on a clone."),
        shelf_alt=esc(I.tr("Every handheld ZyperOS runs on, in pixel art on one shelf, each on its own home screen")),
        h2=written("ZyperOS {version} runs on these", version=ver),
        h2_soft=written("Open one for how to install it and what works on it."),
        show=esc(I.tr("Show")),
        cmp=written("Side by side"),
        cmp_soft=written("Pick two or three handhelds."),
        diff=written("Only what differs"), whole=written("Show every handheld"), few=written("Back to my pick"),
        add=written("Add a handheld"), all_same=written("They do the same."), sep=esc(I.tr(", ")),
        yes=written("Yes, it runs on the {name}.", name="<b data-n></b>"),
        two=written("Yes. Which of these is yours?"),
        step_1=written("Download ZyperOS Installer."), step_1_go=written("Download"),
        step_2=written("Write the card. Pick {pick}, then your microSD card.", pick="<strong data-pick></strong>"),
        step_2_board=written("Write the card. Pick {pick}. At the Board step, pick:", pick="<strong data-pick></strong>"),
        step_2_print=written("Write the card. Pick {pick}. At the Board step, pick the name printed on your board.", pick="<strong data-pick></strong>"),
        many=written("Pick the one printed on your board."),
        many_clone=written("Start with the first. If the screen stays black, write the card again with the next one."),
        step_3=written("Play. Put the card in the handheld and turn it on."),
        page=written("All about it"), find_print=written("Find my board"),
        work=written("Not yet. Somebody works on the {name}.", name="<b data-n></b>"),
        work_body=written("ZyperOS {version} does not run on it. The Board shows how far the work is.", version=ver), work_go=written("Follow the work"),
        ask=written("Not yet on the {name}.", name="<b data-n></b>"),
        ask_body=written("People asked for it on the Board. Add your vote, and you hear when it changes."), ask_go=written("Vote for it"),
        no_go=written("Ask for it on the Board"),
        none=written("We don't know “{name}”.", name="<span data-n></span>"),
        none_body=written("No handheld on our list has that name. Is it one of the R36S's many relatives? Then try the text on its board. For another handheld, see first if somebody asked for it."),
        none_go=written("Look for it on the Board"),
        close=written("Close to it"), also=written("Did you mean another?"),
        s_runs=written("Runs"), s_work=written("In work"), s_not=written("Not yet"))
    where = "".join('<figure>%s<figcaption>%s</figcaption></figure>' % (board_art.svg(k), esc(c)) for k, c in (
        ("v12", I.tr("At the bottom, between the sticks")), ("v21", I.tr("At the top, and small at the bottom")),
        ("y3506", I.tr("Under the speaker"))))
    drawings = "".join('<template id="dv-board-%s">%s</template>' % (k, board_art.svg(k)) for k in board_art.KINDS)
    examples = "".join('<li><button type="button" data-find="%s">%s</button></li>' % (esc(x), esc(x)) for x in EXAMPLES(shown, prints))
    listing = json.dumps(entries(shown, feats, I), ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")
    return TEMPLATE.format(board=BOARD, chips=chips, cards="".join(cards), clones=clones, filters=filters, legend=legend,
                           soon=soon, head=head, body="".join(body), picks=picks, listing=listing, examples=examples, where=where, drawings=drawings,
                           shelf='<img src="%s" width="%d" height="%d" alt="%s">' % (shelf + (words["shelf_alt"],)), **words)


def EXAMPLES(shown, prints):
    """What the field offers to try: the first handheld, the R36S, a clone's print and one of two words"""
    names = [p["short"] for p in shown]
    out = [names[0]] + [n for n in ("R36S",) if n in names] + [x for x in prints if "MB" in x][-1:] + [n for n in names if " " in n and n != names[0]][-1:]
    return out[:4]


TEMPLATE = """<main class="dv">
<section class="dv-find in" aria-labelledby="dv-h">
  <h1 id="dv-h">{h1}</h1>
  <form role="search" class="dv-search" action="/handhelds/">
    <label for="dv-q">{hint}</label>
    <span class="dv-field"><svg viewBox="0 0 24 24" aria-hidden="true"><circle cx="10.5" cy="10.5" r="6.5"/><path d="m15.5 15.5 5 5"/></svg>
    <input id="dv-q" name="q" type="search" autocomplete="off" autocapitalize="off" autocorrect="off" spellcheck="false" enterkeyhint="search" placeholder="{placeholder}" aria-describedby="dv-about"></span>
  </form>
  <div class="dv-try"><span>{tries}</span><ul>{examples}</ul></div>
  <p class="dv-about" id="dv-about">{about}</p>
  <div class="dv-answer" id="dv-answer" aria-live="polite" hidden></div>
  <details class="dv-which" id="board"><summary>{which}</summary>
    <div class="dv-which-in">
      <div class="dv-read"><p>{which_body}</p>
        <h2>{clone}</h2><ul><li>{clone_1}</li><li>{clone_2}</li><li>{clone_3}</li></ul></div>
      <div class="dv-where"><h2>{where_h}</h2><div class="dv-where-row">{where}</div>
        <h2>{prints_h}</h2><ul class="dv-prints">{chips}</ul></div>
    </div></details>
</section>
<section class="dv-list" id="devices" aria-labelledby="dv-l">
  <figure class="dv-shelf"><div class="in">{shelf}</div></figure>
  <div class="in">
  <div class="dv-list-head"><div><h2 id="dv-l">{h2}</h2><p class="soft">{h2_soft}</p></div>
    <ul class="chips dv-filter" aria-label="{show}" hidden>{filters}</ul></div>
  <p class="dv-legend">{legend}</p>
  <ul class="dv-cards">{cards}</ul>
  {clones}
  {soon}
  </div>
</section>
<section class="in dv-compare" id="compare" aria-labelledby="dv-c"><h2 id="dv-c">{cmp}</h2><p class="soft">{cmp_soft}</p>
  <div class="dv-picks" hidden>{picks}<label class="dv-check"><input type="checkbox" id="dv-diff" checked> {diff}</label>
  <button type="button" class="dv-plus" id="dv-plus">{add}</button>
  <button type="button" class="dv-whole" id="dv-whole" data-few="{few}">{whole}</button></div>
  <p class="dv-legend dv-legend-table">{legend}</p>
  <div class="dv-table" data-sep="{sep}"><table><thead><tr>{head}</tr></thead><tbody>{body}</tbody></table></div>
  <p class="dv-same" id="dv-same" hidden>{all_same}</p>
</section>
<template id="dv-t-runs"><h2>{yes}</h2><i data-does></i>
<ol class="dv-steps"><li><p>{step_1}</p><a class="btn go" href="/download/">{step_1_go}</a></li>
<li><p data-plain>{step_2}</p><p data-board>{step_2_board}</p><p data-print>{step_2_print}</p><ul class="dv-rows" data-rows></ul><p class="dv-tip" data-many>{many}</p><p class="dv-tip" data-many-clone>{many_clone}</p><button type="button" class="btn alt" data-open-board>{find_print}</button></li>
<li><p>{step_3}</p></li></ol>
<p class="dv-go"><a class="dv-link" data-page>{page}</a></p></template>
<template id="dv-t-same"><h2>{two}</h2><p data-w></p></template>
<template id="dv-t-work"><h2>{work}</h2><p>{work_body}</p><p class="dv-go"><a class="btn go" data-item>{work_go}</a></p></template>
<template id="dv-t-ask"><h2>{ask}</h2><p>{ask_body}</p><p class="dv-go"><a class="btn go" data-item>{ask_go}</a></p></template>
<template id="dv-t-no"><h2>{ask}</h2><p data-w></p><p class="dv-go"><a class="btn go" href="{board}/new?kind=idea">{no_go}</a></p></template>
<template id="dv-t-none"><h2>{none}</h2><p>{none_body}</p><p class="dv-go"><a class="btn go" data-search>{none_go}</a></p></template>
<template id="dv-t-more"><h3 data-close>{close}</h3><h3 data-also>{also}</h3><ul class="dv-more"></ul></template>
{drawings}
<template id="dv-t-states"><i data-k="runs">{s_runs}</i><i data-k="work">{s_work}</i><i data-k="ask">{s_not}</i><i data-k="no">{s_not}</i></template>
<script type="application/json" id="dv-names">{listing}</script>
</main>
"""


if __name__ == "__main__":
    import sys

    import blog
    if sys.argv[1:] not in (["--claims"], ["--claims", "--all"]):
        sys.exit("python3 mk/devices_page.py --claims [--all]     make site-claims")
    feats = data()
    lines, fine = site_claims(blog.load_handhelds(blog.load_posts()), feats, "--all" in sys.argv)
    print("\n".join(lines))
    print("\nsite-claims: %d sentences name a handheld and a feature that ZyperOS %s's table does not say Works for; read each. %d more agree with it%s."
          % (len(lines), feats["version"], fine, "" if fine else " (listed above)"))
