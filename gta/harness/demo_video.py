#!/usr/bin/env python3
"""Phase 1 demo video (GOAL step 8): Trevor traversing downtown in the host build, captured headless (run through
session.py; files go to $TS_SESSION_DIR). `demo_video.py [segment...]` runs the named segments in this order (default
all three); `demo_video.py render <session dir>` renders demo.mp4 again from demo.json.

Segments, each one continuous take:
  street      A on Legion Square, RT in the air: swing, release, reswing, release, landing
  air_zip     falling 30 m above the square: swing, swing jump, web zips (A taps), landing
  launch      demo_launch.py's inputs from 80 m above the square: swing, RT + LT point launch onto the plaza beam,
              perch, A: charge jump off it, landing
Each segment runs twice and only the second run is marked: the first streams its route in (demo32-20261002-155415:
air_zip 86 of 500 frames over 30 ms at 20-50 m/s, the street none; a 37 ms frame doubles a clip's per-frame root turn).
The game's video (harness/capture.py on GTA's gamescope), audio (audio.py) and the plugin CSV run for the whole
session. demo.mp4 joins the segments with a title and the host state sequence each, GTA's audio, and a footer naming
the commit the plugin DLL was built from and the traversal in use (plugin status 'traversal', e.g. msm2air+standin while the stand-in drives the swing). demo.json holds the
marks, the host state sequence of each segment, the cut points and feelcheck's results per segment; the run
fails if a segment fails them, misses a state it is there to show (SHOWS) or lacks a passing MSM2 side-by-side
(REFERENCES). demo_sheet.png is the contact sheet.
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
          "launch": "RT + LT: point launch"}
# The host states each segment is there to show, in order (a subsequence of its state sequence).
SHOWS = {"street": ["jump", "swing", "swing_release", "swing", "swing_release", "gta"],
         "air_zip": ["swing", "swing_jump", "zip", "gta"],
         "launch": ["swing", "point_launch", "beam_idle", "jump", "gta"]}
# The MSM2 side-by-sides (sbs_host.py configs) behind each segment (user 13:05 rule c): a segment fails unless the
# newest render of each passes its checks and sbs_diff and every hosted state it plays is in one of them.
REFERENCES = {"street": ["peter_fall_rt140", "peter_wallrun_up", "peter_wallrun_side"], "air_zip": ["peter_jump_zips"], "launch": ["peter_swing_launch", "peter_charge_jump"]}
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


def landed(seg: str) -> bool:
    return seqs[seg][-1] == "gta" and any(x != "gta" for x in seqs[seg])


def pad(seg: str, cmd: str, n: int) -> None:
    """Holds cmd for n frames, or until Trevor has landed (back in GTA after a hosted state): the rest of the script
    is for the air, and on the ground it only shows him standing (demo34 street: 5 s) or jumps on A (demo36)."""
    if seqs[seg] and landed(seg):
        return
    send(cmd)
    end = int(parse(send("ping"))["frame"]) + n
    while int(parse(send("ping"))["frame"]) < end:
        s = parse(send("swing"))["state"]
        if not seqs[seg] or seqs[seg][-1] != s:
            seqs[seg].append(s)
        if landed(seg):
            return
        time.sleep(0.01)


def until_grounded(seg: str, cmd: str) -> dict:
    send("pad off" if landed(seg) else cmd)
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
    # heading 64, the middle of 60-66 where offline tse_game (2bcf805c) plays jump 6, swing 32, release 199, swing 234,
    # release 247, swing 273, swing jump 439, landed 645 with no wall run; at 146 the route ends on a bent wall whose
    # AnimToWallRun entry turns the hero 63 deg in one frame (MSM2's logic there, swing-port 23:29)
    send(f"tp {LX} {LY} {LZ - 0.5} 64", 60)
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
    mark("launch_end")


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


SEGMENTS = {"street": street, "air_zip": air_zip, "launch": launch}


def references(sessions: Path, seg: str, seq: list[str]) -> dict:
    """The newest MSM2 render of each of seg's REFERENCES (session dirs end in YYYYMMDD-HHMMSS), whether it passes,
    and the hosted states of seq that none of the passing ones plays."""
    out, covered = {"sbs": []}, set()
    for cfg in REFERENCES[seg]:
        runs = sorted(sessions.glob(f"*/sbs_{cfg}_render.json"), key=lambda p: p.parent.name[-15:])
        if not runs:
            out["sbs"].append({"config": cfg, "session": None, "pass": False})
            continue
        info = json.loads(runs[-1].read_text())
        ok = info["checks"]["pass"] and info["sbs_diff"]["pass"]
        out["sbs"].append({"config": cfg, "session": runs[-1].parent.name, "pass": ok})
        if ok:
            covered |= {e[1] for e in info["events"]["host"]}
    out["states_without_msm2"] = sorted(set(seq) - covered - {"gta"})
    out["pass"] = bool(out["sbs"]) and all(r["pass"] for r in out["sbs"]) and not out["states_without_msm2"]
    return out


def rerender(sdir: Path) -> None:
    """demo.mp4, demo_sheet.png and the user's failure checks per segment (feelcheck); exits 1 if one fails."""
    meta = json.loads((sdir / "demo.json").read_text())
    meta["cuts"] = render(sdir, meta)
    feelcheck.contact_sheet(sdir / "demo.mp4", sum(c["video_frames"][1] - c["video_frames"][0] for c in meta["cuts"]),
                            sdir / "demo_sheet.png")
    rows, root = feelcheck.load(sdir / "demo")
    by = {m["name"]: m["frame"] for m in meta["marks"]}
    meta["checks"] = {seg: feelcheck.checks(rows, root,
                                            [f for f in range(by[seg], by[seg + "_end"]) if f in rows])
                      for seg in meta["states"]}
    for seg, c in meta["checks"].items():
        seq, i, c["states_missing"] = meta["states"][seg], 0, []
        for s in SHOWS[seg]:
            if s in seq[i:]:
                i += seq[i:].index(s) + 1
            else:
                c["states_missing"].append(s)
        cut = next(x for x in meta["cuts"] if x["segment"] == seg)
        c["video_repeats"] = round(feelcheck.video_repeats(sdir / "demo.mkv", *cut["video_frames"]), 3)
        c["msm2_reference"] = references(sdir.parent, seg, meta["states"][seg])
        c["pass"] = (c["pass"] and not c["states_missing"] and c["video_repeats"] <= feelcheck.VIDEO_REPEATS_MAX
                     and c["msm2_reference"]["pass"])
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
