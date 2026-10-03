# engine-world log

## Handoff

- **State (2026-10-02 06:10, swarm agent engine-world, worktree `data/worktrees/engine-world`):** owner of engine
  collision, the traversal host in `tse_game`, the player ped (import, skinning, GTA ped physics, PENDING 3b) and
  rage clip evaluation (3a).
- **GTA ped physics (`docs/re-gta/ped-physics.md`, `engine/src/physics/ped/`):** lift.py translations of the
  executed instructions of ProcessPhysics 0x1b67620, the write-back 0x1b42d00, the ground update 0x1b50640, the
  ground from the contacts 0x1b53480 and the collider job 0x1077ec0. `tse_ped_dump_trace <rec> <dump> --snap <snap>
  --hook <h> --lifted` runs exe and translation on the same memory (`.agent/swarm/engine-world/regress.sh`, `P` =
  recording prefix). Regenerate: `pplift.sh`, `postlift.sh`, `impactslift.sh` there; executed sets from
  `retrace.sh` (per call) and `looptrace.sh` (the whole step, `--loop --trace`), unioned in
  `data/scratch/engine-world/exec_<hook>.txt`; sites in `sites_all.txt` (`merge_sites.py`).
- **Next:** the gta5b session (`engine/tools/gta_ew_session.py`, waiter `.agent/swarm/engine-world/requeue.sh
  <after>`, log `data/scratch/engine-world/session.log`) re-records ew_* with contact list B and hook `nf_pair`.
  Then: retrace all hooks on it, trace `nf_pair` and lift the narrow-phase pair 0x106f530 (`nflift.sh`, add its
  `--lifted` dispatch), rerun `capture.sh` (engine-built ped, `tse_ped_host_replay`). After that the engine host:
  world bounds in GTA layout (the .ybn resources are memory images of phBound) for the narrow phase.
- **Engine-only build:** `cmake --build build --target <t>` in the worktree.

## 2026-10-02 11:00 — Importer mounts story mode's RPFs; placement equal on every dumped resource

- The 10-02 10:00 oracle differences (49 words; 4 resources left out for overlapping pages) were wrong files. The
  importer used CodeWalker's DLC set: InitDlc skips patchday27ng ("hack to fix map getting completely broken")
  and applies every content change set of every pack. setup2.xml puts every MP map change set (86, all with
  mapChangeSetData: MPHEIST_GTA5_CITYE_DOWNTOWN_01, the dlc_patch-only kt1_08 RPFs, MPLOWRIDER sc1, ...) in
  GROUP_MAP; GROUP_STARTUP and GROUP_UPDATE_STREAMING only enable RPFs. Story mode does not run GROUP_MAP. The
  10-01 "patch-only RPFs" rule in Collision.cs was this group rule seen from one side.
- `engine/importer/StoryMode.cs`: base RPFs, each pack's RPF dataFiles not disabled, then the groups except
  GROUP_MAP / GROUP_ON_DEMAND for all packs in setup2.xml order. Items whose `platform` attribute lacks x64 are
  skipped (console `_bvh` RPFs; CodeWalker's parser drops the attribute). `<device>CRC:` is the same pack. Every
  `executionConditions` is `$level=MO_JIM_L11` (the main map). CodeWalker's dicts are rebuilt from that set by its
  own private Init* (reflection), with AllRpfs cut to RPFs outside the packs plus the mounted ones in mount order.
- Region import (cache_sp): 1517 ymaps (1759), 143,562 entities (148,891), 727 static ybns (751), failures 372.
  The 39 entities placed by two ymaps are patchday27ng's scripted atriumglcut / atriumglmission pair and
  patchday ymaps' own duplicates.
- Oracle: ew_memory 76 of 76 resources equal in every word, ewb_memory 83 of 83; `bound_pages.py` lost the
  overlap and best-score workarounds, the oracle its "file data" count. Seven page-address votes still split:
  file words in the pointer range that are data.

## 2026-10-02 09:40 — Held ped calls pass, static-bounds instancing translated

- Session 08:52 (gta5b) held calls `ewh_*` during run_stop: pp_process, pp_impacts, pp_post and pp_ground equal
  (translation = original = game in every word written; rand seed too). The three nf_pair calls took the tree's
  cache-hit branch 0x1c524c3, which no recording reached; `--trace` on the held calls added 184 instructions and the
  site 0x1c57bfa (merged into `exec_nf_pair.txt` / `sites_nf_pair.txt`), re-lifted (742faf2e): 0 differ on all
  three (37, 95 and 96 words written).
- The session's ew_* nf_pair regression must wait for its snapshot (the fetch rewrote ew_snapshot.bin at 09:09
  while the regression ran on the 09:01 one, so its fault counts are not results).
- Static-bounds instancing located and translated (`docs/re-gta/bounds.md` Instances): store vf 44 0x93a450 ->
  0x93b0e0 -> factory `[store+0x1c0]` (.data 0x28d4b48, vtable 0x2656f70) vf1 0x1055050 -> archetype, phInst,
  simulator insert 0x107f1b0, entity. `engine/tools/bounds/lift.sh` lifts it with the placement (one file; the 18
  placement functions are unchanged). `tse_bound_held_replay` + `bounds.spec` sb_set + `gta_ew_session.py --bounds`
  (queued on gta5b).
- The import with `ybnresources` died at the end on `outfit_save.json` (Ped.cs refuses its glasses prop) before
  `collision.Finish()`; rerun with `outfit_default.json`.

## 2026-10-02 08:30 — Narrow phase translated, translations on a caller-owned stack, held ped calls

- Session 06:20 (gta5b): ew_* re-recorded with hook `nf_pair`, then `dump_memory` (ew_memory.bin); the snapshot is
  fetched offline from the dump (`gta_ew_session.py --fetch`). Copied to `ewb_*` for the regression while the next
  session rewrites ew_*. The tracer maps only .data of the live image from the snapshot: the live code pages carry
  the hook DLL's patches.
- The narrow-phase pair 0x106f530 translated (`nflift.sh`, 59 functions, `tse::pedphys::narrowPair`). Its
  contacts keep an address on the stack and a vtable in .rdata, so the translation runs on a stack the caller gives
  (`--rsp-arg`) and takes .rdata vtables from the image (`--vtables-global`). ProcessPhysics stores the same two
  kinds of word on run_stop (8 calls differed), so all five ped translations now do it: every `pedphys` entry takes
  `rsp` first; `ped_dump_trace` runs original and translation on one zeroed fixed stack (`freshStack`).
- Regression on ewb (`HOOKS=... P=ewb regress.sh`), equal / differ of the calls both return from: pp_process
  6,467 / 0 (the original faults on snapshot gaps in 1,428 more), pp_post 6,338 / 0, pp_ground 6,338 / 0,
  pp_impacts 3,829 / 0 (76), nf_pair 6,653 / 0 (4,304); collider job (`tse_ped_replay`) 5,470 checks, 0 mismatches.
