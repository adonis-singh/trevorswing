#!/usr/bin/env python3
"""A whole NM agent life as consecutive held calls for tse_nm_replay (docs/re-gta/euphoria.md): under the gta5 lock,
boots GTA with the TrevorSwingRE hook, loads the frame, euphoria and simulator specs, sets up a scenario at Legion
Square, holds the activation 0x2114060 its trigger starts, then holds every call of the message post 0x2112c50, the
pre-step 0x2116e00, the step 0x2116fd0 and the simulator step 0x1080ae0 after it, back to back (the game stays held
and frozen between them), until the engine has no active character. Each call is captured (engine/tools/gta_held_step.py) into
data/recordings/gta/nm_life_<scenario>/<nnn>, the activation as 000. Then it stops the game.

Scenarios (Trevor invincible, wanted level off):
  fall   Trevor dropped 25.5 m (smartFall, catchFall, bodyFoetal, bodyWrithe, bodyRollUp)
  relax  a pedestrian 3 m in front of Trevor, SET_PED_TO_RAGDOLL type 0 for 1 s (no behaviour)
  car    the pedestrian hit by a driverless car pushed at 12 m/s from 7 m to its side (dynamicBalancer,
         braceForImpact, staggerFall, balancerCollisionsReaction, bodyRollUp, rollDownStairs, headLook, catchFall,
         spineTwist, fallOverWall, grab, smartFall)
  shot   the pedestrian shot in the thigh with a pistol (5 damage) from 2 m (dynamicBalancer, shot, bodyBalance,
         armsWindmillAdaptive, balancerCollisionsReaction, headLook, spineTwist, catchFall, animPose)
  stun   the pedestrian shot with the stun gun from 2 m
  fire   the pedestrian set on fire (START_ENTITY_FIRE)
  high   the pedestrian placed 40 m above the street
  armed  the pedestrian given a pistol, then shot in the thigh like shot
  low    the pedestrian at 110 health, then shot in the thigh like shot
  blast  a grenade explosion 5 m beyond the pedestrian
  msg_<message>  the pedestrian ragdolled under script control (SET_PED_TO_RAGDOLL type 1), then sent the NM message
         (CREATE_NM_MESSAGE with its id, gta-re/nm_tables.py messages; GIVE_PED_NM_MESSAGE), e.g. msg_injuredOnGround

  python3 engine/tools/gta_nm_session.py <scenario> <tse_nm_replay binary>

Exit code 3 if another agent holds the lock.
"""
import math
import os
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(REPO / "engine/tools"))
import boot  # noqa: E402
import ctl  # noqa: E402
import gta_held_step  # noqa: E402
import gtactl  # noqa: E402
import nm_tables  # noqa: E402
import session  # noqa: E402

OWNER = "euphoria"
CALLS = "nm_post,nm_prestep,nm_step,sim_step"
MAX_CALLS = 900  # in the fall the agent is active for 13 frames: 67 calls
ACTIVE = "[img+0x4f45dd8]+0x1b8"  # engine: active character count (u32)
PED_MODEL = "a_m_y_business_01"
CAR_MODEL = "blista"
PISTOL = 0x1B06D571
STUNGUN = 0x3656C8C1


def active_count():
    return int.from_bytes(bytes.fromhex(ctl.send("peek", ACTIVE, "4").split()[2]), "little")


def send(command):
    reply = gtactl.send(command, 60)
    print(command, "->", reply[:100], flush=True)
    return reply


def post(command):
    """The trigger's command: its effect can come in the frame that runs it, before the plugin replies, and the hook
    then holds the game."""
    print(command, flush=True)
    gtactl.post(command)


def spawn(what, model, p, heading):
    return int(send(f"spawn_{what} {model} {p[0]} {p[1]} {p[2]} {heading}").split("=")[1])


