#!/usr/bin/env python3
"""Does GTA's skydive state cut a PLAY_PAIN(ped, 1) scream, and which host call clears it (run through session.py).

Each variant drops Trevor from 60 m over Legion Square (GTA starts its skydive from rest above about 18 m), waits
20 frames, applies the variant and requests the scream. The plugin CSV (pain_skydive.csv) has per frame the pain
sound flag, GET_PED_PARACHUTE_STATE and IS_PED_FALLING; the summary goes to pain_skydive.json.
  none        PLAY_PAIN only
  clear       CLEAR_PED_TASKS, then PLAY_PAIN the next frame
  clear_now   CLEAR_PED_TASKS_IMMEDIATELY, then PLAY_PAIN the next frame
  drop_14m    reference: a 14 m drop (GTA's fall task, no skydive), PLAY_PAIN 20 frames in
"""
import csv
import json
import os
import time
from pathlib import Path

import gtactl

ROOT = Path(__file__).resolve().parents[2]
SDIR = Path(os.environ.get("TS_SESSION_DIR", ROOT / "data/gta/pain_skydive"))
SDIR.mkdir(parents=True, exist_ok=True)
send, parse = gtactl.send, gtactl.parse
LX, LY, LZ = 170.0, -835.0, 31.0
marks: list[dict] = []


def frames(n: int) -> None:
    start = int(parse(send("ping"))["frame"])
    while int(parse(send("ping"))["frame"]) < start + n:
        time.sleep(0.005)


def mark(name: str) -> None:
    marks.append({"name": name, "frame": int(parse(send("ping"))["frame"])})


def native(name: str, ret: str, *args) -> str:
    return send(f"native {name} {ret} " + " ".join(args))


def main() -> None:
    send("swing 1")
    send("god 1")
    send("hud 0")
    send("wanted 0")
    send("maxwanted 0")
    send(f"tp {LX} {LY} {LZ + 1} 200", 60)
    p = int(native("PLAYER_PED_ID", "i"))
    send("log pain_skydive")
    for name, h in (("none", 60), ("clear", 60), ("clear_now", 60), ("drop_14m", 14)):
        send(f"tp {LX} {LY} {LZ + h} 200", 60)
        frames(20)
        if name == "clear":
            native("CLEAR_PED_TASKS", "v", f"i:{p}")
            frames(1)
        if name == "clear_now":
            native("CLEAR_PED_TASKS_IMMEDIATELY", "v", f"i:{p}")
            frames(1)
        mark(name)
        native("PLAY_PAIN", "v", f"i:{p}", "i:1", "i:0", "i:0")
        t = time.time()
        while time.time() - t < 10 and (parse(send("state"))["in_air"] == "1" or time.time() - t < 1):
            time.sleep(0.05)
        frames(90)
        mark(name + "_end")
    send("log off")
    os.replace(ROOT / "data/gta/ctl/pain_skydive.csv", SDIR / "pain_skydive.csv")
    rows = list(csv.DictReader(open(SDIR / "pain_skydive.csv")))
    by = {int(r["frame"]): r for r in rows}
    out = {}
    for i in range(0, len(marks), 2):
        a, b = marks[i]["frame"], marks[i + 1]["frame"]
        w = [by[f] for f in range(a - 2, b) if f in by]
        pain = [int(r["frame"]) - a for r in w if r["pain"] == "1"]
        runs, start = [], None
        for k in range(len(w) + 1):
            on = k < len(w) and w[k]["pain"] == "1"
            if on and start is None:
                start = k
            elif not on and start is not None:
                runs.append([int(w[start]["frame"]) - a, k - start, w[start]["para"], w[start]["falling"]])
                start = None
        out[marks[i]["name"]] = {"pain_runs_from_request_len_para_falling": runs,
                                 "para_at_request": by[a]["para"], "falling_at_request": by[a]["falling"],
                                 "pain_frames": len(pain)}
        print(marks[i]["name"], out[marks[i]["name"]], flush=True)
    (SDIR / "pain_skydive.json").write_text(json.dumps({"marks": marks, "variants": out}, indent=1))


if __name__ == "__main__":
    main()
