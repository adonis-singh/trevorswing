#!/usr/bin/env python3
"""Control MSM2 running headless under its own gamescope in tmux session `msm2`.

  msm2.py boot [SAVE]      restore data/saves/SAVE (default canonical; midtown), launch, CONTINUE, wait for gameplay
  msm2.py start            launch (harness/run-msm2.sh) in tmux `msm2`
  msm2.py info             print our gamescope PID, Wayland socket and Xwayland display
  msm2.py shot FILE        screenshot of our gamescope
  msm2.py key KEY...       xdotool key presses (e.g. Return, Escape, Down)
  msm2.py hold KEY SECS    hold a key down for SECS seconds
  msm2.py press BTN...     tap pad buttons through the hook (A, B, BACK, UP, ...; 'wait:<s>' sleeps)
  msm2.py stop             kill our gamescope by PID and wineserver -k the msm2 prefix (keeps the lock)
  msm2.py lock OWNER       take data/locks/msm2 (removes it first if stale: owner file > 45 min old, no game)
  msm2.py unlock           release data/locks/msm2 (the game must be stopped)

start/boot require the lock: run `msm2.py lock <workstream>` first and set MSM2_OWNER=<workstream>.
"""
import os
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SESSION = "msm2"
RUNTIME = "/run/user/1000"
PREFIX = Path.home() / "Games/prefixes/msm2"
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
    pid = int(sh("tmux", "display", "-p", "-t", SESSION, "#{pane_pid}").strip())
    comm = Path(f"/proc/{pid}/comm").read_text().strip()
    assert comm.startswith("gamescope"), f"pane pid {pid} is {comm}, not gamescope"
    return pid


def session_exists():
    return subprocess.run(["tmux", "has-session", "-t", SESSION], capture_output=True).returncode == 0


def info():
    """Our gamescope's PID, Wayland socket name and Xwayland display, read from a child's environment."""
    gs = gamescope_pid()
    for c in descendants(gs):
        try:
            env = environ(c)
        except (FileNotFoundError, PermissionError):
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


LOCK = REPO / "data/locks/msm2"
STALE_S = 45 * 60


def game_running():
    return subprocess.run(["pgrep", "-f", "Spider-Man2.exe"], capture_output=True).returncode == 0


def lock_owner():
    """(owner, taken-at epoch) of the current lock holder."""
    owner, t = (LOCK / "owner").read_text().split("\n")[:2]
    return owner, float(t.split()[0])


def lock(owner):
    LOCK.parent.mkdir(parents=True, exist_ok=True)
    try:
        LOCK.mkdir()
    except FileExistsError:
        age = time.time() - (LOCK / "owner").stat().st_mtime
        if age < STALE_S or game_running():
            sys.exit(f"msm2 lock held by {lock_owner()[0]} for {age / 60:.0f} min")
        print(f"removing stale lock of {lock_owner()[0]} ({age / 60:.0f} min old, no game running)")
        unlock(force=True)
        LOCK.mkdir()
    now = time.time()
    (LOCK / "owner").write_text(f"{owner}\n{now:.0f} {time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(now))}\n")
    print(f"msm2 lock taken by {owner}")


def unlock(force=False):
    assert force or not session_exists(), "stop the game before unlocking"
    (LOCK / "owner").unlink()
    LOCK.rmdir()
    print("msm2 lock released")


def require_lock():
    me = os.environ.get("MSM2_OWNER")
    assert me, "set MSM2_OWNER=<workstream> after `msm2.py lock <workstream>`"
    assert LOCK.is_dir(), f"msm2 lock not held; run `msm2.py lock {me}` first"
    owner = lock_owner()[0]
    assert owner == me, f"msm2 lock is held by {owner}, not {me}"


def start(extra=()):
    require_lock()
    assert not session_exists(), "tmux session msm2 already exists"
    cmd = " ".join(["exec", str(REPO / "harness/run-msm2.sh"), *extra])
    sh("tmux", "new-session", "-d", "-s", SESSION, "-x", "200", "-y", "50", cmd)
    t = time.time()
    i = wait_info()
    print(f"started at {time.strftime('%H:%M:%S', time.localtime(t))}: {i}")
    return t


def shot(path, i=None):
    i = i or info()
    path = Path(path).resolve()
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.exists():
        path.unlink()
    env = dict(os.environ, XDG_RUNTIME_DIR=RUNTIME, GAMESCOPE_WAYLAND_DISPLAY=i["wayland"])
    subprocess.run(["gamescopectl", "screenshot", str(path)], env=env, check=True, capture_output=True)
    for _ in range(50):
        if path.exists() and path.stat().st_size > 0:
            time.sleep(0.2)
            return path
        time.sleep(0.1)
    raise RuntimeError(f"screenshot {path} not written")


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


def boot(save="canonical"):
    """Start from data/saves/<save>/ and get into gameplay. Prints timings."""
    require_lock()
    restore_save(save)
    if GAME_LOG.exists():
        GAME_LOG.unlink()
    t0 = start()
    wait_log("[Sound] Changing sound listening mode", 240)
    t_menu = time.time()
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
    shot(REPO / "data/screenshots/boot_gameplay.png")
    print(f"boot: menu {t_menu - t0:.1f}s, continue accepted {t_cont - t0:.1f}s, "
          f"gameplay (minimap visible) {t_play - t0:.1f}s after launch")


def in_gameplay():
    """Gameplay HUD check: the minimap (bottom right) is mostly strongly blue pixels; menus, the map and
    loading screens have almost none there (measured 0.55-0.62 in gameplay vs <= 0.03 otherwise)."""
    import numpy as np
    from PIL import Image
    im = np.asarray(Image.open(shot("/tmp/msm2_hud_check.png")).convert("RGB")).astype(int)
    h, w, _ = im.shape
    r = im[int(h * 0.815):int(h * 0.975), int(w * 0.84):int(w * 0.98)]
    return (r[..., 2] > r[..., 0] + 60).mean() > 0.3


def stop():
    gs = gamescope_pid()
    subprocess.run(["kill", str(gs)])
    for _ in range(30):
        if not Path(f"/proc/{gs}").exists():
            break
        time.sleep(0.5)
    subprocess.run([str(WINESERVER), "-k"], env=dict(os.environ, WINEPREFIX=str(PREFIX / "pfx")))
    subprocess.run(["tmux", "kill-session", "-t", SESSION], capture_output=True)
    print(f"stopped gamescope {gs}")


def main():
    cmd, args = sys.argv[1], sys.argv[2:]
    if cmd == "start":
        start(args)
    elif cmd == "info":
        print(info())
    elif cmd == "shot":
        print(shot(args[0]))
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
    elif cmd == "lock":
        lock(args[0])
    elif cmd == "unlock":
        unlock()
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
