#!/usr/bin/env python3
"""Control MSM2 running headless under its own gamescope in a tmux session named after the instance.

  msm2.py boot [SAVE]      restore data/saves/SAVE (default canonical; midtown), launch, CONTINUE, wait for gameplay
  msm2.py start            launch (harness/run-msm2.sh) in tmux `<instance>`; MSM2_ENV ('VAR=value ...', no spaces in
                           values) is added to the game's environment (start, boot, record)
  msm2.py info             print our gamescope PID, Wayland socket and Xwayland display
  msm2.py shot FILE        screenshot of our gamescope
  msm2.py fps [SECS]       game frames per second over SECS (default 20) from the hook's frame counter; only on
                           your own game (the control server serves one client at a time)
  msm2.py key KEY...       xdotool key presses (e.g. Return, Escape, Down)
  msm2.py hold KEY SECS    hold a key down for SECS seconds
  msm2.py press BTN...     tap pad buttons through the hook (A, B, BACK, UP, ...; 'wait:<s>' sleeps)
  msm2.py save NAME        manual save from the pause menu, stored as data/saves/NAME (bootable)
  msm2.py record SESSION CONFIG [--spec F]... [--stall P:MS,MS] [--video] [--from-load]
                           boot CONFIG's save (a harness/testset/*.json session), load specs, record
                           data/recordings/SESSION while its pad plays, stop, write session.json (with per-hook
                           call counts); --video also captures video.mp4 and its frame map (harness/video.py)
                           and the game's audio.wav (harness/game_audio.py); --from-load records from the main
                           menu on, so the save's load is in the recording
  msm2.py stop             kill the gamescope started under our lock (PID in data/locks/<instance>/gamescope)
                           and wineserver -k the instance's prefix (keeps the lock)
  msm2.py lock OWNER       take data/locks/<instance> (removes it first if stale: owner file > 45 min old, no game)
  msm2.py unlock           release data/locks/<instance> (the game must be stopped)

MSM2_INSTANCE picks the instance (default msm2): msm2 and msm2b run at the same time, each with its own tmux session,
lock and queue, Wine prefix ~/Games/prefixes/<instance> (saves, game log), hook control port and hook log; the game
files are shared. harness/run-msm2.sh has the same table.

start, boot, record, stop and unlock require the lock: run `msm2.py lock <workstream>` first and set
MSM2_OWNER=<workstream>. stop and unlock fail if another workstream holds the lock, so
`msm2.py lock X; ...; msm2.py stop; msm2.py unlock` cannot stop someone else's game.
"""
import os
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
INSTANCES = {"msm2": {"port": 27150, "hook_dir": "data/hook"}, "msm2b": {"port": 27151, "hook_dir": "data/hook/msm2b"}}
INSTANCE = os.environ.get("MSM2_INSTANCE", "msm2")
assert INSTANCE in INSTANCES, f"MSM2_INSTANCE={INSTANCE} is not one of {list(INSTANCES)}"
PORT = INSTANCES[INSTANCE]["port"]
SESSION = INSTANCE
# tmux also matches a bare -t name as a prefix (msm2 would match msm2b); "=" makes it exact
TARGET = f"={SESSION}"
RUNTIME = "/run/user/1000"
PREFIX = Path.home() / "Games/prefixes" / INSTANCE
GAME_DIR = Path.home() / "Games/MSM2"
DOCS = PREFIX / "pfx/drive_c/users/steamuser/Documents/Marvel's Spider-Man 2"
GAME_LOG = DOCS / "Marvel's Spider-Man 2.log"
WINESERVER = Path.home() / ".local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver"
BUTTONS = {"UP": 0x0001, "DOWN": 0x0002, "LEFT": 0x0004, "RIGHT": 0x0008, "START": 0x0010,
           "BACK": 0x0020, "LS": 0x0040, "RS": 0x0080, "LB": 0x0100, "RB": 0x0200,
           "A": 0x1000, "B": 0x2000, "X": 0x4000, "Y": 0x8000}


def sh(*args, check=True, **kw):
    return subprocess.run(args, check=check, text=True, capture_output=True, **kw).stdout


def children(pid):
    out = sh("ps", "-o", "pid=", "--ppid", str(pid), check=False)
    return [int(p) for p in out.split()]


def descendants(pid):
    todo, seen = [pid], []
    while todo:
        p = todo.pop()
        for c in children(p):
            seen.append(c)
            todo.append(c)
    return seen


def environ(pid):
    raw = Path(f"/proc/{pid}/environ").read_bytes()
    return dict(kv.split("=", 1) for kv in raw.decode(errors="replace").split("\0") if "=" in kv)


def gamescope_pid():
    pid = int(sh("tmux", "display", "-p", "-t", f"{TARGET}:", "#{pane_pid}").strip())
    comm = Path(f"/proc/{pid}/comm").read_text().strip()
    assert comm.startswith("gamescope"), f"pane pid {pid} is {comm}, not gamescope"
    return pid


