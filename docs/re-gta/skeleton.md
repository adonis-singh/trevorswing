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

### Data files of the traffic state (init_4: files.spec with init.spec)

At boot the data file manager first resolves every content.xml entry (opens via 0xc8af30 < 0x10a3e0); the loads
come later. Files opened while one of the 16 init calls runs (parser object load 0x1275a40, PSO 0x938dc0):

| Init call | Files |
|---|---|
| CHandlingDataMgr type 2 | common:/data/ai/VehicleaiHandlingInfo.meta, commoncrc:/data/handling.meta |
| CVehicleMetadataMgr type 2 | commoncrc:/data/ai/vehiclelayouts.meta |
| CHandlingDataMgr type 4 | common:/data/VehicleExtras.dat |
| CPopCycle type 4 | platform:/levels/gta5/popgroups.ymt, commoncrc:/data/levels/gta5/popcycle.dat, platform:/levels/gta5/zonebind.ymt |
| CVehiclePopulation type 4 | common:/data/levels/gta5/streetvehicleassoc.xml, vehgen_markup.xml |
| CStreaming type 8 | common:/data/levels/gta5/resident/areazone_fullmap.meta |
| CPED type 8 | facial_overlays.meta, ped_skin_tones.meta, pedalternatevariations.meta, tint_data.meta, ai/motivations.meta, Relationships.DAT, ai/pedaccuracy.meta |
| CVehiclePopulation type 8 | common:/data/cargens.meta, commoncrc:/data/levels/gta5/vehiclepopulation.xml |

Loaded between the init calls by other loaders (innermost function first):

- between types 2 and 4: platformcrc:/data/peds.ymt (0x103350 < 0x13a550 < 0xad08d0),
  commoncrc:/data/levels/gta5/vehicles.meta (parser 0x1275a40), the zone IPLs MAPAREA, POPZONE, ambient,
  ambient_Leeds/_MP/_SD (IPL loader 0xc3b7f0 via 0x4f8450, .ypl first via 0x941050; list 0xc3caa0 < 0x3500 <
  0xc4fb60), distantlights_hd.dat, time.xml;
- between CPopZones type 2 and CVehicleMetadataMgr: ai/ambientpedmodelsets.meta (0x1275a40 < 0xae5550 < 0xae1bf0),
  ai/vehiclemodelsets.meta (0x1275a40 < 0x127ba00), ai/scenarios.meta;
- after type 4's CVehiclePopulation: platform:/data/carcols.ymt (0x938dc0), platform:/data/carvariations.ymt
  (0x13a600 < 0x13a7f0 < 0x121e00), heightmap.dat, waterheight.dat, ai/ambientaudio.meta, weather.xml;
- after CPopZones type 4: mapzones.xml (0x1275a40); in type 8 before CPathFind: junctions.pso (0xad59e0),
  pathzones.xml (0x1275a40 < 0xae6630); after CPopCycle type 8: trains.xml, traintracks.xml (0xaf0a00).

Path nodes (nodes*.ynd), model archetypes (.ytyp) and models come through the streaming system's packfile reads,
not GetDevice.

## Boot state read by traffic (init_5, 2026-10-03)

`gta_skeleton.py --spec ... --globals engine/src/traffic/lifted` adds the .data page runs named by the
translations to the same 16 init hooks, before and after each call. init_5 recorded 31 paired calls and 62
snapshots, each with 141 readable page runs; ordered init functions and types match init_3 and init_4.
`gta_init_session.py --writers init_5 <held dump> --stores` reports each eight-byte global sample's last observed
change interval and candidate RIP-relative store instructions with their owning .pdata functions.

There are 1,749 samples in the current traffic translation. Of them, 924 change from the installed executable's
initial .data: 395 before the first snapshot, 529 in later intervals. The 825 unchanged boot samples can still
differ during gameplay. Image pointers compare by RVA; other values compare as raw bits. The decrypted exe dump
contains live .data and is therefore unsuitable as this comparison's initial state.

