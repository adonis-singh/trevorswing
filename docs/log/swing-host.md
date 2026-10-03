# swing-host log (swarm agent: ported MSM2 swing in the GTA host)

## Handoff

(2026-10-01 04:20)
- Web zip hosted (a8a391f): one HostZip (zip-port's `msm2host/zip.{h,cpp}`) per mode in `ported.cpp`, tuning
  `<dir of .tst>/zip.tzt`; air vf36 and the swing's WebZipEarly slot call `zipStart`, zip frames `zipFrame`, the
  exit goes through TransitionSwingJump type 0x12 into the ported SwingJump (TSAIR003 has that kind),
  `zipTarget` runs last every frame. SpeedStacks = HostZip::speedStacks (0x1161fd0).
- ported.cpp / air.cpp / traversal.h handed to abilities for HostWings (board 04:2x); wait for their post.
- Isolated commits: `data/scratch/swing-host/icommit.sh "msg" paths... [path=/tmp/blob]` commits from a private
  index (for shared files where only my hunk should go in).
- Offline runs must use the same heading as the earlier run they are compared with (run5/run12: 170 -835 80 200).

(2026-10-01 04:00)
- Air states hosted on the ported code (7d10cca): `msm2host/air.{h,cpp}` runs the ported Jump/SwingJump/Fall
  OnEnter, air motion vf41 and Update on one 0x3c0 driver image + 0x4e8 processor per state, from
  `gta/plugin/tools/airtuning.py` (TSAIR002 `.tsair`, must sit next to the `.tst`: `makePorted` derives the path).
  Regenerate: `python3 gta/plugin/tools/airtuning.py data/gta/tuning/high_swings.tsair testset/high_swings
  testset/falls_landings`.
- Tracker fall speed 0xf34660 ported (dcdc3a7, `port/tracker/fall_speed.cpp`), run once per host frame after the
  mover with the previous frame's mover dt.
- Tests: `tests/host/air_host` (host answers + driver post-state vs recordings, 38536 checks 0 mismatches, 18
  sessions), `tests/tracker/tracker_fall_speed` (20742 checks 0 mismatches). airtest.{cpp,sh} removed.
- STAND-INs left in the air host: anim answers (AnimDuration/Time/Rot), Root, Entity, TrackerSpeedScale,
  MoverMode, SpeedStacks = 0 (no web-zip yet), fall assist 0xf14c70 (Target367) no-op, no platforms, Jump entered
  from a template (no TransitionGroundJump). Fall is only entered with +0x358 = 0x3e (own config); other
  values call `unhosted`.
- Next: GTA session, HostZip wiring (zip-port), tracker fall mode/momentum (zip-port offered), the side-by-side
  gaps from sidebyside 03:49.

(2026-10-01 02:25)
- Claim: replace the stand-in swing in the GTA plugin with the ported MSM2 swing states.
- Done: `gta/plugin/src/msm2host/ported.{h,cpp}` (PortedTraversal, commit 42c732a), plugin uses it
  (`host.cpp init`: `makePorted(TREVORSWING_TUNING, *makeSwingAnimStandIn())`). Tuning snapshot
  `gta/plugin/tools/tuning.py testset/high_swings` -> `data/gta/tuning/high_swings.tst`.
- Offline run: `data/scratch/swing-host/tsegame` (private copy of engine-world's tse_game with makePorted; build
  with cmake there, run with `TREVORSWING_TUNING=data/gta/tuning/high_swings.tst build/tse_game_ported
  data/engine/cache data/engine/ipl_active.txt data/gta/volumes/gta_swing_volumes_v1.tsvol
  harness/pads/swing_street.pad <out> 195 -933 30.6973 150`, summary `summary.py <out>/frames.csv`).
- Next: GTA session (fall_rt170 entry compare, high_swings side by side), HostCamera from lead/camera-port,
  swap in ports as they land (StickWorldDirection, AutoRelease, ReleaseMomentum, collider init, AirMotion,
  DropoffHunter floor point), tracker momentum updates.

## 2026-10-01 02:00: attach point read 0xf475b0

- TransitionSwing reads the attach point through 0xf47550 -> 0xf475b0 (docs/re/attach-points.md had it as debug
  draw only). It moves the selected point toward the hero by up to 1 + 5 x setting 0x5b and picks the arc pivot
  (anchor or point). Section "Attach point read 0xf475b0" in docs/re/attach-points.md.
- `data/build-swinghost/tests/attach/attach_point_oracle data/recordings tests/testset.txt`: 18/18 sessions PASS,
  0 mismatches (e.g. abilities_ground 241080 checks, swing_dive 247244), recorded states 1877 per session max and
  8 mutations each (flat faces, anchor mode, reject, stick, W, setting 0x5b, H).

## 2026-10-01 02:25: PortedTraversal in the plugin

- Frame order from testset/fall_rt170 call order: swing frame CheckTransitions -> UpdateMotion (Physics inside)
  -> processor anim update -> Update (collider issue inside); entry frame air CT -> TransitionSwing -> driver
  OnEnter -> processor OnEnter -> UpdateMotion -> anim -> Update; exit frame CheckTransitions -> OnExit, no motion.
- UpdateMotion reads the processor's handLocal, which the anim update blends (SwingHand), so the anim update
  is part of the physics loop; the swing anim side is an interface (`SwingAnim`), stand-in until port/animgraph.
- MSM2's 0x145eda0 ground height returned -1e30 on all 26,193 swing Physics calls in 6 test-set sessions: the
  host answers none too.
- Collision tests are answered at issue time (`SyncCollisions`, ring of 1024 slots; invalid, read or reused
  handles read as no hit like MSM2's getter).
- Offline run over LS (swing_street.pad): jump at frame 30, swings at 43, 225, 426, 695 with anchors on
  buildings, releases at 212, 404, 596, landing on a roof at 750.

## 2026-10-01 04:00: air states on the ported motion

- One 0x3c0 driver image serves the JumpLocal/AirDriver/AirMotionDriver/FallDriver port views; frame order
  CT -> Motion (Fall: FallFrameA) -> Update; release frame Swing CT -> TransitionSwingJump -> OnExit ->
  JumpOnEnter -> Motion -> vf41 -> Update.
- Terminal speed (0xf2fd50 reads tracker +0x154) is written by the tracker update 0xf34660 from HeroTraversalConfig
  +0x68..+0x77 (fall gravity 27, terminal 55, terminal max 100, accel 10) and the mover velocity. Its dt is the
  mover's +0x44c (previous frame): with the frame clock dt ~280 checks failed.
- Fall config (vf20 0x12e99e0 / vf21 0x12e9a80): tracker override first, else for types 0xb/0x38 the config of the
  jump type in driver +0x358 unless 0xf3c920(+0x358) or +0x358 == 0x3e. The host enters Fall only by a default
  TransitionFall request (+0x358 = 0x3e).
- Offline tse_game (rt_forward.pad, high_swings.tst): from 170 -835 30.5 jump 11.2 m/s -> swing at frame 343 ->
  swing_jump 45.9 m/s; from 170 -835 80 fall at 27 m/s^2 -> swing 84 -> swing_jump 227 -> swing 460 -> swing_jump
  491 (76.6 m/s) -> swing 504 -> swing_jump 583.

## 2026-10-01 06:55: ability lock, tracker timers, HTM batch update, swing-fail dive

- HeroAbilityLock (port/abilitylock, 7108 checks / 0 on dev/tracker-upd-1) is one member of the host. The
  swing-jump zip block is the tracker's counted locks (set 2): 31 from SetReleaseBlend 0xf33110, 28 from
  SetF3d0 0xf332d0, also 22 0xf33280, 43 0xf32890, 14 at 0xf32879. The tracker timers 0xf35280 (called from
  the second tracker frame update 0xf348e0) release them; a negative release blend (downward zip exit) keeps 31
  until the next positive SetReleaseBlend, which in MSM2 comes from TransitionGroundJump 0x110f620 (branch
  0x111008a: x = 0.5 gives (0.3, 0.57), seen 4x in tracker-upd-1). The host has a STAND-IN for that call.
- HTM batch update 0x113cf10(tm, dt) from 0x1134bf0 for active actors: +0xb54 swing-fail timer += dt while +0xb7c
  (TransitionSwing's swingPressTime, the frame value 0xc10e708 when the 0.05 s hold passed) is this frame's
  value, else 0; +0xb10 -1 once <= 0; +0xb58, +0xa98 max(x - dt, 0); +0xa8c += dt; +0xaa4/+0xaf0 run while
  +0xaa8/+0xaf4; +0xab0 (one dive per airtime) reset when the state is not Jump-derived (AirDive 0xb2427f0 and
  0xb2550a0 keep 2). 0x113cc30 inside it is help prompts and sound mixes, plus +0x803 &= ~8.
- Swing-fail dive: Jump vf34 0x12ea910 (not with driver +0x36d/+0x374, not tracker JumpState 2/4) ->
  TransitionAirDive 0x111c4e0. Test set: 12 dives (high_swings 4, swing_dive 5, swing_hang 3) of ~2900
  TransitionAirDive calls; each leaves into Fall 30-31 frames later. Exit time 0x3efffe56 (0.49999), fall
  request = 0x1134e30 default, +0x00/+0x10 anim 0x5601bf52, +0x58 0xb, +0x5c actor y, +0x60 time in state,
  +0x68 hero gravity 27, +0x98 &= 0xb9, +0x99 &= 0xfe. vf20 with +0x358 == jump type 0xb takes the same
  config as +0x358 == 0x3e. Gates 0x1453e60 (false) and 0x11491b0 [cache+0x258] (true) on every call reaching them.

## 2026-10-01 07:35: dive and HTM batch update in the host, airtuning regenerates

- Mover +0x6e0 at TransitionAirDive is the height above ground capped at 50 (max 50.09 over 3,870 recorded calls
  in high_swings, swing_dive, swing_hang, falls_landings, fall_rt100); +0x278 is 0 on all of them. ported.cpp
  (d1700b6) writes both, runs AirDriver::tmUpdate (0x113cf10) and then the tracker timers 0xf35280 after the
  hero state's motion, as MSM2 does, and names the dive 'airdive'.
- Offline tse_game_ported over Legion (170, -835): drop from z 300 with RT held -> no anchor, airdive 23 frames
  after the press (0.38 s), 30 frames, fall, swing at z 55. Drop from z 90 with RT at frame 40: airdive, fall,
  swing.
- airtuning.py took Fall configs only with driver +0x358 == 0x3e; the swing-fail dive's falls have 0xb, which
  vf20 0x12e99e0 treats the same way. Accepting both (a5e9711) regenerates the snapshot from high_swings,
  swing_dive, web_zip, swing_jump_chain; air_host on it: 18 sessions, 52,208 checks, 0 mismatches.
- Point-launch jump type 0x2c (0x12df2d0(data, 0x2c)): testset/point_launch has 2 HeroStateJumpLocal OnEnters
  on the plain Jump vtable 0x5446e00 with vf39 and vf41 configs (one distinct value each). Added as a fifth
  snapshot kind (TSAIR004, kJumpPointLaunch).

## 2026-10-01 09:35: tracker second frame update 0xf348e0

- RE notes in data/scratch/swing-host/f348e0_notes.md. Ported in port/tracker/frame.cpp (9e89f9d); the effects
  0xf36860 and the charge 0xf34cb0 are host callbacks. tracker_frame on dev/tracker-frame-1..3 (swing_jump_chain,
  air_tricks, corners_turns): 13,960 calls, 53,565,354 checks, 0 mismatches.
- HeroStateJumpLocal vf19 is 0x12d3290 for FallLocal and StrafeFallLocal and 0x12e9910 for the other 17 classes;
  the spec hooks both (trk_fr_dive2 added after the dev recordings, re-record queued).
- procFlags +0xf8 in the recordings: Fall has 0x20 on every frame and 8 on 575 of 1,097; Jump 8 on 89 of 978;
  AirTrick2 both; ZipToPointLaunch and WaterSkid 8 only; Swing and SwingJump neither; 0x10 never set.
- ported.cpp calls tracker::Frame in place of tracker::Timers. Offline tse_game (rt_forward swing at Legion, 300 m
  drop with RT held): position and state identical frame by frame to the build before.

## 2026-10-01 10:45: fall modes, landing predictor, clip-event fall modes, air trick in AirDriver

- Tracker fall mode (4c33cdc): the host's Fall entry sets it from FallData trk97/trk98 and flags bit 3 (as the Fall
  processor OnEnter 0x12d1540 does), and the swing release from the swing's start data; JumpState 0xf2fcd0 and the
  arg/flip readers come from the tracker.
- Landing predictor (0c8b085): HostPredict reset at every air OnEnter and run after each air motion; Jump vf28
  reads it (0.55 s from 78 m at -80 m/s, 2.97 s from 271 m at -40.8 m/s).
- HeroSetFallModeEvent handler 0xf30d10 and the pending apply 0xf32640 (adb4c77): tracker_fall_event on
  dev/fall-event-1..2: 92 events (modes 0..5), 3 suppressed, 39 pending applies, 62,880 checks, 0 mismatches.
  Delivery waits for the hero graph's clip events.
- Air trick (HeroStateAirTrick2, type 0x38) in AirDriver: Jump vf32 slot -> enterTrick (JumpOnEnter on the
  request's first 0xa0 bytes, AirTrickEnterTail, HostAirTrick::enterProcessor), CheckTransitions 0x12c3cf0 with the
  Jump checks inside (the trick's vf36 0x12c43d0 zips with flags 0; its anim id pair is not passed), vf29 into
  Fall, trick frame after batch A, OnExit tail. JumpLocal OnExit 0x12e8050 is not hosted for any air state.
  TrickAnim is anim-blend's GraphSwingAnim. airtuning TSAIR005 adds the 0x38 kind; air_host compares the trick's
  motion and the Falls after a trick: 20 sessions, 54,236 checks, 0 mismatches (AirTrick 0x38 437 calls).
- The host's StickTurn passed 0.785398f (0x3f490fd8) to StickCone; 0x12ebd23 loads 0x3f490fdb. Equal results
  until the stick turn is in use with the cone binding, as in a trick and the Fall after it (196 of 396 calls in
  air_tricks were 1..5 ulp off). Fixed to 0.7853982f.
- HTM vf12 0x1102720 +0x802 bit 3 (X is trick mode in the air) is now computed in ported.cpp tmInput from tracker
  +0x76f bit 5; with it TM +0xb02 arms in tse_game when X is held after a swing release.
- Offline, the trick still never starts after a swing release, for two host gaps: AirCheckTransitions gates Jump
  vf32 on entity time >= f2a4 (SwingJump 0x11: 1.133 s, the release clip's duration), and the entity (layer-0
  current instance of the hero graph, +0x3f4 phase * +0x400 duration) is null in the host; and the SwingJump ->
  Fall exit is JumpLocal vf27 0x12e9f30, which the host answers false. Next: port vf27, answer the entity from
  the hero graph.
- tracker_update on the 20-session set: the 60 mismatches were all +0x118 in hitches, peter_zip_wings and
  swing_jump_chain. +0x104..+0x127 are written only by the ctor and 0xf331d0, whose callers are the wall-run
  processors (HeroStateWallRunJump vf20, HeroStateWallRunToLedge vf11, ...) on another job thread; the test now
  counts those words when MSM2's post differs from its pre instead of comparing them.

## 2026-10-01 12:40: Jump vf27 / vf29 ported and hosted, layer-0 entity, mover contact time

- JumpLocal vf27 0x12e9f30 (43f6bb3) and vf29 0x12ea620 (6dae693) in port/state/jump_exit.cpp. Every hosted
  driver class has vf27 0x12e9f30 at +0xd8 and, except AirTrick2, vf29 0x12ea620 at +0xe8; every hosted processor
  has vf24 0x12dcd80 at +0xc0. state_jump_exit_oracle: 10,000,000 checks, 0 mismatches; 27/27 mutations killed.
  FallRequest bytes the constructor 0x1134e30 does not write (+0x15..+0x17, +0x55..+0x57, +0x99 bits 4..7,
  +0x9a..+0x9f) are masked.
- CheckEnv answers Entity() and the vf27 clip queries from the hero graph's layer-0 current instance (id = class
  hash, +4 flags, +0x3f4 phase, +0x400 duration, +0x404 rate), Hero50 +0xa0/+0xa8 from the tuning's graphA0
  bytes, and vf29's TransitionFall goes to AirDriver::enterFall (ported.cpp moves to Move::Fall).
- MoverStandard +0x6dc in ported.cpp moverFrame is now a signed contact time (seconds on the ground, negative
  seconds off it), as MSM2 holds it; it was 1/0. vf27 needs it below 0, the tracker frame above 0.05, launch
  above 0, wings above 0.2, the swing landing above 0.01.
- TransitionFall with request +0x99 bit 0 reads 0xf3c610(actor, 0xc) +0x10 =
  JumpConfigs.DiveJumpSpeed.StandardData.RunSpeedMaxMax (15): airtuning TSAIR006 adds it after the 0xb value
  (GroundJumpSpeed RunSpeedMaxMax, 8). Converted in place by inserting the value (no rescan needed).
- Air motion vf62 0x1136980 (TM +0xaf8, the trick hold time) is answered from the host TM.
- Ground jump STAND-IN: the host's ground is the GTA ped, so layer 0 may still hold the previous jump's class
  (stand_jump) and JumpOnEnter would not restart it (vf27 then left for Fall 0.05 s into the jump). enterJump
  sets FallData +0x9a bit 0 (request even if playing).
- Offline (tse_game, trick_drop.pad from (-40, -780, 240)): SwingJump -> air trick -> swing -> land; at HEAD the
  trick never started. On the 8 regression pads the new Jump/SwingJump -> Fall exits appear (vf27 true on types
  0x11 through the +0x374 late branch, 0x12, 0x2c); no crash, landings unchanged in kind.

## 2026-10-01 13:20: wall run in ported.cpp (ff4c54b, c954da5)

- Move::WallRun runs HostWallRun: WallHunter input update before the states, the probe frame after them, entry
  from the air checks' WallRun slot (flags bit 11 = !(tracker +0x76f bit 5)) and the swing's (0x100). HostWallRun
  is now request() + enter() so that OnEnter runs after the old state's OnExit (it reads tracker +0x3bc, which the
  swing OnExit writes). Exits: wall jump -> AirDriver Jump type 0x14, fall -> TransitionFall(zero, 1, null).
- HeroMacroState vf 0x60 0x3480020 = (+0x4c & mask) != 0; macro 4 in the wall states (dev/dropoff-1). The
  HunterInput mode flags and the dropoff hunter's suspended/swinging flags now come from macro().
- HTT_SetJumpBlend 0xf33280: +0x3e0 = a, +0x3e4 = b, and with a > 0 (comiss, NaN fails) lock 0x16 taken once
  (+0x76f bit 0). Ported as tracker::SetJumpBlend.
- TSAIR007: kinds 0x14 (wall jump, testset/swing_walls) and 7 (JumpOverLedge, dev/corners_turns) appended,
  scanned with data/scratch/swing-host/kind14.py and spliced in by tsair7.py.
- air_host on the test set with Jump 0x14: 60,004 checks, 0 mismatches. Offline tse_game: swing -> wall_run ->
  forced wall jump on swing_street, zip_wall, low_swings. Other pads stop at the camera (SwingCam wall run
  sub-state, aim context not hosted) or at the air entry's speed configs 0/1 (not in wallrun.twr).

## 2026-10-02 08:00-11:30 ground free run, TSAIR012/013, answer_diff hunter

- ground() runs Run's TM vf102 chain (mount, dive-off, ledge jump-down) after the launch/jump checks and refreshes
  the dropoff, perch and wall hunters every ground frame (merged 95edc70d). Offline RT search
  (data/scratch/swing-host/freerun/search.py, 124 wall starts): 0 throws, 9 sprint mounts.
- TSAIR012 = TSAIR011 + dismount kind 8 + 0xf3c0d0 types 8/9/10 (0.75/0.25/0.35, 0.15/0.15/0.3,
  0.15/0.15/0.33); TSAIR013 adds kind 0xa (only testset.1002-0256/swing_jump_chain has it). Each file checked
  byte-equal to the previous one apart from the inserted bytes. airtuning.py scans sessions in parallel (38 min
  for five sessions at load 60; one process took 3.5 h).
- exit2 fall-through (gta-host): offline drops at 208.4,-855.1 (RT into the ported fall, 30-63 m/s, 16 heights)
  all land; in GTA the mover's Ray/Sweep use GTA LOS, offline the engine collision. Proposed GtaWorld ray/sweep
  over the engine collision to gta-host.
- answer_diff hunter kind (sph_input post dump +0xf960, 0x918 bytes) on rt140 093906, script frames 92-418:
  selected.lift host 0, MSM2 2.58 on 43 of 47 swing-start frames; selected point above the hero 29.41 vs 25.98 m
  (refine_side lifts only below the wanted height, so the attach heights are 29.41 vs 28.56: world, not input);
  host selected valid on 244 frames where MSM2's is 0; floor and yaw diffs at frame 92 come from the seed (MSM2's
  hero faces 120 deg there while moving at -180; from frame 132 its forward follows velocity within ~10 deg).
  Same: stick magnitude, flags (dive, fastFall, flagC6, syncHunt, noNearVolume, stickReversed), camera turn blend.
- Jump type 9 on run.pad (offline, main 91e85fa9): the sprint mount and PivotDismount's jumpDown run on RT's first
  frame; sprint (slot 25, RT) hold 0 < 0.2 s, setting 0x59 0, TM +0x7d0 0x20 -> StepDown. MSM2's own rule; no
  recording has kind 9 (asked msm2-harness for a step-down dev session).
- demo27 air_zip early release: demo23 and demo27 swings agree within 0.3 m to frame 108; demo27's release at 110
  is collider_line_broken's lineBlockedTime > 0.1 s. Offline repro: tse_game 170 -835 60.2253 h200 --camera -8.321
  -154, pad RT + stick (data/scratch/swing-host/airzip/rt.pad): anchor (204.0,-869.6), release 115 frames in; the
  line hits prop_tree_eng_oak_01 branch capsules (bark, type 0x3c) 1.3 m above the hero (tse_ray). Yaw -150 misses.
- Ground jump 150 m/s (gta-host exit4/6/7, the first jump of the session only; exit3/5 fine on the same pad): the
  stand jump has no max speed (TSAIR standSpeed 8/0/-1), so the 150 is GTA's velocity clamp on a host |PlanarVelocity|
  of ~220-280 m/s. Offline (stand-in walking at 1.86 m/s, also with a 34 m teleport before the walk) the jump leaves
  at walk speed. The plugin's `log NAME` now writes NAME_answers.bin (c7897b16) to read the mover in GTA.
  Cause: MSM2 clears the mover's contact record each frame in MoverBase vf14 0x3509060 (MoveSubmit 0x3515f60, after
  vf27, before the body's vf10: 0x350a820 on +0x158..+0x1a8, 0x350a890 on the ground record, 0x350a860 on recordC,
  +0x2b8). The port had no vf14, so the contact's summed push +0x178 (published as pub178, subtracted in
  MoverVelocity) kept growing on GTA ground (gjump-20261002-114852: -0.004 per frame, vel 172 m/s at the jump); in
  MSM2's trk_update dumps +0x178 is nonzero only on frames with a contact (0 of 9751 frames without one).
  0c29a885 ports it (mover::ClearRecords, mover_oracle 4866 clears / 0 mismatches; mover_host 3 ulp = head).
  GTA gjump-20261002-122443 (exit2.pad): pub178 0 every frame, the jump leaves at 1.8 m/s (walk), then swing,
  swing_jump, two swings, lands at 3783. Sheet data/scratch/swing-host/gjump/sheet3.jpg.
