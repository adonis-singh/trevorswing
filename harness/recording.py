#!/usr/bin/env python3
"""Reader for hook recordings (format: harness/RECORDING_FORMAT.md).

  recording.py summary data/recordings/<session>     counts, frame timing, pad sources
  recording.py frames  data/recordings/<session>     one line per frame: index, qpc delta ms, dt, pad
  recording.py calls   data/recordings/<session> [hook]   one line per call record
"""
import mmap
import struct
import sys
from dataclasses import dataclass, field
from pathlib import Path

HOOKDEF, FRAME, CALL, PAD = 1, 2, 3, 4
CTX_SIZE = 400
GPR_NAMES = ["rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi",
             "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15"]


@dataclass
class DumpDef:
    id: int
    phase: int
    kind: int
    size: int
    label: str
    expr: str


@dataclass
class HookDef:
    id: int
    rva: int
    frame: bool
    name: str
    dumps: list


@dataclass
class Frame:
    index: int
    qpc: int
    dt: bytes


@dataclass
class DumpData:
    id: int
    ok: bool
    kind: int
    addr: int
    data: bytes


@dataclass
class Call:
    hook: int
    phase: int
    tid: int
    seq: int
    frame: int
    qpc: int
    dumps: list


@dataclass
class Pad:
    frame: int
    source: int
    buttons: int
    lt: int
    rt: int
    lx: int
    ly: int
    rx: int
    ry: int
    polls_prev_frame: int


@dataclass
class Recording:
    image_base: int
    qpc_freq: int
    qpc_start: int
    hooks: dict = field(default_factory=dict)
    frames: list = field(default_factory=list)
    calls: list = field(default_factory=list)
    pads: list = field(default_factory=list)


def _str(b, o):
    (n,) = struct.unpack_from("<H", b, o)
    return b[o + 2:o + 2 + n].decode(), o + 2 + n


def _map(path):
    """rec.bin memory-mapped read-only: its pages are file cache the kernel can drop, not process memory."""
    path = Path(path)
    with open(path / "rec.bin" if path.is_dir() else path, "rb") as f:
        return mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)


def load(path, hooks=None):
    """The whole recording in memory, dump data as bytes. hooks: optional set of hook names; CALL records of other
    hooks are skipped."""
    it = stream(path, hooks)
    rec = next(it)
    for r in it:
        if isinstance(r, Frame):
            rec.frames.append(r)
        elif isinstance(r, Call):
            for d in r.dumps:
                d.data = bytes(d.data)
            rec.calls.append(r)
        else:
            rec.pads.append(r)
    return rec


def stream(path, hooks=None):
    """The records in file order without keeping them: first the Recording (its hooks fill in as their definitions
    pass, frames / calls / pads stay empty), then each Frame, Call and Pad. Call dump data are views of the mapped
    file. hooks: optional set of hook names; CALL records of other hooks are skipped."""
    b = _map(path)
    assert b[:8] == b"TSREC001", b[:8]
    rec = Recording(*struct.unpack_from("<QQQ", b, 8))
    yield rec
    m = memoryview(b)
    o = 32
    while o + 8 <= len(b):
        typ, ln = struct.unpack_from("<II", b, o)
        o += 8
        if o + ln > len(b):
            break  # truncated tail of a recording still being written
        p = m[o:o + ln]
        o += ln
        if typ == HOOKDEF:
            p = bytes(p)
            hid, rva, frame = struct.unpack_from("<IQB", p, 0)
            q = 13
            name, q = _str(p, q)
            (nd,) = struct.unpack_from("<H", p, q)
            q += 2
            dumps = []
            for _ in range(nd):
                did, phase, kind, size = struct.unpack_from("<HBBI", p, q)
                q += 8
                label, q = _str(p, q)
                expr, q = _str(p, q)
                dumps.append(DumpDef(did, phase, kind, size, label, expr))
            rec.hooks[hid] = HookDef(hid, rva, bool(frame), name, dumps)
        elif typ == FRAME:
            idx, qpc, dtl = struct.unpack_from("<QQI", p, 0)
            yield Frame(idx, qpc, bytes(p[20:20 + dtl]))
        elif typ == CALL:
            hid, phase, _, _, tid, seq, frame, qpc, nd = struct.unpack_from("<IBBHIQQQH", p, 0)
            if hooks is not None and rec.hooks[hid].name not in hooks:
                continue
            q = 38
            dumps = []
            for _ in range(nd):
                did, ok, kind, ln2, addr = struct.unpack_from("<HBBIQ", p, q)
                q += 16
                dumps.append(DumpData(did, bool(ok), kind, addr, p[q:q + ln2]))
                q += ln2
            yield Call(hid, phase, tid, seq, frame, qpc, dumps)
        elif typ == PAD:
            yield Pad(*struct.unpack_from("<QIHBBhhhhI", p, 0))
        else:
            raise ValueError(f"unknown record type {typ} at {o - 8 - ln}")


