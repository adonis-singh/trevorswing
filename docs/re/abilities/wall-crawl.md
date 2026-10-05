# Wall crawl (Hero::HeroStateWallCrawl*)

Owner: perch-issue. Port: `port/wallcrawl/`, API `msm2/wallcrawl.h`, tests `tests/wallcrawl/`, hooks
`harness/hook/specs/testset/wallcrawl.spec`. RVAs are Spider-Man2.exe v1.131 (base 0x140000000).

## States

Each state has a shared part (`HeroStateWallCrawlX`) and a per-hero driver (`...Local`). Slots: vf11 OnEnter,
vf12 CheckTransitions, vf13 OnExit; on the Local classes vf19 is the motion, vf20 phase B (0x13dc060), vf23 0x13dc3f0.
Driver sizes come from the class-info registration (`re/classinfo.py`).

| Local class | size | OnEnter | CheckTransitions | OnExit | motion vf19 | batches A / B |
|---|---|---|---|---|---|---|
| BaseLocal | 0x1e8 | 0x13dbc90 | - | 0x13dbd60 | 0x13dbf30 | |
| EnterLocal | 0x160 | 0x13e2960 | 0x13e2ac0 | 0x13e2db0 | - | 0x13e2f00 (0x13e38e0) / 0x13e2f70 (0x13e28b0) |
| IdleLocal | 0x1f0 | 0x13e7eb0 | 0x13e7f10 | 0x13e7ee0 | 0x13dbf30 | 0x13e88e0 / 0x13e8960 |
| MoveLocal | 0x2a8 | 0x13e9ff0 | 0x13ea460 | 0x13eadf0 | 0x13eb1f0 | 0x13ed170 (0x13ee5e0) / 0x13ed1e0 (0x13dca40) |
| PerchLocal | 0x220 | 0x13f19f0 | 0x13f2080 | 0x13f2670 | 0x13dbf30 | |
| CornerLocal | 0x208 | 0x13df780 | 0x13df990 | 0x13df890 | 0x13dbf30 | |
| ToJumpLocal | 0x150 | 0x1401e30 | 0x1401fc0 | 0x1402060 | - | |
| ToFallLocal | 0x150 | 0x13fffa0 | 0x1400170 | 0x1400350 | - | |
| ToStandLocal | 0x1d8 | 0x1403620 | 0x1403760 | 0x14036f0 | - | |
| ToZipLocal | | 0x1404560 | 0x14049a0 | 0x1404920 | 0x13dbf30 | |
| ToWallRunLocal | 0x220 | 0x140dc10 | 0x140dca0 | 0x1414280 | 0x140deb0 | 0x140df10 / 0x140e000 |
| WallRunToWallCrawlLocal | 0x1e8 | 0x14077d0 | 0x1407820 | 0x13dbd60 | 0x13dbf30 | - / 0x1407910 (0x13dca40) |

Entry: TransitionWallCrawlEnter 0x1122ad0. Components: WallCrawlTracker (class info 0xb1f4bb0),
WallCrawlSurfaceProbe (0xb1f4ab0), mover processor MoveProcessorGroundWallCrawl (0x780 bytes, vf10 0x3529830,
IssueProbes 0x152db90).

Test-set coverage: zip_wall (Move, Idle, Perch), abilities_ground and low_swings (Idle, ~120 frames per visit),
corners_turns, hitches, swing_jump_chain (Enter, ToWallRun). Pad replays drift: dev/wallcrawl-1 (abilities_ground.pad)
never left wall run.

## Move motion 0x13eb1f0 (ported, `wallcrawl::Move`)

Batch A 0x13ee5e0 calls vf19 0x13eb1f0, vf28 0x13ec700 and vf29 0x13ec820, then builds the state message (fields
0xcb86ef8f +0x204, 0xb37847ee +0x210, 0xaed29f20 +0x1f8, 0xa8ee1a0a +0x200, 0x8011f4c8 +0x1e8, 0xbcb74ebf +0x29c,
0xc6d5613e +0x1fc), vf27 and SendMessage; then +0x1ec = +0x1e8.

Per frame:

