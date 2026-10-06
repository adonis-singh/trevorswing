#!/usr/bin/env python3
"""The host's rumble against MSM2's on the same pad script (docs/re/rumble.md): per script row, the motor speeds the
host logged (sbs CSV rumble_left / rumble_right: what MSM2's XInputSetState would send for the host's rumble) and the
ones MSM2 sent (a recording with harness/hook/specs/testset/rumble.spec: rumble_xinput, held until the next send).

  rumble_diff.py <sbs session dir> <config name> [<MSM2 recording with rumble.spec>]

The recording defaults to the config's "msm2". Prints each burst (rows where either side is nonzero, joined across
gaps under GAP rows): its rows, first nonzero row on each side, peak speeds, rows with equal speeds; then totals.
"""
import csv
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "harness"))
import recording as R  # noqa: E402

GAP = 30


def msm2_rows(rec_dir: Path) -> dict:
    s0 = json.loads((rec_dir / "session.json").read_text())["script_start_frame"]
    rec = R.load(rec_dir, hooks={"rumble_xinput"})
    if "rumble_xinput" not in {h.name for h in rec.hooks.values()}:
        raise RuntimeError(f"{rec_dir}: no rumble_xinput hook (harness/hook/specs/testset/rumble.spec)")
    label = {d.id: d.label for h in rec.hooks.values() for d in h.dumps}
    sent = {}
    for c in rec.calls:
        r = R.regs({label[x.id]: x.data for x in c.dumps}["regs"])
        speed = [int(struct.unpack("<f", r["xmm"][i][:4])[0] * 65535) & 0xffff for i in (1, 2)]  # 0x3222230
        sent[c.frame - s0] = tuple(speed)
    held, cur, out = sorted(sent), (0, 0), {}
    last = max(f.index for f in rec.frames) - s0
    for row in range(0, last + 1):
        cur = sent.get(row, cur)
        out[row] = cur
    return out


def main(sdir, name, rec=None):
    sdir = Path(sdir)
    meta = json.loads((sdir / f"sbs_{name}.json").read_text())
    rec_dir = ROOT / (rec or meta["msm2"])
    m = msm2_rows(rec_dir)
    f0 = meta["padscript_start"]["frame"]
    h = {int(r["frame"]) - f0: (int(r["rumble_left"]), int(r["rumble_right"]))
         for r in csv.DictReader(open(sdir / f"sbs_{name}.csv")) if r["host"] != "gta"}
    rows = sorted(set(h) & set(m))
    hot = [s for s in rows if any(h[s]) or any(m[s])]
    bursts, cur = [], []
    for s in hot:
        if cur and s - cur[-1] > GAP:
            bursts.append(cur)
            cur = []
        cur.append(s)
    if cur:
        bursts.append(cur)
    eq_total = 0
    for b in bursts:
        rs = range(b[0], b[-1] + 1)
        fh = next((s for s in rs if any(h[s])), None)
        fm = next((s for s in rs if any(m[s])), None)
        eq = sum(h[s] == m[s] for s in rs)
        eq_total += eq
        ph = max(max(h[s]) for s in rs)
        pm = max(max(m[s]) for s in rs)
        print(f"rows {b[0]:5d}-{b[-1]:5d}  first host {fh}  msm2 {fm}  peak host {ph:5d}  msm2 {pm:5d}  equal {eq}/{len(rs)}")
    print(f"{len(bursts)} bursts over {len(rows)} hosted rows; rows with equal speeds {eq_total}/{sum(b[-1] - b[0] + 1 for b in bursts)}")


if __name__ == "__main__":
    main(*sys.argv[1:])
