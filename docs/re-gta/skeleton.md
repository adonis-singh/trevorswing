# GTA's frame and init: the gameSkeleton

What GTA initialises and what it runs each frame, in order, read from memory dumps with
`engine/tools/gta_skeleton.py <dump>` (the hook's dump_memory; traffic_21 and traffic_23 held dumps, two boots, give
the same tree). Phase 2's frame loop runs the translated systems in this order, and its boot runs the translated
init functions below.

## Registered systems and init order

The skeleton is .data 0x29c7b10 (vtable 0x248f760). +0x18 the registered systems (232; u16 count at +0x20): 0x28-byte
entries {init fn, shutdown fn, u32, u32, u32 init types, u32 shutdown types, u32 name hash}. Init types (RAGE): 1 core,
2 before map loaded, 4 after map loaded, 8 session, plus 0x10. +0x130 the init modes and +0x138 the shutdown modes:
lists of {u32 type, dependency levels, next}; a level is {u32 level, u32* registry indices, u16 count, next +0x18}.
Init of a type runs its levels in list order and each level's systems in index order, calling init(type). The tool
prints all of it (97 of 232 names resolve); same on two boots.

The systems the traffic and ped translations depend on, by init type, level and position in the level:

| Init type | Level (systems) | Position: system init |
|---|---|---|
| 1 core | 1 (57) | 20 CObjectPopulationNY 0x1126910, 50 CVehiclePopulation 0xf02370 |
| 1 core | 2 (11) | 10 CPedAILodManager 0xd939c0 |
| 2 before map | 1 (31) | 1 CGameWorld 0xc4f210, 3 CHandlingDataMgr 0xe1f230, 7 CModelInfo 0x1334ad0, 9 CPopZones 0xd90a30, 23 CVehicleMetadataMgr 0xf2f4a0 |
| 4 after map | 1 (29) | 3 CHandlingDataMgr, 5 CPED 0x1b3bc30, 6 CPopCycle 0xd8c8c0, 7 CPopZones, 14 CVehicleModelInfo 0x1349a30, 15 CVehiclePopulation |
| 8 session | 1 (5) | 1 CStreaming 0x4d9480 |
| 8 session | 2 (84) | 16 CGameWorld, 23 CObjectPopulationNY, 24 CPathFind 0xf64070, 25 CPED, 27 CPedPopulation 0xd6a6d0, 29 CPedAILodManager, 30 CVehicleAILodManager 0xf64ce0, 36 CPopCycle, 57 CVehiclePopulation |
| 8 session | 3 (18) | 7 CPopulationStreaming 0x4d5170 |

Measured on a boot to free roam (init_3, `engine/tools/traffic/gta_init_session.py`: the hook loads
`gta-re/hook/specs/init.spec` as soon as the code is decrypted, 4 s after the game starts, before core init), all on
the main thread, with each call's time:

- 1 core: CStreaming 0.4 ms, CObjectPopulationNY, CPopulationStreaming, CVehiclePopulation, CModelInfo 0.8 ms,
  CGameWorld, CPedAILodManager.
- 2 before map: CGameWorld, CHandlingDataMgr 1.0 ms, CModelInfo 0.4 ms, CPopZones 0.1 ms, CVehicleMetadataMgr.
- 4 after map: CHandlingDataMgr 0.1 ms, CPED, CPopCycle 6.0 ms, CPopZones 0.7 ms, CPopulationStreaming 0.2 ms,
  CVehicleModelInfo, CVehiclePopulation 0.2 ms.
- 8 session: CStreaming 0.4 ms, CModelInfo 0.4 ms, CGameWorld, CObjectPopulationNY, CPathFind, CPED 120.7 ms,
  CPedPopulation, CPedAILodManager, CVehicleAILodManager, CPopCycle, CVehiclePopulation, CPopulationStreaming.

The init functions are short: the data files that fill the model infos, handling, pop groups and zones are not
named in the exe (no 'popcycle', 'handling.meta' or 'vehicles.meta' strings); they come from content.xml data file
lists and are loaded by the data file manager's per-type loaders. Every file path goes through fiDevice::GetDevice
0x10caf0 (path rcx, read-only edx; returns the device, then device vf1 Open), called by the stream open 0x102620 under
the fopen-style 0x4f8450. Hooking all 172 registered init functions crashes GTA at story load (no hook message); the
16 above do not.

