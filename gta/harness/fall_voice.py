"""Voice timeline of each fall_swing run: frames (from the run's first mark) where the host state, the voice
state, GTA's speech flag, its pain-sound flag (screams and grunts) or the ragdoll change, plus landing. Every
stretch with either flag set is cut from fall_swing.wav (0.18 s audio lag, gta/NOTES.md "Trevor's voice") to speech_clips/<run>_<frame>.wav. Writes
fall_voice.json next to the session.

usage: fall_voice.py <session dir>
"""
import csv
import json
import sys
from pathlib import Path

from speech_analyze import clip, load

AUDIO_LAG = 0.18


def main():
    d = Path(sys.argv[1]).resolve()
    meta = json.load(open(d / "fall_swing.json"))
    rows = list(csv.DictReader(open(d / "fall_swing.csv")))
    by_frame = {int(r["frame"]): i for i, r in enumerate(rows)}
    marks = {m["name"]: m for m in meta["marks"]}
    wav = json.load(open(d / "fall_swing.wav.json"))
    audio, rate = load(d / "fall_swing.wav")
    audio_t = lambda r: (int(r["qpc_us"]) - wav["start_raw_us"] - wav["offset_us"]) / 1e6 + AUDIO_LAG
    (d / "speech_clips").mkdir(exist_ok=True)
    out = {}
    names = [m["name"] for m in meta["marks"]]
    for name in [n[:-4] for n in names if n.endswith("_end")]:
        start = next(n for n in names if n.startswith(name) and not n.endswith("_end"))
        a = by_frame[marks[start]["frame"]]
        b = by_frame[marks[name + "_end"]["frame"]]
        f0 = int(rows[a]["frame"])
        events = []
        for i in range(a + 1, b + 1):
            p, r = rows[i - 1], rows[i]
            for k in ("host", "voice", "speech_any", "pain", "ragdoll", "in_air"):
                if r[k] != p[k]:
                    events.append((int(r["frame"]) - f0, k, p[k], r[k], float(r["height"]), float(r["vz"])))
        for m in ("press", "release"):
            if name + "_" + m in marks:
                events.append((marks[name + "_" + m]["frame"] - f0, "mark", "", m, 0.0, 0.0))
        clips = []
        on = None
        for i in range(a, b + 2):
            speaking = i <= b and "1" in (rows[i]["speech_any"], rows[i]["pain"])
            if speaking and on is None:
                on = i
            elif not speaking and on is not None:
                name_c = f"{name}_{int(rows[on]['frame']) - f0}.wav"
                clip(audio, rate, audio_t(rows[on]), audio_t(rows[i - 1]) + 0.1, d / "speech_clips" / name_c)
                clips.append({"file": name_c, "frames": i - on, "voice": rows[on]["voice"],
                              "pain_frames": sum(rows[k]["pain"] == "1" for k in range(on, i))})
                on = None
        events.sort(key=lambda e: e[0])
        out[name] = {"events": [dict(zip(("frame", "field", "from", "to", "height", "vz"), e)) for e in events],
                     "clips": clips}
        print(f"== {name} (fall frame {f0})")
        for e in events:
            print(f"  {e[0]:4d} {e[1]:10s} {e[2]:>13s} -> {e[3]:13s} h={e[4]:6.2f} vz={e[5]:7.2f}")
        for c in clips:
            print(f"  clip {c['file']} {c['frames']} frames ({c['pain_frames']} pain), voice state {c['voice']}")
    json.dump(out, open(d / "fall_voice.json", "w"), indent=1)
    print("wrote", d / "fall_voice.json")


main()
