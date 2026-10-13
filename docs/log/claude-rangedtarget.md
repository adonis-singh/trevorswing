# claude-rangedtarget log

Owner: claude-rangedtarget (Claude), worktree data/worktrees/claude-rangedtarget (branch claude-rangedtarget), scratch
data/scratch/claude-rangedtarget. Task: port MSM2's hero ranged targeting (HeroRangedTargetProcessor, Collider, Resolver) with
exe oracles. Recon: docs/re/ranged-target.md. Port: port/rangedtarget/, port/include/msm2/ranged_target.h. Oracles: tests/rangedtarget/
(build: `tools/configure.sh $PWD; cmake --build build --target <name> -- -j 8`; run with `ulimit -c 0; build/tests/rangedtarget/<name> [cases] [seed]`).
The mutants are applied by data/scratch/claude-rangedtarget/mutate.sh (not committed): it edits one line, rebuilds, runs 300,000 cases
and expects a nonzero exit.

## Handoff

State at the last commit (10-11): nine processor functions and two helper tables ported, each with an oracle that runs the original from
Spider-Man2.exe next to the port (mapped at 0x140000000, MSM2 calls stubbed with logging stubs, the port's `rt::Engine` answering from the same
fake objects) and compares the byte image / outputs / call logs. Every oracle: 1,000,000 cases x 2 independent seeds, 0 mismatches
(`ulimit -c 0; build/tests/rangedtarget/<name> 1000000 <seed>`).

| Function | RVA | Port | Oracle | Checks per 1M cases | Mismatches | Mutants caught |
|---|---|---|---|---|---|---|
| occlusion pass | 0x10e5eb0 | occlusion.cpp | rangedtarget_occlusion_oracle | 2,000,000 (image + call log) | 0 | 10 / 10 |
| view projection | 0x10e3380 | pick.cpp | rangedtarget_pick_oracle | 4,000,000 | 0 | 1 / 1 |
| collider slot lookup | 0x10d2f20 | pick.cpp | rangedtarget_pick_oracle | 2,000,000 | 0 | 1 / 1 |
| per-action config entry | 0x10e11a0 | pick.cpp | rangedtarget_pick_oracle | 1,000,000 | 0 | 3 / 3 |
| best entry of the query list | 0x10e1020 | pick.cpp | rangedtarget_pick_oracle | 3,000,000 (image, out, log) | 0 | 5 / 5 |
| general score callback | 0x10e0190 | score.cpp | rangedtarget_score_oracle | 1,400,000 per 700,000 cases | 0 | 18 / 18 real (+2 equivalent) |
| aim-mode score callback | 0x10e0c40 | score.cpp | rangedtarget_score_oracle | 600,000 per 300,000 cases | 0 | covered by the same run |
| candidate pick-type mask | 0x10dd420 | types.cpp | rangedtarget_types_oracle | 2,000,000 (mask + call log) | 0 | 5 / 5 real (+2 equivalent) |
| stick turn | 0x10d9780 | stick.cpp | rangedtarget_stick_oracle | 3,000,000 | 0 | 5 / 6 real (see log) |
| angle confidence | 0x10dd170 | regions.cpp | rangedtarget_regions_oracle | 1,000,000 | 0 | 5 / 5 real (+2 equivalent) |
| angle regions | 0x10dd840 | regions.cpp | rangedtarget_regions_oracle | 2,000,000 | 0 | (same run) |
| pick setups (stick / directed / latched stick / narrow) | 0x10e2110 / 0x10e24e0 / 0x10e28a0 / 0x10e2c10 | setup.cpp | rangedtarget_setup_oracle | ~2,000,000 each per 4M cases (record bytes + return) | 0 | 12 / 12 |
| aim view line | 0x10e34c0 | aim_view.cpp | rangedtarget_aim_view_oracle | 2.2M per 2.2M cases (record + return + image) | 0 | 5 / 6 real (+1 equivalent) |
| aim-view pick setup | 0x10e1f90 | aim_view.cpp | rangedtarget_aim_view_oracle | 2.2M | 0 | (same run) |
| aim-view score callback | 0x10dfbc0 | score.cpp | rangedtarget_score_oracle | 2.0M per 1.0M aim-view cases (score, flag, the rewritten record) | 0 | 31 / 31 real (+8 comparison-only operand orders, equivalent) |
| setup toward a target | 0x10e2f40 | setup.cpp | rangedtarget_setup_oracle | 2.0M per 1.0M cases (record, return, processor, call log) | 0 | 16 / 16 real (+1 equivalent) |
| pick by setup (switch) | 0x10d8bf0 | pick.cpp | rangedtarget_pick_setup_oracle | 4.0M per 1.0M cases (record, out words, return, processor, call log); setups, best entry and callbacks run for real | 0 | 14 / 14 |
| per-type pick driver | 0x10da470 | driver.cpp | rangedtarget_pick_driver_oracle | 2.0M per 1.0M cases (processor + call log), 2 seeds; mode 2 (0x10e1bd0) not ported | 0 | 40 / 40 real (+5 equivalent, see below) |
| traversal strike pick | 0x10dce10 | stage9.cpp | rangedtarget_pick_tail_oracle | 2.0M per 1.0M cases (processor + call log), 2 seeds | 0 | 12 / 12 |
| takedown pick | 0x10dc620 | stage9.cpp | rangedtarget_pick_tail_oracle | 2.0M per 1.0M cases, 2 seeds; aim mode 1 (0x10e1bd0) not ported | 0 | 5 / 5 |
| thrown-object pick | 0x10dc6d0 | thrown.cpp | rangedtarget_pick_thrown_oracle | 2.0M per 1.0M cases (processor + call log), 2 seeds | 0 | 63 / 63 real (+1 equivalent) |
| stage 9 (all picks, slide and clear) | 0x10e4e90 | stage9.cpp | rangedtarget_pick_all_oracle | 2.0M per 1.0M cases (processor + call log), 2 seeds; aim modes 1 / 2 not ported | 0 | 13 / 13 real (+2 equivalent: order of independent picks) |
| collider slot open | 0x10d2330 | requests.cpp | rangedtarget_requests_oracle | ~4.7M per 2.6M cases (images, return, log, map) | 0 | 6 / 8 (+1 equivalent) |
| stage 6 collider requests | 0x10e38c0 | requests.cpp | rangedtarget_requests_oracle | ~3.1M per 2.6M cases | 0 | (same run) |
| candidate add | 0x10d8de0 | candidates.cpp | rangedtarget_candidates_oracle | 3.0M per 1.0M cases (processor image, handle map, call log), 3 seeds | 0 | 6 / 6 (shared with stage 2) |
| stage 2: candidate gathering | 0x10e72b0 | candidates.cpp | rangedtarget_candidates_oracle | 3.0M per 1.0M cases, 3 seeds | 0 | (same run) |
| stage 8: bias records | 0x10e43e0 | biases.cpp | rangedtarget_biases_oracle | 2.0M per 1.0M cases (image, call log), 2 seeds | 0 | 4 / 4 |
| stage 7: screen projection and candidate visibility | 0x10e7760 | screen.cpp | rangedtarget_screen_oracle | 2.0M per 1.0M cases (image, call log), 2 seeds | 0 | 3 / 3 |

NOT ported (no code, nothing checked), in pipeline order (updated 10-12, round four; the pipeline is `0x10d99a0`, then, when +0x9fda bit 3 is clear, the reset path that
clears everything and returns, else `0x10e80e0, 0x10e72b0, 0x10e3bd0, 0x10e5140, 0x10e6730, 0x10e38c0, 0x10e7760, 0x10e43e0, 0x10e4e90` all with (processor, dt), then the hand-off of +0x78):
1. Stage 1 `0x10d99a0` (0x86a): read completely (round four, Hex-Rays and asm), not ported. It is the gather: ~22 engine reads (hero / camera objects behind the HeroPointerCache
   at processor +0x48: vtable calls on the hero (vf 0x80 matrix, 0xb8, 0xf0 camera id), on the button manager (0x70 held), on the hero state machine (ClassInfo_IsA, State_TimeInState),
   0x1411389b0, 0x141047c70, 0x141048650, 0x142ce9b60, 0x142c97530, 0x143362cb0, 0x1405e100 ...) all stored into +0x9ec0 .. +0x9fd9. Oracle: fake objects with fake vtables.
2. Stage 1b `0x10e80e0` (0xbda): never read. It runs right after stage 1 on every enabled frame (the log's earlier tables missed it: the recon only listed it for the disabled case).
3. Stage 3 `0x10e3bd0` (0x70f): read (Hex-Rays, broken in places; use the asm). Stick state machine: StickWorldDirection 0x144e060 (13 arguments), the hold timer object at +0x9fe0 (0x3676910
   set state, 0x3676890 time in state, doubles), button holds 0x1056340 (kWebStrike 0x775e96e1, kUseGadget 0x9d43c80f), three calls to the ported 0x10d9780 (stick turn), the aim-target actor
   (0x28a8970 / 0x378800 at +0x9fa0 + ..). Not ported.
4. Stage 4 `0x10e5140` (0x8f3): read (Ghidra). Engine calls: 0x14348a6b0 (a config value pair by two hashes 0x5404c1eb / 0x2303f17d from [cache+0x70]+0x50 into +0xa070 and a sign), RotateAxisAngle,
   RotateVector (quaternion +0x9f40), Normalize, NegElevation, the ported Project (0x10e3380), the world line cast 0x30d4650(out, from, to, hero point, +0x9ed0) over 100 m, 0x14055a600.
   Writes the view basis +0xa074 .. +0xa0e8 and the aim point. Not ported.
5. Stage 5 `0x10e6730` (0xb7c) + `0x10e8cf0` (0x523): not read this round. Valid pick types per candidate (+0x21b0), sub-locations (joints, Anim_JointMatrix) into the query list.
6. The reset path of 0x10e5a40 (bit 3 of +0x9fda clear; read, plain memsets and slides, plus 0x28a8970(+0x78) and 0xa96b90(actor, 6)) and the hand-off of +0x78 through the aim manager
   (0x1048510); 0x10e5a40 itself is not ported.
7. Aim-mode machinery: the setup 0x10e1bd0 (installs callback 0x10df5a0, aim manager 0x1045390 / 0x1049170 / 0x1049150 / 0x1047d70), 0x10e1730 (callbacks 0x10de430 / 0x10def60), the aim-mode
   picks 0x10daec0 and 0x10dba30 (the driver, the takedown pick and stage 9 abort with `rt::NotPorted` where the original would reach them); leaf helpers 0x10e0d90 / 0x10e1450 / 0x10e1550 / 0x10e3a70.
8. The collider / resolver (16 functions other than 0x10d2f20 / 0x10d2330 / 0x10e38c0) and the aim manager's update 0x1049290 / slot fill 0x10481a0: nothing started.
9. The whole-pipeline oracle (needs 0x10e5a40 and everything above): not started.
Ported and oracled this round: stage 2 (+ the candidate add), stage 7 and stage 8; stage 6 and stage 9 were already done, so the pipeline's ported stages are 2, 6, 7, 8, 9 (and the occlusion
pass): the missing ones are 1, 1b, 3, 4, 5. The host cannot use the pipeline yet.

## 10-11 Occlusion, projection, slot lookup, per-action entry, best pick

- Occlusion 0x10e5eb0 (port/rangedtarget/occlusion.cpp): oracle tests/rangedtarget/occlusion_oracle.cpp, random candidate lists (up to 0x80, a few
  beyond), query points (70 % behind a fake actor, 8 % axis-aligned cases so a lateral offset is exactly zero), occlusion configs; fake
  actors / components behind logging stubs of 0x28a8970 / 0x29bd7b0 / 0xf6cb90 / 0x378800. 100 % of cases compare the whole 0x10040-byte image
  and the call logs. About 83 % of the cases build occluders, 21 % end with a nonzero amount.
  Mutants (all caught): 0.5 -> 1 in the cone ramp's equal-span fallback, `types &= 0xfd` -> 0xfb, `side >= 0` -> `> 0` (both sides; found only after
  adding the axis cases: the first oracle missed it), operand order of `radius * dyc + ay`, 1e30 -> 1e29, `perp + R` -> `perp - R`, `&&` -> `||` in the
  two-side test, `!(sum < 1)` -> `sum > 1`.
  Findings: the original keeps the hero position in registers that the compiler also uses as scratch (a spill slot is overwritten by the
  candidate's x/y); the semantic is the plain one. Two NaN-direction branches: `vucomiss ... je` (the slope falls back to 1e30 for NaN and 0), and
  `vcomiss ... jb` (below or unordered skips) on the height.
- 0x10e3380 / 0x10d2f20 / 0x10e11a0 / 0x10e1020 (port/rangedtarget/pick.cpp, tests/rangedtarget/pick_oracle.cpp): the score callback of a pick is the
  record's first word (a function pointer); the port takes it through `Engine::Score` by value so the same record bytes serve both sides. The dynamic
  array layout of the native config (0x3098730: a pointer, or when negative a 32-bit offset from the array) is reproduced by `DynArrayData`; the oracle
  generates both forms. A stack byte after the score (`[rsp+0x84]`) is only cleared at bit 0 by the original, so only bit 0 is meaningful.
  Mutants (all caught): `jb` -> `<`, `>=` -> `>` on ties, flag latch, 16-bit shift mask, operand order in the projection's w, `== -1` -> `< 0` (needed
  negative indices below the array), `<` -> `<=` on the instance type count, wrong byte (0x15 for 0x14), `int16` -> `uint16` sub-location (needed negative
  sub-location values).

## 10-11 Score callbacks, type mask, stick turn, regions, setups, collider requests

- 0x10e0190 / 0x10e0c40 (score.cpp, score_oracle.cpp): 1,000,000 cases per seed (70 % general, 30 % aim-mode wrapper), ~47 % end in a finite score,
  the rest in each of the processor's rejection constants (the oracle prints how many returned each). Written from the decompilation plus the
  disassembly; the first run found three places where the decompiler's `if (a < b)` hid `jb` taking the unordered case (the occlusion thresholds
  +8 / +0xc and the dot product gate): fixed, then 0 mismatches. Real mutants all caught (flag bit, ordering of NaN branches, operand order of
  sums, the 0.01 gate and the exact-threshold cases needed boundary generators added after the first mutant round), equivalent ones: `excess + max`
  vs `max + excess` (neither operand can be NaN there), `rad * (rad * rad)` vs `(rad * rad) * rad`, `-1.0` lower clamp of a dot that only feeds a
  saturating ramp. The constants (0.01, 57.29578, 0.0174533, 0.25, -0.001 ...) were read from the image bits (rdata 0x52f5ab0 ...).
- 0x10dd420 (types.cpp): the TargetData bits -> pick types; two mutants are equivalent (bit 0 is OR-ed in again at the end).
- 0x10d9780 (stick.cpp): dormant in the shipped image (class flag 0xb222651 is 0); the oracle sets the flag both ways. One mutant (`0 <= elevation` -> `0 <
  elevation` in the first sign choice) survives: it only changes the sign of an exact zero angle; the second choice is caught.
- 0x10dd170 / 0x10dd840 (regions.cpp): the stick-relative confidence / region interpolation; the equal-angle cases use axis-aligned vectors.
- Setups 0x10e2110 / 0x10e24e0 / 0x10e28a0 / 0x10e2c10 (setup.cpp): one shared fill with a small variant table; every record byte is compared.
- Collider requests 0x10d2330 / 0x10e38c0 (requests.cpp): the collider image (0x2bbf0 bytes) is kept as a persistent pair; map tables are per side (the
  original and the port each write their own), the slot allocator is a scripted sequence. Oracle lesson: an index >= 0x80 coming back from the handle map
  reads past the collider (never in the game): the oracle keeps the map values below 0x80.
- Oracle infrastructure: the splitmix seeds of the first oracles produced shifted copies of the same stream (seed 1 and 2 differ by one draw): fixed in
  rt_oracle.h (seeds now independent); all the numbers above are from the fixed version.

## Host interface (what the host must answer once the whole pipeline is ported; and what changes in gta/plugin/src/msm2host)

Today's stand-ins (read, not changed): `webstrike.cpp` `rangedTarget()` picks the nearest enemy ped within 16 m and a 60 degree cone of the camera forward
among the WAM's peds and answers `CollTarget(2)`; `record()` gives the camera forward, the stick amount and the yaw for `0x10ddbd0` (`ProcessorRecord1`);
`wam.cpp` answers `CollTarget` 0, `RangedValue` 0 and `Ranged` false; `ported.cpp` / `aim.cpp` have no aim target (0x10481a0 types 8 / 1).

With the processor and the aim manager ported, the host stops computing a target itself and instead (a) keeps one 0x10040-byte processor image and one
0x2bbf0-byte collider image, (b) runs the pipeline once per frame at the point MSM2 does (the aim manager's update 0x1049290: processor 0x10e5a40, then the
slot fill), and (c) answers the engine calls of the `rt::Engine` interface. The strike's `CollTarget(type)` becomes the aim manager slot of that pick type
(0x10481a0), `ProcessorRecord1` the processor's record (0x10ddbd0), `Ranged` the collider slot's state, `RangedValue` the processor's value for the handle.