1. Frame. W = wall rows +0x144/+0x154/+0x164 (local to world), Lo = frame(+0x21c) * W. Side A = mover up (+0x60c)
   x platform up (0x13dc6a0: HeroCameraManager +0x1a8 entity's FollowCameraMover row 1, (0,1,0) without it) unless
   |up . mover up| >= 0.95, then Lo row 0. New frame = BasisFromDirY(mover up, Norm(A x up)) * base rows (+0x184..).
   `flip` = A . Lo row 0 < 0 (NaN counts).
2. Facing Fd = faceDir (+0x24c) in world, projected off the new frame up and normalized; the actor transform's row 2
   when that is zero (identity row 2 without a transform).
3. Stick (0x144e060, window 0.02, snap, halve action 0xcf8dea56) into +0x1d0/+0x1d4. Below 0.02 for less than 0.05 s
   (+0x278) the held magnitude/angle (+0x274/+0x270) are used.
4. Desired direction in old-frame coordinates: from moveDir (+0x240) when the stick is >= 0.02, else from Fd; an
   anim-driven force (+0x2a3: anim time 0x28cc750 < +0x288, anim flags) or a facing request (+0x2a2: 0x28c8f30 with
   +0x264 in the new frame) replaces it. The +0x118 object's row 2 against the platform up toggles +0x2a4.
5. Steering: when |up . mover up| >= 0.25 (0.85 if up . mover up < 0) the stick steer 0x13eec30 (stick relative to the
   frame up, with a previous-angle preference while +0x294 > 0 via 0x144e4f0); else the camera steer 0x13ef150 ->
   0x13edb70 (camera matrix from HeroCameraManager vf+0x80; blends 0x13ed250 of the frame rows by the stick angle,
   then mode .data 0xb25ad30: 0 slerp by the camera pitch, 1 pick, 2 stick only). Without a steer the desired
   direction is mapped through the new frame and normalized.
6. Tracker steer 0xf31670 when [cache+0x250] is ready (0xf310a0). Forced directions +0x258/+0x264 are latched in
   frame coordinates (Inverse 0x3b4cd0).
7. Facing V80 turns toward the move direction: reversed when their dot < -0.75 (+0x2a5); a 2 degree random nudge
   (Xorshift128 bit 15 picks the side) when exactly opposite; 1 degree about the frame up when dot < -0.99;
   RotateToward with the mover rates (+0x5c8..+0x5d0) times (float) the game time scale (.data 0xc10e6a0, 1 outside slow motion) times the component time scale +0x18 (1).
   0x10bb390 stores it in [cache+0xf0]+0xeac; faceDir/moveDir are stored back in frame coordinates.

Evidence: `wallcrawl_move_oracle` runs the original 0x13eb1f0 with the real helpers and math leaves, every engine call
patched to a recorder. 1,000,000 random cases, 6.45M engine calls (stick steer 473k, camera steer 213k across the
three modes, forced facing 187k, random nudges 3.8k, tracker steers 300k, reversed 102k), whole driver + ordered call
log compared: 0 mismatches. 13 of 15 mutations caught; the two missed only change exact-zero dot products.

## Move batch 0x13ee5e0 (ported, `wallcrawl::Frame`)

- vf28 0x13ec700 `Clip`: clip hash/phase of the playing crawl clip (first entity of layers 0/0x17, param
  0xf8d44865), +0x1f8/+0x200 (1e30 without one); AimEnd 0x13ee820 aims the +0x118 object at the clip's root motion
  end (0x28cbdd0 twice, inverse quaternion) and sets its mode (+0x80 3 with target 0x1061090, or 1).
- vf29 0x13ec820 `Displace`: speed mode +0x1e8 (0x17 slow / 0x18 fast / 0x19 boost) from the stick magnitude and
  the type-7 config (vf30 0x13ed0b0, block from +0x20), switching after 0.1 s; displacement +0x204 from the mover
  velocity (+0x2d4/+0x3c4 over +0x44c), length limited, approached at 10/15 per s; direction +0x210 by facing
  request, anim force (SlerpDir by speed ratio) or the tracker query 0xf31e30 (MoveTowardsV 0.25).
- Message fields as listed above, then SendMessage 0x3678bf0. The send runs crawl message handlers that read
  fields again (more 0x3093b20 calls from the crawl range after the send).

## Phase B 0x13dca40 (ported, `port/wallcrawl/base.cpp`, shared by all crawl Locals)

1. 0x29ba030(driver, .data 0xb259fe0, 3, dt).
2. vf23 0x13dc3f0: wall matrix = entity 0x28a8970(driver+0x140) -> 0x3967b0, or the identity .data 0xa019980;
   +0x144 = it, +0x184 = Mat4_Inverse(it). vf24 is empty for Move.
3. When TimeSinceMessage > 0.1 or TimeInState == 0 (NaN counts): message with 0x5b5233fd look +0x1c4 (12) and
   0x71e819a6 stickMag +0x1d0 (4), send 0x3678e20.
4. Look target [cache+0x2c8] (+0x1e1 = 1, +0x1d4 = dir): Norm(look), or the actor transform's row 2 when every
   |look| <= 0.01.
5. vf20 0x13dc060 camera fade: min distance from the camera (HeroCameraManager [cache+0x108] vf+0x80) to 7 bones
   (0x2b15dc0 times the actor transform). Visible and min < 1: save [actor]+0x9c * 2^-14 into +0x1d8, write 0
   (notify 0x2cf6400(actor, -1)), +0x1dc = 1. Hidden and min > 1.1: restore trunc(+0x1d8 * 16384) clamped to
   int16, +0x1dc = 0.

Evidence: the oracle runs 0x13ee5e0 then 0x13dca40 per case: 1,000,000 cases, 33.0M engine calls, 0 mismatches;
phase B on 900k (517k messages, 308k fade writes, 271k identity walls); 18/19 phase B mutations caught (the miss
is equivalent). `wallcrawl_move_replay` on dev/wallcrawl-3: 13 batches, 775 checks, 0 mismatches. While crawling,
the camera component's vf+0x80 is 0x1059030, not 0x2985240.

## Base motion 0x13dbf30 (ported, `wallcrawl::BaseMotion`; vf19 of Idle, Perch, Corner, ToZip, WallRunToWallCrawl)

0x144dd70(actor, &facing 0x10bace0, &moverUp, &view row 2, &out): with components 0xc22ae20 and 0xb1e7120 and
[B+0x50] non-null, 0x348a940 gives stick magnitude/angle (window 0.02); the angle is snapped (0x3489b70 with 1.05,
4, 0). Above 0.4 the direction is Norm(sin(ang) * side + cos(ang) * fwd), fwd = Norm(camFwd minus its up part),
side = Norm(up x fwd); else the facing. look/stickMag/stickAng = the result, then 0x10bb390([cache+0xf0], look, 0).
Evidence: 1M oracle cases (445k stick directions), 0 mismatches; 10/10 mutations caught.

## Move CheckTransitions 0x13ea460 (ported, `wallcrawl::CheckTransitions`, `port/wallcrawl/check.cpp`)

TM = HeroTransitionManager [driver+0x110] (vtable 0x542ebe0); the calls go through its slots in this order, and
the first that returns true ends the check:
1. locked = TM+0x7c0 bit 30 and +0x7c8 bit 9. Unless locked: zip = +0x7ff bit 6, zipReady = 0x1454190(actor).
   b5 = +0x7ff bit 5. animEnd (forced facing and stickMag <= 0.02): AnimTime >= +0x290 or 0x28cb900(anim, 0.05).
2. ceiling = !b5 and vf21 0x13dc300 (a contact of component 0xc22b880 with n.y < 0 (NaN counts) and
   (hit - start) . n > 0.005). TM+0x5a0(ceiling, 1, 0); if taken and ceiling, event 0x9d2744ef with the actor id.
3. mover +0x460 and actor y - mover +0x398 < 0.5 and !0x1138880(TM): +0x5a0(1, 0, 0).
4. zip: +0x3e0(0x802) when zipReady, then +0x450(1, 0, 0). Else: Upright (0x13dc960: mover up y > 0 and
   aligned within 0.75) gives Idle +0x68; else +0x5a8(wall move dir) when unforced and !b5, +0x5a0(1, 0, 0) when
   locked and !b5. Upright or up . platform up >= 0.7: GroundJump +0x2a8(0x18, .., 0.2), Jump +0xe0; else
   unless b5: +0x7a0(1, &moverUp), +0x598, +0x5a0(0, 0, 0). Then +0x260(0, 2), +0x6c0 (unforced), WallRun
   +0x5c8(0x200, -(frame*wall).r1), the [cache+0x258] target request (RequestTransition HeroStateEnterPortal .data 0xb232b60), +0x3e0.
5. +0x4c8, +0x728, 0x113bab0(TM, 0x942cec71, crawl entity), +0x280, +0x570(0, 0, 1); +0x538 when (animForce and
   stickMag > 0.02) or reversed; +0x560(wall move dir) when unforced; +0x530(-1, .., 0x942cec71, small) when
   animEnd or mag < 0.02; +0x530(.., 1) when EdgeTurn 0x13ee1f0; else +0x250.
EdgeTurn: record 0xf58b20([cache+0x298]) with +0x227; the actor within 0.755 of its plane (point +0x134, normal
+0x158); steer = CameraSteer when |platform up . mover up| < 0.25 (0.85 when negative), else StickWorldDirection
about (frame*wall).r1 signed toward the platform up (raw with objFlip); true when |n . steer| >= cos 25 deg and
it points to the side +0x225 selects.
Evidence: the oracle runs it after base motion with a fake TM vtable (answers per call index): 1M cases, 0
mismatches; 33/35 mutations caught (the two misses reassociate a sum and only change results within one ulp of a
threshold).

## Move OnEnter 0x13e9ff0 (ported, `wallcrawl::OnEnter`, `port/wallcrawl/enter.cpp`)

1. Base OnEnter 0x13dbc90 (all crawl states): StateDriverBase vf11 0x3678b70, +0x140 = 0x34d2e50(arg+0x24)
   (entity handle), wall = its matrix (identity without one), base = Inverse(wall).
2. vf26 0x13eae80: ref = moverUp x platformUp, or the actor's row 0 when |platformUp . moverUp| >= 0.95;
   frame = BasisFromDirY 0x311e700(moverUp, Norm(ref x moverUp)) * Mat3_Inverse(wall 3x3).
3. moveDir = actor row 2 * Inverse(wall 3x3); faceDir = forcedDir2 = moveDir, forcedDir = 0, angle = 1e30,
   heldAng/heldMag/angVel/altTime/altAngle/f29c/+0x2a0..+0x2a3/clipHash/f1fc/reversed = 0, speedMode =
   prevMode = -1. (The binary also stores modeTime = 10; Speed overwrites it with 0 because speedMode is -1.)
4. 0x13ed5f0 clip setup: animLimit/endPhase/forceEnd = 1000, forceFace = 0; animLimit = config 0x3bff28c9 of
   the anim 0x942cec71 entity (1000 when negative; 0.5 without the entity), then 0x28cc150 on it. Layer 0 clip
   without entity flag 4 and arg+0x54 bit 4: forceFace = 1, endPhase = its 0x3bff28c9 config (its length +0x400
   when negative/NaN), forceEnd = its 0x372bbe14 config (endPhase when negative/NaN), 0x13ee820(dt 0). Else
   with arg+0x54 bits 0-3 the clip 0x3cea963b / 0x94ec17a6 / 0x80086153 / 0xd7391c3b (lowest bit first) does
   the same, but the length and the 0x372bbe14 config come from the layer 0 entity (the binary reads it even
   when null); without those bits and without a usable layer 0 clip endPhase = forceEnd = 0.5.
5. Speed(dt 0); 'HeroStateWallCrawlMoveAction' message 0x8011f4c8 = speedMode to the action state (+0x194);
   crawl tracker component 0xb1f4bb0: +0x58 &= ~2 and, when +0x50 >= 0.2, +0x2a0 = +0x2a1 = 1.
6. 0x1060870(obj, 0x14541f0(actor) && !0x14541b0(actor), 1, 0); objFlip = (obj row 2 . platformUp > 0) and
   obj row 2 . (frame*wall).r1 < -0.5; object mode 1 (+0x80 = 1, +0x84 = 2).
Evidence: oracle stage after the transitions (cases with the object): 625k of 1M cases, 0 mismatches; 30/31
mutations caught (the miss is the exact -0.5 boundary).

## Move OnExit 0x13eadf0 and base OnExit 0x13dbd60 (ported, `wallcrawl::OnExit`, `port/wallcrawl/exit.cpp`)

OnExit(driver, next, data): next is the next state's ClassInfo (null when none).
1. Move: crawl tracker component 0xb1f4bb0, when present and next is not exactly HeroStateWallCrawlCornerLocal
   (.data 0xb25a2d0): +0x58 |= 2, +0x50 = 0. Then 0x1060870([driver+0x118], 1, 1, 0). Tail-jumps to the base.
2. Base (all crawl states): HeroStateBaseLocal_OnExit 0x119f330(driver, next, data). Returns when next IsA
   (0x29ba530) one of WallCrawlBaseLocal 0xb259fe0, WallCrawlEnterLocal 0xb25a4e0, WebYankEnviroCrawlLocal
   0xb240fb0, InteractWallCrawlLocal 0xb233850, ProximityPickupLocal 0xb234b10, PlayScriptedAnimLocal 0xb24e450,
   or ObserveLocal 0xb251ae0 with data +0x24 == 3 (the binary reads address 0x2c when data is null). Else camera
   component 0xb21fd70 (no null test): 0xf7e040(c+0x3a8), 0x105c2e0(c); look component 0xb220880:
   0x1098320(c, 0), 0x1098300(c, (0,1,0)); tracker 0xb1f4bb0 when present: 0x29ba570(c, 0).
Evidence: oracle stage after OnEnter (all cases; next null, Corner, EnterPortal, crawl base, Observe or scripted
anim with random IsA answers): 1M cases, 0 mismatches; mutate_exit.py 13/13.

## Activation vf10 (ported, `wallcrawl::BaseActivate`, `port/wallcrawl/base.cpp`)

The state machine calls vf10 right before OnEnter on every entry. Base 0x13dbb10 (all crawl states):
HeroStateBaseLocal activation 0x119f2a0 (driver pointers: +0x128 cache 0xf230a0(actor), +0x110 = [cache+0xb8] TM,
+0x118 = [cache+0x108] HeroCameraManager, +0x120 = [cache+0x50] anim graph, +0x130 = [cache+0xa0]), stickMag =
stickAng = 0, look = facing 0x10bace0, entity 0, wall and base identity, savedFade 0, hidden 0; [cache+0xd0] when
non-null: +0x744 |= 0x5014, then 0x115cb90(it, 3) when vf22 (TM +0x7ff bit 6, for Move and Idle) else +0x744 |= 1;
message types +0xf0/+0xf8. Move vf10 0x13e9fc0 adds its message type 'HeroStateWallCrawlMoveAction'.
So the Move port's "+0x118 object" (ObjXform, ObjHold, ObjSetup, ObjMode, ObjTarget) is the camera manager, the
same object as ViewXform; CameraXform is the camera component 0xb21fd70.

## Idle (ported, `port/wallcrawl/idle.cpp`, `IdleCheckTransitions` in `check.cpp`)

IdleLocal is BaseLocal + retry byte +0x1e8.
- vf10 0x13e7e60: base activation, message type 'HeroStateWallCrawlIdleAction', graph [cache+0x50] +0x48 &= ~2,
  retry = !byte .data 0xb69b7b5 (0x34c9f30(.data 0xb26b150)).
- vf11 0x13e7eb0: base OnEnter, then vf19 (base motion 0x13dbf30) with dt 0. Batch A 0x13e88e0 = vf19(dt * +0x18).
- vf13 0x13e7ee0: base OnExit, then graph +0x48 |= 2 (when [cache+0x50] is non-null).
- Batch B 0x13e8960 (drivers with +0x25 bit 0 set and bit 1 clear): 0xf68eb0(aim [cache+0x118], 0); message
  0x3cb31d7d = aim vf11 (+0x17c yaw), 0x3ecc7218 = aim vf10 (+0x180 pitch), SendMessage 0x3678bf0; graph +0x48 |= 2,
  0x28ce350(graph, 1), &= ~2; vf20 CameraFade. No phase B (no state callback, wall update or look message).
- vf12 CheckTransitions 0x13e7f10: locked (TM +0x7c0 bit 30 and +0x7c8 bit 9) clears zip (+0x7ff bit 6) and
  zipReady (+0x7ff bit 7); b5 = +0x7ff bit 5. retry and the gate byte: TM +0x660(1) or retry = 0. Platform up.
  Action state 0x3674340([driver+0x48]) +0x1f0 > 0: false. Ceiling and mover blocks as Move. zip: +0x3e0 when
  zipReady, +0x450. Else Upright: +0x70(1, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0, 0, 0, 0) and
  +0x68(1, 0, 0, 0, -1, 0, 1.0, ..); not upright and locked and !b5: +0x5a0(1, 0, 0). Upright or mover up .
  platform up >= 0.7: GroundJump +0x2a8, Jump +0xe0; else unless b5 +0x7a0, +0x598, +0x5a0(0, 0, 0). +0x260,
  +0x3e0. Then +0x4c8, +0x728, 0x113bab0(TM, 0, entity), +0x280, +0x250, +0x570(TimeInState, 0, 1). EdgeTurn on
  B = BasisFromDirY(moverUp, inline Norm(ref x moverUp)) (ref as Move's vf26) with stickAng, limit 30 degrees and
  flip = camera manager row 2 . platform up > 0 and row 2 . B.r1 < -0.5: true gives false. Else +0x538(0, 0).
  EdgeTurn's struct is (cache, actor, Mat3, stickAng +0x34, limit degrees +0x38, flip +0x3c); Move passes 25.
Evidence: the oracle runs the five originals after Move OnExit on the same driver memory with an Idle vtable
(driver compared after the activation too; a second gate byte for CheckTransitions): 1M cases, 0 mismatches
(472k taken, 249k retries, 314k edge records, 900k batch B); mutate_idle.py 32/39. The misses: zipReady under
lock (unused), the basis ref/normalize variants (B.r0/r2 only reach the result on the camera path, where the 0.95
branch cannot be taken, and BasisFromDirY renormalizes), and two flip boundaries (NaN, exact zero dot).

## Perch (ported, `port/wallcrawl/perch.cpp`, API `msm2/wallcrawl_perch.h`; exe oracle `wallcrawl_perch_oracle`)

The perch on the wall the crawl turns into: after 8 s of crawl Idle, Idle's TM +0x570 (0x11257f0) asks +0x590
(0x1125d20) for HeroStateWallCrawlPerch. Reachable on any wall in Los Santos; the stealth routes (prompt type 0x10
through +0x4c8 -> +0x518 0x1123160, TM::WarpToWallPerch 0x113fe60, the perch buttons 0x9930af8 / held 0x8eed688b
in a stealth mode) are the same request. Test set: swing_hang frame 2084, 8.02 s after the Idle entry; it leaves on
A to HeroStateJump at 2124.
- +0x570 0x11257f0(tm, timeInState, &entity, aim): off with TM +0x7c4 bit 6. free = no entity and not
  TrackerReady; late = .data byte 0x99e8374 (1) and t > .data 0x99e8370 (8.0). Needs [cache+0x120] +0x68 == 1
  (a stealth mode, read without a null test), 0x115dd50([cache+0xd8]) (combat) or late and free. 0x1137db0(TM+0x6e0,
  entity): wall = Across(+0x6f0, up) (0x144eba0), floor = Opposed (0x144eaf0); with a curve entity (transform +0x5f
  == 4) only floor, from the curve's closest point 0x29e7250 and tangent 0x310f410. wall and free -> +0x590(late
  and not zip, 0, 0, 0) and nothing else. Else (stealth or combat only): aim and floor with the portal target
  0x1148830([cache+0x258]) carrying +4 bit 2 -> +0x578 (CeilingHang); +0x588 (WallCrawlAim) last.
- +0x590 0x1125d20(tm, now, alt, flags): no when 0x14544b0(actor); no when WallCrawlPerchClearanceChecker exists
  and its +0x4c is 0. Unless now: the perch button pressed (0x29deee0, window 0.1) or the zip button held
  (0x29decf0, 0.3) or [cache+0x120] +0x68 == 1 without flags bit 0. Normal n = alt ? +0x700 : +0x6f0 across up.
  Request 0x13efea0 (0x58 bytes: base 0x13da650, +0x54 = alt, +0x56 &= 0xfc), filled by 0x13db530 with +0x710,
  n and the mover's contact entity 0x3513610; +0x50 = WallCrawlCustomIKTargets 0x10201a0.
- WallCrawlPerchClearanceChecker (component 0xb25af40; HMM 0x10bb120 adds it in crawl mode, 0x10baf90 removes it),
  UpdateFirst 0x13f1700 (batch 0x13efdc0): clear = 1 while Perch, Fire, StealthKillWallPullToSurface,
  VentTransition or ProximityPickup is active; else clear = the last sweep (+0x48 id/gen) found nothing; then a
  0.4 m capsule sweep (filter 3 | 0x200, the actor excluded) from (P + up) - 0.9 + 0.4 up to 1.8 - 0.4 above it.
- Shared HeroStateWallCrawlPerch (0x238; ctor 0x13f0400, batches 0x13efd50 / 0x13efe30): OnEnter 0x13ef880 =
  base OnEnter, the phase clock (+0x228, 0x3676910 with the actor's entity clock), point/dir from the request,
  setup 0x13f04c0 (start = actor rotation, target = BasisFromDirY(r1 x Norm(r1.z, 0, -r1.x), r1), both in entity
  space 0x3535e50; type 0: the intro clip 0xe94e5e66, its end events 0x3bff28c9, config 0x54638a5f, the turn
  parameter 0xddb2b88c = angle(-target up, the actor forward off the target forward)/2pi, and the rotation its
  root motion leaves out, snapped to identity within 0.05), macro 0x10000, HMM feet 0x13f00a0 (target forward
  minus up times how far the bounding sphere sticks out), z bias 3, mover flags, 0x115ca30, the request's +0x50 as
  a PerchToWallCrawl IK vector, HeroPreUpdateEvent 0x13f0f30. Batch A 0x13f10c0: phase 0 slerps the intro's
  rotation in by the clip time over +0x224 and goes to phase 1 when the clip ends; phase 1 requests the idle
  clip 0x50cf2567; the mover gets the pose and up, the HMM the facing. Pre-update: swaps the IK to the perch IK
  once the clip time passed +0x224. OnExit 0x13efbc0.
- PerchLocal (0x220): OnEnter 0x13f19f0 (aim 0.5/0.5, camera manager mode 3/2 and the perch view points +0x1f0 /
  +0x1fc by request type, input mode 0x26 for request bit 1, WebLineConnectedEvent 0x13f2d80 into +0x1ec, the
  camera callback 0x13f2bd0). Batch A 0x13f27d0: dt / (.data 0x9f97430 * time scale), aim 0x13f2de0 (the camera's
  row 2 in actor space: yaw/pitch to 0..1, SpringStep (-1.2, -10, 15) or (-8, -5, 50) once settled, message
  0x3cb31d7d / 0x3ecc7218), base motion, stick hold +0x218. Batch B 0x13f28c0: look, stick, yaw, pitch message
  every 0.1 s, CameraFade. CheckTransitions 0x13f2080 (once the intro is done 0x13f0030): +0x4d0 (input mode),
  +0x260 / +0x450 / web zip +0x3e0(0x1008), +0x5b0, +0x4c8, +0x728, +0x290, a beam +0x6c0 along the web line's
  curve entity, jumps +0x2d8 / +0x2e0 (unless 0x1138980) with a blend from the first end event, then back to the
  crawl through +0x500 (TransitionWallCrawlEnter) when the stick has been held over 0.2 s outside a stealth mode
  (or request bit 0). OnExit 0x13f2670.
- Evidence: `wallcrawl_perch_oracle` 100,000 state cases (800,572 steps: both OnEnters, up to 8 of the batches,
  pre-update, camera callback, line message, CheckTransitions, done, both OnExits) and 100,000 transition cases
  (+0x570, +0x590 with the request record, 0x1137db0, the checker), 0 mismatches. 20 of 25 hand mutations caught;
  the 5 misses are commutative swaps (sums, AngleBetween's operands) or a NaN branch the code before it rules out.
- Shared message vf15 0x13da300 (HeroStateBase vf15, then the base vf23 0x13da520): the driver's yaw / pitch fields
  into graph variables 0xb9381d66 / 0x9de5bef1 (the head aim); in the oracle (message steps).
- Not recorded in the test set (wallcrawl.spec has no Perch hooks), so no recorded replay yet.
- Host (HostWallCrawl State::Perch): Idle's and Move's TM +0x570 run TransitionPerchIdle; the checker runs each crawl
  frame over World::sweep, the pre-update before CheckTransitions; batches driver A, message, shared A, mover,
  driver B, shared B; the camera callback. Exits hosted: back onto the wall (+0x500 -> TransitionWallCrawlEnter ->
  Enter, type 3), web zip (+0x3e0 0x1008), and the jumps (WallCrawlHost::perchJump / perchDrop into the air host's
  kind 0x19). Declined with reasons in wallcrawl.cpp PerchW: stealth, combat, prompt, interaction, tunnel and mission
  slots (none in LS). wallcrawl_host perch run: Idle 8.03 s -> Perch, 67 frames on the face, stick up -> Enter 7
  frames later, then the climb.
- The jumps (port/state/perch_jump.cpp, msm2/state_perch_jump.h; exe oracle state_perch_jump_oracle 2 x 500,000
  cases, 0 mismatches). Both refuse with TM +0x7c0 bit 5 and ask HeroButtonCache_Pressed(button, window) with the
  perch's window (0.2, or the ramp from its end event), dir = the perch matrix's forward (away from the wall). A,
  TM +0x2d8 vf91 0x1112620: SwingJumpData of 0xf3ba60(actor, 0x19) (anim WallPerch_Jump 0x2b589664; 0xf3c0d0 and
  0xf3c610 map type 0x19 to the type 0x18 configs WallAttachJumpConfig / WallAttachJumpSpeed), speed max(c, 4) +
  max(stick . dir, 0) f7d4 (max(max(c, 4) + 1, c) - max(c, 4)) with c = the speed config's +0xc. B (kRoll
  0x5f911068), TM +0x2e0 vf92 0x1112830: fixed vy 2/3, speed 2, gravity 20/9, jump gravity the hero's, anim
  0xeceab7e2. Both: JumpData +0x74 = 1, flag 1, SetDirection(dir, (0, 1, 0)), type 0x19, HeroStateJump request,
  consume unless SSM +0xe38. testset.1004-0159/swing_hang frame 2124 (A, stick neutral): vy 5, speed 6, gravity and
  jump gravity 12.5. The air host's kind 0x19 (AirTuning::crawlPerchJump, TSAIR016) is that jump's driver, data,
  vf39 and vf41 configs. crawl_perch_host (whole traversal, box world): A -> type 0x19 with MSM2's numbers, lands 9 m
  out and hands back from Idle; B -> 2 m out.

## Entry (ported, `port/wallcrawl/entry.cpp`, API `msm2/wallcrawl_entry.h`)

- Air entry 0x112bed0 (TM slot +0x658, air CheckTransitions step 19, called with the mover velocity): false when
  TM +0x7d4 < 0.05 or +0x802 bit 4. Config 0x107dd60([cache+0x80]) +0x1c0 max distance, +0x1c4 max angle (deg),
  +0x1c8 history time, +0x1cc min for TM +0xaf0, +0x1d0/+0x1d4 vertical speed range (below min or NaN fails).
  Wall from the WallHunter 0xf5fd80(hunter, &P, &N, &entity, 1, 2.0) (shape test results, not ported). Horizontal
  distance to P (m = vmaxss(|dz|, |dx|), sqrt(zs^2 + xs^2) * m, 0 unless m > 0) <= max distance; AngleBetween(TM
  +0x76c, -N) in degrees <= max angle; TM +0xa8c >= 0.35; then TM +0xaf4 = 1; config +0x1cc <= TM +0xaf0;
  history check 0x1138ab0(-N, max angle, history time, 0); then slot +0x500 with up (0,1,0), 0, -1.0.
- History check 0x1138ab0(tm, &dir, maxDeg, maxAge, slowOk): TM +0xb0 holds 60 samples of 0x18 bytes (direction,
  speed +0xc, time f64 +0x10), newest at index +0x650. Walks back from the newest: (float)(now .data 0xc10e6f8 -
  time) > maxAge ends with true; speed < 0.05 fails unless slowOk; AngleBetweenUnnorm 0x3127300(sample, dir) in
  degrees > maxDeg fails.
- TransitionWallCrawlEnter 0x1122ad0(tm, &point, &normal, entity, &up, u5c, f58, 0, 0) (slot +0x500): TM +0x7c0
  bit 30 with +0x7c8 bit 9 refuses; bit 30 alone limits AngleBetween(normal, MoverStandard vf17 0x350f180 = the published surface normal +0x2f8) to 30 deg. No-crawl
  volumes 0x146ad80 (0.4 m sphere query of set 0x99e9ee0, volumes whose row 2 is within 30 deg of the normal)
  refuse; the normal needs a component above 0.01. Request HeroStateWallCrawlEnter 0xb25a3d0 (ctor 0x13e14b0,
  fill 0x13e22e0: +0x24 point and +0x30 normal in entity space 0x35361d0/0x3535ac0, +0x3c entity handle),
  +0x4c up, +0x58 f58, +0x5c u5c, +0x60 type by the current state (0x36743a0 + IsA): InteractWallTunnelEnter
  takes TM +0x538(0, 0) or +0x530(-1, ...) instead (true) or type 5; BeamBase 2; WallCrawlPerch 3 with +0x64 = 1,
  +0x68 = unscaled actor row 2 (row 2 / +0x78 when > 0, else 0; (0,0,1) without a transform) times [cache+0x310]
  vf+0x50 when that object exists, and unless TM +0x7ff bit 5 the jump (0xd69724b0) and zip (0x5f911068)
  buttons pressed within 0.2 s set +0x61/+0x62 and are consumed; CeilingHang 4; WallGrasp 5; anything else or
  no state: mover +0x6dc <= 0. When the hunter's +0x23e4 (nearest LedgePathCylinderCrawl) resolves to a curve
  shape (type +0x5f 4): closest point p 0x29e7250 and tangent n 0x429df0 at its t; +0x30 = Norm of point - p
  without its n component, +0x4c = n signed toward TM +0x700, +0x44 its handle.
- Ground wall engage 0x112b6c0 (TM slot +0x640): vf201 0x112b700 (+0x648), else vf202 0x112baf0 (+0x650). Called
  from Run vf27 0x1304320 (after +0x6b8, before +0x250), Idle vf20 0x1363bf0 (last, after +0x6b8) and 0x12e62ff
  (JumpLand). In the test set ground to wall run 53 (Run 33, JumpLand 20), ground to crawl 32 (JumpLand 26, Run 6).
  Config: the same 0x107dd60 block, +0x1a8..+0x1bc (CrawlGroundConfig; dumped by wallcrawl.spec wc_aircfg).
- vf201, HeroStateWallRunMove from the ground: false on TM +0x7c0 bit 22. held = kWallRun 0x74465ea1 on the input
  object [[tm+0x48]+0x50] (0x29e1050 finds the binding with key {obj, 0, 0, hash}, 0x29decf0 with query
  {0, 0.4, 0, 0.2, 0.2}) and !(0.05 >= +0x7d4). With game option 0x59 (0x3603cd0(0xb6c9270, &0x59) == 1) it needs
  +0x802 bit 7 and !(0.4 > +0x7f8) instead of held. AttachTest 0xf60490(hunter, &P, &N, &h = 0, &+0x784, &+0x7a8,
  3.0, 0); horizontal distance to P as in the air entry <= +0x1a8; AngleBetween(+0x784, -N) in degrees <= +0x1ac;
  history 0x1138ab0(-N, +0x1ac, +0x1b0, 0); request 0xb25edc0 (ctor 0x14204d0, 0x14140a0 point/normal/handle,
  0x14206e0 up (0, 1, 0), +0x68 = 1, +0x6b = 1). The NaN cases pass (jae/jbe/ja).
- vf202, the crawl from the ground: false on +0x7c0 bit 30 with +0x7c8 bit 9; true when vf+0x660(0) 0x112c1d0 takes a
  crawl cylinder; with +0x7ff bit 6 slot +0x500 at the actor position 0x29ba760, normal (0, 1, 0), entity 0, up
  (0, 0, 0), 0, -1.0. Else false when 0.05 > +0x7d4; hunter 0xf5fd80(..., 1, +0x1b4); m = max(max(|dz|, 0), |dx|),
  distance <= +0x1b4; dir = Normalize 0x38a3d0(dx, 0, dz), lim = cosf 0x506fc9b(+0x1b8 * 0.0174533), and dot(-N, dir),
  dot(+0x76c, -N), dot(+0x76c, dir) each >= lim (jb: NaN fails). Then TM +0xaa8 = 1 (0x113cf10 counts +0xaa4 while
  it is set); unless sprint 0x83646ce7 was pressed within 0.1 s, +0x1bc > +0xaa4 fails; slot +0x500 with P, N, h,
  up (0, 1, 0), 0, -1.0.
- Low obstacles: the crawl sweep 1 m above the feet (radius 0.25) passes over anything under 0.75 m, so a 0.7 m box is
  never taken. A ~1 m step is taken when ValidatePointForWallCrawl's sweep 0.47 m higher meets a surface (a wall
  behind it); Enter's stand clip 0xe3c0e76b lifts the root 1.06 m, past the top, the contact time drops below -0.07
  and the crawl leaves through ToFall; JumpLand's TM +0x640 takes it again while the stick is held (GTA host
  phase1-fall-landing-20261005-035414; wallcrawl_host ground runs).
