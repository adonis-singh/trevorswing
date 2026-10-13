#!/usr/bin/env python3
"""One-shot scripted GTA session on the instance GTA_INSTANCE (gtalock.py): take its lock, boot to free roam, run a
script, collect logs and screenshots, stop the game, release the lock.

  session.py --owner OWNER [--name NAME] [--location legion|mazebank] [--keep] [--attach] SCRIPT [ARGS...] [:: SCRIPT [ARGS...]]...

--keep leaves the game running and the lock held when the scripts are done; --attach runs the scripts in OWNER's
kept game (no boot: Trevor is placed at the location again; no stop). A kept game saves the 2-3 minutes of install,
boot and shutdown per session; `gta.sh reload [TREE]` puts a newly built plugin into it. End it with `gta.sh stop`
and `gtalock.py unlock`.

SCRIPT is either
  *.py   run as `python3 SCRIPT ARGS` with cwd gta/harness (so `import gtactl` works) and the environment
         TS_SESSION_DIR=<session dir>, GTA_OWNER=<owner>; screenshots go to $TS_SESSION_DIR
         (helper: `gta.sh shot "$TS_SESSION_DIR/x.png"`), or
  *.txt  one control-channel command per line (`native ...`, `state`, ...), plus `shot NAME` (PNG into the
         session dir), `sleep SECONDS`, `# comment`; replies are written to commands.log.

Output: data/gta/sessions/<name>-<YYYYmmdd-HHMMSS>/ with session.json (script, exit code, boot time,
duration, plugin commit and core hash), script.log (stdout+stderr), ctl_out.txt (the control-channel replies of this session),
console.log (Proton/game console), ScriptHookV.log, hang.txt (the plugin's stack dump of a hang), CSVs written to the instance's control directory
(gtalock.CTL) during the session, boot.png and final.png. Several scripts separated by `::` run in order in the
same session (stopping at the first failure). Exit code: the script's, or 3 if the lock is held by someone else or OWNER's game is already running.
If OWNER already holds the lock, it is kept afterwards; otherwise it is released.
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

import boot
import gtactl
import gtalock

ROOT = Path(__file__).resolve().parents[2]
HARNESS = ROOT / "gta" / "harness"
GTA = gtalock.GAME


def run_txt(path: Path, sdir: Path) -> int:
    with open(sdir / "commands.log", "w") as log:
        for raw in path.read_text().splitlines():
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            if line.startswith("sleep "):
                time.sleep(float(line.split()[1]))
                reply = "slept"
            elif line.startswith("shot "):
                out = sdir / (line.split()[1] + ".png")
                boot.sh("shot", str(out))
                reply = str(out)
            else:
                reply = gtactl.send(line, 120)
            log.write(f"> {line}\n{reply}\n")
            log.flush()
    return 0


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--owner", required=True)
    ap.add_argument("--name")
    ap.add_argument("--location", default="legion", choices=boot.LOCATIONS)
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--attach", action="store_true")
    ap.add_argument("script")
    ap.add_argument("args", nargs=argparse.REMAINDER)
    a = ap.parse_args()
    runs, cur = [], [a.script]
    for tok in a.args:
        if tok == "::":
            runs.append(cur)
            cur = []
        else:
            cur.append(tok)
    runs.append(cur)
    name = a.name or Path(runs[0][0]).stem
    sdir = ROOT / "data" / "gta" / "sessions" / f"{name}-{time.strftime('%Y%m%d-%H%M%S')}"
    held_before = gtalock.LOCK.is_dir() and gtalock.holder()[0] == a.owner
    if a.attach:
        if not (held_before and gtalock.game_running()):
            print(f"--attach: no kept {gtalock.INSTANCE} game of {a.owner}")
            sys.exit(3)
    elif held_before and gtalock.game_running():
        print(f"{gtalock.INSTANCE} game of {a.owner} already running (another session; --attach uses it)")
        sys.exit(3)
    elif not held_before and not gtalock.try_lock(a.owner):
        sys.exit(3)
    sdir.mkdir(parents=True)
    os.environ["GTA_OWNER"] = a.owner
    t0 = time.time()
    info = {"runs": runs, "owner": a.owner, "location": a.location,
            "start": time.strftime("%Y-%m-%d %H:%M:%S")}
    rc = 1
    try:
        # The plugin in the game: boot.install built this worktree's committed plugin; a kept game runs what its
        # boot or the last `gta.sh reload` put in the main checkout's gta/plugin/build.
        if a.attach:
            boot.place(a.location, str(sdir / "boot.png"))
            boot.sh("shot", str(sdir / "boot.png"))
            info["plugin"] = {"commit": (boot.MAIN / "gta/plugin/build/commit").read_text().strip(), "attached": True}
        else:
            info["boot_s"] = round(boot.boot(a.location, str(sdir / "boot.png")), 1)
            info["plugin"] = {
                "commit": (ROOT / "gta/plugin/build/commit").read_text().strip(),
                **boot.loaded_core(t0),
            }
        ts = time.time()
        for script, *args in runs:
            script = Path(script).resolve()
            if script.suffix == ".txt":
                rc = run_txt(script, sdir)
            else:
                env = dict(os.environ, TS_SESSION_DIR=str(sdir), PYTHONPATH=str(HARNESS))
                with open(sdir / "script.log", "a") as log:
                    log.write(f"=== {script.name} {' '.join(args)}\n")
                    log.flush()
                    rc = subprocess.run([sys.executable, str(script), *args], cwd=HARNESS, env=env, stdout=log,
                                        stderr=subprocess.STDOUT).returncode
            if rc:
                break
        info["script_s"] = round(time.time() - ts, 1)
        boot.sh("shot", str(sdir / "final.png"))
    finally:
        for csv in gtactl.CTL.glob("*.csv"):
            if csv.stat().st_mtime >= t0:
                shutil.copy2(csv, sdir / csv.name)
        shutil.copy2(gtactl.CTL / "out.txt", sdir / "ctl_out.txt")
        hang = gtactl.CTL / "hang.txt"  # the plugin's hang dump (hangwatch.cpp), emptied at each game start
        if hang.exists() and hang.stat().st_size and hang.stat().st_mtime >= t0:
            shutil.copy2(hang, sdir / "hang.txt")
        if " fault" in (sdir / "ctl_out.txt").read_text(errors="replace") or (sdir / "hang.txt").exists():
            for f in ("TrevorSwingCore.dll", "commit"):
                shutil.copy2(ROOT / "gta/plugin/build" / f, sdir / f)
        kept = a.keep or a.attach
        if not kept:
            subprocess.run([str(HARNESS / "gta.sh"), "stop"], check=False)
        for src in (gtalock.RUN / "console.log", GTA / "ScriptHookV.log", GTA / "TrevorSwing.error.txt"):
            if src.exists():
                shutil.copy2(src, sdir / src.name)
        if not held_before and not kept:
            gtalock.unlock()
        info["rc"] = rc
        info["total_s"] = round(time.time() - t0, 1)
        (sdir / "session.json").write_text(json.dumps(info, indent=2) + "\n")
        print(f"session {sdir} rc={rc}")
    sys.exit(rc)


if __name__ == "__main__":
    main()
