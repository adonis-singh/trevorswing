# RB web shooter (kUseGadget) recon: button press to web shot (MSM2 v1.131.0.0)

Offline recon by claude-webshooter (10-10): the executable (`re/decomp.sh`, `re/disasm.py`, `re/rtti.py`, vtables.tsv, reflect.tsv) and
the recording `data/recordings/dev/gadgets-1` (RB taps in a jump: AirFire + Firing, three ShotWebShooter). All RVAs are image-relative.
"read" = decompiled or disassembled by me; "listed" = RVA and size from the vtable only. Port status: `docs/log/claude-webshooter.md`.

## The chain

```
RB press (kUseGadget 0x9d43c80f) ... the hero states' CheckTransitions
  -> TM +0x688 0x112d0b0 TransitionWeapon (this, flags, cls, data)          [17 call sites, below]    ported, oracle
       tracker [[cache+0x250]+0x770] & 2 off; TM +0xb70 = frame; [cache+0xd0] mode 3 (0x115c140) and the weapon manager
       [cache+0xd8] ready (0x115dd50) and vf +0x108; caller's own request (cls, data) via sm vf+0x50; then by stance
       (0xfb9650([cache+0x1f0])):  0x17ea5606 or flags bit 1 -> TM +0x698 ; 0x28320e0e -> (TM vf+0x70 | TM +0x690) ;
       0xa037459e -> TM +0x6a0.  On success 0x115e0e0(mgr) (+0x920 = global 0xc10e6e0).
  -> TM +0x698 0x112d360 TransitionAirFire    requests HeroStateAirFire  (ClassInfo 0xb2392e0, data 0xb0)     ported, oracle
  -> TM +0x690 0x112d2d0 TransitionStationaryFire  requests HeroStateStationaryFire (ClassInfo 0xb2523b0, data 0x2f)   ported, oracle
  -> HeroStateAirFire / HeroStateStationaryFire (processor + Local)      the hero's pose, aim, movement while firing
  -> in the same frame the weapon manager's own state machine enters HeroWeaponStateFiring (+Local)  (gadgets-1 frame 3829:
       state_enter hook saw vtables 0x5447038 AirFireLocal, 0x5446c58 AirFire, 0x5471ce8 FiringLocal, 0x5471bc8 Firing)
  -> WeaponWebShooter fire path (2 frames later, frame 3831): vf32 0x1886b80, vf95 0x18872a0, vf42 0x1886cf0, vf43 0x1886dd0
  -> ShotWebShooter created (3831: vf0 0x1691aa0, vf10 0x1691be0, vf26 0x1691c40), flies, hit handlers vf27 0x1691d40, vf48
       0x1692700, vf29 0x16921c0 (3841, 10 frames = ~0.17 s later at 60 m/s), vf3 0x1691d00 and the destructor vf5 0x1682800 (3843)
  next tap: Firing is entered again (3842, 3856) without a new AirFire; the exit goes to the fall (3886).
```

### Callers of TM +0x688 (byte scan of `call [r+0x688]`, 17 sites)
AirCheckTransitions 0x12e8950 (flags 2, `Tm688` in state_air.h, via HeroStateJumpLocal: Jump, Fall, SwingJump, ...), AirFireLocal
CheckTransitions 0x1221990 (2), HeroStateJumpLandLocal 0x12e61d0 / 0x1304320, JumpLandStrafeLocal 0x1320370, DodgeToWallLocal 0x12d0ed0
(flag bit from the mover), SplineDodgeLocal 0x1317d00, BeamIdleLocal 0x120a530, BeamMoveLocal 0x120d250, DynamicSplineMoveLocal
0x1212dd0, AimModePreFireLocal 0x1363bf0, the shared ground checks 0x119fb80 (flags 2), 0x11a0420, 0x11a0e30 (also with cls 0xb237840 and a
data block), 0x1376c20 (flags 1 and 0), TM vf182 0x1126ca0 / vf183 0x1126e50.

## HeroTransitionManager (read)

| slot | RVA | size | what |
|---|---|---|---|
| +0x688 | 0x112d0b0 | 539 | TransitionWeapon, above |
| +0x690 | 0x112d2d0 | 133 | StationaryFire request: data 0x1371950 (type id global 0xb25242c, size 0x2f, +0x27 weapon handle = mgr +0x918, +0x2b slot = mgr +0x910 via 0x115db00) |
| +0x698 | 0x112d360 | 746 | AirFire request: hero velocity from the mover, aim from weapon vf+0x418, jump data type 0x31 |
| +0x70 | (TM vf14) | | the stationary transition that skips the state when the weapon slot's +0x74 is 0 (anim hashes 0xccf0abb4, 0xbc424c14, 0x6c5e4010) |

TM +0x698 details: abort when TM +0x801 bit 4; needs a weapon manager with a selected slot (+0x914 != 0) and its weapon (0x3747290);
the mover's velocity v = ((pos - prevPos) - platDisp) / dt per axis ([mover+0x2d4], +0x3c4, +0x304, dt +0x44c; 0 for dt <= 0), its
horizontal length with the scale-by-max norm; refuses when !(vy > 0) and mover +0x6e0 < 0.5 (unordered continues). Data = JumpData_Ctor
0x12dec80 base (id global 0xb23935c, size 0xb0): +0x2c anim 0x21fdeac3, +0x30 0x93ecf2a, +0x34 JumpData_SetDirection(v.xz), +0x58 vy,
+0x5c horizontal speed, +0x60 / +0x64 jump gravity 0xf2fcf0, +0x91 type 0x31, +0x94 |= 0x40 with the assist mode 0x1138d30, |= 1, +0x9c
null entity handle, +0xa4 Normalize((aim.x, 0, aim.z)) where aim = weapon vf+0x418(weapon, &aim, slot, &TM +0x710) (WeaponGame vf131
0x1858a20, 1147 B: not read).

