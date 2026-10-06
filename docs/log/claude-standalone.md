# claude-standalone: standalone Peter session (continues lead's delivery)

Owner: claude-standalone (Claude), worktree data/worktrees/lead, branch lead. Target (swarm/DELIVERY.md):
tse_game/tse_play load the user's GTA/MSM2 data, create a real Peter Actor + graph, accept live input and render
walk -> jump/fall -> upright landing in LS. This file keeps the short blocker list: target, launch/build,
observed failure, dependency/API, expected confirming run.

## 2026-10-05 01:30 — takeover

Merged lead's bb4815817/0dd4f6cf9/1de795459 (rebased 30f048379/732c3f1b5/a40cc3ebf, main e0a5568ee).
Dropped d0321be5e: main 0f467c92b already compares HeroStateJump_vf30_inputs/JumpLocal_vf27_inputs
records and fails unknown answer kinds (answer_diff.cpp:862/885), which is what d0321 stopped short of.
Kept as branch lead-pre-claude-backup.

Current session (unchanged from lead 00:21): tse_game/tse_play boot maps GTA data, builds authored
Settings -> heaps -> Scratch -> Asset heaps -> 29-class ComponentRegistry -> GraphicsDevice -> Actor resource
manager (Actor descriptor only). The hero is GraphSwingAnim (graph/rig/clips read from the install) driven by
msm2host::makePorted with tuning from MSM2 recordings (gta/plugin/tools/tuning.py .tst): seeded recorded
state, not a loaded Actor. No asset is ever requested by the running Game.

## MSM2's actual startup order (static analysis of Spider-Man2.exe)

- 2a6bcd0 pre-init: settings copy to bd24c80; 30f7670; 2af3fa0 InitAllocator; 2a6ded0 CPU/job topology;
  2a6cef0 job scheduler; 29da210; sin/cos tables; **2a418d0 FileSystem init**; bd53ce0 vf2; 29e6c40;
  **295dae0(0x8000)** registers only LocalizationAssetManager (bit 15); 2adce20 acquires the localization
  asset (2adc210 id) through 2960f80; then `while (2960f60(Localization)) 295e980(1)`: a blocking asset
  frame until that first load completes. This is MSM2's first real asset load.
- 2a6b420 engine init: ... **295dae0(0x1ff7fff)** registers the other 24 managers (every bit but 15),
  then ~35 subsystem inits (2e22b20, 28b3930, 29b6d00, ..., 2da6dc0).
- Manager slots (descriptor table 9efd0a0, kind = index): 0 Level 9f103f0, 1 Zone 9f9ace0, 2 Actor 9efbfa0,
  3 Conduit, 4 Config, 5 Cinematic2, 6 Model, 7 AnimClip, 8 AnimSet, 9 Material, 10 MaterialTemplate,
  11 c108d70 (?), 12 9efd5a0 (?), 13 VisualEffect, 14 SoundBank, 15 Localization, 16 ZoneCover, 17 bd4d3b0 (?),
  18 NodeGraph, 19 9efdb60 (?), 20 WwiseLookup 9f73fd0, 21 UberModel, 22 Terrain, 23 9f0d110 (?), 24 Landscape.
- Asset frame 295e980/295f010: Localization 2adc320, 2a46b80, Zone 2e39cf0, 295e540 (gather 29601b0 per
  manager, Actor priority query 2967ae0, submit 295e1e0 -> FileSystem 2a42210), 2965bc0 completions from the
  FileSystem, per completion manager vf14 + 29606f0, then every manager vf9 and 2961be0.

## Correction to lead's 00:21 note

Admission byte baa0ee4 (2961410 admits only the EventBank and localization identities while it is 0) does have
a producer: 2961d80 is called directly from WwiseLookupAssetManager::vf22 2d54650 (after its DAT1 parse 2d53f90
succeeds, 2d54675) and from its failure path 2d54690 (2d546ad). WwiseLookupAssetManager::vf0 2d54560 acquires
`sound/banks/Events.wwiselookup` right after its storage init. So every non-identity load (the hero BODY
included) waits for 295dae0(0x1ff7fff)'s WwiseLookup registration and that asset's load. The xref call index
misses both E8 sites; a raw rel32 scan finds them.

## Blocker list (next actual failure first)

| # | Target | Observed failure / state | Dependency (native) | Confirming run |
|---|---|---|---|---|
| 1 | first real asset load | Game never creates the FileSystem; RequestAssetLoads (physics 55bed2) has no live state (bb8ee98 ring, bb8ef50 worker, bb8ef60 id) | FileSystem init 2a418d0: dx_scrnrdr id 2d2c030, AssetTypeSettings capacity sum -> ring (n*32+8), "FileSystem" linear heap 3131ab0, s_FileCS/CV, ArchiveFileSystem 2a42ae0 (toc read 2a40cd0 + PrepareAssetData), vf5 2a42df0, ring 3134a60, vf0 2a43610 (toc parse 2a40b50, archive tables, IO queues 2a45a70, threads 2a429e0/2a43ef0, archive opens 2a44050) | tse_game --actor-load reaches Localization registration |
| 2 | localization first load | — | 29e6c40, 295dae0(0x8000) + LocalizationAssetManager ctor/vf0 2adbf50, 2adce20, blocking frame 295e980(1): 295e540/295e1e0 submit, worker read, 2965bc0, 29606f0, Localization vf14/vf22 | Localization record loaded (state 4) |
| 3 | 24 managers + Events.wwiselookup | Game registers only Actor | 295dae0(0x1ff7fff): 24 static ctors + vf0s; WwiseLookup vf22 opens admission | admission baa0ee4 = 1 |
| 4 | hero BODY load + Place | — | Actor vf22/PlaceActorAsset (ported), its 50 Peter references through their managers' loads | BODY record loaded with references |
| 5 | Actor creation + graph | — | EntityManager/Actor pool (ported pieces), component creation from the BODY | Game owns a native Peter Actor |

## 2026-10-05 03:55 — blocker 1, part 1: FileSystem startup 2a418d0 in Game (removed)

`msm2::fs` (port/include/msm2/file_system.h, port/assets/file_system.cpp) ports 2a418d0 with ArchiveFileSystem
construction 2a42ae0, TOC read 2a40cd0 (+2a42820 "Archive TOC" allocation, PrepareAssetData), base path 2a42d20,
vf5 2a42df0 (dag/dagstr), vf0 2a43610 (TOC sections 2a40b50, m_File* arrays, command ring, four dispatched-read
rings, threads, Loose Load events, archive opens), RingAllocator init 3134a60, LinearHeap-over-memory 3131c90,
path helpers 3082180/30820f0/30cf7b0/30d0b20/30cf520 and the AssetTypeSettings ring size (n*32+8). State lives in
native-layout images of .data bb8ee98/9f0d860 (initialized from the installed exe); OS files, sections,
conditions, threads, events, heap backends and the IO system are services. Game owns `Msm2FileSystem`
(engine/src/game/msm2_file_system.cpp): POSIX files under the user's install, PlatformSync sections,
InitializeConditionVariable's zero word, the real "FileSystem" LinearHeap (authored budget), and 3133fb0's
retail behaviour (the static main heap c1b1790 is only ever constructed by 312bc80, so it returns null and the
FileSystemDebug heap spans no memory, as in the shipped game).

Check: tests/actor/file_system_oracle (intact original 2a418d0 with controlled boundaries vs port, same exe .data
inputs): 200000 leaf roots (path helpers, 3131c90), installed 51 MB TOC 2a40b50 sections, 400 startup roots
(365 success/35 checked-allocation or section failures, 181 debug heaps, 266 DirectStorage) comparing every
boundary call/argument/order, all heap allocations byte for byte (worker 0x560, TOC after 3099e70, rings),
bb8ee98/9f0d860/bd0ef80 images: 1,402,723 checks, 0 differences. Patched only TEB-dependent leaves the result
never reads (2af4760 thread allocator for the compressed-TOC path, 3aa410 ring debug name) and CRT isalpha/
vsnprintf_s with C-locale equivalents.

Integrated: `tse_game ... --ground 1 --hero peter --actor-load 1` (build data/worktrees/lead/build) now reads the
user's 51 MB TOC through the native path, builds the FileSystem heap/ring/worker and stops at
`StreamingFileSystem 2a45a70 over the DirectStorage IO system 3226570`. Without --actor-load the session is
unchanged code (the flag gates the only new call).

Next (blocker 1, part 2): StreamingFileSystem 2a45a70 (IO system 3226570/32266e0 completion callback 2a45ca0,
four queues 3226580, s_FileIds, version labels 307e700/c149d60) as the DirectStorage platform service; then the
three IO threads 2a429e0/2a43ef0/2a44730 (thread records 3083de0/30833c0, affinity c149e20 from 2a6ded0) and
archive opens 2a44050/2a45c00. Engine+0x79 UseDirectStorage is 1 in the user's settings, so the
DirectStorage branch is the live one.

## 2026-10-05 04:40 — blocker 1, part 2: StreamingFileSystem and archive opens (removed)

Ported StreamingFileSystem init 2a45a70 (IO system, error callback 2a45ca0, Immediate/High/Normal/Low queues,
s_FileIds, version labels 3..6 via 307e700/c149d60), archive open vf16 2a44050 + 2a45c00/30d0940, batch enqueue
2a45e70 (kinds 0-3, label and bucket-event signals, version bump), submit 2a45990, wait 2a46240 into msm2::fs over
the .data images bd0ef80 and c149d60. The DirectStorage layer under it (3226xxx, dstorage.dll) is the platform:
engine/src/game/msm2_io_system.cpp runs each queue's requests in submission order on a host thread (pread into
the destination, fences publish their value and set their event after earlier requests), plus Win32 events.
GDeflate (flag 1) and object reads (kinds 2/3) stay explicit stops until a request uses them.

Check: file_system_oracle now runs the intact 2a45a70/2a44050/2a45c00 inside the 400 startup roots (138,592
IO-system opens compared call by call, regions bb8ee98/9f0d860/bd0ef80/c149d60 byte-exact) and 200,000
2a45e70+2a45990 / 2a46240 roots (171,322 batches, 29,204 rejected, 236,866 signals, 28,623 timeouts): 2,803,124
checks, 0 differences.

Integrated `--actor-load 1`: FileSystem startup opens all of the user's archives through the native path and
stops at `FileSystem thread "Archive Asset IO" procedure 2a429e0 (3083de0 thread records, affinity c149e20
from 2a6ded0)`.

Next (blocker 1, part 3): thread creation 3083de0/30833c0/3083860 with its affinity input (2a6ded0's CPU topology
-> c149e20), RingAllocator 3134xxx reads/commits with condition waits, and the three thread procedures
2a429e0 (asset requests: 2a45220/2a42eb0/2a454d0), 2a43ef0 (loose/dispatch: 2a44e30), 2a44730 (resolve: 2a44840).

## 2026-10-05 06:10 — blocker 1, part 3: IO threads (removed) — FileSystem startup complete

Ported: RingAllocator 3134a60/3134810/3134510/3134b80/31345f0(+31346d0)/3134b20/31347b0 (port/assets/ring.cpp);
thread records 30833c0/3083de0/3083860/30835e0 and the static "Main" registration 2949d0 (port/assets/threads.cpp,
its TLS half being 3083b80); the IO thread bodies 2a429e0 (asset messages 2a45220/2a426e0/2a454d0), 2a43ef0
(loose/DirectStorage command ring), 2a44730 (completion events, 1 ms poll) with read resolution 2a44840 and status
2a42140. Game: Msm2Threads (c149e70 table, suspended start, module TLS+0xb4, "Threads" stack statistics 30f75f0
through the settings host), PlatformSync condition variables (Sleep/Wake/WakeAll over its sections), Wine's
10 MHz QueryPerformanceCounter. c149e20 (thread affinity) keeps its installed 0: 2a6ded0 stores it only for a
command-line topology mode and the user's launch passes none. MSM2's FileSystem shutdown never stops these
threads, so the Game keeps the FileSystem (with its own OS backing) and thread records for the process lifetime.

Checks: ring_oracle 1,000,000 roots (sleeps stand for the other thread: commit/release/teardown) 5,000,000
checks 0; file_system_io_oracle 20,000 thread-record roots (create/start through a real gs-based TEB for module
TLS) + 60,000 IO roots (asset loop, loose loop both paths, resolve thread, 2a44840) 315,973 checks 0;
file_system_oracle unchanged 2,803,124 checks 0.

Integrated `--actor-load 1`: 2a418d0 returns 1 (bb8ef58 set); the Asset IO, Loose IO and Resolve IO threads run
parked on their rings/events; the 1160-frame Peter session completes (rc 0, 5 of 5 runs).

Next (blocker 2): the rest of 2a6bcd0 after FileSystem: bd53ce0 vf2, 29e6c40 (two crypto/hash providers with a
16-byte key), 295dae0(0x8000) with LocalizationAssetManager construction and vf0 2adbf50, 2adce20's localization
Acquire, and the blocking asset frame 295e980(1) until it loads.

## 2026-10-05 06:40 — blocker 2 mapped: the Nixxes platform layer sits before the first asset load

2a6bcd0 after FileSystem: `bd53ce0->vf2` is the application object (static, constructed by the CRT initializer
24640 -> 3772b0 -> 3506e00 -> 2af5e30); vf2 3507670 -> vf32 3507b20 selects the runtime languages and overwrites
AssetManager Audio/Text (c1431b8/c1431bc), which the localization asset path (2adc210) and archive language
selection depend on. Its inputs are platform services created by the Nixxes layer 3175880 (called from WinMain
372ef0, which also runs CPU detection 31f35e0):
- Steam: 372340 maps SteamApps()->GetCurrentGameLanguage() to a language index; NxSteamImpl (31fdd20, init vf4
  32001f0, which checks WINELOADER/Proton) answers vf5 (+0x114). The user's install runs RUNE's emulator:
  `steam_emu.ini [Settings] Language=english`.
- Settings store 31f8400 (registry): vf4/vf10 read englishVO / AudioLanguage / TextLanguage and write the default
  back when absent (31fafe0 -> vf17). The user's values live in the Proton prefix registry
  `HKCU\Software\Insomniac Games\Marvel's Spider-Man 2`: englishVO=1, TextLanguage=1, FirstRun=0, ShowLauncher=1.
- App vf25 374140 / vf26 3742b0: pure language mapping.
Then 29e6c40 (two Cryptography::BCryptor objects at bae9030, vf1 BCryptOpenAlgorithmProvider/vf8/vf10 key
d352ae76 73a4fe16 567aac88 78a5d8d6), 295dae0(0x8000) + LocalizationAssetManager vf0 2adbf50, 2adce20 and the
blocking frame 295e980(1) (295ea30, 2adc320, 2a46b80, Zone 2e39cf0, 295e540, 2965bc0, 29606f0, vf14, 2961be0),
whose request reaches the Asset IO thread's 2a42eb0 (load jobs 295cc50/295cdf0/295d170/295d310, the bd0efe8
callback), the DirectStorage dispatch 2a44e30 and GDeflate reads.

Planned sourcing for the platform answers (same inputs the shipped game reads on this machine, read-only): the
install's steam_emu.ini for the Steam language and the Proton prefix's user.reg for the MSM2 settings key, with
the store's own writes kept in the engine. Wine's answers for locale/CPU topology where the game asks Windows.

## 2026-10-05 08:00 — blocker 2, part 1: platform answers, runtime languages, BCryptors (removed)

Coordinator decision (2026-10-05): the standalone answers MSM2's PC platform queries from the engine's own
settings file, never from the Proton prefix or steam_emu.ini; missing keys fail fast; the game's registry writes
go to the same file; CPU topology/locale come from the host OS; BCrypt is implemented and checked against
Windows/Wine.

- engine/config/msm2-platform.ini (seed, provenance per key) -> $XDG_CONFIG_HOME/trevorswing/msm2-platform.ini
  (`--platform-settings FILE` overrides). [Steam] Initialized=1 (the user's registry has englishVO but no
  AudioLanguage, so 3507b20 took the Steam branch), GameLanguage=english (RUNE steam_emu.ini). [Settings] =
  HKCU\Software\Insomniac Games\Marvel's Spider-Man 2: englishVO=1, FirstRun=0, ShowLauncher=1, TextLanguage=1.
  tse::Msm2Platform (engine/src/game/msm2_platform.cpp).
- msm2::platform (port/assets/platform.cpp): NxSettingsImpl vf4/vf5/vf10 (31fb5a0/31fb560/31fafe0), Steam
  language 372340, GameModeControl vf25 374140 / vf26 3742b0 (audio availability = ArchiveFileSystem vf17
  2a43c80, which opens the language archive; 3082af0), vf32 3507b20 writing AssetManager Audio/Text c1431b8/bc
  before 295dae0. The no-command-line values (region a0160dc=11, override c1de857/a028284) are the installed
  ones: only WinMain's `-sku` and language options write them.
