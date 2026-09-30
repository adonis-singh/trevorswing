#!/usr/bin/env python3
"""Recording of GTA's own audio stream (PipeWire, pulse API) for session evidence.

  with audio.Recorder(path) as rec: ...   records GTA's sink-input to path (wav, 48 kHz stereo s16)

GTA's sink-input is the one whose client process runs in the gta5 Wine prefix (gtalock.GTA_PREFIX). The sidecar
<path>.json holds the stream index and `start_raw_us`: CLOCK_MONOTONIC_RAW time of sample 0, estimated from the
file growth (each poll gives now - samples/rate; the minimum is the least delayed). Wine's QueryPerformanceCounter
reads the same clock, so plugin qpc_us stamps (CSV column, ping reply) index the wav directly after the offset
measured by `clock_offset`.
"""
import json
import subprocess
import time
from pathlib import Path

import gtactl
import gtalock

RATE, CHANNELS, BYTES = 48000, 2, 2


def raw_us() -> int:
    return time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW) // 1000


def gta_sink_input() -> int:
    out = subprocess.run(["pactl", "-f", "json", "list", "sink-inputs"], check=True, capture_output=True).stdout
    found = []
    for s in json.loads(out):
        pid = s["properties"].get("application.process.id")
        if pid is None:
            continue
        try:
            env = Path(f"/proc/{pid}/environ").read_bytes().split(b"\0")
        except (FileNotFoundError, PermissionError):
            continue
        if any(e.startswith(gtalock.GTA_PREFIX) for e in env):
            found.append(s["index"])
    assert len(found) == 1, f"GTA sink-inputs: {found}"
    return found[0]


def clock_offset(n: int = 20) -> dict:
    """qpc_us - CLOCK_MONOTONIC_RAW us from ping round trips (the reply is written mid round trip)."""
    best = None
    for _ in range(n):
        t0 = raw_us()
        q = int(gtactl.parse(gtactl.send("ping"))["qpc_us"])
        t1 = raw_us()
        if best is None or t1 - t0 < best[0]:
            best = (t1 - t0, q - (t0 + t1) // 2)
    return {"offset_us": best[1], "round_trip_us": best[0]}


class Recorder:
    def __init__(self, path: Path):
        self.path = Path(path)

    def __enter__(self):
        self.index = gta_sink_input()
        # Without --latency-msec pulse delivers record data in ~2 s fragments and sample 0 cannot be timed.
        self.proc = subprocess.Popen(["parecord", f"--monitor-stream={self.index}", "--file-format=wav", "--latency-msec=20",
                                      f"--rate={RATE}", f"--channels={CHANNELS}", "--format=s16le", str(self.path)])
        starts = []
        deadline = time.time() + 3
        while time.time() < deadline:
            now = raw_us()
            size = self.path.stat().st_size if self.path.exists() else 0
            if size > 44 + RATE * CHANNELS * BYTES // 10:
                starts.append(now - (size - 44) * 1_000_000 // (RATE * CHANNELS * BYTES))
            time.sleep(0.01)
        assert starts, f"parecord wrote nothing to {self.path}"
        self.start_raw_us = min(starts)
        return self

    def __exit__(self, *exc):
        self.proc.terminate()
        self.proc.wait(10)
        meta = {"sink_input": self.index, "rate": RATE, "channels": CHANNELS, "start_raw_us": self.start_raw_us,
                **clock_offset()}
        Path(str(self.path) + ".json").write_text(json.dumps(meta, indent=1))
        return False
