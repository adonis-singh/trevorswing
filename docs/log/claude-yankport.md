# claude-yankport (branch claude-yankport, 2026-10-11)

Ports for the web yank and the synced throw (docs/re/web-yank.md, take dev/yank-1 of docs/log/claude-yank.md). Offline work only: no
game, harness session or GUI was started. Build wall-clock: a first `cmake --build` of the worktree about 1 min (ccache), each
oracle rebuild 3 to 10 s, a 1M-case oracle run 3 s.

## Handoff (round six)

Branch claude-yankport; last commit: see the final report. **Ported** (exe oracle + mutants + replay where the takes record it): everything of HeroStateSyncedThrow except the vf5
destructors; HTM +0x268 / +0x480; of HeroStateWebYankAndThrow the processor's vf10, vf11 (OnEnter), vf13, vf15, vf21, vf22, the batch 0x1299db0 with 0x129b110 / 0x12a7930, the
**phase machine (round six: vf26 +0xd0 0x12991d0, vf34 0x1299820, vf35 0x1299860, vf36 0x1299c90 and the functions they jump to 0x129aa50, 0x129be90, 0x129ab90, 0x129b420,
0x129ae30, 0x129b9d0)**, and the Local's vf10, vf11, vf12, vf13, vf22, batches 0x12a3920 / 0x12a3ae0 with 0x12a9050 / 0x12a91e0; of the yank base 0x12a4ef0, 0x12a5990, 0x12a57c0,
0x12a5930, 0x12a76f0, 0x12a6fe0, 0x12a7180, 0x12a7530, HeroStateBase::vf15 0x119dfd0 and (round six) its OnEnter vf11 0x12a4f70 with the two handlers it registers
(0x12a73d0, 0x12a7420) and its per-frame virtuals vf27 +0xd8 0x12a5e70, vf30 +0xf0 0x12a6070, vf33 +0x108
0x12a6310, vf34 0x12a6780, vf36 0x12a6a30 and the small slots 0x12a6040, 0x12a6060, 0x1299810, 0x12a6bc0, 0x12a6cd0; of the Local base (round six) vf10 0x12a79b0, vf11
0x12a7a40, vf13 0x12a7f10. Tables: rounds one to six below.

**NOT PORTED, exactly (the whip):**
- the bodies behind a few engine calls the base OnEnter makes (Env calls in web_yank_base_enter.h): the look object's target list 0x1160240 / 0x115f8b0 / 0x1160c10 / 0x1160c40, the
  component descriptor 0x3b2d190 / 0x3b39360 / 0x3b36b60 / 0x3b2e580 with 0x28a42c0, 0x1010720, 0x1013280, 0x3260850 / 0x325e780, 0xfbb0a0, Tracker_SetFallMode 0xf329f0 + 0xf32b40, the
  handler registration 0x29b9ef0 and the thread-safe static -1048576.0 x3 at .data 0xac3cc60 (the default position of an entity without a transform record: constant in the port);
