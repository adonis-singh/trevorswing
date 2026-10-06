# claude-swingkick log

Owner: claude-swingkick (Claude), worktree data/worktrees/claude-swingkick, scratch data/scratch/claude-swingkick.
Workstream: the swing kick's web line as MSM2 runs it (claude-airmelee "Swing kick web": the hunter, the kick web
point, WebLineEventManager and the WebShooterLine entity), drawn by the host's web drawer.

## 10-06 01:30 Reference take dev/swingkick-web

- Pad harness/testset/swing_kick.json (Peter, peter_tower), specs: data/scratch/claude-swingkick/take/skweb.spec
  (hunter batches 0xf3d2d0 / 0xf3d350, rays 0x2c006d0 and results 0x2beea10 / 0x2bf1a40 from 0xf3de10 / 0xf3ed70,
  AimPoint 0xf3d860, TweakSync batch 0x12579a0 and web point 0x125af80, SetPoint 0x10330e0, line batch 0x1033490,
  Update 0x1034e00, Die 0x1033870), claude-airmelee's webkick.spec, testset webline / state / abilities_swing_kick.
  2948 frames (expect_states stops at the second TweakSync), kicks 3839-3856 (early exit) and 4543-4640.
- MSM2 frame order (kick 2): frame start: clip events of the last advance (StartWebLine 0x1032d90 at 4550 -> spawn ->
  Attach -> acquire kind 2 slot 1 -> Update(0) -> SetFarPoint); the WAM picker 0xfcb280's AimPoint; the state
  machine (TweakSync vf27 at 4543 aims the hunter at +0x524); hero_update: hunter batch A (results), TweakSync batch
  (vf30 step, then 0x125af80), hunter batch B (24 rays), line batch (Update(dt) -> SetFarPoint), rope manager update.
- 4543: no result (f50 0) -> +0x530 = +0x524 + (0, 50, 0), AimPoint(+0x524, -1, -1); 4544: batch A finds
  (255.84, 68.56, -19.20) from the rays issued at 4543 -> +0x530, +0x570 = 2, hunter reset; the line (4550) takes it.
- The WAM picker 0xfcb280 (0xfcbf56) aims the hunter at Driver_ActorPosition (the hero) with (1.0, -1) every frame of
  a window that starts with the MeleeAir windup's entry (4531, 3829, and in windups without a kick) and lasts 53-75
  frames (graph query 0x1056430(…, 0x2221b6d3) / target +0x4c == 2, WAM not ported). Batch A's choice reads the
  current aim point +0x94, so the kick's second frame chooses among the hits relative to the hero position the WAM
  set that frame.
- The clip event (aggro_melee_swingkick_far_spiderman, 0.1 s): HandType kRightHand, OverrideLocation {Type
  WebLineLocationOffset, Obj {Offset (0,0,0)}}, OverrideRopeType kSwing; StopWebLineEvent at 1.2 s without payload.
- Who stops the kick's line at the TweakSync exit (dev/swingkick-web2, skstop.spec: 0x1034720 with 0x600 bytes of
  stack): TweakSync vf13 -> HeroStateMeleeBase vf13 0x12474f0 (return 0x124760f) -> melee component 0x10b85xx ->
  component framework 0x29ba68b -> WebLineEventManager vf3 0x1031fd0 (stops both sides' rings, +0xb8 / +0xbc = 0).
  The same reset runs at every melee state exit (the MeleeAir windup's exit into the kick: 3901 before the kick's
  state_enter). The clip's StopWebLineEvent stops it through 0x1032e70 -> 0x1032f50 when the kick runs to 1.2 s.

## 10-06 02:10 Ported (exe oracles, replays)

- MeleeSwingPointHunter's swing-kick half (msm2/melee_swing_hunter.h, port/abilities/swing_kick_hunter.cpp; AimPoint
  0xf3d860, AimTarget 0xf3d8f0, Reset 0xf3d7a0, HasResult 0xf3d9b0, Result 0xf3d960, rays 0xf3de10, results 0xf3ed70,
  batch bodies 0xf3d2d0 / 0xf3d350) and TweakSync's web point 0x125af80 (swingkick::WebPoint, modes 0 and 1):
  `swingkick_hunter_oracle` 10M cases (about 1M per function), 0 mismatches, mutants fail;
  `swingkick_hunter_replay` dev/swingkick-web 1,105,023 checks, 0 mismatches. The 24 rays go from the hero (+1.5 m)
  to the aim point (+1.5 m) + 100 m x RotY(RotX((0,1,0), j cone 2/3 - cone), i 0.628319). IronWhiplash's half
  (0xf3d9e0 / 0xf3e1e0, aim bits 1/2) throws.
