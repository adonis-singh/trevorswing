# GTA's frame and init: the gameSkeleton

What GTA initialises and what it runs each frame, in order, read from memory dumps with
`engine/tools/gta_skeleton.py <dump>` (the hook's dump_memory; traffic_21 and traffic_23 held dumps, two boots, give
the same tree). Phase 2's frame loop runs the translated systems in this order, and its boot runs the translated
init functions below.

## Registered systems (init and shutdown)

[.data 0x29c7b28] is the array of registered systems, u16 count at +8 (232), capacity +0xa (240). Entry (0x28):
{init fn, shutdown fn, u32, u32, u32 init types, u32 shutdown types, u32 name hash}. Init types (RAGE): 1 core,
2 before map loaded, 4 after map loaded, 8 session. The functions take the init type. Those the traffic and ped
translations depend on:

| System | init types | init | shutdown |
|---|---|---|---|
| CModelInfo | 0x2 | 0x1334ad0 | 0x1335960 |
| CVehicleMetadataMgr | 0x2 | 0xf2f4a0 | 0xf2f5a0 |
| CVehicleModelInfo | 0x4 | 0x1349a30 | 0x1349a70 |
| CHandlingDataMgr | 0x6 | 0xe1f230 | 0xe1f610 |
| CPopZones | 0x6 | 0xd90a30 | - |
| CGameWorld | 0xa | 0xc4f210 | - |
| CPopCycle | 0xc | 0xd8c8c0 | - |
| CPED | 0xc | 0x1b3bc30 | 0x1b3bcb0 |
| CVehiclePopulation | 0xd | 0xf02370 | 0xf03450 |
| CStreaming | 0x8 | 0x4d9480 | 0x4d9790 |
| CPathFind | 0x8 | 0xf64070 | 0xf64080 |
| CPedPopulation | 0x8 | 0xd6a6d0 | 0xd6a880 |
| CVehicleAILodManager | 0x8 | 0xf64ce0 | - |
| CPopulationStreaming | 0x8 | 0x4d5170 | 0x4d51b0 |
| CObjectPopulationNY | 0x9 | 0x1126910 | 0x1126920 |
| CPedAILodManager | 0x9 | 0xd939c0 | 0xd93ba0 |

97 of the 232 names resolve; the order inside an init type (dependency levels) is not read yet.

## Update tree layout

- Group: vtable 0x248fce0 (dtor 0x15c210, Update 0x15c260: runs each child's vf1 in list order). Element: vtable
  0x248fcc0, Update calls the function at +0x20 (no arguments). Both: +0x10 u32 name hash (atStringHash, joaat of
  the lowercased name), +0x18 next sibling; a group's first child at +0x20.
- Update modes are heap records {u32 type, first node, link}: types 0x1, 0x2, 0x4, 0x10, 0x20. Type 2 is the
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
