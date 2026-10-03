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
if sys.argv[1:] == ["--upload"]:
    # Run the executable's upload mode under Proton/display first; bare Wine has no supported D3D12 device.
    rec = recording.load(scratch / "data/recordings/upload")
    assert len(rec.frames) == 1 and rec.frames[0].dt == b"\x35" * 8
    assert len(rec.calls) == 2 and rec.calls[0].phase == 0 and rec.calls[1].phase == 1
    dump = rec.calls[0].dumps[0]
    assert dump.ok and dump.data == b"\x35" * 4096
    assert struct.unpack("<Q", rec.calls[1].dumps[0].data)[0] == 73
    print("PASS native D3D12 mapped upload: 4096 exact recorded bytes + frame dt, native return73 intact")
    sys.exit(0)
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

with open(scratch / "memory.log", "w") as log:
    subprocess.run(["wine", str(REPO / "build/hook/post_address.exe"),
                    "Z:" + str(scratch).replace("/", "\\"), "memory"],
                   env=env, stdout=log, stderr=log, check=True)
memory = recording.load(scratch / "data/recordings/memory")
pre, returns = [], []
for call in memory.calls:
    hook = memory.hooks[call.hook]
    labels = {dump.id: dump.label for dump in hook.dumps}
    dumps = {labels[d.id]: d for d in call.dumps}
    if call.phase == 1:
        returns.append(struct.unpack("<Q", dumps["result"].data)[0])
        continue
    raw, pointed = dumps["bytes"], dumps["pointed"]
    if raw.ok:
        assert len(raw.data) == 4096 and raw.data[8:] == b"\x5a" * 4088
    else:
        assert not raw.data
    if pointed.ok:
        assert pointed.data == b"\x6b" * 8
    else:
        assert not pointed.data
    pre.append((raw, pointed))
assert len(pre) == len(returns) == 1004 and set(returns) == {73}
assert pre[0][0].ok and pre[0][1].ok
assert all(not pointed.ok for _, pointed in pre[1:])
assert all(not pre[i][0].ok for i in (2, 3))
assert any(not raw.ok for raw, _ in pre[4:]), "concurrent unreadable ranges were not exercised"
assert len(memory.frames) == 1004
assert all(not memory.frames[i].dt for i in (2, 3))
assert all(not frame.dt or len(frame.dt) == 8 for frame in memory.frames)
print("PASS 1004 memory pre/post pairs + frame ticks: freed/protected/guarded reads absent, "
      "concurrent readable bytes exact, native return73 unchanged")

with open(scratch / "emission.log", "w") as log:
    subprocess.run(["wine", str(REPO / "build/hook/post_address.exe"),
                    "Z:" + str(scratch).replace("/", "\\"), "emission"], env=env, stdout=log, stderr=log, check=True)
rec = recording.load(scratch / "data/recordings/emission")
msm2.merge_specs([scratch / "emission.spec"])
pre, checked = {}, 0
for c in rec.calls:
    h = rec.hooks[c.hook]
    if h.name != "emit":
        continue
    ids = {d.id: d.label for d in h.dumps if d.phase == c.phase}
    ds = {ids[d.id]: d for d in c.dumps}
    if c.phase == 0:
        r = recording.regs(ds["regs"].data)
        assert r["rcx"] == 0x1234
        n = r["r9"] & 0xffffffff
        d = ds["entries"]
        assert d.ok == (n <= 2)
        assert d.data == b"\x67" * (n * 16) if d.ok else not d.data
        pre[c.seq] = (n, r["r9"])
    else:
        n, full = pre.pop(c.seq)
        hdr = ds["header"].data
        used, capacity = struct.unpack_from("<HH", hdr, 4)
        assert used == n * 4 and capacity in (8, 16)
        ptr = struct.unpack_from("<Q", hdr, 16)[0]
        d = ds["commands"]
        assert d.ok == (n * 4 <= min(16, capacity) and (ptr != 0 or n == 0))
        assert d.data == b"\x39" * (n * 4) if d.ok else not d.data
        assert struct.unpack("<Q", ds["result"].data)[0] == full + 113
        checked += 1
assert checked == 24 and not pre
print("PASS hero-only emission: 24 paired calls, resets budget per entry, cross-thread matches, guarded extent checks")

assert not recording.load(scratch / "data/recordings/emission-restart").calls
print("PASS recording restart clears owner identity and budget")
