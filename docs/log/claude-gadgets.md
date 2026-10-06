# claude-gadgets log

Owner: claude-gadgets (Claude), worktree data/worktrees/claude-gadgets (branch claude-gadgets), scratch
data/scratch/claude-gadgets. Workstream: Phase 1 step 4 (AGENTS.md): MSM2's web shooter attacks, gadgets and Peter's
abilities as MSM2 runs them, against GTA peds.

## Handoff

(kept current at the end of each entry)

In (main be025f528): the web strike from the air and the ground (Y): HeroStateWebLineFire -> HeroStateTraversalStrikeFlight
(or HeroStateWebRushToMelee) -> HeroStateMeleeSynced on GTA peds; the flight moves with MSM2's rush motion; the line's
far end sits on the ped's bounds centre and follows it. Videos: Mac ~/Desktop/trevorswing-videos/gadgets/.
STAND-INs left: HeroRangedTargetCollider / Processor (target pick, ~17 KB: 0x10d1ce0 / 0x10d1e90 / 0x10d83b0 batches);
the strike cameras (FollowController mode 0xb module 0xf798d0 / 0xf79c10 and the target focus 0xf79810 are not ported:
the camera chases the flight).
Next: the RB web shooter. MSM2's path: every state's TM +0x688 0x112d0b0 (HeroWeaponManagerLocal [cache+0xd8],
Weapon::WeaponManagerBase) -> TM +0x690 HeroStateStationaryFire / +0x698 HeroStateAirFire, the weapon state machine
(HeroWeaponStateIdleReady / Firing / Cinematic), WeaponWebShooter (WeaponBase, 137 vfuncs) and ShotWebShooter /
ShotMotionWebShooter (ShotBase). Coverage take dev/gadgets-weap1 (754 count hooks, data/scratch/claude-gadgets/
take/weapons.spec; 566 called, bots' weapons included): data/scratch/claude-gadgets/weap1_calls.txt.
The MSM2 ground take dev/gadgets-ground1 has no strike (Peter faced a wall).

## 10-06 18:20 Recon: MSM2's bindings, the save's kit, the entry points

- Bindings (the host's HeroButtonCache, data/gta/tuning/buttons.tbc, Xbox names): Y kWebStrike 0x775e96e1 (press) and
  kWebYankBot 0xb513d2d6 (same button), RB kUseGadget 0x9d43c80f / kGadgetMode 0x7c2bc4e7, RB + X/Y/B/A
  kUseGadgetSquare/Triangle/Circle/Cross, LB kAbilityMode 0x20198eae (+ A/X/Y/B kSlottedAbility1..4) and kParry, LB+RB
  kWebYankSpecial, LT / RT kWebYankLeft / Right, D-pad down kHeal, D-pad right kNextAbiliityPowerSet, LS+RS
  kSpiderAssault / kRageMode, B+Y kActiveFinisher. HeroGadgetConfig QuickSelectData: ButtonHoldTime 0.267,
  MaxButtonTapHoldTime 0.25.
- Save peter_motorpool (slot1-autosave section 0x65f6fa6e, ids resolved by crc64 path): gadgets X Web Grabber
  (wpn_websnatch), Y Spider Rockets, B Sonic Burst, A Ricochet Web; web shooter wpn_web_shooter (held slot 1);
  Peter's (kCharacter1) slotted abilities A TentacleYank, X AntiVenomBomb, Y SymbioteStrike, B SpikeBall.
- Web shooter config (wpn_web_shooter_weapon): 3 charges (MaxCharge 3), recharge 1/s after 2 s, charged shot (Web
  Blast, StatusAmount 80/100, kSuperFlyBack, WallStickDistance 2.5) after 0.5-0.6 s hold, shot 60 m/s, range 200,
  StatusAmount 10 (kWebImpact), alternating hands (igLoc_webShooter_R / L).
- Y chain (static): every hero state's TM +0x260 0x110c8a0 (TransitionWebLineFire: kWebStrike press, the target from
  the WAM context, held bot -> ThrowHeldBot, yank kind 0x5b -> TM +0x268) requests HeroStateWebLineFire
  (ClassInfo 0xb23f190); its Local CheckTransitions 0x128a460 runs the WAM query 0xfc7740(picker, q, 1, 2, target,
  0x20, 0) and TM +0x168 (WebStrikeIntro -> HeroStateWebRushToMelee) or TM +0x268 (web yank).

## 10-06 18:30-19:00 MSM2 references (msm2b, peter_motorpool) and TransitionWebLineFire

- Driver data/scratch/claude-gadgets/gfight.py (live pad on the recording's own rec.bin, as claude-wam-targets'
  fight.py), wrapper take.py (msm2b lock, boot, specs, video capture, unlock). Specs: state.spec, claude-wam-targets'
  nav specs, take/probe.spec (pre-regs hooks on every overridden vfunc of the web shooter / gadget / ability / status
  classes, the TM web transitions) and take/probe_bot.spec. Timeline reader timeline.py.
- dev/gadgets-1 (video): from the perch to the roof hunter's wall. RB taps in a jump: HeroStateAirFire +
  HeroWeaponStateFiring, three ShotWebShooter fired (3831, 3845, 3859); gadgets: Web Grabber (X) and Spider Rockets
  (Y) HeroStateStationaryFire + HeroWeaponStateFiring + WeaponWebSnatch / SpiderRockets vf130 then the shot; Sonic
  Burst (B) in the air HeroStateAirFire; Ricochet Web (A) StationaryFire and ten ricochet ShotWebShooter hops; LB+A
  HeroStateTentacleYank (6628), LB+B SpikeBall: HeroStateMeleeUnsynced (6166). Y on the ground with the hunter on
  the roof (no line of sight): TM +0x260 ran every frame, nothing requested.
- dev/gadgets-2 (video): Y in a jump toward the roof hunter at 4487: HeroStateWebLineFire (31 frames, Local vf12
  0x128a460 every frame), HeroStateTraversalStrikeFlight (the HeroStateWebRushToMeleeLocal subclass, 10 frames), TM
  +0x4f8 -> TM +0x168 -> HeroStateMeleeSynced with the move's damage packet (4528). The ground approach in this take
  got stuck (no other action reached an enemy).
- Port: HTM +0x260 0x110c8a0 TransitionWebLineFire (port/state/web_line_fire_tm.cpp, msm2/web_line_fire.h), from the
  disassembly. state_web_line_fire_tm_oracle (original next to the port, every callee a logging stub except the data
  constructors, Normalize and 0x1288270): 1,000,000 cases, 3,000,000 checks, 0 mismatches (392,899 true, 315,993
  HeroStateWebLineFire and 42,764 HeroStateThrowHeldBot requests). Found by it: two unordered compares (mover +0x6dc
  vcomiss / cmovb, 0x1288270's vcomiss / jae). A WebStrikeTarget that refuses the target makes MSM2 read the
  PropCarryableBody of a null actor (the port throws there).
- The target comes from the HeroRangedTargetCollider [cache+0x128] (0x10481a0: types 2 then 1, its 25 slots +0xba88)
  over the HeroRangedTargetProcessor [cache+0x138] (0x10040 bytes, update 0x10e5eb0 / 0x10e3bd0): not ported.

## 10-06 19:00-19:23 HeroStateWebLineFire's processor

- Port: port/state/web_line_fire.cpp, msm2/state_web_line_fire.h: vf10 0x1286630, OnEnter 0x1286710, OnExit
  0x1286c20, the TargetAction / YankReaction messages (vf15 0x1286e00), the update 0x12897d0 with vf21 (fire clip,
  rate), vf22 (target position / heading), vf23 (the vertical plan), vf24 (the motion), vf25 (facing), 0x1288610
  (motion record), 0x1288cd0 (blocked target / sweep stop), 0x1289d40, 0x1289350 (line events: the hero's and the
  target's messages and the target's reaction packet, kind 0xf strike / 0x20 pull), 0x1288f40 (attach clip),
  0x12888b0 (the two side sweeps), 0x1289270, 0x1288350 (the WebLineEventManager on the target), 0x1287ff0 (pull
  clip), 0x1289db0 (yank location). Every MSM2 call is a WebLineFireEngine virtual.
- state_web_line_fire_oracle (originals through the real vtable 0x544e648, ~110 logging stubs): 3,000,000 cases,
  12,000,000 checks, 0 mismatches; with equal-value boundary sampling 300,000 cases 0 mismatches; mutants 6/6
  caught (data/scratch/claude-gadgets/mut_wlf.sh). Oracle lesson: 0x1032d80 writes a Vec3 (the decompile's 48-byte
  local overlapped the xmm7 save slot: the stub's 0x30-byte write clobbered the caller's dt).

## 10-06 19:25-19:58 HeroStateWebLineFireLocal (the web strike's driver)

- Port: port/state/web_line_fire_local.cpp, msm2/state_web_line_fire_local.h (0x1e8 bytes): InitDriver 0x1289f50,
  OnEnter 0x1289fe0, CheckTransitions 0x128a460 (vf12: the strike switch over +0x1d0, TM +0x260 refire, +0x4e0
  forced zip, +0x4f0 air web strike, +0x268 web yank, +0x168 / +0x1a0 / +0x4e8 ground strike, +0x2f8 line target,
  +0xc8 / +0xf8, the transition window), OnExit 0x128aed0, batch A 0x128bec0, batch B 0x128b170, the line events
  0x128bad0 / 0x128bab0 / 0x128ba90, YankButton 0x128c250, YankKind 0x128cde0, StrikePause 0x128b430, StrikeCamera
  0x128bb20, TargetReached 0x128b720, Retarget 0x128c580. Every MSM2 call is a WebLineFireLocalEngine virtual.
- state_web_line_fire_local_oracle (originals 0x1289f50 / 0x1289fe0 / 0x128a460 / 0x128aed0 / 0x128bec0 /
  0x128b170, ~95 logging stubs, local +0x48 linked to the processor): 3,000,000 cases, 15,000,000 checks, 0
  mismatches (247,472 CheckTransitions true). Boundary-equal sampling (strike mode 5's attach + 0.0334 s, the
  target's height = hero - cfg +0x6d8, Retarget's 1.4 m off-line and end-of-line geometry, aim 0.8 / own aim).
  Mutants 7/7 caught (data/scratch/claude-gadgets/mut_wlfl.sh).
- Found by the oracle: thirteen unordered compares (vcomiss jb / jbe / jae, vucomiss jne) where a plain C++ compare
  takes the other branch on NaN, e.g. Retarget's `!(proj > len)`, strike mode 3 `gt >= cfg+0xa78`, strike mode 5's
  attach time `!(a >= 0)` falls back to the line time.
- Next: HeroStateTraversalStrikeFlight (TSF, the air web strike MSM2 ran in dev/gadgets-2; the subclass of
  HeroStateWebRushToMelee). It uses the rush OnEnter 0x128f2f0, OnExit 0x128fa30, 0x128fd80 after 0.3 s, the rush
  batch B 0x1292ae0, the rush Local's OnEnter 0x1294780 / CheckTransitions 0x1294950 / 0x1294810 / 0x1295220, ~16.6
  KB with callees. The rush motion (0x1291670 / 0x1291e60 / 0x1293170 / 0x12939e0) is only the ground strike's.

## 10-06 20:00-20:45 HeroStateTraversalStrikeFlight (the air web strike's flight) and its Local

- Port: port/state/traversal_strike.cpp, msm2/state_traversal_strike.h (processor 0x490 bytes, Local 0x150): TSF
  OnEnter 0x13c37d0 over the HeroStateWebRushToMelee OnEnter 0x128f2f0 (start / target events, the strike's damage
  packet and impulse, StartClip 0x1290730 (the pitch tag kPitchUp..kPitchDown and the move's clip), Ranges 0x1290a70
  (WAM WebStrikeIntro +0x30 / +0x34 or the follow move's 'sync' offset), Track 0x1293f30, Steer 0x1292260, Plan
  0x1290ca0 (speeds by distance from HeroMeleeConfig +0xaa0 / +0xb08 / +0xb70, the duration, the arc, the
  HeroWebStrikeTargetEvent), Arrive 0x12943b0 (the arrival time quadratic)), OnExit 0x13c38e0 / 0x128fa30, batch A
  0x13c39e0 (vf20 0x13c3960 -> 0x128fd80: the clip rate after 0.3 s), batch B 0x13c3ab0 = 0x1292ae0 (platforms, stuck
  timer, the 12 side sweeps 0x12912e0, descent sweeps, whoosh); Local OnEnter 0x1294780, CheckTransitions 0x1294950
  (TM +0x6f8 / +0x700 / +0x668 / +0xc8 / +0x140 / +0x788 / +0xf8, TM +0x4f8 to the melee move when the hero is in the
  WebStrikeIntro range of the strike point, else the fall: TM +0xb0 / +0x68), OnExit 0x13c3c10 / 0x1294810. The
  ground rush's motion (0x1291670 / 0x1291e60 / 0x1293170 / 0x12939e0) is not reached by TSF.
- state_traversal_strike_oracle (originals through the real vtables 0x5466c98 / 0x5466d78, the math library real,
  ~95 logging stubs; compares the state bytes, messages, the mover / cache objects / impulse it writes and the
  calls): 1,000,000 cases, 10,000,000 checks, 0 mismatches. Mutants: 10/10 caught (data/scratch/claude-gadgets/
  mut_tsf.sh); three first-round mutants were equivalent (Steer only runs with dt 0 in TSF, so its turn rate limit
  never applies; NaN cases the following code maps to the same value).
- Port: HTM +0x4f0 0x1122670 TransitionTraversalStrike (WAM query (1, 2, target, 0x20), the TSF data: target handle,
  the move, the WebLineFire component's +0x1d9 bit 5; requests 0xb258580) and +0x4f8 0x11227d0 TransitionStrikeMelee
  (the follow move when the strike point is within the range, 3 m when negative, its first target unless that target
  has neither the 0x33d9820 flag, the collision entry's +0xb5 nor TargetData +0x4c bit 29; TM +0x168),
  port/state/traversal_strike_tm.cpp. state_traversal_strike_tm_oracle: 300,000 cases, 600,000 checks, 0 mismatches;
  mutants 4/4 (one more was equivalent: the query block's count is always 0 after 0xfc5590).


## 10-06 20:45-22:45 The air web strike in GTA

- Host: gta/plugin/src/msm2host/webstrike.h/.cpp (HostWebStrike): TM +0x260 from the air states' CheckTransitions
  (Air Result::WebStrike), the WLF processor and Local, TM +0x4f0, the TSF processor and Local, TM +0x4f8 -> TM
  +0x168 (Ported's melee transition: HeroStateMeleeSynced), the strike's web line through the kick web drawer.
  Ported routes the line events (0xc2b52c3b / 0x430d2232) and the line batch to it.
- HostWam: the full HeroMeleeConfig image (0xf88 bytes from dev/gadgets-cfg, gta/plugin/tools/wam_config.py ->
  data/gta/tuning/hero_meleeconfig.bin; the old 0x740 wam_meleecfg.bin cut off +0x840..+0xbe0, which the flight's
  speeds read). The ranged target picks 2 / 3 / 9 (port/wamtarget, target_oracle 1M cases 0 mismatches).
  WAMDoesDriverExistNode 0xfd7ab0 and its bind 0xfcfcb0 (wam_nodes_oracle: bind 24 cases, handler 320 cases, 0
  mismatches; a swapped slot mutant caught 24/24). Before the bind the node's True/False slots were 0, so the strike's
  follow-up graph (WebStrikeIntro -> DoesDriverExist -> TargetLocationType -> TraversalStrikeGround) gave no move
  and TM +0x4f8 never fired.
- Host answers for what the host has not (wam.cpp): HeroStealthTakedownEvent / HeroTraversalStrikeTakedownEvent (no
  listener), 0x8b5090 false, the traversal strike tracker end 0x10f8770, the takedown component 0x10f87d0 / 0x10f83c0
  (no-ops), the involved attack 0x10b96b0 / 0x10b6b60 (only the manager's +0x140 bit 0).
- GTA (gta5, session strike20, data/scratch/claude-gadgets/strikedemo.py strike_ped10: jump, Y, a ped 10 m ahead):
  web_line_fire (websling_strike, 26 frames) -> traversal_strike_flight (traversalstrike_intro, 17 frames, 9 m) ->
  melee_synced (traversalstrike_ground, the ped knocked down) -> idle; no fatal. The ped got up after (GTA's damage
  rule, not this branch). Side by side with MSM2 dev/gadgets-2 (video 24.9 s): the line fire and the hit line up
  within a few frames.

## 10-06 22:55 - 10-07 00:30 Ground web strike, the flight's real motion, the strike line on the ped

- Port: HeroStateWebRushToMelee (the ground web strike) and TM +0x198 0x110a0c0 TransitionWebRushToMelee: batch A
  0x128fee0 (the side sweeps' vault 0x1291670, Steer, the replan 0x1291e60, the motion 0x1293170 with
  MoverStandard_Move, the target's warning 0x12939e0), batch B 0x1290030, Local CheckTransitions with vf20 0x1295390
  (kJump), OnExit 0x1294810, batch 0x12955c0 (vf19 / vf21 camera). state_traversal_strike_oracle (15 entries) 1M cases
  0 mismatches, mutants 16/17 (the band-edge one is equivalent); state_traversal_strike_tm_oracle 300k 0 mismatches.
  Found by it: Steer's 1/15 and pi/6 were 6-digit literals a few ulps off (TSF only steered with dt 0 before).
- DriverUpdate 0x29ba030(this, cls, idx, dt) runs batch idx of the parent class ([ClassInfo +0x80]) on the
  instance: TSF's batch A runs the rush's batch A (its motion), TSF's Local batch the rush Local's (dev/gadgets-2: the
  rush Local's vf21 runs every TSF frame). The host's flight STAND-IN (plan-speed motion) is gone: the flight moves
  with 0x1293170, the oracle runs the rush batch A on a TSF instance too.
- The strike line went sideways (user): the host gave the ped's object +0x40 as a world point, which LocationPoint
  takes through the matrix (twice the position), and the hero's ropes could not resolve a HostWam ped handle. Now
  +0x40 is the ped's bounds centre in its frame (0.88 m standing, 0.22 m down) and the ropes resolve HostWam actors:
  the far end sits on the ped's body and follows it (session line4: far end within 0.4 m of the ped's centre while it
  stands and falls). The line fire's manager removal (0x29bd730 -> vf3 0x1031fd0) now stops its lines as in MSM2
  (they are released at the flight's start).
- Ground: the idle / run / roll states' TM +0x260 reach HostWebStrike. With Peter's graph the ground query also
  returns WebStrikeIntro, so the Local takes TM +0x4f0 (the TSF) on flat ground too; HeroStateWebRushToMelee is the
  path when that query fails (hosted, not reached in GTA yet). Sessions rush1 (air + ground): line fire -> flight ->
  melee_synced on the ped, no fatal.
- Camera: the jump in the strike videos is the follow camera chasing the hero at ~0.5 m per frame (no cut in the
  logged camera, no capture gap); MSM2 runs its strike cameras there ("Web Strike", "Traversal Strike", "Web Rush
  Fly"), which the host does not run yet.
- Videos (Mac ~/Desktop/trevorswing-videos/gadgets/): gta_air_webstrike.mp4, sbs_air_webstrike.mp4 (+ sheet),
  gta_ground_webstrike.mp4 (+ sheet).

## 10-07 00:40 - 01:40 The strike camera (mode 0xb)

- Port: the FollowController camera mode 0xb module (+0xbf8): SetTarget 0xf79810, Timer 0xf797b0, Release
  0xf79850, Update 0xf798d0 with the aim 0xf79c10 (TargetFacing retarget or a new "AimContextTraversalStrike"
  settle in slot 0). Its block comes from the holder's +0xd40 config (cameraaimcontext_traversalstrike), x offsets
  mirrored by the hero's side of the camera->target line, timed z offsets -3w². camera_modeb_oracle 1M cases, 0
  failed. CamBlock_FromConfig fix (affects every mode's config block): 0xf7b8b0 reads the down offsets (block 7..9)
  from b's level offsets, not its own.
- TSF Local vf19 0x13c3c90 ported: the rush vf19, then the strike camera mode, target, shake and timer (null
  processor +0x19c throws as in MSM2's read). traversal_strike_oracle 1M, 0 mismatches.
- Host: WebStrikeHooks force / clear the mode, set the module's target and timer, release the aim context, clear
  slot 0, toggle the follower; CameraHero carries the target's position for mode 0xb. data/gta/tuning/camera.tct5
  gained the 6th config (holder +0xd40), appended (backup data/scratch/claude-gadgets/camera.tct5.bak).
  The shakes ("Traversal Strike", "Web Rush Fly") stay unhosted.
- GTA (session strikecam, air + ground, straight and from the side): no fatal. The camera now closes from 4.6 m to
  2.1 m on Trevor during the line fire (mode 0xb's offsets), as MSM2's does on Peter, then trails to 6.7 m during the
  flight and recovers (before: a 4.6 m follow, then 6.4 m trailing).
- Videos (Mac ~/Desktop/trevorswing-videos/gadgets/): gta_air_webstrike_cam.mp4, sbs_air_webstrike_cam.mp4 (+
  sheet), gta_ground_webstrike_cam.mp4.
- Next, (2) ranged targeting: the full size is ~72 KB, not 17 KB: the HeroRangedTargetProcessor update 0x10e5a40
  (9 stages, 37 functions, 45 KB, plus 6 score callbacks 8 KB) and the HeroRangedTargetCollider / Resolver (per-
  target ray visibility, 18 KB), 94 engine callees.