- the instance's virtuals the phase machine calls and that stay Env calls: vf +0x30 (0x29b9e40 = 0x28a5b60(actor)), +0xb8 (base 0x12a5a50: the graph-state hash from the
  .data int 0x99e80d0, the actor matrix and the location), +0xc0 (base 0x12a5c10), +0xc8 (AndThrow 0x1298fa0, 330 bytes: the yank duration +0x344), +0xf8 (AndThrow 0x1299360,
  1193 bytes: the line event's hit test), +0x140 (0x12a6c00), +0x150 (0x12a6d20), +0x158 (0x1295a40 is `ret`);
- the engine objects behind the env: 0x119fa30 (the Local base update), 0x119f3f0, 0x129a0f0, 0x129a670, 0xafea50 (the launch itself), 0x102f710 (the WebAttachedMotion
  carry), 0x1047b30 / 0x1047870 (the WAM user), the message system (0x3133b60, 0x3505730, 0x3093b20, 0x35051c0), 0x2a3eea0 / 0x2a3eba0 / 0x2a3f080 (the posters), 0x28c7080 and
  0x28b6720 (the graph request and the clip lookup), 0x11609d0, 0x3256ed0 / 0x3257000 (entity config), 0xfc5430 + 0x3b5da0 (clip events);
- the processor's vf20 0x1295a00 (called by the state machine; not read) and the other states: HeroStateWebYankGeneric / Base (kind 0x5c), WebYankStruggle, AndThrowDown, AirSlam,
  LiftAndSlam: item D, not started (round six ran out of time before it);
- the target's side of the whip (BotStateWebYankAndThrow, BehaviorWebYankAttached, the WebAttachedMotion and MeleeInteractable batches).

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

### Host interface for the whip, in MSM2's order (what is known)

1. Line fire; HeroStateWebYankGeneric (pull) with the marker on the target; one frame later, when the host's picker answers direction 4 (RB since the state began, the perk, a target
   with a droppable weapon: the 0x69a910 test), HTM +0x268 with kind 0x13 (TransitionWebYank, ported) requests HeroStateWebYankAndThrow with the data of 0x1299ea0.
2. AndThrow: OnEnter (read, not ported: the target's location, MeleeInteractable and ShotBase lookups, the perks), vf21 (AtPerkClips): the yank clip WebSling_Spin_Yank_Whip 0x58ca5330 and the
   throw clip WebSling_Spin_Throw_Whip 0x1987511d to bake (and the defaults 0x39908058 / 0x5f20b9f2, the fast 0x49b364aa, the airborne variants 0x8e5b4c22 / 0xeae8b14a, the intro
   classes 0x47a89bf8 / 0xc4e9885e, 0x20f58fe3, 0x74e2cb33); vf22 (AtEntryTail): the intro event 0xd9a79ac8 and the graph variable 0xb1486cf6 (the host's graph must accept it).
3. Per frame: the Local's phase machine and the messages to the target (TargetUpdate / TargetAction / Direction) move the TARGET through its WebAttachedMotion: the host needs a "carried
   by the web" motion on the ped (our own, GTA physics on the ped), fed with the hero's graph time and rate; CheckTransitions (AtlCheckTransitions) ends the state; OnExit (AtOnExit, ported)
   posts the FailedEvent 0xe496d789 when the throw did not complete.
4. The throw: the Local's OnExit launches the target with the Normalize of the hero-target vector (0xafea50 on the target's MeleeInteractable): the host throws the ped (or the vehicle) along it.
   Whether the enemy's weapon drops is the bot's own reaction (not in the hero state).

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

### Host interface for the whip, in MSM2's order (round five)

1. Line fire; Generic pull (kind 0x5c; marker on the target); one frame later TransitionWebYank with kind 0x13 / flags 0x42 requests HeroStateWebYankAndThrow (data 0xb4).
2. Entry (the order measured above): the data (0x1299ea0, in TransitionWebYank); Local AtlInit once, then AtlOnEnter(data): LocalBaseEnter 0x12a7a40 (NOT PORTED), the target handles
   +0x3ec / +0x3f0 from the location, the flags, the lock / WAM user setup, the OnTransition event. Processor AtInit once, then AtOnEnter(data): BaseEnter 0x12a4f70 (NOT PORTED;
   env), the target's location through LocSetAttached(2) / LocId1160180 (kind 0x13) or LocEntity; the target's ShotBase sets +0x39c |= 2 and clears +0x2ed bit 1 and the press
   window; its MeleeInteractable: +0x2a9 set -> |= 0x10 and window 0, a resolving +0x254 entity -> |= 2 and window 0, else type +0x80 = 1 -> |= 4, 2 -> |= 0xc; the sturdy and throwing-momentum perks, the stance, the mover bits 0xa0, WebYankBaseSetup (the entry message by
   kind and target), vf +0xa8 / +0xb0, the line events' locations attached (kind 0x13), RegisterHandler(0x129a780). Then vf21 AtPerkClips and vf22 AtEntryTail (the latter calls
   WebYankEntryMessage and WebYankEntryLines).
