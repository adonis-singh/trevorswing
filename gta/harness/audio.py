#!/usr/bin/env python3
"""Recording of GTA's audio for session evidence: every audio stream of the instance's Wine prefix (GTA's own mix and
the plugin's MSM2 Wwise output, msm2host/wwise_engine.h), each recorded as harness/game_audio.py records one, then
mixed into one wav (48 kHz stereo s16) aligned on their CLOCK_MONOTONIC_RAW start times.

  with audio.Recorder(path) as rec: ...   records to path; path.<index>.wav are the streams, removed after the mix

The sidecar <path>.json is game_audio's (start_raw_us of the mix, mono_minus_raw_us) plus `streams` (each stream's
sink_input and start_raw_us) and `offset_us`: plugin qpc_us - CLOCK_MONOTONIC_RAW us from ping round trips, so plugin
qpc_us stamps (CSV column, ping reply) index the wav.
"""
import json
import subprocess
import sys
import time
import wave
from pathlib import Path

import numpy as np

import gtactl
import gtalock

sys.path.insert(0, str(gtalock.ROOT / "harness"))
import game_audio  # noqa: E402


def clock_offset(n: int = 20) -> dict:
    """qpc_us - CLOCK_MONOTONIC_RAW us from ping round trips (the reply is written mid round trip)."""
    best = None
    for _ in range(n):
        t0 = game_audio.raw_us()
        q = int(gtactl.parse(gtactl.send("ping"))["qpc_us"])
        t1 = game_audio.raw_us()
        if best is None or t1 - t0 < best[0]:
            best = (t1 - t0, q - (t0 + t1) // 2)
    return {"offset_us": best[1], "round_trip_us": best[0]}


def sink_inputs(prefix: Path) -> list[int]:
    out = subprocess.run(["pactl", "-f", "json", "list", "sink-inputs"], check=True, capture_output=True).stdout
    found = []
    for s in json.loads(out):
        pid = s["properties"].get("application.process.id")
        try:
            env = Path(f"/proc/{pid}/environ").read_bytes().split(b"\0") if pid else []
        except (FileNotFoundError, PermissionError):
            continue
        if game_audio.in_prefix(env, prefix):
            found.append(s["index"])
    assert found, f"no sink-input in {prefix}"
    return sorted(found)


class _Stream(game_audio.Recorder):
    """One sink-input, recorded as game_audio.Recorder records the newest one."""

    def __init__(self, path, prefix, index):
        super().__init__(path, prefix)
        self._index = index

    def start(self):
        self.index = self._index
        self.proc = subprocess.Popen(["parecord", f"--monitor-stream={self.index}", "--file-format=wav",
                                      "--latency-msec=20", f"--rate={game_audio.RATE}",
                                      f"--channels={game_audio.CHANNELS}", "--format=s16le", str(self.path)])
        starts = []
        deadline = time.time() + 3
        frame = game_audio.CHANNELS * game_audio.BYTES
        while time.time() < deadline:
            now = game_audio.raw_us()
            size = self.path.stat().st_size if self.path.exists() else 0
            if size > 44 + game_audio.RATE * frame // 10:
                starts.append(now - (size - 44) * 1_000_000 // (game_audio.RATE * frame))
            time.sleep(0.01)
        assert starts, f"parecord wrote nothing to {self.path}"
        self.start_raw_us = min(starts)
        self.mono_minus_raw_us = (time.clock_gettime_ns(time.CLOCK_MONOTONIC) // 1000) - game_audio.raw_us()
        return self


class Recorder:
    def __init__(self, path):
        self.path = Path(path)

    def __enter__(self):
        return self.start()

    def __exit__(self, *exc):
        self.stop()
        return False

    def start(self):
        self.streams = [_Stream(f"{self.path}.{i}.wav", gtalock.PREFIX, i).start() for i in sink_inputs(gtalock.PREFIX)]
        self.start_raw_us = min(s.start_raw_us for s in self.streams)
        self.mono_minus_raw_us = self.streams[0].mono_minus_raw_us
        return self

    def stop(self):
        for s in self.streams:
            s.stop()
        rate, mix = game_audio.RATE, None
        for s in self.streams:
            with wave.open(str(s.path)) as w:
                a = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 2).astype(np.int32)
            off = (s.start_raw_us - self.start_raw_us) * rate // 1_000_000
            n = off + len(a)
            if mix is None:
                mix = np.zeros((n, 2), np.int32)
            elif len(mix) < n:
                mix = np.vstack([mix, np.zeros((n - len(mix), 2), np.int32)])
            mix[off:off + len(a)] += a
        with wave.open(str(self.path), "wb") as w:
            w.setnchannels(2)
            w.setsampwidth(2)
            w.setframerate(rate)
            w.writeframes(np.clip(mix, -32768, 32767).astype(np.int16).tobytes())
        meta = {"rate": rate, "channels": 2, "start_raw_us": self.start_raw_us,
                "mono_minus_raw_us": self.mono_minus_raw_us,
                "streams": [{"sink_input": s._index, "start_raw_us": s.start_raw_us} for s in self.streams],
                **clock_offset()}
        Path(str(self.path) + ".json").write_text(json.dumps(meta, indent=1))
        for s in self.streams:
            Path(str(s.path)).unlink()
            Path(str(s.path) + ".json").unlink()
