#!/usr/bin/env python3
"""Which of GTA's registered system init functions run during a boot to free roam, in which order, on which thread and
with which init type (ecx: 1 core, 2 before map loaded, 4 after map loaded, 8 session), and which files GTA opens
between them.

Boots GTA (gta-re/session.py start under the lock owner engine-traffic) and, while boot.py walks the menus, polls the
hook's control channel until the code at the CVehiclePopulation init 0xf02370 reads as decrypted (equal to
GTA5_Enhanced.dump.exe), then loads gta-re/hook/specs/init.spec (engine/tools/gta_skeleton.py --spec) and files.spec and records as
data/recordings/gta/<name> until free roam; prints the recorded calls in order, nested per thread, with their times, and
each file path with the vtable of the device it resolved to and the functions on its stack (innermost first).

  python3 engine/tools/traffic/gta_init_session.py <name>
  python3 engine/tools/traffic/gta_init_session.py --report <name>     the report of an existing recording
  python3 engine/tools/traffic/gta_init_session.py --writers <name> <held dump>
      with init.spec's g<rva> dumps (gta_skeleton.py --globals): last observed change interval per eight-byte .data
      sample, compared with a held call. --stores appends candidate RIP-relative stores and their owning functions.
      --boot <boot.inc> also reports whether each candidate instruction is present in the translated boot.
      Snapshot intervals and static candidates do not establish which instruction executed a write.
"""
import mmap
import os
import struct
import subprocess
import sys
import threading
import time
from bisect import bisect_left
from pathlib import Path

import pefile

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "engine/tools"))
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
import session  # noqa: E402  (gta-re's; before ctl, which puts gta/harness and its session.py first on the path)
import ctl  # noqa: E402
from gta5 import BASE, img  # noqa: E402
from rec_stacks import after_call  # noqa: E402
from gta_memory import GtaMemory  # noqa: E402
from gta_skeleton import lifted_globals  # noqa: E402

OWNER = "engine-ambient"
PROBE = 0xf02370
HOOKDEF, CALL = 1, 3


def decrypted(boot):
    want = pefile.PE(str(REPO / "data/gta-re/GTA5_Enhanced.dump.exe"), fast_load=True).get_data(PROBE, 16).hex()
    t0 = time.time()
    while True:
        if not boot.is_alive():
            raise RuntimeError("boot ended before the code was decrypted")
        try:
            got = ctl.send("peek", f"img+{PROBE:#x}", "16", timeout=2).split()[-1]
        except (FileNotFoundError, TimeoutError):
            continue
        if got == want:
            return time.time() - t0
        time.sleep(0.005)


def calls(rec):
    """(hook, phase, thread, seq, frame, qpc, {dump label: bytes}) per recorded call."""
    recording_header(rec)
    f = rec.open("rb")
    m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    names, labels, o = {}, {}, 32
    while o + 8 <= len(m):
        typ, ln = struct.unpack_from("<II", m, o)
        if typ == 0 or o + 8 + ln > len(m):
            break
        p = o + 8
        if typ == HOOKDEF:
            h, _, _ = struct.unpack_from("<IQB", m, p)
            (n,) = struct.unpack_from("<H", m, p + 13)
            names[h] = bytes(m[p + 15:p + 15 + n]).decode()
            q = p + 15 + n
            (nd,) = struct.unpack_from("<H", m, q)
            q += 2
            for _ in range(nd):
                did = struct.unpack_from("<H", m, q)[0]
                q += 8
                (n,) = struct.unpack_from("<H", m, q)
                labels[h, did] = bytes(m[q + 2:q + 2 + n]).decode()
                q += 2 + n
                (n,) = struct.unpack_from("<H", m, q)
                q += 2 + n
        elif typ == CALL:
            h, phase, _, _, tid, seq, frame, qpc = struct.unpack_from("<IBBHIQQQ", m, p)
            (nd,) = struct.unpack_from("<H", m, p + 36)
            q, dumps = p + 38, {}
            for _ in range(nd):
                did, ok, kind, size, addr = struct.unpack_from("<HBBIQ", m, q)
                if ok:
                    dumps[labels[h, did]] = bytes(m[q + 16:q + 16 + size])
                q += 16 + size
            yield names[h], phase, tid, seq, frame, qpc, dumps
        o = p + ln
    m.close()
    f.close()


def recording_header(rec):
    with rec.open("rb") as f:
        head = f.read(32)
    if len(head) != 32 or head[:8] != b"TSREC001":
        raise ValueError(f"{rec}: missing TSREC001 header")
    base, frequency = struct.unpack_from("<QQ", head, 8)
    return base, frequency