def session_exists():
    return subprocess.run(["tmux", "has-session", "-t", TARGET], capture_output=True).returncode == 0


def info():
    """Our gamescope's PID, Wayland socket name and Xwayland display, read from a child's environment."""
    gs = gamescope_pid()
    for c in descendants(gs):
        try:
            env = environ(c)
        except (FileNotFoundError, PermissionError, ProcessLookupError):
            continue
        if "GAMESCOPE_WAYLAND_DISPLAY" in env and "DISPLAY" in env:
            return {"pid": gs, "wayland": env["GAMESCOPE_WAYLAND_DISPLAY"], "display": env["DISPLAY"]}
    raise RuntimeError(f"no child of gamescope {gs} has GAMESCOPE_WAYLAND_DISPLAY yet")


def wait_info(timeout=60):
    t0 = time.time()
    while True:
        try:
            return info()
        except (RuntimeError, AssertionError, FileNotFoundError):
            if time.time() - t0 > timeout:
                raise
            time.sleep(1)


LOCK = REPO / "data/locks" / INSTANCE
STALE_S = 45 * 60


def game_running():
    """True if this instance's gamescope runs Spider-Man2.exe."""
    if not session_exists():
        return False
    for p in descendants(gamescope_pid()):
        try:
            if b"Spider-Man2.exe" in Path(f"/proc/{p}/cmdline").read_bytes():
                return True
        except (FileNotFoundError, ProcessLookupError):
            continue
    return False


def lock_owner():
    """(owner, taken-at epoch) of the current lock holder."""
    owner, t = (LOCK / "owner").read_text().split("\n")[:2]
    return owner, float(t.split()[0])


QUEUE = REPO / f"data/locks/{INSTANCE}.queue"
QUEUE_STALE_S = 180
TESTSET_RUN = REPO / "data/recordings/testset.run"  # record_testset's run lock: file "run" = "<pid> <instance>"


def testset_run_instance():
    """Instance a live record_testset run records on, else None. While it runs, the other instance takes no
    new session (lead 10-01 23:28: two games at once cost the recording its frame rate)."""
    try:
        pid, instance = (TESTSET_RUN / "run").read_text().split()
    except FileNotFoundError:
        return None
    return instance if Path(f"/proc/{pid}").exists() else None


QUIET = REPO / "data/locks/quiet"  # quiet window for a measured take (tools/heavy.sh); first line: its owner


def quiet_owner():
    """Owner named in data/locks/quiet, '' if it names none, None if there is no quiet window."""
    try:
        return QUIET.read_text().split("\n")[0].strip()
    except FileNotFoundError:
        return None


def second_in_line():
    """Ticket time that sorts right after the current head of the queue (now if the queue is empty)."""
    times = [float(t.read_text()) for t in QUEUE.iterdir() if not t.name.startswith(".")
             and time.time() - t.stat().st_mtime <= QUEUE_STALE_S]
    return min(times) + 1e-3 if times else time.time()


def queue_ahead(owner, second=False):
    """FIFO among waiters: refresh owner's ticket (QUEUE/<owner>: first-attempt time; its mtime
    is the heartbeat), drop tickets not refreshed for QUEUE_STALE_S, return the owners queued before us.
    second: join right behind the current head instead of at the end (test set runs, so each of their
    sessions waits for at most one other session)."""
    QUEUE.mkdir(parents=True, exist_ok=True)
    me = QUEUE / owner
    now = time.time()
    first = float(me.read_text()) if me.exists() else second_in_line() if second else now
    tmp = QUEUE / f".{owner}.{os.getpid()}"
    tmp.write_text(f"{first}\n")
    os.replace(tmp, me)
    ahead = []
    for t in QUEUE.iterdir():
        if t.name.startswith("."):
            continue
        if now - t.stat().st_mtime > QUEUE_STALE_S:
            t.unlink(missing_ok=True)
        elif (float(t.read_text()), t.name) < (first, owner):
            ahead.append(t.name)
    return ahead


def try_lock(owner, second=False):
    """Take the lock; False (with a message) if another owner holds a fresh one or waited longer, or holds
    data/locks/quiet (FIFO:
    every attempt keeps the owner's place in data/locks/<instance>.queue; retry at least every 3 minutes).
    second: see queue_ahead."""
    LOCK.parent.mkdir(parents=True, exist_ok=True)
    ahead = queue_ahead(owner, second)
    if ahead:
        print(f"{INSTANCE} lock: waiting behind {ahead}")
        return False
    run = testset_run_instance()
    if run not in (None, INSTANCE):
        print(f"{INSTANCE} lock: waiting, the test set records on {run}")
        return False
    quiet = quiet_owner()
    if quiet not in (None, owner):
        print(f"{INSTANCE} lock: waiting, data/locks/quiet is held by {quiet or 'an unnamed owner'}")
        return False
    try:
        LOCK.mkdir()
    except FileExistsError:
        if not (LOCK / "owner").exists():  # another owner between mkdir and writing its owner file
            print(f"{INSTANCE} lock is being taken")
            return False
        age = time.time() - (LOCK / "owner").stat().st_mtime
        if age < STALE_S or game_running():
            print(f"{INSTANCE} lock held by {lock_owner()[0]} for {age / 60:.0f} min")
            return False
        print(f"removing stale lock of {lock_owner()[0]} ({age / 60:.0f} min old, no game running)")
        unlock(force=True)
        LOCK.mkdir()
    now = time.time()
    (LOCK / "owner").write_text(f"{owner}\n{now:.0f} {time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(now))}\n")
    (QUEUE / owner).unlink()
    print(f"{INSTANCE} lock taken by {owner}")
    return True


