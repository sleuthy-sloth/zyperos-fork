#!/usr/bin/env python3
"""A stand-in for Syncthing, for tools/syncd-check.c: the launcher starts it
as it starts Syncthing (src/syncd.c: "$0 serve --home=... > log"), and it
answers the REST calls Sync makes on STGUIADDRESS with STGUIAPIKEY, as
Syncthing 2.2.0 answers them, and writes each call it was given, a line
each, to $ZYPEROS_SYNC_FAKE_LOG, so the check can say what the launcher
asked. It knows one other device, which it says is connected and which
nobody confirmed (the check holds the folders away from it).

As Syncthing does, a change of its config is answered only once the config
is saved: ZYPEROS_SYNC_FAKE_SAVE_MS long (Syncthing writes config.xml to
the card and syncs it at every change; tens to hundreds of ms on a
handheld's card). What it hears on the Wi-Fi and the devices asking to
connect come from the JSON file $ZYPEROS_SYNC_FAKE_WORLD, read at each
request ({"discovery": {...}, "pending": {...}, "connected": [...]}, as
Syncthing's /rest/system/discovery and /rest/cluster/pending/devices answer,
and the devices it says are connected). With
ZYPEROS_SYNC_FAKE_FAIL=1 it ends at once, as a Syncthing that cannot start.

The Bios folder's files on the other devices are the world's "bios_global"
({"name": {"size": ..., "modTime": ..., "blocksHash": ...}}), as
/rest/db/browse and /rest/db/file answer for it; as the folder is sent, the
.stignore Sync wrote in it is noted ("STIGNORE <its lines>"), what
Syncthing would read at its first scan.

The world's "case_clash" is one game's folder spelled in two cases
({"folder", "root", "local", "remote", "file", "local_time",
"remote_time"}): while the card has it as "local" (its own spelling), the
folder needs two files it cannot take (its summary "syncing", 2 files, 99%)
and a FolderErrors event names the other spelling's file, as Syncthing
2.2.0 reports it; once the card has it as "remote", nothing is needed.
/rest/db/file gives each spelling's global time.

The events are answered as Syncthing answers them: with a timeout (in
seconds) the request waits until an event comes or the timeout ends, and
the events of one request's kind are numbered one after another. Every
REST answer but the events' waits ZYPEROS_SYNC_FAKE_REST_MS first (a
handheld's Syncthing answering slower than this computer's loopback), and
a scan (POST /rest/db/scan) is answered, as Syncthing answers it, once the
folder was looked at: ZYPEROS_SYNC_FAKE_SCAN_MS later.

Of a folder and a device, /rest/db/completion says remoteState "unknown"
while the world's "cc_pending" lists the device (it connected, and its word
on the folders has not come yet); with the world's "share_states", as
Syncthing 2.2.0 does, "valid" only when the folder is shared with that
device and it is connected ("unknown" otherwise, for good while the folder
is not shared with it); else "valid".
/rest/db/status is a folder's summary: the files it needs and the sequence
of each device's index it counted (remoteSequence). The world's
"incoming" is a newer copy of one file on another device ({"folder",
"file", "from", "seq", "counted"}): a RemoteIndexUpdated event from it at
sequence "seq", the folder's summary counting that device's index at
"counted" (needing the file only once it counted "seq"; with "racy" the
event's summary counts it and still needs nothing, as one Syncthing began
before the index came and said after it), and
/rest/db/file answering a global version this one does not have,
available from it. The world's "kept" ({"folder", "file", "version"}) is a
file as this one has it and no device has newer: /rest/db/file answers that
version as both global and local. The world's "devices" are more devices of its config
({"deviceID", "name"}).

Its devices are paused and resumed as Syncthing's /rest/system/pause and
/rest/system/resume do (a change of its config each, saved as any is); a
paused one is never connected, and the world's "left_paused" are paused as
it starts (a config a power-off left so). /rest/stats/device says when it
last saw each device: now for a connected one, the world's "seen" ({ID:
seconds ago}) for the others, Syncthing's zero time (1970) for one never
seen. A change of the world's "devices" or "left_paused" is a change of its
config: a ConfigSaved event, as Syncthing sends one.

The card's free space is the world's "free_mb" of "total_mb" (720 of 118000,
a full game card, by default): as Syncthing does, every folder is in error
("insufficient space on disk for database") while the free space is under
minHomeDiskFree, which is 1 % until it is set (in % of the card, or in MB),
told by a StateChanged event as it goes in and out. The world's
"seed_folders" are the folders a config made before already has.

Standard library only.
"""
import json
import os
import sys
import threading
import time
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

