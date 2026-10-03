"""Map a dumped dispatch (dump_dispatch.py) onto the lifted program's bindings for msm2_lighting_test's capture mode.

Usage: capture_bindings.py DISPATCH_DIR...

Writes DISPATCH_DIR/bindings.txt (lines "set binding element kind ...") for the lifted program and MSM2's DXIL, and
DISPATCH_DIR/game.txt, the same descriptors at their set, binding and heap index in vkd3d-proton's layout for the game's
own program (game.spv, push constants push.bin) with the samplers it used. vkd3d-proton places descriptors in one heap:
the global SRVs (g_GlobalSrv_*) at 65200 + register, and each dispatch's own table with one base per class (CBVs,
UAVs, local SRVs) at the lowest heap index that class uses; the work list (t56) is the one non-global buffer. Bindings
the lifted program declares and the dispatch never touched are bound as zeros so the pipeline layout is complete.
"""
import json
import re
import sys
from pathlib import Path

SHADERS = Path(__file__).resolve().parents[3] / "engine/shaders"
GLOBAL_SRV = 65200
VIEW = {"texture1D": "1D", "texture2D": "2D", "utexture2D": "2D", "texture2DArray": "2D_ARRAY",
        "utexture2DArray": "2D_ARRAY", "textureCube": "CUBE", "textureCubeArray": "CUBE_ARRAY"}
FORMAT = {"R32G32_UINT": "R32G32_UINT", "R32_UINT": "R32_UINT", "R8_UNORM": "R8_UNORM", "R8G8_UNORM": "R8G8_UNORM",
          "R11G11B10_FLOAT": "B10G11R11_UFLOAT_PACK32", "R32_FLOAT": "R32_SFLOAT", "R16_FLOAT": "R16_SFLOAT",
          "R16G16_FLOAT": "R16G16_SFLOAT", "R16G16B16A16_FLOAT": "R16G16B16A16_SFLOAT", "D16": "D16_UNORM",
          "D32": "D32_SFLOAT", "BC6_UFLOAT": "BC6H_UFLOAT_BLOCK", "R8G8B8A8_SRGB": "R8G8B8A8_SRGB",
          "R8G8B8A8_UNORM": "R8G8B8A8_UNORM", "R32G32B32A32_UINT": "R32G32B32A32_UINT"}


def declared(program):
    text = (SHADERS / f"msm2_{program}.comp").read_text()
    out = {}
    for s, b, glsl, name in re.findall(r"^layout\(set = (\d+), binding = (\d+)[^)]*\) uniform (?:writeonly |readonly )?"
                                       r"(\w+) ?(\w*)", text, re.M):
        out[(int(s), int(b))] = (glsl, name)
    return out


def main():
    for d in map(Path, sys.argv[1:]):
        m = json.loads((d / "manifest.json").read_text())
        decl = declared(m["program"])
        desc = m["descriptors"]
        cb = [e for e in desc if e["class"] == "cb"]
        uav = [e for e in desc if e["class"] == "rw" and e["kind"] == "texture"]
        srv = [e for e in desc if not (e["class"] == "cb" or (e["class"] == "rw" and e["kind"] == "texture"))]
        bound = {}
        game = ["module game.spv", "push push.bin"]

        def place(at, e, line):
            assert at in decl, (m["program"], at, e)
            assert at not in bound or bound[at][0]["heap"] == e["heap"], (at, e, bound[at])
            bound[at] = (e, line)
            if e["kind"] == "buffer" and e["class"] != "cb":
                line = f"texel {FORMAT[e['format']]} {e['file']}" if e["format"] != "Undefined" else f"ssbo {e['file']}"
            game.append(f"{e['set']} {e['binding']} {e['heap']} {line}")

        base = min(e["heap"] for e in cb)
        for e in cb:
            place((0, e["heap"] - base), e, f"uniform {e['file']}")
        base = min(e["heap"] for e in uav)
        for e in uav:
            place((5, e["heap"] - base), e,
                  f"storage {FORMAT[e['format']]} {e['width']} {e['height']} {e['file']} {e['file']}_after")
        local = [e for e in srv if not GLOBAL_SRV <= e["heap"] < GLOBAL_SRV + 128]
        work = [e for e in local if e["kind"] == "buffer"]
        assert len(work) == 1, work
        local_tex = [e for e in local if e is not work[0]]
        local_regs = sorted(b for (s, b), (_, n) in decl.items() if s == 1 and "GlobalSrv" not in n and b != 56)
        base = min(e["heap"] for e in local_tex) - local_regs[0] if local_tex else 0
        for e in srv:
            if e is work[0]:
                at = (1, 56)
            elif e in local_tex:
                at = (1, e["heap"] - base)
            else:
                at = (1, e["heap"] - GLOBAL_SRV)
            if e["kind"] == "buffer":
                fmt = "R32G32B32A32_UINT" if decl[at][1].endswith("_105") else "R32_UINT"
                line = f"texel {fmt} {e['file']}"
            else:
                assert decl[at][0] in VIEW, (at, decl[at])
                line = (f"image {VIEW[decl[at][0]]} {FORMAT[e['format']]} {e['width']} {e['height']} {e['depth']} "
                        f"{e['layers']} {e['mips']} {e['min_lod']} {e['swizzle']} {e['file']}")
            place(at, e, line)
        lines = [f"program {m['program']}", "groups " + " ".join(map(str, m["groups"]))]
        for (s, b), (glsl, name) in sorted(decl.items()):
            if s == 3 or s == 6:
                continue
            if (s, b) in bound:
                lines.append(f"{s} {b} 0 {bound[(s, b)][1]}")
            else:
                lines.append(f"{s} {b} 0 zero {glsl}")
            print(f"{d.name} {m['program']} {s}/{b} {name}: {lines[-1].split(' ', 3)[3]}")
        for e in m["samplers"]:
            assert e["filter"][0] == e["filter"][1] and len(set(e["address"])) == 1, e
            game.append(f"{e['set']} {e['binding']} {e['heap']} sampler {e['filter'][0]} {e['filter'][2]} {e['address'][0]} "
                        f"{e['compare']} {e['anisotropy']}")
        (d / "bindings.txt").write_text("\n".join(lines) + "\n")
        (d / "game.txt").write_text("\n".join(game[:2] + sorted(game[2:], key=lambda l: list(map(int, l.split()[:3])))) + "\n")


main()
