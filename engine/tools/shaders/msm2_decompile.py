"""Decompiles MSM2 shader programs to GLSL and names their constant-buffer accesses.

MSM2's programs are IGSH records: an SM5 DXBC container (its RDEF names the constant buffers, their members and
the resources) followed by the same program as SM6.6 DXIL. A material graph holds its programs in DAT1 section
0xbbfc8900; the global passes are embedded in Spider-Man2.exe. dxil-spirv translates the DXIL and
decompile.annotate rewrites each `_X._m0[Ku].c` access to `cbuffer.member.c` from the SM5 twin's RDEF.

Program index = DXBC container order in the graph section or the exe (the SM5 half; the DXIL is index + 1), as in
docs/re/webline-render.md. The exe names its programs in a .data table (exe_names).

Lifting (as engine/tools/lift.py does CPU code): `lift <exe program name> <out.comp>` writes the program's DXIL as
compilable GLSL for the engine: dxil-spirv --force-precise (every float op NoContraction, as MSM2's DXIL leaves
no contraction to the driver) with the PreciseFMA quirk (a DXIL mad stays one fused fma, as dxil-spirv translates
it for the game; force-precise alone splits it into a rounded mul and add), resources renamed to their RDEF names and bound at set LIFT_SETS[kind], binding =
HLSL register. Constant buffers stay vec4 _m0[N] arrays (HLSL packing puts vectors where std140 cannot); the
header lists their members by byte offset.

Usage: msm2_decompile.py <material graph asset path | exe> <out_dir> [regex on the file stem]
       (run with data/venv/bin/python; writes <out_dir>/<index:04d>_<stage>[_<exe program name>].glsl)
       msm2_decompile.py lift <exe program name> <out.comp>
"""
import re
import struct
import subprocess
import sys
from pathlib import Path

import pefile

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "assets"))
from decompile import DXIL_SPIRV, annotate  # noqa: E402
from msm2lib import core  # noqa: E402

GRAPH_PROGRAMS = 0xBBFC8900
STAGES = ("ps", "vs", "gs", "hs", "ds", "cs")
# RDEF scalar/vector members as decompile.py's fxdb type codes (float .. float4); matrices and structs are 0.
VECTOR_TYPE = {1: 9, 2: 10, 3: 11, 4: 12}
# RDEF resource types (D3D_SHADER_INPUT_TYPE) by binding kind, and the descriptor set of each kind in lifted code
RDEF_KINDS = {"cbv": (0, 1), "srv": (2, 5, 7), "uav": (4, 6, 8, 9, 10, 11), "sampler": (3,)}
LIFT_SETS = {"cbv": 0, "srv": 1, "sampler": 3, "uav": 5}


def chunks(c):
    return {c[o:o + 4].decode("latin1"): c[o + 8:o + 8 + struct.unpack_from("<I", c, o + 4)[0]]
            for o in struct.unpack_from(f"<{struct.unpack_from('<I', c, 28)[0]}I", c, 32)}


def containers(b):
    """DXBC containers in file order, as (offset, bytes)."""
    out = []
    for m in re.finditer(b"DXBC", b):
        n = struct.unpack_from("<I", b, m.start() + 24)[0]
        c = b[m.start():m.start() + n]
        if len(c) == n and n >= 64 and any(k in chunks(c) for k in ("SHEX", "SHDR", "DXIL")):
            out.append((m.start(), c))
    return out


