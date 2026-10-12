# Hero ranged targeting: processor, collider, resolver (claude-rangedtarget, 10-10)

Binary `Spider-Man2.exe` v1.131.0.0, RVAs. Port: `port/rangedtarget/`, `port/include/msm2/ranged_target.h`, oracles
`tests/rangedtarget/`. Log with evidence and status: `docs/log/claude-rangedtarget.md`.

Evidence grades: (P) the function was ported and its oracle shows the original and the port agree (the layout facts the port reads are
therefore right); (D) read from the disassembly / decompilation only; (S) a structural guess from the call tree or a reflection table that no
port has confirmed. The pipeline table, the collider paragraph and the image layout table are mostly (D) / (S); the sections on the
ported functions are (P). No recording was replayed (no game was run): nothing here comes from a live session.

## Corrections to the earlier recon (docs/re/wam-targets.md, docs/log/claude-gadgets.md)

- The object at `[HeroPointerCache+0x128]` that the strike code calls "the HeroRangedTargetCollider" (0x10481a0, 25 slots at
  +0xba88) is the **HeroAimManagerLocal** (ClassInfo 0xb21f680, 0xcab0 bytes, docs in `msm2/aim_manager.h`). Its per-frame update is
  0x1049290 (the 0xcab0-byte image has the slot array +0xba88, 25 x 0x34, the aim mode +0x68, the release / input handles +0xba74 /
  +0xba78). The real `HeroRangedTargetCollider` (ClassInfo 0xb222370, 0x2bbf0 bytes) is `[cache+0x130]`, the processor
  (ClassInfo 0xb222560, 0x10040 bytes) `[cache+0x138]` as already known. `0x10481a0 (aim, type, check)` returns the actor of the aim
  manager's slot for pick type `type`; the slots are filled by 0x1049290 from the processor's results (0x10ddde0 / 0x10dd760 /
  0x10ddbd0 getters).
- "The update 0x10e5a40" is not the batch hook: the processor's ClassInfo batch A is 0x10d83b0 (-> 0x10e5eb0, the occlusion pass,
  gated on the processor's `+0x9fda` bit 3), batch B 0x10d8430 is empty. 0x10e5a40 is the **per-frame pipeline** called from the aim
  manager's update 0x1049290 (`0x10e5a40([cache+0x138], dt)`), followed there by 0x10fc750([cache+0x1a0]) and 0x14eaa0.

## Objects

| Object | Where | Size | Notes |
|---|---|---|---|
| HeroAimManagerLocal | `[cache+0x128]` | 0xcab0 | the slots the strike / yank code reads (0x10481a0, 0x1048510, 0x1048c30, 0x1048750 ...) |
| HeroRangedTargetCollider | `[cache+0x130]` | 0x2bbf0 | per-target visibility ray / sweep slots, 0x80 x 0x568 bytes at +0x58 |
| HeroRangedTargetProcessor | `[cache+0x138]` | 0x10040 | candidates, per-pick-type scoring, results |
| HeroRangedTargetColliderResolver | a component, +0x48 holds the collider's handle | 0x50 | batch A 0x10d1e90 -> 0x10d26e0 (result resolution) |

Pick types ("HeroRangedTargetAction", enum 0x68105959, the second argument of 0x10481a0 and of the processor's per-type picks):
0 kDefaultCamera, 1 kWebStrike, 2 kTraversalStrike, 3 kGadget, 4 kThrownObject, 5 kYankObject, 6 kRequestTakedown, 7 kTentaclePunch,
8 kVenomDash, 9 kBodyDropoff, 10 kAntiVenomBomb, 11 kChainLightning, 12 kThunderClap (13 kAll). The web strike asks types 2 then 1;
the web shooter and gadgets (Web Grabber, Spider Rockets, ...) type 3; the yank / web-people-to-walls path 4 / 5; takedown request 6.
The 61 callers of 0x10481a0 pass: 0 (0xb84d23, 0xb85291, 0xf67d47, 0xf6926d, 0x10f765a, 0x10fcd54, 0x146f48f, 0x18808ec), 1 (0x104d90a,
0x110bced, 0x12b2a56, 0x144b7be), 2 (0x104e57d), 3 (0xf68887, 0xfe1859, 0x1126cdc, 0x1126eaa, 0x144b792), 4 (0x1277e7b, 0x12780be,
0x1280dbe, 0x12a233f, 0x12a4ba4), 5 (0x110ddb4, 0x110e536), 8 (0x11072ae, 0x11074e6, 0x110be17), 9 (0x111b3b7), 0xa (0x110b922), 0xb
(0x110c0dc), 0xc (0x110c2ca), others from a variable.

## Configuration (read at run time, ConfigNode)

`configs/hero/hero_rangedtargetuserconfig.config`, type `HeroRangedTargetUserConfig` (0xa28 bytes; SharedHeroConfig +0x360
`RangedTargetUserConfig` is the asset reference). The processor's `+0x9eb0` points at its `TargetSelection` (`HeroRangedTargetSelection`,
0x8c8 bytes, user config +0xd0; `lVar18` / `cfg` below). Fields (offsets within TargetSelection, from the reflection table
`data/re/reflect.tsv`): DefaultRangesXZ +0x08 / DefaultRangesY +0x48 (`HeroRangedTargetRanges`, 0x40 bytes: 13 floats, one per pick
type in the order DefaultRange, WebStrikeRange, GadgetRange, ThrownObjectRange, YankEnviroRange, RequestTakedownRange, AimModeRange,
TentaclePunchRange, AntiVenomBombRange, ChainLightningRange, ThunderClapRange, VenomDashRange, BodyDropoffRange), InvalidTargetBonusRange
+0x88, MaxCameraPitchOnMoveStick +0xc8, ScreenSpaceHeadClearance +0xcc, MaxScreenSpaceViewTweak +0xd0, **MoveStickScoring +0xd8**
(0x408 bytes: MaxAnglesWithInput +0xe0 and AngleConfidenceRegions +0xf0 dynamic arrays, MoveStickNoInputDecayTime +0x100,
JumpOverTargetRingRadius +0x104, JumpOverTargetRingMinHeight +0x108, JumpOverBiasDistance +0x10c, OffscreenData +0x110, HeightData +0x178,
HorizontalScreenBias +0x490, **InstanceTypeData** +0x4b8 (dynamic array, 0x50-byte `MoveStickScoringInstanceTypeData`: DistanceFromAimLine
Min/Max/Inner, DistanceForMin/MaxAngleBias, Min/MaxAngleDistanceBiasXZ, MaxBiasAngle, Min/MaxAngleConfidenceBias, DistancePowerCurve,
BiasForHorizontalScreenPosition), **PerActionData** +0x4c8 (0x20 bytes: Actions, BiasForHeight, null / stick instance-type indices)),
AutoLookScoring +0x4e0, TraversalStrikeScoring +0x4f8 (MaxAngle), AimLockTargetCycleScoring +0x508, SuggestedCombatTargetData +0x530,
**OcclusionData +0x558** (CasterMovePillRadiusMultiplier +0x560, ReceiverMovePillRadiusMultiplier +0x564, FallbackCasterRadius +0x568,
FallbackReceiverRadius +0x56c, OcclusionHeightFlattenAmount +0x570, DistForMaxOcclusion +0x574, DistForMinOcclusion +0x578,
ProjectionDistanceForMax +0x57c / Min +0x580, TwoSideOcclusionMult +0x584, MovementThresholds +0x588, ProjectileThresholds +0x598),
NeutralStickBiasForMod +0x5a8 / AgainstMod +0x5c0, BiasForWebStrike +0x5d8, BiasForGadget +0x5f8, BiasForThrownObject +0x618,
BiasForYankObject +0x638, BiasForTentaclePunch +0x658, BiasForVenomDash +0x678, BiasForAntiVenomBomb +0x698, BiasForChainLightning
+0x6b8, BiasForThunderClap +0x6d8 (`HeroRangedActionBias`, dynamic arrays of 0x38-byte entries), RangedTargetSelectionTimeScale +0x6f8,
YankAndThrowScoring_Default +0x700 / _Default_Bot +0x740 / YankAndThrowDownLongRangeScoring +0x780 / YankGroundCloseRangeScoring +0x7c0 /
DodgeUnderSlamScoring +0x800 / YankPerfectDodgeScoring +0x840 / HeroVenomThrowScoring +0x880 (`HeroRangedTargetYankAttackScoring`, 0x40
bytes). The component biases come from `HeroRangedTargetBiasComponent` (ClassInfo 0xb1f6500, ApplyAntiWebShooterSpamBias,
ApplyGadgetVulnerableBias, Bias, ForceLOSSuccess) and `RangedTargetModifier` (0xae9aca0). The dumped asset:
`data/msm2/configs/configs/hero/hero_rangedtargetuserconfig.config(.values).json` (not shipped; the port loads it from the install).

