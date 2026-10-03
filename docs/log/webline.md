# webline

## 2026-10-03 Codex resume: end cone

Preserved clean branch and reconciled RopeConfig 685ce79b (merged as 5f064791). Resumed row 57's
0xab39a0 from the saved disassembly. New `port/webline/cone.cpp` and `msm2/webline_cone.h` port states
2..6, frame/length 0xab3520, query filter 0xab30f0, hit picker 0xaaddb0 and leg scale 0x99edb0.
`RopeConfig` names its existing cone fields; `Rope::leg_local` names +0x954 (layouts unchanged).

Development oracle (focused new source linked against the published head libraries):
`tests/webline/cone_oracle.cpp`, 200,000 cases, frame 800,000 / state 800,000 / scale 200,000 / hit 800,000
checks, 0 mismatches. It executes MSM2's actual state/frame/filter/picker/scale code with collision,
model operations and message publication stubbed. Compares complete rope/model/joint memory and ordered
query/joint/message calls. Includes empty model, short polylines, coincident endpoints, empty entity
slots, moving entity/joint frames, out-of-range leg joints, zero/denormal/infinite/NaN basis components.
Found and corrected the random multiplier (0x33800001, not 0x33800000) and degenerate scale rows' X
fallback. Published build 7f607f00: webline_oracle, webline_cone_oracle, webropes_host 3/3 PASS (23.8 s),
`data/scratch/webline/shared-cone.log`. No recording replay or render claimed.

Joint placement 0x2b1aaa0 now ported as EndConeJointFrame. It computes
`inverse(oldJoint) * requestedWorld * inverse(modelWorld)`, then right-multiplies the selected joint
and every contiguous descendant by that delta. The updated cone oracle executes the original setter
(only descriptor lookup/mutable-array access stubbed), including in full cone states, and independently
tests singular/nonuniform model/joint transforms and descendant ranges. Development 200,000 cases,
614,975 original joint placements, 3,400,000 checks, 0 mismatches:
`data/scratch/webline/cone-joint.log`. Shared rerun follows merge.

Recording gap: current wl_splat dumps only rope pre/post, so collision results and model state cannot
be replayed. @msm2-harness owns the hooks. Proposed focused additions (not yet requested for a take):
wl_splat pre mgr rcx 0x630 / cfg [rdx+0x18] 0x1c8 / RNG img+0xc149df8 0x10; model getter 0x2cf61a0
from ab39a0-ab5067, pre handle rcx 4 / post object rax 0xe0 and joints [rax+0xd8] using skeleton count;
model joint 0x2b15dc0 from ab3520-ab5067, pre regs / post out @rdx 0x40; ready 0x2beead0 and result
0x2beea10 from ab39a0-ab5067, pre handle rcx 4 / post regs; getters 0x2bf1a40/1960/1ac0 (vec3),
0x2bf1720 (slot), 0x2bf18c0/1840 (joint/shape), with regs and outputs; entity matrix 0x60df50's existing
caller filter needs ab39a0-ab5067. The final minimal spec follows after the host adapter's input audit.

Handoff to renderer: ConeCalls provides model frame, hash-addressed joints and joint-frame writes.
webline-render's Model::joints reader landed (60662121); anim-blend's native pose VM now initializes
the bind pose with Rig/Commands::Empty(0)/Run, without synthesized matrices. Host collision/joint adapter is next. The
cone model and its shader/draw stay webline-render's. No game or render ran in this resume.

The web-line system [cache+0x2e8] (HeroRopeManager, vtable 0x5395950): the ropes the hero shoots, their
polyline, waves, sway, hand curve and strands. RE notes: `docs/re/webline.md`; spec `harness/hook/specs/testset/webline.spec`.

## Done

- bf4cb61a `port/webline/rope.cpp`: UpdateRope 0xaafef0 (release / retract, aim point, frame, travel, polyline
  with waves, ripple and released sag, fixed polylines, timers), FarEnd 0xaad4c0, CaptureFrame 0xab52f0,
  KillRope 0xaac940, Sway 0xaaf1f0, Window 0xaad260, Tune 0xaabbf0, StepToward 0x3114020.
  `port/webline/hero.cpp`: Hero vf+0x88 HandCurve 0x10e9af0, vf+0x90 Strands 0x10ea3f0, noise 0x10eb920.
- 45bbc2b9 `tests/webline/webline_oracle`: the exe's 0xaafef0 on a fake manager (Hero vtable copy, engine slots
  stubbed) against the port on the same memory, plus unit checks of strands, hand curve and sway.
  200,000 cases, 0 failed.