## Update tree layout

- Group: vtable 0x248fce0 (dtor 0x15c210, Update 0x15c260: runs each child's vf1 in list order). Element: vtable
  0x248fcc0, Update calls the function at +0x20 (no arguments). Both: +0x10 u32 name hash (atStringHash, joaat of
  the lowercased name), +0x18 next sibling; a group's first child at +0x20.
- Update modes ([skeleton +0x140]) are a list of {u32 type, first node, next}: types 0x1, 0x2, 0x4, 0x10, 0x20. Type 2 is the
  gameplay frame (below). Type 1 (one group of 32: pause menu, profile settings, network, extra content,
  performance, save migration) and 4 (water, streaming, script, camera, timecycle, post FX, audio) run in other
  game states (not yet measured which); 0x10 and 0x20 are short front-end lists.
- Names come from the exe's strings where it has one, else from known system names; the rest stay hashes.
  0x1f90 is an empty function (CMapAreas, CPopZones and several others update nothing).

## Update mode 2 (gameplay)

In order; `group` lines are groups, the others elements with their update function.

1. group e7c56e9c: 0x3739f0, 0xb14900, 0x3f3090, 0x13e2380, 0xe800, 0xe810, CCheat 0x12b62c0, CClock 0x12b9010,
   PedHeadshotManager 0x10cdf00.
2. group Streaming: 0x4d9020, 0x4d6590, 0x4d51c0, CStreaming 0x4d9aa0.
3. group accd7dc5: 0x10ee330, 0x1364ef0, 0x10f8b30, MeshBlendManager 0x29c400, 0x15d64a0.
4. group fa1c56ec:
   - group 4a825a8b (population):
     - group 8a426dc7: CMapAreas, CPopZones, ebfeb4c2 (all 0x1f90).
     - group vehicles: **CVehiclePopulation 0xf03890**, CVehicleAILodManager 0xf64e30, 08661dff 0xf43ae0.
     - group 60a6bcea: CObjectPopulationNY 0x1126930.
     - group peds: **CPedPopulation 0xd6a9d0**, CPedAILodManager 0xd93be0.
     - group e7c56e9c: CNetworkTelemetry 0xb6a60, CRandomEventManager 0x1aeae30, CRoadBlock 0x12f2fe0,
       CScenarioManager 0x17b7450, 0x12be870, 0x4b90a0.
   - 57589bd5 0xceed00, **c5d4866b 0xc4fde0 (the world process: it calls 0xc50bf0, which runs ProcessControl of
     every entity, the AI queue drain 0xf7a350, the physics slices and the post-physics write-back;
     `locomotion.md`, `traffic.md`)**, 046ea34b 0x17b7db0, 7c352747 0xc53670, 17d12ae8 0xd6f030, 8455d6e0 0xf14460.
   - group Game Logic: CGpS 0x13b6730, CGameLogic 0x13aaa80, 0x1f90, CGarages 0x13acb50, CStuntJumpManager
     0x13c5f60, CJunctions 0xf4ba00, CPhoneMgr 0x551410, CTask 0x15fbd40, CTrafficLights 0x13c8990, 0x170e760,
     0x13c1030, 0xd51820, 0xed8880, 0xe820, 0x10ed7e0.
   - group script: CTheScripts 0x13d24e0, 0x13d7100, 0x5204c0.
   - group 5640404e: 0xc80ad0. Then 0xb4ab70, 0x1f90, WarningScreen 0x610f40.
5. group f230246a (render side): 0x160d60, 0x277210, camManager 0x2714c0, 0x10ed7f0, Lights 0x3f2ef0,
   CLODLightManager 0xb62870, ..., CTimecycle 0xe830, ..., UpdateLightsOnFlagsForAllVehicles 0xeb9310, ...,
   CLoadingScreens 0x530650, CVehicleDeformation 0xec7150, CVisualEffects 0xb14930, CSky, postFX 0x2e06b0 (45
   entries; the tool prints all).
6. group 50dd0ef5: audio 0x960700. group cd438623: two empty entries.
