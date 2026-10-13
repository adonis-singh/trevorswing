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


## Round five: what the web shot does to the enemy (claude-webshooter, take dev/webshot-3)

Take: `harness/fight.py dev/webshot-3`, specs `re/specs/gadgets/shot_target.spec` + `shot.spec` + `enemyreact/health.spec` + the state spec; 3976 frames at 60 fps (16.7 ms), the hunters 0.9 to 9 m away in the yard. Every number below is read
from the recording (`python3` over `harness/recording.py`; the extractors are in `data/scratch/claude-webshooter/`, not committed). Class names and enum values: `data/re/reflect.tsv`, `data/re/enums.tsv`
(DamageType 8d7e44cf, KnockbackLevel 6a957450).

### What the take contains (and what it does not)

- 21 web shots (`weapon_vf43`) and 21 hits (`shot_vf48`), all plain taps. The three `rbhold` steps of the plan produced **no shot at all** (no `weapon_vf43` after the taps; the hold never reached a fire): there is
  no charged shot (kSuperFlyBack, WallStickDistance 2.5) in this take. The 46 `ShotActionDamage` calls are 21 web hits and 25 bullets of the hunters' own guns (class BasicBullet) that hit or missed Peter.
- The hero's state enters are recorded (`state_enter` 0x3673ab0 is the hero's state machine: 138 calls, one actor 0xb4de1600). The hunters' bot-state enters are **not** in the take (the brief assumed they were):
  the bot states go through StaticStateMachine::SetState 0x3675f10 and their own OnEnter functions, which only BotStateWallStuck OnEnter was hooked on. What the bots did after a hit is therefore known only
  through HitReactGame's handler (6 calls), the wall stick (1 call) and the events the bus carried. `re/specs/gadgets/shot_target2.spec` lists the hooks to record them.
- The damage event's custom data (template fields, `0x3425e70`) is not recorded: the event holds a count (+0x188 = 1) and heap pointers. Neither is the react graph's run on the event or the web effect's creation (shot_target2.spec).

### Timeline of the 21 hits

