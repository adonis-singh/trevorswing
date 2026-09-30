#!/usr/bin/env python3
"""Decode a locomotion recording (specs frame.spec + loco.spec) into per-frame rows and per-phase stats.

  python3 gta-re/loco_rec.py data/recordings/gta/<session> [--rows]
"""
import math
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
import recording  # noqa: E402


def f32s(b, n):
    return struct.unpack(f"<{n}f", b[:4 * n])


def rows(rec):
    hook = next(h for h in rec.hooks.values() if h.name == "frame")
    label = {d.id: d.label for d in hook.dumps}
    pads = {p.frame: p for p in rec.pads}
    dts = {f.index: struct.unpack("<f", f.dt)[0] for f in rec.frames}
    out = []
    for c in rec.calls:
        if c.hook != hook.id:
            continue
        w = {label[d.id]: d.data for d in c.dumps if d.ok}
        m = f32s(w["ped_matrix"], 16)
        v = f32s(w["ped_velocity"], 8)
        mbr = f32s(w["ped_mbr"], 6)
        av = f32s(w["anim_velocity"], 4)
        hd = f32s(w["ped_heading"], 4)
        task = w["motion_task"]
        p = pads[c.frame]
        out.append(dict(
            frame=c.frame, dt=dts[c.frame], gta_frame=struct.unpack("<I", w["frame_count"])[0],
            buttons=p.buttons, lx=p.lx, ly=p.ly,
            pos=m[12:15], fwd=m[4:7], vel=v[0:3], ang_vel=v[4:7],
            speed_xy=math.hypot(v[0], v[1]),
            heading=hd[0], desired_heading=hd[1], mbr=mbr, anim_vel=av,
            task_vt=struct.unpack("<Q", task[:8])[0] - rec.image_base,
            task_type=struct.unpack("<H", task[0x34:0x36])[0]))
    return out


def phases(rs):
    cur, start = None, 0
    for i, r in enumerate(rs + [None]):
        key = None if r is None else (r["buttons"], r["lx"], r["ly"])
        if key != cur:
            if cur is not None:
                yield cur, rs[start:i]
            cur, start = key, i


def main():
    rec = recording.load(sys.argv[1])
    rs = rows(rec)
    if "--rows" in sys.argv:
        for r in rs:
            print(r["frame"], f"dt={r['dt']:.5f}", r["gta_frame"], f"btn={r['buttons']:04x}", r["lx"], r["ly"],
                  "pos=%.3f,%.3f,%.3f" % r["pos"], "vel=%.3f,%.3f,%.3f" % r["vel"],
                  f"hd={r['heading']:.4f}/{r['desired_heading']:.4f}",
                  "mbr=" + ",".join(f"{x:.3f}" for x in r["mbr"]),
                  "anim=" + ",".join(f"{x:.3f}" for x in r["anim_vel"]),
                  f"task={r['task_vt']:x}/{r['task_type']:x}")
        return
    gaps = [b["gta_frame"] - a["gta_frame"] for a, b in zip(rs, rs[1:])]
    print(f"frames {len(rs)}, gta frame_count steps: {sorted(set(gaps))}, "
          f"dt mean {sum(r['dt'] for r in rs) / len(rs):.5f}")
    for (btn, lx, ly), ph in phases(rs):
        sp = [r["speed_xy"] for r in ph]
        tail = ph[len(ph) // 2:]
        z = [r["pos"][2] for r in ph]
        print(f"frames {ph[0]['frame']:5d}-{ph[-1]['frame']:5d} btn={btn:04x} lx={lx:6d} ly={ly:6d}: "
              f"speed max {max(sp):.3f} 2nd-half mean {sum(r['speed_xy'] for r in tail) / len(tail):.3f}, "
              f"mbr_y end {ph[-1]['mbr'][2]:.3f}, anim_vel end {ph[-1]['anim_vel'][1]:.3f}, "
              f"z {min(z):.3f}..{max(z):.3f}, heading {ph[0]['heading']:.3f}->{ph[-1]['heading']:.3f}")


if __name__ == "__main__":
    main()