def exe_names(b):
    """Names of the exe's programs by file offset of their SM5 container. Spider-Man2.exe's .data holds 32-byte
    entries {u64 hash, IGSH record pointer, u32 size, u32 hash, name pointer ("ComputeShaders/CS_..." etc.)}; the
    IGSH record is {"IGSH", u32 SM5 size, u32 DXIL size} followed by the SM5 container."""
    pe = pefile.PE(data=b, fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase

    def offset(va):
        rva = va - base
        for s in pe.sections:
            if s.VirtualAddress <= rva < s.VirtualAddress + s.SizeOfRawData:
                return s.PointerToRawData + rva - s.VirtualAddress
        return None

    data = next(s for s in pe.sections if s.Name.rstrip(b"\0") == b".data")
    names = {}
    for q in range(data.PointerToRawData, data.PointerToRawData + data.SizeOfRawData - 32, 8):
        record, name = struct.unpack_from("<Q", b, q + 8)[0], struct.unpack_from("<Q", b, q + 24)[0]
        ro, no = offset(record), offset(name)
        if ro is None or no is None or b[ro:ro + 4] != b"IGSH" or not b[no:no + 1].isalpha():
            continue
        names[ro + 12] = cstr(b, no).rsplit("/", 1)[-1]
    return names


def cstr(b, o):
    return b[o:b.index(b"\0", o)].decode("latin1")


def leaves(r, toff, base, name, out):
    cls, typ, rows, cols, elems, nmem, moff = struct.unpack_from("<HHHHHHI", r, toff)
    if not nmem:
        t = VECTOR_TYPE.get(cols, 0) if rows == 1 else 0
        out.append((t, base, name, elems))
        return
    for i in range(nmem):
        mn, mt, mo = struct.unpack_from("<III", r, moff + 12 * i)
        leaves(r, mt, base + mo, cstr(r, mn), out)


def cbuffers(rdef):
    """RDEF constant buffers as decompile.annotate takes them: register, size, name, leaf members."""
    ncb, cbo, nres, reso = struct.unpack_from("<IIII", rdef, 0)
    reg = {}
    for i in range(nres):
        name, typ, _, _, _, bind = struct.unpack_from("<6I", rdef, reso + 32 * i)
        if typ == 0:
            reg[cstr(rdef, name)] = bind
    out = []
    for i in range(ncb):
        name, nv, vo, size = struct.unpack_from("<4I", rdef, cbo + 24 * i)
        if cstr(rdef, name) not in reg:
            continue
        members = []
        for k in range(nv):
            vn, voff, _, _, vt = struct.unpack_from("<5I", rdef, vo + 40 * k)
            leaves(rdef, vt, voff, cstr(rdef, vn), members)
        out.append({"register": reg[cstr(rdef, name)], "size": size, "name": cstr(rdef, name), "members": members})
    return out


def bindless(glsl, rdef):
    """Names the DXIL's bindless material textures and samplers. Its b15 block (6 float4) holds u16 heap indices:
    float4 0-3 texture slots 0-31, float4 4-5 sampler slots 0-15, low half first; slot n is the SM5 twin's tn / sn."""
    ncb, cbo, nres, reso = struct.unpack_from("<IIII", rdef, 0)
    names = {}
    for i in range(nres):
        name, typ, _, _, _, bind = struct.unpack_from("<6I", rdef, reso + 32 * i)
        names[(typ, bind)] = cstr(rdef, name)
    m = re.search(r"layout\(set = 0, binding = 15, std140\) uniform \w+\s*\{\s*vec4 _m0\[6\];\s*\}\s*(_\d+);", glsl)
    if not m:
        return glsl

    def sub(x):
        slot = (int(x.group(2)) % 4) * 8 + "xyzw".index(x.group(3)) * 2 + (x.group(4) == ">> 16u")
        typ = 3 if int(x.group(2)) >= 4 else 2
        key = (typ, slot)
        if key not in names:
            sys.exit(f"bindless {'sampler' if typ == 3 else 'texture'} slot {slot} has no SM5 resource")
        return names[key]

    return re.sub(r"(_\d+)\[floatBitsToUint\(" + m.group(1) + r"\._m0\[(\d)u\]\)\.([xyzw]) (>> 16u|& 65535u)\]", sub, glsl)


def exe_program(b, name):
    """The SM5 container and the DXIL of the exe program called name."""
    names = exe_names(b)
    cs = containers(b)
    i = next(i for i, (at, _) in enumerate(cs) if names.get(at) == name)
    return cs[i][1], cs[i + 1][1]


def lift(name, out):
    b = (Path(core.GAME_DIR) / "Spider-Man2.exe").read_bytes()
    sm5, dxil = exe_program(b, name)
    rdef = chunks(sm5)["RDEF"]
    ncb, cbo, nres, reso = struct.unpack_from("<IIII", rdef, 0)
    names = {}
    for i in range(nres):
        rn, typ, _, _, _, bind = struct.unpack_from("<6I", rdef, reso + 32 * i)
        kind = next(k for k, types in RDEF_KINDS.items() if typ in types)
        names[(kind, bind)] = cstr(rdef, rn)
    path = out.with_suffix(".dxil")
    path.write_bytes(dxil)
    glsl = subprocess.run([str(DXIL_SPIRV), str(path), "--glsl", "--force-precise", "--shader-quirk", "13", "--output",
                           "/dev/stdout"], capture_output=True, text=True, check=True).stdout
    path.unlink()

    def kind(decl):
        if "std140) uniform" in decl:
            return "cbv"
        if re.search(r"uniform (sampler|samplerShadow) ", decl):
            return "sampler"
        if re.search(r"uniform (\w+ )*[iu]?image\w+ ", decl):
            return "uav"
        if re.search(r"uniform [iu]?(texture\w+|samplerBuffer) ", decl):
            return "srv"
        sys.exit(f"{name}: no binding kind for {decl}")

    renames = {}

    def sub(m):
        k, binding = kind(m.group(0)), int(m.group(2))
        rname = names[(k, binding)]
        renames[m.group(3)] = rname
        decl = m.group(0).replace(f"set = {m.group(1)}", f"set = {LIFT_SETS[k]}", 1)
        if k == "cbv":
            return re.sub(r"uniform \w+(\s*\{[^}]*\})\s*_\d+;", rf"uniform {rname}Block\1 {rname};", decl)
        return decl[:decl.rindex(m.group(3))] + rname + ";"

    decls = r"layout\(set = (\d+), binding = (\d+)[^)]*\) uniform (?:[^;{]*?\{[^}]*\}\s*|[^;{]*? )(_\d+);"
    if len(re.findall(decls, glsl)) != glsl.count("layout(set = "):
        sys.exit(f"{name}: a declaration the lift does not know")
    glsl = re.sub(decls, sub, glsl)
    if len(renames) != len(names):
        sys.exit(f"{name}: declarations not lifted ({len(renames)} of {len(names)} resources)")
    glsl = re.sub(r"\b_\d+\b", lambda m: renames.get(m.group(0), m.group(0)), glsl)
    hdr = (f"// {name} from Spider-Man2.exe, lifted from its DXIL by engine/tools/shaders/msm2_decompile.py (regenerate:\n"
           "// engine/tools/shaders/lift_msm2.sh). Bindings: CBV set 0, SRV set 1, sampler set 3, UAV set 5, binding = register.\n")
    hdr += "".join(f"// cbuffer {cb['name']} b{cb['register']} size {cb['size']}: "
                   + ", ".join(f"{n}{f'[{e}]' if e else ''}@{o}" for _, o, n, e in cb["members"]) + "\n"
                   for cb in cbuffers(rdef))
    out.write_text(hdr + glsl)
    print(f"{out}: {len(renames)} resources")


def main():
    if sys.argv[1] == "lift":
        return lift(sys.argv[2], Path(sys.argv[3]))
    src, out = sys.argv[1], Path(sys.argv[2])
    pattern = re.compile(sys.argv[3] if len(sys.argv) > 3 else "")
    if src == "exe":
        b = (Path(core.GAME_DIR) / "Spider-Man2.exe").read_bytes()
    else:
        d = core.extract_by_name(src)
        o, size = core.read_dat1_sections(d, 16)[1][GRAPH_PROGRAMS]
        b = d[o:o + size]
    names = exe_names(b) if src == "exe" else {}
    out.mkdir(parents=True, exist_ok=True)
    cs = containers(b)
    for i, (at, c) in enumerate(cs):
        info = chunks(c)
        if "RDEF" not in info or i + 1 == len(cs) or "DXIL" not in chunks(cs[i + 1][1]):
            continue
        stage = STAGES[struct.unpack_from("<I", info.get("SHEX") or info["SHDR"], 0)[0] >> 16]
        stem = f"{i:04d}_{stage}" + (f"_{names[at]}" if at in names else "")
        if not pattern.search(stem):
            continue
        dxil = out / f"{stem}.dxil"
        dxil.write_bytes(cs[i + 1][1])
        r = subprocess.run([str(DXIL_SPIRV), str(dxil), "--glsl", "--output", "/dev/stdout"], capture_output=True, text=True)
        dxil.unlink()
        if r.returncode != 0:
            print(f"FAILED {stem}: {r.stderr.strip()[:200]}")
            continue
        cbs = cbuffers(info["RDEF"])
        hdr = "".join(f"// cbuffer {cb['name']} b{cb['register']} size {cb['size']}: "
                      + ", ".join(f"{n}{f'[{e}]' if e else ''}@{o}" for _, o, n, e in cb["members"]) + "\n" for cb in cbs)
        (out / f"{stem}.glsl").write_text(hdr + bindless(annotate(r.stdout, cbs), info["RDEF"]))
        print(f"{stem}: {len(cbs)} cbuffers")


if __name__ == "__main__":
    main()