def lock(owner):
    if not try_lock(owner):
        sys.exit(1)


def unlock(force=False):
    """Release the lock; only its owner (MSM2_OWNER) can, after stopping the game it started."""
    if not force:
        require_lock()
        assert not (LOCK / "gamescope").exists(), "stop the game before unlocking"
    for f in LOCK.iterdir():
        f.unlink()
    LOCK.rmdir()
    print(f"{INSTANCE} lock released")


def require_lock():
    me = os.environ.get("MSM2_OWNER")
    assert me, "set MSM2_OWNER=<workstream> after `msm2.py lock <workstream>`"
    assert LOCK.is_dir(), f"{INSTANCE} lock not held; run `msm2.py lock {me}` first"
    owner = lock_owner()[0]
    assert owner == me, f"{INSTANCE} lock is held by {owner}, not {me}"


def start(extra=()):
    require_lock()
    assert not session_exists(), f"tmux session {SESSION} already exists"
    game_env = os.environ.get("MSM2_ENV", "").split()
    cmd = " ".join(["exec", "env", f"MSM2_INSTANCE={INSTANCE}", *game_env, str(REPO / "harness/run-msm2.sh"), *extra])
    sh("tmux", "new-session", "-d", "-s", SESSION, "-x", "200", "-y", "50", cmd)
    t = time.time()
    # The pane process execs into gamescope, so its PID is our gamescope's PID from the start.
    (LOCK / "gamescope").write_text(sh("tmux", "display", "-p", "-t", f"{TARGET}:", "#{pane_pid}"))
    i = wait_info()
    print(f"started at {time.strftime('%H:%M:%S', time.localtime(t))}: {i}")
    return t


def shot(path, i=None):
    from PIL import Image
    i = i or info()
    path = Path(path).resolve()
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.exists():
        path.unlink()
    env = dict(os.environ, XDG_RUNTIME_DIR=RUNTIME, GAMESCOPE_WAYLAND_DISPLAY=i["wayland"])
    subprocess.run(["gamescopectl", "screenshot", str(path)], env=env, check=True, capture_output=True)
    deadline = time.monotonic() + 120  # gamescope takes over 5 s under a loaded machine and writes the PNG as it goes
    while time.monotonic() < deadline:
        if path.exists() and path.stat().st_size > 0:
            try:
                Image.open(path).load()  # a half-written PNG does not decode
                return path
            except (OSError, SyntaxError):  # "image file is truncated" (swing_dive 1005) or "broken PNG file"
                pass
        time.sleep(0.1)
    raise RuntimeError(f"screenshot {path} not written or not a complete PNG")


def xdo(*args, i=None):
    i = i or info()
    subprocess.run(["xdotool", *args], env=dict(os.environ, DISPLAY=i["display"]), check=True)


def key(*keys, delay_ms=120):
    i = info()
    for k in keys:
        xdo("keydown", k, i=i)
        time.sleep(delay_ms / 1000)
        xdo("keyup", k, i=i)
        time.sleep(0.25)


def hold(k, secs):
    i = info()
    xdo("keydown", k, i=i)
    time.sleep(secs)
    xdo("keyup", k, i=i)


def press(*buttons, hold_frames=6, gap_frames=12):
    """Tap pad buttons through the hook's live state (frame-counted, so independent of wall-clock)."""
    sys.path.insert(0, str(REPO / "harness"))
    from ctl import Ctl
    c = Ctl()
    for b in buttons:
        if b.startswith("wait:"):
            time.sleep(float(b[5:]))
            continue
        mask = 0
        for part in b.split("+"):
            mask |= BUTTONS[part]
        c.cmd(f"live {mask:#x} 0 0 0 0 0 0")
        c.cmd(f"wait_frames {hold_frames}")
        c.cmd("live 0 0 0 0 0 0 0")
        c.cmd(f"wait_frames {gap_frames}")


def log_lines():
    return GAME_LOG.read_text(errors="replace").splitlines() if GAME_LOG.exists() else []


