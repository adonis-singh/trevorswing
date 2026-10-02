#!/usr/bin/env python3
"""engine-traffic's GTA recording session (gta-re/session.py start/reset/stop under the gta5 lock owner engine-traffic):
loads frame.spec, traffic_ai.spec and population.spec, teleports Trevor to Legion Square with the wanted level held at 0,
waits for the ambient population, records SECONDS of traffic with the pad neutral as data/recordings/gta/<name>, then
runs one held pass per stimulus: the stimulus (STIMULI: shot, explosion and fire first clear the vehicles within CLEAR m
of the player, so the population creates vehicles in the calls held next; peds react to the event), CLEAR_WAIT frames,
then it holds the main thread in the next recorded vehicle population call, then in the next ped population call,
the next recorded ped AI update of a ped with an event response task tree (REACTING) and the next vehicle creation (factory 0xed0680), then a job worker in the next
recorded driving controls step (0xf79a50), each of which first writes the game's memory at its entry (the hook's hold
with a path: dump_memory with every other thread suspended) to <name>/held/<hook>.<seq>.bin, which tse_traffic_replay
runs the calls on, and lets the game run 5 s after each (GTA stops answering 40-70 s after its main thread stops; a
dump holds it ~31 s). The recording stops after the last held call has returned (its post dumps).

  python3 engine/tools/traffic/gta_traffic_session.py <name> [seconds (90)] [stimuli (shot,shot,shot)]
"""
import os
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
import session  # noqa: E402  (gta-re's; before ctl, which puts gta/harness and its session.py first on the path)
import ctl  # noqa: E402
import gtactl  # noqa: E402
import boot  # noqa: E402

OWNER = "engine-traffic"
CLEAR, CLEAR_WAIT = 150, 30
PISTOL = 0x1B06D571


def clear(x, y, z):
    print("clear", gtactl.send(f"native CLEAR_AREA_OF_VEHICLES v f:{x} f:{y} f:{z} f:{CLEAR} b:0 b:0 b:0 b:0 b:0 b:0 i:0"),
          flush=True)


def shot(ped, x, y, z):
    """The player fires an audible pistol shot into the air."""
    clear(x, y, z)
    print("shot", gtactl.send(f"native SHOOT_SINGLE_BULLET_BETWEEN_COORDS v f:{x + 2} f:{y} f:{z + 1} f:{x + 2} "
                              f"f:{y + 1} f:{z + 20} i:0 b:1 u:{PISTOL} i:{ped} b:1 b:0 f:-1"), flush=True)


def explosion(ped, x, y, z):
    """A grenade explosion 10 m away and 8 m up, audible and visible, no damage and no camera shake."""
    clear(x, y, z)
    print("explosion", gtactl.send(f"native ADD_EXPLOSION v f:{x + 10} f:{y} f:{z + 8} i:0 f:0 b:1 b:0 f:0 b:1"), flush=True)


def fire(ped, x, y, z):
    """A script fire 8 m away (5 children, not a gas fire)."""
    clear(x, y, z)
    print("fire", gtactl.send(f"native START_SCRIPT_FIRE i f:{x + 8} f:{y} f:{z - 1} i:5 b:0"), flush=True)


def road(ped, x, y, z):
    """The player stands on the nearest road with its traffic (no clear): drivers brake and steer around him."""
    r = gtactl.send(f"road {x} {y} {z}")
    px, py, pz = r.split()[0].split("=")[1].split(",")
    print("road", r, gtactl.send(f"native SET_ENTITY_COORDS v i:{ped} f:{px} f:{py} f:{float(pz) + 0.5} b:0 b:0 b:0 b:0"),
          flush=True)
    ctl.send("wait_frames", "60", timeout=60)


STIMULI = {"shot": shot, "explosion": explosion, "fire": fire, "road": road}
REACTING = "if [[[rcx+0x10a0]+0x370]+0x30]"  # the ped's intelligence +0x370: task trees by priority, +0x30 event response


def main(name, seconds, stimuli):
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    try:
        subprocess.run([str(REPO / "gta/plugin/tools/build.sh")], check=True)
        session.start(False)
        for s in ("frame", "traffic_ai", "population"):
            print(s, ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec")), flush=True)
        print("maxwanted 0 ->", gtactl.send("maxwanted 0"), flush=True)
        session.reset()
        print("wanted 0 ->", gtactl.send("wanted 0"), flush=True)
        ped = gtactl.send("native PLAYER_PED_ID i").split()[-1].split("=")[-1]
        ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
        ctl.send("wait_frames", "600", timeout=120)
        print("rec_start", ctl.send("rec_start", name), flush=True)
        ctl.send("wait_frames", str(30 * seconds), timeout=30 + 4 * seconds)
        held = REPO / f"data/recordings/gta/{name}/held"
        held.mkdir()
        for kind in stimuli:
            ctl.send("wait_frames", "300", timeout=120)
            x, y, z, _ = boot.LOCATIONS["legion"]
            STIMULI[kind](ped, x, y, z)
            ctl.send("wait_frames", str(CLEAR_WAIT), timeout=60)
            for hook in ("veh_population", "ped_population", "ped_ai", "veh_create", "veh_controls"):
                r = ctl.send("hold", hook, str(held / f"{hook}.bin"), *([REACTING] if hook == "ped_ai" else []), timeout=600)
                print("hold", hook, r, flush=True)
                (held / f"{hook}.bin").rename(held / f"{hook}.{r.split()[1]}.bin")
                ctl.send("release")
        print("rec_stop", ctl.send("rec_stop", timeout=300), flush=True)
        print("stats", ctl.send("stats"), flush=True)
    finally:
        session.stop()


if __name__ == "__main__":
    lock = [sys.executable, str(REPO / "gta/harness/gtalock.py")]
    if subprocess.run(lock + ["require"], env=dict(os.environ, GTA_OWNER=OWNER)).returncode != 0:
        subprocess.run(lock + ["lock", OWNER], check=True)
    main(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 90,
         sys.argv[3].split(",") if len(sys.argv) > 3 else ["shot"] * 3)
