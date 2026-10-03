#!/usr/bin/env python3
"""GTA's gameSkeleton in a TSMEM001 memory dump (the hook's dump_memory): the registered systems, the order their
init functions run in per init type, and the update tree of every update mode (what runs each frame, in order).

  python3 engine/tools/gta_skeleton.py <dump> [GTA5_Enhanced.dump.exe]
  python3 engine/tools/gta_skeleton.py <dump> --spec <out.spec> [--globals <lifted dir>] [system ...]   one gta-re
      hook per distinct init function of the named systems (all when none are named); regs at entry (ecx is the init
      type) and at return; --globals: also the .data pages the lifted trees in <lifted dir> name (G(rva)), at entry
      and at return, as dumps 'g<rva>'

The skeleton is .data 0x29c7b10 (vtable rva 0x248f760):
  +0x18 registered systems: array, u16 count at +0x20; 0x28-byte entries {init fn, shutdown fn, u32, u32,
        u32 init types, u32 shutdown types, u32 name hash}. Init types (RAGE): 1 core, 2 before map loaded,
        4 after map loaded, 8 session.
  +0x130 init modes, +0x138 shutdown modes: lists of {u32 type, dependency levels, next}; a level is
        {u32 level, u32* registry indices, u16 count, next at +0x18}. Init runs the levels in list order, each
        level's systems in index order, calling init(type).
  +0x140 update modes: list of {u32 type, first node, next}; type 2 is the gameplay frame. Update nodes: group
        vtable rva 0x248fce0 (Update 0x15c260 runs the children in list order), element vtable 0x248fcc0 (Update
        calls the function at +0x20). Both: +0x10 u32 name hash, +0x18 next sibling; a group's first child at +0x20.
Names: atStringHash (joaat of the lowercased name) of the exe's strings and of NAMES, with or without a leading 'C';
unresolved names print as the hash.
"""
import re
import struct

import pefile
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gta_memory import GtaMemory  # noqa: E402

SKELETON = 0x29c7b10
# Registered as the init of 11 systems; a jmp into the second .text that other code called 145k times from two threads
# during init_1's boot, so --spec leaves it out.
SHARED_STUB = 0x1f90
GROUP_VT = 0x248fce0
# System names the exe holds no string for, resolved against the dump's hashes.
NAMES = """CVehiclePopulation CPedPopulation CPopZones CMapAreas CVehicleAILodManager CPedAILodManager
CObjectPopulationNY CNetworkTelemetry CRandomEventManager CRoadBlock CScenarioManager CGameLogic CStuntJumpManager
CJunctions CPhoneMgr CTask CTheScripts camManager CLODLightManager CVehicleDeformation CVisualEffects CLoadingScreens
CCheat PedHeadshotManager CPopCycle CVehicleChaseDirector CAnimSceneManager CScriptPeds CTacticalAnalysis CGameWorld
CProcObjectMan CIplCullBox CGtaAnimManager CAmbientModelSetManager CLadderMetadataManager CScriptEntities CPostScan
CThePopMultiplierAreas CVehicleMetadataMgr CWater CShaderLib CAgitatedManager CPopulationStreaming CPathFind
CGameWorldHeightMap CPrioritizedClipSetRequestManager CBusySpinner CVehicleModelInfo CWorldPoints
CClipDictionaryStoreInterface CFocusEntityMgr CFrontendStatsMgr CRiots CHandlingDataMgr CReplayMgr CGestureManager
CCombatInfoMgr CStatsMgr CCoverFinder CTexLod CCullZones CInstanceStore CDLCScript CAnimBlackboard
CTaskClassInfoManager CControlMgr CRestart CDispatchData CVehicleCombatAvoidanceArea CRenderer CPatrolRoutes
CAssistedMovementRouteStore CPortalTracker CVehicleRecordingMgr""".split()


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xffffffff
        h = (h + (h << 10)) & 0xffffffff
        h ^= h >> 6
    h = (h + (h << 3)) & 0xffffffff
    h ^= h >> 11
    return (h + (h << 15)) & 0xffffffff


def names(exe):
    data = Path(exe).read_bytes()
    strings = {m.group().decode() for m in re.finditer(rb"[A-Za-z_][A-Za-z0-9_:. ]{2,63}", data)} | set(NAMES)
    table = {}
    for s in sorted(strings):
        for v in (s, s[1:] if s[:1] == "C" else "C" + s):
            table.setdefault(joaat(v), v)
    return table


def data_section(pe):
    s = next(s for s in pe.sections if s.Name.rstrip(b"\0") == b".data")
    return s.VirtualAddress, s.VirtualAddress + s.Misc_VirtualSize


