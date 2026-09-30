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
    """Log magnitude in the 0.5-4 kHz voice band minus each bin's median over the window (stationary noise such
    as the wind of a fall), clipped at 0: what rises above the background."""
    hop = int(HOP * rate)
    win = np.hanning(NFFT)
    n = max(0, (len(x) - NFFT) // hop)
    frames = np.stack([x[i * hop: i * hop + NFFT] * win for i in range(n)]) if n else np.zeros((1, NFFT))
    lo, hi = int(500 * NFFT / rate), int(4000 * NFFT / rate)
    s = np.log(np.abs(np.fft.rfft(frames, axis=1))[:, lo:hi] + 1e-4)
    return np.clip(s - np.median(s, axis=0), 0, None)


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


def fit_lag(env, rows, t0, t1, floor):
    """Lag (s) of the audio behind the plugin's speech flags over [t0, t1]: the shift maximising the overlap of
    'speech flag set' with 'envelope above floor'."""
    n = int((t1 - t0) / HOP)
    flag = np.zeros(n)
    for r in rows:
        k = int((r["t"] - t0) / HOP)
        if 0 <= k < n and r["speech_any"] == "1":
            flag[k: k + 2] = 1
    best = (0.0, -1.0)
    for lag in np.arange(-3.0, 3.0, HOP):
        i0 = int((t0 + lag) / HOP)
        if i0 < 0 or i0 + n > len(env):
            continue
        loud = (env[i0: i0 + n] > floor).astype(float)
        score = float((flag * loud).sum() / (np.sqrt(flag.sum() * loud.sum()) + 1e-9))
        if score > best[1]:
            best = (float(lag), score)
    return best


def clip(x, rate, t0, t1, path):
    seg = (np.clip(x[max(0, int(t0 * rate)): int(t1 * rate)], -1, 1) * 32767).astype(np.int16)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(seg.tobytes())


def main() -> None:
    sdir = Path(sys.argv[1])
    clips = sdir / "speech_clips"
    clips.mkdir(exist_ok=True)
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
    rs = [e for e in meta["events"] if e.get("kind")]
    lag, score = fit_lag(env, rows, t_of_qpc(rs[0]["qpc_us"]), t_of_qpc(ev["stop_test"]["qpc_us"]), floor)
    for r in rows:
        r["t"] += lag
    t_of_qpc_raw = t_of_qpc
    t_of_qpc = lambda q: t_of_qpc_raw(q) + lag
    out = {"audio_lag_s": lag, "audio_lag_overlap": round(score, 3),"baseline_db": 20 * np.log10(base), "floor_db": 20 * np.log10(floor), "renders": {}, "falls": {}}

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
        on = [r["t"] for r in flags if r["speech_any"] == "1"]
        if on:
            renders[e["name"]] = spectrogram(x[int(on[0] * rate): int(on[-1] * rate)], rate)
            info["flag_duration"] = round(on[-1] - on[0], 3)
            clip(x, rate, on[0] - 0.2, on[-1] + 0.3, clips / f"{e['name']}.wav")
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
        runs = []
        for r in sp:
            if runs and int(r["frame"]) - int(runs[-1][-1]["frame"]) <= 3:
                runs[-1].append(r)
            else:
                runs.append([r])
        speech = []
        for k, run in enumerate(runs):
            s, t = run[0]["t"], run[-1]["t"]
            spec = spectrogram(x[int(s * rate): int(t * rate)], rate)
            match = sorted(((round(xcorr(spec, rs), 3), rn) for rn, rs in renders.items()), reverse=True)[:3]
            clip(x, rate, s - 0.2, t + 0.3, clips / f"{name}_{k}.wav")
            speech.append({"from_fall_frames": int(run[0]["frame"]) - int(fall0["frame"]),
                           "to_fall_frames": int(run[-1]["frame"]) - int(fall0["frame"]),
                           "from_land_frames": int(run[0]["frame"]) - int(land["frame"]),
                           "to_land_frames": int(run[-1]["frame"]) - int(land["frame"]),
                           "fallen_m": round(z0 - float(run[0]["z"]), 2), "vz": float(run[0]["vz"]),
                           "height_above_ground": float(run[0]["height"]), "ragdoll": run[0]["ragdoll"],
                           "best_matches": match})
        out["falls"][name] = {
            "fall_start_frame": int(fall0["frame"]), "land_frame": int(land["frame"]),
            "airtime": round(land["t"] - fall0["t"], 3), "height": round(z0 - float(land["z"]), 2),
            "ragdoll_frames": [int(r["frame"]) - int(fall0["frame"]) for r in w if r["ragdoll"] == "1"][:1],
            "speech_any": ([int(sp[0]["frame"]) - int(fall0["frame"]), int(sp[-1]["frame"]) - int(fall0["frame"])]
                           if sp else None),
            "speech": speech, "segments": seg_info}
    (sdir / "speech_analysis.json").write_text(json.dumps(out, indent=1))
    print(json.dumps(out, indent=1))


if __name__ == "__main__":
    main()
