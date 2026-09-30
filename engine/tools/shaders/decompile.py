"""Decompiles GTA V Enhanced DXIL shaders to GLSL and names their constant-buffer accesses.

dxil-spirv (DXIL -> SPIR-V -> GLSL through SPIRV-Cross) emits constant buffers as `vec4 _m0[N]` arrays. The
metadata that follows each container in the fxdb holds the constant buffers (register, member count, size, name
hash) and their members (type, byte offset, name hash); names are recovered by hashing every identifier string in
the fxdb with joaat. Each `_X._m0[Ku].c` access is rewritten to `cbuffer.member.c`.

Metadata layout as decoded here (little-endian):
  cbuffer header : u8 0x30, u8 0x04, u16 register, u8 ?, u8 ?, u16 ?, u16 ?, u16 nameRel, u16 0,
                   u32 size, u16 0, u32 nameHash, u32 nameHash
  member record  : u16 type (9 float, 10 float2, 11 float3, 12 float4, ...), u16 arrayCount, u16 offset,
                   u16 nameRel, 8 x 0, u32 nameHash, 4 x 0   (members of all cbuffers follow the headers, in order)

Usage: decompile.py <fxdb.awc> <split_dir (split_fxdb.py output)> <out_dir> <name_regex>
"""
import re
import struct
import subprocess
import sys
from pathlib import Path

DXIL_SPIRV = Path.home() / "Games/tools/dxil-spirv/build/dxil-spirv"
TYPE_SIZE = {9: 4, 10: 8, 11: 12, 12: 16}


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


def metadata(b, start, end, names):
    seg = b[start:end]
    cbs = []
    for m in re.finditer(rb"\x30\x04", seg):
        p = m.start()
        if p + 28 > len(seg):
            continue
        reg = struct.unpack_from("<H", seg, p + 2)[0]
        size = struct.unpack_from("<I", seg, p + 14)[0]
        h1, h2 = struct.unpack_from("<II", seg, p + 20)
        if h1 == h2 and h1 != 0 and seg[p + 12:p + 14] == b"\0\0" and seg[p + 18:p + 20] == b"\0\0" and size % 16 == 0 and 0 < size < 65536:
            cbs.append({"register": reg, "size": size, "name": names.get(h1, f"cb_{h1:08x}"), "members": []})
    members = []
    for p in range(0, len(seg) - 24):
        t, cnt, off = struct.unpack_from("<HHH", seg, p)
        if 1 <= t <= 64 and cnt < 1024 and seg[p + 8:p + 16] == b"\0" * 8 and seg[p + 20:p + 24] == b"\0" * 4:
            h = struct.unpack_from("<I", seg, p + 16)[0]
            if h in names:
                members.append((t, off, names[h], cnt))
    groups = []
    for mb in members:  # offsets increase within a cbuffer, so a reset starts the next one
        if not groups or mb[1] <= groups[-1][-1][1]:
            groups.append([])
        groups[-1].append(mb)
    if len(groups) != len(cbs):
        return None
    for cb, g in zip(cbs, groups):
        cb["members"] = g
    return cbs


def extent(mb):
    t, off, name, cnt = mb
    return 16 * cnt if cnt else TYPE_SIZE[t] if t in TYPE_SIZE else 64


def annotate(glsl, cbs):
    by_size = {}
    for cb in cbs:
        by_size.setdefault(cb["size"] // 16, []).append(cb)
    # uniform blocks: layout(set = S, binding = B, std140) uniform T { vec4 _m0[N]; } _X;
    blocks = re.findall(r"layout\(set = \d+, binding = (\d+), std140\) uniform \w+\s*\{\s*vec4 _m0\[(\d+)\];\s*\}\s*(_\d+);", glsl)
    for binding, n, var in blocks:
        cand = [cb for cb in cbs if cb["register"] == int(binding) and cb["size"] // 16 == int(n)] or by_size.get(int(n), [])
        if len(cand) != 1:
            continue
        cb = cand[0]
        glsl = glsl.replace(f"}} {var};", f"}} {var}; // {cb['name']} (b{binding})")

        def sub(m, cb=cb):
            i, comps = int(m.group(1)), m.group(2) or ""
            base = i * 16
            if not comps:
                hit = [mb for mb in cb["members"] if mb[1] == base and not mb[3]]
                return f"{cb['name']}.{hit[0][2]}" if hit else m.group(0)
            out = []
            for c in comps[1:]:
                addr = base + "xyzw".index(c) * 4
                hit = [mb for mb in cb["members"] if mb[1] <= addr < mb[1] + extent(mb)]
                if not hit:
                    return m.group(0)
                t, off, name, cnt = hit[0]
                if cnt or t not in TYPE_SIZE:  # arrays and matrices: rows of float4
                    el, rel = divmod(addr - off, 16)
                    out.append((f"{name}[{el}]", "xyzw"[rel // 4]))
                    continue
                rel = (addr - off) // 4
                out.append((name, "xyzw"[rel] if TYPE_SIZE.get(t, 16) > 4 else ""))
            if len({n for n, _ in out}) == 1:
                sw = "".join(s for _, s in out)
                return f"{cb['name']}.{out[0][0]}" + (f".{sw}" if sw else "")
            return m.group(0) + " /* " + ", ".join(f"{n}{'.' + s if s else ''}" for n, s in out) + " */"

        glsl = re.sub(re.escape(var) + r"\._m0\[(\d+)u\](\.[xyzw]+)?", sub, glsl)
    return glsl


def main():
    fxdb, split, out, pattern = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3]), re.compile(sys.argv[4])
    out.mkdir(parents=True, exist_ok=True)
    b = fxdb.read_bytes()
    names = {joaat(s.decode()): s.decode() for s in set(re.findall(rb"[A-Za-z_][A-Za-z0-9_]{1,63}", b))}
    index = [l.rstrip("\n").split("\t") for l in open(split / "index.tsv")]
    offsets = sorted(int(r[3]) for r in index)
    done = set()
    for name, kind, size, off in index:
        if not pattern.search(name) or name in done:
            continue
        done.add(name)
        off, size = int(off), int(size)
        nxt = next((o for o in offsets if o > off), len(b))
        cbs = metadata(b, off + size, nxt, names)
        if cbs is None:
            print(f"UNNAMED {name}: constant buffers and member groups do not pair up")
            cbs = []
        r = subprocess.run([str(DXIL_SPIRV), str(split / f"{name}.dxil"), "--glsl", "--output", "/dev/stdout"], capture_output=True, text=True)
        if r.returncode != 0:
            print(f"FAILED {name}: {r.stderr.strip()[:200]}")
            continue
        hdr = "".join(f"// cbuffer {cb['name']} b{cb['register']} size {cb['size']}: " + ", ".join(f"{n}{f'[{c}]' if c else ''}@{o}" for _, o, n, c in cb["members"]) + "\n" for cb in cbs)
        (out / f"{name}.glsl").write_text(hdr + annotate(r.stdout, cbs))
        print(f"{name}: {len(cbs)} cbuffers")


if __name__ == "__main__":
    main()
