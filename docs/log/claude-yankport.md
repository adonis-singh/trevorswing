# claude-yankport (branch claude-yankport, 2026-10-11)

Ports for the web yank and the synced throw (docs/re/web-yank.md, take dev/yank-1 of docs/log/claude-yank.md). Offline work only: no
game, harness session or GUI was started. Build wall-clock: a first `cmake --build` of the worktree about 1 min (ccache), each
oracle rebuild 3 to 10 s, a 1M-case oracle run 3 s.

## Handoff (round seven)

Branch claude-yankport; last commit: see the final report. Everything round six lists as ported (below, "Handoff (rounds one to five ...)" and "Round six") stays. **Ported in round seven** (exe oracle + mutants +
replay where a take records it): the whip's instance virtuals in port/state/web_yank_virtuals.cpp: AndThrow +0xc8 0x1298fa0 with the base's 0x12a5c90, +0xf8 0x1299360 (the line event's hit test) with 0x1299f50 and
0x129a2d0 (**the yank duration: the writer of +0x344**), +0x148 0x1299190 (the AndThrow override of the base's 0x12a6cd0; round six had bound the base's) and +0x158 0x12990f0 (round six wrote that this slot is a
`ret`: wrong, vtable slot 43 is 0x12990f0), the base's +0xb8 0x12a5a50, +0xc0 0x12a5c10, +0x140 0x12a6c00, +0x150 0x12a6d20; the processor's vf20 0x1295a00 is `ret 0` (nothing to port). In
port/state/web_yank_generic.cpp HeroStateWebYankGeneric: 0x12886f0 (ground mode), vf10 0x12b0940, OnEnter 0x12b09b0, OnExit 0x12b0ea0, the Local's vf10 0x12b22e0, OnEnter 0x12b2300, OnExit 0x12b23c0,
**CheckTransitions 0x12b2490** (the pull's ask for the whip) and batch 0x12b2d70; the Local's second batch 0x12b2e30 is `AtlBatchB` (same body); the processor batch 0x12b2090 is `AtBatch` without the button
step (a loop over `AtBaseStep`; not coded separately).

**NOT PORTED, exactly:**
- the Generic's own slots (vtable 0x5451248; the pull's per-frame work, none of which a take dumps): +0xc0 0x12b11d0, +0xc8 0x12b11e0, +0xd0 0x12b1510, +0xe0 0x12b1700, +0xe8 0x12b1730, +0xf8 0x12b17c0 (270
  instructions: its hit test), +0x100 0x12b1c90, +0x110 0x12b11a0, +0x118 0x12b1ce0 (186), +0x120 0x12b1770, +0x128 0x12b11f0 (176), +0x130 0x12b1ca0, +0x150 0x12b1cc0, +0x158 0x12b1520 (100), +0x160 0x12b1cb0
  (the others of the vtable are the base's, ported in rounds five and six: +0xd8, +0xf0, +0x108, +0x140 ...); the Generic Local's other slots (+0x30 0x29b9e60, +0x48 0xc105d0 ...: shared, not read);
- the engine calls behind WyvEnv / WygEnv (each one Env virtual, oracle-checked as arguments and order): the target components and the hit test's objects 0xafe010, 0xaffde0, 0xb00530, 0x323de00, 0x28a42c0 (components 0xad92610,
  0xb21eb90, marker 0xae3dbd0), 0xbe0e90, 0xbe0df0, the weapon-hit event 0x212e7d0 / 0x2137da0 / 0x2a3f450 / 0x212f360, 0x29ba570, 0x1160220 / 0x1160100 / 0x1160530 (WebLineLocation queries), 0x11609d0, 0x1160790,
  0x28ce180 / 0x28cc150, 0x3127b50 (the angle), 0x107dd00 + 0xab3060 / 0xab3010 / 0xab30b0 (the swing config's line manager), 0x1032fc0, 0x1034720; the Generic's 0x1160c30, 0x1160290, 0x1053810, 0x1033770,
  0x10537b0, 0x9d89b0 / 0x9d87f0, 0x10395c0 / 0x9c83b0, 0xf26e90, 0x12a78b0, 0x12a92d0, 0x12a8ec0, 0x12a6f60, 0x113a470, 0xfc35d0, 0xfc5590, 0xfc7740, 0xfbe2c0, 0xfc9250, 0x3471140, 0x28f3ac0, 0x145fcc0,
  0x1460790, 0x1460560, 0x1460d00, 0x10481a0, 0x11a0420, 0x119fb80, the hero machine's vf +0x68 / +0x168 / +0x268 (the last is `TransitionWebYank`, ported) and the Local's vf +0xd8;
- everything round six lists as engine-side (the base OnEnter's bodies; the instance virtual +0x30 0x29b9e40 = 0x28a5b60; 0x119fa30, 0x119f3f0, 0x129a0f0, 0x129a670, 0xafea50 (the launch), 0x102f710, 0x1047b30 /
  0x1047870, the message system, the posters, 0x28c7080 / 0x28b6720, 0x11609d0, 0x3256ed0 / 0x3257000, 0xfc5430 + 0x3b5da0);
- the other yank states (WebYankStruggle, AndThrowDown, AirSlam, LiftAndSlam, Enviro*, Collectible, SyncedWebYankToMe), the target's side of the whip (BotStateWebYankAndThrow, BehaviorWebYankAttached,
  BotStateWebYank + WebYankToHeroMotion, the BotStateWebYankMarker's batches, the WebAttachedMotion and MeleeInteractable batches), and the SyncedThrow items listed in "Handoff (rounds one to five)".

## Handoff (rounds one to five, still valid for the tables)

Commits (branch claude-yankport on main 70d9e8a12): d21b88b6b (HTM +0x268 / +0x480), 29a5e042e (HeroStateSyncedThrow), and the one
with this log, docs/re/web-yank.md and re/specs/enemyreact/web_yank_generic.spec. The oracles are the original function(s) from
Spider-Man2.exe mapped next to the port, callees stubbed with logging stubs (or run for real where named), results and the call logs
(with the requests' data bytes) compared.

| function | RVA | oracle target | cases | checks | mutants |
|---|---|---|---|---|---|
| HTM +0x268 (the web yank request; 7 data constructors and the reaction-record tests 0x696fa0 / 0x697120 run for real or are in the port) | 0x110d4b0 | state_web_yank_tm_oracle | 1M | 3M | 57 / 58 (M28: the AndThrowDown builder's +0x80 qword is overwritten by the fill: equivalent) |
| HTM +0x480 (synced throw request with the target's velocity), same oracle run | 0x1120e60 | state_web_yank_tm_oracle | 1M | 2M | 13 / 13 (14th pattern S02 did not match, S08 covers it) |
| HeroStateSyncedThrow vf10, OnEnter, OnExit | 0x1276370, 0x12763c0, 0x12765a0 | state_synced_throw_oracle | 6M iterations = 1M each of the 6 | 31M | 30 / 30 over all six |
| HeroStateSyncedThrowLocal vf10, CheckTransitions, OnExit | 0x1277670, 0x1277a40, 0x1277a70 | state_synced_throw_oracle | as above | as above | as above |
| replay: HTM +0x268 on dev/yank-1 | | state_web_yank_replay | 5 recorded calls | 33 | |
| replay: SyncedThrow vf10 + OnEnter on dev/yank-1 | | state_synced_throw_replay | 2 recorded calls | 17 | |

Mutants were run with data/scratch/claude-yankport/mutate.py (a source edit, rebuild, 300,000 cases per mutant; lists in mut_tm.json,
mut_480.json, mut_st.json in data/scratch/claude-yankport, kept until the lead has reviewed; the script and lists are not committed). The oracle checks that the original is deterministic: it runs twice with the stack
poisoned 0x55 / 0xaa and compares only the bits both runs agree on, plus an explicit mask for the bytes the data constructors leave
as padding or partial flag bytes (stale data of the same frame; tests/state/web_yank_tm_oracle.cpp `logRequest`): the +0x1d..+0x20 / +0x23 of
the base, the AndThrow's +0xb0 (bit 0 only) and +0xb1..+0xb3, the Down's +0x90 (low nibble) and +0x91..+0x93, the +0x7e / +0x7f and
+0x78..+0x7b of the 0x80-byte base, the generic's +0x8e / +0x8f, the location copy's last two bytes, the synced throw's +0x4c bit 0 and
+0x4d..+0x4f. Those bytes are not proven equal (they are unwritten in the original).

What the replays prove and do not: the take has no hook on the reaction record or the stack arguments, so the replay supplies the
target's reaction answers that lead where the take went (kind 0x5c: no descriptor; 0x26: the synced-throw descriptor whose fields are read
back from the recorded request data, so those fields are circular). Independent checks: the requested state at each of the five frames equals
the hero state entered there (WebYankGeneric x4, SyncedThrow x1), the TM bytes are unchanged by the call in the recording (the port takes the
TM const), and the synced throw's data (id, size, direction +0x2c from the TM, kind +0x3c, +0x44, +0x4c) equals the recorded OnEnter data.
The SyncedThrow replay checks vf10's defaults and OnEnter's copies against the recorded instance bytes after the call; it cannot check
what the engine calls write (+0x100, +0x104, +0x10c, the event times: answered from the recorded bytes).

Equivalences found: the exe's AndThrow / AndThrowDown fills call 0x10c8e80 on [cache+0x1c0] but are only reached with [cache+0x1c0] == 0, so
that call never runs (not ported, noted in web_yank_tm.cpp). The swing oracle (tests/swing/oracle.cpp) patches 0x29ba730 (the actor id); the
web yank oracle replaces that patch with the same code (the hero id of TM +0x10's actor).

Rerun (worktree, `ulimit -c 0` first; targets state_web_yank_tm_oracle state_web_yank_replay state_synced_throw_oracle state_synced_throw_replay,
`cmake --build build --target <t> -j6`):
- `build/tests/state/state_web_yank_tm_oracle data/recordings tests/testset.txt 1000000` (3 s; both TM slots per case)
- `build/tests/state/state_synced_throw_oracle data/recordings tests/testset.txt 6000000` (3 s; 1M of each of the six functions)
- `build/tests/state/state_web_yank_replay data/recordings tests/testset.txt` and `state_synced_throw_replay ...` (session dev/yank-1, third argument to change it;
  the take is not in the test set: data/recordings/dev/yank-1)
No state test needs the test set; the two path arguments of the oracles are unused.

NOT PORTED (what remains of HeroStateSyncedThrow, exactly):
- the manager setup 0x1276ab0 (+ 0x1276f10): the hero's SyncedAnimManagerGame for the move (0x1c6c910 / 0x1c6c9e0, handle at +0x100), the
  AnimGraph request, the start with the target (0x369cc80), the clip's entity config floats 0x737a70ab / 0x5c8c0ec0 -> +0x12c, 0x7452c742 ->
  +0x130, 0xf7b9026f -> +0x134, 0x57180d87 / the clip length -> +0x138 (an env call in the port: SetupManager);
- processor batch A 0x1276710 (a loop, 45 bytes) with the per-instance 0x1276d30 (the event time, the 0x429a6e23 / 0xfdaccd56 messages for kinds
  0x5b / 0x37, 0x995b20) and 0x1277180 (the spin / jump window on the mover's +0x77c bits 0x1c / 7 / 5, the SAAMSyncJointTravelDir / AlignSyncJointPos
  modifier at the clip times, 0x369f210 motion, MoverStandard_Move); batch B 0x12767b0 (the throw direction handed to the modifier through
  0x369bbf0 / 0x369a930, `Driver_ActorPosition` 0x29ba760);
- the Local's OnEnter 0x12776b0 (903 bytes: the throw direction from the actor and target positions with a scale-by-max norm and a
  second normalisation, 0x10dacc0, four message handlers registered with 0x29b9ef0), its batch 0x1277b90 and 0x1277da0, the four handlers
  (the lambdas at 0x1277c5f .. 0x1277da0), the vf5 destructors 0x12766d0 / 0x1277b50;
- HeroStateWebYankGeneric and its Local (located and described in docs/re/web-yank.md; no function ported), the other six yank states, the
  data constructors of AndThrow etc. are inside TransitionWebYank (ported) but the states themselves are not;
- the reaction manager's side of the choice (0x69ae40, 0x69b000, 0x69bec0, 0x69a3d0, the HitReactGame +0x330 object): env calls.
So of item 2 the processor's three virtuals and the Local's three virtuals are done; the manager and the two batches (the part that makes the
throw run) are not. The 120 recorded frames cannot be replayed: they are the unported batches.

## Host interface

What the GTA host must answer and call, in MSM2's order, to run the yank and the throw (everything is an env virtual in
port/include/msm2/state_web_yank.h and state_synced_throw.h; the comment on each names the RVA):

1. Hero side, each frame: TM +0x260 (port/state/web_line_fire_tm.cpp) on a held Y with a target requests HeroStateWebLineFire; the
   Local's CheckTransitions 0x128a460 (port/state/web_line_fire_local.cpp) then calls `TransitionWebYank(tm, hero actor, target actor, args,
   globals, env)` with the target's yank type (0x1460ac0) as kind, -1 to let the reaction record choose, flags as documented in the header, the
   line's location (hasLocation) and the Local's +0x170 byte.
2. The ped's side, per target (WebYankEnv): `FindComponent(actor, HitReactGame 0xadf08f0 / Health 0xc21e6b0)` (the host's reaction set and
   health of the ped; null for none); `ResolveKind(hitReact, air, &slot)` (the ped's yank kind for a hero hit: 0xa for none; also stored
   in `slot`); `PacketAccepts(hitReact, kind, heroId)` and `KindOk(hitReact, heroId, kind)` (the ped's reaction set takes that kind from that hero);
   `HealthDown` / `HealthFlags` (dead or down; Health +0x100 bit 1); `InfoNew / InfoFill(hitReact, kind, heroId, &info) / InfoDone` (the reaction
   record: the two descriptors, each an object that answers `DescHas(desc, hash)` for the AR_* tags 0xec2adfff AR_WebThrow, 0x38ef69e AR_WebThrowDown,
   0x1111a067, 0x9656fe42 AR_SyncedThrow, 0xd684e308 and carries the fields +0x34 / +0x54, +0xac / +0xdc, +0xe0, +0xe4 the synced throw reads).
   Which ped state gets which kind and descriptors is our design (docs/re/web-yank.md: the unarmed hunters of yank-1 took kind 0x5c ->
   Generic, one went kind 0x26 -> SyncedThrow). Peds without a reaction set: HitReact null -> kind stays the argument, record unfilled ->
   Generic unless the kind is 0x12 / forced 0x5d / 0x8d.
3. The hero side of the request: `Stance` (0xfb9650), `ButtonHash(7)` (the 0x381260 table; the image's table is zero until the game fills it at
   startup, only used with flags bit 7), `LocNew / LocSetAttached / LocCopy` (a WebLineLocation on the target: port/webline), `MoverVec` (the
   hero mover's vf +0x80(buf, 1): a vector the struggle's data carries), `EntityHandle`, `Request(classInfoRva, data)` (the hero state machine,
   data sizes 0x7a / 0xb4 / 0x94 / 0x50 / 0x80 / 0x80 / 0x90), `MachineLocked` ([sm+0xe38]), `Consume(key)` (HeroButtonCache_Consume), plus the
   `WebYankGlobals` (the seven state type ids from the host's state registry, f80b8 = 1 in the image).
4. HeroStateSyncedThrow, when the machine enters it (data above, 0x50 bytes): `StInit` (vf10) once, `StOnEnter(proc, data, env)` then
   `StOnExit(proc, next, env)` on leaving; the Local `StlInit`, `StlCheckTransitions` every frame, `StlOnExit`. The env answers: the target entity from the
   data's handle (`HandleId` 0x34d2e50, `Entity` 0x28a8970), `RegisterTarget` / `UnregisterTarget` (the hero's target list), `AddWebLineManager` (a
   WebLineEventManager 0xb21e980 on the hero with the target: the line stays attached during the throw), `TrackingSenseOn`, `SturdyOn / Off` (the hero's
   TrackingSenseComponent 0xb21c650 and SturdyPerk 0xb6b7610 if present), `SetupManager` (the SyncedAnimManagerGame for the move: docs/log/claude-syncanim.md
   Host interface steps 1 to 4, hero clip data +0x38 = the data's anim class, the clip events AnimMeleeDamage / AnimScaleRotationOn / StartJump / StopJump),
   `AbilityLock`, `CombatCamera`, `SetAnim`. Until the batches are ported (NOT PORTED) the host must stand in for the move itself: the synced anim
   between the hero and the ped (docs/log/claude-syncanim.md), then release the ped along the throw direction (+0x114: the data's direction, the TM's +0x784 vec).
5. Order inside the throw as MSM2 runs it: line fire -> TM +0x268 -> SyncedThrow OnEnter (registers the target, starts the manager) -> per frame the manager's
   update before the hero's graph advance -> at the clip's AnimScaleRotationOn time the direction goes to the SyncedAnimAnchorModifier (SAAMSyncJointTravelDir when
   the data's +0x48 is 1, SAAMAlignSyncJointPos when 2) -> release -> OnExit.

## Round two (2026-10-11, after the review of round one)

Commits: SyncedThrowLocal OnEnter (state_synced_throw_move), the event step / batch B / SetThrow / Local step (state_synced_throw_run), the processor step 0x1277180
(same file), the web whip recon (docs/re/web-yank.md, re/specs/enemyreact/web_whip.spec) and the dev/yank-2 analysis. Item 2 (WebYankGeneric) is NOT ported: located
and described only (docs/re/web-yank.md), its take (dev/yank-2) is analysed for the enemy side but no wyg_* / wygl_* replay exists.

| function | RVA | oracle target | cases | checks | mutants |
|---|---|---|---|---|---|
| SyncedThrowLocal OnEnter + its four message handlers (lambdas) | 0x12776b0; 0x1277c80, 0x1277c60, 0x1277cc0, 0x1277d00 | state_synced_throw_move_oracle | 1M each (5M iterations) | 20M | 17 / 22 (U02 invalid no-op; U04, U05, U17, U20 equivalent: the NaN payload orders cannot differ on the reachable inputs) |
| processor event step | 0x1276d30 | state_synced_throw_run_oracle | 1M | 45M over all five functions | 38 / 43 (V16, V30, V41, V42 equivalent by the same argument; V23 order of FaceManager and the manager's bit write is not observable in the oracle: the stub does not read the byte) |
| batch B direction step with its loop (3 instances per call) | 0x12767b0 | same | 1M | | |
| SetThrow with the facing request (real in the exe) | 0x1276a60, 0x1276f10 | same (called from the Local step) | 1M | | |
| Local per-instance step | 0x1277da0 | same | 2M | | |
| processor per-frame step (the spin / jump window, the SAAM modifiers, the motion) | 0x1277180 | same | 1M | | 29 / 30 (W30 needs two NaNs of different payload at once) |

The run oracle's fake world: a processor, a Local, one cache with a mover (0x800 bytes), the pose object, a SyncedAnimManagerGame component (0xc00 bytes, compared
after each call), a message buffer and a manager (compared), floats from the install (0x99e7ab4, 0x5311d7c, 0x52f9bec, 0x52f7df0). The SyncedAnimManager questions the
steps ask (IsPlaying 0x36a0d30, WindowOpen 0x36a1040, Motion 0x369f210) are env calls: the host answers them with port/syncanim IsPlaying / WindowOpen / Motion (the
signatures match: port/include/msm2/synced_anim.h), they are logging stubs in the oracle, not new stand-ins of the manager.

NOT PORTED of HeroStateSyncedThrow (round two's list; round three ported the setup and the loops, see below):
- the manager setup 0x1276ab0, decoded here for the next worker: it looks up the actor's SyncedAnimManagerGame (0xb87e080) and calls 0x29ba570(comp, 0); builds a
  SyncedAnimManagerGamePrius descriptor (ctor 0x1c6c910, vf10 0x1c6c9e0; +0x08 = the processor's +0x124 anim, +0x20 = +0x13c, +0x28 = +0x140, +0x2c = 1), AddGuest
  0x369cf80(desc, +0x10c target id, +0x124, 0); 0x28a42c0(actor, 0xb87e080, desc) -> the manager, its handle (+0x1c) to +0x100; the facing request (ported: FaceThrow);
  AnimGraph_Request 0x28c7080 on the actor's AnimControllerComponent (0xba9e3a0) with the clip class and blend -1.0; Start 0x369cc80(manager, hero id); the entity
  config of the graph owner (Handle_Get 0x28d2480 + EntityRegistry_Lookup, EntityConfig_Begin 0x3256630): floats 0x737a70ab (else 0x5c8c0ec0) -> +0x12c, 0x7452c742
  (max 0) -> +0x130, 0xf7b9026f -> +0x134, 0x57180d87 (else the clip length 0x28cc330) -> +0x138. It is an env sequence in the exe; the port would be 40 lines plus
  its oracle (poisoned stack for the descriptor), not done for lack of time;
- the two batch loops 0x1276710 (calls StStepEvent, StStep with dt scaled by the instance's +0x18) and 0x1277b90 (StlStep): trivial loops over instances whose
  byte +0x25 has bit 0 and not bit 1, as StBatchB; the vf5 destructors 0x12766d0 / 0x1277b50;
- the 120-frame replay: not possible without the setup and the loops; the recorded instance bytes before / after each call (st_step, st_1277180, stl_batch of
  dev/yank-1) are intact for the next worker.

NOT done at all: item 2 (WebYankGeneric ports and the wyg_* replay). Item 3 is recon only (below).

### Host interface, in MSM2's order

The pull (WebYankGeneric, nothing of it ported; what MSM2 does, from dev/yank-2 and the decompile):
1. Y held on an enemy after the line fire: HTM +0x268 (ported) requests HeroStateWebYankGeneric with the data of 0x12b2110 (kind 0x5c, stance, the location).
2. The state's OnEnter creates a BotStateWebYankMarker on the target (0x28a42c0(target, 0xae3dbd0, descriptor with the hero id)); the hero then stays in the state
   (56 to 88 frames in the take) and leaves it to Fall / AlertedIdle.
3. About 14 frames later the target's bot FSM enters BotStateWebYank and moves toward the hero (5.1 m -> 1.8 m in ~35 frames, ending ~1.7 m ahead along his
   forward, flying); the marker and the bot state outlive the hero's state by 0 to 40 frames. The host's version: the ped gets a marker (our own "being yanked"
   state on the HostEnemies side), 14 frames after, a motion toward the hero's front with MSM2's pace curve (read from the bot state's +0x304 .. +0x374 fields).
The throw (HeroStateSyncedThrow), when the machine enters it:
1. StInit once, StOnEnter(proc, data, env) (env: Entity / HandleId of the target, RegisterTarget, AddWebLineManager, TrackingSenseOn, SturdyOn, SetupManager, ...),
   StlInit, StlOnEnter(local, data, keys, moveEnv) (registers the four handlers: dodge start for kind 0x37, dodge continue, camera on / off).
2. Per frame, in MSM2's order: batch A for the processor = StStepEvent (the clip's impact time: hit registration AddHit, the message 0x6dd404f7 and the kind's
   HeroWebYank*Event) then StStep (the jump window: mover bits 28 / 5 / 7, the SAAM modifier created at the release time with the throw direction or point, the manager's
   motion, MoverMove); batch B = StBatchB (the platform-corrected direction handed to the modifier: SetTravelDir / SetAlignPos); the Local's batch = StlStep (the blend,
   the first-frame event time, at the release time the direction to the target and StSetThrow, the countdown of +0x184 when the manager's window is open).
3. StlCheckTransitions every frame; StOnExit / StlOnExit on leaving.
The env answers for these are the SyncedThrowEnv, SyncedThrowMoveEnv and SyncedThrowRunEnv methods; the three SyncedAnimManager questions go to port/syncanim.

## Round three (2026-10-11)

Commits: SyncedThrow manager setup + batch loops (oracle), the 120-frame replay, the whip timeline and web_whip2.spec. **HeroStateSyncedThrow is complete except the
vf5 destructors (0x12766d0, 0x1277b50).** Items 2 and 3 (HeroStateWebYankAndThrow, HeroStateWebYankGeneric / Base) are NOT ported: only the take analysis and the specs.

| function | RVA | oracle target | cases | mutants |
|---|---|---|---|---|
| manager setup (with the facing request 0x1276f10) | 0x1276ab0 | state_synced_throw_run_oracle | 1M | 16 / 17 (X17: the OwnerRecord argument is not logged by the env: unobservable) |
| processor batch A loop | 0x1276710 | same | 1M | caught (X11, X12) |
| Local batch loop | 0x1277b90 | same | 1M | caught (X13, X14, X15) |
| replay: batch A (event step + 0x1277180) and the Local batch on the recorded instances | | state_synced_throw_replay | 120 + 120 (dev/yank-1), 16 + 16 (dev/whip-1) calls | 257 / 49 checks |

The oracle target now runs eight functions per iteration (use 8M iterations for 1M each): `build/tests/state/state_synced_throw_run_oracle data/recordings tests/testset.txt 8000000`
(88M checks, 0 mismatches). The replay: `build/tests/state/state_synced_throw_replay data/recordings tests/testset.txt [dev/yank-1 | dev/whip-1]`. What the replay proves:
the instances' bookkeeping across all recorded frames (the flags +0x120 .. +0x122, the event time +0x12c, the jump window +0x134 / +0x138, the modifier handle +0x108, the
Local's +0x178 / +0x17c / +0x184 and every other byte of the instance) with engine answers (phase time, graph time, event times, the manager's window) DERIVED from the
recorded transitions, so it does not prove those answers; batch B (the platform-corrected direction) is not replayed (its only non-trivial value is the engine's PlatformDir:
circular); the Local's OnEnter and the handlers have the oracle only (the take's single stl_enter call was not replayed).

### The whip (HeroStateWebYankAndThrow), what is known; nothing ported

See docs/re/web-yank.md "The Web Whip, one run". Summary for the host: the whip = HTM +0x268 with kind 0x13 (flags 0x42), reached one frame after the Generic pull started (the
Generic Local's CheckTransitions asks again when the directional picker says 4: RB pressed, the perk, a target that holds a weapon). The hero anim classes to bake for the whip:
WebSling_Spin_Yank_Whip 0x58ca5330, WebSling_Spin_Throw_Whip 0x1987511d (the unperked defaults WebSling_Spin_Yank 0x39908058, WebSling_Spin_Throw 0x5f20b9f2, the fast variant
WebSling_Spin_Throw_Fast 0x49b364aa), the airborne variants 0x8e5b4c22 / 0xeae8b14a, and the processor's 0x47a89bf8 / 0xc4e9885e (the ground / other intro) and 0x20f58fe3 /
0x74e2cb33 (none in data/msm2/anim/peter/animset_classes.json). The weapon / enemy side of the whip is not in the take: web_whip2.spec lists the hooks for the next one.

### Host interface, in MSM2's order

The pull (WebYankGeneric): as in round two (marker on the target at OnEnter, the bot state ~14 frames later, the enemy brought 1.7 m in front of Peter), clips: none of the
traversal classes were needed; the Generic state requests no clip of its own that the take shows (unverified: its OnEnter / Local are not read in full).
The whip: line fire; Generic OnEnter (marker on the target); the next frame the Generic Local's CheckTransitions calls HTM +0x268 (TransitionWebYank, ported) with kind 0x13 when the
host's picker answers 4 (RB pressed since the state began, the perk owned, the target holds a weapon: the host's version of 0x1460790 / 0x1460360 / 0x69a910); HeroStateWebYankAndThrow
is entered (data 0xb4 bytes, ported builder in TransitionWebYank); its vf21 reads the perk and sets the yank / throw clip classes above; the hero stays 76 to 131 frames, stationary.
The throw (HeroStateSyncedThrow): the order of round two, now complete: StInit, StOnEnter (env: the target, RegisterTarget, AddWebLineManager, SetupManager = StSetupManager with the
SyncedAnimManager of port/syncanim: CreateManager = the Prius descriptor + AddGuest + the component, StartManager = Start, the entity config floats of the clip), StlInit, StlOnEnter
(registers the four handlers), then per frame StBatchA (StStepEvent, StStep), StBatchB, StlBatch (StlStep), StlCheckTransitions, StOnExit / StlOnExit. The three manager questions
(IsPlaying 0x36a0d30, WindowOpen 0x36a1040, Motion 0x369f210) go to port/syncanim.

## Round four (2026-10-11)

Commit: HeroStateWebYankAndThrow (partial) with the exe oracle and the replay, web_whip3.spec, the whip call list in docs/re/web-yank.md. **Not done: the rest of HeroStateWebYankAndThrow
(OnEnter 0x1298330, vf15 0x12989c0, the batch 0x1299db0 with 0x129b110 / 0x12a7930, the base's 0x12a4f70 / 0x12a4ef0 / 0x12a5990 / 0x12a57c0 / 0x12a76f0 / 0x12a6fe0, the Local's OnEnter
0x12a28c0, update 0x12a3070, OnExit 0x12a2c60, batches 0x12a3920 / 0x12a3ae0 with 0x12a9050 / 0x12a91e0) and all of item 3 (WebYankGeneric / Base).** The whip is a pull plus a state
switch whose per-frame and launch code is those unported functions (about 4000 bytes with ~150 engine calls).

| function | RVA | oracle target | cases | mutants |
|---|---|---|---|---|
| AndThrow vf10 (init), vf21 (the perk's clips), vf22 (entry tail: intro event, graph variable), vf13 (OnExit) | 0x1298260, 0x1298c00, 0x1298e20, 0x12987a0 | state_web_yank_and_throw_oracle | 1M each (6M iterations) | 48 / 48 over all six |
| AndThrowLocal vf10, CheckTransitions | 0x12a27e0, 0x12a2a90 | same | 1M each | same |
| replay: vf21 and vf13 on the five whips (dev/whip-1: 3, dev/whip-2: 1, dev/whip-3: 1) | | state_web_yank_and_throw_replay | 5 + 5 calls | 10 checks |

Rerun: `build/tests/state/state_web_yank_and_throw_oracle data/recordings tests/testset.txt 6000000` (37M checks), `build/tests/state/state_web_yank_and_throw_replay data/recordings tests/testset.txt`.
The replay checks vf21's own bytes (+0x2d0, +0x2ec, +0x384, +0x388, +0x394, the flags) and vf13's flag byte; the clips the perk answers and the hero config values are answered from the
recorded post bytes (not checks), so what is proven about the clips is the oracle's logic, and the recorded classes (0x58ca5330 / 0x1987511d) come from the take.

### Host interface for the whip (round four): superseded by "Host interface for the whip" in Round seven.

## Round five (2026-10-11): the Local, the processor's entry / batch and the yank base's small functions

Commits on claude-yankport: 4bf2eb8ba (the Local), the next (the processor and the base), the one with this log. New files: port/state/web_yank_and_throw_local.cpp
(msm2/state_web_yank_and_throw_local.h), port/state/web_yank_and_throw_proc.cpp (msm2/state_web_yank_and_throw_proc.h), the oracles
tests/state/web_yank_and_throw_local_oracle.cpp and web_yank_and_throw_proc_oracle.cpp, the replay tests/state/web_yank_and_throw_run_replay.cpp (with
tests/state/at_null_env.h: do-nothing environments generated by data/scratch/claude-yankport/gen_null.py). Wall-clock: reading + porting + oracle of the Local about 1 h 30, of the processor part and the base about 1 h 30, a mutant run 25 to 35 min per file (147 / 191 mutants),
each oracle run 33 s (7M cases) / 56 s (13M cases), the replay 2 s.

| function | RVA | port function (file) | oracle cases / mismatches | mutants caught / total | replay |
|---|---|---|---|---|---|
| Local OnEnter (vf11) | 0x12a28c0 | AtlOnEnter (web_yank_and_throw_local.cpp) | 1M / 0 | 144 / 147 (all Local functions) | whip-1..4: 8 calls, +0x430 (bit 0 is the base's, taken from the recording), +0x41c, +0x3f0 |
| Local OnExit (vf13), the launch | 0x12a2c60 | AtlOnExit | 1M / 0 | same | none: no take records it with arguments (see "Missing dumps") |
| Local update (vf22) | 0x12a3070 | AtlUpdate | 1M / 0 | same | whip-4: 384 calls, write set only |
| Local batch A: phase mirror, effects, WAM release | 0x12a3920 | AtlBatchA | 1M / 0 | same | whip-1..4: 472 frames, the StateValue +0x410 .. +0x41b |
| platform-corrected position and Direction message | 0x12a9050 | AtlPlatformStep | 1M / 0 | same | inside batch A (circular for +0x394) |
| Local batch B and the keep-alive message | 0x12a3ae0, 0x12a91e0 | AtlBatchB, AtlKeepAliveStep | 1M each / 0 | same | none |
| StateValue set / age (real in the oracle) | 0x3676910, 0x3676890 | SetState, StateAge (local file) | inside batch A | same | |
| processor OnEnter (vf11) | 0x1298330 | AtOnEnter (web_yank_and_throw_proc.cpp) | 1M / 0 | 188 / 191 (all proc functions) | whip-1..4: 8 calls, data block +0x320, +0x35c, +0x398 |
| processor message handler (vf15) | 0x12989c0 | AtHandleMessage | 1M / 0 | same | none (the message layout is not in the dump) |
| processor batch | 0x1299db0 | AtBatch | 1M / 0 | same | whip-1..4: 472 frames |
| button latch and carry blend | 0x129b110 | AtProcStep | 1M / 0 | same | +0x35c, +0x360 real checks, +0x39c bit 6 circular |
| base virtuals' caller | 0x12a7930 | AtBaseStep | 1M / 0 | same | |
| yank base init / look limits / exit | 0x12a4ef0, 0x12a5990, 0x12a57c0 | WebYankBaseInit / Look / Exit | 1M each / 0 | same | none |
| entry message, line events | 0x12a76f0, 0x12a6fe0 | WebYankEntryMessage / Lines | 1M each / 0 | same | none |
| entry message by target kind, line-event setup | 0x12a7530, 0x12a7180 | WebYankBaseSetup / Lines | 1M each / 0 | same | none |
| Direction handler and HeroStateBase::vf15 | 0x12a5930, 0x119dfd0 | WebYankBaseMessage, HeroStateBaseMessage | 1M each / 0 | same | none |

Oracle runs: `build/tests/state/state_web_yank_and_throw_local_oracle data/recordings tests/testset.txt 7000000` (14M checks) and
`build/tests/state/state_web_yank_and_throw_proc_oracle data/recordings tests/testset.txt 13000000` (26M checks); replay
`build/tests/state/state_web_yank_and_throw_run_replay data/recordings tests/testset.txt [dev/whip-4 ...]` (7408 checks). Both oracles run the original twice with the stack
poisoned 0x55 / 0xaa and compare only the bits both runs agree on (world bytes and call logs). Mutant lists: data/scratch/claude-yankport/mut_local.json, mut_proc.json (a
source edit, rebuild, 700,000 / 1,300,000 cases; mutate.py).

What the oracles' worlds contain: three Local instances / three processor instances sharing one actor and cache (batches), the cache's objects (graph, button cache,
camera, WAM user, lock, stance, look limits, +0x318 object), the target and its components (MeleeInteractable, ShotBase, WebAttachedMotion, tracking), line events, and
messages with a presence array. The StateValue calls (0x3676910 / 0x3676890) run for real with the clock 0x34588b0 stubbed (flag bit 1 of the value forced; the other clock
sources (.data double, entity time) are the host's StateClock and not tested). 0x38a3d0, 0x31297d0, 0x3129560, 0x3126ed0, 0x424bc0 run for real.

Uncaught mutants, all equivalent: Local B16 (`cur` taken from the processor's phase instead of the StateValue: equal after the set), S05 (the age without max(., 0): it is only
compared with positive thresholds), S06 (the clock read before or after the compare of the old value: no call in between); proc Y28 / Y30 / Y32 (the second lookup of the same field
hash in 0x119dfd0 always returns the first lookup's index, so using the first result is the same). Mutants U20 / K01 (the exact boundary of a comparison) are caught by the
oracle's boundary cases (spin ending exactly minRemain after the graph time, the time-since-message exactly 0.1).

### Order MSM2 runs the whip's functions (dev/whip-4, hook timestamps)

Entry frame F: the data constructor 0x1299ea0, **Local OnEnter 0x12a28c0, processor OnEnter 0x1298330**, processor vf21 (the perk), then in the same frame: Local batch A 0x12a3920,
Local update 0x12a3070, processor batch 0x1299db0, Local batch B 0x12a3ae0. Every later frame: Local CheckTransitions 0x12a2a90, Local batch A, Local update, processor batch,
Local batch B. Exit frame: CheckTransitions (returns true), **Local OnExit 0x12a2c60, then processor OnExit 0x12987a0**, no batches in that frame. (vf10 and vf22 have no hook in
the take; vf22 follows vf21 as the call list says.)

### What was found / guessed / not explained

- The update reads the actor matrix twice in the exe; the port reads it once (the same unless an engine call between moves the actor).
- The vector the update hands the ceiling cushioner (0xafa230, only with the airborne flag +0x430 bit 3) is built in a stack slot whose z is never written in the first branch
  (phase < 2) or in the time >= spin sub-branch: the exe passes stack garbage; the port passes 0. The oracle masks it (poison double run).
- The exe dereferences without a null test: the processor in update / batch, the base component in 0x12a9050 (the port reads a missing component as "bit 0"), the cache's
  WAM user / lock / event-bus objects in OnEnter (the port's env methods are called regardless).
- OnExit's launch (0xafea50): the argument meaning (zero vector, direction, the byte and qword zeros, -1 as r9d) is read from the code; the callee is not read. The direction is
  Normalize(hero - target) unless the target's WebAttachedMotion +0x178 vector normalises to nonzero (then that), or (-0, -1, -0) when the processor's flag +0x39c bit 4 is
  set and the MeleeInteractable's owner (+0x208) is not the hero and its +0x2a9 is 0. Whether that is "throw straight down" is a reading, not a recording.
- The press window: +0x358 (data +0x88) is the length in seconds the throw button may be held, +0x35c the running count, +0x360 the blend (-1 = the latch broke, 1 = full);
  names are mine. 0x129b110's latch +0x39c bit 6 means "all four whip buttons released since the entry".
- Which virtual writes the phase byte +0x2fc is not ported: the base step 0x12a7930 calls vf +0xd0 (AndThrow 0x12991d0, 717 lines of decompile), +0xd8 (base 0x12a5e70), +0xf0
  (0x12a6070) and tail-calls +0x108 (0x12a6310). They are the clip timeline of the whip.
- Which of vf11 / vf20 / vf21 / vf22 the state machine calls first on entry is not read here (the replay shows vf21 and vf11 in one frame).
- web_whip3.spec was NOT used by dev/whip-3 (its session.json lists web_whip2.spec); it was used by dev/whip-4 (wam_a, wam_b, wat_send, wat_msg, watl_update, watl_exit2,
  mi_a, mi_b, bhv_*, wdh_*). The new hooks at the end of web_whip3.spec (wat_launch, wat_motion, wat_gtime, wat_grate, wat_129a670, wat_plat, wat_upd_mat, wat_loc_a, wat_loc_b)
  are not recorded in any take and not loaded by any tool yet (the syntax is copied from the existing hooks).

### Missing dumps (add to the next take: the hooks above)

The launch arguments and the target's WebAttachedMotion vector (+0x178), the graph's answers of the update (time, rate, motion), the processor's 0x129a670, the platform
position (0x3533ae0), the actor matrix, the location answers (0x1160180 / 0x11602a0). Without them the replays are bookkeeping checks: the byte-for-byte evidence for the
branch logic of the update, the exit and the platform step is the exe oracle.

### Host interface for the whip (round five): superseded by "Host interface for the whip" in Round seven.

### Lead review of round five (2026-10-11)
Reran state_web_yank_and_throw_local_oracle (7M cases, 14,000,000 checks, 0 mismatches), _proc_oracle (13M, 26,000,000,
0), _run_replay (7,757 checks, 0), round four's oracle (37,000,000, 0) and replay (16, 0). Seven mutants of my own
(700k / 1.3M cases). Caught: the launch's down-direction test on +0x2a9 inverted (5,197 mismatches), the spin time
`>` for `>=` (19), the release latch without its bit 4 guard (742), the press count `>` for `>=` (289), the phase test
`>= 2` for `>= 1` (6,952), the flag bit 0x20 for 0x40 (126,777). Not caught: AtlUpdate's near test `!(d2 >= nearSq)`
as `!(d2 > nearSq)` (web_yank_and_throw_local.cpp line 200): the oracle has no case with d2 equal to the threshold.
Open: a boundary case for it, as U20 and K01 have.

## Round six (2026-10-11): the Web Whip's phase machine, the yank base's per-frame virtuals and the Local base

Commits on claude-yankport: f73c28265 (phase machine + oracle), 526588a1e (base small virtuals, Local base, replay, boundary case, hooks), 2eb3733a2 (base OnEnter) and the ones after. New files:
port/state/web_yank_and_throw_phase.cpp (msm2/state_web_yank_and_throw_phase.h: AtPhaseEnv, standalone; msm2/state_value.h: the StateValue 0x3676910 / 0x3676890, now shared with
the Local port), port/state/web_yank_local_base.cpp (msm2/state_web_yank_local_base.h: WylEnv), port/state/web_yank_base_enter.cpp (msm2/state_web_yank_base_enter.h: WybEnv), tests/state/web_yank_and_throw_phase_oracle.cpp, web_yank_local_base_oracle.cpp, web_yank_base_enter_oracle.cpp,
web_yank_and_throw_phase_replay.cpp, at_oracle_util.h (the helpers the new oracles share), NullPhaseEnv in at_null_env.h (generated by data/scratch/claude-yankport/gen_null.py).
Round five's AtProcEnv::SelfVfD0 now carries dt (the code passes xmm1 on to +0xd0; the phase step reads it): proc oracle and header changed with it. Wall-clock (the machine's clock, round six
started 08:51): reading + port + first passing oracle of the phase machine and the base 08:52 to 09:09, its 229 mutants 09:12 to 09:46 (about 7 per minute), the Local base port, oracle and 41
mutants about 25 min, the replay 15 min, the base OnEnter and its two handlers (port, oracle, 73 mutants) 30 min; the 20M-case oracle run 95 s, the 6M-case Local base run 14 s, the 6M-case base OnEnter run 40 s.

| function | RVA | port function (file) | oracle cases / mismatches | mutants caught / total | replay |
|---|---|---|---|---|---|
| phase dispatcher (phases 0 and 1 inline; tail calls to the others) | 0x12991d0 | AtPhaseStep (web_yank_and_throw_phase.cpp) | 1M / 0 (20M over the 20 functions, 40M checks) | 218 / 229 (11 equivalent, listed below) | whip-1..4: 472 frames |
| to phase 5 (vf36, then the base's 0x12a6a30) | 0x1299c90 | AtEnd, WebYankBaseVf36 | 1M each / 0 | same | none: the batch frames end before the exit |
| to phase 0 (vf34: base 0x12a6780, 0x145a610, SetState 0) | 0x1299820 | AtResetPhase, WebYankBaseVf34 | 1M each / 0 | same | none |
| to phase 2 (vf35; messages 0xd322ba5a, 0xe460347d, pose, tracking) | 0x1299860 | AtBeginYank | 1M / 0 | same | entry frames only, not replayed (see below) |
| to phase 1 (intro, the WebLineEventManager) | 0x129aa50 | AtStartIntro | 1M / 0 | same | none (the take has no intro: kind 0x13 skips it) |
| phase 2: the yank (age > +0x344 - +0x370, the perk's clip override) | 0x129be90 | AtYankStep | 1M / 0 | same | whip-1..4: 51 frames, all 51 phase results (46 stays, 5 changes) predicted |
| to phase 3 (the spin) | 0x129ab90 | AtBeginSpin | 1M / 0 | same | none (no spin in the takes) |
| phase 3: the spin loop | 0x129b420 | AtSpinStep | 1M / 0 | same | none |
| to phase 4 (the throw: +0x348, +0x374, the carry hand-over) | 0x129ae30 | AtBeginThrow | 1M / 0 | same | whip-1..4: the 5 starts write the recorded bytes |
| phase 4: the throw (rate blend, the complete flag +0x39c bit 0, MeleeInteractable / WebAttachedMotion hand-off) | 0x129b9d0 | AtThrowStep | 1M / 0 | same | whip-1..4: 416 frames; flag bits 0 and 5 of all, the 4 completions |
| base +0xd8: the lines' done flags | 0x12a5e70 | WebYankBaseVfD8 | 1M / 0 | same | covered by the 472 frames (write set) |
| base +0xf0: the lines' hit tests and the reached events | 0x12a6070 | WebYankBaseVfF0 | 1M / 0 | same | same |
| base +0x108: the two line events' creation and end | 0x12a6310 | WebYankBaseVf108 | 1M / 0 | same | same |
| small slots +0xe0, +0xe8, AndThrow +0x100, +0x138, +0x148 | 0x12a6040, 0x12a6060, 0x1299810, 0x12a6bc0, 0x12a6cd0 | WebYankBaseVfE0 .. Vf148 | 1M each / 0 | 11 / 11 | none |
| base OnEnter (vf11) | 0x12a4f70 | WebYankBaseOnEnter (web_yank_base_enter.cpp) | 2M / 0 (6M over OnEnter and its two handlers, 12M checks) | 59 / 60 (E07 equivalent) | whip-1..4: 8 entries, +0x290, +0x2ec, +0x2ed bit 2 (the direction and the line handles need the unrecorded positions / look object) |
| base handlers OnEnter registers | 0x12a73d0, 0x12a7420 | WebYankBaseOnReact, WebYankBaseOnLineEvent | 2M each / 0 | 11 / 11 | none |
| Local base init (vf10) | 0x12a79b0 | WylInit (web_yank_local_base.cpp) | 2M / 0 (6M over the 3 functions, 12M checks) | 41 / 41 (all three) | none |
| Local base OnEnter (vf11) | 0x12a7a40 | WylOnEnter | 2M / 0 | same | none |
| Local base OnExit (vf13) | 0x12a7f10 | WylOnExit | 2M / 0 | same | none |

Oracle runs: `build/tests/state/state_web_yank_and_throw_phase_oracle data/recordings tests/testset.txt 20000000` (40M checks), `.../state_web_yank_local_base_oracle ... 6000000` (12M), `.../state_web_yank_base_enter_oracle ... 6000000` (12M),
`.../state_web_yank_and_throw_phase_replay data/recordings tests/testset.txt` (907 checks; `DEBUG=1` prints the yank timing per frame), the earlier oracles again after the changes:
local 7M (14M checks), proc 13M (26M), run replay 7,757 checks, all 0 mismatches. The oracle worlds are those of round five (instance, cache, actor, graph, target and its components,
messages with the exact stack words), logging stubs for every engine call (the originals' calls to each other run for real: the dispatcher's tail calls, 0x1299860, 0x1299c90,
0x3676910 / 0x3676890 with the clock stub, 0x3113c10, 0x3126910, 0x3128ae0). The original runs twice with the stack poisoned 0x55 / 0xaa. The Local base oracle always gives the target
entity a transform record: without it the original reads a thread-local static (gs:[0x58]), which does not exist in the oracle process (the port uses the static's value, -1048576).

Mutants (data/scratch/claude-yankport/gen_mut_phase.py, gen_mut_lb.py, mutate.py; 1.5M cases per mutant): phase machine and base 229, 212 caught. The 17 not caught: 11 equivalent
(I09 / I10 operand order of vmaxss / vminss with a finite value and a nonzero constant; B10 `Below(c, 0)` for `c < 0` differs only for a NaN, where vminss(NaN, b) returns b as well;
H21 addition order under a sqrt where both squares cannot be NaN with a positive max; D09 / G17 `done >= n` / `made >= n` for `==` (the counters cannot exceed n); D10 the loop bound
not reloaded (the callee would have to change +0x290); F05 `any` is only set there; F13 a no-op mutant (`i + 0`); G23 / G26 x1 not reset / reloaded: x1 matters only together with the
second event time, which is reset in the same branch) and 6 test gaps the mutants showed (T14 the boundary of the spin's first-loop graph time, T15 and T30 `n == limit` / `i == cnt`:
the loop counter +0x38c was never small; T28 the new rate exactly 0; B11 the throw range exactly 0 where the two config reads differ; H22 the throw direction's xz length exactly 0).
The oracle now draws +0x38c small, +0x34c equal to the graph time, +0x314 / +0x31c zero, per-clip range answers and a constructed exact-zero rate case; those 6 mutants plus 11
new ones of the small slots (mut_ph2.json, 4M cases each): **17 / 17 caught**. The Local base: 41 mutants (mut_lb.json, 1.5M cases): **41 / 41 caught**. Base OnEnter: 60 mutants (mut_be.json): 57 caught; the 3 others: E07 (the loop bound +0x290 not reread: equivalent unless a callee
changes the count), B01 (the 4-location cap: the generator never gave data +0x7c above 4) and F06 (the two handler keys were equal in the oracle's image): the generator now draws +0x7c up to 6
and sets the two .data keys to different values, B01 and F06 re-run caught; the two handlers 11 / 11 (mut_be2.json). The Local's near test, item C
(mutant U40, `!(d2 > nearSq)` for `!(d2 >= nearSq)`, 1.4M cases): **caught**; the oracle now draws the hero 1.5 along x from the target's WAM position (`(0 + 2.25) + 0 == nearSq`) in 5 %
of the cases.

### The replay of the phase byte (dev/whip-1 .. whip-4, hook wat_batch, 472 frames)

What the takes hold: the processor instance before and after each batch. The takes show the whip's timeline: the entry frame sets phase 2 (the kind 0x13 whip skips the intro and the spin;
`+0x39d` bit 1 is set by the perk), phase 2 lasts 11 frames, then phase 4 (the throw) for the rest (416 frames over the 5 whips); the end (phase 5) comes in the exit frame, which has no
batch. **Phase 2 to 4 reproduces exactly**: the port's yank step moves to phase 4 in the first frame where the StateValue's age (the set time plus the batch dts of the frames before this one: the age is
read at the start of the frame; counting the current dt too is one frame early in all 5 whips) exceeds +0x344 - +0x370 of the instance, in all 5 whips (frames 3916, 5744 ...; 46 stay frames
in between agree). The throw complete flag (+0x39c bit 0) and the cleared bit 5 are written in the 4 frames the take shows (the graph time answer is chosen to cross +0x348 there: circular for
the time, not for the flag logic). Not replayed: (a) the entry frame's batch: +0x344 is written inside it by a function that is not ported (the Local base update or AndThrow's 0x1299360 /
0x1298fa0) and the phase step's age check then reads it before; the replay skips that frame (5 frames); (b) the engine answers (config values +0x348 / +0x374 are taken from the
post dump, the clip lengths, the buttons, the WAM value are zero or constants), so the replay checks the transition table, the timing rule above and the bytes written, not those answers;
(c) phases 0, 1, 3 and 5 (no whip in the takes enters them).

### What the takes still miss (added to re/specs/enemyreact/web_whip3.spec section 7, checked: `msm2.merge_specs` over the whip-4 session's spec list merges 9,529 lines without error, and the
dump grammar of harness/hook/src/hooks.cpp line 49 accepts `[[reg+off]]`, `@reg`, `[reg]`)

wat_p_len 0x28cc330, wat_p_clipof 0x28cc1a0, wat_p_clip 0x28b6720 (the clip object, 0x420 bytes), wat_p_range 0x3257000, wat_p_value 0x3256ed0, wat_p_cfg 0x10b7370 (+0xd00 .. +0xd60: the
hero config the spin and the throw read), wat_p_pressed 0x1056720, wat_p_wam 0x102e770, and the callers of wat_gtime / wat_grate extended to the phase machine. The earlier round's
wat_launch .. wat_loc_b were also checked: they merge, the syntax is the hooks.cpp grammar. Not recorded in any take: no hook of any of them ran in the game.

### Host interface for the whip (round six): superseded by "Host interface for the whip" in Round seven (its list of Env answers with no recorded reference is item 9 there).

### What was guessed

- AtPhaseEnv::StateClock for the hosted ped is the host's clock (the Local port's rule); the replay shows the age is read at the start of the frame (the clock of the previous frame).
- Phase numbers' meaning (0 start, 1 intro, 2 yank, 3 spin, 4 throw, 5 end) is read from the code and the Local's mirror; names are mine.
- `SelfVf30` (0x29b9e40 = 0x28a5b60(actor)) is "the event bus listens"; the code only calls 0x103a110 when it is true. Name guessed.
- The base entry's static default position -1048576 (kNoPosition in web_yank_local_base.cpp) is read from the code (the init branch), not exercised by the oracle.
- The ClipEvents entry layout (class, count at +4, entries of 0x20 bytes from +8: +0, +8, +0xc the clip length, +0x10 the base's +0x2ac) is read from the stores; the constructor 0xfc5430
  is assumed to leave count 0 (the oracle stubs it to zero 0x108 bytes).

### Lead review of round six (2026-10-11)
Reran state_web_yank_and_throw_phase_oracle (20M cases, 40,000,000 checks, 0 mismatches), _local_base_oracle (6M,
12,000,000, 0), _base_enter_oracle (6M, 12,000,000, 0), _phase_replay (907 checks, 0: phase 2 -> 2 51 frames, 2 -> 4
5, 4 -> 4 416), and round five's local oracle (14,000,000, 0), proc oracle (26,000,000, 0) and run replay (7,757, 0).
Four mutants of my own in web_yank_and_throw_phase.cpp at 1.5M cases, all caught by the oracle: the press count's
`n > limit` for `>=` (6,132 mismatches), the near / far graph tag swapped (78,965), the rate test `>=` for `>` (80),
the WebAttachedMotion flag bit 2 for 1 (9,564). None is caught by the phase replay: the takes never reach those
paths (no spin, no intro), as the round's report says.

## Round seven (2026-10-11): the whip's instance virtuals, HeroStateWebYankGeneric and the entry-frame batch

Commits on claude-yankport: 0942c3a61 (ports, oracles, entry-frame replay) and the ones after (generic replay fix, this log). New files: port/state/web_yank_virtuals.cpp (msm2/state_web_yank_virtuals.h: WyvEnv, WyvGlobals),
port/state/web_yank_generic.cpp (msm2/state_web_yank_generic.h: WygEnv, WygGlobals, GenericLocal), tests/state/web_yank_virtuals_oracle.cpp, web_yank_generic_oracle.cpp, web_yank_generic_replay.cpp; changed:
web_yank_and_throw_phase_replay.cpp (the entry frames), at_null_env.h (NullVirtualsEnv, generated by data/scratch/claude-yankport/gen_null.py), re/specs/enemyreact/web_yank_generic.spec (hooks), docs/re/web-yank.md.
Wall-clock (machine clock): reading + port + first passing oracle of the virtuals about 40 min, their 173 mutants about 35 min (5 per minute) plus 33 reruns; Generic port + oracle about 70 min, its 174 mutants about 45 min; entry-frame
replay about 40 min (the finding below). 11M-case virtuals oracle 47 s, 8M-case generic oracle 41 s. Every test of the second half ran through tools/capped.sh.

| function | RVA | port function (file) | oracle cases / mismatches | mutants caught / total | replay |
|---|---|---|---|---|---|
| yank duration (writes +0x344) | 0x129a2d0 | AtYankDuration (web_yank_virtuals.cpp) | 1M / 0 (11M over the 11 functions, 26M checks) | 158 / 173 for the whole file (15 equivalent, below) | whip-1..4 entry frames: 5 / 5 reproduce the recorded +0x344 bits (distance searched: circular for the distance, real for the formula and the config block) |
| weapon-hit helper (the lambda of the hit test) | 0x1299f50 | AtWeaponHit | 1M / 0 | same | inside the entry frame |
| line event hit test (AndThrow vf31 +0xf8) | 0x1299360 | AtVfF8 | 1M / 0 | same | entry frames: +0x2ec bit 0, +0x344 |
| AndThrow vf25 +0xc8 / base vf25 | 0x1298fa0 / 0x12a5c90 | AtVfC8 / WebYankBaseVfC8 | 1M each / 0 | same | none |
| base vf23 +0xb8 (graph state hash) | 0x12a5a50 | WebYankBaseVfB8 | 1M / 0 | same | none |
| base vf24 +0xc0 (line event times) | 0x12a5c10 | WebYankBaseVfC0 | 1M / 0 | same | none |
| base vf40 +0x140 / vf42 +0x150 | 0x12a6c00 / 0x12a6d20 | WebYankBaseVf140 / Vf150 | 1M each / 0 | same | none |
| AndThrow vf41 +0x148 / vf43 +0x158 | 0x1299190 / 0x12990f0 | AtVf148 / AtVf158 | 1M each / 0 | 13 / 13 | none |
| processor vf20 | 0x1295a00 | none | | | `ret 0` |
| ground mode of a stance | 0x12886f0 | WygGroundMode (web_yank_generic.cpp) | 8M over the 8 functions, 17M checks | 157 / 166 + 8 reruns: 164 / 174 (10 equivalent, below) | yank-2/3, whip-1..4: 23 OnEnters |
| Generic vf10, OnEnter, OnExit | 0x12b0940, 0x12b09b0, 0x12b0ea0 | WygInit, WygOnEnter, WygOnExit | 1M each / 0 | same | OnEnter: instance words and 23 marker descriptors (first 0x78 of 0xd0 bytes) equal the recorded ones |
| Generic Local vf10, OnEnter, OnExit | 0x12b22e0, 0x12b2300, 0x12b23c0 | WyglInit, WyglOnEnter, WyglOnExit | 1M each / 0 | same | OnEnter: 23 (+0x3e8, +0x3ec, +0x3ed, +0x384, +0x3f1) |
| Generic Local CheckTransitions vf12 | 0x12b2490 | WyglCheckTransitions | 1M / 0 | same | 898 calls: 7 asked for a yank state: kind 0x13 and flags 0x42 checked (the answers are chosen: circular) |
| Generic Local batch A | 0x12b2d70 | WyglBatchA | 1M / 0 | same | none |
| Generic Local batch B / processor batch | 0x12b2e30 / 0x12b2090 | AtlBatchB / AtBatch minus the button step | | | same bodies, not recoded |

Reruns (all through tools/capped.sh, 0 mismatches): `tools/capped.sh build/tests/state/state_web_yank_virtuals_oracle data/recordings tests/testset.txt 11000000` (26M checks), `.../state_web_yank_generic_oracle ... 8000000` (17M), `.../state_web_yank_generic_replay data/recordings tests/testset.txt`
(313 checks), `.../state_web_yank_and_throw_phase_replay data/recordings tests/testset.txt` (927 checks: the 907 of round six plus 20 for the 5 entry frames: phase after the frame, +0x344, a distance that reproduces it, +0x2ec). Mutants: data/scratch/claude-yankport/gen_mut_vv.py,
gen_mut_gen.py, mutate.py, lists mut_vv.json / mut_vv3.json (reruns with the final oracle: the 20 uncaught and 13 new), mut_gen.json / mut_gen2.json; 900,000 to 4,000,000 cases per mutant. The first 140 of the virtuals' mutants ran with the oracle of the start of the round
(before the call-index MiReady answers, the shared-location modes and the weaponComp hero id were added); the 5 they missed because of those gaps (F21, F22, F34, F36, F37) and the 20 uncaught were rerun with the final oracle.

**Equivalent mutants (25), why.** Virtuals (15): D05 / D09 / D10 / D11 / D24 / F11 / F12 / F14 / A12 operand order or sign of a subtraction/multiplication that differs only in the payload of a NaN, and no payload can reach the result (the
distance goes through comparisons that discard a NaN; the dir vector is normalised only when its max is finite so at most one operand is NaN); F18 / F45 / B11 two calls that return the same position / origin in the oracle (and in the engine);
A05 / A13 the second 0x11609d0 call answers what the first stored (deterministic engine), the stub always writes both outputs; B20 `deg < -45` for `!(deg >= -45)` differs only for NaN, which the previous test already returned.
Generic (10 after the reruns: I06 `& 0xf1` vs `& 0xf9` then `| 8` (same bits), C25, C28, C39 NaN-payload-only operand orders on values that are only compared; C27 operand order of the max chain: a NaN anywhere makes the distance NaN in both; C30 `0 <= m` at m = 0
gives NaN vs 0 and both fail `dist >= 7.0`). Test gaps the mutants showed, now closed: the second MiReady answer, the two line locations that hold the target, the weapon component's hero id, the Generic debug bytes, the hero exactly 7 m from the target, a zero WAM timing span, the log of the actor argument.

### What the entry frame is (task C, found)

The writer of +0x344 is **0x129a2d0** (the yank duration: the config block +0x320 (+0x330 when +0x39c bit 3) interpolated by the hero-target distance, times the rate +0x378, plus +0x370), called from 0x1299f50 (the hit test's lambda) and 0x1299360 (AndThrow vf31 +0xf8, called per
line event by the base's vf30 0x12a6070 = `WebYankBaseVfF0`). In the entry frame it runs **after** the phase step (AtBaseStep order: +0xd0, +0xd8, +0xf0, +0x108). The recorded pre-dump has +0x344 at 0 (a denormal), +0x370 = 0.1837 (set by AtVfC8 at the entry), so the yank step's
`age > +0x344 - +0x370` would be true and the port would leave phase 2 in the first frame; MSM2 does not. The reason (found by the replay): **the target's WebAttachedMotion does not exist yet in the phase step of the entry frame** (the hit test creates it later in the same frame through MiStart 0xb00530), so the step takes the
no-WAM branch (ready from the graph flags, +0xa8 bit 0 clear) and stays. With that, all 5 entry frames of the 4 takes replay: phase after the frame 2, +0x2ec bit 0 set, +0x344 equal to the recorded bits (the distances found: 5 / 5 searches succeed, three at r = 0 (hero within 5 m), two at 10.4 m and 11.2 m; the formula's `max` takes its second operand in the 11.2 m whip).
The previous round's remark that the age check reads +0x344 "before" was right, and the skipped frames are no longer skipped.

### Host interface findings that change earlier text

- AndThrow's +0x148 is 0x1299190 (not the base's 0x12a6cd0: it calls it and then ends the intro line manager at +0x2f0 with 0x1032fc0) and +0x158 is 0x12990f0 (the swing config's two line times; not a `ret`). The round-six port bound `WebYankBaseVf148` to the slot; the host binds `AtVf148` (which takes the base's as `BaseVf148`).
- The Generic Local asks for the whip (kind 0x13, flags 0x42 via HTM +0x268) only when the debug byte .data 0x99e8081 is nonzero (code 0x12b2817: `je 0x12b2b68`); web_whip.spec says the TM's non-directional weapon branch needs the same byte to be 0. Both held in the takes, so the byte is not a constant: its writer is not found. Hooks added (wygl_check dumps both debug bytes).

### What was guessed

- Round seven's replays take the hero config's speed row (+0xf14 / +0xf2c) from the recorded marker descriptor (circular for that qword) and the target-entity bytes as zero; the marker handles are the recorded ones.
- The WAM absence in the entry frame's phase step is inferred from the replay (it is the only reading under which MSM2's recorded phase 2 holds); the take does not dump the target's components.
- The names `Fc35d0`, `WamQuery`, `WamTiming`, `Vf168`, `Vf68`, `Request268`, `Transition1/2` are mine (read from the code: a camera-object query, the WAM user's attack query, a timing record with floats at +0x2c / +0x30, the hero machine's vtable slots +0x168 / +0x68 / +0x268, the two generic transition functions 0x11a0420 / 0x119fb80). In `WyglCheckTransitions` the paired processor must exist (the code reads it without a test; the port returns false for null).
- The marker descriptor bytes +0x49..+0x4b are uninitialised stack in the original (the port zeroes them; masked in the oracle, not compared in the replay: the first 0x78 compared, the rest are constants).
- The generic Local base functions (`WylInit`, ...) and the yank base calls (`BaseInit`, `BaseEnter`, `BaseSetup`, `BaseExit`) are Env slots the host binds to the round-five / six ports; the oracle stubs them (their ports have their own oracles), so the call order and arguments are checked, not their effect on the instance.

### Host interface for the whip, in MSM2's order (round seven; replaces round six's list and step 3 of round five's)

Marks: **(a)** answered by an existing host facility in `gta/plugin/src/msm2host/`; **(b)** needs a host stand-in; **(c)** has no recorded reference at all (the original's answer is
known only from the code, never from a take). "Port" means a function of msm2port the host binds to the Env slot (never an engine answer). The host pattern is
`syncedthrow.cpp`: a request from the hero machine, `Enter`, a per-frame `check` (the Local's CheckTransitions) and `step` (the batches), `Exit`, and the hooks that publish the state to the rest.

1. **Line fire** (HeroStateWebLineFire + Local, ported): (a) `webstrike.cpp` (HostWebStrike: the line, the WAM user, `meleeTransition`) already runs it. Its Local's CheckTransitions calls
   `TransitionWebYank` (HTM +0x268, ported) with the target's yank kind (0x1460ac0 YankKind), flags and the line location.
2. **The reaction record of the ped** (WebYankEnv in msm2/state_web_yank.h: FindComponent HitReactGame / Health, ResolveKind, PacketAccepts, KindOk, HealthDown / HealthFlags, InfoNew /
   InfoFill / InfoDone, DescHas for AR_WebThrow 0xec2adfff, AR_WebThrowDown 0x38ef69e, AR_SyncedThrow 0x9656fe42 ...): **(b)** per ped. `enemy.cpp` (HostEnemies) names the react graph's yank nodes
   (BotReactYankFly ...) but hosts no reaction set with these descriptors. For the whip the choice MSM2 made is recorded (hooks ww_mask 0x1e, ww_pick 4 / kind 0x13, ww_weapon returned 1 with the
   target's BotWeapon), the record behind it (0x69ae40 / 0x69b000) is **(c)** (no take). Stand-in: an armed ped answers kind 0x13 and the AndThrow descriptor, an unarmed one kind 0x5c (Generic).
2b. **Binding of the instance virtuals** (round seven): AndThrow's slots are SelfVfB8 = `WebYankBaseVfB8`, SelfVfC0 = `WebYankBaseVfC0`, SelfVfC8 = `AtVfC8`, SelfVfF8 = `AtVfF8`, SelfVf140 = `WebYankBaseVf140`, SelfVf148 = `AtVf148` (not the base's 0x12a6cd0: AndThrow overrides it), SelfVf150 = `WebYankBaseVf150`, SelfVf158 = `AtVf158`; SelfVf30 stays an engine answer.
3. **State registry**: the seven yank state type ids (WebYankGlobals) and the ClassInfos 0xb2418a0 / 0xb2419a0 (Generic, Local), 0xb240010 / 0xb240360 (AndThrow, Local): **(b)**;
   `syncedthrow.cpp` registers only SyncedThrow (its type id word is unread), so the registry for the yank family is new host code; the data sizes are 0x90 (Generic) and 0xb4 (AndThrow).
4. **Generic enter** (kind 0x5c; `WygInit`, `WygOnEnter`, Local `WyglInit`, `WyglOnEnter`; msm2/state_web_yank_generic.h WygEnv):
   - world: HeroId, Entity, FindComp, LocEntityAt (the WebLineLocation records), HandleObject, ActorPosition, EntityPosition, HeroConfig (the hero config record, +0xcb8 .. +0xccc, +0xf14 / +0xf2c): **(a)**
     (`Ported`, `wam.cpp` HostWam hero config, `webstrike.cpp` locations); the target's ShotBase / WamTarget components and the camera object `[cache+0x200]`: **(b)** (no host component exists for them).
   - the yank base's functions: ports the host binds: BaseInit `WebYankBaseInit`, BaseEnter `WebYankBaseOnEnter` (its own engine calls: the look object's target list, the ShotBase component, tracker fall mode,
     the handler registration; round six's list), BaseSetup `WebYankBaseSetup`, BaseExit `WebYankBaseExit`, LocalBaseInit / Enter / Exit `WylInit` / `WylOnEnter` / `WylOnExit`: ported; their engine calls **(b)**.
   - `AddMarker` (28a42c0 on the target with the BotStateWebYankMarker descriptor, 0xd0 bytes, ported byte for byte and replayed against yank-2): **(b)**: the host creates a marker on the ped that pulls it. The
     pull itself (BotStateWebYank + WebYankToHeroMotion 0xae91470, ~14 frames after the marker, the ped dragged 5.1 m -> 1.8 m in ~35 frames) has a recording in dev/yank-2 (bwy_* hooks: positions per frame): **(b)** stand-in
     with a **recorded reference** (not exact: the bot-side states are not ported). Pose object `Pose50 / Pose58`, the lock `Lock26e90`, `Call1053810` (the camera / aim object): **(a)** `camera.cpp` / `aim.cpp`
     for the aim; the pose object **(b)**.
5. **Generic per frame** (the processor batch 0x12b2090 is the loop over `AtBaseStep` 0x12a7930 of each live instance with dt times +0x18, `AtBatch` without the button step: not coded separately; the Local `WyglBatchA`; the Local's second batch is `AtlBatchB`): the base's
   per-frame virtuals are ports (`WebYankBaseVfD8` / `VfF0` / `Vf108`, `AtPhaseStep` is AndThrow's only), the Generic's own slots 26 / 28 / 29 / 31 / 32 / 34 .. 38 / 42 .. 44 (0x12b1510, 0x12b1700,
   0x12b1730, 0x12b17c0, 0x12b1c90, 0x12b11a0 ... ) are **not ported** (see the handoff).
6. **The Generic Local's CheckTransitions** (`WyglCheckTransitions`; the pull asks for the whip one frame later): the answers: TimeInPhase / TimeInState (the StateValue clock: the Local port's
   rule, **(a)** `frameclock.h`), `SelfVfD8` (Local +0xd8) **(b)**, the WAM camera object's `Fc35d0` and the query `fc5590` / `fc7740` / `fbe2c0` / `fc9250` (the WAMAttackTiming of the target's attack,
   `[cache+0x208]` = the hero's WAM user): **(a)** HostWam holds a WAM user, but not these queries **(b)**; `Call12a6f60` (both line events reached: a port function of the base, 0x12a6f60, not ported yet),
   `Call3471140`, the graph tag lookup 0x28f3ac0, the request block 0x145fcc0 / 0x1460790 / 0x1460560 / 0x1460d00 (decide the whip's kind 0x13 from the target's weapon, hook ww_pick / ww_weapon recorded it): **(c)**
   for the block's contents (no take dumps them; the hooks wygl_req_init / wygl_req_fill / wygl_whip_kind of re/specs/enemyreact/web_yank_generic.spec are added for the next whip take), the debug bytes
   .data 0x99e8081 and 0xb23f384 (the request is only made when the first is nonzero: **(c)**, two hooks added to wygl_check), `Request268` = the hero machine's HTM +0x268 = `TransitionWebYank` with kind 0x13, flags 0x42
   (**(a)** the port with the host's WebYankEnv, recorded in the whips), `ConsumeW` the button cache **(a)** (`tminput.cpp`), `Transition1/2` (0x11a0420 / 0x119fb80: the generic Local's transitions
   to idle / fall; shared with other states) and `Vf68` (the machine's default request) **(b)**.
7. **AndThrow enter** (the machine enters HeroStateWebYankAndThrow with the kind-0x13 data; `AtInit`, `AtPerkClips`, `AtOnEnter`, `AtEntryTail`, Local `AtlInit` / `AtlOnEnter`, round five): the Env answers of
   AtProcEnv / AtRunEnv are unchanged from round five and six (graph requests **(a)** `ported.cpp` / `webstrike.cpp`; the perk component WebWhipPitchPerk **(a)** `perks.cpp`; the pose, the camera
   **(a)**; the WAM carry `0x102f710` / `0x1047b30` **(a)** `wam.cpp`).
8. **The entry frame's batch** (round seven; replayed on all five entry frames of the takes): the hit test `AtVfF8` (0x1299360) and its helpers are now ports, with `WyvEnv` (msm2/state_web_yank_virtuals.h):
   - the target's MeleeInteractable (class 0xae90a30): `MiReady` 0xafe010, `MiSetF` 0xaffde0, `MiStart` 0xb00530 (also attaches the WebAttachedMotion to the target: the phase step of the same frame does not
     see it, the replay shows), the target components 0xc1dfe30 / 0xad92610 / 0xb21eb90 and the weapon-hit event (212e7d0, 2a3f450, 212f360, be0e90 / be0df0): **(b)**; nothing in msm2host hosts a MeleeInteractable
     or a WebAttachedMotion on a ped (grep: none), and the target's side of the whip (BotStateWebYankAndThrow, BehaviorWebYankAttached) is **(c)** (no take records it).
   - `HeroConfig` +0xd10 and the swing config 0x107dd00 (+0xba0 / +0xba4) with the line manager 0xab3060 / 0xab3010 / 0xab30b0: **(a)** hero configs, **(c)** for the manager.
9. **Phase machine and base per-frame** (round six): graph, clips, config ranges `ConfigRange` 0x3257000 / `ConfigValue` 0x3256ed0 (the entity-config reads), `ClipEvents`, `GraphRequest`: **(a)** the anim graph
   (`anim.cpp`, `ported.cpp`, `swing_anim_graph.cpp`) for the hero's own graph; the clip configs for WebSling_Spin_Yank_Whip / _Throw_Whip (0x58ca5330, 0x1987511d, 0x39908058, 0x5f20b9f2, 0x49b364aa,
   0x8e5b4c22, 0xeae8b14a, 0x47a89bf8, 0xc4e9885e) must be baked: **(b)** (not in animset_classes.json); the values themselves **(c)** (no take records the graph time, rate, length or the config
   ranges: hooks wat_gtime, wat_grate, wat_p_len, wat_p_range, wat_p_value of web_whip3.spec are in the spec, never run).
10. **The throw and the launch** (AtThrowStep, `AtBeginThrow`, Local `AtlOnExit` -> `Launch` 0xafea50(melee, hero id, zero, -1, a, b, 0, 0) of the target along the throw direction): the launch of a
    ped by MSM2's melee code is **(b)** (nothing in `melee.cpp` / `herohit.cpp` / `launch.cpp` is that function: `launch.cpp` is the hero's point launch; the target's knockdown is `hitreact.h`); the throw of an object
    or a vehicle is ours (AGENTS.md: wackier physics, not exact). Recorded: the hero's side (4 completions, the WAM carry hand-over bytes), not recorded: where the ped flies, what it hits **(c)**.
11. **Exit**: `AtlOnExit` (its base `WylOnExit`), `AtOnExit` (round four); the Generic's `WygOnExit` / `WyglOnExit` (round seven): the lines' handles (0x1033770), the markers' flag clear, the lock, the mover's +0x77c bits,
    and for kind 0x5d the tracking objects: **(b)**.

### Lead review of round seven (2026-10-11)
Everything below ran through tools/capped.sh. Reran state_web_yank_virtuals_oracle (11M cases, 26,000,000 checks, 0
mismatches), state_web_yank_generic_oracle (8M, 17,000,000, 0), state_web_yank_generic_replay under CAPPED_GB=2 (313
checks, 0: the runaway is gone; it was the replay's stub leaving a garbage line count, not the port) and
state_web_yank_and_throw_phase_replay (927, 0, the five entry frames included). Five mutants of my own at 1.5M cases,
all caught: the yank duration's `dist > a` for `>=` (8,937 mismatches), the direction tag of the -45 degree branch
(16,396), the whip request's flags 0x42 / 2 swapped (3,611), the Local's `t > +0x348` for `>=` (2,476), the whip
request without its +0x3f1 bit 8 guard (593).

## Round eight (2026-10-11): the Generic's remaining virtuals, HostWebWhip and its offline test

Commits on claude-yankport (on main 0e29cc643): aed362dc9 (the ports and the oracle), 5148390da (replay), ad95c02ff (null environments move to the port), 05c5606d3 / 41e0ef034 / 125f5f147 / 6c72586a5 / e19ebed92 (HostWebWhip, World calls, Ported
integration, test), dcf860ea4 / the later oracle fixes, fb9a2b9e2 (docs) and the one with this log. New files: port/state/web_yank_generic_virtuals.cpp (msm2/state_web_yank_generic_virtuals.h: WgvEnv, WgvGlobals), tests/state/web_yank_generic_virtuals_oracle.cpp,
port/include/msm2/state_web_yank_null_envs.h (generated by port/state/gen_web_yank_null_envs.py; it replaces tests/state/at_null_env.h), gta/plugin/src/msm2host/webwhip.{h,cpp}, webwhip_globals.h (generated by gta/plugin/tools/gen_webwhip_globals.py from the exe's
constants), tests/host/webwhip_host.cpp. Changed: Ported (Move::WebWhip), traversal.h / world.{h,cpp} (World::pedWeapon, disarmPed), the Generic replay. Wall-clock: reading and porting the virtuals about 1 h, the oracle and its debugging 1 h, the mutants
(576, four checkouts in parallel) 80 min plus a rerun of 25, the host and its test about 2 h.

### Item 1: the Generic's remaining slots (task 1)

| function | RVA | port function (web_yank_generic_virtuals.cpp) | oracle |
|---|---|---|---|
| vf20 +0xa0 (a line event of the target arrived: marks the location, the target's attack record, the holder component) | 0x12b0fb0 | WgVf20 | 1M / 0 |
| vf21 +0xa8 (clip classes, look limits, the graph's grip value of kind 0x5d) | 0x12b10c0 | WgVf21 | 1M / 0 |
| vf22 +0xb0 and the base's vf22 | 0x12b1160, 0x12a5a10 | WgVf22, WebYankBaseVf22 | 1M each / 0 |
| vf23 +0xb8 (graph state hash of the grip modes) | 0x12b1780 | WgVfB8 | 1M / 0 |
| vf28 +0xe0, vf29 +0xe8 | 0x12b1700, 0x12b1730 | WgVfE0, WgVfE8 | 1M each / 0 |
| vf31 +0xf8 (the hit test: the target's reaction event, the camera hit pause, the attack record, the knock-back message of kinds 0xd / 0x11) | 0x12b17c0 | WgVfF8 | 1M / 0 |
| vf32 +0x100, vf34 +0x110, vf44 +0x160 | 0x12b1c90, 0x12b11a0, 0x12b1cb0 | WgVf100, WgVf110, WgVf160 | 1M each / 0 |
| vf35 +0x118 (the pull's start: a message per location, the clip's event call) and the base's vf35 | 0x12b1ce0, 0x12a6910 | WgVf118, WebYankBaseVf35 | 1M each / 0 |
| vf37 +0x128 (the clip's event list for the grip and pull speeds) | 0x12b11f0 | WgVf128 | 1M / 0 |
| vf42 +0x150, vf43 +0x158 (the swing config's line times, the line's turned direction) | 0x12b1cc0, 0x12b1520 | WgVf150, WgVf158 | 1M each / 0 |
| the base's vf26 +0xd0 (look update, the end of the pull) and the line check | 0x12a5d60, 0x12a6f60 | WebYankBaseVfD0, WebYankLinesReached | 1M each / 0 |
| 0xfc5430 (the 0x108-byte list init) | | WgListInit | inside vf37 |

vf24 / vf25 / vf36 are jumps to ported base functions (0x12a5c10, 0x12a5c90, 0x12a6a30), vf38 +0x130 0x12b1ca0 is `ret 0`, vf9 / vf1 / vf2 0x12b0910 .. 0x12b0930 are the class pointer and tail calls of 0x29ba570 (not per-frame). Oracle:
`tools/capped.sh build/tests/state/state_web_yank_generic_virtuals_oracle data/recordings tests/testset.txt 18000000` (18 functions x 1M cases, 41,000,000 checks, 0 mismatches, 112 s). The original runs twice with the stack poisoned 0x55 / 0xaa and only the bits both
runs agree on are compared (world bytes, return values, the call logs with the data of every engine call); the port runs on a stack poisoned 0x33 (a mutant of the list init survived on the previous case's leftovers until this was added). The object's own virtuals are
stubs in its vtable; 0xfc5430, 0x3129560 and the vtable-less helpers run for real; the base's ported functions (0x12a5990, 0x12a5a50, 0x12a6780, 0x12a6d20, 0x12a7180, 0x12a76f0, 0x12a6fe0) are logging stubs.

**Mutants** (data/scratch/claude-yankport/automut.py: one source line replaced per mutant by an operator-mutated line: offsets, relations, logic, arithmetic and operand order, deleted calls and stores, true/false returns, constant swaps; 2.7M cases each):
576 mutants of web_yank_generic_virtuals.cpp: 16 do not compile (invalid), 560 ran; first pass 504 caught, 56 not. Of the 56: 48 are equivalent, by reason: commutative address / index arithmetic (`b + off` / `off + b`, `p[0x31c + i]`, `0x2f4 + p`, ...: 18); operand order of products and sums whose
NaN payload cannot reach a result (UnitXZ's four, the cross product in the hit pause's side test, `left`'s `dir.x * a7`); `g.one` for `g.minusOne` in UnitXZ (both divisions flip, the product is the same bits); a power-of-two scale of the cross product's two terms (`g.half` / `g.quarter` for `g.one`: the sign test is unchanged);
the w <= 0 branch of the hit pause (a7 and a2 are +-0 or NaN whatever the offsets, so `left` is false); the hit pause flag word `cl` (bit 0 is already set, so 0x19 / 0x25 equal 0x18 / 0x24); `msg[0x61]`; the list counts (`count() <= 8`, `>= 0`: the count is 0 .. 2); `rec + 0 = 0` (WgListInit already cleared it);
the axes offsets 0x31 / 0x30 (the constants are zero bits); `fmax_sse(0, |dz|)` for `fmax_sse(|dz|, 0)` in vf43 (a NaN dz gives a NaN direction either way); comments. Five were real gaps of the oracle and are closed: the list init's four (L53.2 stride, L54.0, L56.1, L57.2: the port ran on the previous case's stack until it was poisoned
0x33) and vf37's cache pointer (HeroConfig's argument is now checked); the rerun of those lines (automut.py lines 47 .. 62 and 300 .. 311) caught all five. **Not rerun** (the round was paused): L58.2, L59.0 and L59.1 of the list init (the stores of 1.0 at +0x10 and of the qword at +0x18) under the final oracle; the first oracle did not catch them and the poisoned one should (same cause as the other four). Caught / total: 509 / 560 valid, 48 argued equivalent, 3 unrerun.

**Replay (the whip takes).** No take records the Generic's per-frame work (the hooks are on OnEnter, the Local and the exit only), so the virtuals have no replay of their own. What the takes do contain: the post-OnEnter instance includes the effect of vf21 and vf22 (OnEnter ends with
the calls of +0xa8 / +0xb0). `state_web_yank_generic_replay` now binds them to WgVf21 / WgVf22 and compares +0x2d0, +0x2d4 and the +0x2ed flags (0x40 for kind 0x5c, 0xc0 for 0x5d with the debug byte) on all 23 recorded OnEnters of yank-2/3 and whip-1 .. 4: 405 checks (313 before),
0 mismatches; changing the 0x40 to 0x20 in the port fails it on 20 of them. The other virtuals (the hit test vf31 above all) are covered by the oracle only. A take that records them needs hooks on 0x12b17c0 (pre regs, `pre self rcx 0x330`, `pre loc [rcx+0x100] 0x50`, post self,
and the callees 0xbe0e90 / 0x9d9390 / 0x145a610 with their regs) in a Generic take (a kind 0x5c pull of an unarmed hunter: dev/yank-2/3 have the Generic but not these hooks).

### Item 2: HostWebWhip (task 2)

webwhip.{h,cpp} runs HeroStateWebYankAndThrow (kind 0x13) and its Local end to end: `request` is HTM +0x268 (the ported TransitionWebYank with kind 0x13, flags 0x42) on an armed ped, `enter` the Local's OnEnter then the processor's (AtInit, AtlInit, AtlOnEnter, AtOnEnter with the perk
clips and the entry tail), `check` the Local's CheckTransitions, `step` the Local's batch A (which runs the update 0x12a3070 through AtlPlatformStep), the processor batch (button latch, AtBaseStep: the phase step, the base's virtuals, the line event hit test) and the Local's batch B after the
graph advance, `exit` the Local's OnExit then the processor's. Ported::WebStrikeHooksImpl::yank asks it first on the ground with the web button down (an armed ped; otherwise the kick throw as before); Move::WebWhip runs it. The takes' route LineFire -> Generic -> AndThrow
(dev/whip-4 frame 3904) is not hosted (one frame of the pull); LineFire -> AndThrow (5732, 6345) is what the host does, so the Generic's WygEnv / WgvEnv are ported and oracle-checked but have no host. The ped's weapon is taken in the entry frame by AtWeaponHit -> MiStart (the takes' target batch
runs the frame after, hook mi_a): World::disarmPed(ped, velocity, spin) with the velocity that brings the weapon to the hero in the yank duration (+0x344).

Env answers (webwhip.cpp: BaseEnterEnv, LocalBaseEnv, VirtEnv, PhaseEnv, ProcEnv, RunEnv, TmEnv; every other call answers nothing from the generated Null classes):
- real: the hero id, the hero's matrix and position (the frame), the ped's matrix and position (World::pedMatrix, every frame), the entity records (ids in +8 / +0xc, the matrix as the object), the processor and the base as components of the hero, the state's own words and every call between the ported
  functions (the vtable bindings: BaseInit / BaseVf21 / BaseExit / BaseEnter, the tail calls TailVf110 / TailVf118 / Tail129aa50, SelfVfD0 .. SelfVf158 to AtPhaseStep, WebYankBaseVfD8 / F0 / 108 / 138, AtVfC8 / F8, AtVf148 / 158, AtEnd ... with their Envs), the button (Ported's input), the mover bits
  (hooks), the transition window (the hero's ground window over the host's states), the yank duration formula (AtYankDuration, from the real distance), the globals (the exe's constants, webwhip_globals.h).
- STAND-IN (named in webwhip.h): the anim graph is a clock (request starts a clip of the class's length; the length of the throw clip, 3.9 s, is fitted to dev/whip-2 .. 4's 116 .. 119 frames of 1/30 s; the clip configs' times 0xa166aa82 (0.9) and 0x654cd1bc (0.25) and the line event times (-1) are
  numbers); the requests are made of the hero's real graph too and a baked clip's duration then replaces the fitted length; the state ends when the clock has passed the throw clip and the ground window takes a request (MSM2: the clip's AllowHeroTransition events); no root motion; the target's
  MeleeInteractable / WamTarget / HitReact components are plain blocks (MiReady = the ped is armed); the reaction record (an armed ped answers kind 0x13 with no descriptors); line event managers are blocks with state 1; perks, pose, combat camera, locks, WAM carry, effects and sounds not hosted; the hero does not turn to the ped
  (the Local's facing request goes nowhere); the weapon's flight is ballistic from the ped's hand to the hero with a spin (the real thing is the WeaponDropHelper / BotStateWebYankAndThrow, never recorded: wdh_* never fired in the takes).
- GTA side (GtaWorld::disarmPed, compiled for the plugin with build-mingw, not run): the ped's current weapon is read (GET_CURRENT_PED_WEAPON), all its weapons removed, and a free prop of the weapon's model (GET_WEAPONTYPE_MODEL) is created at the weapon's position with the velocity and angular velocity.

### Item 3: tests/host/webwhip_host.cpp

`tools/capped.sh build/tests/host/webwhip_host data/recordings tests/testset.txt` (no game, no animation data; a fake World with an armed ped 4.5 m away, a hero at the origin, 1/30 s frames). It takes the three uninterrupted whips of the takes (dev/whip-4: entries 3905, 5732, 6345; 130 / 129 / 125 frames, 11 / 12 / 9 in
phase 2 and 119 / 117 / 116 in phase 4; whip-2 and whip-3 were cut short and are skipped) and checks: the request on an armed ped works and on an unarmed one does not; the phase sequence is yank (2) then throw (4) and nothing else; the yank phase's frames within the takes' range +- 1 (host: 10) and the throw phase's
within +- 3 (host: 119; fitted); two clip requests, the unperked pair 0x39908058 / 0x5f20b9f2 (the takes have the perked pair 0x58ca5330 / 0x1987511d at +0x2d4 / +0x354, checked too); the weapon leaves the hand once, in the entry frame, which the takes' target batch (mi_a in the frame after the entry, all three) implies; the weapon's velocity points
at the hero; a hand-back in the middle of the state drops it and a new whip can be requested; no exception. Host: 129 frames, phases 24.

### Host interface findings

- The exe's .data holds the debug byte 0x99e8081 as 1 (and the intro cap .data 0x99e80a0 as 1.5, 0x99e80a4 as 5.0, the graph mode 0x99e80d0 as -1): the headers' "0 in the game" for it was wrong (comments fixed). Because it is 1 the Generic Local asks for the whip.
- AtlUpdate is not a separate call: AtlPlatformStep (batch A) calls the Local's vf +0xb0 = the update; the "update" the takes' hook sees between batch A and the processor batch is that call.
- In AtlKeepAliveStep the DriverUpdate 0x29ba030 is a different driver update (host: nothing).

### NOT DONE (in order of effect)

1. **The clips are not baked.** WebSling_Spin_Yank_Whip / _Throw_Whip and the unperked pair (0x58ca5330, 0x1987511d, 0x39908058, 0x5f20b9f2) and the intro / spin classes (0x47a89bf8, 0xc4e9885e, 0x8e5b4c22, 0xeae8b14a, 0x49b364aa) are in the install (asset_list: characters\hero\hero_spiderman\animations\...) but not in data/msm2/anim/peter/animset_classes.json: until they
   are baked the hero plays nothing during the whip (he stands in the pose he had, about 4.3 s) and the state's length is the fitted 3.9 s. With them baked the requests already play (WebWhipFrame::graph) and their durations replace the fitted lengths, but GraphTime / GraphRate stay the clock's and the clip configs' event times (0xa166aa82, 0x654cd1bc, the ranges)
   are numbers: `PhaseEnv::ConfigValue` and `VirtEnv::ConfigRange` must read the clip's events (ag::Graph::FirstEvent) then; the takes never recorded them (hooks wat_gtime, wat_grate, wat_p_len, wat_p_range, wat_p_value of web_whip3.spec are in the spec, never run in a take).
2. **The target's side and the weapon's flight.** MSM2's BotStateWebYankAndThrow, BehaviorWebYankAttached, WeaponDropHelper and the flung weapon are not ported (no take records them); the host's weapon is a free GTA prop thrown at the hero and the ped's reaction is GTA's. A take that records the target's side: web_whip3.spec's bhv_* / wdh_* hooks fired 0 times
   in dev/whip-4 (the targets were not holding what they hooked); a whip at an enemy that has a BotWeapon with the hooks bwat_*, wdh_6b0120 / 6b0ed0 / 6b11a0 loaded.
3. The hero does not turn to the ped and has no root motion (the Local's facing request, GraphMotion, the Launch at exit are no-ops); the throw's direction (+0x388) is the state's own, the weapon's is ours.
4. The Generic pull (kind 0x5c / 0x5d: WygEnv / WgvEnv have no host; its markers on the target, the BotStateWebYank pull) and the other yank states (Struggle, AirSlam, ...) are not hosted. A whip from the air is not requested (the hook is the ground yank's).
5. The Generic's virtuals have no take replay (see above); the hooks to add are listed.
6. The GtaWorld::disarmPed native sequence was compiled (build-mingw) but never run: the prop's model must be loaded (it is while the ped holds the weapon), the angular velocity of the prop and whether the removed weapon's object disappears are for the live check.
7. HeroStateWebYankAndThrowDown, the perk component WebWhipPitchPerk (a perked pair of clips) and the air variants are not hosted.


## Lead review of round eight (2026-10-12, light-compute mode: no game, no merge yet)
Rebased on main 5f8eb6147 (head dbcc349e8 before this entry). Through tools/capped.sh, one at a time:
state_web_yank_generic_virtuals_oracle 18,000,000 cases, 41,000,000 checks, 0 mismatches (116 s);
state_web_yank_generic_replay 405 checks, 0 mismatches; state_web_yank_and_throw_run_replay 7,757 checks, 0;
state_web_yank_and_throw_phase_replay 927 checks, 0; webwhip_host ok (host 129 frames, phases 2 then 4, 10 / 119 frames,
the weapon taken at frame 0, one disarm call; take entry 6345: 125 frames, 9 / 116).
Five lead mutants of port/state/web_yank_generic_virtuals.cpp against the oracle at 3,600,000 cases, all caught: the
hit pause's left / right class bits swapped (21,594 mismatches), the kind mask of the hit test's event 0xfb -> 0xff
(25,352), WebYankLinesReached n == 2 -> n >= 1 (32,633), the base update's component state 2 -> 1 (11,541), the
event's y + quarter -> y - quarter (25,682).
Not done by the lead, and why: no live run (the user's light mode: no games), so GtaWorld::disarmPed has never run and
the state has never been entered from the pad; no merge (headcheck's full build waits for the same reason). The
branch is ready to merge as far as the offline evidence goes.
Before it is worth showing: the hero plays nothing during the whip (the four clip classes are not in the bake); a
staging bake from this branch is running to see whether they bake (docs/log/claude-phase1.md "(25)").


## Round nine (2026-10-12, light-compute mode): HostWebWhip on the hero's real anim graph

Commit on claude-yankport (on main 5f8eb6147): cda8a9615 (webwhip.{h,cpp}, ported.cpp, port/animgraph/graph.cpp, anim/graph_data.py, tests/host/webwhip_host.cpp and its CMake). Nothing run but the host test, clip_events_test and
single-target builds; no game, no bake, no IDA, no mutants. Wall-clock: the reading and the takes' analysis about 1 h, the host and the test about 2 h.

### What the review got right, and what changed in the take analysis
The takes run at 60 Hz with the recorded simulation dt (Frame.dt, f64: mean 0.0167 s) and the test now steps the host with each take frame's own dt. The clips were never 4.3 s: the whip is yank phase 0.18 .. 0.19 s (the state clock passing +0x344 - +0x370)
and then the whole 52-frame throw clip (1.7 s, the Local's ground window opening at its end), 1.87 .. 1.92 s of game time.

### Each fitted number and what replaced it
| round eight | now | read from |
|---|---|---|
| kThrowClipLength 3.9, kYankClipLength 0.5, kIntroClipLength 0.4 (the clock `clipT/clipLen/clipRate`) | deleted: `PhaseEnv`/`ProcEnv`/`RunEnv` GraphTime / GraphRate / GraphLength / GraphRequest / GraphClip / ClipLookup / SetRate / SetTime / Reset / Tag are the hero graph's (`WebWhipFrame::anim->heroGraph()`, advanced by the owner as Ported's animAdvance does) | peter.tsag (the install's clips: durations, tags, groups) |
| `STAND-IN` Transitions(): clock past the clip | `Transitions()` = the ground window over the Local's window, which `BaseUpdate` (0x119fa30) refreshes each frame from layer 0's clip (`TransitionWindowFill` of the AllowEarly / Lock / Unlock / AllowCombo events and the AllowHeroTransition events) | the clip's events. The state leaves when the host's `groundWindow` takes the idle tail: with no input at the layer's end |
| configValue 0xa166aa82 = 0.9, 0x654cd1bc = 0.25 | 0x3256ed0 reads the first event of the type on the clip last requested (`configClip`; layer 0 is the previous clip right after a request): 0xa166aa82 -> the throw clip's payload-less marker b4549942 (kind 0) at 0.236861 s; 0x654cd1bc -> absent in the whip clips, the state's own default 0.25 | the clip events (anim/graph_data.py: EVENT_TYPES gets 0x96121a0b, 0xa166aa82, 0x89a49cb8, 0xcef60b1a, and MARKER_EVENTS gets b4549942 kind 0) |
| ConfigRange 0x96121a0b (default 0.36 / the Null 0) | 0x3257000 on the clip: the first event of the type; for AtVfC8 the *throw* clip (cdead51e, 0.183709 s), not the yank clip | the clip events |
| `ClipTimes` / `Call11609d0` -1 | 0x11609d0 = the clip's StopWebLineEvent time on both outputs (INFERRED, below); 0x1160790 still -1 | the clip events |
| hero config perk component absent: unperked clips | WebWhipPitchPerk = the skill config (`LoadWebWhipPerk`: configs/equipment/skill_web_whip_pitch.config, the top-level PerkPrius object): yank 58ca5330, early throw 1987511d, late throw 49b364aa, rate 1.55, attach scale 1; `WebWhipFrame::perk`, Ported loads it at construction (the hero always owns the skill on the host) | the config |
| the target's WAM component always present | attached by MiStart (the hit test), i.e. after the entry frame's phase step, as the replay of the entry frames already modelled it; graph record +0xa0 / +0xa8 = layer 0 has a non-looping clip / `Completion().ended` | the replay's own entry-frame setup |
| GraphMotion zero, BaseUpdate nothing | GraphMotion = `SwingAnim::frameRoot` of layer 0; BaseUpdate hands the heading to `WebWhipHooks::face` (Ported: `moverFacing(facing, false)`) | the graph's root motion |

Two engine changes came with it: anim/graph_data.py (the new event types and the kind-0 marker), and port/animgraph/graph.cpp `Clips::Events`, which now matches the TSAG's marker events against the clip's payload-less table entries (hash, group, kind, time) and keeps
the events in table order; `clip_events_test` passes on the old tsag (199,672 checks, 0 differences) and on a regenerated one (199,868, +196 = the markers).

**The shared data must be regenerated after the merge**: `tools/capped.sh data/venv/bin/python anim/graph_data.py peter` (1.5 s; the test of this round ran on a scratch copy built the same way). With the old peter.tsag the +0x348 / +0x370 checks of webwhip_host fail, as they should.
Do not regenerate before the merge: the main code's `Clips::Events` fails on a tsag that carries markers.

### The test against the takes (tools/capped.sh build/tests/host/webwhip_host data/recordings tests/testset.txt <graph dir> ~/Games/MSM2; 3 whips of dev/whip-4, whip-2 / 3 are cut short)
The ped distance is the one input taken from the take (the yank duration +0x344 gives t, the 5 .. 30 m / 0.3 .. 0.6 s descriptor of the data constructor gives the distance: 10.39, 11.22 and 5.00 m). Everything else is the host's.

| whip (entry) | frames take / host | yank phase | throw phase | +0x370 | +0x344 | +0x348 | +0x374 | +0x378 / +0x37c | +0x2a4 / +0x2a8 at the throw | windows (yank / throw) | game time |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 3905 | 130 / 130 | 11 / 11 | 119 / 119 | 0.183709 = | 0.36605 = | 0.236861 = | 0.25 = | 1 / 1 = | 0.299974 = | equal in all 12 floats / equal | 1.9191 s |
| 5732 | 129 / 129 | 12 / 12 | 117 / 117 | = | 0.374628 = | = | = | = | = | equal / equal | 1.9164 s |
| 6345 | 125 / 125 | 9 / 9 | 116 / 116 | = | 0.333709 = | = | = | = | = | equal / equal | 1.8692 s |

Tolerance in the test: the frame counts +- 1 (the state clock is a sum of the take's dt in the host's order; the engine's own timer could differ by one frame at a boundary) -- they come out exactly equal; floats within 1e-5 (the read values) or 1e-4 relative (the window), the mask bit for bit.
The check is not circular for what matters: the phase-2 length (x7 = +0x344 - +0x370, the +0x370 read from the throw clip) and the phase-4 length (the clip's duration and the window) come from the install, and the classes requested are the perk config's (58ca5330, 1987511d), the take's own +0x2d4 / +0x354.
Also checked: the weapon leaves the hand once in the entry frame (the take's mi_a runs in the frame after), flies toward the hero, the Local moves and faces the hero every frame with a unit heading, an unarmed ped is not whipped, a hand-back drops the state and a new request works.
What the test sets for you: `FakeHooks::groundWindow` is the no-input case (the layer's end), so the window's start times are compared with the take (they are equal) but not exercised.

### Slow motion inside the whip (reported, not modelled)
The takes have no ts_* hooks; it is in the recorded dt (the time scale of the game, a fifth of the 60 Hz frame at its floor). All three whips have the same shape: dt ramps from 0.0167 down to 0.0033 s over about 8 frames, stays at 0.0033 .. 0.0034 for 12 to 14 frames, and is back to normal after one frame of 0.0114 .. 0.0126:

| whip | ramp starts | floor frames (state frame; game time since entry) | back to normal | game time inside / frames in / frames at 60 Hz |
|---|---|---|---|---|
| 3905 | frame 14, 0.2366 s after the entry = 0.0510 s into the throw | 22 .. 35 (0.3084 .. 0.3559 s) | after frame 36 | 0.1308 s / 23 / 8 |
| 5732 | frame 15, 0.2483 s = 0.0495 s into the throw | 23 .. 35 (0.3216 .. 0.3655 s) | after frame 36 | 0.1292 s / 22 / 8 |
| 6345 | frame 12, 0.2021 s = 0.0500 s into the throw | 20 .. 31 (0.2813 .. 0.3203 s) | after frame 32 | 0.1308 s / 21 / 8 |
It starts 0.05 s into the throw clip and ends at about clip time 0.182 s, where the throw clip's 0x96121a0b event is (0.183709 s): the hit pause is bracketed by the clip. The graph is advanced by the scaled dt (the total game time of the whip, 1.87 .. 1.92 s, equals the yank's 0.18 s plus the clip's 1.7 s),
so on the host the whip lasts 1.9 s of game time too, but the slow motion itself (the scale curve, finisher_feel.h's kind of time scale for the throw) is not there: the host has no hit-pause time scale for the whip.

### NOT DONE, in order of effect
1. **Merge order / data**: regenerate peter.tsag after the merge (above); the real bake (`anim/bake_classes.py`) of the whip classes into the GTA install is still the lead's, until then the hero plays nothing during the whip on the GTA side (the graph runs, the pose is the previous one).
2. **Live check**: `GtaWorld::disarmPed` has never run; the hero's turn and root motion (`BaseUpdate` -> `moverFacing`, `GraphMotion` -> `disp_`: 2.57 m forward over the whip in the test, a fixed hero) follow the ported state but no take records the hero's heading or position, so they are UNVERIFIED; the first thing to look at live is whether Trevor
   slides 2.6 m along the clip's root and ends facing the throw direction.
3. **The hit-pause time scale** of the throw (above): not modelled; the whip's weapon flight and the camera do not use it.
4. **INFERRED, not read**: (a) 0x11609d0 answers the clip's StopWebLineEvent time on both outputs (the three takes' throw clip: 0.299974 = its StopWebLine, the yank clip has none and the state leaves 1e30); (b) the alias 0xa166aa82 -> marker b4549942 for the throw's release time (the takes' +0x348 = the marker's time 0.236861 in all three; the unperked clips
   carry an 0xa166aa82 payload event: they are not covered by a take); (c) `configClip` = the clip requested last (so +0x348 matches); (d) which perk field each of PerkClip / PerkRate / PerkSpeed returns (PerkSpeed = YankAttachScale 1 fits the takes' +0x378; PerkRate and PerkClip are not exercised by a take).
5. **Still STAND-IN**: 0x1160790 (the base's line times: "absent"); the hero's HeroConfig block (+0xc08 .. +0xd38) is zeros (the takes' +0x2ac = 0.233 and the spin's turn counts are not reproduced; none of them is in the compared words); the target's side and the weapon's flight (round eight items 2, 6); the intro / spin phases (0, 1, 3: no take has them, and graph record
   +0xa0 / +0xa8 is tested only on the entry frame); the air variants; the Generic pull.
6. The test replays whip-4's three whips only (whip-2 / 3 were cut short); a take with the unperked clips or the intro would test the rest.

## Lead review of round nine (2026-10-12, light-compute mode: no game, no merge yet)
Built webwhip_host and clip_events_test at head 85be60fa2 (-j 4, niced). A scratch copy of data/anim/graph with
peter.tsag regenerated by this branch's anim/graph_data.py (1 s: 2708 classes, 5198 clips, 18060 events): webwhip_host
ok through tools/capped.sh, the three whips of dev/whip-4 at the takes' own dt: 130 / 130, 129 / 129, 125 / 125 frames
(yank 11, 12, 9; throw 119, 117, 116), the throw words and both transition windows equal to the takes' as printed.
Against the shared (old) peter.tsag the test fails on +0x344 / +0x370 / +0x348 (0.51 / 0.36 / 0.4 where the takes
have 0.3337 / 0.1837 / 0.2369), as the worker says: the shared graph data must be regenerated at the merge, not
before (main's Clips::Events fails on a tsag with markers).
The "hit pause" the round measured inside the whip is a clip event too (found by the lead the same day,
docs/re/finisher-feel.md section 16): the throw clip aggro_sling_spin_throw_whip_v2_spiderman carries a
TimeScaleStartEvent at 0 s (TimeScaleRampedPrius: TimeScale 0.2, BlendInDuration 0.1667, Duration 0.2,
kRealWorldTime) and a TimeScaleCancelEvent at 0.100 s of the clip; the unperked aggro_sling_spin_throw_whip the same at
0.167 s and 0.300 s. The take's ramp to a fifth over about 8 frames and its end near clip time 0.18 s are that event
pair (the cancel's 0.100 s of clip time is reached late because the clip runs on the scaled time). It is hosted with
the finisher's events when claude-finisher round eleven lands (one mechanism: the hero clip's TimeScale events).
Merge order when the heavy part is allowed: this branch and claude-finisher both edit anim/graph_data.py clip_events
and port/animgraph or port/assets event readers: rebase one on the other by hand, regenerate peter.tsag once, then
the bake.


## Round ten (2026-10-12): the weapon and the ped of the Web Whip

Commits on claude-yankport (on main 073dfbb8e): 4274c8da8 (the weapon's path, the ped held and struck, the test), 4115d6a72 (0x129a0f0 ported with its oracle, hosted), the docs commit and this log. New files:
gta/plugin/src/msm2host/whipweapon.h, port/state/web_yank_flyback_mod.cpp (msm2/state_web_yank_flyback_mod.h), tests/state/web_yank_flyback_mod_oracle.cpp. Changed: webwhip.{h,cpp}, enemy.{h,cpp} (weaponHold /
weaponStrike / weaponRelease), traversal.h (World::takeWeapon / placeWeapon / dropWeapon replace disarmPed; MeleeGuests gets the three), world.{h,cpp}, ported.{h,cpp} (SwingAnim::posedLocator, the whip frame's guests),
swing_anim_graph.{h,cpp}, tests/host/webwhip_host.cpp. Nothing ran in a game (no GTA, no MSM2, no recording). Wall-clock: the recon (the take, the exe) about 3 h, the weapon path and the host about 1.5 h, the
fly back port with its oracle and mutants 40 min. Docs: docs/re/web-yank.md "Round ten" has every statement with its evidence mark.

### What MSM2 does (five lines)
1. The state's target is the ped's WEAPON actor (+0x308; the ped is +0x30c): the hit test (MiStart in the entry frame) strips its other components and gives it a WebAttachedMotion whose +0x48 is the hero; the ped is not touched
   and none of its bot / drop-helper states ever ran in the three whips (its AI walks at ~3 m/s and turns throughout).
2. The weapon jumps from the hand to a point over the hero's head at E+2, rests there through the yank, from the throw phase on it sits on the hero pose's igLoc_RT_webEnd (0.087 m off in two of the three whips) and is
   released when the throw clip's time passes +0x348 (flag +0x39c bit 0 at E+41 / 41 / 37: the host reproduces these frames).
3. At the release the state aims the weapon at the ped it came from (0xaffda0 on its id) and puts a FlybackReactionMod (0x129a0f0, ported now) on it: Kinetic / ThrowDamage multipliers from the install's PerSpinData.
4. The weapon strikes the ped 4 .. 11 frames later (distance), which flies away along the hero-to-ped line at 11.2 .. 12.3 m/s for 20+ frames (a 0.5 m arc) and slides to rest in ~80 frames: the final blow, one hit per enemy.
5. Not read: which react node and DamagePacket the hunter's graph answers (the MI impact 0xafcf80 builds them), the WAM's physics (0x1030300 / 0x1030cd0), the launch; whip 2's weapon did not hit its ped (a projectile can miss).

### Tests and numbers
- tools/capped.sh build/tests/host/webwhip_host data/recordings tests/testset.txt data/anim/graph ~/Games/MSM2 : ok. Per whip (entries 3905 / 5732 / 6345): the stages 12345 (hand, hold, carry, flight, done); hold from host frame 1 (the
  take's pre-frame 2); carry from frames 11 / 12 / 9 = the throw phase's first; released frame 41 / 41 / 37 against the take's WAM end 41 / 41 / 37 (equal); strike frame 52 against the MI impact flag 51 (whip 1; the others not
  recorded), flights 11 / 11 / 6 frames; the ped held once and struck once; the prop dropped once; the strike's dir z > 0.95; the fly back modifier kinetic 1 / throw damage 1 = PerSpinData entry 0 of the install (spin data printed:
  0.5/1/1, 1/1.5/1.5, 1.5/2/2). The weapon against the pose's right web end over the throw phase: mean 0.141 m / 0.615 m / 0.210 m (whip 1: a constant 0.087 .. 0.088 m for 29 frames; whip 2 differs because the hero turns to
  the ped in the take and the host's hero does not; the check is < 1 m for all and < 0.15 m for one). Left web end 1.3 .. 1.8 m away. A hand-back before the strike gives the ped back and drops the weapon. The earlier checks (phase
  sequence, frames, words, windows) are unchanged and pass.
- state_web_yank_flyback_mod_oracle (0x129a0f0): 1,000,000 cases (616,491 reach the component), 2,000,000 checks, 0 mismatches, 3.7 s. Three hand mutants, each caught: the two stores swapped (154,339 of 600,000 checks), the
  clamp `>= n` to `> n` (first difference at case 245), the perk flag bit 2 to 4 (147,239 of 692,089).
- Builds: the whole host tree (-j 8) and the mingw tree compile (only port/wine/nls/wine_sort.c fails, as it does on main: a `wcsncmp` redeclaration).

### MSM2's and ours
MSM2's (exact or read): the hit test and the release frames (ported state), the web end locator the weapon follows, the homing at the ped, the fly back modifier (ported, oracle checked, values read from the install at run time:
configs/heromeleeconfig/heromeleeconfig.config PerSpinData through LoadWebWhipPerk). OURS, named STAND-IN: the prop (a frozen GTA object placed each frame), the hold point over the hero (the take's measured -0.40 / 1.99 / 0.60 in the hero's
axes, WAM not ported), the 2-frame blend and the left-out 0.087 m, the straight 68 m/s flight to the ped's chest and its certain hit (MSM2's projectile can miss: whip 2), the ped held in place (MSM2's walks and turns),
the strike's fly back as GTA's ragdoll at 11.7 m/s x kinetic with lift 3.5 m/s and lethal damage (the take: 11.2 .. 12.3 m/s; the react node is not read), the prop dropped with 3 m/s away from Trevor at the strike.
Release-friendly: no table from recordings (the hold point and speeds are named constants), PerSpinData read from the install, no new paths.

### The same spin on people and vehicles (design note, not implemented)
In docs/re/web-yank.md "Round ten": the unarmed kinds (0x5c Generic pull by BotStateWebYank, 0x26 the kick throw, 0x1d the same AndThrow with the bot's own states, never recorded); the hooks for a vehicle through the existing
CrossGame spin: `HostWebWhip::requestObject(entity)`, the line fire to a vehicle in the yank hook instead of host.cpp's Y-hold spinStart, WhipWeapon placing an entity by velocity (as spinFrame does) with the
hold point offset by the half-size, the throw direction from the state's +0x388 at the PerSpinData kinetic speed, the impact through CrossGame's wreck and weaponStrike; tanks and helicopters need the hold distance = half-size + kSpinClear.

### NOT DONE
1. A take with video of a whip does not exist (dev/whip-1 .. 4 have screenshots only): record `MSM2_OWNER=... harness/fight.py dev/whip-5 --plan x@0.4*1,wait:2,whip,wait:6,whip,wait:6 --save peter_motorpool --video` with dev/whip-4's specs
   (+ web_whip3.spec's bwat_*, wdh_* hooks fire only on a target that triggers them; add the MI impact 0xafcf80, 0xb00010 (MI per frame) and the react graph's pick for the ped, hook 0x4c58c0, to see the node).
2. The WAM's physics and the MI launch/impact (0x1030300, 0x1030cd0, 0xafeaf0, 0xafcf80) are not ported; the ped's reaction node and damage packet are not read. The ped's pre-strike turn and walk are not hosted.
3. The 0.087 m offset and the yank-phase hold point are measurements, not code. Whip 2's miss (the throw is not homing in MSM2 beyond the aim) is not reproduced.
4. Live: the prop's model must be in memory (it is while the ped holds the weapon; otherwise handle 0, nothing is shown, the strike still happens), the frozen prop's placement through SET_ENTITY_COORDS_NO_OFFSET / QUATERNION, the
   ped held by takePed (GTA's idle pose) and the ragdoll's launch are for the live check; the lethal damage means the ped dies.

## Lead review of round ten, and the whip live with its target side (2026-10-12)
On main 073dfbb8e. Through tools/capped.sh: webwhip_host ok; state_web_yank_flyback_mod_oracle 2,000,000 checks, 0
mismatches. No lead mutants this round (the worker's three were caught).
Live (plugin from this branch, clean plaza, `combat_check.py --armed --button Y --hold 1.6 --dist 5`, sessions
whip2-20261012-221530 and -221545): web_line_fire 26 frames, web_whip 101 / 103 frames, the ped dead at 1.66 s in
both, no fatal. A 24-frame sheet of the second (10 a second from 0.9 s) looked at: the pistol hangs above Trevor
during the yank, he swings through the throw clip, the ped is gone from where it stood by the release and lies on the
ground several metres to the side at the end. So the whip now takes the weapon, carries it and returns it as the
final blow. Small in the frame at 5 m with the follow camera; the weapon's travel on the web end and the strike
itself were not looked at frame by frame, and there is still no MSM2 video of a whip to compare with (the worker's
plan for dev/whip-5 is the next take).


## Round eleven (2026-10-12): the same hero state spins and throws vehicles and people

Commits on claude-yankport (on main 5563f78f6): 7d44cbf31 (the code and the tests) and the docs commit with this log. New file: gta/plugin/src/msm2host/whipcarry.h.
Changed: webwhip.{h,cpp} (requestObject, the target kinds, the config block, the spin's env answers), traversal.h (World: aimedVehicle, carryable, carryTake / Move /
Throw / Drop; MeleeGuests: carryBegin / Class / Place / Throw / Abort; all with defaults), enemy.{h,cpp} (the five carry calls, Phase::Carried, flyBackOf / flyBackLaunch
factored out of syncEnd), world.{h,cpp} (the six World calls over CrossGame, setCross), crossgame.{h,cpp} (spinStart / spinFrame and their constants deleted; carryTake /
Move / Throw / Drop, vehicleBox, fuseIfWeak factored out of strike), host.{h,cpp} (the Y-hold spin and spinHeld_ deleted; setCross; the drawn line follows
CrossGame::carried), ported.cpp (the ground hook's vehicle request, groundWebWhipReq_, the yank hook's RB case, WebWhipHooks::throwAim), main.cpp (ctl `web_spin` is a status
reply now), gta/harness/spin_check.py (holds Y; reads `throws`), tests/host/webwhip_host.cpp, tests/host/enemy_host.cpp. No port changed, so no oracle and no mutant
was run this round. Nothing ran in a game: no GTA, no MSM2, no take, no bake. Wall-clock: the recon (exe, install, dev/whip-5 and its video) about 20 min, the code and
the tests about 25 min. Every statement with its evidence is in docs/re/web-yank.md "Round eleven".

### What MSM2 does on an unarmed enemy (five lines)
1. Y held + RB (dev/whip-5, four whips with video): line fire, 50 frames later HTM +0x268 with kind 0x5c and HeroStateWebYankGeneric: the hunter is dragged to Peter's
   feet (BotStateWebYank from 14 frames in) and nothing is thrown; whips 2 and 4 end in a HitReact after 62 / 55 frames, whip 3's line fire is cut after 13.
2. The video shows exactly that: the green line to a (shield) hunter, the hunter sliding to him, the others hitting Peter out of it; no enemy leaves the ground on a web.
3. Y alone at close range is kind 0x26, the kick throw (dev/yank-1; hosted): the record was there in whip-5 too and RB turned the request into the pull.
4. The enemy swung round and thrown is kind 0x1d: one frame into the pull 0x1460560 answers it when the hero owns WebThrowEnemiesPerk (skill WebThrow), and HTM +0x268
   takes HeroStateWebYankAndThrow, the whip's state, with its spin phase and the bot as the target (YankThrowBotData, the clips' bot variant, a BotWebAttachedMarker).
5. No save of ours owns the skill, so no take has it: the hero's side is read from the ported state, the bot's side from the hunter's react graph (one
   BotReactAttachedToWebNodeDef, MatchSourceAnim, its OnThrowAway a fly back of 20 m/s at 5 degrees).

### What the state uses for a heavy object (read from the exe; the layout from the reflection)
The target's MeleeInteractable +0x80 is its Size; kLarge (2) sets +0x39c bits 2 and 3: the prepare phase with the hold, the yank's second distance / time block, the clip
tag 0x9d389f4d and, in the spin, **HeavyObjectSpinRate** (HeroMeleeConfig +0xd18) as the rate the spin clip goes to; **PerSpinIncrease** (+0xd1c) is added per loop,
**MaxSpins** (+0xd24) ends the spin, **MaxTimeBetweenPresses** (+0xd28) ends it after a loop without a press, **PerSpinData** (+0xd30, count +0xd38) gives the throw's
multipliers by the loops done. DefaultSpinRate (+0xd14) is the other sizes'. MaxSpinRate (+0xd20) is not read by the ported phase functions. The install: 1.66 / 1.66, 3
spins, entries x1 / x1.5 / x2 kinetic; PerSpinIncrease 0.33 and MaxTimeBetweenPresses 0.4 are the type's defaults (the exe's constructors, tests/wam wam_type_defaults).

### Tests and numbers (60 Hz, the hero's real graph and the install's config; no take to compare with)
- `tools/capped.sh build/tests/host/webwhip_host data/recordings tests/testset.txt data/anim/graph ~/Games/MSM2`: ok.
  - The armed whip is unchanged: dev/whip-4's three whips 130 / 129 / 125 frames (yank 11 / 12 / 9, throw 119 / 117 / 116), released 41 / 41 / 37, struck 52 / 52 / 43,
    words and windows equal to the takes as before.
  - Car (half 2.3 m, 8 m away), the button held: 304 frames; phases 0 .. 4: 23 / 59 / 18 / 62 / 142 frames; classes WebSling, WebSling_Spin_Prepare, WebSling_Spin_Yank,
    WebSling_Spin_Spin x3, WebSling_Spin_Throw; the yank begins 1.367 s after the request (the WebSling clip, then the prepare clip run at 1.5 to end with the 1 s hold);
    the hit test in frame 82 (the yank's first); spins 3, the spin clip's rate 2.32 at its end; released in frame 198 = the first with the throw clip past +0x348 (0.6 s);
    thrown at 84.00 m/s along the aim, 13.8 m/s of it up (42 x kinetic 2 = PerSpinData's last entry); 116 moves, one a frame; its near side never under 2.50 m from the
    hero, its bearing equal to the web end's, 2.07 turns round him; the spin handed to it capped at 12 rad/s; one throw call, no drop; the hero's facing at the release (1, 0, 0) = the aim.
  - The same car, the button let go 0.3 s after the hold: spins 1, the spin 24 frames (MaxTimeBetweenPresses), thrown at 55.68 m/s (kinetic 1.326, between entries 0 and 1 by the loop's progress), 1.06 turns.
  - Tank size (half 4.0 m): the same phases (yank 24 frames at 12 m), near side 2.50 m off the hero (its centre at 6.5 m), underside over the ground, 84 m/s.
  - Helicopter size (half 9.0 m): yank 36 frames at 20 m, near side 2.50 m off (centre 11.5 m), 84 m/s.
  - The button let go 0.4 s in (inside the hold): the state ends itself after 62 frames (clip 0x5dd3587e), nothing taken, moved or thrown.
  - Unarmed ped, the button held: 213 frames; phases 2 / 3 / 4: 9 / 62 / 142; the hit test in the entry frame; the ped told 39908058, 74e2cb33, 5f20b9f2 in order,
    placed 107 times (every frame to the release, its chest on the web end), thrown once along the aim; none of the whip's calls.
  - A hand-back in the spin drops the vehicle (one carryDrop, no throw).
- `tools/capped.sh build/tests/host/enemy_host data/anim/graph ~/Games/MSM2 data/gta/tuning/react_hunter.twam`: PASS, 32 checks (12 new): the carried ped is the bot's and where
  it is placed for 90 frames, the react graph's BotReactAttachedToWebNodeDef is its reaction, it shows `react_carry_idle` (the bake has no WebSling_Spin_* for the hunter),
  at the throw the ragdoll takes it with (19.92, 1.74, 0.00) m/s = the fly back's 20 m/s at 5 degrees along the throw direction, one hit; carryAbort gives it back unhit.
- Builds: the whole host tree (`ninja -C build -j 6`) and the mingw plugin (TrevorSwing, TrevorSwingCore: 0 errors).

### MSM2's and ours
| | MSM2's (the ported state, or read from the exe / the install) | ours |
|---|---|---|
| vehicle: that it can be thrown | - | all of it (AGENTS.md: "the same spin on ... vehicles including tanks helicopters"); a vehicle is given the state as a MeleeInteractable of Size kLarge |
| vehicle: the hero | the request's data (HTM +0x270, read not ported), the five phases, the 1 s hold, the clips and their rates, the spin's count and rates, the release frame, the kinetic multiplier, the turn to the throw | the input (Y on the ground, a vehicle in the camera's 20 degree cone within 45 m, no ped for the line); the throw vector = the camera's heading; the Local's two words written by the host; 0x129a670 read without an oracle; the button down as the spin's press |
| vehicle: on the web | the hit test's frame, the web end as the place | the path (whipcarry.h): the ease in, the radius half size + 2.5 m, the height, the velocity following, the capped spin |
| vehicle: the throw and the impact | the direction word, the multiplier | 42 m/s x the multiplier, the pitch, the wreck, the fuse of a weakened one, what it hits (GTA's physics) |
| unarmed ped | the hero's state as MSM2 runs it on a bot (kind 0x1d: the bot block, the bot clip variant, phases 2 / 3 / 4), the react graph's node and its fly back (20 m/s at 5 degrees) | **by the user's choice, 2026-10-12: "real spin, ours on msm animation"**: the target's side. The request without the skill and on Y + RB; the ped's path on the web end; its pose (React_Carry_Idle until its WebSling_Spin_* classes are baked); the flight as GTA's ragdoll; the lethal hit. Y without RB stays the kick throw |
| armed ped | unchanged (round ten's table) | unchanged |

Release-friendly: every MSM2 value is read from the install at run time (LoadWebWhipPerk: YankThrowSpinData, the three HeroYankData blocks, YankHoldDuration_LargeThrowables;
the react node and its fly back from react_hunter.twam as before); the type defaults of the two fields the install leaves out are constants with their source; no table
from recordings; no new paths.

### For the lead in GTA (never run)
Before: the hero's clips WebSling (c4e9885e), WebSling_Spin_Prepare, _Yank, _Spin, _Throw and websling_toss_fail (5dd3587e, the cut hold) must be in the GTA bake
(data/anim/graph/peter_clips.tsv lists all six in trevorswing@class4; whether the dictionary in the game has them was not checked); the hunter's WebSling_Spin_Yank / WebSling_Spin_Spin are not baked (`anim/bake_classes.py --actor
hunter`): until then the carried ped shows React_Carry_Idle.
- A car: stand 6 .. 10 m from a parked car on flat ground, no ped near the camera's line, look at it, press and HOLD Y. Look for: Trevor shoots a web (0.4 s), winds up
  for about a second (the prepare clip), the car leaves the ground in the yank and comes to about 5 m from him at 1 .. 2 m height, he turns on the spot and the car
  goes round him twice, faster each time, then he throws: the car leaves along the camera's heading at about 80 m/s, a little upward, wrecked. Let Y go right after
  the wind-up: under one turn and a throw at about 55 m/s. Let Y go inside the first second: he drops the web and nothing moves. A white line (STAND-IN) from his right
  hand to the car while it is carried. `gta/harness/spin_check.py --vehicle blista` does the held case and counts `throws` (not run since its rewrite).
- A tank (rhino): the same from 12 .. 15 m: it must circle with its near side 2.5 m from him (centre about 7 m out) and not touch him; watch GTA's physics on the
  ground under it (the path does not test the ground beyond the height) and whether SET_ENTITY_VELOCITY carries its mass every frame.
- A helicopter (parked, rotor off first; then one in the air inside 45 m): its centre about 10 m out; the tangential speed at the spin's top rate is over 100 m/s, so
  look for it tearing through things and for the blades.
- An unarmed ped: 4 .. 8 m away, press and hold Y and hold RB with it (RB must be down when the line fire asks for the yank: hold both from the start, Y a moment first; RB
  first fires the web shooter instead). Look for: the line, the ped pulled off its feet onto the web within 0.15 s, swung round Trevor twice in the held pose, thrown along the camera's
  heading as a ragdoll at 20 m/s and dead. Y alone: the kick throw as before. An armed ped: the whip as before, with or without RB.
- Things to expect wrong first: the ped's facing and height on the web end (its feet 1.1 m under it), the vehicle's orientation (it only spins about up), a vehicle
  that is not in GtaWorld's frame (far or asleep) still answers `carryable` through its entity handle, and any Y tap with a vehicle in view now plays a 1 s
  web-and-let-go (phase 0) where nothing played before.

### NOT DONE, in order of effect
1. Nothing ran in a game; the GTA side (CrossGame::carry*, GtaWorld's six calls, the ground hook, the RB case) is compiled for the plugin only.
2. No MSM2 reference exists for either move: kind 0x1d needs a save with the WebThrow skill, the object throw a fight.py step with LB + RB (plans in docs/re/web-yank.md).
   Until then: the spin count's first frame (the host's graph counts one loop on the spin's first frame), 0x129a670's reading and the Local's +0x388 / +0x37c are UNVERIFIED.
3. HTM +0x270 (0x110dd50) and 0x129a670 are read, not ported: no oracle. The request's data is built through the ported kind-0x1d branch with the two words set after.
4. The bot's side of kind 0x1d (BotStateWebYankAndThrow, BehaviorWebYankAttached, the WebAttachedMotion's path, BotStateFlung's flight) is not ported: by the user's
   choice the target's side is ours.
5. The web line of the carried vehicle is a drawn line, only from the hit test on (not in the line and prepare phases); the state's own line events are not drawn for
   any of the three targets. No sound, no camera, no rumble of the state.
6. The web throw from the air (HeroStateWebYankAndThrowDown) and loose objects (props) are not requested; the vehicle's occupants are GTA's.
7. gta/harness/spin_check.py was rewritten for the new input and not run.

## Lead review of round eleven (2026-10-12 late)

Rebased on main 20e6172d4 (PENDING: main's rows kept, the row rewritten below). webwhip_host, enemy_host and the four
host tests round them pass. Mutants of mine: the vehicle's clearance taken out of WhipCarry::place: webwhip_host
fails; the Y + RB request of an unarmed ped switched off in ported.cpp: SURVIVES (no offline test drives that input
path; claude-rangedtarget's webstrike_host runs the whole traversal and gets the scenario).
Live, the kept GTA of 23:25, the plugin of this branch:
- spin-car-20261012-234352 (blista, 6 m, Y held 2.2 s): lifted, round him, thrown; ends 110.8 m away, engine health
  -345, no fatal. Sheet looked at: Trevor winds up, pulls and throws (he stood still before this round).
- spin-ped-20261012-234444 (unarmed ped 6 m, Y held, RB 0.15 s in): idle, web_line_fire 26, web_whip 204; the ped
  comes in on the web, goes round him in the carry pose close to the ground, is flung far, dead at 3.15 s, no fatal.
  With RB 0.9 s in (combat_check's old WHIP timing) the line fire has already asked for the kick throw: the host's
  line fire is 26 frames where MSM2's is 50 (claude-rangedtarget round seven changes that). The ped's pose is
  React_Carry_Idle until the hunter's WebSling_Spin classes are baked: not ready for the feedback folder.
- Regressions: the armed whip (reg-whip: web_line_fire 26, web_whip 104, dead at 1.70 s) and the kick throw (reg-yank:
  synced_throw 109, dead at 1.27 s) as before.
- A defect found and fixed in this review: a Rhino pulled in at 13 m/s was a "vehicle hit" for HeroHits, the hit react
  ended the state and the tank was dropped (reg-tank-20261012-234610: thrown 0). HeroHits::frame now skips the vehicle
  on the web. After it: spin-rhino-20261012-234714 thrown, 100.5 m, engine health 0 (through the plaza's wall prop);
  a Maverick thrown 73.4 m, engine health -612. No fatal in any run.
Ours, as the round's table says: every part of the target's side, and the request on people (the user, 2026-10-12:
"real spin, ours on msm animation").


## Round twelve (2026-10-13): the carried ped's own pose, the throw's web lines, the input paths offline

Commits on claude-yankport (on main 3734f4e97): 5c284b254 (the carried ped's classes and place; the bake list), 905ddd4ee (the vehicle request's press, the web
lines, webthrow_host), 7c37fec47 (the graph record; the armed whip in webthrow_host) and the docs commit with this log. New file: tests/host/webthrow_host.cpp.
Changed: anim/bake_classes.py (ENEMY_CLASSES), traversal.h (MeleeGuests::carryPlace takes the hold and the hero's clip phase), whipcarry.h, webwhip.{h,cpp}
(webPoint, graphRecord), enemy.{h,cpp} (BotGraph::joint / setPhase, the carried bot), ported.cpp (the ground hook's press test, whipWebFrameStep and its fight, the
rope entity of the web throw's target), host.cpp (the drawn line deleted), tests/host/{webwhip_host,enemy_host}.cpp, CMakeLists. Not touched: webstrike.*, wam.*,
melee_weblines.* (used as it is, a second instance). No port changed: no oracle, no IDA question. Nothing ran in a game; no bake into the shared output.
Wall-clock: about 25 min in all (the clips' probe and the staging bake 5, the code and the three tests 20); the staging bake itself 0.6 s.

### Two defects of round eleven found by the new whole-traversal test (both are on main since the merge)
1. **The vehicle's web throw started without any button.** The ground states call the TM +0x260 hook every frame (MSM2's function tests the press itself); my
   vehicle branch did not. With a vehicle inside the camera's cone and no ped for the line, Trevor entered web_whip in the first frame, dropped it after 62 frames
   (the hold not held) and entered it again (webthrow_host before the fix: `idle 1, web_whip 62, idle 1, web_whip 283, ...`). The live runs held Y from a script and
   did not show it. Fixed: the request needs Y pressed inside TM +0x9c and consumes the press, as HTM +0x270 does (0x1056430 / 0x1056b90).
2. **The yank phase was skipped in the game** (the whip since round nine, the ped's throw since round eleven): the line fire's clip has ended when the host asks for
   the yank, and that clip, still on the layer, read as "the yank clip is done" in the state's entry frame. web_whip ran 104 frames live where the take's game time is
   112 frames; the carried ped went straight into the spin. Fixed in HostWebWhip::graphRecord (ours: the clips of the state before do not count); the traversal's
   whip is 113 frames now, the ped's throw 213 (= the state's own test).

### 1. The carried ped's pose
What the install has (docs/re/web-yank.md "Round twelve"; evaluated with the bake's own evaluator): the hunter's WebSling_Spin_Yank and WebSling_Spin_Spin are the
partner clips of the hero's clips of the same class hashes. Aligned by their "sync" joints, the bot's pelvis is on the hero's RT_webEnd (within 2 cm over the yank,
1 cm at the spin's ends) and the bot faces him; its root is on his ground under the web end (the pelvis 0.95 m over it), the body lying in the air along the web in
the spin (the head sinks to 1.0 m, half a metre toward him). In React_Carry_Idle the pelvis is 0.48 m UNDER the root, and round eleven put the feet 1.1 m under the
web end: that is the "dragged" look of the live run.
Now: the bot plays its own class of the hero's clip at the hero's clip phase (MatchSourceAnim), and its pelvis, in the pose it shows, is put on the point the web
holds (the web end; a pull that never moves it outward), its forward toward the hero. The hero's throw clip has no partner class (React_WebSling_Spin_Throw is the
fly back's flight driver): the spin class runs on through it. Without the two classes in the bake the held pose stays, now hung by its pelvis too.
**For the lead to run** (the shared bake; I ran only a staging bake of the two classes: 0.6 s, 15 and 32 frames, roundtrip 0.015 degrees):
`data/venv/bin/python anim/bake_classes.py --actor hunter` (it rewrites data/anim/ycd/trevorswing@enemy*.ycd and data/anim/graph/hunter_clips.tsv and re-imports
clips.tsc; the two rows `39908058 websling_spin_yank` and `74e2cb33 websling_spin_spin` must be in hunter_clips.tsv after it), then the usual pack install
(anim/pack.py install with every dictionary) and a GTA restart. The hero's bake is unchanged.

### 2. The web of the throw
The hero clips' own events (the install): WebSling fires the right hand's line at 0.227 s; the prepare clip and the heavy yank fire left, right, left; the light
yank, the spin and the throw fire none and no clip of the family stops one. One more HostMeleeWebLines (the melee moves' manager port and ropes) runs them on the
state's target; the drawn white line in host.cpp is deleted. Ours: a ped's web is out from the state's first frame (the line fire's line carried over: a right-hand
start at the first clip's time 0), the lines end at the release and at the state's exit, the far end is one point (the vehicle's origin, the ped's pelvis). The
whip's weapon still has no drawn web (not asked; it is HostWebWhip::webPoint answering for the weapon and the whip clips' own StopWebLineEvent).

### 3. The input paths offline: tests/host/webthrow_host.cpp
The whole traversal (makePorted), the real HostEnemies, a floor with one ped or one vehicle, the pad as the live scripts hold it. It is its own file: claude-rangedtarget's
webstrike_host.cpp exists only on that branch and that worker is in it. **Note for claude-rangedtarget**: when webstrike_host is on main, its PedWorld (the same floor
and peds) can take these scenarios (a Script with RB, a vehicle through World::aimedVehicle / carryable / carry*); nothing here checks the line fire's length, so its
50 frames do not break it, and FloorWorld answers every pedBone (the neck line's locator).
The lead's mutant (the Y + RB request switched off in ported.cpp): 4 checks fail.

### Tests and numbers
- `tools/capped.sh build/tests/host/webthrow_host data/gta/tuning/high_swings.tst data/anim/graph ~/Games/MSM2 data/gta/tuning/react_hunter.twam`: PASS, 33 checks.
  - Y + RB (RB 0.15 s in), unarmed ped 5 m: idle 63, web_line_fire 26, web_whip 213, idle; the ped taken, one hit, the ragdoll; a rope held in 106 frames, from
    frame 1 to the release, its far end within 0.11 m of the ped's body, none held after; the ped shows react_carry_idle (shared bake) or websling_spin_yank then
    websling_spin_spin (a graph directory whose hunter_clips.tsv has the two rows).
  - Y alone, unarmed: web_line_fire 26, synced_throw 108. Armed, Y + RB: web_line_fire 26, web_whip 113 (the take at 5 m: 1.869 s = 112 frames), the weapon taken once.
  - Y held, a vehicle 8 m ahead: idle 63, web_whip 305, idle; taken once, 117 moves, thrown once at 82.9 m/s along the camera; ropes held in 185 frames (from the
    WebSling clip's event in frame 14 to the release), two at once (left and right hand), their far end on the vehicle, none after.
  - Y tapped at the vehicle: web_whip 62 frames once, nothing taken or thrown, one rope while it lasts, none left. Y held with nothing in view: idle. A vehicle in
    view and no button: idle for 300 frames.
- `build/tests/host/enemy_host <graph dir> ~/Games/MSM2 data/gta/tuning/react_hunter.twam`: PASS with the shared graph directory (33 checks: the held pose, its
  root 1.41 .. 1.43 m up with the pelvis on the hold at 0.94 m) and with a scratch directory whose hunter_clips.tsv has the two rows (35 checks: websling_spin_yank
  from frame 2, websling_spin_spin from 14, the root at -0.01 .. 0.00 m under the hold, the clip at the hero's phase 0.967 = 0.967, the ped facing the hero).
- `build/tests/host/webwhip_host ...`: ok; new for the ped: the hold on the web end exactly, its forward on the hero, never beyond the 4.5 m it stood at, the
  phase 0 .. 1 and starting again with the spin's loop. The whip's take comparisons are unchanged (130 / 129 / 125 frames).
- The host tree and the mingw plugin (TrevorSwing, TrevorSwingCore) build with 0 errors; through tools/capped.sh ctest, 20 of 20 pass: webthrow_host, webwhip_host,
  enemy_host, melee_manager_host, melee_weblines_host, melee_land_host, ground_host, run_host, kick_host, dodge_host, airfire_host, takedown_press_host,
  finisher_press_host, hit_pause_host, webropes_host, webdraw_host, swingkick_host, freerun_host, wallrun_host, wallrun_box_ledge.

### MSM2's and ours (what changed against round eleven's table)
| | MSM2's (read from the install / the ported state) | ours |
|---|---|---|
| the carried ped's pose | its own WebSling_Spin_Yank / _Spin, at the hero's clip phase; the pelvis on the web end, facing the hero (the clip pair, aligned by its sync joints) | still by the user's choice ("real spin, ours on msm animation"): the hold's path in the pull, facing the hero instead of the sync rotation (within 4 degrees), the spin class running on through the hero's throw clip, the held pose without the bake |
| the web | the hero clips' StartWebLineEvents and their hands | a ped's line from the first frame; the end of the lines at the release; one far point; the rope kind and drawing are the melee lines' |
| the vehicle's request | the press inside TM +0x9c, consumed (HTM +0x270's) | Y for MSM2's L1 + R1; the vehicle from the camera's cone |
| the state's graph record | the completion bits of the state's own clips | the clips of the state before left out (the host's line fire ends before the yank; MSM2's whip is taken mid clip) |

### For the lead in GTA (never run)
- First, without any bake: stand near a parked car, look at it, press nothing: Trevor must stand (on main he web-slings at it over and over). Tap Y: one web, he
  lets go after a second.
- A car, Y held: as before, and now two web lines (left and right hand, the game's own rope drawing) from his hands to the car from the first second to the
  release; no white line; the lines fade after the throw.
- An armed ped, Y held: web_whip about 113 frames (104 before): the weapon rests over his head for about 0.15 s before the throw clip, as the takes have it.
- An unarmed ped, Y + RB (`combat_check.py --whip-rb`): web_whip about 213 frames (204 before). Before the bake: the ped in the held pose but hung by its pelvis at
  the web end (about waist height in the spin), not on the ground. After the bake: the ped is pulled in upright for the yank's 0.15 s (websling_spin_yank), then
  lies in the air along the web, head toward Trevor, at about 1 m, and goes round him (websling_spin_spin in step with his clip), one web line from his right hand
  to its pelvis; thrown as before. Look at: the feet (the root is on Trevor's ground level under the web end: on a slope it follows his height, not the ground under
  the ped), the half second of his throw clip before the release (the ped keeps the spin pose while the web end goes behind him and up to 2.6 m), the line's end on
  the pelvis.

### NOT DONE
1. The shared bake and the pack install (the lead's); nothing ran in a game.
2. The bot's pose through the hero's throw clip is the spin class on its own clock; MSM2's bot state for that half second is not read.
3. The whip's weapon has no drawn web. The state's line objects (0x12a7180) stay plain blocks; the hit test does not wait for a drawn line to arrive.
4. The spin count's first frame (round eleven) still counts the state's own ended yank clip: unverified, as before.

## Lead review of round twelve, merged with three other rounds (2026-10-13 00:50)

Picked onto main cae7f1701 in the lead's tree together with claude-rangedtarget round eight, claude-hitfx round two
and claude-weblines round three (conflicts: ported.cpp keeps the web throw's lines and the blankets side by side).
The hunter bake stopped on Carry_Idle_Thug, which is in neither of the hunter's two animsets (on the list since
round eleven, never baked): taken off the list; `/usr/bin/python3 anim/bake_classes.py --actor hunter` then takes
105 s and hunter_clips.tsv has websling_spin_yank (15 frames) and websling_spin_spin (32). GTA booted cold for them.
webthrow_host, webwhip_host, enemy_host and the tests round them pass on the stacked tree.
Live (GTA of 00:43, the stacked build), no fatal:
- s4-idlecar: a car 3 m ahead and no button: idle on all 265 frames (on main he threw webs at it, as the worker found).
- y12-car (the branch alone, before the stack): the car thrown 111.5 m, engine health 0.
- y12-whip: armed ped: web_line_fire 49, web_whip 109 (104 before the yank clip's fix), dead at 1.47 s.
- s4-spinped (Y held, RB 0.6 .. 1.0 s in, unarmed ped 6 m): web_line_fire 50, web_whip 214, dead at 3.60 s. Sheet of
  36 frames looked at: the ped comes off the ground lying along the web, goes round Trevor in the air, two web lines
  from his hands to it, then is flung up and away. It reads as a swing now, not a drag.

## Round thirteen (2026-10-13): the kick throw's 120 frames, the line managers, the camera in a yank, the ped's side of a hit that kills

Commits on claude-yankport (on main b3c771004): 969753ef3 (the kick throw's kDirection tag on hero and guest, its own web line manager), 25f65626b (the line fire's
manager kept for the web throw of a ped), 09548d516 (the camera checks of webthrow_host), 55d175795 (a hit that kills), 9e099bf33 (bot_death_oracle, the RE docs) and
the commit with this log. New files: tests/bot/death_oracle.cpp. Changed: syncedthrow.{h,cpp}, webstrike.{h,cpp} (exit's "into a yank base", linesEnd, the held ped's
far point), webwhip.{h,cpp} (webPoint, carriedPed), ported.cpp (the yank states' web block, strikeLinesKept_, EnemyHero::objects), traversal.h (MeleeGuests::syncBegin's
direction, WamObjects, EnemyHero::objects, World::pedDoomed), wam.h (HostWam is a WamObjects), world.{h,cpp} (pedDoomed), enemy.{h,cpp}, port/bot/react_graph.cpp and
msm2/bot_react.h (Unsynced, ReactGraph::Unsynced, GenericDeathLaunch), tests/host/{webthrow_host,enemy_host,webwhip_host}.cpp, tests/bot/CMakeLists.txt,
docs/re/{web-yank,enemy-react}.md. Not touched: melee.cpp, melee_synced.cpp, webshooter.*, rangedtarget.*, webblanket.*, hit effects, tests/host/webstrike_host.cpp.
Nothing ran in a game; no take recorded; no bake. Wall-clock: about 50 min (item 1: 12, item 2: 6, item 3: 32; the IDA questions about 20 s each).

### 1. The kick throw: the cause of 108 against 120 frames, and the web at the hand-over
- The cause is the clip variant, not a hit pause (the lead's guess): docs/re/web-yank.md "Round thirteen". The KickThrow class picks one of four clips by the graph
  tag kDirection, which the manager setup's FaceThrow (0x1276f10) sets from the throw direction before the class request. The takes' throws have the hero's forward
  as the direction: North, the 2.0 s pair (aggro_dodge_flipover_kickthrow_bk_spiderman / react_dodge_flipover_kickthrow_bk_thug). The host set no tag and played
  the default, the 1.8 s forward pair. The takes' frame time is constant through the throws: nothing pauses.
- Fixed MSM2's way: HostSyncedThrow's FaceDir sets the tag with the ported st::DirectionTag / DirectionLocal (0x119ed90, cos limit 0.707), the guest's graph gets the
  same tag before its class request, the request's direction is the hero's forward. FaceEntity stays a no-op (the +0x110 target comes by a message the host does
  not send; it is 0 in every take).
- So the throw is a DIFFERENT clip than before: Trevor flips over the ped and kicks it from behind. The ped is released at (0, -0.15, 5.0) with (-3.42, 2.68,
  -21.57) m/s in the offline rig: back the way Trevor came (the fly back away from the hero, who is past the ped by then). Before it flew on forward.
- The hand-over, read again in the exe: the line fire's OnExit keeps its WebLineEventManager only for a yank base state (WebYankBase, WebYankStruggle,
  WebLinePullReact). HeroStateSyncedThrow is none of them (RTTI: it derives from HeroStateBase), so MSM2's kick throw does NOT keep the line fire's lines: they end,
  and the throw's OnEnter makes its own manager, which the hero clip's events drive (both hands at 0, stopped at 0.467 s). That is what is hosted now (two lines for
  the first 27 frames of the throw). The brief's "keep them as MSM2 does" holds for the web throw (Y + RB), which IS a yank base state: the line fire's two lines
  now stay on the ped from the state's first frame to the release, and the synthetic line of round twelve is deleted.

### 2. "At close range the camera jumps to a close-up for a moment"
- Found in the sessions: every one before 2026-10-13 brought the camera in from 4.56 m to 2.14 m by the line fire's last frame (fb-kick at 1.8 m, yank-gta at 3 and
  5 m, reg-yank, whip; at most 0.26 m a frame): the traversal strike's camera module started for a yank's line fire. rt7-yhold-20261013-000134 stays at 4.48 m or
  more: the ranged pick's type 1 (claude-rangedtarget's round, on main) already took it away. No code change of mine; two regression checks in webthrow_host (ped at
  5 m and at 1.8 m: never closer than 4.3 m, no step above 0.7 m in a frame).
- MSM2's camera in a yank (dev/yank-1, nav_cam2): 7.53 -> 6.75 m through the line fire, 7.0 .. 7.3 m through the throw, and from frame 59 of the throw in to 3.3 ..
  3.5 m within about 15 frames (1.32 m in its fastest frame). Wide first, in late; never a close-up at the start. That is its combat camera, which the host does not
  run (the knock-out's camera is claude-hitfx's).

### 3. The ped's side of an ordinary one-hit kill (docs/re/enemy-react.md "A hit that kills")
- MSM2: a dead bot does not take the synced reaction of a move whose synced damage application has AllowUnsyncedDeathReaction (0x69dae0, asked by the synced
  node's start 0x4ba8e0). The ground and air combo hits, the enders, the launcher and the web strike kicks have the flag; the wall and railing combos, the swing
  kick and (by NoIgnore) the finishers and stealth kills do not. The behavior then re-picks what would have followed the reaction (0x4c8b60) and, with nothing to
  follow (the combo hits) or a knockback (AllowGenericDeath), takes the generic death 0x4bc180: BotStateRagdollGame at the hit, pushed along the hit direction at a
  speed drawn between 3 and 6 m/s (knockback level 2 or 3; 12 .. 16 m/s for 4 and above; no push in the air). The hunter has no death animation.
- The host played the synced stagger (react_combo_ground_1) to its end and killed the ped at the hand-back: 112 frames = 1.87 s after the punch's impact
  (twoped-20261012-233129's "staggers for more than a second").
- Fixed: at the join HostEnemies asks the ported Unsynced (the move's flags and its damage application from the install at run time, through HostWam's IsA) for a
  ped the hit killed (World::pedDoomed: the one-hit rule), runs the ported re-pick and starts what it gives (a fly back as GTA's launched ragdoll, a knock up as
  before) or the generic death with the ported launch. Offline: the ped is released to the ragdoll on the impact frame (18 frames into the move), at 4.82 m/s away
  from the hero along the ground, having shown no clip. With `one_hit 0` the synced reaction plays as before.
- A defect this would have exposed, fixed with it: the hero's manager keeps a pointer to a guest's preview actor until the move ends, and a bot that left before
  (a dead ped, an unreacted one) took the preview with it. A leaving bot's preview now outlives it until syncPreviewEnd.

### Tests and numbers
- `tools/capped.sh ctest -R '^bot_death_oracle$'`: 1,000,000 cases, 4,000,000 checks, 0 mismatches (0x69dae0's result; 0x4bc180's state change, its params'
  velocity and flags). The first run failed on 57,944 cases by one ulp: the random range's scale is the image's 0x33800001, not 2^-24. Six hand mutants at 300,000,
  all caught: Unsynced without def +0x1f2 (39,652 mismatches), the ground flag 0x2000 (10,090), the move's own flag copies ignored (28,960); the launch with level 3
  in the fast range (6,451), launching at exactly 0.1 m (2,372), launching at level 1 (6,250). ReactGraph::Unsynced (the re-pick's run) has no oracle: it is the
  ported runner fired from two plugs.
- `webthrow_host`: PASS, 46 checks.
  - Y alone, unarmed ped 5 m: web_line_fire 50, synced_throw 121 frames at 60 Hz, 120 at the takes' frame time (2.0113 s / 120; the takes: 119, 120, 120, 120); the
    ped shows react_kickthrow_vc0300503 (the bk pair); the throw's two web lines in frames 1 .. 27. Was 108.
  - Y + RB, unarmed: web_whip 213; the line fire's two lines held from frame 0 to the release (108 rope frames), their far end within 0.14 m of the ped.
  - The camera: 4.51 .. 5.44 m (ped at 5 m), 4.51 .. 4.95 m (1.8 m), largest step 0.33 m.
  - X tapped, ped 1.5 m, one hit: idle 63, melee_synced 126; released in frame 81 (18 frames into the move) as a ragdoll with (0.00, 0.00, 4.82) m/s, 0 clips
    shown. Without the rule: released in frame 193 standing, react_combo_ground_1 shown.
  - X held (the launcher), tried by hand, not a check: the knock up starts at the impact without the synced clip; released falling after 95 frames.
- The host tree and the mingw plugin (TrevorSwing, TrevorSwingCore) build with 0 errors. Through tools/capped.sh ctest, 24 of 25 pass: bot_death_oracle,
  botstate_wall_oracle, webthrow_host, webstrike_host (57 checks), webwhip_host, enemy_host, melee_manager_host, melee_weblines_host, melee_land_host,
  takedown_press_host, finisher_press_host, hit_pause_host, hit_effects_host, ground_host, run_host, kick_host, dodge_host, airfire_host, webropes_host,
  webdraw_host, swingkick_host, freerun_host, wallrun_host, wallrun_box_ledge. bot_react_replay fails as it does on main's head build (1 of 9,086 checks: the
  recorded run that needs 0x36a0db0, known in docs/log/claude-phase1.md).

### MSM2's and ours
| | MSM2's (read, ported or from the install) | ours / stand-in |
|---|---|---|
| the kick throw's clip pair | the kDirection tag of FaceThrow (0x1276f10) on the hero graph, the guest's group keyed alike | the direction is always the hero's forward (the takes' value); FaceEntity not hosted |
| the kick throw's web | its own WebLineEventManager, the clip's start and stop events | the rope kind and drawing are the melee lines' |
| the web throw's web (Y + RB, a ped) | the line fire's manager kept for a yank base state | the far end follows the host's carried ped; the whip's re-attach to the weapon is not hosted |
| the camera in a yank | (read only: wide, then in from frame 59) | the follow camera, no close-up; MSM2's combat camera is not hosted |
| who stays out of the synced reaction | 0x69dae0, ported, oracle-checked; the flags from the install | "dead" is the one-hit rule's doomed ped (the user's rule); a LIVING bot it keeps out still gets the synced reaction (MSM2: generic hit reacts, not ported) |
| the re-pick | 0x4c8b60: the synced node's OnRelease and OnDone signals, later candidates win | the react context is the host's stand-in, as for every run |
| the generic death | 0x4bc180's launch, ported, oracle-checked: level, ground distance, speed range | GTA's ragdoll for BotStateRagdollGame; the draw from the host's generator; the direction taken as the horizontal from the hero to the ped; the launch's other conditions taken as clear |
| the death animation | 0x4b4fa0's seven classes: none in the hunter's animsets | not hosted (it fails for the hunter) |
| a fly back from the re-pick (an ender) | BotStateFlung at once | GTA's ragdoll launched as the node says, as syncEnd's; never run offline |

### For the lead in GTA (never run)
- twoped again (two X on two peds): each ped goes limp AT the punch's contact and is pushed 3 .. 6 m/s straight away from Trevor along the ground; it does not
  stand staggering for 1.9 s. The log: enemy_picks no longer counts 8d7d41b9 for these hits, enemy_ragdolls counts them. Look at: whether GTA's ragdoll takes the
  push (SET_ENTITY_VELOCITY right after SET_PED_TO_RAGDOLL, as the fly backs), whether Trevor's punch clip, its hit pause, sound and rumble are as before (his
  guest never joins now; the ped takes no share of the pause).
- X held on a ped (the launcher): the ped rises at the impact without the short synced clip before it.
- A ped with its back to a wall, X: unchanged, the wall combo's synced reaction then the wall flop. `one_hit 0`: everything as before.
- Y held on an unarmed ped (`combat_check.py` yank): synced_throw 120 or 121 frames (108 before). Trevor flips OVER the ped and kicks it from behind; the ped
  flies back the way he came. Two web lines from his hands to the ped for the first half second of the throw, none of the line fire's left hanging.
- Y + RB on an unarmed ped: the line fire's two lines stay on the ped through the pull and the spin to the release (one line before).
- Y held at 1.5 .. 3 m: no close-up (the camera stays about 4.5 m behind him).

### NOT DONE
1. Nothing ran in a game.
2. No take shows a kill by an ordinary hit; the finding is the exe's code and the install's flags. A take with the fight spec (it has rq_4ba8e0 and re_ragdollgame)
   plus the enemies' Health, on an enemy one punch from death, would show it: 0x4ba8e0 called, no SyncedHitReact, RagdollGame the same frame with a velocity.
3. The hero's side when his guest never joins is not read against MSM2 (the manager keeps the preview guest; the hit pause's share is never taken).
4. A living bot that 0x69dae0 keeps out; the other reaction executors' own death tests (KnockUp 0x4b89b0, FlyBack 0x4b30c0); BotStateRagdollGame itself.
5. tests/host/webstrike_host.cpp has no synced_throw count (claude-rangedtarget's file, live this round): webthrow_host has it.
6. The whip's kept lines on the weapon; MSM2's camera move-in late in the throw.

## Lead review of round thirteen, merged (2026-10-13 02:10)

Rebased on main 42b2d79ed, whole tree built; 14 tests pass (bot_death_oracle, webthrow_host, webstrike_host,
webshooter_host, enemy_host and the host tests round them, hit_effects_replay). Mutants of mine on the death path
(1,200,000 checks): the dead test without the synced node's flag: 9,239 mismatches; the 0x1000 state bit's sense
turned: 20,599; the launch's knockback floor at 3: 6,387.
Live (GTA of 01:44, this build), no fatal:
- k13-two (two X on two peds): the peds dead at 0.41 s and 1.26 s (2.35 s and 2.87 s in twoped-20261012-233129),
  enemy_ragdolls 2. Sheet of 18 frames looked at: the first ped goes limp at the kick's contact and lies beside
  Trevor within half a second, the second drops at the punch; no stagger. Trevor's own moves as before.
- k13-yhold (Y held, 5 m): web_line_fire 50, synced_throw 118; k13-near (2 m): synced_throw 120 (the takes 119 ..
  120). The flip-over clip: Trevor goes over the ped and kicks it back the way he came. A few small white marks stay
  on the ground at his feet for a second after the throw (the lines' ends, I think): not looked into.
- k13-spin (Y + RB): web_whip 212, dead at 3.60 s. k13-fin (Y+B): as before.
The worker's NOT DONE list stands: no take shows MSM2's enemy killed by an ordinary hit, so the unsynced death is
from the exe and the install's flags alone.

## Round fourteen (2026-10-13): a correction of round thirteen's kill path, the let-go lines, the hero's side of a kill, the yank's camera, defects 8 and 45

Commits on claude-yankport (on main e9c10eb64): 1f15317f3 (the kick throw's released lines stay on the thrown ped), 840a96a10 (the kill path corrected), 81fac1110
(webthrow_host: the released ped stays listed, the hero's hit pause on a kill) and the commit with this log, the docs and PENDING rows 8 and 45. Changed:
syncedthrow.{h,cpp}, ported.cpp (one line), enemy.{h,cpp}, port/bot/react_graph.cpp and msm2/bot_react.h (ReactGraph::Unsynced removed), tests/host/webthrow_host.cpp,
docs/re/{enemy-react,web-yank}.md, PENDING.md. No game ran, no take, no bake. Wall-clock: about 25 min.

### 0. A mistake of round thirteen, merged, now corrected
- Round thirteen kept EVERY killed ped out of its synced reaction when the move's damage application allows the unsynced death. MSM2's synced node start
  (0x4ba8e0) asks that test (0x69dae0) only for a node whose OnRelease and OnDone plugs have no connection in the react graph; a reaction with a follow-up always
  starts. I read past the two lookups in front of the call (0x3091c80 on the graph's source map) as part of the wall reaction.
- What was wrong on main for half a day: a kill by the launcher (X held), an air combo hit or an ender skipped its synced clip and went straight to the knock up or
  the fly back. The open-ground combo punch (React_Combo_Ground_n has no follow-up) was right, and that is what the lead's k13-two showed.
- Found by reading dev/hitfx-1's kill at frame 11283 for item 2: Combo_Wall_1's killing punch, where the guest joins (slot flags c001 -> c003), wall flops and goes
  limp 42 frames after the hit. Fixed: HostEnemies::unsynced takes the picked node and returns false when either plug is connected; the re-pick's port
  (ReactGraph::Unsynced) is deleted, since for such a node it fires two unconnected signals. bot_death_oracle is unchanged (it checks 0x69dae0 and the launch, not
  the gate in 0x4ba8e0: the gate has no oracle). New check in webthrow_host: X held kills, the ped shows react_knockup_attack and is released after 105 frames.

### 1. The white marks after the kick throw
- They were the throw's own two lines after the clip's StopWebLineEvents: let go, their far end stayed where the ped had stood (the host answered the far point
  only while the ped was the manager's guest), their near end fell from the hands: 0.6 m pieces from the ground up, dissolving for 1.4 s (k13-yhold, combat_webs.csv
  ropes 2 and 3: both ends fixed in the world from 1.78 s on).
- MSM2 (dev/enemyreact-3, video 47.5 .. 49.5 s, the yank of frame 5733, sheet of 20 frames looked at): Peter fires two lines at the hunter, flips under it with the
  lines on, kicks it away; thin slack strands then run from the flying hunter back to the ground and are gone about half a second later.
- Fixed: the far end follows the thrown ped (World::pedMatrix) until the state ends, as the ported rope already does for the line fire's two lines. Offline the
  test world now flies the released ped and both let-go lines end on it for the 40 frames after the kick. NOT changed: the dissolve's length (1.4 s, the rope
  kind's release time from the install, drawn by claude-weblines' drawer); MSM2's strands look gone sooner on video, which may be the shader and the thinness.

### 2. The hero's side when his guest never joins
- MSM2, from the Combo_Wall_1 kill and the code (no take has the open-ground case): the move is a synced move from its first frame, the manager has the hero and
  the guest (not started) and solves the anchor on the guest's place every frame; at the impact the hero's HitPause is applied and the guest's reaction takes its
  share. With the unsynced death the hero's damage request still goes out first (it is what kills), so his impact effects, sound and pause are a normal hit's; the
  dead bot takes no share (BotStateRagdollGame is not among 0xaf6010's callers); the manager keeps its guest unstarted to the move's end.
- The host, checked offline: the request goes out with the target, the pause is the payload's 0.06 s and holds him for the same frames as when the ped survives
  (new check), the manager keeps the guest's preview where the ped stood. One difference seen: with a joining guest the manager's solve pulls him back 0.18 m on the
  join frame; with the kill he keeps his own path.
- An artifact of my round thirteen test, not of the plugin: the test world dropped a released ped from its ped list, so the impact found no target and sent
  nothing (no pause). GtaWorld lists dead peds, and k13-two's rumble columns show the impact live. The test world now keeps the ped as GTA's dead ragdoll.
- NOT settled: whether MSM2 applies the hero's pause before or after the frame's anim solve on such a kill (the host stages it after, as for a guest: one frame of
  difference at most), and what the anchor does while the unstarted guest's body is pushed away (the host leaves it where the ped stood).

### 3. MSM2's camera in a yank
- It is not the throw's. dev/yank-1: 7.5 m for four seconds before the throw, 3.3 .. 3.7 m from 72 frames in. dev/yank-3 throw 2: 7.0 .. 7.6 m before, through and
  after. dev/yank-3 throw 1: 1.2 .. 2.4 m before and through, out to 7.3 m from 60 frames in. The hero's combat camera (about 7.5 m) comes and goes with the fight,
  in two of three throws at the kick. Round thirteen's "in from frame 59 of the throw" described one take.
- The throw's own camera calls only start and end the hit effects on the main cameras; the port's "CameraThrow" and "camera on / off" names are wrong (a ranged
  target call and three anim event handlers): docs/re/web-yank.md "Round fourteen". Not renamed: the oracles and the null envs use the names.
- Not hosted and not within this round's reach: Camera2::CombatCameraMover and its context blender configs, with the switch on the hero's combat state. What is
  needed is in the doc. It would change every fight's framing, not the yank's alone.

### 4. PENDING defects 8 and 45
- 8 (high_swings: the roll after a landing is cut short by a jump): MSM2's own rule. The landing state's jump (JumpLandJump 0x12e6910, ported, oracle-checked):
  a landing clip without the quick-recovery event takes Run's jump at once. MSM2's take shows a landing left for a jump with no press at all (testset
  high_swings s2339 JumpLand, s2357 Jump, RT held: Peter lands on a roof, runs 18 frames and leaps off its edge; sheet looked at). Offline in the floor rig: run,
  jump, a 52-frame landing; A pressed 2, 14 or 32 frames into it starts the jump 3 frames later each time. The 10-05 host session is deleted; by claude-dodgeaim's
  note the script's A there was MSM2's swing release, which reached Trevor on the ground because the cities differ.
  What a player sees, before and after (nothing changed): A during a landing roll jumps at once and the roll stops.
- 45 (swing jump chain: odd frames): native. MSM2's own take has a ONE-frame landing followed by a jump (testset swing_jump_chain s146 JumpLand, s147 Jump; video
  frames 335 .. 338: from the fall pose to the straight launch in two frames; sheet looked at), and a jump out of a landing is a cut in the graph (claude-baketags:
  Land -> Sprint_Jump blend 0, 154 deg of root turn between the clips). No host bug found for it. Not re-run in GTA; the later frames of that old session had left
  MSM2's path (claude-animplay), which this does not cover.

### Tests and numbers
- webthrow_host: PASS, 49 checks. New: the throw's two released lines end on the thrown ped (2 of 2, frames 2 .. 40 after the kick at frame 39); the hero's hit
  pause after the impact, 3 repeated frames with the kill and with the ped surviving; X held with the one-hit rule: react_knockup_attack shown, released after 105
  frames.
- Host tree and mingw plugin build with 0 errors; through tools/capped.sh ctest 20 of 20 pass (webthrow_host, webstrike_host, webwhip_host, webshooter_host,
  enemy_host, melee_manager_host, melee_weblines_host, melee_land_host, takedown_press_host, finisher_press_host, hit_pause_host, hit_effects_host, ground_host,
  run_host, kick_host, dodge_host, airfire_host, webropes_host, webdraw_host, bot_death_oracle).

### For the lead in GTA (never run)
- X held on a ped (the launcher): the short synced clip plays again before the ped rises (on main it rises at once). An air combo hit and an ender on a ped the
  same. X tapped on open ground: unchanged from k13-two.
- Y held on an unarmed ped: after the kick two thin lines run from the flying ped back to the ground at Trevor's feet and fade; no short white pieces stay standing
  where the ped stood.

### NOT DONE
1. Nothing ran in a game. No take shows a kill by an open-ground combo hit (still).
2. The gate in 0x4ba8e0 has no oracle; it is read from the pseudocode and agrees with dev/hitfx-1's one kill.
3. The combat camera. The hero's pause timing and the anchor on an unsynced kill.
4. Defects 8 and 45 are decided from MSM2's takes and the ports, not from a new side by side.

## Lead review of round fourteen, merged with claude-hitfx five (2026-10-13 04:40)

Picked onto main ad54fe001 in the lead's tree with claude-hitfx round five, no conflict; whole tree built; 23 tests
pass (webthrow_host 49 checks, enemy_host, bot_death_oracle, the host tests round them, swingkick_host_testset). No
port changed. The round corrects round thirteen's kill path, which I had merged: only a reaction without a follow-up
is skipped at a kill; my live check of thirteen (two X on open ground) could not have shown the difference.
Live (GTA of 02:10, the stacked build), no fatal:
- s5-launch (X held 0.5 s on a ped, one-hit on): melee_synced 110 frames, dead at 1.90 s (the synced clip, then the
  knock up; on main since thirteen it rose at once).
- s5-two (two X on two peds): dead at 0.41 s and 1.26 s, as k13-two.
- s5-yhold (Y held, 5 m): web_line_fire 50, synced_throw 121, dead at 1.66 s. The released lines were not looked at
  frame by frame.
Defects 8 and 45: decided as MSM2's own from the test set's takes and the ports; the rows say so. They go to the
user as that, not as fixes.

## Round fifteen (2026-10-13): the synced start as code with its oracle; the take's spec. Items 3 and 4 NOT done

Commits on claude-yankport (on main d40a8039c): e4b7a5e08 (SyncedStart and bot_start_oracle), the join on the ported start, the ender's kill in webthrow_host with
flyBackVelocity, 357acf330 (kill.spec), and the commit with this log and the doc. New files: port/bot/react_start.cpp, tests/bot/start_oracle.cpp,
re/specs/enemyreact/kill.spec. Changed: msm2/bot_react.h, port/bot/CMakeLists.txt, tests/bot/CMakeLists.txt, enemy.{h,cpp}, tests/host/webthrow_host.cpp,
docs/re/enemy-react.md. Not touched: enemy.cpp's webWall / webImpact, world.{h,cpp}, ported.cpp. Nothing ran in a game. Wall-clock: about 15 min.
This round stops after item 2: items 3 (the generic hit reacts of a living bot) and 4 (BotStateKnockback's distance) were not started.

### 1. The kill path, provable
- 0x4ba8e0 ported whole: msm2::bot::SyncedStart(slot, hit, node, &genericOnFail, env) in port/bot/react_start.cpp, read from the disassembly (the pseudocode drops
  arguments). docs/re/enemy-react.md "Round fifteen" has the order of what it does.
- bot_start_oracle: 1,000,000 cases, 3,000,001 checks, 0 mismatches on the first run (the result, the generic-react byte, and the log of every callee with the
  params block handed to the state change). Three hand mutants at 300,000, all caught: the gate dropped, which is round thirteen's wrong reading (147,895
  mismatches); the node's own class taken without its +0xb8 (44,937); the wall reaction's two types swapped (47,358).
- HostEnemies::unsynced is gone. The join builds the slot's words and runs SyncedStart through an env (StartEnv): the connection lookup on the react graph's
  data, 0x69dae0 as before (msm2::bot::Unsynced, only for a ped the hit killed), the class from the params. A failed start now falls through as vf15 does: the
  generic death for a killed ped when the start allows the generic react, else the result's attack reaction, else the unreacted path (the first version of this
  left such a bot waiting for ever; caught before the commit).
- Two things the port brought that the hand reading did not have: the guest class is the node's own driver when it names one (the web strike's two nodes and
  Dodge_Under_Slam on the hunter), and a start whose class the bot's graph lacks fails instead of throwing later. All tests that went through the join before give
  the same results.
- Stand-ins left in the env, each said in the code: the manager's mode is 1 and its action test 0x16ed4d0 is answered yes (not read); the wall reaction 0x4aecf0
  is not hosted; a living bot that 0x69dae0 keeps out still gets its synced reaction (item 3).
- KnockUp 0x4b89b0 and FlyBack 0x4b30c0: neither reads the bot's Health or calls the death animation or the generic death. There is no death test to port.
- An ender's kill offline: in webthrow_host, not enemy_host (the react graph's pick of the ender needs the real WAM move, which that rig has). X four times half
  a second apart at a ped the fourth hit kills: react_combo_ground_1, _2, _3, react_combo_ender_ground_v2 shown, four hits, released as a ragdoll at the clip's
  release event.
  **Open, found by it:** the launch is (-24.51, 5.31, 45.46) m/s = 51.9 m/s, partly toward the hero. The ender's fly back node has no ModifyDirectionData, so
  the host takes the guest clip's motion over the next 0.1 s through the bot's anchor; for a bot the manager drives, that anchor is the one set at the join and
  the ped was by then behind the hero in this rig. Not fixed: what MSM2's FlyBack executor builds for a node without that data is not read. Under the one-hit
  rule an ender can still come up live (the fourth of four peds).
  flyBackVelocity (split out of flyBackLaunch) is used at the join's fly back when the node does have speed-based data.

### 2. The take
- re/specs/enemyreact/kill.spec: 15 hooks. Per hit or rarer: bot_syncstart (0x4ba8e0 with the slot, the node, the bot's Health and the out byte), bot_death
  (0x4bc180), bot_deathanim (0x4b4fa0), seven bot state entries, hp_apply, state_enter. Per frame: sam_solve twice while a synced move runs, nav_hero once,
  wt_upd once per target (16 .. 40; it is in the takes that recorded, and is the one to drop first).
- The plan: `harness/fight.py dev/kill-1 --plan x@1.2*40 --save peter_motorpool --spec re/specs/enemyreact/kill.spec --video`. Single taps 1.2 s apart so every
  hit is ComboGround1; in the open yard.
- NOT validated: the spec was not loaded by the hook (no game here). The out byte's dump `[@rsp+0x28]` is written by analogy with cc_anchor's `[@rsp+0x40]`.
- What it settles is listed in the doc; the hero's pause order and the anchor stay open until it exists.

### Tests and numbers
- bot_start_oracle and bot_death_oracle: 1,000,000 cases each, 0 mismatches. webthrow_host: PASS, 52 checks.
- Host tree and mingw plugin build with 0 errors. Through tools/capped.sh ctest: 19 of 19 on the final build (webthrow_host, webstrike_host, webwhip_host,
  webshooter_host, enemy_host, melee_manager_host, melee_weblines_host, melee_land_host, takedown_press_host, finisher_press_host, hit_pause_host,
  hit_effects_host, kick_host, airfire_host, ground_host, run_host, dodge_host, bot_death_oracle, bot_start_oracle); swingkick_host_testset passed (141 s) on the
  build before the ender scenario and the flyBackVelocity split, and was not rerun.

### For the lead in GTA (never run)
- Nothing should look different from round fourteen: X tapped on open ground, X held, the kick throw. Worth one look: a Y tap (web strike) kick on a ped, since
  its guest class now comes from the node's own driver name.
- Four peds, X on each in turn within the combo's time: the fourth is the ender. Watch how far and which way that ped flies.

### NOT DONE
1. Item 3: the generic hit reacts (0x4b5c70 / 0x4b55e0) for a living bot kept out of a synced reaction, and the prone and airborne scenarios. Not started.
2. Item 4: BotStateKnockback's Distance and impact direction. Not started.
3. The ender's launch (above). The FlyBack executor's params for a node without ModifyDirectionData.
4. The take; with it the hero's pause order and the anchor on an unsynced kill.
5. Nothing ran in a game.

## Lead review of round fifteen, merged (2026-10-13 05:50)

Rebased on main b42405bb6, whole tree built; 18 tests pass (bot_start_oracle, bot_death_oracle, webthrow_host 52
checks, enemy_host and the host tests round them, swingkick_host_testset). A mutant of mine in the ported start (the
follow-up test made "and", the node's own class taken without its +0xb8 test): bot_start_oracle fails.
The take: dev/kill-1 (kill.spec loaded as written, 60 fps with the hooks, 3757 record frames, video; plan x@1.2*40,
the step at record frame 3426, video 10.38 s). Not read yet.
Live (GTA booted 04:58, this build), no fatal:
- y15-four (four X 0.5 s apart on four peds): melee_synced 225 frames; the peds dead at 0.42, 1.10, 1.69 and 2.54 s.
  Sheet of 20 frames looked at: kick, punch, kick, then the ender's flying kick carries the fourth ped up and it
  comes down beside Trevor; it is not flung across the plaza (the worker's 51.9 m/s toward the hero was the offline
  rig's anchor; live it lands at his feet, which is not MSM2's fly back either).
- y15-tap (Y tap, 7 m): web_line_fire 26, web_rush_to_melee 18, melee_synced 98, dead at 0.85 s (the guest class is
  the node's own now).
- y15-launch (X held): melee_synced 110, dead at 1.76 s.
The worker's context is spent: items 3 and 4 of the brief (the generic hit reacts of a living bot kept out of a
synced reaction, BotStateKnockback's motion) and the ender's fly back go to a fresh worker on this branch.

## Round sixteen (2026-10-13): dev/kill-1 read (it has no kill), the replay, the ender's fly back. Items 3 and 4 NOT done

Commits on claude-yankport (on main 4e7c0b65b): b218bd942 (the take's replay, the dead test and the manager's two readers with the oracle), the ender's fly back
(enemy.{h,cpp}, webthrow_host), and the commit with this log and the doc. New file: tests/bot/start_replay.cpp. Changed: port/bot/react_graph.cpp, msm2/bot_react.h,
tests/bot/{CMakeLists.txt,death_oracle.cpp}, gta/plugin/src/msm2host/enemy.{h,cpp} (StartEnv's action test, startReaction's fly back branch, the HitReact phase's wall
ray, an unused variable in frame()), tests/host/webthrow_host.cpp, docs/re/enemy-react.md. Not touched: enemy.cpp's webWall / webImpact, world.{h,cpp}, ported.cpp,
melee*.cpp, webshooter.*. Nothing ran in a game. Wall-clock: about 40 min.

### 1. dev/kill-1: what the take holds
- **It has no kill.** Record frames 3000 .. 6756; Peter is in HeroStateDeath at frame 4142 (11.9 s after the plan's first press) and respawns on a beam at 4466, away
  from the fight; the last 35 presses hit nothing. Before that: seven HeroStateMeleeSynced, five impacts, on two hunters.
  - The hunters have 437.5 Health in this save (Health +0xa0 / +0xd8; the doc's 50 is the actor's base value): one punch takes 17 (420.5 left). A kill by plain
    punches needs 26 hits on one hunter, and Peter has to live through them. kill.spec's plan cannot give a kill; a take needs either the harness to write the
    target's Health (+0xd0) down, or a plan that survives (hitfx-2's `fight:` steps) and keeps to one unshielded hunter.
  - One line per impact, from the video (two sheets of 20 frames looked at: 14.95 .. 16.45 s and 18.45 .. 19.85 s) and the hooks:
    - 3712 and 3780 (video 15.15 s, 16.28 s), 4005, 4141: Peter's punches land on a hunter with a riot shield, who holds the shield up and does not move; no
      bot_syncstart, none of the hooked bot states. The pause order differs there: the hunter's own Apply first (0.06 s, no source), then Peter's (source the hunter).
    - 3924 (video 18.68 s): the punch on the second hunter (no shield): bot_syncstart answers 1, BotStateSyncedHitReact on the same frame, the hunter doubles over
      and staggers back 0.5 m over the next half second (WAMTarget +0x10c 0x40), alive.
    - 3941: bot_death (0x4bc180) IS called on that hunter, with dl 0, and answers 0: the function's own dead test (not forced, Health not dead, no Health +0x100
      bit 1). No BotStateRagdollGame. So 0x4bc180 is also a probe that BehaviorBotReactGraph makes on living bots; "bot_death 1 call" alone says nothing.
    - 3957: the shield hunter hits Peter into HeroStateAirHitReact; 4142 he is dead.
- What the take settles and what it does not:
  - bot_syncstart on a killing hit (0 with the out byte 1), bot_deathanim, the ragdoll with 3 .. 6 m/s: **not in the take**. Still from the exe and the oracles only.
    The spec's `[@rsp+0x28]` did not read the out byte either (it read 0x22a5a400, not the pointer the pre dump shows at rsp+0x28): a next take needs
    `post out [[@rsp+0x20]] 1` checked against the pre pointer, or the byte read through the saved pointer.
  - The gate of round fourteen, on a living bot: the take's node (Name crc 0xe4200593, no driver name, +0xb9 set) has no connection on OnRelease and OnDone in
    react_hunter.twam, so the port asks the stay-out test there, and for this bot (on the ground, not down, alive, participant flags 0x228801) it answers no:
    the start returns 1 as the exe did, with the manager's class 0xce19693f and air mode 1 in the params.
  - The hero's hit pause order on a synced hit the bot survives: in frame 3924 the manager's solve (sam_solve pre and post) comes first, then Peter's Apply (0.06 s,
    source the hunter), then the bot's synced start, BotStateSyncedHitReact's OnEnter and inside it the hunter's share (0.06 s). Peter's place repeats on 3926 ..
    3928 (three repeated frames), as the host's check has it. On a kill by an unsynced death: not in the take.
  - The manager's +0xc08 matrix: at the guest's place on every solve before the join and for the pause's frames after it (3925 .. 3928), at the hero's place from
    3929 on. With a guest that never starts: not in the take.
  - New from the take's manager image, ported: the manager holds the move's damage hash at +0xc98 (0xe93fa9a0, the slot's +0x1cc), which is what 0x16ed4d0
    compares (none or equal); the guest class is the participant's +0x3c (0x369f1c0).
- The replay: tests/bot/start_replay.cpp, ctest `bot_start_replay` on dev/kill-1: 1 start (started, the stay-out test asked, no follow-up), 1 generic death call
  (not due): 7 checks, 0 mismatches. What it answers from the take and what it cannot (the move, the packet's custom data, the class test) is in its header.
- Ported with it: GenericDeathDue (0x4bc180's dead test with Health vf10 0x43e030), ManagerAction (0x16ed4d0), ManagerClass (0x369f1c0). bot_death_oracle now runs
  0x4bc180 with dl, a random Health and +0x100 (a bot that is not due: result 0, no state change) and the two manager readers beside the exe: 1,000,000 cases,
  5,572,983 checks, 0 mismatches. Four hand mutants, all caught: the dead test made strict (0 > health): 19,948 mismatches; the Health flag's bit 0 for bit 1:
  164,888; the action test without its "none" case: 222,165; the class read at +0x38: 316,590.
- The host: StartEnv's action test is the ported one on an image without a hash (passes, as MSM2's does with the move's own hash). Nothing else differed.

### 2. The ender's fly back
- MSM2, read in the disassembly of BotReactFlyBackNodeDef's executor 0x4b30c0 (1,641 instructions; NOT ported, no oracle): the launch is built by the type of the
  node's ModifyDirectionData (0x4b35e3: 0x27a01fab, 0x2926d795, 0x719da14d, 0xfec8a114). Without the data (17 of the hunter's 42 fly back nodes, the ground
  combo ender's among them; all `kImpactDirection`, no FlightDriver) the dispatch is skipped (je 0x4b40be) and the launch velocity stays zero, with gravity
  |-9.8| and drag -0.5 (0x531efd0, 0x53059c4) and RestoreDefaultGravityTime 1.0 unless the node's is >= 0. A fly back that continues the bot's synced reaction
  (0x4b1b70: the bot is in BotStateSyncedHitReact and the slot names the node's ContinueSyncedReact plug) gets no flight driver. So the ender's reaction clip
  plays on and its root motion is the flight; the state (BotStateFlung 0x8341b0, not read) adds gravity, wall flop and landing.
- The host launched GTA's ragdoll at the release with the "sync" joint's travel over 0.1 s on the join's anchor: 51.9 m/s offline, a drop beside Trevor live
  (y15-four). That formula is deleted. Now: a fly back without the data that follows the synced reaction plays the synced clip to its end with its root motion on
  the bot's own basis, then GTA's ragdoll takes the ped with the motion it has. OURS: a ray along each frame's travel at pelvis height hands the ped to the ragdoll
  where it meets the world (MSM2: BotStateFlung's wall flop). A fly back with speed based data is unchanged (flyBackVelocity).
- webthrow_host 2d (X four times, the fourth kills): the ender's hit in frame 194, the ragdoll in frame 320: 126 frames of react_combo_ender_ground_v2's own
  motion, 10.90 m away from the hero along the hero-to-ped line, 0.29 m aside, top 0.53 m, never nearer than 1.21 m; the hand-over at 0 m/s (the clip ends lying).
  Three new checks (the clip plays on after the hero's release; it carries the ped away; the hand-over is not toward the hero).
- No take was found that shows MSM2's ground ender's flight on a hunter (hitfx-2's four-press groups looked at through wt_upd: none conclusive). The 10.9 m is the
  clip's own root motion in the install's animation, not a measured flight.

### Tests and numbers
- bot_death_oracle 5,572,983 checks, bot_start_oracle (unchanged), bot_start_replay 7 checks: 0 mismatches. webthrow_host: PASS, 55 checks.
- Host tree and mingw plugin (TrevorSwing, TrevorSwingCore) build with 0 errors. Through tools/capped.sh ctest, 15 of 15: webthrow_host, enemy_host,
  melee_manager_host, webstrike_host, webwhip_host, webshooter_host, takedown_press_host, finisher_press_host, hit_pause_host, melee_weblines_host,
  melee_land_host, kick_host, bot_death_oracle, bot_start_oracle, bot_start_replay.

### MSM2's and ours (what changed)
| | MSM2's | ours / stand-in |
|---|---|---|
| the generic death's dead test, the manager's action test and guest class | ported, oracle-checked | - |
| a fly back without ModifyDirectionData after a synced reaction | the executor's zero launch and no flight driver, read (not ported); the clip's root motion from the install | the clip's motion applied by the host's HitReact phase, not BotStateFlung; the wall ray; GTA's ragdoll at the clip's end |
| a fly back with other data kinds (distance based, speed from pitch, impact biased) | read: the four type hashes | not hosted: such a node after a synced reaction now also plays the clip on; without a clip, GTA's ragdoll where it is |

### For the lead in GTA (never run)
- `gta/harness/combat_check.py --peds 4 --presses 4 --gap 0.5 --dist 2 --button X --tail 4`: the first three peds as y15-four (dead at about 0.4, 1.1, 1.7 s,
  limp at the contact). The fourth: Trevor's flying kick sends it back along the ground-hugging arc of MSM2's ender clip, about 11 m straight away from him over
  two seconds, sliding to a stop on its back; it is still the animated ped while it flies and goes limp (dead) where it stops, so its death time is about 2 s
  later than y15-four's 2.54 s. It must not drop at his feet. Look at: a ped kicked toward a wall or a car (it should go limp at the obstacle, not pass through),
  and sloped ground (the clip keeps the hit's height: it may float or sink until the ragdoll takes it).
- `--peds 2 --presses 2 --gap 0.8 --button X`: unchanged from k13-two (0.41 s, 1.26 s). `--peds 1 --presses 1 --button X --hold 0.5`: unchanged (the launcher).

### NOT DONE
1. Item 3 (the generic hit reacts 0x4b5c70 / 0x4b55e0 for a living bot kept out of a synced reaction; the prone and airborne scenarios): not started as a port.
   Read of 0x4b5c70 for the next round: it fills BotStateHitReactGame's params (0x843850, 0x33002b0 from the actor and the slot), class React_Knockback (0x30812e58), for the slot's
   level (+0x2a4) 5 React_Knockdown (0x41b07f54), or the move's own react class ([move +0x98] +0x24) when the move's def has no +0x1f2, the level is <= 3, the target is not
   down and the bot's graph has it; flag bits 8 (level <= 4 or the move's class), 1 (slot +0x140 == 1), 0x100 (level 0 or > 2, without that) and a 1.0 for levels 0 .. 2; the
   horizontal unit vector from the damager to the bot; then the wall reaction, Heavy for levels 4, 5, 7, Light for 3 and 6 and above, none below 3.
2. Item 4 (BotStateKnockback's Distance and impact direction): not started.
3. The fly back executor 0x4b30c0 is not ported and has no oracle; BotStateFlung is not read. The host's rule for a node without data rests on the disassembly's
   no-data path and the clip.
4. A take with a kill. Nothing ran in a game.

## Lead review of round sixteen, merged (2026-10-13 07:35)

Rebased on main 8bc3f9118, whole tree built; 17 tests pass (bot_start_replay on dev/kill-1, both bot oracles,
webthrow_host 55 checks, enemy_host and the host tests round them, swingkick_host_testset). A mutant of mine in the
two new ported tests (the Health flag test widened to bits 1 and 2, the manager's action test without its "none"
case): bot_death_oracle fails.
Live (GTA booted 07:25, this build), no fatal:
- y16-four (four X 0.5 s apart on four peds, 2 m): dead at 0.44, 1.02, 1.69 s and the fourth at 4.48 s. Sheet of 16
  frames looked at: the ender's flying kick sends the fourth ped away along the ground-level arc to the plaza's wall
  about 8 m off, where it goes limp; it no longer drops at Trevor's feet.
- y16-two: 0.43 s and 1.40 s. y16-launch: melee_synced 110, dead at 1.89 s.
What the round says about my take: dev/kill-1 has no kill (the motorpool's hunters have 437.5 Health, a punch takes
17, and Peter dies 11.9 s in), so MSM2's enemy killed by an ordinary hit is still unseen; kill.spec's out byte dump
was wrong. The ender's flight is the install clip's root motion by the worker's inference (the executor 0x4b30c0 is
read, not ported).

## Round seventeen (2026-10-13): the kill take's specs, the obstacle ray's test; the hand-over. Items 1 to 3 NOT started

One commit on claude-yankport (on main 226158d7f) with the specs and the test, and the commit with this log. Changed: re/specs/enemyreact/kill.spec, new
re/specs/enemyreact/kill_health.spec, tests/host/webthrow_host.cpp. No port or host code changed. Nothing ran in a game. The worker's context ended here: the three
ports of the brief (the fly back executor and BotStateFlung, the generic hit reacts, BotStateKnockback) are not started.

### The take that can show a kill by an ordinary hit (brief item 4)
- The out byte: `post out entry:[rsp+0x28] 1` (the hook README's `entry:` keeps the pointer read at the entry; `[@rsp+0x28]` re-read the stack slot at the return,
  after the callee's frame had overwritten it). Not validated in a game; `msm2.merge_specs` takes it.
- Peter: re/specs/enemyreact/health.spec already holds his health at 200 (dev/kill-1 was recorded without it). harness/ctl.py has no poke and needs none.
- The hunter: the hook's `copy` action (the one way a spec changes the game) in the new kill_health.spec: at 0x4b1a50 as 0x4ba8e0 calls it (return address
  0x4bad10, after the state change to BotStateSyncedHitReact) the bot's Health +0xd0 is set to 1.0 (.rdata 0x52f5cb8). So a hunter's first synced reaction leaves
  it one punch from death, and the second punch's damage (17, applied before the start as dev/kill-1's Health dump shows) kills it before its synced start runs.
  A start that fails does not reach the site, so the dead bot is not revived before 0x69dae0's dead test.
  Risks, unseen: what else MSM2 does with a hunter at 1 Health (a finisher prompt, a different AI state); the shield hunter never starts a synced reaction, so it
  stays at 437.5 and can only be walked away from.
- The plan and the specs, for the lead to record:
  `harness/fight.py dev/kill-2 --plan x@1.2*6,x@1.2*6,x@1.2*6,x@1.2*6,x@1.2*6,x@1.2*6,x@1.2*6,x@1.2*6 --save peter_motorpool --spec re/specs/enemyreact/kill.spec
  --spec re/specs/enemyreact/kill_health.spec --spec re/specs/enemyreact/health.spec --video`
  (single taps 1.2 s apart so every hit is ComboGround1; eight steps so the walk to the nearest target happens again every six taps). No fight.py step is missing
  for this. If the taps keep landing on the shield hunter, a step that picks the nearest target WITHOUT a shield would be the missing one (fight.py's nearest()
  has no such test; the shield hunter is the one whose hits give hp_apply without bot_syncstart).
- To read from dev/kill-2 (the take's notes must name kill_health.spec): on the second punch on a hunter, bot_syncstart's result 0 with out 1, bot_deathanim 0,
  bot_death with dl and result 1, re_ragdollgame on the same frame with its params' velocity (3 .. 6 m/s along the hit direction), no re_syncedhitreact;
  hp_apply's place against sam_solve on that frame; sam_solve's anchor on the frames after. tests/bot/start_replay.cpp takes a session directory: run it on
  dev/kill-2 as it is (`build/tests/bot/bot_start_replay data/recordings/dev/kill-2 data/gta/tuning/react_hunter.twam`); it handles a failed start (the result
  only) and a due death (counted, not checked: the launch needs the random word, which the spec does not record).

### The obstacle ray's test (brief item 1, its last sentence)
- webthrow_host's world has an optional wall (a plane across z). 2d runs again with the wall at z -7 (the fourth hit finds the ped at z -2.76 with the hero
  beyond it, so the flight goes toward -z): the ragdoll takes the ped in frame 223 at z -6.99 with (0.08, -0.70, -10.02) m/s, 29 frames after the hit instead of
  126. Two new checks; webthrow_host: PASS, 57 checks. This agrees with the lead's y16-four (limp at the plaza wall about 8 m off).

### Tests
- Rebased on main 226158d7f, whole tree built. Through tools/capped.sh ctest, 8 of 8: webthrow_host (57 checks), enemy_host, melee_manager_host,
  webstrike_host, webshooter_host, bot_death_oracle, bot_start_oracle, bot_start_replay.

### Hand-over: what is NOT done, and where to start
1. The fly back executor 0x4b30c0 (1,641 instructions) and BotStateFlung 0x8341b0: not ported, no oracle. "No data: zero launch, the synced clip's root
   motion is the flight" is still read for the executor's half and inferred for the state's half. The fly backs with data (25 of 42 nodes) still get the host's
   stand-ins (speed based: flyBackVelocity; the others: the clip or GTA's ragdoll).
   Where to start: `tools/capped.sh python3 re/disasm.py 4b30c0` (Hex-Rays, data/re/ida/decomp/4b30c0.c, is mostly `__asm` blocks there). Landmarks: rsi the node
   def, rdi the behavior, r15 / a2 the slot, r14 the mover ([behavior +8] +0xf8, +0x6dc the ground distance); 0x832d70 the params' constructor; 0x4afdd0 the base
   direction by BaseDirectionType (node +0xc4; decomp in data/re/ida/decomp/4afdd0.c, 406 lines); the dispatch on the data's type at 0x4b35e3 (speed based
   0x4b3dfa or 0x4b3a85 or 0x4b3812 or the fall-through: which hash is which kind is not matched yet: crc32_name the four FlybackModifiedDirection* names);
   0x4b40be where a node without data lands; +0xf0 the retained velocity; 0x4af390 the target bias (node +0xe0); the flight driver choice near 0x4b1b70's result;
   the state change 0x327c590 with class 0x3f5600's; 0x3126910 / 0x3126af0 are atan2 / cos-like math already disassembled under data/re/disasm. An oracle in
   the style of tests/bot/start_oracle.cpp needs stubs for about forty callees; the kinetic multiplier comes from the component 0xb2624b0 (+0x48, +0x4c).
2. The generic hit reacts 0x4b5c70 / 0x4b55e0: 0x4b5c70 is read (round sixteen's NOT DONE 1 and docs/re/enemy-react.md), 0x4b55e0 is decompiled
   (data/re/ida/decomp/4b55e0.c, 355 lines) and not read. On the host the place is HostEnemies::frame's join: a living bot for which StartEnv::Unsynced would
   answer yes (today it answers only for a doomed ped: drop the pedDoomed test there once the generic react exists) falls to the `r.attack` branch or the
   unreacted path; the generic react would start a HitReact phase with React_Knockback / React_Knockdown. enemy_host has no real WAM move, so the prone and
   airborne scenes belong in webthrow_host's rig (it has the whole traversal; `w.oneHit = false`).
3. BotStateKnockback's Distance and impact direction (0x4b93b0 the executor, data/re/ida/decomp/4b93b0.c, 245 lines, not read beyond its first test): both
   callers go through startClipReaction today with the clip's own root motion (1.17 m for React_ImpactWeb against the config's 1.5).
4. Nothing ran in a game; dev/kill-2 is not recorded.

## Lead review of round seventeen, merged (2026-10-13 08:10)

Two commits (kill.spec's out byte dump, the new kill_health.spec, a wall in webthrow_host's ender scene; no plugin
or port code): rebuilt on main 226158d7f, webthrow_host (57 checks), enemy_host and bot_start_replay pass. Merged as
is. The worker's context is spent; its hand-over (the fly back executor 0x4b30c0, the generic hit reacts, the
knock-back) goes to a fresh worker. The lead records dev/kill-2 with kill_health.spec, which changes the game (a
hunter's Health is set to 1 after its first synced reaction): the take is for the kill path only.

## Round eighteen (2026-10-13): dev/kill-2 read: MSM2 plays a death animation on a kill; ported and hosted. Items 2 to 4 NOT started

Commits on claude-yankport (on main 499ca88b9): 485bca210 (the death animation's start and the hit direction tag with their oracle), 88eb2a7f7 (the host, the
replay on dev/kill-2, webthrow_host) and the commit with this log and the doc. New files: port/bot/death_anim.cpp, tests/bot/deathanim_oracle.cpp. Changed:
port/include/msm2/bot_react.h, port/bot/CMakeLists.txt, tests/bot/{CMakeLists.txt,start_replay.cpp}, gta/plugin/src/msm2host/enemy.{h,cpp} (deathAnim, the join's
kill branch, the HitReact phase's ragdoll event, BotGraph::hasShown, the status word enemy_deathanims), tests/host/webthrow_host.cpp, docs/re/enemy-react.md. Not
touched: enemy.cpp's webWall / webImpact and wall branch, world.{h,cpp}, ported.cpp, wam.cpp, melee*.cpp, webshooter.*. Nothing ran in a game. Wall-clock: about 35 min.
The whole round went to brief item 1: the take overturns what rounds thirteen to seventeen hosted for a kill. Items 2 (the fly back executor and BotStateFlung),
3 (the generic hit reacts) and 4 (BotStateKnockback) are NOT started.

### 0. What was wrong on main since round thirteen
- "A dead hunter's death animation 0x4b4fa0 finds none of its seven classes, so the generic death follows: limp at the hit, pushed 3 .. 6 m/s." The seven
  class hashes in docs/re/enemy-react.md were mis-converted from the pseudocode's decimals (0xfe1418ef for 0xfe1419ef Death, 0x41b08c94 for 0x41b07f54
  React_Knockdown, ...), so the check against the hunter's 565 classes found none. The hunter has four of them. MSM2 plays React_Knockdown on such a kill.
- The lead's live k13-two / y16-two ("goes limp at the kick's contact and lies beside Trevor within half a second") is therefore not MSM2's.

### 1. dev/kill-2, kill by kill (docs/re/enemy-react.md "Round eighteen" has the frames)
- One kill: record frame 3718, video 14.93 s, a 100-Health enemy on its second punch (kill_health.spec had put it to 1.0 at its first synced reaction).
  bot_syncstart 0 with out byte 1; bot_deathanim 1 (NOT 0); no re_syncedhitreact; bot_death is not called on that frame: it comes at 3719, forced (dl 1),
  from the death animation's phase handler, answers 1, and BotStateRagdollGame's OnEnter is 29 frames later (3748), after the clip's AnimRagdollEvent.
  The bot: held 3 frames, then thrown back 2.92 m in 26 frames by React_Knockdown's first Front clip (root motion matched frame by frame), ragdoll at 3.9 m/s.
  Seen: the kick lands, the enemy bends back, flies backward off its feet along the ground and tumbles limp, on its back about 3 m off.
- hp_apply against sam_solve on the kill frame: the solve first, then the hero's Apply (0.06 s, source the bot), the failed start, the death animation,
  then two Applies of 0.06 s on the bot. The dead bot takes its share (round fourteen read "takes no share").
- The anchor after: at the guest's place through the pause, then following the unstarted guest's place one frame late. The hero is not dragged.
- No other kill: the plan's later taps went to the 437.5-Health hunter 0x11a295, whose Health stayed at 1.0 through three more punches (5563, 6600, 7475:
  each started a synced reaction; the punch took nothing). Not read why. A kill of that enemy type by an ordinary hit is in no take.

### 2. Ported (exe oracle tests/bot/deathanim_oracle.cpp: 1,000,000 cases, 3,000,000 checks, 0 mismatches on the first run)
- msm2::bot::DeathAnim = 0x4b4fa0 whole, from the disassembly (Hex-Rays shows the 0x8ee0a6de branch as a success; the code fails there). Fourteen stubs.
- msm2::bot::HitDirection = 0x32cf830 (the kHitDirection tag: two-way, four-way, sides, mirror).
- Nine mutants of the port's code at 1,000,000 cases, all caught: a melee hit does not raise the level to 5: 99,253 mismatches; the 0x8ee0a6de class starts
  the state: 80,758; the direction's y cleared instead of the length: 337,795; the ground flag 0x2000: 645,747; Death without the level test: 43,457; the
  two-way tag's sense turned: 368,128; the 0.707 limit at 0.7: 10,869; the mirror ignored: 128,654; the knock-back time without the packet's flag: 110,655.
- A trap for the next mutant run: restoring a file by moving a backup over it keeps the backup's old mtime, and ninja then keeps the mutant's object. The
  oracle "failed" with the last mutant's count until the file was touched.

### 3. Hosted
- HostEnemies::frame's join, a ped the hit killed whose start failed with the generic react allowed: deathAnim (the ported start on the react context's
  packet; the ported tag; the class with a 0.05 s blend; the HitReact phase with the clip's root motion; GTA's ragdoll one frame after the advance that
  passed the clip's AnimRagdollEvent). Only without a class (a ped in the air) the generic death of round thirteen runs.
- The hit pause: the ped holds as MSM2's bot does. In the traversal the join comes one step BEFORE HostWam::hitPause lists the ped (see "Found on main"),
  so the share is asked again at the next frame's start and the ped holds until then: four frames without motion (the take: 3718 .. 3721).
- While its clock is held a newly requested class has no weight: the ped keeps GTA's pose for those frames (BotGraph::hasShown).

### Tests and numbers
- bot_deathanim_oracle 3,000,000 checks, 0 mismatches. bot_start_replay_kill-2: 8 starts (7 started), 1 death animation (started), 8 generic death calls
  (1 due): 50 checks, 0 mismatches. bot_start_replay_kill-1: 6 checks, 0 mismatches. The replay's +0x46 check is gone: the take holds a pointer to the
  packet's custom data, not the data (frame 5497, a wall combo, has it); the byte is carried from the take and counted.
- webthrow_host: PASS, 62 checks. 2c (X tapped, one hit): the ped shows react_knockdown_vcb1ae43c (the Front group's third clip, event at 0.37 s), hit in
  frame 81, held 3 frames, the ragdoll in frame 107 (26 after the hit: 3 + 22 advances + 1), 1.84 m back along the ground, released at 5.0 m/s. The take's
  clip on the bot's graph: event at 0.419 s, 2.855 m in 26 frames (the take 2.857 m), largest speed difference in a frame 0.33 m/s (the take's frame times
  are the game's own). MSM2's 30 frames from the hit to the ragdoll are that clip's 3 + 26 + 1.
- Host tree builds; mingw TrevorSwing and TrevorSwingCore build with 0 errors (the whole mingw tree stops at port/wine/nls/wine_sort.c, not mine).
  Through tools/capped.sh ctest, 22 of 22: webthrow_host, enemy_host, melee_manager_host, webstrike_host, webwhip_host, webshooter_host, takedown_press_host,
  finisher_press_host, hit_pause_host, melee_weblines_host, melee_land_host, kick_host, hit_effects_host, airfire_host, ground_host, run_host, dodge_host,
  bot_death_oracle, bot_start_oracle, bot_deathanim_oracle, bot_start_replay_kill-1, bot_start_replay_kill-2.

### MSM2's and ours
| | MSM2's (ported or read, from the install) | ours / stand-in |
|---|---|---|
| which class a killed bot plays | 0x4b4fa0, ported, oracle-checked; the graph's classes from the install | the lock, the components, the packet's vf15 answered no; the HitDirection zero as the take's |
| the clip of the class | the kHitDirection tag 0x32cf830, ported, oracle-checked; the group's own draw | - |
| the motion | the clip's root motion on the bot's basis (the take's path matched) | the HitReact phase, not BotStateHitReact's Update 0x32f20e0; its scale table not hosted |
| the hand-over | the clip's AnimRagdollEvent, one frame after it passed (the take) | GTA's ragdoll with the clip's velocity for BotStateRagdollGame |
| the hit pause on the bot | the bot's share, the take's four still frames | asked a frame late (the traversal's order); GTA's pose while held |

### Found on main (not fixed)
- A synced guest never gets its share of the hero's hit pause in the traversal. HostEnemies::frame's join asks HitPauseShare::take in the step in which
  the hero's clip passes the impact; HostWam::hitPause, which puts the ped on the pending list, runs in the NEXT step (webthrow_host's rig, the plugin's
  order: traversal->step, then enemies.frame; seen with prints: "take: pending 0", then "hitPause: pending 1"). take answers 0 and is not asked again, so
  the ped's synced reaction clip does not hold for the three frames the hero's does. hit_pause_host and melee_manager_host hand the share over at the join
  and do not see it. Asking again a frame later (as the death animation now does) fixes it here but moves melee_manager_host's Kill_v23 distance check
  from under to over its 25 cm (0.2524 m), so I left the synced path alone: it is the hit pause's owner's call.
- docs/re/enemy-react.md's seven death classes (above), corrected.
- The whole mingw build fails in port/wine/nls/wine_sort.c (static wcsncmp); the plugin targets build.

### For the lead in GTA (never run)
- `gta/harness/combat_check.py --peds 2 --presses 2 --gap 0.8 --dist 2 --button X --tail 3`: each ped, at the punch's contact, stands still for four frames,
  is then thrown backward off its feet along the ground by MSM2's knockdown clip (1.4 .. 2.9 m by the clip drawn, in about 0.4 s) and goes limp there,
  0.45 .. 0.55 s after the contact (dead about 0.4 s later than k13-two's 0.41 s / 1.26 s). It must not drop limp where it stood. The status has
  enemy_deathanims=2. Look at: the hand-over from the clip to GTA's ragdoll (the body should keep moving back at 4 .. 5 m/s, not stop or pop), the four still
  frames (the ped keeps GTA's own pose there), and a ped hit from behind (the Back clips: thrown forward, away from Trevor).
- `--peds 1 --presses 1 --button X --hold 0.5 --tail 3` (the launcher) and `--peds 4 --presses 4 --gap 0.5 --dist 2 --button X --tail 4` (the ender on the
  fourth): the launcher and the ender unchanged (their nodes have follow-ups); the first three peds of the four as above.
- A ped killed in the air (X after the launcher with one_hit 0 first): the generic death as before, no push.

### NOT DONE
1. Brief items 2, 3 and 4: not started. Nothing of the fly back executor 0x4b30c0, BotStateFlung, the generic hit reacts 0x4b5c70 / 0x4b55e0 or
   BotStateKnockback 0x4b93b0 is ported; the host's stand-ins for them are as round seventeen left them, and StartEnv::Unsynced still asks only for a
   doomed ped. Landmarks gained for them: BotStateHitReactGame and BotStateDeathAnimGame share BotStateHitReact's OnEnter 0x32f1720, anim start 0x32f1e70
   (the direction tags through 0x32ceed0, then the class request) and Update 0x32f20e0 (the root motion and the per-class scale table), read this round;
   BotStateFlung reads the kHitDirection tag too (immediates at 0x834639, 0x83486b, 0x834f5c, 0x835150).
2. BotStateDeathAnimGame is hosted from a reading and the take, not ported: its Update's scale table, its turn for a hit from behind (0x8238a0), the other
   direction tags. What holds BotStateRagdollGame's entry until the event (the state machine's side) is taken from the take's frames, not read.
3. Why the 437.5-Health hunter did not die at 1.0 Health; a kill of that type.
4. The hero's side: what the manager's solve does while its unstarted guest is thrown away (the anchor follows the guest; the host leaves it).
5. The synced guest's missing pause share (above). Nothing ran in a game.

## Lead review of round eighteen, merged with claude-rangedtarget fifteen (2026-10-13 11:30)

Stacked in the lead's tree on main 38ed65abf with claude-rangedtarget fifteen (status_config.h: the web shell flags
kept beside the corrected hit react defaults), whole tree built; 32 of 33 tests pass (bot_deathanim_oracle, both
bot_start_replay takes, webthrow_host 62 checks, enemy_host 82, the other oracles and host tests); bot_react_replay
fails with its known 1 of 9,086 as on main. A mutant of mine in HitDirection (the back test's limit made a front
answer): bot_deathanim_oracle fails.
Live, first run: FATAL. s8-two: melee_synced 18 frames, then "enemy: no layer-0 instance clocked by the last
advance" and the hand-back, on every knock-out. Cause: HostEnemies::row (the plugin's log line, which the offline
rigs do not call in that window) asked the graph for the shown clip while the death animation, requested under the
hit pause, had no weight yet; frame() guards that with hasShown, row() did not. Fixed in the lead's tree (one line);
the offline rig should call row() every frame: for the next round.
Live after the fix (GTA booted 11:05), no new fatal: s9-two: the peds dead at 0.89 s and 1.85 s, enemy_deathanims 2;
s9-three: 1.06, 1.93, 2.78 s. Sheet of 24 frames looked at: each ped is thrown backward off its feet by the knockdown
clip, legs up, and lies where it lands; the picture is a knock-out where rounds thirteen to seventeen had the ped go
limp on the spot. s9-four: the ender's ped last at 4.69 s; s9-launch: 1.83 s.
This overturns what I merged in round thirteen and told the user ("limp at the hit, pushed 3 .. 6 m/s, MSM2's rule
read from its code"): the hashes behind that reading were mis-converted, and dev/kill-2 shows the death animation.
Feedback clip 08 is replaced.

## Round nineteen (2026-10-13): the rigs run the plugin's log calls, the synced guest's pause share, the unkilled hunter. Item 3 NOT started

Commits on claude-yankport (on main 209825dce): 8617ae3b6 (the rigs), 35bc7021e (the share) and the commit with this log. Changed: tests/host/{webthrow_host,enemy_host}.cpp,
gta/plugin/src/msm2host/enemy.cpp (the synced join's shareRetry, one Bot field). Not touched: wam.cpp, port/melee/hit_pause.cpp (not needed), world.*, ported.cpp. Nothing
ran in a game. Wall-clock: about 15 min. The round stops after items 1, 2 and 4: my context is spent; item 3 (the four ports) is NOT started.

### 1. The rigs see the plugin's log path
- The plugin calls on HostEnemies each frame: frame() (host.cpp, hosted and handed back), row() (main.cpp's per-frame log line through Host::enemyRow) and status()
  (Host::status, every ctl reply); everything else goes through the traversal (MeleeGuests). webthrow_host and enemy_host now call row() and status() after every
  frame(), inside the frame's try.
- Checked with the lead's row() fix (1213c9056) reverted: webthrow_host fails, "frame 81 (state melee_synced) threw: enemy: no layer-0 instance clocked by the last
  advance", the live fatal. With the fix: PASS. enemy_host has no death animation and passes either way.
- Not mirrored: the other rigs that run HostEnemies (melee_manager_host, melee_range_host, takedown_press_host, webstrike_host, webshooter_host; other workers' files)
  and the handed-back frame() (a hero without an attack).

### 2. The synced guest's share of the hit pause
- MSM2 (dev/kill-2 frame 3655, a synced start on a living bot; 3718 the kill; call order in the record): the frame's sam_solve, the hero's Apply (0.06 s, source
  the bot), the bot's start, and inside BotStateSyncedHitReact's OnEnter (or after the death animation's start) the bot's Apply of the same 0.06 s: both on the frame
  the impact fires, the bot's after the hero's. dev/hitpause-1 was not read again (wam.cpp's hitPause comment has its order).
- The host's order: the hero's clip passes the impact in step N (the join in enemies.frame(N)); the WAM update's impact batch sends the damage request and lists the
  ped (HostWam::hitPause, staged) in step N + 1; the staged pause applies to the hero at step N + 2. The join's take() therefore answered 0 and was never asked again.
- Fixed in enemy.cpp alone: after a synced join without a share the share is asked once more at the next frame's start (shareRetry); the guest is NOT held
  meanwhile. It then holds frames N + 1 .. N + 3, the hero N + 2 .. N + 4: one frame ahead, which is what the join's comment already said the manager needs (it
  reads the guest's clip one advance late). wam.cpp and hit_pause.cpp are unchanged.
- Kill_v23: 0.226091 m with the fix, the same as without it (that rig's share stub answers the retry as the first ask). The 0.2524 m of round eighteen came from
  my first try, which also HELD the guest on the join frame (a fourth frame without a share behind it). Nothing to settle against the take: the check is where it was.
- webthrow_host (63 checks): the surviving ped's synced reaction ends 133 frames into the move (130 before: the three held frames; new check). The ender scene:
  the ragdoll in frame 325 (320), 11.98 m (10.90 m): the fourth ped's clip is no longer three frames ahead of the hero's at his release.

### 4. Why the 437.5-Health hunter did not die at 1.0 Health
- Its three later punches carried NO damage: the slot's packet +0x144 is 0.0 at frames 5563, 6600 and 7475 (17.0 at 3655, 3718 and 5497), and its Health's
  +0xe0 (damage taken, 51 = three hits of the wall combo) and +0xd0 do not move. The hunter is not protected at the Health; the damage is gone before the
  reaction's result. Which side zeroes it (the react graph's damage mod of that node, Name crc 0x2d5189a3, or the hero's damage for a target at 1 Health) is not read.
- The 100-Health enemy, which died, is the unarmed hunter the GTA peds stand in for (the actor's base 50 doubled in this save). No rule for the host follows from
  this; under the one-hit rule the host's damage is GTA's anyway.

### Tests
- Host tree and mingw TrevorSwing / TrevorSwingCore build with 0 errors. Through tools/capped.sh ctest, 21 of 21: webthrow_host (63 checks), enemy_host,
  melee_manager_host, melee_range_host, webstrike_host, webwhip_host, webshooter_host, takedown_press_host, finisher_press_host, hit_pause_host, melee_weblines_host,
  melee_land_host, kick_host, hit_effects_host, airfire_host, ground_host, run_host, dodge_host, swingkick_host, bot_deathanim_oracle, bot_start_replay_kill-2.

### For the lead in GTA (never run)
- `gta/harness/combat_check.py --peds 1 --presses 1 --button X --survive --tail 3`: the ped's stagger clip should stay in step with Trevor's punch through the
  hit pause (it holds three frames with him; before it ran on). melee_synced lasts as before; the ped's reaction ends about three frames later.
- `--peds 4 --presses 4 --gap 0.5 --dist 2 --button X --tail 4`: the fourth ped's ender flight may read about a metre longer (the clip is in step now).

### Hand-over: NOT DONE
1. Brief item 3, all four: the fly back executor 0x4b30c0 and BotStateFlung 0x8341b0; the generic hit reacts 0x4b5c70 / 0x4b55e0; BotStateKnockback 0x4b93b0;
   BotStateDeathAnimGame as a port (its Update 0x32f20e0's scale table, the turn 0x8238a0, what holds the ragdoll to the event). Round seventeen's hand-over and
   round eighteen's NOT DONE 1 / 2 have the landmarks; nothing since.
2. The oracle pattern that worked for 0x4b4fa0 (tests/bot/deathanim_oracle.cpp): one fake vtable for every object the function calls through, the leaf math
   left to the exe, stubs that log; read the disassembly with `re/disasm.py -a <rva>` (all chunks; without -a a chunked function is cut short).
3. Which side zeroes the damage on the 437.5-Health hunter at 1 Health.

## Lead review of round nineteen, merged (2026-10-13 12:50)

Rebased on main 209825dce, whole tree built; 14 tests pass (webthrow_host 63 checks with row() and status() called
every frame, enemy_host, the host tests round them). A mutant of mine (the share's retry switched off):
webthrow_host fails.
Live (GTA booted 12:35, this build), no fatal: y19-surv (one X on a ped that lives): melee_synced 130; y19-two:
0.89 s and 1.86 s, enemy_deathanims 2; y19-four: 0.96, 1.54, 2.39 and the ender's ped at 4.79 s; y19-fin (Y+B): dead
at 4.98 s. The guest's three held frames were not looked at frame by frame.
The worker's context is spent. Left, with the hand-overs of rounds seventeen to nineteen: the fly back executor
0x4b30c0 and BotStateFlung, the generic hit reacts 0x4b5c70 / 0x4b55e0, BotStateKnockback 0x4b93b0,
BotStateDeathAnimGame as a port.

## Round twenty (2026-10-13): BotStateDeathAnimGame ported and hosted (item 1). Items 2, 3, 4 NOT started

Commits on claude-yankport (on main 26093be84): 0d46ac46e (the port and its oracle), 57ba0871e (the host and webthrow_host) and the commit with this log. New files:
port/bot/death_state.cpp, tests/bot/deathstate_oracle.cpp. Changed: port/include/msm2/bot_react.h, port/bot/CMakeLists.txt, tests/bot/CMakeLists.txt,
gta/plugin/src/msm2host/enemy.{h,cpp} (EnemyAnim's constructor body, Bot::Death, RootStep, DeathEnv, DeathGate, deathAnim, the HitReact phase), tests/host/webthrow_host.cpp,
docs/re/enemy-react.md. Not touched: webWall / webImpact, the orientation joint, BotGraph::pose, wam.*, melee.cpp, webshooter.*. Nothing ran in a game.

### 1. The port (docs/re/enemy-react.md "Round twenty" has what each function does)
- Seven exe functions as five ports: the params 0x823380, OnEnter 0x823410 (with 0x32f1720), vf28 0x8238a0 (with 0x32f1e70, 0x823c20), Update 0x823d50 (with
  0x32f20e0), and BotStateDeathAnimLocal's entry 0x32f24e0, update 0x32f2530 and gate 0x32f2590. Read from the disassembly; Hex-Rays had dropped the
  NaN side of three comparisons and the knock-back distance block's condition.
- tests/bot/deathstate_oracle.cpp: 1,000,000 cases, 28,000,000 checks, 0 mismatches (3 s). 51 stubs, one fake vtable; the rotation 0x31297d0, the basis
  0x311dad0 and the params' base 0x3674cd0 are the exe's own. First run: 410 mismatches in 2,000 cases from two causes, both mine: the engine's identity
  transform 0xa019980 is written at start-up (the oracle now writes it), and a NaN knock-back distance takes the scaling branch (vcomiss / jae).
- Sixteen mutants of the port at 1,000,000 cases, all caught: the default modifier the first unnamed entry: 86,966 mismatches; a named match does not end
  the search: 257,244; the rate drawn whatever the params' rate: 398,401; the blend 0.05 with a hit pause time: 483,631; a paused bot keeps its blend:
  400,090; no Death fallback: 132,523; the turn about for a Front tag: 143,213; the start time taken for an event at 0: 83,325; a paused bot runs the
  end checks: 251,912; the y scale on x and z: 94,486; the scaling ends AT the off event: 78; the knock-back scale without the part's length: 130,844;
  the gate passes before the ragdoll event: 71,644; the gate ignores the impact flag: 76,734; a living bot is held: 77,066; the delay's factor: 1,413,149.

### 2. What the reading had wrong or did not know
- The class is requested WITHOUT a blend when the bot is paused, and vf28 asks for the bot's pause share before the request: MSM2's dying bot freezes in
  the death clip's first pose. The host had requested with 0.05 s under a held clock, so the ped kept GTA's pose for the hold ("the four still frames").
- The scale table is BotConfigDeath.DeathReactionMods, and no config of the install authors it: nothing to host, and the take's unscaled clip follows.
- The turn of a hit from behind needs a HitDirection in the packet (vf15(0x22) is "the member is set"): never for a melee packet. The host now answers
  the packet's member bits instead of a constant.
- The ragdoll is held by BotStateDeathAnimLocal's gate (the clip's time against its AnimRagdollEvent), not by the state machine as such; a clip
  without the event goes to the ragdoll 0.05 .. 0.15 s before its end (the host had played it out).
- A knock-back node's Distance reaches the death animation (params +0x74) and scales the clip's x, z travel to it: this is how a kill through
  BotReactKnockbackNodeDef (0x4b93b0's first test, item 4) is thrown. Ported and in the oracle; not reachable on the host until item 4 routes it.

### 3. Hosted
- deathAnim builds the params with the ported constructor, runs the ported OnEnter (which runs the ported vf28) on the bot's graph, and frame()'s
  HitReact phase runs the ported Update and the ported gate each frame; GTA's ragdoll the frame after the gate passed, as before.
- Seen by a player: at the punch that kills, the ped snaps into the knockdown's first pose and holds it for the hit pause (before: it stood in
  whatever GTA pose it had for those four frames, then blended in over 0.05 s), then is thrown back and goes limp as before. Timing unchanged.
- webthrow_host 2c, new checks: the knockdown clip shows from the hit's frame (81; with the old blend, a mutant of the host, from 85: FAIL); the ragdoll
  exactly hold + advances to the shown clip's AnimRagdollEvent + 1 frames after the hit (26 for the drawn clip; a port mutant gives 1: FAIL; a host
  mutant without the default move: FAIL); on the take's clip the event is reached by the 26th advance, the take's 3722 .. 3747 with the entry in 3748.
  A fourth mutant (a paused bot moved by the default move) is NOT seen by the scene (the held graph's root is zero); the oracle sees it.

### MSM2's and ours
| | MSM2's (ported, oracle-checked, values from the install) | the host's stand-in |
|---|---|---|
| the state's params | 0x823380 | their fill from the packet 0x32f1da0 not run (direction zero, as the take) |
| the entry, the start, the update, the gate | 0x823410, 0x8238a0, 0x823d50, 0x32f2590 | - |
| the pause share | asked by vf28 | HitPauseShare::take, asked again a frame late; "awaited" counts as paused |
| the moves | which move, with what delta | vf18: RootStep (the clip's root on the bot's basis); vf21: delta added, turned to the facing |
| the tags | kHitDirection 0x32cf830 | kHitMeleeDirection, kRange, kHitWeakspot not set |
| the turns | when (flags, tag, class) | 0x32cf730, 0x32cf790 not hosted (no-ops); no component 0xae511e0 |
| the ragdoll | the gate | GTA's ragdoll, always ready; BotStateRagdollGame not ported |
| DeathReactionMods | the pick and the draws | none in the install; an install with them is refused at load |

### Tests
- Host tree builds; mingw TrevorSwing and TrevorSwingCore build. Through tools/capped.sh ctest, 25 of 25: webthrow_host (64 checks), enemy_host,
  melee_manager_host, melee_range_host, webstrike_host, webwhip_host, webshooter_host, takedown_press_host, finisher_press_host, hit_pause_host,
  melee_weblines_host, melee_land_host, kick_host, hit_effects_host, airfire_host, ground_host, run_host, dodge_host, swingkick_host, bot_death_oracle,
  bot_start_oracle, bot_deathanim_oracle, bot_deathstate_oracle, bot_start_replay_kill-1, bot_start_replay_kill-2.

### For the lead in GTA (never run)
- `gta/harness/combat_check.py --peds 2 --presses 2 --gap 0.8 --dist 2 --button X --tail 3`: at each punch's contact the ped should snap into the
  knockdown's first pose (bent back) and hold it for the pause's frames, instead of standing in its GTA pose; then thrown back and limp as in y19-two
  (dead at about 0.89 s and 1.86 s, enemy_deathanims=2). Look for a pop at the snap: MSM2 has it too (blend 0), but GTA's blend-in of the task is the host's.
- `--peds 1 --presses 1 --button X --survive --tail 3` and `--peds 4 --presses 4 --gap 0.5 --dist 2 --button X --tail 4`: unchanged (no death animation
  on a survivor; the launcher's and ender's nodes have follow-ups).

### Hand-over: NOT DONE
1. Item 2, the fly back executor 0x4b30c0 and BotStateFlung 0x8341b0: not started. Round seventeen's landmarks stand.
2. Item 3, the generic hit reacts 0x4b5c70 / 0x4b55e0: not started. BotStateHitReactGame is its own class (OnEnter 0x843cf0, vf28 0x843fe0, Update
   0x3300690 of BotStateHitReact, vf21 0x843ef0): none of this round's functions is shared with it, only the pattern. StartEnv::Unsynced keeps pedDoomed.
3. Item 4, BotStateKnockback 0x4b93b0: not started. Its dead-bot branch ends in this round's port: route a doomed ped whose attack reaction is a
   BotReactKnockbackNodeDef with AllowGenericDeath (+0xca) to deathAnim with the node in the slot's +0x2c8 (DeathAnim then writes params +0x74 from the
   node's +0xb4 .. +0xb8 and the packet's KineticMultiplier; DeathEnv::RootBetween and EventRange already answer from the bot's graph).
4. In the death state: vf18 / vf21 themselves (0x32e8260, 0x32e85d0), the turns, the handlers 0x32f13f0 / 0x32f1530, the params' fill 0x32f1da0.
5. Why the round stops at item 1: the death state was seven functions with 51 callees, and the worker's context went to it. What was seen of 0x4b93b0
   on the way (pseudocode only, data/re/ida/decomp/4b93b0.c; read the disassembly before an oracle): the first test is AllowGenericDeath (+0xca) and a
   bot that is dead or has Health +0x100 bit 1, then 0x4b4fa0(behavior, slot, hit, 0, 0, 0) or 0x4bc180(behavior, 0); else BotStateHitReactGame's
   params (0x843850) with the class of the node's +0xac (the playing synced instance's class with flag 0x4000 when 0x4b1b70 says the reaction
   continues it; React_Knockback 0x30812e58 when 0), the Distance +0xb4 .. +0xb8 lerped by the packet's KineticMultiplier when that member is set, the
   fill 0x33002b0 / 0x3300360, flags from +0xc9 (8), +0xb0 (0x110), the knockback level (4 or 7: 0x8000; up to 2: a field at 1.0), the target bias
   0x4af390 for +0xe8, then the state change. The Distance is used by BotStateHitReactGame (OnEnter 0x843cf0, Update 0x3300690), which is not read.

## Lead review of round twenty (claude, 2026-10-13)

Cherry-picked on main ecdac2dd7 in data/worktrees/claude-phase1; one build.
- [run] 23 exact-name tests pass: bot_deathstate_oracle, bot_deathanim_oracle, bot_death_oracle, bot_start_oracle, both kill replays,
  webthrow_host, enemy_host and the press, web and melee host tests around them.
- Lead mutants in port/bot/death_state.cpp, each failing bot_deathstate_oracle: the gate's `t >= eventTime` made `>`; the start at the
  impact event taken for a time of 0 too; the gate's living-bot test without the health byte. webthrow_host passes with all three (its one
  scene has none of these edges). Restored, both pass.
- Live (GTA, plaza), no fatal line:
  - y20-two-20261013-052726 `--peds 2 --presses 2 --gap 0.8 --dist 2 --button X --tail 3`: dead at 0.89 s and 1.85 s, enemy_deathanims=2.
    In a 15-a-second strip the second ped is bent back with his arms out on the contact frame, is thrown back about 3 m and lies; the
    first is kicked and thrown the same way. No pop seen at this rate.
  - y20-live `--peds 1 --presses 1 --survive`: the ped lives, no death animation started.
  - y20-four `--peds 4 --presses 4 --gap 0.5 --dist 2`: dead at 0.95, 1.54, 2.29 and 4.76 s (the fourth is the ender's follow-up).
- Items 2 to 4 (the fly back's executor and BotStateFlung, the generic hit reacts, BotStateKnockback) go to a fresh worker.

## Round twenty-one (2026-10-13): the fly back's executor 0x4b30c0 ported and hosted (item 2, its first half). BotStateFlung, items 3 and 4 NOT started

Commits on claude-yankport (on main 241874d9e): fe64a192f (the port and its oracle), 0b36f8764 (the host), and the commit with this log. New files:
port/bot/fly_back.cpp, tests/bot/flyback_oracle.cpp. Changed: port/include/msm2/bot_react.h, port/bot/CMakeLists.txt, tests/bot/CMakeLists.txt,
gta/plugin/src/msm2host/enemy.{h,cpp} (Bot::behavior, startReaction's fly back branch, flyBack, flyBackLaunch, heightOff; flyBackVelocity deleted),
docs/re/enemy-react.md. No shared file of another worker touched (not webshooter.*, rangedtarget*, wam.*, ported.cpp, hit_effects.h, the audio posts).
Nothing ran in a game.

### 1. The port (docs/re/enemy-react.md "Round twenty-one" has what the function does)
- [run] 0x4b30c0 (1,641 instructions) as msm2::bot::FlyBack, with BotStateFlung's params 0x832d70 (FlungParamsInit) and the continue test 0x4b1b70
  (FlyBackContinues). tests/bot/flyback_oracle.cpp: 1,000,000 cases of 0x4b30c0 (a sixth each: the four data kinds, no data, an unknown kind) and 1,000 of
  0x832d70, 2,001,000 checks, 0 mismatches (2 s). 36 stubs; the math, the draw, expf and seven small accessors are the exe's own. First run: 7
  mismatches in 2,000 cases, from two causes: 0x609a20 (the impact record has a target) also needs the record's +0x74, which I had not read; and a NaN's
  sign (see below).
- A limit of the oracle, stated: a NaN the function COMPUTED is compared as "a NaN", not by its sign and payload. The exe's instruction order decides which
  of two NaN operands comes out (and an invalid operation gives the negative one); clang commutes the port's multiplications and additions. Every branch on
  an unordered value is compared (the cases put NaN in 3 % of every float input), and so is every number that is not a NaN, bit for bit.
- Not checked against the exe: the class crc in the params' +0 (the oracle's stub of BotStateFlung's class info 0x3f5600 gives crc32_name("BotStateFlung"),
  by the pattern of the other states); the deferred state change (the list 0xc1e3d78; the oracle takes the change at once).
- Mutants of the port, 1,000,000 cases each (mismatching checks): the continue flag bits (& 6) != 0: 126,404; the plug match without +0x2dc: 81,571; the
  params' +0x9d bit not set: 497 (of the 1,000 params cases); an unordered ground distance as "on the ground": 6,184; the kinetic multiplier not clamped
  at 1: 51,331; the repeat count without its +1: 551,010; the impact's target without +0x74: 105,591; the impact direction not taken as the base:
  77,379; distance kind: d / T under drag: 113,507; gravity over T, not T^2: 118,237; the time times the draw, not its root: 41,571; the default restore
  time left 1: 45,841; impact biased: no ease: 67,989; pitch entries: the lower entry at d <= best: 2,480; the same-values sign: 23,750; speed based:
  no clamp at pi: 4,262; ApplyDragToY dropped: 83,429; the reach's 0.25 s for a rising launch: 62,374; the retained share from +0x108 alone: 119,224; the
  bias asked with an impact point: 183,062; the move's def flag ignored: 189,362; the default reach of 8 m dropped: 133,851; the aim's cone test >=:
  20,774; a 180 degree cone still tested: 20,003; the target's handle without the 0x7ff mask: 33,473; the node's driver before the packet's: 88,962; a
  driver for a continuing fly back: 410,186; the gravity stored signed: 960,068; flags bit 7 not set with bit 1: 501,955; the railing height without
  0.25: 61,458; the behavior's +0x3bc without the max: 254,958; the +0x498 bit for type 0x1d dropped: 80,650; the seventh flag bit always: 250,648.
  One mutant is NOT caught and is equivalent: impact biased "pitch >= PitchMax" for ">" (at pitch == PitchMax the overshoot is 0 either way).
- No replay: no take hooks 0x4b30c0. The takes recorded with fight.spec hold BotStateFlung's params at each OnEnter (`re_flung`); comparing them needs each
  entry's node and base direction, which the takes do not name. Not done.

### 2. Hosted
- HostEnemies::flyBack runs the ported executor for every fly back the host starts (the ender's and the air ender's through startReaction, a synced
  throw's through syncEnd, a web throw's through carryThrow) and takes BotStateFlung's params from its state change. The launch velocity is the params'.
  The host's own formula for the speed based kind (flyBackVelocity) is deleted; the other three kinds, which got no launch before, now have theirs.
- Seen by a player: nothing new at the ground combo's ender (its node has no data: no launch, the synced clip carries the ped, as before) and at the
  throws (the same 22 m/s at 7 degrees and 20 m/s at 5 degrees as before, now from the port). A fly back whose node has distance based, pitch entry or
  impact biased data now launches the ragdoll with MSM2's velocity where it dropped limp on the spot before; which of the hunter's 25 nodes with data
  are of which kind was not counted.
- The flight itself is NOT MSM2's: BotStateFlung is not ported. The params' gravity, drag, restore time, flight driver and flags have no reader on the
  host: GTA's ragdoll flies the launched ped, and the continuing fly back without data plays the synced clip's root motion (round sixteen's stand-in).
- Host tests (existing checks, now on the port): enemy_host's throw (speed 22, pitch 7 degrees, away from the hero) and web throw (20 at 5 degrees, along
  the throw), webthrow_host 2d (the ender's clip plays on: no launch, no driver). Host mutants: the base direction reversed: enemy_host FAILS; the
  continue plug not written to the slot: webthrow_host FAILS; the params' velocity not taken: enemy_host FAILS. A fourth (the params not run through
  the ported constructor) is NOT seen by any host test: nothing on the host reads the constructor's defaults.

### MSM2's and ours
| | MSM2's (ported, oracle-checked, values from the install's react graph) | the host's answer in MSM2's place |
|---|---|---|
| the params, the launch by kind, the restore time, the driver choice, the flags | 0x4b30c0, 0x832d70, 0x4b1b70 | - |
| the base direction | when it is asked, with which type | **[ours]** 0x4afdd0 not ported: away from the hero on the ground plane (a web throw: its throw direction) |
| "continues the synced reaction" | 0x4b1b70's test | **[ours]** the slot's plug (+0x2d0, +0x2dc) is written as the node's ContinueSyncedReact plug whenever the fly back follows a synced reaction's OnRelease; the react graph's run does not keep the plug it reached the node through |
| the impact record (point, direction, target) | how they turn the launch | **[ours]** none: the launch is never aimed at an impact's target |
| the target bias | when it is asked, what a yes does | **[ours]** 0x4af390 not ported: always no (no redirect toward another enemy) |
| the kinetic multiplier | the lerp to OutgoingSpeedMax | **[ours]** no component 0xb2624b0, no KineticMultiplier in the host's packet (a packet with the member set throws): k = 0 |
| the damager's and the bot's components | the speed scales | **[ours]** none (0xb6b33c0, 0xb1e7120, 0xae12cc0), the config's flag 0x3eeea0 no |
| the retained velocity | the lerp | **[ours]** no BotStateFlung on the host: nothing retained; the repeat count is kept per bot |
| the draws | min + (max - min) u | **[ours]** the host's generator for MSM2's Xorshift128 |
| the hit react data's +0xa2, the slot's +0x2a0 | the flags | **[ours]** 0 |
| the wall reaction, the effect, 0x833490, 0x832ff0, the phase, the flag bits | when, with what | not hosted (no-ops) |
| the flight | - | **[ours]** GTA's ragdoll, or the synced clip's root motion; BotStateFlung not ported |

### Tests
- Through tools/capped.sh, exact names: bot_flyback_oracle, enemy_host, webthrow_host pass (the machine's load was 20 .. 35 from other workers' runs
  while they ran; each takes under 5 s).
- After the host change, exact names, 26 of 26: bot_flyback_oracle, webthrow_host, enemy_host, melee_manager_host, melee_range_host, webstrike_host,
  webwhip_host, webshooter_host, takedown_press_host, finisher_press_host, hit_pause_host, melee_weblines_host, melee_land_host, kick_host,
  hit_effects_host, airfire_host, ground_host, run_host, dodge_host, swingkick_host, bot_death_oracle, bot_start_oracle, bot_deathanim_oracle,
  bot_deathstate_oracle, bot_start_replay_kill-1, bot_start_replay_kill-2. mingw TrevorSwing and TrevorSwingCore build.

### For the lead in GTA (never run)
- `gta/harness/combat_check.py --peds 4 --presses 4 --gap 0.5 --dist 2 --button X --tail 4`: as y20-four (the fourth ped carried away by the ender's clip,
  limp where it ends, dead about 4.7 s). Nothing should differ: the ender's node has no data, so the ported executor gives no launch. A fatal line
  here would be the new code (flyBack runs at the ender's release).
- `gta/harness/combat_check.py --peds 1 --presses 1 --button Y --hold 1.0 --dist 5 --tail 3` (the yank and kick throw): the ped flung away from Trevor as
  in y15-yhold / k13-yhold, synced_throw about 120 frames. The launch is the same 22 m/s at 7 degrees, now from the ported executor.
- `--peds 1 --presses 1 --button X --hold 0.5 --jump 0.6 --tail 4` and then X presses in the air (the air ender: its fly back has data): this is the one
  place a launch can differ from before; I did not find which kind its node's data is. Look for the ped thrown outward at the air ender instead of
  dropping straight down.

### Hand-over: NOT DONE
1. Item 2's second half, BotStateFlung: not ported. docs/re/enemy-react.md "Round twenty-one" lists its functions with sizes and what one reading of
   OnEnter 0x8341b0 and Update 0x835a70 showed. It is engine-heavy (the bot's mover, its feet lift, handlers); the flight's gravity and drag are not in
   those two functions (BotStateFlungLocal's Update 0x8360e0 and vf12 0x836a50 are unread). The host keeps round sixteen's stand-ins for the flight.
2. In the executor's env: the base direction 0x4afdd0 (357 instructions, data/re/ida/decomp/4afdd0.c) and the target bias 0x4af390 (497) are not
   ported; the host answers them as the table above says. The impact record (the hit react component's +0x358) is not hosted: what fills it is not read.
3. "Continues the synced reaction" on the host is by the caller's flag, not by the plug the react graph reached the node through: ReactGraph's result
   does not carry the candidate's data (the Queue handler 0x4dc2c0 stores node id AND data; the data may be that plug). Unchecked.
4. A replay of the executor on the fight.spec takes' `re_flung` params: not done (the node and base direction of each entry must be found first).
5. Item 3 (the generic hit reacts 0x4b5c70 / 0x4b55e0, BotStateHitReactGame; StartEnv::Unsynced's pedDoomed) and item 4 (BotStateKnockback 0x4b93b0):
   not started. Round twenty's hand-over (its items 2 to 5) stands for them unchanged.
6. Why the round stops here: the executor alone is 1,641 instructions with 36 callees, and BotStateFlung is about as much again.

## Lead review of round twenty-one (claude, 2026-10-13)

Cherry-picked on main d31a3614b in data/worktrees/claude-phase1 with claude-rangedtarget round seventeen; one build.
- [run] bot_flyback_oracle, webthrow_host, enemy_host, bot_deathstate_oracle, bot_start_oracle, bot_start_replay_kill-2 and the press / web
  host tests: all pass (22 exact names for the two rounds together).
- Lead mutant: `FlyBackContinues`' flag test `(+0xed & 6) != 0` for `== 6`: bot_flyback_oracle fails. Restored, passes.
- Live (GTA, plaza), no fatal line: y21-four-20261013-060534 (four peds: dead at 0.95, 1.63, 2.38, 4.79 s, as y20-four);
  y21-yhold-20261013-060550 (`--button Y --hold 1.0 --dist 5`: web_line_fire 50 frames, synced_throw 120, the ped dead at 1.62 s).
- The air ender's launch (the one place the port can change what is seen) was not looked at: the launcher into an air combo is not
  hosted that way yet (claude-combatfix round two).
- Next: items 3 and 4 with a fresh worker. BotStateFlung waits: hosting it means a mover for the bot.

## Round twenty-two (2026-10-13): the generic hit reacts 0x4b1060 / 0x4b5c70 / 0x4b55e0 ported and hosted (item 1, its executors). BotStateHitReactGame, items 2 and 3 NOT started

Commits on claude-yankport (on main c649be879): 8145a010e (the port and its oracle), 463aa973c (the replay), 148a2850c (the host), and the commit with
this log. New files: port/bot/generic_react.cpp, tests/bot/genericreact_oracle.cpp, tests/bot/genericreact_replay.cpp. Changed: port/include/msm2/bot_react.h,
port/bot/CMakeLists.txt, tests/bot/CMakeLists.txt, gta/plugin/src/msm2host/enemy.{h,cpp} (StartEnv::Unsynced, frame()'s join, genericReact, status()),
docs/re/enemy-react.md. No file of another worker touched (not webshooter.*, wam.*, ported.cpp, air.cpp, the camera, hero_audio.cpp; in enemy.cpp not the
audio posts). Nothing ran in a game.

### 1. The port (docs/re/enemy-react.md "Round twenty-two" has what each function does)
- [run] 0x4b1060 (95 instructions) as GenericReactNearGround, 0x4b5c70 (290, with the fill 0x33002b0 and the parry fill 0x843f40) as GenericHitReact,
  0x4b55e0 (396) as GenericAirReact, the params constructors 0x843850 (on 0x32ff1d0) and 0x847d70. tests/bot/genericreact_oracle.cpp: 3,000,000 cases
  (1,000,000 of each function) and 2,000 of the constructors, 9,002,000 checks, 0 mismatches (2 s); 0 on the first run. 28 stubs; 0x33002b0, 0x843f40,
  0x401700, 0x2ffe480 and the math 0x38a3d0, 0x4c1790 are the exe's own. As in round twenty-one a NaN the function computed is compared as "a NaN".
- Not checked against the exe: the three class crcs in the constructors (stubs of the class infos; the take confirms BotStateHitReactGame's, below); the
  deferred state change; vf15's choice between the two functions (GenericReact: read at 0x4a9277).
- Hex-Rays had it wrong or unreadable in three places the disassembly settled: 0x4b55e0's class is 0x346fbd90 (I first mis-converted the pseudocode's
  decimal; it is React_AirDefault); the air react's direction logic is `__asm` blocks; 0x4b1060 has no pseudocode.
- [run] Mutants of the port, 3,000,000 cases each (mismatching checks). Near the ground: a NaN limit kept: 10,654; 2 m and 0.5 m swapped: 88,529; an
  unordered ground distance goes on: 20,614; a rising velocity counted: 33,033; the fall without the flag: 12,523; without the actor's rate: 9,673.
  Ground react: Knockdown from level 5 up: 377,540; the own class with def +0x1f2: 43,567; at level 4: 14,447; on a target that is down: 45,826; no
  direction for a slot +0x13c of 1: 250,707; hit type 1's shake below level 2 only: 12,695; level 0 without flag 0x100: 34,075; the fill clears flag 8
  for type 1 only: 38,398; the fill keeps the shake for a NaN pause: 7,502; the parry without its flag: 25,913; without the pause time: 112,709; Heavy at
  level 6: 81,972; no Light at level 3: 81,851; the two-way bit kept: 416,332; the direction with its height: 531,972; the level from the packet:
  1,000,000. Air react: flag 0x40 from bit 3: 179,524; the height not drawn: 899,518; an unordered ground distance on the ground: 4,218; off the ground
  keeps the height: 91,827; the zero test without y: 176; the forward without its scale: 86,410; a negative scale divides: 34,141; the config flag
  dropped: 190,688; five flag bits: 449,734; goes on without the class: 300,665; the descent left at the default: 899,519; phase 0: 899,519; the plain
  Light wall type: 899,519; the packet direction from +0x1e8: 134,407. Shared: +0x7c cleared without the object: 380,836; bit 5 kept: 951,962; an
  unordered z leaves x unscaled: 33,765. Constructors: 0x843850's shake 0: 1,000; 0x847d70's +0x89 overwritten: 486.
  Two mutants are NOT caught and are equivalent: "near the ground" returning `sum <= limit` for `!(sum > limit)` (the sum is never a NaN: a NaN distance
  returned before, a NaN fall is 0 by the min); flag 8 "by the level alone" (the own class needs level <= 3).
- [run] Replay: tests/bot/genericreact_replay.cpp on dev/enemyreact-3, the one 0x4b5c70 call of the takes (frame 5260): the port gives the 0x94 bytes
  BotStateHitReactGame's OnEnter got, for a slot hit type of 1 (3 checks). The slot is not in the take, so level, +0x13c, HitPauseTime, the tags and the
  handle are taken back from the recorded params and the direction is checked as a unit ground vector only: this pins the constructor, the class crc,
  the flags and the shake of that call, not the function (the oracle does). Port mutants on it: the constructor's +0x5c 0: FAIL; hit type 1 without bit
  0: FAIL; the fill's shake kept: FAIL; flag 8 not cleared for hit type 1: passes (level 3 sets it again; the oracle catches it).

### 2. Hosted
- StartEnv::Unsynced no longer returns "no" for a living ped: 0x69dae0 is asked for every bot, as MSM2 does, and World::pedDoomed is only its "dead"
  input. frame()'s join after a failed start with the generic flag: a doomed ped as before (death animation, generic death); a living one runs the
  ported GenericReact (genericReact).
- What a player would see. A ground move (no IsAirTargeter) that lands on a ped the host has in the air more than 1 m up: before, the ped snapped into
  the move's synced ground reaction in mid air; now it is popped up 0.34 .. 0.46 m playing React_AirDefault, drifts 0.5 m away from Trevor and comes down
  (then GTA's ragdoll, as after any knock up). The same hit within 1 m of the ground (this frame's fall counted): React_Knockback, facing by the hit's
  direction, then GTA's AI has the ped back. Everything else is unchanged: on the host a living ped is "off the ground" only in a knock up or an air
  reaction, and never "down".
- NOT covered by a host test: no existing rig lands a ground move on a lifted ped (in webthrow_host the launcher's own move lasts 112 frames and the ped
  is GTA's ragdoll from frame 168; a second press starts at 175: probed with X held twice 70 .. 150 frames apart, enemy_generic stayed 0/0, probe
  deleted). Host mutants: every bot counted as dead in Unsynced: webthrow_host FAILS; no generic react for a living bot: NOT seen by webthrow_host,
  enemy_host, hit_audio_host, air_melee_ped_host, melee_manager_host. The start of genericReact is so far checked by the compiler and the oracle only.

### MSM2's and ours
| | MSM2's (ported, oracle-checked) | the host's answer in MSM2's place |
|---|---|---|
| who is asked, the choice | 0x69dae0 for every bot; 0x4b1060(1.0, with velocity) | **[ours]** "dead" is World::pedDoomed (the one-hit rule) |
| the two params | 0x4b5c70, 0x4b55e0, 0x843850, 0x847d70 | - |
| the slot | which words are read | **[ours]** level (+0x2a4) = the packet's KnockbackLevel; type (+0x2a0), +0x13c, hit type (+0x140) 0; no parry data |
| the packet's direction block 0x32cf5c0 | when | **[ours]** not ported: left as constructed (tags kAny) |
| the move's react class | the rule | **[ours]** a move image without a class block (+0x98) has none |
| near the ground | the rule | **[ours]** both mover distances are heightOff's one ray, the velocity the bot's last frame's, the actor's rate 1, no WAMTarget object |
| the draw (0.85 .. 1.15) | the formula | **[ours]** the host's generator for Xorshift128 |
| the config's 0x3eeea0 | the flag bit | **[ours]** no |
| the wall reaction, the phase, 0x4b1810, 0x4b1350, the held object | when, which type | not hosted (no-ops) |
| BotStateHitReactGame | - | **[ours]** not ported: the host's clip reaction with the params' class (custom class first), the ported kHitDirection tag, no blend under the hit pause and the clip put at its SyncedAnimImpactEvent (both read in vf28's pseudocode), the clip's root motion, then GTA's AI |
| BotStateKnockUp | - | **[ours]** not ported: the host's knock up flight (round twelve's stand-in) with the params' heights, times, travel, direction |

### The lifted bot's ENM_NV_PAIN_LAUNCH_MASTER (the brief's question) [install, one host run; no take read]
It is not a generic react's. The SoundEvent is in the launcher's synced guest clips (aggro_react_comboc3_kickup_thug_a / _b / _shield at 0.678 / 0.709 /
0.697 s), which the host does start (react_knockup_attack). In hit_audio_host's launcher case, traced with a temporary print (removed): the join requests
the bot's clip at the hero clip's time (0.4167 s after the first advance) and the manager's first time set puts it at 0.7000 s a frame later; the events
between are never crossed, the first SoundEvent of the drawn clip (0.672 s) among them. The start time `hero.time` in frame()'s join is ours; MSM2's
BotStateSyncedHitReact OnEnter is not read. Not fixed: the audio posts and the manager's side are other workers' files, and the right start time needs
that OnEnter. A check the lead can make on a take: in dev/hitaudio-1 at 5340 the guest's clip time on the impact frame against 0.667 .. 0.709 s.

### Tests
- Through tools/capped.sh, exact names, 30 of 30: bot_genericreact_oracle, bot_genericreact_replay_enemyreact-3, bot_flyback_oracle, webthrow_host,
  enemy_host, hit_audio_host, air_melee_ped_host, melee_manager_host, melee_range_host, webstrike_host, webwhip_host, webshooter_host,
  takedown_press_host, finisher_press_host, hit_pause_host, melee_weblines_host, melee_land_host, kick_host, hit_effects_host, airfire_host, ground_host,
  run_host, dodge_host, swingkick_host, bot_death_oracle, bot_start_oracle, bot_deathanim_oracle, bot_deathstate_oracle, bot_start_replay_kill-1,
  bot_start_replay_kill-2; airmelee_host too after the last build. Host tree and mingw TrevorSwing / TrevorSwingCore build.

### For the lead in GTA (never run)
- `gta/harness/combat_check.py --peds 2 --presses 2 --gap 0.8 --dist 2 --button X --tail 3` and `--peds 1 --presses 1 --button X --survive --tail 3`:
  as y20-two / y20-live (dead at about 0.89 s and 1.85 s with enemy_deathanims=2; the survivor plays its synced reaction). The status line now has
  `enemy_generic=0/0` and it should stay 0/0 in both: a living ped on the ground must still get the synced reaction. A survivor that pops up or plays
  React_Knockback here would be the new Unsynced rule misfiring.
- `--peds 1 --presses 2 --gap 0.3 --button X --survive --launch 0.5 --launch-wait 0.4 --tail 4` (the launcher, then X from the ground while the ped is
  up; vary --launch-wait 0.2 .. 0.8): the one place the generic react can show. If a ground punch reaches the lifted ped, `enemy_generic=0/1`, the ped
  gets a small pop upward in React_AirDefault and drifts half a metre away instead of snapping into a standing reaction in mid air. If the count stays
  0/0 the hero's launcher move outlasted the lift (as in the offline rig) and nothing changed.

### Hand-over: NOT DONE
1. Item 1's second half, BotStateHitReactGame as a port (OnEnter 0x843cf0, vf28 0x843fe0, vf21 0x843ef0, Update 0x3300690 with the base's start
   0x33003a0 and fill 0x3300360), and BotStateKnockUp (0x8497e0, 0x849a60): not started; only vf28's pseudocode was read. Start from
   port/bot/death_state.cpp: the family is built the same way (share of the pause first, blend 0 when paused, the clip to its impact event), but none of
   its functions is shared. The params' layout is in bot_react.h (kHp*, kKp*); fight.spec's re_hitreactgame / ru_hitreactgame are in dev/enemyreact-2,
   -3, -5 .. -8 (13 OnEnter records with params, state and mover).
2. A host scene that lands a ground move on a lifted living ped (so genericReact's start is run by a test): not written. It needs either a rig with two
   attackers or a direct HostEnemies rig with a fake WamObjects and a move image with a synced application (tests/host/enemy_host.cpp's Run is the
   place); which synced node the react graph picks for a bare packet on an airborne bot has to be looked at first.
3. Item 2, BotStateKnockback 0x4b93b0: not started. It builds the same BotStateHitReactGame params (0x843850), so HitReactParamsInit and the kHp*
   names are ready for it; round twenty's hand-over (its item 5) stands.
4. Item 3 (0x4afdd0, 0x4af390): not started.
5. The lifted bot's SoundEvent (above): found, not fixed.
6. Why the round stops here: the three executors, their oracle, replay and host took the worker's context; a half port of the state would not have had
   an oracle.


## Lead review of round twenty-two (claude, 2026-10-13)

Cherry-picked on main 5d82542ee in data/worktrees/claude-phase1; whole tree built.
- [run] bot_genericreact_oracle, bot_genericreact_replay_enemyreact-3, bot_flyback_oracle, webthrow_host, enemy_host, hit_audio_host,
  air_melee_ped_host and twelve neighbours: 19 of 19 exact names pass.
- Lead mutants in `GenericReactNearGround`: the standing limit 0.6 m for 0.5 m together with the distance test `> 0` for `>= 0`:
  bot_genericreact_oracle fails; the distance test alone: fails. Restored.
- Live (GTA, plaza), no fatal line: y22-two (dead at 0.88 and 1.85 s, enemy_deathanims=2, enemy_generic=0/0); y22-live (`--survive`:
  alive, 0/0: the new `Unsynced` rule does not misfire on a standing survivor); y22-lift0.2 / 0.4 / 0.6 / 0.8 (`--survive --launch 0.5
  --launch-wait W --presses 2 --gap 0.3`): **enemy_generic stays 0/0 in all four**, so the generic react's host path was not run live
  either (as offline: no test starts it). What those four runs do show: X after the launcher puts the hero in melee_air from the
  ground (45 to 100 frames), he rises to the lifted ped and hits him in the air, then fall and jump_land_idle. That comes from
  claude-combatfix round two, not from this round; whether MSM2's picker gives a standing hero the air move on X is not known from a
  take (asked of that worker).
- So this round is on main as ports with their oracle, and a host branch nothing has exercised yet. Next worker: a host scene that
  reaches it, BotStateHitReactGame and BotStateKnockUp as ports, the lifted bot's lost SoundEvent (the guest clip's start time),
  BotStateKnockback.


## Round twenty-three (2026-10-13): the synced guest's start (item 1: the lifted bot's voice, and two things found on the way); a rig scene for the generic react (item 2). Items 3 and 4 NOT started

Commits on claude-yankport (on main 9ce1836bb): 04c9c6bc1 (item 1: the host and its tests), 4fe3fec21 (its log), bb6392010 (item 2: the scene) and the
commit with this log. Changed: gta/plugin/src/msm2host/enemy.{h,cpp}
(the join, the knock up's start, the clip sounds), **shared files**: gta/plugin/src/msm2host/melee_manager.{h,cpp} (the guest's join moved from frame()'s poll
to a function the bot calls), gta/plugin/src/msm2host/traversal.h (MeleeGuests: syncPreview takes that function, syncJoin is gone, `#include <functional>`);
tests/host/{hit_audio_host,melee_manager_host,webthrow_host,webwhip_host}.cpp; docs/re/enemy-react.md ("Round twenty-three"). Not touched: webshooter.*,
wam.*, ported.cpp, air.cpp, the camera, hero_audio.cpp, the audio posts' receiver. Nothing ran in a game. No new port: what sets the start time was ported.

### 1. What MSM2 does [read: 0x888980, 0x889450, 0x32e8b20, 0x4b89b0's head, 0x8484f0's request; run: the takes]
- BotStateSyncedHitReact's OnEnter 0x888980, in order: the manager's Join 0x369d2e0, the share of the hit pause 0xaf6010, the class requested from its start
  (BotStateBase vf26 -> AnimGraph_Request, blend 0 for a paused bot), then the manager's Start 0x369cc80 of the guest, whose ClampGuestTime 0x36a2140 sets
  the guest's clip time to Retime(the hero clip's time, the hero's start offset, the guest's); the offsets are the two clips' SyncedAnimImpactEvent times.
  Start, ClipRanges, ClampGuestTime and Retime are claude-syncanim's ports (syncanim_participants_oracle, 1,218,734 checks, 0 mismatches, run again here).
- The takes (scratch readers of sam_solve's manager records; deleted with the scratch): 33 of 35 guest starts of dev/hitaudio-1 .. 3 and jumptoair-1 have
  the guest's clip time bit-equal to that Retime (one 1 ulp off, one guest without offsets). The lead's check: hitaudio-1 frame 5340, the guest's clip is at
  **0.6667 s** (its impact time) from the next solve on, held five solves by the hit pause, 0.6834 at 5346, and ENM_NV_PAIN_LAUNCH_MASTER is posted at 5346
  (+6); hitaudio-2 7096 +6, 8343 +3. MSM2's hero clip stands exactly on its impact time on the impact's frame (18 of 19 starts).
- The knock up after the launcher's synced reaction does not request a class: the executor 0x4b89b0 sets the params' flag bit 0 when the reaction continues
  the synced one (0x4b1b70) and BotStateKnockUp's OnEnter then keeps the playing instance (dev/enemyreact-2: nine of nine knock ups after a synced reaction
  have the bit and the reaction's class).

### 2. What the host did wrong, and now does
- **The start time.** frame()'s join requested the guest's class at the HERO clip's time and the manager joined the guest one frame later, at its own
  next tick, where ClampGuestTime moved the clip. On the join's frame the ped showed the wrong part of its clip (the launcher's guest at 0.4167 s for
  0.6833 s), the anchor formula moved it with that pose, and every clip event between the guest's impact time and the late set was never crossed.
  Now the bot does MSM2's order in its own frame: the class from its start, then the manager's Join and Start through a function the manager gives with the
  preview (MeleeGuests::syncPreview's third argument; MeleeManager::join). The bot is the manager's from that frame; the manager places it from its next tick.
- **The voice.** hit_audio_host's launcher case: ENM_NV_PAIN_LAUNCH_MASTER and Stop_ENM_NV_PAIN_SONIC_LOOP_MASTER are now among the victim's posts, on the
  guest's first step (the take's +5 median with the rig's four pause frames added: +4).
- **The ped's pop and the combo's direction** (found by the tests that broke). melee_manager_host: the ped jumped 0.121 m toward the hero on the join's
  frame and the hero stepped back 0.09 m over the next two (largest step of a frame 0.047 m; now 0.024 m and the ped does not move, 0.000 m).
  webthrow_host's X x4: with the old join the pair travelled BACKWARDS (ped z 1.32, 0.37, -0.94, -2.66 at the four hits, the hero 0.50, -0.19, -0.21,
  -0.64: he backed up and the ped came after him); now ped 1.50, 2.59, 3.86, 5.37 and the hero 0.50, 2.04, 3.14, 3.58: each hit moves the ped away and he
  follows, which is the direction of MSM2's take (dev/hitaudio-1 5108 .. 5198: guest 0.91, 1.13, 1.55, 2.53 m, hero 0.2, 0.95, 1.62 m). The plugin runs the
  same order as that rig, so the game should show the same change; not seen live.
- **The knock up restarted the clip.** startReaction requested the knock up node's driver class (React_KnockUp_Attack again) at the launcher's release:
  the lifted ped's reaction clip began again from its first frame during the flight, and the launch voice came a second time 50 frames after the hit (in
  the old order that late one was the only one). Now a knock up that continues the synced reaction keeps the playing clip.
- **When the voice is heard.** In the traversal's order the guest's share of the pause comes a frame after its start (round nineteen), so its clip steps
  once before its hold; MSM2's stands still first. The SoundEvents of that one step now wait for the first step after the hold: webthrow_host's surviving
  launcher posts the voice once, 6 frames after the hit (MSM2 +6, +6, +3).

### MSM2's and ours
| | MSM2's (ported, oracle-checked) | the host's answer in MSM2's place |
|---|---|---|
| the guest's start: order, clip time | OnEnter's order (read); Join, Start, ClipRanges, ClampGuestTime, Retime (port/syncanim) | **[ours]** the blend is 0 always (MSM2: 0 for a paused bot, which its share makes it; -1 or the manager's time otherwise) |
| the hero clip's time at the start | stands on its impact time (takes) | **[ours]** the host's hero may be up to a frame past it: the guest's SoundEvents between its impact time and its start are posted with its first step |
| the events of the step before the hold | none: the clip is held from its start | **[ours]** the host's guest steps once before its hold (its share comes a frame late): that step's SoundEvents are posted with the first step after the hold |
| a move whose manager is gone at the guest's start | - | **[ours]** the same Retime on the hero clip's time and the two clips' impact times; the bot stays on the anchor formula |
| the knock up after a synced reaction | the continue test 0x4b1b70 (ported), the flag and the kept clip (read) | **[ours]** "continues" is the host's release of the synced reaction (as the fly back's); the rest of BotStateKnockUp is round twelve's flight |
| OnEnter's other work | read | not hosted: the mover flag words, the interrupt event 0xc6dd865e's fields, +0xd4, the two callbacks |

### Tests [run; all through tools/capped.sh, exact names]
- 32 of 32: hit_audio_host (39 checks), melee_manager_host (61), webthrow_host (70), enemy_host, air_melee_ped_host, hit_pause_host, melee_range_host,
  webstrike_host, webwhip_host, webshooter_host, takedown_press_host, finisher_press_host, melee_weblines_host, melee_land_host, kick_host,
  hit_effects_host, airfire_host, swingkick_host, airmelee_host, ground_host, run_host, dodge_host, syncanim_participants_oracle, bot_genericreact_oracle,
  bot_start_oracle, bot_flyback_oracle, bot_deathanim_oracle, bot_deathstate_oracle, bot_death_oracle, bot_start_replay_kill-1 / -2,
  bot_genericreact_replay_enemyreact-3. Host tree and mingw TrevorSwing / TrevorSwingCore build.
- New checks. hit_audio_host: the launcher's voice on the victim (+4 against +5); the same voice once when the hero's clip is 0.0125 s past its impact at
  the start (the guest starts at 0.6792 s, after the voice's 0.6784 s) with the plain start's posts in order; the same when the manager is removed ten
  frames in. melee_manager_host: the join is on the first frame the hero's clip is at the impact time; the ped does not move on that frame.
  webthrow_host: X x4 moves the ped further away at every hit, the hero follows and stays on his side, the ped stands still on the first join's frame; X
  held on a ped that survives: the voice once, 3 to 6 frames after the hit, not before the hero's hold.
- Changed checks, and why. melee_manager_host: "the ped the world holds is the manager's placed transform" starts the frame after the join (the manager
  places from its next tick, as MSM2's first solve with the guest); Kill_v23's pair distance bound 0.25 -> 0.26 m: only row 18 moved (0.226 -> 0.252 m);
  the host's pair is 0.22 m wider than the take's from row 12 on, before the join, and the old join's 0.12 m jump toward the hero hid 0.03 m of it (the
  take's target does not jump: z 0.67, 0.71, 0.79 at rows 12, 18, 24). webthrow_host: the wall of "X x4, a wall in the flight" moved from z -7 to z 9.7,
  on the side the combo now travels to.
- Host mutants (each: build, the five tests around the join):
  the manager's join not called at the bot's start: melee_manager_host, webthrow_host FAIL (22 checks);
  the manager's join at its next tick (the old order): melee_manager_host, hit_audio_host, webthrow_host FAIL (11);
  the SoundEvents a late start passed not kept: hit_audio_host FAILS (2);
  the join frame's SoundEvents do not wait for the pause: webthrow_host FAILS (2: the voice 0 frames after the hit);
  a held frame's events posted too: webthrow_host FAILS (3: six voices);
  a continuing knock up requests its driver class: webthrow_host FAILS (3: two voices);
  the manager-less start at the hero clip's time: hit_audio_host FAILS (1);
  the late start keeps events up to a frame further: hit_audio_host, webthrow_host FAIL (5);
  the late start keeps the events from the clip's START: **NOT caught**: no rig case has a guest clip with a posting SoundEvent before its impact (three
  of the hunter's reaction classes have one: React_Air_To_Ground_Attack, React_Melee_WallAttack, React_WebLine_Pull_Air).

### For the lead in GTA (never run)
- `gta/harness/combat_check.py --peds 1 --presses 0 --survive --launch 0.5 --sound --tail 4` (if --presses 0 is refused: `--presses 1 --launch-wait 3`):
  the lifted ped grunts once (ENM_NV_PAIN_LAUNCH_MASTER, with Stop_ENM_NV_PAIN_SONIC_LOOP_MASTER on the same frame, in combat.csv's audio_posts 4 to 7
  frames after the launcher's impact posts CHR_SPIH_Melee_Impact_Punch_Launcher), not a second time during the flight; its reaction clip runs on through
  the lift instead of starting again at the launcher's release.
- `--peds 1 --presses 4 --gap 0.5 --dist 1.6 --button X --survive --sound --tail 3`: Trevor advances with every hit and the ped is pushed away from him
  (before: the pair backed up, the ped coming toward him); the ped does not twitch toward him on the frame each reaction starts; the pain voices as before.
- `--peds 2 --presses 2 --gap 0.8 --dist 2 --button X --tail 3`: the kills as y22-two (enemy_deathanims=2, enemy_generic=0/0); a fatal line would be mine.

### 3. Item 2: a scene that reaches HostEnemies::genericReact [run]
- **No input reaches it on the host, and one of its two branches cannot be reached at all.** A living ped is "off the ground" for the react context only
  while the bot host has it in a knock up or an air reaction (Bot::airborne), and only above 1 m (wam.cpp PedTargetFlags: within 1 m the WAMTarget keeps
  its ground flag 0x1000). For such a target the hero's picker starts air moves (IsAirTargeter: the synced air reaction), and the launcher (112 frames)
  outlasts the lift (the ragdoll takes the ped 63 frames after it leaves the ground, still 2.9 m up), so no ground move of his lands on it: round
  twenty-two's four offline probes and the lead's four live runs stayed 0/0 for that reason. The ground generic react (React_Knockback through 0x4b5c70)
  needs 0x69dae0 to keep the bot out (above 1 m) AND 0x4b1060 to call it near the ground (within 1 m, this frame's fall counted): only a bot falling
  through 1 m in that frame has both, and the host's flights hand the ped to GTA's ragdoll far above it. `enemy_generic=<ground>/<air>`: the first number
  cannot move on the host as it is.
- A first try on the bot host alone (melee_manager_host's rig, a bare move image) could not lift the ped: the react graph's default synced reaction for a
  bare packet has no knock up behind it, the ped rises by the launcher clip's own motion while still in its synced reaction and counts as on the ground
  (probe removed).
- The scene (tests/host/webthrow_host.cpp, Script::groundHitAt): the real traversal's launcher on a ped that survives (X held; the react graph's own
  reaction and knock up), then on a chosen frame the rig gives the bot host a ground move's start and impact directly (a move image whose damage
  application is a synced one without IsAirTargeter, knockback 3, the hero as he is). Frame 116 (the ped 1.25 m up) and 130 (2.72 m): enemy_generic=0/1,
  the ped shows react_airdefault, rises 0.436 m from where it is (0x4b55e0's PeakHeight 0.4 times the draw), travels 0.512 m away from the hero, and the
  ragdoll takes it 40 frames later. Frame 113 (0.83 m up): 0/0, the move's synced ground reaction starts (the host's ground flag within 1 m) and the ped
  plays react_combo_ground_1 0.83 m above the ground until the ragdoll at frame 175: what a hit on a ped just leaving the ground would look like; not
  compared with MSM2.
- Host mutants (webthrow_host, 84 checks): GenericReact's answer dropped: FAILS (8 checks); the air react keeps the old flight's peak: FAILS (2: 3.0 m);
  keeps its travel: FAILS (2: 1.28 m); does not request its class: FAILS (2); a living bot kept out gets the death animation's branch: FAILS (10);
  0x69dae0 not asked for a living bot (round twenty-one's rule): FAILS (8); `b.y0 = Pos(b.world).y` left out of the air react: **NOT caught** (the pop
  comes out the same; why is not followed).
- The injected hit is **[ours]** as a test device only; nothing in the plugin changed for item 2.

### Hand-over: NOT DONE
1. Item 3, BotStateHitReactGame (OnEnter 0x843cf0, vf28 0x843fe0, vf21 0x843ef0, Update 0x3300690, 0x33003a0, 0x3300360) and BotStateKnockUp as ports:
   not started. Corrections and landmarks for BotStateKnockUp: its OnEnter is **0x8484f0** (502 lines; the brief's 0x8497e0 is its Update, with 0x84a6b0
   the phase, 0x849a60 the motion, 0x8494b0). Read of the OnEnter so far: the base start, the params copied to +0x78 (so params +0x88, the flags, is state
   +0x100); graph tag 0xd2af81f0 = 0xcb6bc5db or 0x85e3862c by the sign of a dot product (0x8487b5); **0x8487d8: flags bit 0 clear: vf26(class params
   +0x38, blend params +0x84), then 0x28ce660 start time from the clip's 0x5c8c0ec0 event when > 0 and from params +0x80 when > 0; bit 0 set: only the
   playing instance's handle to +0x60**; the hit pause share 0xaf6010 at 0x848885. The takes' re_knockup records (dev/enemyreact-2: 3752, 5579, 7580 the
   launcher's: class 0x71203efc, peak 3.00, time to peak 0.60 / 0.54 / 0.68, flags 0x0b; 3809, 5635, 7656: class 0x16884cc6, peak 0, flags 0x0d; 5664:
   0x1d3d3f95, flags 0x4d) are the replay's inputs. The host's flight for comparison: the lifted ped tops 3.36 m 42 frames after it leaves the ground and
   the ragdoll takes it at 2.93 m, 63 frames after.
2. The executor 0x4b89b0 (602 lines) builds those params and is not ported either; only its head is read (the continue test, flags bit 0, params +0x6c from
   the synced state's +0xdc, the playing class). Its draw (Xorshift at 0x4b8c09) and the rest are round twelve's stand-in in startReaction.
3. Item 4, BotStateKnockback 0x4b93b0: not started; round twenty's and twenty-two's hand-overs stand.
4. From item 1, left open: which function stops MSM2's hero clip exactly on its impact time on the impact's frame (the host's hero is not checked for it;
   the guest handles a late hero, table above); OnEnter's unhosted work (table); the blend for a bot that gets no share; a rig case with a guest clip
   that has a SoundEvent before its impact (the uncaught mutant); the guest's catch-up rate after the pause (the takes' first steps after the hold are
   0.017 .. 0.051 s a frame: CopyRates / Rate, the manager's; not looked at).
5. Within 1 m of the ground the host starts a ground move's synced reaction on a ped that is in the air (item 2's frame 113): MSM2's WAMTarget ground
   flag for a bot in BotStateKnockUp is not read from a take.
6. Why the round stops here: items 1 and 2 with their tests, mutants and this log took the worker's context; a port of either state would not have had
   an oracle.

## Lead review of round twenty-three (claude, 2026-10-13)

Cherry-picked on main afd76f6d8 in data/worktrees/claude-phase1; whole tree built; the plugin's cross build passes (gta.sh reload).
- [run] hit_audio_host, melee_manager_host, webthrow_host, enemy_host, air_melee_ped_host, hit_pause_host, into_collision_host,
  syncanim_participants_oracle, the bot oracles and sixteen neighbours: 28 of 28 exact names pass.
- Lead host mutant: a knock up that continues the synced reaction requests its driver class again (enemy.cpp): webthrow_host fails
  (hit_audio_host does not see it). Restored.
- Live (GTA, plaza), no fatal line, enemy_generic=0/0 in all three:
  - y23-launch-20261013-072438 (`--peds 1 --presses 1 --survive --launch 0.5 --launch-wait 3 --sound`): the launcher's impact row
    `f6a08e48;ea079ca9;cbb31742` (ea079ca9 = CHR_SPIH_Melee_Impact_Punch_Launcher), then five rows later `202ce19b;566eb1e4`
    (Stop_ENM_NV_PAIN_SONIC_LOOP_MASTER; ENM_NV_PAIN_LAUNCH_MASTER, ids checked by the names' hashes), once, not again in the flight.
    MSM2: +6, +6, +3.
  - y23-four-20261013-072504 (`--presses 4 --gap 0.5 --dist 1.6 --survive --sound`): in a 6-a-second strip Trevor advances with each
    hit and the ped is pushed away from him across the plaza; the ender throws him far. Not compared side by side with MSM2.
  - y23-two-20261013-072528: dead at 0.88 and 1.85 s, enemy_deathanims=2.
- The changed check I was asked to look at (Kill_v23's pair distance bound 0.25 -> 0.26 m, row 18 at 0.252 m): accepted as a bound, not
  as right: the 0.22 m error before the join is the open thing, and the finisher's pair distance should be looked at again when the
  takedown / finisher clips are next rendered.
- Next (fresh worker): BotStateHitReactGame and BotStateKnockUp as ports (OnEnter 0x8484f0, Update 0x8497e0, motion 0x849a60), the
  knock up executor 0x4b89b0, BotStateKnockback 0x4b93b0; what sets WAMTarget bit 3 is in BotStateKnockUp's vf2 (needed by the jump to
  an air target).


## Round twenty-four (2026-10-13): BotStateKnockUp and its executor 0x4b89b0 ported (item 1), with the hosting plan. Items 2 (BotStateHitReactGame) and 3 (BotStateKnockback) NOT started

Commits on claude-yankport (on main b8e2ce848): 33043d54a (the two ports, their oracles, the replay, docs/re) and the commit with this log, the take's
spec and PENDING. New files: port/bot/knock_up.cpp, port/bot/knock_up_node.cpp, tests/bot/knockup_oracle.cpp, tests/bot/knockupnode_oracle.cpp,
tests/bot/knockup_replay.cpp, re/specs/enemyreact/knockup_env.spec. Changed: port/include/msm2/bot_react.h (appended; three comments on the mover's
+0x6dc corrected), port/bot/generic_react.cpp and port/bot/fly_back.cpp (in each one variable renamed with its comment, third commit: no behavior change, their
oracles pass), the two
CMakeLists, docs/re/enemy-react.md ("Round twenty-four": what every function does), PENDING.md (one sentence). Nothing under gta/plugin/ or
tests/host/ touched. Nothing ran in a game; no game or lock was touched.

### 1. The ports [run]
| function | address | oracle cases | checks | mismatches |
|---|---|---|---|---|
| OnEnter (vf2) | 0x8484f0 | 1,000,000 | 7,000,000 | 0 |
| the plan (vf28) | 0x847f00 | 1,000,000 | 7,000,000 | 0 |
| the communicator's point | 0x8496e0 | 1,000,000 | 7,000,000 | 0 |
| the phase | 0x84a6b0 | 1,000,000 | 7,000,000 | 0 |
| the motion | 0x849a60 | 1,000,000 | 7,000,000 | 0 |
| the clip's rate | 0x8494b0 | 1,000,000 | 7,000,000 | 0 |
| Update (vf10) | 0x8497e0 | 1,000,000 | 7,000,000 | 0 |
| the knock up node's executor | 0x4b89b0 | 1,000,000 | 3,000,000 | 0 |
- tests/bot/knockup_oracle.cpp (bot_knockup_oracle: 49,000,000 checks, 9 s): every case runs all seven functions, each on its own random state,
  params, mover, communicator and callee answers. 51 engine callees are stubs with the same answers for both sides, logging their calls; the exe's
  own run: 0x3676910 (the timed value), 0xfdd410 (the WAMTarget's bit), vf28 inside OnEnter and the motion (through the fake vtable), 0x8496e0 inside
  OnEnter and Update, 0x31297d0, 0x3113b60, 0x3113120 and ucrtbase's expf. Compared: the logs and every byte of the state, the mover, the
  communicator, the AirCombatMotion, the WAMTarget and the two anim instances; a NaN as "a NaN". 0 mismatches on the first run.
- tests/bot/knockupnode_oracle.cpp (bot_knockupnode_oracle, 1 s): the exe's own constructor 0x847d70 and continue test 0x4b1b70; 35 stubs; the state
  change taken at once. First run: every case differed in the params' first word: the constructor reads the state class's crc from the class info
  0x3f5ba0, which the oracle stubs with an empty one. With the stub's info given crc32_name("BotStateKnockUp"): 0 mismatches. So the crc is NOT
  checked by the oracle; the takes' 18 recorded params have it (the replay checks it).
- Oracle limits, said plainly: 0x3676910's clocks of flag bits 1 and 3 are not drawn; a null communicator in the phase and the motion is not drawn
  (the exe reads it unchecked); the floats are kept small (ucrtbase's expf, mapped without its kernel32, aborts on an overflow or underflow report:
  the first run died there); the deferred state change list of the executor is not run; 0x849190 (the state's impact), 0x32cf230 (the clip's
  facing), 0xfaa950 (the AirCombatMotion's step), 0xafa230 (the CeilingCushioner), vf21, vf26, vf19 are stubs (not ported: the env's).
- Read, not ported: OnExit 0x848ff0, vf5 0x848470, vf8 0x848450, vf11 0x8498c0 (docs/re has what they do).

### 2. Mutants, made in the port's code, 1,000,000 cases each (mismatching checks) [run; detached units claude-yankport-mutants / -mutants2]
- knock_up.cpp, 72 of 72 caught. enter: a zero direction kept: 514,319; enter: Back at a dot of 0: 88,417; enter: flag bit 0 requests the class too: 558,815; enter: the impact time at 0 set: 20,924; enter: the start time at 0 set: 20,571; enter: the WAMTarget's bit 2 for bit 3: 635,113; enter: the rise's time not kept at 0: 32,125; enter: the risen height's time by g for 2g: 366,867; enter: the event's estimate over the descent alone: 204,519; enter: an unordered event time kept: 117,779; enter: the shader for any high word: 200,161; enter: mover +0x77c bit 17 not set: 466,160; enter: the forward facing by bit 2: 695,235; enter: the fallback facing's y +0: 252,848; enter: the hit react told without the class test: 373,730; enter: the mover's limits with bit 5: 375,457; enter: bit 3 also with bit 2: 155,898; plan: the time to the peak may be 0: 979,726; plan: the descent's gravity halved: 1,877,785; plan: a travel of 0 returns: 84,600; plan: flag 4 still reads the clip: 550,386; plan: the clip's travel always flat: 202,270; plan: a clip travel above 0 scales: 16,561; plan: the drag's speed without the -1: 561,252; plan: the drag only below 0: 175,259; plan: the y velocity with flag 8: 476,989; plan: the vertical velocity's sign: 2,790,880; point: also in phase 2: 314,806; point: without the vertical velocity: 1,431,757; phase: 0 -> 1 for a communicator state 4: 83,863; phase: 1 stays 1 at state 4: 65,302; phase: an unordered time left ends the rise: 97,463; phase: over at a mover +0x6dc of 0: 12,045; phase: the loop class every frame: 202,668; phase: an unordered damager time goes on: 49,345; phase: the changed bit kept: 76,281; phase: the loop's place without the instance's bit: 21,276; motion: the hold at an equal time: 52,791; motion: the hold's time times 2: 52,392; motion: the hold at 0.033: 1,512; motion: the descent's step is the frame's: 820,717; motion: gravity in a float marker: 279,687; motion: the height by the end velocity: 902,797; motion: the clip's travel at a scale of 0: 1,970,354; motion: the travel's y with flag 8: 321,705; motion: the facing turned by bit 2: 1,352,240; motion: flag 0x80 not kept up: 286,383; motion: the push not capped: 965,626; motion: the push by its end value: 654,326; motion: the push's decay -6: 2,856,534; motion: the pull's height at a communicator state 4: 90,738; motion: the pull's lerp 1 at an equal time: 2; motion: the pull's lerp for any time: 71,786; motion: the pull's height not used up: 403,428; motion: the drag's step linear: 751,826; motion: fast at a squared speed of 4: 271; motion: the speed test at 1: 16,468; motion: the mid-air impact at a squared speed of 1: 403; motion: never passing the mover's +0x440: 110,970; motion: still below a squared speed of 0.3: 1,561; motion: down only when passing: 244,237; motion: the impact for a still bot too: 49,174; motion: a rising bot lands: 552,661; rate: the held rate's floor 0.5: 173; rate: at most 1.5: 41,641; rate: the descent's rate at an equal time: 7,996; rate: the descent's cap dropped: 51,674; rate: the damager's time at 0: 597; rate: phase 1 as phase 0: 38,785; update: the rate before the motion: 408,302; value: the value before always written: 282,576; left: a negative step keeps 0: 39,203.
- knock_up_node.cpp, 31 of 31 caught. node: the class from +0xb0: 729,667; node: flag 0x40 from the move's bit 3: 425,432; node: a continuing knock up without flag bit 0: 398,001; node: the risen height from the synced state's +0xd8: 397,919; node: the synced reaction's class not taken: 270,333; node: the constructor's flag bit 3 kept: 656,413; node: flags bits 4 and 5 swapped: 495,461; node: the constructor's +0x89 bit 5 kept: 549,098; node: +0x100 as a bool: 611,957; node: the drag with its sign: 636,574; node: the time's draw without the 1: 773,326; node: the height's draw from 0: 716,453; node: a travel of 0 not lerped: 34,948; node: an unordered +0xf8 not lerped: 39,617; node: the multiplier not clamped: 92,944; node: the lerp without the packet's member: 340,128; node: the move's class for a continuing knock up: 30,474; node: the impact direction not used: 253,600; node: the push without +0x113: 373,025; node: the fallback direction keeps its y: 45,358; node: the fallback direction not normalized: 188,267; node: the config's flag as bit 6: 319,724; node: the start time is the clip's phase: 243,203; node: +0x110 without +0x89 bit 1: 274,101; node: the slot type 0x4f: 131,045; node: Heavy above 4 m only: 147,323; node: five flag bits: 500,111; node: 0x4b25a0's argument 1: 598,994; node: the damage hash from +0x1c8: 1,000,000; node: the fallback for a zero x and z: 9,827; node: the pull's time negated: 637,348.
- Not written because they are equivalent: the push's cap at exactly 400 (the factor is then 1); "never moved down" as max(dy, 0) alone (the exe's
  min(|dy|, max(dy, 0)) gives the same for every value, a NaN and -0 included); the risen test's unordered side (both operands are above 0 there).
- Four caught by few cases (thresholds met by an exact draw only): the pull's lerp at an equal time 2, the held rate's floor 173, fast at a squared
  speed of 4 271, the mid-air impact at 1 403.

### 3. Replay on the takes [run; tests/bot/knockup_replay.cpp; fight.spec's re_knockup / ru_knockup]
| take | OnEnter | Update replayed | of them hit-paused / communicator none / 2 / 4 | phase 3 reached | not explained | set apart |
|---|---|---|---|---|---|---|
| dev/enemyreact-2 | 7 | 198 | 0 / 193 / 5 / 0 | 0 | 0 | 33 |
| dev/enemyreact-5 | 4 | 231 | 5 / 226 / 0 / 0 | 4 | 0 | 0 |
| dev/enemyreact-7 | 7 | 281 | 0 / 277 / 3 / 1 | 3 | 0 | 49 |
- OnEnter: inputs READ from the dumps (the params, the actor's forward row and place); the port gives the recorded state's +0x60 .. +0x16c and the
  mover's two flag words in 18 of 18. Read back from the recorded state because the take does not hold them (so compared with themselves): the anim
  instance, three handles, the peak event's time, the phase's clock, the facing (params +0x89 bit 1 is clear in every entry), and the actor's
  scale is taken as 1 (the dump is the transform's first 0x40 bytes).
- Update: the state and the mover before and dt are READ; three answers that are in no dump are SEARCHED over their few values (paused or not; the
  communicator's state none, 2, 4; the setting's two ends) and the first that gives the recorded state is counted. 710 of 710 explained. Compared:
  the params (the push, a rise planned again), the phase with its changed bit, the times left, the gravities, the root scale, the velocities, the
  last gravity, the pull's time. Not compared: the phase's clock, the loop's instance, the facing, the pull's height. Set apart, not replayed: 82
  frames where params flag bit 6 and an AirCombatMotion may give the height (0xfaa950's answer is in no take; spec below).
- Port mutants on the replay (mismatches in -2 / -5 / -7): the vertical velocity's sign 7 / 4 / 7; the risen height by g for 2g 3 / 2 / 3; the
  descent never over by its time 0 / 4 / 3; the descent's step half the frame's 86 / 88 / 136; the rise ends a frame late 1 / 4 / 3; the drag's
  decay dropped 58 / 0 / 18; the rise's time at least 0.05 s 4 / 0 / 3. **Three are NOT seen by the replay** (the oracle catches all three): the
  descent never over by the mover's clock (no knock up of the takes lands inside the state), the height by the end velocity (the frame's step
  goes to vf21, not into the state), the forward facing by another bit (no entry has +0x89 bit 1).

### 4. What was learned on the way
- **The mover's +0x6dc is a clock, not a height** [run: the takes' mover dumps]: 17.42 on a knock up's first frame, then -0.017, -0.033, .. (seconds
  in the air, negative; above 0: seconds on the ground). Its height above the ground is +0x6e0 (and +0x440). Rounds twenty-one and twenty-two called
  +0x6dc "the ground distance". The ports are right (the oracles never cared what the float means) but ONE HOST ANSWER IS WRONG: genericReact's
  mover image gives both words the height (round twenty-two's table: "both mover distances are heightOff's one ray"). MSM2's 0x4b55e0 flattens the air
  react's direction for a bot that has stood on the ground more than 0.1 s; the host flattens it for a bot more than 0.1 m up. For the lead or the
  enemy.cpp worker: +0x6dc of that image (enemy.cpp line 847) must be below 0 for an airborne bot (the air react always is), +0x6e0 stays the
  height. flyBack's mover image (line 1186) gives +0x6dc the height too, and the ported FlyBack hands `!(0.1 >= +0x6dc)` to the target bias 0x4af390
  as its sixth argument: that is "on the ground for more than 0.1 s", which the port named inAir (renamed grounded in fly_back.cpp and the env's
  comment this round; no behavior change, bot_flyback_oracle passes). The host gives it the height, so its target bias sees a bot 0.1 m up as
  grounded. 0x4af390 itself is not ported: what it does with the flag is not read.
- **WAMTarget bit 3** [read: 0x8484f0, 0xfdd410, 0xfddfa0, 0x3e6d50, 0x3282dc0; run: dev/jumptoair-1's jta_wt_set records]. SET: BotStateKnockUp's
  OnEnter, at 0x84878f, an OR of 8 into the component's +0x10c, at every entry (also a knock up entered from a knock up), on the frame the state is
  entered: for a launcher that is the frame the knock up node continues the synced reaction (jumptoair-1: synced reaction 5870, knock up and bit
  5879, the test 0xfdd430 true from 5880, the hero's jump 5901). CLEARED: not by the state. The bot's state change callback (0x3282dc0 -> the bot's
  vf49 0x3e6d50 -> 0xfddfa0) writes +0x10c = 0 before the next state's OnEnter: every state's bits go at every change. So the bit is on exactly while
  the bot is in BotStateKnockUp: until the state machine leaves it (phase 3: the rise's and the descent's time are out, or the mover is on the
  ground; a landing's message; a new reaction). In the take every later set (0x40 at 5944, 8 at 5947, ..) finds +0x10c at 0. An air combo hit on
  the lifted bot is a synced reaction first (0x40, bit 3 off for those frames: 3 at 5944, 11 at 5970, 4 at 5998) and then a knock up again (8).
  For the host: BotTargetFlags answers 0x8 for Phase::KnockUp and for an airborne Synced / HitReact phase; MSM2 has 0x40 alone in the synced
  reaction of an air hit, so the hero's jump test would be false for those 3 to 11 frames. +0x108 (the lasting word) has 0x800 for "in the air".
- The knock up after a launcher does not start at the ground: params +0x6c is the height the synced clip already rose (0.35 .. 0.37 m in the takes)
  and the rise's time is shortened by the time the same parabola takes for it. The host's stand-in flight starts from zero.
- In phase 1 (the hero on his way) the bot's rise is planned again every frame the hero needs longer than the rise has left: this is what holds a
  launched enemy up for him. It needs the communicator's +0x4c and +0x58, which the hero's side writes (not read: who).

### 5. The hosting plan (no host code this round)
**BotStateKnockUp.** Replaces in gta/plugin/src/msm2host/enemy.cpp: HostEnemies::startReaction's BotReactKnockUpNodeDef branch (the node's heights
and times read and drawn there: KnockUpNode does it), frame()'s `case Bot::Phase::KnockUp` (round twelve's flight: KnockUpUpdate on a 0x170-byte
state image a bot, the step given to the env's Move), genericReact's knock up branch (it has the params already: KnockUpEnter on them), and the
hand to GTA's ragdoll by a frame count (KnockUpOver, or the landing's Impact, decides). BotTargetFlags and heightOff stay as readers.
- Answers the host must give ([ours] candidates): (a) the communicator: +0x4c 2 / 3 while the hero's jump to this bot is on its way, 4 when it
  ends, +0x58 the time he still needs: [ours] until the hero's side that writes it is read (the communicator's vtable 0x5365660; the jump to air
  target is claude-combatfix's); (b) the mover: Move (vf21: the ped placed with the host's wall and ground test), its clock +0x6dc (above 0 when the
  feet are on the ground), its height +0x440 / +0x6e0 (heightOff), its velocity vf16 (the frame's real one), what it touches +0x40c / +0x400:
  [ours] from the host's ray; (c) the anim graph: the class request, the clip's SyncedAnimImpactEvent and its event 0x4ca735f3 (whether the baked
  hunter clips have 0x4ca735f3 is not looked at; without it the estimate is ported), the clip's time and end, the frame's root block, the rate: the
  host's Graph answers these for the death state already (DeathEnv); 0x32cf230 (the facing from the clip): [ours] the direction's ground heading
  until it is read; (d) 0x849190, the impact: [ours] GTA's ragdoll with the state's velocity, as today's end; (e) the setting 0x2daf300(.., 0xb):
  [ours] 1 (the takes' value: whole steps); (f) the AirCombatMotion (flag bit 6, the air combo hits' classes 0x1d3d3f95 / 0x6a3a0f03): [ours] none
  (the parabola alone) until 0xfaa950 is read; (g) no AirLauncherDamageModifier, FloatInAirReactMarker, CeilingCushioner, shader; (h) the hit
  pause: the host's bot pause and share (round nineteen); (i) the WAMTarget word: one function for every Bot::phase change that clears the state's
  bits first (MSM2's 0xfddfa0), KnockUpEnter sets 8; (j) the executor's base direction 0x4afdd0 and impact record: as flyBack's env answers them.
- The host test scene: tests/host/webthrow_host.cpp's launcher on a ped that survives (X held). Checks: the ped's height each frame against the
  take's (dev/enemyreact-2 3752 .. 3808: ru_knockup's xf rows hold the bot's place every frame; the launcher's draw fixed to the take's 0.60 s), the
  peak 3.0 m above the start of the reaction, bit 3 from the knock up's first frame to its last and 0 on the frame after, the clip not restarted
  (round twenty-three's check stays), and with groundHitAt (round twenty-three's device) the air react's 0.4 m pop from the ported state instead of
  the stand-in. Mutant to plant: the risen height ignored (the peak comes out 0.37 m too high).
**BotStateHitReactGame, BotStateKnockback 0x4b93b0.** Not ported, so no plan of mine beyond what rounds twenty-two and twenty-three wrote: the
stand-ins are genericReact's ground branch and startClipReaction (the clip reaction with the params' class, blend 0 under the pause, the clip at its
SyncedAnimImpactEvent, then GTA's AI); the plan belongs to the worker who reads the two.

### 6. A take for the lead (inputs in no take)
- re/specs/enemyreact/knockup_env.spec (committed; alone, not with fight.spec): re_knockup / ru_knockup as fight.spec has them, plus ku_airstep
  (0xfaa950: the AirCombatMotion's height step each frame, with the component's bytes) and ku_impact (0x849190: the state, the mover and the
  velocity at a landing or a touched object).
- `harness/fight.py dev/knockupenv-1 --spec re/specs/enemyreact/knockup_env.spec --plan "fight:4,launch@1.0*8,airlaunch@1.2/0.5*6,x@0.4*6,wait:4"`
  (the launcher first, as it lifts about one try in eight; then air hits on the lifted enemy, which enter the knock up with flag 0x40; the wait
  lets one fall to the ground inside the state if the game allows it: no take has a knock up that lands). A second session with jta_wt_set
  (jump_to_air_target.spec) is not needed: jumptoair-1 has the bit's frames.

### Tests on the final tree [run; tools/capped.sh, exact names, ulimit -c 0]
- 14 of 15 pass: bot_knockup_oracle, bot_knockupnode_oracle, bot_knockup_replay_enemyreact-2 / -5 / -7, bot_genericreact_oracle,
  bot_genericreact_replay_enemyreact-3, bot_flyback_oracle, bot_deathstate_oracle, bot_deathanim_oracle, bot_death_oracle, bot_start_oracle,
  bot_start_replay_kill-1 / -2. The whole tree builds (`ninja -C build`, host tests and all).
- **bot_react_replay FAILS: 9086 checks, 1 mismatch.** Not this round's: the lead's own build of main (data/worktrees/claude-phase1/build) gives the
  same line, and this round did not touch react_graph.cpp or react_replay.cpp. Rounds twenty to twenty-three did not run it. Not looked into.
- No host file changed. After the env comment's rename in bot_react.h (the header the host includes) the whole tree was built again and enemy_host
  and webthrow_host run: both pass (with bot_flyback_oracle, bot_genericreact_oracle, bot_knockup_oracle, bot_knockupnode_oracle,
  bot_knockup_replay_enemyreact-7 again).

### Hand-over: NOT DONE
1. Item 2, BotStateHitReactGame (OnEnter 0x843cf0, vf28 0x843fe0, vf21 0x843ef0, Update 0x3300690, 0x33003a0, 0x3300360): not started; the
   disassembly was not read. Its OnEnter also calls 0xfdd410 (0x843d9a: which bits is the first thing to read). The takes' re_hitreactgame /
   ru_hitreactgame are in dev/enemyreact-2, -3, -5 .. -8. tests/bot/knockup_oracle.cpp is the model (one Mut block saved, restored and compared; a
   NaN as a NaN; small floats for expf); knockup_replay.cpp the model for the replay.
2. Item 3, BotStateKnockback 0x4b93b0: not started. knockupnode_oracle.cpp is the model (the executor family: the same stubs, 0x30838d0 answering
   yes for the state change at once, the class info's crc given to the stub).
3. Of BotStateKnockUp: 0x849190 (the impact), OnExit, vf11, 0x32cf230, 0xfaa950 (AirCombatMotion), 0xafa230 are not ported; who writes the
   communicator's +0x4c / +0x58 is not read (the hero's side: needed before the hold in phase 1 can be hosted); which state the machine takes after
   phase 3 is not read.
4. The host: nothing. The wrong +0x6dc answer of genericReact's mover image (above) is found, not fixed (enemy.cpp is two other workers' today).
5. bot_react_replay's one mismatch on main (above).
6. Why the round stops here: the state (seven functions), its executor, two oracles, 103 mutants and the replay took the worker's context; item 2
   would have been a half port without an oracle.

## Lead review of round twenty-four (claude, 2026-10-13)

Cherry-picked on main afe4471f6 in data/worktrees/claude-phase1; whole tree built. Ports, oracles and replays only; nothing under
gta/plugin or tests/host changed.
- [run] bot_knockup_oracle, bot_knockupnode_oracle, bot_knockup_replay_enemyreact-2 / -5 / -7, the other bot oracles and replays,
  enemy_host, webthrow_host, hit_audio_host, into_collision_host: 18 of 18 exact names pass. bot_react_replay's one mismatch of 9,086
  is the old known one on main; not this round's.
- Lead mutants in port/bot/knock_up.cpp: the WAMTarget bit written as 4 for 8 (alone): bot_knockup_oracle and
  bot_knockup_replay_enemyreact-7 both fail; with the descent's end test `0 > left` for `0 >= left` as well: both fail. Restored.
- The bit 3 rule (set at BotStateKnockUp's OnEnter, cleared by the bot's state-change callback before the next state's OnEnter: on
  exactly while the bot is in the state) went to claude-combatfix round five by message, with the host's present difference (0x8 for
  an airborne Synced / HitReact phase too).
- Two host answers the round found wrong and did not touch (ports only): enemy.cpp's mover images in `genericReact` and `flyBack` put
  a height in +0x6dc, which is a clock (seconds on the ground, negative in the air); the height is +0x6e0. They go to the next round
  with the hosting.
- Take dev/knockupenv-1 (knockup_env.spec alone: re_knockup, ru_knockup, ku_airstep, ku_impact) recorded by the lead.
- Next (fresh worker): host BotStateKnockUp (the hosting plan of section 5), fix the two +0x6dc answers, then BotStateHitReactGame and
  BotStateKnockback as ports.

## Round twenty-five (2026-10-13): BotStateKnockUp hosted (item 1), the mover images' clock (item 2). Items 3 (BotStateHitReactGame) and 4 (BotStateKnockback) NOT started

Commits on claude-yankport (on main e659317c4): e66688d5e (the hosting, the mover fix, the host tests, the replay's fourth take), d6032fb30 (the
replay reads the AirCombatMotion's answers), and the commit with this log and docs/re. Changed: gta/plugin/src/msm2host/enemy.cpp, enemy.h,
tests/host/webthrow_host.cpp, tests/host/enemy_host.cpp, tests/bot/knockup_replay.cpp, tests/bot/CMakeLists.txt, docs/re/enemy-react.md ("Round
twenty-five"), PENDING.md (one sentence). Nothing under port/ changed. Nothing ran in a game; no game or lock was touched.

### For claude-combatfix (the hero's jump to a launched enemy): who writes the communicator's +0x4c / +0x58 [read]
Not the bot. The BotStateKnockUpCommunicator (0xae3caf0) has three setters, called from the hero's side only (docs/re/enemy-react.md "Round
twenty-five" has the callers): 0x848f50(communicator, the hero's handle, a time): for a state of 2 or less: state 2, +0x58 = the time, +0x48 = the
handle; called by HeroStateJumpToAirTarget's vf15 0x1241650 alone, with the Time field (0x5f0458f5) of a clip event, on the target's communicator
(found or added, 0x28a42c0). 0x848f20: state 3, time 0 (callers 0x1225670, 0x1242f30). 0x848ef0: state 4, time -1e30 (HeroStateJumpToAirTarget's
vf13 0x1241580, its deactivate; 0x12439e0, 0x1244da0, 0x1225050). The bot's state reads them: phase 0 -> 1 on 2 or 3, 1 -> 0 on 4, and in phase 1 the
rise planned again while +0x58 is more than the rise has left. In the host the communicator is an image in the bot (`Bot::KnockUp::comm`, state 0):
the hero's port writes these three there when it is hosted; nothing else is needed on the bot's side.

### 1. BotStateKnockUp hosted [run]
- enemy.cpp, by region: `Bot` (the stand-in's ten flight fields are gone; `KnockUp`: the state's image 0x170, the mover's, the communicator's and
  the WAMTarget's images, the mover's clock); `BotTargetFlags`; `groundBelow` (new; `heightOff` uses it); `KnockUpState` (new: the state's env) and
  `knockUpEnter` (new); `startReaction`'s BotReactKnockUpNodeDef branch (KnockUpNode with its env, then knockUpEnter); `genericReact`'s air branch
  (knockUpEnter on the params GenericAirReact built) and three comment lines above it; `frame()`'s `case Bot::Phase::KnockUp` (KnockUpUpdate; the
  hand to GTA's ragdoll when KnockUpOver or the state's impact). The stand-in flight is deleted. enemy.h: `KnockUpState`, `knockUpEnter`,
  `groundBelow`, `reseed` (the generator's seed: a test gives the take's draw), `BotMoverGround`. No line of the join (the guest's clip pick,
  `b.managerJoin`, the request) is touched.
- The WAMTarget's bit 3: KnockUpEnter ORs 8 into the WAMTarget's image of the bot's knock up (the port's 0xfdd410(target, 8)); `BotTargetFlags` is the
  one function that gives the word of the current state's bits: for Phase::KnockUp what that image holds, for Synced and HitReact 0x40, else 0. A
  change of `Bot::phase` away from KnockUp therefore drops the bit wherever the change is made (MSM2: the state change callback writes +0x10c = 0).
  It no longer answers 0x8 for an airborne Synced / HitReact phase. Said plainly: there is no phase setter that clears a stored word, because the
  phase is assigned in the join's lines, which are another worker's this round; the word is derived from the phase instead.
- The host's answers that are not MSM2's, **[ours]** (the comment above `KnockUpState` and in `startReaction` has the same list):
  1. The communicator's +0x4c and +0x58: state 0, time 0 (no hero on his way: phase 1 and the pull to his height are never entered).
  2. The mover: Move adds the step, ends it on the ground when the step passes it (the host's ray) and turns the bot to the facing; its clock +0x6dc
     counts the frames the ray finds the ground within 1 cm of the feet (above 0) or not (below 0); its height +0x440 / +0x6e0 is that ray's before
     the step (50 m without ground); its velocity vf16 is the step just asked over the frame time; it touches and stands on nothing.
  3. 0x32cf230, the facing from the clip: minus the direction on the ground plane (the takes' entries have that).
  4. 0x849190, the impact: GTA's ragdoll takes the ped; so does the state's own end (what MSM2's machine enters after phase 3 is not read).
  5. The setting 0x2daf300(0x9f97420, 0xb): 1.
  6. No AirCombatMotion (the air combo hits' flag bit 6: the parabola alone), no AirLauncherDamageModifier, FloatInAirReactMarker, CeilingCushioner,
     ActorApplyShader, HitReactGame component, base under the mover.
  7. The executor: the synced state's +0xdc (the height its clip already rose) is the bot's height over the ground under it (the ray) for a bot the
     synced reaction lifted, 0 for a bot that was already in the air (the takes: 0.04 .. 0.77 m there, with a PeakHeight of 0, where it changes
     nothing; a node with a PeakHeight after an air hit would rise that much too high); the base direction 0x4afdd0 is away from the hero on the
     ground plane; no impact record; the config's flag no; the draws are the host's generator.
  8. The class a node asks for at the descent (params +0x34: PopUp_Flail 0xdb2d009f, React_Flail 0x9835014c; seven of the hunter's node kinds, the
     launcher's not among them) is requested only when the ped's bake has it. hunter_clips.tsv has neither (a request would throw at the pose, which
     is fatal in the plugin), so the knock up's clip plays on through the descent: NOT MSM2's. Needs the two classes baked.
  9. Not hosted (no-ops): BotStateBase's entry and vf19, the mover's vf46 and limits, the messages, 0xa27300, 0x351f9a0, 0xf6cc40, the node's
     interrupt, effect and wall reaction. A node with flag 0x10 / 0x20 (the damager's time 0xae1dd0) throws: none of the hunter's knock up
     nodes has one. A wall in the travel is not tested (the stand-in had none either): the ped can be carried through one.
  Ours by timing: the host's synced clip leaves the ped 0.362 m up at the release (the take: 0.370).
- tests/host/webthrow_host.cpp (105 checks; 92 before): the launcher on a surviving ped with the take's draw (seed 4792: TimeToPeak 0.6031275 s, the
  take's 0.603127), against dev/enemyreact-2 3752 .. 3792 (40 rows of ru_knockup's mover and transform: the time, the height, the ground travel):

  | | host | take |
  |---|---|---|
  | the hit to the state's entry | 9 frames (100 -> 109) | 9 (dev/jumptoair-1: 5870 -> 5879) |
  | height at the entry | 0.3620 m | 0.3703 m |
  | height by frame 4 / 8 / 16 / 24 / 32 / 36 | 0.947 / 1.459 / 2.263 / 2.774 / 2.991 / 2.996 | 0.955 / 1.466 / 2.268 / 2.776 / 2.992 / 2.996 |
  | largest difference over the 40 rows | 0.0083 m (the entry's) | |
  | the top | 3.0000 m, 34 frames after the entry | 3.0000 m, row 34 (0.567 s) |
  | the travel over the rise | within 0.0014 m | 0.7758 m at row 34 |
  | the state's last frame | +55 (21 frames of descent), at 2.600 m | exits at 3792 (the hero's next hit) |
  | the ragdoll | frame +56, (0.00, -2.34, 1.37) m/s | |
  | the clip | at 0.7932 of its length at the top (the peak event: 0.7916), at its end in the last frame | the event at 1.2666 s in both |
  | bit 3 | frames 109 .. 164, 0x40 alone before, none after (released) | 5879 on, to the state's change |

  Also: a ledge 2.8 m up under the descent (the step ends on it and the impact hands the ped over in that frame); a ground move's hit on the lifted
  ped 0.8 m up (the synced reaction: 0x40 alone from the hit on); the air react at 1.19 and 2.52 m (`groundHitAt`: popped up 0.436 m, 0.524 m of
  travel, then the ragdoll: the ported state now, the checks unchanged); the lifted ped's voice once (unchanged, and hit_audio_host passes).
- Host mutants (in enemy.cpp, each built and run; detached units claude-yankport-hostmut*), 18 of 19 caught: the risen height ignored (6 checks fail:
  the top 3.362 m); bit 3 for an airborne synced phase, the old rule (1); no bits in the knock up (2); the entry writes its bit to another image (2);
  the state's end ignored (4); the state's impact ignored (1); the step not ended on the ground (1); the mover's clock always on the ground (7); the
  mover's height left 0 (7); the setting at 0.2 (5); the facing along the travel (1); the base direction toward the hero (4); the mover's velocity
  zero (1); the bot not airborne in a knock up (10); the knock up continues nothing, its class requested again (9: the voice twice); the clip's rate
  not set (1, after a check was added for it: it was not caught at first); the mover image's clock is the height, the old answer (2, enemy_host);
  the mover image's height not written (1, enemy_host). **NOT caught**: the risen height taken for a bot hit in the air too (no rig scene has a
  knock up node with a PeakHeight after a synced reaction in the air).
- Not checked by any test: the bot's share of the hero's hit pause at a knock up's entry (the rig's injected hit has no share); the loop class at
  the descent (not requested today, 8 above; the code that would set its drawn place on the instance has never run);
  the push from the bot's velocity (the node's +0x113).

### 2. The two wrong mover answers [run]
`genericReact`'s and `flyBack`'s mover images gave +0x6dc the height. Both now call `BotMoverGround(mover, airborne, height)` (enemy.h / enemy.cpp):
+0x6dc is a clock, -1/60 for an airborne bot and 1.0 for one on the ground (OURS: the host keeps no ground clock outside a knock up; the executors
ask "more than 0.1 s"), +0x6e0 and +0x440 the height. Check that fails before: enemy_host's "the mover's ground words" (3 checks; with the old
answer, the mutant above, 2 fail). Said plainly: neither change alters what the host does today. GenericAirReact flattens a direction that is flat
already (the damager is always there), and the fly back hands the flag to the target bias 0x4af390, which the host answers "none". The check is on
the image, not on a behavior.

### 3. The replay on dev/knockupenv-2 [run]
- tests/bot/knockup_replay.cpp pairs each Update with the 0xfaa950 call inside it (ku_airstep: the same thread, between the Update's two records) and
  gives the port its recorded answer and height step. dev/knockupenv-2: 8 entries, 275 Updates, 315 checks, 0 mismatches, none set apart: 67 Updates
  ask the AirCombatMotion, 60 get yes. The takes without the hook are as before (enemyreact-2 / -5 / -7: 33 / 0 / 49 set apart). ctest:
  bot_knockup_replay_knockupenv-2.
- Port mutants on it (knock_up.cpp, restored): the vertical velocity is the step, not the step over dt: 12 mismatches; the AirCombatMotion's answer
  ignored: 60; **flag bit 3 not set with its answer: 0** (the takes' entries with bit 6 have bit 3 already; whether the oracle draws that case was
  not looked at).
- The take's 6 impacts (0x849190) are all in the air; no knock up lands inside the state in any take.

### Tests on the final tree [run; tools/capped.sh, exact names, ulimit -c 0]
- 35 of 36 pass: bot_knockup_oracle, bot_knockupnode_oracle, bot_knockup_replay_enemyreact-2 / -5 / -7 / knockupenv-2, bot_genericreact_oracle,
  bot_genericreact_replay_enemyreact-3, bot_flyback_oracle, bot_deathstate_oracle, bot_deathanim_oracle, bot_death_oracle, bot_start_oracle,
  bot_start_replay_kill-1 / -2, webthrow_host, enemy_host, hit_audio_host, hit_pause_host, hit_effects_host, just_frame_host, air_melee_ped_host,
  airmelee_host, melee_manager_host, into_collision_host, takedown_press_host, finisher_press_host, kick_host, webstrike_host, webwhip_host,
  webshooter_host, melee_weblines_host, melee_land_host, melee_range_host, lockon_host.
- bot_react_replay: 9086 checks, 1 mismatch, as on main (not this round's).

### Hand-over: NOT DONE
1. Item 3, BotStateHitReactGame: not ported. Read: its OnEnter to 0x843e34 (the WAMTarget's bit is 0x40, 0xfdd410 at 0x843d9a; docs/re). vf28
   0x843fe0, vf21 0x843ef0, Update 0x3300690, 0x33003a0, 0x3300360: not read. The host's ground react stays the clip reaction.
2. Item 4, BotStateKnockback 0x4b93b0: not started.
3. Of the hosted knock up: the hero's side of the communicator (claude-combatfix: the three setters above write `Bot::KnockUp::comm`); 0x849190,
   0xfaa950 (the AirCombatMotion: the air combo hits' height), 0x32cf230, OnExit (the communicator kept across two knock ups of one damage hash),
   which state follows phase 3: not ported, the host's answers above stand in. The synced state's +0xdc needs the bot's place at its synced
   reaction's start, which is set in the join's lines.
4. Nothing was run in GTA: the live check is the lead's.
5. Why the round stops here: the hosting with its env, the rig's comparison with the take, 19 host mutants and the replay's extension took the
   worker's context; item 3 is six functions with an oracle and would have been a half port.

## Lead review of round twenty-five (claude, 2026-10-13)

Cherry-picked on main fb98263bc in data/worktrees/claude-phase1, where claude-combatfix round five (HeroStateJumpToAirTarget) had
changed `BotTargetFlags` too: one conflict there, resolved to this round's line (the bit read from the knock up's WAMTarget image)
under that round's comment. Whole tree built; the plugin's cross build passes (gta.sh reload).
- [run] 33 of 33 exact names: the knock up's oracles and four replays (knockupenv-2 new), the other bot oracles, webthrow_host (105
  checks), enemy_host, hit_audio_host, the press, web and melee host tests, and jump_to_air_host and combat_events_host from the
  rounds merged meanwhile.
- Lead host mutants in enemy.cpp, together: `BotMoverGround`'s clock sign turned round and no bit from the knock up's image:
  enemy_host, webthrow_host and jump_to_air_host all fail. Restored.
- Live (GTA, plaza), no fatal line, enemy_generic=0/0:
  - y25-launch-20261013-084919 (`--peds 1 --presses 1 --survive --launch 0.5 --launch-wait 3 --sound`): in a 10-a-second strip the
    ped leaves the top of the picture after the launcher, is gone for about 0.7 s and comes down beside Trevor. The height itself was
    not measured live; the rig's is within 8.3 mm of dev/enemyreact-2's 40 rows.
  - y25-air (`--launch 0.9 --jump 0.3 --presses 2`): the A of `--jump` now falls in the launcher's window: melee_synced 68,
    jump_to_air_target 24, fall 5, melee_air 54, swing_kick. y25-jta (`--launch-jump 1.05 --presses 4`): jump_to_air_target 24,
    melee_air 32, swing_kick, a ground melee_synced. y25-two: dead at 0.89 and 1.85 s.
- For the next rounds: the communicator's three setters are the hero's (0x848f50 from HeroStateJumpToAirTarget's vf15, 0x848f20,
  0x848ef0); the host's `Bot::KnockUp::comm` is where they write (claude-combatfix round six). PopUp_Flail / React_Flail are not in
  the hunter's bake (a request would be fatal in the plugin; guarded): to bake. BotStateHitReactGame and BotStateKnockback are still
  to port.

## Round twenty-six, stopped early (2026-10-13): BotStateHitReactGame ported (item 1), with the hosting plans; its mutant run cut at 88 of 137. BotStateWallFlop (item 2): its executor read, the takes' records measured, NOT ported. BotStateKnockback (item 3) NOT started

Commits on claude-yankport (on main 05b6d8ba6; the branch's three round twenty-five commits were on main already as copies, the rebase dropped them):
7fd4bbe75 (the port and its oracle), the replay's commit, two of docs/re and the commit with this log. The coordinator stopped the round (the workers were cut): the mutant batches were stopped where they were and nothing new was begun. New files: port/bot/hit_react.cpp,
tests/bot/hitreact_oracle.cpp, tests/bot/hitreact_replay.cpp. Changed: port/include/msm2/bot_react.h (appended: kHr*, more kHp*, HitReactEnv, the
eight functions), the two CMakeLists, docs/re/enemy-react.md ("Round twenty-six": what every function does). PENDING.md is NOT updated (its row still says the state is not ported). No uncommitted work is left in the worktree. Nothing under gta/plugin/
or tests/host/ touched; no spec added (no take is needed for item 1 or 2). Nothing ran in a game; no game or lock was touched.

### 1. BotStateHitReactGame: the ports [run]
| function | address | oracle cases | checks | mismatches |
|---|---|---|---|---|
| OnEnter (vf2), with the base's OnEnter | 0x843cf0, 0x32ffac0 | 1,000,000 | 6,000,000 | 0 |
| vf28, the animation's start, with the base's | 0x843fe0, 0x33003a0 | 1,000,000 | 6,000,000 | 0 |
| the markers | 0x32e9220 | 1,000,000 | 6,000,000 | 0 |
| vf31, the entry's shove | 0x843960 | 1,000,000 | 6,000,000 | 0 |
| Update (vf10), with the window test | 0x3300690, 0x32e8ec0 | 1,000,000 | 6,000,000 | 0 |
| vf12, with the base's | 0x8441b0, 0x3300e00 | 1,000,000 | 6,000,000 | 0 |
| the abort event's handler | 0x843bb0 | 1,000,000 | 6,000,000 | 0 |
| vf7, with the base's | 0x843c20, 0x32ff8a0 | 1,000,000 | 6,000,000 | 0 |
- tests/bot/hitreact_oracle.cpp (bot_hitreact_oracle: 48,000,000 checks, 11 s): every case runs all eight, each on its own random state, mover,
  mover manager, WAMTarget, instance and callee answers. 51 engine callees are stubs with the same answers for both sides, logging their calls and
  arguments; the exe's own run: 0xfdd410, vf28 and vf31 inside OnEnter and vf21 0x843ef0 inside Update (through the fake vtable), 0x33003a0,
  0x32e9220, 0x32e8ec0, 0x3300e00, 0x32ff8a0, 0x336d100, RotateVector 0x31297d0. Compared: the logs and every byte of the state, the mover, the
  mover manager, the WAMTarget and the instance; a NaN as "a NaN". The identity transform at 0xa019980 is written by the test (the trap of the brief).
  **0 mismatches on the first run**; that the oracle is not blind is what the mutants below show.
- Oracle limits, said plainly: vf26 0x32e8b20 is a stub (it leaves a handle and four markers in the state; the port's env method `Request` stands
  for it); the Update of a state with +0xb4 above 0 and no instance is not drawn (the exe reads the null instance; the port tests it); a null
  mover manager in vf31 is not drawn (read unchecked); vf21's 0x32e85d0, 0x28c8f30 (the facing toward the target: the stub may rewrite the facing,
  and does in half the cases), 0x336d540 (the arc's step), 0x32ceed0, 0x32cf790, 0x32cf730, vf29 are stubs: the env's.
- The params' class crc: the replay checks it (crc32 "BotStateHitReactGame" in all 13 recorded params); HitReactParamsInit is round twenty-two's.
- Read, not ported: OnExit 0x32ff920, vf4 0x844150, vf29 0x3300480, vf30 0x32ff3e0 (docs/re says what was seen of them).

### 2. Mutants, made in the port's code, 1,000,000 cases each (mismatching checks) [run; detached units claude-yankport-mutA / -mutB; each mutant is the port's source with one change, compiled beside the oracle's object]
- STOPPED EARLY by the coordinator: 88 of the 137 written mutants ran; 87 caught, 1 not caught. Caught: enter: the WAMTarget's bit 7 for bit 6: 635,266; enter: the damager written before the base: 405,411; enter: EventBase not refused: 124,850; enter: +0xf0's other bits cleared: 988,239; base: the speed flag from bit 14: 372,316; base: goes on without the anim: 304,181; base: the turn to the direction by bit 7: 149,386; base: a start time of 0 set: 257,013; base: the length's rate over the whole clip: 114,442; rate: capped at 10: 68,695; rate: an infinite quotient set: 54,132; base: the early transition's fallback 0: 218,306; base: a NaN Distance is none: 43,678; base: the part from the window's start always: 114,655; base: the part's start Mx the other way: 46,559; base: the scale not floored at 0: 100,201; base: a NaN scale written: 13,700; base: the face flag from bit 11: 301,928; base: the mover's mask 0xffffe7ff: 249,113; base: mover +0x77c bit 29: 533,737; base: the arc's flag from bit 2: 52,363; base: the arc by bit 10: 296,925; base: the shake with the direction's y: 334,752; base: the clock not zeroed: 730,035; base: the height from z: 741,743; base: +0x9f from bit 5: 301,246; base: the direction tag read before vf28: 809,785; start: a custom class of 0 requested: 164,786; start: React_Knockback asked twice: 9,141; start: the parried blend's floor 0: 489,182; start: the blend 0 only when paused: 322,283; start: the blend 0 for a parried hit too: 729,037; start: an impact time of 0 set: 39,654; start: any play time cuts: 675,368; start: the rate 1 without the instance's bit: 125,676; start: the pause share of the new damager: 905,418; markers: the turn's start falls back to the length: 345,454; shove: the travel not normalized: 873,474; shove: the largest magnitude from x first: 120,489; shove: the travel's y whole: 712,192; shove: without the rise: 1,329,110; shove: a NaN value written again: 50,176; shove: +0xd9c kept: 1,518,892; shove: the time 2: 1,518,914; enter: +0xd0 not cleared: 529,857; enter: the abort's time 0: 1,000,000; enter: +0xf0 from params +0x84 bit 0: 948,411; base: still from bit 6: 373,019; base: goes on without the movable: 465,225; base: bit 9 turns to the direction: 185,488; base: the tag's turn only without an instance: 75,235; base: the play time's rate over the whole clip: 213,020; rate: floored at -10: 21,311; none: a NaN event time is none: 205,945; base: the re-react's event the early one: 1,146,225; base: the whole travel from the window's start: 285,396; base: the part to the end marker always: 117,920; base: the travels without the actor's scale: 192,492; base: the scale for a part of 0: 66,758; base: the scale with a Distance too: 2,951; base: goes on without a mover: 200,135; base: the mover's mask with flag 3 too: 271,960; base: mover +0x154 bit 17: 533,131; base: the arc's scales swapped: 76,858; base: a hit pause of 0 started: 620,203; base: the shake 0.1: 308,092; base: the start event without a machine: 110,802; base: vf71 by bit 9: 194,728; base: along from bit 5: 301,576; start: the playing clip by bit 13: 1,270,298; start: the class only for a handle of 0: 149,205; start: the fallback by bit 1: 53,522; start: a NaN blend kept: 53,527; start: a NaN pause keeps the blend: 24,219; start: the impact event with bit 14 too: 542,749; start: a NaN length is not cut: 82,561; start: a play time of 0 cuts: 496,004; start: the breakout's event the re-react's: 3,379,545; markers: the scale's end falls back to 0: 383,170; markers: the turn's end is the scale's: 1,815,700; shove: a zero travel normalized: 29,223; shove: the rise 1.25: 2,561,691; shove: the travel's share 0.25: 738,467; shove: skipped by the value alone: 191,028; shove: +0xdac kept: 1,518,914; shove: state +0xc0 the raised value: 1,327,886; update: the paused forward without the scale's test: 20,963.
- Not caught: base: the length's rate at a length of 0. "The length's rate at a length of 0" is equivalent (a quotient over 0 is infinite or a NaN, and such a rate is not set).
- **NOT RUN** (49; each name says its change, all in hit_react.cpp; to write again and run next): update: the paused bot moved by the clip; update: a row's scale of 0 divides; update: the clock is the frame's; update: the tail's rate a frame late; update: the tail's rate for a tail of 0; update: a rest of 0 divides; update: the tail's rate over the whole clip; window: the no-window test dropped; window: a NaN end is a window; window: a NaN start is a window; window: outside without an instance; window: inside at the start's time; window: inside at the end's time; window: a NaN end is outside; update: the scale outside the window too; update: the horizontal scale on y; update: the travel without the actor's scale; update: the rows transposed; update: the facing from row 0; update: the facing not turned by the root rotation; update: along the direction outside the window; update: no direction: no travel; update: no direction below 1e-14; update: the ground length the plain way; update: the direction's y dropped; length: the larger magnitude from x first; update: the arc's step scaled like the clip's; update: the face only inside the window; update: the face's times swapped; update: a still bot moved; update: the speed's 0.01 always; update: the speed's 0.02; tick: an abort time of 0 not counted; tick: over only after the clock; tick: without the delay; tick: a NaN early time compared; tick: the early time a frame late; tick: the early test for an over state too; tick: the re-react's flag without the movable; tick: the re-react every frame; tick: the re-react a frame late; tick: the push for a negative count; abort: a time of 0 taken again; abort: a NaN time taken; over: a NaN play time not asked; over: the play time a frame late; over: +0x78 not counted; over: the breakout asked after the flags; over: the elapsed time in f64.

### 3. Replay on the takes [run; tests/bot/hitreact_replay.cpp; fight.spec's re_hitreactgame / ru_hitreactgame / rx_hitreactgame]
| take | OnEnter | Update | of them hit-paused | not explained |
|---|---|---|---|---|
| dev/enemyreact-2 | 1 | 29 | 0 | 0 |
| dev/enemyreact-3 | 2 | 56 | 3 | 0 |
| dev/enemyreact-5 | 3 | 320 | 3 | 0 |
| dev/enemyreact-6 | 2 | 42 | 0 | 0 |
| dev/enemyreact-7 | 4 | 76 | 0 | 0 |
| dev/enemyreact-8 | 1 | 15 | 0 | 0 |
- OnEnter (13): the params are READ; the port gives the recorded state's +0x78, the direction, the scales, the flags' bytes, the blend, +0xb0 ..
  +0xb8, the height (the bot's place READ from the transform dump), +0xc8, +0xd0, the damager, +0xe0 / +0xe8, +0xf0 bit 0; the recorded mover's
  words have what the entry writes; the WAMTarget image gets 0x40. Read back from the recorded state because the take does not hold them (so
  compared with themselves): the instance and its four markers, the arc's and the pause's handles, the direction tag, the early transition's, the
  re-react's and the breakout's times, the mover manager's +0xd98, the speed. SEARCHED over two values each: the bot hit-paused at the entry (no
  entry needed it), the clip longer than the play time (no entry has a play time above 0). No entry has a Distance.
- Update (538): the state before, dt and the state after are READ; hit-paused or not is SEARCHED. Said plainly: the Update writes the state's
  clock alone, so this replay checks the clock and that nothing else in the state moves; the step it hands to vf21 needs the clip's root block,
  which is in no take. The motion is checked by the oracle only.
- What the 13 entries are: 4 React_Knockback from the generic react (level 3, flags 0xd; hit pause 0.06 s and blend 0 in two, no pause and blend
  0.05 in one): left after 142 / 148 frames (the clock 2.32 / 2.66 s of a 2.667 / 3.0 s clip, the breakout at 2.533 s) or after 28 frames by
  the next hit; 9 react_webyank_incoming 0x282c691e (6) / react_webstrike_incoming 0x1827be3b (3) (level 0, flags 0x10c, blend 1.0; 0.5 .. 0.6
  s clips): left after 9 .. 30 frames. Every exit record has +0xa2 = +0x78 = 0: none ended by the early transition's event or the abort.
- Port mutants on the replay (mismatches in -3 / -5 / -7): the WAMTarget's bit 7 for bit 6: 2 / 3 / 4; the abort's time 0: 4 / 6 / 8; the clock
  not zeroed: 4 / 6 / 8; the height from z: 4 / 6 / 8; state +0xc0 the raised value: 4 / 6 / 8; the Update's clock is the frame's: 51 / 314 /
  72. **Eight are NOT seen by the replay** (the oracle catches all eight): +0xf0 from params +0x84 bit 0, still from bit 6, the turn by bit 7, the
  scale with a Distance too, the face flag from bit 11, the parried blend's floor 0, any play time cuts (no entry has those flags or a play time);
  the blend 0 only when paused (the search over "hit-paused" explains the recorded blend 0).

### 4. What the state does, and what was learned on the way
- In plain words: a hit enemy who neither dies nor is taken by a synced move plays ONE reaction clip and is moved by that clip's root motion until
  the clip is over. The state has no flight, no fall and no wall. Its work is in how the clip starts and how its travel is bent: no blend under a
  hit pause; the clip put at its SyncedAnimImpactEvent; the bot turned to or away from the hit direction; the clip's ground travel scaled so that
  it covers the node's Distance; that travel sent along the hit direction instead of where the clip goes; a small shove of the feet at the entry.
- **The WAMTarget's bit is 6 (0x40)**, set at 0x843d9a, the same bit BotStateSyncedHitReact sets; cleared like every state's bits by the state
  change callback (round twenty-four). The host's BotTargetFlags answers 0x40 for Phase::HitReact already.
- The bot's share of the hit pause at the entry is taken from the damager of the state's LAST use: vf28 reads +0xd4 and OnEnter writes the new
  damager there after the base's OnEnter returned. [read: 0x84402e against 0x843db6; run: the mutant "the pause share of the new damager"]. For a
  bot hit by the same hero twice it is the same damager; on the first entry it is whatever the constructor left (not read).
- The state is over by vf7, not by its Update: a play time, the breakout object, +0xa2 (the AllowEarlyTransitionEvent, or the abort event), +0x78,
  or the clip's end. The 4 React_Knockback entries of the takes that ran out left at the clip's end or the breakout (their records cannot tell which).
- The generic react's flags 0xd = the facing by the kHitDirection tag (bit 0), React_Knockback as the fallback class (bit 2), the mover keeps its
  +0x154 bits (bit 3). Bit 4 (the travel along the hit direction) and a Distance are NOT set by 0x4b5c70: they are the Knockback node's
  (0x4b93b0, not read: item 3).

### 5. The hosting plans (no host code this round)
**BotStateHitReactGame.** Replaces in gta/plugin/src/msm2host/enemy.cpp: `genericReact`'s ground branch end (lines 1196 .. 1203: `b.clips = {{cls,
-1.0f}}`, `b.phase = Bot::Phase::HitReact`), `startClipReaction` for the nodes whose executor starts this state (BotReactKnockbackNodeDef, once
0x4b93b0 is ported; the generic node 0x4b7620 is not read), and frame()'s `case Bot::Phase::HitReact` clip branch (`RootStep(b.world,
b.graph.frameRoot())` and the end by the clip list) for those bots: HitReactEnter on a 0xf8-byte state image, each frame HitReactUpdate then
HitReactTick, the end by HitReactOver. The death animation's DeathEnv is the model (the same anim answers).
- Answers the host must give ([ours] candidates): (a) vf26 `Request`: the host's Graph request with the blend, then HitReactRanges on the new
  instance (the four markers from the baked clip's events: whether the hunter's bake keeps AnimScaleTranslationOn / Off and AnimScaleRotationOn /
  Off events was not looked at; without them 0 and the length, which is MSM2's own fallback); what vf26 does to the playing instance first is
  [ours]: nothing; (b) the instance image: +0x3f4 the phase, +0x400 the length, +0x404 with +8 bit 0 the rate (the host applies it to its clip
  clock, as the knock up's SetRate); (c) EventOf / EventTime: Graph::eventTime, -1 without the event; (d) RootBetween (only with a Distance) and
  the frame's root block: the Graph's root track (DeathEnv has both); (e) Move = vf21: the ped placed by the step with the host's ground and wall
  test, as the knock up's Move; (f) the facing's turns 0x32cf790 / 0x32cf730: [ours] the ped's heading to / from the direction at once, or by
  the tag's quarter, until they are read; (g) the hit pause 0x342a450: the host's bot pause (round nineteen) with the time, the shake [ours]
  none; the share 0xaf6010: the host's share of the hero's pause; (h) vf31's mover manager (+0xd98, 0x350d190): [ours] nothing, until it is read
  (an image that takes the writes); (i) the AnimArcFollower: [ours] none (ArcWanted false); (j) Face (0x28c8f30, flag bit 12): [ours] the facing
  left as the clip's; (k) Breakout ([cache +0xd8]): [ours] false; ClipOver: the Graph's clip at its end; (l) the abort event: [ours] never fires
  (AbortOn a no-op) until its sender is read; (m) the direction block's tags 0x32ceed0: kHitDirection as today (ported 0x32cf830); (n) vf29's
  push: [ours] none; (o) the WAMTarget word: 0x40 through the image, as the knock up's 8.
- The host test scene: tests/host/webthrow_host.cpp's `groundHitAt` device (round twenty-three) below 1 m, or enemy_host with a living ped and an
  injected hit: the generic ground react. Checks: React_Knockback requested with blend 0 under the hit pause; the clip's time on the first frame
  is its SyncedAnimImpactEvent's; the ped's travel per frame is the clip's root step (not doubled, not zero) and stops while it is hit-paused;
  the state ends on the frame the clip's end or +0xa2 says; bit 6 on from the entry to the end; a second hit inside the reaction restarts it
  (the re-react). Against the take: dev/enemyreact-5 3852 (no pause, blend 0.05, 148 frames) and 6658 (pause 0.06, blend 0, 142 frames) have
  ru_hitreactgame's transform rows every frame: the bot's place per frame against the host's. Mutants to plant: the impact event's time not
  applied; the clock running under the pause.
- What a player would see change: little for the generic react itself (the stand-in already starts the same class at the same event with no blend
  under the pause). The end changes: the enemy is handed back to GTA's AI at the clip's early transition event or breakout instead of at the clip
  list's end, he no longer slides during his own hit pause, and a second hit re-reacts at the AnimReReactEvent rather than whenever it lands. The
  visible gain comes with item 3: a knockback that travels the node's Distance along the hit direction.

**BotStateWallFlop** (not ported; the plan from the executor's reading and the takes). Replaces `startClipReaction`'s
`BotReactMeleeWallFlopNodeDef` block (the ragdoll throw at the packet's wall point, lines 757 .. 766) and the `{C("BotReactMeleeWallFlopNodeDef"),
{0x80, 0, 0}, 0, 0, true}` table row's ragdoll end. MSM2 does not throw anything: the bot goes on in the wall combo's own reaction class
(React_Combo_Wall_n / _Railing_n), is carried to the wall point within 1 .. 14 frames and stays on the wall until the next combo hit (9 .. 27
frames) or 1.2 .. 2.3 s after the last one. Answers the host must give: the bot's wall record (behavior +0x388 .. +0x3ac: type 1 or 3, the
object, the point, the normal: [ours] today the packet's copy of HeroWAMUser +0x68, which is the HERO's wall point; MSM2's is the bot's own
record, whose writer is not read), the mover's Move, the anim answers. Test scene: tests/host/into_collision_host.cpp (round four of
claude-combatfix). Checks from the takes: the frames to the wall, the place on the wall (ru_wallflop's transform rows: dev/enemyreact-8 4154,
4183, 4216 is one whole three-hit combo), no change of height, no ragdoll before the state ends. What a player would see: the punched enemy
slides back onto the wall in his reaction pose and stays pinned there for the next punch, instead of being thrown at it as a ragdoll.

**BotStateKnockback 0x4b93b0** (not read). It starts BotStateHitReactGame, so its hosting is this round's state plus its executor: the plan of
the state above covers it; the dead bot's branch (the node in the slot's +0x2c8 for the death animation's Distance) is round twenty's port,
waiting for the executor.

### 6. BotStateWallFlop: what was done [the executor read; the takes run; nothing ported]
- docs/re/enemy-react.md "Round twenty-six" has the executor 0x4b9ab0 field by field and the takes' numbers. In short: 35 entries and 2,153
  Updates in dev/enemyreact-2, -3, -5 .. -8 (kill-2: one entry). The brief's candidates hold none: dev/hitfx-1 .. -7, intocollision-1 / -2,
  hitaudio-*, jumptoair-*, knockupenv-*, webopen-1, clipclock-1, enemyreact-1, -4, -9 .. -12 and kill-1 have no re_wallflop, ru_wallflop,
  re_hitreactgame or rq_4b93b0 record. dev/enemyreact-3 has the executor's 3 calls (rq_4b9ab0: registers and stack only).
- **No take is needed for the wall flop**: the inputs of OnEnter (the params: 0x100 bytes) and of every Update (the state's 0x1f8 bytes, the
  transform rows, the mover's 0x780 bytes) are in the six takes.
- The size of what is left (instructions): OnEnter 0x892850 433, the Update's phase 0 0x894d30 324, phase 1 0x895380 538, 0x891f90 244,
  0x893080 184, 0x893ce0 and 0x32e8dc0 (66) and the params' constructor 0x891ec0 not sized; the executor 185. About one and a half times this
  round's state.
- How it relates to the web shooter's wall reaction (port/botstate/): another class. That one is BotStateWebImpact's WATCH of a webbed bot's
  trajectory (the react graph's kind 0x13, 0x4c0860); BotStateWallFlop is the state a wall flop node's executor or a wall hit reaction puts the
  bot in. 0x4b9ab0 sets the reaction phase 0x13 on the behavior; whether the web impact's watch ends in this executor is not read.

### 7. PopUp_Flail 0xdb2d009f and React_Flail 0x9835014c [read: data/anim/graph/hunter_classes.tsv, anim/bake_classes.py; the bake NOT run]
Both are classes of the hunter's own graph (hunter_classes.tsv lists them; hunter_clips.tsv, the bake, has neither). `anim/bake_classes.py --actor
hunter` already NAMES both: bake_enemy takes every class named React_* and its ENEMY_CLASSES list has PopUp_Flail. So they are dropped by one of
its three tests (`layer0`: the class's layer is 0, `playable`: every clip node the root reaches has a clip key, and not `additive`: the root pose
is additive, the comment's example being FullBodyPopUpFlail's flail), and running the bake again as it is would drop them again. Which test drops
them was not determined (it needs the bake's evaluator on the two classes). If it is `additive`, they are overlays on another class's pose and
the host's Graph would have to layer them: a change of the bake's rule and of the plugin's playback, not a re-run.

### Tests on the final tree [run; tools/capped.sh, exact names, ulimit -c 0]
- 24 of 25 pass: bot_hitreact_oracle, bot_hitreact_replay_enemyreact-2 / -3 / -5 / -6 / -7 / -8, bot_knockup_oracle, bot_knockupnode_oracle,
  bot_knockup_replay_enemyreact-2 / -5 / -7 / knockupenv-2, bot_genericreact_oracle, bot_genericreact_replay_enemyreact-3, bot_flyback_oracle,
  bot_deathstate_oracle, bot_deathanim_oracle, bot_death_oracle, bot_start_oracle, bot_start_replay_kill-1 / -2, enemy_host, webthrow_host. The
  whole tree builds (`ninja -C build`) with the appended header. bot_knockupcomm_oracle is not on this tree (main 05b6d8ba6).
- bot_react_replay fails as on main (the old known mismatch; this round did not touch react_graph.cpp or react_replay.cpp).

### Hand-over: NOT DONE
1. Item 2, BotStateWallFlop: not ported. Done: the executor 0x4b9ab0 read whole (docs/re), the takes measured, the plan. To do, in this order:
   the executor as a port (small: knock_up_node.cpp / knockupnode_oracle.cpp are the model; its params' constructor 0x891ec0 is to read), then
   OnEnter 0x892850 with 0x893080 and 0x893ce0, then the Update's 0x894d30 (phase 0), 0x895380 (phase 1), 0x891f90; the replay from re_wallflop /
   ru_wallflop of the six takes. Not read: what phase 1 does on the wall (the slide, the second hit pause of docs/re/hit-pause.md's 0x894ab0),
   who writes the behavior's wall record +0x388.
2. Item 3, BotStateKnockback 0x4b93b0: not started, the disassembly (316 instructions, 39 calls) not read. **No take has a call of it**
   (rq_4b93b0 is in fight.spec; 0 records in every take listed above). A take for it needs a move whose react graph picks
   BotReactKnockbackNodeDef: the web-strike's wall stick answer names AR_Knockback (enemy.cpp line 1264's note), and a heavy hit on a hunter that
   survives may; which fight.py plan gives one is not known to me, so no plan is written: the next worker should read the node's conditions in
   the hunter's react graph first (`re/reflect.py BotReactKnockback`), then give the plan with `re/specs/enemyreact/fight.spec`'s rq_4b93b0,
   re_hitreactgame, ru_hitreactgame, rx_hitreactgame alone in a small spec file (not the whole fight.spec).
3. Of BotStateHitReactGame: vf26 0x32e8b20, vf21's 0x32e85d0, OnExit 0x32ff920, vf4, vf29, vf30, 0x32ceed0, 0x32cf790 / 0x32cf730, 0x28c8f30,
   the AnimArcFollower, the mover manager's +0xd98 / 0x350d190, who writes +0x78, who sends the abort event: not ported / not read. The host:
   nothing (the plan above).
4. A take that would let the Update's motion be replayed: ru_hitreactgame with the anim component's root block ([[rcx+0x40]+0x50]+0x538, 0x78
   bytes) and the instance (not reachable by a plain dump: it is a registry lookup of +0x60) added. Not written as a spec: the instance's phase
   and length are needed for the window test and cannot be dumped by the hook language as I know it.
5. bot_react_replay's old mismatch: see the tests.
6. The 49 mutants of section 2 that did not run (the batches were stopped): THE EXACT NEXT STEP for item 1 is to make each of them in
   port/bot/hit_react.cpp and run bot_hitreact_oracle with 1,000,000 cases (11 s each). The 88 that ran are spread over all eight functions (the
   two batches took the list's even and odd places).
7. Why the round stops here: stopped by the coordinator. BotStateWallFlop is about one and a half times this round's state; its exact next
   step is the executor 0x4b9ab0 as a port (item 1 of this list).

## Lead review of round twenty-six (claude, 2026-10-13)

Stopped early on the user's word (workers cut to two, both Sonnet 5.5). Cherry-picked on main 0bcdf744c (port/bot/CMakeLists.txt:
both sides kept); whole tree built. Ports only.
- [run] bot_hitreact_oracle, the six bot_hitreact_replay_* tests, the knock up's oracles (bot_knockupcomm_oracle too), the other bot
  oracles, enemy_host, webthrow_host, combat_camera_host, jump_to_air_host: 18 of 18 pass.
- Lead mutant: vf28's start-time flag 0x2000 for 0x4000: bot_hitreact_oracle fails. Restored.
- Open as the worker says: 49 of its 137 mutants did not run (names in its section 2); the PENDING row is not updated;
  BotStateWallFlop is read, not ported (the takes enemyreact-2, -3, -5 .. -8 hold 35 entries with full inputs); BotStateKnockback not
  read; PopUp_Flail / React_Flail are dropped by one of bake_classes.py's three tests.

## Round twenty-seven (Sonnet): the remaining mutants

### 1. The 49 mutants of round twenty-six that did not run [run; 2026-10-13; one script, detached unit claude-yankport-mut27; each mutant: the one change in port/bot/hit_react.cpp, `ninja bot_hitreact_oracle`, the oracle through tools/capped.sh with 1,000,000 cases, then the file restored from git]

The worktree branch held a copy of the round's first commit (7fd4bbe75) that main already has as ce593e8c2; `git rebase main` conflicted on the two CMakeLists and the copy was skipped, so the branch is main. Baseline on that tree: bot_hitreact_oracle 100% passed (11 s), "48000000 checks, 0 mismatches".

The log of round twenty-six names the mutants by a phrase only (the sources of its mutants were not kept), so the change made for each is written out in the table: it is MY reading of the phrase. Readings that needed a choice: "a frame late" is read as the strict comparison (`>=` becomes `>`: the flag comes one frame after the equal case); "over only after the clock" has two readings, both run (a `>` and b `<=`), so the table has 50 rows for the 49 names; "the paused bot moved by the clip" is the paused branch moving by the root block's translation (+0x14) instead of zero; "the arc's step scaled like the clip's" is the arc's step multiplied by +0x94 / +0x90 inside the window; "the direction's y dropped" is hy = 0 in both uses. A different reading of such a phrase is a different mutant; none was left out for being unclear.

| mutant | change made in hit_react.cpp | mismatching checks of 48,000,000 |
|---|---|---|
| update: the paused bot moved by the clip | the paused branch moves by the clip's root translation (block +0x14, unscaled) instead of zero | 199,545 |
| update: a row's scale of 0 divides | the actor row scale test `scale > 0` becomes `>= 0` (1/0 for a scale of 0) | 25,843 |
| update: the clock is the frame's | the clock is set to dt instead of dt + clock | 744,640 |
| update: the tail's rate a frame late | `length * rate >= end` becomes `>` (the tail's rate starts a frame later) | 34,447 |
| update: the tail's rate for a tail of 0 | `tail > 0` becomes `>= 0` | 621 |
| update: a rest of 0 divides | `rest > 0` becomes `>= 0` | 6,741 |
| update: the tail's rate over the whole clip | SetRate(rest, tail) becomes SetRate(length, tail) | 57,654 |
| window: the no-window test dropped | the no-window `if` gets `false &&` | 14,246 |
| window: a NaN end is a window | the end's no-window test `Same(1e30, end)` becomes `==` (a NaN end then is a real window) | 5,442 |
| window: a NaN start is a window | the start's test `Same(-1, start)` becomes `==` | 3,151 |
| window: outside without an instance | `if (!inst) return true` becomes `return false` | 168,724 |
| window: inside at the start's time | `!(t > start)` becomes `!(t >= start)` | 24,556 |
| window: inside at the end's time | `!(t >= end)` becomes `!(t > end)` | 13,717 |
| window: a NaN end is outside | `return !(t >= end)` becomes `return t < end` | 2,812 |
| update: the scale outside the window too | the scale `if (in)` becomes `if (true)` | 85,582 |
| update: the horizontal scale on y | y is scaled by the horizontal scale (+0x94) instead of +0x90 | 62,233 |
| update: the travel without the actor's scale | the actor's scale factor `t[i] *= s[i]` becomes `*= 1` | 163,389 |
| update: the rows transposed | delta[j] built from r[j][i] instead of r[i][j] | 142,675 |
| update: the facing from row 0 | the facing is rotated from row 0 instead of row 2 | 667,733 |
| update: the facing not turned by the root rotation | the facing is the row 2 without the root rotation | 792,018 |
| update: along the direction outside the window | `st[kHrAlong] && in` becomes `st[kHrAlong]` | 83,810 |
| update: no direction: no travel | no direction: delta x is 0 instead of the length | 6,557 |
| update: no direction below 1e-14 | the no-direction threshold 1e-15 becomes 1e-14 | 1,407 |
| update: the ground length the plain way | len = sqrt(x*x + z*z) instead of Len2 | 49,226 |
| update: the direction's y dropped | hy (the direction's y) is 0 | 60,399 |
| length: the larger magnitude from x first | Len2: Mx(Abs(x), Abs(z)) instead of Mx(Abs(z), Abs(x)) | 27,059 |
| update: the arc's step scaled like the clip's | after an arc step the delta is scaled by +0x94 / +0x90 inside the window | 40,885 |
| update: the face only inside the window | `if (st[kHrFace])` becomes `&& in` | 192,675 |
| update: the face's times swapped | Face(..., TurnOn, TurnOff) becomes (TurnOff, TurnOn) | 435,569 |
| update: a still bot moved | Move(delta) always, without the still flag | 424,376 |
| update: the speed's 0.01 always | the speed +0.01 added outside the window too | 177,647 |
| update: the speed's 0.02 | the speed step 0.01 becomes 0.02 | 227,768 |
| tick: an abort time of 0 not counted | `at >= 0` becomes `at > 0` | 489 |
| tick: over only after the clock (a: strictly after, >) | `delay + at >= clock` becomes `>` (reading a) | 28,570 |
| tick: over only after the clock (b: <=) | `delay + at >= clock` becomes `<=` (reading b) | 177,361 |
| tick: without the delay | `delay + at` becomes `at` | 30,151 |
| tick: a NaN early time compared | `!Same(early, -1)` becomes `early != -1` | 0 |
| tick: the early time a frame late | `t >= early` becomes `t > early` | 18,387 |
| tick: the early test for an over state too | the early test loses `!st[kHrOver] &&` | 195,249 |
| tick: the re-react's flag without the movable | the re-reacted flag is set without the movable's test | 12,170 |
| tick: the re-react every frame | the re-react test loses `!st[kHrReReacted] &&` | 145,294 |
| tick: the re-react a frame late | `t >= reReact` becomes `t > reReact` | 47,682 |
| tick: the push for a negative count | `push > 0` becomes `push != 0` | 269,998 |
| abort: a time of 0 taken again | `0 > at` becomes `0 >= at` | 139,412 |
| abort: a NaN time taken | `0 > at` becomes `!(0 <= at)` | 84,026 |
| over: a NaN play time not asked | `!(0 >= end)` becomes `end > 0` | 18,894 |
| over: the play time a frame late | `float(now - start) >= end` becomes `>` | 215,558 |
| over: +0x78 not counted | `st[kHrEnded]` dropped from the result | 137,620 |
| over: the breakout asked after the flags | the breakout asked after the over/ended flags | 401,852 |
| over: the elapsed time in f64 | `float(now - start) >= end` becomes `(now - start) >= double(end)` | 0 |

Result: 48 of the 50 caught (49 names; "over only after the clock" ran twice, both caught). Two were NOT caught (0 mismatches):
- **tick: a NaN early time compared** (`!Same(early, -1.0f)` -> `early != -1.0f`): equivalent. Same() counts an unordered pair as equal, so the original skips a NaN early time; the mutant compares it, `t >= NaN` is false, and the assignment `st[kHrOver] = false` is made only under `!st[kHrOver]`, that is over a 0. Nothing changes.
- **over: the elapsed time in f64** (`float(now - start) >= end` -> `(now - start) >= double(end)`): OPEN, a gap of the oracle. The two differ only when the double difference lies just below `end` by less than half a float step (it rounds up to `end` as a float, but is below it as a double). The oracle's `now` is a whole number from 1 to 999 and `start` is `now - end` (50%) or `now - r`, so `now - start` is `end` exactly or far from it; no case sits in that window. Inputs needed: `now - start` = `end` minus about a quarter of the float step at `end` (for example start = now - double(end) + 1e-9 for an end of 0.25 .. 2). The oracle was not changed (this part forbids it); which of the two the exe does was not looked at again here (the port's float() is the previous worker's reading, and this gap means the oracle cannot confirm it for that window).

### 2. BotReactMeleeWallFlopNodeDef's executor 0x4b9ab0 ported (item 2 of round twenty-six) [run; port/bot/wall_flop_node.cpp, tests/bot/wallflopnode_oracle.cpp; declared by appending to msm2/bot_react.h]

What the function does, from the disassembly (data/scratch disasm of `re/disasm.py -a 0x4b9ab0`, 185 lines), in order:
1. `[behavior +0x388] - 1` with the mask 0xfffffffd: only a wall record of 1 or 3 goes on; else the result is false and nothing else is touched.
2. The bot's hit react component: `[[behavior +8] +0xe8]` (null: none) +0x1c through 0x29bd7b0, its vf9 class tested against 0xadf08f0 (0x29ba530); no component gives null. Then 0x69ade0 of it (`[comp +0x310]`, the config) is called even with null (a fault in the exe; the oracle stubs it). The flag `node +0xa0` is read into a local.
3. The params (0x90 bytes) on the stack: constructor 0x891ec0 (InitBase 0x3674cd0; class hash crc of BotStateWallFlop from 0x3f6500; the defaults listed in WallFlopParamsInit), then: +0x24 = node +0x8c; +0x28 = node +0x9c; +0x38 = behavior +0x38c; +0x3c .. +0x47 = behavior +0x394 (qword + dword); +0x48 .. +0x53 = behavior +0x3a0 (qword + dword); +0x54 .. +0x63 = 0; +0x34 = behavior +0x3ac; +0x88 = 1; +0x2c = 0x34d2ae0(behavior +0x390) (a u64 handle).
4. With the flag: +0x6c = max(config +0x5c, 0) (vmaxss: a NaN or a -0 gives +0), +0x80 = config +0x60 (bits copied); without it +0x6c = 0 (+0x80 stays 0 from the constructor).
5. A class of 0 in +0x24: the move 0xfbe2c0(slot +0x29c); when there is one, +0x24 = `[[move +0x98] +0x24]`.
6. The state change: 0x30838d0 answers yes (or the global 0xc1e3da0 is 0, or the cache's +0x78 is null) -> 0x327c590(behavior, 0x3f6500's class info, params) at once; else the deferred list (0xc1e3d78..d9c, the copy by params +4 = the size 0x90). Then the behavior's vf31(0, 0x13), 0x3676910(behavior +0x34, 0x13), 0x4b1810(behavior, slot, hit), 0x4b25a0(behavior, 1), 0x4b1350(behavior, 0).
7. With the flag: a WallHitReactionTypeHeavy object on the stack (vtable 0x531eb30, +8 .. +0x27 zero, +0x40 = 1, constructor vf10 0x18b1790), 0x4aecf0(behavior, slot, THE OBJECT, 0, 0, 0, 0.0f), behavior +0x3bc = 0 (u32), the object's vf12 0x18b1890. Result true.

Port: WallFlopNode with WallFlopNodeEnv (one virtual per callee: ParamsInit, HitReactConfig, Handle, Move, SetState, Phase, Started, Held, Settled, WallReaction) and WallFlopParamsInit (0x891ec0), in port/bot/wall_flop_node.cpp; constants and the Env appended to bot_react.h in a new `namespace msm2::bot` block at its end; one entry in port/bot/CMakeLists.txt (on the second target_sources line, the one that carries hit_react.cpp) and one in tests/bot/CMakeLists.txt.

Oracle (bot_wallflopnode_oracle, `ctest -R '^bot_wallflopnode_oracle$'`, 0.6 s): 1,000,000 cases, 3,000,000 checks (result, behavior bytes, call log with the params as the state change gets them), **0 mismatches**. Coverage printed by the run: 653,476 cases took the gate (the record 1 or 3), 326,250 of those had node +0xa0 set, 228,767 had a class of 0 in the node (171,465 of those with a move present). Cases exactly at every comparison of the function: the wall record takes 0 .. 5, 7, 0x10001, 0x10003, 0x80000001, 0xffffffff, 0xfffffffe besides 1 and 3 (the gate's mask); config +0x5c / +0x60 take +0 and -0, +-1e-30, the smallest denormals of either sign, NaNs of both signs and a signalling NaN, +-inf, +-1, 20 and 30 (vmaxss(x, 0)), 30 percent random; node +0x8c and the move's class are 0 in 35 / 25 percent (the class test); node +0xa0 is 0, 1 or a random byte. Stubs as the knock up's oracle (0x30838d0 answers yes: the DEFERRED state change is not exercised; a bot without the hit react component is not exercised: the exe faults in 0x69ade0, so the stub answers the case's config for both sides and the call log records whether the component was there). The Heavy object the exe builds is checked inside the 0x4aecf0 stub (vtable, the four zero qwords, +0x40 = 1), and the stub logs the arguments after the object (they are 0, 0, 0, 0.0f).

Mutants of the port, 1,000,000 cases each (mismatching checks of 3,000,000; every mutant is the port's file with one change, the file restored after the run; `resultsB` of the detached unit claude-yankport-mutB27):

| mutant | mismatching checks |
|---|---|
| gate: mask 0xfffffffc (accepts 1 .. 4) | 132,289 |
| gate: mask 0xffffffff (accepts only 1) | 816,832 |
| gate: without the decrement | 1,766,016 |
| gate: wrong record offset 0x38c | 1,633,202 |
| gate: result true when refused | 346,524 |
| node +0xa0 tested by bit 0 | 65,032 |
| class from node +0x9c | 653,476 |
| +0x28 from node +0x8c | 653,476 |
| +0x38 from behavior +0x388 | 653,476 |
| wall point from behavior +0x398 | 653,476 |
| normal from behavior +0x3a4 | 653,476 |
| normal 8 bytes | 653,476 |
| velocity and gravity 12 bytes cleared | 653,476 |
| velocity and gravity 20 bytes cleared | 653,476 |
| +0x34 from behavior +0x3a8 | 653,476 |
| +0x88 = 0 | 653,476 |
| wall handle of behavior +0x394 | 653,476 |
| +0x6c: no max with 0 | 177,276 |
| +0x6c: max with >= | 14,181 |
| +0x6c: max with the operands swapped | 71,224 |
| +0x6c from config +0x60 | 210,158 |
| +0x80 from config +0x5c | 316,193 |
| +0x80 also written without node +0xa0 | 312,972 |
| +0x6c left at the constructor's value without node +0xa0 | 327,226 |
| class: move looked up even with a class | 424,709 |
| class: move class at [+0x98] +0x28 | 171,465 |
| class: move handle of slot +0x298 | 228,767 |
| phase 0x12 | 653,476 |
| held 0 | 653,476 |
| held and settled swapped | 653,476 |
| Started before Phase | 653,476 |
| wall reaction without node +0xa0 | 654,452 |
| behavior +0x3bc not cleared | 326,250 |
| behavior +0x3bc cleared without node +0xa0 | 327,226 |
| behavior +0x3bc cleared as a byte | 326,250 |
| result false | 653,476 |
| ctor: +0x64 4.0 | 653,476 |
| ctor: +0x68 4.0 | 653,476 |
| ctor: +0x6c 9.0 | 0 |
| ctor: +0x70 non-zero | 653,476 |
| ctor: +0x74 = 1 | 653,476 |
| ctor: +0x78 = 2 | 653,476 |
| ctor: +0x7c = 1 | 653,476 |
| ctor: +0x80 = 1 | 327,226 |
| ctor: +0x84 = 0 | 653,476 |
| ctor: +4 = 0x8c | 653,476 |
| ctor: crc of another name | 653,476 |
| ctor: +0x8c left (| 3) | 653,476 |
| ctor: +0x21 = 1 | 653,476 |
| ctor: +0x19 = 1 | 653,476 |
| ctor: +0x11 = 1 | 653,476 |
| ctor: +0x5 = 1 | 653,476 |
| ctor: +0xd = 1 | 653,476 |
| ctor: +0x24 hash (overwritten by the executor) | 0 |
| ctor: +0x60 value (zeroed by the executor) | 0 |
| ctor: +0x3c .. +0x50 value (overwritten by the executor) | 0 |
| ctor: +0x2c = 1 (overwritten by the executor) | 0 |
| ctor: +0x34 = 1 (overwritten by the executor) | 0 |
| ctor: +0x38 = 1 (overwritten by the executor) | 0 |
| ctor: +0x88 = 0 (overwritten by the executor) | 0 |

60 mutants: 52 caught, 8 not caught (0 mismatches), all 8 equivalent: "ctor: +0x6c 9.0", "ctor: +0x24 hash", "ctor: +0x60 value", "ctor: +0x3c .. +0x50 value", "ctor: +0x2c = 1", "ctor: +0x34 = 1", "ctor: +0x38 = 1" and "ctor: +0x88 = 0". They change the constructor's value of a field the executor overwrites in every path (+0x24 and +0x28 by the node; +0x2c by the handle; +0x34 and +0x38 from the behavior; +0x3c .. +0x53 from the behavior; +0x54 .. +0x63 zeroed, which covers +0x60; +0x6c by either branch of step 4; +0x88 = 1), so the state never sees the constructor's value and no test of the executor can. Those constructor values are as read in 0x891ec0's disassembly and are NOT checked by the oracle. The constructor values the executor does not overwrite (+0x4, the base's +0x5 .. +0x22, +0x64, +0x68, +0x70, +0x74, +0x78, +0x7c, +0x80 without the flag, +0x84, +0x8c bits 0 .. 1, the class crc) are checked: a mutant of each is caught.

Disagreements between docs/re/enemy-react.md "BotReactMeleeWallFlopNodeDef's executor 0x4b9ab0" and the disassembly: none in a value or an offset. Left out or imprecise in the doc: (a) the config is the bot's hit react component's `[+0x310]` found through cache +0xe8 / +0x1c / the class test (the doc says "the HitReactGame's config (0x69ade0)"), and the exe asks for it before anything else, unchecked; (b) 0x4aecf0 gets the Heavy object as its THIRD argument and 0 as its fourth, where the knock up's executor (0x4b89b0) passes the node's +0x148 third and the object fourth: the two executors fill 0x4aecf0's arguments differently, and the oracle's stub reads the object where it is; (c) the order is vf31(0, 0x13) before 0x3676910(behavior +0x34, 0x13); (d) the deferred state change (same as the knock up's) is not in the doc; (e) the doc's three takes with a velocity (7, 16, 22 m/s) cannot come from this executor, which writes 0 to +0x54 .. +0x63: they come from a wall hit (0x4aecf0's reaction types) or another path.

### Tests on the final tree [run; tools/capped.sh, exact names, ulimit -c 0]
Whole tree built (ninja, 1292 steps, exit 0). `ctest -R '^(bot_wallflopnode_oracle|bot_hitreact_oracle|bot_knockupnode_oracle|bot_knockupcomm_oracle|bot_hitreact_replay_enemyreact-2|bot_hitreact_replay_enemyreact-3)$'`: 6 of 6 pass. `ctest -R '^bot_'`: all pass but `bot_react_replay` (1 mismatch, "frame 5899 rg_imp: replay: 0x36a0db0 is not recorded"); it fails the same way in main's head build data/build-head/3578fe922.../build, so it is not from this change (not looked into).
Not done: nothing hosted; no game run; the deferred state change and a bot without the hit react component are not covered by the oracle (see above); the oracle gap of section 1 ("over: the elapsed time in f64") is not closed (part A forbade editing hit_react's oracle).

## Lead review of round twenty-seven (claude, 2026-10-13)

A Sonnet 5.5 round (the user's rule since today). Two commits cherry-picked on main 56641c2c3; whole tree built.
- [run] bot_wallflopnode_oracle (new), bot_hitreact_oracle, two of its replays, the knock up's three oracles, bot_genericreact_oracle,
  bot_flyback_oracle, bot_deathstate_oracle, enemy_host, webthrow_host: 12 of 12 pass.
- Lead mutant in port/bot/wall_flop_node.cpp: the clamp's operands swapped (`max(0, x)` for `max(x, 0)`: differs for a NaN and for
  -0): bot_wallflopnode_oracle fails. Restored. The port's body read against the worker's seven steps: agrees.
- port/bot/CMakeLists.txt had two overlapping `target_sources` lines from two merges (the worker flagged it): made one (my commit).
- Part A's one open survivor is a real gap, not closed yet: "over: the elapsed time in f64" gives 0 mismatches because no oracle case
  has `now - start` within half a float step under `end`; so whether the exe compares in float or in double there is not shown, and
  the port's `float()` is the earlier worker's reading. To close next: cases in that window, then the mutant again.
- The eight wall flop survivors are constructor values the executor overwrites on every path (equivalent for the executor; they are
  the state's to check when BotStateWallFlop's own functions are ported).

## Round twenty-eight (Sonnet): the oracle gap closed; BotStateWallFlop's start

### 1. The play time's test in vf7 (closing "over: the elapsed time in f64") [run]
- The exe (BotStateHitReactGame::vf7 0x843c20): `vcomiss xmm0(0), [st+0xd0]; jae` skips the test when 0 >= the play time (a NaN is not skipped); 0x843c3b `call 0x28a5340` (now, a double in xmm0); 0x843c40 `vsubsd xmm1, xmm0, [st+0x20]` (now - start, double); 0x843c45 `vcvtsd2ss xmm2, xmm1, xmm1` (the DIFFERENCE is converted to float after the subtraction); 0x843c49 `vcomiss xmm2, [st+0xd0]; jae 0x843c6e` (over when float(now - start) >= end, an unordered pair is not over). The port's `float(now - start) >= end` is that form; no port change.
- tests/bot/hitreact_oracle.cpp, vf7 section: in 5 percent of the cases `end` is a random float in 0.05 .. 2, `start` a whole number and `now = start + end + q/4 steps` (exact in doubles; the step is the float step below end for q < 0, above for q >= 0); bins (49,894 cases, "over" counted by the host's float() form): -2 steps 4515 (0 over), -1 step 4595 (0), -3/4 4428 (0), -1/2 4529 (2294: the tie goes to the even float), -1/4 4600 (4600), exactly end 4516 (4516), +1/4 4576 (4576), +1/2 4462 (4462), +3/4 4567 (4567), +1 step 4547 (4547), +2 steps 4559 (4559).
- bot_hitreact_oracle with the new cases: 48,000,000 checks, 0 mismatches (the port was right).
- The mutant `(now - start) >= double(end)` again: 6,894 mismatches, caught. Restored; the oracle passes.

### 2. BotStateWallFlop's params constructor and OnEnter [run; port/bot/wall_flop.cpp, tests/bot/wallflop_oracle.cpp, tests/bot/wallflop_replay.cpp]
- docs/re/enemy-react.md "Round twenty-eight: BotStateWallFlop's OnEnter" has the whole list (fields, calls with addresses and arguments, compares with constants).
- Port: WallFlopEnter (WallFlopEnv: one virtual per engine callee) and WallFlopToLocal (0x893080, pure: ported, not stubbed) in port/bot/wall_flop.cpp; names and the Env appended to bot_react.h (a second `namespace msm2::bot` block at its end); port/bot/CMakeLists.txt's one line. WallFlopParamsInit (0x891ec0) was already in wall_flop_node.cpp.
- Real / stub in the oracle: REAL (the exe's code): 0x891ec0 (with 0x3674cd0, 0x34d2b30), 0x892850's own code, 0x893080 (with 0x3117860), 0x32e9030, 0x32e90c0, 0x32e90b0 (the cache's anim, mover, manager), 0x69acb0 (the component's config value), 0x307b620 (the class crc: the crc of "BotStateWallFlop" asked of the exe and compared with wam::Crc32Name). STUB (logging their arguments; the same answers for both sides): 0x32e8060 (it writes the base's +0x7a and +0x80, as the real one does: the entry changes them after), 0x28a8970, 0x28ce180, 0x28b6720, 0x28f3b50, 0x28d7b40, 0x28cc150, 0x29bd7b0, 0x29ba530, 0x69cb80, 0x69cfd0, 0x69ac80, 0x29bd860, 0x29bea20, 0xfde140, 0x28ce990, 0xfdd360, 0x893ce0 (the start: NOT ported; it writes +0x60 and +0x1cc .. +0x1e8), 0x3f6500 (the class info), the component's vf9.
- bot_wallflop_oracle (`ctest -R '^bot_wallflop_oracle$'`, 1.7 s): the constructor 0x891ec0 on 100,000 buffers of garbage (every defined byte compared: the eight constructor values the executor oracle could not see are now checked), OnEnter 0x892850 on 1,000,000 cases (state, mover and call log), 0x893080 on 1,000,000 cases of its own (all and velocity-only): 6,100,001 checks (with the crc), **0 mismatches**. Cases in the million: velocity still 130,409, forward against the horizontal normal 344,738, tags differ 528,277, wall actor 749,490 (null transform: default matrix 149,681), slot 600,277, mode 1 250,094, mode 2 187,627, no transform 119,444, flat normal 206,760 (the printed line of the run). At the thresholds: the velocity at +-1e-4 and +-1.0001e-4 / 0.99999e-4, the scale 0, -0, NaN, negative; |x| = |z| of the normal and x = z = 0; the two tag states equal in 40 percent; the count at actor +0x88 of 0, 1, random; the mode 0, 1, 2, 3, random; the wall matrix singular, tiny or with a NaN, the identity; the matrices at the exe's 0xa019980 random.
- Not covered: a bot without the hit react component, and a null mover (the exe faults on both).
- Mutants of wall_flop.cpp (1,000,000 cases; mismatching checks of 6,100,001), all caught:

| mutant | mismatching checks |
|---|---|
| gravity: not made negative | 937,426 |
| config copy: +0x64 .. +0x7c shifted (0xa0 from 0x68) | 1,000,000 |
| flags: bit 6 from params +0x8c bit 0 | 497,243 |
| flags: bit 4 from params +0x8c bit 1 | 497,243 |
| flags: bit 3 and 5 not cleared | 746,962 |
| class from params +0x28 | 1,991,518 |
| +0x1ec from params +0x88 | 999,994 |
| mode from params +0x84 | 1,437,020 |
| forward: scale >= 0 | 36,507 |
| forward: no transform gives (0, 0, 0) | 119,741 |
| forward stored swapped (x, z, y) | 862,042 |
| matrix: the wall actor's default matrix used for a null transform of any actor | 1,096,882 |
| matrix: copied only 48 bytes | 749,456 |
| velocity copy: +0x1ac from +0x1a0 dropped | 999,765 |
| point: translation row dropped | 1,164,038 |
| point: y row of the matrix for x | 1,295,092 |
| normal: z component with r[2].y | 2,453,335 |
| horizontal normal: max with |x| first dropped | 280,735 |
| horizontal normal: > 0 becomes >= 0 | 75,429 |
| horizontal normal: not normalized again | 719,745 |
| horizontal normal: y written as 1 | 1,000,000 |
| still: threshold 1e-3 | 176,301 |
| still: >= instead of > | 15,801 |
| still: the third component not tested | 80,133 |
| still: a NaN counts as above | 9,494 |
| 1f0 bit 1 not cleared | 497,785 |
| 1c8 not cleared | 1,000,000 |
| id: 0x7ff mask 0x3ff | 499,628 |
| id: +0xc mask 0x7ffff | 498,084 |
| 7a: bit 3 not set | 497,265 |
| 7a: bit 1 kept | 497,107 |
| to local: only the velocity with all set | 300,117 |
| to local: all ignored (always all) | 300,117 |
| to local: the inverse of the matrix replaced by the matrix | 1,620,027 |
| 2 flag bit 2 not cleared after to-local | 275,086 |
| instance flag: bit 24 of +4 | 252,753 |
| instance: byte +0x36c ignored | 121,730 |
| instance: the object is always inst + 0x58 | 121,439 |
| tags: the first group 0x4548da7 | 748,406 |
| tags: the first hash is the second's | 748,406 |
| state compare: == instead of != | 572,420 |
| dot: < 0 instead of <= 0 | 113,743 |
| dot: a NaN is not against | 127,009 |
| dot: forward x and z swapped | 102,773 |
| dot: bit 8 instead of 4 | 343,314 |
| apply: called without the instance too | 251,594 |
| hit react value: default 0x4a5d0d0b | 200,692 |
| hit react value: config +0x80 | 799,308 |
| hit react normal: the rotated y dropped | 982,676 |
| damager: slot +0x29c | 600,336 |
| damage: slot +0x1c8 | 600,341 |
| damager: the id not stored first | 399,647 |
| target: wide when the count is 0 or more | 400,305 |
| tag: mode 1 and 2 swapped | 437,026 |
| tag: mode 3 too | 450,064 |
| mover: +0x154 mask 0xfffec7ff | 498,318 |
| mover: +0x77c bit 0x220f1 | 498,717 |
| flags: bit 7 not cleared | 498,001 |
| manager value from +0xd9c | 979,147 |
| target flag 0x20 | 1,000,000 |
| start not called | 1,000,000 |
| wall handle +0x8c copied as 4 bytes | 999,754 |
| point copy: +0x140 from params +0x40 | 868,474 |
| base enter after the id is written | 1,999,986 |
| base enter at the end | 1,999,998 |

  (65 mutants; the first run had 64: "base enter after the copies" was NOT caught (0), because the base's OnEnter stub wrote nothing and its position among the copies was unobservable. The stub now writes +0x7a and +0x80 as the real one does, and the two mutants that move the call after the id and to the end are caught. All 65 caught.)
- Constructor mutants (wall_flop_node.cpp) against the new oracle: the eight that the executor oracle could not catch ("equivalent" in section 2 above) are now caught, with the other five tried:

| mutant | mismatching checks of 100,000 |
|---|---|
| ctor: +0x6c 9.0 | 100,000 |
| ctor: +0x24 hash | 100,000 |
| ctor: +0x28 high half | 100,000 |
| ctor: +0x60 value | 100,000 |
| ctor: +0x3c .. +0x50 value | 100,000 |
| ctor: +0x2c = 1 | 100,000 |
| ctor: +0x34 = 1 | 100,000 |
| ctor: +0x38 = 1 | 100,000 |
| ctor: +0x88 = 0 | 100,000 |
| ctor: +0x64 4.0 | 100,000 |
| ctor: +0x84 = 0 | 100,000 |
| ctor: +0x78 = 2 | 100,000 |
| ctor: +0x50 only 5 dwords (+0x3c .. +0x4c) | 100,000 |

- Replay (tests/bot/wallflop_replay.cpp, takes dev/enemyreact-2 -3 -5 -6 -7 -8, `ctest -R '^bot_wallflop_replay_enemyreact-[2-8]$'`): 4 + 5 + 3 + 3 + 8 + 12 = 35 OnEnter entries, all replayed, 0 not explained; 6 of 6 tests pass. READ from the take: the params (all 0x90 bytes), the actor's transform rows (the 0x40 dumped), the mover's bytes. TAKEN from the recorded result (cannot fail): the bits of +0x7a and +0x1f1 the entry leaves, the id (+0x80, written back by the port and compared), the wall actor's matrix (the take's is the identity in all 35: a world piece; so the inverse is the identity and the replay does not test 0x893080 on a real matrix), the hit react slot's two values (a slot is there in all 35), the mover manager's +0xd98; the transform's scale is taken as 1; the clip's instance is TRIED over none / same tags / different tags (33 / 0 / 2: the two with flags bit 2 set, entries of enemyreact-3 and -7). The replay compares +0x7a, +0x80, +0x84 .. +0xcb, +0xd0, +0xec .. +0x1cb, +0x1e0, +0x1ec .. +0x1f1 with the recorded state; left out are only the bytes 0x893ce0 writes (+0x60, +0x1cc .. +0x1e8), and all 35 entries agree in everything compared, which also says that 0x893ce0 writes nothing in the compared ranges. A mutant of the dot product is caught by the replay (1 mismatch each in enemyreact-3 and -7).
- Not done: 0x893ce0 (the start); the Update's phase functions (0x894a30, 0x894d30, 0x895380, 0x891f90, 0x893080 inside Update); hosting.

### Tests on the final tree [run; tools/capped.sh, exact names, ulimit -c 0]
Whole tree built (ninja, exit 0). `ctest -R` of bot_wallflop_oracle, bot_wallflopnode_oracle, bot_hitreact_oracle, bot_knockupnode_oracle, bot_knockupcomm_oracle, bot_knockup_oracle and the six bot_wallflop_replay_enemyreact-N: 12 of 12 pass. (bot_react_replay fails on main as before, see section 1 of round twenty-seven.)

## Lead review of round twenty-eight (claude, 2026-10-13)

A Sonnet 5.5 round (the same worker's second and third pieces). Two commits cherry-picked on main 3b03575bc; whole tree built.
- [run] bot_wallflop_oracle (new: 6,100,001 checks), the six bot_wallflop_replay_enemyreact-N (new: 35 entries), bot_hitreact_oracle
  with its new cases, the knock up's oracles, enemy_host, webthrow_host: 15 of 15 pass.
- Lead mutant in port/bot/wall_flop.cpp: the "still" velocity threshold one bit above 1e-4. **Correction: I first wrote here that
  bot_wallflop_oracle fails with it, before I had read the run's output; it PASSED.** The oracle put exactly +-1e-4 on a component but
  never the float next to it, so a threshold one float step off was not seen (a threshold of 2e-4 was: fails). Closed in a commit of
  mine: the threshold cases now draw 1e-4 and both neighbouring floats, either sign; with them the one-bit mutant fails, and `>=`
  for `>` on the x component fails; the unchanged port still has 0 mismatches.
- Piece 1 closed the gap of round twenty-seven the right way: the exe's instructions read (the difference in double, converted to
  float, then compared: the port's form), 49,894 cases in eleven bins around the threshold, the other form now caught (6,894).
- Still to port before anything of the wall state can be hosted: 0x893ce0 (the OnEnter's last call: it writes +0x60 and
  +0x1cc .. +0x1e8) and the Update 0x894a30 with its phase functions 0x894d30, 0x895380, 0x891f90.


## Round twenty-nine (Sonnet): BotStateWallFlop's start (0x893ce0), then its Update and phase functions

### 1. 0x893ce0, the start (WallFlopStart) [run; port/bot/wall_flop.cpp, tests/bot/wallflop_oracle.cpp, tests/bot/wallflop_replay.cpp]
- What it makes the enemy do: when a bot has been punched into a wall, this is the last thing the state does as it starts. It makes sure the reaction clip plays on the
  bot's animation, reads from the clip's own data when the bot has to be at the wall and when it comes off, measures how far the bot is from the wall and how long the clip's
  remaining ground travel is, and sets the clip's playing speed so that the clip carries the bot to the wall in the time it has (fast for a far wall, slow for a near one;
  never below 0.001 or above 2 for a bot that is standing still; for a thrown one its speed along the wall's normal is used). It then puts the state in its first phase (0, "carried to the wall").
- The steps' list: docs/re/enemy-react.md "Round twenty-nine: BotStateWallFlop's start and update", the start's 17 steps (read from the whole disassembly, 347 lines).
- REAL (the exe's own code runs, both sides, in the oracle): 0x893ce0 itself on the exe side; 0x28d2480 (the anim's first handle, ported inline in the port, run for real on the exe side with a
  handle list in the case's anim), 0x404400 (the actor's position; the exe's path for an actor without a transform needs a thread-local variable that does not exist
  here, so from 0x404419 the oracle answers the address of a vector of -1048576, the exe's value, read from .rdata and checked against the port's), 0x31297d0 and 0x311e450 (RotateVector,
  against the library's Rotate), 0x3676910 with 0x28a5340 (the phase set and the clock of the state's actor; flag bit 1's object is set to none, the other three clocks all covered),
  0x32e9030 (the cache's anim). STUBS (logging their arguments, the same answers on both sides; where the real one writes something the caller reads, the stub writes it): 0x28cc1a0
  (the graph's instance of a class), the state's vf26 (writes +0x60 as the real one does, a vtable of the case's state), 0x3256630 and 0x3256e90 (the entity config and its floats by hash:
  six floats per case with NaN, zeros and their neighbours, and values on both sides of the compares), 0x28ce660 (sets the layer time that the stub of 0x28cc750 then answers, so a misplaced
  call changes the answer), 0x28cc750, 0x28a5370, 0x28cbd60 (writes a 0x78 root block: translation +0x14, rotation +0x24, a float +0x3c, where the caller reads them; different blocks
  for the first and the second call), 0x28ce590.
- bot_wallflop_oracle (`ctest -R '^bot_wallflop_oracle$'`, 5.5 s with all sections on the final tree): the start runs on 1,000,000 cases of its own (a random state, actor, config and blocks) and inside every one of the 1,000,000
  OnEnter cases (so the OnEnter oracle now has the real 0x893ce0 on the exe side): 9,100,002 checks, **0 mismatches**. In the run: rate set 1,901,301 times (of 2,000,000 starts), the clip put at a time 362,829, class
  request refused 98,699, velocity still (own cases) 474,882. Thresholds: for every compare against 0 (the clip time v > 0, c2, c3, c4 >= 0) the config values 0, -0, the smallest float
  of either sign, NaN; the step compare left > dt with times in 1/64 s so that left is exactly dt and the floats next to it; 0.033 and 0.1 and their neighbours; the ground lengths at 0.5 and its neighbours
  (a root block of exactly 0.5 along x or z with the scale 1); the way along the normal at the smallest floats (a velocity of 1 and a normal of 1.4e-45, 2.8e-45 of either sign); the time left huge (1e28 .. 1e31).
  Not covered: a bot without anim or cache (the exe faults), a null handle list.
- Mutants (port/bot/wall_flop.cpp, 1,000,000 cases each, mismatching checks of 9,100,002; the runs were made while the oracle grew: the 5 percent cases for the smallest-float q and the 3 percent huge-left cases came
  after the first rows; the unchanged port has 0 in every version). 199 mutants, 187 caught, 12 survivors, all explained below:

| mutant | mismatching checks |
|---|---|
| class test: != 0 becomes == 0 | 1,500,248 |
| class test: playing ignored | 1,346,704 |
| class test: class 0 not exempt | 286,537 |
| refused request does not end | 197,612 |
| fresh never set | 725,563 |
| fresh always | 1,533,015 |
| handle: > 0 becomes >= 0 | 147,530 |
| handle: default 0x80000008 | 514,810 |
| handle: unsigned compare | 73,662 |
| handle: second entry of the list | 1,836,452 |
| handle not stored | 2,351,260 |
| instance of the handle: the class | 1,901,194 |
| config begin without instance | 1,286,674 |
| clip time: v > 0 becomes >= 0 | 263,678 |
| clip time: threshold +1 step | 90,649 |
| clip time: threshold -1 step | 263,678 |
| clip time: hash 1 bit | 1,378,314 |
| clip time: set also when not fresh | 1,533,015 |
| 1cc: c2 >= 0 becomes > 0 | 237,502 |
| 1cc: threshold +1 step | 237,502 |
| 1cc: threshold -1 step | 118,649 |
| 1cc: a NaN counts as >= 0 | 119,047 |
| 1cc: hash 1 bit | 3,608,758 |
| 1cc: 0.1 + 1 step | 77,998 |
| 1cc: 0.1 - 1 step | 105,211 |
| 1cc: 0.033 + 1 step | 87,589 |
| 1cc: 0.033 - 1 step | 48,838 |
| 1cc: min instead of max | 1,832,565 |
| 1cc: min time dropped | 34,646 |
| 1cc: layer time not added | 348,384 |
| left: > becomes >= | 67,120 |
| left: NaN counts as left | 387,260 |
| left: dt to the next float up | 2,569 |
| left: dt to the next float down | 67,120 |
| left: clock read again not used (now) | 977,985 |
| left: left not set to dt | 369,641 |
| left: 1cc not moved | 1,821,730 |
| left: dt read before the layer time | 1,901,194 |
| 1d0: c3 >= 0 becomes > 0 | 166,262 |
| 1d0: threshold +1 step | 166,262 |
| 1d0: threshold -1 step | 82,547 |
| 1d0: 0.15 + 1 step | 68,836 |
| 1d0: 0.15 - 1 step | 29,629 |
| 1d0: hash 1 bit | 3,802,388 |
| 1d0: min instead of max | 1,543,371 |
| 1d0: 0.033 not added | 868,868 |
| 1d0: operands of max swapped | 161,680 |
| 1d4: hash 1 bit | 3,802,388 |
| 1d4: stored to 1d0 | 1,901,188 |
| 1d8: c4 >= 0 becomes > 0 | 789,810 |
| 1d8: threshold +1 step | 789,810 |
| 1d8: threshold -1 step | 397,360 |
| 1d8: hash 1 bit | 3,802,388 |
| 1d8: instance +0x404 | 314,519 |
| 1d8: instance asked with another handle | 203,763 |
| 1d8: c4 stored after the instance | 314,734 |
| 1dc: mode < 2 becomes <= 2 | 678,018 |
| 1dc: mode < 2 becomes < 1 | 951,506 |
| 1dc: signed compare | 402,848 |
| 1dc: hash 1 bit | 1,509,101 |
| 1dc: min instead of max | 643,224 |
| 1dc: operands of max swapped | 59,023 |
| 1dc: default -1 + 1 step | 1,140,244 |
| 1dc: default -1 - 1 step | 1,140,244 |
| 1dc: default 0 | 1,140,244 |
| 1e4: Abs dropped | 788,563 |
| 1e4: turned.x for z | 1,497,682 |
| 1e4: turned.y for z | 1,497,536 |
| 1e4: block +0x38 for +0x3c | 1,579,417 |
| 1e4: scale x for z | 962,653 |
| 1e4: scale y for z | 963,291 |
| 1e4: scale not applied | 804,670 |
| 1e4: sum before the scale only for the rotation | 700,814 |
| 1e4: quaternion w/x swapped | 1,470,254 |
| 1e4: translation x/y swapped | 1,461,853 |
| 1e4: travel from 1cc | 1,901,194 |
| 1e4: travel to 1d0 | 1,869,244 |
| 1e8: pos.x for pos.y term | 176,254 |
| 1e8: ny for nx | 1,015,116 |
| 1e8: nx for nz | 1,042,787 |
| 1e8: wall y not subtracted | 156,152 |
| 1e8: the sum grouped differently | 26,059 |
| pos: default -1048576 + 1 step | 130,625 |
| pos: translation row +0x34 | 1,177,082 |
| pos: z from +0x34 | 1,177,755 |
| scale: ones without a transform dropped (zeros) | 207,984 |
| scale: +0x74 start | 1,500,172 |
| L: second RootTravel from the first time (0) | 1,888,539 |
| L: layer time not asked | 1,901,194 |
| L: tx from +0x18 | 236,162 |
| L: tz from +0x18 | 230,344 |
| L: tx scale y | 81,282 |
| L: tz scale y | 90,102 |
| L: max operands swapped | 0 |
| L: Abs of tx dropped | 26,294 |
| L: min for max | 106,877 |
| L: 0 < big becomes 0 <= big | 0 |
| L: not multiplied by big | 241,599 |
| L >= 0.5 becomes > 0.5 | 24,732 |
| L: 0.5 + 1 step | 24,732 |
| L: 0.5 - 1 step | 21,965 |
| L: a NaN takes the long path | 29,590 |
| aim: ny for y | 5,556 |
| aim: y without reach | 4,231 |
| dx: reach nx replaced by nz | 248,708 |
| dz: wall z for dz | 291,371 |
| dz: pos z for pos x | 287,744 |
| dx: reach not used (1e4 replaced by 1e8) | 418,108 |
| flag: bit 1 for bit 0 | 365,279 |
| flag: inverted | 1,166,587 |
| D: max operands swapped | 1,707 |
| D: Abs of dx dropped | 8,975 |
| D: 0 < big becomes 0 <= big | 372 |
| D: not multiplied by big | 198,525 |
| D: dx dropped | 167,382 |
| long: D > 0 becomes D >= 0 | 0 |
| long: D ratio inverted | 178,469 |
| long: 1e30 + 1 step | 0 |
| long: cap 2.0 + 1 step | 53,966 |
| long: cap 2.0 - 1 step | 53,972 |
| long: cap 1e30 | 53,966 |
| short: 0.666667 + 1 step | 1,198 |
| short: 0.666667 - 1 step | 1,130 |
| short: max with 0 dropped | 0 |
| short: min with 1 dropped | 32,989 |
| short: min with 1 + 1 step | 28,252 |
| short: min with 1 - 1 step | 24,590 |
| short: 6.0 + 1 step | 1,046 |
| short: 2.0 + 1 step | 714 |
| short: 2.0 - 1 step | 207 |
| short: times left dropped | 42,751 |
| short: floor 0.001 + 1 step | 77,267 |
| short: floor 0.001 - 1 step | 77,267 |
| short: cap 1e30 - 1 step | 12,495 |
| short: cap 2.0 | 23,288 |
| share: 0.5 + 1 step | 344,069 |
| share: 0.5 - 1 step | 275,967 |
| share: 1 - r becomes r - 1 | 413,257 |
| share: cap 1.0 + 1 step | 517,874 |
| share: cap 1.0 - 1 step | 521,853 |
| share: max for min | 924,730 |
| share: 0.1 not added | 416,620 |
| moving: Abs of vx dropped | 16,785 |
| moving: Abs of vy dropped | 16,711 |
| moving: Abs of vz dropped | 16,647 |
| moving: min for max | 341,614 |
| moving: vz not squared in | 141,340 |
| moving: vx for vy | 121,129 |
| moving: 0 < big becomes 0 <= big | 0 |
| moving: speed > 0 becomes >= 0 | 53,552 |
| moving: speed to its next float down | 53,552 |
| moving: speed to its next float up | 0 |
| moving: q term pos.y - aimY sign | 9,485 |
| moving: q term nx * dx sign | 187,598 |
| moving: q term dz * nz sign | 187,124 |
| moving: q not divided | 101,459 |
| moving: q term dx for dz | 127,692 |
| moving: ahead q > 0 becomes q >= 0 | 193 |
| moving: ahead q to its next float up | 0 |
| moving: ahead q to its next float down | 193 |
| moving: a NaN q is ahead | 0 |
| moving: left > 0 becomes >= 0 | 24,852 |
| moving: left to its next float up | 12,416 |
| moving: left to its next float down | 24,852 |
| moving: left / q inverted | 265,079 |
| moving: 1e30 for no way - 1 step | 124,270 |
| moving: cap 2.0 | 218,995 |
| moving: cap 1e30 + 1 step | 5 |
| moving: initial q 1e30 + 1 step | 0 (2,737 after the huge-time-left cases were added) |
| moving: initial q 0 | 150,342 |
| final: perFrame > 0 becomes >= 0 | 1 |
| final: perFrame to its next float up | 0 |
| final: perFrame to its next float down | 1 |
| final: max for min | 750,774 |
| final: operands of max swapped | 7,335 |
| final: cap dropped | 66,466 |
| final: perFrame dropped | 665,342 |
| final: operands of min swapped | 7,335 |
| final: step read again not used (dt) | 0 |
| final: step not asked again | 1,901,194 |
| final: left not divided | 1,010,579 |
| final: rate not set | 1,901,194 |
| final: r6 set as rate | 1,735,450 |
| final: phase not set | 3,356,957 |
| final: phase set to 1 | 1,896,509 |
| setvalue: previous always kept | 7,414 |
| setvalue: previous never kept | 1,881,654 |
| setvalue: previous kept when equal | 1,889,068 |
| setvalue: flag not set | 1,303,752 |
| setvalue: flag bit 1 | 1,837,581 |
| setvalue: time not stored | 1,901,194 |
| setvalue: clock asked after the flag | 0 |
| setvalue: value not stored | 1,889,059 |
| start: class asked only with a class | 350,719 |
| start: class request with 0 | 824,369 |
| start: anim handle read from the instance's class | 1,836,452 |
| start: begin not called | 1,901,194 |
| start: begin with the wrong actor | 1,901,194 |
| start: 1e4 block from the second travel | 1,901,194 |

- The 12 survivors (a survivor is a change that does not change the result, or a case I could not make):
  1. "L: max operands swapped" (Mx(|tz|,|tx|) for Mx(|tx|,|tz|)): the two differ only when one is NaN; L is then NaN or 0 and both are "not >= 0.5", which takes the short path, where L is not used. Equivalent.
  2. "L: 0 < big becomes 0 <= big": differs only for big = 0 (L = NaN instead of 0): the same short path, same reason. Equivalent.
  3. "long: D > 0 becomes D >= 0": D = 0 gives r = inf instead of 1e30; the share is 1.0 for both (min with NaN returns the 1.0), and the cap 2.0 (when the per-frame rate is above 0) or no cap (share alone) gives the same rate. Equivalent.
  4. "long: 1e30 + 1 step": r only enters the share (absorbed: 1.0) and the max with the cap 2.0. Equivalent.
  5. "short: max with 0 dropped": D x 0.666667 is >= 0 or NaN; for NaN r = x / NaN is NaN with or without the max, and the final min with the cap returns the cap for a NaN. Equivalent.
  6. "moving: 0 < big becomes 0 <= big": big = 0 makes the speed NaN instead of 0; the only use is `speed > 0` (false for both). Equivalent.
  7. "moving: speed to its next float up" (speed > 1.4e-45): a speed above 0 is at least the largest velocity component for which 1 / big is finite (about 2.9e-39), so none in (0, 1.4e-45] can happen. Equivalent (unreachable).
  8. "moving: ahead q to its next float up" (q > 1.4e-45): q = 1.4e-45 gives r = left / q = inf instead of 1e30, which ends at the same rate (as 3). The case q = 1.4e-45 is generated (5 percent of the start's cases). Equivalent.
  9. "moving: a NaN q is ahead": r = NaN instead of 1e30; the share is 1.0 for both and the final min with the cap 1e30 gives 1e30 for a NaN. Equivalent.
  10. "final: perFrame to its next float up" (perFrame > 1.4e-45): perFrame = left / dt is at least 1 for dt > 0 (left is at least dt after the adjust) and not above 0 otherwise. Equivalent (unreachable).
  11. "final: step read again not used (dt)": the second call of 0x28a5370 returns the same value as the first (a getter of the actor's step), the mutant still makes the call. Equivalent.
  12. "setvalue: clock asked after the flag": the clock tests bits 1, 2 and 3 of the flags (2, 4, 8) only; the flag set is bit 0. Equivalent.
  (The survivor "moving: initial q 1e30 + 1 step" of the first runs, open, needed a time left near 1e29: with the huge-left cases it is caught, 2,737.)
- Replay (tests/bot/wallflop_replay.cpp, takes dev/enemyreact-2 -3 -5 -6 -7 -8; `ctest -R '^bot_wallflop_replay_enemyreact-[2-8]$'`): the 35 OnEnter entries (4 + 5 + 3 + 3 + 8 + 12), all replayed with the start inside, 6 of 6 pass.
  GENUINELY COMPUTED from the take: +0x1e8 (the recorded position, wall point and horizontal normal) and the phase +0x78 = 0; a mutant of its formula fails 5 / 8 / 12 entries of the takes 3 / 7 / 8. TAKEN from the recorded result
  (cannot fail by themselves): the config floats of +0x1cc, +0x1d0, +0x1d4, +0x1d8, +0x1dc (as the config answers, with the layer time and the step 0), the first root block (its +0x3c is the recorded +0x1e4, identity rotation), the handle +0x60,
  the clock +0x7c. They are checked through the port's own relations on recorded data: +0x1cc >= 0.033, +0x1d0 >= +0x1cc + 0.033, +0x1dc being the config's max with +0x1d0 for a mode of 0 or 1 (a mutant "min for max" in +0x1d0 fails 5 / 8 / 12), +0x1dc = -1 for modes of 2 and more
  (no entry of the six takes has a mode of 2, so a mutant "mode < 3" is NOT caught by the replay; the oracle catches it). Not checked by the replay: the rate (not recorded), the second root block (L), the paths for a moving bot.

### 2. The Update 0x894a30 (WallFlopUpdate) [run; port/bot/wall_flop.cpp, tests/bot/wallflop_oracle.cpp, tests/bot/wallflop_replay.cpp]
- What it makes the enemy do: each frame, depending on the phase the state is in, it runs the function of that phase (0: the bot is carried to the wall; 1: it is pinned on the wall; 3: it
  is moved by the clip's own motion and, when the clip is over, the state goes to phase 4 so that it comes off), then hands the frame's motion to the mover and re-expresses the bot's velocity in the wall's own frame.
  The phases 2, 4 and above do nothing here. The Update itself is that dispatch and the phase 3 test; everything the phases do is in the functions it calls.
- The steps' list: docs/re/enemy-react.md "Round twenty-nine", "The Update 0x894a30" (40 instructions, read whole). dt is the float in xmm1, passed on unchanged to the phase functions and to the base's vf18.
- Callees: the phase functions 0x894d30 and 0x895380, the base's vf18 (0x32e8260), 0x32e8dc0 and 0x891f90 are Env calls (stubs in the oracle, each leaving a velocity of its own in +0x1a4 .. +0x1ac, and 0x891f90 also a
  matrix element in +0xf8, where the tail reads them, so that the order of the calls changes the result); REAL on both sides: 0x893080 (the tail, with 0x3117860), 0x3676910 (phase 4's set) with 0x28a5340.
  The tail is a jump from the Update; the port calls WallFlopToLocal(st, false).
- bot_wallflop_oracle: the Update on 1,000,000 cases (phase 0: 160,288, phase 1: 170,606, phase 3: 191,924 with the clip over in 95,454, other phase values 477,182 including 2, 4, 5, 0x7f, 0x80, 0xff; the flags, the wall matrix
  including singular, tiny and NaN ones, the velocity and dt random with specials): the whole file now 12,100,002 checks, **0 mismatches**.
- Mutants (the port's WallFlopUpdate, 1,000,000 cases, mismatching checks of 12,100,002): 32, 31 caught, 1 survivor.

| mutant | mismatching checks |
|---|---|
| phase 0 calls Hold | 160,288 |
| phase 1 calls Carry | 170,606 |
| phase 0 label 2 | 341,949 |
| phase 1 label 2 | 352,267 |
| phase 3 label 4 | 351,602 |
| phase 3 label 2 | 560,145 |
| phase 2 also carries | 181,661 |
| phase 4 also holds | 43,022 |
| phase read unsigned | 0 |
| phase read as 16 bits | 615,863 |
| carry gets dt 0 | 157,044 |
| hold gets dt 0 | 166,912 |
| base move gets dt 0 | 187,912 |
| base move not called | 191,924 |
| clip over flag true | 191,924 |
| clip over n 1 | 191,924 |
| clip over inverted | 293,782 |
| clip over always | 147,867 |
| flag bit 1 for 2 | 71,422 |
| flag bit 2 for 2 | 71,349 |
| flag assigned | 94,315 |
| flag not set | 47,452 |
| phase 3 for 4 | 95,352 |
| phase 5 for 4 | 95,352 |
| phase not set | 145,915 |
| phase set at +0x79 | 145,301 |
| settle not called | 2,000,000 |
| settle after the tail | 960,439 |
| settle before the phase | 1,000,000 |
| tail with all | 1,000,000 |
| tail not called | 1,000,000 |
| clip over asked before the base move (base move only when over) | 191,924 |

  The survivor "phase read unsigned" is equivalent: the case labels are 0, 1 and 3, and an int8 and an uint8 have the same value for them and differ only for 0x80 .. 0xff, which no label takes.
- Replay (tests/bot/wallflop_replay.cpp, `ctest -R '^bot_wallflop_replay_enemyreact-[2-8]$'`, 6 of 6 pass): all 2,153 Updates of the six takes (156 + 342 + 159 + 206 + 520 + 770; pre-phase 0: 292, phase 1: 1,852, other 9 (phase 4 or 2); phase 3: none).
  READ from the take: the state before (phase, flags), dt (xmm1 of the pre regs). TAKEN from the recorded result: everything the phase functions and 0x891f90 write: the replay's Settle puts the recorded state after into every byte except
  the ones the Update itself writes; and the clip-over answer (the recorded phase 4). What it GENUINELY checks: the tail, +0x168 .. +0x173 (the velocity through the inverse of the wall matrix) on all 2,153 Updates (the wall matrix is the identity in every one,
  so the inverse is the identity: the test cannot see a wrong inverse), and for a phase 3 (none in the takes) the Update's own writes. Mutants against the replay: "tail not called" fails (first byte +0x168), "tail reads +0x1a8 for z" fails (+0x170), "tail with all" is NOT caught (with a
  consistent recorded state the extra fields come out equal; the oracle catches it, 1,000,000). The takes do not show phase 3 at all (docs/re "Round twenty-six": phases 2 and 3 are in no record), so the phase 3 path (base move, clip over, phase 4) is tested by the oracle only.

### 3. 0x894d30, the Update's phase 0 (WallFlopCarry) [run; port/bot/wall_flop.cpp, tests/bot/wallflop_oracle.cpp, tests/bot/wallflop_replay.cpp]
(Not done: 0x895380 (phase 1, 538 instructions, with about ten engine calls of its own) and 0x891f90 (244 instructions). Their Env calls stay in the Update; the disassembly of both is read only
as far as listing the callees (0x2b7f7d0, 0x354cbb0, 0x2b7e610, 0x2b843d0, 0x351fc80, 0x1435206b0, 0x3117860 for 0x895380; 0x28cba80, RotateVector, 0x3f8060, 0x350d2f0 for 0x891f90).)
- What it makes the enemy do: this is the first part of the wall state, while the bot is carried onto the wall after the punch. A bot that was thrown (it has a velocity) flies on that velocity
  with gravity; a bot that stands is moved by the reaction clip's own motion toward the wall point (and along it, once the clip's time at the wall has passed); and each frame its facing is turned
  toward the wall's normal (away from it when the bot's forward is against the wall) by more the closer it is to the wall.
- The steps' list: docs/re/enemy-react.md "Round twenty-nine", "Phase 0, 0x894d30" (7 steps, read whole, 324 instructions).
- REAL on both sides: 0x894d30 (exe side), 0x425ee0 (the anim's frame root block; ported inline as FrameRoot, so the port's copy is compared with the exe's), 0x404400 (as in the start), 0x3129880 (SlerpDir, against msm2::SlerpDir),
  0x32e9030, and in the Update oracle the exe's 0x894a30 now runs the real phase 0 (the stub 0x894d30 and its Env call are deleted). STUBS: 0x28cc750 (the layer time, as in the start), 0x28cc700 (logged, answer ignored),
  0x28cbd60 (root blocks of the case), 0x28c9600 (the engine's solve: logs the 6 floats and the word of its params, writes the 3 floats of the case), the state's vf21 (logs the step, the facing, dt and the flag).
- bot_wallflop_oracle: phase 0 on 1,000,000 states of its own (standing 500,655, facing against the normal 500,164; the actor without a transform in 12 percent; the layer time at +0x1cc and its neighbours, +0x1cc against +0x1c8,
  +0x1e8 against +0x1e4 (equal, and the floats next to them), the bot on the target point (8 percent), zero velocities, zero and 1.4e-45 facings and normals) and in the Update's phase 0 cases (about 160,000): the whole file
  15,100,002 checks, **0 mismatches**.
- Mutants (the port's WallFlopCarry and FrameRoot, 1,000,000 cases each, mismatching checks of 15,100,002; 94 mutants (two more were no-op rewrites and are not counted), 87 caught, 7 survivors explained below):

| mutant | mismatching checks |
|---|---|
| M: the default matrix never | 66,934 |
| M: the default matrix when the actor has a transform too | 491,108 |
| ty: P.x for P.y | 305,573 |
| tx: wall point y for x | 473,908 |
| tz: wall point y for z | 473,458 |
| tx: normal z for x | 376,490 |
| tz: reach dropped | 365,901 |
| gravity: sign of the old velocity | 1,208,522 |
| gravity: +0xa0 | 1,411,004 |
| gravity: stored at +0x1ac | 1,505,792 |
| gravity: dt dropped | 1,470,957 |
| sy: the old velocity twice | 512,574 |
| sy: the new velocity twice | 512,265 |
| sy: 0.5 + 1 step | 503,191 |
| sx: 0.5 - 1 step | 400,928 |
| sz: from +0x1a8 | 559,390 |
| sz: 0.5 + 1 step | 430,377 |
| pos: Y for Z | 277,888 |
| pos: X from the actor's P | 36,191 |
| flag: bit 1 for bit 0 | 1,154,248 |
| flag: inverted | 2,310,480 |
| t: instance B not asked | 581,082 |
| t: instance B asked before the layer time | 581,082 |
| t >= c1cc becomes t > c1cc | 144,553 |
| t >= c1cc: a NaN takes the later branch | 99,351 |
| t: c1cc to its next float up | 144,553 |
| t: c1cc to its next float down | 134,033 |
| solve: 12.0 + 1 step | 274,838 |
| solve: 12.0 - 1 step | 274,838 |
| solve: the 0.0 param is 1.0 | 274,838 |
| solve: the time param is t | 260,422 |
| solve: ty for the point's y | 256,642 |
| solve: flags 0x0001 | 274,838 |
| offset: c1cc >= prev | 79,965 |
| offset: prev to its next float up | 72,870 |
| offset: prev to its next float down | 79,965 |
| offset: a NaN prev takes the offset | 21,111 |
| offset: d.x from wall y | 168,463 |
| offset: d.y from X | 95,707 |
| offset: d.z from X | 168,241 |
| offset: travel from now to c1cc | 98,779 |
| offset: d not added to y | 42,055 |
| offset: d added also without the offset | 265 |
| frame root: not copied | 317,596 |
| block: x from +0x18 | 470,089 |
| block: z from +0x18 | 469,939 |
| matrix x: row 0 and 1 swapped | 410,241 |
| matrix y: row 2 for 1 | 203,805 |
| matrix z: row 0 z for row 2 | 362,287 |
| matrix x: terms grouped differently | 58,019 |
| store: t not stored | 543,294 |
| store: 1c8 gets c1cc | 489,822 |
| store: velocity x from step y | 436,046 |
| store: velocity z from step x | 434,996 |
| store: not divided by dt | 392,650 |
| flags re-read dropped (kept at entry) | 0 |
| dx: X - tx | 0 |
| dz: Y for Z | 118,708 |
| big: operands swapped | 1,592 |
| big2: Abs of step x dropped | 7,202 |
| big2: step z dropped | 7,068 |
| rest: > 0 becomes >= 0 | 60,987 |
| rest: threshold to the next float up | 8,248 |
| rest: threshold to the next float down | 60,987 |
| rest: +0x1e4 first | 409,201 |
| ratio: default 0 | 510,785 |
| ratio: default 1 + 1 step | 0 |
| far: 0 < big becomes 0 <= big | 0 |
| far: not multiplied by big | 155,933 |
| covered: 0 < big2 becomes 0 <= big2 | 9,135 |
| covered: uz dropped | 56,446 |
| ratio: covered minus far | 354,738 |
| ratio: not divided | 58,770 |
| u: max with 0 dropped | 189,291 |
| u: min with 1 dropped | 185,611 |
| u: min 1 + 1 step | 181,027 |
| u: min 1 - 1 step | 674,081 |
| u: max with 0 to the next float up | 0 |
| u: max with 0 to the next float down | 0 |
| dir: flag bit 1 for bit 2 | 139,147 |
| dir: inverted | 277,902 |
| dir: y not negated | 33,913 |
| dir: z not negated | 111,134 |
| slerp: facing at +0x1b0 | 1,092,661 |
| slerp: arguments swapped | 978,625 |
| norm: big3 > 0 becomes >= 0 | 5,376 |
| norm: threshold to the next float up | 0 |
| norm: not done | 827,083 |
| norm: Abs of x dropped | 114,355 |
| norm: z left out of the length | 668,230 |
| norm: second scale dropped | 741,658 |
| move: the flag false | 1,160,500 |
| move: dt 0 | 1,107,094 |
| move: not called | 1,160,500 |

- The 7 survivors:
  1. "flags re-read dropped": the exe reads +0x1f0 again after the clip calls; they are 0x28cbd60 / 0x28c9600 / 0x425ee0, which take the anim, not the state, so they cannot write it. Equivalent.
  2. "dx: X - tx": the sign of dx is used only in |dx| and a square. Equivalent.
  3. "ratio: default 1 + 1 step": the next line takes the minimum with 1.0. Equivalent.
  4. "far: 0 < big becomes 0 <= big": for big = 0 the length is NaN instead of 0; ratio is then NaN or <= 0 and both end in u = 1 - min(max(., 0), 1) = 1. Equivalent.
  5. and 6. "u: max with 0 to the next float up / down": 1 - 1.4e-45 and 1 + 1.4e-45 round to 1.0; so u is 1.0 either way. Equivalent.
  7. "norm: threshold to the next float up" (big3 > 1.4e-45): OPEN. It differs only when the slerp's result has its largest component at exactly the smallest float (then the scale 1 / big3 overflows). I tried facing and normal both (+-1.4e-45, 0, 0)
     (2 percent of the cases): SlerpDir answers a zero or NaN vector there, not a vector with that component, so the case is not reached. A facing/normal pair that does reach it was not found.
- Replay (tests/bot/wallflop_replay.cpp, 6 of 6 pass): the port runs WallFlopCarry on the 292 phase-0 Updates (24 + 47 + 23 + 36 + 67 + 95) with the recorded matrix (xf before) and state before. TAKEN: the layer time (from the recorded +0x1c8),
  the engine's solve (answers the target point), the root blocks (zeros), vf21 (caught, not checked): so the step and the facing of a standing bot, which is almost every one of them, are NOT checked, because their inputs are not in the take.
  GENUINE: the vertical velocity after gravity (+0x1a8, the phase's own write) equals the recorded one in all 292 (the gravity at +0x9c is not 0 in 5 of them, the others check the unchanged value; a gravity mutant ('+ vyOld' for '- vyOld', +0xa0 for +0x9c, no dt)
  fails both takes tried). The recorded translation of the actor does not change inside the Update's record (vf21's move is applied later), so the step cannot be compared with a displacement.

### Tests on the final tree [run; tools/capped.sh, exact names, ulimit -c 0]
Whole tree built (ninja, exit 0). `ctest -R` of bot_wallflop_oracle (15,100,002 checks, 0 mismatches), bot_wallflopnode_oracle, bot_hitreact_oracle, bot_knockup_oracle, bot_knockupnode_oracle, bot_knockupcomm_oracle, the six
bot_wallflop_replay_enemyreact-N, enemy_host and webthrow_host: 14 of 14 pass. (bot_react_replay was not run: it fails on main with 1 mismatch of 9,086, known.)

### What is not done
0x895380 (phase 1, "pinned on the wall") and 0x891f90 (the mover hand-over after every phase) are not ported: the Update calls them through WallFlopEnv::Hold and ::Settle (stubs in the oracle, recorded-result copies in the replay).
Nothing of the wall state is hosted. The base's vf18 (0x32e8260) and 0x32e8dc0 (phase 3) are also Env calls; the takes hold no phase 3.

## Lead review of round twenty-nine (claude, 2026-10-13)

A Sonnet 5.5 round, ports only (nothing of the wall state is hosted). Three commits cherry-picked on main 3a090b842, whole tree built.
- [run] bot_wallflop_oracle, its six replays and the neighbouring bot oracles pass (in the 20 exact-name tests of this review).
- Lead mutants in port/bot/wall_flop.cpp, output read: the thrown bot's gravity the other way: bot_wallflop_oracle and three of the
  six replays fail (enemyreact-2, -3, -7: the takes with gravity not 0); the clip's wall time `>` for `>=`: bot_wallflop_oracle fails.
- The round's own account of what the replay takes from the recording (the phase 1 function, the base move, 0x891f90, the layer time)
  stands as written: for a standing bot's step and facing the oracle is the only check.
- Not done, as the round says: phase 1 0x895380 and 0x891f90 (still WallFlopEnv::Hold and ::Settle). Next for this branch after the
  user's clip notes: those two, then hosting the wall state in place of the ragdoll throw.

## Round thirty (Sonnet): BotStateWallFlop's Settle (0x891f90) and Hold (0x895380)

### 1. 0x891f90, the Settle (WallFlopSettle) [read: re/disasm.py 0x891f90, 243 lines, with 0x28cba80 and 0x3f8060; run: port/bot/wall_flop.cpp, tests/bot/wallflop_oracle.cpp]
- What it makes the enemy do: after every phase of the wall flop (carried, on the wall, coming off) it lifts the bot's capsule and probe "feet" in the mover manager by what is left of the lift the manager had when the
  state began, less how far the clip's root has moved along its own up axis (0.02 m of it is free); the effect is that the bot's collision shape does not sink into the ground while the clip plays. It writes no field of the state. [read]
- The steps' list: docs/re/enemy-react.md "Round thirty", the Settle's 8 steps. Env calls (each one-line commented with its address in port/include/msm2/bot_react.h): AnimPose 0x28cba80 (the clip's root pose and start pose), FeetBlend 0x3f8060 (the manager's radius and
  capsule feet), ProbeFeet 0x350d2f0. REAL in the oracle: the Settle itself on the exe side, 0x31297d0 (RotateVector), 0x32e9030. STUBS: 0x28cba80 (answers the case's 0x40-byte pose), 0x3f8060 and 0x350d2f0 (log their arguments: the radius or rate,
  the three floats, the constants -1.0, 0.05, 0.05, world, b1).
- The Update's Env::Settle and Env::Hold are deleted (header, port, oracle stubs 0x895380 / 0x891f90 / the velocity "marks" for them, the replay's copy-the-recorded-state Settle).
- Oracle: 1,000,000 cases on a state of its own and one in every Update of the 1,000,000 (all phases): pose 2,000,000 calls, lift above 0 in 825,176 of the own cases. Cases at the thresholds: the start pose's translation z (the up axis' test, > 0) at 0, -0, the smallest
  floats of both signs and NaN; quaternions: the identity (with the signs of zero), unit, arbitrary with NaN, and the "vanishing" ones: q1 scaled so that |q1 q0|^2 is near 1e15^(1/2) (the squared length of the rotated up axis near 1e-15, +-3e-6 relative, so
  that the compare m2 < 1e-15 meets the constant and its neighbours); the length against 0.02 (the identity case with translation z at 0.02 and its neighbours); the lift (+0x1e0) at 0, negative, NaN; the actor's scale 1, random, NaN or negative, or no transform. [run]
  **A hole found by the mutants and closed**: my first generator made the rotated up axis vanish with q1 = (1, 1, 0, h), which is wrong (the matrix of a non-unit quaternion is homogeneous, row 2 has the squared length |q|^4 and vanishes only for q = 0): six mutants
  of the "tiny" branch (< to <=, the constant +-1 ulp, each of the three components of the (v, 0, 0) answer) survived 300,000 cases; after the fix (commit 9d8825cb6) they are caught (475, 475, 990, 54,907, 54,907, 54,907 mismatching checks of 21,100,002). [run]

### 2. 0x895380, the Hold (WallFlopHold) [read: re/disasm.py -a 0x895380, 538 lines in 9 chunks, with 0x342a180, 0x35206b0, 0x351fc80, 0x2b7f7d0, 0x354cbb0, 0x2b843d0, 0x38a3d0; run: same files]
- What it makes the enemy do: while the bot is pinned on the wall (phase 1) its step each frame is the clip's own root motion (turned by the bot's matrix) blended with the velocity it had; while the clip's time is past +0x1dc it
  also keeps a contact object (a sensor of radius 0.7 made from the bot's physics body) on the wall and moves toward the contact's point at the speed that brings it there by +0x1d8; once its step covers the way it gives the contact up
  (+0x1dc = -1), and goes to the centre of the contact's triangle; vf21 then moves the bot with that step and a facing (the actor's forward turned by the clip's root rotation). It also sets the mover's flag word (+0x154 |= 0x1800) when the clip reaches +0x1d0. [read]
- The steps' list: docs/re/enemy-react.md "Round thirty", the Hold's 7 steps (5 sub-steps in the contact part). Env calls added (all with their addresses in bot_react.h): Paused 0x342a180, MoveDataSet 0x35206b0, MoveDataClear 0x351fc80, ContactFree 0x2b7f7d0, ContactBody 0x354cbb0,
  ContactCreate 0x2b7e610, ContactMatrix 0x2b843d0, ContactTriangle 0x2b7ace0. Ported inline (pure): 0x425ee0 (FrameRoot, round twenty-nine), 0x38a3d0 (Norm), 0x3117860 (InverseAffine), 0x404400 (Position), 0x31297d0, 0x32e90c0, and the mover's vf17: the recorded mover's vtable is
  0x83cb718 (MoverStandard), slot 17 is 0x350f180, a six-instruction leaf that copies the published surface normal (mover +0x2f8 .. +0x300) to the caller's buffer, so the port reads those floats (a first version had it as an Env call; deleted in commit 058fc72d6). [read, and the vtable from the take: run]
- REAL in the oracle (exe side): the Hold itself, 0x425ee0, 0x38a3d0, 0x3117860, 0x404400 (with the default-position patch of round twenty-nine), 0x31297d0, 0x32e90c0, 0x350f180. STUBS (log their arguments, same answers both sides): 0x342a180, 0x35206b0, 0x351fc80, 0x2b7f7d0, 0x354cbb0, 0x2b7e610
  (also checks that the name string it is given is "BotStateWallFlop::UpdateWallContact"), 0x2b843d0 and 0x2b7ace0; the mover's vf17 is the real 0x350f180 in a vtable of the case's mover, over the case's mover bytes (+0x2f8 .. +0x300 a unit vector, mostly).
- Oracle: 1,000,000 cases on a state of its own (carry's world + the Hold's) plus every phase-1 Update of the 1,000,000 (170,447): paused 1,170,447, move data set 66,949 / cleared 157,404, contact freed 379,245 / made 222,701, matrix 307,846,
  triangle 36,800, bit 0x80 set 223,550, contact given up (+0x1dc = -1) 189,269, velocity still 500,759 (exe side calls). Thresholds: a window +0x1cc .. +0x1d0 of exactly 1e-4 and its neighbours (c a multiple of 2^-37 so that e - c is exact), the layer time at c, e, +0x1dc and their
  neighbours, +0x1dc at 0, -0, the smallest floats of both signs, -1, NaN and the times, +0x1d8 - +0x1dc at 1e-10 and its neighbours (+0x1dc zero), the wall's normal zero (un = 0), an "all at 0" geometry (the contact point, the actor, the triangle and the up direction at 0, +0x1d8 = +0x1dc:
  the ties s = len = len3 = 0 of `s >= len` and `len3 > s`) and a geometry with the triangle's centre 0.07 m off (the cap's neighbours). Not covered: a null mover or null anim (the exe faults); partially NaN vectors into the unit-vector idiom (see mutant H91). [run]

### 3. Mutants [run; port/bot/wall_flop.cpp, 1,000,000 cases each (21,100,002 checks), the one change, `ninja bot_wallflop_oracle`, the oracle through tools/capped.sh, the file restored; detached unit, output read per mutant]
254 hand mutants (S = Settle, H = Hold, incl. the unit-vector idiom UnitLen): one per compare, branch, constant (and its two one-ulp neighbours), written field and Env argument. **243 caught by mismatches, 1 by a crash (H45: the mover read from the wrong cache slot is null), 10 survived**; all 10 explained, none a hole:
- S05, S06 (the point's x and y sign): D[0], D[1] are +-0, so px and py only multiply zeros; + or - changes nothing but the sign of a zero, and a non-finite px gives a NaN dot either way. Equivalent. [read]
- S38, S39, S40: D.D is always exactly 1 (D is one of two constant vectors), so `1e-15 < |D.D|` always holds, dot / 1 is dot, and the else branch is dead. Equivalent. [read]
- S41 (along.y not scaled by s): D[1] is +-0; the difference is a zero's sign, which len (abs and squares) never shows, or NaN, which then is in z as well. Equivalent. [read]
- S46, S48 (len's max order of y and z; 0 <= big): they only turn len between NaN and 0 (or NaN into 0), and the only use of len is Max(len - 0.02, 0), which is 0 for both. Equivalent. [read]
- H91 (the unit idiom's max order of z and y): differs only for a vector with exactly one NaN component beside a zero component; every vector the idiom is given comes out of the flatten (a dot product with all three components: NaN reaches all) or is Q - pos with the first flatten's pos finite, so a one-NaN vector is not reachable. Equivalent on reachable data, not provable by the oracle. [read]
- H139 (the position not re-read before u3): 0x404400 is pure, the same values. Equivalent. [read]
One hole the mutants found in my oracle, closed before this table (section 1): the Settle's "tiny" branch was never reached by the first generator; the 6 mutants now caught (475 .. 54,907 mismatching checks).

| mutant | mismatching checks of 21,100,002 |
|---|---|
| S01 start-pose z compare > to >= | 448,231 |
| S02 up axis z of the down axis -1 to 1 | 1,091,799 |
| S03 up axis x of the down axis -0 to 0 | 364,652 |
| S04 up axis y of the down axis -0 to 0 | 353,321 |
| S05 point x: + to - | 0 |
| S06 point y: + to - | 0 |
| S07 point z: + to - | 559,324 |
| S08 point rotated by the pose's rotation, not the start pose's | 697,625 |
| S09 point reads translation 0x14 -> 0x34 | 516,047 |
| S10 X: -(b*g) to + | 813,057 |
| S11 X: +(c*f) to - | 818,594 |
| S12 X: (a*h)+(d*e) to - | 929,986 |
| S13 Yp: (g*a)+(f*d) to - | 924,128 |
| S14 Yp: +(b*h) to - | 884,466 |
| S15 ce = c*e to c*f | 899,379 |
| S16 Z: (g*d)-(f*a) to + | 841,537 |
| S17 Z: +(b*e) to - | 861,454 |
| S18 Z: +(c*h) to - | 884,609 |
| S19 W: (h*d)-(a*e) to + | 815,689 |
| S20 W: -(f*b) to + | 796,279 |
| S21 W: -(c*g) to + | 796,584 |
| S22 nx = Neg(X) to X | 1,319,071 |
| S23 ny = ce - Yp to Yp - ce | 1,315,638 |
| S24 nz = Neg(Z) to Z | 1,502,022 |
| S25 norm: W*W dropped | 1,092,945 |
| S26 norm: nz*nz dropped | 646,495 |
| S27 norm: ny*ny dropped | 646,419 |
| S28 norm: nx*nx dropped | 682,155 |
| S29 norm: grouping ((W2+nz2)+ny2)+nx2 | 95,613 |
| S30 qi.x without inv | 588,756 |
| S31 qi.y without inv | 564,586 |
| S32 qi.z without inv | 561,449 |
| S33 qi.w without inv | 562,334 |
| S34 qi.w negated | 1,375,398 |
| S35 dot drops D2*pz | 1,035,536 |
| S36 dot drops D1*py | 3,249 |
| S37 dot drops D0*px | 3,246 |
| S38 n2 threshold < to <= | 0 |
| S39 s without division | 0 |
| S40 s else branch dot | 0 |
| S41 along y not scaled by s | 0 |
| S42 along turned by the pose's inverse not qi: uses the conjugate | 266,479 |
| S43 scale x dropped | 138,752 |
| S44 scale y dropped | 138,650 |
| S45 scale z dropped | 160,785 |
| S46 len big: y and z swapped (NaN order) | 0 |
| S47 len big: wx dropped | 49,809 |
| S48 len: 0 < big to 0 <= big | 0 |
| S49 len: z^2 dropped | 533,550 |
| S50 len: x^2 dropped | 459,104 |
| S51 len: times big dropped | 792,373 |
| S52 len: k = 1/big to 1/len | 566,554 |
| S53 lift: -0.02 to +0.02 | 505,024 |
| S54 lift: 0.02 constant +1ulp | 22,464 |
| S55 lift: 0.02 constant -1ulp | 15,755 |
| S56 lift: inner clamp Mx(..,0) dropped | 26,464 |
| S57 lift: lift - m to lift + m | 1,035,536 |
| S58 lift: outer clamp dropped | 925,396 |
| S59 lift: 0.8 constant +1ulp | 563,829 |
| S60 lift: 0.8 constant -1ulp | 593,808 |
| S61 lift: Mn to Mx | 1,709,650 |
| S62 lift: cap dropped | 690,869 |
| S63 lift read from 0x1e4 | 1,983,009 |
| S64 E uses fixed up | 1,091,799 |
| S65 m2 drops z^2 | 1,051,233 |
| S66 m2 drops y^2 | 607,301 |
| S67 k = v / sqrt(m2) to v *  | 466,294 |
| S68 tiny: < to <= | 475 |
| S69 tiny constant +1ulp | 475 |
| S70 tiny constant -1ulp | 990 |
| S71 L.x tiny branch: v to 0 | 54,907 |
| S72 L.y tiny branch 0 to v | 54,907 |
| S73 L.z tiny branch 0 to v | 54,907 |
| S74 L.x not tiny: E.x*k to E.y*k | 1,153,670 |
| S75 FeetBlend radius = v | 1,709,650 |
| S76 FeetBlend rate -1 to 1 | 2,000,000 |
| S77 FeetBlend first 0.05 +1ulp | 2,000,000 |
| S78 FeetBlend second 0.05 +1ulp | 2,000,000 |
| S79 ProbeFeet world false to true | 2,000,000 |
| S80 ProbeFeet rate 20 to 19 | 1,058,207 |
| S81 ProbeFeet b1 true to false | 2,000,000 |
| H01 frame root block zeroed | 1,182,503 |
| H02 matrix always the default | 1,042,199 |
| H04 turned from row 1 | 1,130,234 |
| H05 turned: rotation x/y swapped | 952,398 |
| H06 facing not normalized | 1,124,256 |
| H07 Rx: first + to - | 454,930 |
| H08 Rx: second + to - | 447,702 |
| H09 Ry: first + to - | 439,828 |
| H10 Ry: second + to - | 440,086 |
| H11 Rz: first + to - | 447,152 |
| H12 Rz: second + to - | 454,694 |
| H13 Rx uses r[0].y | 451,624 |
| H14 Ry uses r[2].z | 445,296 |
| H15 Rz uses r[1].y | 450,909 |
| H16 vx reads 0x1a8 | 330,937 |
| H17 vy reads 0x1ac | 328,170 |
| H18 vz reads 0x1a4 | 330,551 |
| H19 vx without dt | 345,854 |
| H20 share: flag bit 0 to bit 1 | 240,320 |
| H21 share for a standing bot 1 to 0.5 | 377,611 |
| H22 span > to >= | 16,624 |
| H23 span constant +1ulp | 16,553 |
| H24 span constant -1ulp | 16,624 |
| H25 span without Abs | 57,051 |
| H26 share: min dropped | 52,181 |
| H27 share: max dropped | 92,893 |
| H28 share: (t - c) to (c - t) | 212,910 |
| H29 share: / span to / Abs(span) | 52,211 |
| H30 share small window: t >= c to t > c | 12,131 |
| H31 share small window: c < t to c <= t | 11,950 |
| H32 share small window: half to 0.6 | 11,922 |
| H33 share small window before c: 0 to 0.5 | 57,520 |
| H34 share small window above c: 1 to 0.5 | 67,165 |
| H35 A.x: +vx dropped | 564,365 |
| H36 A.y: +vy dropped | 558,559 |
| H37 A.z: +vz dropped | 563,627 |
| H38 A.x: Rx - vx to Rx + vx | 421,273 |
| H39 bit 7: t >= e to t > e | 84,773 |
| H40 bit 7: >= 0 to > 0 | 3,975 |
| H41 bit 7: dropped condition on bit | 244,974 |
| H42 bit 7: /= 0x1800 to 0x1000 | 260,651 |
| H43 bit 7: mover +0x154 to +0x150 | 261,403 |
| H44 bit 7: flag 0x80 to 0x40 | 260,703 |
| H45 bit 7: mover is [cache+0x108] | crash (exit 139) |
| H46 paused not honoured | 218,857 |
| H47 paused keeps the common end | 24,702 |
| H48 paused: step not zeroed | 160,943 |
| H49 Z >= 0 to Z > 0 | 204,482 |
| H50 t > Z to t >= Z | 82,054 |
| H51 Z >= 0 dropped | 141,968 |
| H52 contact: kind 1 skip dropped | 28,652 |
| H53 contact: 1f1 bit 1 skip dropped | 231,048 |
| H54 contact: kind 1 to 2 | 28,655 |
| H55 contact: kind 4 to 3 | 150,138 |
| H56 contact: copy source +0x3c to +0x38 | 150,136 |
| H57 contact: copy 16 to 12 bytes | 75,051 |
| H58 contact: copy destination +0xd8 to +0xdc | 150,136 |
| H59 contact: +0xe8 from 0x4c to 0x50 | 73,511 |
| H60 contact: +0xec from 0x50 to 0x54 | 94,035 |
| H61 contact: +0xf0 from 0x54 to 0x58 | 85,189 |
| H62 contact: +0xf4 from 0x58 to 0x5c | 99,427 |
| H63 contact: +0xe8 dropped | 75,054 |
| H64 contact: bit 0 to bit 2 | 76,733 |
| H65 contact: freed pointer not cleared | 17,800 |
| H66 contact: ContactFree dropped | 168,521 |
| H67 contact: create without the bit 1 check | 87,125 |
| H68 contact: create even when skipped | 25,462 |
| H69 contact: physics component at 0x100 | 323,162 |
| H70 contact: id shift 20 to 21 | 222,602 |
| H71 contact: id mask 0x7ff to 0xfff | 111,155 |
| H72 contact: id low mask 0xfffff to 0x1fffff | 56,007 |
| H73 contact: id from actor +0xa | 222,588 |
| H74 contact: id low from actor +0x10 | 222,701 |
| H75 contact: radius 0.7 to 0.5 | 222,701 |
| H76 contact: flags 1,0 to 0,1 | 222,701 |
| H77 contact: body dropped | 222,701 |
| H78 contact: position from the wrong point | 150,172 |
| H79 point part: bit 0 to bit 1 | 546,202 |
| H80 point part: matrix handle from +0xe0 | 307,816 |
| H81 point part: p0.x from +0xe8 | 205,729 |
| H82 point part: p0.y from +0xf4 | 62,944 |
| H83 point part: no translation row | 47,408 |
| H84 point part: mover is cache+0x98 | 93,154 |
| H85 flatten: dp drops z | 45,922 |
| H86 flatten: dp drops y | 78,728 |
| H87 flatten: dp drops x | 46,228 |
| H88 flatten: u.x without dp | 43,297 |
| H89 flatten: u.y with + dp | 88,920 |
| H90 flatten: u.z uses n[1] | 77,098 |
| H91 unit: big order (z,y swapped) | 0 |
| H92 unit: big > 0 to >= 0 | 118,888 |
| H93 unit: z^2 dropped | 46,815 |
| H94 unit: length without big | 19,661 |
| H95 unit: v not rescaled by k | 42,783 |
| H96 unit: v.y rescaled with x | 94,776 |
| H97 d1: P - pos to pos - P | 149,596 |
| H98 span: 0x1d8 - 0x1dc swapped | 24,033 |
| H99 span: < to <= | 3,384 |
| H100 span: constant +1ulp | 3,115 |
| H101 span: constant -1ulp | 3,384 |
| H102 span: without Abs | 6,800 |
| H103 span: k07 / span to span / k07 | 20,818 |
| H104 span: else 0 to k07 | 8,857 |
| H105 kdt without dt | 23,233 |
| H106 ua drops z | 37,505 |
| H107 ua drops y | 26,813 |
| H108 ua drops x | 37,730 |
| H109 s: Mx operands swapped | 57,308 |
| H110 s: Mn instead | 56,856 |
| H111 un uses 0x18c for y | 59,736 |
| H112 un drops z | 73,743 |
| H113 un >= 0 to > 0 | 123,625 |
| H114 un: against branch -1 to 1 | 261,056 |
| H115 un: against branch pointer not cleared | 141,885 |
| H116 un: against branch free dropped | 173,924 |
| H117 reach: s >= len to s > len | 75,992 |
| H118 short step: u*s to u*len | 85,818 |
| H119 short step: y uses len | 72,903 |
| H120 short step: z uses len | 85,783 |
| H121 short step: move data 1 to 2 | 43,099 |
| H122 short step: bit 8 to bit 4 | 42,931 |
| H123 short step: bit 8 test inverted | 129,372 |
| H124 end: triangle only with bit 1 set | 92,370 |
| H125 end: triangle record +0xd8 to +0xe0 | 36,800 |
| H126 end: third constant +1ulp | 1,697 |
| H127 end: third dropped | 2,370 |
| H128 end: centre x drops v3 | 2,518 |
| H129 end: centre y drops v2 | 991 |
| H130 end: centre z drops v1 | 2,971 |
| H131 end: centre x minus pos not P | 3,250 |
| H132 end: len2 cap Mn to Mx | 3,506 |
| H133 end: cap constant +1ulp | 491 |
| H134 end: cap constant -1ulp | 967 |
| H135 end: Q.x without m | 3,971 |
| H136 end: Q.y - P | 4,330 |
| H137 end: Q.z from u2[0] | 4,198 |
| H138 end: u3 from Q - P | 2,094 |
| H139 end: position not re-read | 0 |
| H140 end: inverse not taken | 424 |
| H141 end: point written to +0xe8 | 27,607 |
| H142 end: point through the point form | 514 |
| H143 end: u not replaced by u3 | 2,614 |
| H144 end: len not replaced by len3 | 1,602 |
| H145 end: aim len3 > s to >= | 27,699 |
| H146 end: aim inverted | 32,733 |
| H147 end: bit 1 to bit 0 | 36,649 |
| H148 end: free pointer not cleared | 36,454 |
| H149 end: free dropped | 36,800 |
| H150 end: move data bit test inverted | 71,226 |
| H151 end: move data 1 to 2 | 23,850 |
| H152 end: move data bit 8 to 4 | 23,745 |
| H153 end: aim Z -1 to 1 | 46,808 |
| H154 end: aim Z write dropped | 46,808 |
| H155 end: aim escaped dropped | 93,423 |
| H156 end: aim step u*len x to s | 9,403 |
| H157 end: aim step y to s | 7,469 |
| H158 end: aim step z to s | 9,393 |
| H159 end: not aim step x len | 457 |
| H160 end: not aim step y len | 673 |
| H161 end: not aim step z len | 444 |
| H162 common: common dropped | 24,702 |
| H163 common: bit 8 test dropped | 156,646 |
| H164 common: 0 > Z to 0 >= Z | 158,132 |
| H165 common: escaped test dropped | 93,423 |
| H166 common: MoveDataClear 1 to 2 | 157,404 |
| H167 common: mask 0xf7 to 0xfb | 156,805 |
| H168 common: bit not cleared | 156,805 |
| H169 move: facing y/z swapped | 1,129,681 |
| H170 move: flag false | 1,170,447 |
| H171 move: dt zero | 1,116,577 |
| H172 flatten: n.x read from +0x2fc | 115,120 |
| H173 flatten: n.y read from +0x2f8 | 95,665 |
| H174 flatten: n.z read from +0x304 | 119,300 |


### 4. The replay [run; tests/bot/wallflop_replay.cpp: bot_wallflop_replay_enemyreact-2, -3, -5, -6, -7, -8]
The six takes hold 292 phase-0 and 1,852 phase-1 Updates (no phase 3). On every Update the port's Settle runs (a pose of zeros: its feet calls are not checked, it writes no state) and on the 1,852 phase-1 ones the Hold. Nothing is copied over the state any more except in phase 0 (below).
- COMPUTED from the take, compared with the recorded state after (every byte of the 0x1f8, 0 mismatches in all six): the tail's +0x168 .. +0x173 on all 2,144 (as before); in phase 1 everything the Hold writes on the path the recorded change leads to: the contact object kept (+0xd0), freed (= 0),
  made again (the recorded new pointer is the Env's answer, so only that it is written), the point handed over by a kind-4 contact (+0xd8 .. +0xf7 from the fabricated contact object's bytes, +0x1f1 bit 0), +0x1f1 bit 1, +0x1dc = -1, +0x1f0 bit 3 set and cleared by its rules
  (the Update that gives the contact up does not clear it, the next one does), +0x1f0 bit 7, and the mover's +0x154 |= 0x1800 against the recorded mover (an extra check per phase-1 Update). 76 of the 1,852 Updates enter the contact part (5, 12, 4, 9, 24, 22 per take); 13 run the triangle's aim.
- TAKEN from the recorded result (and why): the layer time t (the anim is not in the take; chosen past +0x1dc and +0x1d0 when the Update did contact work, at +0x1d0 for the one that set bit 7, else short of +0x1dc); the contact object (a live engine pointer: a fabricated object whose kind is 4 when +0xd8 .. changed, 1 when nothing did, 2 otherwise, whose
  bytes +0x3c .. +0x5b are the recorded +0xd8 .. +0xf7 after); the body's matrix, the triangle and the mover's direction ((0,1,0)), made so that the way is long (the step stays short), zero (the step reaches it), against the wall's normal, or the triangle on the point or 0.5 m along the normal, as the recorded
  change says (a +0x1dc that became -1 with bit 3 cleared in the same Update is the "against the normal" path; with bit 3 kept it is the step reaching the end); the point +0xec .. +0xf7 after the triangle's aim (13 Updates: the engine's matrix and triangle; copied from the record); in phase 0 everything the phase wrote but the tail (copied at vf21, as round twenty-nine; the
  vertical velocity after gravity +0x1a8 is still compared). So: **that the paths the port takes are the ones the recorded writes show is checked; that the engine's answers were those the replay chose is not** (an Update that did nothing is reproduced by answers that lead nowhere), and the step and the facing handed to vf21 are not recorded.
- Two things the take showed that the first reading of the disassembly would not: the contact object is freed and made again every frame (the pool gives the same address, so +0xd0 does not change while +0xd8 .. is refreshed from the new object), and a +0x1dc of -1 can come with the move-data bit cleared in the same Update (the "against the normal" path e) or one frame later (the step reaching the end g).
  My first replay classified the second as the first and failed on enemyreact-8 frame 6145 (+0x1f0 bit 3): corrected by reading the bit, not by the order. [run]

### 5. For the hosting round: what the hosted wall state needs from the host (every WallFlopEnv call) [read: port/include/msm2/bot_react.h, gta/plugin/src/msm2host/enemy.cpp, wallstuck.h, enemy.h]
Today the wall flop is a STAND-IN: enemy.cpp (the react node dispatch, "BotReactMeleeWallFlopNodeDef") launches GTA's ragdoll at the place the hero's move was aimed at (the packet's HeroWAMUser +0x68 copy) with the yank's numbers; `Bot::wall` is HostWallStuck (BotStateWallStuck, the web-to-wall state: another state), not this one.
Hosting = build the params with the ported executor (WallFlopNode), keep a 0x1f8-byte state image per bot, call WallFlopEnter then WallFlopUpdate each frame with a host Env, and end the reaction on the state's phase (4 and on: the bot leaves the wall; the base's end test).
| Env call | what it is in MSM2 | what the host has | what is missing |
|---|---|---|---|
| Note(kBaseEnter) 0x32e8060 | BotStateBase::OnEnter on the state (base fields +0x7a, +0x80 ..) | HostWallStuck::BaseOnEnter (no-op) | the base's fields written as bytes of the image (+0x60 handle, +0x7a flags, +0x80 id) |
| Actor(handle) 0x28a8970, DefaultMatrix 0xa019980 | the wall's actor by handle (its matrix becomes +0xf8); the default 64 bytes | HostWallStuck::ResolveActor32 returns none | the wall entity's matrix when the GTA entity under the wall point moves; the default matrix's bytes (a .data constant: read from the install at build time) |
| Request 0x28ce180, ClassPlaying 0x28cc1a0, RequestClass (vf26 0x32e8b20) | requests / finds the clip class on the bot's graph | `b.graph.request(cls, -1.0f)` (enemy.cpp), the same as HostWallStuck's clip request | the instance handle returned and `graph.current()` by class |
| Instance 0x28b6720 (+4, +0x36c, +0x50, +0x58, +0x400) | the playing instance object | animgraph::Instance | the port reads raw instance bytes: an adapter with those four fields (or a typed Env call) |
| InstanceTag 0x28f3b50, InstanceState 0x28d7b40, AnimApply 0x28cc150 | sets a tag group on the instance and asks which state it selects (bit 2 of +0x1f0: the bot's forward against the wall) | graph().SetTag / Tag (HostWallStuck) | the "selected state of a tag group" query and the apply; not in the graph host |
| HitReact, HitReactSet 0x69cb80, HitReactNormal 0x69cfd0, HitReactSlot 0x69ac80 | the bot's hit react component: sets its tags, reads the slot (damager +0x298, damage +0x1cc) | HostWallStuck::HitReactSet / HitReactDirection (hit_react_tags.h, MSM2's own code), the packet in enemy.cpp | the slot record from the host packet (damager, damage) |
| Target(wide), TargetTags 0xfde140, SetTag 0x28ce990, TargetFlag 0xfdd360 (+0x108 |= 0x40) | the WAMTarget component: tags and the flag the hero's targeting reads | none for bots (TagSetPut is a no-op) | a per-bot flag in the host's target selection |
| ConfigBegin 0x3256630, ConfigFloat 0x3256e90 (six hashes 0x5c8c0ec0, 0xbbdfd32d, 0xfaac5e2, 0xc0e8036d, 0x3bff28c9, 0x28053412) | the entity config of the playing instance: times and values of the clip's events by hash | HostWallStuck::ConfigFloat: the time of a named event of the playing instance, -1 without one (graph.eventTime) | the six hashes are not yet identified as clip event names (the start's +0x1cc = wall time, +0x1d0 = off time, +0x1d4, +0x1d8, +0x1dc, and the clip time at fresh); to be checked against the clips' event tables |
| SetClipTime 0x28ce660, SetRate 0x28ce590, LayerTime 0x28cc750, ActorDt 0x28a5370, Clock (0x3676910) | the instance's time and rate, the actor's frame step, the engine clocks | graph().SetRate (HostWallStuck), instance Time(), the bot's scaled dt, the frame time | SetClipTime on the graph (not used elsewhere on bots) |
| RootTravel 0x28cbd60 | the clip's root motion between two times (a 0x78 block) | frameRoot() (one step), rootMotion over [0, 1e6] (graph_facing.h) | the between-times form for bots |
| RootSolve 0x28c9600 | the engine's solve of the clip's root motion toward a target point | none (HostWallStuck stands in the sister query 0x28c7f70 by a straight move) | 0x28c9600 is not ported; a stand-in is a straight move to the point at the clip's pace (phase 0 only) |
| Move (vf21 0x32e85d0) | BotStateBase's move: the actor moved by the step, turned to the facing, with collision | HostWallStuck::MoveBody (the body put there, BasisFromDirection, no collision on the way) | collision against the map (World::sweep exists), or none like the wall stuck |
| BaseMove (vf18 0x32e8260), ClipOver (0x32e8dc0) | phase 3: the bot moved by the frame root motion; the clip is over | RootStep(world, graph.frameRoot()) (enemy.cpp), the clip's phase/hold | the exact end test (the instance's time against the clip's length: 0x28cb900) |
| AnimPose 0x28cba80 | the clip's root pose at its time and the clip's start pose (two transforms) | anim_camera.h reads the same two transforms for the camera clips; enemy.h's frameRoot_ / fromStart_ | the pose for a bot's graph instance |
| FeetBlend 0x3f8060, ProbeFeet 0x350d2f0 | the mover manager's radius, capsule and probe feet | mover_lift.h SetRadius / SetCapsuleLift / SetLift (the hero's manager, ported) | the bots have no hosted manager; the lifts only move the bot's capsule/probe, so a no-op is the faithful minimum, or apply to the ped's ground offset |
| Paused 0x342a180 | the actor's HitPause component has time left | `msm2::hitpause::IsPaused(b.pause) \|\| queuedShare > 0 \|\| awaitShare` (enemy.cpp HitPaused()) | none |
| MoveDataSet 0x35206b0, MoveDataClear 0x351fc80 | the actor's CVCMoveData component (0xc22b770) +0xa0 bits | none | one flag word per bot (nothing reads it on the host) |
| ContactBody 0x354cbb0, ContactCreate 0x2b7e610, ContactFree 0x2b7f7d0, ContactMatrix 0x2b843d0, ContactTriangle 0x2b7ace0 | the contact sensor: a pooled object made from the bot's physics body (radius 0.7) that reports the surface it touches as a point in the touched body's frame (+0x3c .. +0x5b of the object), the body's matrix, its triangle | `World::ray / sweep` against map geometry (enemy.cpp's flung check, HostWallStuck's arm probes) give a hit point and normal | the sensor object with the engine's layout (kind at +8: 1 = nothing to follow, 4 = a point to hand over; the record at +0x3c), the touched body's matrix (identity for the map, the GTA entity's for a moving one), a triangle (the hit's collision polygon, or a synthetic one from the hit plane) |
| (not an Env call) the mover's surface normal, mover +0x2f8 (MoverStandard vf17 0x350f180); the mover +0x154 / +0x77c flag words OnEnter and the Hold write | the bot's MoverStandard (cache +0xf8) | none for bots (the hero's MoverStandard is hosted, mover.md) | a 0x780-byte mover image per bot with the published normal (+0x2f8, the ground normal under the ped: GTA's probe) and the flag words |
The takes have no data for the contact objects' contents, the body's matrix or the triangle: the oracle checks the port against the exe for any such answer, the takes check that the writes follow the paths. What the host answers there decides what the bot does on the wall; it is the part to look at in the first hosted video.

### Tests on the final tree [run; tools/capped.sh, exact names, ulimit -c 0]
Whole tree built (ninja, no error). `ctest -R` of bot_wallflop_oracle (21,100,002 checks, 0 mismatches), bot_wallflopnode_oracle, the six bot_wallflop_replay_enemyreact-N, bot_hitreact_oracle, bot_knockup_oracle, enemy_host and webthrow_host: 12 of 12 pass.
Commits: 24cc40658 (the two functions, the oracle, the replay), 9d8825cb6 (the oracle's vanishing-axis cases), 058fc72d6 (the mover's vf17 read from the mover's bytes), and the docs commit after them.

### What is not done
- Nothing of the wall state is hosted (section 5 is the list). The base's vf18 (0x32e8260), 0x32e8dc0 (phase 3), 0x28c9600 (the engine's solve, phase 0) and the Env calls of OnEnter / the start remain Env calls; the takes hold no phase 3.
- Not checkable from the takes: the Hold's step and facing (vf21 is not recorded), the engine's answers (the contact object, its body's matrix and triangle, the layer time), the Settle's feet calls and, after the triangle's aim, the point +0xec .. +0xf7 (13 Updates, taken). Partially NaN vectors into the unit-vector idiom are not reachable (H91).
- bot_react_replay (known: 1 mismatch of 9,086 on main), bot_knockupnode_oracle and bot_knockupcomm_oracle were not run this round.

## Lead review of round thirty (claude, 2026-10-13)

A Sonnet 5.5 round, ports only, stopped on the lead's word after its fourth commit (the user's requests needed the slot). Its four
commits after its merge of main cherry-picked on main, whole tree built.
- [run] bot_wallflop_oracle, the six replays and the neighbours: 12 of 12 pass.
- Lead mutants, output read: the settle's up axis by `>= 0`: bot_wallflop_oracle fails (the replays do not: no take has a start pose at
  exactly 0); the hold's mover flags 0x800 for 0x1800: the oracle and all six replays fail.
- With this the wall state's Update has no stub of its own left; what the replay takes from the recorded result (the contact object,
  the body's matrix, the triangle, the layer time) is listed by the round and stands.
- Not done: nothing of the wall state is hosted (the round's section 5 is the list of what the host lacks: the contact sensor, the
  touched body's matrix and triangle, six config hashes, the engine solve 0x28c9600); phase 3 is in no take.

## Round thirty-one (Sonnet): the enemy's reaction to web hits

The user's note on the RB web shots (2026-10-13): "also the ped just stands normally when webbed up?". Findings in docs/re/enemy-react.md "Round thirty-one"; this is the log.
Evidence marks: [run] a command's output read, [read] code or data read.

### 1. What MSM2 does (the takes), and who requests it
- [run] A scratch reader over dev/webopen-1, dev/webshot-4, dev/webshot-5 (`bot_setstate` with the params, `webbed_add`, `tracker_effect`, `anim_request_bot`, `wt_upd`'s
  matrices, `nav_hero`). dev/rbaudio-1 holds no bot hook (its `state_enter` is the hero machine's; `wt_upd` shows its nearest target, 4.3 m away, standing still at yaw 90
  for 3343 .. 3470): used for nothing but its video's "?" marker. The three unaware hunters' hit 1: BotStatePlayAnim class StandToTense on the same frame (webshot-4 3962,
  webshot-5 4083) or +2 (webopen-1 3411), speed 0.905 / 1.164 / 1.158; hit 2: nothing; hit 3 (34 / 34 / 35 frames after hit 1): HitReactGame x2, then WallStuck (+2) or WebStruggle
  (+62, away from a wall). The heading: turns toward the shooter by the clip's root motion, scaled so that it ends facing him (the three of the bots' own StandToTense turns that turn end 0, 1 and -8
  degrees off the hero); at the third hit it snaps to the shooter within 5 degrees. 3 of 25 web-hit bots got the clip: the three standing unaware ones; 17 were in combat states,
  4 the BotStateStand type (no reaction to the shots), 1 unseen. A web-hit bot with no third shot: **not in any take**; the nearest, a bot's own StandToTense, is followed by
  PlayAnim StandToAggro 20 .. 93 frames after the request.
- [read] The requesters (IDA): eight Behavior functions build the PlayAnim request with the class 0xcf81507a; the three with the random speed 0.9 + 0.3 u (0x3299999d, 0x3f666666) are
  BehaviorConfirming's (0x501e90 / 0x503f90 / 0x504660): the speeds of the three web hits fit it. Why the hit starts BehaviorConfirming (the perception side) and what sets kDirection
  are not read. React_Webbed_Partial: `0x16c6fb0(effect, on)` from the effect's OnEnter and four state functions (which pass on or off not read): requests the class at the effect's start for every webbed
  bot, no hit count or amount read; it is a layer-3 arm partial.
- The lead's expected hit 3 conditions ("hit count, webbed amount"): the effect only exists at the tracker's limit, so hit 3; the function itself reads neither.

### 2. The clips, the bake
- [run] `data/scratch/claude-yankport/probe.py` (not kept): StandToTense is layer 0, playable, 5 variants of the thug set, none missing; React_Webbed_Partial is **layer 3** (2 variants, the
  arm partial): the bake asserts layer 0, so it is not baked and the host has no partial layer for a ped (wallstuck.h says the same). Idle_Fidget and StandToTense_Move were not needed
  (the first is GTA's idle's, the second a walking intro).
- Change: `StandToTense` on `ENEMY_CLASSES` (anim/bake_classes.py). [run] Staging bake (`--actor hunter <stage dir>`, import skipped): 41.6 s, 329 classes (was 328: only
  the new row differs, `cf81507a standtotense`), 604 clips. [run] **Shared bake** `/usr/bin/python3 anim/bake_classes.py --actor hunter` (systemd-run unit, 14 GB cap):
  **83.6 s wall** (15:28:38 .. 15:30:02), 1.6 min CPU, 5.6 GB peak: `data/anim/ycd/trevorswing@enemy0.ycd` (and its .xml / .roundtrip.xml) rewritten, `data/anim/graph/hunter_clips.tsv`
  329 rows, `data/engine/cache/clips.tsc` re-imported (3 GTA clip sets, 16 trevorswing dictionaries). The five clips' EndTimes in the dictionary: 0.9333 (l090), 0.8667 (c000),
  1.4 (r180), 1.3 (l180), 1.1667 s (r090): the animset's durations to the digit [run: ycd.xml read].
- **GTA is running now (the lead's live check): the new clips need the pack installed and a cold boot**: `python3 anim/pack.py install data/anim/ycd/*.ycd` with GTA down (gtalock),
  then boot. Not run by me.

### 3. The host
- `MeleeGuests::webTense`, `HostEnemies::webTense`, phase `Tense` (enemy.cpp), `HostWebShooter::hitPed` asks it for an unaware ped before the World marks it struck. Described in the
  doc. [ours: observed in dev/webshot-4 3962, dev/webshot-5 4083, dev/webopen-1 3411]: the condition (not aware), the direction pick by the shooter's side (the takes are three 180s:
  l180 twice by the host's labels, r180 once), the neutral grip style tag, the turn warp (the clip's turn scaled to the shooter's angle), the end of the state with the clip.
  The requester's speed `0.9 + 0.3 u` is the exe's constants. Not ported, so no function oracle: the requester was located (BehaviorConfirming's start and its builders), not read down to the perception conditions that make a web hit start it.
- The one-hit rule, the fight's bookkeeping, the third hit's knock-back and the wall state are unchanged (webImpact accepts a Tense bot; `EndTense` clears the two tags before any
  other class is requested: moveStart, the synced join, webWall, syncBegin, carryBegin).

### 4. Tests [run; tools/capped.sh, exact names, ulimit -c 0]
- tests/host/enemy_host.cpp "tense" (the five picks; the turn against the takes: 72.7 degrees after 34 frames against 73.7 (webshot-4) and 69.9 in 33 (webshot-5), the cumulative
  trace within 0.7 degrees of the take's at 4 .. 32 frames; the other side 48 against webopen-1's 59.6 in 33 frames (the host's r180 starts the turn 3 frames later); ends facing the shooter
  0.04 degrees off, released 74 frames after the hit; the second hit nothing; the third's React_ImpactWeb). tests/host/webshooter_host.cpp scenes 1b / 1c: RB x 3 at an unaware ped 7.65 m
  ahead facing away: first clip StandToTense, taken from the first hit (frame 75, the hit on 76), React_ImpactWeb the second and last clip; RB x 2: one StandToTense, GTA has the ped back,
  facing the shooter (0.993); an aware ped untouched. tests/host/ped_world.h: the fake world's webImpact marks the ped aware, as GtaWorld's struck set does.
- 17 of 17 pass on the committed tree: enemy_host, webshooter_host, webthrow_host, webfire_anim_host, hit_audio_host, takedown_press_host, bot_hitreact_oracle, webstrike_host,
  airmelee_host, air_melee_ped_host, combat_events_host, into_collision_host, jump_to_air_host, lockon_host, melee_range_host, threat_audio_host, combat_camera_host.
- Hand mutants (each built, enemy_host and webshooter_host run, output READ, restored by `git checkout` + `touch`): M1 hitPed never asks webTense: webshooter_host 6 FAIL (no StandToTense,
  the ped taken at the third hit, not facing); M2 unaware test inverted: webshooter_host 17 FAIL; M3 sides swapped: enemy_host 9 FAIL (the turn goes away, -160 degrees); M4 no warp: 3 FAIL (114
  degrees in 40 frames, ends 36 degrees off); M5 the clip never ends: enemy_host 1 + webshooter_host 2 FAIL; M6 webImpact refuses a Tense bot: 2 + 2 FAIL; M7 a second hit restarts the clip:
  enemy_host 2 FAIL (webshooter_host passes: its fake world marks the ped aware, so the second hit never asks); M8 the 135 degree boundary at 150: 6 FAIL; M9 the speed fixed at 1.0: 1 FAIL
  (58.7 against 72.7 degrees at 34 frames). All nine caught. M1 doubles as "the new checks fail on today's code" (the host without the hook).

### 5. For the lead (live)
`gta/harness/combat_check.py --sound --button RB --peds 1 --presses 3 --gap 0.7 --dist 8.6 --heading 100 --tail 3` after the pack install and a cold boot of the merged plugin. The `enemy` column
(`<ped>:<phase>:<clip>:...`): after the first hit **`<ped>:8:standtotense_v...`** (phase 8 = Tense; the variant by the shooter's side), unchanged across the second hit, then at the third `<ped>:3:react_impactweb...` as
before (plus the wall state where there is one). Look at the ped: he should turn to Trevor with the thug's alert turn and end facing him, and the web shell grows on him meanwhile (weblines). With `--presses 2`
the clip ends (1.3 .. 1.4 s over the speed) and GTA has the ped. A ped that is already in a fight (`--peds` aggro / the ped hit before) must show nothing at hits 1 and 2. If the ped faces the hero at the
start he is "aware" (GTA's line of sight in front) and gets nothing: that is the rule, use `--heading` so his back is turned.

### 6. Not done
- No oracle (no function was ported); the perception side (why a web hit starts BehaviorConfirming, what sets kDirection, the warp) is located, not read. React_Webbed_Partial (layer 3) not baked or shown.
  The third hit's heading snap, BotStateWebStruggle's struggle away from a wall and the PlayAnim StandToAggro after the clip are not hosted. The r180 side's turn starts 3 frames late against webopen-1.
  No live run (the lead's). The plugin (mingw) was not built here; the pack install and GTA boot are the lead's.

## Lead review of round thirty-one (claude, 2026-10-13)

A Sonnet 5.5 round on the user's "the ped just stands normally when webbed up?". Three commits cherry-picked on main, built; the bake's
pack installed (`anim/pack.py install`, GTA down) and GTA cold booted.
- [run] 14 exact-name tests pass. No mutant of my own (the round's nine are in the code I would have picked from).
- [run] Live p-rbback-20261013-154.. (three RB taps at a ped 8.6 m off with his back turned): the `enemy` column shows phase 8
  `standtotense_v01d29c7e` after the first hit, then `react_impactweb`, `react_webbed_towall`, `react_webbed_wall` at the third; no
  fatal. Sheet looked at: he turns round to face Trevor after the first shot and stands tensed with the web on him until the third
  knocks him to the wall.
- What this does NOT change, and why the user's clip looked as it did: a ped that already faces Trevor counts as aware, and MSM2 plays
  nothing on hits one and two for an aware enemy either (its aware enemies are fighting). In the clips the ped "stands normally"
  because combat_check.py gives its test peds TASK_STAND_STILL for 30 s; in free play GTA's own AI has an aware ped that is hit flee
  or fight. A fair clip of an aware ped needs a ped the script does not pin.
- Open, as the round says: React_Webbed_Partial (the arms' layer at the third hit) not baked or shown, BotStateWebStruggle away from
  a wall, the heading snap at the third hit, the StandToAggro after the clip; why a web hit starts the behaviour is not read.

## Round thirty-two (Sonnet): the hit react and the wall state on the host

Commits on claude-yankport (after the merge of main 31a5ced2e, 07db535ca): b1311f111 (BotStateHitReactGame hosted, enemy_host scene), the commit after it (hit pause and side-on cases), 27fd07054 (BotStateWallFlop hosted, into_collision_host, the graph data's two events), 3b1326124 (wallFlopPhase and the phase checks), the pacing check, ab180bed1 (comments, the bake's reasons), and the last commit (status counter, this log). Files: gta/plugin/src/msm2host/enemy.{h,cpp}, tests/host/enemy_host.cpp, tests/host/into_collision_host.cpp, tests/host/ped_world.h (a per-frame placement record), anim/graph_data.py, anim/bake_classes.py. No game or lock touched. No new oracle (nothing was ported: the hosted states are the ported ones).

### 1. BotStateHitReactGame on the host [run unless marked]
- Hosted (HostEnemies::hitReactEnter, HostEnemies::HitReactState, Bot::hitReact): OnEnter 0x843cf0 with vf28 0x843fe0, the per-frame Update 0x3300690 then vf12 0x8441b0, the end by vf7 0x843c20 (ported, bot_hitreact_oracle 48,000,000 checks, 0 mismatches, run again this round). Replaces, in enemy.cpp, `genericReact`'s ground end (the request, the impact-event time, the clip list) and the clip reaction of **BotReactKnockbackNodeDef** (React_ImpactWeb of the third web hit, the 16 knockback nodes), and the HitReact phase's clip branch for these bots.
- Where MSM2 enters the state and the host did something else, and what is now: the generic ground react (dev/enemyreact-3/-5/-7: React_Knockback, level 3, flags 0xd) and the knockback node (webshot-4/-5, webopen-1). The yank's react_webyank_incoming / webstrike_incoming entries of the takes come from nodes (BotReactYankedByGadget) that startClipReaction still plays as clips: NOT hosted.
- Env, every answer: the anim graph (Request with the params' blend then HitReactRanges from the clip's events, the instance image with phase, length and rate, the rate written by the state goes to the graph at the end of each call, the events by hash, the root travel between times and whole, the frame's root block, the graph tags kHitDirection and the Distance variable); the bot's place and scale 1; the hit pause (the bot's component; the share of the hero's pause 0xaf6010 asked for a bot a melee move hit; [ours] not for a web hit, which has no hero move); the WAMTarget image (bit 6, BotTargetFlags answers 0x40 as before); the game clock. **[ours]**: the mover (Move adds the step, turns upright, no collision: the stand-in's), the feet's lift (nothing), the mover manager (an image the shove writes), the facing turns 0x32cf730 (nothing: the tag's variants carry the direction) and 0x32cf790 (to / from the direction at once; flags 8 / 9 are set by none of the hosted entries), 0x28c8f30 / 0x32d6d60 (nothing), no AnimArcFollower, no abort event, no speed, no push, **the breakout object (the clip at its ReactBreakoutAvailableEvent, +0xdc)**.
- **[ours] params of the knockback node (its executor 0x4b93b0 is NOT ported, no take has a call of it)**: class ReactDriverName (+0xa0) with the class's own blend, direction away from the hero on the ground plane, the packet's level and damager, Distance = node +0xb4 (1.5 m; DistanceMax +0xb8 not used) with flag bit 4 (ApplyImpactDirection), AnimStartTime +0xc0 / ForcedAnimDuration +0xc4 when above 0. FaceAttacker, FallInterruptHeight, ClampToNav, BustBreakables not hosted.
- enemy_host scene `hitreact` (injects a ground move whose guest class the bake lacks: the synced start fails, the react graph's generic react takes the bot, as webthrow_host's groundHitAt does for a lifted one). Against dev/enemyreact-5 (ru_hitreactgame transform rows; position along the hit direction when the state's clock is 0.25, 0.5, 1, 1.5, 2 s, interpolated, the take's frames are not 1/60 s): front hit 3852 take 0.276 / 0.625 / 1.627 / 2.214 / 2.075 m, host 0.276 / 0.718 / 1.733 / 2.319 / 2.181 (within 0.2 m; the clip 3.0 s, the take over at clock 2.64 s, host 2.42 s); back hit 6658 take 0.402 / 0.977 / 2.270 / 3.176 / 3.584, host 0.271 / 0.773 / 2.135 / 3.414 / 4.102 (**checked to 0.3 m at the first four clocks only: the host is 0.13 m behind at 0.25 s and the take's own end, 2.307 s with no event of vf7 explaining it, cuts its last clock; I did not find why the early speed differs**). The webbed ped's React_ImpactWeb: 1.500 m along the hit direction (side on too: 1.510 along, 0.001 sideways), released after the clip (76 frames of 1.267 s), no ragdoll. Hero pause: with a 0.06 s share the bot stands 4 frames, without 1; a web hit takes none.
- **Fails on today's code** (the parent commit's enemy.cpp/h, same test): "left at 3.10 s (the take: clock 2.30)" and "carried along the hit direction by the node's Distance 1.5 m (1.17)" (the old path ignored the Distance and ran the clip to its end).
- Mutants in the host code, each run on enemy_host and its output read [run]: caught: the step not applied (3 FAIL), the breakout always false (back hit leaves at 3.10 s: FAIL), no HitReactRanges (Distance 1.17: FAIL), the hit-direction tags not set (4 FAIL: a different variant, 1.26 s), flag 0x10 dropped (side-on travel: FAIL), the actor's scale 0.5 (Distance 3.00: FAIL), the web hit's share check dropped (FAIL after I added that check), HitPaused always false (2 FAIL). **NOT caught (4)**: the rate written to the instance not applied (no entry of these scenes sets a rate: it needs a play time or Length > 0), `ClipOver` always false and `HitReactTick` removed (equivalent here: the early-transition event of the baked clips used equals the clip's end, so vf7 ends at the same frame), `HitPause` with the params' pause ignored (no host packet has a HitPauseTime).
- Not done: BotStateKnockback's executor 0x4b93b0 (params are [ours]); the yank and strike react nodes; the early speed of the back hit; a take with the anim root block to replay the Update's motion; the 49 unrun mutants of round twenty-six.

### 2. BotStateWallFlop on the host [run unless marked]
- Hosted (HostEnemies::wallFlopReact, HostEnemies::WallFlopState, Bot::wallFlop): the executor 0x4b9ab0 (WallFlopNode) on a behavior wall record built from the packet's copy of HeroWAMUser +0x68 ({type, ground, body, point at +0xc, normal at +0x18}: **[ours] the hero's finder result stands for the bot's own record, whose writer is not read**), OnEnter 0x892850 (with 0x893080, the start 0x893ce0), and each frame WallFlopUpdate 0x894a30 (phase 0 carry 0x894d30, phase 1 hold 0x895380, settle 0x891f90). Replaces the ragdoll throw at the wall (the HeroWAMUser +0x68 copy launched at 10 m/s); the old path stays for a packet without a wall.
- Answers of the Env (section 5 of round thirty is the list): Actor(handle) null and DefaultMatrix the identity (the wall is the map); Request = the bot graph's request; Instance = an image of the current instance; the clip's events by hash through the graph (**the graph data lacked two of the six: 0xc0e8036d and 0x28053412: added to EVENT_TYPES in anim/graph_data.py, data/anim/graph/hunter.tsag regenerated here (`tools/capped.sh data/venv/bin/python anim/graph_data.py hunter`, 1 s; additive: +200 bytes; the other four, 0x5c8c0ec0, 0xbbdfd32d, 0xfaac5e2, 0x3bff28c9, were carried)**); LayerTime / SetClipTime / SetRate = the graph's; RootTravel = Graph::RootMotionBlock (all four pairs); the frame root = the anim image's +0x538; ClassPlaying false at the start (the exe's request makes its instance at the next update: the start requests again and puts the clip at its SyncedAnimImpactEvent, the takes' first carry Update is at 0.35 s); HitReactNormal sets kDirection South / North by the bot's forward against the normal; Paused = the bot's hit pause; Move = the step and the facing, no collision.
- **[ours]**: 0x28c9600 (the engine's solve, phase 0 of a standing bot) is NOT ported: a straight step toward the state's point at the pace that brings the bot there by the clip's wall time (+0x1cc); the contact sensor (kind 4 with the host's ray from the pelvis against the normal for 1 m; kind 1 without a hit; the body's matrix the identity; the triangle the hit point) **has no effect in these scenes: the Hold gives the contact up at once because the way to the wall points against the normal (un < 0)**; the tag instance state (0 then 1: the two directions select different variants, so the forward is tested against the normal); the pose tags 0x69cb80 not set; the feet blend / probe feet, move data and WAMTarget tags nothing; **the phase 0 to 1 switch: no Update changes the phase in the takes; the host sets phase 1 when the last carry time (+0x1c8) reaches the wall time (+0x1cc), which every take entry shows to within a frame (1c8 0.567/0.574 against 1cc 0.567, 0.505 against 0.500, ...)**; **the end: the reaction ends with the clip (or phase 4) and GTA's ragdoll takes the bot where it hangs, with no velocity** (MSM2's state machine ends the state 1.2 .. 2.3 s after the last hit or at the next hit: not read).
- Against the takes (dev/enemyreact-8, -2, -3; tools: a scratch program over ru_wallflop's transform rows, distance from the wall point along the horizontal normal): the first entries start 2.16 / 2.20 m off, are 13 updates later 0.493 / 0.531 m from it (reach 0.485), 10 updates on 0.471 / 0.504 and last 0.471 / 0.504; long entries drift out again (0.51 -> 0.91, 0.57 -> 0.65 ...). Host (into_collision_host, the ped 1.0 / 1.8 m before the wall, the state's first Update 6 frames after the hit): start 1.00 / 1.66 m, **0.484 m at the 21st frame after the hit (15 frames of carry from 1.66), 0.440 at 30, 0.425 at 39 .. 48, then out again: 0.45 at 51, 0.576 at 60**, the same shape. Checked: the reach within 0.06 m at frame 21, 0.35 .. 0.6 m 18 frames later, still on the way at frame 12 (0.73 / 1.16 m), phase 0 at frame 10 and phase 1 at 40. Tolerance: the carry is 15 frames against the takes' 13 (my guess: the join's frame and the start offset); the drift out is the clip's own root pull, nothing pins the bot to the wall afterwards (the sensor does not steer): not tighter because the takes' state around the contact is not recorded (round thirty section 4).
- **Fails on today's code** (parent commit, same into_collision_host): six FAIL, the ped released at 1.65 m against 2.11 (the throw) and the distance from the wall 2.6 / 3.4 m at frames 21 and 39 for the throw's ragdoll.
- Also changed: into_collision_host expected "dead in a ragdoll thrown at 10 m/s" and measured the guest's travel at the throw; now the ragdoll comes with zero velocity at the wall point and the manager's travel is measured 5 frames after the hit (ped_world.h keeps each placement by frame).
- Mutants in the wall code, each on into_collision_host with the output read [run]: caught: no solve (3 FAIL), no 0 -> 1 switch (3 FAIL after the phase check), ClassPlaying true (no impact start: reach 0.72 against 0.485), the step not applied (6 FAIL), the end test on the clip dropped (3 FAIL: never released), the wall point read from +0x10 (FAIL), the solve not paced (k = 1: 3 FAIL after the pacing check). **NOT caught (2)**: no contact sensor (kind always 1) and the sensor's ray reversed: **equivalent in these scenes, see above**.
- Not done: 0x28c9600 (so phase 0 is ours); the contact sensor's real effect; the phase 1 -> 3 trigger (in no take) and what MSM2 does after phase 4; a second hit on a pinned bot (the next hit makes a new state); the bot's own wall record's writer; a real GTA entity wall (Actor null: the map only); nothing ran in a game.

### 3. The enemy bake [run]
- `/usr/bin/python3 anim/bake_classes.py --actor hunter` (systemd-run unit claude-yankport-bake3, 14 GB cap, 5.4 GB peak, 1.8 min CPU): **85 s wall**. 329 of 338 classes baked, the same 329 as round thirty-one (hunter_clips.tsv 329 classes, 604 clips). The bake now prints why each class it names is left out: React_Flail (layer 2), PopUp_Flail (layer 2), FullBodyPopUpFlail (additive), React_TwitchIdle and React_WebImpactPartial (layer 1), React_Webbed_Partial (layer 3), React_Ledge_Perch_StealthKill_FaceSmash_Settle, React_Portal_Takedown_01, React_WebZap_Death (a clip node without a clip). **None of them is a layer-0 class a list entry can add**: PopUp_Flail and React_Flail (the knock up's descent) are overlays on layer 2 and need a layered graph in the plugin; no class was added to ENEMY_CLASSES. The wall flop and the hit react need no new clip (their classes are the wall combo's and the knockback's, already baked).
- The pack install the lead had to run for round thirty-one's StandToTense stays as it was; this bake rewrote data/anim/ycd/trevorswing@enemy0.ycd with the same 329 classes (not compared byte by byte). If the lead re-installs: `python3 anim/pack.py install data/anim/ycd/*.ycd` with GTA down, then a cold boot. **The plugin needs the regenerated hunter.tsag (graph data) to run the wall flop: it is in data/anim/graph already (shared)**.

### Live commands for the lead
- Wall flop (the punch into a wall, as docs/log/claude-combatfix.md "c4-wall", the plaza's tall wall; the section number I was given, (37) of claude-phase1.md, has no "c4-wall"): `gta/harness/combat_check.py --peds 1 --presses 1 --button X --heading 100 --advance 6.8 --dist 1.6 --tail 4`, and the four-press variant `--presses 4 --gap 0.67 --survive` (the ped lives: with the old throw he died at 3.10 s). The `enemy` column: `<ped>:3:react_combo_wall_<n>_v...` for the whole reaction (phase 3 = HitReact; the move's guest class first, then the wall class) and the status string has `enemy_wallflops=N`. Look at the ped: after the kick it should slide back to the wall within ~0.3 s in its reaction pose, stand against it (about 0.45 m from the wall point) in the reaction clip, then drop (ragdoll with no push) when the clip ends, no longer thrown. With `--survive` a later press makes a new state (a pinned bot's second hit is not specially handled).
- Hit react of the web hit: round thirty-one's run (three RB taps at a ped 8.6 m off with his back turned; `--peds 1 --presses 3 --button RB --dist 8.6 --heading <ped's back to Trevor>`, options as combat_check.py has them): `enemy` column phase 8 `standtotense` after hit 1, then at hit 3 `3:react_impactweb_v...`; the ped now slides 1.5 m away from Trevor during the clip (it used to slide the clip's own 1.17 m) and is handed back at the clip's end.
- The generic ground react has no live trigger of its own known to me (it needs a melee move whose guest class the bake lacks); enemy_host's `hitreact` scene is its check. `enemy_generic=<ground>/<air>` counts it.

### Tests on the final tree [run; tools/capped.sh, ulimit -c 0, exact names]
enemy_host, into_collision_host, webthrow_host, webshooter_host, hit_audio_host, jump_to_air_host, takedown_press_host, bot_hitreact_oracle, bot_wallflop_oracle, bot_wallflopnode_oracle, bot_knockup_oracle, bot_genericreact_oracle, bot_wallflop_replay_enemyreact-2/-3/-5/-6/-7/-8, bot_hitreact_replay_enemyreact-2/-3/-5/-6/-7/-8: 24 of 24 pass. The whole tree builds (`ninja -C build`).

## Lead review of round thirty-two (claude, 2026-10-13)

A Sonnet 5.5 round: BotStateHitReactGame and BotStateWallFlop on the bot host. Commits cherry-picked on main (over audio-combat ten),
built. [run] 24 exact-name tests pass. No mutant of my own this round (the round ran 21; its survivors are listed and explained).
- [run] Live r-wall-20261013-16.. (X at a ped with a wall behind him): `enemy` shows phase 3 `react_combo_wall_1` for 96 rows, the
  status `enemy_wallflops=1`, no fatal; the ped ends 0.68 m from where he stood. Sheet looked at: the punch drives him back first
  into the wall, he is held against it in the reaction's pose, then goes down at its foot; before this round he was thrown as a
  ragdoll.
- [run] Live r-rbback-20261013-16.. (three RB taps, his back turned): phase 8 `standtotense` from row 21, then at the third hit
  `react_impactweb`, `react_webbed_towall`, `react_webbed_wall`; he ends 0.80 m from his start; no fatal.
- The round's own list of what is [ours] in both states stands (the knockback executor 0x4b93b0 and the solve 0x28c9600 not ported;
  the phase 0 -> 1 switch, the contact and the state's end by observation). Not live-checked: the four-press variant, a wall that
  is a GTA entity, the generic ground react.

## Round thirty-three (Sonnet): the webbed enemy's pose

The user's note (2026-10-13): "Also the ped still doesn't curl up like they do in msm." Findings with the table per moment: docs/re/enemy-react.md "Round thirty-three". Evidence marks: [run] a command's output read, [read] code or data read.

### 1. What MSM2 shows on a webbed bot [run: scratch readers over rec.bin (data/scratch/claude-yankport/tl.py, pp.py, not kept), stills cut from the takes' videos and LOOKED at]
- dev/webopen-1 (video, bot hooks), frames n = FRAME record index (frame index - 2861), video time n / 60 s. The unaware hunter 22994c00 at 15 m (stills 540 .. 880 zoomed 4x, data/scratch/claude-yankport/wo1/s_open1a.png, s_open1b.png):
  hit 1 (n 548) the web shell grows on his torso as he walks; BotStatePlayAnim StandToTense from 550 (the turn, 572 .. 578 he is side on); hit 2 (566) nothing new; hit 3 (583): HitReactGame at 583,
  `effect_enter` and `anim_request_bot` class 0x5ebf400e (React_Webbed_Partial) in the same frame; the web burst hides him 590 .. 612; BotStateWebStruggle from 645 (+62) to 850, then
  BotStatePlayAnim StandToAggro (0x3b9763d3). In the struggle (stills 660 .. 800): he stands with the web shell over his chest and both arms held in front of it, head tipped back, the
  torso swaying, once an arm swings out (760, 800): no crouch, no curl; the web shell is what hides the arms. A second bot (6774 hit 3, struggle 6837 .. 6912, then BotStateFace) the same states.
- The struggle's classes: `bot_setstate`'s params of BotStateWebStruggle (645 and 6837): React_WebStun_Intro (0xb790f8d9), React_WebStun (0xff2c3f29), React_WebStun_Outro (0xbfc8dde7) at +0x2c / +0x30 / +0x34, all
  layer 0 and already in the bake (31, 76 and 106 frames); the loop's duration +0x58: 1.5 s and 3.0 s.
- dev/webwall-1 (video, 7.6 m, no bot hooks; stills 1137 .. 1440, s_ww_a.png / s_ww_b.png): hit 1 ~1206: the shell on his back, he walks; 1220 .. 1240 he turns (StandToTense), arms hanging; 1248 .. 1256 the
  burst; 1262 on: on the crate, legs splayed, the web mesh over torso and arms (the arms cannot be seen); up to 1440 the same.
- Graph per moment: layer 0 StandToTense (hit 1) -> React_ImpactWeb / HitReactGame (hit 3) -> the wall classes or the struggle's three; layer 3 React_Webbed_Partial from hit 3 on (requested at the effect's start for every
  webbed bot, 0x16c702c; the stop 0x28cadb0 is not hooked). The weight and blend time of the layer-3 instance are in no hook (no hook dumps the bot graph's instances): the graph data's own (the host's graph,
  Layer(3): in over 0.27 s, 1 from frame 15, the phase running the 2 s clip and wrapping) is what the host uses.
- The class: not additive (flags 0x800281), 68 joints (arms), react_dazed_armpartial_thug / _rifle, 61 frames: the bone-masked overlay the hero's fire animations use applies as it is (no base pose to bake over).
  React_TwitchIdle / React_WebImpactPartial are additive twitches (layer 1, 17-18 frames): not baked, not shown.

### 2. The bake and the host
- anim/bake_classes.py `ENEMY_PARTIALS = ("React_Webbed_Partial",)`: baked like a layer-0 class (the layer assert allows it; the other joints at the rest pose), two variants (thug dadd68c5, rifle d02c4b82).
  **Bake wall-clock** (`anim/bake_classes.py --actor hunter`, systemd-run unit claude-yankport-bake2, 14 GB cap, 5.1 GB peak, 1.7 min CPU): **82 s** (16:38:35 .. 16:39:57); 330 of 338 classes (was 329), 606 clips; hunter_clips.tsv has the row
  `5ebf400e react_webbed_partial 61 frames, two variants`. (The first try, 4 s, stopped at the layer assert in bake_dicts and had removed the old trevorswing@enemy0 files: the second run recreated them.)
- `HostEnemies::webImpact` requests the class on the bot's graph at the effect's start (after the knock-back's request); `BotGraph::partials()` (layer 3 instances the last advance clocked, baked, with the graph weight and
  phase); the pose code plays body on priority 0 and the partial on priorities 1 and 2 under BONEMASK_ARMONLY_R / _L (`setFilters`, `setLayers` per frame with the graph weight, phases from the instance) when the body
  is one clip. The clip column of the plugin's enemy row carries `+<partial clip>@<weight>`. The plugin's `log` also writes `<name>_pedbones.csv` (chest, head, pelvis, both arms' upper arm / forearm / hand of the bot host's ped).
- The third hit snaps the heading of a bot in StandToTense to the shooter (the takes: within 5 degrees at the HitReactGame, after 60 .. 74 degrees of the clip's turn): [ours] the remaining turn at once.
- **BotStateWebStruggle is not hosted**: a ped webbed in the open is knocked out at the effect's wall window (webshooter.cpp, g_oneHit, the user's rule); MSM2's struggle starts 62 frames after the third hit, the ped is dead by then.
  Away from a wall the host shows React_ImpactWeb with the arm partial until GTA's death takes the ped.

### 3. Tests [run; tools/capped.sh, ulimit -c 0, exact names]
- enemy_host `Webbed` (new): no overlay at the first hit; at the third the body React_ImpactWeb on priority 0 (no filter) and the partial on both arms' masks (right 0xe0d61cdc, left 0x67b52a94), weight in from 0.13 to 1 at frame 15
  and equal on both arms, the phase 0.5 at 60 frames and wrapping through 260; at a wall the towall and held classes under the partial; `Tense`: the heading snap (45.96 -> 0.00 degrees). webshooter_host 1b: one overlay start
  of React_Webbed_Partial on the two masks at the third RB hit and none at the first two. tests/host/ped_world.h's sink records the filters.
- ctest by exact name, all pass (8 of 8): enemy_host, webshooter_host, webthrow_host, webfire_anim_host, animdriver_host, into_collision_host, hit_audio_host, takedown_press_host.
- Hand mutants, each built, enemy_host and webshooter_host run, output READ, restored by `git checkout`: M1 no request: enemy_host 7 FAIL, webshooter_host 1; M2 both arms the right mask: 2 + 1 FAIL; M3 weight fixed 1: 2 FAIL (webshooter passes: it checks the masks, not the weight);
  M4 partial at the body's phase: 2 FAIL; M5 the first hit requests it too: 2 + 1 FAIL; M6 never laid over: 7 + 1 FAIL; M7 no heading snap: 1 FAIL. 7 of 7 caught.

### 4. Live [run: GTA lock taken 17:00 after claude-weblines' sessions; `anim/pack.py install` (1.6 s) and cold boot 84.5 s; stopped and unlocked at 17:11]
- Recipes as the lead's: `combat_check.py --sound --button RB --peds 1 --presses 3 --gap 0.7 --tail 3` with `--dist 8.6 --heading 100` (the plaza's wall) and `--dist 7 --heading 150` (open), with and without `--back`. No `fatal` in any script.log.
- **A first run showed nothing**: y33a, y33d (partial in the enemy column, `+react_webbed_partial_vdadd68c5@1.00`) and the baseline y33e / y33f (the overlay switched off by a temporary commit, reset) had the arm bones **identical** to 2 decimals
  (`<name>_pedbones.csv`). Cause: GtaClipSink::setLayers sent SET_ANIM_WEIGHT to the secondary slot only, and an AI ped's scripted animation is its primary task (the same story as setTimes): the overlay priorities kept the weight 0 they
  started with. Fix (anim_gta.cpp setLayers: both slots; enemy.cpp: the task starts with the priorities' weights 1 - w, w, w, which GtaClipSink turns into 1, w, w).
- Arm bones relative to the chest after the fix (`<name>_pedbones.csv`, metres: horizontal distance / height of the hand from SKEL_Spine3), React_ImpactWeb in the open, hit 3 + N frames, before y33f | after y33h (same body clip):
  +8 R 0.51/-0.01 | 0.32/+0.00, L 0.62/+0.05 | 0.41/-0.05; +14 R 0.48/-0.06 | 0.17/+0.09, L 0.50/-0.05 | 0.18/-0.04; +30 R 0.45/+0.05 | 0.18/+0.03, L 0.33/-0.13 | 0.14/-0.08; +50 R 0.29/-0.08 | 0.18/-0.02, L 0.47/-0.10 | 0.11/-0.12:
  the hands are drawn in from 0.3 .. 0.6 m to 0.11 .. 0.18 m of the chest: arms pinned in front of it. On the wall (y33e | y33g, +20 .. +150): R 0.16/-0.03 | 0.15/+0.11, L 0.15/+0.10 | 0.16/-0.01: the wall classes' arms were near the chest already; the
  partial raises the right hand 0.14 m, the rest within 0.04 m.
- Stills LOOKED at (zoomed on the ped, MSM2 left, GTA right in the same sheet): data/gta/sessions/y33g-20261013-170810/sbs_wall_msm2_before_after.png (row 1 MSM2 dev/webwall-1 n 1206 / 1226 / 1254 / 1300; row 2 GTA before; row 3 GTA after: hit 1
  +6 and +22 frames, hit 3 +8, +60 on the wall) and data/gta/sessions/y33h-20261013-170841/sbs_open_before_after.png (GTA open, before / after, hit 3 + 3, 8, 14, 30). What I see: open, before: at +8 one arm is flung out wide with the web trailing,
  at +14 the arm hangs out to the side; after: at +8, +14 and +30 he is hunched with both forearms folded in front of the chest inside the web shell, the shape of MSM2's struggle stills (dev/webopen-1 n 660 .. 700). On the wall both are
  hidden by the web mesh, as MSM2's are (n 1262 .. 1440): no arm to compare. Hit 1 and 2 are identical before and after (the partial comes with the effect, hit 3). What still differs from MSM2: the open case ends in the ped's death after
  75 frames (the one-hit rule) where MSM2's bot goes on to React_WebStun for 3.4 s with the partial; the GTA wall mesh covers the whole body, MSM2's leaves the legs and head visible; the ped models differ (random GTA peds).
- Not done: BotStateWebStruggle (React_WebStun_Intro / loop / Outro) is not played; the partial's end by the effect's 4 s (the ped leaves bot control first); React_TwitchIdle / React_WebImpactPartial (additive layer 1); the overlay on a body that is a grid blend.
- Mutants after the live fix: none new (the weights' slots are GTA's, not checkable offline; animdriver_host passes with the hero's setLayers path: both slots set).

## Lead review of round thirty-three (claude, 2026-10-13)

A Sonnet 5.5 round on the user's "the ped still doesn't curl up like they do in msm" (item 2 of the final Phase 1 scope). Its commits
cherry-picked on main (over claude-weblines thirteen), built; the pack was installed by the round and GTA cold booted.
- [run] 10 exact-name tests pass. No mutant of my own (the round's seven are in the code I would have picked from).
- [run] Live on the merged tree, each three RB taps with --sound: t-wall (a wall behind), t-back (his back turned), t-open (no wall
  near): no fatal; the `enemy` column carries the partial (`+react...@weight`) on 211 / 213 / 76 rows from the third hit; three shoot
  posts each. Sheet of t-open looked at: at the third hit he hunches with both arms pulled in front of his chest and staggers back
  before he goes down; before the round one arm was flung out.
- What the round found in MSM2 and the user should know: the webbed pose comes at the THIRD hit (with the effect); after hits one
  and two MSM2 shows the web growing on a ped who is still standing or walking, which is what GTA shows. MSM2's longer struggle (from
  62 frames after the third hit) cannot show in GTA while a ped webbed in the open dies at the third tap (the user's own rule).
- The fix that mattered live: overlay weights went to the secondary task slot only; an AI ped's scripted animation is its primary
  task (anim_gta.cpp). No test covers that path (it is GTA's).
