#!/usr/bin/env python3
"""Melee on GTA peds, as a session script: spawns peds in front of Trevor, presses X at each in turn and reports what
the hero and each ped did (session.py [--attach] --owner X combat_check.py [--peds N] [--model M] [--presses N]).

Writes to $TS_SESSION_DIR: combat.csv (the plugin's per-frame log), combat.mkv (the game's video), combat_sheet.jpg (its frames every --shot-gap s from --shot-from) and prints,
per ped, when it was hit and when it died, the hero states seen, and every fatal or hand-back event. Exit 1 on a fatal
or when a ped the hero hit is still alive at the end (every hit of the hero's is a final blow, AGENTS.md).
"""
import argparse
import csv
import math
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

import audio
import gtactl as g

HARNESS = Path(__file__).resolve().parent


# The hosted MSM2 sounds (the plugin's own Wwise engine) are in the recording about 25 ms BEFORE the stamp of the csv row that logs
# their post (p-rb-20261013-154..: the three shoots' bursts start 0.04 s before their rows in a wav cut for a 25 ms lag; the post is
# made earlier in the frame than the row is stamped). GTA's own sounds lag its frames by 180 ms (demo_video.AUDIO_LAG_US), and with
# that figure the hosted sounds sat about 0.2 s early in every clip with sound (the user, 2026-10-13: "audio seems desynced with his
# actions"). These clips are cut for the hosted sounds; GTA's ambience is then about 0.2 s late in them.
HOSTED_AUDIO_LAG_US = -25_000