## Hero states (ClassInfo, vtables)

| class | ClassInfo | size | vtable | batch A / B | ctor |
|---|---|---|---|---|---|
| HeroStateAirFire (processor) | 0xb2392e0 | 0x498 (= HeroStateJump) | 0x5446c58 | 0x12212c0 (DriverUpdate 0x29ba030) / 0x1221340 (HeroStateFall_UpdateB) | 0x12213e0 |
| HeroStateAirFireLocal | 0xb2393e0 | 0x3e0 (JumpLocal 0x3a0 + tail) | 0x5447038 | 0x1221dc0 / 0x1222060 (HeroStateJumpLocal_Update) | |
| HeroStateStationaryFire | 0xb2523b0 | 0x110 | 0x5460d10 | 0x13717b0 | |
| HeroStateStationaryFireLocal | 0xb2524a0 | 0x190 | 0x5460e10 | 0x1372400 / 0x13726d0 | |
| HeroWeaponStateFiring / Local | 0xb2639b0 / 0xb263ac0 | 0x1a0 / 0x150 | 0x5471bc8 / 0x5471ce8 | 0x146eff0 / 0x14719e0 | |
| HeroWeaponStateIdleReady / Local | 0xb263bb0 / 0xb263cb0 | 0x110 / 0x140 | 0x5471d90 / 0x5471e50 | | |
| HeroWeaponStateProcessor, DriverLocal, Cinematic(+Local) | | | 0x5471798, 0x54718f8, 0x5471838, 0x5471980 | | |

HeroStateAirFire is a HeroStateJump (the same family as AirDodge, JumpMelee, MeleeAir, AirHitReact): everything not listed below is the
already ported Jump code (JumpOnEnter 0x12db620, JumpLocal OnEnter 0x12e82d0, OnExit 0x12e8050, CheckTransitions 0x12e8950, vf26 0x12e9dc0,
vf29 0x12ea620, Gravity 0x12eea60, air motion ...).

HeroStateAirFire overrides of the Jump vtable (read from the disassembly; Ghidra's decompile of the tail-jumping ones is wrong; ported
in port/state/air_fire.cpp, oracle state_air_fire_oracle):
- processor: OnEnter vf11 0x1221130: 0x115ca20([cache+0xd0], 3), 0x115cbb0(owner, 1), graph tag 0x6db5aa73 = 0x434dc07 (0x28ce990), stance
  0xfbb0a0([cache+0x1f0], 0x17ea5606), HeroStateJump_OnEnter 0x12db620, +0x474 &= 0xbe, tail 0x28ce590(graph, 1.0, 0). OnExit vf13 0x12211e0: Jump OnExit
  0x12dc930, then with an owner [cache+0xd0] tail 0x115b440 (+0x87c = 0, +0x880 = frame). vf1/2/9/10 empty.