def wait_log(pattern, timeout, after=0):
    """Wait until a game-log line (index >= after) contains pattern; return its index."""
    t0 = time.time()
    while time.time() - t0 < timeout:
        lines = log_lines()
        for n in range(after, len(lines)):
            if pattern in lines[n]:
                return n
        time.sleep(0.5)
    raise TimeoutError(f"'{pattern}' not in game log after {timeout}s")


SAVE_DIR = DOCS / "76561200107749375"
SAVES = REPO / "data/saves"


def restore_save(name):
    """Replace the game's saves with data/saves/<name>/ (slot1-autosave.save + prefs-autosave.save).
    canonical: 100% save, Miles on a Williamsburg rooftop. midtown: same save, Miles on a Midtown rooftop."""
    SAVE_DIR.mkdir(parents=True, exist_ok=True)
    for f in SAVE_DIR.iterdir():
        f.unlink()
    for f in ("slot1-autosave.save", "prefs-autosave.save"):
        (SAVE_DIR / f).write_bytes((SAVES / name / f).read_bytes())


def boot(save="canonical", at_menu=None):
    """Start from data/saves/<save>/ and get into gameplay. Prints timings. at_menu() runs once the main menu is
    up, before CONTINUE loads the save."""
    require_lock()
    restore_save(save)
    if GAME_LOG.exists():
        GAME_LOG.unlink()
    t0 = start()
    wait_log("[Sound] Changing sound listening mode", 240)
    t_menu = time.time()
    if at_menu:
        at_menu()
    # The menu ignores input for a few seconds after it appears; pressing CONTINUE logs the slot load again.
    loads = lambda: sum("[Save] Loading Slot 1:" in l for l in log_lines())
    n0 = loads()
    while loads() == n0:
        if time.time() - t_menu > 90:
            raise TimeoutError("CONTINUE never accepted")
        press("A")
        time.sleep(2.0)
    t_cont = time.time()
    while not in_gameplay():
        if time.time() - t_cont > 120:
            raise TimeoutError("no gameplay HUD after CONTINUE")
        time.sleep(0.5)
    t_play = time.time()
    shot(REPO / f"data/screenshots/boot_gameplay_{INSTANCE}.png")
    print(f"boot: menu {t_menu - t0:.1f}s, continue accepted {t_cont - t0:.1f}s, "
          f"gameplay (minimap visible) {t_play - t0:.1f}s after launch")
    return t_play - t0


def in_gameplay():
    """Gameplay HUD check: the minimap (bottom right) is mostly strongly blue pixels; menus, the map and
    loading screens have almost none there (measured 0.55-0.62 in gameplay vs <= 0.03 otherwise)."""
    import numpy as np
    from PIL import Image
    im = np.asarray(Image.open(shot(f"/tmp/{INSTANCE}_hud_check.png")).convert("RGB")).astype(int)
    h, w, _ = im.shape
    r = im[int(h * 0.815):int(h * 0.975), int(w * 0.84):int(w * 0.98)]
    return (r[..., 2] > r[..., 0] + 60).mean() > 0.3