- The narrow phase's convex path 0x1c52250 -> 0x1c52380 finds or inserts (lock cmpxchg) a node keyed by three ints
  of the pair in a tree shared by the worker threads ([[.data 0x4469f18]+0x960], key +0x28, children +0x30/+0x38,
  node byte +0x41 read on a hit). Its contents at a call depend on the other threads, so neither a recording's
  dumps nor the end-of-session memory dump give them; nor the worker arena (pair +0x130, bump allocator at +0x4000,
  reset between frames). Held calls do: `tse_ped_held_replay` (held_step.h: hold at entry, other threads frozen,
  pages fetched until the original returns, post.bin at the return) for pp_process, pp_post, pp_ground, pp_impacts
  and nf_pair; `gta_ew_session.py` captures nf_pair x3 (consecutive), pp_process, pp_impacts, pp_post, pp_ground
  during run_stop into `ewh_*`. pedphys.spec has the `tls_block` and `crt` dumps it needs.
- The 08:02 session reached free roam but the plugin never sent `started`: the branch was behind main (the plugin is
  built from the branch HEAD). Rebased.

## 2026-10-02 06:10 — ProcessPhysics re-lifted, rand

- Per-call retrace on the 00:14 recordings (renamed `ewa_*` so the next session can write `ew_*`): pp_process
  12,972 -> 13,015 executed instructions, pp_post and pp_ground unchanged. The new ones reach rand (import slot
  0x512292c) at 0x1b6bde0 in 0x1b6b760: bound to the shared `crtRand()`. The tracer gives the translation the seed
  the original started from (Wine ucrtbase's per-thread data +0x1c) and counts a differing seed after the call.
- 135 indirect targets from the traces merged into `sites_all.txt` (89 sites).
- `--lifted` vs exe: pp_process walk_stop 1478, run_stop 800, sprint_stop 666, turns 1668, terrain 1625 equal of
  the returned calls (6,237 / 6,237), 0 translation stops (was 103 and 74 "unreached 0x1b6bda3"); pp_post
  938 / 697 / 619 / 1693 / 2035 equal (6,282 / 6,282).

## 2026-10-02 03:30 — the ped's ground contacts, pp_impacts translated

- **Who writes the ped's ground manifold** (write watchpoints, 00:14 gta5b session, manifold 0xbd74f40 between
  the map inst and the ped inst, `data/engine/re/pedwatch.txt`): the narrow phase on worker threads,
  0x10a5376 -> 0x10a6136 -> 0x10a40ae / 0x10a3f79 -> 0x1074743 / 0x1071416 -> contact adders 0x105e7a0 /
  0x105e610 (count +0xfc at 0x105e9ab / 0x105e58c, normal +0x50 at 0x105e962 / 0x105e8bc); a main-thread refresh
  in the simulator update, 0x1080bf8 -> 0x107c88d -> 0x1066b07 / 0x1066aef (count 0x105d0b2, normal 0x105d039 /
  0x105f98e); the ped itself removes the contacts it consumed (0x10734e9 from 0x1b5e5a9 <- 0x1b534b9).
- **pp_impacts (CPed vf +0x3d8 0x1b53480):** traced on the 00:14 recordings (942 / 213 / 182 / 1048 / 625 calls,
  all return; executed set 1259 -> 2603 instructions) and translated, 39 functions
  (`.agent/swarm/engine-world/impactslift.sh`). `tse_ped_dump_trace --hook pp_impacts --lifted`: walk_stop
  942/942, run_stop 213/213, sprint_stop 182/182, turns 1048/1048, terrain 625/625 equal (3010/3010).
- **The exe on the recorded dumps vs the recording:** the ground differs in 37/213 (run_stop) to 417/625
  (terrain) calls: the traced run finds no ground (+0x15b4 stays -1e6, normal 0) where the game found z 29.69,
  normal z 1. 0x1b56f90 walks list A[0..+0x2c) then list B[0..+0x30) of the iterator; the recorded counts reach
  A 1, B 2, and in the differing calls the composite manifold is B[0], whose sub-manifolds (+0xfb of them, array
  [m+0x90]+0xa8) the spec did not dump. bf738cdf dumps A[0], B[0], B[1] each with insts, contacts c0..c3, the
  composite and sub-manifolds s0..s3 (recorded maxima: 4 sub-manifolds, 3 contacts). Re-record queued on gta5b.
- **pp_mover (vf +0x210 0x1b49250):** its tail 0xc15d50 -> 0x15c6d50 calls vf +0x20 of each anim director
  component, which pushes onto the anim job ring (0x141fb5 spins on .data 0x2e70f08 in the tracer). The
  translation stops at 0xc15d50: the engine's anim side does that part. The fetch no longer runs it.
- **Next: the narrow phase.** Hook `nf_pair` 0x106f530 (b43311da), the per-pair narrow phase the worker chain
  runs, for pairs whose manifold holds the player's inst: pair, both bounds with composite children and matrices,
  manifold group pre and post. Recorded in the queued gta5b session, then traced and lifted like pp_impacts.

## 2026-10-01 — rage clip evaluation, lifter

- `engine/importer/Clips.cs` writes raw crAnimation sequences (32-byte header + data) and the 6-byte channel ops
  per track (`clips.tsc`: clips, anims 48 B, tracks, seqs, trackops, ops, seqdata); `--clips <gta> <out> <dict|ycd>...`.
- 0x1d280a0 evaluates one track: quantised channels interpolate the integers, then scale (CodeWalker decodes first);
  cached quaternions rebuild the missing component with rsqrtps + one Newton step (`_mm_rsqrt_ps`, CPU-specific).
- 0x1d379e0: time -> (sequence, frame, alpha) as in `frameAt`; root motion refs path when byte 0x11 bit 0.
- 0x1d36810 (time, delta, start, end): mover change over [time - delta, time] looping in [start, end], using
  fmodf, whole-cycle loops and quaternion composition; start == end divides by zero and loops 2^31 times in GTA too.
- 0x15c7340: velocity = translation DOF * (rcpps(dt) + Newton step), yaw rate from the packed rotation DOF with an
  atan2 polynomial; caches DOF offsets per frame layout signature.
- `engine/tools/lift.py <rva> <name> <signature> [--call RVA=STMT] [--icall SLOT=STMT] [--global RVA=EXPR]`:
  one instruction per statement over a register file and private stack; .rdata operands copied, .data operands
  must be mapped; aborts on unknown instructions. Branch coverage is checked by counting label hits (temporary
  instrumentation), mutations by editing one generated statement.
- Evidence: Trevor set 20,252,610 / 23,855 / 73,400 / 200,000 checks; sweep of 2,006 dictionaries
  2,617,550,045 / 1,620,905 / 4,987,400; all 0 mismatches. Mutations: decode-then-lerp 909,618, addps->subps in
  the cycle loop 2,853, atan2 polynomial 75,597 mismatches.

## Before the swarm (2026-09-30)