- demo30 truck jitter (gta-host 12:14, frames 5862-5880: fall vel 6.5 / -0.3 m/s, heading 72 / 255): the host carried
  the rider twice. HostSurfaces::carry moved the actor with the truck, then the mover queued the actor minus last
  frame's vf27 offset and lift, leaving the second difference of the truck's per-frame steps (+-0.2 m at 13-23 ms
  frames) in MoverVelocity. In MSM2 the actor ends each frame at the placed target, so the carry is vf27's ground
  offset + lift. fc5ca439: queued = actor position, carry_ = groundOffset + groundLift, carry()/actor link removed.
  surface_host riding check with jittered dt: 369 checks, max planar velocity error 0.0000 m/s (old code 11.8).
  GTA trucktest-20261002-132624: fall at heading 71-72, max step 0.36 deg, no flips; lands on the bed (local
  z 1.43, attached 0), checks pass (anim 26/28, root step 3.1). Sheet: lands on the flatbed and rides standing.
- exit11 (gta-host 12:46: stand jump sinks, swing_release at 150 m/s, fall through dt1_12_0): exit11's answers log
  (data/gta/ctl/exit_answers.bin) has the hero mover 1.7 m under the street from the first frame (y 28.48, ground
  not found within 50 m): placed while the session's teleport left the ped low, then every ground frame collided it
  toward the ped from below the road. The jump's mover rose 0, the swings' mover was blocked underground (actorDelta
  0 while the hero moved 0.15 m a frame) and each release caught up in one frame (2.7 m = 150 m/s), and the host
  output (last output + the state's move) ignored the mover, so the hero went through walls. Offline the same pad
  at GTA's spot showed it too: a wall_run entry at 133 m/s (4.4 m in a frame) on head.
  6cfcee77: on ground() frames the body is seated at the ped (GTA moves it); the output is the mover's placement
  plus the state's move (MSM2's actor ends at the placement). 0b423dc5: the output velocity stays the state's move
  plus vf27's carry (exit12 handed GTA the landing's lift onto the ground as +13.5 m/s up).
  GTA exit13-20261002-141209: mover on the street, jump +2 m, swings/release/airdive, landing vz 0, top 54 m/s.