Engine calls, by group (all MSM2 addresses; `rt::Engine` names where one exists today):
1. Targets (the 8 halo queries 0x436ac620 and the aim target): for every candidate actor: the actor id / handle (`ActorFromHandle`, `ActorHandle`), its
   position (`ActorPosition`, 0x378800 = the position of its transform), its components (`FindComponent` by ClassInfo, `ComponentFromHandle`): TargetData
   (flags +0x4c: for every GTA ped the host synthesizes kBot | kHeroRangedTarget | kMeleeTarget ... since "every GTA ped is an enemy"), WAMTarget,
   Health (alive), AwarenessTargetability, MoverStandard (`ComponentRadius`: the ped's capsule radius), MeleeInteractable / EnviroInteractBase /
   RangedTargetModifier (`RangedModifierEnabled`) / HeroRangedTargetBiasComponent / SkinManager / TurretBot / MultiTurretBot (absent for a ped),
   HitReactGame (`HitReactAccepts`: true for a ped), InvestigateStimulus (`InvestigateGate`), `ActorAttached` (0x2dbbde0: the ped's vehicle).
2. Sub-locations (stage 5, not ported yet): the joint matrices of a target (Anim_JointMatrix 0x2b15fe0) and its bounds (Entity_WorldBounds 0x39c130).
3. Hero and camera (stage 1, not ported yet): the hero's transform and bounds, the camera's matrix and projection (the 4x4 at camera +0x100 that
   `rt::Project` reads: the host's CameraHero view-projection), mover contact / height (+0x6dc / +0x6e0), the state class (HeroStateRun / WallGrasp /
   WallCrawlEnter via ClassInfo_IsA and State_TimeInState), button holds (kWebStrike 0x775e96e1, kUseGadget 0x9d43c80f and the 8 targeting buttons), the stick
   (StickWorldDirection 0x144e060), the hero's aim mode (+0xa0f4) and aim target (aim manager 0x1047d40 / 0x1047e00).
4. Collision (collider, not ported yet): `Coll_IssueRay` 0x2c006d0 and `Coll_IssueSweep` 0x2c00900 (from the camera / hero to the target's body, joint and head),
   the filter object (0x2bcde70 ... 0x2bd7490), the 100 m world line cast of stage 4 (0x30d4650); results one frame later. The host's `world->sweep` /
   RayHit (GTA's collision) answers them; the collider needs the issue / harvest split MSM2 has (a request now, the answer on the next collider update).
5. Handle map and allocator (`HandleMapFind`, `HandleMapInsert`, `SlotAllocate`: 0x3093b20 / 0x3093350 / 0x312af80): pure data structures; the host can
   run the originals' ports (not ported yet, they are engine containers) or keep them in C++.
6. Config: the loader of `configs/hero/hero_rangedtargetuserconfig.config` (not done).
Third-round additions (the pick half is ported; the candidate half is not): `rt::PickAll(processor, engine)` is stage 9 (0x10e4e90): the host calls it once per frame after
stages 1 .. 8 (not ported) have filled the candidates, queries, bias records and per-frame state, and reads the pick results from the processor image afterwards: result slot of
type t = +0xe3f8 + 0xc t ({handle, candidate index, sub-location}; +0xe494 + 0xc t the previous frame's), the pick record = +0xd898 + 0xe0 t, the thrown-object pick's result
+0xe428, the held target +0xe568 / +0xe56c. New `rt::Engine` calls: `ComponentFromHandle` / `ComponentFlagWords` ([comp + 0x10c] | [comp + 0x108], 0x10dce10),
`ActorBonePosition(actor, joint)` (0x36b0b70), `StickAtAngle(object, base, angle)` (0x14144e4f0, `object` = [processor + 0x10]), `Globals()` (a `rt::PickGlobals`: the exe's debug
globals 0x99e78f0 view cone, 0x99e7970, 0x99e7974, 0xb223088, 0xb22308c, 0xb222651 with the image's values as the struct's defaults: view cone {-0.95, 0.95, -0.95, 0.95}, blend byte 1, override type 1, overrides 0, stick turn flag 0) and, optionally, `Score` (the default runs the ported callbacks by the exe address stored in the pick record's first word).
The pick records and results are the exe's own bytes, so the strike code can read them through the same offsets as MSM2 does.

What changes in the host: delete `HostWebStrike::rangedTarget()` / `record()` and the `kRangedTarget*` constants (webstrike.h), answer the TM / WLF / WLFLocal
envs from the aim manager's slots and the processor's record, and give `HostWam` the real `RangedValue` / `Ranged` / `RangedTargets` (the vault pick's candidates are
`0x10dd760`, the first 32 handles of the processor's candidate list).

## STAND-INs and assumptions in the ports

- None of the ports contains a stand-in: every MSM2 call is an `rt::Engine` virtual answered by the oracle with logging stubs of the same calls; engine objects
  (components, actors) are opaque ids. Assumed (not checked against a recording): the layouts in docs/re/ranged-target.md marked (D) / (S); the processor class flag
  byte 0xb222651 being 0 (it is in the image; a live session could set it); the TargetData bit meanings (from the `kHeroRangedTarget` etc. flags enum).
- Config values are NOT read through `assets::ConfigNode` yet (task step 3): the ports read the native layout from a caller-provided buffer. The oracles fill it
  with random values; the loader that builds that layout from `configs/hero/hero_rangedtargetuserconfig.config` is the next step (5) above.
- Not checked: any run against a recording (no game was started, as instructed); the ported functions are exact against the exe's own code on random inputs only.


## 10-11 (second round) Config loader, aim view

Round goal (lead): a pipeline the host can call for actions 1-5. Done this round: step 1 (config), and from step 2 the aim-view pieces 0x10e34c0 / 0x10e1f90.
NOT done: the rest of step 2 (stages 1-5, 7-9, 0x10e5a40, 0x10d8de0, 0x10e1730 / 0x10e1bd0 / 0x10e2f40, callbacks 0x10dfbc0 / 0x10de430 / 0x10def60 /
0x10df5a0, drivers), step 3 (collider), step 4 (0x1049290) and step 5 (the whole-pipeline oracle): not started beyond the reading below. Nothing in steps 3-5
can be checked before step 2 exists.

- Config (step 1): `port/assets/ranged_target_config.cpp`, `msm2/ranged_target_config.h`: `rt::LoadSelection(archives)` reads
  configs/hero/hero_rangedtargetuserconfig.config through assets::ConfigNode into the native 0x8c8-byte HeroRangedTargetSelection image (arrays as absolute-pointer
  dynamic arrays owned by the SelectionConfig). The layout (191 fields of 25 structs, flags enum values of HeroRangedTargetAction / the bias type flags) is generated from the
  engine's reflection by port/rangedtarget/gen_selection_layout.py into selection_layout.inc (run from the main checkout: it reads data/re/*.tsv). Fields the asset
  does not author keep the engine's constructor defaults: selection_defaults.inc (695 leaf words) is dumped from the exe's own defaults functions (vf10 of each struct,
  string records stubbed, nested vtables set as the constructors do) by `rangedtarget_defaults_dump`, and `rangedtarget_config_test` re-runs the exe and compares every
  leaf word to the table (695 words, 0 mismatches), then loads the install and prints the per-action entries (3: actions 0x118a = WebStrike|Gadget|TentaclePunch|VenomDash|
  ThunderClap, 0x400 AntiVenomBomb, 0x800 ChainLightning; instance types 0..5), ranges, ring / occlusion values and BiasForWebStrike (8 entries). Findings: the asset has fields the
  1.131 reflection does not (e.g. MoveStickScoring.AngleDistanceBiasXZ, StickScoring): ignored; fields the ports read but the asset omits (MaxCameraPitchOnMoveStick +0xc8 = 80,
  +0xcc 0.1, +0xd0 0.4) come from the defaults. Not oracle-able: the ConfigNode -> layout mapping itself (the exe deserializes through its own reflection reader); it is checked
  only by the printed values against data/msm2/configs/configs/hero/hero_rangedtargetuserconfig.config.json and by the invariants in the test (array counts, flag decoding).
  The array-element defaults use each struct's own defaults function without its constructor (a HeroRangedActionBiasEntry's multipliers default to 0 in the exe's function).
- 0x10e34c0 / 0x10e1f90 (aim_view.cpp): the aim-view setup of the "kind 1" pick and the view line its callback 0x10dfbc0 needs. 0x10dfbc0 itself was read (asm: the 4th argument of its
  call to 0x10e34c0 is its own `bit7 && !bit3` flag; the tail reads the globals byte 0x1499e7970 and the selection +0x4e8..+0x4f4) but not ported.
- The per-type pick driver 0x10da470 was read completely: call arguments are (processor, type, a, b, 1) from stage 9 (a = !(+0x1000c bit 1), b = bit 1, the fifth is always 1, so the
  `param_5 == 1` branch runs 0x10e1f90 + 0x10dfbc0 for the "B" record when b = 1). The state it keeps: persistent 0xe0-byte pick record at +0xd898 + 0xe0 type, 12-byte result at +0xe3f8 + 0xc type;
  globals 0x1499e7974 (u16 type override) / 0xb223088 / 0xb22308c (mode overrides). Control flow (gotos) is in the log of the read; porting it needs 0x10d8bf0 (switch) and 0x10e2f40
  (setup toward a target) first.

Reruns: build/tests/rangedtarget/rangedtarget_config_test (needs ~/Games/MSM2) and rangedtarget_aim_view_oracle 2200000 <seed>.

Host interface additions: the host builds the selection with `rt::LoadSelection(archives)` once (keep the SelectionConfig alive; the processor's +0x9eb0 points at `selection()`), and for
the aim-view picks supplies the four view-cone floats (0x99e78f0 ..) from MSM2's settings; `rt::ViewLine` needs only the processor image.


## 10-11 (third round, claude) Pick driver chain and stage 9

Round goal (lead): step 1 of the order (0x10dfbc0 -> 0x10e2f40 -> 0x10d8bf0 -> 0x10da470 -> 0x10dce10 -> 0x10dc6d0), then as much of step 2 as the budget allowed.
Done: step 1 complete, plus stage 9 (0x10e4e90) and the takedown pick 0x10dc620. Not started beyond reading: 0x10e1bd0, 0x10e1730, 0x10d8de0, stages 1 .. 5, 7, 8
(stage 8 0x10e43e0 was read: the call to 0x1450678d0 in it is MSVC's vector constructor iterator (array, 0x20, 3, ctor 0x10d9710), not a sort), the other callbacks, the
collider / resolver, 0x1049290 and the whole-pipeline oracle.

Method notes (new infrastructure, all under tests/rangedtarget):
- `scene.h`: a random coherent scene (both sides' processor images, the native selection config with every dynamic array in both pointer forms, candidates and
  queries that refer to each other, hero / camera / stick state, fake actors). `world.h`: the logging stubs patched into the exe for the engine calls (0x28a8970,
  0x29bd7b0, 0x378800, 0x36b0b70, 0x14144e4f0), the port's `Engine` answering the same calls from the same data, `RandomizePicks` (stage 9's inputs) and
  `RandomizeGlobals` (the exe's debug globals set in the image and in `PickGlobals`). Both sides log every call and the logs are compared.
- Lesson (cost two crashes): the original's CRT powf (Wine ucrtbase) calls the unimplemented import IsBadStringPtrA when its result overflows ("pe: unresolved import called"):
  a scene whose scores reach ~1e22 kills the run. Causes found: a pick record whose +0x7b (instance type index) is out of range (reads garbage exponents), and bias records read
  past the 0x80 the scene had filled (`+0xcc00 + 0x18 q[0]` with q[0] up to 0xc0 ran into the pick records stored at +0xd898). The scene now keeps both in range.
  q[0] of a query is its own index j (stage 8 accumulates the biases per query at +0xcc00 + 0x18 j; its memset covers 0x80 of them, so the original cannot have more than
  0x80 queries with biases: the scene keeps at most 0x80 queries).

Findings (ports vs the earlier recon):
- 0x10dfbc0 reads the query's second point (+0x14 .. +0x1c), screen position (+0x20 / +0x24) and weight (+0x28), calls ViewLine (0x10e34c0, which rewrites the record's view line)
  with `force` = (candidate flag bit 7 and not bit 3), measures the angle against the pick direction in degrees (+45 behind the aim line), applies the candidate's rating
  (+0x22b0 + 0xd0 i + 0x10 type: a, b, c, d) when record bit 0 is set, and scores either by the blend of the selection's +0x4e8 .. +0x4f4 (global byte 0x99e7970 set) or
  0.9 * LinearStep(angle) + 0.1 * LinearStep(distance, 0, 100). Rejects: +0x1001c (no view line / weight), +0x10018 (outside the cone and not forced), +0x10024 (other forced
  target), +0x10010 (hard range), +0x10014 (outside the angle).
- 0x10e2f40 (kind 5) normalizes the 3D direction itself (0x10e2110 and its siblings take it from the caller), does not adopt a stick instance type, and fixes both angle limits
  to 180 degrees and the confidence to 1.
- 0x10d8bf0 (the switch): the first argument is a pointer to the processor pointer; kinds 1 / 2 are the stick setup with flag 0 / 1, kind 4 is the toward-target setup (handle
  slot +0x9fa4, return value 0 even when it picked), kinds 5 / 7 the directed setup with flag 1 / 0, kind 6 the directed setup (flag 1) then, when it found nothing, the stick
  direction +0xa040 (flag 0); the caller's flag byte goes into record bit 0.
- 0x10da470's fifth argument is 1 in the only caller (stage 9); mode 2 (0x10e1bd0) belongs to the aim-mode picks. Its second record is the aim-view pick; the better of the two
  (a pick with a handle beats none; with the stick held the first record wins) is stored. One instruction-level detail the decompilation hides: 0x10da470's local flag `b ^ 1` is a
  byte (the callers pass 0 / 1, the port keeps the byte).
- 0x10dc6d0 uses three engine calls (held target actor, bone position, stick off a base angle) and the stick turn 0x10d9780 (dormant unless the class flag 0xb222651 is set;
  the oracle sets it both ways).

Reruns (all from the worktree, `ulimit -c 0` first): build/tests/rangedtarget/<oracle> 1000000 <seed>; counts below are per 1,000,000 cases unless stated.

Mutants (applied one at a time by the uncommitted data/scratch/claude-rangedtarget/mutate.sh, 300,000 cases, seed 7, a mutant counts as caught when the oracle exits nonzero):
- 0x10dfbc0: 31 caught: gate / cone tests and their edges (the tie cases at the limits exist since the oracle sets query distances on an axis, equal to the limits), the 0.9 / 0.1
  weights, the blend branch, the rating terms, the sign of the sub-location, the zero-distance guards `m >= 0` (needs the query point on the aim / hero point), the forced-target
  test. Survivors (8) are operand orders whose NaN payload never reaches an output: `xz2`, `dist3 = l * m3` (m3 is never NaN where taken), `u* / v*` unit-vector products and the
  dot product (they only feed comparisons or a clamp against a constant).
- 0x10e2f40: 16 caught (every branch, the 180 / 1.0 constants, the handle slot, the absent actor (it crashed instead of mismatching), the stick-type adoption); 1 survivor:
  `dy = ny * k` (k and ny carry the same NaN payload by construction).
- 0x10d8bf0: 14 / 14.
- 0x10da470: 40 caught; survivors (5, equivalent): `|| any` (the second narrow setup cannot fail once its direction is non-zero), the `notB != 0 &&` in the keep rule (keep is
  already 1 when notB is 0), the two rows of the original's 0x10da9a9 table and the dead `notB = 1` after the latched pick (notB is not read afterwards): the port encodes the
  table's reachable part (`storeA = !(keep && A empty && B not empty)`), checked by 5 mutants of it.
- 0x10dc6d0: 63 caught (the boundary mutants for the 0.7 stick threshold and the band edges needed generators for stick = 0.7 and a band equal to the angle: added); 1 survivor:
  swapping the two arguments of AngleRegionAt (the angle between two vectors is symmetric to the bit).
- 0x10dce10 / 0x10dc620 (rangedtarget_pick_tail_oracle): 17 caught (12 + 5). Stage 9 (rangedtarget_pick_all_oracle): 13 caught; 2 survivors: the order of the type 3 pick against
  the traversal strike pick, and of types 12 and 8: the picks write their own records / results and only OR the same query bits.


## 10-12 (fourth round, claude) Candidate gathering, stages 7 and 8

Round goal (lead): continue the pipeline in the log's order, each stage with an exe oracle at 1,000,000 cases and 0 mismatches. Done: the candidate add 0x10d8de0 and stage 2 0x10e72b0, stage 7
0x10e7760, stage 8 0x10e43e0. Stopped there: stages 1, 1b (0x10e80e0), 3, 4 and 5 are not ported, so the whole-pipeline oracle and the host part were not reached (nothing is hosted on guesses).
Order note: I took the log's own order (candidate add + stage 2, then 7 / 8, the stages that need only the image and the component lookups) before 1 / 3 / 4 / 5, which need hero, button and
camera objects, timers and a world line cast, and which are each bigger than a stage; the leftovers are described under NOT ported at the top. No GTA / MSM2 run, no recording, no bake. Only
the lighter test mode was used: oracles one at a time through tools/capped.sh, no sweeps, 3 hand mutants per function at 300,000 cases.

| Function | Port | Oracle | Result |
|---|---|---|---|
| 0x10d8de0 candidate add | port/rangedtarget/candidates.cpp `AddCandidates` | tests/rangedtarget/candidates_oracle.cpp (+ cworld.h) | 1M cases x 3 seeds (1, 2, 3) x 3 checks (image, handle maps, call log): 0 mismatches |
| 0x10e72b0 stage 2 | candidates.cpp `GatherCandidates` | same run (each case runs both on fresh random processors) | 1M x 3 seeds: 0 mismatches; counts per 1M: candidate count grew in 108k cases, shrank in 801k |
| 0x10e43e0 stage 8 | biases.cpp `BiasStage` | biases_oracle.cpp | 1M x 2 seeds: 0 mismatches; a nonzero bias record in 999,987 of 1M cases |
| 0x10e7760 stage 7 | screen.cpp `ScreenStage` | screen_oracle.cpp | 1M x 2 seeds: 0 mismatches; 794k cases counted a visible candidate, 3.37M candidate on-screen flags set, 2.67M stamp flags |

Mutants (applied by the uncommitted data/scratch/claude-rangedtarget/mut.sh, 300,000 cases, seed 7, caught = nonzero exit):
- candidates.cpp, 6 caught of 6: offscreen select `flags & 3` -> `& 1`; dropping `(flags & 0x40)` from the recompute rule; the swap-with-last map fix using the removed key instead of the last
  candidate's; the absent-transform facing vector (0, 0, 1) -> (0, 0, 0); the 1.5708 cosine constant off by one ulp; the order of the two flag tests (actor, skin).
- biases.cpp, 4 caught of 4 (T2 corner blend `+ a0` -> `+ a1`; `r < force` -> `<=`; the table-2 rule `state == 1 && !flag` -> `flag`; the setb `below` as `!(>=)` -> `<`, a NaN-only difference).
  (A fifth pattern did not apply because of a shell quoting slip and was re-run as the third one.)
- screen.cpp, 3 caught of 3 (ramp against the wrong radius; `s.y + extent` -> `s.y - extent`; `dot > cosNear` -> `>=`, 21 mismatches in 300k, a tie case).

Method and infrastructure:
- `tests/rangedtarget/cworld.h` is the fake candidate world shared by the new oracles: 5 actors with a transform block (or none), position, ids and 13 component classes each (flat component
  index = handle - 1), per-side handle maps (a small associative table, so the original's 0x3093b20 / 0x3093350 / 0x30959d0 / 0x3096a20 are logging stubs and the port's Engine implements the
  same), the halo query lists, the aim manager's target and list, and logging stubs for every call that is not pure memory. Pure memory readers run for real in the original (0x36a8ae0 validity,
  0xafda10 / 0xafda30, the gates under 0x10dd420, 0xf6cb90) and the port's Engine in the test reads the same bytes.
- Lesson (cost one debugging round): `ts::Oracle::get()` patches the address 0x29ba730 (the actor-handle reader) with the swing oracle's own stub. Any oracle that needs the real function has to
  `patch_jump` its own version over it (cworld.h `s_actorId`); the symptom is a handle of 0 for every actor.
- Constants the ports use are asserted against the image bytes at the start of the biases and screen oracles (they abort with exit 2 if an address holds something else).
- Hex-Rays lost the compare-and-jump structure of stages 7 and 8 (it printed the branches without conditions) and wrote ordered NaN-blind conditions elsewhere; Ghidra's text kept the shapes of
  stage 7. Both were ported from the Ghidra shape and the disassembly branch by branch (every `jb` / `jbe` / `jae` / `ja` is a function of the original's flags: `ja` ordered greater, `jbe` its negation,
  `jb` = not ordered-or-greater-equal, `jae` ordered greater-or-equal), which the oracles confirmed first run: 0 mismatches on the first full run of each of the three (stage 2 / add needed the
  0x29ba730 fix above). Where the two decompilers disagree: Ghidra prints `fVar <= x` for `jbe` after a NaN-capable `vcomiss`; the port uses the negated ordered compare.
- Corrections to the recon: (1) bit 3 of +0x9fda means the pipeline RUNS (stage 1 sets it unless the hero has at least two queries and all eight targeting buttons are held, then clears it); when
  it is clear 0x10e5a40 takes the reset path and returns. The earlier text said the opposite. (2) The pipeline has a stage between 1 and 2, 0x10e80e0, and calls everything with
  (processor, dt); stage 6 sits between 5 and 7. (3) Candidate record +0x00 is the TargetData component's own handle (`[target + 0x1c]`), +4 InvestigateStimulus, +8 WAMTarget, +0xc
  EnviroInteractBase, +0x10 MeleeInteractable, +0x14 RangedTargetModifier, +0x18 HeroRangedTargetBiasComponent, +0x1c MoverStandard, +0x20 SkinManager (component handles `[comp + 0x1c]`),
  +0x24 the actor handle, +0x28 collider slot (0xffff), +0x2a type mask, +0x2c types that rated it, +0x2e flags (bit 0 seen this frame, 2, 3 offscreen-ish, 4 / 6 / 7 / 8 / 9 / 10 / 11 below),
  +0x30 TargetData bits. Flags +0x2e: bit 2 on screen, bit 3 hero-relative gate failed (bias lower than offset), bit 4 visible this frame, bit 5 "body" (read by stage 7; who sets it I did not trace),
  bit 6 carried, bit 7 ShotBase actor, bit 8 / 9 MeleeInteractable bits (0xafda10 / 0xafda30), bit 10 forced-visible by the bias component, bit 11 stamp ahead of the clock, bit 0x20 flagged actor or skin.
  (Meanings of bits 3 / 10 / 11 are from how the code uses them, not from names.)
  (4) Stage 8 does not sort; the vector-constructor iterator builds three 0x20-byte local tables of four floats (the height blends) that the loop indexes by 0 / 1 / 2.
- Selection offsets stage 7 / 8 read (all from the install's config at run time, none from a recording): +0x130 / +0x134 view cone angles, +0x138 / +0x13c the speed ramp limits, +0x140 .. +0x14c
  the near / far radii pairs, +0x150 a weight, +0x178 HeightData (3 x 0xf8; +0x28 .. +0x34 elevation ranges, +0x40 / +0x58 corner sets, +0x70 / +0x88 / +0xb0 / +0xd0 / +0xf0 bias triples, flags at
  +0x98 / +0xa0 / +0xc0 / +0xe0). `rt::LoadSelection` already produces them (the 191-field layout) as far as the reflection lists them; I did not re-check which of these offsets the 1.131
  reflection names (several lie inside structs the generator covers: 0x130 .. 0x150 is TargetSelection's AutoLook / view block; HeightData 0x178 is MoveStickScoring's).

Engine additions (one virtual each in `rt::Engine`, all documented in ranged_target.h; the host answers them from GTA data when the pipeline is whole): `TargetDataOf` (a TargetData component's actor,
bits, own handle, has-body, validity), `AwarenessVisible` (0xa3a0c0), `ActorFrontOf`, `ActorTransform` ([actor]: 3x4 matrix at +0, local point at +0x40), `ActorCarried`, `ActorFlagged` (0x28a6d00),
`SkinFlagged` (0x3662010), `ComponentWord(component, offset)`, `HealthVf50`, `MeleeBitsOf`, `HaloQueryResults` (0x36ac620), `AimTargetHandle` (0x1047d40), `AimTargetList` (0x1047e00),
`HandleMapRemove` (0x30959d0), `HandleMapSetValue` (0x3096a20). The existing `ComponentFromHandle`, `FindComponent`, `ActorFromHandle`, `ActorHandle`, `ActorPosition`, `ComponentWord1c`,
`ComponentFlags`, `HandleMapFind` / `HandleMapInsert` cover the rest. The camera object (processor +0x9eb8) is read as raw memory like `rt::Project` does (matrix at +0x100, aspect at +0x41c).
Host consequences: the host fills +0x9eb8 with a block of that layout (the CameraHero view-projection) before the pipeline runs; `ActorTransform` needs a 0x4c-byte block per candidate actor
(rows of the world matrix, then a local offset point); halo query lists are 8-byte entries whose first four bytes are TargetData handles, one list per query handle at +0x58 .. +0x74.

STAND-INs / assumptions: none in the ports. The fakes in cworld.h are test objects; the layouts above marked (D) in docs/re/ranged-target.md stay unconfirmed by a recording. Not run: any live
session, any recording replay, mutant sweeps, the other worktrees' host code (no host file was touched this round).

What remains before the host can use the pipeline (in order): stage 1 (0x10d99a0) and 1b (0x10e80e0), stage 3 (0x10e3bd0), stage 4 (0x10e5140), stage 5 (0x10e6730 + 0x10e8cf0), the
pipeline function 0x10e5a40 itself with its reset path and hand-off, the aim-manager update 0x1049290 (slot fill 0x10481a0) and the collider update (resolver / ray jobs), then the whole-pipeline
oracle (processor image after one frame, original vs port, on the same fake world) and only then the host side described under "Host interface" (replace `HostWebStrike::rangedTarget()` /
`record()`, `HostWam` answers). Until then the host's stand-in pick (nearest enemy ped within 16 m and 60 degrees) stays.

## Lead review of the fourth round (2026-10-12)
Rebased on main by the worker; built the three oracles. Through tools/capped.sh at 1,000,000 cases with seed 11:
rangedtarget_candidates_oracle (0x10d8de0 + 0x10e72b0) 3,000,000 checks, 0 mismatches; rangedtarget_biases_oracle
(0x10e43e0) 2,000,000 checks, 0; rangedtarget_screen_oracle (0x10e7760) 2,000,000 checks, 0. Three lead mutants at
300,000 cases, all caught: the height test of the bias stage reversed (38,027 mismatches), the screen stage's radius
test without the square (3,411), the candidate flag 0x40 read as 0x20 (29,929).
Nothing is hosted: the host's stand-in pick stays until stages 1, 1b, 3, 4, 5 and the driver 0x10e5a40 are ported and
the whole-pipeline oracle runs (the worker's list, in order).

## 10-12 (fifth round, claude) The rest of the pipeline: stages 1, 1b, 3, 4, 5 and the driver

Round goal (lead): finish the pipeline in the log's order so the host can use it. Done: stages 1, 1b, 3, 4, 5 (with 0x10e8cf0) and the driver 0x10e5a40, each with an exe oracle.
Not done: the whole-pipeline end-to-end oracle (the driver's oracle stubs the stages, see below) and the whole host part (nothing hosted; no host file was touched). Reason: the
host needs the collider results that the unported collider / resolver fills, the aim-mode picks for the RB shooter, and about 100 Engine answers over synthesized native-layout
objects; I did not host on guesses. No GTA / MSM2 run, no recording, no bake. All oracles through tools/capped.sh with `ulimit -c 0`, 3 to 5 hand mutants per function at 300,000 cases.

| Function | Port | Oracle | Result (1,000,000 cases each, two seeds unless noted) |
|---|---|---|---|
| 0x10d99a0 stage 1: the hero's frame | hero.cpp `GatherHero`, `ActorBounds` (= 0x39c130) | hero_oracle.cpp: fake hero world, 18 callees stubbed with logging (hash-derived answers), MatToQuat / NegElevation / Entity_WorldBounds real | 2M checks x 2 seeds, 0 mismatches; 73% of cases ran the pipeline (bit 3), 67% set a state bit. Mutants 3 / 3 (state time `>=` -> `>`, the 1.75 / 1.0 scale selector, the +0x9fb4 bounds word) |
| 0x10e80e0 stage 1b: range limits and timers | limits.cpp `LimitStage` | limits_oracle.cpp: the two image globals (0xc241380 object, 0xae9ac90 dword) set per case, debug switch both ways, aim modes, dt incl. negative / NaN | 2M checks x 3 seeds, 0 mismatches. Mutants 4 / 4 (the first run survived a tie at 0.0001; the oracle now injects that value) |
| 0x10e3bd0 stage 3: the move stick | stick_stage.cpp `StickStage` (timer helpers 0x3676910 / 0x3676890 inside) | stick_stage_oracle.cpp: 0x144e060 (13 arguments asserted), 0x1056340, 0x34588b0, 0x28a8970, 0x28a5340, 0x378800 stubbed; timer helpers, stick turn real; both image clocks and the stick-turn flag per case | 2M checks x 2 seeds, 0 mismatches; 47% held / 9% turning / 41% neutral final states, 68% latched a velocity direction. Mutants 4 / 5 (the survivor is a 1-ulp change of the 5.0 length threshold: a tie the oracle never produces) |
| 0x10e5140 stage 4: the camera view; 0x30d4650; 0x55a600 | view.cpp `ViewStage`, `ClosestOnSegment`, `NormalizeLength` | view_oracle.cpp: only the two name lookups under 0x348a6b0 stubbed; a quarter of the cases rerun the stage on its own output to reach the 0.001 dead zones; the two helpers also compared on random vectors | 2M checks x 2 seeds (+ 4M helper checks x 2), 0 mismatches; 23% reached the unprojected look direction. Mutants 3 / 3 |
| 0x10e6730 stage 5 + 0x10e8cf0: valid types, the query list | query_build.cpp `QueryStage`, `CheckLocation` | query_build_oracle.cpp: a fake world of components, bodies with locations of the four kinds, joint records, actors with transforms and a collider image (the real 0x10d2f20 reads it); 15 callees stubbed, the matrix product, Atan2, NegElevation and the memory readers real | 2M checks x 2 seeds, 0 mismatches; 4.78M query records per run. Mutants 5 / 5 |
| 0x10e5a40 the driver | pipeline.cpp `RunPipeline` (stages through `PipelineStages`) | pipeline_oracle.cpp: the ten stage functions replaced on both sides by the same logging stubs that perturb the processor; 0x28a8970 / 0x1048510 / 0xa96b90 stubbed | 2M checks x 2 seeds, 0 mismatches (80% of frames ran the stages, 20% took the disabled path). Mutants 3 / 3 (hand-off condition, stage order, a clear's size) |

The existing 17 oracles still pass (rerun at 100,000 cases after the header grew). Not run: a real end-to-end pass of the real stages together (their fake worlds are separate; a
combined world is the next oracle to write, and the driver's seam `PipelineStages` is where it plugs in), any live session, any recording replay, mutant sweeps.

What the exe showed (also in docs/re/ranged-target.md "Fifth round"): 0x30d4650 is pure segment / line arithmetic, not a world cast (stage 4 makes no collision query); the exe's
Hex-Rays output dropped branches in 0x55a600 (the zero-length guard), 0x10e80e0 and 0x10e6730 (compare-only lines); everything was ported from the disassembly. Two bugs the oracles
found on the first run: the guard of 0x55a600, and the reading of the aim-mode rule at 0x10e6b8d (`v == 1` clears the pick only outside "aim mode with exactly type 1"). Stage 5 outputs
two different indices: arg 3 of 0x10e8cf0 is the sub-location (query +2, the bone), arg 4 the bit index for the collider masks (I had them swapped for one run).

Engine additions this round (47 virtuals in `rt::Engine`, all documented in ranged_target.h; "host" = what the host would answer, STAND-IN where MSM2 reads state the host has no source for):
- Stage 1 (25): `UserConfigOf` / `DefaultUserConfig` (the install-loaded selection: host answers with its `rt::LoadSelection` object), `CurrentState`, `StateIsA`, `StateTime` (the hero
  state machine: host answers from its own HeroState: class RVAs 0xb25a3d0 / 0xb248790 / 0xb24be40), `AimSet`, `AimCurrent`, `AimActor` (aim manager: host's aimmanager.cpp), `ButtonsOf`,
  `ButtonHeld` (ids 0x13 .. 0x42, 0x30, 0x33, 0x34: host's GTA pad mapping, STAND-IN until the mapping is checked), `MacroBits` (HeroMacroState masks 0x1000 .. 0x100000 and 0x1000000:
  host's mode flags), `HeroQueryCount`, `CameraFlag` / `CameraFloat` / `CameraMatrix` / `CameraId` / `CameraObject` (host's camera: 0x40-byte frame, the camera object block with the
  projection at +0x100 and the inverse rows at +0x210), `GameClock`, `DefaultTransform` (identity), `InputProbe` (0xf27050), `MoverVelocity` (the host's ped velocity, speed over 0.1333 s),
  `TransitionFlag`, `IgnoreViewCollision`, `ActorActive`, `TableEntry40` (STAND-INs with the MSM2 reads named above).
- Stage 1b: `GameManagerFlag` (STAND-IN false) and `PickGlobals::holdGate` (0). Stage 3: `StickWorldDirection` (0x144e060: GTA stick + camera, STAND-IN until 0x144e060 is ported),
  `ButtonHoldTime`, `UnscaledClock`, `ClockB`, `ActorClock`. Stage 4: `NamedFloat` (the config pair: STAND-IN zero, which turns the up-tilt off).
- Stage 5 (13): `TargetingTick`, `ComponentReadyA` / `ComponentActive` / `ComponentReadyB` / `ComponentReach` (awareness-like gates on the candidate's components: STAND-IN true),
  `JointValid`, `LocationOf`, `LocationKind`, `JointOfSlot`, `JointRecord`, `JointMatrix` (the target's body: the host synthesizes a body of one location per bone it cares about),
  `ComponentQword`, `ComponentData` (raw reads of the synthesized component blocks). Driver: `ReleaseTarget`, `AimSlotHandle`.

What remains before the web strike / web shooter pick is MSM2's on the host (in order):
1. The collider / resolver (16 functions; fills the slot fields stage 5 / 6 / 7 / 9 read: +8 flags, +0x75 .. +0x135 bytes, +0x140 / +0x250 masks, +0x55c) and its batch update, or a
   named STAND-IN that fills them from GTA's line-of-sight (`world->sweep`) one frame late as MSM2 does.
2. The aim manager's update 0x1049290 / slot fill 0x10481a0 (`CollTarget(type)` becomes the slot of that pick type).
3. For the RB shooter: the aim-mode setup 0x10e1bd0, callbacks 0x10de430 / 0x10def60 / 0x10df5a0, picks 0x10daec0 / 0x10dba30 (PickAll / PickTakedown abort with `NotPorted` in aim mode 1 / 2).
   The Y web strike (aim mode 0) needs none of these.
4. The host: one `HostRangedTarget` that owns the processor image (0x10040), the collider image (0x2bbf0), the HeroPointerCache block and the camera object block, synthesizes per GTA ped
   the component blocks the oracles' worlds describe (TargetData flags +0x4c, handle +0x1c, body +0x178 with its locations, health, awareness ...: tests/rangedtarget/cworld.h and
   query_build_oracle.cpp are the exact list of offsets read), runs `rt::RunPipeline` once per frame at the aim manager's update point, and answers the Engine above. Replace
   `HostWebStrike::rangedTarget()` / `record()`, `HostWebShooter::rangedTarget()` and `HostWam`'s `CollTarget` / `RangedValue` / `Ranged` with reads of the pick results. Then an
   offline test in the style of tests/host/takedown_press_host.cpp (a fake World with a few peds at known angles, stick and camera given).
5. A real end-to-end oracle: a combined fake world for the real stages (the driver's `PipelineStages` seam is already there).

For the lead: nothing is hosted, so there is nothing new to press in GTA yet; the host keeps its stand-in pick.

## Lead review of the fifth round (2026-10-12)
Rebased on main 7b45cee44. Through tools/capped.sh at 1,000,000 cases, seed 13, the six new oracles in parallel:
hero (0x10d99a0), limits (0x10e80e0), stick stage (0x10e3bd0), view (0x10e5140 and the helpers 0x30d4650 /
0x55a600), query build (0x10e6730 / 0x10e8cf0), pipeline driver (0x10e5a40): 0 mismatches each.
Lead mutants at 300,000 cases: the view stage's margin sign caught (34,465 mismatches on the stage's line; the
helpers' line stays 0, read both); the query build's angle gate `deg < -half` -> `deg < half` caught (164,602); the query
cap 0xc0 -> 0xc1 SURVIVES: the scenes never hold 0xc0 queries (round three keeps at most 0x80), so that bound is
unchecked: a known gap of the oracle, not of the port as far as the disassembly reads.
The pipeline oracle stubs the ten stages on both sides (order, arguments, the disabled path, the hand-off): the
combined end-to-end run is still owed. Nothing is hosted; the host's stand-in pick stays.

## 10-12 (sixth round, claude) The Y web strike's target pick is MSM2's pipeline on the host

Round goal (lead): host the pipeline for the web strike / yank / whip path (aim mode 0). Done: the processor's construction and the aim manager's pick and update ported with exe
oracles; `HostRangedTarget` runs the real pipeline over the GTA world and replaces the strike's nearest-ped stand-in and the WAM's ranged answers; an offline test with hand-derived
picks and a table of 200 scenes against the old pick. Not done: the collider's ray jobs and resolver (item 1's functions) are NOT ported, their bytes are the host's rays (named below);
the combined exe-vs-port end-to-end oracle (item 5). Nothing was run in GTA or MSM2 (no game, no recording, no bake). Oracles through tools/capped.sh with `ulimit -c 0`.

### Ported this round (each against the exe)
| Function | Port | Oracle | Result |
|---|---|---|---|
| 0x10d8490 + 0x10d7e90 (+ 0x10dcfc0): the processor's constructor and activation | init.cpp `InitProcessor`, `ResetCandidates` | init_oracle.cpp: byte-identical images full of random bytes (a missed store shows), the engine calls of the activation no-ops, the hold timer and the yank scoring's defaults real; vtables and the handle map's header skipped (listed in init.cpp) | 1,000,000 cases (2,000,000 checks, seed 11), 0 mismatches; mutants 3 / 3 at 300,000 (a pick mode, the target mask, the timer set) |
| 0x10481a0 `AimTarget`, 0x1049290 `AimUpdate` (the pipeline call, the slot selection, the slow motion's countdowns, the tail steps), 0x10ddbd0 `ProcessorRecord`, 0x10ddde0 `RatedTypes`, 0x10dd760 `VisibleCandidates`, 0x10ddb10 `RatedValue` (0x10ddba0 is `ResultHandle`) | aim_slots.cpp | aim_slots_oracle.cpp: random aim manager images (0xcab0 bytes) and processors, fake actors / enviro components / handle map behind logging stubs (0x28a8970, 0x29bea20, 0x29bd860, 0xc378c0, 0x3093b20), the slot lookup 0x10d2f20 real; the update with 0x10e5a40, 0x10fc750, 0x104eaa0, 0x1047340, 0x104b360, 0x104b180, 0x104e400, 0x104d250, 0x104b8f0, 0x2987820 stubbed, the two slow-motion globals (0x149f97430, 0xc10e6e8) set per case; the aim image, processor image, results and call logs compared | 1,000,000 cases each (6,000,000, seed 17), 0 mismatches (492,500 targets found, 520,271 updates that selected a slot, states idle / delaying / running 692,726 / 120,764 / 185,701); mutants 12 / 12 at 600,000 .. 1,000,000 (one over the rule's three: four on the update; the slot mask test, flagged-slot returns, the enviro test, the latch, the held-amount test, the slot order, the time-scale test, the selected types, the countdown test, the candidate slot test, the occlusion offset and test of 0x10ddb10) |
| the query cap 0xc0 of stage 5 (the lead's surviving mutant) | query_build_oracle.cpp: now and then (6 %) a body of 40 .. 119 locations so the list reaches the cap | the mutant `0xc0` -> `0xc1` is caught (492 mismatches at 300,000); the unmutated port: 1,000,000 cases, 0 mismatches (seed 11) | lesson: my mutant script left a stale object after restoring a file (the restored file's mtime is older than the mutant's object); it touches the file now. A first 1M run of the unmutated oracle showed 1,850 mismatches from exactly that stale 0xc1 object; rebuilt, 0 |

The 27 existing rangedtarget oracles still pass at 100,000 cases (ctest, 29 tests with air_host and airdive_host, 100 %).

### The minimum collider set (item 1) and why it is a stand-in
Read from the disassembly (details in docs/re/ranged-target.md "Sixth round"): for the web strike's pick types (1 and 2) stage 5 needs of a candidate's collider slot only the clear-line bytes +0x95 / +0xb5 / +0xd5 (the sweeps of request bits 1 / 2 / 4),
+0x75 (bit 0x2000, the direct line from the camera) and the float +0x55c (bit 0x8000); +0xf5, +0x115, +0x135 and the masks +0x140 / +0x250 only clear the bits of other types (yank, thrown objects, ...). Their producers: 0x10d7950 (the hero / camera cache, 0x502 bytes),
0x10d2f80 (flags 1, 2, 4, 8: four sweeps from the hero 0.6 / 1.2 / 1.7 / 2.2 m up to the target through 0x10d4340 / Coll_IssueSweep), 0x10d3d60 (bits 0x2000, 0x8000), the resolver 0x10d26e0 with 0x10d6a70. About 0x2500 bytes of x86 over the engine's job and
result-handle objects (0x2bbeea10 / 0x2bf1720 / 0x2bf1a40 / 0x2c006d0 / 0x2c00900): I did not port them this round (the effort went to the host and its test, which has to exist first). The seam is `HostRangedTarget::Impl::colliderUpdate()`: it writes those bytes after the
pipeline, one frame after the request as MSM2's jobs answer, from `World::ray`:
- +0x95 / +0xb5 / +0xd5 / +0xf5 (bits 1 / 2 / 4 / 8): STAND-IN, a ray from the hero 0.6 / 1.2 / 1.7 / 2.2 m above the feet to the target's bounds centre, true when clear (the heights are 0x10d2f80's; the original sweeps with a radius from the swing collider's frame, 0x10d4340 not ported);
- +0x75 (bit 0x2000): STAND-IN, a ray from the camera to the target's bounds centre (the original's end is the head joint);
- +0x115 (0x10), +0x135 (0x20): STAND-IN, a ray from the hero's chest;
- +0x140 / +0x250 (0x40 / 0x80): STAND-IN, bit 0 (the one location) when the camera's line is clear;
- +0x55c (0x8000): STAND-IN, 1.0 when the camera's line is clear, else 0 (the original: the skin-visible fraction of the camera);
- the slot's stamp, the request flags (+4 moved to +8), the free list and the handle map: the host's; a slot unused for three updates is freed.
Not requested flags produce no bytes, as in MSM2 (the resolver zeroes them).

### HostRangedTarget (gta/plugin/src/msm2host/rangedtarget.{h,cpp}): what is MSM2's and what is the host's
Per frame (Ported::rangedFrame, after the hero's input update and before the hero states): the peds the WAM lists that are enemies and not riders become actors; then (if the pipeline ran the frame before) the occlusion pass, `rt::AimUpdate` (the pipeline, the slot selection,
the countdowns), then the collider stand-in. The processor is MSM2's (`InitProcessor`, the install's selection config through `rt::LoadSelection`, no table from recordings). The strike reads `HostRangedTarget::aimTarget(type)` (0x10481a0, check = 1) for types 2 then 1 and
`stickRecord` (0x10ddbd0); the WAM target context reads `collTarget`, `visibleTargets` (0x10dd760), `value` (0x10ddb10) and `record` (the slot's four bytes) through the new `WamRanged` interface (`HostWam::setRanged`; without it the offline tests keep their empty answers).
Engine answers, real = MSM2's code runs on the host's data, stand-in = the host's own answer (the MSM2 call it replaces is named):
- Real: the whole pipeline (stages 1, 1b, 2 .. 9, the driver), the occlusion pass, the pick setups and scorers, `RequestColliderSlots` (stage 6) and the slot lookup, the aim manager's pick and update, the result getters, the processor's construction.
- Real-data answers: the actors (handle, transform rows, the bounds centre, position), TargetData (flags 0x840002 as HostWam's WAMTarget: kBot | kThrowable | kHeadTrackTarget, from recordings), Health (dead), WAMTarget (its state flags = `PedTargetFlags`, the +0x54 health
  handle), a MoverStandard (the capsule radius 0.35 m at +0x78), a HitReactGame (accepts), the hero's matrix, mover (the frame's image: +0x6dc / +0x6e0), velocity (direction and speed), the camera frame, the clocks.
- STAND-IN: the candidate sources (the eight halo queries: every ped through the first; `HaloQueryResults`); the camera object (view-projection rebuilt from the host's FOV at 16:9, near 0.1, far 1000, the inverse by cofactors; +0x41c = 16/9); the move stick (`StickWorldDirection`: the HTM's +0x760 / +0x7d4, its angle the heading;
  0x144e060 with its 0.1 dead zone is not used); `ActorFlagged` (0x28a6d00: the camera view's visibility set -> the bounds centre inside the view volume); `ButtonHeld` (false: the targeting buttons' mapping to GTA's pad is not checked), `MacroBits` (false), `CameraFlag` / `CameraFloat` (false / 0);
  `ComponentReadyA` / `ReadyB` / `Reach` (true: awareness-like gates of the yank and bias components, a ped has none), `NamedFloat` (0: the config pair of stage 4, the up-tilt off), `AwarenessVisible` (true, but the awareness manager handle is 0 so it is never asked), the one TargetLocation of a ped
  (kind 0x1e50cd41, half angle 180, no reach limit, weight 1, joint 0 at the bounds centre; MSM2's authored per-bot locations are not loaded), `ActorBonePosition` (the bounds centre), `StickAtAngle` (the heading plus the angle), `AimSlotsUpdate` (0x104eaa0 not run: the aim manager's own slots stay empty),
  `FinisherUpdate`, the slow motion's steps (state 0 forever), the hero's `ActorActive` (false: no disabled / paused bit), `TableEntry40` / `AimTargetHandle` / `AimTargetList` (empty), `InputProbe` (0: no locked target).
- Limits: only peds the WAM lists (16 m) are candidates, so the usable range is 16 m, not the pick's 30 m; a ped must be inside the view volume once to become pickable (MSM2's rule through `ActorFlagged`); with the stick held a pick keeps to the stick's cone (MSM2's rule).

### The test (tests/host/ranged_target_host.cpp, `ranged_target_host <MSM2 install>`, 16 checks)
A fake World (boxes block rays), the hero at the origin facing +z, the camera 4 m behind and 1.7 m up, eight frames per scene. The install's web strike pick: inner 35, outer 70 degrees, 30 m (asserted). Derived by hand from the scorer (score = a distance from the aim point, which is 0.35 m behind the hero on the camera line, plus an angle term that
is 0 inside the inner angle): one ped 6 m ahead is picked; none: no target; two peds at the same distance (8 m), one on the aim line and one 55 degrees off: the one on the line; a ped 10 m on the line vs a nearer one 53 degrees off (inside the cone): the nearer to the aim point (MSM2's rule is NOT "nearest the screen
centre"); no stick: the ped on the aim line, stick right: the ped to the right, stick left (away from both): none (a stick pick keeps to its cone); a ped behind a wall is not picked and the clear one is, the only walled ped gives no target; 28 m in range, 32 m out; a dead ped and a riding ped are not picked.
The lead's expectation "the ped nearest the screen centre wins over a nearer ped off axis" holds only for equal distances or outside the cone; inside it MSM2's score prefers the ped nearer the aim point.

200 random scenes (xorshift, hero at the origin, random camera yaw, stick neutral in half, 1 .. 4 peds 2 .. 35 m away, 10 % dead, 10 % riding, a wall in 20 %) against the old pick (nearest ped within 16 m and 60 degrees of the camera forward):
same pick 29 (both none 136), differ 35: only the pipeline picked 17, only the old one picked 16, different peds 2. Shown by the test (hero-relative angles):
1. camera yaw 85, stick neutral: peds at 24.8 m (not rated), 16.7 m 3 degrees off (score 218.68, the pipeline's), 9.3 m 47 degrees off (237.79, the old one's: the nearer ped is 47 degrees off, the pipeline's angle term costs it more than the 7 m it gains).
2. camera yaw 339, neutral: 11.9 m and 11.8 m (55 and 86 degrees from the camera forward; both unrated: no query, so not pickable for the pipeline), a ped 2.6 m away (score 23.30, the pipeline's pick); the old pick took the 11.9 m ped at 55 degrees, inside its 60 degree cone.
3. camera yaw 193, stick held (heading -90, 0.96), one wall: the ped 13.8 m and 10 degrees from the camera forward (the old pick) is outside the stick's cone (-10 = constant 0x1002c), every other ped too: the pipeline picks none, the old pick ignored the stick.
The large "only one picked" counts come from the rules above (the view volume, the stick cone, the walls) and from the cone being 70 degrees from the hero's aim for the pipeline against 60 from the camera for the old pick.

### What the lead should look at in GTA (nothing has run there)
Free roam, Trevor on foot with fists, Y = the web strike button (the Pad's Y), camera behind him:
1. One ped 6 .. 15 m ahead on screen: Y picks it (the line goes to it and the rush starts). A ped 17 m and more is not picked (the WAM's 16 m), one behind the camera or off screen is not.
2. Two peds, one in front of the camera at 12 m, one to the right 5 m (both on screen): neutral stick picks the one nearer the point beside Trevor on the camera line (the right one), stick toward the front one (forward) picks the front one; the stick pointing at neither picks none and the line fires along the stick.
3. A ped behind a wall or a parked car (the GTA ray hits it): not picked while the wall is between; step out and it is.
4. A dead ped is never picked; a ped in a car is not.
Look for: a pick that flickers between two peds (the pipeline's hysteresis keeps the previous record: expected to be stable), a strike to a ped the camera does not show (a bug), no pick for a ped in plain view within 16 m (a bug: the collider stand-in or the view-volume test).

### What remains
1. The collider's issue / resolve functions (above) as ports; then `colliderUpdate()` goes and the fake `JointRecord` / locations stay.
2. The RB shooter's aim-mode picks (0x10e1bd0, 0x10daec0, 0x10dba30): the shooter keeps its stand-in (webshooter.cpp, named).
3. The combined exe-vs-port oracle of the real stages (item 5): one fake world must serve all ten stages at once: the union of the stubs of query_build_oracle (15 callees + the collider image), hero_oracle (18 callees), candidates (cworld.h's), stick_stage (6), view (2), screen, biases, occlusion, plus
   the pick drivers' (0x28a8970, 0x29bd7b0, 0x378800, 0x36b0b70, 0x14144e4f0), with actors / components / bodies shared between them and both images (original, port) fed the same fake `HeroPointerCache`; the frame is run by the exe's 0x10e5a40 (stages real) against `RunPipeline`, the processor and collider images compared. The seam `PipelineStages`
   is not needed for it (it is the stubbed driver's). The host test above runs the real stages together but against hand-derived picks, not the exe.
4. The aim manager's slot fill 0x104eaa0 (the aim modes' targets), `ButtonHeld` / `MacroBits` mappings, MSM2's per-bot target locations (read from the bot assets) instead of the single location.

Lead's check suggestions: `rangedtarget_init_oracle`, `rangedtarget_aim_slots_oracle` at 1,000,000 (the oracle's argument is the total, divide by 6 for the aim oracle: pass 6000000), `rangedtarget_query_build_oracle`, `ranged_target_host <install>`.

## 10-12 (seventh round, claude) The held-Y fatal: the line fire's second line, the ground strike of the web strike pick, a test through the whole traversal; the collider's direct paths

Round goal (lead): the live regression of round six (Y held at a ped: `HostWebStrike: a StartWebLineEvent location other than none or WebLineLocationOffset is not hosted`), an offline test that
would have caught it, then the collider's producers. Nothing was run in GTA or MSM2 (no game, no take, no bake). Every test, oracle and script through tools/capped.sh with `ulimit -c 0`.
Scripts in data/scratch/claude-rangedtarget (deleted at the end; recipes below).

### The cause (item 1)
- **MSM2's held Y on an enemy in a fight is the web strike pick, type 1, not the traversal strike's (type 2). Round six's type answer is right.** Takes dev/whip-1 .. whip-5 (hook ww_kind 0x128cde0,
  the Local +0x1e4 / +0x1e5): every line fire enters with flags0 0x10 (data flags67 bit 2: no lock target) and flags1 0x46 (bit 1: the type-1 retarget flag), mode 0 -> 1 thirteen frames in
  (0x99c9b84 = 0.26667 s of hold counted from the press). Type 2 (0x10dce10, stage9.cpp) takes type 1's pick only when the candidate's WAMTarget state words have bit 21 (kAwareOfHero) clear or bit 23
  set, when type 2 is allowed (+0xa194 bit 2: stage 1b clears it while the hero's HeroAbilityLock has kTraversalStrike 0x30 locked or the hero actor is paused) and when the candidate kept its type-2 bit
  in stage 5 (the camera's direct line +0x75 or the visible fraction +0x55c). So an enemy that has noticed the hero is struck through type 1, an unaware one through type 2 (dev/gadgets-2: line fire 31
  frames -> HeroStateTraversalStrikeFlight 10 -> MeleeSynced, from a perch at an unaware enemy). main's old stand-in gave every strike type 2.
- With type 1 the Local goes mode 1 while Y is held (0x128c250) and the processor (0x1288f40) leaves the fire clip for **WebYank_Intro_2H** (class 0x47a89bf8, the clip
  `aggro_sling_webyank_2h_intro_spiderman`, 0.5 s). Its events (install, assets/clip_events.py with the filter on WebLine): `StartWebLineEvent` at 0.100 s `{HandType kLeftHand, OverrideLocation {Type
  WebLineLocationLocator, Obj {LocatorName igLoc_neck}}}` (ParticipantType absent: the class default kGuest1), `WebLineFireIdleMarkerEvent` at 0.233 s. That second line is what 0x12887c0 counts ("two
  lines") before TM +0x268 takes the yank when the clip ends. HostWebStrike's event decode refused every location but none and Offset: the fatal, 23 frames into the line fire (live and in the test with
  the old rule put back). main never reached the clip: with a lock target the Local's WAM query answers, its bit 3 keeps mode 0 / 3 and the host's TM +0x4f0 asked the yank at the fire clip's end.
- A second gap behind it: `0x1032f00(manager, location)` (the line fire's manager gets its location, 0x1288350) also makes the location's entity the manager's one entity (`+0x48[0]`, count 1) before it
  copies the template (0x115f9b0). HostWebStrike only copied the template, so `0x10320a0(index 1)` (kGuest1) resolved to nothing and the second line would have had no entity. The component's init is
  0x1032080's zeros (single 0, keep 0, attach points 0, synced 0), so the index goes to `entities[]`, not to the SyncedAnimManagerGame.

### The fix (30d468b2d)
- One decode for both hosts: `WebLineEventOf(const WebLinePayload&, start, WebLineEvent*)` in melee_weblines.{h,cpp} holds the rule (HandType, OverrideRopeType, the location's Type, ParticipantType
  default 1, LocatorName, TargetType kTargetWeapon, Offset; not run: the iron arms, WebLineLocationWebEndJoints, ParticipantType kHost). The melee web lines fill the payload from the install's ConfigNode
  (`PayloadOf`, the old `LineEventOf` minus the rule), HostWebStrike from the hero graph's flattened event fields (name hashes: Type 0xbc4e9799, ParticipantType 0x6d4eed03, LocatorName 0x5814524d,
  TargetType 0x75a19d21, X / Y / Z). A payload neither host runs is still fatal in HostWebStrike (none of the line fire's clips has one: WebSling_Strike's are null, the intro's is the Locator).
- A ped's joint in HostWebStrike's LineEngine is `World::pedBone` (igLoc_neck -> GTA bone 39317 in GtaWorld), as a translation in the ped's frame: `PedLocatorMatrix` (melee_weblines.h), which
  HostMeleeWebLines::LocatorMatrix and Ported's RopeEntities::joint call too (they each had the arithmetic). An unnamed locator ends at the bounds centre, as there. The rope follows the bone through
  `FarJoint` -> RopeEntities::joint.
- `ManagerSetLocation` is 0x1032f00 now (the entity, the count, `CopyLocation`).
- Edits in files other workers own: melee_weblines.h (+ WebLinePayload, WebLineEventOf, PedLocatorMatrix), melee_weblines.cpp (`LineEventOf` -> `PayloadOf` + the exported rule; `LocatorMatrix`
  calls `PedLocatorMatrix`; nothing else), ported.cpp (`RopeEntities::joint`: six lines -> `PedLocatorMatrix`; `rangedFrame` passes the ability lock). melee_weblines_host: 24 / 24 as before.
  kickweb.cpp keeps its own decode (point lines only; not touched).

### The tap of the web strike pick (3c3ecd64d): TM +0x4e8, and the one-hit rule
- With type 1 and a tap the Local goes mode 3 and leaves through `TM +0x4e8` when the fire clip ends. HostWebStrike answered false ("not hosted"), so the line fire only ended when its target died
  (`gone`): live the line's packet kills under the one-hit rule (the lead's `web_line_fire 27, idle`, the test's 27 frames too); with a ped that survives the hero stayed in the line fire for good
  (the test before the change: 237 frames, to the end of the run).
- `TM +0x4e8` is 0x11225d0 (155 bytes, decompiled): `0xfc5590(q)`; unless `0x14748d0(0x99ea230, q, target)` (a saved query of that global for this target: written by bot code, 0x8451b0 ..; none on
  the host) the picker's `0xfc7740(picker, q, 2, 3, target, 0x20, 0)`; then `TM +0x198(q)` = 0x110a0c0 TransitionWebRushToMelee (ported in the gadgets rounds). Hosted so: tap at an aware ped 5 m
  ahead that survives: idle, web_line_fire 26, web_rush_to_melee 13, melee_synced 98, idle. No take has the ground tap at an aware enemy: those frame counts are not compared with MSM2.
- OURS, named in webstrike.cpp: **no strike (TM +0x4f0 or +0x4e8) at a ped that is dead.** MSM2's line packet (kind 0xf) never kills; the plugin's one-hit rule makes it the final blow when no
  yank follows (WebStrikeHooks::hit), and the query with an explicit target still finds a move for the dead ped. The strike's melee_synced then takes the dead ped, HostEnemies::frame gives a dead bot
  back to GTA and erases it, and HostSyncedAnim::refresh reads the erased guest: a segfault in the test (`ProxyActor::objectTransform`), on main's own path too (unaware ped, tap, one hit:
  TM +0x4f0 -> flight -> melee_synced). With the rule the one-hit tap is what the lead saw live: line fire 27 frames, idle, the ped hit once.
  What MSM2 does instead: the line twitches the enemy, the rush's move is the hit. To get that under the one-hit rule the line's packet must not be the final blow on a tap either (Ported's hit hook
  already holds it back while Y is down): the lead's call, not changed here.

### Stage 1's "buttons" are the ability lock (88516704a)
`[[TM +0x658] +0x60]` with vf 0x70 (ids 0x13, 0x26, 0x2f, 0x30, 0x31, 0x33, 0x34, 0x42 of enum 0x41032d7a: kShoot, kAimMode, kWebStrike, kTraversalStrike, kWebYankBot, kWebYankEnviro, kWebThrowObject,
kSlottedAbilities) is the hero's HeroAbilityLock and its vf14 0x33cf2b0 (the WAM's `abilityLocked`), not a button cache: `Engine::ButtonsOf / ButtonHeld` are `AbilityLockOf / AbilityLocked`, and the
host answers from Ported's lock (`abilitylock::Locked`) instead of false. kTraversalStrike locked removes type 2, kWebYankEnviro type 5, kWebThrowObject its bit; all eight locked with two hero queries
stops the pipeline. rangedtarget_hero_oracle 100,000 cases, 0 mismatches after the rename (no behaviour change in the port).

### The test (item 2): tests/host/webstrike_host.cpp, 38 checks, all ok
`webstrike_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>` (ctest `webstrike_host`). The whole traversal (`makePorted`, the hero on a flat floor facing +z, camera 4 m
behind), the real HostEnemies as the guests over a fake World with peds (their neck bone, a weapon, the one-hit rule as an option), Y from frame 60 (tap: 6 frames, held: 96), the host's rope update each frame.
| scene | states (frames) | checked |
|---|---|---|
| Y held, unarmed ped 5 m ahead | idle 63, web_line_fire 50, synced_throw 108, idle | no exception; the yank reaches the kick throw; line fire 50 frames = the takes' (below); two lines at the yank: right hand, no joint, far end the bounds centre (0, 0.88, 5); left hand, joint igLoc_neck, far end the neck bone (0, 1.5, 5); both on the target; the throw takes the ped |
| Y held, armed ped | idle 63, web_line_fire 50, web_whip 103, idle | the yank reaches the whip; two lines; the weapon leaves the hand once |
| Y tapped, aware ped | idle 63, web_line_fire 26, web_rush_to_melee 13, melee_synced 98, idle | one line; the rush and its move; back in idle |
| the same, the line's hit kills (one-hit) | idle 63, web_line_fire 27, idle | no strike at the dead ped, hit once |
| Y tapped, unaware ped (type 2) | idle 63, web_line_fire 26, traversal_strike_flight 14, melee_synced 108, idle | the flight and its move |
| the same, one-hit | idle 63, web_line_fire 27, idle | no strike at the dead ped |
| no target: the ped 5 m behind, or no ped; tapped and held | idle | no line fire, no line, no exception |
| Y held, the ped gone 20 frames into the fire | idle 63, web_line_fire 51, idle | no exception, no yank |
- No target: what the line fire must do is nothing. The states call `TM +0x260` with flags 1, and 0x110c8a0 returns false before any request when neither type has a target and flags bit 0 is set
  (web_line_fire_tm.cpp `if (!target) { if (flags & 1) return false; ...`). Round six's "the line fires along the stick" was wrong for these callers.
- The takes' line fire (state_enter, HeroStateWebLineFire's entry to the next state's): **50 frames in all 46 uninterrupted held-Y strikes** of dev/whip-1 .. 5 and dev/yank-1 .. 3 (to WebYankGeneric,
  SyncedThrow or WebYankAndThrow; the eleven shorter ones end in a hit reaction). The host: 50.
- Three hand mutants of the fix, each caught: the old location rule back -> the lead's fatal after 23 frames of line fire, 14 checks fail; ManagerSetLocation without the entity -> 4 fail (one line at
  the yank); no ped joints -> the neck check fails.
- Run after the last change (ctest -j 2, 51 tests, all pass): webstrike_host, webwhip_host, kick_host, melee_weblines_host, webropes_host, webdraw_host, airfire_host, dodge_host, aim_host,
  groundexit_host, ranged_target_host, takedown_press_host, enemy_host, melee_manager_host, melee_land_host, finisher_press_host, finisher_feel_host, hit_pause_host, ground_host, the three
  state_web_line_fire oracles and the 28 rangedtarget oracles at 100,000. Not run: air_host, airdive_host and the abilities hosts (stopped: four test-set replays at once took the machine's load
  to 17; they do not link the changed paths), the rest of ctest, the plugin's cross build.

### The collider (item 3): the direct paths ported (1374fef56, 967df7ce5); the host still uses the ray stand-in
| Function | Port | Oracle (tests/rangedtarget/collider_oracle.cpp, `rangedtarget_collider_oracle [cases] [seed]`, a third of the cases each) | Result |
|---|---|---|---|
| 0x10d4340 `IssueDirectPath(request, entry, check, flags, radius, startUp, endUp)` | collider.cpp `IssueDirectPath` | one collider image (the cached frame random per case), random slot and check record, Coll_IssueSweep 0x2c00900 a logging stub (manager global 0x9f57530, request, both points, radius, kind 2, the name string) | 1,000,000 cases, 4,000,000 checks, 0 mismatches (seed 11; 500,263 with the camera lean, 581,499 with the default radius); mutants 3 / 3 at 300,000 (the start height's `0 <`, the lean's floor 0.25, the pull-back's radius) |
| 0x10d6a70 the test of a resolved direct check | `ResolveDirectCheck` | Coll_GetResult 0x2beea10, the hit's actor 0x2bf1720 and position 0x2bf1a40, 0x28a8970, 0x378800 as logging stubs; zero-length lines and hits at the target's position sampled | 1,000,000 cases, 4,000,000 checks, 0 mismatches (250,098 without a result, 328,848 hits on the target, 200,793 beyond it); mutants 3 / 3 at 300,000 (`>` -> `>=`, the hit-on-target test, the no-result test) |
| 0x10d2f80 the issue pass, for slots whose request bits are within 1 / 2 / 4 / 8 (another bit: NotPorted) | `IssueDirectPaths` | two 0x2bbf0-byte collider images kept identical, up to six slots of the frame per case (handles that do not resolve, actors without a transform, targets level with / right above the hero); the CollRequest constructor 0x2bcdee0 writes its preset into the object so the sweep stub logs which request a sweep carries, 0x2bd6cd0 / 0x2bd6bc0 / 0x2bd6b90 do nothing, 0x29bd7b0 answers the collider's component and no second one; EngineAtan2 0x3126910 and 0x10d4340 run as the exe has them | 1,000,000 cases, 4,000,000 checks, 0 mismatches (2,998,902 slots, 5,034,713 sweeps, 713,767 cases with more than one slot); mutants 3 / 3 at 300,000 (the elevation's 0.1, the 1.7 m height, the zero flat distance) |
The first two functions ran at 1,000,000 twice (once alone, once again in the three-function run: one binary).
- 0x10d4340 (from the disassembly; Hex-Rays drops the first branch): radius = (argument > 0 ? argument : collider +0x2b544) x slot +0x54; start = the swing collider's position (+0x2b4c8) + its up
  axis (+0x2b4a8) x ((0 < startUp ? startUp : 1.2) + radius); end = the slot's target position (+0x44) with y + ((0 < endUp ? endUp + radius : radius + 1.2)); with collider flag +0x2b548 bit 6 the start
  leans 0.25 .. 0.5 m toward the target along the camera's forward (+0x2b524); both ends are pulled in along the line by min(length / 2, radius); the sweep goes to Coll_IssueSweep and the check gets the
  handle (+0), the points (+4, +0x10) and its pending bit (+0x1c bit 0).
- 0x10d6a70: the result byte (+0x1d) is set when the job has no result, when its first hit is on the slot's target, or when the hit lies beyond the target along the check's line
  ((hit - target position) . (p1 - p0) > 0).
- 0x10d2f80's per-slot part: a slot stamped with this frame (+0 = collider +0x2b54c) whose handle resolves gets its target's transform (+0x14); with d = target - hero position (+0x2b488) the elevation
  e = atan2(d.y, |d.xz|) x -57.29578 (negative for a target above), k = min(max(|e| x 0.1, 0), 1) x 0.5, endAdd = e < 0 ? k : 0, startAdd = 0 < e ? k : 0; the calls are IssueDirectPath(the first
  CollRequest (preset 3), slot, check +0x78 / +0x98 / +0xb8, radius -1 (so the default), startUp = startAdd + h, endUp = endAdd + h) for bits 1 / 2 / 4 with h = 0.6 / 1.2 / 1.7 and, for bit 8, check
  +0xd8 with startUp = endUp = 2.2. Bit 0x10 (read, not ported): the second request (preset 1), check +0xf8, radius 0.2, startUp 0.2, endUp the default.
- A wrong reading the oracle caught: the 0.1 lives in xmm7, which the loop also uses for startAdd, and I ported "the next slot's elevation is scaled by the previous slot's startAdd". It is loaded
  again at 0x10d3569 on every slot's way out. One slot per case: 0 mismatches either way; several slots: 10,211 of 30,000.
- The cached frame 0x10d7950 (read, not ported; engine answers throughout): +0x2b458 the hero actor's transform; +0x2b498 the 0x40 bytes at `[cache +0x140] +0x2dcc` (after that object's vf 0x58),
  its position then moved by the mover's offset (+0x4c .. +0x54, through the hero's matrix unless mover +0x89) unless macro bit 0x4000; +0x2b4d8 the camera's matrix (HeroCameraManager vf 0x80);
  +0x2b518 the hero's forward or mover +0x60c (macro 0x10000); +0x2b544 the default radius = `[[[cache +0x80] +0x48] +0x3c0] +0x70` x 0.75 (0x107dbf0; which config that is I did not settle: the
  SharedHeroConfig reading gives HeroMeleeConfig +0x70 = 90 in the host's snapshot, no radius); +0x2b548 the flags from the macro state (0x10000, 0x4000, 0x40000, 0x180000) and three components.
- **NOT hosted: `HostRangedTarget::colliderUpdate()` is unchanged** (rays from the hero 0.6 / 1.2 / 1.7 / 2.2 m up to the target's bounds centre; +0x75, +0x115, +0x135, the masks and +0x55c as round
  six lists them). The three ports are not called by the plugin. To put them in place of the rays the host needs two inputs I could not settle offline: the swing collider's frame and the default
  radius (above); then the issue is `IssueDirectPaths`' per-slot part over `World::sweep` and the result `ResolveDirectCheck` (a GTA sweep hits no ped, so the hit-on-target test would answer from
  the beyond-the-target test alone). 0x10d3d60 (bits 0x2000 / 0x8000), 0x10d26e0 (the resolver's loop) and 0x10d7950 are not ported.

### What the lead should look at in GTA
1. Y held 1.6 s at a ped 5 m ahead, unarmed and armed: `idle, web_line_fire ~50, synced_throw / web_whip`, no fatal; a second line from the left hand to the ped's neck from about frame 23 of the
   line fire to the yank (GTA bone 39317).
2. Y tapped at an aware ped: unchanged with one_hit 1 (`web_line_fire 27, idle`, the ped dead from the line); with `one_hit 0`: `web_line_fire 26, web_rush_to_melee, melee_synced`.
3. Y tapped at a ped that has not noticed the hero (from behind): the traversal strike (flight, then the move) with one_hit 0; with one_hit 1 the line kills and no flight follows.

### What remains
1. The collider: the cached frame's two unknowns (the swing collider's matrix, the default radius), then the ported direct paths in `colliderUpdate()`; 0x10d7950, 0x10d3d60, 0x10d26e0 and 0x10d2f80's
   other request bits as ports.
2. The one-hit rule against the web strike's rush (above): the lead's decision.
3. Round six's items 2 .. 4 (the RB shooter's aim-mode picks, the combined exe-vs-port oracle, the aim manager's slot fill, the per-bot target locations) are untouched. `MacroBits` is still false on the
   host (the hero's macro modes).
4. The kick throw after the yank lasts 108 frames in the test, 119 / 120 in the takes (HostSyncedThrow, not this round's).

Recipes: the Local's words in a whip take: `recording.stream(rec.bin, {'ww_kind'})`, post dump `self`, +0x140 mode, +0x1e4 / +0x1e5 flags; the line fire's length: hook `state_enter`, the vtable (`vt` -
image base) through data/re/vtables.tsv slot 0; the clip's events: assets/clip_events.py with its print filter on `WebLine`; IDA: `re/ida.sh decomp 1288350 1032f00 10320a0 11225d0 14748d0`.

## Lead review of rounds six and seven, merged (2026-10-13 00:10)

The branch's commits picked onto main 07709a090 in the lead's tree (two conflicts: engine/CMakeLists.txt keeps
cineweb.cpp and rangedtarget.cpp; melee_weblines.cpp keeps round two's deletion of the cine stand-in with this
round's WebLineEventOf(PayloadOf())). Whole tree built. 39 tests pass: webstrike_host, ranged_target_host, the 28
rangedtarget oracles, aim_manager_oracle, the wall run's ranged entry replay, and the host tests round the strike.
Mutants of mine on the collider port (300,000 total cases): the pull-back's cap by the radius dropped: 67,770
mismatches of 400,000 checks in 0x10d2f80; the elevation's start / end adds swapped: 57,471.
Live (the kept GTA, this build), no fatal in any run:
- rt7-yhold: Y held 1.6 s at an unarmed ped 5 m: idle, web_line_fire 50, synced_throw 109, dead at 1.66 s (round six
  ended in a fatal 0.4 s in).
- rt7-whip: armed ped: web_line_fire 50, web_whip 113, dead at 1.70 s.
- rt7-spin2: unarmed ped, RB down 0.6 .. 1.0 s into the hold: web_line_fire 50, web_whip 203 (the web throw), dead at
  3.60 s. With RB down 0.15 .. 0.55 s the line fire's question at 0.83 s finds RB up: the kick throw (combat_check's
  WHIP default is 0.6 now).
- rt7-tap: Y tap at 8 m: web_line_fire 28, idle, dead at 0.35 s. rt7-tapsurv (one_hit 0): web_line_fire 26,
  web_rush_to_melee 15, melee_synced 99, the ped alive: MSM2's tap as the worker describes it.
- rt7-side: a ped 6 m ahead and 8 m to the side is not picked (idle). rt7-x (two X on two peds) and rt7-fin (Y+B) as
  before; the car's web throw 108.7 m.
Open, the worker's list stands: the collider's update is still rays (three functions ported, not called), the tap
under one-hit never rushes (the line's hit is the final blow), the kick throw's 108 frames against the takes' 119.

## 10-13 (eighth round, claude) The tap's final blow, RB at the yank's question, the collider hosted

Round goal (lead): under the one-hit rule the tap's kick is the final blow; cover the RB web throw; the collider's remaining pieces ported and HostRangedTarget on them; the kick throw's
108 frames. Nothing was run in GTA or MSM2. Every test, oracle and IDA question through tools/capped.sh with `ulimit -c 0`. The branch was moved onto main twice (after the lead's picks:
`git rebase --onto main 11ab4bee8`, the old tip kept as the tag `claude-rangedtarget-r7`; after TSAG0005: a plain rebase).

### 1. The tap under the one-hit rule (ported.cpp WebStrikeHooks::hit, webstrike_host)
- The line's hit (MSM2's kind 0xf packet: a twitch) is not sent while `g_oneHit`: the web strike's blow is what follows its line, the yank's throw / whip (Y held) or the strike's move (Y tapped).
  With `one_hit 0` it is sent as before (GTA's 0-damage hit). The old rule (not sent while Y is down on the ground) is covered by the new one.
- webstrike_host with the rule on (its fake World mirrors GtaWorld::hitPed / releasePed: a hit on a ped the host drives dooms it, GTA's death comes at the hand-back; a hit on a free ped kills):
  Y tapped at an aware ped: idle 63, web_line_fire 26, web_rush_to_melee 13, melee_synced 98, idle; the ped is alive through the line fire and the rush and is killed by the melee move's
  packet (frame 2 of melee_synced: the move's start packet, as every hosted synced kill; one hit; GTA's death when the move releases it). An unaware ped: web_line_fire 26,
  traversal_strike_flight 14, melee_synced 108, killed by the move's packet at frame 1. With `one_hit 0` both live, two hits (the line's, the kick's).
- The dead-ped guard stays and has its own scenes: the ped killed by something else 12 frames into the line fire (aware and unaware): no rush / flight, no hit, line fire 27 frames, idle.
- Mutant: the old hook back -> 6 checks fail (the line kills, no rush).

### 2. RB at the yank's question (test only; ported.cpp's yank hook and webwhip.* are claude-yankport's)
Y held 1.6 s at an unarmed ped with RB down 0.6 .. 1.0 s into the hold (the lead's rt7-spin2): idle 63, web_line_fire 50, web_whip 204, idle; no weapon taken; the ped dies in the web throw
(frame 99 of web_whip). RB down 0.15 .. 0.55 s only (up again at the question): synced_throw. RB never: synced_throw 108, dead from frame 40 of the throw. The lead's mutant (the RB line of
the yank hook removed): 3 checks fail. webstrike_host: 57 checks, all ok.

### 3. The collider: ported and hosted
| Function | Port (port/rangedtarget/collider.cpp) | Oracle | Result |
|---|---|---|---|
| 0x10d26e0 the resolver's batch, with 0x10d6bd0 (a joint group's mask) and 0x10d6a70 as the exe has them | `ResolveColliderSlots`, `ResolveJointGroup` | collider_resolve_oracle.cpp: two 0x2bbf0-byte images kept identical, up to six used slots per case (the allocator's bitmap, every pending bit but +0x520's), fake results / hits / actors / joints behind logging stubs (0x2beea10, 0x2bf18b0, 0x2bf1720, 0x2bf1a40, 0x28a8970, 0x29bd7b0, 0x29bd860 / 0x29bea20, 0x378800, 0x36a8c30, 0x2c97530, 0x2c847c0), the frame counter global 0xc10e6f4 | 1,000,000 cases, 0 mismatches (seed 11; 3,004,927 used slots, 2,099,782 with a live target, 481,054 visible fractions above 0, 569,563 joint masks); mutants 4 / 4 at 300,000 (the line check's hit-on-target, the visible fraction without samples, a dead joint, the +0x555 rule) |
| 0x10d2f80 for the request bits 0x10 (the low path) and 0x20 (the direct line), added to round seven's bits 1 / 2 / 4 / 8 | `IssueDirectPaths` | collider_oracle.cpp, function 2: Coll_IssueRay 0x2c006d0 a logging stub; the CollRequest constructor writes (construction order << 8) | preset into the object, so each job's request is checked | 1,000,000 cases, 0 mismatches (2,997,743 slots, 7,543,057 sweeps and rays); mutants 2 / 2 at 300,000 (the low path's start height, the direct line's end height) |
| 0x10d3d60 the second issue pass for the bits 0x2000 (the camera's line to the head joint) and 0x8000 (the visibility count asked for) | `IssueCameraChecks` | the same file, function 3: 0x2bd7240 / 0x2bd6dd0 / 0x2bd7490 (a request's ignore test, add, remove), the TargetData lookup, 0x36a8830, 0x36a8730, 0x5b4cf0, 0x2c97530, 0x2c86430 as logging stubs | 1,000,000 cases, 0 mismatches (3,000,868 slots, 2,073,391 rays); mutants 3 / 3 at 300,000 (a negative joint index, the second ignored entity, a transform of another kind) |
| 0x10d7950 the cached frame | `UpdateColliderFrame` | the same file, function 4: the cache's objects are fakes with their own vtables (macro state vf 0x60, swing collider vf 0x58, camera manager vf 0x80), 0x107dbf0, the component lookups, 0x34d2d20, 0x11486a0 logging stubs | 1,000,000 cases, 0 mismatches (seed 11; 478,136 in the wall mode, 126,805 with a held entity, 423,529 with the lean, 252,138 with a perch point); mutants 3 / 3 at 300,000 (the radius factor, the mover offset's rotation, the lean bit) |
The four-function run at 1,000,000 each also ran round seven's two functions a third time (one binary; the `[function]` argument came after it). `rangedtarget_collider_oracle [cases] [seed] [function]` runs one function for all the cases (0 IssueDirectPath, 1 the direct check's test, 2 the first pass, 3 the second, 4 the cached
frame). Two runs I count as failures of mine, both caught by the oracle before the final ones: the direct line's request is the pass's fourth (preset 10), not the fifth as Hex-Rays' variables
suggested (every case with bit 0x20 differed); and with bit 0x4000 allowed the tail after the loop issues the target-agnostic sweeps (253,371 of 1,000,000 differed), so 0x4000 is
NotPorted with 0x100 .. 0x1000 (the processor requests none of them).
- What the processor requests of a slot (0x10e38c0, stage 6): bits 1 / 2 / 4 / 8 (types 1, 8, 12), 0x10 or 0x40 (type 4, when allowed), 0x20 and 0x80 (types 3, 7, 10, 11), 0x40 / 0x80
  (type 5 with its components), 0x2000 and 0x8000 (type 2, type 12, type 6). A ped's slot in the host test: 0xa0af. Not requested by the processor: 0x100 .. 0x1000, 0x4000.
- The two inputs I could not settle in round seven, from IDA:
  - the swing collider's frame: `[cache +0x140]` vf 0x58 is 0xf2ad20 (decompiled): the transform of the hero actor (`[aim manager +0x10]`, or of the actor of the aim manager's handle
    +0xca74 when set), copied to +0x2dcc; its position moved by the object's own offset +0x2e60 in its mode 1 (+0x2e6c), by the forward row with macro bit 0x10000, by the up row with the
    setting 0x160d3e0(0x99eeec0), else unchanged. 0x10d7950 then adds the mover's offset (+0x4c .. +0x54, through the hero's matrix unless +0x89) unless macro bit 0x4000.
  - the default radius: 0x107dbf0 is `[[source +0x48] +0x3c0]`, and docs/re/hit-react.md already has that pointer as the hero's HeroMoverConfig (0x107c610's size list); +0x70 is
    DefaultBodySize (+0x60, MoverBodySize) BodyRadius (+0x10). `configs/heromoverconfig_firsthero/heromoverconfig_firsthero.config` has 0.4 (dev/hitref-body's default too): the radius is
    0.4 x 0.75 = 0.3 m. Round seven's "HeroMeleeConfig +0x70 = 90" was the wrong object (SharedHeroConfig's asset offsets are not the runtime holder's).
- The order in MSM2 (IDA: 0x10d1ce0, 0x10d76e0, 0x10d1e90): the resolver component's batch A stamps the collider with the frame counter and resolves the last frame's jobs; the pipeline
  runs in the hero's update and stamps the slots it requests; the collider's batch toggles +0x2bbe8 bit 0, fills the cached frame (0x10d7950) and runs the first pass (0x10d2f80); a job
  (0x10d76e0) runs the second pass (0x10d3d60).
- **HostRangedTarget (rangedtarget.cpp)**: `update()` is now: the actors, the camera, `ResolveColliderSlots`, the occlusion pass, `AimUpdate` (the pipeline), then `UpdateColliderFrame`,
  `IssueDirectPaths`, `IssueCameraChecks`. The ray stand-in `colliderUpdate()` is gone. What is still the host's, named STAND-IN in the file:
  - a job is a `World::sweep` / `World::ray` run when it is issued; the CollRequest presets (3, 1, 10) and the collider's filter are the World's (map collision and vehicle boxes), so no
    job hits an actor: `CollHitActor` is 0 and a hit counts as clear only beyond the target (0x10d6a70's third test);
  - the swing collider's frame is the hero's transform (0xf2ad20's shifted modes need the macro state; `MacroBits` is false on the host, so the wall mode, the lean and the perch point of
    the cached frame are not reached either);
  - the camera line's end is GTA's head bone (`World::pedBone` igLoc_head), the bounds centre without one;
  - the joint groups (request bits 0x40 / 0x80: 0x10d46a0 and its sweeps per joint are NOT ported): the masks +0x140 / +0x250 get bit 0 when a ray from the camera to the bounds centre
    is clear, as before. They only gate the gadget / throw / yank-object types, not the web strike's;
  - the visible fraction +0x55c stays 0: the host's transforms are of kind 1 (+0x5f; round six's choice for the ports' no-joint path), which MSM2 does not ask the camera for. With 0
    the traversal strike's type needs the camera's line (+0x75) alone, which is what the stand-in gave too;
  - the slot allocator and the handle map; a slot not requested for three updates is freed.
- ranged_target_host (35 checks, all ok; the 200-scene table against the old nearest-ped pick is unchanged: same 29, differ 35): new: one ped 6 m ahead and a wall across the line at 3 m.
  The paths run 0.9 / 1.5 / 2.0 / 2.5 m above the ground (0.6 / 1.2 / 1.7 / 2.2 + the radius 0.3):
  | wall | +0x95 +0xb5 +0xd5 +0xf5 | direct line +0x135 | camera's line +0x75 | picked |
  |---|---|---|---|---|
  | none | 1 1 1 1 | 1 | 1 | yes |
  | 1.0 m | 0 1 1 1 | 1 | 1 | yes (the 1.2 m and 1.7 m paths: 0x10e6730's `b5 && d5`) |
  | 1.8 m | 0 0 1 1 | 0 | 0 | no |
  | 2.3 m | 0 0 0 1 | 0 | 0 | no |
  | 3.0 m | 0 0 0 0 | 0 | 0 | no |
  The slot's resolved requests are 0xa0af (no 0x10: the thrown object pick is not allowed, +0xa194 bit 4). Difference for play: a low wall or a car (about 1 m) between Trevor and a
  ped no longer blocks the strike when the 1.2 m and 1.7 m paths are clear; the old rays all ran to the bounds centre (0.88 m).
- NOT ported: 0x10d46a0 (the joint groups' sweeps), 0x10d7000 and 0x10d5470 / 0x10d5ea0 / 0x10d51c0 (other requesters' checks), the tail of 0x10d2f80.

### 4. The kick throw's 108 frames against the takes' 119 / 120: not in the hand-over
The line fire leaves at frame 50 on both sides and the throw's clip is a new graph instance with its own rate (Graph::SetRate is per instance; the line fire's last rate does not carry).
The host's 108 frames are the state from its entry to its ground window's idle with no pause in it; the takes' uninterrupted throws are 119, 120, 120, 120 (dev/whip-3, yank-1) and
110 (yank-3). The 11 .. 12 frames fit a hit pause at the kick's impact (0.2 s), which HostSyncedThrow does not run in this test; I did not read it in the takes (their spec has the
state's dumps, `st_step` / `st_batch_a`, but no pause hook): INFERRED, HostSyncedThrow's (claude-yankport). One difference in the hand-over that is the host's: MSM2's line fire exits
into a yank class and keeps its WebLineEventManager (the processor's OnExit, port/state/web_line_fire.cpp `WlfOnExit`: `NextIs(HeroStateWebYankBase ..)`), the host's exit releases it (`kHostedNext`), so the two lines stop when the throw
starts; whether MSM2's throw shows them longer needs the take's video.

### Run after the last change (the rebased tree on main cae7f1701, ctest -j 1, 25 tests, all pass)
webstrike_host (57 checks), ranged_target_host (35), webwhip_host, kick_host, melee_weblines_host, airfire_host, dodge_host, aim_host, takedown_press_host, enemy_host, melee_manager_host,
finisher_press_host, hit_pause_host, ground_host, the three state_web_line_fire oracles, rangedtarget_hero / pipeline / query_build / requests / aim_slots / init / collider /
collider_resolve oracles at 100,000. Not run: the other rangedtarget oracles and the rest of ctest (the machine's load was 15 .. 25 with five workers; only the targets above were
rebuilt after the rebase), the plugin's cross build.

### What the lead should look at in GTA
1. Y tapped at an aware ped with one_hit 1: `web_line_fire 26, web_rush_to_melee, melee_synced`, the ped alive until the kick's move and dead after it (was: dead at the line, no rush).
2. Y tapped at an unaware ped: the flight and its move, the same way.
3. Targeting over low cover: a ped behind a car bonnet or a 1 m wall is picked now when Trevor's chest and head lines are clear; behind a van or a 2 m wall not.
4. Y held (unarmed, armed, RB): unchanged from rt7.

### What remains
1. 0x10d46a0 (the joint groups) with the peds' real target locations; the macro state on the host (`MacroBits`), which the cached frame's wall / lean / perch branches and stage 1 wait for.
2. The actors' transform kind (+0x5f = 1) keeps the visible fraction at 0 and the ports on their no-joint path: MSM2's per-bot joints (TargetData) are not hosted.
3. Round six's items 2 .. 4 (the RB shooter's aim-mode picks, the combined exe-vs-port oracle, the aim manager's slot fill) are untouched.

## Lead review of round eight, merged (2026-10-13 00:50)

Picked onto main cae7f1701 with three other rounds. webstrike_host, ranged_target_host and both collider oracles pass
on the stacked tree. Mutants of mine (300,000 cases): the cached frame's wall / mover source swapped: 60,000 of
240,000 checks differ in 0x10d7950; its offset rotated when +0x89 is set instead of clear: 35,952; the second joint
group resolved from the first group's block: 153,033 of 600,000 in the resolver.
Live (the stacked build), no fatal: s4-tap, Y tapped at a ped 7 m ahead with the one-hit rule on: idle, web_line_fire
26, web_rush_to_melee 18, melee_synced 99, the ped dead at 3.31 s: the kick is the final blow now. The held Y cases
as in the review of rounds six and seven (s4-spinped above runs through the same line fire: 50 frames).
Not looked at live: targeting over low cover and behind a wall, the frame time with a crowd.

## 10-13 (ninth round, claude) The RB web shooter on MSM2's targeting, what decides the wall stick, a web is never the one hit

Rebased on main b3c771004 (clean). Five code commits: d3ec4aad2 (the shooter's target, the test and the shared rig), a8741769a (0x4b2810 ported), 4f973721f (the host's wall
stick through it, with the install's config), cf1a32249 (the try-fire decision ported), 429b698a7 (webbed down is the knock-out). No game was started; nothing here was seen live.
Layouts and addresses: docs/re/web-shooter.md "Round nine of claude-rangedtarget".

### 1. The shot's target is MSM2's pick (webshooter.cpp `rangedTarget`, ported.cpp one line)
The nearest-ped stand-in (a range and a cone of the host's) is gone: the target is `HostRangedTarget::aimTarget(3)`, the aim manager's pick of type 3 (kGadget) on the hosted
pipeline, with MSM2's masks, scores, cones and the collider's clear lines (round eight). Why type 3: the fire transitions that are read, HTM +0x5b0 0x1126ca0
(HeroStateWallCrawlFire) and +0x5b8 0x1126e50, call 0x10481a0(aim, 3, 1). NOT established for the ground and air shots themselves: their create message's target is filled in
WeaponWebShooter vf43 0x1886dd0, which is not traced; type 3 is the read evidence, not a proof for those two states. The gadget type needed no new request bits: its slot asks the
direct line (ported) and the joint group mask, which stays round eight's ray stand-in (0x10d46a0 not ported). The aim modes' picks (LT held: 0x10daec0 / 0x10dba30) are not ported;
the host's pipeline runs in aim mode 0.

The try-fire decision is ported with an oracle and NOT hosted: WeaponBase vf22 0x3732fd0 and WeaponWebShooter's override 0x1886870 (port/state/weapon_try_fire.cpp,
`WeaponTryFire` / `WebShooterTryFire`). What it asks is not ported (the fire modes' definitions and trigger kinds, the slot states, WeaponGame's input read 0x1859a30, can-fire
0x1857a80, the charge test 0x1857c40), so every answer would be the host's and nothing would change; the host's weapon still asks for a shot on an RB press while a charge is
left. One correction to round six on the way: vf62 is the trigger kind of the index's fire mode (the mode definition's +0xc), not "the weapon type".

### 2. The wall stick: what MSM2 decides and what the host still decides
MSM2's side, found and ported: BehaviorBotReactGraph 0x4b2810 (port/botstate/wall_hit.cpp `WallHitCheck`). The audit's 0x4bd5f0 only builds the request, and "the probe 0x4c1640"
is a parallel-direction test inside it; the wall itself comes from the bot's collision finder (0x62c030 on the component at behavior +0x64). 0x4b2810 decides: the reaction's wall
window (delay over, time left), the webbed state (the component's bits, the behavior's bit, or the status component's active effect), the mask of feature kinds it asks the finder
for (the stick's kinds 0xe0 only for a webbed bot whose reaction allows a stick and whose BotConfigHitReactGame has CanStickToWalls, or reaction 0x18), and by the returned
feature's kind which reaction starts (5 / 6 / 7: the wall stick request). Which hit triggers it: none by itself; the tracker's effect start (the hit that fills the webbed limit:
the third tap on the takes' A-type hunter) sends StatusWebbedImpact, whose reaction (AR_Knockback, React_ImpactWeb) is the one whose wall check finds the wall.

The host follows it (webshooter.cpp `wallStick`): at the tracker's effect start it runs `WallHitCheck`. Read from the install for a GTA ped (the Kraven melee hunter's
`StandardEnemyHitReactConfig.config`, msm2::status::LoadEnemyWebConfig): CanStickToWalls (authored 1), CanCarHoodFlip and the chest heights (not authored: 0), and
ImpactWebDistToWallStuck (not authored; the class default is neither in the install's data nor in the constructor 0x1d55f10). The host's own answers, each named STAND-IN in the code:
- the reaction: a light wall type that allows the stick, its window open, kind 0xc (MSM2: the react graph node's WallHitReactionTypeLight, in a nodegraph file that is not read);
- the finder: one ray from the ped's chest (1 m above its feet) along the shot's direction, 1.5 m long (the length of the take's request; ImpactWebDistToWallStuck plus 0.35 if a
  config authors it), kind 5 (the low stick) always. MSM2's finder sweeps around the bot and tells a high wall from a low one;
- the request: 0x4bd5f0 is not ported; the host hands the ray's point and normal to `MeleeGuests::webWall`.
Which GTA surfaces count as a wall, and how the world is asked: `World::ray` (GtaWorld::probes: the engine's cached map collision, i.e. static bounds and placed map entities, then
vehicles by GTA's shape test). A wall is a hit with `RayHit::entity == 0` (map; a vehicle never counts, peds are not in the ray, a dynamic prop is not in the cache) whose normal
has |y| < 0.5 (steeper than 60 degrees). Glass, fences and railings count when their collision is in the cache.

The hook for claude-weblines: `MeleeGuests::webWall(int ped, const Vec3& point, const Vec3& normal)` (traversal.h; HostEnemies::webWall in enemy.cpp) is the one place where the
pinned ped, the wall point and the wall normal are known; it is called once, at the stick. Nothing is drawn by me.

Left in world.cpp (claude-yankport's file, not edited): `GtaWorld::webbed` still has its own second wall test (a ray of 2.5 m, the ped put against the wall and frozen). With the
host deciding, it only acts for a wall between 1.5 and 2.5 m behind the ped; it should be deleted there.

### 3. A web is never the one hit (OURS, the one-hit rule)
What MSM2 does (claude-webshooter's takes dev/webshot-3 .. 5): a web hit carries no damage, only a status amount; at the tracker's limit (A-type hunter: three taps) the Webbed
effect starts (4 s). With a wall behind: BotStateWallStuck, whose OnEnter queues the kill (Type 22, flags 0x160, IsWebBlanket; the corpse stays pinned). Away from a wall: the
knock-back and React_Webbed_Partial, and the enemy struggles free when the effect ends; no knock-out is recorded in the takes for that case, the webbed-down knock-out on the
ground (AR_WebBlanket in the config's ProneGroundReactions) was not recorded either.
The host's rule: no shot calls `World::hitPed` (taps one and two only add to the tracker and call `World::webImpact`). The knock-out is the webbed state: stuck to a wall, the
wall state's own kill; webbed without a wall, `World::webbed` (GTA's wrapped ragdoll stand-in) and then one final blow at that moment, because GTA has no knocked-out ped and a ped
left alive in a ragdoll keeps the fight open. With `one_hit 0` the ped is webbed for the effect's 4 s and lives, as MSM2's. My first cut this round held the ped webbed for an hour
instead (d3ec4aad2); replaced in 429b698a7: an hour-long ragdoll is not something GTA is known to keep, the ped stayed an enemy, and combat_check counts deaths.

### Tests and oracles (all through tools/capped.sh, ulimit -c 0; load 2 .. 7 all round)
- tests/host/webshooter_host.cpp (new, ctest `webshooter_host`, 30 checks, all ok): the whole traversal on the shared rig tests/host/ped_world.h (moved out of webstrike_host.cpp;
  fake World with peds, walls and the one-hit handling, the real HostEnemies). RB tapped four times (frames 60, 100, 140, 180):
  open ground, one hit: 3 web impacts, webbed once (4 s), one final blow at the third shot (not before), dead; one_hit 0: 4 impacts, webbed, 0 hits, alive;
  wall 1 m behind: 3 impacts, taken by the wall state, moved to z 6.84 (wall at 7.0), the one hit is the wall state's, after the third shot;
  wall 3 m behind: not stuck, webbed down, the final blow at the third shot; ped behind a 2.5 m wall: 0 impacts; ped 8 m to the side: 0 impacts; nobody: 4 shots, no exception.
  The cover and side scenes do not tell the new pick from the old nearest-ped one (both refuse them); the gadget pick itself is checked in ranged_target_host.
  Mutants: the shooter asking type 9: 11 checks fail; the config's stick flag forced to 0: 5 fail; no final blow at webbed down: 3 fail.
- tests/host/ranged_target_host.cpp: 40 checks (five new: the gadget pick with a wall of 0, 1.0, 1.8, 2.3 and 3.0 m across the line: a target up to 1.0 m, none from 1.8 m, by the direct line). webstrike_host: 57, unchanged.
- botstate_wall_hit_oracle (0x4b2810): 1,000,000 cases, 2,000,000 checks, 0 mismatches (seed 11; 664,516 asked the finder, 247,036 with the stick's kinds in the mask, 194,150
  started a reaction, 83,557 the wall stick). Mutants at 300,000: 3 of 3 caught (the delay's zero 19,381; the car hood kinds 37,564; a stick without CanStickToWalls 21,288).
- state_weapon_try_fire_oracle (0x3732fd0 and 0x1886870): 1,000,000 cases, 4,000,000 checks, 0 mismatches (seed 7; base 499,980 with 53,766 fired; web shooter 500,020, 313,506
  of its own kind 0xc, 91,561 fired; every result 0 .. 11 seen). Mutants at 300,000: base 2 of 3 caught (kind 3 taking slot state 2: 3,757; result 8 reporting a refused charge:
  441); the third (kind 10's second answer keeping the charge flag) is equivalent: the flag is only read for results 9 and 1. Web shooter 3 of 3 (slot 1 without input not asking
  can-fire 11,026; slot state 2 after a start 8,330; slot 1 refused like slot 2 2,835).
- Run after the last change (ctest -j 2, 15 tests, all pass): webshooter_host, webstrike_host, ranged_target_host, enemy_host, airfire_host, webwhip_host, webthrow_host,
  botstate_wall_oracle, botstate_wall_hit_oracle, state_weapon_try_fire_oracle, state_web_shooter_input_oracle, status_tracker_oracle, rangedtarget_collider_oracle,
  rangedtarget_collider_resolve_oracle, rangedtarget_config_test. Not run: the rest of ctest; status_webbed_config_replay (needs the take); the plugin's cross build (the five
  changed plugin and port sources pass the mingw compiler's syntax check with the head build's flags, nothing more).

### Shared files touched
ported.cpp (one line: the shooter's frame gets `ranged_`), swing_anim_graph.cpp / .h (the hunter's web config through LoadEnemyWebConfig), port/assets/status_config.cpp and
msm2/status_config.h (HitReactConfigOf, LoadEnemyWebConfig, five fields), tests/host/CMakeLists.txt, tests/host/webstrike_host.cpp (its rig moved to ped_world.h),
msm2/weapon_web_shooter.h, PENDING.md (the RB web shooter row and defect 32), docs/re/web-shooter.md. Not touched: enemy.*, world.*, webblanket.*, webwhip.*, melee.cpp.

### What the lead should look at in GTA (session.py [--attach] --owner <you> combat_check.py ...)
1. Open ground: `--button RB --peds 1 --presses 4 --gap 0.7 --dist 6`. Hero `stationary_fire`; taps one and two leave the ped alive (what GTA's ped does between the taps is its own AI: not seen); at the third
   (about 1.6 s in) it is knocked back wrapped (GTA's ragdoll) and dies there: `ped N: dead at` about 1.7 .. 2.2 s, exit 0. A death at the first tap is a failure.
2. MSM2's own outcome: the same line with `--survive`. Webbed about 4 s, then it gets up; `ALIVE`.
3. Wall: `--button RB --peds 1 --presses 4 --gap 0.7 --dist 8.6 --heading 100` at the plaza's yellow wall as in webwall-* (the ped about 1 m in front of a wall; ctl `ray` gives
   the distance; within 1.5 m of the ped's chest along the shot). Third tap: the ped is pinned low on the wall in MSM2's clips, status `enemy_bots=<ped>:3`, and stays. The script
   prints `ALIVE` and exits 1 here by its death count: the pinned ped is doomed (dead to MSM2, GTA's death at a release that never comes), as before this round.
4. The same with the ped 3 m or more from the wall (`--dist 6.5` there): not pinned, as case 1.
5. To the side: `--button RB --peds 1 --presses 4 --gap 0.7 --dist 1 --side 8`. Four shots straight ahead, the ped untouched, `ALIVE` (exit 1 by the count, expected). Before
   this round the nearest-ped pick also refused it; a ped that is hit here is a failure of the pick.
6. Behind cover: `--button RB --peds 1 --presses 4 --gap 0.7 --dist 7 --vehicle boxville` (a van across the line 3 m ahead): no target, the shots stop at the van, the ped
   untouched. With a low car (`--vehicle blista`) the ped's chest line is clear: it is picked and webbed over the bonnet as in case 1.
7. The air shot still fires at the pick: `--peds 1 --presses 2 --gap 0.3 --button RB --dist 6 --jump 0.3` (the line of airshot-20261011-*): `air_fire` in the hero states, no fatal.
8. Nobody: `--button RB --peds 0 --presses 4 --gap 0.7`: four shots straight ahead, no fatal.

### What remains
1. The try-fire's callees (the fire modes and slot states, 0x1859a30, 0x1857a80, 0x1857c40) and the weapon's states, before the ported decision can be hosted.
2. The bot's collision finder (0x62c030 and its sweeps), the request builder 0x4bd5f0, the react graph node's wall types; with them the kind (low / high wall), the distance and
   the up vector become MSM2's. The class default of ImpactWebDistToWallStuck.
3. Where the ground and air shots take their target (vf43 0x1886dd0); the aim modes' picks; the joint groups 0x10d46a0 (round eight's list, untouched).
4. The webbed-down ped on the ground: MSM2's reaction is not baked (React_ImpactWeb's knock-back, React_Webbed_Partial, AR_WebBlanket); the host shows GTA's ragdoll.

## Lead review of round nine, merged (2026-10-13 01:30)

Rebased on main 102b676c0 (webshooter.cpp: the wall check's WallStick answer keeps claude-weblines' wallSticks record
for the net). Whole tree built; 15 tests pass (webshooter_host, ranged_target_host, webstrike_host, both wall
oracles, the try-fire oracle, the collider oracles and the host tests round them). Mutants of mine at 1M cases: the
wall check's stick kinds cut to 5 .. 6: 46,461 mismatches of 2,000,000 checks; its config test made "and": 176,825;
try-fire's kind 2 reading input 0: 2,954 of 4,000,000; kind 3's slot mask 0xfe: 24,138.
Live (GTA booted 01:19, this build), no fatal in any run:
- rb-open (four RB 0.7 s apart, a ped 6 m ahead): stationary_fire, the ped alive through taps one and two, dead at 1.86 s.
- rb-surv (one_hit 0): the ped alive at the end.
- rb-wall (--dist 8.6 --heading 100, the plaza's wall): enemy_bots=<ped>:3, the ped pinned; 327 rows of kind -2 and on
  the frames a white net on the wall over the pinned ped from the third tap on (the first time the web-to-wall
  shows a web). The net's centre sits at about chest height of a standing man while the ped is pinned low: its feet
  show under it.
- rb-side (8 m to the side): untouched. rb-air: jump, air_fire 59 frames. rb-none: four shots.
Seen and not this round's: Trevor stays in stationary_fire to the end of every session (437 .. 440 frames, more than
4 s after the last tap).
The worker's choice stands for now and goes to the user as a question: under the one-hit rule a ped webbed down
without a wall dies at the third tap (GTA has no knocked-out state).

## 10-13 (tenth round, claude) The fire states' ends, the wall's inputs, the web impact's reaction

Rebased on main 96929389a (clean). No game was started; nothing here was seen live. Layouts, addresses and the takes' frames: docs/re/web-shooter.md "Round ten of
claude-rangedtarget". Done in part: items 2 and 3 are read further than they are ported; what is not done is named under each.

### 1. "Trevor stays in stationary_fire": that is MSM2's
dev/webshot-4 and -5 (state_enter, firing_enter / firing_exit): HeroStateStationaryFire has no end of its own. After the taps it is held until something else takes the hero:
336, 341, 452 and 454 frames until the harness's stick (HeroStateRun on the stick's first frame or the next), 919 frames until a hit, with a second round of taps fired inside
the same state. What ends by itself is the weapon's HeroWeaponStateFiring inside it: 39 frames after its last entry, in all seven chains, to HeroWeaponStateIdleReady; its
firing-over time (+0x17c) is 0.1333 s. Hosted (72ea201ee), as take constants named STAND-IN (kGroundFiringSeconds, kGroundOverSeconds): the Firing state itself (0x146f900,
0x1471710 and the fire animation's record its timers come from) is read in part and not ported. Before, the host's Firing ended only with the hero state and its over time was 0.
webshooter_host: with no input the fire state is still held 580 frames after its entry (the takes: up to 454 and 919); with the stick pushed 240 frames in, `run` starts on the
stick's frame (the takes: the same frame or the next). RB while running has no take: the host shows one frame of the fire state, then the run, and the shot still leaves.
Not answered: how the hero looks in the held state after the Firing state ended (the takes have no video).

### 2. The try-fire decision: two callees ported, not hosted
WeaponGame's can-fire 0x1857a80 and charge test 0x1857c40 ported with an oracle (d1c7c85c1). NOT done: the input read 0x1859a30 (read, 141 instructions, its structure is in
the notes), the slot states and the fire mode definitions, and therefore the hosting: when a shot fires is still "RB pressed while a charge is left". From the install: all six
triggers are kSingleShotTap at 15 rounds per second on kInputFire.

### 3. The wall's inputs
- The finder 0x62c030 is read, not ported: three probe blocks, the low stick test 0x62bcb0 (kind 5) tried before the high one 0x62ba30 (kind 6), the feature writer 0x62b210. The
  rule that matters live: **a wall the upper probe meets too is kind 6** (React_Webbed_ToWall / React_Webbed_Wall, pivot 1.25 up); kind 5 is a low obstacle with a flat top under
  1.2 m or nothing above. The takes only have kind 5 (the same generator twice) and the host still always answers 5: on a tall wall such as the plaza's, MSM2 would not pin the
  ped low. Not hosted because who fills the probe blocks is not read and no take shows a kind 6 stick (HostEnemies::webWall's note says its clips resolve empty under the takes'
  tag); the plan in 5 asks for one.
- What the host took from the read and the takes (c1b78dcf3): the wall check's reaction words are the ones the behavior held at the takes' two sticks (kind 8, special react 5,
  a light type that allows the stick, delay 0, 0.083 s of the window left) instead of my guesses of round nine (kind 0xc); a wall's normal y is between -0.8 and 0.71 (the stick
  tests' range; was |y| < 0.5). The takes confirm the host's ray height: the wall point is 1.002 m above the hunter's feet and 1.05 m from it.
- The request builder 0x4bd5f0 and the react node's wall types in the nodegraph file: NOT done (the wall types the host uses are the take's, as above).
- For claude-weblines: `HostWebShooter::WallStick` now carries `point` (the request's wall point: where the body's pivot is pinned, root + 1.0 for kind 5). MSM2's web patch
  (BotStateWallStuck's late update, 0x16cd010) is centred on the bot root object's bound (its local centre +0x40 in world space, radius the largest extent times the scale), not
  on the wall point: the net should centre on the pinned ped's own bound centre as posed.
- `GtaWorld::webbed`'s second wall test is deleted in the same commit (the function only). Left for world.cpp's owner: in `GtaWorld::enemies` the hold's end still unfreezes the
  ped and unblocks its events, which only that deleted branch needed.

### 4. The webbed reaction without a wall
MSM2 (the hunter's config and the takes): the effect's start sends the bot a StatusWebbedImpact event (special react 5), answered by AR_Knockback {React_ImpactWeb, Distance 1.5};
StatusWebbedEffect is AR_WebStruggle; the effect requests React_Webbed_Partial on every webbed bot. Correction to round seven: the bot that "did nothing" away from a wall is of
another type, whose graph gets no react event for webs at all; no take shows the hunter webbed away from a wall.
Hosted (ac1025fb1): `MeleeGuests::webImpact` (HostEnemies): the react graph's DamageImpact run on a packet with that special react picks its knock-back node and the bot plays
React_ImpactWeb with its root motion, in place of GTA's ragdoll; `ReactWorld::SpecialReact` answers the packet's entry instead of throwing. Under the one-hit rule the final blow
is unchanged (at the effect's start; the ped is the bot's, so GTA's death comes when the reaction lets it go, 40 frames later). The bake needs nothing: react_impactweb is in it
(every React_* class of the hunter's animsets already is). NOT hosted: React_Webbed_Partial (not a layer-0 class, so the bake's filter drops it and a name in ENEMY_CLASSES would
not help), the struggle after the knock-back (with one_hit 0 the ped goes back to GTA standing when the reaction ends, no longer GTA's wrapped ragdoll), AR_WebBlanket on a prone
ped, BotStateKnockback's Distance and impact direction (the clip's own root motion moves the ped: 1.17 m in the test), the web hits' own reactions before the effect (special
react 3).

### 5. A side by side of the web-to-wall
No take is usable: dev/webshot-1 .. 5 were recorded without --video (session.json has none; 14 stills each), and none of the 30 takes that have a video taps RB. Plan, the one
that produced both recorded sticks (the second step, the hunter 1.05 m in front of the generator at (-693.5, 2.2, -2368.8); the stick 53 frames after the step's first press):
`harness/fight.py dev/webwall-1 --video --plan "rb*3,wait:5,rb*3,wait:5,rb*3,wait:5" --spec re/specs/gadgets/shot_target3.spec --spec re/specs/gadgets/shot_target2.spec
--spec re/specs/gadgets/shot_target.spec --spec re/specs/gadgets/shot.spec --spec re/specs/enemyreact/health.spec --spec harness/hook/specs/testset/state.spec` (save
peter_motorpool, the default); fight.log's `video=` of the second step plus about 0.9 s is the stick. A second take with a hunter in front of a tall wall would show what a kind 6
stick is; a third with the hunter in the open would show its knock-back and struggle.

### Tests and oracles (tools/capped.sh, ulimit -c 0)
- webshooter_host: 36 checks, all ok. New or changed: the knock-back (the bot host takes the ped, the clip react_impactweb, z 6.00 -> 7.17, the ped back with GTA, dead under the
  one-hit rule after three web impacts, alive with one_hit 0), the wall out of reach (knocked back short of it), the fire state's length without input, the run on the stick's frame.
- state_weapon_game_oracle (0x1857a80, 0x1857c40): 1,000,000 cases, 4,000,000 checks, 0 mismatches (seed 5; can fire 475,603; the charge test passed 663,801 and compared the
  charge in 790,833). Mutants at 300,000: 6 of 6 caught (37,476; 63,247; 35,375; 81,743; 31,104; 128,140).
- Run after the last code change (ctest -j 2, 18 tests, all pass): webshooter_host, webstrike_host (57), ranged_target_host (40), enemy_host, airfire_host, webwhip_host,
  webthrow_host, melee_manager_host, kick_host, finisher_press_host, takedown_press_host, melee_weblines_host, both botstate wall oracles, the two weapon oracles,
  state_web_shooter_input_oracle, status_tracker_oracle. world.cpp, webshooter.cpp, enemy.cpp and ported.cpp pass the mingw compiler's syntax check with the head build's flags;
  the plugin's cross build and the rest of ctest were not run (the machine's load was 8 .. 17 with the other workers).
- No mutants of the host changes this round; the wall check's and the try-fire's oracles were not rerun at 1,000,000 (unchanged code; both pass in ctest).

### Shared files touched
enemy.cpp / enemy.h (one new method `webImpact`, `SpecialReact`'s answer), traversal.h (`MeleeGuests::webImpact`, default false), world.cpp (`GtaWorld::webbed` and the comment
above it), tests/host/ped_world.h (`Script::stickFrom`), tests/state/CMakeLists.txt, msm2/weapon_web_shooter.h, docs/re/web-shooter.md.

### What the lead should look at in GTA
1. `--button RB --peds 1 --presses 4 --gap 0.7 --dist 6`: at the third tap the ped is knocked back about a metre in MSM2's clip (0.67 s) instead of GTA's ragdoll, then falls
   dead; `ped N: dead at` about 2.5 s (was 1.86: GTA's death now comes when the reaction ends). The status line's bot picks show the knock-back node.
2. The same with `--survive`: the knock-back, then the ped stands again with GTA (no wrapped ragdoll any more); `ALIVE`.
3. The plaza wall line (`--dist 8.6 --heading 100`): unchanged. With the ped 1.5 .. 2.5 m from a wall it is no longer frozen against it by the world: knock-back as 1.
4. `--button RB --peds 0 --presses 4 --gap 0.7 --walk 1.0`: `stationary_fire` held through the 4 s wait is MSM2's; the hero states end with `run` starting on the walk's first frame.

### What remains
1. The weapon's states (HeroWeaponStateFiring / IdleReady: 0x146f900, 0x1471710 and the batches), the input read 0x1859a30, the slot states and fire modes: then the try-fire
   decision can be hosted and the take constants of the firing state go.
2. The finder's blocks and sweeps, then kind 6 on the bot host (BotStateWallStuck's port has its clips and pivot) and the builder 0x4bd5f0.
3. The webbed struggle and React_Webbed_Partial (a partial layer the bake does not make), the web hits' own reactions, BotStateKnockback's motion.

## Lead review of round ten, merged (2026-10-13 02:30)

Rebased on main 15120dff5 (enemy.{h,cpp}: webImpact kept beside claude-yankport's syncBegin with its direction).
Whole tree built; 24 tests pass (webshooter_host 36 checks, the weapon oracles with state_weapon_game_oracle, both
wall oracles, bot_death_oracle, the host tests round them). No mutants of mine this round: the new port's oracle held
the worker's six, and the host changes are take constants.
Live (GTA of 01:44, this build), no fatal:
- r10-open (four RB, a ped 6 m ahead): at the third tap the ped flinches, hands to its face, staggers about a second
  and drops: dead at 3.12 s (1.86 s before, by GTA's ragdoll). No web shows on its body.
- r10-surv (one_hit 0): alive at the end. r10-wall: pinned, enemy_bots=<ped>:3.
- r10-walk (four RB, then the stick): stationary_fire 197 frames, run 66 from the stick's first frame, idle. So the
  held stance I reported is MSM2's own state: it ends with the player's next input.
- r10-x (two X on two peds): the first dead at 0.41 s, as since claude-yankport thirteen.
The web-to-wall take the worker's plan asked for stalled with its specs (24 fps, the harness refused: a hook on a
hot function); dev/webwall-1 is recorded with hit_pause.spec and health.spec only (56 fps, video; rb*3 steps at
frames 3255, 3931, 4495, 5008, video 7.51, 18.96, 28.44, 37.01 s). Not looked at yet.

## 10-13 (eleventh round, claude) The web-to-wall in MSM2's order; what the wall check is set up with

Rebased on main e9c10eb64 (clean; binaries rebuilt for TSAG0006). No game was started; nothing here was seen live. Not done: the finder's port (item 1's main part), the
request builder, kind 6 on the bot host, item 4. Notes: docs/re/web-shooter.md "Round eleven of claude-rangedtarget".

### The video's two seconds are one
dev/webwall-1's pad records have the second step's presses at frames 3975, 3993, 4011, which is 44 frames (0.79 s) after the step line's frame 3931 and its video time 18.96 s.
The hunter starts moving at 4029 and is at the wall at 4032: the stick is 54 frames, one second, after the first tap, as in dev/webshot-5 (53 frames). What looks like a knock-back
to the truck is BotStateWallStuck's own warp: four frames at 17 m/s over the 0.89 m between where the hunter stood and its place at the wall. The knock-back reaction itself
lasts two frames there (effect and reaction 4117, wall check and wall state 4119).

### 2. The order is MSM2's now (dc7d6bfc3, fb93de93e)
- The effect's start always starts the reaction first (the react graph's knock-back, as round ten hosts it); the wall check runs inside the reaction's window, from the second
  frame after its start (both takes' one recorded call) while the window is open, from where the knock-back has the ped; the stick hands the ped to the wall state, which now
  moves the body to its place at the state's warp speed instead of putting it there. Under the one-hit rule the final blow of a ped that finds no wall comes when the window is
  spent (seven frames after the reaction's start), not at the effect.
- The window and the distance are no longer my constants: 0x4aecf0 (read) gives the window as the wall type's MaxDuration or 0.1 s, and the distance as the bot config's
  ImpactWebDistToWallStuck raised to the event's WallStickDistance, plus the body radius. The install authors neither for this case (the charged blast has 2.5, the plain shot
  nothing; its event carries 1.0 in the takes), so the host uses 1.0 where nothing is authored and 0.5 for the radius (the takes' request length 1.5 less that 1.0): both named.
- webshooter_host (41 checks): with the wall 1 m behind, the reaction's clip first, then the wall state's; the stick two frames after the reaction's start (the takes: 3996 /
  3998, 4117 / 4119); the body at the wall two frames after that over a 0.84 m warp (the takes: four frames over 0.89 m, the first two slower than 17 m/s: the graph's warp
  query is not ported, the host moves straight at the speed). A wall 1.6 m behind: no stick, the ped ends short of it (no take has that distance).
- Still earlier than MSM2 by about seven frames per shot: MSM2's third press to the effect is 15 frames (4102 -> 4117), the host's 8, because the host's weapon fires two
  frames after the press and MSM2's Firing state is entered three to five frames after it and fires two to three later. That is the try-fire and the weapon's states (item 4).

### 1. What is read of the wall's own inputs, and what is not ported
- The finder is the bot's WallHitTrajectoryCheck component (vtable 0x5335dc0): probes along the bot's trajectory. Its update, by size 0x62cb50 (451 instructions), is NOT read;
  the query and both stick tests are read (round ten) and NOT ported. No oracle this round.
- Kind 6 is not hosted: the probes' heights and directions are in the unread update, and no take has a kind 6 stick. Its clips are baked (react_webbed_towall 14 frames,
  react_webbed_wall 177): nothing to bake. The plaza's wall stays a low pin until the finder is ported.
- The react node's wall types: the nodegraph authors none on the StatusWebbedImpact knock-back node (its definition in react_hunter.twam: React_ImpactWeb, Distance 1.5,
  DistanceMax 3, the WallHitReactionType holder null). Which object 0x4aecf0 is given then is not read; the take's words are what a default light type would give.
- The request builder 0x4bd5f0: NOT ported.

### 3. A take for kind 6 with cheap hooks: re/specs/gadgets/wall_kind.spec (9c58b938c)
`harness/fight.py dev/webwall-2 --video --plan "rb*3,wait:5,rb*3,wait:5,rb*3,wait:5,rb*3,wait:5" --spec re/specs/gadgets/wall_kind.spec --spec
harness/hook/specs/testset/state.spec`. Hooks and their rates: webbed_try 0x4b2810 and wallstuck_request 0x4bd5f0 (once per stick in dev/webshot-4 / 5), wallstuck_enter
0x896610 (once per stick), wallstuck_update 0x897b80 (once a frame per stuck bot), bot_setstate 0x3675f10 (about three a frame there, capped at 16); not measured:
walltype_setup 0x4aecf0 (once per reaction with a wall type), finder_feature 0x62b210 (once per query that finds a feature) and finder_query 0x62c030, whose second caller
0x58f1d0 is not read: drop finder_query first if the rate falls. What stalled the last list was shot.spec (q_ray / q_sweep on every ray and sweep of the game, the component
lookups h48_*). fight.py goes to the nearest enemy, so it cannot choose a tall wall: the second step's hunter is the generator's (kind 5); a kind 6 stick needs a hunter that
happens to stand before a tall wall, or the hero walked to one by hand.

### 4. Not started
The input read 0x1859a30, the slot states and the fire modes.

### Tests (tools/capped.sh, ulimit -c 0; load 8 .. 11)
webshooter_host 41 checks ok. ctest after the last code change: webshooter_host, enemy_host, webstrike_host, webwhip_host, webthrow_host, airfire_host, melee_weblines_host,
ranged_target_host pass (airfire_host aborted once on a binary from before the rebase: TSAG0006; rebuilt). No oracle was added or rerun; no mutants. The plugin's cross
build was not run; enemy.cpp and webshooter.cpp pass the mingw compiler's syntax check with the head build's flags.

### Shared files touched
enemy.cpp (the Bot's `pinTo` / `pinning`, webWall's warp target, the pinned branch of frame()), tests/host/ped_world.h (frames of the take, the hit and the last move),
re/specs/gadgets/wall_kind.spec (new).

### What the lead should look at in GTA
1. The plaza wall line (`--button RB --peds 1 --presses 4 --gap 0.7 --dist 8.6 --heading 100`): at the third tap the ped flinches for two frames and is then carried to the
   wall in about three frames instead of appearing there; the kind is still the low pin.
2. `--button RB --peds 1 --presses 4 --gap 0.7 --dist 6` in the open: as in round ten; the death about 0.1 s later (the window).
3. For the side by side: line the first taps up by the pad records (frame 3975 in dev/webwall-1), not by the step's video time.


## Lead review of round eleven, merged (2026-10-13 03:55)

Rebased on main d8883fa62, whole tree built; 12 tests pass (webshooter_host 41 checks, enemy_host, both wall
oracles and the host tests round them). A mutant of mine on the two host constants (the wall check four frames
after the reaction's start, the warp at 170 m/s): webshooter_host fails; enemy_host does not notice the speed.
Live (GTA of 02:10, this build), no fatal: r11-wall (three RB 0.3 s apart at the plaza's wall): pinned,
enemy_bots=<ped>:3; r11-open: dead at 3.11 s. The carry to the wall over three frames was not looked at frame by
frame.
My "0.7 s sooner" of round ten's review was wrong, as the worker shows: I lined the side by side up by the step's
video time, which is 0.79 s before the first tap.
The web-to-wall stays out of the feedback folder until the wall's kind is MSM2's (the plaza's tall wall would not be
a low pin in MSM2).

## 10-13 (twelfth round, claude) WallHitTrajectoryCheck ported and hosted: kind 5 or 6 by MSM2's rule

Rebased on main d8883fa62 (the lead's b2a1681bb). No game was started; nothing here was seen live. Notes: docs/re/web-shooter.md "Round twelve of claude-rangedtarget".

### 1. The finder: ported with oracles, hosted
- Confirmed from the ClassInfo's registration (0x52180) and re/ida.sh xrefs: the component's batch update is 0x62af60 -> 0x62dbc0, which reads the probes' results; the probes
  are issued by 0x62cb00 (WallHitTrajectoryCheck::IssueCollision by its own string; round eleven's "0x62cb50" is inside it), called from the behavior's per-frame 0x62d9a0.
- Ported (port/botstate/wall_trajectory.cpp, msm2/wall_trajectory.h), every callee outside the component behind an Env (the sweeps and their results among them):
  the query 0x62c030, the stick tests 0x62bcb0 / 0x62ba30, the feature writer 0x62b210, the helpers 0x62c820 / 0x62de60; the seeds 0x62d500 / 0x62d420 / 0x62d880,
  IssueCollision 0x62cb00, the per-frame call 0x62d9a0, the result reader 0x62dbc0 (0x62da30).
- botstate_wall_trajectory_oracle (the query side): 1,000,000 cases, 0 mismatches (seed 1: the query 600,120 times, features of every kind 0 .. 7: 35,220 / 7,364 / 4,497 /
  486 / 1,838 / 12,448 / 22,836 / 21,885; each function also called by itself about 80,000 times). Compared: the return, the whole 0x748-byte component, the call logs.
  Code mutants at 300,000: 15 of 15 caught (the weakest: the high stick's block on a fraction tie 7 mismatches, the low stick's flat top at 1.25 instead of 1.2: 48).
- botstate_wall_trajectory_probe_oracle (the probe side): 1,000,000 cases, 0 mismatches (seed 1: IssueCollision 541,537 times, 8.4 million sweeps compared by start, end and
  radius bits; 308,095 hits read). Code mutants at 300,000: 20 of 20 caught, after one survived the first inputs (block C's height without its floor at the mover offset: the
  oracle's offsets never rose above it; widened, then 18,245 mismatches).
- Hosted (webshooter.cpp `wallStick`): at the wall check the ped gets a component image, seeded by distance along the shot, issued and read through the ports, its sweeps
  answered by `World::sweep` (map geometry only), and BehaviorBotReactGraph's check 0x4b2810 (round nine's port) asks the ported query. The feature's point, normal and kind go
  to `MeleeGuests::webWall(ped, point, normal, kind)`; HostEnemies plays React_Webbed_ToWall_Low / Wall_Low for kind 5 and React_Webbed_ToWall / React_Webbed_Wall for kind 6
  (both baked: nothing to bake) and puts the body's pivot under the wall point by BotStateWallStuck's scale (1.0 for kind 5, 1.25 for kind 6).
- The host's own answers in it, named in the code: the mover's values of a GTA ped (radius word 0.45, no probe offset, ground probes of 0.1), the chest
  joint (the ped's igLoc_chest bone through World::pedBone, else 1.2 over the feet), no refused entity, the point test 0x6191d0 passing, the results read in the same frame.
- webshooter_host (45 checks, all ok): a tall wall 1 m behind the ped: kind 6, the classes react_webbed_towall then react_webbed_wall, the root 0.30 over the ground (block
  C's hit at 1.55 less the pivot 1.25); an obstacle 1.05 high: kind 5, the low classes, the root on the ground (block B's hit at 1.0 less 1.0; the takes: 1.002). The test
  world meets a sweep's axis, not its sphere; GTA's sweeps are spheres, so there a wall is met up to the probe radius farther (0.25 for block B).

### 2. 0x4aecf0 and 0x4aefe0 ported and hosted; the request builder 0x4bd5f0 NOT ported
- The wall type setup 0x4aecf0 and the trajectory check's seeds for a reaction 0x4aefe0 (port/botstate/wall_setup.cpp, declared in msm2/wall_hit.h).
  botstate_wall_setup_oracle: 1,000,000 cases, 0 mismatches (seed 1: the setup 700,727 times, the seed alone 299,273; 456,631 seeds by distance and 401,860 by velocity
  compared by bits). Code mutants at 300,000: 14 of 14 caught (the weakest: the light type's stick distance without the webbed test, 4,262).
- Hosted: `wallStick` runs the ported setup on a light type that allows the stick and authors nothing else, which gives the behavior its wall words, the 0.1 s window and the
  seed (the event's hit direction flattened, here the shot's; the distance the greater of the config's ImpactWebDistToWallStuck and the event's WallStickDistance, plus the
  capsule's radius). My window constant and hand-made seed of rounds eleven and twelve are gone. Still the host's, named: the type object itself (the hunter's react node
  authors none; which object MSM2 passes is not read; the takes' words are what this one gives), ImpactWebDistToWallStuck and the plain shot's WallStickDistance where the
  install authors neither (1.0, the takes' event value), the capsule radius 0.45 (the takes' 1.45 m less that 1.0), the window's countdown (0x4a84d0 is not ported: the
  takes' 0.083 s at the call two frames in) and CanWallFlop / LightWallHitDetectionDistance now read from the install beside CanStickToWalls.
- 0x4bd5f0 (the request builder, 492 instructions): NOT ported; the host passes the feature's point, normal and kind to the wall state itself. BotStateWallStuck's own
  port is still not hosted (HostEnemies::webWall plays its clips and pivot from the port's rules).

### 3. The seven frames per shot: NOT done
The try-fire's input read, slot states and fire modes are not ported; the host still fires two frames after the press.

### 4. The take
With item 1 hosted I need from dev/webwall-2 only the hooks of re/specs/gadgets/wall_kind.spec (finder_feature gives the blocks at the stick, walltype_setup the type object
0x4aecf0 gets); nothing else. A tall wall in peter_motorpool: I cannot name coordinates. The takes hold three hunters near the generator ((-694.3, 1.2, -2369.5), (-690.75, 1.2,
-2369.25) and one at y 3.97 on something), and the only wall point they ever met is the generator's; no recorded position has a wall of the map behind it that I can show. A
step that walks the hero would have to be found by trying: the hunter at (-690.75, 1.21, -2369.25) stands 2.7 m from the generator's wall point and never moved in three takes;
shooting it from the generator's side (the hero near (-696, 1.2, -2371)) would push it away from the generator towards whatever is behind it, which the takes do not show.

### Tests (tools/capped.sh, ulimit -c 0; load 7 .. 12)
ctest after the last code change, 12 tests, all pass: webshooter_host, enemy_host, webstrike_host, webwhip_host, webthrow_host, airfire_host, melee_weblines_host,
ranged_target_host, botstate_wall_oracle, botstate_wall_hit_oracle, botstate_wall_trajectory_oracle, botstate_wall_trajectory_probe_oracle, botstate_wall_setup_oracle (13
with it, after the setup was hosted). webshooter.cpp, enemy.cpp, wall_trajectory.cpp, wall_setup.cpp, status_config.cpp and swing_anim_graph.cpp pass the mingw compiler's
syntax check with the head build's flags; the plugin's cross build and the rest of ctest were not run. No mutants of the host code this round (the ports' oracles carry 49).

### Shared files touched
enemy.cpp / enemy.h (webWall takes the kind: its pivot height and classes), traversal.h (`MeleeGuests::webWall` with a kind, defaulting to the three-argument one),
msm2/status_config.h and port/assets/status_config.cpp (two more fields), msm2/wall_hit.h, tests/botstate/CMakeLists.txt, port/botstate/CMakeLists.txt. wallSticks and its hook are as they were (the point is now the query's feature point).

### What the lead should look at in GTA
1. The plaza wall line (`--button RB --peds 1 --presses 4 --gap 0.7 --dist 8.6 --heading 100`): the ped is pinned with its feet about 0.3 m off the ground in the tall
   class (arms spread on the wall), not the low one; the net's point is about 1.5 m up.
2. The same against something under about 1.1 m (a bonnet does not count: vehicles are not walls; a low wall or a planter): the low pin as before.
3. A wall 1.5 .. 1.9 m behind the ped now sticks too (the probes are spheres); beyond that the knock-back in the open.


## Lead review of round twelve, merged (2026-10-13 05:30)

Stacked on claude-weblines seven in the lead's tree, whole tree built; 18 tests pass (webshooter_host 45 checks, the
five botstate wall oracles, the host tests round them). Mutants of mine in the port's code (300,000 cases): the low
stick's two height tests loosened (>= 1.1, > 1.3): botstate_wall_trajectory_oracle exits 1; block C's height
without its floor at the mover offset: 61,190 mismatches in the probe oracle.
Live (GTA booted 04:58), no fatal: s6-wall (three RB at the plaza's tall wall): pinned, enemy_bots=<ped>:3, and the
ped hangs head down on the wall, feet at about 2 m, wrapped in the net (frames kept in the session as
wall_kind6_frames.jpg). Checked that this is the clip and not the placement: react_webbed_wall_v82cee5da played by
TASK_PLAY_ANIM on a plain upright ped is the same head-down pose; react_webbed_wall_low_v43ea1178 is an upright lean.
So MSM2's tall-wall stick hangs the enemy upside down. s6-open and s6-two as before.
No MSM2 take shows a kind 6 stick: the pose's place on the wall (the pivot 1.25) is from the port alone.

## 10-13 (thirteenth round, claude) Stopped at the merged state: hand-over, and the low wall check

This worker's context has carried rounds seven to twelve and is near its end. As the lead allowed, no port of round thirteen was started: the branch is main 4e7c0b65b with
nothing on top but this section. Nothing was built or run this round.

### 4. A low wall the lead can find (no spot named: I cannot see the map)
A spawned prop does not work: the host's probes take map geometry only (`RayHit::entity == 0`; the engine's cached collision has no spawned objects). The class is decided by
two of the trajectory check's sweeps, so two ctl rays tell it before any shot. With the ped's feet at (x, y, z) in GTA coordinates and (dx, dy) the unit direction from Trevor
to the ped:
- `ray x y z+1.0 x+1.7*dx y+1.7*dy z+1.0` (block B, the chest probe): must hit.
- `ray x y z+1.55 x+1.9*dx y+1.9*dy z+1.55` (block C, the upper probe): must miss, or hit more than 0.25 m farther than the first.
Both true: kind 5, the upright lean (react_webbed_wall_low). Both hit at about the same distance: kind 6, the hang. So any map wall, kerb wall or planter between about 0.8 and
1.1 m high with the ped up to 1.4 m in front of it; combat_check's `--heading` and `--dist` place the ped once Trevor stands facing such a wall (`--dist` = Trevor's distance
to the wall less about 1 m). The rays are GTA's shape test, the host's sweeps the cached collision: for map geometry they agree, a fence or a hedge may not.

### For the next worker (the order the lead gave)
1. **0x4bd5f0** (492 instructions, 35 calls; caller 0x4b2810; it ends in the queue 0x327c590 and 0x4b1ad0(this, 0x15, 0, 6)). Read in part in round nine (the feature record
   in: +0 point, +0xc normal, +0x24 target, +0x34 kind; the up vector is the bot's up, or its forward for kinds 7 / 8, projected onto the wall plane unless parallel within 1e-4
   by 0x4c1640). The request it builds is BotStateWallStuck's (docs/re/web-shooter.md "Round seven: Layout"). dev/webshot-4 / 5 have both ends recorded (hooks wallstuck_request:
   the behavior's 0x500 bytes and the feature; wallstuck_enter: the request's 0x100 bytes), so a replay can stand beside the oracle. Then BotStateWallStuck's port
   (port/botstate/wall_stuck.cpp, 86 million oracle checks) can replace HostEnemies::webWall's rules; its Env list is tests/botstate/wall_oracle.cpp.
2. **The weapon**: the try-fire (ported: msm2/weapon_web_shooter.h) needs the input read 0x1859a30 (structure in the notes, "Round ten"), the slot states (0x3676910 behind
   0x3738420) and the fire modes (0x3984880); the Firing state is 0x146ec80 (OnEnter), 0x146f900 (its timers, from the fire animation's record), 0x1471710 (the Local's
   CheckTransitions) with 0x146e350 / 0x146e150 and the batches 0x14702a0 / 0x1470990. The takes' numbers to meet: press to Firing 3 .. 5 frames, Firing to the shot 2 .. 3,
   third press to the effect 15, Firing 39 frames long, +0x17c 0.1333.
3. **0x4a84d0** (the behavior's vf4, 567 instructions: the wall window's countdown and the call of 0x4b2810) and **0x62d5d0** (the default seed: the mover's vf +0x80, the
   bot's states through 0x3675a90, 0x8333d0 / 0x833130).
What cost time in the oracles of round twelve, so it need not again: a stub that fills a caller's stack object must stay inside it (the query description is at most 0x20
bytes; 0x40 of 0xff overwrote the caller's locals); a CRT import is stubbed by writing its import slot (0x529b8b0 behind the thunk 0x506fcb3), not the thunk; the paths that
take a thread-safe static (the owner without an object) cannot run under the oracle, so the images always have an object; inputs must reach every branch a mutant can touch
(one survived until the mover offsets were widened).

## 10-13 (Round fourteen, claude: a new worker) The request builder 0x4bd5f0 ported; the wall stick hosted on BotStateWallStuck's port

Rebased on main fcc7d05f7 (clean). No game was started; nothing here was seen live. Of the three items given, item 1 is done; **items 2 (the seven frames per
shot: the try-fire's callees and the Firing state) and 3 (the wall window's countdown 0x4a84d0 and the default seed 0x62d5d0) are NOT started**: this worker's
context went into item 1 and into one finding about the tall wall's clips (below). Addresses and layouts: docs/re/web-shooter.md "Round fourteen of claude-rangedtarget".

### 1a. 0x4bd5f0 ported (4e8868677)
port/botstate/wall_request.cpp `WallStickRequest` (declared in msm2/wall_hit.h with its Env, one virtual per callee): the request's constructor 0x895ea0, the up vector
(the bot's up, its forward for kinds 7 / 8, projected onto the wall plane; (0, 1, 0) when parallel within 1e-4, 0x4c1640), the wall entity's space (its joint's
matrix, or its object's when that is not orthonormal within 0.01, 0x3119160; carried by its moving surface first), the second joint, the attach mode, flag 8, and the
queue (the parallel update's deferred queue too).
- botstate_wall_request_oracle: 1,000,000 cases, 0 mismatches (seeds 1 and 7; seed 1: 285,612 requests on kinds 7 / 8, 119,138 with the up left (0, 1, 0), 485,254
  in a wall entity's space (the joint kept 82,115 times), 194,276 carried by a surface, 112,411 deferred; attach mode 0 / 1 / 2: 217,839 / 289,260 / 268,938). The
  original's own 0x4c1640, Normalize, 0x3119160, Mat4_Mul and Mat4_InverseAffine run; the request's base stub fills the 0x7c bytes with the case's pattern, so every
  byte of the queued request is compared.
- Code mutants at 300,000 cases: 14 of 14 caught: the edge kinds taking the up 77,477; parallel within 2e-4 1,375; the second joint without the edge kinds 47,482;
  orthonormal within 0.012 1,901; the normal with the translation 105,411; the tracker's byte inverted 91,514; flag 8 from bit 1 81,810; the third row's fourth
  element not tested 18; attach mode 1 for any reaction kind 17,324; the carried normal dropped 45,219; deferred without the slot 25,217; a scale of 0 dividing
  13,052; the tracker's effect not tested 51,068; a dropped joint keeping the joint matrix 26,084.
- botstate_wall_request_replay (dev/webshot-5 frame 4119, dev/webshot-4 frame 3998; hooks wallstuck_request and wallstuck_enter): 2 requests, 12 checks, 0 differ.
  The port's own work in it: the point, the normal, the up vector by bits (with the bot upright, which the take does not record), the joint, the kind, the damager
  and the damage hash from the behavior, the constructor's words. Answered back from the recorded request, so not checks: the base's bytes, the second joint's
  component, the attach mode's parameter, flag 8. Both takes: kind 5, second joint 0, attach mode 1, flags 1, probe length 1.5 (the constructor's constant: it is
  not WallStickDistance times anything).
- One oracle pitfall more: the static identity 0xa019980 is filled at run time in the game; the image has zeros there (the first run had 496 of 20,000 off by it).

### 1b. Hosted (cab2cd970): the builder in webshooter.cpp, BotStateWallStuck's port on the bot host
- webshooter.cpp `WallStick`: the wall check's stick answer runs `WallStickRequest` and queues its 0x7c bytes to `MeleeGuests::webWall(ped, request)` (the
  three- and four-argument webWall are gone). The host's answers for a GTA ped, named in the code: upright at the ped's matrix, its web tracker with its effect, no
  webbed status component (the takes' second joint is 0), the static world, no reaction parameter, the +0x6c / +0x68 components absent, 0x16c6f70 / 0x9fa520 /
  0x4b1ad0 not read (no-ops).
- gta/plugin/src/msm2host/wallstuck.h (new, header only so the seven test targets that compile enemy.cpp need no change): `HostWallStuck`, the ported state's
  OnEnter / Update / LateUpdate over the bot's graph, body and World. HostEnemies::webWall enters it; the pinned branch of frame() runs it. Gone from enemy.cpp: the
  hand-set basis, the pinTo / pinning move, the two-clip list, the unconditional kill. MSM2's now: the pivot and its target, the body's forward and up (Directions),
  the hold time (the intro's AnimMotionStoppedEvent, from the graph data), the speed, the intro's rate, the held class when the intro is within 0.05 s of its end,
  the arm probes, the kill event (handed to World::hitPed), the web patch's frame.
- The blanket's record (HostWebShooter::takeWallSticks, read by claude-weblines' blankets in ported.cpp) is now due when the state creates its web patch
  (`MeleeGuests::takeWebPatches`, polled by the shooter's status frame): seen by a temporary trace in webshooter_host, the request at 2.5167 s and the record at
  2.5500 s (two frames; MSM2: the patch the frame after the enter, the shooter hears of it one frame late by the call order). No kept check covers that hand-over:
  the rig's traversal shows no blanket sheets.
- STAND-INS left in wallstuck.h, each named there: the graph's warp query 0x28c7f70 (a straight move at the state's speed until the hold time; the take eases in),
  the mover's move (the body is put, no collision), slot 26's two carried graph variables, React_Webbed_Partial (requested, not shown), the push-off cast (no
  actor), the hit react component (none: see the finding), AnimWallStuckOffsetEvent (0.165 / 0.1 stay), the patch (a flag for the blanket). Kind 7 is still refused
  in webshooter.cpp (untested, no hosted case).
- What was read on the way (docs): 0x28cc750 is the playing instance's time, 0x28cb900 "ends within the threshold at its rate" (Hex-Rays drops the compare: setae
  in the disassembly), 0x28ce590 sets the playing instance's rate, 0x3256ed0(actor, 0x0faac5e2) is the time of AnimMotionStoppedEvent in the playing instance; the
  state's +0x148 is a velocity (0 in the take).

### Finding: the tall wall's clips need tags the host does not set (the head-down hang is not established as MSM2's choice)
OnEnter calls the hit react component before it picks the clips: 0x69cb80(component, 0x69acb0(component), 1) and 0x69cfd0(component, the wall normal, 0). Read
from Hex-Rays only: 0x69cfd0 sets kDirection 0x4548da6 (Up, South, North or Down) and a tag 0xbe7c310b (0xdfd4a4b0 / 0xcfb5a269); 0x69cb80 sets tags 0x6352d6c7
(0xaf7494f1 / 0xeb10515f), 0x70f2c5d8 and 0xf4550cee. The host has no such component: it sets kDirection South or North from the ped's facing (since round seven).
Under South or North the tall classes resolve NO clip in the ported graph (the instance's duration is the 0.033 s default; probed for React_Webbed_ToWall and
React_Webbed_Wall: real clips only with kDirection unset, Up or Down), and `BakedClips::corners` then matches its first baked variant vacuously: the plugin shows
react_webbed_towall_vbc5c138d / react_webbed_wall_v82cee5da (clips 2784bfee / c7770515: two of the class's variants keyed by the unported tags). So the pose the
lead saw on the plaza's wall is one of MSM2's tall variants picked by the bake's fallback, not by MSM2's rule, and the state sees a one-frame intro: the body is
placed when 0.033 s have passed and the held class starts at once (webshooter_host: 2 frames after the stick; the low stick's warp takes 3 .. 4). The low classes are
keyed by kDirection alone and resolve (the takes' South variant). Next: port 0x69cfd0 and 0x69cb80 (they also replace the facing rule), then the tall stick has
MSM2's variant and its real intro.

### Tests (tools/capped.sh, ulimit -c 0; load 6 .. 14)
- enemy_host: the wall scenario on the port, against dev/webshot-5's frames: the web patch 1 frame after the enter (the take: 4119 -> 4120), the body within 1 cm of
  its place 4 frames after it over the take's 0.886 m (the take: 4123), the held class 11 and 13 frames after it for the two facings (the take: phase 1 in the 11th
  update; intros 0.23 and 0.27 s), one kill, the body 0.165 off the wall point with the pivot 1.0 over the root, back or face to the wall; a kind 6 request: the tall
  classes, the root 0.30 over the ground. Mutants of wallstuck.h: 4 of 4 caught (the enter's frame updating 4 checks, the intro never done 7, the warp at 170 m/s 2,
  the kill not handed on 3).
- webshooter_host: all checks ok; changed: the tall wall's move after the stick (1 .. 4 frames, with the finding's reason), new: the low obstacle's warp over 3 .. 4 frames.
- ctest after the last code change, 19 tests, all pass: enemy_host, webshooter_host, webstrike_host, webwhip_host, webthrow_host, airfire_host, melee_weblines_host,
  ranged_target_host, melee_manager_host, melee_range_host, kick_host, finisher_press_host, takedown_press_host, and the six botstate wall oracles. enemy.cpp,
  webshooter.cpp and wall_request.cpp pass the mingw compiler's syntax check with claude-weblines' build-mingw flags; the plugin's cross build and the rest of ctest
  were not run.

### Shared files touched
traversal.h (`MeleeGuests::webWall(int, const uint8_t* request)` replaces the two older overloads; `takeWebPatches`), enemy.h (the same two, `webPatches_`),
enemy.cpp (the Bot's `wall` in place of pinTo / pinning, webWall, the pinned branch, one include), webshooter.cpp / .h (`WallStick`, the behavior's damager, damage
hash and owner, the bot object's up row, pendingSticks, the status frame's poll; comments), tests/host/webwhip_host.cpp (its fake's signature), tests/host/enemy_host.cpp,
tests/host/webshooter_host.cpp, tests/botstate/CMakeLists.txt, port/botstate/CMakeLists.txt, msm2/wall_hit.h, PENDING.md (row 32). wallSticks / takeWebHits /
takeWebbedOpen keep their records; only the wall record's frame moved.

### What the lead should look at in GTA
1. `--button RB --peds 1 --presses 4 --gap 0.7 --dist 8.6 --heading 100` (the plaza's tall wall): pinned, `enemy_bots=<ped>:3`, the same tall clip as before
   (v82cee5da); the body now snaps to the wall one or two frames after the flinch (no three-frame carry: the finding), the net two frames after the stick. A fatal
   or a ped left standing is a failure.
2. The same before something 0.8 .. 1.1 m high (round thirteen's two rays): the low stick: the ped is carried to the obstacle over 3 .. 4 frames, the lean
   React_Webbed_Wall_Low from about 0.2 s after the stick, its back to the obstacle when it faced Trevor.
3. `--button RB --peds 1 --presses 4 --gap 0.7 --dist 6` and the same with `--survive`: unchanged (knock-back; dead at about 3.1 s / alive).

### For the next worker
1. 0x69cfd0 and 0x69cb80 (the finding): with them the tall stick's variant and intro are MSM2's and the facing rule in HostEnemies::webWall goes.
2. Item 2 as the lead gave it (the weapon: 0x1859a30, 0x3676910, 0x3984880, the Firing state 0x146ec80 / 0x146f900 / 0x1471710): not started.
3. Item 3: 0x4a84d0 and 0x62d5d0: not started. The window's countdown is still webshooter.cpp's kWallCheckAfter / kWallWindowFrom.
4. The graph's warp query 0x28c7f70 (the ease of the carry), the mover's move 0x32e8710 / 0x3514690.


## Lead review of round fourteen, merged with claude-weblines nine (2026-10-13 08:50)

Rebased on main 7f64ed5c5 (enemy.cpp: the Bot keeps `flung` of claude-yankport sixteen beside the new `wall`; pinTo /
pinning are gone), stacked with claude-weblines nine in the lead's tree, whole tree built; 24 + 19 tests pass
(botstate_wall_request_oracle, enemy_host 42 checks, webshooter_host 46, the other wall oracles, the host tests).
A mutant of mine in the builder (the feature's joint test made > 0, the +0x68 component's flag written as 4):
botstate_wall_request_oracle fails.
Live (GTA booted 08:35, the stacked build), no fatal: s7-wall (three RB at the plaza's tall wall): pinned,
enemy_bots=<ped>:3; on the frames the wrap on the torso after the first hits, then the ped on the wall head down in
the net, as before the round; s7-open: dead at 3.11 s.
A correction to my review of round twelve, which the worker found: I wrote that the head-down hang is "MSM2's
tall-wall stick". It is one of MSM2's tall variants, but picked by the bake's fallback: the tall classes resolve no
clip under the direction tag the host sets, and MSM2 sets four more tags there (0x69cb80 / 0x69cfd0, not ported).
Which variant MSM2 would show on that wall is not known.

## 10-13 (Round fifteen, claude: a new worker) The tall wall's variant is MSM2's pick; BotConfigHitReactGame's defaults; the weapon's input read

Rebased on main 499ca88b9 (clean). No game was started; nothing here was seen live. Of the three items: **item 1 is done** (ported with an oracle, hosted, shown offline);
**item 2 is NOT done**: one of its callees is ported (WeaponGame's input read 0x1859a30, not hosted) and what makes the seven frames is read (below), the try-fire is not
hosted and the Firing state is not ported; **item 3 is NOT started** (0x4a84d0, 0x62d5d0, the warp query 0x28c7f70): kWallCheckAfter / kWallWindowFrom and the
re-seed by distance are as they were. Addresses and layouts: docs/re/web-shooter.md "Round fifteen of claude-rangedtarget".

### 1. The tall wall's variant (8a025ba44, 6fbf4d73a, 4fd4d018e)
- Read from the disassembly, ported (port/botstate/hit_react_tags.cpp, msm2/hit_react_tags.h): 0x69cb80 (the pose tags), 0x69cfd0 (the direction tags), 0x69acb0 (the
  joint: the config's ActorOrientationJoint, "spine" by default) and 0x32577b0 (the latest event of a type). The tag names (data/re/hashnames.tsv): kDirection
  0x04548da6 {South, North, Up, Down}, kImpactSpeed 0xbe7c190b {Slow, Fast}, kChestFacing 0x6352ddc7 {Up, Down}, kZAxisFacing 0x70f2b9d8 {TowardsHead, TowardsFeet},
  kUprightStyle 0xf455132e {UpsideDown, Upright}, and the graph's float Speed 0x16753237.
- botstate_hit_react_tags_oracle: 1,000,000 cases, 0 mismatches (seeds 1 and 7; seed 1: the pose tags set 919,979 times, the chest facing overridden by an event
  241,083 times, upright / upside down 513,934 / 295,360, South / North / Up / Down 327,801 / 531,310 / 89,244 / 51,645, 349,402 on an instance's own tags, the
  latest event found 413,661 times). The original's own turn about x 0x3129480, EngineSinCos, EngineAtan2, Handle_Get, the registry lookup, 0x32577b0 and the event
  object's destructors run; the joint lookups, the mover's vf27, the event query 0x32566c0, the event object's constructor / defaults / read and the tag writers
  are logging stubs.
- Code mutants at 300,000 cases: 23 of 24 caught: chest.y >= 0 9,067; the z axis from the third row 143,821; pitch >= 25 5,783; the max's operands swapped 3,873;
  the speed's floor 3.5 420; the override on an equal time 28,722; normal.y >= 0.9 5,381; the Up test without NaN 11,235; South on a dot of 0 60,734; Slow without
  NaN 30,049; Speed over 9 105,310; the instance's pin count not read 21,960; the latest event's upper bound 54,366; its lower bound without NaN 10,682; the pose
  tags' window 0.066 144,053; a scale of 0 dividing 1,868; the turn's sign 13,354; the flat length without its gate 16,255; the payload's tag bit not read 23,839;
  the object's +0x5f not read 22,413; the motion's forward from the filtered object 730; the joint from config +0x80 239,889; the clamp's order 3,369. The one that
  survived is equivalent (`0 <= along` as `0 < along`: the sign only matters where |along| > 3; at 0 the turn is by 0).
- Hosted (wallstuck.h): the state's own calls (OnEnter: 0x69cb80(component, 0x69acb0(component), 1), then 0x69cfd0(component, the wall normal, 0)) reach the port
  through a component image; HostEnemies::webWall's facing rule is gone. The host's answers, each named in wallstuck.h: the joints are the pose of the bot graph's
  newest layer-0 instance at its time (MSM2: the object's joint array, last frame's blended pose); a bot whose graph plays nothing stands (STAND-IN: spine 1.0 m,
  head 1.65 m, upright); the mover's speed is the bot host's velocity of the bot; the chest facing events are the graph data's (the query's time moved by the
  instance's start offset as 0x32566c0 does: read, not oracle-checked); the orientation joint is the install's (the hunter authors none: spine).
- What decides the variant (the groups' entries, read from hunter.tsag): React_Webbed_ToWall cbdf4a0c and React_Webbed_Wall (group 7893b4fd) are keyed by
  kDirection and kUprightStyle only: South + Upright 675dfc44 / 7543378b, North + Upright b7a382e8 / a5bd4927, South + UpsideDown d07e31d0 / 308d8b2b, North +
  UpsideDown 2784bfee / c7770515 (the hang the plugin showed for every tall stick: the bake's first variant), Up e6f8f86d / 68e7e640, Down 5e2eef65 / 9a65db18.
  Every ToWall variant is 0.233 s long. The Low classes are keyed by kDirection alone. kChestFacing, kZAxisFacing and kImpactSpeed key none of the four classes.
- enemy_host (82 checks, all ok) shows per case the clips and the frames; all intros run their length (the held class 11 .. 13 frames after the enter):
  | case | intro | held |
  |---|---|---|
  | tall, back to the wall (standing; and after React_ImpactWeb) | react_webbed_towall_v8afe99a9 (675dfc44) | react_webbed_wall_v82d5d93f (7543378b) |
  | tall, facing the wall (standing; and after React_ImpactWeb) | react_webbed_towall_vaa042187 (b7a382e8) | react_webbed_wall_v37df830d (a5bd4927) |
  | tall, side on (the forward across the normal: the dot is 0, not above it: North) | react_webbed_towall_vaa042187 | react_webbed_wall_v37df830d |
  | tall, back to the wall, from a pose hanging head down (React_Webbed_Hang_Upside playing) | react_webbed_towall_v06cf4724 (d07e31d0) | react_webbed_wall_veecfa812 (308d8b2b) |
  | low, back to the wall / facing it / side on | react_webbed_towall_low_v0800f3cd / vd15c6e91 / vd15c6e91 | react_webbed_wall_low_v43ea1178 / v39cb863e / v39cb863e |
  **No bake is needed**: all six ToWall and seven Wall variants are in data/anim/graph/hunter_clips.tsv.
- Host mutants against enemy_host: the pose tags not set 10 checks fail; the object's scale left 0 (every stick North) 8; the head joint from the standing
  stand-in 1 (the head-down case).
- webshooter_host (46 checks, all ok): the wall case now asks for the South / Upright variants by name and for the warp over 3 .. 4 frames (was 1 .. 4).
- **Graph data**: six of the hunter's clips have an AnimChestFacingOverrideEvent (ChestFacing: a tag value's name), which hunter.tsag did not carry (a query
  stopped the host, as it is meant to). anim/graph_data.py EVENT_TYPES has 0x11506F5E and its clear 0x94FB37C0 now, and **data/anim/graph/hunter.tsag is
  regenerated** from this branch (`data/venv/bin/python anim/graph_data.py hunter`, 1.2 s wall clock; 3,120 events, was 3,114; main's script reproduced the old
  file byte for byte first). A regeneration from a tree without this change drops the two types and the wall stick then throws.

### Found wrong on main (fixed here)
- **BotConfigHitReactGame's defaults.** msm2/status_config.h said the class sets no scalar and left unauthored values 0. Its SetDefaults (vf10 0x1d5a6f0) sets
  CanWallFlop 1, CanStickToWalls 1, CanCarHoodFlip 1, MinHighChestAboveGround 0.75, MinLowChestAboveGround 0.1, ImpactWebDistToWallStuck 1.0,
  LightWallHitDetectionDistance 1.0, ActorOrientationJoint "spine". The hunter's config (StandardEnemyHitReactConfig) authors only CanStickToWalls and CanWallFlop
  of these, so the hosted wall check ran with chest heights 0 / 0 and without CanCarHoodFlip. The struct's defaults are SetDefaults' now and the loader keeps them
  where the install authors nothing; webshooter.cpp's fallback for ImpactWebDistToWallStuck (kWallStickDefault) is gone. The finder's query gets the
  minimum chest heights 0.75 / 0.1 now (were 0 / 0) and the car hood's kinds; the rig's cases did not change. NOT looked at: the same question for WebbedConfig's defaults (BotConfigStatusEffects'
  SetDefaults; the header says they are a take's values) and for the plain shot's WallStickDistance (kWallStickDefault 1.0 is still the take's event value).
- **The tags' hashes in the notes of round fourteen** were off (0xbe7c310b, 0x6352d6c7, 0x70f2c5d8, 0xdfd4a4b0, 0xcfb5a269, 0xaf7494f1, 0xeb10515f: no such
  tags), so its probe "with the tags added" set keys nothing reads; the tall classes' key is kUprightStyle 0xf455132e, which the host never set.
- wallstuck.h's object image had a scale of 0 (+0x70 .. +0x78); nothing read it until the tags' forward did. It is 1 now.

### 2. The seven frames per shot: one callee ported, what makes them read; NOT hosted (8e7dd56ec)
- WeaponGame vf92 0x1859a30 ported (port/state/weapon_try_fire.cpp `WeaponGameReadInputs`, msm2/weapon_web_shooter.h): byte 0 the button pressed within f (since
  it went down when the user has a Firing component or component 0xb224210 with bit 4 of +0x934), or the weapon manager's two answers 0x115df10 / 0x115de80;
  byte 1 held for 0.2 s (0x1056430); byte 2 tapped within f after any hold; byte 3 tapped within f after a hold of at most the f32 global 0xc27a008.
  state_weapon_input_oracle: 1,000,000 cases, 0 mismatches (seeds 1 and 7; seed 1: its own read 731,542 times, the base's 268,458, byte 0 by the manager
  168,750). Code mutants at 300,000: 11 of 11 caught (the weakest: the user state's bit 32,896). The button cache's three questions are already ported
  (msm2/buttons.h) and hosted (HostTmInput::pressed / tapped).
- f is 0.2 on every call of dev/webshot-5 (21,870 calls, hook weapon_input).
- The install's triggers are kSingleShotTap, which is trigger kind 8 (enum 0x402910d0; WeaponTriggerDataGame.TriggerType is the mode definition's +0xc): the
  ported base try-fire asks kind 8's shot of input byte 3, the tap. So **MSM2 decides a tap at the button's release** (round six: the trigger answers "about 4
  frames after the press", the length of the harness's tap; press to Firing 3 .. 5) **and the host at its press**: that is the larger part of the seven frames.
- The global 0xc27a008 is 0 in the image and no code writes it (IDA: twelve reads; it is in the "Weapon" debug block 0xc27a000, record 0xa890128), so WeaponGame's
  byte 3 answers only a tap with a hold time of 0. Which read answers the take's taps is NOT established: WeaponWebShooter's own vf92 0x1886a60 (ported in round
  six: 0x1000001, bytes 0 and 3, while its tap hold +0x6d8 is armed and 0.25 s have not passed since +0x6d0) or the cache's hold time being 0 for a short tap
  (ButtonCacheUpdate's press delay +0x64). Who arms +0x6d8 is not read.
- NOT done: the slot states 0x3676910 / 0x3738420, the fire modes 0x3984880 from the install's TriggerList, the try-fire's caller (which maps its answer to the
  manager's slot / kind / mode: not found among the weapon's own virtuals), the Firing state (0x146ec80, 0x146f900, 0x1471710, 0x146e350 / 0x146e150, the batches).
  kFireFrames, kGroundFiringSeconds and kGroundOverSeconds are still the take's constants; webshooter_host's numbers are unchanged.

### Tests (tools/capped.sh, ulimit -c 0; load 8 .. 15)
ctest after the last code change, 29 tests, all pass: enemy_host, webshooter_host, webstrike_host, webwhip_host, webthrow_host, airfire_host, melee_weblines_host,
ranged_target_host, melee_manager_host, melee_range_host, kick_host, swingkick_host and swingkick_host_testset, finisher_press_host, takedown_press_host, the
seven botstate oracles (botstate_hit_react_tags_oracle new), state_weapon_fire_tm / try_fire / input (new) / game / manager oracles, state_weapon_config,
status_tracker_oracle. The whole tree builds (ninja -C build).
enemy.cpp, webshooter.cpp, status_config.cpp, wall_request.cpp and hit_react_tags.cpp pass the mingw compiler's syntax check with claude-weblines' build-mingw
flags; the plugin's cross build and the rest of ctest were not run.

### Shared files touched
enemy.cpp (webWall: the facing rule out, the wall state's constructor argument; EnemyAnim's constructor; BotGraph::pose beside BotGraph::joint; one include),
enemy.h (EnemyAnim::orientationJoint, BotGraph::pose), wallstuck.h, webshooter.cpp (three lines: the config's distance without the fallback), msm2/status_config.h
and port/assets/status_config.cpp (the hit react defaults, ActorOrientationJoint; the web status values are untouched), anim/graph_data.py (two event types),
msm2/weapon_web_shooter.h, port/state/weapon_try_fire.cpp, tests/host/enemy_host.cpp, tests/host/webshooter_host.cpp, the CMakeLists of port/botstate,
tests/botstate and tests/state, PENDING.md (row 32). HostWebShooter's wallSticks / takeWebHits / takeWebbedOpen records and shellHeld are untouched; nothing in
the tracker changed.

### What the lead should look at in GTA (after `data/venv/bin/python anim/graph_data.py hunter` on the merged tree; the plugin's hunter.tsag must be that file)
1. `--button RB --peds 1 --presses 4 --gap 0.7 --dist 8.6 --heading 100` (the plaza's tall wall, the ped facing Trevor): pinned, `enemy_bots=<ped>:3`; the ped is
   carried to the wall over three to four frames and held **upright with its back to the wall** (react_webbed_towall_v8afe99a9 for about 11 frames, then
   react_webbed_wall_v82d5d93f), its feet about 0.3 m off the ground, in the net. Head down as before, a snap in one frame, a fatal or a ped left standing is a failure.
2. The same with `--back` (the ped's back to Trevor, so it faces the wall): upright with its **face to the wall** (react_webbed_towall_vaa042187, then
   react_webbed_wall_v37df830d); the state turns the body to the wall.
3. The low obstacle of round thirteen's two rays, with and without `--back`: as before the round (react_webbed_wall_low_v43ea1178 / v39cb863e).
4. `--button RB --peds 1 --presses 4 --gap 0.7 --dist 6` and the same with `--survive`: unchanged (knock-back; dead at about 3.1 s / alive).
Whether the Upright variants' pose sits right on GTA's ped at the pivot 1.25 was not seen: the root 0.30 over the ground is the port's, no MSM2 take has a kind 6 stick.

### For the next worker
1. Item 2: find the try-fire's caller (the weapon's update is not a virtual of WeaponWebShooter's table; xrefs of 0x3984880 list 27 callers, 0x1897010 / 0x1897050
   and 0x187cc70 unread) and who arms the web shooter's tap hold +0x6d8; a take that dumps the four bytes after 0x1859a30 and 0x1886a60 (shot_target3.spec's
   weapon_input hook has `post regs` only: add the out pointer's bytes) settles which read answers a tap. Then the mode definitions from the TriggerList, the slot
   states, and the Firing state's five functions.
2. Item 3 as the lead gave it: 0x4a84d0 (567 instructions), 0x62d5d0, then the warp query 0x28c7f70.

## Lead review of round fifteen, merged with claude-yankport eighteen (2026-10-13 11:30)

Stacked with claude-yankport eighteen in the lead's tree, whole tree built; botstate_hit_react_tags_oracle,
state_weapon_input_oracle, enemy_host (82 checks), webshooter_host and the other wall oracles pass. The shared
data/anim/graph/hunter.tsag is this tree's (checked by regenerating: 3120 events, 95 types carried). A mutant of
mine in the pose tags (the chest's up and down facings swapped): botstate_hit_react_tags_oracle fails.
Live (GTA booted 11:05, the stacked build), no new fatal: s9-wall (three RB at a ped facing Trevor, back to the
plaza's tall wall): pinned, enemy_bots=<ped>:3; on the frames the ped is carried to the wall and held UPRIGHT with
its back to it, feet about 0.3 m off the ground, in the net. s9-wallback (the ped's back to Trevor): upright, face to
the wall. The head-down hang of rounds twelve to fourteen is gone: it was the fallback variant, as round fourteen's
worker found, and my "it is the clip, so it is MSM2's" of round twelve's review was wrong.
Not hosted: the shot's timing (8 frames against MSM2's 15: the release, not the press, by the worker's reading).

## 10-13 (Round sixteen, claude) Stopped at the merged state: what answers a tap, read from the exe; the take that decides it; hand-over

This worker's context carried round fifteen and is at its end. The branch is main 209825dce (the lead's way: old tip tagged `r15-tip`, `git rebase --onto main`), with
this section on top. Nothing was ported or hosted this round; the tree builds; no test was rerun after the rebase (no code changed).

### 1. Which read answers the takes' taps (read from the disassembly; not ported)
- **The web shooter's tap hold +0x6d8 is a burst counter, not a tap.** Its only writers in the class: vf0 0x1886790 (0, and +0x6dc / +0x6e0 from the config's
  +0x20 / +0x24), vf67 0x1887110 and vf92 (0), and the fire vf43 0x1886dd0 at 0x1886f0a .. 0x1886f82: at every fire +0x6d0 = the game time; a counter of 0
  becomes [+0x6dc] - 1 when that is above 1, else [+0x6e0] - 1 when that is above 1 and 0x3603cd0(0xb6c9270, 0x6b) answers (a perk test, not read), unless the
  fire's flag r14b is set; a counter above 0 counts down. So WeaponWebShooter's vf92 0x1886a60 answers 0x1000001 (pressed and tapped) only to repeat a burst's
  remaining shots within 0.25 s of the last fire. With a burst of 1 it never does: **the takes' taps are answered by WeaponGame's read 0x1859a30** (ported in
  round fifteen).
- **Byte 3 there is ButtonTapped(button, 0.2, maxHold = the f32 0xc27a008).** The cache's hold time (msm2/buttons.h, ported) is 0 on the press frame and grows by
  the input dt on every later frame the button is down, the release frame included; a tap of the takes' 3 .. 5 frames has a hold of 0.05 .. 0.08 s. With the
  image's 0 in 0xc27a008 byte 3 could never answer, so the global is not 0 at run time: it belongs to the "Weapon" debug block 0xc27a000 (record 0xa890128 with
  the callback 0x3b20130), which no code writes by address. **Its run-time value is not in the exe's code: a take must give it.**
- The spec for that take (the expression forms are those of re/specs/gadgets/*.spec and docs/log/msm2-harness.md's `img+`; I did not run it):
  ```
  hook weapon_input 1859a30
    max_calls_per_frame 12
    pre  regs
    pre  this    rcx 0x700
    pre  mode    [rsp+0x28] 0x40
    pre  weapondbg img+c27a000 0x10
    post regs
    post out     @rdx 0x4
  hook websh_input 1886a60
    max_calls_per_frame 12
    pre  regs
    pre  this    rcx 0x700
    post regs
    post out     @rdx 0x4
  hook weapon_fire 1886dd0
    max_calls_per_frame 4
    pre  regs
    pre  this    rcx 0x700
    post this    @rcx 0x700
  ```
  with shot_target3.spec's weapon_vf22, firing_enter / firing_exit and state hooks, and the plan `rb*3,wait:5` three times (taps), then one RB held 0.15 s, 0.25 s
  and 0.5 s (which hold still fires tells the tap time; `weapondbg` +8 gives it directly). Read from it: the four bytes per trigger and frame, the mode's +8 /
  +0xc / +0x10 / +0x14 / +0x1c of each trigger, this +0x6d8 / +0x6dc / +0x6e0 at a fire.
- Until then the host's rule could not be made MSM2's with a known number; webshooter.cpp is unchanged.

### 2 and 3. NOT started
The slot states, the fire modes, the try-fire's caller, the Firing state; 0x4a84d0, 0x62d5d0, the plain shot's WallStickDistance default, 0x28c7f70; the blended
pose and an oracle of 0x32566c0. kFireFrames, kGroundFiringSeconds, kGroundOverSeconds, kWallCheckAfter, kWallWindowFrom and kWallStickDefault are still the host's.

### For the next worker
1. The try-fire's caller: not a virtual of WeaponWebShooter's table; of 0x3984880's 27 callers 0x1897010, 0x1897050, 0x187cc70 and 0x1857780 / 0x1858060 are unread.
   The fire vf43 0x1886dd0 is where a shot leaves (round six: 3 frames after firing_enter): reading it backwards from its caller gives the Firing state's part.
2. Then the lead's order of round sixteen, items 1 to 3.

## 10-13 (Round seventeen, claude: a new worker) The RB tap by MSM2's rule: the weapon states' poll ported and hosted; the wall window's countdown

Rebased on main 26093be84 at the start (clean; the branch's commits were on main) and on main 241874d9e at the end (clean; old tip tagged `r17-tip`). No game was started; nothing here was seen live. Of the three items: **item 1 is done** (what
dev/webtap-1 shows; one value's source is not found); **item 2 is done up to HeroWeaponStateFiring's entry and NOT done from there**: the path from the button to the
Firing request is ported with oracles and hosted, the Firing state itself is read in part and not ported, so the frames from its entry to the shot, its length and its
firing-over time are still the takes' constants; **item 3 is done in part**: the window's countdown is ported and hosted, the default seed is ported and NOT hosted,
the plain shot's WallStickDistance default is the class's, the reaction kind's own update and the warp query 0x28c7f70 are not ported (the latter not read).
Addresses, layouts and the take's numbers: docs/re/web-shooter.md "Round seventeen of claude-rangedtarget".

### 1. What dev/webtap-1 shows
- **MSM2's rule for an RB press: it is decided when RB is up again.** The web shooter's four fire triggers are kSingleShotTap; the try-fire asks them for the read's
  byte 3, a tap within 0.2 s after a hold of at most WeaponSettings.TapMaxHoldTime. That value is **0.25** in the take (the block 0xc27a000, +8). The three holds: 0.15 s
  fires; 0.25 s (15 frames down) does not (the tap of any hold answers for 13 frames, the tap within the hold never); 0.5 s does nothing. While RB is down the web
  shooter is not asked at all (87 pad frames, 0 reads): the manager's gadget bit sends the poll to the four gadget weapons.
- Where the 0.25 comes from is NOT found: the class's SetDefaults writes 0.3, nothing writes the block by address, no config of the install has the type. The host has
  it as the take's value (kTapMaxHold).
- The four bytes per trigger and frame, the six trigger definitions (equal to the install's with the class defaults on all 19,079 reads), the burst counter at a fire
  (0 before and after, its limits 1 and 3: a burst of one) and the frames are in the doc.

### 2. The shot's path (c86e71955, e45d20fac, 6a765a12f)
- **The try-fire's caller is the weapon states' poll.** WeaponGame vf21 0x1858060 loops the triggers through vf22; it is called by 0x146daf0, six times in
  HeroWeaponStateDriverLocal's poll 0x146dd50 (the Local of IdleReady and of Firing); CheckTransitions' 0x146e350 turns the poll's answer into the Firing request or
  hands it to the manager for the hero's weapon transition. Of the callers the hand-over named: 0x1897010 / 0x1897050 are accessors (a manager weapon's trigger
  definition), 0x1857780 finds a tap trigger by its charge flag and hand, 0x1858060 is the loop itself (all read); 0x187cc70 is NOT read.
- **Ported with an oracle** (port/state/weapon_poll.cpp, msm2/weapon_poll.h; state_weapon_poll_oracle, four parts of 1,000,000 cases, 0 mismatches, seeds 1 and 7;
  seed 1's reach):
  | part | reach |
  |---|---|
  | the slot state 0x3738420 / 0x3676910 | clock 0x34588b0 300,781, the input time 149,910, the object's 45,214, the game time 504,095; the state changed 800,059 |
  | the trigger loop 0x1858060 | a slot firing or busy 93,111, the hand's trigger answered 215,021, another answer kept or the tail's 273,491, no change 418,377; the charged index asked 164,692, its event 77,081 |
  | the poll 0x146dd50 with 0x146daf0 and the manager's 0x115dd90 / 0x115dc50 / 0x115d990 / 0x115bac0 / 0x115d980 | a handed-in request 396,543, a gadget's answer 117,492; left with an answer 366,711, with the stored request 14,643, dropped for a pending shot 85,262, refused by the manager 207,742, nothing 325,642 |
  | the Firing request 0x146e350 with 0x115df30 / 0x115e100 | HeroWeaponStateFiring asked 171,677 (taken 120,291), handed to the manager 186,829, fired without the state 86,388, cancelled or vf78 30,874, the shot announced 29,926, nothing 526,241 |
- Code mutants at 300,000 cases: **33 of 34 caught**. Slot: the previous state always written 59,811; the input clock as the game time 45,083; bit 0 not set 150,368;
  the stamp at +0x2c 300,000; the object's clock not used 13,356. Trigger loop: kind 12 counted as busy 1,884; busy from state 2 80,841; a later answer replaces the
  kept one 49,396; the hand not compared 100,124; hand 2 folded 31,481; the tail for any result 55,718; charged index 0 refused 4,848; the event always 13,958. Poll:
  a negative dt divides 13,946; the actor flag left 40,512; no aim call for result 9 12,752; the gadget's action in two entries 27,739; slot 1 for slot 0 86,728; a
  pending shot drops any result 5,333; the stored kind kept 72,163; any handed-in result 80,244; a refused answer leaves the stored request 15,567; every gadget asked
  30,007. Request: the mode frame's equal case 1,663; mode 1 needs the hero state 23,437; the fire time always taken 24,964; a pending shot not asked 68,947; the
  manager's refusal ignored 72,053; the result as the trigger index 45,206; the shot count's bound 7,066; result 9 does nothing 54,195; result 8 leaves the words
  6,591. The one that survived (the table's first entry not restored after a gadget's poll) cannot show inside the poll: the next gadget overwrites the entry and
  nothing else reads the table.
- **The install's triggers as MSM2's objects** (msm2/web_shooter_config.h `WebShooterTrigger::Image`): the authored fields by their enum values, the rest by the
  classes' SetDefaults (0x3985960, 0x20bf550), which the loader left 0 before.
- **Replayed on dev/webtap-1** (state_weapon_poll_replay, the only take with the reads' inputs): 22,308 checks, 0 mismatches. All 19,079 recorded trigger
  definitions equal the install's (+8 .. +0x34); on each of the 3,197 frames with a read the ported loop and try-fire, given the recorded input bytes, can-fire
  and charge test answers, ask exactly the recorded reads, can-fire calls and charge tests in order for one of the hands (3,175 frames fit any hand, 15 only the
  right, 7 only the left); 22 frames answer, in 10 taps, and each of the 10 fires has the answered trigger's emitter. Mutants against it: 8 of 8 (ResponseType's
  default 19,101; AccuracyIndex's 19,079; FireSoundRange's 19,079; the tap and release types swapped 12,742; the indexes one up 19,089; the hand not compared 13; the
  loop ending at a trigger that does not answer 3,175; kind 8 on the tap of any hold 13).
- **Hosted** (webshooter.cpp): the host's "an RB press with a charge left asks for the shot" is gone. Each frame, after the hero's transitions (HostWebShooter::shots),
  the ported poll asks the web shooter's object through the ported trigger loop, try-fire (WeaponWebShooter's and the base's), input read (through the hero's button
  cache: HostTmInput), can-fire and charge test on the install's triggers; the ported request then enters Firing inside a fire state or stores the request in the
  manager, where the already hosted weapon transition reads it on the next frame. The Firing entry clears the stored request and consumes the button's press, as the
  Firing Local's OnEnter 0x14713b0 does (read, not ported): without the consume a tap fired twice (the first host run: 8 shots from 4 taps).
- **A new shot is not moved on its creation frame** (dev/webshot-5: the fire 4108, the first homing_update 4109, the hit on the eighth update 4116, the effect 4117);
  the host moved it at once and was a frame short.
- **webshooter_host: 54 checks, all ok** (was 46), with the numbers asked for, taps of four frames as the takes':
  | | MSM2 (dev/webshot-5) | host before | host now |
  |---|---|---|---|
  | press to HeroWeaponStateFiring (from idle) | 5 (4066 -> 4071; "3 .. 5") | 0 | 5 |
  | Firing to the shot, first / later | 3 / 2 | 2 / 2 | 3 / 2 (STAND-IN: the takes' counts) |
  | press to the shot, first / later | 8 / 6 | 2 / 2 | 8 / 6 |
  | third press to the effect at 7.65 m | 15 (4102 -> 4117) | 9 | 15 |
  | Firing's length, the firing-over time | 39 frames, 0.1333 s | the takes' constants | the takes' constants (NOT ported) |
- Host mutants against webshooter_host / airfire_host: 8 of 8 (the tap's maximum hold 0.05 s: 45 checks fail; no consume at the Firing entry 11; the first shot two
  frames after the entry 2; the manager's idle mode 1: 45; the web shooter in a slot the poll does not ask 45; the poll after the Firing state's shot 3; a new shot
  moved on its creation frame 1; half a charge 45).
- **What is still the host's in this path** (each named STAND-IN in webshooter.cpp): the hand pick 0x115bae0 (the hands take turns); WeaponBase's can-fire
  0x3734bc0 (true: 19,079 of 19,079 in the take); the charges (the host's counter through the ported charge test); the manager's forced fire 0x115df10 / 0x115de80
  (none); the base input read 0x3734fa0 of the two triggers without a button (none: the perfect dodge shots); the trigger slots (always idle: the fire's own slot
  state 3 is set and left between two polls in the take); TapMaxHoldTime (the take's 0.25); the web shooter's manager slot (0; the poll asks 3, then 0) and no gadget
  weapons, so the web shooter is asked on every frame, RB down or not (MSM2 asks the gadgets while RB is down; a tap's bytes come after the release either way); and
  **how long a stored request lives when no fire state takes it: the tap's 0.2 s window** (MSM2 keeps it until the manager may not fire, which the ability lock's veto
  0x13, not hosted, decides; without that veto a tap in a state that has no weapon transition would fire whenever the next state asks).
- **NOT done: HeroWeaponStateFiring.** OnEnter 0x146ec80, the Local's OnEnter 0x14713b0, CheckTransitions 0x1471710 and 0x146e150 are read; the timers 0x146f900
  in part (where +0x17c and +0x180 come from: the hero's weapon config and the time of an event in the fire animation); the batches 0x14702a0 / 0x1470990 and the
  fire vf43 are not read. kFireFrames (now with kGroundFireFrames 3, kGroundReFireFrames 2, kAirReFireFrames 3), kGroundFiringSeconds and kGroundOverSeconds remain.

### 3. The wall check's timing (b0ab17882, afbb1545c)
- **The countdown** (`WallWindowStep`, the head of 0x4a84d0): botstate_wall_window_oracle, 1,000,000 cases, 0 mismatches (seeds 1 and 7; seed 1: the delay running
  611,134, the window counted down 192,689, spent 103,804, nothing left 92,373). Its first run had 12,410 mismatches: my port ended the delay on a dt that is not
  a number, the original takes from it. Mutants at 300,000: 5 of 5 (that one 3,779; a delay equal to the dt 4,685; an unordered window cleared 7,307; a window equal
  to the dt subtracted 106; the delay left 107,307). Hosted: the host's `window - (time since the start - one frame)` is gone with kWallWindowFrom; per webbed ped the
  two words are counted down by the port. By MSM2's own floats a 0.1 s window at 1/60 s steps is spent one update later than the host had it (five steps leave
  0.0166666731, above the dt): webshooter_host's open-ground blow is 8 frames after the reaction's start, was 7. Host mutants: 3 of 3.
- **Still the host's**: kWallCheckAfter (the first update two frames after the reaction's start, the takes' one call) and asking the wall check on every update: the
  reaction kind's own update 0x4bfa40 is read as far as its three calls and not ported.
- **The default seed 0x62d5d0** (`TrajectoryDefaultSeed`): botstate_wall_default_seed_oracle, 1,000,000 cases, 0 mismatches (seeds 1 and 7; seed 1: the first
  state 249,649, the second 225,220, the third 210,519, the mover's own 314,612; an earlier seed 500,047, its displacement kept 132,789). Mutants: 5 of 6 (the first
  state's gravity by size 37,654; the second's by sign 34,298; the third's swapped 94,384; the mover's gravity without its flag 37,744; an unordered pair takes the
  new displacement 4,453); the survivor is equivalent (the half taken before the product: a factor of 0.5 is exact). **NOT hosted**: the host still builds the
  component anew and seeds by distance on every check; hosting the seed needs the component kept across the window's frames and 0x4bfa40's order.
- **kWallStickDefault is gone**: the plain shot's 1.0 is ShotWebShooterPrius's SetDefaults value (vf10 0x1c2e910), now the loader's default for that class.
- The warp query 0x28c7f70: NOT read.

### Found wrong on main
- The host moved a new shot on its creation frame (above).
- tests/host/airfire_host.cpp compared the take's "Firing re-entry to the shot" with the host's "press to the shot" (equal only while the host fired at the press).
- msm2/web_shooter_config.h left the triggers' unauthored fields 0 (RoundsPerSecond, ChargeTime; ResponseType and the indexes were not read): nothing used them.
- msm2/weapon_web_shooter.h still described +0x6d0 / +0x6d8 as a tap's hold (round sixteen found the burst counter): the comments say so now.

### Tests (tools/capped.sh, ulimit -c 0; load 0.4 .. 14; a wait at the end while others' jobs had it at 27)
ctest on the branch rebased on main 241874d9e, 32 tests, all pass: enemy_host, webshooter_host (54 checks), webstrike_host, webwhip_host, webthrow_host,
airfire_host, melee_weblines_host, ranged_target_host, melee_manager_host, melee_range_host, kick_host, swingkick_host, finisher_press_host, takedown_press_host;
state_weapon_poll_oracle (new), state_weapon_try_fire / input / game / manager / fire_tm oracles, state_web_shooter_input_oracle, state_weapon_config; the
botstate oracles wall_window (new), wall_default_seed (new), wall_setup, wall_trajectory, wall_trajectory_probe, wall_hit, wall_request, wall, hit_react_tags;
status_tracker_oracle. state_weapon_poll_replay on dev/webtap-1 (not in ctest, as the other dev take replays): 22,308 checks, 0 mismatches.
swingkick_host_testset passed before the rebase (134 s), not rerun after it. The whole tree builds (ninja -C build). webshooter.cpp, ported.cpp,
web_shooter_config.cpp, wall_setup.cpp, wall_trajectory.cpp and the new weapon_poll.cpp pass the mingw compiler's syntax check with claude-weblines'
build-mingw flags; the plugin's cross build and the rest of ctest were not run.

### Shared files touched
gta/plugin/src/msm2host/ported.cpp (one line in webShooterFrameIn: the button cache in place of the RB bit), webshooter.h (WebShooterFrame::input for fireDown; the
header's account), tests/host/ped_world.h (Result::shotFrames: two lines), tests/host/airfire_host.cpp (the presses five frames earlier so the entries stay where
they were; the later tap's shot measured from the tap's read), msm2/weapon_manager.h (four fields named in the padding: +0x8d0, +0x8f1, +0x930, +0x934),
msm2/web_shooter_config.h and port/assets/web_shooter_config.cpp, tests/state/weapon_config_test.cpp, msm2/wall_hit.h, msm2/wall_trajectory.h,
port/botstate/wall_setup.cpp and wall_trajectory.cpp, msm2/weapon_web_shooter.h (comments), the CMakeLists of port/state, tests/state and tests/botstate, PENDING.md
(the web shooter row). enemy.cpp is untouched; HostWebShooter's wallSticks / takeWebHits / takeWebbedOpen records and shellHeld are untouched.
No bake or import step is new.

### What the lead should look at in GTA (gta/harness/combat_check.py)
1. `--button RB --peds 1 --presses 4 --gap 0.7 --dist 6`: as before the round (three webs, the knock-back, dead), each shot later: the first leaves about 0.13 s
   after its press and the later ones about 0.1 s (was 0.03 s), so the ped is webbed about 0.1 s later than before. A run with no shot at all would mean the plugin's
   button snapshot does not answer a tap of kUseGadget 0x9d43c80f on RB (the rig's does).
2. `--button RB --peds 1 --presses 1 --hold 0.15 --dist 6 --survive`: one web (a hold under 0.25 s is a tap).
3. `--button RB --peds 1 --presses 1 --hold 0.4 --dist 6 --survive`: **no shot** (MSM2's rule; before the round the press fired).
4. `--button RB --peds 1 --presses 4 --gap 0.7 --dist 8.6 --heading 100`, and with `--back`: pinned as before (upright, back or face to the wall, in the net).
5. `--button RB --peds 1 --presses 4 --gap 0.7 --dist 6 --survive`: alive, webbed for the effect's time.
6. A jump with RB in the air (the air shot): the state starts when RB is up again, about five frames after the press, and shoots as before.
A fatal with "is not hosted" names the path the host does not have (the weapon's unhosted answers throw).

### For the next worker
1. HeroWeaponStateFiring: the batches 0x14702a0 / 0x1470990 (what fires the shot and moves the phase +0x108), the rest of 0x146f900 (the config behind
   0x107db70: its class and the install's file; the event 0xf1e15095's time in the fire animation), CheckTransitions 0x1471710; then the take constants go.
2. 0x4bfa40 / 0x4bc740 (when the reaction asks the wall check) and the component kept across the window, so the default seed can be hosted; 0x28c7f70.
3. The hand pick 0x115bae0; TapMaxHoldTime's source; 0x187cc70.

## Lead review of round seventeen (claude, 2026-10-13)

Cherry-picked on main d31a3614b in data/worktrees/claude-phase1 with claude-yankport round twenty-one; one build.
- [run] state_weapon_poll_oracle, botstate_wall_window_oracle, botstate_wall_default_seed_oracle, state_weapon_config, webshooter_host,
  airfire_host, webstrike_host, webwhip_host, melee_weblines_host, status_tracker_oracle: pass. state_weapon_poll_replay is not a ctest
  name on this tree; I did not run it.
- Lead mutants: `WallWindowStep`'s `left >= dt` for `left > dt`: botstate_wall_window_oracle fails; the poll's frame test
  `hero >= modeFrame` for `>`: state_weapon_poll_oracle fails. Restored, both pass.
- Live (GTA, plaza), no fatal line:
  - r17-rb4-20261013-060407 `--button RB --peds 1 --presses 4 --gap 0.7 --dist 6`: stationary_fire, the ped dead at 3.25 s.
  - r17-tap `--presses 1 --hold 0.15 --survive`: fires. r17-hold `--hold 0.4 --survive`: no shot, the hero stays idle (MSM2's rule: a
    press longer than the tap's hold time does not fire; before this round it fired).
  - r17-wall `--presses 4 --gap 0.7 --dist 8.6 --heading 100`: the ped is pinned upright in the net on the tall wall (sheet looked at);
    the script's rc=1 is its "ALIVE" line, as in every earlier wall run (a pinned ped is not dead).
  - r17-live `--presses 4 --survive`: alive.
- A player-visible change to know: holding RB for more than 0.25 s no longer shoots a web.
- Next: HeroWeaponStateFiring (the last take constants of the shot's timing) with a fresh worker.

## 10-13 (Round eighteen, claude: a new worker) HeroWeaponStateFiring ported and hosted: the shot's timing is the install's

Rebased on main c649be879 at the start (clean). No game was started; nothing here was seen live. Of the four items **item 1 is done** (the state ported with an
oracle, replayed on three takes, hosted; the six take constants of the brief are gone; two air constants remain, with the reason) and **items 2, 3 and 4 are NOT
started** (one lead for item 3 is written down below; nothing of it is established). Addresses and layouts: docs/re/web-shooter.md "Round eighteen".

### 1. What the takes' "3 / 2 frames" were (read from dev/webshot-4, -5 and airfire-1; run: state_weapon_firing_replay)
- **The shot leaves when the phase's time has reached 0.0333 s**, HeroGadgetConfig.DefaultFireTime (configs/hero/hero_gadgetconfig.config; the class default is
  0.1). The phase (+0x108) is a timed state on the **hero actor's own clock** (flags bit 3, the handle at +0x110), set by OnEnter. The update 0x1470ff0 runs in the
  batch 0x146eff0 on every frame from the entry's own (the take's order in a frame: the triggers' read, firing_enter, firing_batch).
- Two frames of the takes are 32.8 .. 34.2 ms, so the shot leaves two or three frames after the entry by the frames' own times: 3414 -> 3417 (16.38 + 16.84 ms),
  3422 -> 3424 (17.22 + 16.51 ms). It is **not** "three from idle, two on a re-entry": dev/webshot-5 has 4626 -> 4628 (an entry with the hero's state, two) and
  4643 -> 4646, 4661 -> 4664, 5175 -> 5178 (re-entries, three). Rounds ten to seventeen read that rule out of too few chains; the constants built on it are gone.
- **The state's length is 0.6333 s** (the fire time + HeroAimDualFireData.AimDuration, class default 0.6): the update sets phase 4 on the first frame at or past
  it and the Local's CheckTransitions asks for HeroWeaponStateIdleReady on the next: the takes' 39 frames. **The firing-over time is 0.1333 s** (the fire time +
  DefaultPostFireInterruptTime, class default 0.1). Every exit dump of the three takes (37) has these three values, stance 3 and the hand's animation.
- In the air the same values hold; the clock is the hero's under the shot's slow motion (the take's phase times advance 14.4 ms a frame there, 0.85 of the frame's),
  which is why a re-entry in the air took three frames in 5 of 5 and the state lives 44 frames.

### 2. Ported with an oracle (d38da0aa4, 6f5e5bf59; port/state/weapon_firing.cpp, msm2/weapon_firing.h; state_weapon_firing_oracle)
Six parts of 1,000,000 cases, **0 mismatches, seeds 1 and 7** (seed 1's reach):
| part | reach |
|---|---|
| the timed state's time 0x3676890 | clock 0x34588b0 199,457, the input time 100,553, the object's 519,836, the game time 180,154; 0 for a set in the future 249,918 |
| the init vf10 0x146e870 | every case |
| the timers 0x146f900 | not animated 451,370; stance 0 54,640, 1 54,899, 2 54,714, 3 274,422, 4 55,006, other 54,949; the hip fire's path 65,222; phase 1 84,436, 3 737,166, 4 178,398; a fire time of 0 where the animation is needed 82,371 |
| OnEnter 0x146ec80 (with 0x14721c0, 0x115bee0, 0x115b6c0, 0x115ca80 and the timers) | the result 9 220,814; the left hand 422,765; a manager slot selected 807,292; +0x8f0 bit 2 cleared 508,738; the least interval 756,983 |
| the update 0x1470ff0 with the fire 0x146f3d0 | phase 1 50,220, 2 50,170, 3 749,505, other 150,105; the shot fired 198,520, by the other weapon 35,745, another trigger 22,979; still pending 158,360; phase 4 from 3 418,815; a fire time or length equal to the phase's time 299,773 |
| the Local's CheckTransitions 0x1471710 with 0x146e150 | a state requested 401,998: HeroWeaponStateFiring again 195,463, IdleReady 206,535; the slot's key equal 361,150; a release handled 99,372 |
- The first run of the whole oracle had 0 mismatches; the first build crashed in the exe (OnEnter reads the actor's component 0xb1f1e20 without a test: the cases have it).
- **Code mutants at 300,000 cases: 40 of 42 caught.** Time: a set in the future not 0 75,081; the object's clock not used 195,064. Init: the clock's bit 3 not set
  59,877; not animating 300,000. Timers: the passive flag without the manager's test 10,286; stance 2's fallback the hip time 1,270; the hip fire with the default
  time 5,320; the rate for a fire time of 0 1,696; the length from PostFireDuration 98,343; the over time from the stop driver time 98,333; the blend out for a hold
  not above 0 2,377; the tap's kind 8 not a fire kind 160,889; the phase's flag bit 0 kept 214,331; the charge-up's phases swapped 10,765; the fire time kept without
  the animation 23,346; stance 3's hand weights swapped 98,903. Enter: hand 2 taken 53,449; the manager's last hand not written 300,000; the slot selected for the
  other hand 240,283; the stance always 3 150,041. Update: the shot only after the fire time 18,805; a length of 0 ends the state 15,868; a negative fire time fires
  14,830; the length's time before the pending shot 39,386; the manager's stance 2 ends stance 2 3,543; stance 3 ends with its animation 41,138; phase 2 always waits
  for the animation 7,431. Fire: the other weapon on one test 9,228; the other trigger for a variable of 0 5,949; the manager's bit 2 for bit 3 5,613. Check: kind
  12's words cleared 1,304; phase 4 not asked while the manager may not fire 2,503; the charge-up fires from phase 3 5,633; the weapon change asked for slot state 3
  26,806; the re-entry not marked 57,868. Idle ready: the same key asks 10,212; the flags swapped 6,044; without the manager's bit 2 11,552.
  The two survivors are equivalent: the rate not clamped at -20 (the rate is only set when it is not under 0) and the interval of a negative rate (the least interval
  0.0333 hides it). Two more survived the first oracle (the shot only after the fire time, a length of 0) and showed its gap: no case had a time equal to a threshold;
  the update's cases now have (299,773), and both are caught.
- **Replayed** (state_weapon_firing_replay, in ctest; 603 checks, 0 mismatches): with the install's HeroGadgetConfig and triggers the port's init and OnEnter leave
  the words and timers of all 37 exit dumps (dev/webshot-5 15, webshot-4 10, airfire-1 12); on the two ground takes, run frame by frame on the frames' recorded dt,
  the port fires on the take's frame in **25 of 25** entries (15 two frames after the entry, 10 three) and reaches phase 4 one frame before the take's exit in 7 of
  7 last entries that run their length (2 of webshot-4 end earlier: the manager's stance changed, which the takes do not record; counted, not checked). No entry was
  within 2e-5 s of a threshold. Not compared: +0x128 (1 at every exit, 0 after 0x146f900: the unported animation code sets it) and the hands' weights. Mutants
  against the replay: 7 of 8 (DefaultFireTime not read 136 mismatches; AimDuration's default 0.5: 44; DefaultPostFireInterruptTime's 0.2: 37; PitchHoldTime's 0.1:
  74; the phase's time 4 ms short 15; the length from PostFireDuration 44; the hands' animations swapped 37; survived: the state ending with a pending shot, which no
  take has and the oracle catches).
- state_weapon_poll_replay is a ctest name now too (22,308 checks, 0 mismatches).

### 3. Hosted (6f5e5bf59; webshooter.cpp)
- HostWebShooter keeps the state's 0x1a0 bytes and the Local's words. An entry (the hero state's, or 0x146e350's request inside a fire state) runs the ported init and
  OnEnter; each frame after the poll the ported CheckTransitions runs while the state exists (the re-entry, IdleReady at phase 4), then the ported update, whose
  fire is the host's shot. **Gone: kFireFrames, kGroundFireFrames, kGroundReFireFrames, kAirReFireFrames, kGroundFiringSeconds, kGroundOverSeconds.** The values are
  the install's through `WebShooterConfig::heroGadget` (HeroGadgetConfig's 0x108 bytes: the install's fields over the class defaults of SetDefaults 0x1f2a330,
  0x1f2a560 and 0x1f2a1c0).
- **Found wrong on main and fixed**: the host ended HeroWeaponStateFiring with the hero's fire state, and counted the shot down after it. MSM2's lives on until its
  shot has left and the manager's stance is another. With the port the old line lost the shot of a tap with the stick held (webshooter_host "stick held").
- **webshooter_host: 54 checks, all ok.** The table (the host steps 1 / 60 s):
  | | MSM2 (dev/webshot-5) | host before | host now |
  |---|---|---|---|
  | press to HeroWeaponStateFiring (from idle) | 5 | 5 | 5 |
  | Firing to the shot | 2 or 3 by the frames' times (0.0333 s): 10 and 5 of 15 | 3 first / 2 later (constants) | 2 (0.0333 s from the install; 2 / 60 s is past it) |
  | press to the shot, first / later | 8 / 6 / 6 in the chain 4066 .. | 8 / 6 | 7 / 6 |
  | third press to the effect at 7.65 m | 15 | 15 | 15 |
  | Firing's length, the firing-over time | 39 frames (0.6333 s), 0.1333 s | constants | 0.6333 s and 0.1333 s from the install (not seen by a host test: below) |
  The take's own frames are the replay's check, not the host test's: the rig has one step.
- **Still the takes' in the air** (STAND-IN, with the reason in the code): kAirFiringSeconds 0.48 (MSM2's end is the ported 0.6333 s of the hero's clock, which
  under the shot's slow motion is 0.48 s of the simulation's time, the clock the fall runs on; the host has one clock and no slow motion: with the ported end
  airfire_host's ground jump lands before the state ends) and kAirOverSeconds 0.263. Both go when the shot's slow motion (the world's scale and the hero's own) is
  hosted. The air shot itself is the port's: two 60 Hz frames after an entry or a re-entry (the take's re-entries, in slow motion, take three; airfire_host's
  expectation changed to 2 with that sentence).
- **The host's answers inside the state** (each STAND-IN in webshooter.cpp `FiringEnvImpl` / `CheckEnv`): the fire animation is not requested or played (0x146f1c0
  / 0x146f0e0, the batches 0x14702a0 / 0x1470990 and OnExit 0x146ea70 are read in part and not ported) and its entity is said to exist, without which MSM2's fire time
  is 0; the fire event's time in the animation (only the animation's rate) is not read; the weapon's own fire time +0x6bc is -1; vf48 is the trigger's
  RoundsPerSecond; the hip fire's test, the weapon config's +0x221 and the animation component's flags answer false; 0x115cfe0 is the identity; no weapon of the
  class 0xba19920; the hero's state is never of the class 0xb2503d0 and the slot never has another weapon (0x146e150 does not ask); the Local's OnEnter 0x14713b0
  beyond its three hosted effects; the weapon's vf24 / vf43 (the shot's creation).
- Host mutants against webshooter_host / airfire_host: 6 of 9. Caught: the weapon's own fire time 0; the animation's entity missing; the update not run; the entry
  with the result 9; the Firing state ended with the hero's; the air's end not timed. Survived: the clock a frame ahead (equivalent: the set and the read move
  together); IdleReady's request refused and the check not run while firing: **no host test sees the Firing state's end on the ground** (the hero's fire state does
  not end with it and the rig cannot read the component); the oracle and the replay's 7 ends are what check it.

### Tests (tools/capped.sh, ulimit -c 0; load 3 .. 12)
ctest by exact names on the branch, 28 tests, all pass: webshooter_host, airfire_host, webstrike_host, webwhip_host, webthrow_host, melee_weblines_host,
ranged_target_host, enemy_host, melee_manager_host, melee_range_host, kick_host, swingkick_host, finisher_press_host, takedown_press_host, air_host;
state_weapon_firing_oracle (new), state_weapon_firing_replay (new), state_weapon_poll_replay (now registered), state_weapon_poll / manager / try_fire / input / game /
fire_tm oracles, state_web_shooter_input_oracle, state_stationary_fire_oracle, state_air_fire_oracle, state_weapon_config. The whole tree builds (ninja -C build).
The plugin's cross build and the rest of ctest were not run.

### Shared files touched
port/include/msm2/web_shooter_config.h and port/assets/web_shooter_config.cpp (`heroGadget`: every includer rebuilt), port/state/CMakeLists.txt,
tests/state/CMakeLists.txt, tests/host/webshooter_host.cpp and airfire_host.cpp (the expectations above), PENDING.md (row 32). webshooter.{h,cpp} are this
branch's. ported.cpp, enemy.cpp, air.cpp, wam.cpp and tests/host/ped_world.h are untouched. No bake or import step is new.

### What the lead should look at in GTA (gta/harness/combat_check.py)
1. `--button RB --peds 1 --presses 4 --gap 0.7 --dist 6`: as r17-rb4 (stationary_fire, three webs, dead at about 3.25 s). Each shot leaves when 0.0333 s have
   passed since its Firing entry: at GTA's frame times mostly two frames, as before or one frame earlier than the first shot was. A shot on the entry's own frame, or
   none, would be a fault.
2. `--button RB --peds 1 --presses 1 --hold 0.15 --dist 6 --survive` and `--hold 0.4`: one web, and no shot, as r17-tap and r17-hold.
3. `--button RB --peds 1 --presses 4 --gap 0.7 --dist 8.6 --heading 100`: pinned as r17-wall.
4. `--button RB --peds 1 --presses 2 --gap 0.3 --jump 0.3 --dist 6 --survive`: the air shot as before (two webs in the air, the state ends 0.48 s after the last).
A fatal with "is not hosted" names the path (stance 2, a prefire, another weapon).

### For the next worker
1. Item 2: the hand pick 0x115bae0 (read last round; the manager's +0x88c / +0x890 it reads are written by the ported OnEnter now, so the host can stop
   alternating) and 0x187cc70.
2. Item 3, a lead and no more: the install's hero_gadgetconfig.config authors `QuickSelectData.MaxButtonTapHoldTime = 0.25`, a member the exe's HeroQuickSelectData
   (0x10 bytes: TimeScale, ButtonHoldTime) does not have; it is the only 0.25 named "tap hold" found. Whether anything copies it to WeaponSettings +8 is not read.
3. Item 4: 0x4bfa40 / 0x4bc740, then 0x28c7f70.
4. The state's animation side (0x146f1c0, 0x146f0e0, 0x146f340, 0x14702a0, 0x1470990, 0x1470e70, OnExit 0x146ea70 with the manager's 0x115ca50 / 0x115caa0),
   what sets +0x128, and the shot's slow motion in the air (then kAirFiringSeconds and kAirOverSeconds go).

## Lead review of round eighteen (claude, 2026-10-13)

Cherry-picked on main 9ce1836bb in data/worktrees/claude-phase1 with claude-hitfx round thirteen; whole tree built.
- [run] state_weapon_firing_oracle, state_weapon_firing_replay, state_weapon_poll_oracle, state_weapon_poll_replay (now ctest names),
  state_weapon_config, webshooter_host, airfire_host, webstrike_host, webwhip_host, webthrow_host, melee_weblines_host and six
  neighbours: 17 of 17 pass.
- Lead mutant: the update's fire test `time > fireTime` for `>=`: state_weapon_firing_oracle fails (the replay passes with it: no
  take has a time equal to the threshold, which is the gap the worker's boundary cases closed). Restored.
- Live (GTA, plaza), no fatal line: r18-rb4-20261013-065352 (four taps at 6 m: stationary_fire, dead at 3.25 s, as r17-rb4);
  r18-tap (`--hold 0.15 --survive`: fires); r18-hold (`--hold 0.4`: no shot, idle); r18-wall (`--dist 8.6 --heading 100`: the script's
  ALIVE / rc=1 as every wall run; sheet not looked at this time, r17-wall's was); r18-air (`--presses 2 --gap 0.3 --jump 0.3
  --survive`: jump 31, air_fire 57, fall, jump_land_idle).
- Corrected by this round: the shot's "3 frames from idle, 2 on re-entry" was a reading of the takes' frame times; the rule is
  HeroGadgetConfig.DefaultFireTime 0.0333 s on the hero's clock, from the install.
- Next: the hand pick 0x115bae0 and 0x187cc70, TapMaxHoldTime's source (lead: QuickSelectData.MaxButtonTapHoldTime 0.25 in
  hero_gadgetconfig.config), 0x4bfa40 / 0x4bc740, 0x28c7f70, the air shot's slow motion.

## 10-13 (Round nineteen, claude: a new worker) The air shot's slow motion ported and hosted; TapMaxHoldTime is the exe's embedded settings text

Rebased on main 60312cf02 at the start (clean). No game was started; nothing here was seen live. Of the five items **item 1 is done** (ported with an oracle, hosted,
both air constants gone; one frame late on the host, below), **item 3 is done** (the source found and read at run time; kTapMaxHold gone), **items 2, 4 and 5 are NOT
started**. Addresses and layouts: docs/re/web-shooter.md "Round nineteen".

### 1. The air shot's slow motion (b289b52c5, a154f79e6, f6fc9f3c6)
- **What sets it (read from the disassembly).** It is not a clip event. HeroStateAirFireLocal's listener 0x1222150 (the shot's message) calls the melee system's air
  assist 0x10b9400([cache+0x178], 1, -1.0); 0x10b95e0 takes HeroMeleeConfig's MeleeAirAssistData of the kind (1: **AirAssistFireGadget**, +0x7e8) and starts record 4 of
  **HeroTimeScaleManager** ([cache+0xb0], 0x1100b70) on channel 19 (kAirAssist). The install authors HeroTimeScale 0.85, WorldTimeScale 0.5, Duration 0.35, BlendInTime
  0.1, BlendOutTime 0.1 (Enabled by the class default). The manager's update 0x1100c90 blends both scales linearly in real time, counts the duration on its own (the
  hero's) dt, sets the world's scale on the channel (0x2db0190; the system's resolve moves the global scale) and gives the hero's to an **ActorTimeScaleMatchRealTime**
  component on the hero actor, whose update sets the actor's time scale to hero / global: **1.7 at the plateau, so the hero runs at 0.85 of real time while the
  world runs at 0.5**. The state's OnExit ends it (0x10b6c30: record 4 blends out). The take agrees to the frame: dev/airfire-1's hero scale after the first shot is
  1.06457 = (1 - 0.15 t) / (1 - 0.5 t) at t = 0.01689 / 0.1, the frame's own time.
- **Ported with an oracle** (port/timescale/hero_timescale.cpp, msm2/hero_timescale.h; hero_timescale_oracle, five parts of 1,000,000 cases, **0 mismatches on two
  seeds**, 20,891,583 checks on seed 1). Seed 1's reach:
  | part | reach |
  |---|---|
  | the update 0x1100c90 | a duration ended 119,836; a record ended 829,535; blending out 1,349,877; the external scale allowed 1,349,977; record 5 running 449,809; a dt equal to a duration or a blend's time left 302,408; the component created 178,969, removed 332,094; the channel set 562,056, cleared 590,659; record 3's target asked 224,457 |
  | start 0x1100b70, stop 0x11006d0 (LinearStep real), test 0x1100990 | every case |
  | the air assist 0x10b9400 with 0x10b95e0, its end 0x10b6c30 | started 292,801; ended 500,570 |
  | the match component's scale 0x33682a0 | every case |
  | its update 0x3367fc0 with the actor's 0x28a6230 | blending out 542,804; disabled 436,903; the actor's scale changed 616,507; 0.0001 from the new one 26,100 |
  The first run (200,000 cases a part) had 26,877 mismatches, all one fault of mine: at a duration's end the blend's time left takes the blend out's time whether or
  not that is above 0; I had it inside the test. My first "two seeds" were one: the generator's seed was multiplied by its own step, so seed 7 was seed 1's stream
  six draws on and the cases realigned (the two runs' counts were equal but for one). Fixed; the counts above are of two streams.
- **Code mutants at 300,000 cases a part: 47 of 47 caught.** Start: the hero's start scale without the actor's 92,587; the blend's time left clamped 69,148; bit 0
  kept 83,168; AllowExternal into bit 1 83,246. Stop: a NaN time ends the record 308; a time of 0 blends out 93,590; the part taken without bit 0 21,968; the duration
  left 0 61,409. Test: record 5 refused 6,912. Update: the real dt is the sim dt 61,326; record 3 stopped while blending out 115,410; channel 20 counted as external
  1,421; the external scale the largest 97,226; a countdown ends at a dt that is not a number 13,662; a countdown equal to the dt goes on 75,004; the blend out not
  cut by the blend in 14,972; the time left only for a blend out above 0 40,173; the hero's start kept at the duration's end 56,068; the world's target kept 27,240;
  blending out, the hero's target not the global scale 225,994; the external scale without the flag 126,185; the external scale at 1 taken 116; the world's blend by
  the blend in while blending out 88,526; a record with time left ends 258,397; a NaN duration does not end 19,197; record 5 decides with the user's bit 15,550;
  record 5 joins with the user's bit 46,505; type 0 for record 5 alone 4,579; record 5's world the larger 12,449; record 5's bit 1 not joined 17,066; the component
  kept for a hero scale of 0 99,729; the last channel cleared when it is the same 3,126; the channel word kept after a clear 79,099; 0.5 for a blend of no length
  2,805; the threshold 0.0001 at 0 11,179. Air assist: kind 3 takes the default's data 15,177; kind 4 on channel 19 10,694; a delay of 0 starts 22,889; Enabled not
  asked 30,346; the end's time 0 34,875; bit 5 kept 74,826. Match: at least 1 under a global scale of 0 111,546; the scale times the global 121,138; the blend out's
  time not reset 20,429; the blend's part not capped 34,435; a NaN does not disable 2,413. Actor: a difference of exactly 0.0001 sets 15,417 (it survived until the
  oracle had cases at the threshold).
- **No frame-exact replay**: dev/airfire-1 records neither the global scale nor the manager. The hooks for a take that does are re/specs/gadgets/hero_timescale.spec
  (below). What the take has is compared by airfire_host.
- **Hosted** (webshooter.cpp, air.cpp, ported.cpp, finisher_feel.h). The air fire's listener and exit call the ported air assist; HostWebShooter keeps the manager,
  the air assist's words and the match component; each step, before FinisherFeel's resolve, the ported update sets the channel on FinisherFeel's system, after it the
  match component gives the actor's scale; **Ported::step multiplies the hero's dt by it** (the world's dt, rawStepDt_, stays for the anim camera, the time scale
  components and the shots' flight). vf60's two answers (the record running, the actor's scale) are real. **Gone: kAirFiringSeconds (the Firing state ends by its
  ported 0.6333 s of the hero's clock) and kAirOverSeconds (the firing-over test in the air is the ported 0x115e000).**
- **airfire_host against dev/airfire-1** (the rig now steps by the scale the step before left, as host.cpp does):
  | | MSM2 (dev/airfire-1, first chain) | host before | host now |
  |---|---|---|---|
  | the world's scale after the shot | 0.9156, 0.8334, 0.7479, 0.6637, 0.5798, 0.5 (from the hero's recorded scale) | 1 | 0.9167, 0.8333, 0.75, 0.6667, 0.5833, 0.5, **one step late** |
  | slowed frames, two shots 18 apart | 48 (3806 .. 3853) | 0 | 48 |
  | a later tap's shot after its Firing re-entry | 3 frames (5 of 5) | 2 | 3 |
  | the vertical move per real second, E+9 .. E+16 and E+20 .. E+33 | 0.444, 0.193 .. 0.195 | not compared | 0.44374, 0.19375 (within 0.003 of the take on every frame) |
  | HeroStateAirFire's length | 62 frames | 57 live (r18-air; the constant) | 64 in the rig |
  New scenario "landing": a fall of 1.25 m lands 27 frames after the entry, inside the slow motion; the exit ends it (31 slowed steps).
- **Host mutants against airfire_host: 9 of 14 caught.** Caught: the hero's dt not scaled; the manager's update not run; the match component not run; the listener
  does not start the air assist; vf60 given an actor scale of 1; the manager's real dt the hero's; the manager's dt the world's; the air assist's kind 2; the exit
  does not end the air assist (by the new scenario). **Survived, each a gap of the host tests**: vf60 told the record is off (it only matters at the slow motion's
  end, where the vertical speed is near 0 in the scenarios); the channel not cleared at the end and the clear leaving the channel's scale (in the rig the last set is
  already 1.0 by rounding: the blend out takes seven updates); the firing-over time 0 in the air (no scenario has a Jump transition between 0.3 s and the later tap's
  0.1333 s); the shots' homing step and move on the hero's dt (airfire_host has no target and does not measure a shot; a check I wrote for the shot's speed did not
  see the mutant, I did not find why, and removed it).
- **What is not MSM2's in it (each STAND-IN in the code)**: **the slow motion is one frame late on the host, start and end** (MSM2 runs the manager's update, the
  resolve and the match component after the shot's event in the same frame; the host's resolve, FinisherFeel::frame, is before the hero's states in a step. Moving
  that block after the states would remove it, for the finisher's events too: not mine to move); the engine's pass that applies the actor's requested scale (taken as
  "by the next update", as the take shows); HeroWAMUser +0x16c bit 2 (record 5's rule: clear); record 3 and a delayed start (0x10b9400 with a time of 0 or more, the
  melee air states') are not hosted and the manager lives in HostWebShooter until they are; the other air states' 0x10b6c30 at their exits do nothing; the manager's
  first image is zero with +0x220 = -1 (three functions write that; its constructor is not read). Of what Ported::step runs, only the shots' flight takes the world's
  dt while the hero's scale is not 1: **the threats' frame and the web status' timers run on the hero's dt for those 0.5 s**, and Output::vel is per second of the
  hero's clock. The vertical speed around the slow motion's end differs from the take's by about half a frame of gravity (0.2 m/s at E+58); not explained.

### 3. TapMaxHoldTime's source (f6fc9f3c6)
- **Found: the exe's own embedded settings text.** The "Weapon" block's record callback 0x3b20130 is its loader (0x30a38f0 with the descriptor 0xa88ffe0), and the
  text every settings block is loaded from at start is in the image, encrypted (0xa0282f0, 0x16481 bytes, key 0xa0282d0: assets::SettingsSource, ported for the
  standalone). Decoded, it has `Weapon { TapMaxHoldTime = 0.25 }`. The lead of last round (QuickSelectData.MaxButtonTapHoldTime) was a different value.
- `WebShooterConfig::tapMaxHoldTime` reads it from the user's exe at run time over the class default 0.3; **kTapMaxHold is gone**. state_weapon_poll_replay now checks
  dev/webtap-1's recorded value against it. Mutant (the class default): the replay fails; webshooter_host passes (no hold between 0.25 and 0.3 s in it).
- The block is found by a plain scan of the text, not by the exe's settings parser; a conditional line in it is refused.
- **For the plugin**: LoadWebShooterConfig now opens Spider-Man2.exe in the install directory (assets::InstalledImage). I did not run the plugin's cross build.

### Tests (tools/capped.sh, ulimit -c 0; load 2 .. 21, the high values my own builds)
ctest by exact names on the final tree, 28 tests, all pass: webshooter_host, airfire_host, webstrike_host, webwhip_host, webthrow_host, melee_weblines_host,
ranged_target_host, enemy_host, finisher_feel_host, melee_manager_host, melee_range_host, kick_host, swingkick_host, finisher_press_host, takedown_press_host,
state_weapon_config, state_air_fire_oracle, state_air_fire_replay, timescale_oracle, timescale_replay, hero_timescale_oracle (new), state_weapon_firing_oracle,
state_weapon_firing_replay, state_weapon_poll_oracle, state_weapon_poll_replay, state_stationary_fire_oracle, state_weapon_manager_oracle,
state_weapon_try_fire_oracle; and air_host alone (CAPPED_GB=12, 136 s): passes. The whole tree builds (ninja -C build). The plugin's cross build and the rest of ctest were
not run.

### Shared files touched
gta/plugin/src/msm2host/ported.cpp (five lines: the hero's dt, the two time scale calls around feel_->frame, the frame's worldDt, the fire event's argument),
air.cpp and air.h (AirFireWeapon's four slow motion calls; AirFireCalls' five answers; airFireEvent takes the weapon), finisher_feel.h (system(), channelSet,
channelClear), port/include/msm2/web_shooter_config.h and port/assets/web_shooter_config.cpp (meleeAirAssist, tapMaxHoldTime), port/timescale/CMakeLists.txt,
tests/timescale/CMakeLists.txt, tests/host/airfire_host.cpp, tests/state/weapon_config_test.cpp, tests/state/weapon_poll_replay.cpp, PENDING.md (row 32). New:
msm2/hero_timescale.h, port/timescale/hero_timescale.cpp, tests/timescale/hero_timescale_oracle.cpp, re/specs/gadgets/hero_timescale.spec. No bake or import step
is new; the config's load opens the exe once more at start (not timed).

### The take that would make the slow motion's replay frame-exact
`harness/fight.py` plan `jumprb@1*1,wait:3,jumprb@2*1,wait:3,jumprb@3*1,wait:3` with the spec files re/specs/gadgets/hero_timescale.spec and
re/specs/gadgets/air_fire.spec (merged without a clash by harness/msm2.py merge_specs; not loaded in a game). hts_stop 0x11006d0 starts with a conditional jump:
if the hook cannot be placed, leave it out.

### What the lead should look at in GTA (gta/harness/combat_check.py)
1. `--button RB --peds 1 --presses 2 --gap 0.3 --jump 0.3 --dist 6 --survive`: two webs in a jump, and **the world slows at the first shot**: GTA's time scale
   goes to 0.5 over six frames, holds, and is back at 1 about 0.5 s after the second shot (the ped's motion and the fall are visibly slowed; before this round
   nothing slowed). air_fire lasts about 64 frames (was 57). The hero must not hang or fall at double speed, and the scale must be back at 1 after the landing.
2. `--button RB --peds 1 --presses 1 --jump 0.3 --dist 6 --survive`: one web, a shorter slow motion (about 30 frames).
3. `--button RB --peds 1 --presses 4 --gap 0.7 --dist 6`, `--presses 1 --hold 0.15 --dist 6 --survive`, `--presses 1 --hold 0.4 --dist 6 --survive` and
   `--presses 4 --gap 0.7 --dist 8.6 --heading 100`: as r18-rb4, r18-tap, r18-hold and r18-wall (the ground shot is unchanged; the tap's 0.25 s is now read from
   the exe: a hold of 0.4 s must still not fire).
A fatal with "is not hosted" names the path; a fatal at start naming Spider-Man2.exe or "installed Settings" is the new read of the exe.

### For the next worker
1. Item 2: the hand pick 0x115bae0 and 0x187cc70. Item 4: 0x4bfa40 / 0x4bc740, then 0x28c7f70. Item 5: the Firing state's animation side.
2. The slow motion's frame: with the lead, whether FinisherFeel's block in Ported::step moves after the hero's states (then the manager's update is in the event's
   frame, as MSM2's). The new take for a replay. A host test with a target in the air (the shots' dt) and one that sees the channel's clear.
3. The melee air states' air assist (0x10b9400 with kinds 2 .. 4 and a delay; air.cpp `SlowMotion`) can use the same port: what counts the delay down is not read.

## Lead review of round nineteen (claude, 2026-10-13)

Cherry-picked on main 26eb02d6a in data/worktrees/claude-phase1; whole tree built; the plugin's cross build passes (gta.sh reload),
and the plugin starts with the new read of Spider-Man2.exe's embedded settings (no fatal).
- [run] hero_timescale_oracle, timescale_oracle, timescale_replay, state_air_fire_oracle / _replay, the weapon oracles and replays,
  webshooter_host, airfire_host, finisher_feel_host, into_collision_host, hit_audio_host and the neighbours: 31 of 31 pass.
- Lead mutant: the manager's epsilon one bit larger (0x38d1b718): hero_timescale_oracle fails (airfire_host does not see it). Restored.
- Live (GTA, plaza), no fatal line:
  - r19-air2-20261013-074617 (`--button RB --presses 2 --gap 0.3 --jump 0.3 --survive`): jump 31, air_fire 76, fall, jump_land_idle.
    combat.csv's dt: 0.0167 s through the jump, 0.0154 on the first air_fire row sampled, then 0.0084 s (the world at 0.5) for about 55
    rows with one row of 0.0121 between the shots, 0.0098 at the way out and 0.0167 again 12 rows before the fall. Not looked at as
    video; the hero's own speed in it was not measured.
  - r19-air1 (one shot): air_fire 46. r19-rb4: dead at 3.25 s. r19-tap (0.15 s) fires; r19-hold (0.4 s) does not.
- Known and the worker's: the slow motion is one frame late on the host (FinisherFeel's resolve sits before the hero's states);
  the threats' frame and the web status timers run on the hero's dt while it lasts.
- Next: the hand pick 0x115bae0 and 0x187cc70, 0x4bfa40 / 0x4bc740, 0x28c7f70, the Firing state's animation side; the place of
  FinisherFeel's block in the frame against MSM2's order (it would remove the one-frame lag for the finisher's events too).

## 10-13 (Round twenty, claude: a new worker) The wall check's timing and seed are MSM2's; the time scale resolves after the hero's states

Rebased on main fb98263bc at the start (clean). No game was started; nothing here was seen live. Two takes were asked of the lead and recorded: dev/airslow-1 and
dev/webopen-1. Of the five items **item 1 is done but for the warp query 0x28c7f70 (not read)**, **item 4 is done**, **items 2, 3 and 5 are NOT started** (for
item 5 the take is there). Addresses and layouts: docs/re/web-shooter.md "Round twenty".

### 1. When MSM2 asks the wall check, and on which seed (35ef9cbd6 the spec, the port, three host commits, the replay)
- **Read from the disassembly, then seen in two takes.** The wall check 0x4b2810 is the second step of the reaction kind's update (0x4a84d0 -> 0x4bfa40 -> the
  behavior's vf12 0x4a8e00), after vf14 (the pending reaction) and only when that started none: **every update of the reaction**, not once. The takes' "one call,
  two frames after the start" was the frame order: E the effect and the shot's own hit react, E + 1 the update whose vf14 starts the StatusWebbedImpact reaction
  (no wall check), E + 2 the first check, which stuck in webshot-4 / -5. dev/webopen-1 has what no take had, a webbed hunter with no wall: 0x4b2810 on every frame
  from E + 2 (3446 ..), its query on the six frames the 0.1 s window is open.
- **Ported with an oracle** (port/botstate/react_update.cpp `ReactKindUpdate`, `ReactSteps`, `ReactStamped`; msm2/wall_hit.h; botstate_react_update_oracle):
  0x4bfa40, 0x4a8e00 and 0x4bc740 with 0x4bc4b0, three parts of 1,000,000 cases, **0 mismatches on seeds 1 and 7** (seed 1: the wall check asked 880,346; the
  timed step 237,586; the stamped reaction 217,209; 0x4b2b00 121,398; the reaction ended 230,232; 0x4a8e00 alone: 0x4b2eb0 asked 340,036, the timed step
  with a direction 105,566; 0x4bc740: a time difference that is not a number 99,917). The first run had 0 mismatches. **Code mutants at 300,000: 22 of 22**
  (the pending reaction not ending the steps 71,628; the wall check first 600,000; 0x4b2eb0 on bit 1 101,877; the timed step on bit 1 134,575; the direction
  with bit 0 103,088; the time first 134,447; the second result after 0x4b2750 367,980; the plummet rescue not asked 464,660; a NaN difference not reacting
  43,111; an earlier stamp reacting 171,571; the 0.25 as 0.5 215,558; the class 215,558; a time of 0 given 15,921; a NaN time given 8,003; the time flagged and
  not given 71,218; 0x4b2b00's answer not taken 14,530; a done hit react not ending 6,430; the end on bit 0 20,255; the end's byte bit 0 34,388; the state's
  end not asked with the bit 44,593; the stamped reaction before the steps 300,000; the hit react done without 0x843c90 72,872).
- **The trajectory check's frame (dev/webopen-1)**: results 0x62dbc0, then the behavior's update with the check's query, then the per-frame call 0x62d9a0 (the
  default seed 0x62d5d0 when nothing seeded, IssueCollision). The setup on E + 1 seeds a new component by distance (1.45 m); only the check on E + 2 runs on it.
  **Every later check of the window runs on the default seed: the mover's velocity (0.87 .. 1.43 m/s in the take) over 0.066 s, 6 .. 10 cm**, with the time test on.
- **Replayed** (botstate_wall_window_replay, in ctest; dev/webopen-1, **3,725 checks, 0 mismatches**): the countdown on 1,972 recorded updates with the call's own
  dt (56 with the window above the dt; 17 updates that started a reaction left out); the kinds' update on all 125 recorded calls (the wall check asked exactly
  when the take calls it: 123, and not in the 2 that started a reaction); the default seed on 501 recorded calls (the velocity and gravity are the recorded
  result's: the checks are the displacement, the flags and the bytes before them). Mutants against the replay: 6 of 7 (the pending reaction not ending the
  steps 2; the wall check first 2; the seed's x halved 457; the time test's flag 11; the delay left 12; the window by half the dt 56; survived: the plummet
  rescue not asked, which the take does not record).
- **Hosted** (webshooter.cpp). Per webbed ped the host runs the ported countdown and `ReactKindUpdate` each frame, and keeps the bot's trajectory check
  (0x748 bytes) across the window in MSM2's order: read, update with the check, issue (the ported default seed when nothing seeded).
  **Gone: kWallCheckAfter** (the first check is the reaction's second update, a frame count and not 2 / 60 s: at GTA's frame times the old rule could come a
  frame late or early) **and kWallWindow** (the at-once path uses the ported setup's window). **Player-visible**: a ped whose wall is just out of the first
  check's reach is no longer pulled to it by the knock-back's first centimetres (the old host seeded 1.45 m again on each of the six checks).
  | | MSM2 | host before | host now |
  |---|---|---|---|
  | first wall check after the effect E | E + 2 (webshot-4 / -5, webopen-1) | 2 / 60 s after E | E + 2, any step |
  | checks with a query in a 0.1 s window | 6 (webopen-1 3446 .. 3451) | 6 | 6 |
  | the checks' seed | E + 2: 1.45 m along the shot; later: the bot's motion, 6 .. 10 cm | 1.45 m on every check | E + 2: 1.45 m; later: the ported default seed |
  | a wall 1.40 m / 1.45 m behind (the rig) | no take | stuck on frame 2 / on frame 4 | stuck on frame 2 / not stuck |
- **webshooter_host: all ok** (two scenarios new: the wall at 30 steps a second, the wall 1.45 m behind). **Host mutants: 13 of 21.** Caught: the starting
  update counting the window down; the wall check not asked; the countdown not run; the kind's update not run; the reaction staying "starting"; a seed by
  distance on every frame (the 1.45 m scenario); the setup's probes not issued; the results not read; the wall types not kept; and, before the component was
  kept, the first update asking the check and the old time rule (both by the 30 Hz scenario). **Survived**: those two again on the final code (equivalent
  there: on the starting update the component has no results yet); a stick leaving the window open (the ped is dead and dropped the next frame); **the default
  seed's velocity times twenty, no probes after the first, the default seed not made: no host scenario has a stick on a default seed** (its time test only
  takes a wall the ped reaches within the frame; none of the rig's peds moves fast enough towards a wall the first check missed).
- **STAND-IN, each in the code**: the reaction's start is the bot host's, at E (MSM2: a hit react on E from the shot's event, the StatusWebbedImpact one on
  E + 1); the mover's velocity is the ped's move over the last step (MSM2's vf16: about 0.87 of that in the take); no gravity word, none of the seed's three
  states; the update's other steps answer no (the plummet rescue 0x4bd070, 0x4b6110, 0x4b2750, the stamped reaction 0x4bc740, the hit react state's end,
  vf13: the bot host ends its reaction itself) and +0x3c8 is 0 (the take's -1; vf17 is not asked either way); a later reaction of the bot is not seen as pending;
  the window's countdown and the check's `Dt` take the hero's dt (the bot is the world's actor: wrong by 1.7 under an air shot's slow motion; not changed for
  want of a host scenario with a ped webbed from the air).
- **NOT done**: the warp query 0x28c7f70 (not read). What stamps the hit react component's +0x3b0 (not read).

### 4. The slow motion's frame (one commit; ported.cpp, threat_host.h / .cpp, airfire_host.cpp)
- **MSM2's order, from two takes**: dev/airslow-1 4006 .. 4015: the match components' updates at the frame's start, the hero's CheckTransitions and batches
  (the shot, its event, hts_assist, hts_start), then HeroTimeScaleManager's update, then the system's resolve 0x2dafaf0 **last**. The event's frame 4007 leaves
  the global scale 0.9174; frame 4008 runs on it, its match component sets the actor's scale 1.063 before the states and that frame's vf60 reads both.
  dev/finisher-feel-1 3983 ..: the hero's update, the time scale component's update, the resolve last.
- **Moved**: `Ported::timeScaleFrame` (the clips' TimeScale events, the manager's update, the resolve) runs after `webShooter_->shots`, the match component at
  the step's start under the scale the last resolve left, and `ThreatHost::setExternalTimeScale` puts the scale into the step's output at once (the output was
  only written by the threats' frame, before the states: without it the move changes nothing for GTA).
- **airfire_host**: the world's scale the shot's own step leaves and the five after it are the take's within 0.004 (0.9167 | 0.9156, 0.8333 | 0.8334,
  0.7500 | 0.7479, 0.6667 | 0.6637, 0.5833 | 0.5798, 0.5); before, the same values one step late. The vertical speed through the blend in (E + 3 .. E + 8) is now
  within 0.006 of the take (the tolerance was 0.02 for the late start). Host mutants: 4 of 4 (the time scale's frame before the shots; the match component
  after the actor's scale is taken; not run; the external scale waiting for the threats' next frame).
- **The finisher's slow motion starts one step earlier too** (the same resolve): finisher_feel_host, finisher_press_host, takedown_press_host,
  timescale_replay, hit_pause_host and into_collision_host pass unchanged, so none of them sees the step. Not looked at live.
- The threats' frame still reads the scale at the next step's start, as before.

### Items 2, 3 and 5: NOT started
The hand pick 0x115bae0 and 0x187cc70; the Firing state's animation side; the slow motion's frame-exact replay. For item 5 dev/airslow-1 is recorded (plan
`jumprb@1*1,wait:3,jumprb@2*1,wait:3,jumprb@3*1,wait:3`, every hook of hero_timescale.spec placed, hts_stop too): two air chains (afl_enter 4004 and 4456), five
hts_start, two hts_stop; the first step fired on the ground. The per-frame values above (gscale, the actor's scale) are read with a scratch script, not a test.

### Found wrong on main
- The host's slow motion was late by the place of the resolve AND by the threats' output (above): moving the block alone would not have changed GTA's scale.
- webshooter.cpp's comment said MSM2's wall check was recorded once and "whether MSM2 asks again later in the window is not recorded": it asks every update.

### Tests (tools/capped.sh, ulimit -c 0; load 3 .. 13)
ctest by exact names on the final tree, 40 tests, all pass: webshooter_host, airfire_host, webstrike_host, webwhip_host, webthrow_host, melee_weblines_host,
ranged_target_host, enemy_host, finisher_feel_host, finisher_press_host, takedown_press_host, melee_manager_host, melee_range_host, kick_host, swingkick_host,
hit_audio_host, hit_pause_host, into_collision_host, jump_to_air_host, state_weapon_config, state_air_fire_oracle, state_air_fire_replay, timescale_oracle,
timescale_replay, hero_timescale_oracle, state_weapon_firing_oracle, state_weapon_firing_replay, state_weapon_poll_oracle, state_weapon_poll_replay,
botstate_wall_oracle, botstate_wall_hit_oracle, botstate_wall_trajectory_oracle, botstate_wall_trajectory_probe_oracle, botstate_wall_default_seed_oracle,
botstate_wall_window_oracle, botstate_wall_setup_oracle, botstate_wall_request_oracle, botstate_hit_react_tags_oracle, botstate_react_update_oracle (new),
botstate_wall_window_replay (new). The whole tree builds (ninja -C build). air_host was not run (air.cpp is untouched). The plugin's cross build was not run.
For the move of the time scale's frame and threat_host, a second run by exact names, 36 tests, all pass (379 s; more than the change needs: my list took every
dodge, threat, finisher and synced name): combat_events_host, dodge_binding, dodge_host, finisher_camera_host, finisher_config_check, finisher_feel_host,
finisher_press_host, takedown_press_host, the finisher focus / impact / tracker oracles and replays, and the state dodge, threat, spider sense and synced oracles.

### Shared files touched
- gta/plugin/src/msm2host/ported.cpp: the block "The slow motion of the clips' own TimeScale events" in `step` is now the method `timeScaleFrame` above `step`
  (the same lines but `meleeWebFrameStep` / `yankWebFrameStep`, which stay where the block was, in a four-line block); one call after `webShooter_->shots`;
  the match component's line before `dt *= webShooter_->heroActorScale()` at the step's top. `animAdvance` is untouched.
- gta/plugin/src/msm2host/threat_host.h (`setExternalTimeScale`, `own_`) and threat_host.cpp (two lines: `own_` kept in the frame, reset).
- tests/host/ped_world.h (`Script::dt`, used by the step and the enemies' frame: three lines), tests/host/webshooter_host.cpp, tests/host/airfire_host.cpp.
- port/include/msm2/wall_hit.h, port/botstate/CMakeLists.txt, tests/botstate/CMakeLists.txt. New: port/botstate/react_update.cpp,
  tests/botstate/react_update_oracle.cpp, tests/botstate/wall_window_replay.cpp, re/specs/gadgets/wall_window.spec.
- webshooter.{h,cpp} are this branch's. enemy.cpp, melee.cpp, wam.cpp, air.cpp, host.cpp and main.cpp are untouched. No bake or import step is new.

### What the lead should look at in GTA (gta/harness/combat_check.py)
1. `--button RB --peds 1 --presses 4 --gap 0.7 --dist 8.6 --heading 100` and with `--back`: pinned upright in the net as r17-wall (the stick two frames after
   the third web's effect). A ped left standing webbed at this spot would mean the first check's probes are a frame off.
2. `--button RB --peds 1 --presses 4 --gap 0.7 --dist 6`: as r19-rb4 (three webs, the knock-back, dead at about 3.25 s: the final blow when the 0.1 s window is
   spent, 8 frames after the effect at 60 fps). `--survive`: alive, webbed.
3. The same wall with the ped farther from it (`--dist 8.6 --heading 100 --advance M` or a smaller `--dist`, so that the wall is about 1.5 m or more behind the
   ped): **not pinned** now, knocked back and webbed where it stands; before this round the knock-back could still pull it to the wall within the window.
4. `--button RB --peds 1 --presses 2 --gap 0.3 --jump 0.3 --dist 6 --survive`: the air shot as r19-air2 with the slow motion **one frame earlier at both ends**:
   combat.csv's dt falls on the row after the first shot's (was two rows after), 0.0084 s for about 55 rows, back at 0.0167 before the fall.
   `--presses 1 --jump 0.3`: the shorter one, as r19-air1.
5. A finisher and a takedown as the last accepted clips: their slow motion starts and ends one frame earlier than before; nothing else of them should change.
   If the knock-out's feel is off, the move is the one commit "ported: the frame's time scale after the hero's states".
A fatal with "is not hosted" names the path.

### For the next worker
1. Item 2 (0x115bae0, 0x187cc70), item 3 (the Firing state's animation side), item 5 (the replay on dev/airslow-1: hts_update's dumps have the manager, the
   system, the clocks; hts_match the component; the resolve's post the global scale), the warp query 0x28c7f70.
2. A host scenario with a ped webbed from the air (then the window's dt and the trackers' can be the world's) and one with a ped moving into a wall inside the
   window (the default seed's stick). The bot host's own velocity for the default seed (MeleeGuests, enemy.cpp's `Bot::vel`) in place of the finite difference.
3. The reaction's start on E + 1 (the StatusWebbedImpact event is queued a frame) and the hit react of E from the shot's own event.

## Lead review of round twenty (claude, 2026-10-13)

Cherry-picked on main 4bbb1a1f2 in data/worktrees/claude-phase1; no conflict; whole tree built; the plugin's cross build passes.
- [run] 34 of 34 exact names: botstate_react_update_oracle, botstate_wall_window_replay (new), the wall and weapon oracles and
  replays, webshooter_host, airfire_host, finisher_feel_host, finisher_press_host, takedown_press_host, hit_pause_host,
  into_collision_host, jump_to_air_host, combat_camera_host, combat_events_host, anim_rate_window_oracle and the neighbours.
- Lead mutant: `ReactKindUpdate`'s time test `>= 0` for `> 0`: botstate_react_update_oracle fails (the replay passes with it: +0x3c8
  is 0 in the take). Restored.
- Live (GTA, plaza), no fatal line:
  - r20-wall-20261013-092045 (`--button RB --presses 4 --gap 0.7 --dist 8.6 --heading 100`): the ped's last row is
    react_webbed_wall at the wall's place, as r17 / r18-wall. r20-near (`--dist 6.6 --heading 100`: the ped about 2 m short of the
    wall): NOT pinned, dead at 3.28 s like a ped in the open (r20-open: 3.25 s). That is the round's player-visible change.
  - r20-air: air_fire 74; the slowed rows (dt under 0.015 s) are 57, from row 65 to 121 (r19-air2: from two rows later).
  - The time scale's move after the hero's states, for the finisher: r20-fin (`--button Y,B`): melee_synced 219, 68 slowed rows, dead
    at 5.12 s, no fatal. r20-take (`--button X --back`): melee_synced 256, no slowed row (the takedown has none), dead at 4.43 s.
    Whether the finisher's slow motion is one frame earlier against MSM2 now was not measured live; the worker's evidence is
    dev/airslow-1 and dev/finisher-feel-1's order.
- Next: the hand pick 0x115bae0 and 0x187cc70, the Firing state's animation side, the slow motion's frame-exact replay on
  dev/airslow-1, the warp query 0x28c7f70; host scenarios for the three surviving default-seed mutants.

## 10-13 (Round twenty-one, Sonnet 5.5) The fire animation on the hero (the user's note on clip 10: "trevors hands don't do the animation of webbing them up")

Start: the three dirty files committed as a WIP (0e9ded0eb), `git merge main` (04554143b), no reset or stash. No game was started; nothing here was seen live. Addresses and layouts:
docs/re/web-shooter.md "Round twenty-one". Evidence marks: [run] a command of mine, [read] the exe's decompile / disassembly (re/ida.sh decomp, re/disasm.py).

### What MSM2 requests (stance 3, the install's triggers)
- [read, run: state_weapon_firing_replay on 37 exit dumps] The Firing state's OnEnter requests, on the hero graph, **Dual_Fire_Right 0x7da387ea (animset layer 4) for the right hand and
  Dual_Fire_Left 0x10dfef3d (layer 3) for the left** (0x146f1c0: AnimGraph_Request with the default blend, the handle in +0x114). The additive pair (Dual_Fire_Add_*, 0x146f0e0) is **not
  asked for**: the triggers' additive name is empty (+0x13c is 0 in 37 of 37 dumps; the replay checks it now). The state's +0x184 (AllowEarlyTransitionEvent time) is 1e30 in 37 of 37.
- [run: the graph data, a probe] Both classes are **additive** (class flags 0x303: bit 1), 0.4 s long, blend words 0.1 s in / 0.25 s out, a 1-D blend over Aim_Horizontal of five
  Aggro_Dual_Aim_Fire_<hand>_{L180,L090,C000,R090,R180} clips. They have no fire event (0xf1e15095) and no early transition; the fire event is in the stance 0 classes (Fire_Right_Full 0.1 s).
- [read] The rate: DefaultFireAnimTime / fire time = 1.0 until the shot's time; from the fire time on, **each batch (0x1470990) sets the rate to the clip's rest / PostFireDuration**
  (0.3 s): 1.2 at the shot, 0.5 after 0.3 s, 0.15 at the state's end. OnExit (0x146ea70) for a re-entry (the next tap's state) **keeps** the animation; for the last state it releases
  it (a blend out of 0.25 s).
- The hands in the takes (the replay prints them): bursts alternate (R L R / L R L); a burst's first hand is not the opposite of the last one's. The hand pick 0x115bae0 is not
  ported; the host starts every burst with the right hand and alternates.
- [read] The base animation (0x14702a0): nothing is requested with the install's config (AimDefaultAnimName is not authored: hash 0; the aim-driver table applies to Move_Intro and others).

### What the host did before and does now
- Before: the fire animation was not requested or played (a fake entity handle 1); the hero showed HeroStateStationaryFire's Dual_Aim_Full and nothing else.
- Now ([run] webfire_anim_host): `webshooter.cpp AnimEnv` is the ported code's engine (FiringAnimEnv) on the hero graph: Request, entity images of the graph's instances (flags, phase,
  duration, rate), event times from the installed clips (`SwingAnim::eventRange`: 0x28d7820), Release, SetVar, flags/pins; the entry's timers request the animation, the batch
  (base animation, weights) runs on the hero actor's dt each frame, OnExit runs on the state's end (IdleReady) and on a re-entry. Per tap (RB x 3, 40 and 18 frames apart, a ped 7 m ahead by a
  wall): the fire animation of the hand is on the graph on the Firing entry's frame (press + 5), layer 4 right / 3 left, weight 0.17 .. 1.0 in 6 frames, its rate 1.0 then the PostFire
  curve, the web hand's locator moves 0.15 .. 0.55 m relative to the chest, the last animation blends out over 15 frames; the hands R L R; a re-entry keeps the old animation at weight 1.
  In the air (airfire_host, four scenarios) the first fire animation is on the graph on the AirFire entry's frame. The plugin's status line and combat.csv have `fire_anim`.

### What the GTA player does NOT show (the user's note stands until this is done)
anim.cpp plays only layer 0's baked clips through three TASK_SCRIPTED_ANIMATION priorities. The fire classes are **additive layer 3 / 4 classes**: not in the bake (bake_classes.py bakes
layer 0 only and asserts it), and a baked copy would be additive deltas (identity where untouched), not a pose GTA can play. I tried the list entry (OVERLAYS) and reverted it: it would
bake something GTA cannot use. The bake itself was not run (no wall-clock to record). Two ways to GTA playback, neither tried (no game):
1. **Composite bake** (offline, no GTA unknowns): per hand, per Dual_Aim_Full grid point (Aim_Horizontal 5 x Aim_Vertical phase 11) and per frame of Dual_Fire_<hand> (12 at 30 fps), the pose
   base(h, v) + the additive fire clip (bake_swing.py's Pose additive: q = qb * qa, t = ta + tb) at weight 1, retargeted like any class: 2 x 55 clips x 12 frames. AnimDriver plays the composite
   grid triangle at the fire instance's phase while the fire instance exists and crossfades to and from the base grid as a new task over the class's blend times (0.1 in / 0.25 out; the
   `stack()` path of anim.cpp already starts a crossfading task). Assumes the base is static over the 0.4 s (Dual_Aim_Full's phase is the aim pitch, so it is).
2. GTA's additive flag / bone filter on the third priority (AF_ADDITIVE, BONEMASK_ARMONLY_R / _L): unknown how GTA treats a retargeted delta clip; needs a live experiment.

### Tests ([run], tools/capped.sh, ulimit -c 0; load 8 .. 18)
- **state_weapon_firing_anim_oracle** (new, tests/state/): fire 0x146f1c0 / additive 0x146f0e0 / prepare 0x146f340 (1,000,000 cases), weights 0x1470990 (1,000,000: stance 0 91k, 1 286k, 2 90k,
  3 441k, 4 91k; 416k releases; thresholds hit exactly: the pitch hold, the wrist snap and the fire time at 30 / 15 / 15 %), OnExit 0x146ea70 (1,000,000: 350k re-entries, 227k stance 2),
  **seeds 1 and 7, 0 mismatches**. The first run found my stub wrong (State_TimeInState returns a float, not a double), not the port. Not covered, said in the test: the mirror 0x1470e70 (the manager's
  +0x8f1 bit 3: the oracle clears it) and the base animation 0x14702a0 (the host does not reach them with the install's config).
- **Oracle mutants (15, 300,000 cases): 15 of 15 caught**: the early time >= 0; the fire time `>`; the pitch hold `>=` / `> 0`; the early release `>`; PostFireDuration `>= 0`; the exit's looping test dropped;
  the blend's max dropped; the hand `< 2`; the wrist snap `>`; a pinned tag dropped; the additive test inverted; the aim span swapped; rate 1 kept at 0; the additive time not reset.
- **webfire_anim_host** (new, tests/host/; the run fails on a failed check, it did not at first): per tap the request within 10 frames of the press, the layer, blend in over >= 4 frames from < 0.5,
  rate 1 until the shot and the PostFire curve after, the hand moves > 5 cm, the last animation blends out over >= 4 frames, the hands alternate in the burst, a re-entry keeps the old one at weight 1, the
  fire_anim status; also that the Dual_Fire clips have neither a fire event nor an early transition and that Fire_Right_Full's fire event is 0.1 s from the installed clips.
- **Host mutants (8 relevant)**: caught by webfire_anim_host: no request (also airfire_host, webshooter_host), the weights batch not run, no exit, the rate not passed to the instance, the re-entry exit
  releasing, the fire animation not requested at the entry. **Survived**: the probe's fire event time and the early time read as none (equivalent: no Dual_Fire clip has either event; the mechanism is checked by
  Fire_Right_Full's 0.1 s on eventRange only), the re-entry exit not run (equivalent for the graph: only the manager's hand weights, which nothing reads).
- Exact names, all pass: webfire_anim_host, airfire_host (now also checks the fire animation in the air), webshooter_host, webthrow_host, enemy_host, webstrike_host, webwhip_host, melee_weblines_host,
  ranged_target_host, animdriver_host, state_weapon_firing_oracle, state_weapon_firing_replay (now +0x13c, +0x184 and the hands), state_weapon_poll_oracle / _replay, state_weapon_config,
  state_web_shooter_input_oracle, state_stationary_fire_oracle, state_air_fire_oracle (19 of 19); the 12 hosts on tests/host/ped_world.h (which now records the hero graph per frame) pass. The whole tree builds.
  The plugin's cross build was not run (tools/headcheck.sh at the merge does; main.cpp and host.cpp changes are one status word and one csv column, `fireAnimStatus` is compiled by tse_traversal).

### Ours / Not sure of
- Ours: the hand of a burst's first shot (the right); `fire_anim` (diagnostic); `Graph::SetInstanceRate` and `SwingAnim::eventRange` (the engine calls under MSM2's code, the latter over the existing 0x28d7820 port).
- Not sure of: that a hand's animation in R L R really stays on its layer at the end of its clip (the exit's re-entry branch is read and oracle-checked; no take records the graph, and the graph's
  treatment of an ended instance above layer 0 is the port's); the exact rate curve (the code is read twice: IDA and the disassembly agree); the additive composition on the pose (the native pose VM's,
  not checked against a take).
- Not done: the GTA playback (above), the hand pick 0x115bae0, the base animation's and the mirror's oracle, the AllowEarlyTransition path (no clip has one).

### What the lead should look at (gta/harness/combat_check.py; both need the plugin rebuilt from a commit with this branch)
1. Ground: `--button RB --peds 1 --presses 3 --gap 0.7 --dist 8.6 --heading 100` (the r17-wall recipe: the ped by the plaza wall). In combat.csv the new column **fire_anim** reads `-` before the first
   tap, then `R0.17 .. R1.00` from the Firing entry (press + 5 frames), `R1.00,L0.17 ..` for the second tap, and falls to `-` about 0.25 s after the state's end. That is the hero graph; the video's frames show
   whether Trevor's arms move (they will not until the GTA playback above exists: the clips GTA plays are layer 0's, graph_class stays 21fdeac3).
2. Air: `--button RB --peds 1 --presses 3 --gap 0.3 --jump 0.3 --dist 6 --survive`: fire_anim from the AirFire entry (state air_fire).
3. Nothing else changed in what GTA plays: a regression would be a fatal line or a changed ped result (dead at about 3.25 s with 4 presses).

### For the next worker
1. The composite bake and the AnimDriver crossfade above (the user's note needs it), or the live experiment with the additive flag.
2. The hand pick 0x115bae0 (the takes' first hands of bursts), then 0x187cc70.

## 10-13 (Round twenty-two, Sonnet) The fire animation shown in GTA (the user's note on clip 10: "they don't even move ... one movement and its a snap")

Built on 6729cd02a (round twenty-one). The game was used this round (kept instance, lock mine, stopped and unlocked at the end). Commits: adad0c1d5 (bake, overlay, driver, test), a67721f4c, 112725eb6,
and the ones after it (`git log 6729cd02a..`). Evidence marks: [run] a command or a live session of mine.

### What plays now
The fire classes are additive layer 3 / 4 classes, which GTA cannot play as a delta, so each is baked as a **full-pose overlay**: `anim/bake_fire.py` evaluates the base the hero shows in layer 0 (the aim hold Dual_Aim_Full, or its entry
Stand_ToAimMode) with the fire animation added in MSM2's own composition (bake_swing.py's additive node: q = nlerp(qb, qa * qb, 1), t = tb + ta), retargets it like any class (trevorswing@fire.ycd, 3575 clips of 13 frames) and writes
data/anim/graph/peter_fire_clips.tsv. `GraphSwingAnim::fire()` (swing_anim_graph.cpp, `FireClips`) picks the clip of each fire instance on layers 3 / 4 (one per hand, the newest instance) by its class, its clip variant, the base's class and
variant, Aim_Horizontal / Aim_Vertical (nearest grid vertex) and the base's phase when the instance is first seen. `AnimDriver::update` (anim.cpp) lays it on the top priority of the scripted animation through the bone mask of the arm
(`BONEMASK_ARMONLY_R` / `_L` in the ANIM_DATA's filter slot, `ClipSink::setFilters`), with its priority weight (`setLayers`) and its phase set every frame from the instance's: the **graph's phase and weight**, times the base's share of layer 0
(while the base blends in, the overlay comes in as much). The base keeps the priorities left: its heaviest clips (an overlay in a crossfade between two grid blends does not drop to AnimDriver::stack). Layer 0 is what it was: the body's clips,
phases and weights are unchanged when no fire animation exists (animdriver_host's crossfade, cut and entry checks pass as before).
- Overlay grid: per variant pair (fire class's and base's clip picks under one tag set) of the families aggro_idle / inair / walk / jog: Aim_Horizontal 5 x Aim_Vertical 11 x 4 base start phases over Dual_Aim_Full; Aim_Horizontal 5 x 13 start frames
  over Stand_ToAimMode. The base advances inside the overlay as the fire animation plays (the rate curve of round twenty-one: 1 until the shot, then (1 - phase) / 0.3 per second, the last frame at 1.5 s).
- Status words (plugin status line / `swing`): `anim_note=`, `fire_overlays=`, `fire_clip=`, `fire_why=` (why a fire animation has no overlay: no clip variant or base class baked).
- **Bake wall-clock** (python3 anim/bake_fire.py, no GTA): 127 s and 137 s for two full runs (10 s evaluating 3575 clips, the rest retargeting, the ycd build and the clips.tsc import of all 16 dictionaries); trevorswing@fire.ycd is 31.7 MB.
  No new hard-coded path (the import is bake_classes.import_clips). The dictionary needs a game restart to be installed (boot.py installs data/anim/ycd/*): `gta.sh reload` does not.

### What I tried and what failed [run]
- TASK_PLAY_ANIM with the upper-body + secondary flags (48) on the player in MSM2 mode: it **replaces** layer 0's scripted task (the idle clip stopped playing, the right foot moved 0.12 m: the legs fell back to GTA's own). Flags 16 / 18 (a primary
  partial animation) coexist, but under the secondary full-body layer: the hand moved 0.03 m. So the overlay cannot be a second task.
- A **filter on a priority** of the one TASK_SCRIPTED_ANIMATION works (the `anim_blend` probe, trevorswing@swingvar clips: priority 2 with BONEMASK_ARMONLY_R brought the right hand to the other clip's position (0.78, 0.03, 0.23) and left everything
  else the base's; _L the left arm; UPPERONLY the upper body). That is what the driver uses. Per-priority weights and phases (SET_ANIM_WEIGHT / SET_ANIM_PHASE per priority) follow the graph every frame.
- First plugin: the plugin faulted at boot (`bakedDicts` built a set from iterators of two temporaries: fixed, animdriver_host checks the dictionary is listed). Clip names with capital letters hash differently in ycdtool and ycdxml (lower-case now).
- First live ground run: the overlay appeared 14 frames after the entry and snapped 0.26 m: the graph's idle -> Stand_ToAimMode crossfade holds more than three clips and went to AnimDriver::stack, which plays no overlay. Fixed (the base is cut to its
  heaviest clips while an overlay plays). First air run: 0.28 m snap at the overlay's first frame (the base was still the jump pose, crossfading): the overlay now comes in with the base's share of layer 0 (step 0.153 m after). Two instances of one hand
  (the old tap's fade under the next tap's) took two overlay priorities and hid the new strike: one overlay per hand, the newest instance.

### The hand's travel in the chest's frame [run: gta/harness/hand_travel.py, from combat.csv / combat_bones.csv; `--baseline` = the same recipe before]
Recipes: ground `--button RB --peds 1 --presses 3 --gap 0.7 --dist 8.6 --heading 100`; air `--button RB --peds 1 --presses 3 --gap 0.3 --jump 0.3 --dist 6 --survive`. The firing hand is the one whose fire_anim starts (hands alternate across bursts: R L R before,
L R L in the last ground run). The first ground tap includes the aim hold's entry (the hand rises 0.8 m with or without the fire animation: `added` takes it out against the before run).
| run | tap (hand) | travel m | return m | max frame step m | added by the change m |
|---|---|---|---|---|---|
| ground BEFORE before-ground-20261013-123042 | 1 (R) | 0.797 (aim-in) | 0.797 | 0.082 | - |
| | 2 (L) | **0.025** | 0.025 | 0.001 | - |
| | 3 (R) | **0.045** | 0.038 | 0.025 | - |
| ground AFTER final-ground-20261013-131018 | 1 (L) | 0.611 (aim-in) | 0.539 | 0.094 | 0.204 |
| | 2 (R) | **0.230** | 0.054 | 0.072 | 0.236 |
| | 3 (L) | **0.314** | 0.032 | 0.091 | 0.309 |
| air BEFORE before-air-20261013-123157 | 1 (L) | 0.901 (jump pose -> aim) | 0.901 | 0.242 | - |
| | 2 (no new fire animation) | 0.054 | 0.053 | 0.002 | - |
| | 3 (no new fire animation) | 0.587 (the landing) | 0.587 | 0.286 | - |
| air AFTER final-air-20261013-130951 | 1 (R) | 0.905 (jump pose -> aim + flick) | 0.890 | **0.153** | 0.297 |
| | 2 (L) | **0.173** | 0.072 | 0.041 | 0.173 |
| | 3 (no new fire animation) | 0.569 (the landing) | 0.569 | 0.298 | 0.082 |
An earlier ground run with the same overlays before the per-hand / base-share changes (hands R L R): 0.744 / 0.339 / 0.255 m, steps 0.133 / 0.123 / 0.076. Ground taps 2 and 3 pass (more than 0.15 m and back; no step over 0.10 m in the last run, 0.123 once in the
earlier one). **Not met as asked**: ground tap 1 and air tap 1 are dominated by the body going into the aim hold (the aim-in's own steps are 0.08 / 0.24 m before the change; after: 0.094 / 0.153); the air burst's 2nd and 3rd presses start no fire animation on the
graph (AirFire's steps: it is the graph's, not shown), so there is none to show there. The fire animation's own data steps 0.100 m per 60 fps frame at its fastest (the hand goes 0.4 m out in 0.1 s: along the graph's phase curve, from the baked clips), so a limit of 0.10 m is
the animation's own speed; the live 0.122 m in the earlier run was the return stroke.
No fatal in either session's script.log; the ped ends webbed to the wall as before (`react_webbed_wall`, ALIVE) in the ground run.

### Contact sheets (looked at) [run: data/scratch tapsheet.py, kept in each session dir as taps_sheet.png]
- data/gta/sessions/before-ground-20261013-123042/taps_sheet.png: BEFORE, 6 frames per tap at press + 8 .. 21 rows: after the aim-in the arms hold the same pose for all three taps; nothing moves.
- data/gta/sessions/final-ground-20261013-131018/taps_sheet.png: AFTER, same frames: tap 1 (row 1) the left arm swings out and forward as he goes into the stance; tap 2 (row 2) the right arm flicks out to the right and back inside 0.15 s (last frame); tap 3 (row 3) the
  left arm flicks up and out (5th frame) and returns; the legs and back are the aim hold's as before.
- data/gta/sessions/final-air-20261013-130951/taps_sheet.png: AFTER in the air, from the game camera behind him: row 1 (first tap) the arms spread in the jump pose, then the right arm flicks forward (5th / 6th frames) as the aim hold takes over; rows 2 and 3
  show him tucked in the air with the arms forward in front of his body (the hands are behind the torso from this camera: the bone numbers above are the proof there, not the picture).

### Tests [run, tools/capped.sh, ulimit -c 0]
- ctest by exact name, all pass: webfire_anim_host, airfire_host, webshooter_host, webthrow_host, enemy_host, animdriver_host, state_weapon_firing_anim_oracle (7 of 7).
- animdriver_host `fire` (new): the aim hold with Dual_Fire_Right requested: the overlay clip (fr_d_...) is on the right arm's mask with its priority weight and phase equal to the instance's on all 30 frames, one task for the whole animation, the base on the lowest
  priority; both hands: the base is one priority; a second right tap while the old one fades: one overlay per hand at the newest instance's weight; the instances released: no overlay and `fire_overlays=0`; the fire dictionary is in bakedDicts().
  Mutants (4 of 4 caught): the overlay weight at 1, the phase at 0, the filter dropped, one overlay at most.
- Not run: the rest of ctest, tools/headcheck.sh (the plugin's cross build is what `gta.sh reload` builds: it built on every commit above).

### Ours / Not sure of / Open
- Ours: the whole overlay path (the composite bake, the grids, the start phases, the nominal base advance, nearest-vertex picks, one overlay per hand, the base share, the base cut to its heaviest clips while an overlay plays); the status words; hand_travel.py.
- Not sure of: the composition formula against the native pose VM (taken from bake_swing.py's additive node, not compared with nativePose(); the hand's travel in the bake (0.41 m out) is in the 0.15 .. 0.55 m of webfire_anim_host); the base's advance inside the
  overlay assumes the nominal rate curve (a time-scaled air shot differs: the arm then drifts at most by what Dual_Aim_Full sways, up to 7 deg); Aim_Horizontal (step 0.25: up to 45 deg) and Aim_Vertical (0.1) are nearest vertices, not interpolated (the tests aimed at 0.5 / 0.5 and 0.6);
  the families aggro_idle / inair / walk / jog only: perch, beam, ledge and wall variants have no overlay (`fire_why` says so).
- Open: the arm is replaced on the filtered bones, so a hand's overlay and a base animation that moves the same arm (a swing, a landing roll) do not mix: the overlay ends with the fire instance or when the base class has no overlay row; the air burst's later presses; the hand pick 0x115bae0.

## Lead review of rounds twenty-one and twenty-two (claude, 2026-10-13)

Two Sonnet 5.5 rounds on the user's note on clip 10 ("trevors hadn don't do the animation of webbing them up ... one movement and its a
snap"). The branch's commits cherry-picked on main (0e9ded0eb, the first round's WIP commit, sits BEFORE the branch's merge of main and
has to be picked by hand: without it webshooter.cpp does not build).
- [run] 20 exact-name tests pass on the stacked tree. Lead mutant: the overlay's phase held at 0 (one pose): animdriver_host fails.
- [run] Live f10-20261013-132200 (three RB taps, the r17-wall recipe; the fire dictionary is loaded at a cold boot): `fire_anim` R, L, R,
  each from press + 5 frames, weight 0.17 .. 1.00 over six frames, out over 15; no fatal; the ped is webbed to the wall as before.
  Sheet looked at (data/scratch, zoomed on Trevor): the firing arm goes out toward the ped and back on a tap; between taps he holds the
  aim stance.
- **Not yet MSM2's:** the hand travels 0.23 m and 0.31 m on taps 2 and 3 (the round's numbers) where the baked animation has 0.41 m, and
  tap 1 runs into the aim-in. Side by side with MSM2's half of clip 10 the thrust is there and smaller. In the air the first tap shows
  (0.30 m added) and most later presses start no new fire animation on the graph. So the clip goes to the feedback folder's wip/ and
  the row stays open: the overlay's share at its peak (the weight is the instance's times the base's share of layer 0: why it does not
  reach the bake's travel), the air burst, the hand pick 0x115bae0, perch / beam / wall variants (no overlay baked).
- Ours: the composite bake (the additive clip on a base pose per aim grid point) and its playback through an arm bone mask.

## 10-13 (Round twenty-three, Sonnet) Where the fire animation's thrust was lost in GTA (the lead's review: 0.23 / 0.31 m where the bake has 0.41)

Branch claude-rangedtarget, commits 063878724, c21e7b6f2, 13c470b7c, 2105e9483, f71cabc62 (d17a71b09 is a mask experiment, reverted by 13c470b7c). The game was used (boot 80 s, one lock, stopped and unlocked at the end).
Evidence marks: [run] a command or a live session of mine. No bake was run (no wall-clock to record).

### The cause, in two lines
1. **The overlay's weight was the instance's weight times the share of the NEWEST layer-0 instance.** During the stance entry Stand_ToAimMode -> Dual_Aim_Full cross-fades in layer 0 (12 frames), and a tap that falls inside it
   (ground tap 2) got the share 0.17 .. 0.5 of the hold that was just blending in, although both are the same stance the overlays are baked over: the left hand's overlay weight was 0.06 .. 0.5 at the stroke's peak, the hand travelled 0.195 m (chest frame) where the graph's composed pose travels 0.31 m. Fixed: the share is the stance bases' (an idle or a jump pose in the mix still keeps the overlay out as before), the base is the heaviest of them.
2. **The 0.41 m was measured in a different frame.** The baked clip's hand travel is 0.405 m (body frame, from frame 0) / 0.344 m (chest frame, from frame 0) for Dual_Fire_Left and 0.363 / 0.295 for the right; relative to the first tap row (what hand_travel.py and the graph numbers below use: from the Firing entry, weight 0.33, phase 0.08) it is 0.22 / 0.25. The fire animation turns the torso too (the arm mask does not carry it), so a number taken against the pelvis is larger than one against the chest.

### Numbers [run], per stage (metres; the ground recipe `--button RB --peds 1 --presses 3 --gap 0.7 --dist 8.6 --heading 100`; the host is webfire_anim_host at 40 frames per tap on the same wall rig, its hands R L R where GTA's were R L R in the last runs)
Travel = the largest distance of the hand from where it was on the Firing entry's row (press + 6 frames), over 0.65 s; chest frame / body frame (`hand_travel.py --frame chest|body`; the host's trace: the wrist joint in the chest joint's frame / relative to the pelvis).
| tap (hand) | graph's composed pose (pose VM, host) chest / body | the bake (peak, from entry row) chest / body | GTA before (r23-ground1) chest / body | GTA after (r23-share1) chest / body |
|---|---|---|---|---|
| 1 (R), into the aim-in | 0.77 / 0.53 (at +38 frames; the stance entry's own rise) | 0.21 / 0.25 | 0.736 / 0.510 | 0.746 / 0.521 |
| 2 (L) | **0.308 / 0.352** | 0.22 / 0.25 | **0.194 / 0.195** | **0.305 / 0.306** |
| 3 (R) | 0.184 / 0.214 (0.257 / 0.276 at 18 frames) | 0.21 / 0.25 | 0.256 / 0.254 | 0.256 / 0.254 |
Air (`--presses 3 --gap 0.3 --jump 0.3 --dist 6 --survive`, r23-air1): hand R tap 2 travels 0.120 m in GTA; the air clips (variant e1da8ed5 / 824bc346, Aim_Vertical 0.6) are smaller in MSM2 itself: chest-frame peak from frame 0 0.135 (R) and 0.190 (L) in the bake, so the air thrust is MSM2's own and GTA follows it (0.12 vs 0.144 from the entry row).
The curve of tap 2 (distance from the entry row, per 60 fps frame, VM | GTA after): VM 0 .04 .09 .17 .26 **.31** .30 .27 .22 .16 .10 .05, GTA 0 0 .01 .05 .11 .20 .28 **.30 .30** .29 .26 .21 .12: the same amplitude, GTA two frames later (one of them is the log's: the bones of row N are the pose of frame N-1).
Tap 1 (VM | GTA): VM .00 .05 .11 .19 .27 .35 .39 .43 .47 .52, GTA .00 .00 .00 .03 .06 .11 .18 .27 .33 .40 then .46 .52 .54: the same amplitude, 3-4 frames later (the overlay comes in as much as the stance does, the share of idle).

### What I tried and what it showed [run]
- The retarget is not the loss: bake source (MSM2 composite, data/anim/retarget/fr_*.npz src_pos) vs target (GTA skeleton) hand travel 0.370 / 0.398 (the right clip): +7 %. The bake's composition against the pose VM: the wrist's chest-frame travel at weight 1 in the host (0.32) and in the bake (0.34 from frame 0) agree.
- GTA at the stroke against the bake clip at the same phase, per joint (anim stages): once the overlay weight is 1 and the phase is past 0.5 the hand is within 0.01-0.05 m of the bake; at the peak GTA's shoulder (SKEL_R_UpperArm) is 0.1 m from the bake's because the bake's chest rotates under the arm (the mask has no spine). A different mask (BONEMASK_HEAD_NECK_AND_R_ARM / _L_ARM) gave the same numbers (tap 3: 0.256 -> 0.270, 0.254 -> 0.269 body): the torso part of the thrust (VM body 0.352 vs chest 0.308: 0.044 m) is not carried; reverted.
- The csv's fire_anim column had a comma between the two hands, so csv.DictReader dropped the second hand (hand_travel.py read only the first): this is why round twenty-two reported "no new fire animation" for air taps 2 and 3. The separator is ';' now and the column carries `weight@phase` per hand and `|` the overlays' own weight and clip (`R0.33@0.083;L1.00@0.97|L0.056:fl_d_...`).

### Item 3 (the air burst): MSM2 re-enters per tap, and so does the host
dev/airfire-1 (state_weapon_firing_replay prints it): HeroWeaponStateFiring is entered once per tap, hands R L R alternating 17-18 frames apart (3803/3820, 4254/4271/4289, 4723, 5157/5174, ...). The host does the same: airfire_host with a third tap (AIRFIRE_THIRD=1, AIRFIRE_TRACE=1) holds one Dual_Fire instance per tap (R L R), and the live air run r23-air1 has L, R, L from press+5 each (`fire_anim` rows). The "no new fire animation" of round twenty-two was the csv parse above plus the third press landing after the landing. airfire_host checks it now (two taps, two fire animations).

### Tests [run, tools/capped.sh, ulimit -c 0]
Exact names, all pass: webfire_anim_host, airfire_host, webshooter_host, animdriver_host, webthrow_host, enemy_host, state_weapon_firing_anim_oracle (7 of 7).
New in animdriver_host (`fireDuringStance`): a right tap during the Stand_ToAimMode -> Dual_Aim_Full cross-fade: overlay weight = the instance's on 6 frames; while the stance still blends in from idle it is more than 0.05 below it on 5 frames. Mutants (3 of 3 caught, each read): only the newest instance's share (frame 20: overlay 0.1667, graph 1.0), every layer-0 instance counts as a base (frame 3: overlay 0.667 = the instance's, expected lower), no share at all (frame 2: 0.333 = the instance's). Restored with `git checkout` + touch after the commit.
airfire_host: a mutant on the count (3 fire animations expected) aborts the run as it should.

### Contact sheets (looked at)
- data/gta/sessions/r23-share1-20261013-134053/tap2_sheet.png (zoomed on Trevor, 15 fps, 6x2, from 1.95 s): the left arm goes out forward-left and up in frames 2-4 (three frames at 15 fps), the hand well away from the chest, and is back at the chest by frame 5 while the web hits the ped; the legs stay in the aim crouch.
- data/gta/sessions/r23-air1-20261013-134225/air_sheet.png: in the air he is tucked and the camera is behind him: the arms are behind the torso in the first rows (the bone numbers above are the proof); on landing the left arm swings out (row 3, first frame) and back.
No fatal in script.log of either session; the ped ends webbed to the wall (ground).

### Ours / Not sure of / Open
- Ours: the share rule and the base pick (the stance bases as one), the fire_anim column's format, hand_travel.py's body frame. Everything else of the overlay path is round twenty-two's.
- Not sure of: the GTA two-frame delay is the log's and GTA's pipeline (I did not separate them; the base layers have the same); the VM's tap 3 (0.18 m) is smaller than GTA's 0.256: the VM starts the third tap from the end of the first right animation, GTA's overlay replaces the arm with base + the newest fire (history of old instances is not composed); a hand-order match (GTA's R L R vs the host's R L R) was by position only.
- Open: tap 1 runs 3-4 frames behind the graph (the idle -> stance mix: an overlay over idle would need its own base rows in bake_fire.py); the torso's share of the thrust (0.04 m; the mask is the arm's); perch / beam / ledge / wall variants have no overlay; **item 4, the hand pick 0x115bae0, is not ported**: re-read this round (IDA decomp, data/re/ida/decomp/115bae0.c, Hex-Rays warns of a local allocation failure): it reads the manager's +0x858 / +0x85c, the target's offset in the hero's frame, the angle between the hero's facing and the target (acos of a dot product, scaled), the config's three limits at +0xc0 / +0xc4 / +0xc8 and the manager's +0x890 (last fire time): a rule on the angle of the target to the left or right of the facing, with a time hold, not a plain alternation; it needs an oracle on the exe (1,000,000 cases) and the take's first hands (R3414 / L3408 / R3803 ...) to check; the host still starts every burst with the right hand.

## Lead review of round twenty-three (claude, 2026-10-13)

A Sonnet 5.5 round. Its commits after its merge of main cherry-picked on main (with the lead's throw-power commit under them), built.
- [run] 10 exact-name tests pass. The round's three mutants are in the share rule I would have mutated; I ran none of my own.
- [run] Live f10b-20261013-135020 (the same three taps): `fire_anim` R at row 32, L at 80, R at 136; no fatal; the ped webbed to the
  wall. Sheet at 15 fps, zoomed (looked at): on the third tap the right arm is out toward the ped for three frames and back; the
  left arm's tap is on the far side of his body from this camera.
- The round's finding on round twenty-two's "0.41 m": it was measured from another frame of the clip; from the entry row the bake has
  0.22 / 0.25 m and GTA now reaches the graph's own travel on tap 2 (0.305 against 0.308 m). My review of twenty-two repeated that
  number without checking its frame.
- Open, as the round says: the hand pick 0x115bae0 (the host starts a burst on the right hand), tap 1 three to four frames behind the
  graph, the torso's share, no overlay on perch / beam / ledge / wall.