3. Per frame: processor batch AtBatch (AtProcStep: latch, press counter and blend, WAM user carry or end; AtBaseStep: the four phase virtuals, NOT PORTED); Local update AtlUpdate (the
   graph's motion turned by the actor matrix, the facing request, the TargetUpdate / TargetAction messages in phase 4, the push away from the carried target, air-combat boost,
   cushioner, the hero's displacement 0xf0cb50, the base update 0x119fa30 with the SnapFacing flag); Local batches AtlBatchA (phase mirror from the processor's +0x2fc,
   effects start / stop, platform step: the Direction message) and AtlBatchB (the keep-alive message). Messages to the processor: AtHandleMessage (TargetAction: target, vector,
   blend) and WebYankBaseMessage (Direction). The order of the update against the two batches inside one frame is not verified.
4. Exit: AtlOnExit (the base exit, WAM / lock / camera end, the launch of the target through the MeleeInteractable, the StateDeinit event), AtOnExit (round four).
5. What the host supplies: the StateClock of a StateValue; the actor matrix; the hero's and the platform's positions; the graph's time, rate and motion; the WebAttachedMotion
   component of the target (+0xc0 .. +0x180, +0x200 flag) and its WamCarry (0x102f710); the message system (MsgNew / MsgField / MsgSend with the field hashes 0xbcb74ebf Direction,
   0x60b61c3a TargetFlag, 0x7a248ff0 SnapFacing, 0x98554e8c TargetActor, 0x4b3b1694, 0x82665f99); the WAM user (0x1047870 / 0x1047b30 / 0x10478d0 / 0x1047850); the button cache
   (0x1056430 with 0x6f08475b, 0xb513d2d6 and the table hashes 7 / 8); the launch (0xafea50: for a GTA ped, throw it along the direction; this is the only place the original
   throws).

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

### Host interface for the whip, in MSM2's order (round six; replaces step 3 of round five's list)