- Graph frame order (lead 12:42/13:50). dev/peter_jump_zips 9185 (Jump->Fall), hook order: Jump CheckTransitions
  (vf27), TransitionFall, Jump OnExit, Fall OnEnter + FallProc_AnimSelect (clip request), ~95 anim_advance
  0x28d4560 (every graph, the hero's 0x226e7fb0 among them), FallLocal_BatchA, Jump Motion, Update, then JumpLocal
  vf42 0x12ec610 -> 0x28ce350 ('RequestZeroStepEval': 0x28d4560 with xmm1 = 0, so the second advance per frame
  only evaluates the frame's requests). 358e2dcb: Ported::animAdvance runs the advance once per frame, before the
  first motion (air, swing, zip, glide, launch, wall run, kick, ledge crest, scaled ledge, vault) or after the
  checks when no motion runs; the crawl, sprint mount, pivot, perch and slingshot frames check and move in one
  call and advance before it (STAND-IN). tse_game answer_diff (head c7229df0 -> this), Jump->Fall request frame vs
  MSM2: peter_jump_zips 211 -> 212 (212), peter_fall_rt140 113 -> 114 (114), high_swings 110 -> 111 (111),
  swing_jump_chain 114 -> 115 (115), corners_turns 110 -> 111 (111); the Fall entry data (+0x58 vy, +0x6c, +0x70)
  now equal on both first two. rt140's mover +0x2d4.y and hunter min dy first differ at 141 (was 114).
- Swing processor activation (lead 15:09, sbs-20261002-144240 seeded rt140 held fall_land 0xF7D9C7F9 through the
  swing). The host never ran HeroStateSwing vf10 0x1328370, which MSM2 runs before OnEnter on every entry, so the
  persistent processor kept +0x1f8 (requested anim) and phase from the last swing; SwingRequest requests only when
  want != +0x1f8, so a swing released in its rise left the next swing's identical rise class unrequested. Offline
  repro: tse_game swing_jump_chain, the swing after the ground re-entry kept the jump clip 0x40a66ef2 (anim
  4dbd642a phase 2). Ported as SwingProcActivate (also resets the select counter 0xb24b668 to 100 when 0), run in
  Ported::startSwing before the driver's OnEnter; SwingAnim::selection() exposes the select globals.
  state_swing_activate_oracle: 100000 random processors, 300000 checks, 0 mismatches (processor 0x2f0 bytes and
  0xb24b668/0xb24b670 byte for byte). After: that swing requests intro 0x96d8236f (phase 1) and loops 0xea6ee521 at
  101. tse_game frames.csv and answer_diff identical to head a8f86b6e on swing_jump_chain and peter_fall_rt140 (the
  graph clip has no effect on motion there).
- Mover job after the states (gta-host 14:3x, land4 4570: ped 1.17 m under its landing height at vz -58, popped up at
  the hand-back). The host ran the mover job at the start of the next step and output placement + the state's move,
  so each frame showed the move uncollided. MSM2 (moving-surface.md "Frame order", dev/vf25-order-1): states,
  MoveSubmit, tracker frame, mover job, then the readers (camera target 0x1064344). Ported::step now runs the job
  after the states and probe issues, before the camera, and outputs its placement; the tracker, TM input and hunters
  still start the step and read the same job. A seeded entry runs one job at the seed first (MSM2's frame before).
  tse_game vs head 0475cafb on rt140, jump_zips, swing_jump_chain, high_swings, corners_turns: state runs identical;
  last host frame before the hand-back vs the GTA frame: jump_zips -0.179 -> 0.000 m (vz -34), corners_turns -0.096
  -> 0.000 (vz -28); answer_diff 4-16 changed lines per config (counts +-1, perch target y up to 5 cm).
- Graph advance in the combined states (perch/beam, slingshot, crawl, sprint mount, pivot). Ported advanced the graph
  0x28d4560 before these states' CheckTransitions and OnEnter, so clip-time checks saw the frame's advanced phase. Each
  host interface now has animAdvance(), called by the state after its checks and enters, before its batches/step/
  motion (HostBeam::batches, HostSlingshot::frame, HostWallCrawl::batches, HostSprintMount::batches,
  HostPivotDismount enter/frame). Ported's animAdvanced_ is now per frame: ground() or a non-entry step() starts it,
  and reset() marks it done so a seeded enter() does not advance (the old per-step reset let a ground entry advance
  twice, or skip with a stale flag). Sprint mount from the ground: Request makes Move 0xdfaef7c8 current on layer 0
  at once, so the ground mount and the ledge jump-down's mount (groundRunLayer, both STAND-IN for Run's layer) need
  no advance before the OnEnter.
  beam_host: the Move window is 230 frames (path 1585's stop clip ends one frame later, BeamIdle at f200); vs head
  drops 25 -> 26 and moves back 495 -> 494, other counts equal. pivot_host, sprint_mount_host, wallcrawl_host pass.
  tse_game vs head 2e01cb30: rt140_perch and charge_jump frames.csv bit-identical, slingshot state runs identical
  (max 3 mm after frame 354), answer_diff 4 count lines.
- demo35/demo36 'fall with RT held, no swing' (gta-host 17:5x, lead 18:21). HeroAbilityLock 0x1f (TM +0x7c0 bit 31,
  TransitionSwing refuses f7c0 < 0) stayed set after a zip exit moving down: the zip's SetReleaseBlend gets
  ExitAirTime < 0, and the timer 0xf35280 releases only when the end time is > 0. MSM2 releases it through the
  EnableSwingEvent clip event (0xc9305508, 169 events in Peter's clips; EnableType 0xb8f74eb3: kAll 0 when unset,
  kRePressOnly 1, table .data 0x9d74b28) and the tracker's handler 0xf30aa0 (subscribed in 0xf2c980). Test set:
  0x1f taken 583 times (0xf33166), released 520 by Timers, 63 by 0xf30ba8 (handler, kAll), all 10-21 frames into a
  SwingJump after a WebZip. The host baked no such event and had no handler, and Ported is not reset between
  segments, so every later RT fall refused the swing (demo36: air_zip and both launch segments).
  Ported as tracker::OnEnableSwingEvent; tracker_enable_swing_oracle: 100000 random trackers/types, 339583 checks,
  0 mismatches (tracker 0x780 bytes and the lock releases). Ported delivers the last advance's EnableSwingEvent
  events at the start of the next frame (after the tracker update and hunters, before the state's checks), once per
  advance. anim/graph_data.py bakes 0xC9305508 (peter 3257 -> 3426 events). tse_game on demo35's pad
  (rows 3474-4170): before, f7c0 0x80000000 on all 226 ground frames after the landing; after, the lock is released
  14 frames into the last swing_jump and f7c0 is 0 on all 227 ground frames.
- Swing anim processor never saw the swing's action (user FEEL 18:37 (1), demo34 air_zip 6390-6443: Trevor leans
  forward with the web behind). HeroStateSwing::vf15 0x1328ec0 handles HeroStateSwingAction as UpdateMotion posts it
  and copies vel 0x44d96bd9 -> proc +0x26c, yaw_rate 0x5becae87 -> +0x288, dir 0x25f068d0 -> +0x278 (arcVel), then
  the base State handler 0x3674ba0. Ported::PostAction only kept the action, so arcVel stayed OnEnter's tangent: past
  the bottom the arc angle mirrored (host Swing_Time 0.43 at the bottom, back to 0.18 while rising; anim_time ran the
  2rh_a clip backward), and phase 3 never went on. MSM2 peter_fall_rt140: arcVel and +0x26c at frame N are within
  0.5 deg of that frame's step (1.5 deg to the previous one), so the copy is synchronous; Swing_Time climbs to 0.9.
  Fix: PostAction copies the three fields. tse_game on demo34's air_zip pad (rows 6233-6469): states identical to
  head; Swing_Time now 0.505 at arc 91 and 0.654 at arc 118 (head: falls back to 0.18).
  18:31 (street first swing faces the camera): the clip's own pose. MSM2 corners_turns 6454 plays the same
  web_swing_kick_2rh_pull with Peter crouched facing the camera; MSM2 swings skim at constant height too
  (falls_landings 5946-5959, kick_rh_b). The host's kick lasted 188 frames with its clip frozen at 0.535 because of
  the same arcVel bug.
- Swing phase 4 -> 5 and the motion's `hanging` read graph +0xa0/+0xa8 from the tuning snapshot (+0xa8 bit 0 never
  set), so a release clip without a rate ramp would hold its last pose to the release. MSM2 peter_fall_rt140:
  +0xa8 is 1 only at 4628, the frame layer 0's kick_rh_a (23 frames, rateArc -1) returns to web_swing_rh_a; proc phase
  4 -> 5 there. Fix: CharacterByte(0xa0) = 1, (0xa8) = layer 0 NearEnd(0), as wallrun/wallcrawl/scaledledge/vf27 do.
  A release clip with a rate ramp still spans the swing by design: Kick_2RH_B (rateArc 180, rateTime 0.67) plays to
  0.67 s, then its phase ramps 0.436 -> 1 over arc 101 -> 180 (tse_game on rt140's pad, 2.4 s at ~31 deg/s, as
  MSM2's arc rate). tse_game rt140 (sbs engine side), air_zip and street pads: states and timings identical to head.
- Ground free run: TransitionJumpDownFromLedge (TM vf100 0x1113f00) got [cache+0x78] and [cache+0x288] as null, so
  the WallHunter clearance gate (clearance >= 0.75 m unless forced) and the reach clamp min(clearance - 0.1, reach)
  never ran. Peter's cache has both: +0x288 is the WallHunter (0xf5f1a0 = hunter_clearance, attach-port d5b76be6,
  wallprobe_oracle 2000 cases / 0), +0x78 the character (0x1069280 gave 0 or 1 on every recorded call; both are
  "low" there). The host now answers from its WallHunter (refreshed every ground frame) and 0. tse_game air_zip and
  street pads: identical to before; tse_game has no on-foot movement, so a ledge run-off needs a GTA session.
- Tracker swing carry and stick assist (port/tracker momentum.cpp, timers.cpp): 0xf30120 SwingCarry (momentum
  +0x338, fall momentum +0x334, rate = capHighLong when full, else the +0xc bonus cap 0xf30000), 0xf32690
  MomentumFromFall (unless +0x338 >= +0x334: +0x338 = max(min(+0x334, +0xc cap), +0x338), +0x33c = max(+0x33c,
  +0x334 > +8 cap ? cfg+0xf8c : cfg+0xf88)), 0xf33090 SetStickAssist (+0x310 = delay, +0x314 = +0x318 = max(delay,
  time); +0x314 is the stick assist 0xf310d0 window), 0xf330b0 DefaultStickAssist (= SetStickAssist(max(c/2, 0.1), c),
  c = cfg+0x1098) and 0xf33500 SetF3dc (+0x3dc = max(x, 1e-4); lock 0x3e once, +0x76f bit 1). tracker_carry_oracle:
  the originals with a fake HeroSwingConfig and component list (bonus caps run as they are), 100000 cases, 264328
  checks, 0 mismatches (cap8 -> capC mutation: 81 mismatches). Host: the glide OnEnter's SwingEnd (0xf329f0(1, 0, 0),
  0xf32690) and SwingCarry, the glide OnExit's handoff, the swing entry (0xf32690, +0x76e |= 0x10) and the ground
  jump's stick assist now run these; the four stand-ins are gone. TrackerStickCone renamed TrackerStickAssist.
- Swing entry penalty 0xf2ed10(trk, scale, max, min, update): MomentumPenalty (momentum -= min(max(m - 1, 0), m *
  scale), then min(m, max); momentumMin = min(momentumMin, min); MomentumReward's turn penalty is the same code) and
  with update 0xf359b0(trk, 0), now tracker_update's MomentumUpdate. The swing entry 0x132f260 calls it when driver
  +0x729 is set with HeroSwingConfig +0xeb8, +0xebc, 0.5, 1 (env TrackerSwingConfig renamed TrackerEntryPenalty); the
  host runs both with its frame update's input at dt 0. tracker_carry_oracle adds it (0xf359b0 a stub recording dt):
  120000 cases, 334314 checks, 0. The glide's swing exit 0x1441160 FallMomentum 0xf2d8d0 / AeroReward 0xf2d830 run
  on the host tracker (were no-ops); abilities_wings_host checks their arguments through the host.
- Stick assist 0xf310d0(trk, second) = tracker +0x770 & 0x18, or 1e-4 < (second ? +0x318 : +0x314) with NaN true
  (vcomiss + setb): tracker::StickAssistOn, tracker_carry_oracle case (394331 checks, 0; the first try missed NaN).
  The host answered false at five sites; they now read the host tracker: swing start flag 0x100 (CheckEnv), fall
  enter +0x291 and fall update f291, the swing point hunter (stick_assist 0x1457950 = zip::StickCone(s, cam, pi/4))
  and zip aim_assist. attach_host varies HunterFrame::stickAssist. tse_game air/street identical to head (no
  timers set on those pads). Also: air TrackerSpeedScale (0xf2f5e0) = aero meter +0x398.
- HeroSetFallModeEvent (0xd7b720c7) now reaches the host tracker (deliverEvents -> tracker::OnSetFallModeEvent
  0xf30d10, fall_event_test). MSM2 sends 10-60 per testset session (fme_event, modes 0-5, none deferred; peter.tsag
  has no Deferred field, the host throws on one). dev/peter_fall_rt140 MSM2: 0,3,3,0(arg 1),1,2,2; the host engine
  replay of the same pad now sends the same 7 in order (before: none, the fall mode stayed at the states' own
  SetFallMode values). frames.csv identical to head (state, position, class); bones differ at script 129-145 (fall
  before the swing: the left arm out to the side as MSM2's spread fall, head had it bent in) and 413-419.
  Sheet data/scratch/swing-host/feel/sbs/fme_sheet.jpg. Tracker state change 0xf322b0 (HTM 0x11396f0) is not hosted:
  the testset swing dumps show +0x1d0, the callback bank (+0x1f0..+0x2f4), +0x13c/+0x145, +0x146 and +0x76f bit 7
  always empty, and +0x3f4 is only set by the water skid exit.
- Jump/Fall driver OnExit hosted (AirDriver::exitDriver): HeroStateJumpLocal 0x12e8050 / HeroStateFallLocal
  0x12d2f60 (port/state/air_onexit.cpp) now run once per driver entry, with the real next ClassInfo, on every air
  exit: begin() (next jump kind / Fall), the dive, the check and trick results (resultClass: Swing, JumpLand, WebZip
  or vf129's AutoLaunchSling, Glide, ZipToPointLaunch, LedgeCrest, WallRunMove, WallCrawlEnter, PerchEnter,
  MeleeTweakSync, SprintMount, ScaledAnimToLedge) and the windup's land/kick. NextIsA(JumpLocal) holds for the
  JumpLocal children in data/re/rtti.tsv (Jump, Fall, AirTrick2, MeleeAir, JumpDismount, JumpOverLedge, SwingJump).
  The AirTrick2 / JumpOverLedge / JumpDismount tails run after it (their "OnExit not hosted" stand-ins are gone);
  stateChanged() throws if a driver is still live. Host effects: tracker +0x770 bit 1 clear (0xf33050), the Fall
  exit's TrackerDive 0xf2d500 aero reward (+0x398/+0x39c, which the glide and TrackerSpeedScale read), and graph +0x48
  bit 1 (new msm2::animgraph::Graph::flags48, also Run's
  GraphJumpFlag and the launch's RootHold). The exit's HTM +0xae0 = 3 needs +0x37a, which vf36 sets only on a chained
  zip (flag 0x8000 while +0xae0 != 0); the host passes +0xae0 as 0 there until the HTM state-change countdown
  0x11396f0 is hosted. Not modelled: [cache+0xd0]/+0xd8, camera +0x1302, the moving-surface
  landing event (STAND-IN in exitDriver); CameraPitchLimits stays a no-op as in FrameEnv.
- Jump update aim: JumpLocal vf42 0x12ec610 calls vf51 0x12ed460 = 0xf68eb0(aim, 0) and the angle reads, then sends
  HeroStateJumpAimAction and 0x28ce350(graph). The host's Vf42 runs HostAim's update (AirFrame.aim / inputHost) and the
  update message reads its yaw/pitch (were 0); the AimAction message and graph call are a STAND-IN.

## 2026-10-03 Codex resume: air exit ordering

- Preserved and queued the HTM state-change tail, recorded replay and live dive-flag commits. Rebased only after
  confirming the worktree was clean. Tail merged on e402d3f3.
- Sidebyside's peter_wallcrawl row 153 fatal came from HostZip::start entering WebZip during air vf36.
  AirDriver::check had not yet run Jump/Fall OnExit; vf36 also writes +0x37a after the zip request returns.
  HostZip now records the web-zip/sling transition data and enters it after the old state leaves.
  Ported calls this entry from the air, swing, beam and glide exit paths. The live-driver guard remains.
- The same audit found crawl airEntry/airGrasp and beam perchEntry entering and running batches during the
  air check. They now request only; the existing requested-entry paths run after AirDriver::check's OnExits.
  Swing, wall-run, point-launch and wings requests were already deferred.
- zip_host checks that web-zip and crest requests leave driver, processor and camera untouched, then compares
  the entered states with the recorded driver/processor images. beam_host and wallcrawl_host assert that the
  request has not activated the state before entry. Checks on the published build follow.

- HTM tail executable oracle (bb604be8 published build): 100,000 cases, 200,000 checks, 0 mismatches.
  Zero/3/decrement/clear branches: 8,333/8,333/41,666/41,668. The original prologue and tail run; unrelated
  component callbacks are skipped. Both next-state ClassInfo outcomes and wrapping uint32 counters are covered.
  Recorded repaired post0005-ground/dodge/peterground: 251 calls, 1,506 checks, 0 mismatches; none sets the
  two countdowns, so the oracle supplies their branch coverage. Logs data/scratch/swing-host/resume/tm-*.log.
- Air-entry fix shared 69776b97: beam_host, wallcrawl_host and crest_host pass. Offline tse_game completes
  peter_wallcrawl (580 frames, former fatal Zip153), peter_jump_zips (426), peter_fall_rt140 (560). No render.
  Full zip replay has 123 entry/1,474 frame mismatches; the old e402d3f3 binary has the same failure on
  abilities_ground (1 entry/9 frames). The replay omitted mover +0x600, already in zip_p_enter's input dump.
  88388427 adds that input; rerun is pinned to testset.1003-0354. Remaining first difference +0x180 is the
  graph-derived web-line event time, under investigation; no PASS claimed for zip_host.
- Standalone Idle/Run integration: Seed.ground creates HostGround/HostRun lazily, lets their ported requests
  and motion drive the common tracker/mover/camera loop, and uses the real RunDriver sprint/momentum/direction
  for its jump. Normal ground collision runs; the request exits before entering air/zip/wall/mount states.
  tse_play enables the loop; tse_game opts in with --ground 1. GTA's ground hand-back stays on its current path.
  ground_host gains full Traversal stop/run and jump-exit scenarios. Build and runtime checks pending.
  Still incomplete: landing-family hosting, ground dodge/perch/beam requests, IdleChargeJump and the existing
  HostGround/HostRun component stand-ins. No feel acceptance or render claim.

## 2026-10-03 consolidated lead: native Ground and beam mover

- Ground commits preserved, reset conflict resolved with predecessor graph seed before optional Ground entry;
  merged 2f9da0c3 after Linux/Windows headcheck. Shared ground_host Idle/Run/stop passed, jump assertion
  failed because it expected button-down rather than the captured binding's delayed press. The Jump slot
  +0x64 in buttons.tbc is 0.05 s: the port publishes at frame 72 for down at 70 at 30 Hz. The assertion now
  checks that exact boundary; no input/transition code changed. Trace: data/scratch/lead/ground/trace.log.
- Inherited abilities fcd47653 preserved via cherry-pick; its published beam_host passed (74.95 s, exit 0).
  Traversal supplies hostMover_ with this frame's actor/dt, placed xf_ and real MoverVelocity on every beam
  call. Perch no longer seats the body: the common mover runs the submitted move, capsule and ground job.
  Shared checks for the integrated change follow; no render or feel acceptance claimed.