def joaat(name: str) -> int:
    """GTA's hash of a model name (Jenkins one-at-a-time over the lower-case name)."""
    h = 0
    for c in name.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--peds", type=int, default=2)
    ap.add_argument("--model", default="a_m_y_skater_01")
    ap.add_argument("--presses", type=int, default=6)
    ap.add_argument("--gap", type=float, default=0.9, help="seconds between X presses")
    ap.add_argument("--survive", action="store_true", help="one_hit 0: the peds survive hits, as MSM2's enemies do")
    ap.add_argument("--vehicle", help="a vehicle model spawned across his path 3 m ahead (the hero's strike throws it)")
    ap.add_argument("--button", default="X", help="the button pressed (X the melee, RB the web shooter; WHIP: Y held with RB pressed 0.9 s in)")
    ap.add_argument("--dist", type=float, default=1.6, help="metres from Trevor to the peds")
    ap.add_argument("--side", type=float, default=0.0, help="metres the peds stand to Trevor's right of straight ahead")
    ap.add_argument("--hold", type=float, default=0.08, help="seconds each press is held")
    ap.add_argument("--heading", type=float, help="turn Trevor to this heading first (degrees)")
    ap.add_argument("--advance", type=float, default=0.0, help="move Trevor this many metres along his heading before the peds are spawned (a wall test: "
                    "--heading 100 --advance 6.8 --dist 1.6 stands the ped 1.6 m ahead of him with the plaza's tall wall behind it)")
    ap.add_argument("--walk", type=float, default=0.0, help="seconds of stick forward after the presses")
    ap.add_argument("--sticks", default="", help="after the presses: LX/LY/seconds steps, comma separated (0/1/1,0/0/0.5,0/-1/1)")
    ap.add_argument("--vehicle-dist", type=float, default=3.0, help="metres from Trevor to the spawned vehicle (the web throw: 7 a car, 13 a tank)")
    ap.add_argument("--weaken", action="store_true", help="the spawned vehicle's engine health is set to 300 first (it explodes at its landing)")
    ap.add_argument("--jump", type=float, default=0.0, help="jump (A) this many seconds before each press (the air shot)")
    ap.add_argument("--launch", type=float, default=0.0, help="X held this many seconds before everything else (the launcher; with --survive the ped is "
                    "in the air for --jump's jump and the presses: the air melee into a target)")
    ap.add_argument("--launch-wait", type=float, default=0.2, help="seconds between the launcher's release and what follows")
    ap.add_argument("--launch-jump", type=float, default=0.0, help="with --launch: A tapped this many seconds after the X hold began, --launch-jump-taps "
                    "times 0.2 s apart (the jump up to the launched ped, HeroStateJumpToAirTarget: the launcher clip's event comes about 1.2 s after the "
                    "hold began, the press may be up to 0.2 s old then)")
    ap.add_argument("--launch-jump-taps", type=int, default=2)
    ap.add_argument("--look", default="", help="the right stick during each hold of --button: RX/FROM/TO steps, comma separated, seconds from the press (0.7/0.3/1.5: "
                    "rx 0.7 from 0.3 s to 1.5 s; the camera turns right). The web throw's aim follows the camera, so this turns the camera during the carry")
    ap.add_argument("--at", help="X/Y/Z: Trevor is put here first (a session starts on the plaza at 195,-933)")
    ap.add_argument("--cam-yaw", type=float, help="turn Trevor until the shown camera's yaw (cam_rz) is this many degrees (GTA's heading convention), within 1.5")
    ap.add_argument("--vehicle-side", type=float, default=0.0, help="metres the spawned vehicle stands to Trevor's right of straight ahead")
    ap.add_argument("--aim-car", help="MODEL/DIST/SIDE: a second vehicle, frozen, DIST metres ahead of Trevor and SIDE metres to his right: something far for the throw to aim at")
    ap.add_argument("--aim-ped", help="DIST/SIDE[/WALK]: a standing ped DIST metres ahead of Trevor and SIDE metres to his right: something for the throw to aim at; WALK: he walks sideways toward this side (metres right of "
                    "straight ahead) from the start instead. Its health after the run is printed (AIM PED).")
    ap.add_argument("--pre-look", default="", help="RX/SECONDS[/RY]: the right stick held this long before the first press (the camera is turned off the target first)")
    ap.add_argument("--whip-rb", type=float, default=0.6, help="WHIP: seconds into the Y hold at which RB goes down (held 0.4 s; the line fire asks at 0.83 s)")
    ap.add_argument("--sound", action="store_true", help="record the game's sound too and write combat_av.mkv (video with sound)")
    ap.add_argument("--tail", type=float, default=4.0, help="seconds recorded after the last press (the combat stance lasts 5 s after a fight)")
    ap.add_argument("--timed", type=int, help="after each X press, X again this many frames after the hero's impact (negative: before it; the window is "
                    "6 frames either side): MSM2's timed impact, whose sweetener is 8d071f4b in the csv's audio_posts")
    ap.add_argument("--object", help="a prop model spawned --object-dist ahead (the hero's strike throws it)")
    ap.add_argument("--object-dist", type=float, default=1.2, help="metres from Trevor to the spawned prop")
    ap.add_argument("--armed", action="store_true", help="the peds hold a pistol (the Web Whip takes it: Y held on an armed ped)")
    ap.add_argument("--back", action="store_true", help="the peds stand with their backs to Trevor (the stealth takedown's unaware target)")
    ap.add_argument("--shot-gap", type=float, default=0.3, help="seconds between the contact sheet's frames")
    ap.add_argument("--variety", help="HARNESS ONLY, a finisher/takedown variety forced by its hero class id (hex, e.g. becabcde = Kill_v23): ctl force_variety, MSM2's own debug variable")
    ap.add_argument("--camera-clip", help="HARNESS ONLY, the finisher's camera clip: a substring of its file name (e.g. aggro_kill_launch_slam_cam03; the take's clip from finisher_bar.py moves): "
                    "ctl force_camera_clip. MSM2's own pick is the best facing against the follow camera, so a run's clip depends on where the camera stood")
    ap.add_argument("--shot-from", type=float, default=0.0, help="seconds after the first press the sheet starts")
    a = ap.parse_args()
    out = Path(os.environ["TS_SESSION_DIR"])
    g.send("play 1")  # a fatal hands Trevor back (evt fatal_handback) instead of ending the game
    g.send("god 1")
    g.send(f"one_hit {0 if a.survive else 1}")
    g.send(f"force_variety {a.variety or 0}")
    g.send(f"force_camera_clip {a.camera_clip or '-'}")
    # an empty scene: a passer-by or a cop nearer than the spawned ped becomes the target (fin-full-20261012-232925)
    g.send("maxwanted 0")
    for row in g.send("peds 60").split(";"):
        if row.split(":")[0].isdigit():
            g.send(f"delete {row.split(':')[0]}")
    if a.heading is not None:
        st = g.parse(g.send("state"))
        g.send("tp " + st["pos"].replace(",", " ") + f" {a.heading}", 60)
        g.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
        time.sleep(1.0)
    def host_idle() -> None:
        """After a teleport the host takes Trevor back only once he has landed and settled (seconds): the camera and the first press are MSM2's only then."""
        for _ in range(60):
            if " state=idle " in g.send("swing") + " ":
                return
            time.sleep(0.5)
        raise RuntimeError("combat_check: the host did not take Trevor back after the teleport")

    if a.at:
        g.send("tp " + " ".join(a.at.split("/")) + " 0", 60)
        host_idle()
    if a.cam_yaw is not None:
        # the camera settles at an offset from the heading that depends on where it was: turn Trevor until the shown camera's yaw is a.cam_yaw (cam_rz, degrees)
        heading = a.cam_yaw
        for _ in range(4):
            st = g.parse(g.send("state"))
            g.send("tp " + st["pos"].replace(",", " ") + f" {heading % 360:.1f}", 60)
            g.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
            host_idle()
            time.sleep(1.5)
            g.send("log combat")
            time.sleep(0.4)
            g.send("log off")
            rz = float(list(csv.DictReader(open(g.CTL / "combat.csv")))[-1]["cam_rz"])
            err = (a.cam_yaw - rz + 540) % 360 - 180
            print(f"camera yaw {rz:.1f} (wanted {a.cam_yaw}) with Trevor at {heading % 360:.1f}")
            if abs(err) < 1.5:
                break
            heading += err
    if a.advance:
        st = g.parse(g.send("state"))
        x, y, z = map(float, st["pos"].split(","))
        h = math.radians(float(st["heading"]))
        g.send(f"tp {x - math.sin(h) * a.advance:.2f} {y + math.cos(h) * a.advance:.2f} {z:.2f} {st['heading']}", 60)
        time.sleep(1.0)
    st = g.parse(g.send("state"))
    x, y, z = map(float, st["pos"].split(","))
    h = math.radians(float(st["heading"]))
    fx, fy = -math.sin(h), math.cos(h)
    peds = []
    for i in range(a.peds):
        side = (i - (a.peds - 1) / 2) * 1.2 + a.side
        px, py = x + fx * a.dist - fy * side, y + fy * a.dist + fx * side
        ped = g.send(f"spawn_ped {a.model} {px:.2f} {py:.2f} {z:.2f} {(float(st['heading']) + (0 if a.back else 180)) % 360:.1f}", 60)
        peds.append(g.parse(ped)["ped"])
        if a.back:
            g.send(f"native TASK_STAND_STILL v i:{peds[-1]} i:30000")
        if a.armed:
            g.send(f"native GIVE_WEAPON_TO_PED v i:{peds[-1]} i:453432689 i:100 b:0 b:1")  # WEAPON_PISTOL 0x1B06D571
            g.send(f"native SET_CURRENT_PED_WEAPON v i:{peds[-1]} i:453432689 b:1")  # in the hand (IS_PED_ARMED is 0 without it)
            g.send(f"native TASK_STAND_STILL v i:{peds[-1]} i:30000")
    veh = None
    if a.vehicle:
        vx, vy = x + fx * a.vehicle_dist - fy * a.vehicle_side, y + fy * a.vehicle_dist + fx * a.vehicle_side
        veh = g.parse(g.send(f"spawn_vehicle {a.vehicle} {vx:.2f} {vy:.2f} {z:.2f} "
                             f"{(float(st['heading']) + 90) % 360:.1f}", 60))["vehicle"]
        time.sleep(1.0)
        if a.weaken:
            g.send(f"native SET_VEHICLE_ENGINE_HEALTH v i:{veh} f:300")
        v0 = g.vec(g.parse(g.send(f"entity {veh}"))["pos"])
    aim_car = None
    if a.aim_car:
        model, dist, side = a.aim_car.split("/")
        ax, ay = x + fx * float(dist) - fy * float(side), y + fy * float(dist) + fx * float(side)
        aim_car = g.parse(g.send(f"spawn_vehicle {model} {ax:.2f} {ay:.2f} {z:.2f} {(float(st['heading']) + 90) % 360:.1f}", 60))["vehicle"]
        g.send(f"native FREEZE_ENTITY_POSITION v i:{aim_car} b:1")
        print(f"aim car {aim_car} at {g.parse(g.send(f'entity {aim_car}'))['pos']}")
    aim_ped = None
    if a.aim_ped:
        parts = [float(v) for v in a.aim_ped.split("/")]
        # placed from the shown camera's centre line (the aim is the screen's centre), DIST metres ahead of Trevor along it, SIDE metres to its right
        g.send("log combat")
        time.sleep(0.4)
        g.send("log off")
        cam = list(csv.DictReader(open(g.CTL / "combat.csv")))[-1]
        cyaw = math.radians(float(cam["cam_rz"]))
        cx, cy = float(cam["cam_x"]), float(cam["cam_y"])
        cfx, cfy, crx, cry = -math.sin(cyaw), math.cos(cyaw), math.cos(cyaw), math.sin(cyaw)
        ahead = (x - cx) * cfx + (y - cy) * cfy + parts[0]
        px, py = cx + cfx * ahead + crx * parts[1], cy + cfy * ahead + cry * parts[1]
        aim_ped = g.parse(g.send(f"spawn_ped {a.model} {px:.2f} {py:.2f} {z:.2f} {(math.degrees(cyaw) + 180) % 360:.1f}", 60))["ped"]
        if len(parts) > 2:
            tx, ty = cx + cfx * ahead + crx * parts[2], cy + cfy * ahead + cry * parts[2]
            g.send(f"native TASK_GO_STRAIGHT_TO_COORD v i:{aim_ped} f:{tx:.2f} f:{ty:.2f} f:{z:.2f} f:1.0 i:60000 f:0 f:0")
        else:
            g.send(f"native TASK_STAND_STILL v i:{aim_ped} i:60000")
        print(f"aim ped {aim_ped} at {g.parse(g.send(f'entity {aim_ped}'))['pos']}")
    obj = None
    if a.object:
        # a prop through the natives (the ctl has no spawn command for one): the model's hash is GTA's joaat of its name
        model = joaat(a.object)
        g.send(f"native REQUEST_MODEL v u:{model}")
        for _ in range(100):
            if g.send(f"native HAS_MODEL_LOADED b u:{model}") == "1":
                break
            time.sleep(0.05)
        else:
            raise RuntimeError(f"combat_check: the model {a.object} did not load")
        obj = int(g.send(f"native CREATE_OBJECT i u:{model} f:{x + fx * a.object_dist:.2f} f:{y + fy * a.object_dist:.2f} f:{z:.2f} b:0 b:0 b:1"))
        g.send(f"native PLACE_OBJECT_ON_GROUND_PROPERLY b i:{obj}")
        time.sleep(0.5)
        o0 = g.vec(g.parse(g.send(f"entity {obj}"))["pos"])
    time.sleep(1.5)
    gs = subprocess.run([str(HARNESS / "gta.sh"), "pid"], check=True, capture_output=True, text=True).stdout.strip()
    cap = subprocess.Popen([sys.executable, str(HARNESS.parent.parent / "harness/capture.py"), gs, str(out / "combat.mkv"),
                            str(out / "combat_frames.csv")], stdout=subprocess.PIPE, text=True)
    if cap.stdout.readline().strip() != "capturing":
        raise RuntimeError("combat_check: the video capture did not start")
    snd = audio.Recorder(out / "combat.wav").start() if a.sound else None
    since = g.out_size()  # the csv starts when the loop does, not before the capture and the recorder (threat_check.py: ten seconds of rows nobody watched)
    g.send("log combat")
    t0 = time.time()
    hit_at, dead_at = {}, {}

    def poll() -> None:
        for p in peds:
            if p in dead_at:
                continue
            if g.send(f"native IS_PED_DEAD_OR_DYING b i:{p} b:1") == "1":
                dead_at[p] = time.time() - t0

    timed = 0

    def timed_press() -> bool:
        """X again a.timed frames after the hero's impact: the status word enemy_hero=attack/time/impact/.. is the hero's synced attack, its clip time and
        its SyncedAnimImpactEvent's time (-1 without one), read once per ctl round trip (a frame or two)."""
        end = time.time() + 1.5
        while time.time() < end:
            word = next((w for w in g.send("swing").split() if w.startswith("enemy_hero=")), None)
            attack, t, impact = (word or "enemy_hero=0/0/-1").split("=", 1)[1].split("/")[:3]
            if attack == "1" and float(impact) >= 0.0:
                wait = float(impact) - float(t) + a.timed / 60.0
                if wait > 0:
                    time.sleep(wait)
                g.send("pad buttons=X")
                time.sleep(a.hold)
                g.send("pad off")
                return True
        return False

    if a.launch:
        t0 = time.time()
        taps = [a.launch_jump + 0.2 * i for i in range(a.launch_jump_taps)] if a.launch_jump else []
        last = None
        while True:
            t = time.time() - t0
            if t >= a.launch and all(t >= s + 0.08 for s in taps):
                break
            held = (["X"] if t < a.launch else []) + (["A"] if any(s <= t < s + 0.08 for s in taps) else [])
            if held != last:
                g.send("pad buttons=" + ",".join(held) if held else "pad off")
                last = held
            time.sleep(0.01)
        g.send("pad off")
        end = time.time() + a.launch_wait
        while time.time() < end:
            poll()
            time.sleep(0.05)
    looks = [tuple(float(v) for v in step.split("/")) for step in filter(None, a.look.split(","))]

    def hold(buttons: str, secs: float) -> None:
        """The buttons down for secs, the right stick on --look's steps (seconds from the press; a step may run on after the buttons are up)."""
        t_press, last = time.time(), None
        while time.time() - t_press < max([secs] + [t1 for _, _, t1 in looks]):
            t = time.time() - t_press
            rx = sum(r for r, t0, t1 in looks if t0 <= t < t1)
            now = (buttons if t < secs else "", rx)
            if now != last:
                g.send(f"pad buttons={now[0]} rx={rx}" if now[0] else f"pad rx={rx}")
                last = now
            time.sleep(0.01)

    if a.pre_look:
        rx, secs, *ry = (float(v) for v in a.pre_look.split("/"))
        g.send(f"pad rx={rx} ry={ry[0] if ry else 0}")
        time.sleep(secs)
        g.send("pad off")
        time.sleep(0.5)
    for n in range(a.presses):
        if a.jump and n == 0:
            g.send("pad buttons=A")
            time.sleep(0.12)
            g.send("pad off")
            time.sleep(a.jump)
        if a.button == "WHIP":
            # the Web Whip as harness/fight.py's step: Y held through the line fire, RB pressed while the line is out
            g.send("pad buttons=Y")
            time.sleep(a.whip_rb)
            g.send("pad buttons=Y,RB")
            time.sleep(0.4)
            g.send("pad buttons=Y")
            time.sleep(max(a.hold, 0.3))
        else:
            hold(a.button, a.hold)
        g.send("pad off")
        if a.timed is not None and a.button == "X":
            timed += timed_press()
        end = time.time() + a.gap
        while time.time() < end:
            poll()
            time.sleep(0.05)
    if a.walk:
        g.send("pad ly=1")
        end = time.time() + a.walk
        while time.time() < end:
            poll()
            time.sleep(0.05)
        g.send("pad off")
    for step in filter(None, a.sticks.split(",")):
        lx, ly, secs = (float(v) for v in step.split("/"))
        g.send(f"pad lx={lx} ly={ly}" if lx or ly else "pad off")
        end = time.time() + secs
        while time.time() < end:
            poll()
            time.sleep(0.05)
        g.send("pad off")
    end = time.time() + a.tail
    while time.time() < end:
        poll()
        time.sleep(0.05)
    g.send("log off")
    cap.send_signal(signal.SIGINT)
    cap.wait(timeout=30)
    if snd:
        snd.stop()
        # The wav's second at the video's first frame, by the lag of the HOSTED sounds (HOSTED_AUDIO_LAG_US).
        raw0 = int(next(csv.DictReader(open(out / "combat_frames.csv")))["raw_ns"]) // 1000
        at = (raw0 - snd.start_raw_us + HOSTED_AUDIO_LAG_US) / 1e6
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(out / "combat.mkv"), *(["-ss", f"{at:.3f}"] if at >= 0 else ["-itsoffset", f"{-at:.3f}"]), "-i", str(out / "combat.wav"),
                        "-map", "0:v", "-map", "1:a", "-c:v", "copy", "-c:a", "aac", "-b:a", "192k", "-shortest", str(out / "combat_av.mkv")], check=True)
    swing = g.send("swing")
    throw = g.send("web_throw")
    (out / "web_throw.txt").write_text(throw + "\n")
    print("web_throw:", throw)
    rows = list(csv.DictReader(open(g.CTL / "combat.csv")))
    states = []
    for r in rows:
        if not states or states[-1][0] != r["host"]:
            states.append([r["host"], 0])
        states[-1][1] += 1
    print("hero states:", " ".join(f"{s}:{n}" for s, n in states))
    enemy = [r.get("enemy", "") for r in rows if r.get("enemy")]
    print("enemy rows:", len(enemy), "last:", enemy[-1][:200] if enemy else "-")
    for p in peds:
        print(f"ped {p}: dead at {dead_at[p]:.2f} s" if p in dead_at else f"ped {p}: ALIVE")
    if veh:
        v1 = g.vec(g.parse(g.send(f"entity {veh}"))["pos"])
        print(f"vehicle {veh}: moved {math.dist(v0, v1):.1f} m, engine health",
              g.send(f"native GET_VEHICLE_ENGINE_HEALTH f i:{veh}"))
    if obj:
        o1 = g.vec(g.parse(g.send(f"entity {obj}"))["pos"])
        print(f"object {obj}: moved {math.dist(o0, o1):.1f} m")
    if a.timed is not None:
        posts = sum(r.get("audio_posts", "").count("8d071f4b") for r in rows)
        print(f"timed presses: {timed} of {a.presses}; perfect-hit sweetener posts (8d071f4b): {posts}")
    events = [l for l in g.out_lines(since)[0] if l.startswith("0 evt") and ("fatal" in l or "notice" in l)]
    for e in events[-8:]:
        print("event:", e[:300])
    print("status:", " ".join(w for w in swing.split() if w.startswith(("state=", "enters=", "exits=", "last_exit=", "enemy_"))))
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-ss", str(a.shot_from), "-i", str(out / "combat.mkv"), "-vf",
                    f"fps=1/{a.shot_gap},scale=480:-1", "-frames:v", "36", str(out / "combat_%03d.png")], check=True)
    shots = sorted(out.glob("combat_[0-9]*.png"))
    subprocess.run(["magick", "montage", *map(str, shots), "-tile", "6x", "-geometry", "+2+2",
                    str(out / "combat_sheet.jpg")], check=True)
    for f in shots:
        f.unlink()
    print("sheet:", out / "combat_sheet.jpg")
    if aim_ped:
        print(f"AIM PED: health {g.send(f'native GET_ENTITY_HEALTH i i:{aim_ped}')} dead {g.send(f'native IS_PED_DEAD_OR_DYING b i:{aim_ped} b:1')} ragdoll {g.send(f'native IS_PED_RAGDOLL b i:{aim_ped}')} "
              f"at {g.parse(g.send(f'entity {aim_ped}'))['pos']}")
    if veh:
        g.send(f"delete {veh}")  # a kept game's next session starts without the wreck
    fatal = any("fatal" in e for e in events)
    g.send("one_hit 1")
    g.send("force_variety 0")
    g.send("force_camera_clip -")
    for e in peds + ([veh] if veh else []) + ([aim_car] if aim_car else []) + ([aim_ped] if aim_ped else []) + ([obj] if obj else []):
        g.send(f"delete {e}")
    sys.exit(1 if fatal or (not a.survive and len(dead_at) < min(len(peds), a.presses)) else 0)


if __name__ == "__main__":
    main()