- 192d64cd `port/webline/manager.cpp`: Create 0xaabd20 (with Hero vf+0x70), Acquire 0xaac7a0, SetFarEntity /
  Point / Joint 0xab5290 / 0xab2800 / 0xab51d0 / 0xab5230, SetSlot 0xab5170, Release / ReleaseHandle 0xaae910 /
  0xab25e0, UpdateManager 0x10e9550 / 0xaaad00; later ReleaseDelayed 0x10ebec0. The oracle runs each on a
  16-rope pool: 200,000 cases, 0 failed.
- ea556a29 GTA host: `msm2host/webropes.{h,cpp}` (WebRopes: the manager, 16 ropes, 16 records, the host's
  RopeCalls), `Output::webs`, host.cpp feeds the hand locators, runs the update under GameMxcsr and draws with
  webline-render's drawWeb. `gta/plugin/tools/webline_tuning.py` writes `data/gta/tuning/webline.tswl`.
  `tests/host/webropes_host` PASS.

## Oracle setup that matters

- 0xa019980 is the 4x4 identity only after the startup initialiser 0x294fa0 runs; FarEnd reads it for a slot
  without an entity. Without it the far end's y/z came out as the bare position (the mismatch that looked like
  a rounding difference in the polyline).
- 0xaafef0's powf (0x506fc8f) reaches ucrtbase's error path on negative travel or shape: needs the msvcrt debug
  channel off, kernel32 stubs (IsBadStringPtrA, GetLastError, SetLastError, TlsGetValue) and a TEB in GS.
- The exe writes strand[k][count - first] unchecked: a swing line (kind 2) with points < first (up to 12 with
  the 8 hand points) writes outside the record. Cases keep kind-2 configs at 13+ points.
- The game runs with FTZ|DAZ (`ts::set_game_mxcsr()`).

## Host facts (dev/webline-2, dev/webline-3)

- Up is (0, 1, 0) and up_turn identity on all 469 manager updates; manager flags 0xfe (bit 1: refresh the slots
  every frame); owner kind byte 0; no rope has strands (suit flag clear, 0xb223090 clear); f180 = 1 (swing lines
  start with the 8-point tail); splat_state runs 2..6 in MSM2 (the splat model is loaded), 0 on the host.
- The five rope configs (+0x280 / +0x448 / +0x610 / +0x7d8 / +0x9a0) share one sway type object (0xc5c00b23) and
  point to consecutive 16-byte entries of one array: (1, 1), (1, 1), (1.25, 3), (1, 1), (1, 3). Type 0xc5c00b23
  reads only those two floats; the recorded configs equal the .tst's bytes, pointers included.
- The sway's "velocity" 0x3534250 is the component's frame displacement (+0x48 + +0x64); 0x3534280 divides by dt.
  The host passes carry_ + disp_.
- Locators in GTA's hand frame (anim/retarget.py rest alignment, x0.9507): webStart / webAttach (-0.009, 0.007,
  +-0.030), gunAttach L (0.103, 0, 0.027), R (0.146, -0.002, -0.027). Not yet checked on a render.

## Handoff

- The swing line runs on WebRopes like MSM2's: Ported::SwingEngine sends the swing anim engine's web calls
  (0x132ee00) to it, and the swing processor OnExit's web calls (0xab5170, 0x10ebd00, 0xab2710, 0x10ebbc0,
  0xab25e0; were misnamed Audio*) go there too. GraphSwingAnim's web methods throw.
- The zip's lines run on WebRopes: vf27 0x1392010 (port/zip/webzip_lines.cpp ZipLines, webline_oracle "zip
  lines" 200k/0, both mutants caught), OnEnter's StartWebLineEvent part (anim_time = event time, at least 0;
  HandType; RopeConfig unless the target's point component 0xb261850 +0x48 gave one; a StopWebLineEvent alone
  clears +0x1bb) and OnExit's release (0xab25e0 both, or Hero 0x10ebbc0 0.25 s when the next clip, the jump's
  td +0x2c, has a StopWebLineEvent after 0). HostZip::lines / exitLines, Ported::ZipWebs.
