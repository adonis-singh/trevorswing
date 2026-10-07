#!/usr/bin/env python3
"""A side-by-side with sound (docs/log/claude-audio.md): sbs_host.py's render of a GTA session against its MSM2
reference, played twice: first with the MSM2 recording's audio (the real game: MSM2's mix, its hero and world),
then with the GTA session's (GTA's world and MSM2's hero audio through the plugin, msm2host/hero_audio.h). Each audio
starts at the capture time of the render's first script frame on its side (MSM2: its video frame's raw clock; GTA:
the session's video frame mapped through the clock pairs, as sbs_host.render pairs them).

  audio_sbs.py <gta session dir> <cfg> [--video FILE] [--out FILE]
      --video: the render (default <session>/sbs_<cfg>_diagnostic.mp4, else sbs_<cfg>.mp4); its _render.json gives
      the script frames. GTA audio: <session>/sbs_<cfg>.wav (sbs_host.py run records it).
"""
import argparse
import csv
import json
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sbs_host  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
RATE = 48000


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("session", type=Path)
    ap.add_argument("cfg")
    ap.add_argument("--video", type=Path)
    ap.add_argument("--out", type=Path)
    a = ap.parse_args()
    gdir, name = a.session, a.cfg
    video = a.video or next(p for p in (gdir / f"sbs_{name}_diagnostic.mp4", gdir / f"sbs_{name}.mp4") if p.exists())
    info = json.loads(video.with_name(video.stem + "_render.json").read_text())
    s0 = info["script_frames"][0]
    meta = json.loads((gdir / f"sbs_{name}.json").read_text())
    msrc = ROOT / meta["msm2"]
    mv, _ = sbs_host.msm2_side(msrc)
    mraw = {int(r["video_frame"]): int(r["raw_ns"]) / 1000 for r in csv.DictReader(open(msrc / "video_frames.csv"))}
    maudio = json.loads((msrc / "audio.wav.json").read_text())
    m_off = (mraw[mv[s0]] - maudio["start_raw_us"]) / 1e6
    gv, _, _ = sbs_host.gta_side(gdir, name, meta, sbs_host.msm2_dts(meta))
    (m0, r0), (m1, r1) = meta["clocks_mono_raw_ns"][0], meta["clocks_mono_raw_ns"][-1]
    graw = {int(r["video_frame"]): (r0 + (int(r["mono_ns"]) - m0) * (r1 - r0) / (m1 - m0)) / 1000
            for r in csv.DictReader(open(gdir / f"sbs_{name}_frames.csv"))}
    gaudio = json.loads((gdir / f"sbs_{name}.wav.json").read_text())
    g_off = (graw[gv[s0]] - gaudio["start_raw_us"]) / 1e6
    if m_off < 0 or g_off < 0:
        raise RuntimeError(f"audio starts after the render's first frame (MSM2 {m_off:.3f} s, GTA {g_off:.3f} s)")
    dur = info["encoded_frames"] / 60
    out = a.out or video.with_name(video.stem + "_audio.mp4")
    subprocess.run(["ffmpeg", "-nostdin", "-y", "-loglevel", "error", "-i", str(video),
                    "-ss", f"{m_off:.4f}", "-t", f"{dur:.4f}", "-i", str(msrc / "audio.wav"),
                    "-ss", f"{g_off:.4f}", "-t", f"{dur:.4f}", "-i", str(gdir / f"sbs_{name}.wav"),
                    "-filter_complex",
                    "[0:v]split[v1][v2];[v1]drawtext=text='SOUND\\: MSM2 (real game)':x=20:y=h-140:fontsize=36:"
                    "fontcolor=white:box=1:boxcolor=black@0.6[va];[v2]drawtext=text='SOUND\\: GTA host (MSM2 audio in GTA)':"
                    "x=w/2+20:y=h-140:fontsize=36:fontcolor=white:box=1:boxcolor=black@0.6[vb];"
                    f"[1:a]apad,atrim=0:{dur:.4f}[a1];[2:a]apad,atrim=0:{dur:.4f}[a2];"
                    "[va][a1][vb][a2]concat=n=2:v=1:a=1[v][a]",
                    "-map", "[v]", "-map", "[a]", "-c:v", "libx264", "-crf", "20", "-c:a", "aac", "-b:a", "192k",
                    str(out)], check=True)
    print(json.dumps({"out": str(out), "script_frames": info["script_frames"], "msm2_audio_s": round(m_off, 3),
                      "gta_audio_s": round(g_off, 3), "seconds": round(dur, 2)}))


if __name__ == "__main__":
    main()