def scan(path):
    """Per-hook totals without keeping dump data: {"frames": [(index, qpc)], "qpc_freq", "hooks": {name:
    {"rva", "records_pre", "records_post", "bytes", "unreadable": {"<phase> <label>": n}}}}."""
    b = _map(path)
    assert b[:8] == b"TSREC001", b[:8]
    _, freq, _ = struct.unpack_from("<QQQ", b, 8)
    hooks, dumps, frames, o = {}, {}, [], 32
    while o + 8 <= len(b):
        typ, ln = struct.unpack_from("<II", b, o)
        if o + 8 + ln > len(b):
            break
        p = memoryview(b)[o + 8:o + 8 + ln]
        if typ == HOOKDEF:
            hid, rva, _ = struct.unpack_from("<IQB", p, 0)
            name, q = _str(bytes(p[:]), 13)
            hooks[hid] = {"name": name, "rva": f"{rva:#x}", "records_pre": 0, "records_post": 0,
                          "bytes": 0, "unreadable": {}}
            (nd,) = struct.unpack_from("<H", p, q)
            q += 2
            for _ in range(nd):
                did, phase, _, _ = struct.unpack_from("<HBBI", p, q)
                label, q = _str(bytes(p[:]), q + 8)
                _, q = _str(bytes(p[:]), q)
                dumps[did] = (hid, f"{'post' if phase else 'pre'} {label}")
        elif typ == FRAME:
            frames.append(struct.unpack_from("<QQ", p, 0))
        elif typ == CALL:
            hid, phase = struct.unpack_from("<IB", p, 0)
            h = hooks[hid]
            h["records_post" if phase else "records_pre"] += 1
            h["bytes"] += 8 + ln
            (nd,) = struct.unpack_from("<H", p, 36)
            q = 38
            for _ in range(nd):
                did, ok, _, ln2 = struct.unpack_from("<HBBI", p, q)
                if not ok:
                    lab = dumps[did][1]
                    h["unreadable"][lab] = h["unreadable"].get(lab, 0) + 1
                q += 16 + ln2
        o += 8 + ln
    return {"frames": frames, "qpc_freq": freq, "hooks": {h.pop("name"): h for h in hooks.values()}}


def regs(data):
    """Full register context dump -> dict of gpr name -> int, plus 'xmm' list of 16-byte values."""
    gpr = struct.unpack_from("<16Q", data, 256)
    d = dict(zip(GPR_NAMES, gpr))
    d["rflags"] = struct.unpack_from("<Q", data, 384)[0]
    d["xmm"] = [data[i * 16:(i + 1) * 16] for i in range(16)]
    return d


def summary(path):
    rec, totals = load(path, hooks=set()), scan(path)["hooks"]
    print(f"image base {rec.image_base:#x}, qpc freq {rec.qpc_freq}")
    calls = sum(t["records_pre"] + t["records_post"] for t in totals.values())
    print(f"hooks: {len(rec.hooks)}, frames: {len(rec.frames)}, call records: {calls}, pads: {len(rec.pads)}")
    for h in rec.hooks.values():
        t = totals[h.name]
        print(f"  hook {h.id} {h.name} rva {h.rva:#x} frame={h.frame} dumps={len(h.dumps)} "
              f"call records={t['records_pre'] + t['records_post']}")
    if len(rec.frames) > 1:
        ms = [(b.qpc - a.qpc) * 1000 / rec.qpc_freq for a, b in zip(rec.frames, rec.frames[1:])]
        ms.sort()
        print(f"frame interval ms: min {ms[0]:.3f} median {ms[len(ms) // 2]:.3f} max {ms[-1]:.3f} "
              f"mean {sum(ms) / len(ms):.3f}")
        gaps = [b.index - a.index for a, b in zip(rec.frames, rec.frames[1:]) if b.index - a.index != 1]
        print(f"frame index gaps: {len(gaps)}")
    if rec.pads:
        src = [p.source for p in rec.pads]
        polls = [p.polls_prev_frame for p in rec.pads[1:]]
        print(f"pad records: script {len(src) - src.count(0)}, live {src.count(0)}; "
              f"polls per frame: min {min(polls, default=0)} max {max(polls, default=0)}")


def main():
    cmd, path = sys.argv[1], sys.argv[2]
    if cmd == "summary":
        summary(path)
    elif cmd == "frames":
        rec = load(path, hooks=set())
        pads = {p.frame: p for p in rec.pads}
        prev = None
        for f in rec.frames:
            d = (f.qpc - prev) * 1000 / rec.qpc_freq if prev else 0.0
            prev = f.qpc
            p = pads.get(f.index)
            ps = (f"src={p.source} btn={p.buttons:04x} lt={p.lt} rt={p.rt} l=({p.lx},{p.ly}) "
                  f"r=({p.rx},{p.ry})") if p else ""
            dt = f.dt.hex() if f.dt else "-"
            print(f"{f.index} {d:7.3f}ms dt={dt} {ps}")
    elif cmd == "calls":
        want = sys.argv[3] if len(sys.argv) > 3 else None
        rec = load(path, hooks={want} if want else None)
        for c in rec.calls:
            h = rec.hooks[c.hook]
            if want and h.name != want:
                continue
            ds = " ".join(f"{d.id}:{'ok' if d.ok else 'bad'}@{d.addr:#x}:{d.data[:32].hex()}" for d in c.dumps)
            print(f"f{c.frame} {h.name} {'post' if c.phase else 'pre'} seq={c.seq} tid={c.tid} {ds}")
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
