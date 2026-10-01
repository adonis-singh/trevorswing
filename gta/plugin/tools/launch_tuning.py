#!/usr/bin/env python3
"""Point launch tuning snapshot for the GTA host (HostLaunch, msm2host/launch.h), taken from MSM2 recordings made
with the launch spec (pl_*, pe_* hooks). Single items are the first found over the sessions in the order given; the
clip table merges all sessions and stops on a value that differs between two calls.

  launch_tuning.py <out> <session> [<session> ...]      e.g. data/gta/tuning/launch.tpl dev/launch-20

File (little endian): "TSPL0001", HeroPointLaunchConfig 0xf8 (pl_obstacle r14), u32 global byte 0x9e8329
(ObstacleAdjust enable), then for the exit data set getters 0x107c920 (default), 0x107ddf0 (+0x3a5), 0x107d6a0
(+0x3a9): u32 present, PointLaunchExitDataSet 0x130, momentum array 0x180 (zero when absent); the driver at its
first OnEnter 0x13a5300 (0x3b0, pl_enter) and the processor at its first OnEnter 0x1399e70 (0x540, pe_enter); then
the clip table: u32 count, per clip (sorted by hash): u32 clip, u8 live, f32 duration (instance +0x400),
u32 n, n x (u32 tag, f32 EntityConfig_Range 0x3257000), u32 n, n x (u32 tag, u8 found, f32 time) (event lookup
0x3256dd0), u8 has, u8 mode, 8 bytes (payload of event 0xc2b52c3b: +0x138, +0x164), u8 has, u32 (payload +0x144
of event 0x9716c2cb), u8 has, 3 x f32 (0x28cbd40 whole-clip root translation, out +0x14).

The processor asks for a clip's instance (0x28ce180 + 0x28b6720, hooks pe_cinst / anim_instance) before every
range, event, payload and root query on it, so each query belongs to the clip of the last instance request on the
thread.
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

HOOKS = {"pl_obstacle", "pl_set_default", "pl_set_3a5", "pl_set_3a9", "pl_enter", "pe_enter", "pe_cinst",
         "anim_instance", "fn_3257000", "pr_wrange", "pe_event", "pe_pay1", "pe_pay2", "pe_croot"}
SETS = ["pl_set_default", "pl_set_3a5", "pl_set_3a9"]
CLIP_HOOKS = {"pe_cinst", "anim_instance", "fn_3257000", "pr_wrange", "pe_event", "pe_pay1", "pe_pay2", "pe_croot"}


def f32(b, o=0):
    return struct.unpack_from("<f", b, o)[0]


class Clip:
    def __init__(self, h):
        self.hash = h
        self.live = None
        self.dur = None
        self.ranges = {}
        self.events = {}
        self.zip = None
        self.plant = None
        self.root = None

    def put(self, field, key, value):
        d = getattr(self, field)
        if key in d and d[key] != value:
            raise SystemExit(f"clip {self.hash:#x}: {field} {key:#x} is {d[key]} and {value}")
        d[key] = value

    def once(self, field, value):
        old = getattr(self, field)
        if old is not None and old != value:
            raise SystemExit(f"clip {self.hash:#x}: {field} is {old} and {value}")
        setattr(self, field, value)


def scan(session, out, clips):
    rec = recording.load(ROOT / "data/recordings" / session, HOOKS)
    names = {h.id: h.name for h in rec.hooks.values()}
    labels = {(h.id, d.id): (d.phase, d.label) for h in rec.hooks.values() for d in h.dumps}
    clipHooks = "pe_cinst" in names.values()
    cur = {}  # thread -> clip of the last instance request
    pending = {}  # (thread, hook) -> pre dumps
    for c in rec.calls:
        name = names[c.hook]
        if not clipHooks and name in CLIP_HOOKS:
            continue
        d = {}
        for x in c.dumps:
            if x.ok:
                d[labels[(c.hook, x.id)][1]] = x.data
        if c.phase == 0:
            pending[(c.tid, name)] = d
            if name == "pe_cinst":
                h = recording.regs(d["regs"])["r8"] & 0xffffffff
                cur[c.tid] = clips.setdefault(h, Clip(h))
            elif name == "pl_obstacle" and "plcfg" not in out:
                out["plcfg"] = d["plcfg"]
                out["obstacle"] = d["flag"][0]
            elif name == "pl_enter" and "drv" not in out:
                out["drv"] = d["drv"]
            elif name == "pe_enter" and "proc" not in out:
                out["proc"] = d["proc"]
            elif name == "pe_pay2":
                cur[c.tid].once("zip", (d["pay"][0], d["pay"][0x2c:0x34]))
            elif name == "pe_pay1":
                cur[c.tid].once("plant", struct.unpack_from("<I", d["pay"])[0])
            continue
        pre = pending.pop((c.tid, name), {})
        if name in SETS and name not in out:
            out[name] = (d["set"], d.get("mom", b""))
        elif name == "anim_instance":
            clip = cur[c.tid]
            clip.once("live", "inst" in d)
            if "inst" in d:
                clip.once("dur", f32(d["dur"]))
        elif name in ("fn_3257000", "pr_wrange"):
            regs = recording.regs(pre["regs"]) if "regs" in pre else None
            tag = (regs["r8"] if regs else 0x3bff28c9) & 0xffffffff
            cur[c.tid].put("ranges", tag, f32(recording.regs(d["regs"])["xmm"][0]))
        elif name == "pe_event":
            tag = recording.regs(pre["regs"])["r8"] & 0xffffffff
            found = recording.regs(d["regs"])["rax"] != 0
            cur[c.tid].put("events", tag, (found, f32(d["ev"], 8) if found else 0.0))
        elif name == "pe_croot":
            cur[c.tid].once("root", struct.unpack_from("<3f", d["out"], 0x14))


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    out, clips = {}, {}
    for s in sys.argv[2:]:
        scan(s, out, clips)
    for k in ("plcfg", "drv", "proc"):
        if k not in out:
            raise SystemExit(f"no {k} in {sys.argv[2:]}")
    b = bytearray(b"TSPL0001")
    b += out["plcfg"][:0xf8]
    b += struct.pack("<I", out["obstacle"])
    for s in SETS:
        if s in out:
            st, mom = out[s]
            b += struct.pack("<I", 1) + st[:0x130] + mom[:0x180].ljust(0x180, b"\0")
        else:
            b += struct.pack("<I", 0) + bytes(0x130 + 0x180)
    b += out["drv"][:0x3b0] + out["proc"][:0x540]
    b += struct.pack("<I", len(clips))
    for h in sorted(clips):
        c = clips[h]
        if c.live is None:
            raise SystemExit(f"clip {h:#x}: instance request without its result")
        b += struct.pack("<IBf", h, int(c.live), c.dur or 0.0)
        b += struct.pack("<I", len(c.ranges)) + b"".join(struct.pack("<If", t, v) for t, v in sorted(c.ranges.items()))
        b += struct.pack("<I", len(c.events))
        b += b"".join(struct.pack("<IBf", t, int(f), v) for t, (f, v) in sorted(c.events.items()))
        b += struct.pack("<BB", c.zip is not None, c.zip[0] if c.zip else 0) + (c.zip[1] if c.zip else bytes(8))
        b += struct.pack("<BI", c.plant is not None, c.plant or 0)
        b += struct.pack("<B3f", c.root is not None, *(c.root or (0.0, 0.0, 0.0)))
    Path(sys.argv[1]).parent.mkdir(parents=True, exist_ok=True)
    Path(sys.argv[1]).write_bytes(bytes(b))
    print(f"{sys.argv[1]}: {len(b)} bytes, sets {[s for s in SETS if s in out]}, {len(clips)} clips: " +
          ", ".join(f"{h:#x}{'' if clips[h].live else ' (none)'}" for h in sorted(clips)))


if __name__ == "__main__":
    main()
