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
| ToWallRunLocal | 0x220 | 0x140dc10 | 0x140dca0 | 0x1414280 | 0x140deb0 | |
| WallRunToWallCrawlLocal | 0x1e8 | 0x14077d0 | 0x1407820 | 0x13dbd60 | 0x13dbf30 | |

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
   RotateToward with the mover rates (+0x5c8..+0x5d0) times (float)clock dt (.data 0xc10e6a0) times +0x18.
   0x10bb390 stores it in [cache+0xf0]+0xeac; faceDir/moveDir are stored back in frame coordinates.

Evidence: `wallcrawl_move_oracle` runs the original 0x13eb1f0 with the real helpers and math leaves, every engine call
patched to a recorder. 1,000,000 random cases, 6.45M engine calls (stick steer 473k, camera steer 213k across the
three modes, forced facing 187k, random nudges 3.8k, tracker steers 300k, reversed 102k), whole driver + ordered call
log compared: 0 mismatches. 13 of 15 mutations caught; the two missed only change exact-zero dot products.

## Not ported yet

Move batch A wrapper 0x13ee5e0 (vf28 0x13ec700, vf29 0x13ec820, message), phase B 0x13dca40, Move OnEnter/
CheckTransitions/OnExit, base motion 0x13dbf30 (Idle/Perch/Corner), the other states, TransitionWallCrawlEnter,
WallRunToWallCrawl/WallCrawlToWallRun, MoveProcessorGroundWallCrawl, and 0x144e4f0 (StickAt: StickDirection of
CameraBasis(cam, up, realign) at SnapAngle(ang, 1.05, 4, 0)) for the host.