The largest later intervals are between CPopulationStreaming(core) and CVehiclePopulation(core), 112 samples;
CStreaming(core) and CObjectPopulationNY(core), 87; CVehicleMetadataMgr(before map) and CHandlingDataMgr(after map),
59. The ped factory pointer +0x434a958 and ped-intelligence factory +0x434d128 change in the
CStreaming-to-CObjectPopulationNY gap.
CPedPopulation(session) changes +0x28c2324, +0x434d338/+0x434d340 and +0x434eb90/+0x434eb94/+0x434eb98.

An interval is not proof that the hooked init wrote it: other systems run between hooks and worker threads can
write during a call. Static candidates do not prove execution, and indirect/indexed stores remain unassigned.
These captures locate dependencies for the translated boot, not a replacement snapshot for runtime init.
Reports: data/scratch/engine-traffic/init5_{report,intervals,writers}.txt; checks: init5_checks.txt.
Diagnostic contact sheet: data/screenshots/gta/init_5/contact.jpg, inspected (Trevor stands idle at Legion Square
after the boot screens); no traversal is shown.

The candidate scan completed: 1,158 samples have RIP-relative stores (5,119 store/sample associations, including
overlapping writes). Important pool/factory candidates in the CStreaming-to-CObjectPopulationNY core gap:

| Global sample | Owning function | Store instruction |
|---|---|---|
| +0x434a958 ped factory | 0xd4ef80 / 0xd4f000 | 0xd4eff3 / 0xd4f01a |
| +0x434d128 ped-intelligence factory | 0x3030 / 0x4450 | 0x30d8 / 0x452d |
| +0x435f240 vehicle pool | 0xecf8e0 / 0xed0350 | 0xecf924 / 0xed0371 |

CPedPopulation(session)'s +0x434d338 has an allocation store at 0xd6a76f in its init 0xd6a6d0, and a shutdown store
at 0xd6a89c in 0xd6a880. CPopCycle(after map)'s +0x43528c8 has stores in 0xd90100 (0xd9011d/0xd90144/0xd90154)
and 0xdae890 (0xdb0917). These candidates still need an executed trace to assign the writer definitively.

### Runtime dependency coverage (2026-10-03, world-population)

`gta_init_session.py --writers init_5 <held dump> --boot engine/src/boot/boot.inc` adds instruction-level
translation coverage to each static candidate. A function definition alone is insufficient: boot translations
can stop before the store. Neither instruction presence nor a snapshot interval proves execution.
The current traffic lift names 1,777 samples; all 1,749 shared with the preserved report retain identical
observations. Of 3,917 distinct static candidate stores, 869 instruction sites are in boot.inc and 3,048 are
absent. These include shutdown and other-phase writers, so this is not a count of missing startup writes.
Report: `data/scratch/world-population/boot-writers.txt` (62 snapshots, 937 changed samples).

The installed code distinguishes the CPed pool from the ped-intelligence pool; the earlier label for
`0x434d128` was wrong. The native `0x3030` sequence is ped factory `0xd4ef80`, vehicle factory `0xed0620`,
allocate eight bytes / construct `0xd69050` / store `0x434d128`, then allocate eight bytes / construct
`0xf781a0` / store `0x443beb0`. Boot currently calls only the first two of these directly.