- WebLineEventManager, WebShooterLine and WebLineLocation (msm2/web_line_events.h, port/webline/events.cpp; 27
  functions: Start/Stop handlers 0x1032d90 / 0x1032e70, Spawn 0x1032350 with all four OverrideLocation types, Reset vf3
  0x1031fd0, SetPoint 0x10330e0, Attach 0x1034080, Update 0x1034e00, batch 0x1033490, Stop 0x1034720, ReleaseRope
  0x1033eb0 (= 0xab25e0 now 0 keep 1), Die 0x1033870, OnDestroy vf3 0x1033340, the location functions):
  `webline_events_oracle` 27 x 100k cases, 0 mismatches; `webline_events_replay` dev/swingkick-web 1,199 checks, 0
  mismatches. Not ported (throw): the line ray 0x1033910 (+0xe8 bit 0, no setter calls it), the tentacle impact
  0x1033c60 (+0xe8 bit 2, HeroStateWebYankGeneric only), the manager init 0x1031e60.

## Hosted (gta/plugin/src/msm2host/kickweb.{h,cpp}, HostKickWeb)

- HostKickWeb owns the hero's hunter and WebLineEventManager and the WebShooterLines; KickWebWorld answers its rays
  (Ported: World ray with preset 10, the targeting mask 0x10: GTA's map collision and vehicles; GTA peds are not in
  World) and rope calls (WebRopes: acquire, 0xab2790 lookup, far point / entity / joint, release). The lines' ropes are
  kind 2 on the hero's WebRopes, so webdraw draws them inside its 40k triangle budget like every other rope.