- **State (2026-09-30 22:40):** Phase 2 part 2 (renderer) in progress. Deferred renderer ported from GTA's shader
  bytecode: G-buffer (generic and tree programs), cascaded sun shadows, directional light + ambient, fog, sky
  dome (gradient, sun glow, dome fog; no clouds), exposure, tonemap. Timecycle -> constants is a verified float32 port of the game code
  (`docs/engine/LIGHTING_CONSTANTS.md`, `engine/src/core/lighting.cpp`). Geometry and textures stream per
  drawable LOD and texture with LRU eviction. Verification plan and tolerances: `docs/engine/RENDER_VERIFICATION.md`.
  - Shader extraction: `engine/tools/shaders/split_fxdb.py` + `decompile.py` (dxil-spirv, spirv-cross) ->
    `data/engine/shaders_glsl/<container>_<name>.glsl` (game content, not committed); `effects.py` maps effects
    to programs (`data/engine/shader_effects.tsv`).
  - Build the engine alone (the top-level configure fails on other workstreams' untracked files):
    `cmake -S build/engine-only-src -B build/engine-only -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang`
    where `build/engine-only-src/CMakeLists.txt` is a 6-line wrapper (project, compile options
    `-ffp-contract=off -fno-fast-math -mavx2 -mno-fma -O2 -Wall -Wextra`, `add_subdirectory(../../engine engine)`),
    then `cmake --build build/engine-only`.
- **Verified:** `volumes/.venv/bin/python engine/tools/tc_check.py`: 599 conditions, 339,633 values, 0
  differences between the engine and the reference tc_constants.py. Validation layer clean. tse_verify 0 problems.
  Streaming: 11 cameras x 2 times peak RSS 884 MiB, GPU 0.39 GiB (cache 8.1 GB).
- **Oracle:** not captured yet (`data/gta/oracle_shots/` absent; gta log says "pending in game"). When it lands:
  `volumes/.venv/bin/python engine/tools/oracle.py` renders and diffs every shot. Interim reference: Phase 1
  screenshot `data/screenshots/gta/raycast_overview.png` vs camera gta_raycast_overview at 13:00 EXTRASUNNY:
  PSNR 13.2, SSIM 0.369, grad_corr 0.335 (time and weather of the screenshot unknown).
- **Renders:** `build/engine-only/engine/tse_render_views data/engine/cache data/engine/ipl_active.txt
  engine/tools/cameras.txt <out> 1300_EXTRASUNNY,2300_EXTRASUNNY [camera...]` -> `<out>/<camera>/<HHMM>_<WEATHER>.png`.
- **Not done / next:** clouds / sun disc / moon / stars, terrain_cb_* layer blending, lamp lights
  at night, water surface, trees_lod2 billboards (needs TEXCOORD2/3 in the cache), SHADOWS.md (the CSM RE
  subagent was interrupted before writing it; cascade fit and bias are inferred), traversal host (links msm2port
  unchanged). No game lock held.
- **Rebuild the cache:** `engine/importer/build.sh`, then
  `dotnet data/engine/bin/tsimport/tsimport.dll ~/Games/GTAV data/engine/cache -1100 700 -1500 100 data/gta-re/GTA5_Enhanced.dump.exe`
  (~100 s); timecycle only: `dotnet data/engine/bin/tsimport/tsimport.dll --timecycle ~/Games/GTAV data/engine/cache
  data/gta-re/GTA5_Enhanced.dump.exe` (5 s). `python3 engine/tools/ipl_active.py` for `data/engine/ipl_active.txt`.

## 2026-09-30 22:39 — Sky dome from the game code

- Traced the sky constants. Details are in LIGHTING_CONSTANTS.md section 10:
  - fn_1c2cd60 copies the timecycle frame into the sky table.
  - fn_b73f70 derives zenithConstants and sunConstants (the Mie constants -0.49, 0.5, 1000 and 1.5 were read from the dump).
  - fn_b75d00 and fn_b78570 upload the values, with colours as intensity × c².
  - fn_b776f0 computes the sun position on the dome.
  - fn_b1cca0 sets the dome matrix: scale 20000 at (cam.x, cam.y, horizonLevel).
- sky.frag ports vs_sky_normal_sun_moon and ps_sky_normal_sun_moon, evaluated per pixel. tc_check now also covers
  the sky values: 339,633 values, 0 differences.
- Renders in data/engine/renders5 (08:00, 13:00, 19:30 and 23:00, EXTRASUNNY): a blue gradient at noon and a sunset
  glow in the west at 19:30. The overview screenshot diff is unchanged (PSNR 13.21 at 13:00) because that camera
  sees no sky.

## 2026-09-30 22:26 — Shadows, trees, timecycle port verified

- Cascaded sun shadows (4a20e45): 4 x 2048^2 cascades in one atlas, GTA's resolve (16-tap Poisson, cascade
  margin, edge/distance fade, squared) into GB2.a. Cascade fit is inferred (practical splits to 800 m).
- Tree programs (5a27129): PS_PropFoliageDeferred* / VS_PropFoliageDeferred*, see RENDER_VERIFICATION.md. The
  resolve now multiplies into GB2.a so the trees' SelfShadowing survives. Screenshot diff at 13:00 went from
  PSNR 12.94 to 13.02.
