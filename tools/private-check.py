#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Every screen with a secret says so (src/private.h).

    make check-private

A recording or a stream of the whole system must never hold a password, a PIN,
a code that lets somebody in, typed text, or a name that tells who and where
the player is. The part that draws a secret marks its frame
(private_mark, menu_style's `secret`), and a name goes through private_name,
whose tag marks the frame that draws it.

This reads the launcher's source, builds nothing, and fails on:

  - a function that fetches a secret or a name (SECRETS, NAMES), or writes a
    word that announces one (WORDS: Password, PIN), and is not in KNOWN: a new
    screen, whose place in KNOWN says how it is hidden or why it need not be
  - a mark or a tag of KNOWN that is gone
  - a QR code made anywhere but src/hotpanel.c, or drawn as anybody's
    (hotpanel_code_in_open, hotpanel_code_fill_open) by a function not in OPEN
  - a keyboard of a file's own, past src/keyboard.c's
  - a frame that goes on a panel past plat_present's gate

Then it proves itself: each mark is taken out in turn, in memory, and the same
reading has to fail each time.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SKIP = ("i18n_tables.c", "shots.c", "third_party/", "p2d/", "mp4d/", "p8fx/", "zyhome/")

# What gives a secret: the call, and the file it lives in (which may use it)
SECRETS = {
    r"hotspot_password\(": "hotspot.c",
    r"hotspot_qr_text\(": "hotspot.c",
    r"captive_wifi_qr\(": "captive.c",
    r"p2_pin\(": "p2.c",
    r"p2_join_code\(": "p2.c",
    r"hare_pin\(": "hare.c",
    r"g_xs\.pin\b": None,
    r"g_dv\.pw\b": None,
    r"devmode_password\(": "devmode.c",
    r"link_code\(": "link.c",
    r"syncd_self_id\(": "syncd.c",
    r"syncd_pair_now\(": "syncd.c",
    r"syncd_incoming\((?!NULL)": "syncd.c",
    r"reportsend_ticket\(": "reportsend.c",
    r"sgdb_secret\(": "sgdb.c",
    # Private Network's sign-in (src/mesh_screen.c): its code, link and PIN
    r"\bv->url\b": None,
    r"\bv->pin\b": None,
}
# What gives a name
NAMES = {
    r"wifi_status\((?!NULL)": "wifi.c",
    r"menu_wifi\((?!NULL)": None,
    r"wifi_known\(": "wifi.c",
    r"wifi_scan_take\(": "wifi.c",
    r"nets\[[a-z]+\]\.ssid": "wifi.c",
    r"bt_bonded\(": "bt.c",
    r"\b(?:pg|u)->dev\[[^\]]+\]\.name|\bd\[\d\]\.name": None,
    r"\bra_user\(\)": "rafetch.c",
    r"\bss_user\(\)": "ss.c",
    r"syncd_devices\(": "syncd.c",
    r"sync_state_from\(": "sync_screen.c",
    r"syncd_found_list\(": "syncd.c",
    r"syncd_hub_state\((?!NULL)": "syncd.c",
    r"syncd_away_pending\(": "syncd.c",
    r"sgdb_key_masked\(": "sgdb.c",
    r"sgdb_key_tail\(": "sgdb.c",
    # and its devices, this one too: a service can name it by the account
    r"\bown_name\(": None,
    r"\bwhose\(": None,
    r"\bst\.(?:dev\[[^\]]+\]\.)?(?:name|addr)\b": None,
}
# The words over a secret
WORDS = r'S_[A-Z0-9_]*(?:PASSWORD|_PIN\b|_PIN_)[A-Z0-9_]*|"PIN\b|PIN %s'

# Where they are, "file:function". What comes after is the line that hides it
# there, which has to be in that function; or, for one that draws nothing
# itself, "see" and where it is hidden; or "no:" and why nothing is shown.
KNOWN = {
    # the drawing parts
    "keyboard.c:kb_draw": "private_mark();",
    "hotpanel.c:hotpanel_code_in": "private_mark();",
    "hotpanel.c:hotpanel_draw": "private_mark();",
    "linkpanel.c:linkpanel_draw": "if (p->secret || (p->code && *p->code)) private_mark();",
    "p2panel.c:p2panel_draw": "hotpanel_code(r,",
    # the text: a tagged name marks the frame that draws it
    "ui.c:text_get": "s = private_drawn(s);",
    "ui.c:ui_text_surface": "s = private_drawn(s);",
    "ui.c:ui_text_tabular": "s = private_drawn(s);",
    "private.c:private_drawn": "private_mark();",
    "main.c:panel_show": "if (g_menu_secret) private_mark();",
    "main.c:snap_draw": "if (s->secret) private_mark();",
    "main.c:snap_record": "s->secret = g_menu_secret;",
    "main.c:menu_draw_styled": "g_menu_secret = st->secret;",
    "devtools_screen.c:dt_page_draw": "g_menu_secret = ops()->secret;",
    "link_screen.c:link_panel": "p.secret = rows[5].live;",
    "reportpanel.c:reportpanel_draw": "else hotpanel_code_in(r,",
    "report_screen.c:report_rows": "!g_rl.f.ticket[0] }",
    "report_screen.c:report_panel": "p.open = rows[RR_QR].live;",
    "testbuild_screen.c:tb_rows": "!g_tb.ticket[0] }",
    "testbuild_screen.c:testbuild_panel": "p.open = rows[TR_QR].live;",
    # File Transfer
    "xfer_screen.c:xs_page_show": "g_menu_secret = true;",
    "xfer_screen.c:xs_way_draw": "g_menu_secret = true;",
    "xfer_screen.c:xs_view_draw": "g_menu_secret = true;",
    "xfer_screen.c:hare_head": "see xfer_screen.c:xs_page_show",
    "xfer_screen.c:hot_head": "see xfer_screen.c:xs_page_show",
    "xfer_screen.c:xs_way_header": "see xfer_screen.c:xs_way_draw",
    "xfer_screen.c:xs_way_rows": "see xfer_screen.c:xs_way_draw",
    "xfer_screen.c:hot_rows": "see hotpanel.c:hotpanel_draw",
    "xfer_screen.c:hot_preview": "see hotpanel.c:hotpanel_draw",
    # Developer Mode
    "devmode_screen.c:dev_screen": ".secret = true",
    "devmode_screen.c:dev_rows": "see devmode_screen.c:dev_screen",
    "devmode_screen.c:dev_build": "see devmode_screen.c:dev_screen",
    "devtools_network.c:read_all": "see devtools_screen.c:dt_page_draw",
    # Player 2
    "player2_screen.c:p2_view_now": "private_name(g_p2_net)",
    "player2_screen.c:p2_net_read": "see player2_screen.c:p2_view_now",
    "p2page.c:p2_rows": "see p2panel.c:p2panel_draw",
    # the Link Cable
    "link_screen.c:view_now": "see linkpanel.c:linkpanel_draw",
    # Sync
    "sync_screen.c:page_draw_at": "pv->code, NULL, pv->secret }",
    "sync_screen.c:handheld_page": ("pv.code = code;", 2),
    "sync_screen.c:incoming_page": "pv.code = code;",
    "sync_screen.c:hub_wait_page": ("who = private_name(who);", "pv.secret = true;", 2),
    "sync_screen.c:away_page": ("private_name(name)", 3, "pv.secret = true;", 2),
    "sync_screen.c:found_build": "private_name(label)",
    "sync_screen.c:devices_build": "private_name(pg->dev[i].name)",
    "sync_screen.c:devices_key": "private_name(pg->dev[sel].name)",
    "sync_screen.c:page_build": "private_name(d[0].name)",
    # names in the menus
    "wifi_menu.c:wifi_build": "private_name(w->nets[i].ssid)",
    "menu_runner.c:wifi_key": ("private_name(w->nets[k].ssid)", 3, "private_name(ssid)"),
    "bt_menu.c:bt_menu_build": "private_name(u->dev[i].name)",
    "sysmenu_screen.c:menu_build": ("private_name(ss)", "private_name(ss_user())",
                                    "private_name(ra_user())", "private_name(btname)"),
    "signin_screen.c:ra_build": "private_name(ra_user())",
    "signin_screen.c:sgdb_build": "private_name(masked)",
    "signin_screen.c:ra_signin_screen": "see keyboard.c:kb_draw",
    "signin_screen.c:ss_signin_screen": "see keyboard.c:kb_draw",
    "dl_screen.c:set_build": "private_name(tail)",
    "scraper_screen.c:scp_settings": ("private_name(ss_user())", "private_name(tail)"),
    "scraper_screen.c:ss_page_build": "private_name(ss_user())",
    "scraper_screen.c:ss_page_key": "private_name(ss_user())",
    "about_screen.c:about_refresh": "private_name(ip)",
    "launch_screen.c:launch_on": "bios_from[0] && !private_on()",
    # nothing on the screen
    "devmode_screen.c:dev_ssh_forget": "no: it wipes it",
    "devmode_screen.c:dev_ssh_tick": "no: it starts SSH with it",
    "hare.c:on_request": "no: the page's own answer, in the browser",
    "hotspot.c:start": "no: it makes the network",
    "hotspot.c:ap_begin": "no: it makes the network",
    "link_screen.c:lop_scan_take": "no: handhelds' names, which are no secret",
    "main.c:menu_wifi": "no: it hands the name on, and its callers are here",
    "main.c:main": "no: --wifi-check's lines on a terminal, and a shot's own words",
    "report_screen.c:logs_wifi": "no: whether there is a network",
    "report_screen.c:logs_step": "see report_screen.c:report_rows",
    "testbuild_screen.c:tb_step_logs": "see testbuild_screen.c:tb_rows",
    "syncgroups.c:syncgroups_merge": "no: the saved networks, merged on the card",
    "sync_screen.c:sync_shot": "no: a shot's, with names of its own",
    "wifi_menu.c:wifi_label": "see wifi_menu.c:wifi_build",
    "wifi_menu.c:wifi_begin_scan": "see wifi_menu.c:wifi_build",
    "xfer_screen.c:xfer_logs_gather": "no: what the log pack masks",
    "xfer_screen.c:xfer_sgdb": "no: the page's, in the browser",
    "xfer_screen.c:xs_cable_services": "no: it starts SSH with it",
    "xfer_screen.c:xs_open": "no: it keeps it for the screen",
    "xfer_screen.c:xs_tick": "no: whether the link is up, and its address for the screen",
    "xfer_screen.c:xfer_screen_way": "see xfer_screen.c:xs_page_show",
}

# A code anybody may scan: a page of the website, no way in
OPEN = {
    "hotpanel.c:hotpanel_code_in": "the marked one, over it",
    "about_screen.c:support_header": "the Discord's and the tip's pages",
    "reportpanel.c:reportpanel_draw": "a report's link before the logs' ticket is in it",
}
# A present: plat_present's own, after plat_overlay_present, and these
PRESENTS = {
    "device/pixel2.c:show_screen": "plat_present's",
    "device/rg35xxsp.c:show_screen": "plat_present's",
    "device/brick.c:show_scaled": "plat_present's",
    "device/brick.c:plat_present": "itself",
    "device/desk.c:compose": "plat_present's, in the host's window",
    "device/pixel2.c:plat_save_screen": "a port's loading picture",
    "device/rg35xxsp.c:plat_save_screen": "a port's loading picture",
    "device/pixel2.c:show_black": "black",
    "device/rg35xxsp.c:show_black": "black",
}
GATED = ("device/pixel2.c", "device/rg35xxsp.c", "device/brick.c")


def bare(text):
    """The text with its comments blank, its lines kept"""
    def blank(m):
        return re.sub(r"[^\n]", " ", m.group(0)) if m.group(0).startswith("/") else m.group(0)
    return re.sub(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|/\*.*?\*/|//[^\n]*', blank, text, flags=re.S)


def functions(text):
    """{name: (first line, body)} of a file in the launcher's style: a brace
    at a line's start opens a function and another ends it"""
    out, lines, i = {}, text.split("\n"), 0
    while i < len(lines):
        if lines[i].rstrip() == "{":
            head, k = [], i - 1
            while k >= 0 and lines[k].strip() and not lines[k].startswith(("}", "#")) and not lines[k].rstrip().endswith(";"):
                head.insert(0, lines[k])
                k -= 1
            m = re.search(r"([A-Za-z_]\w*)\s*\(", " ".join(head))
            end = next((e for e in range(i, len(lines)) if lines[e].startswith("}")), len(lines) - 1)
            if m:
                name = m.group(1)
                while name in out:
                    name += "'"         # a second one, for another build
                out[name] = (i + 1, "\n".join(lines[i:end + 1]))
            i = end
        i += 1
    return out


def marks(what):
    """KNOWN's entry as [(text, times)]; [] for a see or a no"""
    if isinstance(what, str):
        return [] if what.startswith(("see ", "no: ")) else [(what, 1)]
    out = []
    for w in what:
        if isinstance(w, int):
            out[-1] = (out[-1][0], w)
        else:
            out.append((w, 1))
    return out


def read():
    src = {}
    for p in sorted((ROOT / "src").rglob("*.c")):
        name = str(p.relative_to(ROOT / "src"))
        if not name.startswith(SKIP) and name not in SKIP:
            src[name] = bare(p.read_text(encoding="utf-8", errors="replace"))
    return src


def look(src, cut=None):
    """What is wrong, as lines"""
    bad = []
    fns = {f: cut[f] if cut and f in cut else functions(t) for f, t in src.items()}
    watch = [(r, home, "a secret") for r, home in SECRETS.items()]
    watch += [(r, home, "a name") for r, home in NAMES.items()]
    watch += [(WORDS, None, "the word over a secret"), (r"\bkb_state\s+\w+;", "keyboard.c", "a keyboard of its own")]
    for f, table in fns.items():
        for fn, (line, body) in table.items():
            key = f"{f}:{fn.rstrip(chr(39))}"
            for rx, home, what in watch:
                m = re.search(rx, body)
                if m and f != home and key not in KNOWN:
                    at = line + body[:m.start()].count("\n")
                    bad.append(f"src/{f}:{at}: {fn} has {what} ({m.group(0)}) and no place in KNOWN")
            if re.search(r"\bqr_encode\(", body) and f not in ("hotpanel.c", "qr.c"):
                bad.append(f"src/{f}:{line}: {fn} makes a QR code past src/hotpanel.c")
            if re.search(r"\bhotpanel_code_(?:in|fill)_open\(", body) and key not in OPEN:
                bad.append(f"src/{f}:{line}: {fn} draws a code as anybody's and is not in OPEN")
            if "SDL_RenderPresent(" in body and key not in PRESENTS:
                bad.append(f"src/{f}:{line}: {fn} puts a frame on the panel past plat_present")
    for key, what in KNOWN.items():
        f, fn = key.split(":")
        if fn not in fns.get(f, {}):
            bad.append(f"src/{f}: no {fn}, which KNOWN has")
            continue
        if isinstance(what, str) and what.startswith("see ") and not marks(KNOWN.get(what[4:], "no: ")):
            bad.append(f"KNOWN: {key} is hidden by {what[4:]}, which hides nothing")
        for text, times in marks(what):
            have = fns[f][fn][1].count(text)
            if have < times:
                bad.append(f"src/{f}: {fn} hides it {have} of {times} times: {text}")
    for f in ("devtools_network.c", "devtools_logs.c"):
        if not re.search(r"\.secret = true", src[f]):
            bad.append(f"src/{f}: its page is not private")
    if "private_may_show()" not in fns["platform.c"].get("plat_overlay_present", (0, ""))[1]:
        bad.append("src/platform.c: plat_overlay_present asks private_may_show no more")
    if "private_wants_frame()" not in fns["ingame_screen.c"].get("gm_resume", (0, ""))[1]:
        bad.append("src/ingame_screen.c: gm_resume goes back to the game while the capture may still be hidden")
    if "private_wants_frame()" not in fns["platform.c"].get("plat_osd_until", (0, ""))[1]:
        bad.append("src/platform.c: plat_osd_until asks private_wants_frame no more: a still screen stays hidden for seconds")
    for f in GATED:
        body = "".join(b for _, b in fns[f].values())
        for call in ("plat_overlay_present(ren);", "plat_frame_shown();"):
            if call not in body:
                bad.append(f"src/{f}: its present does not call {call}")
    return bad


def main():
    src = read()
    bad = look(src)
    if bad:
        print("\n".join("  " + b for b in bad))
        print(f"  FAIL check-private: {len(bad)} (src/private.h says how a screen hides what it has)")
        return 1
    tried = missed = 0
    for key, what in KNOWN.items():
        f, fn = key.split(":")
        for text, _ in marks(what):
            table = functions(src[f])
            line, body = table[fn]
            table[fn] = (line, body.replace(text, "", 1))
            tried += 1
            if not look(src, {f: table}):
                missed += 1
                print(f"  {key}: without its mark ({text}) nothing fails")
    for f in ("devtools_network.c", "devtools_logs.c"):
        tried += 1
        if not look({**src, f: src[f].replace(".secret = true", "")}):
            missed += 1
            print(f"  {f}: without its mark nothing fails")
    if missed:
        print(f"  FAIL check-private: {missed} of {tried} marks can go unseen")
        return 1
    print(f"  ok check-private: {len(KNOWN)} places known, each of {tried} marks missed when it is taken out")
    return 0


if __name__ == "__main__":
    sys.exit(main())
