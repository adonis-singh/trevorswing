#!/usr/bin/env python3
"""Boot GTA V Enhanced headless into story-mode free roam as Trevor in downtown Los Santos.

Steps: reset the story save, install the plugin and the RageOpenV clip pack, start the game (tmux session of the GTA_INSTANCE, gtalock.py), confirm Display Calibration,
select the STORY tab on the landing page (Enter is only pressed after STORY is verified selected, so Online can
never be entered), wait for the plugin, switch to Trevor with the character wheel, teleport downtown, set time
and weather, screenshot. Prints the boot-to-free-roam time.

Usage: boot.py [--location legion] [--shot data/screenshots/gta/boot.png]
"""
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

import numpy as np
from PIL import Image

import gtactl
import gtalock

ROOT = Path(__file__).resolve().parents[2]
# The main checkout: gta.sh always runs from it, and a kept game loads the plugin in its gta/plugin/build.
MAIN = Path(subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--path-format=absolute", "--git-common-dir"],
                           check=True, capture_output=True, text=True).stdout.strip()).parent
GTA = gtalock.GAME
HARNESS = ROOT / "gta" / "harness" / "gta.sh"
PROFILE = gtalock.PREFIX / "pfx/drive_c/users/Public/Documents/Socialclub/RUNE/GTAV Enhanced/101001101010"
# 100% completion story save "Uncalculated Risk" from https://gtasnp.com/lJ9Ss0 (legacy 2015 PC save; loads in
# Enhanced). Kept outside the repo.
SAVE = Path.home() / "Games" / "gta5-saves" / "lJ9Ss0" / "SGTA50000"
PLUGIN = ROOT / "gta" / "plugin" / "build" / "TrevorSwing.asi"
CORE = PLUGIN.with_name("TrevorSwingCore.dll")

LOCATIONS = {
    # Legion Square, Pillbox Hill, between downtown towers.
    "legion": (195.0, -933.0, 30.7, 150.0),
    # Plaza at the foot of Maze Bank Tower.
    "mazebank": (-66.0, -802.0, 44.2, 330.0),
}


def sh(*args: str) -> str:
    # gta.sh forwards worktree calls to main for shared launch/lock rules; retain the core install() just built.
    env = dict(os.environ, TREVORSWING_CORE=str(CORE)) if args[:1] == ("start",) else None
    return subprocess.run([str(HARNESS), *args], check=True, capture_output=True, text=True, env=env).stdout.strip()


def loaded_core(since: float) -> dict:
    """Verify the stub's copied DLL (stub.cpp loadCore), rather than merely hashing an unused build output."""
    temp = gtalock.PREFIX / "pfx/drive_c/users"
    copies = {p.resolve() for p in temp.glob("*/AppData/Local/Temp/TrevorSwingCore.*.dll")}
    copies = [p for p in copies if p.stat().st_ctime >= since]  # CopyFileA preserves the source's mtime.
    if not copies:
        raise RuntimeError("GTA core: no DLL copy from this boot")
    loaded = max(copies, key=lambda p: p.stat().st_ctime)
    actual = hashlib.sha1(loaded.read_bytes()).hexdigest()
    expected = hashlib.sha1(CORE.read_bytes()).hexdigest()
    if actual != expected:
        raise RuntimeError(f"GTA core: loaded {loaded} SHA1 {actual}, expected {CORE} SHA1 {expected}")
    return {"core_sha1": actual, "loaded_core": str(loaded), "source_core": str(CORE)}


def shot(path: Path) -> np.ndarray:
    sh("shot", str(path))
    return np.asarray(Image.open(path).convert("RGB")).astype(np.float32)


def mean(a: np.ndarray, x0: int, y0: int, x1: int, y1: int) -> float:
    return float(a[y0:y1, x0:x1].mean())


def classify(a: np.ndarray) -> str:
    if a.shape[0] < 950 or a.shape[1] < 500:
        return "other"
    # The X cursor sits in the top-left corner; skip it.
    top = a[0:40, 60:]
    # ScriptHookV's "CHECK FOR SCRIPT HOOK V UPDATES ?" box on a new install: a light band across a black screen.
    if top.max() < 8 and a[300:800].mean() > 200 and a[900:].max() < 8:
        return "shv_update"
    if abs(top.mean() - 69) < 3 and top.std() < 2 and a[200:400, 0:300].std() < 2:
        return "calibration"
    if top.max() < 8:
        online, gtaplus, story = mean(a, 100, 60, 230, 86), mean(a, 250, 60, 320, 86), mean(a, 345, 60, 460, 86)
        if story > 150 and online < 80 and gtaplus < 80:
            return "landing_story"
        if max(online, gtaplus) > 150:
            return "landing_other"
    return "other"