KEY = os.environ.get("STGUIAPIKEY", "")
ADDR = urllib.parse.urlparse(os.environ.get("STGUIADDRESS", "http://127.0.0.1:8384"))
LOG = os.environ.get("ZYPEROS_SYNC_FAKE_LOG", "/dev/null")
WORLD = os.environ.get("ZYPEROS_SYNC_FAKE_WORLD", "")
SAVE_S = int(os.environ.get("ZYPEROS_SYNC_FAKE_SAVE_MS", "0") or 0) / 1000.0
REST_S = int(os.environ.get("ZYPEROS_SYNC_FAKE_REST_MS", "0") or 0) / 1000.0
SCAN_S = int(os.environ.get("ZYPEROS_SYNC_FAKE_SCAN_MS", "0") or 0) / 1000.0
SELF = "MFZWI3D-BONSGYC-YLTMRWG-C43ENR5-QXGZDMM-FZWI3DP-BONSGYY-LTMRWAD"
OTHER = "P56IOI7-MZJNU2Y-IQGDREY-DM2MGTI-MGL3BXN-PQ6W5BM-TBBZ4TJ-XZWICQ2"

devices = {SELF: {"deviceID": SELF, "name": ""},
           OTHER: {"deviceID": OTHER, "name": "Not Confirmed"}}
paused = set()
folders = {}
ignores = {}
# The folders and their ignore lines from one start to the next, in the file
# ZYPEROS_SYNC_FAKE_KEEP; with ZYPEROS_SYNC_FAKE_OLD=1 the states' lines are
# read as an older ZyperOS left them, the undo slot's alone
KEEP = os.environ.get("ZYPEROS_SYNC_FAKE_KEEP", "")
if KEEP and os.path.exists(KEEP):
    with open(KEEP) as kept:
        folders, ignores = json.load(kept)
    if os.environ.get("ZYPEROS_SYNC_FAKE_OLD") == "1":
        ignores["zyperos-states"] = ["*.undo.state"]
gone_pending = set()
options = {"minHomeDiskFree": {"value": 1, "unit": "%"}}
events = []
state = {}
# one request at a time changes what it knows, as Syncthing's own locks do
lock = threading.RLock()


def add_event(kind, data):
    events.append({"id": len(events) + 1, "type": kind, "data": data})


def shared_with(fid, did):
    return any(d.get("deviceID") == did for d in folders.get(fid, {}).get("devices", []))


def connected_ids():
    return [d for d in [OTHER] + list(world("connected") or []) if d not in paused]


def iso(t):
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(t))


def remote_state(fid, did):
    if did in (world("cc_pending") or []):
        return "unknown"
    if world("share_states") and (not shared_with(fid, did) or did not in connected_ids()):
        return "unknown"
    return "valid"


def summary(fid):
    """A folder's summary: the files it needs, each device's index counted"""
    inc = world("incoming") or {}
    need, rseq = 0, dict(state.get("#rseq", {}).get(fid, {}))
    if inc.get("folder") == fid:
        rseq[inc["from"]] = inc.get("counted", inc.get("seq", 1))
        need = 1 if rseq[inc["from"]] >= inc.get("seq", 1) else 0
    return {"state": state.get(fid, "idle"), "needFiles": need, "needBytes": 4096 * need,
            "globalBytes": 0, "globalFiles": 0, "remoteSequence": rseq}