- HostSwingKick calls it through KickWebCalls: vf27's AimPoint(start, -1, -1), HuntReset, the web point's HuntResult
  and SetPoint (HostSwingKick::webPoint = 0x125af80 after each step), MeleeEnter (the manager starts fresh at each
  kick: rings, spawn count, point mask cleared before the first SetPoint, dev/swingkick-web2 3901 / 4192) and
  MeleeExit (the vf13 chain's manager reset).
- Ported's frame (MSM2 order, dev/swingkick-web): the kick clip's StartWebLineEvent / StopWebLineEvent at the frame
  start (deliverEvents, while the kick runs); the WAM aim; the state machine; then batch A, the kick's web point,
  batch B and the line batch, all on the moved matrix (the hero matrix MSM2's batches read is the one the next frame
  starts from: the WAM aim at N+1 equals batch B's hero at N). The hunter leaves its batches after the frame's batch B
  when batch A clears its flags (2nd take 3926: batch B still zeroes the ray count). Rays not read before the next
  issue are dropped.
- STAND-IN (kickweb.h wamAim): the WAM picker's per-frame AimPoint(actor, 1, -1) runs while the MeleeAir windup or
  the kick runs. MSM2's window is its combat graph's (starts at the windup entry, 53-75 frames); only the kick's
  first frames read it (the result fixes the point, +0x570 = 2).
- The event: built from the clip's payload fields (HandType kRightHand -> 1, Type WebLineLocationOffset 0xe0f919f8,
  Offset 0 (other values throw), OverrideRopeType kSwing -> 2); loc +0x28 index 1 as recorded (synced manager:
  SyncedEntity answers 0 for any index, so the location has no entity and the far end is the slot point).
- `swingkick_kickweb_replay` (tests/swingkick/kickweb_replay.cpp): HostKickWeb driven by dev/swingkick-web2's recorded
  hunter / manager / event calls in recorded order, rays answered with the recorded results: 22,946 checks, 0
  mismatches (hunter after every batch, ray from / to, the web point results, the manager at each StartWebLine, every
  acquire (kind 2, slot 1, cfg 0, user 5, f984 0), all 321 far points, the 6 releases, 319 line updates' location,
  kind, rope, state, timer, hand, side, flags). Excluded: the host's own ray / component handles, line pad +0xc5.
- kick_host (tests/host, half spaces): every scenario now has the line from kick+3 frames (30 Hz: 0.1 s, delivered
  the next frame); kick_air with a ceiling at 80 m: far end on the ceiling (y 80.00); kick_ground with nothing above:
  the start + (0, 50, 0) (y 51.81).

## 10-06 02:15 GTA (gta5b) and the side-by-side

- Merged 48f867b35 (17 commits: the ports, oracles, replays, HostKickWeb, the sbs config, docs).
- Side-by-side config gta/harness/sbs/peter_swing_kick.json (testset/swing_kick, start_perch on a 153.85 m roof at
  325.75,-11.12, window 0-715; spot and baseline by a helper, its notes summarized here): MSM2's first X hold is an air
  punch (MeleeAir 63-105, no kick, the WAM pick); its kicks are at 509 (into a wall grasp) and 622-668. The host's
  windup STAND-IN (air.cpp checkWindup) kicks at 71 whenever X is held, so sbs_diff fails from row 57 (class) on every
  spot; the render is diagnostic only. The reference has 11 missing frames.
- skweb1-20261006-021042 (the port): swing_kick 71-142 with the web line (sbs_peter_swing_kick_webs.csv: rope 0, kind 2,
  slot 1, 112 rows from 5039 = kick+5 at GTA's frame rate); its far end goes to z 200.98 (GTA), 45 m above the hero:
  no GTA surface within the hunter's rays over that roof, so 0x125af80's start + 50 m. Render
  sbs_peter_swing_kick_diagnostic.mp4 (diagnostic: sbs_diff, landing_falls and a camera step at 513 fail as in the
  baseline). Contact sheet data/scratch/claude-swingkick/out/sheet_skweb1b.jpg, looked at: during the kick a thin white
  line runs from Trevor's raised hands straight up; Peter's kicks at 509-520 / 622-668 show his line to a building.
  After the landing the host flips melee_air <-> jump_land_idle every frame at 359-374 and 617-630 (the windup /
  landing STAND-INs, not the line); answer_diff 21,065 numerical differences (whole session, reported).
- anim/graph_trace.py: the render threw on a row whose first blend priority had weight 0 (5330); the grid now follows
  the heaviest clip's class.

## 10-06 03:40 GTA free-play kicks next to towers (kickdemo7-20261006-033702, gta5)

- data/scratch/claude-swingkick/kickdemo.py with kick_ground.pad (60 fps rows: A + stick forward 12 frames, then X
  held 68 frames, in the air). The spots are flat ground 14 m from a tower facade, facing away from it
  (data/scratch/claude-swingkick/canyon.py on the 1 m heightmap). Per-line log, far end (GTA):
  - Maze Bank (-38.5,-819.5): (-53.37,-827.18,116.10), on the tower 72 m up;
  - (95.5,-641.5): (106.33,-650.04,124.40), 80 m up;
  - (-158.5,-1039.5): (-154.14,-1047.98,44.63), 17 m up.
  Each line shoots for about 40 frames, then sticks. Contact sheet out/sheet_towers.jpg, looked at: a white knotted line
  goes from Trevor's raised right hand up out of frame; Maze Bank: the kick ends against a plaza pillar
  (dodge_to_wall). Legion Square, Peter's roof spot and open air: no surface within the rays' 30 deg cone, so the line
  goes to start + 50 m (kickdemo5).
- Offline (tse_game, temporary prints, not kept) at the Maze Bank spot: the kick's own rays (aimed at +0x524) hit the
  tower from its first frame. The batch A after it rejects them: the WAM aim point is the frame-start position, so the
  side test keeps only hits behind the frame's motion, and during the warp's approach the kick moves toward the tower.
  The tower hit is taken 12 frames into the kick, and the far end moves there. This is the port's selection (bit
  exact in the replays) under the host's WAM-aim STAND-IN.
- Without play mode, a kick that ends within 0.07 s of the ground throws in HostKickCheck (kCombatLocation not
  recorded; claude-zipkick's named throw): kickdemo6 Maze Bank fatal at 3323. In play mode the plugin hands back
  (kickdemo7).
- Videos (Mac ~/Desktop/trevorswing-videos/swingkick/): sbs_peter_swing_kick_webline_diagnostic.mp4 (+ .txt),
  kick_towers_diagnostic.mp4 (+ .txt), and the baseline before the port, baseline_swingkick_main-d594b220a_*.mp4.

## Left

- Enemy targets: the kick into a GTA ped (TweakSync mode 0: the WAM attack pick with a target, AimTarget 0xf3d8f0 on
  the ped, the root joint 0x36a0c00, the target-object and target-space paths that throw in HostSwingKick). GTA peds
  are not in the host World, so the hunter's rays cannot hit them.
- The WAM aim window (STAND-IN), the windup pick (air.cpp checkWindup: MSM2 punched at row 63 where the host kicks)
  and so a READY side-by-side: sbs_diff fails from row 57 before any kick.
- IronWhiplash's half of the hunter, the line ray 0x1033910 and the tentacle impact 0x1033c60 (not reached by the
  kick).
- After a hand-back the host stops updating WebRopes, so a dying line freezes until the next traversal (MSM2 keeps
  it 2 s). Other states' StartWebLineEvents are not routed to the manager.
