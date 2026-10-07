#!/usr/bin/env python3
"""The Wwise events MSM2's hero posted in an MSM2 recording against the ones the GTA host's MSM2 audio posted for the
same pad script (docs/log/claude-audio.md), by script frame and by name.

  audio_posts.py <gta session dir> <cfg> <msm2 session dir>
      the GTA side: <session>/sbs_<cfg>.csv (audio_posts column) and sbs_<cfg>.json (padscript_start); the MSM2 side:
      a recording with harness/hook/specs/testset/hero_audio.spec (hero_audio.py's hero objects) and its
      video_map.csv (recording frame -> script frame). Prints a merged timeline and per-name counts.
"""
import collections
import csv
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "harness"))
import hero_audio  # noqa: E402
import recording  # noqa: E402


def main() -> None:
    gdir, cfg, mdir = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
    names = hero_audio.names()
    nm = lambda i: names.get(i, f"{i:08x}")  # noqa: E731
    meta = json.loads((gdir / f"sbs_{cfg}.json").read_text())
    f0 = meta["padscript_start"]["frame"]
    gta = collections.defaultdict(list)
    for r in csv.DictReader(open(gdir / f"sbs_{cfg}.csv")):
        if r["audio_posts"] and int(r["frame"]) >= f0:
            gta[int(r["frame"]) - f0] += [nm(int(x, 16)) for x in r["audio_posts"].split(";")]
    script = {}
    for r in csv.DictReader(open(mdir / "video_map.csv")):
        if r["frame"] and r["script_frame"]:
            script.setdefault(int(r["frame"]), int(r["script_frame"]))
    rec = recording.load(mdir, hero_audio.HOOKS)
    msm2 = collections.defaultdict(list)
    for c, kind, _, ids, _ in hero_audio.hero_calls(rec):
        if kind == "post" and c.frame in script:
            msm2[script[c.frame]].append(nm(ids[0]))
    last = max(max(gta, default=0), max(msm2, default=0))
    for s in range(last + 1):
        if s in gta or s in msm2:
            print(f"{s:5d}  MSM2 {', '.join(msm2.get(s, [])):90s} | HOST {', '.join(gta.get(s, []))}")
    cm = collections.Counter(n for v in msm2.values() for n in v)
    cg = collections.Counter(n for v in gta.values() for n in v)
    print("\nevent: MSM2 / host")
    for n in sorted(set(cm) | set(cg), key=lambda n: -(cm[n] + cg[n])):
        print(f"  {n:60s} {cm[n]:3d} / {cg[n]:3d}")


if __name__ == "__main__":
    main()