## The processor image (0x10040 bytes): what is known

| Offset | Content |
|---|---|
| +0x48 | HeroPointerCache |
| +0x54..+0x78 | handles: the hero, the HaloQuery ids (+0x58..+0x74, eight of them: the candidate sources, see stage 2) |
| +0x7c | u8 candidate count (<= 0x80) |
| +0x80 | handle -> candidate index map (0x3093350 insert / 0x3093b20 find / 0x30959d0 / 0x3096a20 remove) |
| +0x5b0 + 0x38 i | candidate record (below) |
| +0x21b0 + 2 i | u16 per candidate: the pick types the candidate is valid for this frame (stage 5, 0x10e6730) |
| +0x22b0 + 0xd0 i | per candidate, 13 x 0x10 bytes (one per pick type): angle / height rating of the candidate's best sub-location, zeroed each frame |
| +0x8ab0 + 0x20 i | per candidate 0x20 bytes (candidate screen-space data) |
| +0x9ab0 + 8 i | per candidate {movement, projectile} occlusion amounts (the occlusion pass writes them) |
| +0x9eb0 | pointer to the TargetSelection config |
| +0x9eb8 | the camera (0x2c97530(0x14c0b50e0, id)) |
| +0x9ec0..+0x9eff, +0x9f00..+0x9f3f | the camera matrix and the hero matrix (2 x 0x40) copied from the engine (stage 1), +0x9f40 hero quaternion, +0x9f50 NegElevation, +0x9f54 hero forward XZ |
| +0x9ef0 | hero position (inside the camera matrix copy: row 3) |
| +0x9f64 | hero bounds (Entity_WorldBounds), +0x9f88.. camera / stick inputs, +0x9fa0 / +0x9fa4 (handles: the suggested / previous target), +0x9fd8 .. +0x9fda flag bytes (bit 3 of +0x9fda: the pipeline is disabled this frame) |
| +0xa1f0 | u8 count of the query list (<= 0xc0), +0xa1f4 + 0x38 j: query record (0xa1f4 j, +1 candidate index, +2 i16 sub-location, +4 u16 type mask, +6 u16 types that rated it, +8 point xyz) |
| +0xa0f4 | the hero's aim mode (0 off, 1 aim, 2 aim latched) |
| +0xcbf8 | 0xc00 bytes cleared each frame (stage 8) |
| +0xd898 | 0xb60 bytes cleared each frame |
| +0xdc18 .. | the active pick record (function pointer, entry pointer, hero point ...): built by the pick setups 0x10e2110 / 0x10e24e0 / 0x10e28a0 / 0x10e2c10 / 0x10e2f40 / 0x10e1730 / 0x10e1bd0 / 0x10e1f90 |
| +0xe3f8 .. +0xe540 | per-type result slots (13 x 0x34-byte results are copied one slot down at the start of the frame, so the previous frame's results sit in +0xe494..; the new ones are zeroed and filled by the picks: handle, candidate index, sub-location) |
| +0xe428 | result of the pick 0x10e1020 (3 words) |
| +0xe5bc + 0x34 k | occluder cone records (k < +0xffbc, at most 0x80) |
| +0xffbc | u8 occluder count |
| +0x10010 .. +0x1003c | score constants (the callbacks' "invalid" values), +0x1000c flag byte (bit 1: gadget-vs-melee mode, bit 3) |

Candidate record (0x5b0 + 0x38 i): +0x00 actor id (ActorId), +0x04 InvestigateStimulusComponent handle, +0x08 WAMTarget-like
(Health / AwarenessTargetability: `0x14b2173d0` WAMTarget for the first lookup, +0xc19.. Health), +0x0c EnviroInteractBase,
+0x10 MeleeInteractable, +0x14 RangedTargetModifier, +0x18 HeroRangedTargetBiasComponent, +0x1c MoverStandard, +0x20 SkinManager, +0x24 actor
handle (the key of the map at +0x80), +0x28 u16 collider slot (0xffff none), +0x2a u16 pick types the target qualifies for (0x10dd420
over TargetData +0x4c), +0x2c u16, +0x2e u16 flags (bit 0 valid, 3 ..., 5 skin / carried, 6 colossus-like, 8 / 9 tether), +0x30 u32 TargetData
+0x4c (kHeroRangedTarget 0x2000, kThrowable ...). (Layouts marked by their first use; offsets +0x04..+0x20 were read off 0x10d8de0.)

## The pipeline 0x10e5a40(processor, dt) and its nine stages

0x10e5a40 (0x37e bytes): 0x10d99a0, [if `+0x9fda` bit 3 is set: 0x10e80e0 only] clears the per-frame state (candidate flag bit 0, occluder / query counts, `0x22b0`, `0xcbf8`,
`0xd898`, copies the previous frame's result slots one down), then stages 2..9, then the hand-off of `+0x78` (the suggested target
handle) through the resolver of the aim manager (0x1048510, `[cache+0x128]`, slot with generation).

| # | Function | Size | What it does (inputs -> outputs) | Direct callees below it |
|---|---|---|---|---|
| 1 | 0x10d99a0 | 0x86a | gather: `[cache+0x108]` hero actor matrices (vf 0x80, 0xb8, 0x58..), camera (0x2c97530), the hero state (State_TimeInState 0.25 s ... flags in +0x9fd8..+0x9fda: kWallCrawlEnter, HeroStateRun, HeroStateWallGrasp classes), mover +0x6dc / +0x6e0, button states (`vf+0x70` 0x33 / 0x34 / 0x30 / ...), the HeroTargetingIgnoreViewCollision holder, the selection config pointer (user config + 0xd0: `0x14b222660` default or from `[cache+0x80]` 0x7df10), the 8 halo queries (0x1069280 count: gates the pipeline on the hero's query count) | 20 engine calls |
| 2 | 0x10e72b0 | 0x4aa | resets the query list, walks the eight halo query result lists (0x436ac620 -> handles) through **0x10d8de0** (candidate filter + add, 0x922, uses 0x10dd420 / 0x10dd170 / 0x10dd840), adds the aim target (0x1047d40 / 0x1047e00 of the aim manager), then removes the candidates not seen this frame (flag bit 0 clear: swap-with-last, fixing the map and all per-candidate arrays) | 0x10d8de0 |
| 3 | 0x10e3bd0 | 0x70f | the stick: StickWorldDirection (0x144e060) magnitude / angle with the 3-state hold (0x3676910 / 0x3676890: 0 neutral, 1 held, 2 turning), sticky direction +0x9fec / +0xa008, button holds (0x775e96e1 WebStrike, 0x9d43c80f UseGadget) for the "recent press" bits +0xa064, camera / hero facing blends, **0x10d9780** (stick-turn rotation by up to MaxCameraPitchOnMoveStick) | 0x10d9780 |
| 4 | 0x10e5140 | 0x8f3 | the view: camera projection matrix (0x10e3380), the hero aim line, the head clearance (ScreenSpaceHeadClearance / MaxScreenSpaceViewTweak: +0xa0b4), a 100 m line cast along the aim line (0x30d4650, a world ray), the view basis and aim point (+0xa074..+0xa0e4) | 0x10e3380 |
| 5 | 0x10e6730 | 0xb7c | per candidate: the pick types it is valid for (`+0x21b0`: awareness, hit-react, bot state, spider-sense / "colossus" ...), then its sub-locations (anim joints through **0x10e8cf0**, 0x523 bytes) pushed as query records into the 0xc0-entry query list with the type masks | 0x10e8cf0, 0x10d2f20 |
| 6 | 0x10e38c0 | 0x1a3 | per candidate: the **collider request flags** (0xf / 0xa00f / 0x40 / 0x2000 / 0xa0 / 0x80 ...) from the valid-type word, passed to 0x10d2330 which opens (or finds, hash map +0x2b590) the candidate's collider slot and ORs the flags into slot +0x5c; the slot index goes to candidate +0x28 | 0x10d2330 |
| 7 | 0x10e7760 | 0x977 | per candidate: the hero-relative targeting gates (EngineCos of the hero's yaw cones +0x130 / +0x138, LinearStep of +0x9f94), the weak "can still see" state from the collider results (candidate flags), the active-finisher / skin cases (component 0x14c241da0) | |
| 8 | 0x10e43e0 | 0xaad | clears +0xcbf8 (0xc00), loops the per-type bias tables (`0x1f6bb50(cfg+0xd8, i)`: PerActionData), sorts (0x10d9710 comparator over 0x20-byte entries) candidates for the horizontal screen bias, writes the per-candidate bias records (+0xcbf8 + 0x18 i: three floats) | |
| 9 | 0x10e4e90 | 0x2a6 | (P: ported, rangedtarget_pick_all_oracle) copies the 13 result slots down, clears +0xd898, then the per-type picks: aim mode 1 -> 0x10daec0 only; aim mode 2 -> 0x10dba30; otherwise **0x10da470**(proc, type, ...) for types 0, 1, 3 (and 5, 7, 10, 11, 12, 8, 9) with the gadget-mode flag byte, 0x10dce10 (type 2), 0x10dc6d0 (type 4), 0x10dc620 (type 6). The aim-mode picks additionally set the `0xdc18` record, `0x10dd840`, and end in 0x10e1020 | 0x10da470, 0x10daec0, 0x10dba30, 0x10dc620, 0x10dc6d0, 0x10dce10 |

The batch hook 0x10d83b0 runs **0x10e5eb0** (the occlusion pass, 0x87b bytes) every frame when the pipeline is enabled; it follows
stages 5..6 of the previous frame's pipeline (the query list it reads is the one stage 5 built): ported, see below.

### Pick machinery

- `0x10da470(proc, type, a, b)` (0x67f): the per-type pick over the query list. Pick setup (the `+0xdc18` record) by the type's setup
  function (`0x10d8bf0` switch: case 1/2 -> 0x10e2110 (+0x10e0190 score), 4 -> 0x10e2f40, 5/6/7 -> 0x10e24e0 (types 3 / 5 / ...),
  3 none), then `0x10e1020(proc, record, out3)`: loops the query list, skips entries whose type mask lacks the type's bit
  (`1 << record[0x78]`) or whose candidate's TargetData bits do not overlap `+0xa198`, calls the score callback `record[0](proc,
  &score, query, record)`, keeps the best (score >= 0, lowest) and its handle / index / sub-location in the 3-word out; sets
  query +6 bit when the score is valid. `0x10e11a0(proc, record, flag)` finds the per-type config entry (`PerActionData` that lists the
  type, `+0x28` pointer; with the flag, the stick instance-type index into `record[0x7b]`).
- Score callbacks (6): **0x10e0190** (0xaa2, the general scorer: distance / angle bias, instance-type bias curves, height / location
  bias, occlusion amounts, offscreen decay, neutral-stick modifiers, per-action bias entries; called directly by types 1, 2, 4, 5, 6, 7 and
  through 0x10e0c40), **0x10e0c40** (0x147, the aim-mode wrapper: view-cone test with the angle limits +0xe578 / +0xe588, else 0x10e0190),
  **0x10de430** (0xb1d), **0x10def60** (0x63b, installed by 0x10e1730, the zip-to-perch / vent scoring), **0x10df5a0** (0x612, installed by
  0x10e1bd0), **0x10dfbc0** (0x5ce, installed by 0x10e1f90). Auxiliaries 0x10e0d90 (0x133), 0x10e1450 (0xfa), 0x10e1550 (0x1d2) are leaves of them.
  Each callback takes (processor, float* score + flag byte, query record, pick record) and returns a score with the scorer's constants
  at +0x10010 (rejected) / +0x10014 / +0x10018 / +0x1001c ... (written by 0x10e5a40's setup, equal to 1e30-style "invalid" values).
- Pick setups: 0x10e2110, 0x10e24e0, 0x10e28a0, 0x10e2c10, 0x10e2f40, 0x10e1730, 0x10e1bd0, 0x10e1f90 (they read the hero's aim state through
  0x1045390, the bias entry lookups, EngineAtan2, 0x10dd170 / 0x10dd840 (two ramp-evaluation helpers over the instance-type /
  height-bias dynamic arrays)).

## Collider (0x2bbf0 bytes) and Resolver (0x50)

Two components. Batch A of the collider (0x10d1ce0, every frame when enabled) toggles +0x2bbe8 bit 0, runs **0x10d7950** (0x502: caches the
hero's matrices, camera, mover and held-object state into +0x2b458..+0x2b548: view matrix +0x2b458, hero matrix +0x2b498, ... flags +0x2b548;
the collider's frame counter +0x2b54c) and **0x10d2f80** (0xdd6: harvests the finished ray / sweep jobs: reads each slot's results, 0x2c006d0 /
0x2c00900 results, sets the slot's visibility bits, EngineAtan2 for the view angle, 0x10d4340 / 0x10d51c0 / 0x10d5470 / 0x10d5ea0 the
sweep result readers). Batch B (0x10d1d60) schedules the **ray job** (0x2a6e490 with 0x10d76e0, ClassInfo-job on `+0x2b588`) when `+0x2badc` > 0
(requested slots). The job 0x10d76e0 -> **0x10d3d60** (0x3bb): for each of the 0x80 slots (0x568 bytes at +0x58; slot +0 is the frame stamp that
must equal the collider's `+0x2b54c`; +0xc the target actor handle (+0x64 of the slot offset in the code), +0x5c the OR-ed request flags) it
issues: flag 0x40 -> a view sweep (**0x10d46a0**, 0x46d: Coll_IssueRay / Coll_IssueSweep 0x2c006d0 / 0x2c00900 with a query-filter), flag 0x80 ->
a second sweep with the "reduced" filter, flag 0x2000 -> a ray (Coll_IssueRay 0x2c006d0) from the camera to the target's joint (joint
matrix 0x1405b4cf0 / head), flag 0x8000 -> a check bit from the actor's skin manager. Results are written into the slot (+0x10.. ray result,
+0x5b?..) and read by the **next frame's** batch A: the visibility lags one collider frame (the job runs after the frame's update, the
harvest happens before the next one). The Resolver (batch A 0x10d1e90 -> **0x10d26e0**, 0x833) maps those raw results to the per-slot
visibility / "clear" booleans the aim manager and the processor read (0x10d6a70 0x160, 0x10d6bd0 0xb3, 0x10d7000 0x33c).
The processor reads the collider only through the slot index in candidate +0x28 (0x10d2f20(collider, handle, idx) = slot pointer or 0 when the
slot's handle (+0x64 + 0x568 idx) differs), the request flags it writes in stage 6, and the occlusion pass.

## Function inventory (RVA, size) and port status

See the `docs/log/claude-rangedtarget.md` "Ported" table for oracle names and counts. Sizes below: 37 processor functions and 17 collider /
resolver functions (the full call-tree scripts: `data/scratch/claude-rangedtarget/*_bfs.txt`).

Processor (47 KB): 0x10d2330 (0x230), 0x10d2f20 (0x5b), 0x10d8bf0 (0x1ec), 0x10d8de0 (0x922), 0x10d9780 (0x21c), 0x10d99a0 (0x86a),
0x10da470 (0x67f), 0x10daec0 (0xa27), 0x10dba30 (0xbec), 0x10dc620 (0x64), 0x10dc6d0 (0x6f8), 0x10dce10 (0x123), 0x10dd170 (0x2a6),
0x10dd420 (0x216), 0x10dd840 (0x2b3), 0x10e1020 (0x178), 0x10e11a0 (0xea), 0x10e1730 (0x49e), 0x10e1bd0 (0x3bf), 0x10e2110 (0x3c6),
0x10e24e0 (0x3be), 0x10e28a0 (0x367), 0x10e2c10 (0x32b), 0x10e2f40 (0x440), 0x10e3380 (0x10a), 0x10e38c0 (0x1a3), 0x10e3bd0 (0x70f),
0x10e43e0 (0xaad), 0x10e4e90 (0x2a6), 0x10e5140 (0x8f3), 0x10e5a40 (0x37e), 0x10e5eb0 (0x87b), 0x10e6730 (0xb7c), 0x10e72b0 (0x4aa),
0x10e7760 (0x977), 0x10e80e0 (0xbda), 0x10e8cf0 (0x523); plus the 6 score callbacks 0x10e0190 (0xaa2), 0x10e0c40 (0x147), 0x10de430 (0xb1d),
0x10def60 (0x63b), 0x10df5a0 (0x612), 0x10dfbc0 (0x5ce) and 0x10e0d90, 0x10e1450, 0x10e1550, 0x10e1f90 (not fetched). Collider /
resolver: 0x10d1ce0 (0x7e), 0x10d1d60 (0x12d), 0x10d1e90 (0x87), 0x10d26e0 (0x833), 0x10d2f80 (0xdd6), 0x10d3d60 (0x3bb), 0x10d4340 (0x355),
0x10d46a0 (0x46d), 0x10d51c0 (0x2a4), 0x10d5470 (0x8cf), 0x10d5ea0 (0x340), 0x10d6a70 (0x160), 0x10d6bd0 (0xb3), 0x10d7000 (0x33c), 0x10d76e0
(0x9a), 0x10d7950 (0x502), 0x10d1af0 / 0x10d1bb0 / 0x10d1c10 / 0x10d1c60 (resolver / collider vfuncs: lookups).

Engine callees (external to the 0x10c..0x10fa region, from the call-tree scripts): 0x378800 actor position, 0x38a3d0 Normalize, 0x39c130
Entity_WorldBounds, 0x4c15d0 NegElevation, 0x55a600, 0xa3a0c0 (awareness visible), 0xa96b90 (combo effect end), 0xafe070, 0xc370a0, 0xf27050 /
0x1047c70 / 0x10491b0 / 0x1056340 (button hold) / 0x1069280 (aim-manager state) / 0x144e060 StickWorldDirection / 0x144e4f0 / 0x160b270 (VolumeHunter) /
0x1f6ba20 / 0x1f6bab0 / 0x1f6bb00 / 0x1f6bb50 (dynamic-array element accessors), 0x29ba760 Driver_ActorPosition, 0x29bea20 / 0x29bd860 component
lookups, 0x28a8970 / 0x29bd7b0 handle resolvers, 0x2b15fe0 Anim_JointMatrix, 0x2ce9b60, 0x3093350 / 0x3093b20 / 0x30959d0 / 0x3096a20 (the handle
map), 0x30d4650 (line cast), 0x2bcde70 .. 0x2bd7490 (the collision-filter object), 0x2c006d0 Coll_IssueRay, 0x2c00900 Coll_IssueSweep, 0x2bf1720,
0x3126910 EngineAtan2, 0x3129560, 0x312b720, 0x34d2d20 EntityHandle_Resolve, 0x36a8730, 0x5b4cf0 (joint position), 0x11486a0, 0x2a6d800 (job
completion).


## Port status and what the ported functions established (P)

Ported with oracles (details, counts and mutants in the log): 0x10e5eb0 occlusion, 0x10e3380 projection, 0x10d2f20 collider slot, 0x10e11a0
per-action entry, 0x10e1020 best entry, 0x10e0190 / 0x10e0c40 score callbacks, 0x10dd420 pick-type mask, 0x10d9780 stick turn, 0x10dd170 /
0x10dd840 angle regions, 0x10e2110 / 0x10e24e0 / 0x10e28a0 / 0x10e2c10 pick setups.

Facts the ports fixed:
- The score callback signature: `(processor, float* out, query record, pick record)`; the 3 words `{handle, candidate index, sub-location}` of a
  pick result are written by 0x10e1020 (handle 0 when the winning callback set the flag byte, `out[1] bit 0`, which means "valid but beyond the
  soft limits"). A callback that rejects a candidate returns one of the processor's constants (+0x10010 hard limit, +0x10014 aim cone, +0x10018 not
  the forced target, +0x10024 other forced target, +0x1002c yaw outside, +0x10030 pitch gate, +0x1003c occluded), all >= 1e30-ish in the
  image, so 0x10e1020 never picks them.
- Pick record (the `+0xdc18` / stack record): +0x00 callback, +0x08 / +0x0c forced target handle / sub-location, +0x1c / +0x20 the previous target and its
  sub-location, +0x28 PerActionData entry, +0x30 occlusion threshold block (selection +0x588 movement-like types / +0x598 projectile-like;
  {+8 relax, +0xc reject}), +0x38 hero point, +0x44 aim point, +0x50 direction, +0x5c unit XZ of it (x, 0, z), +0x78 type (u16), +0x7a kind (3 stick
  / 6 directed / 0 latched stick / 0x100 narrow / 5 toward a target), +0x7b instance-type index, +0x7c yaw, +0x80 pitch, +0x84 / +0x88 inner / outer
  angle, +0x8c, +0x90 / +0x94 range limits, +0x98 / +0x9c / +0xa0 / +0xa4 their squares (-1 for a negative limit; +0xa0 / +0xa4 with the type's
  margin processor +0xa160), +0xb0 0.123, +0xb8 the stick confidence, +0xbd 0 movement / 1 projectile occlusion, +0xd8 / +0xd9 flag bytes (bit 1 caller
  flag, bit 4 directed, bit 6 the entry's BiasForHeight, bit 7 the instance type's horizontal-screen bias).
- The per-type pick driver 0x10da470 (not ported) keeps one 0xe0-byte pick record per type at +0xd898 + 0xe0 type and its 3-word result at
  +0xe3f8 + 0xc type; it is gated by `1 << type & u16 [+0xa194]`, reads the pick mode ints +0xd7f8 / +0xd82c (+4 type), the stick directions
  +0xa028 / +0xa040 / +0xa04c / +0xa058, the latch +0xa064 and calls 0x10e2c10 (stick), 0x10d8bf0 (the setup + 0x10e1020 switch, cases 1..7), 0x10e1bd0 /
  0x10e1f90 (aim modes, param 2 / 1) and 0x10e28a0 (latched stick), then keeps the better of the new and the previous record (hysteresis).
- The occlusion pass needs no engine state beyond actor positions, mover radii and a component flag; the 0xe5bc cone records and the +0x9ab0 amounts
  are the only things it writes.
- Dynamic arrays in the native config layout are `{u64 pointer-or-negative-offset; u32 count at +8}` (0x3098730); the processor reads InstanceTypeData
  (+0x4b8, 0x50), PerActionData (+0x4c8, 0x20), AngleRegions (+0xe0, 0x18) and AngleConfidenceRegions (+0xf0, 0x10) of the selection config this way.
- The stick turn 0x10d9780 is dormant in the shipped image: its class flag (byte 0xb222651) is 0.
- Stage 9 (0x10e4e90, P): shifts the 13 result slots (+0xe3f8, 0xc bytes each) one slot array up (+0xe494 = the previous frame's), zeroes them and the 0xb60 bytes of
  pick records (+0xd898), then (aim mode +0xa0f4 not 1 / 2) runs, in this order: 0x10da470 for type 0 (a = 0, b = 1), type 1 (a = !(f >> 1 & 1), b = f >> 1 & 1 with f = byte
  +0x1000c), 0x10dce10 (type 2 reuses type 1's pick), type 3 (a, b), 0x10dc6d0 (type 4), type 5 (a = b = 1), 0x10dc620 (type 6), types 7, 10, 11, 12, 8, 9 (a, b); the fifth argument
  (`mode`) is always 1, so the aim-mode setup 0x10e1bd0 is reached only from the aim-mode picks (callers: 0x10daec0, 0x10dba30, 0x10dc620 with aim mode 1). Aim mode 1 runs 0x10daec0 and
  2 runs 0x10dba30, each followed by 0x10dc6d0.
- The per-type pick driver 0x10da470 (P): modes +0xd7f8 / +0xd82c (+4 type; the debug globals 0x99e7974 / 0xb223088 / 0xb22308c override them for one type) pick how the stick and
  held directions (+0xa040, +0xa058) are searched (0x10d8bf0 kinds 1..7); the narrow stick picks (+0xa028 when +0xa068 bit 1, +0xa04c when bit 0, both through 0x10e2c10)
  run first; a second record is built by the aim-view setup 0x10e1f90 (mode 1) and the better result (a handle beats none; with a stick held the first record wins) is
  stored at +0xd898 + 0xe0 type / +0xe3f8 + 0xc type. The latched stick pick 0x10e28a0 runs when the mode at +0xd860 + 4 type is 1 and the second pick found nothing.
- 0x10dfbc0 (P) is the one score callback that writes the pick record: its ViewLine call overwrites the record's view line (+0x38 .. +0x64); 0x10e1f90 installs it.
- Score callbacks are stored in the records as their exe addresses (0x1410e0190 general, 0x1410e0c40 aim mode, 0x1410dfbc0 aim view); the port stores the same values
  (`rt::callback`), so records compare byte for byte with the original's.
- 0x10dc6d0 (P) reads the held thrown-object state at +0xe530 .. +0xe5a8 (handle +0xe568 / joint +0xe56c, held direction +0xe558, view direction +0xe54c, cone angle +0xe578 /
  +0xe57c, limits +0xe580 / +0xe584, weights +0xe58c / +0xe590, timers +0xe538 / +0xa000 as doubles, flag bytes +0xe564 / +0xe594 / +0xe595 / +0xe5a0). Engine calls: the actor of the
  held handle (0x28a8970), its bone position (0x36b0b70) and the stick direction off a base angle (0x14144e4f0).
- The bias records the score callbacks read (processor +0xcc00 + 0x18 q[0], three floats) are stage 8's output: it accumulates them per query j (q[0] = j, the query's own index) and
  clears 0xc00 bytes (0x80 records) at its start, so at most 0x80 queries carry biases.

## Round four corrections (10-12; evidence: oracles in docs/log/claude-rangedtarget.md "10-12 (fourth round)")

- Bit 3 of `+0x9fda` set means the pipeline RUNS this frame (stage 1 sets it unless the hero has two or more halo queries and all eight targeting buttons are held); clear means the 0x10e5a40
  reset path (clears flags, counts, results, calls 0xa96b90 on the previous target) and nothing else. Earlier text on this page says "disabled" for the set case: wrong.
- 0x10e5a40 order: 0x10d99a0, [reset path if bit 3 clear], 0x10e80e0 (unread), 0x10e72b0, 0x10e3bd0, 0x10e5140, 0x10e6730, 0x10e38c0, 0x10e7760, 0x10e43e0, 0x10e4e90, all with (processor, dt).
- (P) 0x10d8de0 / 0x10e72b0 candidate gathering, 0x10e7760 screen stage, 0x10e43e0 bias stage are ported (candidates.cpp, screen.cpp, biases.cpp) with their record layouts:
  candidate +0 TargetData handle, +4 .. +0x20 component handles, +0x24 actor handle, +0x2e flags; query +0x20 .. +0x30 screen x, y, depth, vertical extent, scaled extent; screen data
  +0x8ab0 + 0x20 i {world x, y, z, offscreen weight float +0xc, accumulated weight +0x10, stamp double +0x18}; per-type visible counters +0xffc0 + 4 t; bias records +0xcc00 + 0x18 j.

## Fifth round (2026-10-12): stages 1, 1b, 3, 4, 5 and the driver, read and ported

Corrections to the tables above, from the disassembly:
- 0x30d4650 (stage 4) is **not** a world line cast: it is pure arithmetic, the parameter (clamped to 0 .. 1) of the point of a segment closest to the line through a point
  along a direction, plus that point (ported: `rt::ClosestOnSegment`, oracle against the exe). Stage 4 has no collision query. 0x55a600 is "normalise and give the length"
  (`rt::NormalizeLength`); 0x348a6b0 reads two named floats of the config object `[[HeroPointerCache+0x70]+0x50]` (hashes 0x5404c1eb, 0x2303f17d) and gives their angle
  (Atan2) and magnitude (`Engine::NamedFloat`).
- HeroPointerCache fields the pipeline reads (names from docs/re/hooks-for-recorder.md): +0x48 / +0xb8 HeroTransitionManager (state machine at +0x50, its buttons
  `[[tm+0x658]+0x60]`, bit 2 of byte +0x7ff), +0x68 HeroButtonCache (hold times 0x1056340), +0x70 a config holder, +0x78 the halo-query holder (0x1069280 count), +0x80 the
  user-config source (0x107df10), +0xa8 HeroMacroState (vf 0x60(mask)), +0xd0 an object ticked by stage 5, +0xf0 HeroMoverManager (vf 0xd8 velocity), +0xf8 MoverStandard
  (+0x6dc, +0x6e0), +0x108 HeroCameraManager (vf 0x80 matrix, 0xb8 float, 0xf0 camera id), +0x128 the aim manager, +0x130 the collider (slots at +0x58 + 0x568 i),
  +0x148 an object whose byte +0x48 is 2 / 3, +0x1a8 an input object (0xf27050 probes, byte +0x9b).
- Stage 1 (0x10d99a0) sets bit 3 of +0x9fda (the pipeline runs) unless the hero's halo-query count is above one and all eight targeting buttons are held; only then it writes (nothing, when the bit is clear) +0x9eb0 (selection = user config + 0xd0, default image 0xb222660), +0x9eb8 (camera object), +0x9ec0 (the hero actor's
  transform, 0x40), +0x9f00 (the camera manager's matrix, 0x40), +0x9f40 (its quaternion), +0x9f50 (NegElevation of its forward), +0x9f54 (the forward in XZ, unit),
  +0x9f60, +0x9f64 (the hero's bounds), +0x9f70 / +0x9f7c (points 0.75 / 1.75 along the hero's up row), +0x9f88 / +0x9f94 (the mover's velocity and speed), +0x9f98 .. +0x9fb4,
  +0x9fc0 .. +0x9fd0 (aim manager data), +0x9fd8 .. +0x9fda (flag bits).
- Stage 1b (0x10e80e0) builds the per-type range limits +0xa0f8 .. +0xa190 and the timers +0xfff8 .. +0x10008 (bits of the word +0xa194); stage 3 the stick state and the
  directions +0xa000 .. +0xa068 (hold timer object +0x9fe0: byte state, previous, flags 2 / 4 / 8 select the clock, float stamp, handle at +8); stage 4 the view basis
  +0xa070 .. +0xa0f0; stage 5 the valid types +0x21b0 / candidate +0x2c, the query list +0xa1f0 .. and the rating tables +0x22b0.
- Stage 5 reads the collider's slot of each candidate raw (the host-owned image): +8 flags (0x40 / 0x80), +0x75, +0x95, +0xb5, +0xd5, +0x115, +0x135 bytes, +0x140 / +0x250
  64-bit masks (bit = the location's type index), +0x55c a float compared with the debug global 0x99e7900 (0.1). They are what the collider's resolver (not ported) fills.
- The processor's "invalid" score constants (+0x10010 too far, +0x10014 outside the cone, +0x10028 no joint) must be negative: stage 5 treats a returned value >= 0 as a
  usable location and would then use a stale stack point (the oracle keeps them negative).

## Sixth round (2026-10-12): the construction, the aim manager's pick and update, the collider's slot, the host

(P) = ported with an exe oracle; (D) = read from the disassembly, not oracled.

- (P) The processor's construction is two functions: the constructor 0x10d8490 (clears the candidate records' first 0x28 bytes, the timer at +0x9fe0 with its state 0xff, the score constants
  +0x10010 .. +0x1003c = -3 .. -14, the bias records' vtable) and the component's first virtual 0x10d7e90 (the activation: stores itself in `[cache+0x138]`, clears the result slots, pick
  records and the range tables, sets the allowed-type word +0xa194 = 0x1fff and the target mask +0xa198 = 0x762583, the pick modes per type, the timer's clock, the yank scoring's defaults at
  +0xe570). Pick modes (read by 0x10da470): A at +0xd7f8 + 4 type = 5 (6 for types 7 and 11), B at +0xd82c + 4 type = 7 (4 for types 1, 8, 12), the latched stick's +0xd860 + 4 type = 0. Port: `rt::InitProcessor`, `ResetCandidates` (= 0x10dcfc0).
- (P) `0x10ddba0` = the result handle of a type (+0xe3f8 + 0xc type); `0x10ddbd0(proc, out, type)` = the line fire's record: out[0..2] the held stick direction (+0xa008, zero unless the held amount is positive), out[3] the
  stick magnitude (+0x9ff4), out[4] / out[5] the held amount (+0x9fec) and angle (+0x9ff0), both zero when the hold timer is neutral and the type's bit is latched in +0xa064; `0x10ddde0` = the pick types that rated a
  candidate (cand +0x2c); `0x10ddb10` = the movement occlusion amount (+0x9ab0 + 8 index); `0x10dd760` = the actor handles of the first candidates whose collider slot has bytes +0xd5 and +0xf5 set.
- (P) The aim manager's `0x10481a0(aim, type, check)`: with the selected slot (+0xc9e4 >= 0, set by the update) and a type in {1, 2, 3} the slot's actor when the slot's type mask (+0xc9e8) has the type; otherwise the actor of
  the processor's result for the type (types 0 and 3 use the manager's own handle +0xb9c4 when +0xca78 and no +0xca74); with `check` and an aim mode (+0x68), none that another aim slot (+0xba88 + 0x34 i, flag byte +0x30 bit 1)
  holds (type 5: its EnviroInteractBase must list the slot's actor, 0xc378c0). In aim mode 0 and without slot flags (nothing fills the slots on the host) it is the processor's result: the web strike's `CollTarget(2)` then `(1)`.
  The aim manager's update `0x1049290`: the pipeline on `[[aim+0x48]+0x138]`, 0x10fc750 on `[cache+0x1a0]`, the slot update 0x104eaa0, the selection of the first of slots 10, 2, 3 that holds an actor (aim mode 0), the slow motion's
  countdowns (cooldown +0xc99c in state 0, start delay +0xc998 in state 1, duration +0xc9a0 in state 2 by the real frame dt over the time scale 0x149f97430) and the tail steps 0x104e400, 0x104d250, 0x104b8f0. Port: `rt::AimTarget`, `rt::AimUpdate`.
- (D) The collider's slot (S = collider + 0x58 + 0x568 k; the free list is the bitset at +0x2bac0 / +0x2bad0): +0 the frame stamp, +4 the request flags of this frame (stage 6 ORs), +8 the flags of the previous frame (the resolver
  0x10d26e0 moves +4 to +8 and clears +4, zeroes the result bytes, then fills those whose pending bit is set), +0xc the target's actor handle, +0x14 a copy of the target's transform (0x40), +0x54 a scale (1.0), then eight "DirectCheck" groups of
  0x20 bytes {job handle +0, p0 +4, p1 +0x10, pending +0x1c (bit 0), result +0x1d}: +0x58 (result +0x75: the direct line from the camera to the target's head joint, request bit 0x2000, issued by 0x10d3d60 with Coll_IssueRay),
  +0x78 (+0x95, bit 1), +0x98 (+0xb5, bit 2), +0xb8 (+0xd5, bit 4), +0xd8 (+0xf5, bit 8), +0xf8 (+0x115, bit 0x10): sweeps from the hero's frame to the target (0x10d4340 IssueDirectPath through Coll_IssueSweep 0x2c00900, issued
  by 0x10d2f80), their start 0.6 / 1.2 / 1.7 / 2.2 m (the constants 0x14530c28c, 0x1452f995c, 0x1453059b4, 0x1453b88ec) along the swing collider's matrix (cache+0x140, +0x2dcc) plus an elevation-dependent 0 .. 0.5 m; the result is true when
  the job found no hit or the first hit is the target (0x10d6a70 also accepts a hit behind the target's plane); +0x118 (+0x135, bit 0x20: 0x10d2f80's "IssueDirectLine"); two target-location groups (+0x138 with the mask +0x140, bit 0x40; +0x248 with
  +0x250, bit 0x80: 0x10d46a0 sweeps per joint, resolved by 0x10d6bd0); +0x520 (resolved by 0x10d7000), +0x558 (bit 0x8000, 0x10d3d60 asks the camera's skin visibility 0x2c86430; the resolver writes the visible fraction +0x55c).
  The hero's cached frame the issue code reads (+0x2b458 the hero's matrix, +0x2b498 the swing collider's, +0x2b4d8 the camera's, +0x2b54c the frame counter, flags +0x2b548) is filled by 0x10d7950.
  What stage 5 needs of it for the web strike's types (1 and 2): +0x95, +0xb5, +0xd5, +0x75 and the float +0x55c (the rest of the bytes and masks only clear the bits of other types). The minimum set to port: 0x10d7950, 0x10d2f80 (flags 1, 2, 4, 8),
  0x10d4340, 0x10d3d60 (bits 0x2000, 0x8000), 0x10d26e0 (the blocks of +0x75, +0x95 .. +0xf5, +0x55c), 0x10d6a70; not needed: 0x10d46a0, 0x10d5470, 0x10d51c0, 0x10d5ea0, 0x10d6bd0, 0x10d7000. None of them is ported.
- (D) Engine answers that the port's names hide: `ActorFlagged` (0x28a6d00) = the actor's id is in a camera view's visibility set (the table at 0x14c0b50e0: the actors the view draws); a candidate whose flag word (+0x2e) has bit 3 (new) and no
  bit 0x20 (not drawn) or 0x40 (carried) gets no pick types, so a ped must be on screen to become pickable. `ActorActive` (0x3362cb0 -> 0x28a53b0) = the actor's flag word (+0x10) has a disabled / paused bit (0x600000): a free hero has none;
  stage 1 copies it to +0x9fd9 bit 0 and stage 1b clears the traversal strike (type 2) from the allowed types when it is set.
- Host facts (rangedtarget.cpp): the camera object is `(row-vector) [x y z 1] * M = [px py pz w]` at +0x100 with the inverse at +0x200 and the aspect (16 / 9) at +0x41c; MSM2's FOV is horizontal at 16:9 (y scale = 16 / 9 x scale).
  With the web strike pick's numbers from the install (inner 35, outer 70 degrees, range 30 m) the score is a distance from the aim point (a point on the camera line 0.35 m behind the hero's point) plus an angle term; with the stick held
  a pick keeps to the stick's cone (a ped outside it is rejected, constant 0x1002c).

## Seventh round (2026-10-12): the web strike's two picks, the ability lock, the collider's direct paths

- Type 1 (kWebStrike) against type 2 (kTraversalStrike), as the line fire's transition 0x110c8a0 asks them (2 first): type 2 is type 1's pick when +0xa194 bit 2 is set (stage 1b: not while the hero's
  HeroAbilityLock has kTraversalStrike 0x30 locked, +0x9fd9 bit 6, or the hero actor is paused, bit 0), the candidate kept its type-2 bit (+0x2c bit 2: stage 5 clears it without the camera's direct
  line +0x75 and with the visible fraction +0x55c under the gate) and the candidate's WAMTarget state words (+0x108 | +0x10c) do not have bit 21 (kAwareOfHero) without bit 23 (0x10dce10). An enemy
  that has noticed the hero is a type-1 target (takes dev/whip-*, dev/yank-*: the line fire's Local enters with flags0 0x10), an unaware one a type-2 target (dev/gadgets-2).
- Stage 1's object `[[TM +0x658] +0x60]` with vf 0x70 is the HeroAbilityLock and its vf14 0x33cf2b0; the eight ids (table 0x542e088) are abilities of enum 0x41032d7a: 0x13 kShoot, 0x26 kAimMode,
  0x2f kWebStrike, 0x30 kTraversalStrike, 0x31 kWebYankBot, 0x33 kWebYankEnviro, 0x34 kWebThrowObject, 0x42 kSlottedAbilities (`Engine::AbilityLockOf / AbilityLocked`).
- A direct check (0x20 bytes; a slot has them at +0x58 .. +0x118): +0 the job's handle, +4 / +0x10 the sweep's two points, +0x1c bit 0 pending, +0x1d the result. 0x10d4340 issues one, 0x10d6a70 tests
  a resolved one, 0x10d2f80 issues a slot's (port/rangedtarget/collider.cpp; the arithmetic and the cached frame's fields are in docs/log/claude-rangedtarget.md "seventh round").
- The line fire's WebLineEventManager (0x1288350): init 0x1032080 (all zero: not synced), then 0x1032f00(manager, location) makes the location's entity `entities[0]` (count 1) and copies the location
  as the template; a StartWebLineEvent's ParticipantType kGuest1 is that entity (0x10320a0). TM +0x4e8 0x11225d0: the picker's query (2, 3, target, 0x20) unless the global 0x99ea230 holds one for the
  target (0x14748d0), then TM +0x198.

## Eighth round (2026-10-13): the collider's frame

- Order (0x10d1e90 -> 0x10d26e0 the resolver's batch; 0x10d1ce0 the collider's batch: `+0x2bbe8 ^= 1`, 0x10d7950, 0x10d2f80; the job 0x10d76e0 -> 0x10d3d60): resolve last frame's jobs
  and stamp +0x2b54c with the frame counter 0xc10e6f4; the pipeline requests; the two issue passes.
- The collider's cached frame: +0x2b458 the hero's transform, +0x2b498 the swing collider's (0xf2ad20 on `[cache +0x140]`, +0x2dcc) with the mover's offset, +0x2b4d8 the camera's matrix
  (position +0x2b508), +0x2b518 the hero's forward or mover +0x60c, +0x2b524 the lean direction, +0x2b530 a perch point, +0x2b544 the default radius (HeroMoverConfig
  DefaultBodySize.BodyRadius x 0.75 = 0.3), +0x2b548 flags, +0x2b54c the frame counter, +0x2b550 .. +0x2b580 the target-agnostic checks, +0x2bac0 the slot allocator (bitmap pointer
  +0x2bad0, last index +0x2bae0), +0x2bbe8 a toggle (bit 0) and the lean's keep bit (bit 1).
- A slot (0x568 bytes): +0 stamp, +4 the requests of this frame, +8 the resolved ones, +0xc the target's handle, +0x10 its TargetData's handle, +0x14 its transform, +0x54 a scale, checks
  at +0x58 (camera line, result +0x75), +0x78 / +0x98 / +0xb8 / +0xd8 (the paths, +0x95 .. +0xf5), +0xf8 (the low path, +0x115), +0x118 (the direct line, +0x135), joint groups at +0x138 and
  +0x248 (+0 pending, +1 count, +8 mask, +0x10 + 8 i {joint, job}), +0x358 a third group (0x10d7000), +0x520 .. +0x558 the pending bytes of the other checks with their results
  (+0x525, +0x533 / +0x534, +0x53b / +0x53c, +0x547, +0x555), +0x55c the visible fraction, +0x560 the attached actor's handle, +0x564 turret bits.
- The first pass's CollRequests in construction order: preset 3 (the paths), 1 (the low path, 0x10d5470, 0x10d5ea0), 13, 10 (the direct line), 1 and 13 again (with the entity of the
  component at +0x2b540 when there is one); the second pass's: preset 1 (the joint groups, the ignore test) and 10 (the camera's line).
