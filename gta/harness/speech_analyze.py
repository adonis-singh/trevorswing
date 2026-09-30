#!/usr/bin/env python3
"""Analysis of a speech_probe.py session: which line GTA plays when, measured from its own audio.

  speech_analyze.py <session dir>     writes <session dir>/speech_analysis.json and prints a summary

- Renders (pain_*, voice_*, speech_*): onset, duration and level of each candidate line, plus the frames the
  plugin's speech flags were set.
- Native falls: sound segments between the drop and the settle, timed from the fall start (first CSV frame
  with falling or in_air) and the landing (first frame on the ground after it), with the height fallen and
  the speed at each onset.
- Fingerprints: each native segment against every render by the peak normalised cross-correlation of their
  log spectrograms; the same wave file gives ~1, other lines of the same voice much less.
"""
import csv
import json
import sys
import wave
from pathlib import Path

import numpy as np

HOP = 0.01
NFFT = 1024


def load(path: Path):
    with wave.open(str(path)) as w:
        rate, ch = w.getframerate(), w.getnchannels()
        x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(np.float32) / 32768
    return x.reshape(-1, ch).mean(axis=1), rate


def envelope(x, rate):
    hop = int(HOP * rate)
    n = len(x) // hop
    return np.sqrt((x[: n * hop].reshape(n, hop) ** 2).mean(axis=1) + 1e-12)