- Local: vf10 0x1221660: base 0x12e7c20, +0x3d0 = 1.0f, +0x3d4 = 0, +0x3d8 &= 0xfc, +0x3cc = 0. OnEnter vf11 0x1221690: +0x3a0 = 0x34d2e50(request
  +0x9c), +0x3a4 = request +0xa4 (the actor's forward when all three are 0 or NaN), +0x3b0 = max(1, [[cache+0x1f0]+0x11c]), JumpLocal OnEnter 0x12e82d0,
  0xfc6630([cache+0x208], 1, 0, 0), the step row 0x1222630(this, 0, force), 0x103b840([cache+0x110], -20, -20, 1), the message listener 0x1222150 (global
  0xc277718). OnExit vf13 0x1221800: JumpLocal OnExit, 0x115d990([cache+0xd8]), 0xfc5da0([cache+0x208]) unless the next state is AirFireLocal, 0x10b6c30
  ([cache+0x178]), 0x10390a0([cache+0x110]); with +0x3d8 bit 1 the two entities of [cache+0x108] (+0x1a8, +0x1ac) lose their focus component
  (0xc1fe940: 0x33336a0, 0x3333fe0(comp, 0.1, 1.0)). CheckTransitions vf12 0x1221990: unless vf25 (and vf66 0x1221d40 = true) TM +0x688(2, 0, 0);
  else the Jump CheckTransitions 0x12e8950. vf25 0x1221c70: 0x115e000([cache+0xd8]) ? TimeInState < 0.3 : true. vf26 0x1221d10: vf25 ? false : JumpLocal vf26.
  vf27 0x1221cc0: mover +0x6dc < 0, +0x3cc > 0, !vf25. vf29 0x1221d50: +0x250 = 0xf2fcf0(actor), then JumpLocal vf29 0x12ea620. vf60 0x1221a60(this, fin, dt):
  the web-shooter thrust (HeroAirFireData: vy raised toward maxSpeed while thrustTime runs, the gravity held at |startGravity| for gravityTime), then
  JumpLocal Gravity 0x12eea60 and +0x3d4 = fin.y / ([0xc10e6e8] / [0xc10e6a0]). Step row 0x1222630(this, dt, force): charges changed or forced:
  the row index clamp(charges-1, 0, count-1) of the actor's HeroAirFireDataOverrideArray component (0xb1f6700, list +0x48, count +0x58) else of
  HeroGadgetConfig.AirFireData (0x107db70([cache+0x80]) = [[holder+0x48]+0x1380], list +0x48, count +0x50) -> +0x3b4..+0x3d0. Batch A 0x1221dc0: per running
  instance (+0x25 bit 0 set, bit 1 clear): dt x +0x18, the horizontal direction to the target entity (+0x3a0 handle, [entity] transform +0x30, else the static
  (-1048576)^3) into +0x3a4, +0x3cc reset by 0x115c720(owner) else += dt, the step row, DriverUpdate 0x29ba030. Listener 0x1222150 (type 0x31 only):
  0x10b9400([cache+0x178], 1, -1.0), +0x3d8 |= 1, and once (bit 1) the focus components of the two camera entities get 0x33341a0(comp, 0.3).
  vf56 0x1221a10 / vf57 0x1221c40 are tail wrappers of the Jump air displacement / facing.

HeroStateStationaryFire (read): processor OnEnter vf11 0x13710e0 (1214): State::OnEnter, +0x100 = the request's +0x23 anim, owner mode
3 / 1, weapon 0x3747290(owner, request +0x27), the aim point (actor transform or 0xa019980 defaults, weapon vf +0x418 with the slot
request +0x2b), anim-graph tags 0xe2e03384 / 0x4548da6 / 0x3b8958d4 / 0x5398d53b, stance = 0x28320e0e, request clip 0x21fdeac3 /
0x1622dd14 / 0x1902089f by the weapon slot's +0x74 and the graph tag 0x6341694, the aim IK (target slots 0x6c8e2082 / 0x96811de1),
vf15 0x1371660 (265: aim pitch / yaw to the graph's blend vars 0xb9381d66 / 0x9de5bef1), OnExit vf13 0x13715a0 (177), batch 0x13717b0 (407).
Local: OnEnter vf11 0x1371fb0 (294), OnExit vf13 0x1371f30 (117), CheckTransitions vf12 0x13720e0 (730), batches 0x1372400 (707) and
0x13726d0 (463). Ported and oracle-checked except the two Local batches (docs/log/claude-webshooter.md); all from the disassembly.

## Weapon state machine (listed, partly read)

Weapon states belong to the weapon manager's own state machine (second TransitionManager-like object):
- HeroWeaponStateFiring processor: OnInit vf10 0x146e870 (507: fields +0x108..+0x198 defaults, listeners 0x146f8a0 / 0x146f7e0 /
  0x146f800), OnEnter vf11 0x146ec80 (814: weapon slot at request +0x2a, +0x120 slot, +0x18c, the weapon's vf +0x180 / +0xb8 / +0x48, the
  stance counters 0x115cac0 / 0x115cb20, sound 0xc38cf030), OnExit vf13 0x146ea70 (527), batch 0x146eff0 (167: 0x1470ff0, 0x14702a0 (1774),
  0x1470990 (1173)). Local: vf11 0x14713b0 (852), vf12 0x1471710 (642), vf13 0x14712b0 (242), batch 0x14719e0 (181).
- HeroWeaponStateIdleReady: vf10 0x1472140, vf11 0x1471cd0 (341), vf13 0x1471e30 (147); Local vf10 0x146d8c0, vf12 0x1472050.
- HeroWeaponManager (vtable 0x5430c08, 58 slots), HeroWeaponManagerLocal (0x5430f38, 60): vf0 0x115d1c0 (203), +0x150 0x115d2e0, +0x1d8
  0x115d4c0 (334); shared Weapon::WeaponManagerBase 0x37455a0..: +0x70 0x3745a00 (1043), +0x80 0x3745e20 (959), +0x88 0x37461e0 (1150);
  HeroWeaponManager +0x120 0x1896740 (1303). Fields used by the TM: owner +0x878 / +0x87c (mode), +0x880 (frame), +0x874; manager +0x910
  (selected slot), +0x914 (weapon kind 1 or 9), +0x918 (weapon handle), +0x858 / +0x85c (cooldowns), +0x920.
- HeroWebShooterManager (vtable 0x5431388, 10 slots: 0x115f340, 0x115f3f0, 0x115f450): not called in gadgets-1.

## WeaponWebShooter and the shot (listed)

Class chain WeaponWebShooter < WeaponGame < WeaponBase < Component (147 slots). Overrides in WeaponWebShooter: vf0 0x1886790, vf1 0x18865e0,
vf2 0x1886700, vf3 0x1887170, vf19 0x1886830 (62), vf22 0x1886870 (486; every frame in gadgets-1), vf32 0x1886b80 (362), vf42 0x1886cf0
(218), vf43 0x1886dd0 (811), vf67 0x1887110, vf68 0x1887140, vf92 0x1886a60 (262; every frame), vf95 0x18872a0 (99), vf107 0x18871e0 (179),
and WeaponGame's own (vf21 0x1858060 868, vf33 0x1858460 730, vf43 0x1859500 765, vf89 0x1859800 518, vf92 0x1859a30 589, vf103 0x1858fb0 526,
vf104 0x18591c0 479, vf131 0x1858a20 1147 = the aim query TM +0x698 calls, vf130 0x1858890 399, ...).
Charges (MaxCharge 3, recharge 1/s after 2 s, the charged Web Blast after 0.5-0.6 s) are config values of the weapon item
(WeaponWebShooterPrius, reflect.tsv: OverrideFireTime +0x14, PostFireHoldTime +0x18, DefaultBurstCount +0x20, the dodge trigger
indices +0x2c..+0x38, UseCachedAim +0x3c, FireFromLookPos +0x40); the charge logic itself was not located yet.

Shot stack: ShotWebShooter < BasicBullet < SimpleShot < ShotBase < Component (49 slots); ShotWebShooter overrides vf0 0x1691aa0 (320), vf1,
vf2, vf3 0x1691d00, vf5 (dtor) 0x1682800, vf10 0x1691be0 (86), vf26 0x1691c40 (188), vf27 0x1691d40 (1138), vf29 0x16921c0 (873), vf30
0x1692540 (438), vf48 0x1692700 (1723). Motion: ShotMotionWebShooter < HomingShotMotion < VariableSpeedShotMotion < BasicShotMotion <
ShotMotionBase: vf18 0x16668c0 (789), vf27 0x16671e0, vf31 0x1666ea0 (821), vf51 0x16672f0, vf60 0x1666be0 (701); parents: HomingShotMotion vf53
0x3624b50 (2253), vf18 0x36242c0 (1520), vf60 0x3623c80, vf20; VariableSpeed vf51 0x362c820 (955), vf58 0x362cbe0 (1250); BasicBullet vf10
0x3607130 (841). Config (reflect.tsv ShotWebShooterPrius, 0xe8): InitialMotion +0x8, FlewByRange +0x34, DelayDestroyBullet +0x48, LifeTime
+0x58, DamageData +0x60, ReactType +0xd0, WallStickDistance +0xd4, KineticMultiplier +0xd8, AttackDelay +0xdc, AlertEnemies +0xe2; motion
configs (HomingShotMotionPrius ... Range +0x18, MaxSpeed +0xc4). The 60 m/s, 200 m, StatusAmount 10 (kWebImpact) / 80-100 (kSuperFlyBack)
values of the earlier recon come from the weapon item configs and were not re-derived here.

## Recording facts (gadgets-1)

- RB tap in a jump at 3829: HeroStateAirFire + HeroStateAirFireLocal + HeroWeaponStateFiring + FiringLocal entered in one frame; the shot
  fires at 3831; the second and third taps (3842, 3856) enter Firing again only; AirFire is left at 3886.
- WeaponWebShooter vf22 / vf92 run every frame (3028..7123) regardless of firing (the weapon's update); vf32 / vf95 / vf42 / vf43 only at the three
  shots; ShotWebShooter vf0 / vf10 / vf26 at the spawn, vf27 / vf48 / vf29 ten frames later (hit), vf3 and vf5 two frames after that.
- Y chain (earlier recon, docs/log/claude-gadgets.md): TM +0x260 0x110c8a0 is not this path.

## The two open items, located (10-11, xrefs + exe)

- Stance component = HeroWAMUser. [cache+0x1f0] is the hero's HeroWAMUser (docs/re/wam.md), not a separate stance object: 0xfb9650 / 0xfbb0a0 / 0xfb9780 / 0xfbb0e0
  are its state accessors (stance +0x124, set with graph var 0x3b8958d4 / 0xcc14c241).
- The AirFire step row index (HeroWAMUser +0x11c, "charges" in the port) = the number of weapon firing starts in the current window. Writer: the listener 0xfba320
  (registered in HeroWAMUser's init 0xfb8380 for the event class whose id is the global 0xba79e90, HeroWeaponFiringStateStartedEvent): `+0x11c += 1; +0x120 = 2.0f`.
  The window: HeroWAMUser's update 0xfbc870 subtracts dt from +0x120 and, when it runs out, clears +0x120 and +0x11c (also 0xfb9600 sets +0x11c = 0; its caller is
  not found: no direct call and no table entry). Sender: HeroWeaponStateFiring OnEnter 0x146ec80 posts hash 0xc38cf030 (= HeroWeaponFiringStateStartedEvent, data/re/hashnames.tsv)
  with 0x2a3eea0(0xbb51c20, hash, handle, ...). So the first tap enters AirFire with row 0, taps within 2 s of the last start use rows 1, 2, ... up to 10 (11 rows).
  The earlier "MaxCharge 3" is a different thing (WeaponWebShooter's ammo).
- The AirFire listener 0x1222150 handles WeaponFiredEvent: its type id is the global 0xc277718 (the constructor 0x3a93820 stores it at event +0x130; vtable 0x8555878). The
  sender is WeaponBase vf95 0x37351d0 (WeaponWebShooter vf95 0x18872a0 calls it first) which tail-jumps into 0x37362e0: it builds the event with 0x3a93820 and posts it (0x2a3f080 /
  0x2a3f450, the event's vf10 0x3aa1530). In gadgets-1 vf95 ran at frames 3831 / 3845 / 3859, the three shots: the listener runs on those frames. HeroWeaponStateFiring registers
  three listeners of the same kind in its OnInit 0x146e870 (event ids 0xc277730 / 0xc277718 / 0xc277728, handlers 0x146f8a0 / 0x146f7e0 / 0x146f800: they set the Firing state's +0x128
  "fired" flag when the event's slot (+0x13c) equals the state's slot (+0x120)).

## Round two additions

- [cache+0xd0] and [cache+0xd8] are the same HeroWeaponManagerLocal (the accessors 0x115c140 / 0x115ca20 / 0x115cb90 / 0x115cbb0 / 0x115b440 / 0x115c720 / 0x115dfb0 / 0x115e000 / 0x115d990 / 0x115db00 / 0x115dd50 /
  0x115ab10 / 0x115e0e0 take one object): +0x878 / +0x87c mode, +0x880 / +0x884 frames, +0x888 state byte, +0x910 / +0x914 / +0x918 slot, kind (1 or 9 usable), weapon handle, +0x920 last fire time, +0x928.
- WeaponWebShooter vf22 0x1886870 is "try fire": it asks vf +0x1f0 for the weapon type (0xc = web shooter), the input vf92 0x1886a60 / WeaponGame vf92 0x1859a30 and then
  returns the trigger state (param_5[1]: 1 start, 9 charged, 8 ...) through WeaponBase vf22 0x3732fd0.
- Config: see docs/log/claude-webshooter.md (round two) and `build/tests/state/state_weapon_config`.
- WeaponBase vf95 0x37351d0 is the WeaponFiredEvent post (docs above); the shot is created by the weapon's fire (vf32 / vf43), not found in detail.

## Round four: the hit (take dev/webshot-2, eight shots and hits; disassembly)

Corrections of the earlier recon. (1) The web hit does not go through HeroMeleeManager's packet (0x69bdc0, never ran): the shot builds a DamageEvent itself (ShotActionDamage, below) and
queues it. (2) The class .data 0xb87d740 the hit looks up on the target is StatusEffectTrackerWebbed (the web status tracker), not a "ratio" object. (3) vf48 is not "the hit that sends
damage": it is the shot's per-hit bookkeeping around the action call; the damage / status packet is built by the action (vf2 0x364a600 -> vf1 0x364aa20).

### The message and the call chain

The motion hits something (motion vf27 0x16671e0 is the filter, vf31 0x1666ea0 rewrites the outgoing message's HitVelocity, see below); the shot gets the message "Collision" (hash 0xd930bcb2;
also "Land" 0x98901568, "Bounce" 0xbc44ba3e, 0x147079e0) through ShotWebShooter vf27 0x1691d40 (a dispatcher):

```
ShotWebShooter vf27 0x1691d40 (shot, hash, msg)          ported: ShotWebShooterMessage, oracle shot_hit_oracle
  for Collision / Land / 0x147079e0: react to the hit actor (below)
  -> BasicBullet vf27 0x36076c0                           ported: BasicBulletMessage
       Collision / Land:  shot vf48 (+0x180), shot vf29 (+0xe8), then destroy (vf15 +0x78) unless OnlyDestroyOnTarget and the target has no TargetData
       Bounce / 0x147079e0: vf48, vf29 (tail), no destroy;  other hashes: SimpleShot vf27 0x36152c0 (a dispatcher: 0xd930bcb2 / 0x98901568 -> vf15, 0xf22f9cd1 -> vf +0x168, 0x54f0dd06 -> vf +0x170)
  -> back in vf27: when the shot's flag bit 0 is set and the shot's actor does not have its +0x10 bit 10: destroy (vf15)
shot vf48 0x1692700 (shot, msg)                           ported: ShotWebShooterHit, oracle shot_hit_oracle (+ replay)
  -> action->vf2 0x364a600 (action, shot, msg)            RECON ONLY: decodes the message, calls vf1
       -> action->vf1 0x364aa20 (action, shot, target actor, hit position, normal, joint, falloff, scaled)   RECON ONLY: builds the DamageEvent
            -> action->vf3 0x364ae00 (a second event for an exploding shot; not on the web shot's path in the take)
shot vf29 0x16921c0 (shot, msg)                           RECON ONLY: posts WebProjectileHitInvestigateStimulusEvent / WebProjectileHitEvent, the splat effect
```

The "Collision" message is a field table: slot s is at msg + 0x10 + 32 s, presence byte at msg + 0x410 + s; the slot of a hash is the byte 0x3093b20(schema + 0x10, hash) returns
(0x35051c0(msg, slot, out, size) copies). In the take (identical for the eight hits) the slots and values were:

| hash | name | slot | size | value in the take |
|---|---|---|---|---|
| 0x568973e3 | HitPosition | 2 | vec3 | the hit point on the hunter (-700, 11.7, -2387) |
| 0xc3272bc7 | HitNormal | 3 | vec3 | unit vector, e.g. (0.514, -0.046, -0.856) |
| 0x7ead9064 | JointIndex | 4 | i32 | 3 or 184 (a body joint; -1 = none) |
| 0x21eb297b | (HitActor, 8-byte entity handle) | 7 | 8 | the hunter |
| 0x51261116 | HitActor (u32 handle) | 8 | 4 | the hunter, 32-bit form |
| 0xae7d41bf | HitVelocity | 0xa | vec3 | the shot's velocity, 60 m/s |
| 0x9a97b7f1 | FalloffFactor | 0xe | f32 | 1.0 |
| 0x0caf3eed | (flag) | 0xf | u8 | 1 |
| 0x0866571f | (travelled distance) | 0x10 | f32 | 6.9 .. 8.1 (picks the damage tier, 0x364b010) |

### ShotWebShooter vf48 (ported, exact)

In order: (1) the distance field -> SelectDamageTier (the action's tiers at +0x70 + 12 i {a, b, threshold}: the last tier whose threshold the distance reaches sets action +0x1c / +0x20).
(2) The hit actor from the entity handle field. (3) If it has an InvestigateStimulusComponent (0xadf8f90) whose +0x68 bit 0 is set: the action's +0x40 and +0x1c are zeroed and the action
below runs only when one of its amounts (+0x10 damage, +0x24 status, +0x20) is above 1e-4. (4) DoHeadshotReacts (shot flag bit 1, config DoHeadshotReacts): the hit's joint is looked up
in the actor's skeleton, the TargetData's hit zone for it (0x36a8880 / 0x36a8730) and, when that zone's +0xae is 1, the action becomes type 0x2d (WebFace in the status list) with amount
100 and the damage template gets field 0x216ac58e (headshot). Otherwise, if the shooter's HeroLocal says the web shooter is out (state kind 4): the target's StatusEffectTrackerWebbed
gets +0x439 = 1 when its web amount / limit (+0x54 / +0x58) is above 0.65, and when AttackDelay (shot +0x188, config) is above 0 the target's CooldownComponent entry "Attack Delay"
(0x94edad0f) becomes max(its value, AttackDelay): the personal cooldown after being webbed. (5) HitPassiveIsQuiet (flag bit 3): an AwarenessBase answering 0 (passive) adds template field
0x5e8211fa (kDamageDataQuietAttack). (6) A target with VenomBossBot (0xae64540) sets shot flag 0x20. (7) The action (vf2); then, for a shot of the WebShooter weapon (weapon vf +0x210
== 0xd3d7fd29) whose target is not flag 0x20, has the Bot component and whose shooter has a WebShooterSplashZonePerk (0xb6b9900): RegisterHit 0x159f8a0 (target handle, shot handle, the
shot's position, direction = HitNormal or the shot's reversed velocity, weapon slot u16 at weapon +0x5bc): the perk counts hits and raises WebShooterSplashZoneEvent (0x796ffa85) when
its threshold is reached (hits 3 and 6 of the take). (8) A second action at shot +0x180 (none for the web shot). The shot itself is not changed by vf48 except flag 0x20 (and the damage
action's +0x18 / +0x24 / +0x1c / +0x20 / +0x40 above); in the eight hits shot and message bytes are identical before and after.

### ShotWebShooter vf27 (ported, exact): what the hit does to the actor

Per message type 0xd930bcb2 / 0x98901568 / 0x147079e0: the hit actor from field 0x21eb297b (when the field read fails nothing below but the alert); a Bot (0xad6ec60) target is "bot hit";
shot flag bit 4 (not for 0x147079e0) calls 0x62a030(target, shooter) (a notice of the shooter to the target). Then HitVelocity, HitPosition, HitNormal are read; the target's BreakableComponent
(0xc1fdb30) sets shot flag 1; a KickableComponent (0xc225640) target gets a ValidKickableAlert component (0x28a42c0; its +0x48 = the shooter's handle) and, unless its stimulus flag is set,
a physics impulse 0x2c0cbb0(world + 0x1ead8, the actor's body id [[actor] + 0x64], HitPosition, -20 * HitNormal, 1.0, 0) and flag 1. Without a Bot hit, without flag 1 and with AlertEnemies
(flag bit 2): a GadgetAlertEnemiesEvent (hash 0x90420494) is posted on the event bus .data 0xbb51c20 with the shot's handle as sender and the hit actor's packed handle in event +0x138
(dirty masks +8 / +0x18 |= 0x200).

### The damage packet: ShotActionDamage vf2 / vf1 (recon, read from the disassembly, not oracle-checked)

vf2 0x364a600 reads the message again: distance 0x866571f -> SelectDamageTier; falloff 0x9a97b7f1 (default 1.0), flag 0xcaf3eed, HitPosition (clamped), HitNormal (negated copy),
the target handle 0x21eb297b, the u32 HitActor 0x51261116, JointIndex 0x7ead9064 (default -1), HitVelocity 0xae7d41bf (normalised with the robust-length idiom, else the shot object's
velocity / speed); the vf1 call receives (action, shot, target actor (resolved from the handle, else from the u32), position, normal, joint, falloff, flag). It is skipped when the
three amounts are all <= 1e-4 and 0x364b0b0 (tier count > 0) is false.

vf1 0x364aa20 builds the event: damage = falloff * action +0x10; status amount = action +0x24 (times falloff when the flag byte is set); +0x20 as the third amount; the target's
DamageTunerBase (0xc25d1e0) adjusts the three through its vf +0x50 (incoming modifiers); the event is allocated in the global damage queue .data 0xa053210 for the target's handle
(0x3409830 without a joint, 0x34098f0 with one, 0x34097e0 without position data: a pool entry {u32 kind = 1, u32 target handle, normal, position, ...}, the DamageEvent at entry + 0x68),
event +0x2c = the shot's handle, flags +8 / +0x18 |= 2, then 0x364b440 fills it:

| DamageEvent field (DamageEventBase, reflect.tsv; the queue's event is a DamageEvent) | from the action (ShotActionDamage) | from the config (ShotDamageData, +8 Damage, +0xc DamageType, +0x10 KnockbackTiers, +0x20 DamageFlags, +0x24 HeadshotMod, +0x28 AOE, +0x2c Impulse, +0x30 StatusAmount, +0x34 IgnoreDuration, +0x38 HitPauseDuration, +0x40 DamageHashString, +0x50 CustomDamageEntries) |
|---|---|---|
| +0x138 Damager | +0x50 (the shooter's handle) | |
| +0x13c Type | +0x14 | DamageType (kWebImpact for the shots; the headshot / quiet fields change nothing here) |
| +0x144 Amount | damage * action +0x34 | Damage * the target tuner's modifiers |
| +0x170 StatusData: one entry (0x3426110) | type = action +0x18 (the shot's vf0 sets 0x15; a headshot 0x2d), -1 = use +0x14; entry +0x28 type, +0x2c amount = the status amount * action +0x38, +0x30 = action +0x28, +0x34 = action +0x2c when >= 0 | StatusAmount (+0x30 -> action +0x24): 10 for the normal shot, 80 / 100 for the blast |
| +0x150 Knockback, +0x154 KnockbackAmount | the chosen tier: action +0x1c (KnockbackTierData.KnockbackLevel +8), +0x20 (KnockbackAmount +0xc); the tier is the last whose StartAtRange (+0x10) the travelled distance reaches | KnockbackTiers (up to 4) |
| +0x158 KineticMultiplier | action +0x48 when >= 0 | the shot's KineticMultiplier (+0xd8) |
| +0x160 RequestFlags, +0x168 RequestId | action +0x08, +0x0c | DamageFlags |
| +0x164 IgnoreDuration | action +0x44 when above 1e-4 | IgnoreDuration |
| +0x1c0 ImpactImpulse, +0x1c4 ImpactVelocity | action +0x40, +0x54 | Impulse |
| +0x1c8 Weapon (u16), +0x1cc DamageHash, +0x1d0 WeaponNameHash, +0x1d4 WeaponMacroType | action +0x6c, +0x58 (else +0x64), +0x68, +0x6e | DamageHashString ("WebShooter" / "WebBlast") |
| +0x180 CustomDataArray (template fields: 0x3425e70(event, hash, ptr, size)) | the list at action +0xa8 (count +0xd8): 0xe4844dab = WallStickDistance (shot +0xd4: 2.5 for the blast), 0x216ac58e headshot, 0x5e8211fa quiet, 0xa0fb18ac HitPauseDuration (when > 1e-4), 0xd91c3262 (action +0x5c), 0xa207283 (action +0x60), and the CustomDamageSpecialReact (ReactType, e.g. WebBlast) added by the shot's vf0 | CustomDamageEntries |
| the queue entry's HitPosition / HitNormal / Target | 0x3409830 / 0x34098f0 / 0x34097e0(queue, {target handle}, normalised direction, position) | |

Config to action (ShotWebShooter vf0 0x1691aa0 after BasicBullet vf0 copied DamageData with 0x364b0c0): action +0x18 = 0x15; template 0xe4844dab = WallStickDistance; ReactType into a
CustomDamageSpecialReact; action +0x48 = KineticMultiplier; shot +0x188 = AttackDelay; shot flags bit 1 = DoHeadshotReacts, bit 3 = HitPassiveIsQuiet, bit 2 = AlertEnemies;
BasicBullet vf0 sets shot +0x178 bit 0 = OnlyDestroyOnTarget. After the packet vf1 calls the action's vf3-style post (+0x18).

### The receiving side (located, not ported)

- The DamageEvent in the queue 0xa053210 is consumed by the target's components. HitReactGame (ClassInfo 0xadf08f0; vtable slot 12 is 0x6995d0, a thunk into 0x69b780, 543 bytes, "the event
  handler"): stores the attacker (+0x3c8), classifies the event with 0xbe08d0 (the damage / status kind: kinds 3, 4, 0x38 and 0x27 set time stamps), hands the event to the component whose
  handle is at +0x350 (0xb645a0: the SubTargetManager, which hit zone), counts (+0x3dc), posts event 0x2847fe63 with the kind, and when the event carries the template field 0x216ac58e or
  0x5e8211fa (0x3426850(event, hash)) marks the react (+0x3c5) and calls 0x7072e0. Damage modifiers (class DamageModifier*, vf12 per event) run before: DamageModifierIncomingAddStatus
  0x610100 adds a status entry to the event when the damage type / source match its config; BonusWebStatusPerkDamageMod 0x1570260, DamageModifierConditionWebbedByRicochetWeb,
  DamageModifierByTypeIfHasStatusEffect 0x34136c0 read webbed state.
- The web status accumulator is StatusEffectTrackerWebbed (a component of the bot actor, ClassInfo 0xb87d740, config StatusEffectTrackerWebbedPrius created by Bot vf105 0x3e88d0). Config
  fields (reflect.tsv): Threshhold +8, DecayRate +0xc, DecayDelay +0x10, IncomingStatusModifier +0x14, StatusDurationModifier +0x18, CooldownMod +0x1c, AllowRefresh, Enabled,
  InitialShell / FullShell (the web shell assets), OnlyUseFullShellForFullStatus, DissolveWebShellOnDeath, NeverDecayFullStatus, CanBeIncapacitated, BlockoutDuration +0x64,
  WebbedRepeatedlyResistanceGain +0x68 / Max +0x6c / ResetTime +0x70, WebbedRefreshMinTime +0x74, RefreshMode +0x78; the values are per enemy actor (not read: actor files are not loadable
  with the config reader). The global StatusEffect_GlobalConfig (configs/StatusEffect_GlobalConfig/StatusEffect_GlobalConfig.config) WebbedConfig: Duration 4, EffectBlendSpeed 0.2,
  EffectBlendTime 0.5, RageWebShooterDuration 8, WebBombDuration 8, StatusCombinationExplosionData {DamageAmount 10, DamageHeight 4, kFlyBack}.
- Tracker vtable 0x54bd2b0 (24 slots): vf0 0x16e5890 (954 bytes), vf1 0x16e5620, vf2 0x16e5710, vf7 0x16e5c50, vf11 0x16e5d60 (975 bytes: AddStatus), vf15 0x16e5790, vf16 0x16e6510 (1386 bytes:
  the per-frame update), vf18 0x16e6a80, vf23 0x16e63a0; the base StatusEffectTrackerBase (ClassInfo 0xb877b60) has vf11 0x16ae270. AddStatus(amount, source handle): refused while
  +0x80 + +0x84 (the blockout) is in the future; +0x54 = clamp(+0x54 + amount, 0, +0x58 limit), +0x5c = 0, posts StatusEffectBuildupEvent (hash 0xf8b77e6a; event +0x138 = the tracker's
  actor handle (+0xa8), +0x13c = +0x54 / +0x58 * 100). The Webbed override (vf11 0x16e5d60): scales the amount by (1 - +0x444) (a resistance gained from repeated webbing, reset after +0x3b8
  s), reads the shot / impact data through 0xbeac40 ('_webImpact_initial' is the log tag), accumulates into +0x40c (hit from the front half-space of the actor's facing) or +0x410 (from
  behind) with the same clamp to +0x58, +0x54 = clamp(+0x54 + amount, 0, +0x58), posts the buildup event, and when the limit is reached (+0x54 >= +0x58) applies the status: the
  StatusEffectWebbed effect (ClassInfo 0xb87a500, vtable 0x16c62c0 ..: vf0 926 bytes, vf1 363 bytes) and the shell (0x16e7120 with the InitialShell, 0x16e8160 / 0x16e8010).
  Not read to the end: the exact point where the event's status entry (type 22 kWebImpact / 0x15, amount) reaches vf11 (the dispatcher between 0xa053210 and the trackers was not found),
  the decay in vf16, and the effect's start.
- Wall stick: the charged blast carries WallStickDistance (template 0xe4844dab = 2.5) in the event; no code reads that hash as an immediate (the template fields are looked up
  generically), so the reader was not pinned. The state a wall-stuck bot enters is BotStateWallStuck (ClassInfo 0xad6f890, vtable of 28 slots; OnEnter vf2 0x896610, 2728 bytes: resolves the
  hero's wall hit, probes with IssueArmChecks / UpdatePushOffTest (string names), queues its own damage event, posts events, finds PhysicsComponent 0xbe27550; vf4 0x897640, vf10 0x897b80,
  vf11 0x898090, vf12 0x897d60), reached from the react graph (docs/re/enemy-react.md lists the web node types AttachedToWeb, StuckToAttacker, KnockdownWebbed, FaceWeb, WebBlanket,
  WebFaceStruggle, WebStruggle). The probe direction and the distance test are NOT located.

### The post-hit (vf29 0x16921c0, recon) and the motion's hit hooks

vf29 reads the target (0x21eb297b, else the u32 HitActor 0x51261116) and, when the target has an InvestigateStimulusComponent with +0x68 bit 0 set, posts
WebProjectileHitInvestigateStimulusEvent (0xe045f055; sender the shot's handle); otherwise WebProjectileHitEvent (0x1690ac31) (event +0x268 = 1 and +8 / +0x18 |= 0x40000000 when shot
flag 0x20), then builds the splat effect's basis from the shot's velocity (0x311dad0) and spawns it. Motion vf27 0x16671e0 (a collision filter): returns true unless the motion homes
(+0x3d8) and the touched actor's handle differs from the homing target (+0x328) and the actor has a BotBase (0xc1e40c0), HeroCharacter (0xb1e7120) or Pedestrian (0xb9821b0) component
(then false: the shot passes through other characters). Motion vf31 0x1666ea0 (modify the outgoing message): with +0x3d9 it rewrites HitVelocity to the unit vector from a point of the shooter's object (its +0x40 vector through the
object's matrix) to HitPosition (the message's, else the shot's own position), times the motion's +0x188; with +0x3e0 bit 0 and the message's target equal to the homing target (+0x328) it replaces
HitVelocity by the target object's velocity direction (+0x20..+0x28 over the speed at +0x78, (0,0,1) without an object).

### Creation and the fire (take facts, dev/webshot-2; the functions are located, not read to the end)

Per shot, in one frame (9530 for the first; HeroWeaponStateFiring OnEnter 0x146ec80 ran two frames earlier, 9528): WeaponWebShooter vf32 0x1886b80 -> vf95 0x18872a0 (the fired event) ->
vf42 0x1886cf0 -> vf43 0x1886dd0 (the fire: calls WeaponGame vf43 0x1859500, checks the weapon's owner is a hero, 0xb6d1740 ClassInfo_IsA; the shot is created through 0x3603cd0 with the class
.data 0xb6c9270 and 0x143737cb0 / 0x1693060 / 0x1693150; event 0x2a3f080), then the pooled shot and motion: BasicBullet vf10 0x3607130 (the damage action's perk modifiers: hashes 0x2fb01a0b,
0x840c154d, 0x32db3fb4, 0xed56b719 over action +0x10 / +0x14 / +0x30 / +0x3c), ShotWebShooter vf0 0x1691aa0 (damage action setup, above), vf10 0x1691be0 (shot flag +0x130 |= 8 when the
shot's target actor has the component 0xaea8440), vf26 0x1691c40 (the owner's reflected-web setup), the motion's vf51 0x16672f0 (velocity set) and vf18 0x16668c0 / HomingShotMotion vf18
0x36242c0 (the target). Values at spawn for the first shot: shot position (-695.9, 11.3, -2392.7) (the emitter igLoc_webShooter_R), shot +0x58 weapon handle, +0x60 shooter handle, flags 0x04
(AlertEnemies only), AttackDelay 0, +0x178 0; motion velocity = 60 m/s * normalise(aim point - emitter) (-34.7, 3.6, 48.8), no target at vf51; after vf18 the homing target handle (+0x328) is
the hunter's, the aim point offset in its frame (+0x338) (0.03, 1.28, -0.06) (head height), +0x358 (breakoff angle) 45, +0x37c (turn rate) 30, +0x368..+0x378 (1, 0, -1, 0, -1)
(HomingSpeedScale*: no scale), flags +0x3c2.. ScaleHomingRange 1, MustHitTarget 1, +0x3d8..: 00 01 00 .. The flight lasts 8-9 frames at 7 m.

### Hooks wanted for the next take (not recorded yet; none of these ran under a hook)

ShotActionDamage vf2 0x364a600 (this = action 0xf0 + the template list 0x100 at +0xa8; a = shot 0x300; b = msg 0x300), vf1 0x364aa20 (this action, rdx shot, r8 target actor 0x100, r9 position 0xc, stack:
normal, joint, falloff; post: the event the queue returned, which is `rbx` after 0x14364ac42: hook 0x364b440 with rdx = event 0x400 pre and post), 0x3426110 (the status entry: rcx event, r8d type, xmm1 amount),
StatusEffectTrackerWebbed vf11 0x16e5d60 (this 0x500 pre / post, xmm1, r8d) and the base 0x16ae270, HitReactGame handler 0x69b780 (rcx 0x500, rdx the event 0x400), BotStateWallStuck OnEnter 0x896610 (rdx
the request), the queue allocators 0x3409830 / 0x34098f0 / 0x34097e0, 0x159f8a0 (rcx the perk 0x200, r9 / stack arguments) and the bus post 0x2a3eea0 (rdx hash, r8d sender). Aim a charged shot
(rbhold) at a hunter standing 2 m from a wall for the wall stick.
