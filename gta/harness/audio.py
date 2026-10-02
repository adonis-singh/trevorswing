#!/usr/bin/env python3
"""Recording of GTA's own audio stream for session evidence: harness/game_audio.py on the instance's Wine prefix.

  with audio.Recorder(path) as rec: ...   records GTA's newest sink-input to path (wav, 48 kHz stereo s16)

The sidecar <path>.json is game_audio's (sink_input, start_raw_us, mono_minus_raw_us) plus `offset_us`: plugin
qpc_us - CLOCK_MONOTONIC_RAW us from ping round trips, so plugin qpc_us stamps (CSV column, ping reply) index the wav.
"""
import sys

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


class Recorder(game_audio.Recorder):
    def __init__(self, path):
        super().__init__(path, gtalock.PREFIX)

    def meta(self) -> dict:
        return {**super().meta(), **clock_offset()}
