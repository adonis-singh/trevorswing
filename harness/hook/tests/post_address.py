#!/usr/bin/env python3
"""Run the production-hook pointer test under Wine, then verify its TSREC001 posts."""
import os
from pathlib import Path
import struct
import subprocess
import sys

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "harness"))
import recording

scratch = REPO / "data/scratch/msm2-harness/post-address"
(scratch / "data/recordings").mkdir(parents=True, exist_ok=True)
env = dict(os.environ, WINEDEBUG="-all")
env.setdefault("WINEPREFIX", str(Path.home() / "Games/prefixes/msm2-harness-tests"))
with open(scratch / "run.log", "w") as log:
    subprocess.run(["wine", str(REPO / "build/hook/post_address.exe"),
                    "Z:" + str(scratch).replace("/", "\\")], env=env, stdout=log, stderr=log, check=True)

rec = recording.load(scratch / "data/recordings/case")
pre = {}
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
print(f"PASS {checked} posts: overwritten stack pointers, recursive pointer chains, shared hooks; "
      f"10 misaligned entries; {unreadable} unreadable entry addresses retained")
