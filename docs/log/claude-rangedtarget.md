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

NOT ported (no code, nothing checked), in the order the next worker should take them (the first lines are what the host's pipeline needs for actions 1 .. 5):
1. The setup 0x10e1bd0 (aim mode 2 pick setup, installs the callback 0x10df5a0 (0x612 bytes) and reads the aim manager through 0x1045390 / 0x1049170 / 0x1049150 /
   0x1047d70); the driver, the takedown pick and stage 9 abort (`rt::NotPorted`) where the original would reach it (aim modes 1 / 2 only: the 0x10da470 caller passes mode 1).
2. The candidate add 0x10d8de0 (0x922: halo-result filter, component lookups by ClassInfo, cone rejection, collider-bias fields) and stage 2 0x10e72b0 (halo query results ->
   candidates, aim target, removal of candidates not seen: read, the decompilation is in data/re/decomp/10e72b0.c and 10d8de0.c); stages 5 0x10e6730 (+0x10e8cf0), 7 0x10e7760,
   8 0x10e43e0 (read: height-band blends over selection +0x178 / 0x1f8-byte entries, per-query bias records +0xcc00 + 0x18 j, 3 x 0x20-byte local tables built by the vector
   constructor 0x10d9710), 1 0x10d99a0, 3 0x10e3bd0, 4 0x10e5140; the pipeline 0x10e5a40; the leaf helpers 0x10e0d90 / 0x10e1450 / 0x10e1550 / 0x10e3a70.
3. The other callbacks / setups: 0x10de430, 0x10def60 (installed by 0x10e1730), 0x10df5a0; the aim-mode picks 0x10daec0 and 0x10dba30 (with the wrappers 0x10db8f0 .. 0x10dc690).
4. The collider / resolver (16 functions other than 0x10d2f20 / 0x10d2330 / 0x10e38c0) and the aim manager's update 0x1049290 / slot fill (0x10481a0): nothing started.
5. The whole-pipeline oracle (needs 0x10e5a40): not started. What exists instead is the stage 9 oracle (rangedtarget_pick_all_oracle), which runs the original and the port
   on random scenes end to end for the pick half of the pipeline.
The host cannot use the pipeline yet: stages 1 .. 5, 7, 8 and the candidate collection are missing.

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
  direction +0xa040 (flag 0); the six callers' flag byte goes into record bit 0.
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
