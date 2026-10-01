#!/usr/bin/env python3
"""GTA V game lock (data/locks/gta5), shared by every workstream that runs GTA (gta, anim, gta-re).

  gtalock.py lock OWNER    take the lock (removes it first if stale: owner file > 45 min old, no game running)
  gtalock.py want OWNER    priority claim (renders, AGENTS.md 'Working faster'): until OWNER takes the lock,
                           nobody else can; the claim lapses 30 min after the last `want`
  gtalock.py unlock        release it (the game must be stopped)
  gtalock.py status        print the holder, or "free"
  gtalock.py require       exit 1 unless GTA_OWNER holds the lock (used by gta.sh start and boot.py)

Starting GTA (gta.sh start, boot.py, session.py) requires `gtalock.py lock <workstream>` first and
GTA_OWNER=<workstream> in the environment.
"""
import os
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LOCK = ROOT / "data" / "locks" / "gta5"
WANT = ROOT / "data" / "locks" / "gta5.want"
STALE_S = 45 * 60
WANT_S = 30 * 60


GTA_PREFIX = f"WINEPREFIX={Path.home() / 'Games' / 'prefixes' / 'gta5'}".encode()


def game_running() -> bool:
    """Any process of this user running in the GTA Wine prefix (umu, Proton, wineserver, the game itself; under
    Wine the game's process name is `-nobattleye`, so names and command lines are no use)."""
    for env in Path("/proc").glob("[0-9]*/environ"):
        try:
            if any(v.startswith(GTA_PREFIX) for v in env.read_bytes().split(b"\0")):
                return True
        except (PermissionError, FileNotFoundError, ProcessLookupError):
            continue
    return False


def holder() -> tuple[str, float]:
    """(owner, age in seconds of the owner file)."""
    owner = (LOCK / "owner").read_text().split("\n")[0]
    return owner, time.time() - (LOCK / "owner").stat().st_mtime


def wanted_by() -> str | None:
    """Owner of a live priority claim, or None."""
    try:
        if time.time() - WANT.stat().st_mtime < WANT_S:
            return WANT.read_text().strip()
    except FileNotFoundError:
        pass
    return None


def want(owner: str) -> None:
    WANT.parent.mkdir(parents=True, exist_ok=True)
    WANT.write_text(owner + "\n")
    print(f"gta5 priority claim by {owner}")


def try_lock(owner: str) -> bool:
    LOCK.parent.mkdir(parents=True, exist_ok=True)
    first = wanted_by()
    if first is not None and first != owner:
        print(f"gta5 lock reserved for {first} (priority claim)")
        return False
    try:
        LOCK.mkdir()
    except FileExistsError:
        who, age = holder()
        if age < STALE_S or game_running():
            print(f"gta5 lock held by {who} for {age / 60:.0f} min")
            return False
        print(f"removing stale gta5 lock of {who} ({age / 60:.0f} min old, no game running)")
        unlock(force=True)
        LOCK.mkdir()
    now = time.time()
    (LOCK / "owner").write_text(f"{owner}\n{now:.0f} {time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(now))}\n")
    if first == owner:
        WANT.unlink()
    print(f"gta5 lock taken by {owner}")
    return True


def unlock(force: bool = False) -> None:
    session = subprocess.run(["tmux", "has-session", "-t", "gta5"], capture_output=True).returncode == 0
    assert force or not session, "stop the game before unlocking"
    (LOCK / "owner").unlink()
    LOCK.rmdir()
    print("gta5 lock released")


def require() -> str:
    me = os.environ.get("GTA_OWNER")
    assert me, "set GTA_OWNER=<workstream> after `gtalock.py lock <workstream>`"
    assert LOCK.is_dir(), f"gta5 lock not held; run `gta/harness/gtalock.py lock {me}` first"
    who = holder()[0]
    assert who == me, f"gta5 lock is held by {who}, not {me}"
    # Keep the owner file fresh so a long session is not mistaken for a stale lock.
    (LOCK / "owner").touch()
    return me


def main() -> None:
    cmd = sys.argv[1:2]
    if cmd == ["lock"]:
        sys.exit(0 if try_lock(sys.argv[2]) else 1)
    elif cmd == ["want"]:
        want(sys.argv[2])
    elif cmd == ["unlock"]:
        unlock()
    elif cmd == ["status"]:
        print("free" if not LOCK.is_dir() else "held by %s for %.0f min" % (holder()[0], holder()[1] / 60))
    elif cmd == ["require"]:
        try:
            require()
        except AssertionError as e:
            print(e, file=sys.stderr)
            sys.exit(1)
    else:
        print(__doc__, file=sys.stderr)
        sys.exit(2)


if __name__ == "__main__":
    main()
