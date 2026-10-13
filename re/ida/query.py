# IDAPython side of re/ida.sh: answers a job file against the IDA database of Spider-Man2.exe (data/re/ida/msm2.i64).
#   idat -A -S"re/ida/query.py <job.json> <out.txt>" data/re/ida/msm2.i64
# The job: {"cmd": "xrefs" | "callers" | "decomp" | "strings", "args": [...], "repo": "<repo root>"}; RVAs are hex.
# The database is not saved (DBFL_KILL): queries leave it as the analysis made it.
import bisect
import json
import os

import ida_bytes
import ida_funcs
import ida_hexrays
import ida_name
import ida_xref
import idaapi
import idautils
import idc

job = json.load(open(idc.ARGV[1]))
repo = job["repo"]
BASE = idaapi.get_imagebase()
out = []


def table(path, key, cols):
    rows = {}
    if os.path.exists(path):
        for line in open(path):
            p = line.rstrip("\n").split("\t")
            if line.startswith("#") or len(p) <= max(cols + [key]) or not all(c in "0123456789abcdef" for c in p[key]):
                continue
            rows[int(p[key], 16)] = [p[c] for c in cols]
    return rows


names = table(os.path.join(repo, "re/names.tsv"), 0, [1])  # the project's own names by function RVA
vts = table(os.path.join(repo, "data/re/rtti.tsv"), 4, [5, 7])  # vtable RVA -> slots, class (re/rtti.py)
vt_keys = sorted(vts)


def fname(ea):
    f = ida_funcs.get_func(ea)
    if not f:
        return "-", "(no function)"
    rva = f.start_ea - BASE
    own = names.get(rva)
    return f"{rva:x}", own[0] if own else (ida_name.get_name(f.start_ea) or "")


def vtable_of(ea):  # "Class slot n" when ea lies in a vtable of the RTTI table
    rva = ea - BASE
    i = bisect.bisect_right(vt_keys, rva) - 1
    if i < 0:
        return None
    vt = vt_keys[i]
    slots, cls = vts[vt]
    n = (rva - vt) // 8
    return f"vtable {cls} (0x{vt:x}) slot {n} (+0x{n * 8:x})" if 0 <= n < int(slots) else None


def nearest_name(ea):  # (address, name) of the closest named item at or before ea, within 4096 items
    for _ in range(4096):
        n = ida_name.get_name(ea)
        if n:
            return ea, n
        ea = idc.prev_head(ea)
        if ea == idc.BADADDR:
            break
    return None


def xrefs(ea):
    rows = []
    for x in idautils.XrefsTo(ea, 0):
        if x.type == ida_xref.fl_F:  # ordinary flow from the previous instruction
            continue
        frm, kind = x.frm, idautils.XrefTypeName(x.type)
        vt = None if ida_funcs.get_func(frm) else vtable_of(frm)
        if vt:
            rows.append((frm, f"{frm - BASE:x}\t{kind}\t{vt}"))
        elif ida_funcs.get_func(frm):
            f, n = fname(frm)
            rows.append((frm, f"{frm - BASE:x}\t{kind}\tin {f} {n}"))
        else:  # data: the segment and the nearest name before it
            head = ida_bytes.get_item_head(frm)
            near = nearest_name(head)
            where = f"{near[1]}+0x{frm - near[0]:x}" if near else "?"
            rows.append((frm, f"{frm - BASE:x}\t{kind}\tdata {idc.get_segm_name(frm)} {where}"))
    return [r for _, r in sorted(rows)]


def callers(ea, depth, seen, indent):
    for line in xrefs(ea):
        out.append("  " * indent + line)
        p = line.split("\t")
        if depth > 1 and p[2].startswith("in ") and p[2].split()[1] != "-":
            f = BASE + int(p[2].split()[1], 16)
            if f not in seen:
                seen.add(f)
                callers(f, depth - 1, seen, indent + 1)


cmd, args = job["cmd"], job["args"]
if cmd == "xrefs":
    for a in args:
        ea = BASE + int(a, 16)
        out.append(f"== references to {a} ({fname(ea)[1]})")
        out += xrefs(ea)
elif cmd == "callers":
    depth = int(job.get("depth", 2))
    for a in args:
        ea = BASE + int(a, 16)
        out.append(f"== callers of {a} ({fname(ea)[1]}), depth {depth}")
        callers(ea, depth, {ea}, 0)
elif cmd == "decomp":
    ida_hexrays.init_hexrays_plugin()
    d = os.path.join(repo, "data/re/ida/decomp")
    os.makedirs(d, exist_ok=True)
    for a in args:
        ea = BASE + int(a, 16)
        f = ida_funcs.get_func(ea)
        try:
            text = str(ida_hexrays.decompile(f.start_ea)) if f else None
        except ida_hexrays.DecompilationFailure as e:
            text, f = None, None
            out.append(f"{a}: decompilation failed: {e}")
        if text:
            path = os.path.join(d, f"{f.start_ea - BASE:x}.c")
            open(path, "w").write(f"// RVA 0x{f.start_ea - BASE:x} (Hex-Rays, re/ida.sh decomp)\n{text}\n")
            out.append(f"{a}: {path} ({text.count(chr(10))} lines)")
        elif f is None:
            out.append(f"{a}: no function")
elif cmd == "data":  # qwords from an address, each resolved to a function or a name: tables of handlers, vtables
    n = int(job.get("depth", 2))
    for a in args:
        ea = BASE + int(a, 16)
        out.append(f"== {n} qwords at {a} ({idc.get_segm_name(ea)})")
        for k in range(n):
            v = ida_bytes.get_qword(ea + 8 * k)
            what = ""
            if BASE <= v < BASE + 0x10000000:
                f, nm = fname(v)
                what = f"fn {f} {nm}" if f != "-" else f"{idc.get_segm_name(v)} {ida_name.get_name(v) or ''}"
            out.append(f"  +0x{8 * k:x}\t{v:016x}\t{what}")
elif cmd == "strings":
    for s in idautils.Strings():
        text = str(s)
        if any(a.lower() in text.lower() for a in args):
            out.append(f"== {s.ea - BASE:x} {text!r}")
            out += xrefs(s.ea)
else:
    out.append(f"unknown command {cmd}")
open(idc.ARGV[2], "w").write("\n".join(out) + "\n")
idaapi.set_database_flag(idaapi.DBFL_KILL)
idc.qexit(0)