One shot per row: `fire` = the frame of `weapon_vf43` (the shot is created), `hit` = the frame of `shot_vf48`; the damage event is queued in the hit frame and consumed in the **next** frame (the tracker's add and
the hit react at `hit + 1`). `dist` = the travelled distance of the message (0x866571f), `joint` = the bone hit (-1: none). Tracker amounts: `before -> after of limit`; "behind / front" = which share (+0x410 / +0x40c) the
hit went into (the source behind or in front of the actor's facing).

| # | fire | hit | target handle | dist (m) | joint | web tracker | notes |
|---|---|---|---|---|---|---|---|
| 1 | 3405 | 3407 | 0x0 | 0.21 | -1 | no tracker | missed the world: no actor |
| 2 | 3412 | 3414 | 0x0 | 0.40 | -1 | no tracker | missed the world: no actor |
| 3 | 3431 | 3433 | 0x0 | 0.41 | -1 | no tracker | missed the world: no actor |
| 4 | 3849 | 3857 | 0x11a284 | 6.90 | 3 | 0 -> 10 of 30 (behind; frame 3858) | hit react at 3858 |
| 5 | 3867 | 3875 | 0x11a284 | 6.83 | 126 | 10 -> 20 of 30 (behind; frame 3876) | hit react at 3876 |
| 6 | 3884 | 3892 | 0x11a284 | 6.79 | 130 | 20 -> 30 of 30 (front; frame 3893), **webbed** (effect created) | splash perk fired; hit react at 3893, 3894, 3896; wall stuck at 3895 |
| 7 | 4205 | 4215 | 0x110fff | 8.54 | 23 | no tracker |  |
| 8 | 4222 | 4233 | 0x11a1ca | 9.15 | 4 | 0 -> 10 of 20 (behind; frame 4234) |  |
| 9 | 4241 | 4251 | 0x11a1ca | 8.90 | 4 | 10 -> 20 of 20 (behind; frame 4252), **webbed** (effect created) |  |
| 10 | 4259 | 4270 | 0x11a1ca | 9.18 | 4 | 20 -> 20 of 20 (behind; frame 4271), re-webbed (overflow 10) | splash perk fired |
| 11 | 5056 | 5066 | 0x11a1ca | 8.82 | 4 | 0 -> 10 of 20 (behind; frame 5067) |  |
| 12 | 5072 | 5083 | 0x11a1ca | 9.15 | 4 | 10 -> 20 of 20 (behind; frame 5084), **webbed** (effect created) |  |
| 13 | 5091 | 5101 | 0x11a1ca | 8.91 | 4 | 20 -> 20 of 20 (behind; frame 5102), re-webbed (overflow 20) | splash perk fired |
| 14 | 5110 | 5121 | 0x11a1ca | 9.17 | 4 | 20 -> 20 of 20 (behind; frame 5122), re-webbed (overflow 20) |  |
| 15 | 5128 | 5138 | 0x11a1ca | 8.90 | 4 | 20 -> 20 of 20 (behind; frame 5139), re-webbed (overflow 20) |  |
| 16 | 5146 | 5157 | 0x11a1ca | 9.16 | 4 | 20 -> 20 of 20 (behind; frame 5158), re-webbed (overflow 20) | splash perk fired |
| 17 | 5941 | 5945 | 0x11a280 | 2.74 | 0 | no tracker |  |
| 18 | 5958 | 5962 | 0x11a280 | 2.39 | 0 | no tracker |  |
| 19 | 5977 | 5981 | 0x11a27f | 2.53 | 3 | no tracker |  |
| 20 | 5995 | 5998 | 0x11a27f | 2.04 | 1 | no tracker |  |
| 21 | 6012 | 6015 | 0x11a27f | 1.17 | 1 | target: no tracker; the splash webbed a neighbour (0x11a27c, tracker 0x2273a510): 0 -> 20 of 30 (front; frame 6016) | splash perk fired; the neighbour's hit react at 6016 |

Reading it:
- Hits 1-3 hit the world 0.2 - 0.4 m away (the take's first volley): `sad_vf1` got no target actor, no event, only the post call; posts `GadgetAlertEnemiesEvent` + `WebProjectileHitEvent`.
- A hunter takes three taps (limit 30, 10 per tap): tracker 0 -> 10 -> 20 -> 30. At the third add (hit 6, frame 3893) the tracker is full and creates the effect (below). Hunter 0x11a1ca (limit 20) is webbed by
  two taps; the third and later taps while the effect runs are "re-webbed" (the overflow +0x440 grows 10 -> 20 = limit, `TargetReWebbedEvent` posted each time; the port calls `0x16c6f90` to set the effect's duration there).
- Hits 7, 17-20: a target with no StatusEffectTrackerWebbed (0x110fff, 0x11a27f: bots; 0x11a280: not a bot, the hit posts `GadgetAlertEnemiesEvent`): the status entry is queued but nothing takes it.
- The splash perk (WebShooterSplashZonePerk, `RegisterHit` 0x159f8a0, 16 calls) counts consecutive hits on one target (its +0x50 target handle, +0x54 count 0, 1, 2, +0x58 = 4.0 the window in seconds). On the third hit (count 2:
  hits 6, 10, 13, 16, 21) it builds a second event through 0x3426110 with status 0x15 amount **20** duration **4.0**; only at hit 21 did an enemy stand near enough: 0x11a27c got `webbed_add(20)` at frame 6016
  (first tracker add of that enemy, limit 30, from the front) and a HitReactGame event (type 0x15 = 21, DamageHash 0x4f6e95f7, status entry 1).

### DamageEvent of a web hit (the 18 hits that reached an actor: identical but the RequestId)

Fields after `0x364b440` (the dump `sad_event` post; masks `0x3f6a9602` at +8 for hit 4: bits 1, 9, 10, 12, 15, 17, 19, 21, 22, 24..29):

| field | value | from |
|---|---|---|
| Sender +0x2c | the shot's actor handle (e.g. 0x11acb5) | `0x29ba730(shot)` |
| Damager +0x138 | 0x11a142 (Peter) | action +0x50 (refreshed from the shot's +0x60) |
| Type +0x13c | 22 kWebImpact | action +0x14 |
| Amount +0x144 | 0.0 | damage (the config's `Damage` is not authored: 0) x action +0x34 |
| Knockback +0x150 / KnockbackAmount +0x154 | 1 kTwitch / 0.0 | the tier pick (`0x364b010`, distance below every tier's threshold) |
| KineticMultiplier +0x158 | 0.0 | action +0x48 (>= 0) |
| RequestFlags +0x160 | 0 | action +0x08 |
| IgnoreDuration +0x164 | not set (0) | action +0x44 not above 1e-4 |
| RequestId +0x168 | 0x1000600, +0x200 per hit (0x1000800, 0x1000a00, ...) | action +0x0c (changes by 0x200 per shot; its writer was not located) |
| StatusData +0x170 | count 1: type 0x15, amount 10.0, duration 0.0, action count not set | `0x3426110` from action +0x18 / +0x24 x +0x38 / +0x28 |
| ImpactImpulse +0x1c0 / ImpactVelocity +0x1c4 | 22.0 / 59.99 .. 60.02 (the shot's speed) | action +0x40, +0x54 |
| Weapon +0x1c8 / DamageHash +0x1cc / WeaponNameHash +0x1d0 / WeaponMacroType +0x1d4 | 0x9ca9 / 0xd3d7fd29 / 0xd3d7fd29 / 0 (WebShooter) | action +0x6c, +0x58 else +0x64, +0x68, +0x6e |
| CustomDataArray +0x180 | 1 entry in the event's own count; the action lists 2 template fields (WallStickDistance 0xe4844dab and the ReactType) | values not recorded |

The status amount is 10 for every tap (config StatusAmount 10 x falloff 1.0 x action +0x38 = 1.0); the damage tuner of the weapon's actor does not exist in this take (the recorded lookup of class 0xc25d1e0 found none).

### The web tracker over the take

Tracker objects (one per enemy; config in the dump): hunter A 0x11a284 / 0x2273adb0, B 0x11a1ca / 0x22737e40, C 0x11a27c / 0x2273a510.

| enemy | Threshhold | DecayRate / DecayDelay | adds in the take | what happened |
|---|---|---|---|---|
| A | 30 | 10 / s after 2 s | 3 (frames 3858, 3876, 3893), 10 each | 0 -> 30: **webbed** at 3893 (effect handle 0x2296de, source 0x2250b4 = Peter's HeroCharacter +0x1c) |
| B | 20 | 0 / never (DecayDelay -1) | 9 (4234 .. 4271, 5067 .. 5158) | webbed at 4252; re-webbed at 4271; the effect ended by 5067 (the tracker holds amount 0, blockout start 76.33 game s, +0x84 = 0) then webbed again at 5084 and re-webbed at 5102, 5122, 5139, 5158 |
| C | 30 | 10 / s after 2 s | 1 (6016), 20 from the splash | 0 -> 20 |

Per add the tracker changes (diff of the 0x500-byte images): `+0x40` 1 -> 0x29 at the first add (wake flags 8 and 0x20), `+0x54` the amount, `+0x5c` = 0 (it was 0.28 .. 0.30 s: the idle clock, ticking
per frame between hits), `+0x40c` (hit from in front) or `+0x410` (from behind) the same amount, `+0x41c` = Peter's actor handle (0x11a142), at the limit `+0x48` / `+0x4c` = the effect handle and the source id, and
past the limit `+0x440` (the overflow) grows. Three more calls are the base class's vf11 on another status: `tracker_add` at frames 6516, 6695, 6875 (amount 100 of limit 100, `+0xa8` = 0x2b = 43, sender 0x11a142 = Peter's own actor): not web.

### The reaction of hunter A to its third tap (the only fully recorded one)

| frame | what | source |
|---|---|---|
| 3892 | the third shot hits (joint 130); splash perk fires (count 2) | shot_vf48 |
| 3893 | tracker add 20 -> 30 (full): `StatusEffectBuildupEvent` (type 0x15, 100 %), effect created; HitReactGame handler runs with the shot's event (RequestId 0x1000a00, status 0x15 amount 10) | webbed_add, hitreact_event |
| 3894 | HitReactGame handler runs again with a **second** event: Type 0, RequestFlags 0x4000 (kFriendlyKnockback), DamageHash 0xda8cf860 = `StatusWebbedImpact`, no status, custom data 1 (the web effect's own damage event, queued by `0x16e6510`, `dq_3409830`) | hitreact_event |
| 3895 | `BotStateWallStuck` OnEnter 0x896610 with a request: damager 0x11a142, hash 0xda8cf860, a position (-693.5, 2.21, -2369) and a unit vector (-0.983, 0.059, -0.172) (the wall hit and its normal), +0x6c = 1.5 | wallstuck_enter |
| 3896 | HitReactGame handler with a **third** event: Type 22 kWebImpact, **Amount 100**, RequestFlags 0x160 (kNoIgnore, kReliable, kKill), KineticMultiplier 1.0, ResponseFlags 2 (kKilled), AmountInflicted 100, HealthPercent 0: the wall-stuck hunter is **killed** (the take's health hooks fired for Peter only, so the bot's own health component was not recorded) | hitreact_event |

There is no wall stick for B or C: B was in the open (9 m away), C was webbed by the splash only (amount 20 of 30). The one wall stick followed a **plain** third tap, not a charged shot (no charged shot was fired):
what decided it (the hunter stood in reach of a wall) is not proven; the WallStickDistance of the charged blast was not exercised.

### Corrections to round four

- The tracker's vtable is **0x535beb8** (data/re/vtables.tsv; 0x54bd2b0 is the class-name string). Its slot 11 is 0x16e5d60, slot 10 (the damage event handler) is the base's 0x16ae070.
- vf16 0x16e6510 is **not** the per-frame update. Slot 16 (+0x80) is `CreateEffect(this, source)`: it adds a StatusEffectWebbed component to the actor (0x28a42c0 with the class 0xb87a500) and builds the
  "StatusWebbedImpact" event. The decay is the base's batch update 0x16ae690 (single-tracker form 0x16aebe0), see below.
- The buildup event (0xf8b77e6a): +0x138 is the tracker's **status type** (+0xa8: 0x15), not an actor handle; the sender (the bus post's r8d) is the tracker's actor handle. +0x13c = amount / limit x 100; the base class also writes
  +0x140 = the amount added.
- `+0x439` (set by ShotWebShooter vf48 above ratio 0.65) was not seen read by anything in the Webbed vf11 / vf10 / update (the take: it stayed 0 on all three trackers: no hit reached 65 % with the web shooter out).
- HitReactGame's handler 0x69b780 is one receiver of the queued DamageEvent, not the only one: vf10 of the tracker has the shape of an event handler (event in, +0x288 response flags, the status entries) and took the web amount; its caller (the dispatcher that hands the queue's events to the components) was **not located**. In the take only hunters A and C had a HitReactGame call; B and the other targets none.

### The damage packet (ported with oracles)

Ported: `ShotActionDamage` vf2 0x364a600, vf1 0x364aa20, the event fill 0x364b440, the status entry 0x3426110 and the action refresh 0x364b750 / 0x364b230 (`port/shot/shot_damage.cpp`, `msm2/shot_damage.h`).

vf2 reads the nine "Collision" fields in the order 0x866571f (distance, then the tier pick 0x364b010), 0x9a97b7f1 (falloff, default 1), 0xcaf3eed (flag byte), 0x568973e3 (position), 0xc3272bc7 (normal), 0x21eb297b (target
handle, 8 bytes), 0x51261116 (target actor id, 4 bytes), 0x7ead9064 (joint, default -1), 0xae7d41bf (velocity -> direction). Defaults come from the shot's physics object (+0x20 velocity, +0x30 position; the static identity
matrix 0xa019980 without one): position, normal = -velocity, direction = velocity. The direction is normalised with the robust idiom unless every component is below 0.01, then it is the object's velocity over its
speed (+0x78) or (0, 0, 1). The target is the 8-byte handle's entity, else the 32-bit id's actor (in the take every target came through the 32-bit form). vf2 skips the build when the damage, status and third amounts
are all below 1e-4 and the action has no template fields.

vf1 (order of MSM2's calls): the refresh 0x364b750 (action +0x5c from the shot's +0x10c; the weapon actor's WeaponBase component gives +0x64 hash, +0x6e macro type, +0x6c id; 0x364b230 re-derives the shot from its actor:
+0x50 the shooter, +0x54 the speed of the motion's velocity, +0x4c, +0x60), the shooter must resolve and be the player's (or the action's flag 0x80), the weapon actor's DamageTunerBase (0xc25d1e0, vf +0x50 three times:
damage, status, third amount; if the amounts were above 1e-4 and the tuner took them all away the hit does nothing), the queue allocator by data (0x34098f0 with a joint, 0x3409830 with position data, 0x34097e0 bare), the sender,
`0x364b440`, the weak-spot test (0x342b650 with the crc of "head" 0x37519912: if the zone says head the amount x action +0x30), the third amount restored, and the post call vf3 0x364ae00 (gated by action +0x3c > 1e-4:
the explosion's second event; a no-op for the web shot).

### The status tracker (ported with oracles)

Ported (`port/status/status_tracker.cpp`, `msm2/status_tracker.h`): the damage event handler (vf10 0x16ae070) with vf19 0x16ae560, the base AddStatus (vf11 0x16ae270), the Webbed AddStatus (vf11 0x16e5d60), the
update (batch 0x16ae690), the blockout (0x16ae4e0) and the Webbed effect end (vf18 0x16e6a80). Config: `msm2/status_config.h`.

- vf10: ignores an event whose ResponseFlags (+0x288) have a bit of 0xf0, or while the tracker is blocked (vf +0xb0: now < +0xa0); sums the status entries whose type is the tracker's (+0xa8, or its remap 0x34267d0): amount,
  the largest duration and action count; x the incoming modifier (vf +0xa0 = +0x68); above 1e-4: the damager's actor resolves; the tracker stores duration / action count / amount (+0x88 / +0x90 / +0x8c), copies the event's
  identity (vf19) and calls vf11 (this, amount, source id) where the source id is `+0x1c` of the Bot, HeroCharacter or Component of the **topmost** actor the damager is attached to.
- Webbed vf11: the resistance (+0x444 > 0: after +0x3b8 seconds without an effect it is reset; the amount x (1 - resistance)); the limit +0x58 is recomputed by the config query 0xbeac40 from Threshhold +0x350 (the identity in the
  take); a positive amount on an empty tracker wakes it (flags 8, 0x20) and starts the web shell (`_webImpact_initial`); the source's position against the actor's facing (+0x20.. of its physics object) sends the amount to
  +0x40c (front) or +0x410 (behind); +0x54 = clamp(amount + +0x54, 0, limit), +0x5c = 0; the buildup event; below the limit vf23 and done; at the limit the overflow +0x440 = clamp(over + overflow, 0, limit) and either the
  running effect (same source: RefreshMode 1 takes the overflow once it reaches the limit, else the duration = clamp(amount / limit x 0.5 x full + the effect's remaining, RefreshMinTime, full) with full = vf +0x78 x +0x6c;
  `0x16c6f90` sets it and `TargetReWebbedEvent` posts) or a new effect (vf16, shell `_webImpact_full`).
- The update (per running tracker, dt x +0x18): without an effect the idle clock +0x5c = max(dt' + idle, 0) and, with DecayDelay (+0x60) >= 0 reached, amount = max(amount - dt' x DecayRate (+0x64), 0), the wake flag 8 clears at
  0; with an effect whose component is gone (or of another source) the effect-ended virtual runs (Webbed: +0x428 = now, +0x40c / +0x410 = 0, shell reset, flag 0x20 clears, then the blockout: +0x80 = now, +0x84 =
  +0x78 x +0x74 + a jitter of +-|+0x7c|), amount and effect clear.

Config (from the install): the tracker's Prius is built by Bot::vf105 0x3e88d0 from the bot's BotConfigStatusEffects (ThugBot > BotConfigData.StatusEffectsConfig): Threshhold <- WebbedThreshold (+0x57c), DecayRate <- WebbedDecayRate (+0x58c),
DecayDelay <- WebbedDecayDelay (+0x590), RefreshMinTime <- +0x594, StatusDurationModifier <- WebbedDurationMod (+0x598), BlockoutDuration <- WebbedBlockoutTime (+0x59c), resistance gain / max / reset <- +0x580 / +0x584 / +0x588,
RefreshMode <- +0x5a8. The Kraven melee hunter's actor (`characters/enemy/enm_kraven_unarmed/actors/enm_kraven_melee.actor`) names `configs/statuseffectsconfig/kraven_base_enemy_statuseffectsconfig.config`: WebbedThreshold 30,
WebbedDecayDelay 2 (the rest unauthored: DecayRate 10, ResetTime 20, the others 0 / default were read back from the trackers). Trackers A and C of the take match it field for field
(`status_webbed_config_replay`). Tracker B (threshold 20, DecayRate 0, DecayDelay -1, StatusDurationModifier 1) matches **no config in the install**: no BotConfigStatusEffects authors WebbedThreshold 20 with
DecayDelay -1 (all 51 status configs were scanned); its source is unknown (another enemy type of the yard; the Prius class defaults are 100 / 0 / -1, so not those either). The class defaults of BotConfigStatusEffects
are not in the install's data (as for the other config loaders here); the loader keeps the values the tracker held.

StatusEffectWebbed (what the tracker creates at the limit): `0x16e6510` adds the component (class 0xb87a500, vtable 0x54b8ff8: vf0 0x16c62c0 ... vf11 0x16aed20), reads the global config (Duration 4 s, EffectBlendSpeed 0.2,
EffectBlendTime 0.5), the source's perk components (0xb6b07f0, 0xb6b5690) and posts the StatusWebbedImpact damage event (hash 0xda8cf860, type 0, flags kFriendlyKnockback) of frame + 2 in the timeline. Read only, not
ported (about 300 instructions).

### From the event to the reaction (recon; nothing here is ported or oracle-checked)

1. The DamageEvent is queued (the global queue 0xa053210) and delivered next frame to every component of the target that handles damage events: the status tracker (vf10 above) and the target's HitReactGame (ClassInfo
   0xadf08f0, slot 12 0x6995d0 -> 0x69b780). HitReactGame's handler: wakes itself (flag 0x10), stores the damager (+0x3c8), classifies the event with `0xbe08d0` (the event's "special react" kind; 3, 4 and 0x38 stamp +0x3a8 with the
   game time, 0x27 stamps +0x3b0), hands the event to the sub-target manager (+0x350: which hit zone), counts hits (+0x3dc, gate `0x69c4d0`), posts event 0x2847fe63 with the kind (kind 0x79 reads custom data 0xa0fb18ac
   and calls `0x342a450`), marks the headshot / quiet react (template 0x216ac58e or 0x5e8211fa: +0x3c5) and calls **vf +0xa0 of the component at +0x330** with the event.
2. That component is the BotReactionGraphManager (vf20 0x695ec0): it finds the BotReactGraphComponent at +0x98 and calls `0x4c8330(component, event)`: the **same react graph machinery as the melee packet**: it picks the
   result slot (+0x16b7c), runs the graph on the event through `0x4c8df0` (the DamageIncoming starts, then the synced / full-body / attack-response / partial picks, kept in the result at +0x9188 + 0x42a0 x slot) and
   hands the result to the behavior (BehaviorBotReactGraph vf15 0x4a9080 executes it). The react context's packet image (`ReactContext::kPacket`, `msm2/bot_react.h`) is a DamageEvent: +0x138 damager, +0x150 knockback,
   +0x1cc damage hash, so the existing `ReactGraph::Incoming` / `Output` run on a web event unchanged once the host fills the context from it. What the existing port does **not** cover for a web hit: the context
   builder for an event without a melee move (kCdMove absent; `ReactWorld::PacketMove` null), the special react and custom data lookups for the web values (`SpecialReact` WebBlast = 56 in enum e1b3ed6c; the hunter's graph
   has 5 CheckSpecialReactSwitch nodes (ids 248 .. 252; 252 leads to BotReactWebBlanket / Generic / LimitKnockback), one CheckSpecialReact (8), and 5 CheckCustomDamageDataExists nodes whose names are hashes; their
   tables were not decoded), and the bot states of the web nodes.
3. The graph's web nodes (hunter graph, `data/gta/tuning/react_hunter.twam`): BotReactFaceWeb (2, fed by CheckSkillEquipped), BotReactWebBlanket (2: one fed by a CheckSpecialReactSwitch), BotReactAttachedToWeb (1),
   BotReactWebStruggle (1, fed by a CheckSpecialReactSwitch), BotReactWebFaceStruggle (2, fed by CheckWAMTargetFlags), BotReactStuckToAttacker (2: one fed by a CheckSpecialReactSwitch), BotReactKnockdownWebbed (1, fed by
   CheckSkillEquipped). `gta/plugin/src/msm2host/enemy.cpp` already hosts every one of these node classes by their driver clips (a stand-in: MSM2's BotState motions of them are not ported), so a pick of the graph for a
   web event would play the node's clips and end in GTA's AI standing (struggles) or GTA's ragdoll (the knockdown ones).
4. The wall stick is **not** a graph node. BehaviorBotReactGraph vf4 0x4a84d0 (per frame) calls `0x4b2810` (a "try a webbed reaction" check: the behavior's +0x3b0 / +0x3b1 / +0x3b2 flags, the effect component 0xb87a000's
   state, then the pending hit-react request record from `0x62c030` whose kind +0x34 in 5 .. 7 goes to `0x4bd5f0`) which builds BotStateWallStuck's request from the Webbed tracker (class 0xb87d740, `0x16e7b70`) and the
   event (an arm / wall probe `0x4c1640` with the hero's position and the actor's matrix, the tracker's ids) and requests the state (class info getter 0x3f65f0; through the ring at 0xc1e3d80 or `0x327c590`). The take's
   request had the damage hash 0xda8cf860 (the StatusWebbedImpact event, not the shot's own) and the probe result (position + normal). BotStateWallStuck OnEnter 0x896610 (2728 bytes) then finds the PhysicsComponent
   and queues the kill event of frame + 4 (Type 22, Amount 100, kKill). Who reads WallStickDistance (0xe4844dab): not found; the take's plain tap stuck a hunter without it, so for plain taps the probe's own range is used.
   Not read to the end: 0x4b2810's gates, 0x4bd5f0's probe (`0x4c1640`, `0x9fa520`), BotStateWallStuck's Update (vf4 0x897640, vf10 0x897b80, vf11 0x898090, vf12 0x897d60).


## Round six: the reaction of a webbed enemy (claude-webshooter, take dev/webshot-4)

Take: `harness/fight.py dev/webshot-4`, specs shot_target2 + shot_target + shot + health + the state spec; 3822 frames at 60 fps; frame numbers below are the recording's. Extractors: `data/scratch/claude-webshooter/b*.py` (not committed).
Bot names: `data/re/classinfo.tsv` (the SetState class info is `rdx - image base`, +0x60 or not), anim classes of the hunter: `data/anim/graph/hunter_classes.tsv`, hashes: `data/re/hashnames.tsv`.

### Which presses fired

RB (pad button 0x200) pressed 16 times. A tap fires 8 frames later (press -> `firing_enter` 5 frames -> `weapon_vf43` 3 frames; `weapon_fired` the same frame):

| press (frames) | what | shot (fire frame -> hit frame) | target |
|---|---|---|---|
| taps 3400, 3418, 3436 | 3 taps | 3411 -> 3413, 3425 -> 3427, 3442 -> 3444 | world (0.2 - 0.5 m, no actor) |
| taps 3945, 3963, 3981 | 3 taps | 3953 -> 3961, 3968 -> 3976, 3986 -> 3995 | hunter A 0x11a2a3 (6.9 - 7.1 m, joints 3, 126, 3) |
| hold 4379 .. 4468 (1.5 s) | **no shot** | | |
| hold 4849 .. 4998 (2.5 s) | **no shot** | | |
| taps 5381, 5399, 5417 | **one** shot | 5389 -> 5393 | 0x11a29d (2.4 m, joint 3): a bot with no web tracker |
| hold 5757 .. 5816 (1.0 s) | **no shot** | | |
| taps 6197, 6215, 6233, 6251 | **three** shots | 6205 -> 6207 (0x11a29d, 1.1 m), 6220 -> 6225, 6238 -> 6243 (0x11a238, 3.6 / 3.4 m) | |

What the weapon decided. `weapon_vf22` (WeaponWebShooter's try-fire, 0x1886870) runs every frame once per trigger (r9 = trigger index 0..5: right / left default, right / left charged, right / left perfect dodge) and returns al = 0 or 1.
- During each of the **three holds all six triggers returned 0 on every frame**, the charged ones (2, 3) included, and the weapon object (`this`, 0x300 bytes) does not change at all (no charge counter, no timer lives there). The charge never started.
  The cause is not in this take: the input word (WeaponGame vf92 0x1859a30), the can-fire test (vf +0x2b8 0x1857a80) and the charge test (vf +0x190 0x1857c40) are not hooked. shot_target3.spec asks for them (weapon_input, weapon_canfire, weapon_chargetest).
- For a tap the right trigger (0) returns 1 about 4 frames after the press (3404, 3422, 3440, 3949, 3966, 3984, 5385, 6201, 6218, 6236) and the left one (1) in the frames where it alternates; a fire follows (`firing_enter` 3408, 3422, 3440, 3950, 3966, 3984, 5386, 6202, 6218, 6236).
- Taps that did **not** fire: the 2nd and 3rd of 5399 / 5417 and the 4th (6251): trigger 0 / 1 returned 1 for 10 - 12 frames each (5403 .. 5414, 5421 .. 5432, 6254 .. 6265 ...) but the hero's firing state never entered (firing_enter = 10 = the shots). So try-fire said yes and the hero side
  (HeroTransitionManager +0x688 / HeroWeaponStateFiring, ammo 8 with a recharge of 1 / s after 2 s: nine shots were fired before 5399 within 30 s) refused. Unresolved here.

### Every hit and every tracker

| # | hit | target | joint | tracker history |
|---|---|---|---|---|
| 1 - 3 | 3413, 3427, 3444 | world | -1 | no actor |
| 4 | 3961 | hunter A 0x11a2a3 (tracker 0x22739860, limit 30, decay 10 / s after 2 s) | 3 | add at 3962: 0 -> 10 (behind) |
| 5 | 3976 | A | 126 | 3977: 10 -> 20 (behind) |
| 6 | 3995 | A | 3 | 3996: 20 -> 30 (front 10, behind 20): **webbed**, effect 0x2297ab (source 0x2250f4 = Peter's HeroCharacter +0x1c); splash perk (3rd consecutive hit) |
| (splash) | 3995 | neighbour 0x11a1e1 (tracker 0x227368f0, limit 20, no decay) | | 3996: **0 -> 20 of 20 at once** (the splash's status 0x15 amount 20): webbed, effect 0x2297ac; `SplashZoneWebbedUpEvent` (0x945790ed) posted |
| 7 | 5393 | 0x11a29d | 3 | no tracker (a bot without StatusEffectTrackerWebbed) |
| 8 | 6207 | 0x11a29d | 42 | no tracker |
| 9, 10 | 6225, 6243 | hunter 0x11a238 (tracker 0x227375e0, 30 / 10 / 2) | 3, 3 | 6226: 0 -> 10, 6244: 10 -> 20 (behind); nothing further in the take |

The bot-side hooks fire only for A, its neighbour and 0x11a238; the second tracker type (limit 20, DecayRate 0, DecayDelay -1) belongs to the neighbour 0x11a1e1 (the "B" of round five: a different enemy type that was webbed here by the splash, so the take now also shows B's full webbing).

### Hunter A, frame by frame (state machine 0x22997370, HitReactGame 0x2282b230, react component 0x22b080c0, behavior 0xd26bd10, state object 0xd26ab08)

| frame | what | hook |
|---|---|---|
| 3961 | shot hits A | shot_vf48 |
| 3962 | tracker add 0 -> 10; buildup event; `_webImpact_initial` shell created; HitReactGame handler with the shot's event (RequestId 0x1000600, status 0x15 amount 10); **BotReactGraphComponent::OnDamage 0x4c8330** (`react_event`) runs the graph twice on it (`react_run`, context slots 0x22b0c3c8 and 0x22b14908: the DamageIncoming run and the DamageImpact run, the context flag +0x2c0 = 0); the machine gets **BotStatePlayAnim, class 0xcf81507a = `StandToTense`** (params 144 bytes: speed 1.0, blend -1; the same call for a second hunter at 3966 plays `Idle_Fidget`) | webbed_add, hitreact_event, react_event, react_run, bot_setstate |
| 3977 | second add 10 -> 20: same events, **no state change** | |
| 3996 | third add 20 -> 30 (full): `tracker_effect` creates the effect (0x2297ab; own handle +0x1c, source +0x48, damager +0x4c = Peter, **+0x50 / +0x54 = 4.0 / 4.0: remaining and duration 4 s**, +0x58 = 1, +0x5c = 2, +0x78 the damage hash), `effect_enter` (StatusEffectWebbed vf0 0x16c62c0), shells `_webImpact_full` + `_webImpact_initial`; the neighbour's splash webbing (above); react graph run on the shot's event (ctx +0x2c0 = 0); `react_exec` (BehaviorBotReactGraph vf15) -> **BotStateHitReactGame** requested: params (148 bytes) hit zone `chest`, direction `kAny`, range `kRangeMedium`, weak spot `kHitWeakspotFalse`, floats (0.7, 0.61 and -1 / 1) -> OnEnter (`bot_hitreact_enter`) | |
| 3997 | HitReactGame handler with the **second event**: Type 0, RequestFlags 0x4000, DamageHash 0xda8cf860 `StatusWebbedImpact`, queued by `tracker_effect` (`dq_3409830`); graph runs (ctx +0x2c0 = 0x10 = reacting, +0x2cc react name = 0xd3d7fd29 the shot's hash, knockback level 0); `react_exec` -> **BotStateHitReactGame again** (same keys, +0x58 = 1.5) | hitreact_event, react_event, react_exec |
| 3998 | `react_exec` a third time; `webbed_try` (BehaviorBotReactGraph 0x4b2810, returns 1) and `wallstuck_request` (0x4bd5f0, returns 1) build the request; **BotStateWallStuck requested and entered** (`bot_setstate`, `wallstuck_enter` 0x896610) | |
| 3999 | the **kill event** arrives: HitReactGame handler + graph run: Type 22, Amount 100, RequestFlags 0x160 (kNoIgnore, kReliable, kKill), KineticMultiplier 1, damage hash 0, ResponseFlags 2 (kKilled), HealthPercent 0, ctx +0x2cc = 0xda8cf860; BotStateWallStuck's update (vf10) runs this frame **and every frame to 6735** | |
| 3999 .. 6735 | 2737 consecutive update calls of one state object: the pinned hunter is never released within the take (the take ends at 6735); no other state is requested for A | wallstuck_update |

The wall stick's request (`wallstuck_request` `req`, 0x7c bytes built on the stack by 0x4bd5f0 and handed to SetState): the wall point (-693.46, 2.2145, -2368.8), the wall normal (-0.9283, 0.1243, -0.3503), 17.43 and 13.38 (floats at +0x18 / +0x20), kind 5 (+0x34), the same
values that webshot-3 saw (the same wall). The three shots hit A at (-694.51, 2.51, -2369.54), (-694.72, 2.48, -2369.69), (-694.56, 2.40, -2369.43): the wall point is 1.28 - 1.56 m from the hit point and 1.26 - 1.51 m behind it along the
wall normal, in the shot's travel direction (the shot flew along +x +z). BotStateWallStuck's state copy of the request (state +0x78..): +0xa8 damager 0x11a158, +0xac damage hash 0xda8cf860, +0xb0 wall point, +0xbc normal, +0xc8 a second vector (0.116, 0.992, 0.0439:
the wall's up), +0xd4 joint, +0xdc **kind 5** (selects the clips, below), +0xe4 **1.5** (a distance, the probe length; the template field WallStickDistance 0xe4844dab recorded on the plain shot's event is **1.0** (15 `cd_set` calls), the charged blast's config value is 2.5: 1.5 = 1.0 x 1.5 is a guess).

### What BotStateWallStuck does (read from the disassembly, not ported)

- OnEnter 0x896610: the state base (0x32e8060), the request into the state, handles; the hit joint's id (0x2afca60); the hit react component (0xadf08f0) of the bot is told the stuck pose is taken (0x69cb80); by kind (state +0xdc, from 0x4bd5f0):
  kind 5 -> intro **React_Webbed_ToWall_Low** (0xfb278de1), loop **React_Webbed_Wall_Low** (0x84f6e164), end clip **React_Webbed_Partial** (0x5ebf400e); kind 6 and every kind but 8, 9 -> intro **React_Webbed_ToWall** (0xcbdf4a0c), loop **React_Webbed_Wall**
  (0xa8b8dd7f), end clip Partial; kind 8 -> no intro, loop Wall, Partial; kind 9 -> no intro, loop Wall, no end clip. Kinds 7 and 8 also set the anim graph tag 0x4548da6 (kDirection) to kDirectionUp / Down (0xfc9d388b / 0xc5de725a) after a hit-direction test.
  The intro / loop classes go to the anim graph as one request (AnimGraph_Request 0x28c7080 on the bot; blend), with the event `AnimWallStuckOffsetEvent` read from the entity config (EntityConfig_FindWingsuit-style lookup 0x3256dd0 with the hash 0x5a0dcf25) giving the
  offset of the body to the wall (state +0x1d8 = 0.165 default, 0.1 for kinds 7 / 8, else the event's value).
- Then the bot's mover is switched (flags +0x154 / +0x77c |= 0x222f0, bits 10 .. 13 cleared and 5 set) and the body is placed (its position, `vf +0x80` of the mover, stored at +0x148).
- **OnEnter queues the kill itself**: a DamageEvent through `0x34097e0` (bare): Type 0x16 (22), Damager = the request's damager (else the bot's own handle), RequestFlags **0x160**, template fields 0x6dfb1922 (byte 1) and, if state +0xf0 bit 3, 0x6ed5551d; with the request's damage hash a `CustomDamageOriginalDamageCause`.
  This is the frame +1 event above (the amount 100 is the damage system's, the hunter's health 50 goes to 0).
- It posts a bus event (hash 0x5534a09, "BotWallStuckEvent") with the hit data (wall point, normal, the up vector, the joint, the probe length): the event the UI / mission code hears. Kind 7 and +0xd8 <= 2 are flags in it (+0x1d8 / +0x1d9).
- The update (vf10 0x897b80, every frame): while the hero is not in a state that ends it (vf +0x38 false), the two probe helpers 0x8970c0 / 0x8971c0 (rays or sweeps issued to the collision system; the results are read back with Coll_GetResult at state +0x11a / +0x11e) and, by +0xf4, 0x898750 (0) or 0x898430
  (1); if the end clip is set (+0x1c8) both probe hits must lie within 0.25 m of the wall plane (point +0x194, normals +0x1a0 / +0x1ac); if either lies farther the wall is gone and the **React_Webbed_Partial** clip is requested once (the pinned bot peels off / drops). In the take the plane held for 2737 frames.
- OnExit is the shared base (vf5 0x3bc780). Nothing in the state ends it by itself.

Not ported, only read: the request builder 0x4b2810 / 0x4bd5f0 (how kind 5 is chosen and the wall probe 0x4c1640 with the shot's direction and the 1.5 m length), the probe helpers, 0x898430 / 0x898750.

### The ReactContext of a web hit (what 0x4c58c0 fills; compared with the host's `HostEnemies::context`)

The context is `0xbe0` bytes. From the 18 `react_run` contexts (the first 0x300 bytes are in the take; the candidate list at +0x8d8 and the flags at +0x8d4 are beyond them):
- +0x00 a vtable, +0x08 = 1, +0x0c the bot's handle, +0x18 a run counter (0x1ab, 0x1ad, ... : the two slots of one event get consecutive ids), **+0x20 the bot's handle**, then **+0x28 .. +0x2c0 a copy of the DamageEvent** (0x298 bytes; the array headers at +0x8, +0xc, +0x18, +0x48 .. +0x1c8
  differ from the original because the copy re-allocates its arrays; the scalars are identical). So `kDamager` = packet +0x138, `kKnockback` = +0x150, `kDamageHash` = +0x1cc are not separate fields: they are the copy's. The host's context (enemy.cpp) fills only those three scalars and leaves the packet image zero: every graph check that reads the packet beyond them
  (the status list, the custom data, the template fields, the weapon id) sees an empty event.
- +0x2b0 .. +0x2bf: four values from the component at the behavior's +0x16b0c (dwords +0x58, +0x68, +0x78, +0x88 of it), +0x54c a byte (+0x94). +0x2c0: **flags**: 0x4 aware (hunters that watch the hero), 0x10 reacting; in the take 0 for A until the second event, 0x10 from the 3997 run on. +0x2c4 the movement state (1 for the aware ones: from the mover component's +0xec),
  +0x2c8 8 bytes from 0xfc33d0, **+0x2cc the react name** (the damage hash of the reaction in progress: 0xd3d7fd29 during A's hit react, 0xda8cf860 after the second event), +0x2d8 / +0x2dc the combo names (0x52009fb9 / 0xf51a61c2 for the hunters that were in a combo), **+0x2e0 a float** (7.0e-5 and 1.4e-4 in the take, 0 in the others; its meaning was not determined), **+0x2e4 = 2** (the damager's WAM state bits: Peter's state when the shot hit).
- What the packer reads from the bot (the 0x4c58c0 head, read): the damager's actor (the event's +0x138), the bot's HitReactGame (+0x16b10: its mover +0x6e0 height), +0x16b14 (flags), the hit history, +0x16b18, +0x16b1c (HitReactGame +0x3dc the hit count into +0x320 / +0x52c), +0x15024 / +0x15028 (two dwords of the behavior), many more up to +0xbd8.
  A web event differs from a melee packet only in the copied image: Type 22, no move custom data (`kCdMove` absent: `ReactWorld::PacketMove` null), a status entry, template fields (WallStickDistance, ReactType), knockback tier 1 (kTwitch) and 0 for the StatusWebbedImpact event.

### What the existing ReactGraph needs for a web hit (located, not yet exercised)

The hunter's graph (react_hunter.twam, 374 nodes) has for web events: 5 BotReactCheckSpecialReactSwitch nodes (ids 248 .. 252; 252's four outputs are BotReactWebBlanket, BotReactGeneric, an OrSignal and BotReactLimitKnockback), one CheckSpecialReact (value 8), 5 CheckCustomDamageDataExists
nodes (hash names), BotReactCheckKnockbackLevels (14), BotReactCheckHitReacting (the ctx +0x2c0 bit 4), CheckAlreadyReacting (+0x2cc). All these node types are already handled by `msm2::bot::ReactGraph`'s handlers (bot_react.cpp covers the check set of the melee hits, and CheckSpecialReact / CheckCustomDamageDataExists are among them: `ReactWorld::SpecialReact`, `CustomData`).
What the take shows the graph did for A: the react runs produce no synced reaction and the attack reaction the behavior executes is **BotStateHitReactGame** with keys (chest, kAny, kRangeMedium, weak spot false) both for the shot's event (only on the full webbing) and for the StatusWebbedImpact event; the first tap produced the PlayAnim `StandToTense` (a state request in the same frame as the graph's runs; which code requested it was not recorded). The graph's node picks themselves (the candidates at +0x8d8) are beyond the dumps: shot_target3.spec dumps the whole context after the run.

The **special react** the graph's CheckSpecialReact / Switch nodes key on is `0xbe08d0(event)`: the value of the event's custom data entry `CustomDamageSpecialReact` (hash 0xb99a12e5, 2 bytes {1, value}; enum e1b3ed6c) or 0. `hr_kind` (243 calls): the web shot's event (Type 22, hash 0xd3d7fd29) -> **3 = WebShooter** (137 calls; the shot's vf0 sets the entry: 14 `cd_set`
{0x0103}), the StatusWebbedImpact event (Type 0, hash 0xda8cf860) -> **5 = StatusWebbedImpact** (16), every other event -> 0 (the kill event Type 22 / hash 0, the splash event Type 21, bullets, melee). The host's `ReactWorld::SpecialReact` (enemy.cpp) throws on any such entry; a web hit needs it answer 3 and 5. The other template fields of the web events in the take
(`cd_set`, 409 calls): HitPauseTime 0xa0fb18ac = 0.1, SourceLocatorName 0x58c28db, WallStickDistance 0xe4844dab = 1.0, 0x7e9933b2 {1, 1}, 0x3b53413e (2 or 5), 0xd91c3262 / 0xa207283 (the action's +0x5c / +0x60 ids), and the kill event's `IsWebBlanket` 0x6dfb1922 = 1 (BotStateWallStuck OnEnter sets it: every wall stick of this kind is a "web blanket" kill).

### StatusEffectWebbed (the effect the tracker creates): recon

Recorded: created at the full webbing (`tracker_effect` 0x16e6510, `effect_enter` = vf0 0x16c62c0) with remaining and duration **4.0 s** (+0x50 / +0x54), scale 1.0, a source id, the damager (+0x4c) and the damage hash (+0x78: the shot's 0xd3d7fd29, or 0x4f6e95f7 for the splash's), and its own handle at +0x1c (= the tracker's +0x48).
Read: vf0 resolves the bot (0xad6ec60), the HitReactGame (0xadf08f0), PhysicsComponent-like 0xae7ecb0 / 0xba9e3a0 and registers five message listeners (0x29b9ef0 on the globals 0xba90728, 0xba4a6e0, 0xc275af0, 0xc275b00, 0xc26b818), posts a bus event (0x2a3eea0) and queues nothing else; vf3 (OnStop 0x16c6660) removes them and calls HitReactGame's helpers
`0x69c8e0` and `0x7072e0`, a component 0xadfaa00 and 0xa49560. It does not request a bot state itself: the take shows the states come from the behavior (BotStateHitReactGame) and, near a wall, the wall stick. For a webbed hunter away from a wall the take has **no example**: the neighbour 0x11a1e1 (webbed by the splash at 3996) has no non-Stand state request in the `bot_setstate` records until frame 4075 (a BotStateFace on another machine, 0x2299ff80, which may be it: machines were not matched to actors). The effect's end (the tracker's `UpdateTracker` sees the effect component gone) is `WebbedEffectEnded` (ported). Not ported.

## Round seven: BotStateWallStuck, ported (claude-webshooter, takes dev/webshot-5 and dev/webshot-4)

Code: `port/botstate/wall_stuck.cpp`, `port/include/msm2/wall_stuck.h` (namespace `msm2::botstate`); tests `tests/botstate` (`botstate_wall_oracle` 1M cases, `botstate_wall_replay`, `botstate_wall_enter_replay`). Every function of the state's vtable that does anything is ported (slots 2, 4, 7, 10, 11, 12;
slot 5 is the shared `0x3bc780`, a bare `ret`: **the hook `wallstuck_exit` is the hot base OnExit of every bot state, not this state's own exit**). The state object is 0x1e0 bytes (the recorded dump is 0x300: the rest is the base class).

### Corrections to round six
- The helpers `0x8970c0` and `0x8971c0` are **not probes**: they are the joint matrix (the target joint's world matrix into +0x154; the object's own matrix without a joint, the static identity without an object) and the plane (the request's point / normal / up through that matrix into +0x194 / +0x1a0 / +0x1ac, the two axes normalised
  by the max-scaled scheme). The probes are **`0x8962d0` IssueArmChecks** (vf12): two sweeps issued each late update until the end clip was requested (below). Round six's "both probe hits must lie within 0.25 m of the plane" is right, the issuer was wrong.
- `0x898750` / `0x898430` are the placement (phase 0) and the held body (phase 1); the move itself is `BotStateBase` vtable slot 20 (`0x32e8710`), the animation graph's warp request is `0x28c7f70`.
- In the takes the request's `+0xd8` (second joint) is 0, not -1: the contact event 0x8197b7f2 of the placement never posts, and the late update creates a **web patch** (`0x16cd010`, below) once the body is within the probe length (1.5) of its target.

### Layout (state offsets)
request copy +0x78 .. +0xf4 (request +0x00 .. +0x7c): +0x9c target handle (u64; +0xa4 its 32-bit form), +0xa8 damager, +0xac damage hash, +0xb0 point, +0xbc normal, +0xc8 up, +0xd4 joint (i16), +0xd8 second joint (i32), +0xdc kind, +0xe4 probe length (1.5), +0xe8 / +0xec two dwords (+0xec: patch attach mode 0 / 1 / 2), +0xf0 flags (bit 0: warp start in OnEnter, else the peel-off at once; bit 1: the placement peels off when placed;
bit 2: the kill event gets the custom damage cause (0xbe0b30); bit 3: it gets the template field 0x6ed5551d; bit 4: the warp speed floor 17 becomes 5; the kill event's IsWebBlanket 0x6dfb1922 is always set);
+0xf4 phase (0 placing, 1 held / peeled), +0xf6 state bits, +0xfc own handle, +0x100 / +0x104 / +0x108 component handles of the target (0xbe27550 / 0xbae9a10 / 0xad98650), +0x10c warp time, +0x110 warp hold (config float 0xfaac5e2, at least 0.033), +0x114 first contact, +0x115 patched, +0x116 push-off query,
+0x11a / +0x11e the arm probes, +0x124 .. +0x144 actors (u32[8]) and +0x144 / +0x145 their count / collected, +0x148 mover position, +0x154 matrix, +0x194 / +0x1a0 / +0x1ac world point / normal / up, +0x1b8 ended, +0x1bc direction tag, +0x1c0 / +0x1c4 / +0x1c8 intro / loop / end clip, +0x1cc joint record, +0x1d0 distance, +0x1d4 warp speed, +0x1d8 offset, +0x1dc end clip requested.

### The exact placement (what the state does to the body, from the request's wall point P, normal N, up U)
1. **World plane** (`TransformPlane`, after `UpdateJointMatrix`): P', N', U' = P, N, U through the target joint's matrix M (row vectors: v M, the point with M's translation; N' and U' normalised as m = max(|z|, |y|, |x|), v / m, / sqrt(sum of squares)). In the takes the joint is -1 and M is the identity, so P' = P, N' = N, U' = U.
2. **Target of the body's pivot**: `T = P' + offset * N'`, offset = **0.165** (kinds 5, 6, 9 and others), **0.1** (kinds 7 and 8), replaced by the AnimWallStuckOffsetEvent of the bot's entity config for the loop clip when the config has one (`0x3256dd0` with hash 0x5a0dcf25; the takes show 0.165).
3. **The body's pivot**: `Q = root translation + s * root row 1` (the root object's matrix: translation at +0x30, its second row at +0x10), `s` = **0 when the graph tag kDirection (0x4548da6) is kDirectionUp or the kind is 8, 1.0 for kind 5, 1.25 otherwise**. (The takes: kind 5, s = 1.0.)
4. **Directions** (`Directions`, 0x8960f0): forward F and up G by (tag, kind): tag kDirectionNorth (0x3444af63): F = -N', G = U'; else kind 8: F = U', G = N'; else tag kDirectionUp: F = U', G = -N'; else F = N', G = U'. OnEnter sets the tag: kind 7 -> kDirectionUp; kind 8 -> kDirectionDown (0xc5de725a, after setting 0xd2af81f0 = 0x85e3862c when it was North); others keep it (the takes: tag 0xa97bead5, so F = N', G = U').
5. **Warp**: OnEnter with flags bit 0 (all takes) plays the intro clip (kind 5: React_Webbed_ToWall_Low fb278de1; 6, 7 and others ToWall cbdf4a0c; 8, 9: none), computes `hold = max(config 0xfaac5e2, 0.033)` (+0x110) and the warp speed `max(17 (5 with flag bit 4), len)` where len is the mover's position vector's length scaled by its cosine with the unit direction pivot -> target when that cosine is
   not above 0.707 (+0x1d4), blends the graph by clamp(hold / (distance / speed), 0, 1) and sets the phase 0. Per frame (phase 0, `Placement`) it asks the graph's warp (`0x28c7f70`, a 0x4c-byte block: target T, direction F, pivot Q, 1e30 x3, speed x2, 100000 x2, +0x10c, +0x110, 0x01010000) for the root's position delta and direction; **once the graph's warp time reaches +0x110
   the delta is exactly `T - Q` and the direction F**. The mover is told (slot 20): position delta, direction F, up G, dt; the mover builds the basis `BasisFromDirection(F, G)` (0x311d2f0) and places the body (0x3514690). The distance Q to T goes to +0x1d0. When the graph says the warp is done (`0x28cb900(0.05)`) or (placed and flag bit 1) the **peel-off** runs (0x897670: releases the loop clip, posts bus 0x33b7c4b7, sets phase 1). Phase 1 (`Peeled`) holds the body at the same `T - Q`, F, G every frame and runs the push-off cast.
6. The wall plane test of the update: the end clip React_Webbed_Partial (kind 5, 6, 7, 8, others; none for kind 9) is requested once when the arm probes' hits are not both within 0.25 m of the plane (a probe without a result counts as off).

### IssueArmChecks (the probes), per late update until the end clip was requested
Filter: the bot's group and the bot itself ignored (flag bit 0 of byte +0x14 cleared). With R = Anim_JointMatrix(root, 0x33e832a0) x root matrix: the root's side joint T = R translation, a = 0.3 * (root row 0), w = -5 * N', u = 0.5 * U'. Sweep A from T + a + u to T + a + w + u, sweep B from T - a + u to T - a + w + u, radius 0.1, mode 2; handles to +0x11a / +0x11e.
The update (vf10) reads both back (`Coll_GetResult` at +0x11a / +0x11e): hit `H` of each is tested as |(H - P') . N'| < 0.25 (probe A) and |(H - P') . U'| < 0.25 (probe B); a missing result or a failed test requests React_Webbed_Partial (blend 0.25) and sets +0x1dc.

### The late update's web patch and exit (vf12, 0x897d60)
After the plane and the arm checks: with the second joint set (the takes: 0) and the patch not yet created, **when the phase is 1 or the probe length (1.5) is at least the distance +0x1d0** it creates a web patch entity (`0x16cd010`: sphere = the root's local point (+0x40) in world space and the extent (+0x70 .. +0x78, largest) times its scale (+0x4c), the world normal, target and own handles, damager, joint record,
second joint), attaches the patch object (`0xa980d0`, second = (+0xec == 2) when +0xec is set), registers its component (class 0xae89340, `0x29bd730`) and sets +0x115. Once patched and (the end clip was requested or phase 1) it calls `0x3675020(state, state)`, which marks the state finished (clears bits 0x44 of its byte +0x2d, masks by the class flags, notifies the owner): in the takes the update still ran every frame to the end, so the mark does not remove the state.

### What the takes show (webshot-5 frames 4119 .. 6735, webshot-4 frames 3998 ..)
OnEnter 4119: request point (-693.461, 2.215, -2368.836), kind 5, probe 1.5, flags 0x1, damager hash 0xda8cf860 (StatusWebbedImpact), joint -1, second joint 0; the state after: clips fb278de1 / 84f6e164 / 5ebf400e, offset 0.165, hold 0.1007, speed 17, phase 0, tag 0xa97bead5. Update 4120 distance 0 -> 4121 0.886 (the body is 0.886 m from its target) -> 0.0 at 4129; patch created at 4121; the arm probes issued at 4121 and read at 4121's update: **React_Webbed_Partial requested at 4121** (anim_request_bot, blend 0.25);
**phase 1 at 4131** (the warp done); from then the push-off cast handle changes every frame (+0x116) and the state never leaves (2527 updates).

### A webbed bot away from a wall (webshot-5: the effects at 4676 and 5171)
No state change at the effect and no wall stick: the effect's own code (return address 0x16c702c, StatusEffectWebbed) calls `AnimGraph_Request(graph, React_Webbed_Partial 5ebf400e, 0, blend -1.0)` at the effect's start, for **every** webbed bot (the two at 4117 too); the later states of that bot are the AI's own (BotStateGoto 4713, BotStateFace 5174, no web-specific state). The first-tap `StandToTense` (a BotStatePlayAnim at 4083 / 4668) has no recorded requester.

## Round nine of claude-rangedtarget (2026-10-13): what decides the wall stick, and the weapon's try-fire

### The wall-hit check, BehaviorBotReactGraph 0x4b2810 (ported: port/botstate/wall_hit.cpp, msm2/wall_hit.h)
Round six's "the probe 0x4c1640" is not a world probe: it tests whether two directions are parallel (within 1e-4), inside the request builder. The wall is found upstream, by the
bot's collision finder, and 0x4b2810(behavior, checkEntity) decides what the reaction does about what the finder reports. Callers: 0x4a84d0 (the behavior's vf4), 0x4a8e00,
0x4bfb70, 0x4c0380, 0x4c0490. In order:
1. The finder is the component of the handle at behavior +0x64 (0x29bd7b0); none: no reaction. The reaction's wall window must be open: +0x3b8 (the time left) not 0 and +0x3b4
   (the delay left) at or below 0.
2. The bot's BotConfigHitReactGame (0x69ade0(0x4b0400(behavior))): CanStickToWalls +0x88, CanCarHoodFlip +0x89, MinHighChestAboveGround +0x8c, MinLowChestAboveGround +0x90.
3. Webbed: the component of the handle at +0x70 has bit 0 of +0x108 or +0x10c, or behavior +0x498 bit 0, or the actor's webbed status component (class 0xb87a000) answers
   0x16c2970 (the effect is active).
4. The mask of feature kinds asked from the finder: the reaction's wall types are +0x3b0 (light), +0x3b1 (heavy), +0x3b2 (AllowWallStick). With a wall type that sticks
   ((+0x3b2 and +0x3b0) or +0x3b1), a webbed bot and (CanStickToWalls or the reaction id +0x328 == 0x18): 0xe1. Else heavy: 0x1f; light: 0xf; none: 0. Without CanCarHoodFlip the
   bits 0x18 are cleared.
5. 0x62c030(finder, mask, webbedKind, MinHighChest, MinLowChest) returns the feature or none (webbedKind: the reaction kind +0x34 is 0xc or 0x1f and the bot is webbed). NOT READ:
   the finder's own sweeps and how it tells the kinds.
6. With checkEntity the feature's entity (+0x24) must not be one that refuses (its components 0xbae9a10 / 0xc1edfb0 need a 0xae988a0 with +0x48 == 0).
7. By the feature's kind (+0x34): 5, 6, 7: 0x4bd5f0 (the wall stick request; kind 5 the low stick, 6 the high one, 7 / 8 take the bot's forward as the up vector); 4: the behavior's
   vf +0xc0; up to 4 with a heavy type: vf +0xc8; up to 3 with a light type: 0x4bd3f0. The first that answers true starts the reaction.
0x4bd5f0 (the request builder: wall point +0, normal +0xc, target +0x24, kind +0x34 of the feature; the up vector projected onto the wall plane; the queue 0x327c590 and
0x4b1ad0(this, 0x15, 0, 6)) is read in part and NOT ported.

Where the values come from in the install: the Kraven melee hunter's ThugBot names `BotBaseData.HitReactConfig = configs/BaseODHitReactConfig/StandardEnemyHitReactConfig.config`,
which authors CanStickToWalls 1 and CanWallFlop 1 and none of CanCarHoodFlip, the chest heights, ImpactWebDistToWallStuck (+0xac, "Base distance at which we can stick to walls.
Value doesn't include body-radius") or LightWallHitDetectionDistance (+0xb8); the class's constructor 0x1d55f10 sets no scalar, so the defaults are not in the install's data nor
in that function. Its StateMachineReactions answer StatusWebbedImpact with AR_Knockback {ReactDriverName React_ImpactWeb, Distance 1.5, DistanceMax 3, ApplyImpactDirection}
(the take's request had 1.5 at +0x6c: whether that is this Distance or the unauthored ImpactWebDistToWallStuck plus the radius is not established); its ProneGroundReactions
answer it with AR_WebBlanket; StatusWebbedEffect is AR_WebStruggle. The reaction's wall types (WallHitReactionTypeLight {AllowWallStick +0x28, InitialCheckDistance +0x2c, Delay
+0x30, MaxDuration +0x34}) are in the react graph's node (BotReactKnockbackNodeDef.WallHitReactionType +0xf0), in `nodegraph/botreact/Enm_kraven_melee_reacts.botreact.nodegraph`
(named by `configs/enemy/enm_Kraven_melee_ReactGraph.config`), not read.

### The try-fire decision, WeaponBase vf22 0x3732fd0 and WeaponWebShooter vf22 0x1886870 (ported: port/state/weapon_try_fire.cpp, msm2/weapon_web_shooter.h)
vf22(weapon, input, f, index, out) runs every frame once per trigger index. vf62 0x3734490 is not "the weapon type" (round six) but the trigger kind of that index's fire mode: the
mode definition's +0xc ([0x3984880(config, index) +0x18]). The trigger's slot (weapon +0x188 + 0x38 * index) has a state byte (0x37379f0 reads it, 0x3738420 writes it with a time
stamp at +0x28 of the slot). out[0] is the index; out[1], when the answer is true, the fire result.
- WeaponWebShooter's own part is kind 0xc: slot state 1: result 9 when input byte 1 is set and vf87 (can fire) answers; slot state 2: result 9 with input byte 1, else 1 and the
  slot goes to state 3; when vf87 refuses: vf85 and vf26(index); slot state 3: nothing. Result 9 also needs vf50(1.0, index) unless the mode's +0x1c is 0x10; a refusal cancels
  (vf26). The byte global 0x99e7bf4 turns the whole path off. Every other kind is the base's.
- The base: the slot states a kind takes (kind 3: 1 or 3; 4 and 11: 1 to 3; others: 1), the four input bytes of vf92, the pending byte weapon +0x569 (set elsewhere; while set,
  input byte 1 is replaced by byte 0, and a pressed trigger that may fire clears it), then per kind which byte asks for the shot and what the result is: 1: byte 0; 2: byte 1; 3, 5,
  6: byte 1; 4: by the slot state as the web shooter's; 7: byte 2; 8: byte 3; 9: byte 0 with the result 1 / 2 / 8 from vf76(0) / vf77; 10: byte 2 with vf76 / vf77, or byte 0 alone:
  8; 11: vf79 / vf80 / vf81 give 1 / 9 / 2, slot state 3 gives 0xa. vf87 then decides (a wanted shot it refuses: vf85); results 9, 1 and 8 need the charge test vf50(1.0) unless
  the mode's +0x1c is 0x10 (refused: vf89 for 9 and 1 when the charge flag is set).
NOT ported, so the decision is not hosted: the mode definitions and the slot states of the web shooter, WeaponGame's input read 0x1859a30, can-fire 0x1857a80, the charge test
0x1857c40, vf85 0x1859ed0, vf89 0x1859800, vf26 0x3733600.

### Which pick the shot's target is
The fire transitions that are read, HTM +0x5b0 0x1126ca0 (HeroStateWallCrawlFire) and +0x5b8 0x1126e50, ask the aim manager for type 3 (kGadget): 0x10481a0(aim, 3, 1). 0x144b5b0
(callers 0x12388b0, 0x127d680, not identified) reads type 3 and then type 1. ShotMotionWebShooter vf18 0x16668c0 takes the target from the create message (+0x54 when its flags
have 0x400); where the ground and air shots' message gets it (WeaponWebShooter vf43 0x1886dd0) is NOT traced.

## Round ten of claude-rangedtarget (2026-10-13): the firing state's end, the finder's stick tests, the web impact's reaction

### What ends the fire states (dev/webshot-4 and -5, hooks state_enter, firing_enter / firing_exit; extractors not committed)
- **HeroStateStationaryFire has no end of its own.** Entered at the first tap it stays until another transition takes the hero: webshot-5 3414 -> HeroStateRun 3866 (452 frames),
  4071 -> Run 4525 (454), 4626 -> HeroStateHitReact 5545 (919; the taps at 5139 .. 5175 fire inside the same state, no re-entry); webshot-4 3408 -> Run 3744 (336), 3950 -> Run 4291
  (341). Each Run starts on the frame the harness's stick first moves or the next (3866 / 3866, 4524 / 4525, 3744 / 3744, 4290 / 4291).
- **HeroWeaponStateFiring** (the weapon manager's state inside it) is entered per tap (firing_enter 3414, 3422, 3440: a later tap exits and re-enters on its frame) and leaves for
  HeroWeaponStateIdleReady **39 frames after its last entry**, in all seven chains (3440 -> 3479, 4106 -> 4145, 4661 -> 4700, 5175 -> 5214, 5682 -> 5721; webshot-4 3440 -> 3479,
  3984 -> 4023). Its words at the exit: +0x17c 0.1333 (the time the manager's firing-over test 0x115e000 / 0x146f8c0 compares; -1 before the entry), +0x180 0.3, +0x18c 3, +0x194 0
  (1 with a shot pending). The timers are set in 0x146f900 (called by OnEnter 0x146ec80) from the fire animation's record (+0x74 / +0x80, or +0xe0 / +0xe4 added to the current time)
  and the exit is HeroWeaponStateFiringLocal's CheckTransitions 0x1471710 (phases +0x134 0 / 1 / 2 through 0x146e350 / 0x146e150): read in part, NOT ported.
- The install's triggers (configs/equipment/wpn_web_shooter_weapon.config TriggerList): all six are TriggerType kSingleShotTap, RoundsPerSecond 15, Button kInputFire; the charged
  ones IsChargeUp with ChargeTime 1.

### The try-fire's callees
Ported with an oracle (port/state/weapon_try_fire.cpp): WeaponGame vf87 0x1857a80 (can fire: a mode whose flags +0x14 have 0x08 / 0x20 is refused while the state +0x68 of the
component at weapon +0x688 is 0, one with 0x40 while it is not; else WeaponBase's 0x3734bc0) and vf50 0x1857c40 (the charge test: true without an ammo object 0x3737820(w, 0),
with bit 0 of weapon +0x6cc or with the global 0xc27a004 == 1; else vf49(index) >= max(0x185a720(w, amount, index), 0)).
Read, NOT ported: WeaponGame vf92 0x1859a30 (the input read, 141 instructions). With the weapon's user (0x3737cb0), its input component (class 0xb21fc70) and the button of the
mode (the input table entry 0x18 * mode[+8] + 0x14, kept at weapon +0x67c) it fills four bytes: [0] 0x1056720(input, button, .., f, flag) or the weapon manager's override
(0x115df10 / 0x115de80 on the component of weapon +0x5c8), [1] 0x1056430(input, button, ..) with the constants 0x53059a0 and 0x52f5cbc, [2] and [3] 0x10569d0 with the thresholds 0x52f96c0 and the global 0xc27a008;
without a user or a button WeaponBase's 0x3734fa0 answers. The slot states (0x3676910 behind 0x3738420) and the fire mode definitions (0x3984880) are not read.

### The finder's stick tests (0x62c030 and under it; read, NOT ported)
The component at behavior +0x64 keeps probe blocks of 0x4c bytes: A +0x48, B +0x94, C +0xe0 (and one at +0x178 with its own valid byte +0x1ac), each {+0x1c hit point, +0x28
hit normal, +0x34 valid, +0x38 the hit's fraction, +0x3c a distance, +0x40 the hit entity's handle}; +0x6f4 / +0x6e8 are the probe's heights at fractions 0 and 1, +0x704 / +0x708
the two config heights 0x62c030 stores from its arguments (MinHighChestAboveGround / MinLowChestAboveGround), +0x701 the webbed-kind argument. Who fills the blocks (the finder's
update and its sweeps) is not read. 0x62c030(finder, mask, webbedKind, hi, lo), in order: mask 0x80 with the +0x178 block: kind 7; mask 0x20: the low test 0x62bcb0 (kind 5); mask
0x40: the high test 0x62ba30 (kind 6); then masks 0x10 (kind 4), 0x08 (3), 0x06 (1 / 2), 0x01 (0). The feature is written by 0x62b210(finder, block, kind, limit) at finder +0x70c:
+0 the block's point, +0xc its normal (its pitch limited to asin(limit), 0.258 for the sticks), +0x18 the finder's +0x6a8 vector, +0x24 the entity handle, +0x34 the kind.
- Low stick (kind 5, 0x62bcb0): block B when it is valid, else A (one must be). The normal's y above -0.8 and below 0.71; the probe height at the hit, (+0x6e8 - +0x6f4) * fraction +
  +0x6f4, minus 0x62c820(finder, block, 1, 0) at least the config height (+0x708 when webbedKind, else +0x704); the hit point's y minus that same value at least 0.75; with A and B
  both valid B's distance not more than 0.25 above A's; **with C valid and its distance within 0.25 of the block's: C's hit point less than 1.2 above that value and C's normal y
  above 0.5** (the upper probe met a flat top, not the wall); the hit entity not one that refuses (component 0xbe27550 with +0x3d6 <= 1 or == 7; 0xad98650 with +0x4c set);
  0x6191d0(the hit point) false.
- High stick (kind 6, 0x62ba30): B or C valid; the block is C when its fraction is not above B's (with both valid, chosen again by C's height test and the 0.25 distance rule);
  the same normal range, height and 0.75 tests, the same entity tests.
So a wall the upper probe C also meets at the same distance fails the low test and is a **kind 6** stick (clips React_Webbed_ToWall / React_Webbed_Wall, pivot scale 1.25); a low
obstacle with a flat top under 1.2 m, or nothing at C, is kind 5. The takes only have kind 5 (the same generator both times): the wall point 1.002 m above the hunter's feet, 1.05 m
from it horizontally; the pinned root 0.03 m above the ground, 0.285 m from the point, its up tilted to the request's up (0.110, 0.993, 0.049). What a kind 6 stick looks like is
not recorded.

### The wall check's inputs at the takes' two sticks (hook webbed_try, the behavior's 0x500 bytes before 0x4b2810)
One call per stick (webshot-4 3998, webshot-5 4119), two frames after the tracker's effect and the react graph's BotStateHitReactGame: checkEntity 0, kind +0x34 8, special react
+0x328 5, wall types +0x3b0 / +0x3b1 / +0x3b2 = 1 / 0 / 1 (light, allows the stick), delay +0x3b4 0, window left +0x3b8 0.083, +0x498 0x20; it returns 1 through 0x4bd5f0, whose
feature record is {point (-693.461, 2.215, -2368.836), normal (-0.906, 0.121, -0.407) (webshot-4: (-0.928, 0.124, -0.350)), +0x18 (17.6, 0, 13.1), +0x24 0, +0x34 kind 5}.

### The web impact's reaction, and which bots react
The takes' two webbed bots are of different types. The hunter at the wall (tracker limit 30) gets hitreact_event / react_event on every web hit and, at the effect's start, the
StatusWebbedImpact event (special react 5), which the react graph answers with BotStateHitReactGame (4117, 4118) before the wall check turns it into BotStateWallStuck (4119). The
other bot (limit 20) gets no react event for any web hit or effect (4658, 4676, 5153, 5171): round seven's "a webbed bot away from a wall does nothing" is that type's, not the
hunter's. No take shows the hunter webbed away from a wall. Its config answers StatusWebbedImpact with AR_Knockback {React_ImpactWeb, Distance 1.5, DistanceMax 3,
ApplyImpactDirection} and StatusWebbedEffect with AR_WebStruggle; the effect itself requests React_Webbed_Partial on every webbed bot. In the bake (data/anim/graph/hunter_clips.tsv):
react_impactweb (40 frames, two variants), react_webbed_toground, react_webbed_towall(_low), react_webbed_wall(_low) are there (every React_* class of the hunter's animsets is in
the bake's list already); React_Webbed_Partial is not, because it is not a layer-0 full-body class (the bake's filter), so adding its name to ENEMY_CLASSES would not bake it.

## Round eleven of claude-rangedtarget (2026-10-13): the stick's order and frames, the wall check's setup, the finder's class

### The order and the frames (dev/webshot-4, dev/webshot-5, dev/webwall-1's nav hook wt_upd)
| | third RB press | effect, reaction starts | 0x4b2810 and BotStateWallStuck | body at the wall | settled |
|---|---|---|---|---|---|
| webshot-4 | 3981 | 3996 | 3998 | | |
| webshot-5 | 4102 | 4117 | 4119 | 4123 | 4127 |
| webwall-1 (step 2) | 4011 | | (the hunter moves from 4029) | 4032 | 4035 |
The hunter stands 1.05 .. 1.08 m from the wall point in all three. The body's travel is BotStateWallStuck's own warp (0.16, 0.18, 0.32, 0.23 m in webwall-1's four frames at
56 fps; warp speed 17 m/s), not the knock-back reaction, which lasts two frames here. In webwall-1 the presses are at record frames 3975, 3993, 4011: **44 frames (0.79 s) after
the step line's frame 3931 / video 18.96 s**, so on the video the first tap is at about 19.75 s and the stick at about 20.7 s, one second after the first tap.

### The wall type setup, BehaviorBotReactGraph 0x4aecf0(behavior, event, wall type, ..) (read; not ported)
Returns at once without a wall type object (r8). Light type (WallHitReactionTypeLight): the check distance is InitialCheckDistance (+0x2c) when it is not negative; else, when
AllowWallStick (+0x28) and the bot is webbed (the +0x70 component's +0x108 / +0x10c bit 0) and the bot config's ImpactWebDistToWallStuck (+0xac) is not 0: that value, raised to
the event's WallStickDistance when 0xbe0a00(&out, event) finds one (custom data 0xe4844dab); else the config's LightWallHitDetectionDistance (+0xb8). 0x4aefe0(behavior, event,
distance, ..) seeds the trajectory check with it (not read). Then +0x3b0 = 1, +0x3b4 = the type's Delay (+0x30), +0x3b8 = its MaxDuration (+0x34) when above 0, else **0.1**
(0x52f7de8), +0x3b2 |= AllowWallStick. The heavy type (4aee82 ..) sets +0x3b1, +0x3bc, +0x3c0 and its own delay and duration (default -1). 0x4a7dc0 and 0x4ab910 clear the words.
The hunter's react graph (react_hunter.twam, built from the install's nodegraph) has for the StatusWebbedImpact answer a BotReactKnockbackNodeDef named 0xda8cf860: ReactDriverName
React_ImpactWeb, FaceAttacker 1, Distance 1.5, DistanceMax 3, FallInterruptHeight -1, BustBreakables / ClampToNav / AllowGenericDeath 1, and **no WallHitReactionType** (the holder
at +0xf0 is null). Where the type object the takes' reaction had comes from then (types 1 / 0 / 1, delay 0, window 0.1) is not read: walltype_setup in wall_kind.spec dumps it.
The install authors WallStickDistance 2.5 for the charged web blast and nothing for the plain shot (the takes' event carries 1.0).

### The finder is WallHitTrajectoryCheck
Vtable 0x5335dc0 (ClassInfo 0xad99ab0; slots 0x62ae20, 0x62ae00, 0x62ae10, 0x62af20, 0x62adf0), a component of the bot. Its functions lie from 0x62ae20 to 0x62de60: the query
0x62c030 (401 instructions), the stick tests 0x62bcb0 / 0x62ba30, the feature writer 0x62b210, 0x62c820 (133, no calls: the height under a block), 0x62de60 (26), the block
helpers 0x62b430 / 0x62b590 / 0x62b730 / 0x62bf40 and 0x62cb50 (451 instructions, 20 calls: by size the update that issues the probes; not read). The feature's +0x18 vector
((17.6, 0, 13.1) in the take, 22 m/s) is the finder's +0x6a8: a velocity, so the blocks are probes along the bot's trajectory. Besides 0x4b2810 the query has one caller, 0x58f1d0.

## Round twelve of claude-rangedtarget (2026-10-13): WallHitTrajectoryCheck, ported

Ported with exe oracles (port/botstate/wall_trajectory.cpp, msm2/wall_trajectory.h has the component's layout): the query 0x62c030, the stick tests 0x62bcb0 / 0x62ba30, the
feature writer 0x62b210, the helpers 0x62c820 (the ground's height under a block's hit) and 0x62de60 (the time test); the seeds 0x62d500 / 0x62d420 / 0x62d880, IssueCollision
0x62cb00, the behavior's per-frame call 0x62d9a0 and the result reader 0x62dbc0 (the component's batch update, ClassInfo 0xad99ab0 +0: 0x62af60 loops it; 0x62da30 per block).
Round eleven's guess that 0x62cb50 is "the update" was the inside of 0x62cb00, which is IssueCollision (its own name string is in the binary); the function has no direct
caller but 0x62d9a0.

### The probes (IssueCollision(displacement, velocity, gravity))
All are sphere sweeps (Coll_IssueSweep 0x2c00900, mode 2) with a query description that ignores the owner (group word | 0x80). With the actor's position p, the mover's radius
word h (mover +0x78), its probe offset o (mover +0x4c, rotated into the world unless +0x89) and e = the chest joint igLoc_chest (0x33e832a0) plus the displacement:
| block | from | to | radius |
|---|---|---|---|
| A +0x48 | (p + o).xz at p.y + h + 0.2 | e.xz, same height | h |
| B +0x94 | (p + o).xz at p.y + 1.0 | e.xz, same height | 0.25 |
| C +0xe0 | (p + o).xz at max(p.y + h + 1.1, (p + o).y) | e.xz, same height | h |
| D +0x12c | (p + o).xz, 0.4 over C | e + h * unit(displacement), 0.4 over C | h |
| E +0x178 (only when the displacement's direction has y > 0.707) | p.xz at min(p.y + h + 0.2, chest y) | e | h |
Issued only when the displacement is longer than 1e-4. Then the ground records: n = ceil((length + 1) / r) clamped to 3 .. 16 with r = max(mover +0xa4, 0.1), each a 5 m down
sweep of radius r from C's height at Driver_ActorPosition + unit(displacement) * i * (length + 1) / (n - 1). The heights the query compares are the chest joint's: +0x6f4 its y,
+0x6e8 its y plus the displacement's.
The results (0x62dbc0, the frame after): per block valid, fraction, the entity's handle, normal, hit position, two words, and the distance from the probe's start to the hit; a
miss is fraction 1, distance 1e30.

### The seeds
0x62d500 keeps the longer displacement of the frame's seeds. 0x62d420 (by distance): velocity = displacement / look-ahead, gravity from the mover (+0x61c when +0x716), the time
test off. 0x62d880 (by velocity): displacement = velocity * T, y plus gravity * 0.5 * T * T, the time test on. T is +0x6cc, set every frame from the f32 global 0x991f9c8 (0.066).
0x62d9a0 without a seed calls 0x62d5d0 (the bot's own motion; NOT ported).
Who seeds for a reaction (ported: port/botstate/wall_setup.cpp): 0x4aecf0 picks the wall type by its class hash (0x241361a6 light, 0x3538470e heavy; the base 0x594f7d2d falls back to a second
type its caller passes) and needs the bot config's CanWallFlop; its distance goes to 0x4aefe0(behavior, event, distance, direction, velocity, gravity), which creates the
component (0x28a42c0 with ClassInfo 0xad99ab0; its handle to behavior +0x64) and, for a distance above 0, seeds by distance along: the given direction, else the event's hit
direction (0x2ffe480 of event +0x1e8) flattened, else the line from the damager to the bot, else the bot's backward; times distance + the capsule's +0x70 (0.4 without one).
The takes' feature velocity 21.97 m/s is 1.45 m over 0.066 s: the distance 1.0 plus a radius 0.45. A velocity or gravity given seeds by velocity as well.

### What the kinds are (the query, ported; rules in "The finder's stick tests" above)
With the sticks' mask 0xe1: kind 7 first (block E met a surface facing down), then the low stick (kind 5: block B, else A), then the high stick (kind 6: block C or B). On
a plain tall wall A, B and C all hit; C at the same distance makes the low test refuse (C's hit is 1.2 or more over the ground), and the high test takes block C: the wall point
is C's hit, h + 1.1 over the feet. On an obstacle C passes over, B's hit at 1.0 over the feet is the point (the takes: 1.002).

## Round fourteen of claude-rangedtarget (2026-10-13): the wall stick's request builder, what BotStateWallStuck asks of the graph, the tall classes' tags

### The request builder, BehaviorBotReactGraph 0x4bd5f0(behavior, feature) (ported: port/botstate/wall_request.cpp, msm2/wall_hit.h)
In order: the bot's StatusEffectTrackerWebbed (class 0xb87d740 on the actor of behavior +0x48) gets 0x16e7b70 (its effect, handle +0x48, gets 0x16c6f70 unless its
+0x8b; not read further). The request is constructed on the stack by 0x895ea0: TransitionData_InitBase, the entity handle at +0x24 (0x34d2b30), +0x2c 0, +0 the
state class's id (0x3f65f0() +0xc), point and normal -1048576, +4 the size 0x7c, up (0, 1, 0), joint -1, second joint -1, kind 6, **+0x6c 1.5** (the probe length is
this constant), flags' bits 1 .. 4 cleared and bit 0 set. Then: the feature's entity (0x28a8970 of feature +0x24) into the handle (0x34d2ea0), its 32-bit form at
+0x2c when the 64-bit handle does not resolve (0x34d2c40). The bot's up (object row +0x10 over the scale +0x74) and forward (row +0x20 over +0x78; 0 when the scale
is not above 0; (0, 1, 0) / (0, 0, 1) without an object); for kinds 7 and 8 the forward, else the up, is projected onto the wall plane and normalised unless
0x4c1640(normal, vector, 1e-4) says they are parallel (the cross product of the two unit vectors no longer than 1e-4): then the up stays (0, 1, 0). With an entity
(a resolving handle or the 32-bit form): the joint's matrix (the entity object's +0xd8 array times its matrix) for a joint >= 0, else the object's (the identity
0xa019980 without one); the point and the normal carried by the entity's moving surface (0x3535590: vf11 for the normal, vf10 for the point); a matrix that
0x3119160(m, 0.01) refuses (an element not finite, a rotation row's fourth element not 0, rows not unit or not at right angles within 0.01) drops the joint to -1 and
takes the object's matrix; the three vectors go through Mat4_InverseAffine of it (the point with the translation). Without an entity they are copied.
Then +0x68 = feature +0x28, +0x64 the kind, +0x30 = behavior +0x320 (the damager), +0x34 and +0x70 = behavior +0x254 (the damage hash); the second joint +0x60: 2
when the bot has the component 0xb87a000, else 1 for kinds 7 / 8, else 0; the attach mode +0x74: the reaction's byte parameter 0x73874e82 (0x3426610 on behavior
+0x88) gives 1 or 2, else a tracker with an effect gives 1 or 2 by its byte +0x43a, else 1 when 0x606700 of the +0x6c component answers and the reaction's kind
+0x34 is 0xe; flag 8 when the +0x68 component has bit 2 of +0x168. 0x9fa520(bot actor, 2, 0); the request goes to 0x327c590(behavior, class, request), or, when
0x30838d0() is false, the byte 0xc1e3da0 set and the owner's +0x78 slot there, into the parallel update's queue (counter 0xc1e3d98, capacity 0xc1e3d9c, requests
0xc1e3d88, entries 0xc1e3d80 through 0x3277e50, classes 0xc1e3d90, behaviors 0xc1e3d78); 0x4b1ad0(behavior, 0x15, 0, 6); returns true.
The takes' two requests (replayed, 0 differ): kind 5, second joint 0 (so the hunter has no 0xb87a000 component there, though 0x4b2810 asks for one), attach mode 1,
flags 1, joint -1, the up the bot's (0, 1, 0) projected onto the wall plane by bits.

### What BotStateWallStuck asks of the animation graph (read from the disassembly / Hex-Rays; hosted in gta/plugin/src/msm2host/wallstuck.h)
- 0x28cc750(graph, 0): the playing instance's time, its duration (+0x400) times its phase (+0x3f4); 0 without one.
- 0x28cb900(graph, t, 0): false while the playing instance's flag 4 is set; else rate (+0x404) * t >= duration - duration * phase (Hex-Rays shows "return 1": the
  disassembly has vcomiss / setae).
- 0x28ce590(graph, r, 0): the playing instance's rate, clamped (finite values only); so StartWarp slows the intro by hold / (distance / speed) and the peel-off
  sets 1 again.
- 0x3256ed0(actor, 0x0faac5e2, 0): the time of the event AnimMotionStoppedEvent in the playing instance of the actor's anim component (-1 without): the warp's hold
  is that time in the intro clip (0.1007 s in React_Webbed_ToWall_Low's South variant), at least 0.033.
- slot 26, 0x32e8b20(state, class, 0, blend): carries two variables of the playing instance (0xdeb9aff, 0x33655533) into the graph and requests the class
  (0x28c7080); with it the "release" of round seven is a request: StartWarp requests the intro, the peel-off the held class.
- The state's +0x148 (the mover's vf16) is a velocity: (0, 0, 0) for the take's standing hunter; the warp speed is max(17, its part along the way).
dev/webshot-5's state by frame (hook wallstuck_update, the state before each update): the enter 4119; the gap pivot to target 0.886 at the update of 4120, then
0.741, 0.585, 0.286, 0.004 (so the body moves 0.145, 0.157, 0.299, 0.282 m in the updates 4120 .. 4123); the patch byte +0x115 set during 4120; the partial clip
requested (+0x1dc) during 4121; phase 1 during 4130 (the intro within 0.05 s of its end).

### The tall classes' tags (a probe of the ported graph with the hunter's data, not a take)
React_Webbed_ToWall 0xcbdf4a0c has six variants, React_Webbed_Wall 0xa8b8dd7f seven. With kDirection 0x4548da6 unset they resolve clips 5e2eef65 (0.267 s) and
ccd6a90d (5.433 s), with kDirectionUp e6f8f86d (0.433) and 68e7e640 (5.867), with kDirectionDown 5e2eef65 and 9a65db18 (6.0); with South, North, East or West no
clip at all, also with the tags 0xbe7c310b and 0x6352d6c7 added. The other variants (ToWall 2784bfee, b7a382e8, d07e31d0, 675dfc44; Wall c7770515, a5bd4927,
308d8b2b, 7543378b) need tags the probe did not set: BotStateWallStuck::OnEnter calls the bot's hit react component (class 0xadf08f0) before it picks the clips,
0x69cb80(component, 0x69acb0(component), 1) and 0x69cfd0(component, wall normal, 0), and by Hex-Rays (not checked in the disassembly, not ported) 0x69cfd0 sets
kDirection (Up 0xfc9d388b, South 0xa97bead5, North 0x3444af63, Down 0xc5de725a) and the tag 0xbe7c310b (0xdfd4a4b0 or 0xcfb5a269), 0x69cb80 the tags 0x6352d6c7
(0xaf7494f1 or 0xeb10515f), 0x70f2c5d8 and 0xf4550cee from a joint of the bot. The host sets kDirection South / North by the ped's facing and none of the others:
a kind 6 stick's classes resolve nothing there and the bake's variant match (`BakedClips::corners`, vacuously true without a resolved clip) shows the first baked
variant of each.


## Round fifteen of claude-rangedtarget (2026-10-13): the bot hit react component's tags, the hit react config's defaults, the weapon's input read

### The pose and direction tags (ported: port/botstate/hit_react_tags.cpp, msm2/hit_react_tags.h; from the disassembly)
The component (class 0xadf08f0): +0x10 a pointer to the bot's object slot (the object: +0x20 the forward row, +0x5f u8 not posed, +0x78 the forward's scale, +0x80 the
skeleton, +0xd8 the joints' model matrices), +0x48 the owner (+0x98 its mover), +0x310 the BotConfigHitReactGame, +0x354 the anim graph's handle.
- **0x69acb0(component)**: config +0x84 (the name hash of ActorOrientationJoint), 0x4a5d0d0a "spine" without a config.
- **0x69cb80(component, joint, withMotion)**: nothing without the joint (0x2b16f20; an object with +0x5f set counts as none). M = the joint's model matrix (0x2b15dc0:
  the object's +0xd8 array, so the tags are about the pose in the model's own space, not the world). The chest vector is M's third row; with withMotion and a mover
  it is turned about x (0x3129480) by 45 degrees times clamp((|s| - 3) / 9, 0, 1), to the side of s, where s = the mover's speed over the last 0.1 s (vf27
  0x350b910(direction, 0.1, 1, 0): the velocity's length, the direction its unit vector or the object's forward when it is zero, vf23 0x350b700) times the
  direction's part along the object's forward. **kChestFacing 0x6352ddc7** = kChestFacingUp 0xeb10549f when the vector's y is above 0, else kChestFacingDown
  0xaf749ff1; an AnimChestFacingOverrideEvent 0x11506f5e of the graph's playing instance (Handle_Get of graph +0x70, registry 0xba9da60) at or before its time
  (duration +0x400 times phase +0x3f4; the query's constructor 0x32566c0 moves the time by the instance's start offset +0x3d0: for a loop by duration * offset and
  wrapped, else (duration - t) * offset + t) replaces it with the event's ChestFacing value (the DDL object's +0x138, an index of the tag value enum 0xfdd79442
  looked up in [[0x9e9ba70] + 0x20]; index 0 kAny by its SetDefaults 0x20f4080) unless an AnimChestFacingClearOverrideEvent 0x94fb37c0 is at the same time or later
  (0x32577b0 finds the latest event of a type within [0, t] from the end of the list). **kZAxisFacing 0x70f2b9d8** = kZAxisTowardsHead 0x34073604 when M's second
  row has z above 0, else kZAxisTowardsFeet 0xad039457. With a head joint 0x37519912: **kUprightStyle 0xf455132e** = kUpsideDown 0xdf633a68 when the head is more
  than 25 degrees under the joint (-Atan2(dy, the flat length) in degrees above 25), else kUpright 0xe3f3f57a.
- **0x69cfd0(component, normal, instance)**: **kDirection 0x04548da6** = kDirectionDown 0xc5de725a for a normal's y above 0.9, kDirectionUp 0xfc9d388b under -0.9,
  else kDirectionSouth 0xa97bead5 when the object's forward (0, 0, 1 without an object) has a part above 0 along the normal (the bot's back to the wall), else
  kDirectionNorth 0x3444af63. **kImpactSpeed 0xbe7c190b** = kImpactSpeedFast 0xcfb58e69 from 10 m/s (the mover's vf27 over 0.066 s; no mover: slow), else
  kImpactSpeedSlow 0xdfd4b670. With an instance both go to its own tag set (0x28f3b50 on instance +0x58 when its flags +4 have 0x2000000 or its pin count +0x36c
  is not 0, else on [instance + 0x50]); without, to the graph (0x28ce990), with the graph's float Speed 0x16753237 = clamp((speed - 2) / 18, 0, 1) (0x28cebc0).
BotStateWallStuck::OnEnter calls 0x69cb80(component, 0x69acb0(component), 1) and 0x69cfd0(component, the wall's world normal, 0) before it requests its clips.
Six of the hunter's clips carry the override event (18f5f2ed, 6acc2360, be606ba6, ceac11f0, d3a92148: Up; c4bebc1f: Down), none the clear.

### The wall classes' groups (data/anim/graph/hunter.tsag; corrects round fourteen's section "The tall classes' tags")
| class (clip group) | entry tags | clip (length) |
|---|---|---|
| React_Webbed_ToWall (cbdf4a0c) | kDirectionSouth + kUpsideDown / North + UpsideDown / North + Upright / South + Upright / Up / Down | d07e31d0 / 2784bfee / b7a382e8 / 675dfc44 (0.233 s each) / e6f8f86d (0.433) / 5e2eef65 (0.267) |
| React_Webbed_Wall (7893b4fd) | the same six, and Down with 0xd2af81f0 = 0x85e3862c | 308d8b2b (5.7) / c7770515 (4.567) / a5bd4927 (4.6) / 7543378b (5.733) / 68e7e640 (5.867) / 9a65db18 (6.0); ccd6a90d (5.433) |
The hashes round fourteen named for the other tags (0xbe7c310b, 0x6352d6c7, 0x70f2c5d8 and their values) do not exist; the real ones are above.

### BotConfigHitReactGame's defaults (SetDefaults, vf10 0x1d5a6f0)
+0x58 10, +0x5c 20, +0x60 20, +0x64 15, +0x68 15 (DamageBotOnBreakableBust .. ConcussiveStatusFriendOnFlung), ActiveFinisherBarsRequired 1, CanWallFlop 1,
ActorOrientationJoint "spine" (0x4a5d0d0a), CanStickToWalls 1, CanCarHoodFlip 1, MinHighChestAboveGround 0.75, MinLowChestAboveGround 0.1, CanBeRangeStealthKilled 1,
CanBeMeleeStealthKilled 1, StealthKillWallQueryOffset 1.0, +0x9c .. +0x9f 0 / 0 / 1 / 1, +0xa0 .. +0xa4 1 / 0 / 0 / 0 / 0, MaxIronRushDistancePostImpactPct -1,
ImpactWebDistToWallStuck 1.0, MaxWebFinisherDelayTime 0.3, LimbPinnedStunnedTime 3.0, LightWallHitDetectionDistance 1.0, TimeBeforeFallRecover 1.0,
MinFallRecoverTime 1.0. The hunter's StandardEnemyHitReactConfig authors of the wall check's values only CanStickToWalls 1 and CanWallFlop 1 (and
MaxWebFinisherDelayTime 0.5, DamageBotOnWallImpact 20, DamageBotOnBreakableBust 0).

### WeaponGame's input read, vf92 0x1859a30(w, out, input, f, mode) (ported: port/state/weapon_try_fire.cpp `WeaponGameReadInputs`)
The base's read 0x3734fa0 answers without a user (0x3737cb0), without its button cache (component 0xb21fc70), without an input table, or when the mode's button is 0.
The button: the u32 at input + 0x18 * mode[+8] + 0x14, kept at w +0x67c. Byte 0: both of the weapon manager's 0x115df10 / 0x115de80(manager, 0x1896da0(manager,
[w + 0x10])) (the manager: [0x29bd7b0(w + 0x5c8) + 0xd8]), else HeroButtonCache_Pressed(cache, button, f, 0, sinceDown) with sinceDown when the user has a
HeroWeaponStateFiring component 0xb2639b0 or its component 0xb224210 has bit 4 of +0x934. Byte 1: 0x1056430(cache, button, 0.2, -1, 0, 0), held for 0.2 s. Byte 2:
0x10569d0(cache, button, f, 1e30, 0, 0), a tap after any hold. Byte 3: 0x10569d0(cache, button, f, the f32 global 0xc27a008, 0, 0).
f is 0.2 on all 21,870 calls of dev/webshot-5. 0xc27a008 is 0 in the image; IDA has twelve reads and no write; it lies in a block 0xc27a000 that the debug record
at 0xa890128 names "Weapon" (0xc27a004 is the charge test's switch). The install's triggers are kSingleShotTap = 8 of enum 0x402910d0, the value of
WeaponTriggerDataGame.TriggerType (+0xc of the mode definition, what vf62 returns): the base try-fire's kind 8 asks for the shot on byte 3.

## Round seventeen of claude-rangedtarget (2026-10-13): from the RB button to HeroWeaponStateFiring

### What dev/webtap-1 shows (hooks weapon_input 0x1859a30, websh_input 0x1886a60, weapon_fire 0x1886dd0, weapon_canfire, weapon_chargetest; 60 fps)
- **WeaponSettings.TapMaxHoldTime is 0.25** on every read of the take (every weapon's). The block 0xc27a000 is the DDL class WeaponSettings (descriptor 0xa88ffe0, hash 0x9f14920e, 0x10 bytes):
  +0 OneHitKill, +4 InfiniteAmmo (the charge test's switch 0xc27a004), +8 TapMaxHoldTime ("For trigger type kSingleShotTap, the maximum depress time before release
  to count as a tap"), +0xc DrawDebugImguiWindow. Its SetDefaults 0x3b20170 writes 0.3, the take's block holds {0, 0, 0.25, 0}; no code writes the block by address,
  no config of the install has the type and the level asset does not name the member (hash 0x956d7fe6): where the 0.25 comes from is NOT found.
- **The rule for an RB press**: the web shooter's triggers are asked for the shot on the first frame RB is up again (the pad's release frame or the next), and the tap
  byte answers when the hold was at most 0.25 s. RB down 3 or 4 frames (the harness's tap): fires. Held 0.15 s (9 frames, 5082 .. 5090): fires (read 5091, fire 5093).
  Held 0.25 s (15 frames, 5425 .. 5439): byte 2 only (a tap of any hold) on 13 frames, no byte 3, no fire. Held 0.5 s: nothing. While RB is down the weapon is
  not read at all (87 pad frames, 0 reads): the manager's gadget bit (below) sends the poll to the four gadget weapons, which are read instead (2 triggers each,
  kind 1, the buttons 0x2fd40183 / 0xc54b889b / 0x36800c53 / 0xd76a5ad6).
- **The four bytes** (19,079 reads of the weapon, f = 0.2 on every one): 00 00 00 00 on 18,994; 01 00 01 01 (pressed, tapped, tapped within the hold) on 29: from the
  first read after the release until the Firing state's entry consumes the press (one frame for a tap inside the fire state, two when the hero's state must start, eleven
  on each take's first tap: 3375 .. 3385); 01 00 00 00 on 4 (the release frame of a tap inside the fire state: pressed since it went down); 00 00 01 00 on 52 (the
  0.25 s hold). Can-fire answers 1 on all 19,079 calls.
- **The trigger definitions** (the six `mode` dumps, equal to the install's TriggerList with the class defaults, 19,079 of 19,079): Button 0 / 0 / 0 / 0 / 10 / 10
  (kInputFire; kNone for the perfect dodge shots), TriggerType 8 x 4 (kSingleShotTap), 1 x 2 (kSingleShot), ResponseType 1 (kFire), TriggerFlags 0, EmitterIndex
  0 / 1 alternating, AmmoIndex 0, ShotIndex 0 / 0 / 1 / 1 / 2 / 2, AccuracyIndex 16, UserStateIndex 16, FireSoundRange 10, RoundsPerSecond 15. The definitions lie
  0xc0 apart (0x30-byte list entries in front of each).
- **At a fire** (ten fires): +0x6d8 (the burst counter) 0 before and after, +0x6dc 1, +0x6e0 3 (the perk's burst), +0x6d0 an f64, the game time of the fire
  (57.454, 57.603, 57.886, 68.214 ..); the fired trigger's slot state is 3 during the call and 1 again at the next frame's poll; r8 = r9 = the emitter (0, 1, 0, 1 ..:
  the hands take turns in the take). When the left hand's turn comes, trigger 0 (right) is read first, answers, and trigger 1 is read and taken (reads [0, 1]); on the
  right hand's turn only trigger 0 is read.
- Frames (webtap-1 has no Firing hooks; dev/webshot-5 has): press P, RB up P+3 or P+4, the tap read on that frame or the next; inside the fire state Firing is
  re-entered on the read's frame and the shot leaves 2 frames later (4084 -> 4088 -> 4090, 4102 -> 4106 -> 4108); from idle the hero's state and Firing start on the
  frame after the read and the shot leaves 3 later (4066 -> 4070 read -> 4071 -> 4074). On each take's first tap the hero's state starts only 10 frames after the
  first read (3404 .. 3414; webtap-1 3375 .. 3385), the trigger answering every frame until then: which of the hero's states did not ask for the weapon transition
  there is not looked at. A shot is created on its fire's frame and first moved the frame after (homing_update from 4109 for the fire of 4108); it hits on its eighth
  update (4116) and the Webbed effect starts the frame after (4117): 15 frames from the third press at 7.65 m.

### The weapon states' poll, HeroWeaponStateDriverLocal 0x146dd50(driver) (ported: port/state/weapon_poll.cpp `WeaponPoll`, msm2/weapon_poll.h)
The driver (the Local of HeroWeaponStateIdleReady and of HeroWeaponStateFiring): +0x10 the hero, +0x110 the cache, +0x120 the manager, +0x128 the weapon's handle of
the state, +0x130 the trigger index, +0x134 the fire result, +0x138 the weapon's handle (-1), +0x140 / +0x144 the Firing request's trigger and its kind. The poll
builds a table of eleven 0x18-byte button entries on its stack ({the device [[cache + 0x70] + 0x48] + 8, 0, 0, the action}), the actions the u32s at .data
0x99e9f38: 0x9d43c80f (kUseGadget), 0x29fa2b69, 0xce5cf705, 0x5a1ef6a4, 0xa2558c45, 0, 0x04453c00, 0x73420c96, 0xa120fda2, 0x07674961, 0 (a trigger's Button
indexes it: kInputFire is kUseGadget, kNone is 0). In order: the words cleared; a request handed in (manager +0x928 with +0x92c == 1 and its weapon, 0x115dd90 /
0x115dc50 / 0x115d990) taken; **while the manager's +0x934 has bit 4** and 0x1451dc0(hero) does not forbid it: the weapons of the manager's slots 6 .. 9, each with its
gadget button written into the table's first entry, until one answers (then 0x115e0a0); **else** slot 3's weapon and, when that did not answer and 0x1451e00(hero)
does not forbid it, slot 0's. 0x115bac0(manager, slot) is the slot's weapon (0x3746d10; with bit 4 of manager +0x8f1: slot 0 is manager +0x8d0 and the others none).
The two hero tests are volume queries (0x1454640: a byte of the volumes the hero stands in, +0x23 / +0x24). With an answer: the manager's stored request cleared
(0x115d980), and the answer dropped when a Firing state with a pending shot exists (0x115dfb0) and the result is 1; without one: the manager's stored request comes
back when it is usable (0x115dd50 / 0x115db00). Last: an answer the manager may not fire (its vf33 0x115ab10) is dropped, with the stored request, unless the trigger
has kPassiveFire (TriggerFlags bit 1) and the manager's +0x744 has none of 0x300.
- **0x146daf0(driver, weapon, table, action)**: the weapon's words for the shot (+0xac and +0x111 0; +0x68 |= 0x80 | 0x20000 | 0x2000 | 0x4000 | 0x40000; +0xec the
  hero's velocity, (mover +0x2d4 - mover +0x3c4) / mover +0x44c, 0 for a dt not above 0; +0xf8 = mover +0x304 over the dt; +0x114 = mover +0x2f8 (12 bytes); +0x130
  the handle of 0x35135e0(mover) with flag 0x200000, or 0 without), then the weapon's vf21(table, 0.2, &driver +0x130); an answer stores the weapon's +0x5bc as the
  handle and, for the results 1 and 9, calls its vf130 (+0x410)(0, 0, 0, 0).
- **The gadget bit, 0x115e770(manager)**: +0x934 bits 4 and 5 cleared; nothing more unless the byte 0x99e7bf4 is set (1 in the image) and one of the slots 6 .. 9 has
  a weapon (0x3747310). Then bit 4 = (the action 0x7c2bc4e7 (the u32 0x99e7ce0) is down, or held for the hero config's +0x44, or the toggle bit 6, or a gadget
  button was pressed) and the manager may fire and 0x115b0a0. Read, NOT ported: a hero without gadget weapons never has the bit, and the web shooter is then asked
  on every frame.

### The trigger loop, WeaponGame vf21 0x1858060(w, table, f, out) (ported: `WeaponGameTryFireAll`)
The hand: 2, or with a user (0x3737cb0) and its HeroWeaponManager (0xb2240a0) 0x115bae0(manager, vf131(w, buffer, 0, &the user's position)). Nothing is asked while
a trigger of a kind other than 4, 11 and 12 is in slot state 3, or (config +0x140) in a state above 2. Then every trigger in order through vf22 with a zeroed
answer: the first that answers and whose definition (list entry +0x18, of class 0x18b5f6c5 at entry +0x20) has HandType (+0x60) equal to the hand is the result and
ends the loop; an answer of another hand is kept while out[1] is 0. After a loop without a hand match: a kind 12 definition with the result 1 asks vf106 (+0x350)(w,
[w + 0x624] == 2, index, 0) for the charged trigger's index and, when the byte is 2, posts the message 0xbfa51f62.
0x115bae0 (read, NOT ported): with an aim target (manager +0x8d8's +0x128 object), the hand on the side of the target unless both arms reach; else by the angle
between the hero's forward and the aim direction against the hero config's +0xc4 / +0xc8 and, within its +0xc0 seconds of the last fire (manager +0x890), the
other hand than the last (manager +0x88c).

### The slot state, 0x3738420(w, index, state) and the timed state 0x3676910 (ported: `WeaponSetSlotState`, `TimedStateSet`)
A slot (0x38 bytes from w +0x188): +0 the state, +1 the state before the last change, +2 flags (bit 0 set by every set; bit 1: the clock 0x34588b0; bit 2: the input
time 0xc10e6f8; bit 3: the object of the handle at +8 through 0x28a5340; else the game time 0xc10e6e0), +4 the f32 time of the set, +0x28 the u32 0xc10e6f4.
The fire mode accessor 0x3984880(config, index) is the list's data (0x3098730(config + 0xd0)) + 0x30 * index; the count is config +0xd8.

### The Firing request, 0x146e350(driver) (ported: `WeaponFiringRequest`), and the manager's side
HeroWeaponStateIdleReadyLocal's CheckTransitions 0x1472050 is 0x146e350 || 0x146e150 (the latter asks for HeroWeaponStateIdleReady again on a weapon change; read,
not ported). 0x146e350 by the result: 8: the weapon's vf78 when the manager may fire, words cleared; 2: its vf26 (cancel), words cleared; 1 and 9: without the weapon
the words are cleared; a kPassiveFire trigger (and manager +0x744 without 0x300) fires through vf24 with no state; nothing when the manager may not fire; **when
0x115df30(manager) or a Firing state with a pending shot (0x115dfb0): 0x115e100 stores the words in the manager** (+0x910 the trigger, +0x914 the result, +0x918
the handle; +0x920 the time unless a usable request with its weapon was there), which is what the hero's weapon transition HTM +0x688 reads; **else the manager's
vf58 (+0x1d0) is asked for HeroWeaponStateFiring** (0xb2639b0) with a request of 0x146f0a0's base: +0x23 u16 the handle, +0x25 the manager's +0x874, +0x26 the
result, +0x2a the trigger index (before it, a trigger whose UserStateIndex is under the config's +0xc8 announces that state through 0x113a320).
0x115df30: the manager's mode (0x115c140) 3: true; 1: false; 2: true unless the hero's weapon transition ran after the mode's change and this frame (TM +0xb70,
which HTM +0x688 writes, above manager +0x880 and not under the frame counter). So in the fire states (mode 1) a tap re-enters Firing on its frame, and from idle
(mode 3) the hero's state comes first.
HeroWeaponStateFiringLocal's OnEnter 0x14713b0 (read; its two effects hosted): driver +0x140 = the request's trigger; **0x115d980: the manager's stored request
cleared**; for a trigger of a kind other than 4, 11 and 12 with Button 0, 1, 4, 8 or 9: **the button's press consumed** (0x146da50: HeroButtonCache_Consume of the
table's action with window 0; a gadget slot's own button too), which is why a tap answers the poll for one Firing entry.
HeroWeaponStateFiringLocal's CheckTransitions 0x1471710 (read, NOT ported): with the result 1 (or 2) it is 0x146e350 again (+0x149 set on a re-entry); for the
charge-up kinds the weapon's vf25 / vf26 by the phase; it asks for HeroWeaponStateIdleReady when the weapon is gone, when the state's phase (+0x108 of the
processor, a timed state) is 4, or through 0x146e150 when the trigger's slot is back in state 1.

### HeroWeaponStateFiring's timers, 0x146f900(state, definition, result) (read in part, NOT ported)
OnEnter 0x146ec80: +0x120 the trigger (request +0x2a), +0x18c the stance 0x115bf00(manager) (3 in the takes), +0x170 the interval 1 / vf48(w, 0) (the rounds per
second), +0x124 the trigger's kind, +0x190 its HandType, manager +0x874 = request +0x25, then 0x146f900. There: +0x138 the fire animation (the definition's
FireAnimName hash, +0x44; empty in the install, so by the stance: 3: 0x7da387ea, or 0x10dfef3d for the left hand; other stances other names), +0x13c the additive
one (+0x94); +0x160 the base delay and the playback rate from the time of the event 0xf1e15095 in that animation (0x32570a0(actor, animation, event)) against
the weapon's +0x6bc or the hero config's +0xd0; for the stances 3 and 4: +0x164 = base + config +0x88 (-1 when that is negative), +0x168 = that + config +0x8c,
**+0x17c = base + config +0xe0** (the firing-over time: 0.1333 in the takes), +0x16c = base + config +0x84, +0x180 = config +0x80 (0.3 in the takes); then the
state's phase +0x108 by the kind (1, 2, 7 .. 10: phase 3 with its flag bit 0 cleared). The config is 0x107db70 of the hero's component 0xb1f26d0's +0x80 (its class
and the install's file are not looked up). What makes the shot leave 2 or 3 frames after the entry and the state end 39 frames after it is in the batches
0x14702a0 / 0x1470990, not read.

### The wall check's timing and seeds (round seventeen, item 3: in part)
- **The window's countdown** is the head of the behavior's update 0x4a84d0(behavior, dt) (ported: port/botstate/wall_setup.cpp `WallWindowStep`): the delay +0x3b4
  loses the dt while it is above it (also for a dt under 0 or not a number); once it is not, it is 0 and the window +0x3b8, while above 0, loses the dt (0 when it is
  not above the dt). Then the update switches on the reaction's kind (+0x34, 45 cases through the table at 0x4a8d18): kinds 0 and 8 (the takes' reaction) go to
  **0x4bfa40**, which asks the virtual +0x60 with the time +0x3c8, then 0x4bc740 and, in a state 0x843c90 answers for, 0x4b2b00, and ends the reaction through
  the virtual +0x68: read as far as that, NOT ported; which of these asks the wall check 0x4b2810 on which frame is not read (0x4a84d0 itself calls it only for
  the kinds 0x1c and 0x1f). After the switch 0x327c3a0 tests the reaction's state ("State %s failed in BehaviorBotReactGraph").
- **The default seed 0x62d5d0(component)** (ported: port/botstate/wall_trajectory.cpp `TrajectoryDefaultSeed`), made by 0x62d9a0 when nothing seeded the frame:
  the velocity is the mover's (its vf16(&out, 1)) and the gravity the mover's +0x61c when its +0x716; with a state of the class 0x3f5600() on the bot's state
  component 0xc247f40 (0x3675a90) that state's velocity 0x8333d0 and the negative of its 0x833130; else with one of the class 0x3f5ba0() its 0x848400 and minus the
  size of its 0x8483f0; else no gravity while a state of the class 0x3f68c0() exists. The displacement is velocity x the look-ahead +0x6cc with y plus gravity x
  look-ahead squared x 0.5; an earlier seed's displacement stays when the new one is not longer; +0x694 the velocity, +0x6a0 the gravity, +0x684 and the time
  test +0x6c9 set. The classes' names are not read (their getters lie beside BotStateFlung's and BotStateKnockUp's enters 0x8341b0 / 0x8484f0).
- **The plain shot's WallStickDistance**: ShotWebShooterPrius's SetDefaults (vf10 0x1c2e910) writes +0xd4 = 1.0 (and +0xd0 = 3), the value the takes' event
  carries; the install authors 2.5 for the charged blast only.
- The wall state's warp query 0x28c7f70: not read.

## Round eighteen of claude-rangedtarget (2026-10-13): HeroWeaponStateFiring

### The state (0x1a0 bytes; ported: port/state/weapon_firing.cpp, msm2/weapon_firing.h)
Words: +0xf0 the manager, +0x100 the weapon's handle (the request's +0x23, base OnEnter 0x14721c0), +0x108 the phase (a timed state; +0x10a its flags, +0x10c the
set's time, +0x110 the state's actor handle), +0x114 / +0x118 / +0x11c the fire, additive and base animations' handles, +0x120 the trigger, +0x124 its kind, +0x128
(phase 2 ends without the animation; 1 at every exit of the takes, set by unported code), +0x129 (no fire animation needed: the definition's flag bit 10), +0x12c
0x146f590's answer, +0x138 / +0x13c the fire and additive animations, +0x140 .. +0x148 three names of stance 1, +0x14c / +0x150 the two hands' weights (manager
+0x840 + 4 * hand), +0x158 the manager's +0x838, +0x160 the fire time, +0x164 / +0x168 the pitch hold and blend out, +0x16c the length, +0x170 the interval
max(1 / vf48, 0.0333), +0x174 / +0x178 the wrist snap, +0x17c the firing-over time, +0x180 the post fire duration, +0x184 / +0x188 two animation times (1e30),
+0x18c the stance (the manager's +0x888 at the entry), +0x190 the hand, +0x194 a shot is pending, +0x195 the state animates, +0x196 (stance 4 taken), +0x197.
- **The constructor 0x146f250** (ClassInfo 0xb2639b0 +0xc0 / +0xd0): the phase {0xff, 0xff, flags 0} set to 0xff, the three handles 0. **vf10 0x146e870**: the
  phase's flags (& 0xf9) | 8 with the handle of 0x29ba730(state): the hero actor's clock; phase 0; +0x138 = 0xda3e8326, +0x194 = 1, +0x195 = 1, +0x15c = 1, every
  timer -1, +0x184 / +0x188 = 1e30, the hand 0; three listeners (0x29b9ef0).
- **OnEnter 0x146ec80(state, request)**: the trigger (request +0x2a), the stance, the component 0xb1f1e20's vf10(0x4000000); with the weapon: the definition
  0x3737c80, 0x185a700, the interval; the result 9 calls the weapon's vf23 and clears +0x194; the kind and, for the class 0x18b5f6c5, the hand (unless 2); the
  manager's +0x874 = request +0x25; 0x115b6c0 (bit 2 of +0x8f0 cleared, 0x115c7c0); the manager's slot of the weapon (0x115bee0: ten 0x28-byte slots, the handle at
  +0x6c) selected through 0x115cac0 (left) or 0x115cb20(.., 1); **0x115ca80: manager +0x890 = the game time, +0x88c = the hand** (what the hand pick 0x115bae0
  reads); the timers; the component 0xb21c650's 0x1013280, 0xae83570's 0x418b20(0x99, 0) unless the weapon's class is 0xba19e50 / 0xba19c40, the message 0xc38cf030.
- **The timers 0x146f900(state, definition, result)**. The config is HeroGadgetConfig (0x107db70 of [cache + 0x80]; reflect.tsv; SetDefaults vf10 0x1f2a330):
  +0x58 PartialTweenFireData (stance 1: +0x60 ExtensionHoldTime 0.2, +0x64 RetractTime 0.25, +0x68 RetractRelativeEndTime 0.05, +0x6c WristSnapStartTime 0.033,
  +0x70 WristSnapExtensionTime 0.133, +0x74 InterruptTime 0.25), +0x78 AimDualFireData (stances 3 and 4: +0x80 PostFireDuration 0.3, +0x84 AimDuration 0.6, +0x88
  PitchHoldTime -1, +0x8c PitchBlendOutTime 0.25), +0xc0 SwitchHandTime 2, +0xc4 / +0xc8 the hand angles 60 / 180, +0xcc DefaultFireAnimTime 0.1, +0xd0
  DefaultFireTime 0.1, +0xd4 InitialHipFireTime 0, +0xd8 DefaultPitchHoldTime 0.1, +0xdc DefaultPitchBlendOutTime 0.1, +0xe0 DefaultPostFireInterruptTime 0.1, +0xe4
  DefaultPostFireStopDriverTime -1, +0xe8 DefaultPostFireIdleTime 1. The install authors DefaultFireAnimTime 0.0333, DefaultFireTime 0.0333,
  DefaultPostFireStopDriverTime 0.198 (and AirFireData, the recharge, QuickSelectData).
  In order: a kPassiveFire definition (flag bit 1, the manager's +0x744 without 0x300) does not animate (+0x195 = 0); a definition with ShotIndex 16 or of kind 12
  has no pending shot and does not animate; the animations from the definition (+0x44, or +0xa4 with aim type 0 and the weapon config's +0x221; +0x94), else by the
  stance and hand (3: 0x7da387ea / 0x10dfef3d, or 0xb069c2ea / 0x6428fd35 with the actor component's flag 0x8000; 4 the first pair; 1: 0x23a80d26 / 0xc6acc5cb; 0:
  0xda3e8326 / 0x29f12e80 or 0x17de6a2f). **The fire time**: the weapon's +0x6bc when it is not under 0, else DefaultFireTime (InitialHipFireTime on the hip fire's
  path: [cache + 0xd8]'s 0x115c6e0 false, the weapon config's +0x221, aim type 0; stance 2: the fire event 0xf1e15095's time in the playing animation). The
  animation's rate is that event's time in the fire animation (0x32570a0; DefaultFireAnimTime without) over the fire time. Stances 3 / 4: **+0x17c = the fire time +
  DefaultPostFireInterruptTime, +0x16c = the fire time + AimDuration**, +0x164 / +0x168 from PitchHoldTime / PitchBlendOutTime when above 0, +0x180 =
  PostFireDuration. Stance 0 (and 2): the Default pitch times, +0x17c the same, +0x16c = the fire time + DefaultPostFireStopDriverTime when that is above 0. The phase
  by the kind: 1, 2, 7 .. 10: 3 (flag bit 0 cleared); 4: 3 for the result 1, else 1; 11, 12: 1; else 4. Then the animations' requests (0x146f1c0, 0x146f0e0), and
  **without the fire animation's entity where one is needed the fire time is 0**; the entity's rate (+0x404, within -20 .. 20); 0x1470990(state, 0), 0x14702a0(state, 0).
- **The batch 0x146eff0(list, n, dt)** (ClassInfo +0x18), per state whose +0x25 has bit 0 and not bit 1, with dt * +0x18: 0x1470ff0, 0x14702a0, 0x1470990 (the last
  two: the stance's base animation and the animations' weights; read in part, NOT ported).
- **The update 0x1470ff0**: phase 1 -> 2 unless the fire animation's slot is in the graph's mask +0xa0 and not in +0xa8; phase 2 -> 3 with +0x128 or when 0x8f3b90
  says the animation is done; **phase 3: with a pending shot and a fire time not under 0, the shot (0x146f3d0) once 0x3676890(phase) >= the fire time, and nothing
  more while a shot is pending; then phase 4 when the length is above 0 and the time has reached it**, or the manager's stance left the stance's group (3 / 4, or 3
  itself), or became 2, or (other stances) the animation is gone or done.
- **The fire 0x146f3d0**: +0x194 = 0; the weapon of 0x115cfe0(manager, handle), or the manager's weapon of the class 0xba19920 when its two tests hold or the aim
  target's component 0xae9afe0 says so; the trigger, or 0x115bfe0's when the manager's +0x8f1 has bit 3 and the fire animation's variable 0x65df552d is not 0; the
  weapon's vf24 (+0xc0).
- **0x3676890(timed state)**: the clock by the flags (bit 1: 0x34588b0; bit 2: the input time; bit 3: the handle's object, 0x28a5340; else the game time), as an f32,
  less the set's time, not under 0.
- **The Local's CheckTransitions 0x1471710** (the driver's +0x140 the trigger, +0x144 its kind, +0x148, +0x149): IdleReady when the weapon is gone; when the manager
  may not fire or the weapon has no slot (0x3746dc0): the kinds 3, 4 and 11 drop the poll's words, a pending shot or phase 4 asks for IdleReady, else nothing more
  unless the manager may fire; the poll's result 0 handles the release once (kind 11: vf25 or vf26 by the slot's state; 3: vf25; 4: vf26 in phase 2); the result 1
  of a kind 4 in phase 2 fires; else the results 1 and 2 go to 0x146e350 (+0x149 on a re-entry); a slot back in state 1 asks 0x146e150; **phase 4 asks for
  IdleReady**. 0x146e150: IdleReady (request +0x26 |= 4) for a hero state of the class 0xb2503d0 with the manager's +0x934 bit 2; else when the slot's weapon key
  (0x3747230: ((+8 & 0x7ff) << 20) | (+0xc & 0xfffff)) is not the driver's +0x12c and the manager's vf32 allows, with +0x26 |= 1 or 2 by its vf54 / vf35 / +0x8f0.
- OnExit 0x146ea70 (read, NOT ported): the manager's 0x115ca50(hand, +0x14c, +0x168 - +0x164) and 0x115caa0(+0x158, ..), the animations' ends, manager +0x864 = 0.

### What the takes show
Every one of the 37 firing_exit dumps (webshot-5 15, webshot-4 10, airfire-1 12): stance 3, +0x160 0.0333, +0x164 / +0x168 -1, +0x16c 0.6333, +0x170 0.0667,
+0x17c 0.1333, +0x180 0.3, the phase's flags 8 (9 once phase 4 was set), the animation 0x7da387ea (right) or 0x10dfef3d (left). The entry-to-shot frames: 2 or 3 by
the frames' recorded dt on the ground (the sum of two is 32.8 .. 34.2 ms against 33.3); in the air's slow motion the phase's clock advances 14.4 ms a frame.

## Round nineteen of claude-rangedtarget (2026-10-13): the air shot's slow motion, TapMaxHoldTime's source

### The hero's time scale (ported: port/timescale/hero_timescale.cpp, msm2/hero_timescale.h; from the disassembly)
- **The air assist, the melee system [cache+0x178]** (+0x128 the kind, +0x12c a delay, +0x140 bit 5): 0x10b9400(melee, kind, delay) stores both and, for a delay
  under 0, calls 0x10b95e0: bit 5 on, the delay -1, HeroMeleeConfig (0x107ddc0 of [cache+0x80]) + 0x7e8 (kind 1, AirAssistFireGadget), 0x7b8 (3,
  AirAssistJumpOffTarget), 0x818 (4, AirAssistAirCounterDodge, channel 0x14) or 0x790 (any other, AirAssistDefault); a MeleeAirAssistData is 0x28 bytes (+8
  Enabled, +0xc HeroTimeScale, +0x10 WorldTimeScale, +0x14 Duration, +0x18 BlendInTime, +0x1c BlendOutTime, +0x20 AllowExternalTimeScaleToAffectHero; SetDefaults
  vf10 0x1f4af00: 1, 1, 1, -1, 0, 0, 0); when Enabled the request {record 4, the five floats, channel 0x13, +0x1c 0, +0x1d AllowExternal} goes to 0x1100b70. 0x10b6c30:
  0x11006d0(manager, 4, -1.0), bit 5 off. 0x10b7f30: record 4 running. What counts a delay of 0 or more down is not read.
- **HeroTimeScaleManager [cache+0xb0]** (ClassInfo 0xb223b40): six records of 0x28 bytes from +0x4c (the layout is in the header), +0x48 the match component's
  handle, +0x21c record 3's target, +0x220 the channel last set. **0x1100b70 start**: the record's targets and times, its start values the global scale (0x9f97430)
  and that times the actor's scale [actor+0x90]. **0x11006d0 stop(record, time)**: a time under 0 is the record's own BlendOutTime; not above 0 ends the record;
  else the blend out's time (times how far a running blend out has to go, LinearStep 0x424bc0) and a duration of 0.001. **0x1100990**: bit 3. **0x1100c90 update(dt)**:
  the real dt is the frame's sim dt 0xc10e6e8 over the global scale; record 3 stops when its target is gone; the least scale of the channels no record uses (the
  external scale); per running record: the blend's time left counts down by the real dt, the duration by dt; at the duration's end bit 0, the blend out's time cut
  to how far the blend in came, the start values the scales of now, the world's target 1; the hero's and the world's value by the blend (while blending out the hero's
  target is the global scale: the actor's scale returns to 1); a record with no duration and no time left ends. The first running record gives the world's scale,
  the hero's and the channel (record 5 not when HeroWAMUser's +0x16c has bit 2; else record 5 joins with the smaller of each). A hero scale above 0 goes to the
  ActorTimeScaleMatchRealTime component (created when missing), else the component is removed; a world scale above 0 is set on the channel (0x2db0190, rate -1,
  type 0, or 2 for record 5 alone), the channel before cleared (0x2daf240) when it differs; else the last channel is cleared and +0x220 = -1.
- **0x2daf240(system, channel)**: the channel's TimeScale components removed, its request slot reset, then 0x2db0190(channel, 1.0, -1, null, 0).
- **ActorTimeScaleMatchRealTime** (0x68 bytes; ClassInfo 0xc2039b0; the prius' defaults 0x3823f50: MaxTime -1, BlendOutTime 0): vf10 0x33682a0: +0x60 over the
  double global scale 0xc10e6a0 (0 when that is not above 0), not under 1 with +0x64. The system's update 0x33685f0 calls 0x3367fc0(comp, dt) per component: MaxTime's
  countdown starts a blend out toward 1; within 0.0001 of 1 while blending out the component removes itself; then 0x28a6230(actor, scale): the actor's +0x94 takes a
  value that differs by more than 0.0001 and the actor is queued (+0x10 bit 14, the list 0xc0bec88) for the engine to apply it to +0x90 and the components' +0x18
  (that pass is not read). vf3 0x3367dd0 (the release): 0x28a6230(actor, 1.0).

### What dev/airfire-1 shows (first chain: afl_enter 3803, the shots 3805 and 3823, afl_exit 3865)
The hero's scale (the Local's +0x18 at the batch) is 1.06457, 1.13997, 1.23597, 1.35463, 1.50726, 1.7 on 3806 .. 3811, 1.7 to 3848, then 1.35524, 1.14355,
1.01130, 1; the frame's sim dt is 0.90 .. 0.49 of the real interval on 3806 .. 3811, about 0.5 to 3848, and back at 1 on 3854: the manager's first update is in the
event's own frame, the duration (0.35 s of the hero's time, restarted by the second shot) ends 25 updates after it, the blend out takes six.

### WeaponSettings.TapMaxHoldTime
The settings block "Weapon" (.data 0xc27a000; its record 0xa890128) is loaded by its callback 0x3b20130 (0x30a38f0(block, source, descriptor 0xa88ffe0, ..)) from the
exe's embedded settings text (image 0xa0282f0, 0x16481 bytes, encrypted with the 32-byte key at 0xa0282d0; port/settings `DecodeEmbedded`), which has
`Weapon { TapMaxHoldTime = 0.25 }` over SetDefaults 0x3b20170's 0.3.

## Round twenty of claude-rangedtarget (2026-10-13): when the wall check is asked, the trajectory check's frame

### The update of the reaction kinds 0 and 8, 0x4bfa40(behavior) (ported: port/botstate/react_update.cpp `ReactKindUpdate`, msm2/wall_hit.h)
BehaviorBotReactGraph's vtable 0x530eb38: vf1 0x4a7dc0 (the behavior's start: caches the components' handles, runs vf16 0x4a9c20, then the trajectory check's
0x62d9a0), vf4 0x4a84d0 (the update: the wall words' countdown, then a switch on the kind +0x34), vf7 0x4a8dd0 (the component of the handle +0x64 -> 0x62d9a0: the
per-frame call, after the update), vf12 0x4a8e00, vf13 0x4a8ef0 (the reaction's end), vf14 0x4a9030 (the react graph manager's current result to vf15), vf15
0x4a9080, vf17 0x4a9d10.
- 0x4bfa40: the behavior's BotStateHitReactGame (0x327c1c0 with the class 0x3f59c0, whose name string is in its getter); arguments {time -1, direction 0, flags}
  with flag bit 0 and the time +0x3c8 when that is above 0; **vf12(behavior, &args)**; when it took nothing 0x4bc740; when that took nothing and the hit react
  state is done (0x843c90: its +0xdc against the entity's +0x400 x +0x3f4, else the state's vf7) 0x4b2b00; when nothing took and the state is over (0x327c320),
  +0x498 bit 1 is set or the hit react was done, vf13 with a record that is zero but two -1.0 and the bit.
- **vf12 0x4a8e00**, each step ending the update when it takes: vf14 (the pending reaction: react_pick -> react_exec), **0x4b2810(behavior, 0) the wall check**,
  0x4bd070 (reads system_PlummetRescuerConfig), with flag bit 2 0x4b2eb0(behavior, -1), 0x4b6110 (vf15 on the manager's result at +0xc48), 0x4b2750 (the manager's
  +0x15c48 record, key 0xce972d0a), with flag bit 0 vf17(behavior, -1, -1, time, direction or null by bit 1).
- 0x4bc740: the hit react component ([[behavior + 8] + 0xe8] + 0x1c, a 0xadf08f0; read through null without one) has a time +0x3b0 (f64); when the game's time
  0xc10e6e0 less it is 0 (or not a number) 0x4bc4b0 -> 0x4bc510(behavior, 0, the actor's component 0xb8792d0, 0.25), which builds a DamagePacket and runs the
  react graph. What stamps +0x3b0 is not read.
- So **the wall check is asked on every update of the kind that starts no pending reaction**. dev/webshot-5 (4117 / 4118 / 4119) and dev/webopen-1 (3444 /
  3445 / 3446): on the effect's frame E the behavior starts (vf1: react_pick from another stack depth) on the shot's own event; on E + 1 the update's vf14 starts
  the StatusWebbedImpact reaction (react_exec answers 1; the wall words are set up: types 1 / 0 / 1, delay -1, window 0.1; +0x3c8 = -1, +0x498 = 0x20); from
  E + 2 on vf14 answers 0 and 0x4b2810 is called every frame, also after the window is spent (it returns before the query then).

### The trajectory check's frame (dev/webopen-1, hooks re/specs/gadgets/wall_window.spec)
Per frame and bot, in this order: **0x62dbc0** (the component's batch update: the probes' results), **0x4a84d0** (the behavior's update: countdown, 0x4bfa40, the
wall check's query 0x62c030), **0x62d9a0** (vf7: the default seed 0x62d5d0 when nothing seeded the frame, then IssueCollision 0x62cb00). The reaction's setup on
E + 1 makes a new component (another address than E's) and seeds it by distance (1.45 m along the shot); that frame's 0x62d9a0 issues it. The check on E + 2
reads those probes. Every later frame's probes are the default seed's: in the take the mover's velocity 0.87 .. 1.43 m/s (about 0.87 of the bot's move per frame
over the frame's dt), no gravity, a displacement of 6 .. 10 cm, the time test on. The window: 0.1 s less each update's dt from E + 2, six checks with a query
(3446 .. 3451, 0.000431 s left at the last), none on 3452.

## Round twenty-one of claude-rangedtarget (2026-10-13): HeroWeaponStateFiring's animation side (the user's note on clip 10)

Ported: port/state/weapon_firing_anim.cpp (msm2/weapon_firing.h FiringAnimEnv); hosted: gta/plugin/src/msm2host/webshooter.cpp `AnimEnv`. IDA decompiles (re/ida.sh decomp) and the
disassembly of 0x1470990 agree with the port.

### What the state asks of the hero's graph (stance 3, the install's triggers)
- **OnEnter's timers 0x146f900 call 0x146f1c0(state, graph)**: `AnimGraph_Request 0x28c7080(graph, &h, +0x138, 0, -1.0, 0)`, the handle to +0x114, and +0x184 = the time of the
  AllowEarlyTransitionEvent (0x3bff28c9) in the new entity (0x3257000), 1e30 when it is not above 0. **+0x138** (the trigger's FireAnimName is empty in the install): the right hand
  **Dual_Fire_Right 0x7da387ea** (animset layer 4), the left **Dual_Fire_Left 0x10dfef3d** (layer 3); 0x146f0e0 does the same for the additive +0x13c, which the install's triggers do
  not name (+0x94 empty: Dual_Fire_Add_Right 0x6f82e31d / _Left 0x86524864 exist, layers 4 / 3, and are never asked for). Both fire classes: class flags 0x303 (bit 1: **additive**,
  0x100 all events, 0x200 no sync), blend words 14 .. 17 = 0.1 / 0.1 / 0.25 / 0.2 s (in / out), 0.4 s long, a 1-D blend of five Aggro_Dual_Aim_Fire_<hand>_{L180,L090,C000,R090,R180}
  clips on Aim_Horizontal (7 and 10 clip-group variants); no fire event 0xf1e15095 and no AllowEarlyTransitionEvent in them (the fire event is in the stance 0 classes: Fire_Right_Full
  0.1 s, Fire_Right_Turn 0.1333, Fire_Left_Turn 0.1667). 0x146f340 pins the new entity's kElevation, kSpeed, kAwareness, kCombatLocation, kIndex and kGadgetAimLayer tags and sets the
  variable 0xbcb74ebf.
- **The rate**: the timers set the entity's rate to (the fire event's time in the clip, DefaultFireAnimTime 0.0333 without) / the fire time (0.0333): **1.0**. From the fire time on,
  **every batch (0x1470990, after the base animation 0x14702a0) sets the rate to (length - length * phase) / PostFireDuration (0.3)**, so the clip's rest plays out ever slower
  (1.2 at the shot's time, 0.5 after 0.3 s, 0.15 at the state's end) and the phase approaches 1 without a lap. The batch also moves the aim driver's weight +0x158 toward 1 (to 0 after
  the pitch hold, -1 in the install: never) and sets the graph's variable 0x2f5fb96e to it; it releases an animation at its AllowEarlyTransition time (none here).
- **OnExit 0x146ea70**: the manager's hand weights (+0x840 + 4 * hand, +0x84c) and aim weight; for the next state of its own class (a re-entry: the next tap) the animations are
  **kept** (released only when looping); else the base animation, the fire and the additive animation are released (`0x28cadb0`: a blend out over the class's word 16, 0.25 s).
  So in a burst the old hand's animation stays on its layer until the next request of that hand replaces it or the last state's exit releases it; **a hand's animation that is
  neither (L in R L R) stays at the end of its clip** (the port's reading of the exit; no take records the graph).
- **The base animation 0x14702a0** requests the aim driver for the main driver's class from AimAnimNames (Move_Intro, Move_Outro, Move_Turn180, Move_Intro_ToOutro, Crawl_Dual_Aim_Full)
  or AimDefaultAnimName, which the install does not author (hash 0): nothing is requested while the hero is in HeroStateStationaryFire's Dual_Aim_Full. Not ported for the other cases
  beyond the code in weapon_firing_anim.cpp (no oracle).
- **The takes** (state_weapon_firing_replay, 37 exit dumps of dev/webshot-5, webshot-4, airfire-1): +0x138 is the right or the left clip, +0x13c is 0, +0x184 is 1e30, +0x114 is set in
  all 37. The hands in order (entry frame): webshot-5 R3414 L3422 R3440 | L4071 R4088 L4106 | L4626 R4643 L4661 | L5139 R5157 L5175 | R5647 L5664 R5682; webshot-4 L3408 R3422 L3440 |
  L3950 R3966 L3984 | R5386 | L6202 R6218 L6236; airfire-1 R3803 L3820 | R4254 L4271 R4289 | L4723 | L5157 R5174 | R6059 L6076 | R6384 L6400. Inside a burst the hands alternate; the first
  hand of a burst is not the opposite of the last one's (R L L, L L, L L, L R, ...): the hand pick 0x115bae0 (SwitchHandTime 2, the hand angles 60 / 180) is not ported, the host starts
  a burst with the right hand and alternates.

### What the graph shows on the host (webfire_anim_host, RB x 3 at a ped 7 m ahead by a wall)
The fire animation is requested on the Firing entry's frame (press + 5 .. 6), blends in over 6 frames (0.1 s) to weight 1, the hand locator moves 0.15 .. 0.55 m relative to the chest
(additive, over Dual_Aim_Full), the last animation blends out over 15 frames (0.25 s) after the state's end (38 frames after the entry). Fire_anim= in the plugin's status line.

### What the GTA player does not show yet
anim.cpp plays layer 0's baked clips only (three priorities of TASK_SCRIPTED_ANIMATION). The fire classes are **additive layer 3 / 4 classes**: they are not in the bake (anim/bake_classes.py bakes
layer 0, `assert b[12] == 0`), and a baked copy of them would be additive deltas (identity where untouched, anim/bake_swing.py Pose.additive), which GTA cannot play as a clip. See docs/log/claude-rangedtarget.md
"Round twenty-one" for what a GTA playback needs.
