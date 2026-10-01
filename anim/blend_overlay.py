#!/usr/bin/env python3
"""Burns the graph's swing blend into a GTA demo_video.py session's demo.mp4: per plugin CSV row (anim_blend /
anim_weights: the three baked class clips at the corners of the (X, Lean) grid triangle holding the graph's variables,
and their weights), the clip set and each corner's grid cell with its weight.

  anim/blend_overlay.py <session dir>   -> <session dir>/demo_blend.mp4
"""
import csv
import json
import os
import re
import subprocess
import sys
from pathlib import Path

SDIR = Path(sys.argv[1]).resolve()
os.environ["TS_SESSION_DIR"] = str(SDIR)
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gta/harness"))
from demo_video import LATENCY_NS  # noqa: E402

CELL = re.compile(r"^(.*?)((?:_x-?\d+)?_l-?\d+)$")


def ass_time(t: float) -> str:
    cs = round(t * 100)
    return f"{cs // 360000}:{cs // 6000 % 60:02d}:{cs // 100 % 60:02d}.{cs % 100:02d}"


def label(blend: str, weights: str) -> str:
    cells = [CELL.match(c).groups() for c in blend.split("|")]
    sets = {s for s, _ in cells}
    assert len(sets) == 1, blend
    corners = "   ".join(f"{w} {c.lstrip('_')}" for (_, c), w in zip(cells, weights.split("|")))
    return f"graph blend {sets.pop()}\\N{corners}"


def main() -> None:
    meta = json.loads((SDIR / "demo.json").read_text())
    mono = {int(r["video_frame"]): int(r["mono_ns"]) for r in csv.DictReader(open(SDIR / "demo_frames.csv"))}
    (m0, r0), (m1, r1) = meta["clocks_mono_raw_ns"][0], meta["clocks_mono_raw_ns"][-1]
    mono_minus_raw = ((m0 - r0) + (m1 - r1)) // 2
    offset_us = meta["audio"]["offset_us"]
    rows = [(((int(r["qpc_us"]) - offset_us) * 1000 + mono_minus_raw + LATENCY_NS), r["anim_blend"], r["anim_weights"])
            for r in csv.DictReader(open(SDIR / "demo.csv"))]
    events, out0, swing_rows = [], 0.0, 0
    for cut in meta["cuts"]:
        v0, v1 = cut["video_frames"]
        a, b = mono[v0], mono[v1]
        seg = [(out0 + (t - a) / 1e9, bl, w) for t, bl, w in rows if a <= t < b]
        for (t, bl, w), nxt in zip(seg, seg[1:] + [(out0 + (b - a) / 1e9, "-", "-")]):
            if bl != "-":
                events.append(f"Dialogue: 0,{ass_time(t)},{ass_time(nxt[0])},Blend,,0,0,0,,{label(bl, w)}")
                swing_rows += 1
        out0 += (v1 - v0) / 60
    w, h = (int(x) for x in subprocess.run(
        ["ffprobe", "-v", "error", "-select_streams", "v", "-show_entries", "stream=width,height", "-of", "csv=p=0",
         str(SDIR / "demo.mp4")], check=True, capture_output=True, text=True).stdout.strip().split(","))
    ass = SDIR / "demo_blend.ass"
    ass.write_text("\n".join([
        "[Script Info]", "ScriptType: v4.00+", f"PlayResX: {w}", f"PlayResY: {h}", "",
        "[V4+ Styles]",
        "Format: Name, Fontname, Fontsize, PrimaryColour, OutlineColour, BackColour, Bold, BorderStyle, Outline, "
        "Shadow, Alignment, MarginL, MarginR, MarginV",
        "Style: Blend,DejaVu Sans Mono,18,&H0000FFFF,&H80000000,&H80000000,0,3,2,0,1,20,20,50", "",
        "[Events]", "Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text", *events, ""]))
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(SDIR / "demo.mp4"), "-vf", f"ass={ass}",
                    "-c:v", "libx264", "-crf", "18", "-c:a", "copy", str(SDIR / "demo_blend.mp4")], check=True)
    print(f"{swing_rows} rows with a graph blend over {len(meta['cuts'])} segments -> {SDIR / 'demo_blend.mp4'}")


main()
