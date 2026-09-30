#!/usr/bin/env python3
"""Check that the host can trigger and interrupt Trevor's fall speech through natives, recorded as speech_native.

  gta-re/speech_native.py

Needs a running gta-re session with the speech and fall specs loaded (gta-re/fall_rec.py loads them). Steps, each
printed with the recorder frame at which it was sent:
  1. PLAY_PAIN(ped, 1) standing on the ground (expect no line: drop < 3 m)
  2. Trevor frozen 30 m above Legion Square: PLAY_PAIN(ped, 1) (expect SUPER_HIGH_FALL), STOP_CURRENT_PLAYING_SPEECH
     after 0.5 s; PLAY_PAIN(ped, 1) again, PLAY_PAIN(ped, 31) after 0.5 s, STOP_PED_SPEAKING(ped, 1) after 1 s, then
     6 s for the scream to end by itself
  3. frozen 10 m up: PLAY_PAIN(ped, 1) (expect HIGH_FALL), after 0.5 s STOP_CURRENT_PLAYING_SPEECH and PLAY_PAIN(ped, 31)
     back to back (the host's landing sequence); then released to fall
  4. on the ground: PLAY_PED_AMBIENT_SPEECH_NATIVE(ped, context, SPEECH_PARAMS_FORCE) for NEAR_MISS_VEHICLE, DODGE,
     GET_UP_FROM_FALL and GENERIC_SHOCKED_HIGH, 3 s apart
Decode with gta-re/speech_rec.py data/recordings/gta/speech_native.
"""
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(REPO / "gta/harness"))
import boot  # noqa: E402
import ctl  # noqa: E402
import gtactl  # noqa: E402


def frame():
    return ctl.send("stats").split("frame=")[1].split()[0]


def step(what, cmd):
    print(frame(), what, gtactl.send(cmd)[:80], flush=True)


def hold_at(ped, height):
    x, y, z, h = boot.LOCATIONS["legion"]
    gtactl.send(f"tp {x} {y} {z + height} {h}", 60)
    gtactl.send(f"native FREEZE_ENTITY_POSITION v i:{ped} b:1")
    print(frame(), f"frozen at +{height} m:", gtactl.send("state")[:40], flush=True)
    ctl.send("wait_frames", "30")


def main():
    subprocess.run([sys.executable, str(REPO / "gta-re/session.py"), "reset"], check=True, capture_output=True)
    gtactl.send("god 1")
    ped = int(gtactl.send("native PLAYER_PED_ID i"))
    ctl.send("rec_start", "speech_native")
    ctl.send("wait_frames", "30")
    step("ground PLAY_PAIN 1", f"native PLAY_PAIN v i:{ped} i:1 f:0 i:0")
    ctl.send("wait_frames", "120")

    hold_at(ped, 30)
    step("PLAY_PAIN 1", f"native PLAY_PAIN v i:{ped} i:1 f:0 i:0")
    ctl.send("wait_frames", "30")
    step("STOP_CURRENT_PLAYING_SPEECH", f"native STOP_CURRENT_PLAYING_SPEECH v i:{ped}")
    ctl.send("wait_frames", "60")
    step("PLAY_PAIN 1", f"native PLAY_PAIN v i:{ped} i:1 f:0 i:0")
    ctl.send("wait_frames", "30")
    step("PLAY_PAIN 31", f"native PLAY_PAIN v i:{ped} i:31 f:0 i:0")
    ctl.send("wait_frames", "30")
    step("STOP_PED_SPEAKING", f"native STOP_PED_SPEAKING v i:{ped} b:1")
    ctl.send("wait_frames", "360", timeout=120)

    hold_at(ped, 10)
    step("PLAY_PAIN 1", f"native PLAY_PAIN v i:{ped} i:1 f:0 i:0")
    ctl.send("wait_frames", "30")
    step("STOP_CURRENT_PLAYING_SPEECH", f"native STOP_CURRENT_PLAYING_SPEECH v i:{ped}")
    step("PLAY_PAIN 31", f"native PLAY_PAIN v i:{ped} i:31 f:0 i:0")
    ctl.send("wait_frames", "120")

    gtactl.send(f"native FREEZE_ENTITY_POSITION v i:{ped} b:0")
    ctl.send("wait_frames", "240", timeout=120)

    for context in ("NEAR_MISS_VEHICLE", "DODGE", "GET_UP_FROM_FALL", "GENERIC_SHOCKED_HIGH"):
        step(context, f"native PLAY_PED_AMBIENT_SPEECH_NATIVE v i:{ped} s:{context} s:SPEECH_PARAMS_FORCE b:0")
        ctl.send("wait_frames", "180", timeout=120)
    print(frame(), "rec_stop", ctl.send("rec_stop"))
    gtactl.send("god 0")


if __name__ == "__main__":
    main()