1. Line fire; Generic pull (kind 0x5c, marker on the target); one frame later TransitionWebYank with kind 0x13 / flags 0x42 requests HeroStateWebYankAndThrow (data 0xb4).
2. Entry (the order measured in round five): the data (0x1299ea0, in TransitionWebYank); Local AtlInit (calls `WylInit` for the base's vf10), AtlOnEnter (`WylOnEnter` is the
   LocalBaseEnter answer, its message driver and cache objects are engine calls of WylEnv); processor AtInit, AtOnEnter (BaseEnter = `WebYankBaseOnEnter` 0x12a4f70, whose two registered handlers are `WebYankBaseOnReact` / `WebYankBaseOnLineEvent`), vf21 AtPerkClips, vf22 AtEntryTail, whose tail is
   `AtBeginYank` (round five's TailVf118; the `+0x2ec` bit-1 tail TailVf110 is `AtResetPhase`, Tail129aa50 is `AtStartIntro`). In the takes the entry frame's phase is 2 from the first batch.
3. Per frame (batch AtBatch, after the Local's update): AtProcStep, then AtBaseStep with the bindings AtProcEnv::SelfVfD0(p, dt) = `AtPhaseStep(p, dt, g, phaseEnv)`, SelfVfD8 =
   `WebYankBaseVfD8`, SelfVfF0 = `WebYankBaseVfF0`, SelfVf108 = `WebYankBaseVf108`.
4. The AtPhaseEnv the host supplies (every virtual is one engine call or one instance virtual; the port functions that answer the virtuals are listed):
   - world: HeroId (0x29ba730), Entity (0x28a8970), FindComp (WebAttachedMotion 0xb21e790, MeleeInteractable 0xae90a30, the WebWhipPitchPerk 0xb6b9bf0, 0xb23fe80, 0xad96c60,
     ShotBase 0xad6ec60, pickup 0xaeadbc0, 0xc1e40c0), HeroConfig (0x10b7370 of [cache+0x178]: +0xd14 / +0xd18 spin speeds by the airborne flag, +0xd1c speed step, +0xd24 loop limit,
     +0xd28 release window, the array +0xd08 / count +0xd38 of WAM-pull ids), Graph (flags +0xa0 / +0xa8), StateClock, SelfPosition (0x29ba760), EntityPosition (0x378800), LocEntityAt (0x11602a0).
   - graph: GraphTime / Rate / Length (0x28cc750, 0x28cc700, 0x28cc330), GraphClip (0x28cc1a0), GraphSetRate (0x28ce590), GraphSetTime (0x28ce660), GraphReset (0x28cb150), GraphTag
     (0x28ce990), GraphReady (0x28cd810), GraphRequest (0x28c7080), GraphHandle (0x28d2480), ClipLookup (0x28b6720), ConfigRange (0x3257000), ConfigValue (0x3256ed0), ClipEvents (0xfc5430 +
     the entry + 0x3b5da0), Call11609d0, TimeInPhase (0x3673d20), TimeInState (0x3673d70).
   - buttons and messages: Pressed (0x1056720), Consume (0x1056b90), ButtonHash (0x381260), PostMsg (0x2a3eea0 / 0x2a3eba0: the AtPost struct holds every stack word).
   - objects: EventBus (0x103a110), CacheObjF0Vf68, Call1161800, Lines12a7180 (= `WebYankBaseLines`), Call145a610, Cache228 (+ 0x1053810 / 0x1053990), the pose object (HasPose, vf +0x50 /
     +0x58), ReleaseHandle (0x29bd730), Call2bd6bc0 (0x2be4170 + 0x2bd6bc0), 0x609b20 / 0x609a40 / 0xaffda0 / 0xaffd00 (the pickup's and the MeleeInteractable's throw aim), Call129a0f0 /
     Call129a670, WamCarry (0x102f710), WamValue (0x102e770), PerkClip (0x15a08d0), PerkRate (0x15a0890), ConfigEntry (0x1f487a0), Call298d3f0, Call37030 (0xc37030), ObjHas / ObjFlags /
     ObjFind (0x10de410, 0x10ddde0, 0x10d2f20 on [cache+0x138] / [cache+0x130]), AddLineMgr (0x28a42c0 with class .data 0xb21ea90, 0x1033900, 0x1034080), AddIntroMgr (0x1032080, 0x28a42c0
     with class .data 0xb21e980, 0x1032f00), HandleObject (0x29bd7b0), LineProgress (0x10338e0).
   - the instance's virtuals: SelfVf30 (0x29b9e40), SelfVfB8 (0x12a5a50), SelfVfC0 (0x12a5c10), SelfVfC8 (0x1298fa0) and SelfVfF8 (0x1299360) and SelfVf140 / SelfVf150 / SelfVf158
     (0x12a6c00, 0x12a6d20, 0x1295a40) are NOT PORTED (engine answers); SelfVfE0 = `WebYankBaseVfE0`, SelfVfE8 = `WebYankBaseVfE8`, SelfVf100 = `WebYankBaseVf100`, SelfVf120 = `AtEnd`,
     SelfVf138 = `WebYankBaseVf138`, SelfVf148 = `WebYankBaseVf148`.
   - Constants (AtPhaseGlobals): read from the exe's .rdata / .data (listed in the header); none is a game-config value.
5. Exit: AtlOnExit (its base is `WylOnExit` = LocalBaseExit), then AtOnExit (round four).

**Env answers with no recorded reference** (the replays take or choose them): the graph time, rate and length; the clip objects (+0x3f0 .. +0x404) and the clip a request returns; ConfigRange and
ConfigValue; the hero config record (+0xd00 .. +0xd40); Pressed / Consume (the take only shows the latch +0x39c bit 6); the WAM value; the perk's PerkClip / PerkRate; the pose object; the
poster's returned message buffers; the line-event objects and their progress; every instance virtual above. The hooks added to web_whip3.spec record them; until a take exists they are
engine-side facts of the original code only (oracle-checked as arguments and call order, not as values).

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