- Test: `wallcrawl_entry_oracle` runs the originals with every engine call patched; 0x112b6c0 runs for real through
  the fake TM's slots +0x648/+0x650 (+0x660 recorded). 1M cases per seed, 0 mismatches on seeds 1 and 2 (357k air,
  204k direct, 88k history, 350k ground: 4.5k ground wall runs and 78k ground crawls taken; 246k crawl requests
  compared field by field, 82k cylinder, 89k perch). mutate_entry.py 51/55 (before the ground modes); the misses
  are 3 equivalent mutations and the exact 30 deg boundary.

## Enter state (ported, `port/wallcrawl/enterstate.cpp`, API `msm2/wallcrawl_enterstate.h`)

Shared HeroStateWallCrawlEnter (0x2a0 bytes): OnEnter 0x13e0cd0, setup 0x13e15e0, motion 0x13e2380 (batch, dt
unused), refresh 0x13e28b0 (entity matrix), OnExit 0x13e1110. Local (0x160): OnEnter 0x13e2960, CheckTransitions
0x13e2ac0, batch A 0x13e38e0, batch B 0x13e28b0 caller 0x13e2f70, OnExit 0x13e2db0.

- Setup: actor matrix A; wall point P and normal N in world space from the request's entity. Target basis T: with
  up (0,0,0) BasisYPos 0x311dec0(P, N, |A.y . N| > 0.25 ? A.z : A.y); else side = Norm(up - (up . N) N) and
  BasisFromDirPos(P, side, N). Without a requested anim the clip comes from the type: 0 picks 0xf1369354 when
  (double)|T.y.y| > 0x3fe6a09e667e556e, else 0xe3c0e76b; 1 0xf5458816; 2 by |T.y.y| >= 0.25 and the current clip
  phase sign (0xdd0f20d9/0x27001dba/0x1eb8ba64/0x0d8eb820); type 3 sets param = Sat(angle / 2pi) from the actor
  axes projected on T's plane. Without the clip: targetPos = T row 3 in entity space, length 0.2. With it: length
  (event 0x3bff28c9 or clip length), end (0xafea2dde), t0 = min(end - 0.05, max(ev 0x3425fd39, 0)), t1 =
  min(end - 0.05, ev 0xa2db0e32 or min(end - 0.1, 1)), root motion 0..end, targetPos includes the root motion
  end..length, rotOff = T3 * Inverse(R(rm.q) * A3), posOff the translation the clip leaves out (entity space).