- BCryptors: static initializer 25e230 (29e5dd0 x2), 29e6c40 (vf1 29e63e0 AES+RNG+GCM, vf8 29e62d0, vf10
  29e6160 with key d352ae76 73a4fe16 567aac88 78a5d8d6). The engine's BCrypt answers AES ObjectLength 654,
  the value GE-Proton 11-3 returns (probe data/scratch/claude-standalone/bcrypt/probe.cpp; Windows 10 gives the
  same). AES-GCM encryption itself stays an explicit stop until saves use it.

Checks: platform_oracle 7,872 exhaustive vf25/vf26 mappings (region -3..20 x language 0..40 x 4 availability
masks), 29 Steam names, 100,000 3507b20 selections (store gets/sets/default write-backs, archive checks),
2,000 cryptor startups with injected BCrypt failures: 211,901 checks 0. file_system_io_oracle adds 300,000
3082af0 and 50,000 2a43c80 roots: 715,973 checks 0.

Integrated `--actor-load 1`: languages selected (Audio 1, Text 1 for this install), cryptors up, session rc 0.
Next: 295dae0(0x8000) LocalizationAssetManager (ctor + vf0 2adbf50), 2adce20, blocking frame 295e980(1).

## 2026-10-05 09:20 — blocker 2, part 2: 295dae0(0x8000) and the Localization manager (removed)

