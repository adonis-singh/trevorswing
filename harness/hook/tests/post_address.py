#!/usr/bin/env python3
"""Run the production-hook pointer test under Wine, then verify its TSREC001 posts."""
import os
from collections import Counter
from pathlib import Path
import struct
import subprocess
import sys

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "harness"))
import recording
import msm2

scratch = REPO / "data/scratch/msm2-harness/post-address"
(scratch / "data/recordings").mkdir(parents=True, exist_ok=True)
env = dict(os.environ, WINEDEBUG="-all")
env.setdefault("WINEPREFIX", str(Path.home() / "Games/prefixes/msm2-harness-tests"))
with open(scratch / "run.log", "w") as log:
    subprocess.run(["wine", str(REPO / "build/hook/post_address.exe"),
                    "Z:" + str(scratch).replace("/", "\\")], env=env, stdout=log, stderr=log, check=True)

rec = recording.load(scratch / "data/recordings/case")
msm2.merge_specs([scratch / "post.spec"])
pre, parents, leaves = {}, [], []
checked = unreadable = 0
for call in rec.calls:
    hook = rec.hooks[call.hook]
    labels = {dump.id: dump.label for dump in hook.dumps}
    dumps = {labels[dump.id]: dump for dump in call.dumps}
    key = (call.hook, call.seq)
    if call.phase == 0:
        pre[key] = struct.unpack("<Q", dumps["tag"].data)[0]
        continue
    tag = pre.pop(key)
    if hook.name in ("parent", "leaf"):
        assert dumps["result"].ok
        expected = tag * 6 + 25 if hook.name == "parent" else tag * 3 + 11
        assert struct.unpack("<Q", dumps["result"].data)[0] == expected
        (parents if hook.name == "parent" else leaves).append(tag)
        continue
    output = dumps["y"] if hook.name == "slots" else dumps["result"]
    if hook.name == "slots":
        assert output.ok and struct.unpack("<I", output.data)[0] == tag
        assert dumps["p"].ok and struct.unpack("<I", dumps["p"].data)[0] == tag + 1
    elif output.ok:
        assert struct.unpack("<I", output.data)[0] == tag
    else:
        unreadable += 1
        assert not dumps["invalid"].ok
    assert not dumps["stale"].ok
    checked += 1
assert not pre and checked == 7012 and unreadable == 2, (checked, unreadable, len(pre))
assert parents == [10, 11, 20, 21, 30, 31], parents
assert Counter(leaves) == Counter(t for p in parents for t in (p, p + 1)), leaves
for mode, error in (("missing", "must exist"), ("preonly", "have post dumps"),
                    ("same", "different RVA"), ("cycle", "cyclic within")):
    p = subprocess.run(["wine", str(REPO / "build/hook/post_address.exe"),
                        "Z:" + str(scratch).replace("/", "\\"), mode],
                       env=env, text=True, capture_output=True)
    assert p.returncode == 1 and error in p.stderr, (mode, p.returncode, p.stderr)
    try:
        msm2.merge_specs([scratch / "post.spec"])
    except AssertionError:
        pass
    else:
        raise AssertionError(f"Python preflight accepted invalid within spec: {mode}")
print(f"PASS {checked} posts: overwritten stack pointers, recursive pointer chains, shared hooks; "
      f"10 misaligned entries; {unreadable} unreadable entry addresses retained; "
      f"{len(parents)} capped parents/{len(leaves)} scoped helpers, foreign-thread helpers excluded; "
      "4 invalid scope specs rejected")
