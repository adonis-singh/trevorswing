#!/usr/bin/env python3
"""Phase 1 demo video (GOAL step 8): Trevor traversing downtown in the host build, captured headless (run through
session.py; files go to $TS_SESSION_DIR). `demo_video.py [segment...]` runs the named segments in this order (default
all four); `demo_video.py render <session dir>` renders demo.mp4 again from demo.json.

Segments, each one continuous take:
  street      A on Legion Square, RT in the air: swing, release, reswing, release, landing
  air_zip     falling 30 m above the square: swing, swing jump, web zips (A taps), landing
  launch      demo_launch.py's inputs from 80 m above the square: swing, RT + LT point launch onto the plaza beam,
              perch, A: charge jump off it, landing
  truck       a flatbed driving in GTA traffic; Trevor in traversal mode drops from 6 m onto the point its bed reaches
              when he lands, and rides it on GTA physics after the grounded handback
Each segment runs twice and only the second run is marked: the first streams its route in (demo32-20261002-155415:
air_zip 86 of 500 frames over 30 ms at 20-50 m/s, the street none; a 37 ms frame doubles a clip's per-frame root turn).
The game's video (harness/capture.py on GTA's gamescope), audio (audio.py) and the plugin CSV run for the whole
session. demo.mp4 joins the segments with a title and the host state sequence each, GTA's audio, and a footer naming
the commit the plugin DLL was built from and the traversal in use (plugin status 'traversal', e.g. msm2air+standin while the stand-in drives the swing). demo.json holds the
marks, the host state sequence of each segment, the cut points and feelcheck's results per segment; the run
fails if a segment fails them or misses a state it is there to show (SHOWS). demo_sheet.png is the contact sheet.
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
import demo_launch
import feelcheck
import gtactl

ROOT = Path(__file__).resolve().parents[2]
SDIR = Path(os.environ.get("TS_SESSION_DIR", ROOT / "data/gta/demo_video"))
SDIR.mkdir(parents=True, exist_ok=True)
send, parse = gtactl.send, gtactl.parse
LX, LY, LZ = 170.0, -835.0, 31.0
AUDIO_LAG_US = 180_000  # GTA's audio behind its frames (gta/NOTES.md "Trevor's voice")
LATENCY_NS = 18_400_000  # capture latency on gamescope (docs/log/msm2-harness.md)
TITLES = {"street": "Swing down the street", "air_zip": "From the air: swing, swing jump, A (web zip)",
          "launch": "RT + LT: point launch", "truck": "Landing on a truck in traffic"}
# The host states each segment is there to show, in order (a subsequence of its state sequence).
SHOWS = {"street": ["jump", "swing", "swing_release", "swing", "swing_release", "gta"],
         "air_zip": ["swing", "swing_jump", "zip", "gta"],
         "launch": ["swing", "point_launch", "beam_idle", "jump", "gta"], "truck": ["fall", "gta"]}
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


def pad(seg: str, cmd: str, n: int) -> None:
    send(cmd)
    end = int(parse(send("ping"))["frame"]) + n
    while int(parse(send("ping"))["frame"]) < end:
        s = parse(send("swing"))["state"]
        if not seqs[seg] or seqs[seg][-1] != s:
            seqs[seg].append(s)
        time.sleep(0.01)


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
    # feelcheck's landing window: the segment runs on for LANDING_S after the hand-back
    t = time.time()
    while time.time() - t < feelcheck.LANDING_S + 0.2:
        st = parse(send("swing"))["state"]
        if seqs[seg][-1] != st:
            seqs[seg].append(st)
        time.sleep(0.02)
    return s


def street() -> None:
    # heading 146: the first jump finds an anchor (offline tse_game: jump 63, swing 82, release 286, swing 316, wall
    # run 392, jump 411, swing 474, swing 528, landed 810); at 200 it lands without one
    send(f"tp {LX} {LY} {LZ - 0.5} 146", 60)
    send("gamecam 0 0")
    frames(60)
    seqs["street"] = []
    mark("street")
    # On the ground A jumps (MSM2's ground states; RT alone stays GTA's), then RT in the air swings. MSM2's swing
    # floor holds the hero 3 m above the street until they pass under the anchor, about 100-190 frames from street
    # level (attach-port 04:08); RT is held past that so the arc rises.
    pad("street", "pad ly=1 buttons=A", 8)
    pad("street", "pad ly=1", 12)
    pad("street", "pad rt=1 ly=1", 204)
    pad("street", "pad ly=1", 30)
    pad("street", "pad rt=1 ly=1", 180)
    pad("street", "pad ly=1", 30)
    pad("street", "pad rt=1 ly=1", 180)
    until_grounded("street", "pad ly=0.5")
    frames(60)
    mark("street_end")


def air_zip() -> None:
    # heading 210: at 200 the line to the first anchor passes an oak's branches and MSM2's line-blocked rule
    # releases the swing at 110 frames (swing-host, demo27-20261002-111336)
    send(f"tp {LX} {LY} {LZ + 29} 210", 60)
    send("gamecam 0 0")
    seqs["air_zip"] = []
    mark("air_zip")
    frames(20)
    pad("air_zip", "pad rt=1 ly=1", 180)
    # the swing jump and web zip taps of MSM2's web_zip.pad (harness/pads/testset/make_pads.py): A for 8 frames
    # with RT still held, RT off; then A for 8 frames while airborne and not swinging. A tap during a zip's exit
    # jump does nothing, hence 60 frames between taps (offline tse_game: swing 50, swing jump 204, zips 305 and 365).
    pad("air_zip", "pad rt=1 ly=1 buttons=A", 8)
    pad("air_zip", "pad ly=1", 34)
    for _ in range(4):
        pad("air_zip", "pad ly=1 buttons=A", 8)
        pad("air_zip", "pad ly=1", 52)
    until_grounded("air_zip", "pad ly=0.3")
    frames(60)
    mark("air_zip_end")


def launch() -> None:
    send(demo_launch.START, 60)
    send("gamecam 0 0")
    seqs["launch"] = []
    mark("launch")
    for cmd, n, _ in demo_launch.PULSE:
        pad("launch", cmd, n)
    # The launch lands on the plaza beam (183.82,-868.31,42.06) and perches (handplant_toperch, beam_idle); an A tap
    # from the perch with the stick forward jumps off it (perch_jump), and the fall lands on the plaza. Without the
    # stick perch_jump goes straight up and lands back on the beam (demo28-20261002-115307).
    send("pad off")
    t = time.time()
    while (s := parse(send("swing"))["state"]) != "beam_idle":
        if seqs["launch"][-1] != s:
            seqs["launch"].append(s)
        assert time.time() - t < 10, ("launch: no perch", seqs["launch"])
        time.sleep(0.02)
    seqs["launch"].append(s)
    frames(60)
    pad("launch", "pad ly=1 buttons=A", 8)
    pad("launch", "pad ly=1", 30)
    until_grounded("launch", "pad off")
    frames(60)
    mark("launch_end")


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
    # The drop enters Fall with the truck's velocity, which MSM2's air motion slows, so Trevor falls behind the truck:
    # from 6 m by 0.33 s x its speed (demo15-20261001-223147: dropped at -0.57 at 13.7 m/s, landed on the bed at
    # -5.06); he drops that far ahead of the bed middle (-3.0 m). From 6 m: from 4 m the host exits grounded on the
    # first frame at every offset (truckprobe-20261001-222737).
    speed = float(send(f"native GET_ENTITY_SPEED f i:{veh}"))
    send(f"swing_drop {veh} 0 {-3.0 + 0.33 * speed:.2f} 6")
    # The segment starts after the drop's first frame, on which the root bone still has the streaming spot's pose
    # (demo26-20261002-094357: 74 + 104 deg steps at 3070-3071, <= 3.4 deg from 3072).
    frames(3)
    mark("truck")
    until_grounded("truck", "pad off")
    frames(30)
    rel = parse(send(f"relpos {veh}"))
    local, vel, evel = gtactl.vec(rel["local"]), gtactl.vec(rel["vel"]), gtactl.vec(rel["evel"])
    print("truck landing", rel, flush=True)
    assert abs(local[0]) < 1.5 and abs(local[1]) < 5 and local[2] > 0.5, ("not on the truck", rel)
    assert sum((a - b) ** 2 for a, b in zip(vel, evel)) ** 0.5 < 2, ("not riding the truck", rel)
    t = time.time()
    while time.time() - t < 6:
        time.sleep(0.1)
    mark("truck_end")
    send(f"delete {drv}")
    send(f"delete {veh}")


def render(sdir: Path, meta: dict) -> list[dict]:
    """Segment windows in video frames and audio seconds, then demo.mp4."""
    vf = [(int(r["video_frame"]), int(r["mono_ns"])) for r in csv.DictReader(open(sdir / "demo_frames.csv"))]
    (m0, r0), (m1, r1) = meta["clocks_mono_raw_ns"][0], meta["clocks_mono_raw_ns"][-1]
    mono_minus_raw = ((m0 - r0) + (m1 - r1)) // 2
    wav = meta["audio"]
    by = {m["name"]: m for m in meta["marks"]}
    cuts, parts = [], []
    esc = lambda t: t.replace(":", "\\:")  # noqa: E731  drawtext splits its options on ':'
    footer = esc(f"GTA V host build {meta['commit']}, traversal {meta['traversal']}")
    font = "fontcolor=white:box=1:boxcolor=black@0.5"
    font2 = font.replace("fontcolor=white", "fontcolor=yellow")
    segs = list(meta["states"])
    for k, seg in enumerate(segs):
        a, b = by[seg]["qpc_us"], by[seg + "_end"]["qpc_us"]
        raw = [q - wav["offset_us"] for q in (a, b)]
        mono = [r * 1000 + mono_minus_raw + LATENCY_NS for r in raw]
        v0 = min(vf, key=lambda v: abs(v[1] - mono[0]))[0]
        v1 = min(vf, key=lambda v: abs(v[1] - mono[1]))[0]
        t0, t1 = [(r - wav["start_raw_us"] + AUDIO_LAG_US) / 1e6 for r in raw]
        cuts.append({"segment": seg, "video_frames": [v0, v1], "audio_s": [round(t0, 3), round(t1, 3)]})
        parts.append(f"[0:v]trim=start_frame={v0}:end_frame={v1},setpts=PTS-STARTPTS,fps=60,"
                     f"drawtext=text='{esc(TITLES[seg])}':fontsize=40:x=40:y=40:enable='lt(t,2.5)':{font},"
                     f"drawtext=text='{esc(' > '.join(meta['states'][seg]))}':fontsize=24:x=40:y=100:enable='lt(t,4)':{font2},"
                     f"drawtext=text='{footer}':fontsize=20:x=20:y=h-36:{font}[v{k}];"
                     f"[1:a]atrim=start={t0}:end={t0 + (v1 - v0) / 60},asetpts=PTS-STARTPTS[a{k}];")
    n = len(segs)
    fc = "".join(parts) + "".join(f"[v{k}][a{k}]" for k in range(n)) + f"concat=n={n}:v=1:a=1[v][a]"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(sdir / "demo.mkv"), "-i", str(sdir / "demo.wav"),
                    "-filter_complex", fc, "-map", "[v]", "-map", "[a]", "-c:v", "libx264", "-crf", "18",
                    "-c:a", "aac", "-b:a", "192k", str(sdir / "demo.mp4")], check=True)
    return cuts


def main(segments: list[str]) -> None:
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
            for seg in segments:
                n = len(marks)
                SEGMENTS[seg]()
                del marks[n:]
                SEGMENTS[seg]()
        send("log off")
        clocks.append((time.clock_gettime_ns(time.CLOCK_MONOTONIC), time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW)))
    finally:
        cap.send_signal(signal.SIGINT)
        cap.wait(60)
    for f in ("demo.csv", "demo_bones.csv", "demo_world.csv"):
        os.replace(gtactl.CTL / f, SDIR / f)
    meta = {"commit": commit, "traversal": parse(send("swing"))["traversal"], "marks": marks, "states": seqs,
            "clocks_mono_raw_ns": clocks, "audio": json.loads((SDIR / "demo.wav.json").read_text())}
    (SDIR / "demo.json").write_text(json.dumps(meta, indent=1))
    for seg, seq in seqs.items():
        print(seg, " ".join(seq))
    rerender(SDIR)


SEGMENTS = {"street": street, "air_zip": air_zip, "launch": launch, "truck": truck}


def rerender(sdir: Path) -> None:
    """demo.mp4, demo_sheet.png and the user's failure checks per segment (feelcheck); exits 1 if one fails."""
    meta = json.loads((sdir / "demo.json").read_text())
    meta["cuts"] = render(sdir, meta)
    feelcheck.contact_sheet(sdir / "demo.mp4", sum(c["video_frames"][1] - c["video_frames"][0] for c in meta["cuts"]),
                            sdir / "demo_sheet.png")
    rows, yaw = feelcheck.load(sdir / "demo")
    by = {m["name"]: m["frame"] for m in meta["marks"]}
    meta["checks"] = {seg: feelcheck.checks(rows, yaw, [f for f in range(by[seg], by[seg + "_end"]) if f in rows])
                      for seg in meta["states"]}
    for seg, c in meta["checks"].items():
        seq, i, c["states_missing"] = meta["states"][seg], 0, []
        for s in SHOWS[seg]:
            if s in seq[i:]:
                i += seq[i:].index(s) + 1
            else:
                c["states_missing"].append(s)
        c["pass"] = c["pass"] and not c["states_missing"]
    (sdir / "demo.json").write_text(json.dumps(meta, indent=1))
    for seg, c in meta["checks"].items():
        print("checks", seg, json.dumps(c))
    print("wrote", sdir / "demo.mp4", sdir / "demo_sheet.png")
    if not all(c["pass"] for c in meta["checks"].values()):
        sys.exit(1)


if __name__ == "__main__":
    if sys.argv[1:2] == ["render"]:
        rerender(Path(sys.argv[2]))
    else:
        main(sys.argv[1:] or list(SEGMENTS))
