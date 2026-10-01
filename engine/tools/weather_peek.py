#!/usr/bin/env python3
"""Read-only snapshot of GTA's weather and clock state from a running game with the TrevorSwingRE hook (gta-re/ctl.py
peek), for the weather.xml loader check and the port's inputs (docs/re-gta/clock-weather.md). Takes a few seconds
and touches nothing, so it can run inside anyone's GTA session.

  python3 engine/tools/weather_peek.py [samples] [seconds between]   (default 3 samples, 5 s apart)

Writes data/recordings/gta/weather_peek.json: per sample, the hex bytes of every region below.
"""
import json
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "gta-re"))
import ctl  # noqa: E402

REGIONS = {
    "weather": ("img+0x4710ad8", 0x1cb0),
    "clock": ("img+0x4712780", 0x130),
    "timer": ("img+0x2e97268", 0x14),
    "skip_rain": ("img+0x481c334", 4),
    "dry_rate": ("img+0x481c208", 4),
    "temperature": ("img+0x481c30c", 4),
    "camera_z": ("img+0x4152478", 4),
    "wind_scale": ("img+0x481c350", 4),
    "clouds": ("[img+0x42d5a48]", 0x40),
    "lightning": ("img+0x41a6d58", 4),
    "cloud_request": ("img+0x42d58c4", 2),
    "cloud_arg": ("img+0x28abfdc", 1),
    "water": ("img+0x2fa6a74", 0x50),
    "mwc": ("img+0x286ad40", 8),
    "player_z": ("[[img+0x434a958]+8]+0x90", 0x10),
}


def main():
    samples = int(sys.argv[1]) if len(sys.argv) > 1 else 3
    gap = float(sys.argv[2]) if len(sys.argv) > 2 else 5.0
    out = []
    for i in range(samples):
        if i:
            time.sleep(gap)
        s = {"t": time.time()}
        for name, (expr, size) in REGIONS.items():
            s[name] = ctl.send("peek", expr, str(size)).split()[2]
        out.append(s)
        print(f"sample {i}: weather prev/next {s['weather'][0x1aac * 2:0x1ab4 * 2]}", flush=True)
    path = REPO / "data/recordings/gta/weather_peek.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(out))
    print(f"wrote {path}")


if __name__ == "__main__":
    main()