def spectrogram(x, rate):
    hop = int(HOP * rate)
    win = np.hanning(NFFT)
    n = max(0, (len(x) - NFFT) // hop)
    frames = np.stack([x[i * hop: i * hop + NFFT] * win for i in range(n)]) if n else np.zeros((1, NFFT))
    s = np.log(np.abs(np.fft.rfft(frames, axis=1))[:, 8:400] + 1e-4)
    return s - s.mean()


def xcorr(a, b):
    """Peak normalised correlation of spectrogram b slid along a (time lags of +-len)."""
    if len(a) < len(b):
        a, b = b, a
    best = 0.0
    nb = np.linalg.norm(b)
    for lag in range(0, len(a) - len(b) + 1):
        w = a[lag: lag + len(b)]
        best = max(best, float((w * b).sum() / (np.linalg.norm(w) * nb + 1e-9)))
    return best


def segments(env, t0, t1, floor, min_len=0.08, gap=0.15):
    """[(start s, end s, peak dB)] where the envelope exceeds floor, merged over short gaps."""
    i0, i1 = int(t0 / HOP), min(int(t1 / HOP), len(env))
    on = env[i0:i1] > floor
    out = []
    start = None
    last = None
    for k, v in enumerate(on):
        if v:
            if start is None or (last is not None and (k - last) * HOP > gap):
                if start is not None:
                    out.append((start, last))
                start = k
            last = k
    if start is not None:
        out.append((start, last))
    res = []
    for s, e in out:
        if (e - s) * HOP >= min_len:
            pk = float(20 * np.log10(env[i0 + s: i0 + e + 1].max()))
            res.append(((i0 + s) * HOP, (i0 + e + 1) * HOP, pk))
    return res


def main() -> None:
    sdir = Path(sys.argv[1])
    meta = json.loads((sdir / "speech_probe.json").read_text())
    rows = list(csv.DictReader(open(sdir / "speech_probe.csv")))
    x, rate = load(sdir / "speech_probe.wav")
    a = meta["audio"]
    env = envelope(x, rate)

    def t_of_qpc(q):  # seconds into the wav
        return (q - a["offset_us"] - a["start_raw_us"]) / 1e6

    for r in rows:
        r["t"] = t_of_qpc(int(r["qpc_us"]))
    ev = {e["name"]: e for e in meta["events"]}
    sil = ev["silence"]
    t_sil = t_of_qpc(sil["qpc_us"])
    base = float(np.median(env[int(t_sil / HOP): int((t_sil + 1.5) / HOP)]))
    floor = base * 4
    out = {"baseline_db": 20 * np.log10(base), "floor_db": 20 * np.log10(floor), "renders": {}, "falls": {}}

    names = [e["name"] for e in meta["events"]]
    renders = {}
    for k, e in enumerate(meta["events"]):
        if e.get("kind") not in ("pain", "speech", "speech_with_voice") or e["name"] == "stop_test":
            continue
        t0 = t_of_qpc(e["qpc_us"])
        t1 = t_of_qpc(meta["events"][k + 1]["qpc_us"])
        segs = segments(env, t0, t1, floor)
        flags = [r for r in rows if t0 <= r["t"] < t1]
        info = {"segments": [(round(s - t0, 3), round(t - t0, 3), round(p, 1)) for s, t, p in segs],
                "speech_any_frames": sum(r["speech_any"] == "1" for r in flags),
                "speech_amb_frames": sum(r["speech_amb"] == "1" for r in flags)}
        if segs:
            s, t, _ = max(segs, key=lambda z: z[1] - z[0])
            renders[e["name"]] = spectrogram(x[int(s * rate): int(t * rate)], rate)
            info["duration"] = round(t - s, 3)
        out["renders"][e["name"]] = info

    st = ev.get("stop_test")
    if st:
        t0, ts = t_of_qpc(st["qpc_us"]), t_of_qpc(ev["stop_test_stop"]["qpc_us"])
        segs = segments(env, t0, t0 + 3.0, floor)
        out["stop_test"] = {"stop_at": round(ts - t0, 3),
                            "segments": [(round(s - t0, 3), round(t - t0, 3), round(p, 1)) for s, t, p in segs]}

    for name in names:
        if not (name.startswith("drop_") or name in ("skydive_400m", "heli_bail")) or name.endswith("_settled"):
            continue
        e, es = ev[name], ev[name + "_settled"]
        t0, t1 = t_of_qpc(e["qpc_us"]), t_of_qpc(es["qpc_us"]) + 1.5
        w = [r for r in rows if t0 <= r["t"] <= t1]
        air = [r for r in w if r["falling"] == "1" or r["in_air"] == "1"]
        fall0 = air[0] if air else w[0]
        land = next((r for r in w if float(r["t"]) > fall0["t"] and r["in_air"] == "0" and r["falling"] == "0"
                     and float(r["height"]) < 1.5), w[-1])
        z0 = float(fall0["z"])

        def at(t):
            return min(w, key=lambda r: abs(r["t"] - t))

        segs = segments(env, t0, t1, floor)
        seg_info = []
        for s, t, p in segs:
            r = at(s)
            spec = spectrogram(x[int(s * rate): int(t * rate)], rate)
            match = sorted(((round(xcorr(spec, rs), 3), rn) for rn, rs in renders.items()), reverse=True)[:3]
            seg_info.append({"start_from_fall": round(s - fall0["t"], 3), "end_from_fall": round(t - fall0["t"], 3),
                             "start_from_land": round(s - land["t"], 3), "end_from_land": round(t - land["t"], 3),
                             "peak_db": round(p, 1), "fallen_m": round(z0 - float(r["z"]), 2),
                             "vz": float(r["vz"]), "ragdoll": r["ragdoll"], "best_matches": match})
        sp = [r for r in w if r["speech_any"] == "1"]
        out["falls"][name] = {
            "fall_start_frame": int(fall0["frame"]), "land_frame": int(land["frame"]),
            "airtime": round(land["t"] - fall0["t"], 3), "height": round(z0 - float(land["z"]), 2),
            "ragdoll_frames": [int(r["frame"]) - int(fall0["frame"]) for r in w if r["ragdoll"] == "1"][:1],
            "speech_any": ([int(sp[0]["frame"]) - int(fall0["frame"]), int(sp[-1]["frame"]) - int(fall0["frame"])]
                           if sp else None),
            "segments": seg_info}
    (sdir / "speech_analysis.json").write_text(json.dumps(out, indent=1))
    print(json.dumps(out, indent=1))


if __name__ == "__main__":
    main()