def merge_specs(paths):
    """Union of hook spec files as one spec text. Hooks with the same name are merged: they must have the
    same RVA, frame flag and max_calls_per_frame; dump lines are combined, exact duplicates dropped, and
    two different dumps with the same phase and label are an error. `callers` ranges are combined; if any
    file hooks the function without `callers`, the merged hook records all calls. `within` keeps nested dumps
    inside selected parent calls on the same thread; the parent must have post dumps. Hooks with different
    names may share an RVA (the DLL chains them). Global directives must agree. At most one `watch`."""
    glob, hooks = {}, {}
    for p in paths:
        cur = None
        occ = []  # (hook, callers of this file's occurrence)
        for n, raw in enumerate(Path(p).read_text().splitlines(), 1):
            line = raw.split("#", 1)[0].split()
            if not line:
                continue
            w, where = line[0], f"{p}:{n}"
            if w in ("frame_source", "frame_dt"):
                v = " ".join(line)
                assert glob.setdefault(w, v) == v, f"{where}: {v!r} conflicts with {glob[w]!r}"
            elif w == "hook":
                name, rva, flag = line[1], int(line[2], 16), line[3:] == ["frame"]
                assert len(line) == 3 or flag, f"{where}: bad hook line"
                cur = hooks.setdefault(name, {"name": name, "rva": rva, "frame": flag, "max": None, "watch": None, "within": None, "keep": {}, "when": None, "copies": [], "dumps": {},
                                              "callers": set(), "all_callers": False, "where": where})
                assert (cur["rva"], cur["frame"]) == (rva, flag), \
                    f"{where}: hook {name} {rva:x} conflicts with hook {name} {cur['rva']:x} at {cur['where']}"
                occ.append([cur, set()])
            elif w == "callers":
                occ[-1][1].update(tuple(int(x, 16) for x in r.split("-")) for r in line[1:])
            elif w == "max_calls_per_frame":
                v = int(line[1])
                assert cur["max"] in (None, v), f"{where}: max_calls_per_frame {v} vs {cur['max']}"
                cur["max"] = v
            elif w == "watch":
                v = " ".join(line[1:])
                assert cur["watch"] in (None, v), f"{where}: watch {v!r} vs {cur['watch']!r}"
                cur["watch"] = v
            elif w == "keep":
                assert cur is not None and len(line) == 4, f"{where}: expected keep <owner> <expr> <budget>"
                assert 0 < int(line[3]) <= 65535, f"{where}: invalid owner budget"
                text = " ".join(line)
                assert cur["keep"].setdefault(line[1], text) == text, f"{where}: conflicting keep producer"
            elif w == "when":
                assert cur is not None and len(line) == 4 and line[2] == "in", f"{where}: expected when <expr> in <owner>"
                text = " ".join(line)
                assert cur["when"] in (None, text), f"{where}: conflicting owner filter"
                cur["when"] = text
            elif w == "within":
                assert cur is not None and len(line) == 2, f"{where}: expected within <parent> after a hook"
                assert cur["within"] in (None, line[1]), f"{where}: conflicting within parents"
                cur["within"] = line[1]
            elif w == "copy":
                assert cur is not None and len(line) == 4, f"{where}: expected copy <dst expr> <src expr> <size>"
                text = " ".join(line)
                if text not in cur["copies"]:
                    cur["copies"].append(text)
            elif w in ("pre", "post", "dt"):
                if len(line) == 4 and line[2].startswith("reg:"):
                    # hooks.cpp parse_reg_list stores 8 bytes per GPR, 16 per XMM register.
                    from recording import GPR_NAMES
                    registers = line[2][4:].split(",")
                    sizes = {r: 8 for r in GPR_NAMES} | {f"xmm{i}": 16 for i in range(16)}
                    unknown = set(registers) - sizes.keys()
                    assert not unknown, f"{where}: unknown registers {sorted(unknown)}"
                    total = sum(sizes[r] for r in registers)
                    assert total == int(line[3], 0), f"{where}: register list is {total} bytes, size says {line[3]}"
                key = (w, "regs" if line[1:] == ["regs"] else line[1] if w != "dt" else "dt")
                text = " ".join(line)
                assert cur["dumps"].setdefault(key, text) == text, \
                    f"{where}: {text!r} conflicts with {cur['dumps'][key]!r}"
            else:
                raise AssertionError(f"{where}: unknown directive {w}")
        for h, callers in occ:
            h["all_callers"] |= not callers
            h["callers"] |= callers
    owners = {}
    for h in hooks.values():
        for name, keep in h["keep"].items():
            budget = int(keep.split()[-1])
            assert owners.setdefault(name, budget) == budget, f"{h['where']}: conflicting owner budget"
    for h in hooks.values():
        if h["when"]:
            assert h["when"].split()[-1] in owners, f"{h['where']}: unknown owner producer"
    watched = [h["name"] for h in hooks.values() if h["watch"]]
    assert len(watched) <= 1, f"more than one watch (DR0 only): {watched}"
    for h in hooks.values():
        visited, cur = set(), h
        while cur["within"]:
            parent = hooks.get(cur["within"])
            assert parent is not None, f"{cur['where']}: unknown within parent {cur['within']}"
            assert any(k[0] == "post" for k in parent["dumps"]), f"{cur['where']}: within parent needs post dumps"
            assert parent["rva"] != cur["rva"], f"{cur['where']}: within parent must have a different RVA"
            assert cur["name"] not in visited, f"{h['where']}: cyclic within parents"
            visited.add(cur["name"])
            cur = parent
    out = [glob[k] for k in ("frame_source", "frame_dt") if k in glob]
    for h in hooks.values():
        out.append(f"hook {h['name']} {h['rva']:x}" + (" frame" if h["frame"] else ""))
        if h["max"]:
            out.append(f"  max_calls_per_frame {h['max']}")
        if h["watch"]:
            out.append(f"  watch {h['watch']}")
        out += [f"  {v}" for v in h["keep"].values()]
        if h["when"]:
            out.append(f"  {h['when']}")
        if h["within"]:
            out.append(f"  within {h['within']}")
        if not h["all_callers"]:
            out.append("  callers " + " ".join(f"{lo:x}-{hi:x}" for lo, hi in sorted(h["callers"])))
        out += [f"  {c}" for c in h["copies"]]
        out += [f"  {d}" for d in h["dumps"].values()]
    return "\n".join(out) + "\n"


