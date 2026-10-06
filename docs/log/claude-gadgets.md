# claude-gadgets log

Owner: claude-gadgets (Claude), worktree data/worktrees/claude-gadgets (branch claude-gadgets), scratch
data/scratch/claude-gadgets. Workstream: Phase 1 step 4 (AGENTS.md): MSM2's web shooter attacks, gadgets and Peter's
abilities as MSM2 runs them, against GTA peds.

## Handoff

(kept current at the end of each entry)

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
