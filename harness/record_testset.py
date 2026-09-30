#!/usr/bin/env python3
"""Records the differential test set.

  record_testset.py              record every harness/testset/*.json session into data/recordings/testset.new/,
                                 then swap it with data/recordings/testset/ and rewrite tests/testset.txt
  record_testset.py --dev NAME   record one session into data/recordings/dev/NAME (no swap), for tuning

Every session is recorded with the union of harness/hook/specs/testset/*.spec (msm2.merge_specs). Session file:
  {"save": <data/saves dir>, "pad": <pad script>, "hero": "miles"|"peter", "stall": "<period>:<ms>,...",
   "expect_states": {<hero state class>: <minimum times entered>}, "covers": <text>}
A session fails if a state is entered fewer times than expected or the hero ends up swimming.
The MSM2 lock is taken for each recording and released after it, so other workstreams can get in between.
"""
import ctypes
import json
import os
import shutil
import sys
import time
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import msm2
import recording
import states

REPO = msm2.REPO
OWNER = "msm2-harness"
SESSIONS = REPO / "harness/testset"
SPECS = sorted((REPO / "harness/hook/specs/testset").glob("*.spec"))
REC = msm2.RECORDINGS
TESTSET_TXT = REPO / "tests/testset.txt"


def record_one(name, session_dir):
    cfg = json.loads((SESSIONS / f"{name}.json").read_text())
    while not msm2.try_lock(OWNER):
        time.sleep(120)
    os.environ["MSM2_OWNER"] = OWNER
    try:
        meta = msm2.record(session_dir, cfg["save"], REPO / cfg["pad"], SPECS, cfg.get("stall"), cfg["hero"])
    finally:
        if msm2.session_exists():
            msm2.stop()
        msm2.unlock()
    counts = Counter(s.removeprefix("Hero::") for _, s in states.hero_states(recording.load(REC / session_dir)))
    meta["covers"] = cfg["covers"]
    meta["hero_states"] = dict(counts.most_common())
    (REC / session_dir / "session.json").write_text(json.dumps(meta, indent=2) + "\n")
    short = {s: counts[s] for s, n in cfg["expect_states"].items() if counts[s] < n}
    assert not short, f"{name}: states entered fewer times than expected {cfg['expect_states']}: {short}"
    assert not counts["HeroStateSwim"], f"{name}: the hero ended up in the water"
    print(f"{name}: ok, states {dict(counts.most_common(8))}")


def exchange(a, b):
    """Atomically swap two directories (renameat2 RENAME_EXCHANGE)."""
    libc = ctypes.CDLL(None, use_errno=True)
    if libc.renameat2(-100, str(a).encode(), -100, str(b).encode(), 2) != 0:
        raise OSError(ctypes.get_errno(), f"renameat2 {a} <-> {b}")


def main():
    if sys.argv[1:2] == ["--dev"]:
        name = sys.argv[2]
        shutil.rmtree(REC / "dev" / name, ignore_errors=True)
        record_one(name, f"dev/{name}")
        return
    names = sorted(p.stem for p in SESSIONS.glob("*.json"))
    new, cur = REC / "testset.new", REC / "testset"
    shutil.rmtree(new, ignore_errors=True)
    for name in names:
        record_one(name, f"testset.new/{name}")
    if cur.exists():
        exchange(new, cur)
        shutil.rmtree(new)
    else:
        new.rename(cur)
    TESTSET_TXT.write_text(
        "# Recording sessions (directories under data/recordings/) that every differential test runs on.\n"
        "# A system is verified only when its test passes on every session listed here.\n"
        "# Written by harness/record_testset.py; sessions are defined in harness/testset/*.json.\n"
        + "".join(f"testset/{n}\n" for n in names))
    print(f"test set: {len(names)} sessions in {cur}")


if __name__ == "__main__":
    main()