def lifted_globals(pe, lifted):
    """The .data rvas the lifted trees in directory `lifted` name."""
    lo, hi = data_section(pe)
    rvas = {int(m, 16) for f in Path(lifted).glob("*.inc") for m in re.findall(r"G\(0x([0-9a-f]+)ull\)", f.read_text())}
    return sorted(r for r in rvas if lo <= r < hi)


def page_runs(rvas):
    """Page runs covering the eight-byte samples, including a word crossing a page boundary."""
    runs = []
    for p in sorted({p for r in rvas for p in (r & ~0xfff, (r + 7) & ~0xfff)}):
        if runs and runs[-1][0] + runs[-1][1] == p:
            runs[-1][1] += 0x1000
        else:
            runs.append([p, 0x1000])
    return runs


def main(dump, exe, spec=None, systems=(), lifted=None):
    mem = GtaMemory(dump)
    base = mem.image_base
    sk = base + SKELETON
    name = names(exe)

    def q(a):
        return struct.unpack_from("<Q", mem.page(a & ~0xfff), a & 0xfff)[0]

    def u32(a):
        return q(a) & 0xffffffff

    def label(h):
        return f"{name[h]} ({h:08x})" if h in name else f"{h:08x}"

    def fn(v):
        return f"0x{v - base:x}" if v else "-"

    def chain(a, nxt):
        while a:
            yield a
            a = q(a + nxt)

    entries, count = q(sk + 0x18), q(sk + 0x20) & 0xffff
    system = [entries + 0x28 * k for k in range(count)]
    if spec:
        pe = pefile.PE(exe, fast_load=True)
        fns = {}
        for e in system:
            # no init function, the shared stub, or ret or a 2-byte jmp: shorter than MinHook's patch
            nm = label(u32(e + 0x20)).split(" ")[0]
            if (q(e) and q(e) - base != SHARED_STUB and pe.get_data(q(e) - base, 1)[0] not in (0xc3, 0xeb)
                    and (not systems or nm in systems)):
                fns.setdefault(q(e) - base, nm)
        runs = page_runs(lifted_globals(pe, lifted)) if lifted else []
        with open(spec, "w") as f:
            f.write("# GTA's registered system init functions (engine/tools/gta_skeleton.py --spec; .data 0x29c7b10 +0x18):\n"
                    "# which run, in which order and with which init type (ecx), after the hook loads.\n"
                    + (f"# Systems: {' '.join(systems)}.\n" if systems else "")
                    + (f"# Dumps g<rva>: the .data pages {lifted} names, at entry and return.\n" if lifted else ""))
            for rva, nm in sorted(fns.items()):
                f.write(f"\nhook init_{nm}_{rva:x} {rva:x}\n  pre regs\n  post regs\n")
                for phase in ("pre", "post"):
                    f.writelines(f"  {phase} g{p:x} img+{p:#x} {n:#x}\n" for p, n in runs)
        print(f"{len(fns)} init functions -> {spec}")
        return
    print(f"registered systems: {count}")
    for e in system:
        print(f"  {label(u32(e + 0x20))} init {u32(e + 0x18):#x} {fn(q(e))} shutdown {q(e + 0x18) >> 32:#x} {fn(q(e + 8))}")

    for what, head, slot in (("init", 0x130, 0), ("shutdown", 0x138, 8)):
        for mode in chain(q(sk + head), 0x10):
            print(f"{what} type {u32(mode):#x}")
            for lvl in chain(q(mode + 8), 0x18):
                idx = [u32(q(lvl + 8) + 4 * i) for i in range(q(lvl + 0x10) & 0xffff)]
                print(f"  level {u32(lvl)}: " + ", ".join(
                    f"{label(u32(system[i] + 0x20))} {fn(q(system[i] + slot))}" for i in idx))

    def walk(a, depth):
        for node in chain(a, 0x18):
            h = u32(node + 0x10)
            if q(node) == base + GROUP_VT:
                print(f"{'  ' * depth}{label(h)}")
                walk(q(node + 0x20), depth + 1)
            else:
                print(f"{'  ' * depth}{label(h)} {fn(q(node + 0x20))}")

    for mode in sorted(chain(q(sk + 0x140), 0x10), key=u32):
        print(f"update mode {u32(mode):#x}")
        walk(q(mode + 8), 1)


if __name__ == "__main__":
    if len(sys.argv) > 2 and sys.argv[2] == "--spec":
        rest = sys.argv[4:]
        lifted = rest[rest.index("--globals") + 1] if "--globals" in rest else None
        if lifted:
            rest.remove("--globals")
            rest.remove(lifted)
        main(sys.argv[1], "data/gta-re/GTA5_Enhanced.dump.exe", sys.argv[3], rest, lifted)
    else:
        main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "data/gta-re/GTA5_Enhanced.dump.exe")
