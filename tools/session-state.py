#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Keep one small state file for each Claude Code session that works on ZyperOS.

Claude Code runs this as a hook (portal/README.md, "Sessions", says how). Each run reads
the hook's JSON on stdin, updates ~/Library/Caches/ZyperOS/sessions/<id>.json and
ends. It prints nothing and always exits 0, so it can never change or stop a
session. The machine's reporter (tools/board-report.py) sends these files to the
Board, where the Control Room shows what every session does and which ones wait
for a person.

Only sessions inside the folders named in ~/.config/zyperos/session-state.json
({"roots": ["/path/to/a/checkout", ...]}) get a file. With no config, nothing is
written. The prompt a person types is never stored. "transcript" and "_seen_s"
are for this machine only: the reporter does not send them.

When a session begins to wait for a person, and when that wait ends, it starts the
installed reporter (--kick), so the Control Room shows it at once, and does not
wait for it.

    python3 tools/session-state.py --self-test   check the script itself

States:
  working  a turn runs
  waits    the session asked a person something (a question, a permission, or
           the question at the end of a turn)
  idle     the turn ended and nothing is asked
  ended    the session closed

"refused" counts the steps that auto mode refused in this turn, and
"refused_what" is the last one: the tool and the reason, never what it was given.
They change no state, since a session can go on another way; an idle session
that has them stopped after a refusal.
"""
import fcntl
import json
import os
import re
import subprocess
import sys
import time

VERSION = 1
HEARTBEAT_S = 60          # a working session rewrites its file at most this often
MAX_STDIN = 4 * 1024 * 1024

# Tools whose call is a question to a person. The value says where the text is.
WRAP_UP = re.compile(r"(^|__)wrap_up$")
ASK = "AskUserQuestion"

WAIT_NOTES = {
    "permission_prompt": "permission",
    "elicitation_dialog": "form",
    "elicitation_url_dialog": "form",
    "agent_needs_input": "question",
}


def now():
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())


# ---- what is left out of a session's words. The same lines are in
# tools/session-state.py and tools/board-report.py: each runs alone, from a
# copy of its own, and the second does not trust what the first wrote
GAP = "\u2026"
# More of a text than this is cut away, at a space: far more than is ever kept
REDACT_MAX = 4000
PRIVATE_KEY = re.compile(r"-----BEGIN [A-Z0-9 ]*PRIVATE KEY[A-Z ]*-----.*?(?:-----END [A-Z0-9 ]*PRIVATE KEY[A-Z ]*-----|\Z)", re.S)
USERINFO = re.compile(r"\b([A-Za-z][A-Za-z0-9+.-]{0,20}://)(?:[^\s/?#]*@|[^\s/:@]+:(?!\d+(?:[/?#]|\s|$))[^\s@]*@)")
SCHEME = re.compile(r"\b((?i:bearer)|Basic|BASIC)\s+(?:\u2026(?!\w)|[\"'`]*[^\s\"'`]+)")
# A value after its label: between its marks, whole, however many lines, the
# marks of three before those of one; else its first word, and for a header
# the scheme before it or the other cookies after it. What was left out before
# is matched as it is, so a second pass takes no more. No two parts beside each
# other take the same character, so a long hostile text costs no more than its
# length
SECRET_LABEL = re.compile(r"""((?:(?i:password|passwd|passphrase|pwd|secret|token|api[ _-]?key|authorization|cookie)|(?<![A-Za-z0-9])(?i:key)|(?<=[a-z])Key)s?(?:[_-][\w-]{0,60})?(?:[\\"'`*\])][\\"'`*_\])]*)?\s*(?::=|=>|[:=\uff1a])\s*(?:[*_]+\s*)?)"""
                          r"""(\u2026(?!\w)|```(?s:.*?)(?:```|\Z)|``(?s:.*?)(?:``|\Z)|\"{3}(?s:.*?)(?:\"{3}|\Z)|'{3}(?s:.*?)(?:'{3}|\Z)|\\"(?s:.*?)(?:\\"|\Z)"""
                          r"""|"(?:[^"\\]|\\(?s:.))+(?:"|\Z)|'(?:[^'\\]|\\(?s:.))+(?:'|\Z)|`[^`]+(?:`|\Z)|[^\s;]+(?:;\s*[^\s;=]+=[^\s;]+)*)""")
AUTH = re.compile(r"((?i:authorization)_*(?:[\"'`*][\"'`*_]*)?\s*[:=]\s*(?:[*_]+\s*)?[\"'`]*)[A-Za-z][\w-]*\s+(?:\u2026(?!\w)|[^\s\"'`]+)")
UUID = re.compile(r"(?<![0-9A-Fa-f])[0-9A-Fa-f]{8}(?:-[0-9A-Fa-f]{4}){3}-[0-9A-Fa-f]{12}(?![0-9A-Fa-f])")
KNOWN_KEY = re.compile(r"(?<![A-Za-z0-9])(?:(?:sk-|[spr]k_(?:live|test)|gh[opsur]_|github_pat_|glpat-|xox[abpsr]-|ya29\.|zbm_)\S+|(?:AKIA|ASIA|AIza)[\w-]{8,}|eyJ[\w-]*\.[\w-]*\.[\w-]*)")


# Short words of a path that have no vowel, or hardly one
SHORT = set("c h md py js mjs ts css html htm json sh txt png svg jpg gif mp4 wav src res mk cfg ini yml yaml toml sql img xz gz tar zip dtb dts so git gh ci pr rc ui sd usb hw tv bt gb gbc gba nes ps1 psp px2 www com org".split())


def reads(word):
    """Whether a run of letters could be a word: some vowels, not too many consonants in a row"""
    w = word.lower()
    vowels = sum(c in "aeiouy" for c in w)
    return 3 <= len(w) <= 18 and vowels * 7 >= len(w) and not re.search(r"[^aeiouy]{6}", w)


def random_like(token):
    """Whether a token is more noise than words: too little of it can be read
    as words and numbers, or one unbroken run in it is noise. Names, paths,
    dates and a short commit hash are not"""
    def noise(v):
        size = clear = pieces = hashes = 0
        for run in re.findall(r"[A-Za-z0-9]+", v):
            size += len(run)
            if run.isdigit() and len(run) <= 8:
                clear += len(run)
                continue
            # One short commit hash, as a branch's name can end with
            if not hashes and re.fullmatch(r"[0-9a-f]{6,12}", run):
                clear, pieces, hashes = clear + len(run), pieces + 1, 1
                continue
            if run.lower() in SHORT:
                clear, pieces = clear + len(run), pieces + 1
                continue
            parts = re.findall(r"[A-Z]?[a-z]+|[A-Z]+|\d+", run)
            clear += sum(len(p) for p in parts if (2 <= len(p) <= 8 if p.isdigit() else reads(p)))
            # A run cut into many small pieces by its digits and capitals is no word, whatever they spell
            pieces += len(parts) + (len(parts) if len(run) >= 10 and len(run) < 3.2 * len(parts) else 0)
        return size > 0 and (clear * 2 < size or size < 2.4 * pieces)
    if re.fullmatch(r"\W*\d{4}-\d\d-\d\dT[\d:.]+Z?\W*", token):
        return False
    if len(token) >= 20 and noise(token):
        return True
    for run in re.findall(r"[A-Za-z0-9]+", token):
        # Unbroken and long: letters with digits among them, or capitals in every few letters
        if len(run) >= 16 and ((re.search(r"\d", run) and re.search(r"[A-Za-z]", run)) or len(run) < 4 * len(re.findall(r"[A-Z]?[a-z]+|[A-Z]+", run))):
            return True
        if len(run) >= 13 and noise(run):
            return True
    return False


def redact(text):
    """A text with what may be a secret left out: known keys, what follows
    Bearer or a label such as "password:", a URL's user, a UUID, a private key,
    and any long token that reads as noise. Doing it twice changes nothing."""
    if len(text) > REDACT_MAX:
        # The last word can be a part of a secret, too short to be known as one
        text = text[:REDACT_MAX]
        text = text[:max(text.rfind(c) for c in " \n\t") + 1]
    text = PRIVATE_KEY.sub(GAP, text)
    text = USERINFO.sub(lambda m: m.group(1) + GAP + "@", text)
    text = AUTH.sub(lambda m: m.group(1) + GAP, text)
    text = SCHEME.sub(lambda m: m.group(1) + " " + GAP, text)
    text = SECRET_LABEL.sub(lambda m: m.group(1) + GAP, text)
    text = UUID.sub(GAP, text)

    def token(m):
        t = m.group(0)
        if KNOWN_KEY.search(t):
            return GAP
        # A path or an address keeps the parts that can be read
        if re.match(r"~?/|[A-Za-z][A-Za-z0-9+.-]*://", t.lstrip("\"'`([<*")):
            return "/".join(GAP if random_like(p) else p for p in t.split("/"))
        return GAP if random_like(t) else t
    return re.sub(r"\S+", token, text)
# ---- end of what is left out


def clip(v, n):
    """A text as one line of n characters at most, with no secret in it"""
    if not isinstance(v, str):
        return ""
    v = " ".join(redact(v).split())
    return v if len(v) <= n else v[: n - 1].rstrip() + "\u2026"


def home_path(*parts):
    return os.path.join(os.path.expanduser("~"), *parts)


def sessions_dir():
    return os.environ.get("ZYPEROS_SESSIONS_DIR") or home_path(
        "Library", "Caches", "ZyperOS", "sessions"
    )


def for_a_person(st):
    """The session waits for a person: it asks, or it stopped after a refusal"""
    return st.get("state") == "waits" or (st.get("state") == "idle" and bool(st.get("refused")))


def kick():
    """Have the machine's report sent now, by a process that outlives this one"""
    reporter = os.environ.get("ZYPEROS_REPORTER") or home_path(
        "Library", "Application Support", "ZyperOS", "board-report.py"
    )
    if os.path.isfile(reporter):
        subprocess.Popen(
            ["/usr/bin/python3" if os.path.exists("/usr/bin/python3") else sys.executable, "-I", reporter, "--kick"],
            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            start_new_session=True, close_fds=True,
        )


def load_roots():
    path = os.environ.get("ZYPEROS_SESSION_STATE_CONFIG") or home_path(
        ".config", "zyperos", "session-state.json"
    )
    try:
        with open(path, encoding="utf-8") as f:
            roots = json.load(f).get("roots")
    except (OSError, ValueError, AttributeError):
        return []
    out = []
    for r in roots if isinstance(roots, list) else []:
        if isinstance(r, str) and r.startswith(("/", "~")):
            out.append(os.path.realpath(os.path.expanduser(r)))
    return out


def root_of(cwd, roots):
    """The configured folder that holds cwd, or None."""
    try:
        real = os.path.realpath(cwd)
    except (OSError, ValueError):
        return None
    for r in roots:
        if real == r or real.startswith(r.rstrip("/") + "/"):
            return r
    return None


def git_branch(cwd):
    """The branch of the checkout that holds cwd, read from its files (no git run)."""
    d = cwd
    for _ in range(40):
        dot = os.path.join(d, ".git")
        try:
            if os.path.isdir(dot):
                head = os.path.join(dot, "HEAD")
            elif os.path.isfile(dot):
                with open(dot, encoding="utf-8") as f:
                    line = f.readline().strip()
                if not line.startswith("gitdir:"):
                    return ""
                gd = line[len("gitdir:"):].strip()
                head = os.path.join(gd if os.path.isabs(gd) else os.path.join(d, gd), "HEAD")
            else:
                up = os.path.dirname(d)
                if up == d:
                    return ""
                d = up
                continue
            with open(head, encoding="utf-8") as f:
                ref = f.readline().strip()
        except OSError:
            return ""
        if ref.startswith("ref: refs/heads/"):
            return ref[len("ref: refs/heads/"):][:120]
        return ""  # a detached HEAD has no branch
    return ""


def question_of(tool_input):
    """The first question of an AskUserQuestion call, and its answers."""
    qs = tool_input.get("questions") if isinstance(tool_input, dict) else None
    q = qs[0] if isinstance(qs, list) and qs and isinstance(qs[0], dict) else {}
    labels = [
        clip(o.get("label"), 40)
        for o in (q.get("options") if isinstance(q.get("options"), list) else [])
        if isinstance(o, dict)
    ]
    return clip(q.get("question"), 200), [x for x in labels if x][:4]


def wrap_of(tool_input):
    """What a turn's closing call says: the recap, and the question if it has one."""
    if not isinstance(tool_input, dict):
        return {}
    labels = [
        clip(a.get("label") or a.get("action"), 40)
        for a in (tool_input.get("actions") if isinstance(tool_input.get("actions"), list) else [])
        if isinstance(a, dict)
    ]
    return {
        "recap": clip(tool_input.get("recap"), 400),
        "ask": clip(tool_input.get("ask"), 200),
        "answers": [x for x in labels if x][:4],
        "blocked": tool_input.get("blocked") is True,
    }


def first_sentence(v):
    """The first sentence of a message, for a turn that ends with no status
    text of its own: the message itself can hold anything, and is not kept"""
    if not isinstance(v, str):
        return ""
    v = re.sub(r"```.*?(?:```|\Z)", "\n", redact(v), flags=re.S)
    for line in v.splitlines():
        line = line.strip().lstrip("#>*- ").strip()
        if re.search(r"\w", line):
            return clip(re.split(r"(?<=[.!?\u3002\uff01\uff1f])\s", line)[0], 200)
    return ""


def set_state(st, state, why, t):
    if st.get("state") != state or st.get("why") != why:
        st["state"], st["why"], st["since"] = state, why, t


def clear_ask(st):
    st["ask"], st["answers"], st["blocked"] = "", [], False


def apply(st, ev, t):
    """Change st for one hook event. Returns False when the file needs no write."""
    name = ev.get("hook_event_name")
    title = clip(ev.get("session_title"), 120)
    if title:
        st["title"] = title

    if name == "SessionStart":
        # After a compaction the turn goes on; any other start waits for a prompt.
        if ev.get("source") != "compact" or not st.get("state"):
            clear_ask(st)
            set_state(st, "idle", "start", t)
        return True

    if name == "UserPromptSubmit":
        st["turns"] = int(st.get("turns") or 0) + 1
        st.pop("wrap", None)
        st.pop("refused", None)
        st.pop("refused_what", None)
        clear_ask(st)
        set_state(st, "working", "turn", t)
        return True

    if name == "PreToolUse":
        tool = ev.get("tool_name") or ""
        if tool == ASK:
            st["ask"], st["answers"] = question_of(ev.get("tool_input"))
            st["blocked"] = True
            set_state(st, "waits", "question", t)
            return True
        if WRAP_UP.search(tool):
            st["wrap"] = wrap_of(ev.get("tool_input"))  # used when the turn ends
            return True
        return False

    if name == "PostToolBatch":
        # Tools ran, so the session works: a question was answered, a permission
        # was given, or a turn that the app started goes on.
        fresh = st.get("state") == "working" and st.get("_seen_s", 0) > time.time() - HEARTBEAT_S
        if fresh:
            return False
        if st.get("state") != "working":
            clear_ask(st)
        set_state(st, "working", "turn", t)
        return True

    if name == "PermissionDenied":
        # The tool's input stays out: it can hold anything
        tool, reason = ev.get("tool_name"), ev.get("reason")
        st["refused"] = int(st.get("refused") or 0) + 1
        st["refused_what"] = clip(": ".join(v for v in (tool, reason) if isinstance(v, str) and v), 120)
        return True

    if name == "Notification":
        why = WAIT_NOTES.get(ev.get("notification_type"))
        if not why or st.get("state") == "waits":
            return False
        st["ask"], st["answers"], st["blocked"] = clip(ev.get("message"), 200), [], True
        set_state(st, "waits", why, t)
        return True

    if name == "Stop":
        wrap = st.pop("wrap", None) or {}
        recap = wrap.get("recap") or first_sentence(ev.get("last_assistant_message"))
        if recap:
            st["recap"] = recap
        bg = ev.get("background_tasks")
        st["background"] = len(bg) if isinstance(bg, list) else 0
        if wrap.get("ask"):
            st["ask"], st["answers"], st["blocked"] = wrap["ask"], wrap["answers"], wrap["blocked"]
            set_state(st, "waits", "answer", t)
        else:
            clear_ask(st)
            set_state(st, "idle", "turn_end", t)
        return True

    if name == "StopFailure":
        clear_ask(st)
        st["recap"] = clip("The turn stopped on an error: %s" % (ev.get("error") or "unknown"), 400)
        set_state(st, "idle", "error", t)
        return True

    if name == "SessionEnd":
        st.pop("wrap", None)
        set_state(st, "ended", clip(ev.get("reason"), 40) or "end", t)
        return True

    return False


def run(ev):
    sid = ev.get("session_id")
    cwd = ev.get("cwd")
    if not isinstance(sid, str) or not re.fullmatch(r"[A-Za-z0-9_-]{8,80}", sid):
        return
    if not isinstance(cwd, str) or not cwd.startswith("/"):
        return
    if ev.get("agent_id"):
        return  # a helper inside a session; the session itself reports
    root = root_of(cwd, load_roots())
    if not root:
        return

    d = sessions_dir()
    os.makedirs(d, mode=0o700, exist_ok=True)
    path = os.path.join(d, sid + ".json")
    with open(os.path.join(d, "." + sid + ".lock"), "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        try:
            with open(path, encoding="utf-8") as f:
                st = json.load(f)
            if not isinstance(st, dict):
                st = {}
        except (OSError, ValueError):
            st = {}

        t = now()
        waited = for_a_person(st)
        if not apply(st, ev, t):
            return
        st.update({
            "v": VERSION,
            "session": sid,
            "host": os.environ.get("CLAUDE_CODE_HOST_SESSION_ID", "")[:80],
            "pid": os.getppid(),
            "cwd": cwd,
            "root": root,
            "branch": git_branch(cwd),
            "seen": t,
            "_seen_s": int(time.time()),
        })
        st.setdefault("started", t)
        if isinstance(ev.get("model"), str):
            st["model"] = ev["model"][:60]
        if isinstance(ev.get("transcript_path"), str):
            st["transcript"] = ev["transcript_path"]

        tmp = "%s.%d.tmp" % (path, os.getpid())
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump(st, f, ensure_ascii=False, sort_keys=True)
        os.replace(tmp, path)
    if for_a_person(st) != waited:
        kick()


def self_test():
    import tempfile

    base = tempfile.mkdtemp(prefix="session-state-")
    repo = os.path.join(base, "repo")
    wt = os.path.join(base, "wt")
    os.makedirs(os.path.join(repo, ".git", "worktrees", "wt"))
    os.makedirs(os.path.join(repo, "src"))
    os.makedirs(wt)
    with open(os.path.join(repo, ".git", "HEAD"), "w") as f:
        f.write("ref: refs/heads/main\n")
    with open(os.path.join(repo, ".git", "worktrees", "wt", "HEAD"), "w") as f:
        f.write("ref: refs/heads/fix/a-thing\n")
    with open(os.path.join(wt, ".git"), "w") as f:
        f.write("gitdir: %s\n" % os.path.join(repo, ".git", "worktrees", "wt"))
    cfg = os.path.join(base, "config.json")
    os.environ["ZYPEROS_SESSION_STATE_CONFIG"] = cfg
    os.environ["ZYPEROS_SESSIONS_DIR"] = os.path.join(base, "sessions")
    sid = "0123abcd-test"
    # A stand-in for the reporter: it writes a line for each kick
    kicked = os.path.join(base, "kicked")
    os.environ["ZYPEROS_REPORTER"] = os.path.join(base, "reporter.py")
    with open(os.environ["ZYPEROS_REPORTER"], "w") as f:
        f.write("import sys\nopen(%r, 'a').write(' '.join(sys.argv[1:]) + '\\n')\n" % kicked)

    def kicks(n):
        """The kicks so far, once there are n or 10 seconds went by"""
        for _ in range(100):
            try:
                with open(kicked) as f:
                    lines = f.read().splitlines()
            except OSError:
                lines = []
            if len(lines) >= n:
                break
            time.sleep(0.1)
        return lines
    fails = []

    def send(event, cwd=None, **more):
        ev = {"session_id": sid, "cwd": cwd or os.path.join(repo, "src"), "hook_event_name": event}
        ev.update(more)
        run(ev)

    def state():
        try:
            with open(os.path.join(base, "sessions", sid + ".json"), encoding="utf-8") as f:
                return json.load(f)
        except OSError:
            return None

    def check(label, ok):
        print(("ok    " if ok else "FAIL  ") + label)
        if not ok:
            fails.append(label)

    send("SessionStart", source="startup")
    check("no config: nothing is written", state() is None)
    with open(cfg, "w") as f:
        json.dump({"roots": [repo, wt]}, f)
    send("SessionStart", cwd=base, source="startup")
    check("a folder outside the roots: nothing is written", state() is None)

    send("SessionStart", source="startup", session_title="Fix the thing")
    s = state()
    check("start: idle, with title and branch",
          s and s["state"] == "idle" and s["title"] == "Fix the thing" and s["branch"] == "main")
    send("UserPromptSubmit", prompt="a private line")
    s = state()
    check("a prompt: working, turn 1", s["state"] == "working" and s["turns"] == 1)
    check("the prompt's text is not stored", "a private line" not in json.dumps(s))

    send("PreToolUse", tool_name="AskUserQuestion", tool_input={"questions": [
        {"question": "Which way?", "options": [{"label": "Left"}, {"label": "Right"}]}]})
    s = state()
    check("a question: waits, with its text and answers",
          s["state"] == "waits" and s["why"] == "question" and s["ask"] == "Which way?"
          and s["answers"] == ["Left", "Right"] and s["blocked"] is True)
    check("a session that begins to wait sends the report", kicks(1) == ["--kick"])
    send("PostToolBatch")
    s = state()
    check("tools ran after the answer: working, question gone",
          s["state"] == "working" and s["ask"] == "" and s["answers"] == [])
    check("and the end of the wait sends the report too", kicks(2) == ["--kick"] * 2)
    seen = s["seen"]
    s["seen"] = "x"
    with open(os.path.join(base, "sessions", sid + ".json"), "w") as f:
        json.dump(s, f)
    send("PostToolBatch")
    check("a second batch inside a minute: no write", state()["seen"] == "x" and seen != "x")

    send("Notification", notification_type="permission_prompt", message="Claude needs your permission")
    s = state()
    check("a permission prompt: waits", s["state"] == "waits" and s["why"] == "permission")
    send("Notification", notification_type="idle_prompt", message="x")
    check("other notes change nothing", state()["why"] == "permission")
    send("PostToolBatch")
    check("the permission was given: working", state()["state"] == "working")

    send("PreToolUse", tool_name="mcp__ccd_turn__wrap_up", tool_input={
        "recap": "The fix is in. Nothing is pushed.", "ask": "Push it?",
        "actions": [{"label": "Push it"}, {"label": "Not now"}], "blocked": True})
    check("the closing call alone does not end the turn", state()["state"] == "working")
    send("Stop", last_assistant_message="long text", background_tasks=[{"id": "a"}])
    s = state()
    check("turn end with a question: waits for the answer",
          s["state"] == "waits" and s["why"] == "answer" and s["ask"] == "Push it?"
          and s["answers"] == ["Push it", "Not now"] and s["blocked"] is True
          and s["recap"] == "The fix is in. Nothing is pushed." and s["background"] == 1)

    send("UserPromptSubmit", prompt="yes")
    send("PreToolUse", tool_name="Bash", tool_input={"command": "true"})
    send("Stop", last_assistant_message="  Done.\n\nAll of it. ")
    s = state()
    check("turn end with no question: idle, recap from the last message's first sentence",
          s["state"] == "idle" and s["ask"] == "" and s["recap"] == "Done."
          and s["turns"] == 2 and "wrap" not in s)

    send("Stop", last_assistant_message="```\nTOKEN=x\n```\n")
    check("a last message with no sentence keeps the status text", state()["recap"] == "Done.")
    send("Stop", last_assistant_message="## It is on fix/lamp with password: hunter2 now. The rest is private.")
    check("its secrets are left out", state()["recap"] == "It is on fix/lamp with password: \u2026 now.")
    send("Stop", last_assistant_message="word " * 100)
    check("a long sentence is cut at 200", 190 < len(state()["recap"]) <= 200)
    send("PreToolUse", tool_name="AskUserQuestion", tool_input={"questions": [
        {"question": "Is ghp_a1 " + "x" * 190 + " right?", "options": [{"label": "Bearer abc.d"}]}]})
    s = state()
    check("a question and its answers have no secret", "ghp_a1" not in s["ask"] and s["answers"] == ["Bearer \u2026"])
    send("UserPromptSubmit", prompt="x")
    send("PreToolUse", tool_name="mcp__ccd_turn__wrap_up", tool_input={"recap": "Set " + "a " * 190 + "key: abc123 here"})
    send("Stop")
    check("a status text is cleaned before it is cut", "abc1" not in state()["recap"])
    check("what is left out changes nothing the second time, and names stay", all(
        redact(redact(v)) == redact(v) == want for v, want in (
            ("pwd=x; Bearer y https://a:b@c.d/e", "pwd=\u2026; Bearer \u2026 https://\u2026@c.d/e"),
            ("0a1b2c3d-1111-4222-8333-444455556666 aB3.dE-5f/Gh+7jK=9LmN0pQ", "\u2026 \u2026"),
            ("_**Password**_: hunter2 a", "_**Password**_: \u2026 a"),
            ("_`token`_: x1 a", "_`token`_: \u2026 a"),
            ("_**Authorization**_: Digest abc a", "_**Authorization**_: \u2026 a"),
            ("password: ```hunter2``` a", "password: \u2026 a"),
            ("password:\n```sh\nhunter2 b\n``` a", "password:\n\u2026 a"),
            ('token = """abc\n def""" a', "token = \u2026 a"),
            ("token = \'\'\'abc def\'\'\' a", "token = \u2026 a"),
            ('secret: "" a', "secret: \u2026 a"),
            ("PR #12 on fix/lamp-colors-r36s at 5f07115e in ~/src/x/board-report.py", "PR #12 on fix/lamp-colors-r36s at 5f07115e in ~/src/x/board-report.py"))))

    slow = 0
    # Past the limit, where the text is cut, and just under it, where all of it is read
    for v in ("Password" + "_" * 5000, "Password" + "_" * 3900, "password-" * 430, "key_" * 990, "Password" + "*_" * 1900, "authorization_*" * 260, "key: \"" + "\\" * 3900, "https://a:" * 390, "eyJ-" * 990, "a: " * 1300, "key:" + " " * 3900):
        at = time.monotonic()
        redact(v)
        slow = max(slow, time.monotonic() - at)
    check("a hostile text takes no time: %.3f s at most" % slow, slow < 0.5)
    check("a text past its limit is cut, never passed on", "hunter" not in redact("a " * 3000 + "hunter") and redact("x" * 5000) == "")

    send("SessionStart", source="compact")
    check("a compaction keeps the state", state()["why"] == "turn_end")
    send("PostToolBatch", agent_id="sub-1")
    check("a helper's events are ignored", state()["state"] == "idle")
    send("UserPromptSubmit", cwd=wt)
    check("a worktree's branch is read", state()["branch"] == "fix/a-thing")
    send("StopFailure", error="rate_limit")
    s = state()
    check("a failed turn: idle, error", s["state"] == "idle" and s["why"] == "error")
    send("SessionEnd", reason="other")
    s = state()
    check("the end: ended", s["state"] == "ended" and s["why"] == "other")
    check("ids and times are there",
          s["session"] == sid and s["v"] == 1 and s["started"] <= s["seen"] and s["pid"] > 0)

    send("UserPromptSubmit", prompt="x")
    denied = {"tool_name": "Bash", "tool_input": {"command": "a private line"}, "tool_use_id": "t1", "reason": "[Irreversible Local Destruction] token=abc1"}
    n = len(kicks(8))
    send("PermissionDenied", **denied)
    send("PermissionDenied", **dict(denied, tool_name="Edit", reason="[Protected " + "word " * 60))
    s = state()
    check("a refused step is counted, the last one is said, and the session still works",
          s["state"] == "working" and s["refused"] == 2 and s["refused_what"].startswith("Edit: [Protected word") and len(s["refused_what"]) <= 120)
    send("PermissionDenied", **denied)
    check("what the tool was given is not kept, nor a secret", state()["refused_what"] == "Bash: [Irreversible Local Destruction] token=\u2026"
          and "a private line" not in json.dumps(state()))
    send("PermissionDenied", agent_id="sub-1", **denied)
    check("a helper's refusal is not the session's", state()["refused"] == 3 and len(kicks(n)) == n)
    send("Stop", last_assistant_message="I stopped here.")
    s = state()
    check("at the turn's end it stays, and the report is sent", s["state"] == "idle" and s["refused"] == 3 and len(kicks(n + 1)) == n + 1)
    send("PermissionDenied")
    check("with no fields given it is counted all the same", state()["refused"] == 4 and state()["refused_what"] == "")
    send("UserPromptSubmit", prompt="x")
    check("a new prompt clears it, and the report is sent", "refused" not in state() and "refused_what" not in state() and len(kicks(n + 2)) == n + 2)
    send("UserPromptSubmit", prompt="x")
    n = len(kicks(n + 3))
    os.environ["ZYPEROS_REPORTER"] = os.path.join(base, "none.py")
    send("UserPromptSubmit", prompt="x")
    send("PreToolUse", tool_name="AskUserQuestion", tool_input={"questions": [{"question": "Now?"}]})
    check("with no reporter installed it still waits; only the start and the end of a wait kick", state()["state"] == "waits" and n == 10 and len(kicks(10)) == 10)
    send("SessionEnd", reason="other")
    bad = sid
    sid = "../../x"
    send("SessionStart", source="startup")
    check("a bad session id writes nothing",
          sorted(n for n in os.listdir(os.path.join(base, "sessions")) if not n.startswith("."))
          == [bad + ".json"])
    print("all ok" if not fails else "%d failed" % len(fails))
    return 1 if fails else 0


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "--self-test":
        return self_test()
    try:
        raw = sys.stdin.read(MAX_STDIN)
        ev = json.loads(raw)
        if isinstance(ev, dict):
            run(ev)
    except Exception:  # a hook must never disturb its session
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