- StartWebLineEvent RopeConfigs (WebLineRopeOf): PerchToPerch on the point launch clips, wallruncrest on
  WallRun_Up_Vault_Fwd and WebZip_Auto_Ledge_Swing_Launch (the sling zip), zip_fastfade on
  Wall_Crack_Trans_Up_Start_To_Mid (three events). In testset.new only wallruncrest is acquired (the jump's vf35,
  RopeAsset 0x3093c20 with 0x8509c9d4f574904d; 0x1a62aa40 in every session); PerchToPerch and zip_fastfade never.
  So webline_tuning.py builds all three from their .config: the exe's HeroRopeConfig reflection (76 value fields,
  data/re/reflect.tsv) maps the .config fields to offsets; fields it does not know (KnotRadius, TautTime, ...) are
  stale and ignored. hero_swingconfig.config's five rope configs equal the .tst in all 233 fields they set; the
  defaults (a field's value where the .config leaves it unset) agree across them, and they predict 54 of
  wallruncrest's unset fields (the other 18 only wallruncrest leaves unset, so it supplies them). The default
  RopePhysics is sway type 0xc5c00b23 (1, 1) everywhere. Miles' sessions have another sway switch or default
  block, so the file takes Peter's. data/gta/tuning/webline.tswl2 (TSWL0002), WebRopes::asset returns the
  stored config; Fall OnEnter's StartWebLineCfg is WebLineRopeOf of the event.
- Not filled on the host: the zip's entity handles +0x10c/+0x110/+0x114 (AttachPoints 0x13928e0 via 0x34d2e50),
  so zip far ends are world points.
- The slingshot's lines run on WebRopes: 0x1310fa0 (port/abilities/slingshot.cpp SlingshotLinesFire behind the
  env's WebLinesFire, webline_oracle "sling lines"), with the state's time in phase (dt summed after entry);
  HasLineSystem true, LineRelease 0xab25e0(h, 0, 0). The env's WebLines(bool) 0x13111f0 is the anchored
  entities' pull 0x1311150 (+0x160 Pull_Time), not lines. msm2::webline::StateLineCalls serves zip and slingshot.
  Oracle 20000 cases 0 failed (2521 sling shots, 1574 joint far ends); mutants (right user 0x100 -> 0x10, right
  far end tested on leftBone) each fail 4 of 3000.
- WebRopes::lines, Output::hands and WebLine deleted once the point launch called WebRopes itself (96f89ffd);
  webropes_host's zip line now uses acquire / farPoint / release.
- Jump web lines (port/state/fall_proc.cpp JumpVf35 on webline::StateLineCalls, RE swing-state-machine.md):
  kind 1 slot 1 at the clip's StartWebLineEvent, far end from the class's vf36 (JumpFarEnd): 0x12ddf90 hero pos
  + 20 up + 5 forward, or OverLedge/TopCrest 0x12f3170 on the ledge entity's platform (OverLedgeLineEnter from
  processor vf11 0x12f2f90, port/state/air_crest.cpp), then 0x10ebbc0(0, line, 0.5). Delayed release at +0x448
  and in HeroStateJump_OnExit. webline_oracle "jump lines" runs the exe's vf35, both vf36 and 0x12f2f90 (ledge
  entity and its platform stubbed). Host: AirDriver::jumpLines each jump frame (not MeleeAir, whose vf35 is
  empty), AirFrame::lines = Ported's StateLines; leaveFall's jump branch releases the delayed pair.
- Ledge crest lines (port/zip/ledge_crest.cpp, RE docs/re/webzip.md 1.3): the zip's delayed pair becomes the
  crest's lines (0x10ebfb0), StartWebLineEvent shoots a kind-3 line at the ledge point, StopWebLineEvent releases
  both, OnExit 0x1216580 drops them together after 0.5 s into the Jump. LedgeCrestProc +0x170..+0x179 were named
  ik/ev178/ev179; they are the line handles and event hand types. webline_oracle "ledge crest lines" (exe batch
  0x1216670, joint matrix and ledge reference stubbed) and "ledge crest exit" (exe OnExit, IsA stubbed): 20,000
  cases, 0 failed (3047 shots, 2054 delayed pairs taken, 1993 stops, 2081 drops); mutants (slot swapped, exit
  handle order, take-delayed timer) each fail. Host: HostLedgeCrest::lines after the motion, lineEvent from
  deliverEvents, exit(true, ...) into the jump. crest_host PASS, zip_host as head (start 126 / zip 1231).
- Not hosted: slots 2..5 (0x10eb680), the splat machine 0xab39a0 (far end freeze at the impact point from
  state 3), effects, kind 7 0xaaea70.
- Render main efbe84ea (session webline-lines-20261002-213556, checks pass): the swing line ends at the hand
  locator (frames/hand_crop.png, 2x crop mid-flip).