- Motion: k = LinearStep(time in state, t0, t1) (1 when t1 <= t0); rotation MatSlerp(I, rotOff, k) * R(current
  rm) * start3; position start + k posOff + root motion; mover up and f104 = target row 1, modes (4, 4),
  HeroMove(target - P), pose (P - actor, rotation).
- CheckTransitions: TM 0x113df90 first; done/late/atEnd from anim time against length, evB and end when the
  graph runs; then cylinder or ledge exits (TM +0x550/+0x538), wall-run/zip/jump slots (+0x7a0/+0x5a0/+0x598)
  after evB, stand +0x570, end exits +0x540/+0x530.
- Batch A: first call sets the camera (up, target point, length; cylinder mode when valid), reads clip events
  0x2ae5c33/0x4e54fa8f once (negative = 10000), latches jump/zip presses after evA.
- MulMat3 0x8a2460 must be the strict one (b*a products, row 1 sums in the other order): NaN payloads differ
  otherwise.
- Test: `wallcrawl_enterstate_oracle` runs all 11 originals with ~95 engine calls patched and compares returns,
  ordered call logs, both objects, mover and camera bytes after every step: 1M cases (seed 7), 11.49M steps,
  0 mismatches (800k with a clip, 421k zero up, 180k type 3, 1.09M exits taken, 800k camera setups). The oracle
  needs the startup initialisers 0x294f60/0x294fa0 (identity tables 0xa019950/0xa019980) and the static at
  0xac3cc60 pre-filled. mutate_enterstate.py: see the handoff log for caught/missed.

## Mover processor surface (ported, `port/wallcrawl/surface.cpp`, API `msm2/wallcrawl_surface.h`)