def world_events():
    """Devices that connect or go, a word on the folders coming, a newer copy
    announced: the events Syncthing sends for each"""
    # the world's devices or a pause left by a power-off: its config changed
    cfg = json.dumps([world("devices") or [], world("left_paused") or []], sort_keys=True)
    if state.get("#cfg", "[[], []]") != cfg:
        state["#cfg"] = cfg
        paused.update(world("left_paused") or [])
        add_event("ConfigSaved", {})
    conn = set(world("connected") or []) - paused
    was = state.setdefault("#conn", set())
    for did in sorted(conn - was):
        add_event("DeviceConnected", {"id": did, "addr": "192.168.1.30:22000", "type": "tcp-client"})
    for did in sorted(was - conn):
        add_event("DeviceDisconnected", {"id": did, "error": "gone"})
    state["#conn"] = conn
    pend = set(world("cc_pending") or [])
    was_pend = state.setdefault("#pend", set())
    for did in sorted(was_pend - pend):
        # its word came: a summary and its completion for each folder shared with it
        for fid in folders:
            if shared_with(fid, did):
                add_event("FolderCompletion", {"folder": fid, "device": did, "completion": 100, "needBytes": 0,
                                               "globalBytes": 0, "needItems": 0, "remoteState": remote_state(fid, did)})
    state["#pend"] = pend
    inc = world("incoming") or {}
    key = json.dumps(inc, sort_keys=True)
    if inc and state.get("#inc") != key:
        state["#inc"] = key
        state["#inc_folder"] = inc["folder"]
        add_event("RemoteIndexUpdated", {"device": inc["from"], "folder": inc["folder"], "items": 1,
                                         "sequence": inc.get("seq", 1), "version": inc.get("seq", 1)})
        # "racy": a summary begun before the index came, said after it: its
        # remoteSequence counts the index, its needFiles do not yet
        add_event("FolderSummary", {"folder": inc["folder"], "summary": dict(summary(inc["folder"]), needFiles=0)
                                    if inc.get("racy") else summary(inc["folder"])})
    elif not inc and state.get("#inc"):
        # it came: the folder needs nothing any more
        was = json.loads(state["#inc"])
        state["#inc"] = None
        fid = state.pop("#inc_folder", "")
        # its index all counted now
        state.setdefault("#rseq", {}).setdefault(fid, {})[was["from"]] = was.get("seq", 1)
        add_event("ItemFinished", {"folder": fid, "item": "", "error": None, "type": "file", "action": "update"})
        add_event("FolderSummary", {"folder": fid, "summary": summary(fid)})


def note(line):
    with open(LOG, "a") as f:
        f.write(line + "\n")


def world(part):
    try:
        with open(WORLD) as f:
            return json.load(f).get(part, {})
    except (OSError, ValueError):
        return {}


def keep():
    if KEEP:
        with open(KEEP, "w") as f:
            json.dump([folders, ignores], f)


def saved():
    """A config change: answered once it is on the card (the other requests
    answered meanwhile, as Syncthing's are)"""
    keep()
    if SAVE_S:
        lock.release()
        try:
            time.sleep(SAVE_S)
        finally:
            lock.acquire()
    health()


def case_state():
    """One game's folder in two cases (the world's "case_clash")"""
    c = world("case_clash")
    if not c or c.get("folder") not in folders:
        return
    parent = os.path.join(c["root"], os.path.dirname(c["local"]))
    try:
        names = os.listdir(parent)
    except OSError:
        return
    clash = os.path.basename(c["local"]) in names
    if state.get("#case") == clash:
        return
    state["#case"] = clash
    fid = c["folder"]
    if clash and not state.get("#case_met"):
        # the other device, met: what moves is between the two
        state["#case_met"] = True
        events.append({"id": len(events) + 1, "type": "DeviceConnected", "data": {"id": OTHER}})
    if clash:
        events.append({"id": len(events) + 1, "type": "FolderErrors", "data": {"folder": fid, "errors": [
            {"path": c["remote"] + "/" + c["file"],
             "error": 'syncing: remote "%s" uses different upper or lowercase characters than local "%s"; '
                      'change the casing on either side to match the other' % (c["remote"], c["local"])}]}})
    events.append({"id": len(events) + 1, "type": "StateChanged",
                   "data": {"folder": fid, "from": "idle" if clash else "syncing", "to": "syncing" if clash else "idle"}})
    events.append({"id": len(events) + 1, "type": "FolderSummary", "data": {"folder": fid, "summary": {
        "state": "syncing" if clash else "idle", "needFiles": 2 if clash else 0, "needBytes": 12288 if clash else 0,
        "globalBytes": 1228800, "globalFiles": 100}}})


