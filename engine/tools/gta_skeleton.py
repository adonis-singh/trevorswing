#!/usr/bin/env python3
"""GTA's gameSkeleton in a TSMEM001 memory dump (the hook's dump_memory): the registered systems with their init and
shutdown functions, then the update tree of every update mode (what runs each frame, in order).

  python3 engine/tools/gta_skeleton.py <dump> [GTA5_Enhanced.dump.exe]

Registered systems: array at [.data 0x29c7b28], u16 count at +8; 0x28-byte entries {init fn, shutdown fn, u32, u32,
u32 init types, u32 shutdown types, u32 name hash}. Init types are RAGE's: 1 core, 2 before map loaded, 4 after map
loaded, 8 session.
Update nodes: group vtable rva 0x248fce0 (Update 0x15c260 runs the children in list order), element vtable 0x248fcc0
(Update calls the function at +0x20). Both: +0x10 u32 name hash, +0x18 next sibling; a group's first child at +0x20.
Each update mode is a heap record {u32 type, first node, link}; type 2 is the gameplay frame.
Names: atStringHash (joaat of the lowercased name) of the exe's strings and of NAMES, with or without a leading 'C';
unresolved names print as the hash.
"""
import re
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gta_memory import GtaMemory  # noqa: E402

REGISTRY = 0x29c7b28
GROUP_VT, ELEM_VT = 0x248fce0, 0x248fcc0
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


def main(dump, exe):
    mem = GtaMemory(dump)
    base, size = mem.image_base, mem.image_size
    group, elem = base + GROUP_VT, base + ELEM_VT
    name = names(exe)

    def q(a):
        return struct.unpack_from("<Q", mem.page(a & ~0xfff), a & 0xfff)[0]

    def label(h):
        return f"{name[h]} ({h:08x})" if h in name else f"{h:08x}"

    def fn(v):
        return f"0x{v - base:x}" if v else "-"

    entries, count = q(base + REGISTRY), q(base + REGISTRY + 8) & 0xffff
    print(f"registered systems: {count}")
    for k in range(count):
        e = entries + 0x28 * k
        types = q(e + 0x18)
        print(f"  {label(q(e + 0x20) & 0xffffffff)} init {types & 0xffffffff:#x} {fn(q(e))} "
              f"shutdown {types >> 32:#x} {fn(q(e + 8))}")

    def scan(pred):
        for start, n, off in mem.chunks:
            a = np.frombuffer(mem.map, dtype=np.uint64, count=n // 8, offset=off)
            for i in np.nonzero(pred(a))[0]:
                yield start + 8 * int(i), int(a[i])

    nodes = {a for a, _ in scan(lambda a: (a == group) | (a == elem))}
    nodes = {a for a in nodes if q(a + 0x18) == 0 or q(a + 0x18) in nodes}
    linked = {q(a + 0x18) for a in nodes} | {q(a + 0x20) for a in nodes if q(a) == group}
    roots = np.array(sorted(a for a in nodes if a not in linked), dtype=np.uint64)
    modes = sorted((at, v) for at, v in scan(lambda a: np.isin(a, roots)))

    def walk(a, depth):
        while a:
            h = q(a + 0x10) & 0xffffffff
            if q(a) == group:
                print(f"{'  ' * depth}{label(h)}")
                walk(q(a + 0x20), depth + 1)
            else:
                print(f"{'  ' * depth}{label(h)} {fn(q(a + 0x20))}")
            a = q(a + 0x18)

    for typ, root in sorted((q(at - 8) & 0xffffffff, root) for at, root in modes):
        print(f"update mode {typ:#x}")
        walk(root, 1)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "data/gta-re/GTA5_Enhanced.dump.exe")