def save_game(name):
    """Pause menu -> MANUAL SAVE -> NEW SAVE, then store it as data/saves/<name>/ (bootable with `boot`)."""
    out = SAVES / name
    assert not out.exists(), f"{out} exists"
    before = set(SAVE_DIR.glob("slot1-manual-*.save"))
    press("START", "wait:2", "DOWN", "DOWN", "A", "wait:2", "A")
    t0 = time.time()
    while not (new := set(SAVE_DIR.glob("slot1-manual-*.save")) - before):
        assert time.time() - t0 < 20, "manual save not written"
        time.sleep(0.5)
    time.sleep(1)
    out.mkdir(parents=True)
    (out / "slot1-autosave.save").write_bytes(new.pop().read_bytes())
    (out / "prefs-autosave.save").write_bytes((SAVE_DIR / "prefs-autosave.save").read_bytes())
    press("B", "wait:1", "B")
    print(f"saved {out}")


RECORDINGS = REPO / "data/recordings"
SBS_CONFIGS = REPO / "gta/harness/sbs"


def sbs_references():
    """{recording dir (resolved): sbs config name} for every side-by-side config's MSM2 reference ("msm2")."""
    import json
    return {(REPO / json.loads(p.read_text())["msm2"]).resolve(): p.name for p in SBS_CONFIGS.glob("*.json")}


FROZEN_S = 60  # a recording whose frame counter stands still this long fails (swing_dive 10-02: render livelock)


HOOK_LOG = REPO / INSTANCES[INSTANCE]["hook_dir"] / "hook.log"


def hook_fatal():
    """FATAL lines of the hook DLL's log (the DLL exits the game after logging one)."""
    return [l for l in HOOK_LOG.read_text(errors="replace").splitlines() if "FATAL" in l]


class HookFatal(RuntimeError):
    """The game exited because the hook DLL hit a FATAL error (e.g. a hook that cannot be installed)."""


def watch_summary(c):
    """The hook's `watch` report as {"addr", "sites": [{rva, count, frames, value, callers}], "changes"}, None
    without a watch. The rva is the instruction after the write; value changes are in the hook log."""
    r = c.cmd("watch").split()
    if r[1:] == ["none"]:
        return None
    kv = dict(x.split("=", 1) for x in r[1:])
    sites = []
    for s in filter(None, kv["sites"].split(",")):
        rva, count, frames, value, callers = s.split(":")
        sites.append({"rva": rva, "count": int(count), "frames": frames, "value": value,
                      "callers": callers.split("<")})
    return {"addr": kv["addr"], "sites": sites, "changes": int(kv["changes"])}


def hook_calls(c):
    """{hook name: calls since install} from the hook's `calls` command."""
    return {k: int(v) for k, v in (kv.split("=") for kv in c.cmd("calls").split()[1:])}


def timed_script(pad, pad_ms):
    """The hook's pad script: each line of PAD (<frames> <buttons> ...) held for its pad_ms entry, in ms of game
    time (harness/pad_ms.py writes pad_ms into the session json)."""
    lines = [l for l in (l.split("#", 1)[0].split() for l in Path(pad).read_text().splitlines()) if l]
    if len(lines) != len(pad_ms):
        raise ValueError(f"{pad} has {len(lines)} lines, pad_ms {len(pad_ms)}: run harness/pad_ms.py on the session")
    return "ms\n" + "".join(f"{ms} {' '.join(l[1:])}\n" for l, ms in zip(lines, pad_ms))


def repo_relative(path):
    """Metadata paths are repo-relative, including shared data addressed outside this worktree's symlink."""
    p = Path(path).absolute()
    if p.is_relative_to(REPO):
        return str(p.relative_to(REPO))
    shared = (REPO / "data").resolve()
    resolved = p.resolve()
    if resolved.is_relative_to(shared):
        return str(Path("data") / resolved.relative_to(shared))
    raise ValueError(f"{p} is outside the worktree and its shared data")


def record(session, save, pad, pad_ms, specs=(), stall=None, hero=None, video=False, shot_every=3.0,
           from_load=False):
    """Boot from a save, load specs, record while a pad script plays by game time (timed_script), stop the game,
    write session.json.
    stall: "<period>:<ms>,<ms>,..." frame hitches during the recording (see ctl `stall`).
    video: capture the screen to video.mp4 with a frame map (harness/video.py) and the game's audio stream to
    audio.wav (harness/game_audio.py).
    from_load: install the specs and start recording at the main menu, so the save's load (e.g. the suit's cloth
    setup) is in the recording; frames before the pad script then precede script_start_frame.
    Fails with the hook log's FATAL line if the game exits (e.g. a hook that cannot be installed). On any
    failure, SIGTERM or SIGHUP the game is stopped (the lock stays held), so an abandoned lock goes stale."""
    import signal
    for sig in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(sig, lambda n, _: sys.exit(128 + n))
    try:
        return _record(session, save, pad, pad_ms, specs, stall, hero, video, shot_every, from_load)
    except BaseException as e:
        if game_started():
            stop()
        fatal = hook_fatal()
        if fatal and isinstance(e, Exception):
            raise HookFatal(f"recording {session} failed, hook log: {fatal}") from e
        raise


