"""Differential test: the engine's timecycle port (tse_tc_dump) against the reference tc_constants.py, bit for bit.

Usage: volumes/.venv/bin/python engine/tools/tc_check.py [build/engine-only/engine/tse_tc_dump]
Compares every value tse_tc_dump prints (sun/moon, lighting_globals, fog, misc, tonemap, all 429 timecycle variables
after the update) over a grid of weathers, times, regions, weather blends, camera heights, dates and the low-sun
setting. Exits non-zero on any difference.
"""
import datetime
import functools
import json
import subprocess
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tc_constants as ref  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
TIMES = ["00:00:00", "03:30:00", "04:40:00", "04:50:00", "05:00:00", "05:59:59", "06:00:00", "07:15:00", "10:00:00",
         "13:00:00", "16:20:30", "19:30:00", "20:00:00", "21:30:00", "21:50:00", "22:00:00", "23:59:59"]


def grid(weathers):
    for w in weathers:
        for t in TIMES:
            for region in ("GLOBAL", "URBAN"):
                yield dict(weather=w, time=t, region=region)
    for (a, b, f) in [("EXTRASUNNY", "RAIN", 0.3), ("CLOUDS", "OVERCAST", 0.75), ("CLEAR", "FOGGY", 0.5)]:
        for t in ("05:30:00", "12:00:00", "21:45:00"):
            yield dict(weather=a, time=t, next_weather=b, weather_blend=f)
    for cam_z in (-20.0, 35.0, 400.0):
        for t in ("08:00:00", "23:00:00"):
            yield dict(weather="FOGGY", time=t, cam_z=cam_z, region="URBAN")
    for date in ("2013-09-17", "2014-02-28"):
        for t in ("01:00:00", "22:30:00"):
            yield dict(weather="CLEAR", time=t, date=date)
    yield dict(weather="EXTRASUNNY", time="12:00:00", low_sun=True)
    yield dict(weather="CLEAR", time="02:00:00", low_sun=True)


def line(c):
    h, m, s = (int(x) for x in c["time"].split(":"))
    days = (datetime.date.fromisoformat(c.get("date", "2011-01-01")) - datetime.date(2000, 1, 1)).days
    return (f"{c['weather']} {h} {m} {s} {1.0 if c.get('region') == 'URBAN' else 0.0} {c.get('next_weather', '-')} "
            f"{c.get('weather_blend', 0.0)} {c.get('cam_z', 0.0)} {days} {int(c.get('low_sun', False))}")


def compare(path, a, b, diffs):
    if isinstance(b, dict):
        for k, v in b.items():
            compare(f"{path}.{k}", a[k], v, diffs)
    elif isinstance(b, list):
        for i, v in enumerate(b):
            compare(f"{path}[{i}]", a[i], v, diffs)
    else:
        x, y = np.float32(a), np.float32(b)
        if not (x == y or (np.isnan(x) and np.isnan(y))):
            ulp = abs(int(x.view(np.int32)) - int(y.view(np.int32)))
            diffs.append((path, float(x), float(y), ulp))


def main():
    exe = sys.argv[1] if len(sys.argv) > 1 else str(ROOT / "build/engine-only/engine/tse_tc_dump")
    tc = ref.Timecycle()
    tc.keyframes = functools.lru_cache(maxsize=None)(tc.keyframes)
    conds = list(grid(sorted(tc.weathers)))
    out = subprocess.run([exe, str(ROOT / "data/engine/cache")], input="\n".join(line(c) for c in conds) + "\n",
                         capture_output=True, text=True, check=True).stdout.splitlines()
    assert len(out) == len(conds), (len(out), len(conds))
    total, values, failed = 0, 0, 0
    for c, o in zip(conds, out):
        py = ref.constants(tc, c["weather"], c["time"], c.get("region", "GLOBAL"), c.get("next_weather"), c.get("weather_blend", 0.0),
                           (), (), c.get("date", "2011-01-01"), c.get("cam_z", 0.0), c.get("low_sun", False), None)
        py = json.loads(json.dumps(py))
        cpp = json.loads(o)
        diffs = []
        compare("", py, cpp, diffs)
        values += sum(1 for _ in _leaves(cpp))
        total += 1
        if diffs:
            failed += 1
            print(f"DIFF {c}: {len(diffs)} values, e.g. {diffs[:4]}")
    print(f"{total} conditions, {values} values compared, {failed} conditions with differences")
    sys.exit(1 if failed else 0)


def _leaves(x):
    if isinstance(x, dict):
        for v in x.values():
            yield from _leaves(v)
    elif isinstance(x, list):
        for v in x:
            yield from _leaves(v)
    else:
        yield x


if __name__ == "__main__":
    main()