| Dependency | Native construction and stored state | Current boot translation |
|---|---|---|
| CPed factory and CPed pool | `d4ef80 -> d4e7a0`, gameconfig hash `8da12117`, stride `1980`; encoded pool at `434a928`, key `434a930`, valid bit `434a920`; factory at `434a958` | Store instructions `d4e868` / `d4eff3` present; explicit boot call retained |
| Vehicle pool | `ed0620 -> ecf8e0`, pool manager `435f238`, pointer wrapper `435f240` | Store `ecf924` present; explicit boot call retained |
| Ped-intelligence factory and pool | `3030 -> d69050 -> d4e8d0`, hash `394ac584`, stride `db0`; encoded pool `434a940`, key `434a948`, valid bit `434a938`; factory `434d128` | Constructors translated and boot external callbacks registered; native direct/boot20k cases/180k checks0 each. Pool publication `d4e998` retained; startup factory store `30d8` integration pending |
| Vehicle-intelligence factory | `3030 -> f781a0 -> f66600/f781e0`; factory at `443beb0` | Constructors translated and boot external callbacks registered; native direct/boot20k cases/200k checks0 each, both encoded pools retained. Startup factory store `30f4` integration pending |
| Ped population session arrays | `d6a6d0(type=8)`, count `434ab4c`, allocates count*16 at `434d338` and count*4 at `434d340`, resets population flags/counters, then `10af9f0` and `d6a5a0` | Entry and stores `d6a76f` / `d6a782` absent; tail configuration `d6a5a0` and helper `13b9040` translated/registered, direct+boot20k cases/200k checks0 each |

All sixteen hooked init entries listed above are absent as definitions from the audited `boot.inc`; their
subroutines may already be translated elsewhere. Existing creation/AI ports and the imported path regions remain
reusable. Runtime still needs registered init modes, model registration/stream-in, pop-cycle groups/zones,
path residency, timers and the world-process callbacks. The boot owner retains startup order and integration;
world-population owns population/frame state. Held snapshots remain test fixtures only.

### Translated update traversal

`tse::traffic::UpdateFrame` (`tse/frame.h`, `src/traffic/frame.cpp`) ports `156fe0`, `15c260` and `15c200`:
first exact DWORD mode match, live sibling/child order, next-link reads after callbacks, and element tail dispatch
with unchanged RCX/stack. The host receives the actual function pointer, node and native entry rsp, and must run
or explicitly reject each system. There is no fallback that omits unimplemented callbacks. Input is the live
boot-created skeleton; the implementation does not load a dump or invent a callback list.

Shared `bc88c8605` `tse_frame_oracle`: 100,000 generated trees, 1,329,388 native callbacks, 200,000 order/whole-tree
checks, zero differences. Includes nested/empty groups, custom virtual callbacks, duplicate/absent/high-bit modes,
callback mutation of sibling links, and native return-slot/stack-depth checks. Linux/Windows build passes.
`data/scratch/world-population/frame-oracle.log`. This proves scheduler semantics only: boot has not returned and
the full gameplay callbacks are not yet connected. No live-frame, full-set or visual verification claim.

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

## World-process boundaries (2026-10-03)

`tse/world_process.h` exposes `WorldProcess` (c4fde0) and `WorldControl` (c50bf0), using caller-owned global
state and mandatory native callback services. The outer process retains every gate read, encoded pool,
virtual call and final135ec40 tail call. Sharedbd8d6409d native boundary oracle:100000 cases/1562822
callbacks/600000 checks0. Its callbacks are controlled; no claim about their bodies follows from this test.

The control pass reserves native stack locals at entry rsp-1708. The0x1000-byte list at+6d0 and0x80-byte list
at+20 are passed together through the descriptor at+a0; native entity processing can register/delete
references there. It dispatches masks4 and8000 before mask40, mask4000 and the deferred-AI drainf7a350,
then mask8. After reference actions it calls physics1049720, waits for populationf03510 under the native
gate, updates vehicle-region and player state, and unregisters references in reverse slot order.
Callbacks require integer inputs, scalar XMM0 and RAX results; they must bind real existing translations
or fail explicitly. A frame that skips these services is not implemented. No runtime snapshots are loaded.
Detailed evidence and remaining dependencies: `docs/log/world-population.md`.

Sharedc50240edf control boundary: native and portable each20000 cases/929696 callbacks/476000 checks0.
The oracle retains live stack buffers, modifies gates during callbacks and compares their order/defined inputs
and mutable globals/heap. Special-path dead locals after tail-call frame release are not output. Frame/outer/
control/portable CTest4/4 passes. Services are controlled; full recorded-frame replay remains required.