def _record(session, save, pad, pad_ms, specs, stall, hero, video, shot_every, from_load):
    import signal
    sys.path.insert(0, str(REPO / "harness"))
    import game_audio
    import video as V
    from ctl import Ctl, winpath
    require_lock()
    # Reject metadata paths before boot, rather than after an otherwise complete take.
    repo_relative(pad)
    for path in specs:
        repo_relative(path)
    out = RECORDINGS / session
    assert not out.exists(), f"{out} exists"
    (out / "shots").mkdir(parents=True)
    spec = out / "spec.spec"
    spec.write_text(merge_specs(specs))
    (out / "script.pad").write_text(timed_script(pad, pad_ms))
    n_hooks = sum(l.startswith("hook ") for l in spec.read_text().splitlines())

    def arm():
        # the control server takes one client at a time: boot's presses need this connection closed
        c = Ctl()
        installed = int(c.cmd(f"load {winpath(spec)}").split()[1])
        assert installed == n_hooks, f"{installed} of {n_hooks} hooks installed"
        if from_load:
            c.cmd("rec_start " + session.replace("/", "\\"))
        c.s.close()

    boot_s = boot(save, at_menu=arm if from_load else None)
    if not from_load:
        arm()
    c = Ctl()
    cap = aud = None
    if video:
        cap = subprocess.Popen([sys.executable, str(REPO / "harness/capture.py"), str(gamescope_pid()),
                                str(out / "video.mkv"), str(out / "video_frames.csv")],
                               stdout=subprocess.PIPE, text=True)
        assert cap.stdout.readline().strip() == "capturing", "video capture did not start"
        syncs = [V.clock_sync(c)]
        aud = game_audio.Recorder(out / "audio.wav", PREFIX).start()
    try:
        return _record_run(c, out, session, save, pad, pad_ms, specs, stall, hero, cap, aud, from_load,
                           syncs if cap else None, shot_every, boot_s)
    finally:
        if cap and cap.poll() is None:
            cap.send_signal(signal.SIGINT)
            cap.wait(60)
        if aud and aud.proc.poll() is None:
            aud.proc.terminate()
            aud.proc.wait(10)


def _record_run(c, out, session, save, pad, pad_ms, specs, stall, hero, cap, aud, from_load, syncs, shot_every,
                boot_s):
    import json
    import signal
    import recording
    import video as V
    from ctl import winpath
    from PIL import Image
    if stall:
        period, ms = stall.split(":")
        c.cmd(f"stall {period} {ms}")
    calls0 = hook_calls(c)
    if from_load:
        calls0 = dict.fromkeys(calls0, 0)
    else:
        c.cmd("rec_start " + session.replace("/", "\\"))
    start_frame = int(c.cmd(f"script {winpath(out / 'script.pad')}").split()[2])
    k = 0
    last, since = -1, time.monotonic()
    while (state := c.cmd("script_state").split())[0] == "running":
        f = int(state[1])
        if f != last:
            last, since = f, time.monotonic()
        elif time.monotonic() - since > FROZEN_S:
            raise RuntimeError(f"game frozen at script frame {f - start_frame} for {FROZEN_S} s")
        own_gamescope()
        png = shot(REPO / "data/scratch/msm2-harness" / f"{INSTANCE}-rec-{os.getpid()}.png")
        Image.open(png).convert("RGB").resize((960, 540)).save(out / f"shots/{k:03d}_f{int(c.cmd('frame')) - start_frame}.jpg", quality=85)
        k += 1
        time.sleep(shot_every)
    if stall:
        c.cmd("stall 0")
    frames = int(c.cmd("rec_stop").split()[1])
    calls1 = hook_calls(c)
    watch = watch_summary(c)
    if cap:
        syncs.append(V.clock_sync(c))
        cap.send_signal(signal.SIGINT)
        cap_out = cap.communicate(timeout=60)[0]
        assert cap.returncode == 0, f"video capture failed: {cap_out}"
        aud.stop()
    stop()
    with open(out / "rec.bin", "rb") as f:
        head = f.read(32)
    assert head[:8] == b"TSREC001"
    scan = recording.scan(out)
    hooks = {name: {"calls": calls1[name] - calls0[name], **h} for name, h in scan["hooks"].items()}
    uncalled = [name for name, h in hooks.items() if h["calls"] == 0]
    commit = sh("git", "-C", str(REPO), "rev-parse", "HEAD").strip()
    dirty = bool(sh("git", "-C", str(REPO), "status", "--porcelain", "--", "harness").strip())
    meta = {
        "session": session, "save": save, "hero": hero, "pad": repo_relative(pad),
        "pad_ms": pad_ms, "script_start_frame": start_frame, "from_load": from_load,
        "specs": [repo_relative(s) for s in specs], "stall": stall,
        "git_commit": commit, "harness_dirty": dirty,
        "image_base": f"{int.from_bytes(head[8:16], 'little'):#x}", "frames": frames,
        "boot_s": round(boot_s, 1), "recorded_at": time.strftime("%Y-%m-%d %H:%M:%S"),
        "rec_bytes": (out / "rec.bin").stat().st_size,
        "uncalled_hooks": uncalled, "hooks": hooks,
    }
    if watch:
        meta["watch"] = watch
    if cap:
        def packets(f):
            return int(sh("ffprobe", "-v", "error", "-count_packets", "-select_streams", "v", "-show_entries",
                          "stream=nb_read_packets", "-of", "csv=p=0", str(f)))
        mkv_packets = packets(out / "video.mkv")
        subprocess.run(["ffmpeg", "-v", "error", "-i", str(out / "video.mkv"), "-c", "copy", str(out / "video.mp4")],
                       check=True)
        nv = len(V.video_frames(out))
        mp4_packets = packets(out / "video.mp4")
        assert mp4_packets == nv, f"video.mp4 has {mp4_packets} frames (video.mkv {mkv_packets}), {nv} timestamps"
        (out / "video.mkv").unlink()
        span = (V.video_frames(out)[-1][1] - V.video_frames(out)[0][1]) / 1e9
        meta["video"] = {"clock_sync": syncs, "frames": nv, "fps": round((nv - 1) / span, 2),
                         "bytes": (out / "video.mp4").stat().st_size}
    (out / "session.json").write_text(json.dumps(meta, indent=2) + "\n")
    if cap and V.LATENCY_MS is not None:
        V.write_map(out, V.LATENCY_MS)
        # record_testset adds fields and writes this returned object; retain the map's calibration/provenance.
        meta = json.loads((out / "session.json").read_text())
    if uncalled:
        print(f"WARNING: {len(uncalled)} hooks never called during {session}: {' '.join(uncalled)}")
    print(f"recorded {out}: {frames} frames, {meta['rec_bytes'] / 1e6:.1f} MB, calls "
          + " ".join(f"{k}={h['calls']}" for k, h in hooks.items()))
    return meta