- Timecycle: the importer writes `tcvartable` (the exe's variable table: code order, default, blend type) from
  the exe dump; `lighting.cpp` ports tc_constants.py (written by the RE subagent from the game code). Differential
  test `tc_check.py`: 599 conditions, 322,861 values, 0 differences. RVAs spot-checked in the dump (sun angle
  constants, ambient stores). With the game's sun path the 13:00 shadows match the screenshot's direction
  (tower shadow across the plaza); screenshot diff PSNR 13.21, SSIM 0.369, grad_corr 0.335.
- Renders at 08:00 / 13:00 / 19:30 / 23:00 EXTRASUNNY: EV -0.93 / -2.42 / 0.87 / 3.00 (overview camera); fog now on.

## 2026-09-30 22:15 — Deferred renderer from GTA's shaders, timecycle, streaming

- Shaders: `sga_win32_60_final.awc` holds 12,405 DXIL containers (VS 0-3706, PS to ~11300, then DS, HS, CS)
  and an effect table (per effect: VS / PS / CS index lists). Files are named by container index because names
  repeat. 12,405 decompiled, 285 without cbuffer member names. The first `PS_Deferred*` of an effect is taken as
  its deferred program (inferred from names; downtown's top effects checked by hand).
- Ported (see RENDER_VERIFICATION.md): G-buffer layout and packing, PS_directional_standard, PS_DepthEffects fog,
  the luminance chain and PS_CalculateExposure, PS_Composite. Validation layer clean.
- Timecycle sampler: weather blend, then keyframe blend, then region blend (order from the RE subagent's reading
  of fn cf4a00). First renders at 07:00 / 13:00 / 18:00 / 22:00 show the exposure following the time of day
  (EV -2.35 at noon, +1.77 at 22:00) and emissive windows at night.
- Streaming (`engine/src/render/streamer.cpp`): per drawable LOD geometry in 2 GiB / 512 MiB vertex / index pools
  (first-fit ranges), one allocation per texture (6 GiB budget), bindless slots with update-after-bind, LRU
  eviction of entries not used by the current frame, host pages released with madvise after upload.
  11 cameras x 2 conditions: peak RSS 884 MiB, GPU 0.39 GiB, 0 evictions.
- Frustum culling by archetype bounding sphere.
- First comparison with a Phase 1 GTA screenshot (gta_raycast_overview, time and weather unknown, engine at 13:00
  EXTRASUNNY): PSNR 12.6 dB, SSIM 0.356, grad_corr 0.318. Geometry aligns; missing shadows, tree programs and
  the provisional constants dominate.
- The deletion of `engine/shaders/world.vert/.frag` was staged here and committed inside another workstream's
  commit dddbd33.

## 2026-09-30 — World import, collision verification, first renderer

### Importer (engine/importer)

One pass over the install (`GameFileCache` with all 103 DLCs, 0 init errors), region x -1100..700,
y -1500..100, +60 m margin for entities (the same as volumes/Phase 1). The run takes 99 s. Report:
`data/engine/cache/import_report.json`.

| What | Count |
|---|---|
| active ymaps scanned / imported | 5,420 / 798 |
| entities (in region+margin / LOD ancestors) | 75,785 (75,602 / 183) |
| by LOD level | ORPHANHD 59,342, HD 9,961, LOD 5,347, SLOD1 940, SLOD2 157, SLOD3 38 |
| archetypes | 16,072 |
| MLO instances skipped (interiors) | 262 |
| timecycle modifier boxes in ymaps | 634 |
| drawables (ydr / ydd / yft) | 16,070 (8,744 / 6,236 / 1,090) |
| models / geometries / materials | 20,011 / 60,405 / 56,801 |
| vertices / indices | 31,860,657 / 69,291,081 |
| textures | 31,545, 6.17 GB (BC1 22,516, BC3 6,693, BGRA8 2,072, BC5 132, BC2 87, A8 27, RGBA8 16, BC4 2) |
| collision | 746 static ybn + 1,967 archetype bounds; 16,572 parts; 3,358,134 triangles, 575,626 boxes, 36,470 capsules, 3,784 cylinders, 2,134 spheres |
| collision not imported | 602 interior ybn, 277 cache.dat bounds items without an active ybn |
| timecycle | 17 weathers x 2 regions x 429 vars x 13 samples, 1,103 modifiers from 12 files (1,942 overridden definitions), 1,324 visualsettings keys, 172 region/var pairs without values (stored as NaN) |

Failures, 292 in total, each explained:

| Category | Count | Explanation |
|---|---|---|
| `texture_unresolved_shadow_only_archetype` | 242 | Archetypes with flag 2048 (shadow only). They never reach a colour pass, and their dictionaries do not ship these textures. |
| `texture_unresolved_givemechecker` | 8 | The artists' placeholder name `givemechecker`; no dictionary has it. |
| `texture_unresolved` | 40 | Checked with `tsimport --find-textures` over every ytd in the install (`data/engine/texture_scan.tsv`). 7 names exist in no dictionary at all. The rest exist only in dictionaries outside the archetype's lookup chain. For example `hei_dt1_03_dummy` uses txd `dt1_03_build`, which is active but lacks `AM_Concrete_Floor_01_D`; that texture is only in `hei_dt1_03_build.ytd`. These are gaps in the game data, and CodeWalker's lookup resolves them the same way. |
| `drawable_ydd_no_entry` | 2 | `fwy_04_fwysign_005_lod` and `hei_bh1_13_slod1` are missing from the ydd their archetype names. |

Data notes:
- 365 vertices in 16 geometries have non-finite uv0 in the source vertex buffers (354 NaN, 11 infinite; for
  example `bh1_09_bld_03_adlegs.ydr` and `prop_gascyl_02a.yft`). All positions are finite.
- One ytd outside the region is corrupt in the install: `x64a.rpf\textures\parachute_decals.ytd` (found by
  the full scan).

### Runtime verification

- `tse_verify data/engine/cache` → `problems 0` (all cross-references and ranges in the five files; finite
  positions, transforms and unit quaternions). 75,600 of the 75,602 in-region entities have a drawable; the
  other 2 are the ydd entries above.
- `tse_collision_dump` + `engine/tools/verify_collision.py` against `data/gta/collision` (Phase 1):

  | Check | Result |
  |---|---|
  | Phase 1 records matched | 6,712 / 6,712 |
  | per-record count mismatches (triangles, boxes, spheres, capsules, cylinders, discs) | 0 |
  | geometry mismatches (relative error > 1e-5) | 0 |
  | triangles compared vertex by vertex | 1,882,344 |
  | max vertex error | 0.12 mm (float32 at ~1 km) |

  Engine records that Phase 1 does not have: 270 `hi@` and 153 `ma@` ybns, and 47,315 prop entities
  (Phase 1 kept only props at least 3 m tall, skipped flag-4 entities, and took only root entities of
  cache.dat ymaps).
  Matching is by ybn name, or by archetype plus position within 1 cm. A first version rounded positions
  to 2 decimals and lost 54 records to rounding boundaries; every one of them had an engine prop at 0.00 m.

### Renderer

Vulkan 1.3 on the RTX 5090, headless. For each camera the renderer:
- walks the LOD tree (CodeWalker's LodManager rule);
- runs one indirect multi-draw per pass;
- samples textures through a bindless array, with tint palettes;
- sorts decals and alpha draws;
- renders at 2x supersampling and writes a PNG.

Setup (1.55 GiB of geometry and 18,718 textures) takes about 1 s; each frame takes 160 to 240 ms, most of it
readback and PNG encoding. Lighting is a placeholder (sun, sky ambient, fog); GTA's lighting and timecycle
are future work.

Loaded world state: ymaps whose map group is active in `data/gta/ipl_state.json` (the GTA workstream's
IS_IPL_ACTIVE recording, 32 active groups). Scripted ymaps are not loaded.

| Camera | Reference | Entities / draws / triangles |
|---|---|---|
| persp_from_south | data/gta/renders/persp_from_south.png | 186 / 818 / 208 K |
| persp_from_southwest | data/gta/renders/persp_from_southwest.png | 114 / 705 / 193 K |
| persp_from_east | data/gta/renders/persp_from_east.png | 197 / 916 / 223 K |
| persp_mazebank_close | data/gta/renders/persp_mazebank_close.png | 889 / 2,293 / 535 K |
| persp_fib_iaa_close | data/gta/renders/persp_fib_iaa_close.png | 727 / 2,368 / 555 K |
| persp_milehigh_close | data/gta/renders/persp_milehigh_close.png | 752 / 2,124 / 470 K |
| persp_street_level | data/gta/renders/persp_street_level.png | 1,623 / 4,163 / 1.06 M |
| gta_raycast_overview | data/screenshots/gta/raycast_overview.png | 1,443 / 4,298 / 1.11 M |
| gta_raycast_car | data/screenshots/gta/raycast_car.png | 1,413 / 4,281 / 1.11 M |
| gta_raycast_traffic | data/screenshots/gta/raycast_traffic.png | 1,364 / 4,178 / 1.20 M |
| gta_swing_roof | data/screenshots/gta/swing_roof.png | 1,313 / 3,996 / 1.12 M |

Outputs: `data/engine/renders/<camera>.png` and `data/engine/renders/side_by_side/<camera>.png`.

What the comparison shows:
- **Collision renders:** building silhouettes and positions line up with the Phase 1 collision renders from
  the same cameras.
- **Legion Square screenshots** (`gta_raycast_overview`, `gta_raycast_car`): geometry, trees, flags, tinted
  walls, roofs and paving match. The differences are GTA's lighting and shadows, and the cars and peds.
- **`gta_swing_roof`:** matches framing and geometry.
- **`gta_raycast_traffic`:** slightly off in height, because the camera z was not logged (it is derived from
  the ped's z).

Fixes made while comparing:
- A flat per-entity LOD test left holes where a LOD parent had handed over to children that were themselves
  beyond their own `lodDist`. Replaced with CodeWalker's tree walk.
- Parents whose children are not all present (MLO instances, script-only ymaps, region edges) now keep drawing.
- Tint palettes are applied, as CodeWalker does.
- Shaders that write no albedo are no longer drawn: shadow proxies, normal/spec/ambient/emissive-only decals,
  cables, distance maps.
- Decals are scaled by vertex alpha.

### Commits

- c63469b: importer, cache reader, verify tools, Vulkan renderer.
- 44173fc: LOD tree walk, tint palettes, decal rules, render views, side by side.
- 4ee28ef: world state from recorded IPL groups.
- This commit: docs (architecture, cache format, log).

## 2026-10-02 12:10 — vf +0x210 translated; static bounds store slots from the game files

- **Mover (vf +0x210 0x1b49250):** pp_mover added to the snapshot fetch (gta_ew_session.py PER_CALL); after 2
  rounds every call returns. Executed set 270 -> 522 instructions, 7 functions; 0xc15d50 is bound to
  `animAfterMover` and patched to `ret` in the tracer's exe. `--lifted` on the 08:52 ew_* recordings: 753 / 569 /
  534 / 1,032 / 1,254 calls, all equal.
- **Cache swap 11:30:** world, drawables, textures, collision, peds, vehmodels from the story-mode import (peds and
  vehmodels index drawables.tsc; tse_game failed for a minute until they followed). gta_rays on it: rays1 795/810
  within 1 mm, rays2 1,563/1,600, rays3 390/404; vespucci#207 now hits base dt1_20_0 (engine 45 m, GTA 53 m;
  dt1_20_0 is in neither dump).
- **Store slots:** title update images.meta's RPF_FILE_PRE_INSTALL items, its other items, then the DLC-mounted
  RPFs in reverse mount order, each RPF's .ybn entries in TOC order, first occurrence of a name: 8,711 of 8,711 slots
  in both dumps. The 821 run-time slots (bit 13) are not derived yet; 29 hold one shared non-bound object.

## 2026-10-02 13:20 — interiors, entity matrices (fn_fec600), static bounds margin

- **Interior collision (ecc21c17, cache swap 12:55):** the interior ybns of the 222 MLO instances in the region
  (384) at their instances. rays1 2 hit/miss disagreements (pillbox#137, vespucci#129), 796/810 within 1 mm, max
  1.4 cm (was 9.52 m: vespucci#207); rays2 1 (a parked vehicle), 1,564/1,601, p99 4.1 mm (hawick#122 fixed); rays3
  unchanged. Misses located with `gta_ew_session.py --dumps` and `level_at.py`.
- **canals#258:** GTA hits the trunk of `prop_palm_fan_03_c` 0.7 m nearer than the engine; GTA's instance matrix is
  upright (z axis 0, 0, 1). `fn_fec600` builds entity matrices: upright with heading `acosf(w) * (z < 0 ? 2 : -2)`
  unless the archetype is animated (`+0x50` bit 1 = ytyp flag 0x200, with a clip dictionary), |x| or |y| > 0.05, or
  CEntityDef flag 1 with x or y nonzero; otherwise the conjugate's rotation. Checked on 1,763 instances of the four
  12:11 dumps (1,427 upright). The cache now stores the raw CEntityDef rotation and flags2 bit 2.
- **u-13_-4 (rays3, 4 GTA-only hits):** the ground there is `bh1_rd_5.ybn`, whose box ends at x -1112.7, outside the
  region (x >= -1100). Entities had the 60 m margin, static bounds none; static bounds now use the margin, as the
  Phase 1 extraction did.
- **Archetype bound flags:** `fn_132e3e0` (CBaseModelInfo vf 20) assigns the phArchetype type/include flags
  (bounds.md); the engine's untyped-prop rule is not yet replaced by it.
- **gta-host's "hole" (x 105-140, y -845..-825):** inside the closed shell of dt1_12_0 (walls on four sides, roof
  72.6 m); no floor inside, as in GTA.

## 2026-10-02 15:10 — MoVE evaluator (gta_mv_network), sync_strafe_armed

- **Routing (f21e3c45, 23 sessions 239,530 checks / 192 mismatches, 17 sessions at 0):** the player's CMovePed is
  the first mv_motionnet that takes a player pedmotion; a pedmotion helper is the player's between the player's
  CMovePed taking it and taking another; outside that, a helper address is a task's again unless CTaskMotionPed code
  (0x1910000-0x1920000) sends; a helper holds the network player it creates from the creation on; bindings are
  deduplicated per (network player, creation).
- **Clip set flags (b48aed06):** clip sets carry `moveNetworkFlags` (clip_sets.ymt); binding one sets them in the
  network player, no code sends them (`UseAdditives` 0x34cb64ce is not in the binary). sync_strafe_armed 4904:
  taskaimgunonfoot's `default` is bound to b89fc21d (flags 27523361 34cb64ce 3ae3c1c0 00b72577), so its breathing
  machine 1d666d64 takes 8910050f -> b1f54320 (walk_additive_* x4, breathe_walking/running/stand_add); synchronizer
  pre-phases match GTA from 4904. Whether a rebind clears the old set's flags is not observed yet.
- **GTA's second pass:** while aiming (sync_strafe_armed 4905-5324) GTA runs every player synchronizer twice a frame,
  the second pass at dt 0 after the tasks; outside it, new syncs start in a dt-0 pass only at 4786 and 4904. The
  5325 onfoothuman insert (same code path as 4786, 0x19093c4) gets no dt-0 pass: its new syncs start at 5326 with
  dt. Settling on every frame 4905-5324, or not at 5325, leaves the mismatches at 62-64; not the cause.
- **5326 (first output mismatch, 70abe2b4):** GTA's new transition sync d5d4308 holds the new onfoothuman's 7 walk
  targets plus the leaving strafing network's walk_bwd_-135 and moves walk (2.1 s) to 0.24684; ours (10 targets:
  nodes 274/275/251 too, no walk_bwd) moves it to 0.6416, into its 70abe2b4 window. Open: the transition sync's
  membership across a sub-network swap.
- **Tools:** `mrftool clipsets` prints the flags; `gta_mv_network trace` prints every frame line; `mvsync_cmp.py`
  pairs by clip duration (mvsync_rec names clips by duration) and skips GTA's second pass. Other armed peds' syncs
  (d5d4a88/d5d3f88/d5d4988: stand_intro_turn0r, wstart_l_-90, unholster) stay in mvsync_rec's output.

## 2026-10-02: MoVE transition modifiers, sync count, tag gate (gta_mv_network 13 -> 2 mismatches)

- **Modifiers (dd50e3cd):** 0x1fcda90 passes `(flags>>24)&7` to 0x1fce350, which makes an easing object (vtable
  0x27237b0, evaluate 0x1d3dab0): SlowInSlowOut (1-cos pi t)/2, SlowOut sin(pi t/2), SlowIn 1-cos(pi t/2), None
  linear. The blend weight itself advances linearly at 1/duration (0x22df990); the curve is used in the pose only.
  13 -> 13 sync, curve in tag weights gives 10 more.
- **Transition-sync count (f531956b):** a side counts 1 + the inlined machines from its state's root down the
  fallbacks (2 for a9696a25/279eb820/2ff5e9c0, 3 for pedmotion 09a5b381). 13 -> 9.
- **Leaving into sub-networks (f531956b):** onfootaiming inside 09a5b381 starts no e292ccf1 -> 9b3c998d at
  sync_strafe_armed 5332 while its state is being left. 9 -> 3.
- **Tag gate (c893885c):** a timed layer's tag weight is (1 + inlined chain) * tPrev, 0 s layers 1; replaces the
  first-update silent rule. sync_run_stop 1315 and gate_terrain 3395 now match. Tried and worse: no state-machine
  restart (163), restart except under Blend/BlendN (136), plain tPrev with 0 s layers at 0 (29). 3 -> 2.
- **Open:** sync_terrain 6627 (1c2b5199 want 1 got 0). Our phases equal GTA's to 1e-6 (d5d4708/d5d4308/d5d4788).
  The only left heel crossed in that update is walk_turn_l4 c2f7f36c at 0.4225 (window 0.41230..0.42358) on node
  251: BlendN 250 gate 0.0317 x layer a9696a25 (entered 6624, 0.5 s) 2 x tPrev 0.0638 = 0.0040; GTA must weigh it
  >= 0.01 (the plain gate would). walk_turn_l3 (0.425) and walk (0.4225) are not crossed. The path is a9696a25 ->
  BlendN 277 / inlined 8b9141b9 (171) -> BlendN 250; gate_terrain 3395 needs the 2 x tPrev on its path.

## 2026-10-02 16:31: GTA on-foot walk in tse_game (claimed)

- tse_game does not walk the player on foot (StandInPed only collides a velocity). Pieces: the motion tasks'
  network calls (CTaskHumanLocomotion vtable .rdata 0x26da400: +0xa0 0x1908ef0, +0xa8 0x1908690, +0xb0 0x190ca90,
  +0x118 0x19063f0; CTaskMotionPed vtable 0x26da780: +0xa0 0x1911e30, +0xa8 0x1911620, +0xb0 0x1911da0, +0xf0
  0x1910a20, +0x118 0x19112a0), the MoVE pose -> motion tree, the mover delta -> velocity/heading (already in the
  ProcessPhysics translation: 0x18f2590, 0x18eff30).
- The network calls by function (sync_walk_stop + sync_terrain, return addresses at image base 0x6ffff6bf0000):
  0x190ca90 sets 10 flags and 2 floats every frame, 0x19063f0 reads 19 output flags, 0x190afe0/0x190a8c0/0x190bd80
  the state floats, 0x1909960/0x190bab0/0x190a7c0/0x190ae90 the triggers; CTaskMotionPed 0x1910a20, 0x1911620,
  0x1911da0 (flags), 0x1913a30 (floats), 0x1913500/0x1917d80/0x191d7d0 (requests).
- Plan: lift the nine methods (lift.py --executed from tse_ped_dump_trace traces), MoVE helper calls (0x162d430
  SetFlag, 0x162d380 SetFloat, 0x1630be0 SetBool, 0x1615400 trigger, 0x16156b0 GetFlag, 0x16157e0 GetFloat, 0x162d2c0
  SetClip, ...) as host calls: the original in the dump tests, gta::mv_network in tse_game.
- `gta-re/hook/specs/pedtask.spec` (the nine hooks, player only); the ew session (gta5b, 16:40) re-recorded
  ew_{walk_stop,run_stop,sprint_stop,turns,terrain} with it, dump and held captures. 0x190ca90 alone: 437
  instructions executed in walk_stop, lift of 10 functions (190ca90 1907640 162d430 1b5f3d0 1bb0 162d2c0 15f0d0
  15f340 1fc2c70 1fcfa70).

## 2026-10-02 20:00: motion-task translations, first checks

- ew_* re-recorded 18:26 (gta5b) with mvparams.spec added, so each task call carries its MoVE helper calls.
- Snapshot fetch: tl_pre hung on the physics-level object list (0x1ec60ba, next index at entry +0x18): an entry on
  a zero-filled missing page links to entry 0, which loops without faulting. The tracer's hang limit is now 100 ms
  per native call (setitimer), so a fetch round takes minutes, not an hour. The fetch runs 4 tracers (lead 18:16).
- 0x701cb0 (via the CControl getter 0x4f0c30) asks an object of another module ([img+0x3e0c630], vtable outside
  the image, not in the memory dump); ped_dump_trace patches it to false as the vehicle/traffic tests do.
- `engine/src/ped/motion_task.{h,cpp}`, `190ca90.inc`: one translation, entries 0x190ca90 (loco post), 0x19063f0
  (loco signals), 0x1911620/0x1911da0/0x1910a20/0x19112a0 (motion ped pre/post/+0xf0/signals), 34 functions. Host
  calls: SetFloat/SetFlag/SetBool/SendTrigger/GetFlag/GetFloat/SetClip/SetClipSet (0x1630a50; its network-player
  setter 0x15d7850 is protected code), camera heading/pitch, rand.
- ped_dump_trace `--answers`: the recorded mv_* calls inside the task call answer GetFlag/GetFloat and check every
  helper call (hook, helper, id, value), for the original (exe helpers patched) and the translation. Without it the
  dump's network memory is the snapshot's: tl_signals' +0x2cc differed on every pad; with it the original matches
  the recording on all 751 walk_stop calls. `--translation`: the per-call run takes the translation, so its post
  dumps compare it with the game.
- First numbers (walk_stop, snapshot round 5): tl_post --answers --translation 751/751 returned, post task and crt
  0 words differ, every helper call as recorded. tl_signals 745/751, 6 unreached 0x190646b (a path the traces
  without answers missed; traces re-run with --answers). --lifted without answers: tl_post 2,538 equal / 0 differ,
  tl_signals 2,008 / 0 on four pads.
- GetFlag/GetFloat are recorded only for the loco helper (mvparams.spec callers 0x1906000-0x1910000), so the motion
  ped methods' GetFlag answers are missing; next recording adds them.

## 2026-10-02 21:30: motion-task translations verified on the five ew pads

- Traces re-run with `--answers` (the host-side helper code no longer single-stepped: NoStep guard in the MSABI
  shims), tm_post re-traced on snapshot round 8 (29,095 pages; round 6 lacked the CControl page, 0x1355400
  faulted). Lift: 12,845 executed RVAs, three new far sites (0x1927, 0x13cc7b, 0x13cce3).
- `--answers --translation` (translation against the recording, every MoVE helper call checked): tl_post 3,090
  returned calls, tl_signals 3,100, tm_pre 4,014, tm_post 4,014, tm_f0 3,882, tm_signals 3,124; 0 words differ.
  tm_f0 stops in 85 calls on SetFlag 0x8988a76a's value, as the original does (+0x128 differs from the recording
  by 1 ulp: a per-frame global not dumped). tl_post faults at 0x240623 in 8 calls in the original too.
- `--lifted --answers` (translation against the original on the same state): 21,318 calls, 21,218 equal, 0 differ,
  100 where the original faulted.
- Use after GOAL 20:25: the player's ground movement is MSM2's, so these serve GTA's ambient peds and the host's
  Trevor. FSMs (0x1908ef0, 0x1911e30) and tl_pre (0x1908690) are not lifted.

## 2026-10-02 21:45: row 14, MSM2 cloth located

- Cloth data: model section 0xEFD92E68 holds a Havok TAG0 tagfile (SDKV 20200200; DATA, TYPE {TPTR, TST1, TNA1,
  FST1, TBDY, THSH, TPAD}, INDX {ITEM, PTCH}). In the base suit that section is hknp ragdoll data only; hcl types
  appear in 21 of the 103 hero suit models (scan: data/scratch/engine-world/cloth/scan.py, hcltypes.txt).
- hcl types over the 21 (count of suits): Simulate, MoveParticles, ObjectSpaceSkinPN (19), SimpleMeshBoneDeform
  (20), BoneSpaceSkin(PN) (2), MeshBoneDeform (1); constraint sets StandardLinkMx, StretchLinkMx, LocalRange (21),
  BendStiffnessMx (19), VolumeMx (14), BonePlanes (5), BendLinkMx (2), CompressibleLinkMx, AntiPinch, Volume (1);
  collidables capsule (21), tapered capsule (16), convex (3), plane (1); virtual collision points data (21).
- Vtables (RTTI): hclSimulateOperator 0x8a9b0a0, hclObjectSpaceSkinPNOperator 0x8aa2f78, hclMoveParticlesOperator
  0x8aac740, hclSimpleMeshBoneDeformOperator 0x8aa9e90, hclStandardLinkConstraintSetMx 0x8aaac20,
  hclLocalRangeConstraintSet 0x8aa7298, hclWorld 0x8aacea0, hclFullClothTask 0x8aaf3d0 (vf1 0x461ef40).
- Frame: 0x2bdec70 (PhysicsSystem, this +0x277d8 the hclWorld) runs 0x2be2290, 0x2be1250 (per cloth instance the
  previous frame's anim joint QST, 0x2bdd210 "ComputePrevFrameAnimJointQstFromHavokCloth"), 0x2be1700, 0x2bdfea0,
  then 0x2bdbb00(sys+0x27228, world, dt = max(a*b, 1/60), ..): 0x454e660 sets the step up and 0x144799b90 submits
  it as Havok tasks ("TtCloth"). Reached from 0x2c08310 < 0x2af6620 < 0x2af6590 < 0x322dfa0.

## 2026-10-02 22:40: row 14, MSM2's cloth step lifted (msm2::hcl), equal to the exe on all 21 suits

- tests/cloth/cloth_oracle loads a suit's cloth tagfile (msm2::havok::Tagfile), builds an hclWorld (ctor 0x454bf50,
  cinfo {1,1}), per cloth data createInstance 0x4552570, an Insomniac transform set (vtable 0x5d4f400, bind pose
  under a moving root), ModelClothInstantiationUtil (vtable 0x5d4f188) through instantiate 0x454b1d0,
  addClothInstance 0x454d750, setActive 0x4554670, then per 1/60 s hclWorld::step 0x454e660 and the tasks' process
  (Full 0x461f0a0, Pre 0x46202b0, Post 0x46200a0 last, Branch 0x461fbe0). Host: heap, hkMemoryAllocator vcalls,
  task queue 0x4798570, system clock 0x47c5140/0x47c5150 (0 ticks, 10 MHz), TEB/TLS/hkThread with a 64 MB lifo.
- re/cloth/run.sh trace: executed RVAs of 8 frames per suit -> data/cloth/traces; re/cloth/lift.sh lifts them
  (--rdata-global: every .rdata/.data address through G(rva)) into port/cloth/hcl.inc (99k lines).
- msm2::loadImage (port/image): Spider-Man2.exe .rdata..end read into host memory, DIR64 relocations applied to the
  new base; the lifted cloth runs on it, independent of the exe's mapped image.
- re/cloth/run.sh lifted: exe world and lifted world stepped side by side, every instance buffer's positions (+0x18)
  and normals (+0x40) compared bitwise each frame: 21/21 suits identical over 300 frames, 37.6M floats compared;
  dt*1.0001 on the lifted side mismatches at frame 0.
- lift.py: image-relative switch tables (mov r32,[base+i*4+tb]; add r,base; jmp r), labels only for executed jumps.
- Insomniac glue found (not ported): per frame 0x2be1250 -> 0x2be2560(record, modelInst, root): for each transform
  k, joint j = remap[k] from model section 0x5A39FAB7 ({u16 n, u16 812, ...} header of n*16 bytes, then u16 joint
  per transform), transform = rows-normalized(jointMatrix[j] (modelInst +0xd8) * root), translation minus
  0x4554c50(instance), then 0x4555340(set) (the inverse transposes). Setup 0x2bdc220 shares a transform set
  between cloth datas with the same transform set name, util args {inst, ?, 1, 3x4 at +0x20, +0x68}.

## 2026-10-03 01:00: row 14, Insomniac's cloth glue lifted; msm2::cloth::Rig; the first cloth take

- msm2::cloth::Rig (port/include/msm2/cloth.h, port/cloth/rig.cpp): the hclWorld and Insomniac's cloth record, model
  instance, model and skeleton around a suit's cloth, built as the setup 0x2bdc220 does, stepped per frame like
  0x2bdec70: pre-step 0x2be1250 (root, origins, transform fill 0x2be2560, teleport), gravity 0x2be1700, hclWorld
  step and its tasks, post-step 0x2be1920 (the cloth joints back into the model instance's joint matrices). Calls
  are a table, msm2::hcl's (lifted) or the exe's (cloth_oracle). Layouts: docs/re/cloth.md.
- cloth_oracle on the rig: Peter, lifted == exe over 300 frames, joint matrices and every instance buffer
  (9.58M floats). An experiment copying instance buffers, transform sets and record values from the exe rig into
  the lifted one at frame 100 mismatched right after (joint 869 by 0.04): the simulation keeps more state (deeper
  in the instance), so a take that starts after the cloth exists can't be replayed bitwise from mid-take.
- dev/cloth-arachknight1 (msm2-harness, high_swings, Peter in Arachknight): two cloth records per frame (the cape,
  and another character's model 3 km away), one world step per frame. The cape's record: teleport 4.0 (2 m), flags
  0x02, gravity (-0, -9.8, -0) along the root joint 0xb11bab9 (set through 0x2bdf650 by HeroClothGravityManager),
  constant over 3395 frames. The hero's model instance reads its lists from pool [.data 0xc0bd450] (+0x94 0x0513).
- tests/cloth/take.{h,cpp}: the hero's cloth record of a take (matched to a suit by its joint remap dump);
  cloth_take checks the pre-step's transform set and inverse transposes bitwise per frame and reports the rig's
  simulated distance from MSM2's cape; cloth_oracle --take replays a take's joints, roots and dt (exe vs lifted,
  and traces for the lift).

## 2026-10-03 03:00: row 14, the frame 0x2bdec70 lifted whole; run-to-run determinism

- The rig now runs Insomniac's frame 0x2bdec70 and the setup 0x2bdc220 as lifted whole functions, with real record
  bitsets (three levels; 0x312af80 walks +0/+8/+0x10), the pool's handle map stub (one record: insert keeps the
  index, find returns it), and the model's meshes, looks and per-mesh lists (0x2afe8b0). Before the map stub
  0x2be0980 found no record, so no instance was ever activated and the frame ran 0 tasks.
- lift.py: vbroadcastss xmm (the setup at 0x2bdcb66).
- Coverage: 3 extend rounds (21 suits at 600 frames and the take, each run directly, ~1.4 s) until no new
  instruction. cloth_oracle --lifted: 21 suits identical over 3600 frames; dev/cloth-arachknight1 identical over
  3394 frames in 25 of 25 runs. cloth_take: 3393 checks, 0 mismatches (the 44 transforms the step keeps, bitwise);
  the 121 simulated transforms at most 1.94 m from MSM2's (model space; a cape about 1 m long).
- Run-to-run: before, about 1 take run in 10 mismatched by one ulp (frames 6, 28, 39, 88), and even matching runs
  fell into two result classes. The class followed bit 30 of the heap's address exactly (22 runs); not the stack
  offset, not stale allocation bytes, not mmap or brk shifts. A load check in a scratch build of hcl.inc found it:
  0x46d6ef0 reads an hclConvexGeometryShape's +0x20 (an hkArray pointer into the tagfile data) as a sphere centre.
  Fix: havok::Tagfile maps its DATA chunk at a 4 GB boundary (POSIX mmap, Win32 VirtualAlloc for the plugin).
- The cape still differs (0.3-1.4 m). The IgWindAction's apply 0x2bd75e0 is never reached in our replay; hook
  cl_wind (spec 6d6a0e7d) records its caller in game with dev/cloth-arachknight2.

## 2026-10-03 11:35: Codex resume, row 14 creation and loader correction

- Resumed preserved commits, re-oriented from the handoff and clean worktree, and queued them through merge.sh.
  HeroWindUpdate original-exe oracle: 5,273,907 checks / 0 mismatches (200k cases, 700,045 frames); log
  data/scratch/engine-world/cloth2/hero_wind.log. Rig now accepts the model's Config and recorded gravity/wind.
- dev/cloth-arachknight2 has 5025 hero fills starting at frame 2619 and 15099 hero wind apply calls, all sources
  disabled. Creation config is 88 08 01 00 00 00 80 40, not the old hardcoded zero flags. Warm-up runs 8+1 tasks
  on the first frame. Captured/lifted its QST and worker-wait paths (the host tasks already complete synchronously).
- Published d49b0b43: warm-up lift exact on 21/21 suits x3600 frames plus both complete takes, 3394 and 5025
  frames. data/scratch/engine-world/cloth2/warmup_suite2.log. Takes' kept transforms pass 3393/5024 checks;
  simulated cape still diagnostic: take2 first step 0.0656 m, worst 1.5740 m. Full-set row remains unverified.
  Scoped cloth_take to the pinned set; explicit --take is used for dev captures. No automatic dev directory scan.
- Correction to the 03:00 heap conclusion: TAG0 serialized shape/operator/constraint discriminants are zero.
  MSM2 reflection's post-load callbacks restore them (Capsule 4527260->2, Convex 4528690->9, etc). Our loader
  skipped these, so convex/capsules entered the sphere collision path and array pointers became floats. The 4GB
  alignment hid our loader error; it was not evidence that MSM2's cloth depends on heap addresses.
- Queued 23 exact cloth post-load callbacks, base before derived, with a whole-object original-exe oracle over
  all 21 suit tagfiles. Removed the mmap/VirtualAlloc 4GB workaround in that commit. This changes the runtime
  paths: new original traces + relift + full suit/take comparison are required before an accuracy claim.
- No game locks taken or render produced. Renderer API now wants cloth applied to entity matrices before
  inverseBind*entity; own Rig already writes caller matrices in the model's skeleton order.

## 2026-10-03 12:18: consolidated anim-blend, corrected cloth matched from creation

- Continued the clean inherited engine-world worktree as anim-blend; no former worker restarted.
- Finish-load oracle 5825 whole-object checks/0 across the 21 suit tagfiles. Retraced original execution
  after restoring kinds, relifted, then extended the later collision branch at 0x460bf7b. Published 677c3f2c
  passes all 21 suits x3600 frames and both full takes (3394/5025 frames), original == lifted bitwise.
  Evidence data/scratch/engine-world/cloth2/{finish_oracle.log,finish_suite.log}.
- Strengthened cloth_take to compare ALL output transform matrices bitwise, including the simulated cape.
  Published 6b4eff9a: dev/cloth-arachknight2 from load/creation, 10048 checks/0 over 5024 steps; all 44 kept
  and 121 simulated matrices match. Config/warm-up, roots/joints, gravity and wind come from that recording.
  This closes the prior 0.3-1.9 m cape error on the creation take; restoring serialized types fixed it.
- Older dev/cloth-arachknight1 starts mid-simulation and remains a strict failure: 6786 checks/3393 whole-set
  mismatches, kept transforms exact, simulated distance at most 1.2418 m. Starting from its first posed frame
  lacks the simulation history; no output mask or invented initial state hides that failure.
  Evidence data/scratch/engine-world/cloth2/strict_cloth-arachknight{1,2}.log.
- Rig writes entity matrices in the chosen model skeleton order. Next: feed native poses to Rig, apply cloth
  before inverseBind*entity in the renderer, and capture other cloth suits from creation. No render/game lock
  or Feel acceptance claimed. Pinned full set has no cloth creation capture.

## 2026-10-03 15:15 — owned cloth program data, no executable at runtime

- Consolidated anim-blend continued the clean engine-world branch. Static inventory of46 existing traces
  found33972 executed instructions and192 RIP data addresses; instrumented full suit/take execution observed
 194 spans/1739 bytes, including vtable slots and string comparisons. The image-backed diagnostic remained
  bitwise identical over all21 suits x3600 frames and both full takes3394/5025.
- 87e0a628 replaces the executable-data image with220 owned entries/5683 bytes: numeric constants and masks,
  function RVAs for translated vtable dispatch, state/profiler strings and mutable timing/TLS/monitor values.
  Allocator indirection resolves to the existing host heap adapter. Reflected container types remain identities
  used only by the existing owned lookup. re/cloth/program.py derives tables from translated RIP operands and
  known tagfile types; lift.sh regenerates them with the translation. Unknown program-data addresses abort.
- Removed setImage/imageAddr from the cloth API. Calls::address resolves each known vtable RVA; lifted()
  supplies owned tables and the native oracle alone supplies executable addresses. The program tables contain
  symbolic code RVAs, not executable pointers; no executable or executable section is read by the runtime.
- Published87e0a628 Linux/all-target and Windows plugin headcheck PASS. Existing native cloth_oracle
  passes all21 suits x3600 frames plus both full takes bitwise. Strict cloth_take on dev/cloth-arachknight2
  from creation remains10048 checks/0 over5024 steps (all44 kept +121 simulated matrices). strace openat
  confirms zero Spider-Man2.exe opens during that replay. Deterministic metadata regeneration matches.
  Logs data/scratch/engine-world/cloth-metadata/owned-{headcheck,suite,take,openat}.log.
- Native pose/cloth/render part-joint transfer remains unhosted. No game session, textured frame or Feel
  claim; the mid-simulation take still lacks its initial history. Other suits need creation captures.
