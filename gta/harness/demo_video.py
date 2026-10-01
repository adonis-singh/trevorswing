#!/usr/bin/env python3
"""Phase 1 demo video (GOAL step 8): Trevor traversing downtown in the host build, captured headless (run through
session.py; files go to $TS_SESSION_DIR).

Segments, each one continuous take:
  street      RT on Legion Square: jump into a swing, release, reswing twice, landing
  zip_launch  falling 30 m above the square: swing, release, reswing, swing jump, zip, point launch, landing
  truck       a flatbed driving in GTA traffic; Trevor in traversal mode drops from 4 m onto the point its bed reaches
              when he lands, and rides it on GTA physics after the grounded handback
The game's video (harness/capture.py on GTA's gamescope), audio (audio.py) and the plugin CSV run for the whole
session. demo.mp4 joins the segments with a title and the host state sequence each, GTA's audio, and a footer naming
the commit the plugin DLL was built from and the traversal in use (plugin status 'traversal', e.g. msm2air+standin while the stand-in drives the swing). demo.json holds the
marks, the host state sequence of each segment and the cut points.
"""
import csv
import json
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

import audio
import gtactl

ROOT = Path(__file__).resolve().parents[2]
SDIR = Path(os.environ.get("TS_SESSION_DIR", ROOT / "data/gta/demo_video"))
SDIR.mkdir(parents=True, exist_ok=True)
send, parse = gtactl.send, gtactl.parse
LX, LY, LZ = 170.0, -835.0, 31.0
AUDIO_LAG_US = 180_000  # GTA's audio behind its frames (gta/NOTES.md "Trevor's voice")
LATENCY_NS = 18_400_000  # capture latency on gamescope (docs/log/msm2-harness.md)
TITLES = {"street": "Swing down the street", "zip_launch": "From the air: swing, A (zip), Y (point launch)",
          "truck": "Landing on a truck in traffic"}
marks: list[dict] = []
seqs: dict[str, list[str]] = {}


def frames(n: int) -> None:
    start = int(parse(send("ping"))["frame"])
    while int(parse(send("ping"))["frame"]) < start + n:
        time.sleep(0.01)


def mark(name: str) -> None:
    r = parse(send("ping"))
    marks.append({"name": name, "frame": int(r["frame"]), "qpc_us": int(r["qpc_us"])})
    print("mark", marks[-1], flush=True)


def pad(seg: str, cmd: str, secs: float) -> None:
    send(cmd)
    t = time.time()
    while time.time() - t < secs:
        s = parse(send("swing"))["state"]
        if not seqs[seg] or seqs[seg][-1] != s:
            seqs[seg].append(s)
        time.sleep(0.02)


def press(seg: str, button: str, rt: float, secs: float) -> None:
    send(f"pad rt={rt} ly=1 buttons={button}")
    frames(3)
    pad(seg, f"pad rt={rt} ly=1", secs)


def until_grounded(seg: str, cmd: str) -> dict:
    send(cmd)
    t = time.time()
    while time.time() - t < 20:
        s = parse(send("swing"))
        if not seqs[seg] or seqs[seg][-1] != s["state"]:
            seqs[seg].append(s["state"])
        if s["active"] == "0":
            break
        time.sleep(0.02)
    send("pad off")
    assert s["active"] == "0" and s["last_exit"] == "grounded", (seg, s)
    return s


def street() -> None:
    send(f"tp {LX} {LY} {LZ - 0.5} 200", 60)
    frames(60)
    seqs["street"] = []
    mark("street")
    # MSM2's swing floor holds the hero 3 m above the street until they pass under the anchor, about 100-190
    # frames from street level (attach-port 04:08); RT is held past that so the arc rises.
    pad("street", "pad rt=1 ly=1", 3.4)
    pad("street", "pad ly=1", 0.5)
    pad("street", "pad rt=1 ly=1", 3.0)
    pad("street", "pad ly=1", 0.5)
    pad("street", "pad rt=1 ly=1", 3.0)
    until_grounded("street", "pad ly=0.5")
    frames(60)
    mark("street_end")


def zip_launch() -> None:
    send(f"tp {LX} {LY} {LZ + 29} 200", 60)
    seqs["zip_launch"] = []
    mark("zip_launch")
    frames(20)
    pad("zip_launch", "pad rt=1 ly=1", 3.0)
    pad("zip_launch", "pad ly=1", 0.4)
    pad("zip_launch", "pad rt=1 ly=1", 2.5)
    press("zip_launch", "A", 1, 0.1)
    pad("zip_launch", "pad ly=1", 0.3)  # RT released, else the air check reswings
    press("zip_launch", "A", 0, 0.8)
    press("zip_launch", "Y", 0, 1.5)
    until_grounded("zip_launch", "pad ly=0.3")
    frames(60)
    mark("zip_launch_end")