def install() -> None:
    # The tuning files in data/gta/tuning are regenerated together with the commits that read them, so every boot
    # runs the plugin built from the current HEAD.
    subprocess.run([str(ROOT / "gta/plugin/tools/build.sh")], check=True, stdout=subprocess.DEVNULL)
    print(f"plugin built from HEAD {(ROOT / 'gta/plugin/build/commit').read_text().strip()}", flush=True)
    for f in PROFILE.glob("SGTA5*"):
        f.unlink()
    shutil.copy2(SAVE, PROFILE / "SGTA50000")
    shutil.copy2(PLUGIN, GTA / "TrevorSwing.asi")
    trainer = GTA / "NativeTrainer.asi"
    if trainer.exists():
        trainer.rename(Path.home() / "Games" / "tools" / "scripthookv" / "NativeTrainer.asi.disabled")
    (GTA / "ScriptHookV.dev").touch()
    # RageOpenV + the trevorswing clip pack (docs/anim.md): the host plays the retargeted clips.
    subprocess.run([sys.executable, str(ROOT / "anim" / "pack.py"), "install",
                    *sorted(map(str, (ROOT / "data" / "anim" / "ycd").glob("trevorswing@*.ycd")))], check=True)


def wait_state(pred, timeout: float, what: str) -> dict[str, str]:
    deadline = time.time() + timeout
    while time.time() < deadline:
        st = gtactl.parse(gtactl.send("state"))
        if pred(st):
            return st
        time.sleep(0.5)
    raise TimeoutError(f"{what} not reached within {timeout}s: {st}")


def switch_to_trevor() -> None:
    disp = sh("display")
    env = {"DISPLAY": disp}
    run = lambda *a: subprocess.run(["xdotool", *a], check=True, env=env)  # noqa: E731
    run("keydown", "alt")
    time.sleep(1.0)
    # Trevor is the bottom-right slot of the character wheel.
    for _ in range(10):
        run("mousemove_relative", "--", "30", "30")
        time.sleep(0.05)
    time.sleep(0.4)
    run("keyup", "alt")


def wear_save_outfit() -> None:
    """The save's underwear outfit (GOAL "Outfit"; read in para2-20261001-175728), which the engine imports too. The
    character switch sometimes dresses Trevor in cargo trousers instead (legs 18/10 in outfit-20261001-204317)."""
    path = ROOT / "data/engine/outfit_save.json"
    p = gtactl.send("native PLAYER_PED_ID i")
    if not path.exists():
        # A new machine: the outfit GTA dressed him in after the switch is the save's, unless it is the switch's cargo
        # trousers (legs 18). Kept for every later boot.
        get = lambda name, *a: int(gtactl.send(" ".join(["native", name, "i", f"i:{p}", *a])))  # noqa: E731
        outfit = {"model": gtactl.send(f"native GET_ENTITY_MODEL x i:{p}"),
                  "components": [{"component": c, "drawable": get("GET_PED_DRAWABLE_VARIATION", f"i:{c}"),
                                  "texture": get("GET_PED_TEXTURE_VARIATION", f"i:{c}"),
                                  "palette": get("GET_PED_PALETTE_VARIATION", f"i:{c}")} for c in range(12)],
                  "props": [{"anchor": a, "index": get("GET_PED_PROP_INDEX", f"i:{a}"),
                             "texture": get("GET_PED_PROP_TEXTURE_INDEX", f"i:{a}")} for a in range(13)]}
        if outfit["components"][4]["drawable"] == 18:
            raise RuntimeError("the switch dressed Trevor in cargo trousers: boot again to record the save's outfit")
        path.write_text(json.dumps(outfit, indent=1) + "\n")
        print(f"recorded the save's outfit in {path}", flush=True)
    outfit = json.loads(path.read_text())
    for c in outfit["components"]:
        gtactl.send(f"native SET_PED_COMPONENT_VARIATION v i:{p} i:{c['component']} i:{c['drawable']} "
                    f"i:{c['texture']} i:{c['palette']}")
    for pr in outfit["props"]:
        if pr["index"] < 0:
            gtactl.send(f"native CLEAR_PED_PROP v i:{p} i:{pr['anchor']} i:0")
        else:
            gtactl.send(f"native SET_PED_PROP_INDEX v i:{p} i:{pr['anchor']} i:{pr['index']} i:{pr['texture']} b:1 i:0")
    legs = gtactl.send(f"native GET_PED_DRAWABLE_VARIATION i i:{p} i:4")
    assert int(legs) == outfit["components"][4]["drawable"], legs


