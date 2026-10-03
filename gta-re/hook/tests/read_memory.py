#!/usr/bin/env python3
"""Check production TSREC001 bytes/pages and returns from the changing-page fixture."""
import os
from pathlib import Path
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording

scratch = ROOT / "data/scratch/msm2-harness/gta-read-memory"
(scratch / "data/recordings/gta").mkdir(parents=True, exist_ok=True)
env = dict(os.environ, WINEDEBUG="-all")
env.setdefault("WINEPREFIX", str(Path.home() / "Games/prefixes/msm2-harness-tests"))
with open(scratch / "run.log", "w") as log:
    subprocess.run(["wine", str(ROOT / "build/gta-re/read_memory.exe"),
                    "Z:" + str(scratch).replace("/", "\\")], env=env, stdout=log, stderr=log, check=True)
rec = recording.load(scratch / "data/recordings/gta/case")
pre, posts, nonempty, nonempty_posts = [], [], [], []
for c in rec.calls:
    h = rec.hooks[c.hook]
    labels = {d.id: d.label for d in h.dumps if d.phase == c.phase}
    if h.name == "nonempty":
        if c.phase == 0:
            d = next(d for d in c.dumps if labels[d.id] == "count")
            assert d.ok
            nonempty.append(struct.unpack("<I", d.data)[0])
        else:
            nonempty_posts.append(recording.regs(c.dumps[0].data)["rax"])
        continue
    if c.phase == 1:
        posts.append(recording.regs(c.dumps[0].data)["rax"])
        continue
    raw = next(d for d in c.dumps if labels[d.id] == "bytes")
    pages = [d for d in c.dumps if labels[d.id] == "reach"]
    if raw.ok:
        assert len(raw.data) == 4096 and raw.data[8:] == b"\x5a" * 4088
    else:
        assert not raw.data
    for page in pages:
        assert page.ok and len(page.data) == 4096
        if page.addr == raw.addr:
            assert page.data[8:] == b"\x5a" * 4088
    pre.append((raw, pages))
assert len(pre) == len(posts) == 1004 and set(posts) == {73}
child = struct.unpack_from("<Q", pre[0][0].data)[0]
assert any(d.addr == child for d in pre[0][1])
assert all(d.addr != child for _, pages in pre[1:] for d in pages)
assert all(not pre[i][0].ok and not pre[i][1] for i in (2, 3))
assert any(not raw.ok for raw, _ in pre[4:]), "concurrent invalid reads were not exercised"
print("PASS 1004 pre/post pairs: freed pages omitted, protected/guarded ranges unreadable, "
      "concurrent readable bytes exact, native return73 unchanged")

assert nonempty == [1, 0xffffffff, 7] and nonempty_posts == [91] * 3
print("PASS nonempty filter: exact nonzero values, zero/protected/null excluded, native returns intact")