MoveProcessorGroundWallCrawl derives from MoveProcessorGroundStandard (not ported: the host moves the ped) and
adds: vf0 0x152d710 clears +0x778/+0x779 (off, flip), +0x750 (cylinder handle) and the hits; vf13 0x152d750 runs
the parent then IssueProbes 0x152db90; vf11 0x152d770 runs the parent then 0x152e1b0 (its return value is the
parent's). Mover (MoverBase through the handle at +0x48): +0x150 active, +0x154 bit 2 disables both, +0x60c
reference up, +0x600 the surface normal written here, +0x2ac position.

- IssueProbes: up = mover +0x60c (+0x760), fwd = HeroMoverManager +0xea0 (+0x76c), center = 0.5 up + processor
  +0x50 (+0x754), basis BasisFromDirPos(actor position, fwd, up). Rows h = 0.4, 0, -0.4; columns a = 0.65 -
  i*0.185714 (i 0..7); a gets -0.05/+0.05 by row parity, h by column parity. p = (a*B.z + center) + h*B.x;
  q = p - 0.75 up; r = (2 (center - p) + q) - 0.5 up. Rays center->p, p->q, q->r (Coll_IssueRay 0x2c006d0,
  request 0x10 excluding the PhysicsComponent and the actor); handles and p in +0x150 (0x18 per slot).
- Collect: hits cleared; skipped with +0x154 bit 2, +0x778, or when the cylinder path applies. Per slot the
  first ray with a result gives position, normal, valid = flags bit 9 and AngleBetween(normal, up) <=
  WallCornerHunter +0x2350 degrees (40 without the component; 0xf58ba0). Mean of the valid normals, Norm;
  non-finite results are dropped; written to +0x600 only when a component differs by more than 0.01.
- Cylinder 0x152e590: handle +0x750 resolving to a type-4 shape; closest point 0x29e7250(shape, pos, t, 0, 8);
  for d in 0.35, 0.66, 1, 2 with weights 1, 0.8, 0.6, 0.4: Norm(point(t+d) - point(t-d)) in world space
  (0x3108c00 advance, 0x310f440 point, shape matrix); tangent Norm_MaxYZX of the weighted sum; normal =
  Norm(pos - closest without its tangent part), negated with +0x779; always written; returns true.
- Test: `wallcrawl_surface_oracle`: 500k cases, 2.63M steps, 0 mismatches; mutate_surface.py 59/69 (the misses
  are equivalent: unused basis translation, commutative sums whose NaN never survives, a power-of-two count
  scale that Norm removes, AngleBetween argument order).

## ToJump state (ported, `port/wallcrawl/tojump.cpp`, API `msm2/wallcrawl_tojump.h`)

A class's name string follows its own vtable (HeroStateWallCrawlToJump at 0x546a450 follows vtable 0x546a3b0).
Shared HeroStateWallCrawlToJump (0x240): OnEnter 0x1400760, setup 0x1400e00, vf16 0x14009b0 (done), OnExit
0x1400a10, batch A 0x1400c00 -> motion 0x1401800 (dt unused), batch B 0x1400c70 (entity matrix and inverse). Local
(0x150, no batches): OnEnter 0x1401e30, CheckTransitions 0x1401fc0, OnExit 0x1402060. The other shared exits:
ToFall 0x250 (vtable 0x546a1d8: OnEnter 0x13fe370, vf16 0x13fe5c0, OnExit 0x13fe630; batches 0x13fe820 /
0x13fe890), ToStand 0x250 (0x546a538: OnEnter 0x1402360, OnExit 0x14025c0, vf16 0x1402690; batches 0x1402750 /
0x14027c0), ToZip 0x188 (0x546a6c8: OnEnter 0x1403f50, OnExit 0x1404280; batches 0x1404320 / 0x14043a0).

- OnEnter: entity handle (request +0x24), entity matrix and its Inverse, mover +0x77c |= 0xa0, platform, setup,
  graph var 0xddb2b88c = param, request the anim, 0x10ba850(hero). Velocity 0x13dad90: d = actor row 1 (row 2
  when the previous state is Perch, [[sm]+0x50] == 0xb25b030); v = (0.5 d.x, 0.5 d.y - (1 + 0.5 (1 -
  Sat(d.y + 1))), 0.5 d.z), kept in entity space (+0x234) and handed to the hero mover (0x350d190, 0x350d2f0,
  0x350d030) in world space by 0x1401700 at entry and at the start of every motion.
- Setup: length = 1e30, anim 0x479d08a5. Without that clip: T = BasisYPos(A row 3, (0,1,0), A row 1) moved 0.1
  along its row 2, rotOff = T3 * Inverse(A3), anim 0, param 0. With it: B = BasisFromDirY((0,1,0), -A row 1);
  p = Norm(A row 2 without its B row 2 part); param = Sat(angle(-B row 1, p) / 2pi) with the angle taken as
  2pi - angle when p . B row 0 > 0 (or NaN); clip var, root motion 0x28d7b20; M1 = R(rm.q) * A3; B is rebuilt from
  +A row 1 when M1 row 2 . B row 2 < -0.7 (or NaN); rotOff = B * Inverse(M1); T = (B, A applied to rm.t);
  length = event 0x7eff416 (1e30 when negative); start = A, target = T, both in entity space.
- Motion: k = Sat(time / length of the playing anim) (|length| <= 1e-4: 1, 0.5 at time 0, 0 before); rotation
  MatSlerp(I, rotOff, k) * R(graph +0x5b0 root motion q) * W3 with W = start * ent; position W applied to the root
  motion t; mover up (0,1,0), modes (4, 4), pose (P - actor). Velocity becomes ent-space(world v - disp).
- Done (vf16): false while the graph runs (+0xa0 bit 0, not +0xa8 bit 0) and anim time < length. Local
  CheckTransitions: when done, TM vf+0x2d0 with row 1 of start * ent.
- OnExit: mover flags cleared, +0x104 = (0,1,0), up (0,1,0), modes (2, 0), 0x3533ce0(0x35139d0(mover), 1); hero
  speed 5 Len(v) to 0x350c8e0/0x350cab0/0x350c7e0. Local: camera point C * 0xf7c1c0 offset at entry
  (0xf7e5f0, mode 1/2, subscription 0x14021a0); exit 0xf7e220, 0x1060f20(0.25), component 0xc1fe940 0.05/0.45.
- Test: `wallcrawl_tojump_oracle` (8 originals, 47 call sites patched, vf16 reached through the shared vtable):
  1M cases (seed 7), 9.60M steps, 0 mismatches (800k with the clip, 400k from Perch, 320k tries at the exact -0.7
  dot, NaN pairs with distinct payloads). mutate_tojump.py 82/92; the 10 misses are equivalent (constant
  products commuted, sums that only feed Sat or a compare, AngleBetween argument order, Sat before MatSlerp, and
  Sat on param whose largest value float(2pi * 1/2pi) is exactly 1).

## ToFall state (ported, `port/wallcrawl/tofall.cpp`, API `msm2/wallcrawl_tofall.h`)

ToJump and ToFall share OnEnter, motion, refresh and OnExit apart from setup, the motion's position and
the Local camera (`port/wallcrawl/exit_common.h`, `ExitWorld` in `msm2/wallcrawl_exit.h`). Shared
HeroStateWallCrawlToFall (0x250, posOff Vec3 +0x204 then rotOff +0x210): OnEnter 0x13fe370, setup 0x13fea10,
motion 0x13ff8c0, vf16 0x13fe5c0, OnExit 0x13fe630. Local (0x150): OnEnter 0x13fffa0, CheckTransitions
0x1400170, OnExit 0x1400350.

- Setup: length = 1e30. anim = 0x1b7ed1bf (turning drop) when actor row 1 is misaligned with up by 0x144eba0
  (d = row 1 . up; misaligned when |d| < 0.75 for d > 0, < 0.85 otherwise, or NaN), else 0xaf59eb07 (straight
  drop). Without the clip: T = BasisYPos(A3, up, A row 1) moved 0.1 along its row 2, param 0, anim 0. Straight
  drop: T = BasisYPos(BasisYPos(A3, -up, A row 2) applied to rm.t, up, A row 2); param is not written.
  Turning drop: B = BasisFromDirY(up, -A row 1); param = Sat(angle / 2pi) as in ToJump with p from A row 2;
  end point P = A applied to rm.t; f = A row 1 flattened to xz (max-abs prescale); h = 1 - Sat((A1.y + 0.5)
  2.5); when f . (P - A3) < 0 (or NaN) P is pulled back onto the plane through A3 normal to f, blended by h;
  P += 0.4 h f; floor probe from (P.x, A3.y - 0.25, P.z) to (P.x, A3.y - 4, P.z) raises P.y to the hit; T = (B, P).
  Tail (both clips): M1 = R(rm.q) * A3; rotOff = T3 * Inverse(M1); posOff = Inverse(A3) (T3 - A applied to rm.t);
  length = event 0x3bff28c9 (1e30 when negative).
- Motion: as ToJump with the position (W applied to rm.t) + k * ent3 posOff.
- Done (vf16): as ToJump and also done when anim is 0. Local CheckTransitions when done: fall request
  (0x1134e30) with dir = NormXZ(-row 2 of start * ent), +0x80 = 0.25 row 2, velocity (0, min(max(HeroMoverManager vf22
  0x350b810(0.1, off platform).y, -2), 0), 0) (the history's average velocity over 0.1 s), then TM vf+0xb0. Local camera as ToJump without the Tm2d0 call.
- Test: `wallcrawl_tofall_oracle` (54 call sites patched): 1M cases (seed 11), 9.60M steps, 0 mismatches
  (807k with the clip, 513k turning, 315k floor hits, 320k at the alignment limits +-1 ulp, 320k end points with
  f . (P - A3) exactly 0). mutate_tofall.py 87/110; the 23 misses are equivalent (compare-only orders, NaN-only
  operand orders in the normalisations, a y column that is exactly (0,-1,0), and products whose NaN forces the
  straight drop). FallRequest leaves +0x15..+0x17, +0x55..+0x57, +0x9a..+0x9f and the high nibble of +0x99
  unwritten.

## ToStand state (ported, `port/wallcrawl/tostand.cpp`, API `msm2/wallcrawl_tostand.h`)

Shared HeroStateWallCrawlToStand (0x250, vtable 0x546a538): OnEnter 0x1402360, setup 0x1402960, batch A 0x1402750
-> motion 0x1402ff0 (dt unused), batch B 0x14027c0 (entity matrix and inverse), vf16 0x1402690 (done), vf20
0x14026c0 (may leave), OnExit 0x14025c0. Unlike ToJump/ToFall it keeps the graph and mover as component handles
(+0x100 = [graph+0x1c], +0x104 = [mover+0x1c], resolved by 0x29bd7b0) and has no velocity. Local (0x1d8):
OnEnter 0x1403620, CheckTransitions 0x1403760, OnExit 0x14036f0.

- OnEnter: entity handle (request +0x24), entity matrix and Inverse, start = target = A * inv, posOff 0, rotOff
  I, t0 0, t1 1000, param 0, anim 0; mover +0x154 |= 1, +0x77c |= 0xa0; platform (when 0x35357e0():
  0x3534390(0x35139d0(mover), h, 1, 0)); graph var 0xddb2b88c = 0; setup with the request's point +0x2c (entity
  space).
- Setup: anim 0x43c59335 requested (0x28c7080) and its clip looked up (0x28b6720); nothing more without the clip.
  W = start * ent; Q = the point in world space; v = (W3 - Q) without its W row 1 part; param =
  Sat(AngleBetweenUnnorm((0,1,0), v) / 2pi), 2pi - angle unless v.y > 0. Root motion 0x28d7b20; T =
  BasisYPos(Q + rm.t.y W1, (0,1,0), W1); M1 = R(rm.q) * W3; rotOff = T3 * Inverse(M1); posOff = Inverse(ent)3
  (T3 - W applied to rm.t); target = T * inv. t0 = max(event 0x3425fd39, 0); t1 = event 0xa2db0e32, clip +0x400
  unless it is >= 0; length = event 0x3bff28c9 (1e30 when negative). No clip release.
- Motion: nothing unless 0x28cc1a0(graph, anim) is non-null. k over the window: Sat((time - t0) / (t1 - t0))
  when |t1 - t0| > 1e-4, else 0 before t0, 0.5 at t0, 1 after; rotation MatSlerp(I, rotOff, k) * R(graph root
  motion q) * W3; position W applied to the root motion t plus k * ent3 posOff; mover up = rotation row 1, modes
  (4, 4), pose (P - actor).
- Done (vf16): !A0 || A8. May leave (vf20): !A0 || A8 || time > length. Local CheckTransitions: may leave and TM
  vf+0x70 (Move, as the Move state's Tm70) -> true; else done -> TM vf+0x68 (TransitionIdle 0x1103080). OnExit:
  MoverRelease, base. Local OnEnter: entity handle, matrix and inverse (+0x140/+0x144/+0x184), +0x1d0 = 0; Local
  OnExit: 0xf7bfc0(cam+0x3a8, 1), 0xf7e040(cam+0x3a8) when the camera is present.
- Test: `wallcrawl_tostand_oracle` (40 call sites patched, vf16 and vf20 reached through the shared vtable): 1M
  cases (seed 7), 9.80M steps, 0 mismatches (850k with the clip, 1.80M posed motions, steps with a world up row
  exactly (0, +-1, 0) so v.y = 0, blend windows at 1e-4 +- 1 ulp, NaN pairs with distinct payloads).
  mutate_tostand.py 74/88; the 14 misses are equivalent (target equals start when setup reads it, anim is always
  0x43c59335 after OnEnter, operand orders that only feed param through Sat or whose NaN is hidden by an earlier
  NaN in the same column, k never NaN, AngleBetweenUnnorm never NaN or negative).

## Wall run to crawl (ported, `port/wallcrawl/fromwallrun.cpp`, API `msm2/wallcrawl_fromwallrun.h`)

Shared HeroStateWallRunToWallCrawl (ClassInfo 0xb25c8a0, 0x2c8, vtable 0x546ab28): OnEnter 0x1405d50, OnExit
0x1406220, vf21 0x1406360 (world poses from the local ones), batch A 0x1406550, batch B 0x1406610 (0x13dbab0:
vf20 refresh then vf21, then vf21 again), done 0x14068a0. Local (0xb25c9a0, 0x1e8, vtable 0x546ac98): OnEnter
0x14077d0, CheckTransitions 0x1407820; OnExit and vf19 are the base's. Requested by TM +0x520 (below). The poses
(start, target, rest, entry capsule lift) are kept in the wall entity's space between frames (0x14068e0).

- OnEnter: base OnEnter; P = the request point through the entity matrix, N and U = the normal and the run
  direction through its rows; start = actor transform, target = BasisFromDirPos(P, U, N) (rows side, up = N,
  forward = U-ish, P); rest = target3 - start3; clearance 1e30; mover +0x77c |= 0xa0; vel = HMM +0xd24; input
  vf+0x50(1, 3, 0); graph restart, var 0x4c4ff823 = Sat((yaw + 90) / 180) with yaw = Atan2 of the forward in
  BasisFromDir((0,1,0), up) in degrees; clip 0xd7ab2a8d (looked up, not null-tested); end = event 0x3bff28c9 (1e30
  when negative); blendEnd = event 0xafea2dde, else end, else 0.8 of the clip when end is unset; post 0xd3d581ab.
- Batch A: clearance 0x1406a90, once: sweeps (query 0x2bcdee0(3), actor ignored) from start3 + f up to target3 +
  (0.25 + f) up with radius f for f = 0.25, 0.4, 0.525, 0.66; the first hit sets clearance = max(0.66, (hit -
  target3) . up), each miss 2f + 0.25. Body 0x1406d50: v = vel (1 - Sat(6.667 tis)); a capsule of radius
  min(0.4 + 0.26 Sat((tis - 0.05) 3.333), half the room left under the clearance) lifted by max(0.25 - v.up - e,
  0) (e = actor height over the target along up) to MoverBodySize 0x10bb290 + HMM vf+0x80, HMM capsule
  +0xd98..+0xdac, LiftFeet 0x350d190(v). Motion 0x1407060: root motion since the last step against what is left to
  blendEnd, split along/across up, gives the fractions of the gap to the target plane and of the rest to cover
  this frame (until blendEnd); rotation MatSlerp(actor, target, root angle fraction); mover +0x104 = up, up,
  +0x628 = 4, pose 0x3514690; HMM facing = target row 2.
- Done: 0x3673dc0 or time in phase >= end. 0x3673dc0(state, layer) reads the actor's anim component (0xba9e3a0):
  true without it or when its mask +0xa0 lacks the layer's bit, else that bit of +0xa8 (layer -1: +0xa0 nonzero and
  equal to +0xa8). The batches are in the ClassInfo (0x168730 / 0x168870 fill +0x0 batch A, +0x18 batch B): the
  driver has no batch A; its batch B 0x1407910 runs PhaseB 0x13dca40 (dt * +0x18) for drivers with +0x25 bit 0 set
  and bit 1 clear. Activation: shared vf10 0x13da0d0, driver vf10 0x13dbb10 (its vf22 0x11e6190 returns false). Local CheckTransitions: done, then TM vf+0x538 (Move) or vf+0x530 (Idle,
  rate -1). Local OnEnter: base Local OnEnter, 0xf7e220(cam+0x3a8, 0), cam +0x80 = 1, +0x84 = 2.
- OnExit: base; with a mover: +0x77c &= ~0xa0, +0x154 &= ~0x4000, when the next state is a crawl state (0xb259ed0)
  mover +0x104 = up, up and facing = target rows 1 and 2, then +0x628 = 2; ground processor +0x778 = 0; HMM
  0x10ba890; input vf+0x58(1, 3).
- The poses' x components sum y first (`RotPose`); OnEnter's normal and direction sum x first.
- Test: `wallcrawl_fromwallrun_oracle` (42 call sites patched, the real vtable with vf20 recorded): 400k cases on
  each of seeds 1, 1000 and 777777, 3.2M steps each, 0 mismatches (887k sweeps, 335k frames before blendEnd).
  11 of 12 hand mutations caught; the miss (velLocal summed x first) differs only in NaN payloads seen about once
  in 20k cases.

## Crawl to wall run (ported, `port/wallcrawl/towallrun.cpp`, API `msm2/wallcrawl_towallrun.h`)

Shared HeroStateWallCrawlToWallRun (0xb25cda0, 0x260, vtable 0x546b2a0, base HeroStateWallRunBase): OnEnter
0x140b630, OnExit 0x140bbf0, vf20 0x140bd80 (base wall frame 0x1413920, then the world vectors 0x140cae0), batch A
0x140bde0 (0x140cae0, motion 0x140d560), batch B 0x140be80 (vf20). Local (0xb25cea0, 0x220, vtable 0x546b448, base
HeroStateWallRunBaseLocal): OnEnter 0x140dc10, CheckTransitions 0x140dca0, OnExit the base's 0x1414280, vf19
0x140deb0 (0x14142d0, then 0x140e2c0), batch A 0x140df10, batch B 0x140e000 (vf19). Request ctor 0x140bef0 (0x50
bytes: wall ref +0x24, point +0x2c, normal +0x38, up +0x44 = (0,1,0), all in the wall entity's frame), requested by
TransitionWallRun 0x1127070 from a crawl. No callers or pointers: 0x140c6f0, 0x140bfa0, 0x140d530.

- OnEnter: the base OnEnter runs vf20, so the world vectors are rebuilt once from the old local ones (with a
  WallInfo call) before the request's up, normal and point are copied in; flat = the normal's XZ normalized
  (0x140cae0's inline FlatNormal), rot = the actor rotation with the scale divided out, kept in the wall frame
  (l_rot); clip 0x140c1e0; graph restart, request, var 0x4c4ff823 = Sat((yaw + 90) / 180) (yaw 0x1413d20 of up in
  BasisFromDir((0,1,0), normal)); HMM 0x10ba850 and 0x350cf90 (+0x154 |= 0x4000000); probe 0xf55f30(point,
  normal, offset 0x140c060, 1); feet zero; lift 1e30; input vf+0x50(1, 3, 0); blend = event 0xafea2dde (half the
  clip when not >= 0), window = event 0x3bff28c9 (1e30 when negative).
- Clip 0x140c1e0: 0x6354a0c0 when the actor forward is within 25 degrees of up; otherwise one of 21 from the angles
  to (0,1,0) of up and of the forward, each projected off the flat normal, and on which side of the wall's
  horizontal tangent they lie (65 and 25 degree bands, the forward's projected y against -0.8).
- Motion 0x140d560: until the blend point the pose turns from the root-motion-predicted rotation to face
  TurnAway(up, flat) by MatSlerp(I, D, Sat(t / blend)); the step is the graph velocity (+0x54c) in the actor frame
  with x and z times `side`; probe step 0x140cfc0; mover +0x104 = up = (0,1,0), +0x628 = 4, pose 0x3514690; lift
  -= min(step.y, 0). From the blend point HeroState_Move along up at |graph velocity|.
- Probe step 0x140cfc0: the probe's wall normal (when valid); when the step moves into the wall (offset longer than
  0.01 and not step . offset >= 0) the hero is put back out by the step's part along the offset, at most the
  offset, through 0x2cf6a30; lift = -(1.5 - Sat(actor up.y + 1)) when unset; feet = flat (clearance - offset .
  flat) with y = (1 - w) lift, w fading in over the last 70% of the blend; side = 2 hover 0x1413e00(point, normal,
  0.75).
- OnExit: base; with a mover +0x104 = up = (0,1,0), +0x628 = 2; HMM speed 5 |feet| (0x350c8e0, 0x350cab0,
  0x350c7e0); input vf+0x58(1, 3).
- Local: OnEnter = base, the request vectors, 0x140e2c0, camera 0xf7e220(cam+0x3a8, 0). CheckTransitions: done =
  time in phase (shared) > blend; once time in phase >= window, TM +0x7a0, +0x5f0(8, 0), +0x5f8, +0x630(8, 5);
  when done, vf22 0x1414610 (options: dir = up, keep clip, +0x25, use dir) on point, normal and (0,1,0), else TM
  +0xb0 Fall. Batch A: after 1e-4 s in the state the probe's wall point and normal (when valid), then the local
  vectors 0x140e0c0.
- Test: `wallcrawl_towallrun_oracle` (47 call sites patched, vf20 / vf19 / vf22 real): 100,000 cases, 2,409,804
  checks, 0 mismatches; all 22 clips; 23k turning and 48k moving frames, 9k push-outs, 38k re-entries. 5 of 6
  hand mutations caught; the miss (the push-out dot summed x first) is unobservable: both operands carry the same
  NaN.

## Shared Base and Move (ported, `port/wallcrawl/shared.cpp`, API `msm2/wallcrawl_shared.h`)

The Locals above are the driver halves. Each crawl state also has a shared half, which runs on every peer. It
receives the driver's messages and drives the anim graph, the IK and the hero mover's crawl settings.

HeroStateWallCrawlBase (0x188, vtable 0x5442818, ClassInfo 0xb259ed0):

- Activation vf10 0x13da0d0: +0x100 = 0, wall matrix +0x104 and inverse +0x144 = identity. Then 0x13dae60(actor, vf25, mode):
  - mode is 1, or 2 when [cache+0xb8] +0x7ff bit 6 is set; it becomes 0 when a VolumeHunter holds a
    HeroCrawlDisableZBiasVolume.
  - The z bias word [actor]+0x9c is 0 (mode 0), trunc(-0.005*16384) = -81 (mode 1) or trunc(-0.0001*16384) = -1
    (mode 2); 0x2cf6400(obj, -1) runs only when the word changes.
  - Then HeroMacroState vf+0x50(0x4000), HeroMoverManager 0x10bb120 (crawl), its mover +0x624 = 1, and
    LODLimiter 0x339fb50(0).
- OnEnter 0x13da200: State_OnEnter; +0x100 = copy of request +0x24; refresh vf20 (entity matrix, Mat4_Inverse).
  Then the platform 0x3534390(0x35139d0(mover), h, 1, vf24) when 0x35357e0(entity) and a mover exist. When the
  actor has a HeroStateWallCrawlBaseLocal, 0x13dc9e0 adds a WallCrawlTracker if the actor has none.
- WallCrawlTracker (ClassInfo 0xb1f4bb0, 0x60 bytes; port/wallcrawl/tracker.cpp): +0x50 = seconds the move stick
  has held one direction. vf0 0xf5cf40 zeroes +0x48..+0x57 and sets +0x58 = 2 (paused). HTM vf12 runs its frame
  0xf5cff0(t, (float)g_dt) every frame while the actor has one: StickWorldDirection (realign, window 0.02, dead zone
  0, the actor's up, kMoveX/kMoveY, snap) writes magnitude +0x4c and angle +0x48; unless paused, +0x50 == 0 (or NaN)
  starts the hold (+0x50 += dt, +0x54 = angle), else |WrapPi(angle - +0x54)| > 10 deg or magnitude < 0.25 zeroes
  +0x50/+0x54, else +0x50 += dt. Move OnEnter clears the pause (and with +0x50 >= 0.2 sets +0x2a0 = 0x101), Move
  OnExit pauses and zeroes +0x50 unless the next state is the Corner, Corner OnEnter / OnExit pause / resume. The
  base OnExit 0x13dbd60 removes it (0x29ba570) unless the next state is a crawl state; ToJump/ToFall/ToStand/ToWallRun
  Local OnExits do not call it, so the paused tracker stays on the actor after those exits. Oracle
  wallcrawl_tracker_oracle 1M cases, 9.05M checks, 0 mismatches; 6/6 mutants caught.
- OnExit 0x13da330: base exit; then 0x13da720 unless the next state is a crawl state, WallCrawlEnter,
  WebYankEnviroCrawl, InteractWallCrawl, ProximityPickup, PlayScriptedAnim, Observe with data +0x24 == 3 or
  GeneratorChargeDrain with data +0x30 set. Then camera manager vf+0x50(0x16, 2, 0.4) and 0x3533ce0(mover, 1).
- 0x13da720 (leaving the crawl):
  - z bias 0; HeroPointerCache +0xa8 vf+0x58(0x4000).
  - With a HeroMoverManager, the exit velocity is built from the actor's row 1 (row 2 when the previous state was
    Perch): (0.5x, 0.5y - (1 + 0.5(1 - Sat(y + 1))), 0.5z). It goes through LiftFeet 0x350d190, 0x350d2f0 and
    0x350d030.
  - HMM +0xf38 = 2.0, 0x10baf90, event 0x6aeec73f.
  - Mover up (0, 1, 0) unless the next state is WebLineFire; mover +0x624 = 0; LODLimiter 0x339fb50(1).
- vf23 0x13da520 (message): aim yaw 0x3cb31d7d and pitch 0x3ecc7218 go to graph variables 0xb9381d66 and 0x9de5bef1
  (used by the states whose vf15 is the base's; not ported yet). The batch 0x13da5d0 calls vf20 and vf21 (empty).
- IK on 0x13db050, only when byte 0x99e6ed4 is set (it is, 1):
  - [cache+0x318] 0x325e780(chain, 0, 1, 0, 0.45, 0.45, 0) for chains 0x6c8e2082, 0x96811de1, 0xbb15a07f and 0xa8a6e397.
  - IKManager 0x3260310(0xbb15a07f / 0xa8a6e397, 0).
  - Adds WallCrawlCustomIKTargets (ported, `docs/re/ik.md` "Wall crawl targets"; hosted).
- IK off 0x13daa60: 0x325e720 for the four chains, [cache+0x310] 0x3260310(.., 1) for the two arm chains (the same
  IKManager: dev/abilities-ik5 has the arm flags 0 in the crawl, 1 after it), WallCrawlCustomIKTargets 0x29ba570(0).
- Move's and Idle's OnEnter snap the component (0x10201b0) to request +0x50 when |+0x50| > 1e-4 (xmm1 carries it).
- Not hosted: Perch's IK on 0x13db1c0 (WallCrawlPerchCustomIKTargets 0xb21db00 and the PerchToWallCrawl component
  0xb21dc00) and Corner's foot IK at the roof (batch A 0x13dd4f0, 0x13dece0, 0x13df640: the legs with locators
  0x1b8547c2 / 0xa0d49c6e fitted to the ground by 0x325f3f0, pelvis state 0x3260850).

HeroStateWallCrawlMove (0x1e0, vtable 0x5469078, ClassInfo 0xb25ac30), the crawl's clip and blend driver:

- Activation 0x13e8cd0: base activation, +0x188 = actor row 2, speed mode -1, phase/rate/max rate 1e30,
  +0x1c0 = -1.
- OnEnter 0x13e8d60: base OnEnter. Config block = the actor's override 0x1452f60 or GetHeroTraversalConfig
  + 0x90:
  - Mover_SetF5c8(+8, +0xc, +0x10 deg to rad); lean spring constants and ramp from +0x14..+0x28.
  - Tags [cache+0x2d8]+0x240 = 0x23 and [cache+0x98]+0x6c = 0x23a6c864.
  - Move clip: if layer 0 plays an instance without flag 4 and request +0x54 bit 4 is set, keep that clip and its
    variable 0xbcb74ebf. Otherwise flags bits 0-3 pick 0x3cea963b / 0x94ec17a6 / 0x80086153 / 0xd7391c3b, else
    the idle clip (0xd767df82 when byte 0x99e8375, else 0x428afc8e) unless it is already playing.
  - Then clips 0x13e9d90, WallCrawlSurfaceProbe 0xf5c050 and IK on.
  - WallCrawlCustomIKTargets 0x10201b0 when |request +0x50| > 1e-4.
  - vf27: if 0x1453e20(actor), mover +0x6f8.. = (0, 0.2, 0.1, 0.1, 0.1) and +0x1dc = 1.
- OnExit 0x13e9110: probe 0xf5c040, mover 0x3514cb0/0x3514c90 when +0x1dc, IK off unless the next state is Move or
  Idle, base OnExit.
- Message vf15 0x13e8ff0: speed mode 0x8011f4c8, clip 0xaed29f20, phase 0xa8ee1a0a, variable 0xbcb74ebf and rate
  rule 0xc6d5613e (the MoveLocal frame message), then clips and rate.
- Clips 0x13e9d90:
  - Speed variable 0xe2e03384 = table[speed mode] when the graph's index of its current value differs (layer 0
    restarted first when the clip changes).
  - When the clip or the variable changed: phase variable (unless 1e30), variable 0xbcb74ebf, request the clip,
    restart its instance.
- Rate 0x13e9760:
  - For the idle clip with rule 0, or rule 2: speed blend r from the mover speed (0 below 0.75, ramp to 1 at 1.25,
    1 + 0.8(s - 1.75) above 1.75), springed (-4, -16, 8) into +0x1b4, which is graph variable 0x16753237.
    Playback rate = clamp(s / (r < 1 ? r + 1 : 2r), 0.1, 1.5).
  - Rule 3: rate = clamp(s / max(layer length, 0.1), 0, +0x1a4).
  - Turn lean, unless the clip is one of the four strafe clips: the signed angle (degrees) between the last
    forward and the mover's +0x680, both projected onto the actor's up row. Springed with constants by whether it
    grows, then weight = clamp((1 - cos(pi Ramp(|lean|, lo, hi))) / 2, 1e-4, 0.9999), signed, into graph
    variable 0xf8d44865.
- Batch 0x13e92b0: refresh, +0x188 = actor row 2.

Oracle `wallcrawl_shared_oracle` (real vtable 0x5469078, every engine call recorded, NaN and threshold cases).

## Shared Idle (ported, `IdleShared*` in `port/wallcrawl/shared.cpp`)

HeroStateWallCrawlIdle (0x1f8, vtable 0x544e090, ClassInfo 0xb25aa00). Its request (data 0xb25aa7c, defaults
0x13e7b70) carries a world pose +0x54, a clip +0x94, a rate +0x98 (-1) and flags +0x9c (bit 0 snap, bit 1
blend 0, bit 2 position constraint). vf23 and vf27/vf28 are shared with three other crawl states.

- Activation 0x13e69e0: base activation; aim limits pi/2, pi, head limits [0x99c191c] 0.5236 and [0x99c1918]
  1.1345; idle clip 0x71907ee3, pending clip 0, pending end 1000, start pose identity, +0x1f4 = -1.
- OnEnter 0x13e6ab0:
  - Rate: the request's when >= 0. Otherwise picked from the first instance of AnimControllerComponent layers 0
    and 0x17. For clip 0x428afc8e its parameters 0xf8d44865 (|v| <= 1) and 0xa1eeb2b6 (within 0.1 of 0.5) must
    fit. Then from instance +0x3d0 (x >= 0, z < 0.5): 0.5 when z <= -0.5, else 0.75 if y <= z else 0.25.
    Otherwise 0. It goes to graph variable 0xa8ee1a0a.
  - The pending clip is requested unless layer 0 already plays it, falling back to the idle clip when the
    request does not resolve; with no pending clip the idle clip is requested.
  - Then the tags, probe on, snap frames = 3 with flag 0, start = Mul(pose, Inverse(wall matrix)), IK on.
  - WallCrawlCustomIKTargets 0x1020210(0) unless a request was made; 0x10201b0 when |+0x50| > 1e-4.
  - Flag 2: MoverConstraintPosition component at the actor position (0x28a42c0), handle +0x1a0, mover 0x3509a50.
  - HeroTraversalTracker +0x1bd = 0 (0xf327c0).
- OnExit 0x13e70a0: mover constraint 0, release +0x1a0, probe off. 0x1020210(0) unless the next state is Idle.
  IK off unless the next state is Move, Idle or ProwlerMinigameWallCrawl. Then base exit.
- vf15 = vf23 0x13e7210 (no 0x3674ba0):
  - Yaw 0x3cb31d7d, then pitch 0x3ecc7218; it stops at the first missing field.
  - Ramp(yaw, +-pi) -> 0xb9381d66, Ramp(pitch, +-pi/2) -> 0x9de5bef1.
  - 0x1459690 gives the head's share: the aim clamped to the head limits, minus Atan2(x, z) and NegElev of
    bone 0x78d9813a's position (0 without the bone, or within 0.01). Ramp of those -> 0x18f48f09 (yaw) and
    0x2be47be1 (pitch).
- Batch A 0x13e7a50 (dt * state +0x18):
  - vf27 0x13e73f0: when the pending clip plays and (phase * length > 1000, or graph +0xa0 bit 0 clear, or
    +0xa8 bit 0 set), request the idle clip (blend -1), clear pending, 0x1020210(1).
  - vf28 0x13e74d0, while snap frames are left: pose Mul(start, wall matrix) to 0x3513310, mover up = its row 1,
    HMM 0x10bb390(row 2, 1), MoverStandard_Move(0, row 2).
  - Otherwise: facing = mover +0x680, or the actor's row 2 made perpendicular to the mover up when |up.y| > 0.99.
    Displacement = graph root motion +0x54c through the actor's rows divided by its scale (+0x70..+0x78). With a
    pending clip, the 0xf31e30 sweep result is pulled in by MoveTowardsVec(0.25). vf29 0x13e7a20 =
    MoverStandard_Move(disp, facing, 1, 0).
- Batch B 0x13e7b00: vf20 refresh, vf21 empty.

Oracle `wallcrawl_shared_oracle <n> <seed> idle` (real vtable 0x544e090).

## HTM transitions (ported, `port/wallcrawl/transitions.cpp`, API `msm2/wallcrawl_transitions.h`)

The HeroTransitionManager slots the crawl states use to switch between each other. Each builds its request and
returns `[tm+0x50]` vf+0x50(classInfo, &req) (ToJump/ToFall consume buttons only after it returns true).
f50 below = the perch velocity (WallCrawlPerchToWallCrawlCustomIKTargets 0x1023b90) dotted with the actor's row
1 divided by its +0x74 scale ((0,1,0) without a transform, 0 for the scale when it is not > 0); Idle sums x + y,
Move y + x. The button window is now - TM +0xac8 while now is in [+0xac8, +0xad0], else 0.2.

- +0x530 Idle 0x1123360(rate, entity, pose, clip, any, constrain): false when `!(0.02 > +0x7d4)` without a pose
  or `any`. Request 0x13e7b70 (pose = identity 0xa019980, filled by the startup initialiser 0x294fa0), flags
  `constrain << 2`, pose given: copy and bit 0. +0x24 = EntityHandle(entity), +0x50 = f50.
- +0x538 Move 0x1123510(force, entity = 0): false when `!force && 0.04 >= +0x7d8`. Request 0x13e9380, +0x54 bit 4 =
  force. 0x13db530 stores pos and +0x6f0 in the space of the crawl entity (0x28a8970([cache+0x100]+0x88)) with
  its handle 0x34d2ae0, or unchanged without its transform. Unless WallCrawlTracker +0x50 >= 0.2 (or NaN):
  frame B = BasisFromDirY(mover up U, Norm(ref x U)), ref = actor row 0 when |P.U| >= 0.95 (P = platform up
  0x13dc6a0), else U x P. |P.U| >= (P.U >= 0 ? 0.25 : 0.85): StickWorldDirection with up = +-B.r1 (sign of P.U;
  +B.r1 when the camera row 2 faces P and B.r1 . row2 < -0.5), else 0x13edb70(actor, B, +0x7e0). A ready
  tracker may replace it (0xf31190; magnitude not > 0.04: false). Without force the start clip bits come from
  the direction against the actor rows: forward under cos 135 -> 1/2 (side right/left), under cos 50 -> 4/8.
  +0x50 = f50.
- +0x598 ToJump 0x1125ff0(force, jump): jump = arg or Pressed(0xd69724b0); zip = +0x802 bit 0 and Pressed
  (0x5f911068). Without force: false when MoveProcessorBodyWallCrawl +0x160 is not <= 0, +0x6f0 opposes the up
  (0x144eaf0: dot < 0, |dot| >= 0.85), +0x7c0 bit 5, neither button, or +0x6f0 is not across the up (0x144eba0:
  |dot| < 0.75, 0.85 for a negative dot). Request +0x24 = the crawl entity's handle; then Consume each pressed
  button unless SSM +0xe38.
- +0x5a0 ToFall 0x1126250(force, noGate, any): swing = +0x7d0 bit 18, perch = +0x7d0 & 0x50000. go = force, or
  mover +0x6dc < -0.07 without perch; | NoCrawlVolume(pos, mover +0x600) with MoveProcessorGroundWallCrawl.
  Gated (noGate 0): false when !go and the body +0x160 is not <= 0; go |= any; Pressed(zip) when swing, opposed
  or no +0x802 bit 0; a jump press counts only without perch and when opposed. Then swing: tm vf+0x3c0
  ((-0,-1,-0), SwingJumpData 0xaa782917 with gravity at +0x18/+0x1c, 0xff, 0), consume zip and jump. Perch:
  Enter request (0x13e14b0, 0x13e22e0 of pos and the normal +0x700 or the perch state's 0x13f0d50), type 3, zip
  1. Else the ToFall request with the crawl entity's handle.
- +0x5a8 ToStand 0x11266f0(&dir): false with +0x7ff bit 6. d = dir unless every |component| <= 1e-4 (then
  +0x700). WallCornerHunter ([cache+0x298]) records 0, 1, 7 (0xf58b20): valid +0x225, +0x214 >= 0.75, normal.y
  > 0, normal not across the up, best +0x11c . d. Then +0x20c <= 1.15 (NaN fails), max angle (hunter +0x2350
  deg) < +0x210, flags +0x220 bit 2, and AngleBetween(d, the negated normal projected off the hunter up
  +0x2344) <= pi/4. Request +0x24 = handle, +0x2c = 0x35361d0 of the record point +0x134.
- +0x520 FromWallRun 0x1123280(&point, &normal, handle, &dir), from the wall run (TryWallCrawlTransition 0x1427930
  and the wall run Idle): false with +0x7c0 bit 30, a no-crawl volume at the point (0x146ad80(&point, null)), or a
  WallRunShaftLane (0x145e650(pos)) whose config byte +0x1a is set. Request 0x14066b0: 0x13db530 of the point and
  the normal with the handle, then 0x13db7c0 puts dir in the space of EntityHandle_Resolve(+0x24) (raw without it).

Oracle `wallcrawl_transitions_oracle <n> <seed>`: the six originals with the request constructors, fills,
inverse, basis, cosine and direction tests real, every engine call recorded; 1M cases 0 mismatches. Mutations
data/scratch/perch-issue/mutate_transitions.py 82/113 (the misses are sum/product reorders visible only in NaN
payloads, branches the result does not depend on, and 1-ulp threshold edges).

## Corner (ported, `port/wallcrawl/corner.cpp`, API `msm2/wallcrawl_corner.h`; transition in `transitions.cpp`)

The anim-driven turn over an edge the crawl cannot bend across: around an outside wall corner, into an inside one,
or over a roof edge onto the top (`roof`), after which the driver hands over to the ground states.

- TM +0x560 0x1124820(&dir) (Move's Tm560): true at once when +0x568 (TransitionWallCrawlMountToRail 0x1125130)
  takes it. d = dir unless every |component| <= 1e-4 (then +0x700). WallCornerHunter records 0, 1, 7 (0xf58b20):
  a record is a roof top when it is not same-side, its second normal is not across world up (0x144eba0) with
  n.y > 0, and the corner volume 0x14541d0(point) is clear; any other record needs flag bit 9 (0x200). It needs
  room to stand, or (roof top) clearance[0] > 0. Best record by dir . d. Then dist <= 0.75 + 0.4, angle >
  hunter max degrees x pi/180, and AngleBetween(d, the normal (negated when same-side) projected off the hunter up)
  <= pi/4. A roof top uses its second normal for both surfaces and is refused while an interaction prompt is busy
  ([cache+0x1a0] +0x14a4 > 0). A moving edge entity (0x35357e0) maps the points and normals through its vf+0x50 /
  vf+0x58. Request 0x13dd7c0 (0x94 bytes): the crawl base fill 0x13db530, then point, normal, walk point, walk
  normal and the last clearance point in the entity's space, +0x90 inside (same-side), +0x91 TM +0x7ff bit 6 clear.
- Shared state (0x298, vtable 0x5468838, ClassInfo 0xb25a1d0): vf10 is the crawl base activation 0x13da0d0. OnEnter
  0x13dd150 runs the base OnEnter, the setup 0x13dd8e0, mover flags (+0x77c |= 0xa0, +0x154 |= 1), the ground
  processor's +0x778 = 1, graph variable 0x9ddabf5c, and requests the clip (events 0x7dcdc7db ground time and
  0x3bff28c9 end, 1e30 when absent). Setup: clip by kind (roof: [[cache+0x2a8]+0x50] ? 0x154b6e95 : 0xb7c4bc22, where cache +0x2a8 is Hero::Attitude,
  registered by its vf0 0xf09960, and +0x50 its level from 0xf09cf0: 0 relaxed, 1 or 2 from the combat timers and flags;
  inside: 0xe4f76b4f / 0x30b65490; outside: 0x8fca2511 / 0x5b8b1ace, right from graph variables 0x33655333 /
  0x0deb9e3f), the corner angle ramp into 0x9ddabf5c, then the target pose on the next surface from the clip's root
  motion over [0, end] and joint 0xbc899af4 at the clip start (0x28da300), and the rotation and translation the root
  motion leaves out. Batch A 0x13dd4f0: the motion 0x13deea0 (start pose x clip root, the left-out parts blended in
  over [0, blendEnd] and [lo, hi]) until a roof clip passes its ground time, then the crawl bit test (HeroMacroState
  [cache+0xa8] vf+0x60(0x4000), +0x4c & mask) sets leave; the clip speed (variable 0x16753237) toward the driver's
  target at 6/s. Batch B 0x13dd710: base refresh, then on leave 0x13da720 (leave the crawl, which clears the bit) and
  the mover restore 0x13de9f0.
- Driver CornerLocal (0x208, vtable 0x5468938, ClassInfo 0xb25a2d0): vf10 base activation 0x13dbb10, batch A
  0x13dfba0 (zip or jump pressed: speed 2 and graph rate 1.3; else 0x13e9420(stick +0x7d4, speed config): above
  the config's +0x20 (SpeedConfig slowMag) 1..2, below it a 5-key curve), batch B 0x13dfd10 = phase B 0x13dca40.
  CheckTransitions 0x13df990: done = clip ended (vf16 0x13dd460) or clip time > end; not roof: done -> TM +0x538
  Move, ended -> +0x530 Idle; roof: done -> +0x2a8 (3, 0x22) / +0xc8 / +0x70, ended -> +0x68. OnExit 0x13df890:
  tracker +0x58, camera, TM button window 0x113a490 (+0xac8 = now - 1.0, +0xad0 = now + 0.2), base OnExit.

Oracles: `wallcrawl_transitions_oracle` mode 6 (0x1124820 with its fills and the request), 1M cases 0 mismatches;
`wallcrawl_corner_oracle` (both halves, every function above with the setup and motion math real, NaN payloads
compared), 1M cases, 10.8M steps, 190,897 roof entries, 0 mismatches; the speed curve 0x13e9420 1M checks 0
mismatches.

## GTA host (`gta/plugin/src/msm2host/wallcrawl.{h,cpp}`, HostWallCrawl)

Facts the host needed, beyond the states above:
- State order on a transition (dev/wallcrawl-5): the driver's Move OnEnter 0x13e9ff0 returns before the shared
  Move OnEnter 0x13e8d60 starts, and it sends nothing inside (its 'HeroStateWallCrawlMoveAction' message is
  delivered after the driver's first motion, 0x13eb1f0). So the shared OnEnter runs the clips function 0x13e9d90
  with speed mode -1.
- Speed enum [0x9e9ba70]: i32 count +0xc (574 in v1.131), u32 array +0x20; 0x30bcfd0 is a linear search returning
  -1. Entries 0x16..0x19 = 0x93ecf2a, 0x588b006a, 0xfee3bf73, 0x25270fc4, the four values of graph tag
  0xe2e03384 in the class data; the crawl uses 0x17 slow, 0x18 fast, 0x19 boost. With speed mode -1 and the tag
  holding an enum value (the fall's OnEnter writes the same tag from its anim variable), the clips function
  writes table[-1], the word before the array (dumped by wallcrawl.spec wc_move_m spdtbl from -4).
- Graph calls: 0x28ce990 is the graph's SetTag and 0x28cc260 its tag read (GraphVarInt / GraphVarU on the speed
  tag); 0x28ceaf0 is SetVarInt; 0x28daca0(inst, hash, 1) pins a tag's current value on one instance (list at
  +0x370, at most 8), which the graph port does not have; 0x28db0d0 is the layer instance flag set.
- 0x425ee0 copies the graph's +0x538 RootMotion record (valid, quat +4, translation +0x14).
- Driver +0x118 is the HeroCameraManager (activation 0x119f2a0); Move's OnEnter always calls into it.
- Mover +0x6dc reads as a signed contact time (seconds on the ground, negative seconds off it; the run walk-offs
  record -0.0833 and landing needs > 0.01); ToFall 0x1126250 fires below -0.07.
- 0x348a940(dev, kMoveX, kMoveY, window, &mag, &ang): x, y = the two axes; ang = Atan2(x, y); mag =
  min(sqrt(max(y*y + x*x, 0)), 1).
- NextKeepsCrawl 0x13db430 (shared states) tests the shared classes (CrawlBase 0xb259ed0, Enter 0xb25a3d0, ...);
  NextIsCrawl 0x13dc880 (drivers) tests the Local classes (BaseLocal 0xb259fe0, EnterLocal 0xb25a4e0, ...).
- Peter's clips carry no 0x7eff416 event (Miles' carry 1), so Crawl ToJump's length is 1e30 for Peter.

## Wall grasp (ported, `port/wallcrawl/grasp.cpp`, API `msm2/wallcrawl_grasp.h`; exe oracle `wallcrawl_grasp_oracle`)

The air-to-wall plant that ends in a crawl (dev/peter_wallcrawl: swing jump at 223, crawl from 249). Air CheckTransitions step 22 calls the driver's
vf33 0x12ea880: false for type <= 2, type 0x33, or driver +0x36a; else HTM +0x668 (vf205, TransitionWallGrasp
0x112c300) with (a, 0, -0.9, 0), a = LinearStep(t, 0.1, 0.35) for types 0x12 and 0x3b, else -1.

TransitionWallGrasp(tm, a, p3, p4, p5) gates on tm+0x7c0 bit 27, the mover's contact (+0x1a8), a horizontal normal
(|n.y| > 0.3 rejects), tm+0x7d4/+0x760, move direction . horizontal normal <= p4, and speed: hspeed >= minH and
|vy| <= maxV (a < 0: 10 and 12; else s = clamp(a, 0.03, 1), minH = 10s, maxV = 20 - 8s). Then, in order: when
tm+0x802 bit 7, 0xf31110(cache+0x250, 1) and TransitionWallRun(0x101, -h); LedgeGrab(6, 0); without flags bit 7,
Fall(0, 0, null) and false unless flags bit 0; the ModifyWallStick 0xae918a0 / 0xb0e430 refusal; request 0xb24be40:
+0x24 entity, +0x2c point (contact.x, tm+0x714, contact.z) in entity space, +0x38 normal, +0x44 p5, +0x45 0,
+0x46 = !cache+0x1c0, +0x48 flags.

HeroStateWallGrasp (shared, vtable 0x545b7d0). OnEnter 0x133fb70 copies the request, builds the entity rows
(0x13402c0; 0x13418b0, a NaN scale gives 0) and transforms (0x1340660), [cache+0xa8] vf+0x50(0x20000), graph request
0x2eb2f752 with var 0xddb2b88c = 0.5, mover +0x77c |= 0xa0 (0x119e1c0), facing rates (-8, -15, 4pi), +0x1c0 actor
forward, +0x1d8 = max(hspeed, 8), effect 0xaa3f038b. Batch 0x1340c30 (from 0x13400d0, dt x processor +0x18):
transforms; contact tests 0x1340900, three 0.4 m spheres 0.6 m along forward (or -n when +0x1de), at
+-0.15 right / 1.75 m up and center / 1.25 m, +0x1dd = all three hit; clips: clip 0 with (1dd || 1df) requests
0xc98bffd8 (clip 1), clip 1 with 1dd and 0x28cb900(graph, 0.05, 0) requests 0x2773babe (clip 2); MoveTowardsVec(pos,
point + 0.4n, speed, dt) then HeroState_Move(disp, facing -n); feet reach (mgr+0xd98 x 0.65 x n); 0xf2b370(cache+0x140,
0.5n). The facing turn onto the wall comes from that Move and the mover's facing spring.

HeroStateWallGraspLocal (vtable 0x545b8d0). OnEnter 0x1340f70: camera request, 0xf640c0(hunter, -n) (the writer of
the wall probe's wantedOverride +0x24d4), tm+0x9c = 0.4, GroundFinder (n, 6). CheckTransitions 0x13411d0: hold 0.1,
fallT = FallDelay (with 1a4: hold = max(melee + 0.05, 0.1), fallT = hold or max(fromDodge, melee) by flags & 0x280);
stick > 0.1 picks crawl (dot(stick, n) > 0.7 cancels, else t > 0.65). Order: LedgeGrab(0, 0) after JumpDelay;
WallRun(0x80); after MeleeDelay +0x1c0, +0x1f8, +0x170(0.2), +0x260(0, 1); crawl: +0x508(0xad8ebbfe, 0.24) (HTM vf161
0x1122a00: 0xf5fd80 surface, then +0x500 TransitionEnter); after JumpDelay +0x2c8(n) or +0x158(n, 0x23, min(t, 0.2));
buttons 0x775e96e1 / 0x2221b6d3 force a fall, 0x5f911068 falls at once; fall past FallDelay or a press, or past hold
without hands, with velocity n x (hands ? 3 : -0.1), y - 0.01, anim hands ? 0xdca030dd : 0.

The oracle runs all five functions in the exe with their callees patched to recorders (1M random cases, 0 mismatches).

The swing's grasp, HTM vf206 0x112c7e0(tm, &vel, hit) (SwingExit step 4, when the swing collider's wall plant rays
0x1466b70 give a wall normal and the horizontal speed is over 5): the contact (+0x1a8) and +0x7c0 bit 27 as
0x112c300, the hit's normal within 0.3 of vertical, NegElevation(vel) at least -20 degrees, the horizontal directions
of the flattened normal and vel at most -0.96 apart; then TM +0x5c8(0x101, -n, 0, 0), a fall unless the contact
flags have bit 9 (bit 0 still graspable), and the request with point (contact.x, tm +0x714, contact.z), the hit's
normal, +0x44 left at the constructor's 1, no ModifyWallStick test. Ported in port/wallcrawl/grasp.cpp
(TransitionSwingWallGrasp; wallcrawl_grasp_oracle mode 5). No call returns true in either test set (testset.1004-0159
swing_walls: 3 calls, all false).

Host: HostWallCrawl State::Grasp. The air drivers' Vf33 calls AirHooks::wallGrasp -> HostWallCrawl::airGrasp on the
hero mover's body contact (GTA map hits report flags 0x6bf, so bit 7 is set and the fall branch is not reached;
vehicles are not grasped). The grasp's TransitionWallRun and TransitionLedgeGrab go to the host's wall run and ledge
grab. The two OnEnters and OnExits are host code: the request fields, identity entity rows, the wall hunter's
wantedOverride (-n, cleared on exit), TM +0x9c 0.4, HeroMacroState 0x20000, clip 0x2eb2f752 with the clip variable
0.5, mover +0x77c 0xa0, facing rates (-8, -15, 4pi), forward and approach speed. HeroState_Move 0x119e880 passes turn 0
and snap 0 to MoverStandard_Move. The contact tests are World::overlap spheres, read by the next batch. CrawlEnter
runs TransitionEnter with StateIsA(0xb24be40) true (type 5), then Enter, Move. The attacks, perch and wall jumps
decline. WallGraspConfig comes from the TSWC0005 snapshot (dev/ground_jump's HeroTraversalConfig dump: 1.0, 0.2, 0.2,
0.5). Box world (wallcrawl_host): a 12 m/s flight 20 degrees off square is held 0.4 m off the face, turned square,
for 20 frames, then Enter, Move and the climb to the roof. The swing's 0x112c7e0 runs from the swing host's SwingExit
(Ported::WallGrasp -> HostWallCrawl::swingGrasp; the collider's wall plant rays now run when the hero mover's +0x1a8 is
set, as MSM2's); wallcrawl_host: the same contact at 12 m/s 10 degrees off square, held, then the climb.

## Crawl body (MoveProcessorBodyWallCrawl casts; `port/mover/body.cpp`, cylinder `port/coll/cylinder.cpp`)

The crawl body (vf0 0x1530980; shapes {low 0.3, high 0.8 on walls / 1.8, radius 0.75}, blended from {0.3, 0.5, 0.1}
for the first 0.5 s) casts its shapes along the move with the crawl casts 0x2c008f0 (sync, -> 0x2bf0df0) and
0x2c00890 (async, -> 0x2bee810 -> 0x2bed220), not the capsule casts: both build an hknpCylinderShape with
0x4a6def0(buffer, a - a, b - a, radius, 16 vertices, convex radius 0.015 (.rdata 0x532f098)) where the capsule
casts build an hknpCapsuleShape (0x4a6bf20), and cast it from a to a + move through the same 0x2beeb30. The axis
a-b runs along the mover's up (the face normal) from 0.3 to 0.8 m off the face, so the shape is a flat disc of
radius 0.75 parallel to the face: it never reaches the face's own plane, slides over the seams between the coplanar
pieces a face is built of, and stops on geometry rising off the face (a pilaster). This is why MSM2's crawl body
had no hit in any of the 501 recorded crawl Move frames. The corner pull 0x15317d0's limit 0.75 * 0.9 / cos(22.5 deg)
is the 16-gon's inscribed radius.

hknpCylinderShape 0x4a6d320: n clamped to 2..64; axis = (b - a) by rsqrtps and one Newton step; half = |b - a| / 2;
perpendicular (-y, x, 0) / |(x, y)| when x^2 + y^2 > x^2 + z^2 (integer compare), else (-z, 0, x) / |(x, z)|;
bitangent = cross(axis, p) * k; convex radius cr = min(min(convex radius, half), radius) at +0x20; vertex i of ring
0 at (-(half - cr), cos(t) (radius - cr), sin(t) (radius - cr)) in that basis about the centre, ring 1 the same at
+(half - cr), t = i * 2pi / n, with hkMath sin 0x4784e90 / cos 0x4784c20; the 2n vertices at the +0x40 array.
Exe oracle cylinder_oracle (tests/coll): 200,000 random shapes (vertices and convex radius) and 2 x 202,079 sin / cos
values, 1,004,158 checks, 0 mismatches.

The request's vf14 0x1531170 ORs 0x200 into the request mask (and raises the hit limit to 0x40). The mask is the low
11 bits of the query filter info (0x2bf69e0); InsomniacCollisionFilter's test 0x2bd83c0 collides when the other
side's flags & mask != 0, so the bit widens the query to crawlable surfaces; it filters nothing out.

## Not ported yet

ToZip (0x188, 0x546a6c8, requested only by TM +0x450 0x111fcb0, the web/wingsuit tunnel transition, through
[cache+0x258]'s tunnel target 0x1148a40: Los Santos has no WebTunnel actors, docs/re/abilities/web-wings.md, so the
request is unreachable; not ported). MoveProcessorGroundStandard (parent; a STAND-IN on the host).
Corner is hosted (State::Corner; Move's TM +0x560 runs TransitionCorner, the roof's ground exits are the host's
ground; joint 0xbc899af4 'sync' at the clip start is SwingAnim::jointPosition on the probe instance, from the baked
joint tracks; the attitude is relaxed, as the host has no MSM2 combat). Past the roof clip's ground time, batch A leaves the
crawl once while HeroMacroState bit 0x4000 is set (vf+0x60; LeaveCrawl clears it); the host answers from its macro bits.
WallRunToWallCrawl is hosted on the crawl side: HostWallCrawl::requestFromWallRun runs TransitionFromWallRun 0x1123280
and enterFromWallRun both activations, OnEnters and batches (State::FromWallRun, which hands over to Move or Idle);
the wall run's TryWallCrawlTransition 0x1427930 does not call it yet (HostWallRun's LedgeCheck is false). On the host
0x3673dc0 is false (the state ends at its clip's 0x3bff28c9 event) and the capsule and entry capsule lift calls are
no-ops. WallCrawlToWallRun is hosted: Move's TransitionWallRun 0x1127070 (HostWallRun::requestFromCrawl through WallCrawlHost), both halves in
HostWallCrawl State::ToWallRun, the re-entry into HostWallRun, the probe basis of phase 3 (HostWallCrawl::wallBasis);
its TM +0x5f0 TryTopMount 0x11295d0, +0x5f8 TransitionWallRunToLedge 0x1129840 and +0x630 TransitionAnimToWallRun
0x112b2b0 go to HostWallRun (crawlTopMount / crawlToLedge / crawlAnimToWallRun, then enterFromCrawl after the crawl's
OnExit; TryTopMount's over-ledge jump and mount through its WallRunHost). +0x7a0 0x11319b0 is the combat
choreography (B with a partner of HeroCombatChoreoManager [cache+0x158], which writes itself there in 0xf88532;
0xf8a440 / 0xf8a090 / 0xfb3fb0 find the partner, vf245 +0x7a8 requests the choreo state): no MSM2 combat on the host,
so it declines as the wall run's does. All 22 ToWallRun clips of the hero graph have the window event 0x3bff28c9 at
0.667 s and the blend event 0xafea2dde at 0.366 s, so the state leaves at its blend (re-entry or the forced fall)
before the four slots are asked; wallcrawl_host reaches them by refusing both (each slot offered every frame from the
window with the face's normal, up, 8 / 5, and each taken leaves through the host).

Exits the host still declines, by TM slot (vtable 0x542ebe0): +0x4c8 0x1121ef0 dispatches on the interaction
prompt (HeroPointerCache +0x1a0, 0x10f79f0): type 0x10 goes to +0x518 0x1123160, which requests
HeroStateWallCrawlPerch (0xb25b030, shared vtable 0x54693f0: OnEnter 0x13ef880, OnExit 0x13efbc0), the stealth perch
on a prompt entity (TM::WarpToWallPerch 0x113fe60 is the warp entry). A roof edge is Corner (+0x560), from Move.
ToStand (Crawl_To_Floor) is the other end: its
records must have +0x225 set, an edge found by the ray on the hero's up side, which is a concave corner (the floor
below a wall), never a roof edge. Crawl exits in the test set and dev sessions (harness/states.py): ToJump 82,
ToWallRun 45, Perch 6 from Idle and 2 from Enter, ToFall 3, Corner 2, ToStand 0.

## WallCrawlSurfaceProbe (0xb1f4ab0, 0xe0 bytes; ported, port/wallcrawl/surfaceprobe.cpp)

The bend over an edge. Batch update 0xf5bdf0 per component (skipped unless +0x25 bit 0 set and bit 1 clear):
0xf5c940 picks WallCornerHunter record 0 or 4 (0xf58b20): edges from the up-side ray (+0x225) first, then the nearer
(+0x20c, record 0 on a tie). It sets +0xd8 concave (the record's +0x225), +0xd9 record 0, +0xda an edge, and places
a = point - 0.75 dir and b = point + 0.75 fwd (0.75 is .data 0x99c187c) with normals hunter +0x2344 and the
record's next-surface normal (swapped for record 4), +0x6c = Norm(previous edge point - a), +0x90 = point.
0xf5c060 (only with +0xdb on, switched by the crawl states through 0xf5c050 / 0xf5c040, and +0xda): unless the hero
is nearer b or past a along +0x6c, the edge is dropped. Else the edge axis c = nA x (b - a off nA), the direction
from the edge to b turned -90 degrees about c, the bend centre 0x30d52c0 (line through a along nA meets the line
through b along that direction; unwritten when parallel or skew), the hero's angle around it as a fraction f of the
angle between the surfaces (LinearStep), +0x9c/+0xa8/+0xb4 the point, normal and direction on the bend, and the
target +0xc4 = (f <= 0.5 ? ramp(f, 0, 0.5) : 1 - ramp(f, 0.5, 1)) x angle, negated at a concave edge; f = 1 drops
the edge. Then SpringStep on the angle in degrees (-4.5, -40, 2040, dt x +0x18) toward the target (0 without an
edge), and graph variable 0xa1eeb2b6 = clamp((angle + pi/2) / pi, 0, 1) through 0x28cebc0. Nothing else reads the
component (its getters 0xf5c880 / 0xf5c8e0 have no callers). Exe oracle wallcrawl_surfaceprobe_oracle: 200,000
cases, 2.5M chained frames (1.26M on a bend), 0 mismatches. On the host it runs after hunter phase 3 (frame place
not recorded); in wallcrawl_host the variable reaches 0.707 at the roof edge (Peter's graph reads it 3 times).

## Turning around: the graph facing request 0x28c8f30

A Move re-entered with the stick past 135 degrees of the facing (TransitionMove flags bits 0/1, clips
Crawl_180_Left 0x3cea963b / 0x94ec17a6) turns only through the forced facing, which is 0x28c8f30's answer
(Move 0x13eb1f0: Move itself keeps moveDir and faceDir when they are more than 138.6 degrees apart). The crawl asks
with {dir, 100000, 0, 1e30, ahead, 0, 1}. 0x28c8f30 is ported (port/anim/facing.cpp, msm2/anim_facing.h): the
target is projected off the actor's up; when the clip's remaining root rotation (0x28cbf10: layer 0 root motion
from the previous clip time to f14; 0x28ccbe0 with graph +0x48 bit 1) turns by more than 0.001 rad, the forward is
turned by this frame's root rotation (graph +0x53c) scaled by angle-to-target / remaining angle, so the 180 clip's
own rotation lands the hero on the target. Exe oracle tests/facing (facing_oracle): 1,000,000 cases 0 mismatches.
The host crawl uses it (graph +0x48 bit 1 as Idle leaves it, Graph::flags48), and wallcrawl_host's third climb turns around and leaves at the floor
through ToStand.