def place(location: str, shot_path: str) -> None:
    """Trevor in the save's outfit at `location` in third person with the gameplay camera behind him, as a boot leaves
    him (a kept game's next session starts from here too)."""
    wear_save_outfit()
    # GTA mode for the placement and the camera checks: on foot with fists Trevor would be in MSM2 mode (its camera).
    gtactl.send("swing_hold")
    x, y, z, h = LOCATIONS[location]
    print(gtactl.send(f"tp {x} {y} {z} {h}", 60), flush=True)
    # The save uses first-person on foot; SET_FOLLOW_PED_CAM_VIEW_MODE(1) = third person, medium distance.
    gtactl.send("native SET_FOLLOW_PED_CAM_VIEW_MODE v i:1")
    # After the teleport the gameplay camera keeps a stale orbit; snap it behind Trevor.
    gtactl.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
    gtactl.send("native SET_GAMEPLAY_CAM_RELATIVE_PITCH v f:0 f:1")
    gtactl.send("weather EXTRASUNNY")
    # Some switch scenes (131,-1296; 434,-1463; 488,-1342; 292,191) keep a script camera after the switch completes,
    # and some create it a few seconds late. Holding W or RENDER_SCRIPT_CAMS off does not end it; these two do
    # (switchprobe-20261001-030840), repeated until the gameplay camera has rendered for 3 s in a row.
    deadline = time.time() + 30
    steady = 0
    while steady < 3:
        if time.time() > deadline:
            sh("shot", shot_path)
            raise RuntimeError(f"gameplay camera not rendering after boot; screenshot {shot_path}")
        if gtactl.send("native IS_GAMEPLAY_CAM_RENDERING b") == "1":
            steady += 1
        else:
            steady = 0
            gtactl.send("native DESTROY_ALL_CAMS v b:1")
            gtactl.send("native STOP_CUTSCENE_IMMEDIATELY v")
        time.sleep(1)
    gtactl.send("swing_own")


def boot(location: str = "legion", shot_path: str = str(ROOT / "data/screenshots/gta/boot_freeroam.png")) -> float:
    """Start GTA and bring Trevor to `location` in free roam; returns the boot time in seconds."""
    gtalock.require()
    install()
    print(sh("start"), flush=True)
    t0 = time.time()
    tmp = gtalock.RUN / "boot_probe.png"

    # Menus. The plugin's "started" event only means scripts run; the world is up once state answers with control.
    since = 0
    entered = False
    deadline = t0 + 300
    while not entered:
        if time.time() > deadline:
            raise TimeoutError("did not reach story mode")
        time.sleep(1.5)
        try:
            frame = shot(tmp)
        except subprocess.CalledProcessError:
            # gamescope gets no frame while the game switches between its loading screens
            continue
        kind = classify(frame)
        if kind == "calibration":
            print(f"{time.time() - t0:6.1f}s calibration -> Enter", flush=True)
            sh("key", "Return")
            time.sleep(3)
        elif kind == "shv_update":
            print(f"{time.time() - t0:6.1f}s ScriptHookV update prompt -> No", flush=True)
            sh("key", "n")
            deadline += 120
        elif kind == "landing_other":
            print(f"{time.time() - t0:6.1f}s landing page -> next tab", flush=True)
            sh("key", "e")
        elif kind == "landing_story":
            print(f"{time.time() - t0:6.1f}s landing page STORY selected -> Enter", flush=True)
            sh("key", "Return")
            entered = True
    try:
        gtactl.wait_event("started", since, 300)
    except TimeoutError:
        sh("shot", shot_path)
        raise TimeoutError(f"plugin did not start within 300 s after STORY; screenshot {shot_path}")
    print(f"{time.time() - t0:6.1f}s plugin started", flush=True)
    identity = loaded_core(t0)
    print(f"loaded core SHA1 {identity['core_sha1']}", flush=True)
    st = wait_state(lambda s: s["control"] == "1" and s["switching"] == "0", 300, "player control")
    print(f"{time.time() - t0:6.1f}s in free roam as {st['char']} at {st['pos']}", flush=True)

    gtactl.send("time 12 0 freeze")
    if st["char"] != "trevor":
        switch_to_trevor()
        wait_state(lambda s: s["switching"] == "1", 20, "switch start")
        st = wait_state(lambda s: s["char"] == "trevor" and s["switching"] == "0" and s["control"] == "1", 120,
                        "switch to Trevor")
        print(f"{time.time() - t0:6.1f}s switched to Trevor at {st['pos']}", flush=True)

    place(location, shot_path)
    print(f"{time.time() - t0:6.1f}s gameplay camera rendering", flush=True)
    boot = time.time() - t0
    (gtalock.RUN / "boot_time").write_text(f"{boot:.1f}\n")
    time.sleep(2)
    sh("shot", shot_path)
    print(f"boot to free roam as Trevor in downtown: {boot:.1f}s; screenshot {shot_path}")
    print(gtactl.send("state"))
    return boot


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--location", default="legion", choices=LOCATIONS)
    ap.add_argument("--shot", default=str(ROOT / "data/screenshots/gta/boot_freeroam.png"))
    args = ap.parse_args()
    boot(args.location, args.shot)


if __name__ == "__main__":
    main()