def record(name):
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    errors = []

    def start():
        try:
            session.start(False)
        except Exception as e:
            errors.append(e)

    boot = threading.Thread(target=start)
    boot.start()
    shots = REPO / f"data/screenshots/gta/{name}"
    shots.mkdir(parents=True, exist_ok=True)
    shot_index = 0

    def shot():
        nonlocal shot_index
        path = shots / f"frame{shot_index:02d}.png"
        shot_index += 1
        subprocess.run([str(REPO / "gta/harness/gta.sh"), "shot", str(path)],
                       env=session.ENV, check=True, timeout=25)

    try:
        time.sleep(5)
        print(f"decrypted after {decrypted(boot):.2f} s of polling", flush=True)
        for s in ("init", "files"):
            print("load", s, ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec"), timeout=120), flush=True)
        print("rec_start", ctl.send("rec_start", name), flush=True)
        while boot.is_alive():
            if shot_index < 8:
                try:
                    shot()
                except (subprocess.SubprocessError, OSError) as e:
                    print(f"screenshot: {e}", flush=True)
            boot.join(timeout=15)
        if errors:
            raise errors[0]
        for _ in range(4):
            shot()
            time.sleep(1)
        print("rec_stop", ctl.send("rec_stop", timeout=300), flush=True)
        print("stats", ctl.send("stats"), flush=True)
    finally:
        session.stop()


def report(name):
    rec = REPO / f"data/recordings/gta/{name}/rec.bin"
    base, frequency = recording_header(rec)
    ms = frequency / 1000
    im = img()
    entry, depth, path = {}, {}, {}
    for nm, phase, tid, seq, frame, qpc, d in calls(rec):
        pad = "  " * depth.get(tid, 0)
        if nm == "file_device":
            if phase == 0:
                stack = d.get("stack", b"")
                words = struct.unpack_from(f"<{len(stack) // 8}Q", stack)
                rets = [w - base for w in words if base + 0x1000 <= w < base + len(im.mem) and after_call(im, w - base)]
                via = " < ".join(f"{(im.func_of(r) or (r,))[0]:x}" for r in rets[:5])
                path[seq] = d.get("path", b"<unreadable>").split(b"\0")[0].decode(errors="replace") + f" via {via}"
            else:
                device = d.get("device", b"")
                vt = struct.unpack_from("<Q", device)[0] if len(device) == 8 else 0
                print(f"frame {frame:6d} t{tid:<6d} {pad}file {path.pop(seq)} -> device vtable {vt - base:#x}")
        elif phase == 0:
            entry[nm, seq] = qpc
            rcx = struct.unpack_from("<Q", d["regs"], 256 + 8)[0]
            print(f"frame {frame:6d} t{tid:<6d} {pad}{nm} type {rcx & 0xffffffff:#x}")
            depth[tid] = depth.get(tid, 0) + 1
        else:
            depth[tid] -= 1
            print(f"frame {frame:6d} t{tid:<6d} {'  ' * depth[tid]}{nm} returned after {(qpc - entry[nm, seq]) / ms:.1f} ms")


def lifted_sites(path):
    """Index generated instruction comments by containing definition, ignoring forward declarations.

    Presence is translation coverage only: it does not show that boot executed the instruction or reached its
    containing function. In particular an open-site translation may have only a prefix of a function.
    """
    import re
    definitions, sites, owner = set(), {}, None
    definition = re.compile(r"static void f([0-9a-f]+)\(Cpu& c\) \{")
    instruction = re.compile(r"\s+// ([0-9a-f]+): ")
    with Path(path).open() as source:
        for line in source:
            match = definition.match(line)
            if match:
                owner = int(match[1], 16)
                definitions.add(owner)
            elif owner is not None:
                match = instruction.match(line)
                if match:
                    sites[int(match[1], 16)] = owner
    return definitions, sites


def writers(name, held, boot=None):
    rec = REPO / f"data/recordings/gta/{name}/rec.bin"
    base, _ = recording_header(rec)
    # The decrypted dump's .data already contains live state. Boot comparisons start from the installed file.
    pe = pefile.PE(str(ctl.gtalock.GAME / "GTA5_Enhanced.exe"), fast_load=True)
    size = pe.OPTIONAL_HEADER.SizeOfImage
    rvas = lifted_globals(pe, REPO / "engine/src/traffic/lifted")

    def normalized(v, b):
        return ("image", v - b) if b <= v < b + size else ("bits", v)

    def show(v, b):
        return "-" if v is None else f"img+{v - b:x}" if base_image(v, b) else f"{v:016x}"

    def base_image(v, b):
        return b <= v < b + size

    # Each G(rva) is an eight-byte sample, not necessarily the full object or the actual instruction's access size.
    file_state = {r: struct.unpack("<Q", pe.get_data(r, 8).ljust(8, b"\0"))[0] for r in rvas}
    latest = {r: normalized(v, pe.OPTIONAL_HEADER.ImageBase) for r, v in file_state.items()}
    last, end, stack, prev, snapshots = {}, {}, {}, None, 0
    for nm, phase, tid, seq, frame, qpc, d in calls(rec):
        if not nm.startswith("init_"):
            continue
        runs = [(int(k[1:], 16), v) for k, v in d.items() if k.startswith("g") and k != "regs"]
        word = {r: struct.unpack_from("<Q", b, r - p)[0] for r in rvas for p, b in runs if p <= r and r + 8 <= p + len(b)}
        if not word:
            raise ValueError(f"{nm} phase {phase}: no global dumps; record with gta_skeleton.py --globals")
        thread = stack.setdefault(tid, [])
        if phase == 0:
            call = f"{nm[5:].rsplit('_', 1)[0]} type {struct.unpack_from('<Q', d['regs'], 256 + 8)[0] & 0xffffffff}"
            step = "before first snapshot" if prev is None else f"between {prev} and {call}"
            thread.append((nm, seq, call))
            prev = f"the start of {call}"
        else:
            if not thread or thread[-1][:2] != (nm, seq):
                raise ValueError(f"unpaired init return: {nm} thread {tid} seq {seq}")
            _, _, call = thread.pop()
            step = f"during {call}"
            prev = call
        snapshots += 1
        for r, v in word.items():
            if normalized(v, base) != latest[r]:
                last[r] = step
            latest[r] = normalized(v, base)
            end[r] = v
    if not snapshots:
        raise ValueError(f"{rec}: no init snapshots")
    if any(stack.values()):
        raise ValueError(f"{rec}: incomplete init calls at end of recording")
    mem = GtaMemory(held)
    hb = mem.image_base
    by_step = {}
    stores = static_stores(rvas) if boot or "--stores" in sys.argv else {}
    definitions, sites = lifted_sites(boot) if boot else (set(), {})
    coverage = {"instruction present": set(), "function only": set(), "absent": set()}
    print(f"{len(rvas)} eight-byte global samples; {snapshots} snapshots; {len(last)} changed from file state")
    print("Intervals are observations, not executed-writer attribution; candidates include overlapping stores.")
    if boot:
        print(f"Boot coverage: {boot}; {len(definitions)} definitions/{len(sites)} instruction sites. "
              "Presence is not execution or proof that a dependency was initialized.")
    for r in rvas:
        a = hb + r
        page = mem.page(a & ~0xfff)
        data = page[a & 0xfff:] if page is not None else b""
        if 0 < len(data) < 8:
            following = mem.page((a & ~0xfff) + 0x1000)
            data += following if following is not None else b""
        v = struct.unpack_from("<Q", data)[0] if len(data) >= 8 else None
        step = last.get(r, "unchanged in captured snapshots" if r in end else "not captured")
        by_step.setdefault(step, []).append(r)
        same = r in end and v is not None and normalized(v, hb) == normalized(end[r], base)
        print(f"{r:x} {step}: boot {show(end.get(r), base)}, held {show(v, hb)}"
              f"; {'same normalized bits' if same else 'different or unavailable held sample'}")
        for fn, site, target, width in stores.get(r, ()):
            status = ("instruction present" if sites.get(site) == fn else
                      "function only" if fn in definitions else "absent")
            coverage[status].add((fn, site))
            print(f"  candidate store fn {fn:x} insn {site:x} -> {target:x}+{width:x}"
                  + (f"; boot {status}" if boot else ""))
    mem.map.close()
    mem.file.close()
    print("\nglobal samples by last observed change interval:")
    for step, rs in sorted(by_step.items(), key=lambda kv: -len(kv[1])):
        print(f"  {len(rs):5d} {step}: {' '.join(f'{r:x}' for r in rs[:6])}{' ...' if len(rs) > 6 else ''}")
    if boot:
        print("\nunique candidate store instructions by boot translation coverage:")
        for status, pairs in coverage.items():
            print(f"  {len(pairs):5d} {status}")


def static_stores(rvas):
    """Candidate RIP-relative stores overlapping eight-byte samples, confirmed by the existing xref decoder."""
    import capstone
    from capstone import x86
    import xref
    im = img()
    refs = xref._load(xref.RIP_NPZ)
    targets, positions = refs["tgt"], refs["pos"]
    stores, decoded = {}, {}
    for r in rvas:
        # The xref cache's computed target can be 0..4 bytes short when the instruction has an immediate.
        # Decode each displacement position once; neighboring samples otherwise repeat whole function sweeps.
        lo, hi = bisect_left(targets, r - 67), bisect_left(targets, r + 8)
        for position in positions[lo:hi]:
            p = int(position)
            if p not in decoded:
                decoded[p] = []
                ins = xref.insn_containing(p)
                if ins is not None and ins.address + ins.disp_offset == BASE + p:
                    for op in ins.operands:
                        if (op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP
                                and op.access & capstone.CS_AC_WRITE):
                            site = ins.address - BASE
                            fn = im.func_of(site)
                            decoded[p].append((fn[0] if fn else site, site,
                                               site + ins.size + op.mem.disp, op.size))
            for fn, site, target, width in decoded[p]:
                if target < r + 8 and target + width > r:
                    stores.setdefault(r, set()).add((fn, site, target, width))
    return {r: sorted(v) for r, v in stores.items()}


if __name__ == "__main__":
    if sys.argv[1] == "--writers":
        boot = sys.argv[sys.argv.index("--boot") + 1] if "--boot" in sys.argv else None
        writers(sys.argv[2], sys.argv[3], boot)
        sys.exit()
    if sys.argv[1] != "--report":
        record(sys.argv[1])
    report(sys.argv[-1])
