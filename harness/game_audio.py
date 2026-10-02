#!/usr/bin/env python3
"""Recording of a Wine game's own audio stream (PipeWire, pulse API) for session evidence.

  with game_audio.Recorder(path, prefix) as rec: ...   records the game's sink-input to path (wav, 48 kHz stereo s16)
  rec = game_audio.Recorder(path, prefix).start(); ...; rec.stop()

The game's sink-input is the newest one whose client process runs in the Wine prefix `prefix` (Proton's processes
have WINEPREFIX=<prefix>/pfx). The sidecar <path>.json holds the stream index and `start_raw_us`: CLOCK_MONOTONIC_RAW time
of sample 0, estimated from the file growth (each poll gives now - samples/rate; the minimum is the least delayed).
Wine's QueryPerformanceCounter reads the same clock (100 ns ticks), so QPC stamps (hook frames, plugin qpc_us) index
the wav directly; `mono_minus_raw_us` converts video_frames.csv (CLOCK_MONOTONIC) times.
"""
import json
import subprocess
import time
from pathlib import Path

RATE, CHANNELS, BYTES = 48000, 2, 2


def raw_us() -> int:
    return time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW) // 1000


def in_prefix(environ: list[bytes], prefix: Path) -> bool:
    p = f"WINEPREFIX={prefix}".encode()
    return any(v == p or v.startswith(p + b"/") for v in environ)


def sink_input(prefix: Path) -> int:
    """The newest sink-input of the prefix: MSM2 opens three ('audio stream #1-3') and plays only into the last
    (msm2b 10-02 21:35: #1 and #2 at -91 dB, #3 the game mix)."""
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
        if in_prefix(env, prefix):
            found.append(s["index"])
    assert found, f"no sink-input in {prefix}"
    return max(found)


class Recorder:
    def __init__(self, path: Path, prefix: Path):
        self.path, self.prefix = Path(path), Path(prefix)

    def __enter__(self):
        return self.start()

    def __exit__(self, *exc):
        self.stop()
        return False

    def start(self):
        self.index = sink_input(self.prefix)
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
        self.mono_minus_raw_us = (time.clock_gettime_ns(time.CLOCK_MONOTONIC) // 1000) - raw_us()
        return self

    def meta(self) -> dict:
        return {"sink_input": self.index, "rate": RATE, "channels": CHANNELS, "start_raw_us": self.start_raw_us,
                "mono_minus_raw_us": self.mono_minus_raw_us}

    def stop(self):
        self.proc.terminate()
        self.proc.wait(10)
        Path(str(self.path) + ".json").write_text(json.dumps(self.meta(), indent=1))