def own_gamescope():
    """PID of the gamescope started under the current lock (asserts it is still the one running in tmux)."""
    require_lock()
    own = int((LOCK / "gamescope").read_text())
    gs = gamescope_pid()
    assert gs == own, f"tmux session {SESSION} runs gamescope {gs}, not ours ({own})"
    return own


def stop():
    """Stop the game started under the lock held by MSM2_OWNER; never anyone else's. If our gamescope already
    exited (the game crashed or the hook DLL exited it), only the prefix's wineserver is cleaned up."""
    require_lock()
    gs = int((LOCK / "gamescope").read_text())
    if session_exists():
        gs = own_gamescope()
        subprocess.run(["kill", str(gs)])
        for _ in range(30):
            if not Path(f"/proc/{gs}").exists():
                break
            time.sleep(0.5)
    subprocess.run([str(WINESERVER), "-k"], env=dict(os.environ, WINEPREFIX=str(PREFIX / "pfx")))
    subprocess.run(["tmux", "kill-session", "-t", TARGET], capture_output=True)
    (LOCK / "gamescope").unlink()
    print(f"stopped gamescope {gs}")


def fps(secs=20.0):
    sys.path.insert(0, str(REPO / "harness"))
    from ctl import Ctl
    c = Ctl()
    f0, t0 = int(c.cmd("frame")), time.monotonic()
    time.sleep(secs)
    f1, t1 = int(c.cmd("frame")), time.monotonic()
    return (f1 - f0) / (t1 - t0)


def game_started():
    """True if the current lock holder has started a game that is not stopped yet."""
    return (LOCK / "gamescope").exists()


def main():
    cmd, args = sys.argv[1], sys.argv[2:]
    if cmd == "start":
        start(args)
    elif cmd == "info":
        print(info())
    elif cmd == "shot":
        print(shot(args[0]))
    elif cmd == "fps":
        print(f"{INSTANCE}: {fps(*map(float, args)):.2f} game frames/s")
    elif cmd == "key":
        key(*args)
    elif cmd == "hold":
        hold(args[0], float(args[1]))
    elif cmd == "press":
        press(*args)
    elif cmd == "boot":
        boot(*args)
    elif cmd == "stop":
        stop()
    elif cmd == "save":
        save_game(args[0])
    elif cmd == "record":
        import argparse
        import json
        ap = argparse.ArgumentParser(prog="msm2.py record")
        ap.add_argument("session")
        ap.add_argument("config")
        ap.add_argument("--spec", action="append", default=[])
        ap.add_argument("--stall")
        ap.add_argument("--video", action="store_true")
        ap.add_argument("--from-load", action="store_true")
        a = ap.parse_args(args)
        cfg = json.loads(Path(a.config).read_text())
        record(a.session, cfg["save"], REPO / cfg["pad"], cfg["pad_ms"], a.spec, a.stall, cfg["hero"], a.video,
               from_load=a.from_load)
    elif cmd == "lock":
        lock(args[0])
    elif cmd == "unlock":
        unlock()
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