def scenario(name):
    """Sets the scenario up; returns its trigger."""
    x, y, z, h = boot.LOCATIONS["legion"]
    fwd = (-math.sin(math.radians(h)), math.cos(math.radians(h)))
    right = (fwd[1], -fwd[0])
    if name == "fall":
        send("ragdoll 1")
        return lambda: post(f"tp {x} {y} {z + 25.5} {h}")
    ped_at = (x + 3 * fwd[0], y + 3 * fwd[1], z)
    ped = spawn("ped", PED_MODEL, ped_at, h + 180)
    ctl.send("wait_frames", "60")
    if name == "relax":
        return lambda: post(f"native SET_PED_TO_RAGDOLL b i:{ped} i:1000 i:1000 i:0 b:0 b:0 b:0")
    if name == "car":
        car = spawn("vehicle", CAR_MODEL, (ped_at[0] + 7 * right[0], ped_at[1] + 7 * right[1], z + 0.5), h + 90)
        ctl.send("wait_frames", "60")
        return lambda: post(f"native SET_VEHICLE_FORWARD_SPEED v i:{car} f:12")
    if name == "fire":
        return lambda: post(f"native START_ENTITY_FIRE i i:{ped}")
    if name == "high":
        return lambda: post(f"native SET_ENTITY_COORDS v i:{ped} f:{ped_at[0]} f:{ped_at[1]} f:{z + 40} b:0 b:0 b:0 b:1")
    if name.startswith("msg_"):
        message = next(m[0] for m in nm_tables.messages() if m[1] == name[4:])
        return lambda: (post(f"native SET_PED_TO_RAGDOLL b i:{ped} i:4000 i:5000 i:1 b:1 b:1 b:0"),
                        post(f"native CREATE_NM_MESSAGE v b:1 i:{message}"), post(f"native GIVE_PED_NM_MESSAGE v i:{ped}"))
    if name == "blast":
        at = (ped_at[0] + 5 * fwd[0], ped_at[1] + 5 * fwd[1], z)
        return lambda: post(f"native ADD_EXPLOSION v f:{at[0]} f:{at[1]} f:{at[2]} i:0 f:1 b:1 b:0 f:0 b:0")
    if name == "armed":
        send(f"native GIVE_WEAPON_TO_PED v i:{ped} u:{PISTOL} i:50 b:0 b:1")
        ctl.send("wait_frames", "30")
    if name == "low":
        send(f"native SET_ENTITY_HEALTH v i:{ped} i:110 i:0")
        ctl.send("wait_frames", "30")
    if name in ("shot", "stun", "armed", "low"):
        hit = (ped_at[0], ped_at[1], z - 0.4)
        src = (hit[0] + 2 * right[0], hit[1] + 2 * right[1], hit[2])
        weapon, damage = (STUNGUN, 0) if name == "stun" else (PISTOL, 5)
        return lambda: post(f"native SHOOT_SINGLE_BULLET_BETWEEN_COORDS v f:{src[0]} f:{src[1]} f:{src[2]} "
                            f"f:{hit[0]} f:{hit[1]} f:{hit[2]} i:{damage} b:1 u:{weapon} i:0 b:1 b:0 f:-1")
    raise SystemExit(f"unknown scenario {name}")


def main(name, replay):
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    life = REPO / f"data/recordings/gta/nm_life_{name}"
    try:
        session.start(False)
        for s in ("frame", "euphoria", "simulator"):
            ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec"))
        session.reset()
        send("god 1")
        send("maxwanted 0")
        ctl.send("wait_frames", "60")
        trigger = scenario(name)
        shutil.rmtree(life, ignore_errors=True)
        gta_held_step.capture(life / "000", "nm_activate", replay, trigger, keep=True)
        for k in range(1, MAX_CALLS):
            gta_held_step.capture(life / f"{k:03d}", CALLS, replay, keep=True)
            if not active_count():
                break
        else:
            raise RuntimeError(f"the agent is still active after {MAX_CALLS} calls")
        ctl.send("release")
        print("state:", gtactl.send("state")[:160], flush=True)
    finally:
        session.stop()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    if subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER]).returncode != 0:
        sys.exit(3)
    main(sys.argv[1], Path(sys.argv[2]).resolve())
