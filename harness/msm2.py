#!/usr/bin/env python3
"""Control MSM2 running headless under its own gamescope in tmux session `msm2`.

  msm2.py start            launch (harness/run-msm2.sh) in tmux `msm2`
  msm2.py info             print our gamescope PID, Wayland socket and Xwayland display
  msm2.py shot FILE        screenshot of our gamescope
  msm2.py key KEY...       xdotool key presses (e.g. Return, Escape, Down)
  msm2.py hold KEY SECS    hold a key down for SECS seconds
  msm2.py stop             kill our gamescope by PID and wineserver -k the msm2 prefix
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


def start(extra=()):
    assert subprocess.run(["tmux", "has-session", "-t", SESSION], capture_output=True).returncode != 0, \
        "tmux session msm2 already exists"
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


def stop():
    gs = gamescope_pid()
    subprocess.run(["kill", str(gs)])
    for _ in range(30):
        if not Path(f"/proc/{gs}").exists():
            break
        time.sleep(0.5)
    env = dict(os.environ, WINEPREFIX=str(PREFIX / "pfx"))
    wineserver = Path.home() / ".local/share/Steam/compatibilitytools.d/GE-Proton11-3/files/bin/wineserver"
    subprocess.run([str(wineserver), "-k"], env=env)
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
    elif cmd == "stop":
        stop()
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