def truck() -> None:
    road = parse(send(f"road {LX + 40} {LY + 40} {LZ}"))
    rp, rh = gtactl.vec(road["pos"]), float(road["heading"])
    veh = int(parse(send(f"spawn_vehicle flatbed {rp[0]} {rp[1]} {rp[2] + 1} {rh}"))["vehicle"])
    drv = int(parse(send(f"spawn_ped_in_vehicle s_m_m_trucker_01 {veh} -1"))["ped"])
    send(f"native SET_PED_KEEP_TASK v i:{drv} b:1")
    send(f"native SET_BLOCKING_OF_NON_TEMPORARY_EVENTS v i:{drv} b:1")
    send(f"native TASK_VEHICLE_DRIVE_WANDER v i:{drv} i:{veh} f:14 i:1074528293")
    send(f"native SET_VEHICLE_FORWARD_SPEED v i:{veh} f:12")
    send(f"tp {rp[0]} {rp[1]} {rp[2] + 30} 0", 60)  # stream the area; the truck keeps driving
    time.sleep(2)
    send(f"native SET_VEHICLE_FORWARD_SPEED v i:{veh} f:12")
    seqs["truck"] = []
    mark("truck")
    # MSM2's air motion stops the truck's horizontal velocity within ~20 frames (no moving platforms in MSM2), so
    # Trevor drops ahead of the bed (-2.5 m) by what the truck covers in the 1.35 s jump less his 1.9 m drift
    # (demo5-20261001-045008).
    send(f"swing_drop {veh} 0 11.8 4")
    until_grounded("truck", "pad off")
    t = time.time()
    while time.time() - t < 6:
        time.sleep(0.1)
    mark("truck_end")
    send(f"delete {drv}")
    send(f"delete {veh}")


def render(meta: dict) -> list[dict]:
    """Segment windows in video frames and audio seconds, then demo.mp4."""
    vf = [(int(r["video_frame"]), int(r["mono_ns"])) for r in csv.DictReader(open(SDIR / "demo_frames.csv"))]
    (m0, r0), (m1, r1) = meta["clocks_mono_raw_ns"][0], meta["clocks_mono_raw_ns"][-1]
    mono_minus_raw = ((m0 - r0) + (m1 - r1)) // 2
    wav = meta["audio"]
    by = {m["name"]: m for m in marks}
    cuts, parts = [], []
    footer = (f"GTA V host build {meta['commit']}, traversal {meta['traversal']}").replace(":", " ")
    font2 = font.replace("fontcolor=white", "fontcolor=yellow")
    font = "fontcolor=white:box=1:boxcolor=black@0.5"
    for k, seg in enumerate(TITLES):
        a, b = by[seg]["qpc_us"], by[seg + "_end"]["qpc_us"]
        raw = [q - wav["offset_us"] for q in (a, b)]
        mono = [r * 1000 + mono_minus_raw + LATENCY_NS for r in raw]
        v0 = min(vf, key=lambda v: abs(v[1] - mono[0]))[0]
        v1 = min(vf, key=lambda v: abs(v[1] - mono[1]))[0]
        t0, t1 = [(r - wav["start_raw_us"] + AUDIO_LAG_US) / 1e6 for r in raw]
        cuts.append({"segment": seg, "video_frames": [v0, v1], "audio_s": [round(t0, 3), round(t1, 3)]})
        parts.append(f"[0:v]trim=start_frame={v0}:end_frame={v1},setpts=PTS-STARTPTS,fps=60,"
                     f"drawtext=text='{TITLES[seg]}':fontsize=40:x=40:y=40:enable='lt(t,2.5)':{font},"
                     f"drawtext=text='{' > '.join(meta['states'][seg])}':fontsize=24:x=40:y=100:enable='lt(t,4)':{font2},"
                     f"drawtext=text='{footer}':fontsize=20:x=20:y=h-36:{font}[v{k}];"
                     f"[1:a]atrim=start={t0}:end={t0 + (v1 - v0) / 60},asetpts=PTS-STARTPTS[a{k}];")
    n = len(TITLES)
    fc = "".join(parts) + "".join(f"[v{k}][a{k}]" for k in range(n)) + f"concat=n={n}:v=1:a=1[v][a]"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(SDIR / "demo.mkv"), "-i", str(SDIR / "demo.wav"),
                    "-filter_complex", fc, "-map", "[v]", "-map", "[a]", "-c:v", "libx264", "-crf", "18",
                    "-c:a", "aac", "-b:a", "192k", str(SDIR / "demo.mp4")], check=True)
    return cuts


def main() -> None:
    send("swing 1")
    send("god 1")
    send("wanted 0")
    send("maxwanted 0")
    send("hud 0")
    send(f"tp {LX} {LY} {LZ + 1} 200", 60)
    commit = (ROOT / "gta/plugin/build/commit").read_text().strip()
    gs = subprocess.run([str(ROOT / "gta/harness/gta.sh"), "pid"], check=True, capture_output=True, text=True).stdout.strip()
    cap = subprocess.Popen([sys.executable, str(ROOT / "harness/capture.py"), gs, str(SDIR / "demo.mkv"),
                            str(SDIR / "demo_frames.csv")], stdout=subprocess.PIPE, text=True)
    try:
        assert cap.stdout.readline().strip() == "capturing"
        clocks = [(time.clock_gettime_ns(time.CLOCK_MONOTONIC), time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW))]
        send("log demo")
        with audio.Recorder(SDIR / "demo.wav"):
            street()
            zip_launch()
            truck()
        send("log off")
        clocks.append((time.clock_gettime_ns(time.CLOCK_MONOTONIC), time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW)))
    finally:
        cap.send_signal(signal.SIGINT)
        cap.wait(60)
    os.replace(ROOT / "data/gta/ctl/demo.csv", SDIR / "demo.csv")
    meta = {"commit": commit, "traversal": parse(send("swing"))["traversal"], "marks": marks, "states": seqs,
            "clocks_mono_raw_ns": clocks, "audio": json.loads((SDIR / "demo.wav.json").read_text())}
    meta["cuts"] = render(meta)
    (SDIR / "demo.json").write_text(json.dumps(meta, indent=1))
    for seg, seq in seqs.items():
        print(seg, " ".join(seq))
    print("wrote", SDIR / "demo.mp4")


if __name__ == "__main__":
    main()