Ported 295dae0 (msm2::actor::StartAssetManagers, port/actor/asset_startup.cpp): language setters 30750c0/3075110,
loader byte from settings+0xe8, descriptor registration + KeepLoaded (lead's ports), the 0x40/0x2 settings
zeroing, the one-time block (2965950 completion list + section, 295d0b0 "Asset Loader Temp Allocator" (settings
+0x114) and "Asset Loader Ready Queue" (0x1600000) rings on the permanent heap with the producer thread id,
2a42130 load callback 295d5c0 into bd0efe8, worker scratch extent 2af4680/2a41f30). The Config bootstrap 29d92f0
and the VFX branch are explicit stops (not reached by mask 0x8000). Regions: AssetLoaderData baa0c78 (0x148),
AssetCompletions baa0f00 (0x3c030), started baa0ea0, config handle baa0ea8. Localization: static ctor 264c80
(24ec80 + byte +0x133), vf0 2adbf50 (0x78-byte records, "Default Localization Asset", 2960ce0 storage, +0x78 |= 8,
acquires 2adc210's path through 2960f80 = 3075160 path identity + 2961000 with origin "Localization Manager").
Game: Msm2ActorResources hosts the Localization manager image 9f15810 with its vtable copy 5d42ef0 next to the
Actor manager, maps descriptor capacities to the live settings and dispatches vf0 2adbf50 to the port (any other
manager's vf0 is an explicit stop naming its rva); `start(0x8000, host)` replaces the old direct initialize in
--actor-load mode.

Checks: asset_startup_oracle 3000 intact-295dae0 roots (8 masks, injected allocation and vf0 failures, loader
already started or not; descriptors, registered table, loader, completions, settings, started/config, bd0efe8 and
every allocation compared byte for byte), 4000 intact 264c80 + 2adbf50 roots (capacity 0..8, injected record
allocation failure, Acquire returning a record or null; manager image, records, UID storage and the call log
compared), 2960f80 over its path-identity/argument mapping: 139,492 checks 0. actor_manager / actor_manager_static
/ model_manager oracles unchanged (0 differences).

Integrated `--actor-load 1`: 295dae0(0x8000) returns 1, the Localization manager is registered and its vf0
acquires the localization asset (record requested, not yet loaded); 1160-frame session rc 0.
Next: 2adce20 and the blocking frame 295e980(1) until the localization record reaches the loaded state.

## 2026-10-05 11:40 — blocker 2, part 3: the asset frame 295e980 ported (not yet wired)

msm2::actor::UpdateAssetFrame (port/actor/asset_frame.cpp) = 295ea30 + 295f010: priority table 9efcfc8 (qsort
3080580), budget fraction baa0ea4 from the application phase (bd53ce0->+8b8), EngineAmortization (c142958 +c/+10/
+14/+18/+1c) and Engine+10c (c142c4c) budgets scaled by the frame time 2c83700 (renderer history c0b46f0/c0b4710
via 2c8c1b0, fixed time c0b2a68, display settings = graphics settings +7a8 via 3175ee0 vf32, refresh 31faa30 asked
twice) and 295da80; per-manager vf2/295fcf0/vf3; the Ready Queue loop 295cfc0 (+307e5a0 version labels c149d60)
into 29606f0 with 295f6a0 on refusal; 2961700 per manager; 2adc320/2adc280 Localization upkeep; 2a46b80/3095f30
file-handle map bd0f0a0 aged by c10e6f4; 2e39cf0 (Zone's no-op path); 295e540 (29601b0, catalogue dependencies
2967ae0/2966760/2967c40 over badd160 with chain base c0bd738, 2961f70, 295f780) into 295e1e0; 2965bc0 (29622d0 ->
2a41fe0 kind-2 messages on the commit ring bb8ee98); vf9 + 2961be0 release sweep with Zone+298. Also the
AssetManagerBase defaults 2960f60/28a7420/2962270/2961970/2960290/30cfd10 and 295f610/295f780.
Explicit stops (each names its native): job queue bec7150 (2bfe080), Config reload (baa0ea8), non-blocking
manager updates, the deferred-completion flush (2c8dce0/2a6ea90), Zone config apply/handle release, debug heap.

Check: tests/actor/asset_frame_oracle runs every original intact against the port over the same arena + exe .data
regions (fake managers on real 2960ce0 storage and UID maps, real loader/commit rings): 13 leaves x 6000 cases,
3000 dependency queries (16,469 dependencies), 3000 x 2961f70 / 2965bc0 / 295cfc0+307e5a0 / 2adc320 / 3095f30+2a46b80
/ frame timing, and 4000 whole 295e980(1) frames (7993 ready jobs, 7084 handled, 3705 submits, 4885 releases, 320
posts): 79,748 checks, 0 differences. 29622d0's packed byte 3 is an uninitialized stack byte in the original; the
port writes 0 and the oracle clears it on both sides.

Next: host the frame's globals in the Game (Zone static 283b00, file-handle map 2600c0, EngineAmortization settings
container, application phase, frame-time history, graphics settings +7a8), run `while (2960f60(Localization))
295e980(1)`, and port the FileSystem side the first request reaches: 2a42eb0 (load jobs 295cc50/295cdf0/295d170/
295d310), 2a44e30 DispatchReads, the load callback 295d5c0, then Localization vf22 2adc0f0 -> 2adbb50.

## Separable work items (2026-10-05 12:30)

Each item is independent of the others; interfaces are the port's service boundaries. Static analysis helpers on
adipc: data/scratch/claude-standalone/msdis.py (whole-function disassembly by .pdata), xref.py (rip-relative refs),
text.asm (full .text listing, addresses without the 0x140000000 base).

1. Nixxes graphics settings (blocks the first asset frame). Object c1c4910 = 3178cd0 -> ctor 3176ac0 (0xff0 bytes,
   vtable 83878e8), created in platform init 3175880. The asset frame reads vf32 31792c0 = +7a8, a 0x10c-byte display
   block, through msm2::actor::DisplayServices (DisplaySettings(), RefreshRate(settings) = 31faa30, asked twice) and
   uses +0 Fullscreen, +1 ExclusiveFullscreen, +4 Monitor, +34 RefreshRate, +38 VSync. Producers: defaults 31fba30
   (31fb780 presets, 31fbc20 monitor mode/refresh: display manager c1c4950 = 31e7150 vf5 count / vf6(i) monitor,
   31e8760 modes, 31e7ce0 current refresh via EnumDisplaySettings, default 60), registry schema 31f8fd0 (61 keys of
   HKCU\Software\Insomniac Games\Marvel's Spider-Man 2\Graphics -> offsets, kinds 0 bool/1 int/2 dword/3 float) read
   by NxSettingsImpl 31faaa0/31fc700, applied by vf33 3178360 (vf37 317f9b0 sanitize: GPU feature queries via
   3175ee0 vf+a0, upscaler/frame-gen mode +d8, VSync/Exclusive rules; 31f7980 compare). Engine side: a [Graphics]
   section in the engine settings file (seed: this install's registry values above), host monitor/GPU answers.
2. Settings containers EngineAmortization and EngineDebug in Msm2Settings (lead's 6-container host):
   EngineAmortization descriptor 9ffba18 {name 83503e8, object c142958, type 9ffb8b0} - the frame reads +c/+10
   completion window min/max, +14 enable, +18/+1c release window min/max. EngineDebug descriptor 9ffc088 {object
   c142f40, type 9ffbf10} - 29606f0 reads +9 force load failure, +a force diagnostic. Needs their selector
   metadata in SettingsSource, constructors/initializers from the type metadata, and registration order.
3. The 24 other asset managers for 295dae0(0x1ff7fff): per manager its static constructor (CRT), vf0, and the
   vtable slots the frame/loads reach (AssetManagerBase defaults are ported in asset_frame.cpp). Descriptor
   9efd0a0 index = kind:
    0 Level 9f103f0 ctor 264870 vt 5d3acf8 vf0 2a76610 | 1 Zone 9f9ace0 ctor 283b00 vt 82bcc08 vf0 2e35c10
    3 Conduit 9f0c3a0 ctor 25dbe0 vt 5d2ef98 vf0 29c97d0 | 4 Config 9f0c520 ctor 25e030 vt 5d2f568 vf0 29d8ad0
    5 Cinematic2 9eff460 ctor 25c410 vt 5d2d3a8 vf0 29b2dc0 | 6 Model 9f16630 ctor 2653f0 vt 5d46038 vf0 2b20140
    7 AnimClip 9efc1f0 ctor 2502f0 vt 5d22bf8 vf0 28bf770 | 8 AnimSet 9efc5e0 ctor 250930 vt 5d24c78 vf0 28f82f0
    9 Material 9f15f40 ctor 264d80 vt 5d43fe8 vf0 2aeb670 | 10 MaterialTemplate 9f16170 ctor 264e40 vt 5d440f8 vf0 2aebd80
    11 c108d70 (bss object, ctor not located) | 12 9efd5a0 ctor 250f60
    13 VisualEffect 9f99430 ctor 2831d0 vt 82b9aa8 vf0 2ddce60 | 14 SoundBank 9f6adc0 ctor 280730 vt 812c4e8 vf0 2d2e460
    16 ZoneCover 9f9abb0 ctor 283a70 vt 82bcaa0 vf0 2e35330 | 17 bd4d3b0 (bss object, ctor not located)
    18 NodeGraph 9f46fe0 ctor 266360 vt 5d4c218 vf0 2bc1590 | 19 9efdb60 ctor 25a200 vt 5d2bb80 vf0 2982fa0
    20 WwiseLookup 9f73fd0 ctor 281dd0 vt 8131f98 vf0 2d54560 | 21 UberModel 9f97dd0 ctor 282e80 vt 82b7ae8 vf0 2db6fa0
    22 Terrain 9f7e6b0 ctor 2826b0 vt 8134010 vf0 2d7a0e0 | 23 9f0d110 ctor 25e350 vt 5d31570 vf0 2a086e0
    24 Landscape 9f10250 ctor 2647e0 vt 5d3a600 vf0 2a73140
   (2 Actor and 15 Localization are done.) Interface: Msm2ActorResources hosts each image + vtable copy and
   dispatches vf0/vfN by identity to the manager's port; capacity = AssetManager settings c143090+offset.
4. Job system: CPU topology 2a6ded0 (31f35e0 detection; host OS), scheduler 2a6cef0 (workers bd24db0, count
   bd24dd0/bd24dc8), job submit 2a6e740/2a6e490, waits 2c8dce0/2a6ea90. The asset frame stops at the job queue
   bec7150 (2bfe080) and the deferred-completion flush until this exists.
Kept on the critical path by me: FileSystem asset requests (2a42210 wiring, Asset IO 2a42eb0 with load jobs
295cc50/295cdf0/295d170/295d310, 2a44230, 2a45890, DispatchReads 2a44e30, GDeflate, load callback 295d5c0 into the
Ready Queue), the Localization handler vf22 2adc0f0 -> 2adbb50, and the Game's hosting of the frame statics (Zone
283b00, file-handle map 2600c0, application phase, frame-time history). Status 17:30: all done except 2a44e30
(DispatchReads, the Loose IO thread's path; this load does not reach it). Items 3 and 4 as above; for item 3 the
frame services in Msm2ActorResources (FrameServices) are where each new manager's vtable slots get dispatched, and
the Ready Queue load callback (Msm2ActorResources::loadCallback) is where its vf4/vf7 go. For item 4 the frame's
stop is `if(s.jobCount)` in UpdateAssetFrame (bec7150+8008, hosted at its installed 0).

## 2026-10-05 13:40 — item 2 removed: EngineAmortization and EngineDebug settings

Coordinator (12:40): take items 1 and 2 myself, then the critical path; items 3/4 go to parallel agents later.
Msm2Settings now registers 8 containers: + EngineAmortization (descriptor 9ffba18, type 9ffb8b0, 0x24 bytes,
ctor 2fda7a0, no +100 initializer so DDL+d8 Reset 2fda660) and EngineDebug (9ffc098, type 9ffbf10, 0x60 bytes,
ctor 2fdac90, Initialize 2fdafb0 -> defaults 2fdc7f0 -> 2fdda10 clearinghouse path as a kind-16 scalar file set
30c8730/30986a0 "Scalar File Set Length Hash"). SettingsSource selectors accept kind 16 (0x18 bytes); assigning one
in text stays the parser's "unsupported type" stop (the shipped text never does). 2fdda10's path hash is a
function-local static (c142fa0); the port computes PathIdentity of the same literal.
Authored result on this install (profile nixxes): AssetInstantiation 0.003/0.005, AssetDeletion 0.0015/0.0035,
ZoneInstantiation 0.002/0.014, both UseLeftover flags true; FailAllAssetLoads/FailAssetsAsMissing 0.
Checks: amortization_settings_oracle 20,000 roots (80,000 checks, 0 differences); msm2_settings_host_test runs
the original full bootstrap/parser with the same 8 containers and compares both objects byte for byte (text and
SettingsHeap context compared through their owners) and the warning count: passes.

## 2026-10-05 15:10 — item 1: Nixxes graphics display block, as far as the Localization frame needs it

Ordering found while porting it (static): 3175880 (WinMain 372ef0) creates the logger c1c4938 first, the graphics
object c1c4910 at 3175927 (3178cd0 -> ctor 3176ac0 runs 31fba30 into +7a8 and +8b4), then the display manager
c1c4950 (31e7150, empty output list) at 31759a2 and NxSteamImpl c1c4998 at 31759ae. The NxApp runner 322dfa0 calls
application vf0 373c80 -> 35078e0 -> 2af63c0 -> pre-init 2a6bcd0 (FileSystem, Localization's blocking frame)
before vf24 3743e0 -> 31760b0 -> graphics PreInit vf2 317c750 (adapter/output/mode enumeration: display manager
vf4 31e6ad0 etc., device creation incl. the raytracing tier) and before vf1 373cb0 -> 35070e0 -> 2a6b420 -> graphics
vf4 3179b50 (FirstRun/registry load, sanitize). The Nixxes log's first line ("[NxApp] PreInit", 317c85f) is where
its log file opens, so it shows nothing of pre-init.
Consequence for the first frame: +7a8 is the constructor's 31fba30 with logger present, no NxSteamImpl, c1c4910
still null (so no provider preset) and no display manager: window/fullscreen size from GetSystemMetrics(0/1),
RefreshRate 60, Fullscreen 1, ExclusiveFullscreen 0, VSync 1. 31faa30 then sees the display manager with 0
outputs and returns +34 = 60. TargetFrameTime's limit/refresh = 1/60.
Done:
- port/assets/graphics_settings.cpp: monitor-record functions, 31fbc20/31fb780/31fba30 defaults, schema 31f8fd0
  (62 entries, checked against the native builder), 31fabb0, sanitize 317f9b0, 3179b50's block dataflow
  (InitializeDisplay, not oracled: native 3179b50 creates the window), 31faa30, ConstructDisplays (3176ac0's
  two 31fba30 calls). Services name the real objects: NxSteamImpl vf24 Big Picture (+118, SteamTenfoot) / vf25
  Steam Deck (+119), the game's provider 9f163e0 (vtable 5d44cc8) vf9 preset / vf2 feature.
- graphics_settings_oracle: 40,000 cases, 120,063 checks, 0 differences; 31fba30/31faa30 cases also run with
  the logger/NxSteamImpl/c1c4910/display-manager slots empty and with 0 outputs.
- engine/src/game/msm2_graphics.{h,cpp} (tse_msm2_graphics): the constructor-time services, GetSystemMetrics from
  SDL3's primary display (desktop mode x pixel density; MSM2's manifest is dpiAware True/PM). Every service the
  pre-PreInit state cannot reach throws.
Not on the Localization path (needed at engine init 2a6b420, recorded for later): provider vf9 2af5440 matches the
adapter Description (31e8310 -> IDXGIAdapter::GetDesc of output 0) against wide-string tables 5d44d58..5d45278
(RTX/GTX/Radeon/Arc/Intel names) using GPU-info c1c4958 (31a7990, vtable 838ee80) vf21 31a7d80 vendor kind
(0x1002/0x1022 -> 1, 0x8086 -> 2, 0x10de -> 3; vendor id lazily from the same GetDesc, 31a7ad0) and graphics vf52
-> device c1c4960 (318cf10, vtable 838aad8) +10 = D3D12 raytracing tier, set by 318adc0 at PreInit (0 when
dedicated+shared memory < 12000 MB). On this machine the shipped game logged NVIDIA GeForce RTX 5090 (10de/2b85),
"Ray Tracing Tier 1.1", one output 1920x1080 with 60 Hz modes only, HDR off, max luminance 270, VSync on, Reflex
on; registry FirstRun=0, ShowLauncher=1. The engine init stage will need these from the host (Vulkan device
properties/ray-tracing extensions, SDL3 display modes) plus a [Graphics] section in msm2-platform.ini.

## 2026-10-05 17:30 — milestone: the Localization asset loads through MSM2's own path

Integrated `tse_game ... --ground 1 --hero peter --frames-every 0 --actor-load 1` (build data/worktrees/lead/build,
needs SDL video: XDG_RUNTIME_DIR + WAYLAND_DISPLAY on adipc): pre-init now runs 2adce20 (2adc280) and
`while (2960f60(Localization)) 295e980(1)`. The request goes 295e540 -> 295e1e0 -> 2a42210 onto the command ring, the
Asset IO thread's 2a42eb0 resolves it in the archive TOC, claims a load job in the Ready Queue, the load callback
295d5c0 -> Localization vf4 295faf0 allocates the buffer (Small/Large asset heaps), the read goes to the IO system
(queue 3) and signals the StreamingFileSystem label; the frame pops the job (295cfc0/307e5a0), 29606f0 -> vf21
295f9e0 -> vf22 2adc0f0 -> 2adbb50 places it and 2960330 marks the record 4. Run: "MSM2 localization asset loaded
after 1595 blocking asset frames (section d540a903 word 94733)", then the 1160-frame session, rc 0; frames.csv is
byte-identical to the same session without --actor-load.

Ported (each with an exe oracle, all 0 differences):
- 2a42eb0 HandleAssetRequest, 2a44230 ResolveAssetRequests (2a40e10 TOC lookup, languages a0160d8/a0160d4, dx id
  bd0ef80, archive open on first use, rows bb8ef80 = 0x10000 x 0x18 sorted by 3080580/2a427e0 (64-bit key), status-1
  jobs for missing AssetIds), 2a45890/295d6e0 type check (5d28f20). Read batches as 2a42eb0 cuts them (0x7e jobs /
  0x6400000 bytes per submit, 0x100 reads / 0x1000000 bytes per 2a45e70). 307e610's running version only feeds
  2a45e70's unused seventh argument and 2a45940 is a RET; neither is modelled. asset_io_oracle: 20,000 roots
  (15,000 whole requests, 45,352 load callbacks, 47,693 reads in 17,090 batches, 20,233 Ready Queue waits).
- Load jobs (port/actor/asset_io.cpp): 295cc50 claim, 295cdf0 publish, 295d170/295d310 loader section + owner, 295cf90,
  the load callback 295d5c0 and AssetManagerBase vf4 295faf0 / vf7 295fbd0. RingAllocator 3134cc0 (claim without
  publishing) and 31344b0 (publish): ring_oracle extended to 9 operations, 1,000,000 roots.
- Zone manager static constructor 283b00 / destructor 5291230 and the file-handle map's 2600c0, and Localization
  2adbb50: asset_statics_oracle (20,000 + 20,000 roots).
- 2a42210's worker notification now passes the worker's vtable identity (vf19 2a44150 is a RET); the
  asset_load_request_oracle reads the slot itself (unchanged result).
Game:
- One critical-section owner for MSM2 (Msm2SettingsHost::sync()): the FileSystem and the asset managers lock each
  other's sections (the Asset IO thread claims jobs in the loader's ring).
- Msm2ActorResources hosts 295e980's statics (9efcfc8 priorities, baa0ea4/ec0/dc0/dc8/e98) and, before their own
  subsystems exist, the renderer's frame-time history (c0b46f0/c0b4710/c0b2a68), c10e6f4, c1b108c, badd160/c0bd738
  and the job count bec7150+8008 at their installed values; the Zone image (283b00) and the file-handle map
  (2600c0) are constructed with the other static managers in CRT order. Its frame services dispatch the
  Localization manager's vtable slots by identity (RETs 29618c0/29616f0/29616e0/29618d0, 2960120 = 4, 2961d90 = 0,
  295f690 -> vf14, the ported 28a7420/2962270/2960290/2961970/2960f60/295f9e0/2adc0f0); any other slot stops with its
  rva. The application phase (ac3b7c0+8b8) is 0 from its constructor 2af5e30.
- Graphics: the frame's display block is the graphics constructor's 31fba30 result (see 15:10).
- IO system: DSAR archives are read in their uncompressed address space through the block table (LZ4 type 3,
  GDeflate type 2, the decoders lead already checks against these archives). This is the work of Nixxes' IO layer
  (3229150 parses the DSAR header, 3227800 builds the DirectStorage requests) and is not ported line by line: the
  IO system answers each read with the same bytes. Decision point for the coordinator.
Not reached by this load (explicit stops kept): the frame's job queue, Config reload, non-blocking frame,
deferred completion flush, Zone config/handles, every other manager's slots, the asset failure diagnostics.

## 2026-10-05 18:20 — coordinator decisions applied: DSAR as a proven platform service, module static storage

Platform service: Msm2IoSystem stands for Nixxes' DirectStorage layer (3226xxx: queues, files, fences, events) and
the decompression it requests. Map checked in the exe: DSAR block type -> request format at 322bb3e (0 -> none,
1 -> 0x80, 2 -> 1 GDeflate, 3 -> 0x81 LZ4); the custom-decompression handler 3229600 decodes 0x81 with 3089690 and
format 1 with the GDeflate tile loop over 506f9d0/506fa20/506fa10 (64 KiB tiles, header id 4, offset 0 = last tile's
size). The install has only types 2 and 3. engine/tests/msm2_dsar_sweep reads every block of every DSAR archive
through Msm2IoSystem at its uncompressed range, plus a 64-byte read across every block boundary, and compares them
with the exe's own decoders run in-process: 180 archives, 2,586,998 blocks (2,467,663 LZ4, 119,335 GDeflate),
231,434,665,984 bytes, 2,546,471 boundary reads, 0 differences (1 min 55 s on adipc). ctest runs it on every
97th block. The 11 non-DSAR files are read raw.
Other platform services (OS level): critical sections/condition variables (PlatformSync, one owner per process),
QueryPerformanceCounter/Frequency (Wine's 10 MHz), GetSystemMetrics (SDL3 primary display), file IO, threads.

Module static storage: Msm2SettingsHost::moduleData(rva, bytes) is the image's data section (.data + .bss, rva
991c000, 0x2a349a8 bytes) at its installed values, one copy per process. The statics of subsystems that are not
ported yet are read there and nowhere else: renderer frame-time history c0b46f0/c0b4710 and fixed frame time
c0b2a68, frame counter c10e6f4, debug reference counts c1b108c, name catalogue badd160 and chain base c0bd738, job
queue count bec7150+8008, main heap c1b1790 (FileSystem). When a subsystem lands it takes its storage from the same
call; there is no second copy to switch from.
For claude-jobs: the job queue object at bec7150 (the asset frame reads its count at +8008 via 2bfe080's test) is
moduleData(0xbec7150, <its size>); please take it from there so the frame and the job system share one object.
The frame's stop is `if(s.jobCount)` in msm2::actor::UpdateAssetFrame.

## 2026-10-05 19:30 — D3D12/DXGI boundary: native vkd3d-proton + native DXVK DXGI work on adipc

Coordinator decision (2026-10-05): the D3D12/DXGI API is the platform boundary; MSM2/Nixxes code above it is ported
exactly (graphics vf6 317ac50, NxStorage 2a6b910, shared scratch 2c7fcf0, TextureDefaultsInit 2d9dca0, 2ade4f0,
2a46b20) with oracles recording the D3D12/DXGI call sequence and arguments against the exe; behind it a real
D3D12-on-Vulkan implementation.
Result: both of GE-Proton11-3's components build and run natively. DXVK 1a5919b7 (native, SDL3 WSI) supplies DXGI;
vkd3d-proton 3dfc6f07 (native) supplies D3D12 once a 30-line patch lets its native D3D12CreateDevice take the DXGI
adapter (QueryInterface IDXGIAdapter, find its VkPhysicalDevice, make it the device's parent) as its Windows build
does; unpatched, the native path ignores the adapter and the DXGI swapchain's GetAdapter dereferences a null parent.
Smoke test (factory -> EnumAdapters1/GetDesc1 -> outputs/GetDisplayModeList -> D3D12CreateDevice -> OPTIONS5 ->
command queue -> CreateSwapChainForHwnd(SDL_Window*) -> Present): adapter "NVIDIA GeForce RTX 5090" 10de/2b85
32607 MB, one output 2560x1440 with 28 modes, raytracing tier 1.2, swapchain and present S_OK. Kit and patch:
engine/third_party/d3d12-native (build.sh); environment in docs/ENVIRONMENT.md.
Open: DXVK's native SDL3 WSI has no EDID reader, so outputs report blank HDR metadata and luminance where Wine read
the monitor's EDID (the shipped game logged Min 0.5 / Max 270 nits); 31fbc20 puts that peak into HDRMaxNits. To fix
in the DXVK build (read /sys/class/drm/*/edid for the SDL display) before graphics PreInit runs on it.

## 2026-10-05 21:00 — job system integrated; Physics container; module image mapped; lift plan

Integrated claude-jobs' Msm2Jobs (main 132a410ec) in the Game, in WinMain/pre-init order: 3175880's 31f35e0
(detectCpu) before the graphics object, then after InitAllocator 2a6ded0 (initializeTopology) and 2a6cef0
(initializeScheduler), then FileSystem 2a418d0. Wiring:
- Physics settings container c143be0 (descriptor 9fff288, type 9ffeff0, 0xbc bytes): constructor 2fea4e0 (memset)
  and DDL Reset 2fea5e0 -> 2feae10(0, object) ported (port/settings/physics_settings.cpp; amortization_settings_oracle
  extended, 20,000 roots / 0 differences over the four settings types), registered in Msm2Settings as the ninth
  container; Msm2Jobs reads its +4/+5/+b8 bytes (1/1/1 from Reset; the authored text does not set them).
- FileSystem threads take c149e20 from Msm2Jobs::affinity()+0x10; FileSystem TryLock (295d170's
  TryEnterCriticalSection 3083370) goes to PlatformSync::tryLock.
- Msm2ActorScratch's worker Scratch (2a6c730) answers from Msm2Jobs::workerScratch().
- Asset frame: 295ea30's 2bfe080(bec7150) is called every frame (FlushJobQueue); 295f010's deferred retry is
  ported: 2c8dce0(0), 2a6ea90([bd24dd0]), then per job 29606f0(force 1, vf14) and the kind 6 (2b21cd0, 2cf2290,
  2b645c0), kind 10 (2aed8a0) and kind 23 with job+10 == 0 (2cf2150) completions, 295cfc0, baa0e98 = 0. The kind
  completions are frame services; the Game's are explicit stops until Model/Material/9f0d110 and the renderer land.
  asset_frame_oracle covers it (356 deferred retries, 41 kind completions in 4,000 frames, 0 differences). The
  frame state no longer reads bec7150+8008 (the job queue is the job system's).
Run: localization loaded after 1907 blocking frames (job workers running), session rc 0.

Module image: Msm2SettingsHost::moduleData now returns the module's whole address range: SizeOfImage bytes mapped
at a 64 KiB-aligned base the kernel picks (GTA's image holds 0x140000000 in the Game), filled as the Windows loader
does (headers, sections, zero tails, every DIR64 base relocation applied for the base delta). InstalledImage takes
the same base, so installed pointers, imageBase()+rva identities and moduleData agree; oracles keep the preferred
base (no relocation), as ts::PeImage maps the exe. This is the storage lifted code addresses (G(rva) = base + rva).
Migrated so far (each subsystem's statics are now references into the image at their rvas, no copies): settings
(the nine container objects, Settings Heap c1b3870, arena c1b3d60, registry c14e4b0/c14e4f0, flags a022340/c1b3d58/
c1b10a4, container/profile counts, list and table c1c3d60..c1c3f80), heap mode/failure a019448/c1b1290 and backend
types 837c688 (now the image's .rdata objects), object statistics c1b0e40, thread indices a018c94/a018c98, Actor
heaps (9f162e0, bd523b0, bd519d0, bd51ec0, bd52d90, bd519c4..bd52d88), Scratch headers bd539a8/bd539e0, component
registry (bae4924..bae4948, 9f017b8), FileSystem (bb8ee98, 9f0d860, bd0ef80, c149d60, request table bb8ef80), thread
table c149e70/c149e68/a018ca0, job system (c1c4b60, c149e10, bd24db0, bec7150, bae8ea0, c0b3c60, c0b4c14), Actor/
Localization/Zone managers, descriptors, loader, completions, frame statics (9efbfa0, ba9c820, 9efd0a0, baa0dd0,
9f15810, baa0c78, baa0f00, baa0e98..baa0ee4, 9f9ace0, bd0f0a0, 9efcfc8) and their .rdata vtables. The descriptor
table no longer gets rewritten: its installed (relocated) pointers already name the image's settings and managers.
Not yet: component ClassInfo records (InstalledComponentTypes copies), DDL metadata copies (DdlMetadata), the
container records' list (host nodes), module TLS (per-thread copies of fields), RuntimeProfiles.
Tests: every exe-vs-host comparison maps exe-image addresses (preferred base) to the host's relocated image
(ts::Rebase in tests/swing/pe.h, or the comparison's range table); msm2_actor_resources_test runs each scenario in
its own process state (a second resource owner on one module would see the first one's registrations).

For claude-jobs: msm2_jobs_test is flaky on its own build too (claude-jobs worktree binary, 2 of 12 runs SIGSEGV; on
lead 4 of 12 SIGSEGV and 1 hang at 100% CPU on the main thread). The crash is inside the test's job body:
#0 std::_Function_handler<..., main::$_0>::_M_invoke, #1 tse::Msm2Jobs::Impl::RunJob, #2 msm2::jobs::WorkerThread,
#3 HavokWorkerThread, thread "Job Hi/Lo n". Msm2Jobs' images are now references into the module image (same
layout, same initial values); ctest ran it green once on lead before the migration as well.

Plan for engine init (2a6b420) and graphics PreInit (317c750): mechanical translation with engine/tools/lift.py.
--check over 2a6b420 with --follow --open-sites: 4,624 functions; what does not translate is OS imports (critical
sections, events, semaphores, VirtualAlloc, QPC, threads, malloc, FormatMessage...), gs (TEB/TLS), a few
instructions (tzcnt, cvtps2ph/cvtph2ps, vinsertf128, psrad by register, btr mem/reg) and 4 ordinal imports
(XAudio2_9 #1, SHELL32 #165, two .rdata slots). lift.py gained --import-host (an import without --icall becomes
liftImport(c, slot, entry_rsp), the host's platform implementation of that import) and two VEX fixes (VexInsn has
no capstone id; one-operand VEX forms). Prerequisite: every ported subsystem's statics at their rvas in the module
image (settings containers, FileSystem, scratch headers, job system images and TLS), so lifted and hand-ported code
share one storage. That migration is next, then the import/TEB layer, then 2a6b420 with call-sequence oracles.

For claude-d3d (docs/log/claude-d3d.md): the code above the boundary calls D3D12/DXGI the way the exe does —
exported entry points (CreateDXGIFactory2, D3D12CreateDevice, D3D12GetDebugInterface, ...) and COM methods through
vtables with the Windows x64 calling convention (ms_abi), on objects whose layout is the COM layout. Please provide:
(1) the implementation behind those entry points with ms_abi COM vtables (vkd3d-proton's native build declares its
COM methods ms_abi on x86_64; please confirm DXVK native's DXGI does the same, or say what it uses); (2) the
recording harness at the vtable level — a wrapper that can hand recording COM objects to code run from the exe
image in-process (ts::PeImage oracles) and to the port alike, logging interface, method, arguments (pointers
normalized to object ids) and results, so one log format compares both.

## 2026-10-05 22:30 — the program: Spider-Man2.exe translated whole, on a Win32 platform layer

Engine init (2a6b420) alone statically reaches 4,659 functions; graphics PreInit, pre-init and WinMain reach more, and
the remaining manager vf0s reach into the renderer (2c6b3e0, 2cdb260, 2c54190 ...). Porting that by hand function by
function is not finishable, so the code above the platform boundary is now translated mechanically with
engine/tools/lift.py (the tool model_defaults and the GTA trees already use) and runs on the module image:
- port/lifted/program.sh: the program from the PE entry point 5067fd4 (CRT startup, static initializers, WinMain
  372ef0, ...), --open-sites (indirect calls dispatch over the translation), --lift-taken (every function whose address
  code takes), --import-host (every import is the platform's liftImport), gs = the thread's TEB, .rdata/vtables/data are
  the module image (G(rva) = base + rva), calls to addresses outside the module go to the platform (liftForeign:
  D3D12/DXGI COM objects with Microsoft x64 vtables from claude-d3d's tse_d3d12). re/split_lift.py splits the
  translation into 32 units; CMake generates it at build time from the installed exe (nothing generated is committed).
  7,721 functions from the entry point alone, ~100 MB of C++, compiled in ~30 s on adipc (msm2lifted).
- lift.py additions (all instruction-exact, host instructions where the ISA defines the result): tzcnt/lzcnt, F16C
  (host vcvtps2ph/vcvtph2ps), crc32 (host), dpps (host), xgetbv (host), pmovzx/sx, saturating add/sub, pcmpgtq, AVX
  compare predicates, vmaskmovps, shifts by register, bt*/btr with memory and register offset (bit-string addressing),
  rep movs, ymm operations as two 128-bit halves (lanewise set), vptest/vmovmskps/vpmovmskb/vbroadcastf128/vinsertf128
  on ymm, VEX.128 writes clear the upper half, vzeroupper clears all upper halves, the 'eb ff' jump into its own byte,
  calls through constant code pointers in .rdata (CFG dispatch = liftDispatch, check = no-op), ordinal imports, qsort
  comparators through liftDispatch, --roots-file.
- engine/src/msm2: the platform (Msm2Win32): module image, PEB/TEB/TLS (template c349cf0/90639f0, TLS callback 5067b14
  run as the loader does), imports by name (195 reachable statically), kernel objects with Windows wait semantics,
  thread start, GetProcAddress thunks, Microsoft x64 trampoline for foreign calls (msabi_call.S). tse_msm2_program runs it.
  First run: reaches the CRT's static initializers; a static initializer referenced only from the initializer table
  (5067ce4) is not in the translation yet -> every function referenced by a code pointer in the image's data (143,591
  function starts) is being added as roots.
Open (for the coordinator): how the hand ports and the translation divide the work. One implementation per function
either way: where the program reaches a ported function, either the translation calls the port (lift.py --call, with
the port's host objects owned by the platform), or the Game drops its own call of the port and the translation runs.

## 2026-10-06 00:10 — the whole exe translates; the program runs its CRT startup and static initializers

- Roots are now every function a code pointer in the image's data names (re/data_roots.py: 526,428 relocated code
  pointers — .pdata function starts and leaf functions outside every .pdata range) plus the entry point and the TLS
  callback: 646,592 functions, i.e. the whole exe. lift.py --jobs N translates in waves on N processes with output
  identical to one process (and need() is O(1) now): 45 s on adipc; 3.3 GB of C++ in 256 units + the dispatch table
  (a sorted table with binary search: a switch over 646k cases does not compile); 67 CPU-minutes, 5.8 min wall; the
  executable is 333 MB. msm2lifted, tse_msm2_win32 and tse_msm2_program are EXCLUDE_FROM_ALL (built only on request).
- Instructions added for the rest of the exe: FMA family (packed/scalar, ymm halves; host fused instruction), AVX2
  gathers (VSIB), vpermilps by register, vpermpd, vperm2f128, broadcasts (b/w/d/q/ss), ymm F16C, pmovsx/zx to ymm,
  pmullw/pmullq, phaddd, divpd, SSE cmppd, blendvpd. All 646,592 functions translate.
- tse_msm2_program now runs: TLS callback, WinMainCRTStartup, the CRT's argv/onexit/initterm, every static
  initializer of the exe, and stops at the first import of a third-party DLL the exe links statically:
  cohtml.WindowsDesktop.dll (`??0IAsyncResourceHandler@cohtml@@IEAA@XZ`, from a static initializer).

Whole-program oracle (tse_msm2_program_oracle): the same platform runs the exe's own machine code (the image at its
preferred base, executable, every IAT slot bound to a platform thunk: Microsoft x64 entry in native_entry.S that
saves everything on the platform's own stack, so a handler's emulated stack effects land where the translation's do)
and, in another process, the translation, both deterministic (fixed clocks and ids; every byte the platform hands the
module — heap, TEB/TLS/PEB, stacks, CRT objects — from a fixed address range; the module's 12 rdtsc instructions
trapped and answered as liftRdtsc; callbacks into module code start from the same register file and return through
one fixed trampoline; after each platform call the volatile registers are what the handler left in the register
file). Result at the first cohtml import (CRT startup + every static initializer, 3,542 platform calls): identical call
logs, identical .data/.bss (44 MB) and identical platform memory including the module stack (1.1 MB). Lift-inline CRT
functions (memcpy/memmove/memset with Wine's stack effects, string functions, Wine's float math, qsort) have native
handlers that do what the translation does and are not logged as platform calls.

Decisions needed (coordinator):
1. The approach: the program is Spider-Man2.exe translated whole, on a Win32 platform layer (engine/src/msm2), with
   D3D12/DXGI from tse_d3d12 behind GetProcAddress. Hand ports vs translation: one implementation per function either
   way (see 22:30).
2. Third-party DLLs the exe links or loads: Coherent Gameface (cohtml.WindowsDesktop, RenoirCore, cohtml_icuuc, v8,
   v8_libbase, v8_libplatform, v8_zlib), crs-client (Sony crash reporter), amd_ags_x64, GFSDK_SSAO_D3D11, bink2w64,
   liblipsync, NRD/NRI, dstorage(+core), FidelityFX/XeSS/DLSS/Streamline. Proposal: translate the game's middleware the
   same way (module loader: map + relocate + translate each DLL, imports resolved across modules), treat DirectStorage
   (decided), the upscalers/frame generation (decided: unsupported → LoadLibrary fails on this host) and Steam as
   platform. steam_api64.dll in this install is RUNE's Steam emulator (msm2-platform.ini says so); proposal: Steam is
   platform, answered from msm2-platform.ini as the hand ports already do, not the emulator's code translated.
3. v8 compiles JavaScript to machine code at run time (cohtml passes no --jitless); a static translation cannot run
   generated code. Options: run v8 with --jitless (interpreter only; same JavaScript semantics, different v8 code
   path), or a run-time translator for v8's generated code. The UI (title screen, menus, HUD) runs on it.

## 2026-10-06 — coordinator decisions on the program (delegated by the user)

1. Whole-program translation accepted as the mechanism for MSM2 functions; one implementation per function (an
   oracle-verified hand port either stays and the translation calls it, or is deleted for the translation; recorded
   per function below). The program oracle stays the exactness proof. Scope: not the full MSM2 game. The Game drives
   startup and runs the engine-init subsystems the Actor/graph/traversal/character-rendering path needs, in the
   shipped order; out-of-scope subsystems (title screen, menus, HUD, movies, crash reporting) are not initialized,
   each skip documented here with evidence that the required path reads no state it would have written.
2. Not translated: Coherent UI (cohtml, RenoirCore, v8*), Bink, the Sony crash reporter, AMD AGS. Deferred: HBAO+,
   NRD/NRI (renderer rule when character rendering needs them), lipsync (voice).
3. Steam: platform service from msm2-platform.ini; the emulator is not translated.
4. v8: moot.
Next milestone: the real Peter Actor loaded through MSM2's path in the Game (Wwise lookup -> BODY + references ->
model/GPU via claude-d3d's provider).

Implementation choices (this entry is the per-function record; extended as functions are reached):
- Kept hand ports (the translation calls them where it reaches them; the Game calls them directly): settings
  bootstrap, InitAllocator heaps/scratch, job system (claude-jobs' Msm2Jobs), FileSystem + IO system (DirectStorage
  platform service), asset frame / Localization / Actor manager pieces already oracle-verified.
- New work runs as the translation: graphics PreInit/Init, engine-init subsystems, manager vf0s not yet ported.

## 2026-10-06 — the Game's MSM2 startup is the translated program, parked at the run loop

Approach (per-function record for decision 1): MSM2's startup in the Game is Spider-Man2.exe's own code, translated,
from the PE entry point: CRT startup and every static initializer, WinMain 372ef0 (3175880 in full, Steam, the
runner 322dfa0) and the runner's application phases (vf0 373c80 -> pre-init 2a6bcd0, vf24 3743e0 -> graphics
PreInit, vf1 373cb0 -> engine init 2a6b420). The runner then calls the application's run loop (vf17 373cf0); that
function is a hook where the program parks: tse::Msm2Program (engine/src/game/msm2_program.cpp) runs the program on
its own host stack (ucontext, same OS thread: the process's first thread), the hook swaps back to the Game, and
start() returns. The Game owns the frame loop and calls module functions (Msm2Program::call) on the module stack below
the parked frames; finish() returns from the run loop and lets the runner, WinMain and the CRT end the program.
This replaces the Game's hand-sequenced startup (platformInit's copy of 3175880, the hand-port order of pre-init):
`--actor-load 1` now constructs the program and starts it; the default mode keeps its hand-port initialization (it
creates no MSM2 state the frame loop uses). Hand ports the actor-load Game no longer calls: settings bootstrap
(Msm2Settings), InitAllocator heaps/Scratch, component registry, Msm2Threads, claude-jobs' Msm2Jobs, Msm2FileSystem,
SelectLanguages, BCryptors, asset startup/frame/Localization (Msm2ActorResources). They stay for the default mode and
their oracles until the actor-load Game replaces the default mode; then each is deleted for the translation (no
hook can keep them: their state and threads are the module's own once the translated startup made them). Kept as
the platform: Msm2IoSystem behind Nixxes' DirectStorage layer (below), D3D12/DXGI (tse_d3d12 behind GetProcAddress),
Steam (msm2-platform.ini), Win32.

Hooks (Msm2Win32::setHook; lift.py --hook-bits): every translated function starts by testing its bit in
liftHookBits (set at run time), so a hook needs no new translation; native runs patch the function's entry. Hooks now:
- Nixxes' DirectStorage layer: its API stubs 3226570..3226720 (each a jmp to its body; the bodies have no other
  callers) answered by Msm2IoSystem (engine/src/msm2/win32_storage.cpp): system, queues (3226580 reads the
  {capacity, staging, name} record), files (UTF-8 Windows paths through the platform's drive mapping), memory reads
  (32265a0), signals (32265d0: the event is the program's Win32 event, reset now, set when the signal completes),
  submit; 32266e0 stores callback/context/enable at c1dd698/c1dd6a0/c1dd6a8 as 32264a0 does. The stubs not reached
  yet (object reads 32265b0/32265c0, loose read 3226650, NxStorage setup's 3226590/3226610/3226720, 3226660,
  release 3226670) stop with their name.
- The run loop 373cf0 (above).
- Out of scope, skipped: NxExceptions vf1 31ab770 (crash handling install, called by graphics PreInit 317c7e9).
  Evidence (static): it starts the Sony crash reporter (31ab7e0 -> crs-client crs_start_handler; 31ab7e0 writes no
  module data, reads only NxApp getters vf21 3179420 / vf24 3179510 / vf83 3179490 / vf92 3179a10, which return
  fields, and logs through c1c4938 vf6), registers the process's fault handlers (AddVectoredExceptionHandler
  31adac0, SetUnhandledExceptionFilter 31adaa0, _set_invalid_parameter_handler 31ac020, _set_purecall_handler
  31ac490, set_terminate 31ada90: they run only when the process faults) and sets its installed byte +38, which none
  of the other NxExceptions methods (vtable 838fbe0: 31aa530, 31ac030, 31ab4a0, 31ac080, 31ad7c0, 31ac500) reads.

Platform answers added on the way (tse_msm2_program, now Msm2Program start/finish under gamescope headless):
setjmp (__intrinsic_setjmp writes MSVC's _JUMP_BUFFER as Wine does; used by the settings parser 3153f00, whose
longjmp only follows a "[SETTINGS ERROR]" and stops), named events/semaphores/mutexes (a second create opens the
first, ERROR_ALREADY_EXISTS), WinHttpOpen/WinHttpCloseHandle (a session handle; no request is made), registry subkey
paths parsed as the Wine server does ("X\\" names X), SetFilePointerEx's argument order (fixed), version.dll
(GetFileVersionInfoSizeW/GetFileVersionInfoW/VerQueryValueW over the file's VS_VERSIONINFO as Wine's version.dll:
graphics PreInit reads the exe's version), SHCreateDirectoryExW, and the user folders a Wine prefix has
(Documents, AppData\Roaming, ...: without Documents the Nixxes log directory falls back to the install directory).
Lifter: image-relative switches whose index was bounded by an earlier switch on the same register (0x3150612,
0x3150739), with loads between the table load and the add, whose base register is the load's own base (0x14b5603),
or whose bound is behind a copy of the index (movsxd rax, r10d). Open `jmp reg` sites in the whole exe: 2,911 before
the generic table, 242 after (tail calls through registers, plus byte-computed indexes without a bound such as
0x45f5476, which stay liftDispatch: a target without a case is fatal at run time).

## 2026-10-06 (later) — Wine's C/C++ runtime translated with the exe; the platform reaches graphics PreInit

The CRT the program calls is now GE-Proton's own: Wine's builtin ucrtbase.dll, vcruntime140.dll and msvcp140.dll
(files/lib/wine/x86_64-windows), translated whole like the exe (port/lifted/module.sh, re/lift_pe.py; namespaces by
entry point: f185c0, f1570, feb00), mapped into the process with their relocations (engine/src/msm2/win32_dll.cpp),
each with its DllMain (process attach before the exe's entry, thread attach/detach around each thread unless
DisableThreadLibraryCalls). Imports between them and the exe's are bound to their exports (data exports by address
in the import tables; calls run the export's translation on the caller's register file); the api-ms-win-crt-* sets
are ucrtbase's, as Wine's apiset maps them. This replaced the platform's own CRT handlers (printf, stdio, strings,
conversions, heap, argv/environment, _initterm, setjmp: win32_printf/stdio/crt/crt_inline.cpp deleted). Why: the
program's behaviour depends on Wine's CRT in many places (iostreams and locale facets in msvcp140 under graphics
PreInit's settings code, ucrt locale/mbcs state, printf's float formatting); running Wine's code is exact by
construction where a reimplementation is not. The exe's inline memcpy/memset/strings/math (lift.py's CRT table) stay
inline: they are ports of these same Wine functions.
Lifter, for GCC-built code: single movs/stos; idiv 8/16; addsubpd/ps; fnstcw (0x27f); noreturn imports (abort,
exit...: GCC emits no int3 after them); GCC switches with table-relative entries (relative_table); exports without
unwind entries (import thunks such as ucrtbase _setjmp) as roots; Wine's __asm_dummy_* data blocks in .text excluded.
Bug fixed that affected the exe's translation too: shl/shr/sar left CF/OF unchanged (now the last bit out / Intel's
OF); Wine's memmove branches on CF after 'shr r, 1'.
Platform, Wine's semantics: critical sections keep Wine's RTL_CRITICAL_SECTION/DEBUG memory (DebugInfo allocated,
LockCount/RecursionCount/OwningThread maintained by Enter/Leave/TryEnter and SleepConditionVariableCS; static ones
{&debug,-1,0,0} usable without initialization; msvcp140 writes DebugInfo->Spare[0]); PEB ProcessHeap/OSPlatformId/
NumberOfProcessors (Wine's headers read GetProcessHeap inline); Wine debug channels from ntdll (__wine_dbg_*:
fixme/err on, as the user's PROTON_LOG launch has them); code pages, MultiByteToWideChar/WideCharToMultiByte,
GetCPInfo, IsValidCodePage, GetStringTypeW and LCMapStringW case mapping are Wine's kernelbase/ntdll code
(port/wine/nls, LGPL, extracted verbatim with a type shim) over GE-Proton's NLS files (ANSI 1252, OEM 850 for
en-GB); GlobalMemoryStatusEx as Wine computes it; version.dll over the file's VS_VERSIONINFO; the module path is
X:\Games\MSM2\Spider-Man2.exe as under the user's prefix (x: -> $HOME); monitors/GetDeviceCaps/EnumDisplayDevicesW
(HMONITOR = SDL display id, as DXVK's), the Graphics/Input registry keys seeded into msm2-platform.ini.
Skipped (out of scope, evidence in code comments of msm2_program.cpp): the five cohtml static initializers
348950/3489c0/3489f0/348a20/348a50 (Coherent UI objects in c2a63a0..c2a6640, read only by COGUI init 4368080 and their
atexit destructors) and NxExceptions install 31ab770 (above).
Reference: the shipped game's own Nixxes log (prefix Documents\Marvel's Spider-Man 2\Marvel's Spider-Man 2.log) and
ours (program drive, same path) match line for line so far except: Avail RAM (now Wine's formula), NVAPI ("Done
loading NVAPI" there: Proton's dxvk-nvapi nvapi64.dll; here nvapi64.dll does not load) — open: NVAPI as a platform
service (dxvk-nvapi's answers) or its translation, a renderer-side decision; display mode list (gamescope's 18 modes
there; ours come from DXVK's SDL backend) — for claude-d3d.

## 2026-10-06 (evening) — engine init past display settings, upscalers and the launcher; next: the window

The program now runs engine init 2a6b420 through graphics vf4 3179c2d to the main window's creation (31b6da0).
Platform answers added, each as Wine (ValveSoftware/wine proton_10.0 sources) does it:
- EnumDisplaySettingsW(ENUM_CURRENT_SETTINGS): "Wine Display Driver", spec/driver 0x401, dmSize 188, fields
  0x7c00a0, the display's position, 32 bpp, SDL's current mode (1920x1080 60 under gamescope). Indexed modes stop.
- FormatMessageA (kernelbase get_message + ntdll RtlFindMessage/find_entry + RtlFormatMessageEx): message tables of
  the program's image or of GE-Proton's kernelbase.dll file, with Wine's language list (for 0x400: 0x400, 0, thread
  0x809, user 0x809, user neutral 0x9, system 0x809, 0x9, 0x409; kernelbase has 0x9). Our log now reads
  "[NxFfx] FFX api module error message = Module not found." where the upscaler DLLs are absent by decision 3.
  The shipped run had DLSS/XeSS/FFX loaded; ours logs "DLSS dll missing" and Validate Settings switches DLSS,
  Reflex and the upscale method off (decision 3 consequences, as expected).
- IntersectRect, MulDiv (kernelbase main.c), timeBeginPeriod/timeEndPeriod (winmm time.c), EventRegister/
  EventUnregister/EventSetInformation/EventWriteTransfer (ntdll misc.c stubs: handle 0xdeadbeef, ERROR_SUCCESS).
- SystemParametersInfoW for the actions reached (win32u sysparams.c): GET/SETSTICKYKEYS (Wine: flags 0 / not
  implemented, ERROR_INVALID_SPI_VALUE), GET/SETMOUSETRAILS (uint entry "Control Panel\Mouse\MouseTrails"),
  GET/SETMOUSESONAR (UserPreferencesMask byte 1 bit 0x40). Entries load from HKCU\Software\Wine\Temporary System
  Parameters (volatile) then HKCU, cache, and a set without SPIF_UPDATEINIFILE writes the volatile key.
  The HKCU values come from engine/config/msm2-user.reg, generated by tools/msm2/user_reg.py from the prefix's
  user.reg (Wine's sysparams keys only); the registry tree loads it next to msm2-machine.reg.
- RegisterWindowMessageW: a global atom table from 0xC000 (Wine server add_atom: lowest free slot, names
  case-insensitive). The shipped game shares Wine's session-wide table with explorer.exe and others, so its values
  there are session-dependent; here the program is the only user. NVIDIA_Reflex_PC_Latency_Ping is the first.
- RaiseException for MS_VC_EXCEPTION 0x406D1388 (thread naming, 317f330): Wine names the thread (here the host
  thread, 15 bytes) and dispatches to the caller's __except. The handler checks that frame statically: the
  function's unwind info has __C_specific_handler (506fc3b) with a scope covering the call, filter constant 1 and
  target 317f365 = the call's return past "jmp +0", so the unwind is the call's return. Any other exception stops
  (no general SEH dispatch yet).
- A stop on a program thread now ends the process with its message (_Exit 3) instead of std::terminate.
Skipped (UI, decision 1): the Nixxes launcher. Graphics init calls Launcher vf3 31c4fc0 (vtable 8391f60) when the
user's ShowLauncher=1 (prefix registry, as in msm2-platform.ini); it opens a GDI window and runs a message loop until
a button sets the result through vf10 31c4fb0. Buttons (376820): 0 Play -> 2, 1 -> 31c47c0, 2 -> 31c4840, 3 Quit ->
3; the checkbox 31c50d0 toggles the caller's byte. 317a0e5 continues only on 2 and applies settings only if that byte
changed. The hook answers 2 with the byte and settings untouched, which is the window's result when Play is pressed
at once (its fonts and window, 31c3fe0, are destroyed by 31c3db0 before it returns). A launcher without its game
interface (+18) stops.
Next stop: the main window. 31b6da0 calls LoadCursorW, GetSystemMetrics, GetStockObject, RegisterClassExW
(style 0xb, wndproc 31b8610, BLACK_BRUSH), AdjustWindowRect, CreateWindowExW, GetSystemMenu, InsertMenuItemW x2,
DrawMenuBar, ShowWindow, SetWindowPos; the wndproc forwards each message to a listener and switches on most of
them (input, focus, size). This needs Wine's win32u window/message semantics for the paths the program takes
(NtUserCreateWindowEx: WM_GETMINMAXINFO, WM_NCCREATE, WM_NCCALCSIZE, WM_CREATE; ShowWindow/SetWindowPos/activation
messages; DefWindowProcW), on SDL windows (HWND = SDL_Window*, DXVK native's convention for the swapchain).
Tests: the subsystem set (ctest -R msm2|program|win32|platform|settings|d3d12|lifted|jobs|io_system|localization|
actor) passes except msm2_lighting_test (shader translation, 12 words differ by up to 8.7e-08 in the Skin case;
not touched here). The full suite's recording replays time out at 900 s under -j24 (1.2 TB of recordings).

## 2026-10-06 (night) — the main window and the input devices; stop at Windows.Gaming.Input / HID

The program now creates, styles, places and shows its main window (on its window thread 31b6da0), registers raw
input, and reaches the input thread's HID enumeration. Our Nixxes log matches the shipped one through
"[Input] Keyboard language: English (United Kingdom) (id: 2057)", "Mouse "Wine HID device" id 1 buttons 5 ...",
"Keyboard "Wine HID device" type 0 subType 0 mode 1 function 12 indicators 3 total 101".
New platform pieces, each from Wine's sources (proton_10.0) under gamescope, as the shipped game ran:
- engine/src/msm2/win32_resources.{h,cpp}: ntdll's resource lookup (find_entry by id and by name, Wine's language
  list) over the program's image and GE-Proton's builtin DLL files (kernelbase message table, user32 cursors and
  the SYSMENU template). FormatMessageA now uses it.
- engine/src/msm2/win32_window.cpp: user32/win32u windows. LoadCursorW/LoadIconW/LoadImageW (CURSORICON_Load:
  group resource, CURSORICON_FindBestIcon/Cursor, LR_SHARED cache); GetStockObject; RegisterClassExW (class atom
  from the global atom table); AdjustWindowRect(Ex) and WM_NCCALCSIZE with Proton's steamcompmgr hack (client =
  window unless a popup tool window); CreateWindowExW (NtUserCreateWindowEx: fix_cs_coordinates, fix_exstyle,
  style fixups, WIN_NEED_SIZE, NtUserSetSystemMenu, WM_NCCREATE, the thread's default IME window, WM_NCCALCSIZE,
  z-order link at HWND_TOP, WM_CREATE, WM_SIZE/WM_MOVE); set_window_pos (WM_WINDOWPOSCHANGING, calc_winpos,
  fixup_swp_flags, calc_ncsize, z-order, WS_VISIBLE, activation, erase_now with WM_NCPAINT/WM_ERASEBKGND,
  WM_WINDOWPOSCHANGED); show_window; SetWindowPlacement (make_rect_onscreen against the work area); activation
  (set_foreground_window, set_active_window with WM_QUERYNEWPALETTE, WM_ACTIVATEAPP to the thread's top-levels,
  WM_NCACTIVATE, WM_ACTIVATE; NtUserSetFocus / set_focus_window with imm32's IME_INTERNAL_ACTIVATE sending
  WM_IME_SETCONTEXT(TRUE, ISC_SHOWUIALL) before WM_SETFOCUS); SetWindowLongPtrW/GetWindowLongPtrW (GWL_STYLE with
  WM_STYLECHANGING/WM_STYLECHANGED, GWL_EXSTYLE, USERDATA, ID, HINSTANCE, extra bytes); menus (the system menu =
  a menu holding user32's SYSMENU template popup with its bitmaps and default SC_CLOSE; InsertMenuItemW appends;
  CheckMenuItem's find_menu_item; DrawMenuBar's SetWindowPos(SWP_FRAMECHANGED)); DefWindowProcW for the messages
  above, stopping on any other message Wine's default procedure handles. HWND = SDL_Window* (DXVK native's WSI
  convention, the swapchain's window); SDL windows hidden until SWP_SHOWWINDOW, borderless per the gamescope hack.
  Not modelled, by evidence that the program cannot see them: the IME windows' own procedures (imm32's; their
  only effect on the program is the WM_IME_SETCONTEXT above and DefWindowProcW's forward result 0), imm32's implicit
  STA (its IInitializeSpy makes the program's later CoInitializeEx return as a first call), PostMessage to the
  desktop window (explorer.exe's), cursor clipping. Session-dependent values: global atoms (from 0xC000), user and
  GDI handle numbers, the z-order holding only the program's windows, no previous foreground window.
- engine/src/msm2/win32_input.cpp: GetKeyboardLayout (get_locale_kbd_layout 0x08090809), GetKeyboardLayoutNameW
  (the Keyboard Layouts key -> "00000809"), GetRawInputDeviceList / GetRawInputDeviceInfoW (rawinput.c
  enumerate_devices over mouse, keyboard, HID classes; hidclass gives mouse collections handle 1, keyboards 2;
  Wine's fixed RID_DEVICE_INFO), RegisterRawInputDevices (registered_devices order). The platform's input devices
  are the ones Wine's winebus always makes, its virtual mouse 845E:0001 and keyboard 845E:0002; the user's own HID
  devices are not part of the platform (the shipped log's "Joystick" lines for the Logitech/Wooting vendor
  collections therefore do not appear). msm2-machine.reg now also carries the prefix's mouse/keyboard/HID
  DeviceClasses, Enum\HID, Enum\WINEBUS and Keyboard Layouts keys, with the two virtual devices' interfaces linked.
- Others: SystemParametersInfoW reached more actions; RaiseException; timeGetDevCaps; SHGetKnownFolderPath
  (FOLDERID_ProgramData; C:\ProgramData is created as wineboot does); CoTaskMemAlloc/Free on the process heap;
  FindFirstFileW for a missing directory (ERROR_PATH_NOT_FOUND: the PSPC SDK folder is absent in the user's prefix
  too); SetWindowPlacement.
Stop and open decision: the input thread (5018177) calls hid.dll (HidD_GetHidGuid, then SetupDi over HID
interfaces, CreateFileW on the device paths, HidD_GetAttributes / GetPreparsedData / HidP_GetCaps, product
strings), and engine init's Windows.Gaming.Input step (321fe50) loads api-ms-win-core-winrt-l1-1-0.dll (Wine's
apiset -> combase.dll) for RoInitialize / RoGetActivationFactory. Ours logs "Could not initialize
Windows.Gaming.Input" because that apiset name does not load here; the shipped run has no such line. Exact
answers need Wine's combase.dll (+ ole32, rpcrt4), windows.gaming.input.dll (+ dinput8, comctl32) and hid.dll /
hidparse.sys translated as modules like the CRT, with the HID device ioctls (collection information, descriptors,
strings) answered by the platform for the two virtual devices from winebus's report descriptors.

## 2026-10-06 (late) — coordinator decisions applied; engine init to the renderer; blocked on the D3D12 recorder

Decisions of 2026-10-06 (gamepads a platform boundary; minimal Windows surface; hand ports stay) applied:
- Gamepads: xinput1_4.dll's XInputGetState / XInputSetState / XInputEnable are tse::nativeXInputGetState /
  SetState / Enable over a NativeXInputServices (tse/native_xinput.h): the Game passes its Settings::nativeInput
  (tse_play: tse::LivePad, the engine's SDL3 gamepad; actor load without one is fatal), the standalone
  tse_msm2_program a NoGamepads service (every user disconnected). Verification: native_xinput_oracle runs Wine's
  installed xinput1_4.dll with controlled devices and checks the SDL -> XInput values (sticks, Y as Wine's
  complement, triggers through its HID scaler and MulDiv) over all 65,536 raw values; the exe's processing of
  XInput values is input_stick_oracle / input_pad (0x3221970, the shaper, Input_Axis vs the exe and recordings).
  HidD_GetHidGuid / HidD_GetAttributes answer the HID scanner thread (5018100) for the devices the boundary
  exposes (Wine's virtual mouse and keyboard, VID 845E PID 1/2 version 0; device files by symbolic link); it skips
  them as non-Sony pads. Steam Input (SteamInput006): Init true, RunFrame, no connected controllers. The log now
  has "[Input] Using LibScePad" as shipped; Windows.Gaming.Input is still "Could not initialize" (the WinRT
  apiset is not answered yet; next on this path).
- Windows surface: the message queue (GetMessageW/PeekMessageW/PostMessageW/PostThreadMessageW/SendMessageW
  across threads/DispatchMessageW/TranslateMessage for non-key messages, WM_PAINT with BeginPaint/EndPaint and
  DefWindowProc), cursor info/SetCursor/ShowCursor/ClipCursor, SPI keyboard delay/speed. Skipped with evidence:
  the module prefetch thread 31e3dd0 (NxModulePrefetchImpl: PrefetchVirtualMemory over v8, mmdevapi, cohtml,
  renoircore, xinput1_4; its byte count is read only by its shutdown log line), answered as its wait loop.
- Wine pieces added: CompareStringW/Ex, lstrcmpW, lstrcmpiW (port/wine/nls/wine_sort.c: kernelbase's
  compare_string and sort-key code verbatim over sortdefault.nls; the sort for en-GB found as get_language_sort
  does through Nls\Sorting\Ids "en-GB" -> "en" -> "" = {00000001-57ee-1e5c-00b4-d0000bb1e11e}); CharLower/Upper(W,
  BuffW); RegDeleteKeyW / RegDeleteTreeW (setupapi's SetupDiGetClassDevs DIGCF_PRESENT deletes the Enum keys of
  devices without present interfaces, as under Wine); GlobalMemoryStatus; Get/SetThreadPriority (stored, the
  host's scheduling unchanged).
- DirectStorage boundary: 3226590 (storage device of the install) answered with Wine mountmgr's constants (seek
  penalty FALSE -> SSD, bus SCSI -> not NVMe, no product id); 3226610 (runtime start) succeeds; 3226720 (GPU
  decompression support) runs as is on the D3D12 device. Log lines match the shipped ones.
- Bug fixed: SteamUtils010's slot numbers missed the SDK's two private slots (GetCSERIPPort, RunFrame); the game's
  IsSteamRunningOnSteamDeck (slot 34) got SetGameLauncherMode's garbage, made the game think it ran on a Steam
  Deck and forced "Is UMA: Yes" / tiled managed buffers. Now "Is UMA: No", "Managed Buffer Location: Video
  Memory" as shipped. (Slots checked against gbe_fork's isteamutils010.h; the other interfaces have no private
  slots.)
Blocked: the program's D3D12/DXGI calls go through tse::d3d12::Recorder (MsAbiExport is the recording entry
point), which records every Unmap's bytes (the PSO-cache stage spends minutes in rec::PutBytes) and stops on any
method it does not describe (ID3D12CommandQueue::UpdateTileMappings was the first, reached while the Steam Deck
bug made buffers tiled). The program needs claude-d3d's Microsoft-x64 entry points without recording.
- The Game's actor load constructs claude-worldq's ProgramWorldQueries(program->win32(), world) before the
  program starts (its hooks are set before any code runs); released with the program, which outlives the Game.

## 2026-10-05 (evening) — D3D12/DXGI passthrough, end-to-end pad test, WinRT activation, jump tables; stop at HBAO+

Coordinator decisions applied (claude-d3d finished; no free slot):
- D3D12/DXGI passthrough (engine/include/tse/d3d12_msabi.h, engine/src/d3d12/passthrough.cpp, generated
  passthrough_gen.cpp; details in docs/log/claude-d3d.md): Microsoft x64 entry points and per-family vtables over
  vkd3d-proton/DXVK, nothing recorded, all 446 methods of the 51 families forwarded (passthrough_report.txt lists
  none unforwarded; gen_recorder.py's array counts now also find a count after the array and "NumX" names, which
  covered IDXGIDevice QueryResourceResidency / OfferResources / ReclaimResources). Handwritten: pipeline state
  streams, state objects, the info-queue callback, fence events and the frame latency waitable object over the
  caller's PlatformEvents (vkd3d-proton's handles are eventfds; the MSM2 platform gives Win32Objects events and
  semaphores), private data holding objects. The program uses it by default; Msm2Win32::Options::recordD3D12
  (tse_msm2_program_oracle sets it) selects the Recorder. d3d12_recorder_test now also runs its session through the
  passthrough plus a waitable swapchain and private data: pass. The program now passes the PSO cache stage, creates
  the swapchain and calls MakeWindowAssociation.
- End-to-end pad test `input_pad_boundary` (tests/input/pad_boundary_test.cpp): every in_xpad call of the 34 test set
  recordings (8,312 pad reads: trigger bytes and stick shorts the shipped game read) is set on an SDL virtual
  gamepad (the SDL value for each XInput value found by sweeping all 65,536 virtual values through LivePad +
  nativeXInputGetState per axis), read by tse::LivePad, returned by nativeXInputGetState, and converted by the exe's
  0x3221970 (Spider-Man2.exe mapped by tests/math/pe.h) with the recorded device settings: XInputGetState values,
  floats and returns equal the recordings, 0 mismatches. Every recorded value is reachable from SDL.
- Windows.Gaming.Input activation at the boundary (engine/src/msm2/win32_winrt.cpp): LoadLibraryW of
  api-ms-win-core-winrt-l1-1-0.dll is Wine's apiset host combase.dll; combase RoInitialize (CoInitializeEx MTA),
  WindowsCreateStringReference, WindowsGetStringRawBuffer, RoGetActivationFactory (the class's DllPath from
  HKLM\Software\Microsoft\WindowsRuntime\ActivatableClassId, now in msm2-machine.reg from the prefix) as in Wine's
  roapi.c / string.c; windows.gaming.input's DllGetActivationFactory and the Gamepad / RawGameController statics
  objects (layout, QueryInterface, references, event handler tokens, empty vector views) as in Wine, with platform
  thunks as methods and guest AddRef/Release calls for registered handlers. The controllers are the boundary's:
  Wine lists the HID game controllers its monitor thread enumerates, and the boundary exposes none (its gamepads are
  XInput users, its HID devices winebus's mouse and keyboard), so the lists are empty and no Added event fires; the
  shipped log likewise has no "raw-controller found" line. Our log no longer has "Could not initialize
  Windows.Gaming.Input" (shipped: no such line). Wine's internal monitor thread is not made. Methods the game does
  not reach (FromGameController, ICustomGameControllerFactory, IIterable::First) have no handler and stop.
- Lifter (engine/tools/lift.py): 31 MSVC switches in Spider-Man2.exe were lifted as liftDispatch (the first,
  0x2c86da9 in render init, stopped the program). Fixed: register jumps are analysed after the rest of the function
  is decoded (the bound's cmp / the base's lea were on paths decoded later); the bound may be 'cmp I, R' with R
  loaded by 'mov R32, imm'; add..jmp may have xor/lea/stores/vector zeroing between; a byte table may share the
  dword table's base register or have it as index; with no bound in the code (a loop counter, a sum of flag bits,
  a byte table's entries) the table's entries are read while they are addresses of the function before the table
  (a value past them is liftBadTarget). All 31 sites are now switches (data/scratch/claude-standalone/jt_check.py);
  the other 179 dispatched register jumps are pointer tail calls (vtable / callback fields, 'pop; jmp R').
Stop and open decision: render init (0x2c8c6b0 -> 0x2a7ad10) calls GFSDK_SSAO_CreateContext_D3D11 (static import of
the install's GFSDK_SSAO_D3D11.win64.dll, HBAO+) with the render device from 0x14c0afad0, even with Ambient
Occlusion: SSAO as in the shipped settings. The DLL imports only KERNEL32; its CreateContext allocates a 0x1258-byte
context, stores it and initialises it with the device (its D3D calls go through the device's vtable, i.e. the
passthrough). HBAO+ is deferred by decision; translating this DLL as a lifted module (port/lifted/module.sh, as for
the CRT DLLs) is the exact answer.

## 2026-10-05 (night) — HBAO+ translated; engine init platform calls; stop before the PSN PC SDK step

- HBAO+ (coordinator: translate as a module): GFSDK_SSAO_D3D11.win64.dll from the install is lifted like the CRT
  modules (libgfsdkssaolifted.so) and loaded by the platform; render init's GFSDK_SSAO_CreateContext_D3D11 returns
  and render init continues. Lifter additions it needed: CFG dispatch pointers through incremental-linking thunks,
  sfence, PCMPISTRI (liftPcmpistri: all 128 control bytes x 200,000 random operand pairs vs the CPU, 0 mismatches).
  The CreateContext oracle against the exe's own call into the DLL has not been run.
- Platform calls after render init, as Wine answers them: HeapCreate/HeapDestroy (per-heap blocks), critical section
  re-initialization (Wine overwrites), ws2_32 gethostname/getaddrinfo/freeaddrinfo, CoCreateGuid (UuidCreate),
  GetTimeZoneInformation / GetDynamicTimeZoneInformation (ntdll's host-rule matching against the Time Zones keys, now
  in msm2-machine.reg from the prefix; names from tzres.dll), LCMapStringEx, AreFileApisANSI. A GetProcAddress'd
  call without a handler now reports its call chain.
- Stop: the next engine-init step reaching the program is the PSN PC SDK initialization (0x43a5fb0: "[PSN]
  scePsPcInitialize", its "not supported on proton or steamdeck" check through the Steam module 0x450d730/0x450d9f0),
  which leads into the protected (anti-tamper/licensing) layer. By decision that layer is not lifted, stepped through
  or run; the runtime-roots loop and the lifter changes made only for it are reverted. The step is online/account
  linking (the shipped run logs "scePsPcInitialize failed" and continues), outside the Actor path; how the Game leaves
  it out is open with the coordinator.

## 2026-10-05 (late night) — HBAO+ CreateContext oracle (open differences)

`tse_msm2_ssao_oracle native|translated <MSM2 dir> <out>` (engine/src/msm2/ssao_oracle.cpp): the deterministic program
platform as tse_msm2_program_oracle makes it (exe image at 0x140000000, not run), every module's process attach, then
`Msm2Win32::runExport("gfsdk_ssao_d3d11.win64.dll", "GFSDK_SSAO_CreateContext_D3D11", ...)` with render init's
arguments (0x2a7ad10: device, &context, no custom heap, version {4, 0, 0x16b9370}). The device answers only slot 37
(the DLL's ID3D11Device::GetFeatureLevel; on the render device's ID3D12Device vtable that slot is
GetDeviceRemovedReason, S_OK for a live device); any other slot stops. Both runs: status 0xe (the DLL's
feature-level failure, returned after the context is allocated and stored), context 0x6e0000533150, 817 platform
calls. Open: the outputs are not yet byte-identical: (1) call 753 `kernel32.dll!FlsGetValue` differs in one recorded
register (0x6f0000008520 native, 0x6f0000008340 translated); (2) 870 bytes of the platform memory dump differ from
offset 0x1f1538. Both look like stack addresses (the 0x6f... range); unconfirmed.

## Hand-off (end of this session)

State: the MSM2 program platform runs Spider-Man2.exe's translation with the D3D12/DXGI passthrough, the gamepad
boundary (end-to-end pad test passing), Windows.Gaming.Input activation, HBAO+ translated, and engine-init platform
calls answered as Wine does. Driving MSM2's top-level engine init (2a6b420) further is stopped by decision: its PSN PC
SDK step (0x43a5fb0) leads into the protected (anti-tamper/licensing) layer, which is not lifted, analysed, stepped
through, run or stood in for.

Plan (coordinator 2026-10-05): the Game calls, in its own order, only the subsystem initialisers the Actor path needs,
using the translated functions for each subsystem's own code; nothing on that path calls the PSN/Steam-player/
protected code. If a needed initialiser itself calls into the protected layer, stop and report. Order (addresses from
"MSM2's actual startup order" above):
- Done in the Game (earlier sessions): pre-init pieces of 2a6bcd0 — settings, InitAllocator 2af3fa0, CPU/job
  topology 2a6ded0, job scheduler 2a6cef0, FileSystem init 2a418d0 (StreamingFileSystem 2a45a70, IO threads),
  application object bd53ce0 vf2, 29e6c40, 295dae0(0x8000) + Localization (2adbf50, 2adce20) and the blocking asset
  frame 295e980(1) until the localization asset loads.
- Next: 295dae0(0x1ff7fff) — the other 24 asset managers' registration (descriptor table 9efd0a0); graphics PreInit
  (vf24 3743e0 -> 31760b0 -> 317c750) and the Init pieces the renderer the Actor needs (device c1c4960, render init
  0x2c8c6b0 incl. HBAO+ 0x2a7ad10 -> status 0xe); WwiseLookup (manager vf0 2d54560 acquiring
  sound/banks/Events.wwiselookup, vf22 2d54650 opening admission baa0ee4 via 2961d80); hero BODY load + Place
  (Actor vf22 / PlaceActorAsset) with its 50 references; Actor creation + graph.
- Do not call 2a6b420 itself, 0x43a5fb0, 0x450d730/0x450d9f0 (Steam module) or anything leading into the protected
  layer.

Worktree (data/worktrees/lead, branch lead): everything committed and queued (tools/merge.sh). Last queues:
`lead bf42f4f2f` (HBAO+ module 3afd0f7d5, platform calls 9aef8563d) and this oracle commit. Run the program with
`T=<secs> /tmp/qg.sh <lines>` (gamescope headless; log under ~/Games/prefixes/msm2-program); the SSAO oracle as above.

## 2026-10-05 (claude-standalone, next session) — engine-init subsystems from the Game; hero BODY loaded; stop at the users system

Approach (coordinator plan of the hand-off): the program now parks at the engine-init phase (application vf1 373cb0)
instead of the run loop, and never resumes (its teardown includes the online services' shutdown); Msm2Program::finish
is gone. The Game (engine/src/game/msm2_engine_init.cpp) then runs, in the shipped order, the translated initialisers:
- Msm2EngineInit = 35070e0 through 2af6060: 2af6040, the c22aa80 store, 2a6b420's body (graphics vf4 3179b50 / vf6
  317ac50, 2a6b910 ... 295dae0(0x1ff7fff), 2ade4f0, 2e22b20 ... 30c99b0, its settings tests and its two stores
  9f5c1e4 / c14379c; 2a249e0's three stack copies on the caller frame), then 2af6060's tail (2a24db0/2a25000/2a24d90,
  2c82be0, 2d0fce0, app+89c). 2a6b420 itself is never called.
- Left out, each with its evidence in the file: 2db8c50 (online/PSN, 9f97f00), Sound::Initialize 2d2c090 (Wwise; its
  audio thread opens WASAPI: CoCreateInstance(MMDeviceEnumerator) at 4dd1b4d), the Bink movie player 2b69520 (its own
  WASAPI device at 2b696fb), the UI init 2a479b0 (cohtml), the startup movies 2dbc1b0.
- Msm2GameInit = the rest of 35070e0 (30c9e80/30ca080, 30cdb80, the language name c19cda8, app vf e8 374b30, vf f0,
  307a6e0, 2add1e0 x2, 367bd10, 327c9b0, 3278ac0, 2af3960, vf f8, 2be8bc0, vf 10, vf d0/c8) and 373cb0's tail.
Msm2Program::call gained floating-point arguments/results (2c82a80's xmm0, 2dad300's xmm1) and callerFrame() for
arguments that live on the caller's stack. TSE_MSM2_ENGINE_TRACE=1 prints each step.

Hero BODY (engine/src/game/msm2_hero_load.cpp): Msm2LoadHeroBody acquires actors/HRM_BDY_firstHero/Hero_SpiderMan.actor
from the Actor manager 9efbfa0 through 2960f80 and runs the engine frame's asset steps (295ea30(0) as at 2af6884,
295f010 as at 2af6c43) until the record is loaded (state 4) and its references are: each of the 50 references in the
BODY's DAT1 (section 3ab204b9) is found by 28a7760 in the manager that holds it. Run (tse_msm2_program, gamescope
headless): admission baa0ee4 opens from WwiseLookup's own vf0/vf22 (Events.wwiselookup acquired at 295dae0), the BODY
places, and 48 of 50 references load (Config, Conduit, Model, AnimSet, AnimClip, Material, MaterialTemplate,
VisualEffect ...; material templates create their D3D12 PSOs) within 0.6-1.0 s of frames. The 2 SoundBank references
(kind 14, bc8cbac42d0774aa, a2c456742e2980f9) stay requested (state 1): the SoundBank manager loads through the Wwise
engine (its frame step vf3 2d2e910 -> 2d421b0), which is left out with Sound::Initialize. So audio is on the Actor's
reference set after all: decision needed (below).

Platform answers added on the way, as Wine/Proton does: iphlpapi GetIpForwardTable / GetAdaptersAddresses (nsiproxy's
interface/route/unicast tables over the host, msvcrt's qsort, dnsapi's search list), ws2_32 inet_ntop, alertable
WaitForMultipleObjectsEx (no APC can be queued here), RaiseException's thread-naming filter funclets returning a
constant (2d2c090's Wwise thread: EXCEPTION_CONTINUE_EXECUTION), GetForegroundWindow, GetUserNameA/W ("steamuser",
Proton's advapi32), FileTimeToSystemTime (RtlTimeToTimeFields; checked against gmtime over 1601..2100). Reached only
by Sound::Initialize (iphlpapi/inet_ntop/waits/filter/foreground) and game init (user name, file time). DirectStorage:
3228070's kind byte 1 (the old "GDeflate" stop) only makes Nixxes' worker 32284d0 stage every DSAR block (322c890's r8b
skips the whole-block direct decode 322af20); a raw file reads the same way (322c6f0), so kind 1 reads the same bytes.

Actor creation (Msm2CreateHeroActor, as MSM2's spawners do it, e.g. 3827e9): 28a7060 BuildCreation, the identity
52f7e20 through 28a8c00, EntityManager 2ce5240 (c0bd340), 28a8970, 28a53d0 create, 28a4120 activate. Without game init
it faults in the hero's component creation (28a53d0 -> 28a55d0 -> 106e820 -> 106e990 -> 1072da0 -> bbc8a0 -> 3454ed0:
a17f310+318 is null; a17f310 is set up by game init 374b30).

STOP (scope rule): game init 374b30 -> 35073b0 -> 2d74d50 -> 3466810 reads the users system 9f97f00 through 2db8460
(primary user, vf 0x50/0x48/0x30). Its initialiser 2db8c50 -> 2dba720 starts with Steam 372770/372330, then the PSN
PC SDK 43a4f00 / 43a5fb0, then builds the users. Per the user's rule (a needed initialiser that itself calls into
the PSN/protected layer: stop and report) the Game does not run it; a hook on 2db8460 stops the program at the first
read with that message. Not analysed past those calls.

Blocker list now:
| # | Target | State | Needs |
|---|---|---|---|
| 1 | Actor creation | BODY + 48/50 refs loaded; create faults without game init | game init 374b30 -> users system 9f97f00 (2dba720 calls PSN 43a5fb0) — decision |
| 2 | BODY's 2 SoundBanks | requested, never loaded | Sound::Initialize (Wwise) -> WASAPI output (Wine mmdevapi + winepulse over the host's PipeWire) — decision |
| 3 | worldq | ProgramWorldQueries constructed before start; no hero code runs yet, so no query has reached it | an Actor |

Order note: while game init is stopped, the Game loads the BODY between engine init and game init (Msm2EngineInit ->
Msm2LoadHeroBody -> Msm2GameInit -> Msm2CreateHeroActor); asset loading does not depend on game init here.

## 2026-10-05 (claude-standalone, evening) — users system built by the Game; game init runs; hero Actor created

Lead decisions of 2026-10-05 applied (1: the Game builds the users system's post-init state; 2dba720 is never called).
- Native snapshot (oracle): the shipped game under Proton with a hook spec on game init 374b30's entry dumping the users
  system 9f97f00 (0x1490 bytes) and every qword's pointee (dev recordings standalone-users-init1,
  standalone-engine-init1). Layout seen: vtable 82b7e98; event queue +8..+10f (8 x 0x20, head +108, count +10c); event
  handlers +110 (0x18 each: fn, ctx, slot byte; slot mask +290, count +294); user lists +420/+440, +448/+468,
  +470/+480; four users of 0x400 at +488 (vtable 82b7e48; +8 the input object, vtable 82b7c18; +310 name "Player.1.0";
  +394 state 0xc9; +3a4 index), +1488 session slot. At 374b30 user 0 is in lists +420 and +470 (count 1 each), the
  handler 2dbb1f0 is in slot 2, and every user's input stack holds one context (bd13070, +24c = 6).
- Which fields matter, from the game-init side only: a page-protection read tracer (scratch, not committed: the pages of
  9f97f00 PROT_NONE, each fault logged with the lifted function and single-stepped) over Msm2GameInit and
  Msm2CreateHeroActor. Reads: +0 (vtable), +290/+294 (game init's handler registrations, 2db8e80), +470/+480 (vf50
  2db89d0 from 2db8460, the primary user), user 0's button table +498.. (29dba40), its input object +6d4..+768
  (29dd3a0, 29dfcf0, 29e05b0, 29dfbb0, 29e0110, 3093350, 3096cd0), +82c (user index; df2d10, 3454cf0). The name, state
  +394.., queue and session slot are not read on this path.
- The Game (UsersSystem in msm2_engine_init.cpp, at 2a6b794's place): 2db8ba0 (2dba720's first step: 2db9020 reset +
  29dd190 input mapping per user; its call graph reaches no Steam/PSN entry), the handler 2dbb1f0 through 2db8e80 (slot
  2), user 0 in lists +420/+470. Every user's input context comes from the UI init (COGUI 436c1e0 -> 2a48b00 -> 29dbe90
  per user, MSM2's own code), so the Game runs 2a48b00 where the UI init runs (after 2add590, when c143620).
- Game init's systems loop (2d74d50) reaches the PSN universal data system's init 2bbd110 (Steam 372770/372330 for the
  distribution platform, then the PSN PC SDK's NpUniversalDataSystem 43b43a0). Hooked: only its users-event handler
  registration 2bb21a0 runs (it takes game init's slot order); +260 stays 0 as on its failure path, so no later PSN call
  goes through it. The shipped game logs no UDS failure (its init succeeds there).
- Never-run guards (Msm2Program): 2a6b420, 2dba720, 372330, 43a4f00, 43a5fb0, 450d730, 450d9f0 stop the program when
  reached. 372770 is NOT guarded: the language query 3074b00 reaches it in pre-init (call chain 3074b14 < 3507b31 <
  2a6bf8b < 30f7fd6 < ... < 322dfca), answered by the platform's Steam boundary (win32_steam.cpp) as before. Open with
  the lead.
- Test: tse_msm2_engine_init_oracle + tools/msm2/engine_init_oracle.py (spec / capture / compare). The users system at
  374b30's entry, native vs the Game: 22/22 read fields match (pointers compared as image rvas or as "both pointers";
  user-list entries as users+488; pointees of the input object compared qword by qword). The same run records each
  engine-init step's object (0x400 bytes at rcx after the call, native: the step's top-level call from 35070e0 /
  2af6060 / 2a6b420 / 2dba720 / 436c1e0); the per-step report is the start of decision 3 (not yet triaged; the hook
  DLL attaches during graphics init, so 2af6040, 3175ee0, 3179b50, 317ac50 have no native record).
- Run (tse_msm2_program, gamescope headless): engine init -> BODY (48/50 refs) -> game init (374b30 .. 373cb0's tail)
  -> MSM2 hero Actor 001060f2, flags 0004220b, 33 components. Next: Actor ticking each frame.

## 2026-10-05 (late) — first engine frames; Steam boundary restricted (coordinator ruling); stop at Steam startup

Engine frames (experiment, not committed: tse_msm2_program calling the runner's frame 2af6620(app) + 3073a80 after
game init). Platform answers the frame reached, as Wine 11 (Proton, data/wine-src) gives them:
GetPhysicallyInstalledSystemMemory (kernelbase: ullTotalPhys / 1024), GetClientRect (win32u get_client_rect,
COORDS_CLIENT), GetPhysicalCursorPos (= GetCursorPos), PhysicalToLogicalPoint (TRUE, unchanged), ScreenToClient
(win32u screen_to_client), GetExitCodeProcess (the frame's 2af7800 polls an unset helper-process handle bd54308:
ERROR_INVALID_HANDLE as Wine).
- Bug fixed (found comparing the world object b6c2a08 natively vs ours): critical sections followed an older Wine. This
  Wine's RtlInitializeCriticalSectionEx makes debug info only with RTL_CRITICAL_SECTION_FLAG_FORCE_DEBUG_INFO, and
  InitializeCriticalSection(AndSpinCount) pass 0 on Windows 10, so DebugInfo is the marker -1 (ours stored a host
  pointer); RtlDeleteCriticalSection sets a marker/NULL DebugInfo to NULL. The world's section at +0xd0 now matches.
- Frame 0 then faults in the systems update (2af6190 -> 2d74db0 -> 155a550 -> 1538e60): the world component of system
  b6a91d0 (descriptor b6a9170: kind 1, index 0, id 0x21a6159f) is not in the world's table [b6c2a08+0x30]; natively
  2cde3b0 finds it on frame 1 (hook recording dev/standalone-sys1). Ours differs from native before frame 1 in the
  world's id counters (+8: 0x95/0x96 vs 7/8) and +0xc0, likely because the Game loads the BODY before game init; the
  runner's post-init (322e9f0: input context c1de6e0 and bindings per user) is also not run yet. Open.
Coordinator ruling (372770): the Steam boundary may answer the language query; it answers nothing about ownership,
entitlement, subscription, app restart or DRM. win32_steam.cpp now stops on SteamAPI_RestartAppIfNecessary,
ISteamApps BIsSubscribed, BIsLowViolence, BIsCybercafe, BIsVACBanned, BIsSubscribedApp, BIsDlcInstalled,
BIsSubscribedFromFreeWeekend, GetDLCCount, BGetDLCDataByIndex, BIsSubscribedFromFamilySharing (the DLC list from the
settings is gone). Still answered, each reached at startup by the program: SteamAPI_Init / IsSteamRunning /
GetHSteamUser / GetHSteamPipe / ContextInit / Find-CreateInterface / Register-UnregisterCallback / RunCallbacks /
Shutdown (the interfaces through which the rest is reached; no events dispatched); ISteamApps GetCurrentGameLanguage,
GetAvailableGameLanguages, GetCurrentBetaName (language and the data branch: which strings and assets load);
ISteamUtils GetAppID, GetConnectedUniverse, GetSteamUILanguage, overlay/VR/Big Picture/China/Steam Deck queries
(render and input paths: the Steam Deck answer decided UMA/managed buffers), SetOverlayNotificationPosition,
SetWarningMessageHook, SetGameLauncherMode; ISteamUser GetHSteamUser, BLoggedOn, GetSteamID (the save folder is
the Steam id's: "...\Marvel's Spider-Man 2\<id>\prefs-autosave.save"); ISteamFriends GetPersonaName/State,
GetFriendCount; ISteamInput Init/RunFrame/GetConnectedControllers (no Steam controllers; pads are XInput);
ISteamUserStats RequestCurrentStats; ISteamRemotePlay GetSessionCount.
STOP: the program now stops at startup: SteamAPI_RestartAppIfNecessary is called from 32002d6 (call chain 32002d6 <
31fc16b < 31fb7b0 < 31fbb2a < 30f74af < 320de8a < 31b04fd < 32019ca < 3731f2 (WinMain)), before engine init. How the
program leaves that Steam startup out is a decision for the coordinator; not analysed further.

## 2026-10-05 (late) — coordinator decisions: WinMain without its Steam startup; UDS hook accepted

- WinMain 372ef0 is run by the Game in its order (Msm2Program, hook on 372ef0): startup config 371950 and its strings
  (registry key, the wide company/product key through WinMain's inline growth via 372ce0, AppID 0x287490), the Nixxes
  platform objects 3175880(0), the platform's command-line parse (vf18 on 320de10's narrow copy), vf10 with the
  listener 52f4640, the crash reporter URL, SetThreadPriority(GetCurrentThread(), 2), the NxApp runner 322dfa0, 371f60.
  Left out: the platform's vf20 at 3731ee (the Steam backend's Init 32001f0, which reaches
  SteamAPI_RestartAppIfNecessary: real stack 372ef0 -> 32001f0, from gdb) and the steam_api64 function table built for
  it (373054..373118). WinMain's vf28 branch (platform +114 set: ISteamApps BIsSubscribedApp(0x28af46) to pick the
  other crash URL) stops if reached; it is not (+114 stays 0). Not analysed further.
- Differences from the shipped run this makes visible: our log has "[Input] ERROR: Could not initilize SteamController
  library." (Steam Input is not initialised without the Steam startup; pads are XInput through the gamepad boundary).
- Checks: tse_msm2_program reaches the hero Actor (33 components); the users-system oracle still 22/22.
- UDS hook (game init's PSN universal data system 2bbd110: only its users-event registration 2bb21a0 runs): accepted
  by the coordinator. Known difference from native (natively its init succeeds and sets +260); no gameplay effect found.

## 2026-10-06 (night) — native order: frames request the BODY; the users system's event; the frame needs Sound

Native order (hook recordings from attach, canonical save; spec and scripts in data/scratch/claude-standalone/frame):
- dev/standalone-order1 (hooks 2964f50 with 0x800 bytes of stack, 2af6620 as the frame): the shipped game requests
  actors\HRM_BDY_firstHero\Hero_SpiderMan.actor (id a896ee61f3c11fb8) in its 3rd engine frame, from the frame's asset
  step (2af6884 295ea30 -> 2960a78 -> 295faba -> 29d8770 -> 2964f50), as one of 6171 references (actors, configs,
  materials, hero configs) the frame's newly loaded global assets resolve. Nothing requests it before the frames.
  So the Game no longer requests it: Msm2HeroBodyRecord looks the record up by the path's AssetId (3075160, 28a7760)
  after each engine frame, and the Actor is created once the record and its references are loaded
  (Msm2FramesToHeroActor, used by tse_msm2_program and tse_game).
- Order now: Msm2EngineInit -> Msm2GameInit -> Msm2RunnerPostInit (322e9d2..322ea7e: per user 2db88b0, 29dbe90 with
  c1de6e0, three 29dbf60 bindings, 29e0590) -> Msm2EngineFrame (one pass of 2af6590: 2af6620(app), 3073a80, the
  frame-limit quit; on the loop's exit c1b108c = 1).
- Frame 0's fault (1538e60: the world component of system b6a91d0 not found): the world's frame step 1614f50 ->
  2cdf5c0/2cdf6b0 takes users from the world's join queue (+0x58 head, +0x5a capacity, +0x5c count, +0x68 entries)
  when the user's state +394 has 0x81, and 2ce08a0 loads the world for them (its components). The queue is filled
  from the users system's event queue (+8..+10f; natively one event at 374b30: type 2 at +0x10, 1 at +0x14, count
  +10c = 1) by the world's users-event handler (registered at 2cdf03e). The Game's UsersSystem wrote only the lists
  (+420/+470), so no event and state 0: no world load.
  Fix: UsersSystem runs 2dba720's own steps after its PSN/Steam part, in its order: 2db8ba0, handler 2dbb1f0 (slot 2),
  2a2dd80(9f0d4c0, 1) (distribution platform: natively Steam), the session slot (+1488/+148c/+148d), 2dbb3e0 (user 0
  signed in: id and persona name through the Steam boundary's ISteamUser GetSteamID / ISteamFriends GetPersonaName,
  name "Player.1.0"), 2db9290(users, user0, 1, 0) (added: lists and the event), then 2db8260/2db7c90/2db9270(user, 8)
  as 2dba720 tests them. Their call graphs reach no forbidden entry (372770 only: answered by the Steam boundary).
  Left out of 2dba720: 372330 (distribution platform), the PSN PC SDK (43a4f00, 43a5fb0, 43a47d0, 43a4ec0), the Steam
  branch after the session slot (372330 then the platform object's vf30). The manual list writes are gone.
  Result: frame 0 passes the systems update (155a550 finds the component).
- Frame 0 then faults in the sound frame step: 2af6f77 2d508b0 -> 2d4f1f0 -> 2c82a80 reads c0de040+8 (null), state
  Sound::Initialize 2d2c090 sets. The engine frame calls the sound update unconditionally, so the frame loop needs the
  sound engine: task 3 (WASAPI boundary) is on the frame loop's path. Sound::Initialize is called again at 2a6b80b; its
  audio thread stops at ole32 CoCreateInstance (CLSID_MMDeviceEnumerator, IID_IMMDeviceEnumerator, CLSCTX_ALL) from
  4dd1b4d.
- Pad: tse_msm2_program <MSM2 dir> <pad script> <frames>: the pad script's rows (padfile.h RawPad: the file's
  XINPUT_GAMEPAD values) on XInput user 0 through the gamepad boundary, one row per engine frame.
- Sound::Initialize 2d2c090 is called again at 2a6b80b. WASAPI boundary (engine/src/msm2/win32_audio.cpp, new): ole32
  CoCreateInstance(CLSID_MMDeviceEnumerator) and PropVariantClear; mmdevapi's enumerator, device collection, devices
  (IMMDevice/IMMEndpoint), property store as Wine's devenum.c sets it (friendly names, form factor, physical speakers,
  device/OEM format, driver "winepulse.drv", device path ROOT\MEDIA\<index>), winepulse's device list over SDL
  ("PulseAudio Output" default first, then SDL's playback devices; mix format float32 at the device's rate and
  channels; period = the device's buffer, floored to 10 ms by get_periods), IAudioClient (Initialize, GetMixFormat,
  GetDevicePeriod, IsFormatSupported, GetBufferSize, GetStreamLatency, GetCurrentPadding, SetEventHandle, Start, Stop,
  Reset, GetService(render), IsOffloadCapable, SetClientProperties), IAudioRenderClient, IAudioSessionManager2 /
  IAudioSessionControl2 (SetDuckingPreference), ISpatialAudioClient (GetMaxDynamicObjectCount 0, as Wine). The stream
  follows winepulse's pulse_stream: local ring buffer of 2x the buffer, held / pa_held bytes, one shared period timer
  per (device, period) that writes to the "server" (an SDL audio stream; writable = tlength - queued), advances one
  period and sets the event, with the timing adjust toward the stream's played time.
  Wwise's call sequence seen (TSE_MSM2_TRACE): enumeration and ids, RegisterEndpointNotificationCallback, default
  endpoint, spatial client (0 objects -> channel path), session control, GetMixFormat, IAudioClient2 offload checks,
  GetDevicePeriod, Initialize(shared, EVENTCALLBACK, 533332), SetEventHandle, GetBufferSize, GetService(render),
  silent prefill, Start, then the period loop (GetCurrentPadding, GetBuffer 0x200, ReleaseBuffer). Not yet checked
  against Wine: no probe has run (next: a mingw probe exe replaying this sequence under GE-Proton11-3 in an own
  prefix, compared with the boundary's answers).
- Other platform answers on the way: SetThreadExecutionState (ntdll's stub), GetSystemMetrics(SM_REMOTESESSION) = 0
  (get_system_metrics's default), RaiseException thread naming of another thread (set_native_thread_name: the host
  thread's comm by its tid; was a stop).
- Run now (tse_msm2_program, gamescope headless): engine init (with Sound) -> game init -> post-init -> engine frames;
  the hero BODY is requested by frame 1 and its references load over the frames (21/50 seen). Two open problems:
  1. Intermittent hang around frame 2 (untraced runs): the main thread waits in 2af6a1a 2c729f0 -> 2a6eb60 for the
     previous frame's render job (c0afca8+0x20); render threads wait in 31cb5f0 -> 31cf150 and 317b110
     (NxInternalRender). With TSE_MSM2_TRACE=1 the frames go on. Not analysed yet.
  2. STOP (decision): the application update (2af6620 -> 373d30 -> 3507780 -> 1526fd0, the boot state machine) plays
     the boot movie movies/BootSequence/BootSequence_PC_4k.movie through the Bink player 9f16e80 (15273d0 ->
     2b69d50), which reaches bink2w64.dll's delay-load (LoadLibraryExA, no handler). The player's init 2b69520 is left
     out by the earlier decision (Bink not translated; c142bd4 = 1, so natively it is initialised). After the movie
     the boot flow goes to the title screen (Coherent UI, also left out). How the Game gets from boot to gameplay is
     needed from the coordinator: (a) translate bink2w64.dll (as HBAO+) and run the movie player (its WASAPI device
     now has a boundary), and the UI likewise; or (b) the Game enters gameplay itself (which state of 1526fd0 /
     which save-load request), leaving the boot flow out.

## Hand-off (2026-10-06 night, stopped by the coordinator)

WIP committed on branch lead (not queued for merge: the frame loop does not run yet). Builds: tse_msm2_program and
game.cpp's object compile. Not run: headcheck, ctest, the users-system oracle after the UsersSystem change (the oracle
binary now runs Sound::Initialize too, so it needs the audio boundary; rerun tools/msm2/engine_init_oracle.py compare
and extend USERS_READ with the event queue +8..+10f, user 0 +310..+3b4 and +1488..+148d).
Next, in order: the coordinator's boot-flow decision (above); the render-job hang; the WASAPI probe under Proton; then
the frame loop commit, Peter's Actor tick report (Msm2ReportHeroActor prints only flags now), engine-init oracle triage.
Scripts: data/scratch/claude-standalone/run (prog.sh T= FRAMES= PAD= TRACE= ETRACE=; progbrk.sh BRK="rva..." STOP=;
hang.sh), frame/ (native recordings: rec_early.py SPEC SESSION SECS [menu], order.py, refrun.py, regs.py, dumps.py).
Native recordings made: dev/standalone-order1, dev/standalone-watch1, dev/standalone-wload1.

## 2026-10-06 (night, resumed) — the render-job hang was the translator; boot to the save's loading; audio and oracle checks

Render-job hang near frame 2 (fixed): the main thread waited in 2a6ec40 on a job whose completion count (+0x9c) stayed
below its total (+0xa0) with every job worker idle. The job executor 2c72b70 adds its finished count with
`lock xadd [rbx+0x9c]`; engine/tools/lift.py translated LOCK-prefixed read-modify-writes as plain read/add/write
("the translations run on one thread"), so concurrent completions were lost. The whole program now runs on many
threads: lift.py emits LOCK XADD, CMPXCHG, ADD/SUB/AND/OR/XOR, BTS/BTR/BTC, INC/DEC/NEG/NOT and XCHG with a memory
operand through tse/simd.h's lockedUpdate / lockedAdd / lockedXchg / lockedCmpxchg (the host's compare-exchange on
naturally aligned operands, the one mutex for misaligned ones). Spider-Man2.exe has 4665 lock xadd, 1438 lock inc,
982 lock cmpxchg, 413 lock or, 472 xchg with memory, 241 lock dec, 241 lock add, 139 lock and, 10 lock bts/btr. After
re-lifting, the frames run without the hang (10736 frames in one run). The GTA translations committed under
engine/src/*/lifted were made by the older lift.py and keep the plain forms (not re-lifted here).
Also fixed on the way: TryEnterCriticalSection as Wine's RtlTryEnterCriticalSection (LockCount -1 -> 0, then the host
lock; it stopped when an EnterCriticalSection had counted itself in first).

Boot without the movie and the title screen (coordinator decision (b), 2026-10-06):
- Native flow (recordings dev/standalone-cont2, -push1, -lobby1; RTTI names of the mode objects): the application's
  game modes app+0x8c0.. (registered by 375870): 0 ModeBoot, 1 ModeDebugFrontend, 2 ModeLobby, 3 ModeLoading,
  4 ModeGameplay, 5 ModeFullscreenMovie; app+0x900 current, +0x908 requested (3507a00). Boot (1526fd0) queues the
  boot movie, waits for it and for the save system, then 15272a0 requests Lobby. The Lobby (152aaa0) loads the lobby
  world itself (152b110 -> 1615710(save, &7, ...): kLobbySlot) and requests Loading, then Gameplay: the title screen
  is the UI over Gameplay mode with the lobby world. The title's Continue is the frontend handler d1a990..d1aa8f: with
  one present slot (1614d70 == 1) the slot is 1614d30's, and if the save's language matches (14d34f0 == 3074690)
  SaveSystemGame::LoadSlot 16154f0(save b6c2a08, &slot, 0, &-1, 0x80, -1); then Loading and Gameplay again.
- The Game: Msm2SkipMovies (the movie player 9f16e80 plays nothing: open 2b69d50 gives no slot 0xffff, its status
  2b69250 of that slot is 3; the movie sequencer 15273d0 ends the movie through its own 0xffff handling, states
  5-6-7-8-9-0 in 7 frames); Msm2Continue (the handler's steps above, issued once Gameplay runs and the save system is
  idle; throws for no slot, several slots or a language reload); Msm2FramesToHero; Msm2HeroActor finds the hero as the
  live Actor (actor array [c0bec50], 0xc0 each) with a HeroPointerCache (ClassInfo b1f26d0). The Game's own hero BODY
  load and Actor creation are gone (the game spawns the hero from the save). The save is the harness's peter_tower,
  copied into the program's save folder (Documents\Marvel's Spider-Man 2\<the Steam boundary's id>).
- Known differences from the shipped run, skipped boot steps: the boot movie (BootSequence_PC_4k.movie) is not
  decoded or shown (Bink not translated); the title screen UI (Coherent UI) is not run, so its menu state (frontend
  object fields such as +0x95078, the lobby's UI-driven sub-states) is not set; Continue is issued by the Game.
- Run (tse_msm2_program, gamescope headless): Boot 0 -> Lobby 2 at frame 57 -> Loading 3 at frame 93.
  STOP: Loading reaches the DirectStorage layer's object read 32265b0 -> 3228310 (kind 2: a read into a D3D12
  resource; the storage device answers "supports GPU decompression" as under Proton), which the IO boundary
  (win32_storage.cpp) does not answer yet. Next: object reads (kinds 2 and 3) in Msm2IoSystem into the program's
  D3D12 resources, with the GDeflate decompression dstorage.dll does on the GPU.
- Platform answers added: WinHttpConnect / OpenRequest / AddRequestHeaders / SetOption / SendRequest as Wine's
  winhttp without a network (the analytics client 9f0d4c0's thread 30ced50; SendRequest fails with 12007
  ERROR_WINHTTP_NAME_NOT_RESOLVED; decision taken here: the program has no network, the analytics posts fail as on
  an offline host); K32GetProcessMemoryInfo (fill_vm_counters over /proc/self/status); SetFilePointer.
- Not yet: the save folder's prefs-autosave.save is not found ("Loading Slotless: latest save Missing" three times;
  natively the second finds it). Not analysed.

Proton audio check (data/scratch/claude-standalone/audio/probe.cpp: Wwise's WASAPI sequence, run under GE-Proton11-3
in its own prefix ~/Games/prefixes/audio-probe):
- Same as the boundary: the default endpoint's properties (DeviceDesc "Speakers", FormFactor 1, PhysicalSpeakers the
  OR of all sinks (7), DeviceFormat 16-bit PCM of the mix format), GetMixFormat (float32 2 ch 48 kHz, mask 3),
  ISpatialAudioClient 0 objects, SetDuckingPreference, IsOffloadCapable 0, SetClientProperties S_OK, Initialize(shared,
  EVENTCALLBACK, 533332) S_OK, GetBufferSize 2560, GetStreamLatency 200000 (minreq + period at a 10 ms period),
  padding after one event = buffer - one period.
- Differs: GetDevicePeriod: Wine def 100000 / min 53333 (pulse's minreq for a 1-frame request: 256 frames), the
  boundary def/min = SDL's device buffer (1024 frames: 213333). So Wwise's event period is 21.3 ms here vs 10 ms
  under Proton. Wine's endpoint list order follows its registry (DualSense first); the boundary's is the server
  default first, then SDL's order. Wine lists 3 render endpoints, SDL 3 playback devices + the default.
  Open: the minimum period needs the server's minreq, which SDL does not give.

Engine-init oracle triage (tse_msm2_engine_init_oracle against dev/standalone-engine-init1, after this session's
changes; compare output data/scratch/claude-standalone/oracle/compare.txt): users system 22/22 fields match. Steps:
28 same; the others differ only in
- heap pointers (native 0x1_25xx_xxxx, ours 0x55b0_xxxx_xxxx; 2db31f0, 2ce9f90, 2c82a80/2c82be0): addresses, not values;
- Win32 handle values (2c7fff0, 2c7fcf0: Wine's 0x188, 0x18c, ... ours 0xa66db, ...): the platform's handle numbering
  is not Wine's (multiples of 4 from a small base). Recorded as a difference; nothing found that reads a handle's value;
- random identifiers (2ba6290 +c0, 2bae9e0 +80: 128-bit values from the random source);
- QueryPerformanceCounter values (2dad300 +0: both "since boot", different boots);
- stack frames passed as rcx (2a249e0, 2a24db0, 2a25000, 2a24d90): not objects.
13 steps are the Game's own (users system 2dba720's steps, 2d2c090, graphics Init 3179b50/317ac50, 2af6040) and have
no native top-level record (the hook DLL attaches after them or they run inside 2dba720 natively).

## 2026-10-06 05:40 Atomic LOCK forms in every committed translation (note for the GTA/engine translation owners)

lift.py now translates LOCK read-modify-writes (xadd, cmpxchg, xchg with memory, add/sub/and/or/xor/inc/dec/neg/not,
bts/btr/btc) and LOCK CMPXCHG16B as host atomics (tse/simd.h lockedAdd / lockedCmpxchg / lockedXchg / lockedUpdate:
compare-exchange on an aligned operand, one mutex for a misaligned one; cmpxchg16b<true> is the host's
`lock cmpxchg16b`). Before, they were plain read-modify-writes: two threads could lose an update (the MSM2 render
job pool lost job completions at 2c72b70 `lock xadd [rbx+0x9c]` and hung).
- Re-translated: every committed lift.py output with a LOCK instruction, in place, by engine/tools/lift_lockfix.py
  (rewrites only the LOCK instruction blocks; blocks that are liftUnreached stay). A full lift_regen.py run was not
  used: 90 files drift (-10k lines of unrelated changes) and 12 no longer regenerate (e.g. "unsupported instruction
  movbe"). For every file that regenerates, the rewritten LOCK blocks are identical to the new lift.py's (scratch
  lockcheck/blocks.py, 0 differences).
- Files changed (27): engine/src/boot/boot.inc; core/lifted 22d57e0, 22ddad0; euphoria/2116fd0; physics/bounds
  9513d0; physics/ped 106f530, 1077ec0, 1b42d00, 1b53480, 1b67620; physics/simulator 1080ae0; traffic/lifted
  1b64bf0, 94ec30, d6a9d0, dd2140, f02a30, f03890, f7a350; vehicle db8a00, driving_frames, driving_pre,
  driving_signals, entry_callbacks, f27cf0, task_cleanup; port/cloth/hcl.inc; port/pose/vm.inc. compose.cpp and
  tests/compose_held.cpp bring the new helpers into their local `simd` namespaces.
- Checks: full build; the 162 tests of executables that link these translations and are in their areas (traffic,
  vehicle, driving, population, physics, ped, euphoria, compose, cloth, pose, simd, lift_oracle): 160 pass.
  cloth_take ("0 checks": its pinned take is not on this machine) and population_cycle_boot_oracle ("boot: external
  callback already bound") fail the same way in the claude-dodges, claude-worldq and claude-bones builds.
- For owners: new translations get the atomic forms from lift.py; a translation regenerated from an old command
  picks them up with no further change.

## 2026-10-06 11:00 Object reads, loading to Gameplay, the save folder, audio period and device order

DirectStorage object reads (Msm2IoSystem::readObject; hooks 32265b0 -> 3228310 kind 2, 32265c0 -> 3228320 kind 3):
- Nixxes' worker 32284d0 decides per request (32281a0's record: +8 file, +10 offset, +18 bytes, +20 resource, +28
  subresource, +2c box, +48 kind): a raw file goes to one DirectStorage request (322d040); a DSAR read goes direct
  (322cb40's first branch, compression byte from the block type: GDeflate 1, LZ4 the custom 0x81) only when it is
  exactly one whole block and GetCopyableFootprints of that one subresource totals at most the bytes; otherwise its
  blocks are staged in memory and the completion thread (322b4xx) hands them to the upload callback at system+0x108,
  whose only value is Nixxes' own 322d440 (3226700, its setter, has no caller).
- Direct = DSTORAGE_REQUEST_DESTINATION_TEXTURE_REGION (kind 2) / MULTIPLE_SUBRESOURCES (kind 3): the data is the
  GetCopyableFootprints layout of the subresource (kind 2) or of it and every later one (kind 3), copied with
  CopyTextureRegion per subresource (DirectStorage DeveloperGuidance.md). A kind 2 box that is not the whole
  subresource stops (not seen). Staged = 322d440: the subresource's footprint filled from tightly packed rows (row
  pitch = width in elements or 4x4 blocks times its element-bytes table at 322d9c8/322d9ac, decoded), copied whole,
  the box unused.
- The bytes: the IO system decodes the blocks on the CPU (msm2::assets::DecodeDsarBlock, GDeflate and LZ4, the
  decoders the DSAR sweep checked against the exe's own) and copies them into the program's texture on a copy
  queue of the program's own D3D12 device (the passthrough object unwrapped, d3d12::MsAbiUnwrap), waiting for the
  copy before the request completes (a later signal follows it, as a DirectStorage fence).
- Fixed on the way: a read's status gets the byte count on completion (32284d0 writes [record+0x50] = bytes), not 0.
- Run: Boot -> Lobby 2 -> Loading 3 -> Gameplay 4 (the title screen's lobby world) at frame 971; loading finishes.
- Not checked yet: the native capture of the destination resources. The textures live in GPU memory, so the shipped
  game's bytes need a GPU readback inside the native process (the hook DLL: copy the request's subresources to a
  readback buffer some frames after the request, write them out with the request's file/offset/bytes/subresource/box).
  The hook DLL has one writer (msm2-harness); this needs that handoff.

Also on the loading path:
- 372330 (the distribution platform query, never run) is reached from d10dd1 (d10d70, from the loading mode through
  d1becf). Answered at that call site only, without running it: 1 (Steam, the answer 2dba720 takes natively); the
  site only tests the answer for 2, so 0 and 1 give the same flag. Any other caller still stops.
- ClientToScreen (win32u's client_to_screen); FindFirstFileW / FindNextFileW / FindClose as kernelbase
  FindFirstFileExW over ntdll's NtQueryDirectoryFile (mask fix-up, wildcard matching, generated 8.3 names, "." and
  ".." first and the rest sorted case-insensitively, get_file_info's attributes/times/size, ERROR_FILE_NOT_FOUND /
  ERROR_NO_MORE_FILES); FileTimeToDosDateTime (kernel32's).

prefs-autosave.save "missing" (and every save slot):
- The save folder is Documents\Marvel's Spider-Man 2\<id> only when the Steam user context exists: 2ce1e40 (save
  lookup) -> 372700 reads ISteamUser through SteamInternal_ContextInit(991c028) and GetSteamID; with no context the
  id is missing and the save system looks nowhere (no file access at all).
- The contexts were empty because SteamAPI_Init is only called by WinMain's Steam backend startup, which the Game
  leaves out. With the contexts filled (as after SteamAPI_Init in the user's launch), the save folder is found and
  listed, and the analytics event builder (30ce650: "event_type", "steam:%s", POST "events"; frame step from
  2a2c72b) calls ISteamApps::GetAppOwner (slot 20, 372690 from 30ce7a6) - an ownership query, a fatal stop by the
  rules. So the contexts stay empty for now. DECISION NEEDED (see the report).
- The native folder id 76561200107749375 = 0x0110000100000000 + 0x7fffffff: RUNE reads steam_emu.ini AccountId
  (17 digits) into a 32-bit long, which saturates. GetSteamID now answers that.

Audio (win32_audio.cpp):
- SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES 256 before SDL audio starts; probing a device or opening a stream stops if SDL
  gives another size. 256 frames at 48 kHz = 53333: GetDevicePeriod answers 100000 / 53333 as Wine (winepulse's
  max(DefaultPeriod 100000) / max(MinimumPeriod 30000)).
- Device GUIDs as winepulse's get_device_guid: REG_BINARY under HKCU\Software\Wine\Drivers\winepulse.drv\devices\
  <flow>,<pulse name> (the name from the PulseAudio server's sink/source list, matched to SDL's device by its
  description), seeded with the user's Proton prefix values (engine/config/msm2-platform.ini), new devices get a new
  one written back. The endpoint list is in load_devices_from_reg's order (Capture keys, then Render, each sorted by
  GUID), so it is the user's order wherever the prefix knows the device.