def health():
    """Each folder's state, as Syncthing's health check sets it"""
    free = float(world("free_mb") or 720)
    total = float(world("total_mb") or 118000)
    need = options.get("minHomeDiskFree") or {"value": 1, "unit": "%"}
    if need.get("unit") == "%":
        pct = free / total * 100
        bad = pct < need["value"]
        why = "current %.2f %% < required %s %%" % (pct, need["value"])
    else:
        bad = free < need["value"]
        why = "current %.1f MB < required %s MB" % (free, need["value"])
    stuck = world("scan_stuck") or ""
    for fid in folders:
        to = "error" if bad else "idle"
        if state.get(fid) != to:
            state[fid] = to
            data = {"folder": fid, "from": "idle", "to": to}
            if bad:
                data["error"] = "insufficient space on disk for database (/card/sync/index-v2): " + why
            events.append({"id": len(events) + 1, "type": "StateChanged", "data": data})
            # its whole state after, as Syncthing's summary service sends it
            events.append({"id": len(events) + 1, "type": "FolderSummary",
                           "data": {"folder": fid, "summary": dict(summary(fid), state=to,
                                                                   error=data.get("error", ""))}})
        # A scan whose end the events lost (the world's "scan_stuck"): the
        # folder said scanning, then only its summary says idle
        if fid == stuck and state.get(fid + "#stuck") is None:
            state[fid + "#stuck"] = 1
            events.append({"id": len(events) + 1, "type": "StateChanged",
                           "data": {"folder": fid, "from": "idle", "to": "scanning"}})
            events.append({"id": len(events) + 1, "type": "FolderSummary",
                           "data": {"folder": fid, "summary": {"state": "idle", "needFiles": 0, "needBytes": 0,
                                                               "globalBytes": 0, "globalFiles": 0}}})


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def answer(self, code, body=None):
        data = b"" if body is None else json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def handle_any(self, method):
        n = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(n).decode() if n else ""
        if self.headers.get("X-API-Key") != KEY:
            return self.answer(403)
        u = urllib.parse.urlparse(self.path)
        p, q = u.path, urllib.parse.parse_qs(u.query)
        note(f"{method} {self.path} {body}")
        if p == "/rest/events":
            return self.events(q)
        if REST_S:
            time.sleep(REST_S)
        if SCAN_S and p == "/rest/db/scan":
            time.sleep(SCAN_S)
        with lock:
            return self.handle_locked(method, p, q, body)

    def events(self, q):
        """Answered as one comes, or with none once the timeout ends"""
        since = int((q.get("since") or ["0"])[0])
        end = time.time() + int((q.get("timeout") or ["60"])[0])
        while True:
            with lock:
                health()
                case_state()
                world_events()
                out = [e for e in events if e["id"] > since]
            if out or time.time() >= end:
                return self.answer(200, out)
            time.sleep(0.02)

    def handle_locked(self, method, p, q, body):
        if p == "/rest/system/status":
            return self.answer(200, {"myID": SELF})
        if p == "/rest/config/devices" and method == "GET":
            more = {d["deviceID"]: d for d in world("devices") or [] if d.get("deviceID") not in devices}
            return self.answer(200, [dict(d, paused=d["deviceID"] in paused)
                                     for d in list(devices.values()) + list(more.values())])
        if p in ("/rest/system/pause", "/rest/system/resume"):
            did = (q.get("device") or [""])[0]
            if p.endswith("pause"):
                paused.add(did)
            else:
                paused.discard(did)
            saved()
            return self.answer(200)
        if p.startswith("/rest/config/devices/"):
            did = urllib.parse.unquote(p.rsplit("/", 1)[1])
            if method in ("PUT", "PATCH"):
                devices.setdefault(did, {"deviceID": did}).update(json.loads(body or "{}"))
                gone_pending.add(did)
            elif method == "DELETE":
                # taken out: it may ask again
                devices.pop(did, None)
                gone_pending.discard(did)
            saved()
            return self.answer(200)
        if p == "/rest/config/options":
            if method in ("PATCH", "PUT"):
                options.update(json.loads(body or "{}"))
            saved()
            return self.answer(200, options if method == "GET" else None)
        if p == "/rest/db/ignores":
            fid = (q.get("folder") or [""])[0]
            if method == "POST":
                ignores[fid] = json.loads(body)["ignore"]
                keep()
            return self.answer(200, {"error": None, "expanded": ignores.get(fid), "ignore": ignores.get(fid)})
        if p == "/rest/config/folders" and method == "GET":
            return self.answer(200, list(folders.values()))
        if p == "/rest/config/folders" and method == "PUT":
            folders.clear()
            for f in json.loads(body):
                folders[f["id"]] = f
                if f["id"] == "zyperos-bios":
                    try:
                        with open(os.path.join(f["path"], ".stignore")) as ign:
                            note("STIGNORE " + ign.read().replace("\n", "|"))
                    except OSError:
                        note("STIGNORE none")
            saved()
            return self.answer(200)
        if p.startswith("/rest/config/folders/"):
            fid = urllib.parse.unquote(p.rsplit("/", 1)[1])
            if method == "PUT":
                folders[fid] = json.loads(body)
            elif method == "DELETE":
                folders.pop(fid, None)
            saved()
            return self.answer(200)
        if p == "/rest/system/connections":
            return self.answer(200, {"connections": {d: {"connected": True} for d in connected_ids()}})
        if p == "/rest/stats/device":
            now, seen, conn = time.time(), world("seen") or {}, connected_ids()
            ids = list(devices) + [d["deviceID"] for d in world("devices") or []]
            return self.answer(200, {d: {"lastSeen": iso(now if d in conn else now - seen[d] if d in seen else 0),
                                         "lastConnectionDurationS": 0} for d in ids})
        if p == "/rest/db/status":
            return self.answer(200, summary((q.get("folder") or [""])[0]))
        if p == "/rest/system/discovery":
            return self.answer(200, world("discovery"))
        if p == "/rest/cluster/pending/devices":
            if method == "DELETE":
                gone_pending.update(q.get("device", []))
                return self.answer(200)
            return self.answer(200, {k: v for k, v in world("pending").items()
                                     if k not in gone_pending and k not in devices})
        if p.startswith("/rest/cluster/pending/"):
            return self.answer(200, {})
        if p == "/rest/db/browse" and q.get("folder") == ["zyperos-bios"]:
            g = world("bios_global") or {}
            return self.answer(200, [{"name": k, "size": v["size"], "modTime": v.get("modTime", "2026-12-01T10:00:00Z"),
                                      "type": "FILE_INFO_TYPE_FILE"} for k, v in g.items()])
        if p == "/rest/db/file" and q.get("folder") == ["zyperos-bios"]:
            g = (world("bios_global") or {}).get((q.get("file") or [""])[0])
            if not g:
                return self.answer(404)
            return self.answer(200, {"global": dict(g, deleted=False), "local": {}, "availability": []})
        inc = world("incoming") or {}
        if p == "/rest/db/file" and inc and q.get("folder") == [inc.get("folder")] and \
                q.get("file") == [inc.get("file")]:
            return self.answer(200, {"global": {"name": inc["file"], "version": [{"id": "B", "value": 2}],
                                                "sequence": 9, "deleted": False},
                                     "local": {"name": inc["file"], "version": [{"id": "A", "value": 1}],
                                               "sequence": 3},
                                     "availability": [{"id": inc["from"], "fromTemporary": False}]})
        # "kept": the file as this one has it, with no newer copy anywhere
        # ({"folder", "file", "version"}): global and local the same version
        k = world("kept") or {}
        if p == "/rest/db/file" and k and q.get("folder") == [k.get("folder")] and q.get("file") == [k.get("file")]:
            v = k.get("version") or []
            return self.answer(200, {"global": {"name": k["file"], "version": v, "sequence": 12, "deleted": False},
                                     "local": {"name": k["file"], "version": v, "sequence": 12},
                                     "availability": []})
        c = world("case_clash")
        if p == "/rest/db/file" and c and q.get("folder") == [c.get("folder")]:
            f = (q.get("file") or [""])[0]
            for k in ("local", "remote"):
                if f == c[k]:
                    return self.answer(200, {"global": {"name": f, "modified": c[k + "_time"], "deleted": False},
                                             "local": {}, "availability": []})
            return self.answer(404)
        if p == "/rest/db/completion":
            fid, did = (q.get("folder") or [""])[0], (q.get("device") or [""])[0]
            return self.answer(200, {"completion": 100, "needItems": 0, "needDeletes": 0,
                                     "needBytes": 0, "globalBytes": 0,
                                     "remoteState": remote_state(fid, did) if fid and did else "valid"})
        if p == "/rest/system/shutdown":
            self.answer(200)
            os._exit(0)
        return self.answer(200, {})

    def do_GET(self): self.handle_any("GET")
    def do_POST(self): self.handle_any("POST")
    def do_PUT(self): self.handle_any("PUT")
    def do_PATCH(self): self.handle_any("PATCH")
    def do_DELETE(self): self.handle_any("DELETE")


note("STARTED " + " ".join(sys.argv[1:2]))
for f in world("seed_folders") or []:
    folders[f["id"]] = f
if os.environ.get("ZYPEROS_SYNC_FAKE_FAIL") == "1":
    sys.exit(1)
ThreadingHTTPServer.daemon_threads = True
ThreadingHTTPServer((ADDR.hostname, ADDR.port), Handler).serve_forever()
