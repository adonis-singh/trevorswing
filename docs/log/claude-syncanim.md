# claude-syncanim log

Owner: claude-syncanim (Claude), worktree data/worktrees/claude-syncanim (branch claude-syncanim), scratch
data/scratch/claude-syncanim. Task: port, bit-exactly, SyncedAnimManagerGame (docs/re/synced-anim-manager.md), each piece
proven by an exe oracle and by a replay of the recorded manager images. Offline only (no game, no harness).

## Handoff

(branch claude-syncanim; offline: no game, no harness; 2026-10-11, seventh round)

**Round seven state.** The manager's creation is ported and exact (`syncanim_init_oracle`: 9 functions, 1,000,000 cases, 0 mismatches, 91 of 91 mutants caught; `syncanim_init_replay`:
22 recorded hero Starts, 0 mismatches). The hosted melee (HostMeleeSynced) runs on the real manager (melee_manager.{h,cpp}; the guest-anchored stand-in and `MeleeGuests::anchor` are
deleted). NOT DONE, in order of what matters for the game: (1) nothing of B has run in GTA: the offline test drives MeleeManager over the bot host with a default move, not
HostMeleeSynced with HostWam and a real move (an `unhosted` logic_error from a path the test does not reach is the regression to look for: a target that is no ped, a HeroStateType that
leaves tags off the link, LayerTime of a layer without an instance, a third participant); reverting commits 0fc5e88f7 and 0024e7f7d restores the stand-in (A is independent);
(2) the manager's own event handlers are ported (OnAnchorEvent 0x36a0cf0, OnGroundOnEvent 0x16ed460, OnGroundOffEvent 0x16ed4a0) but the host delivers no event to them (the hero clip's
SetAnchorType events during play, the gravity events: needs `HostSyncedAnim::anchorEvent` building the event object like EventBegin, and a line in Ported::deliverEvents);
the first anchor change is applied by Start (ClipRanges), the later ones in a long move are not; the .data event types of 0x16ed460 / 0x16ed4a0 (0xba92378 / 0xba92380) are not identified;
(3) 0x16ed3b0 (the per-participant handler that adds a 0xb87db70 component) is not ported; (4) the manager's guest height query 0x369ffe0 (FaceTarget's edge guard) and the orientation
hints 0x36a1160 / 0x36a18a0 (three participants) are not ported; (5) the guest's preview graph draws its own clip variant (see Round seven);
(6) no guard that the first anchor changes recorded in later updates (`update: anchor settings`, 4 changes in host-1) come from the port's queue alone: they do in the replays.

Older state follows (third session).

Ported (exe oracle = the original function(s) from Spider-Man2.exe next to the port on the same fake objects, every engine call a
logging stub, the manager and every fake object compared byte for byte plus the call logs and return values). Counts are from
`syncanim_participants_oracle ... 1000000` (0 mismatches over 1,000,000 cases of 32 functions, about 31,000 each);
mutants in data/scratch/claude-syncanim/mut_*.txt run by mut.py.

| function | RVA | oracle | mutants |
|---|---|---|---|
| anchor solve SolveAnchor, SyncMatrix, ApplyTags, ModifierStep | 0x36a25d0, 0x36a0180, 0x369d460, 0x369be80 | syncanim_anchor_solve_oracle (1,000,000 cases, 3,200,208 checks) | 33 of 44, 11 equivalent (first session) |
| lookups and flags, Allows, WindowOpen, Release, QueueAnchor, Retime, SelectAnchor, ApplyPending, UpdateLocators, AddTag, ClampGuestTime, CopyRates | 0x369e370 .. 0x36a3be0 | syncanim_participants_oracle | first session |
| Update (orchestration: every callee is real now (HostPick, ClipRanges, UpdateParticipant, PlaceGuest, FinishParticipant, vf10 / vf11 / vf12); the orientation hints are the one Env stand-in left) | 0x36a3d60 | same | first session |
| event list: EventTime, FindLastEvent, FindEvent, FirstEventTime | 0x3257200, 0x32577b0, 0x3256da0, 0x3257960 | same (own cases, NaN / boundary sampled) | with the clip ranges |
| QueueAnchorEvent (an event's anchor change) | 0x36a1ef0 | same | with the clip ranges |
| ClipRanges | 0x369e430 | same | 61 of 62 caught; c29 (operand order of one product whose NaN payload never reaches an output) is equivalent |
| HostPick | 0x369ee00 | same (0x36a1160 is a logging stub) | with the clip ranges |
| Start, AddGuest, Join | 0x369cc80, 0x369cf80, 0x369d2e0 | same | 20 of 20 |
| PlaceGuest (the guest's placed transform +0x1e8 by anchor mode) | 0x36a4db0 | same (own cases and through Update / Start, locators and anchor facing at the 1e-4 boundary) | 33 of 36 (g02 does not build); g17, g21, g22 are equivalent: they change a term multiplied by the constant up vector (0, 1, 0) |
| UpdateParticipant | 0x369d6b0 | same (own cases and through Update) | 35 of 38; p38 is a no-op, p28 swaps the operands of one product (NaN payload only), p25 (the `>` boundary) was caught after the oracle's range answer was made to equal a clip time |
| PushApart, FinishParticipant | 0x369dcf0, 0x36a4530 | syncanim_game_oracle (7,000,000 cases over 7 functions: about 1,000,000 each, 34.0M checks) and through Update (participants oracle); the three .data tunables 0xa34dbcc / dd0 / dd4 are random per case in the exe image and the port's `SyncedEnv::push` | 31 of 38; f04, f05, f08, f09, f10, f15, f16 are equivalent (a NaN payload that a `vmaxss` / `vminss` clamp or the `flen > T0` test discards, or `T0 < 0` vs `T0 >= 0` for a NaN T0, which the next compare absorbs) |
| ParticipantOffset | 0x36a09c0 | same (own cases: `alt` and `point` arguments, the zero returns) | with vf10 |
| SyncedAnimManagerGame vf10, vf11, vf12 | 0x16ec2b0, 0x16ec510, 0x16ec580 | same; every engine call is a logging stub (new Env calls: StateDt 0x29ba820, ActorPosition 0x29ba760, ComponentFromListB 0x29becd0 and the RVA-named 0xfaa950, 0x28a5370, 0xafa230, 0x9d9a60, 0x3f6410, 0x3675360, 0x3675a90, 0x3f68c0, 0x3f5ba0, 0x3674f80, 0x8a2e70, 0x354cbb0, 0x3f8490) | 45 of 46; g32 is equivalent (`mx >= 0` under `|g| > 1e-4`) |
| Motion (with MulAffine 0xb08f70, the Mat4 times a rotation) | 0x369f210 | same oracle, case `Motion` (StateDt, Entity and ActorMatrix are the stubs; the CRT / math calls run for real in the exe and as the port's functions); boundaries: a total of exactly 0.001, a squared distance of exactly 1e-15, a NaN storm | 46 of 53 valid (54 listed, one does not build); m08 and m10 (a NaN that `vmaxss` / the next compare absorbs), m26, m31, m45 (the operand order of a NaN-payload sum), m32 (the sign of a zero: the axis-angle about +Y makes two terms +-0), m34 (`|deg| >= 5.0` exactly) are not caught |

The oracle's world gives the event list (20 events of 0x20 bytes with their definitions, sorted and unsorted, NaN times), the
reflection event objects (three classes; kind / mode / host and the two pointers a SetAnchorType event holds), the root pose, the
manager's own owner entity as an Entity answer now and then (the `ent == owner` branches), clip times equal to the 0.05 boundary of
0x36a1ef0 and to the manager's times. Cases force the owner's actor object alive where the exe dereferences it unchecked (HostPick,
0x3257960, ClipRanges through its anchor event, UpdateParticipant): the exe faults there when the object is dead.

Rounds four to six (host layer over the project's anim graphs, `HostSyncedAnim`, compared with MSM2's recorded manager images): see "Round four", "Round five" and "Round six" at the end of this file. After round six the start path is exact on the recorded Starts except the guest-variant rows named there; `HostSyncedAnim::begin` + `update` + `motion` + `join` reproduce the engine's image on every recorded hero + guest start of dev/syncanim-host-2 (4 of 4) and dev/syncanim-host-1 (1 of 2, the other differs by the guest's clip variant).

Replay: `syncanim_sam_solve_replay` (first session): 1421 + 1626 + 1241 = 4288 calls of dev/enemyreact-2 / -5 / -6, 13,927,424 bytes
compared, 0 mismatches (anchor modes seen 0, 1, 2, 4, 5).
`syncanim_sam_update_replay` (third session, tests/syncanim/sam_update_replay.cpp over sam_recorded.h): the whole Update 0x36a3d60 on every
`sam_update` of dev/syncanim-env-1: 677 updates, 15,591 engine calls answered from the recorded `eu_*` calls in order (each call's RVA, its pointer
arguments through an arena of local copies of the recorded objects, class pointers against the image base and the argument registers checked:
24,099 checks), 2,040,478 bytes of the post image compared, 0 mismatches, 0 run errors (no call the port makes that the recording lacks or the
reverse). What the replay takes from outside the dumps (all listed in the summary line):
- 158,418 bytes excluded: the component root blocks the participant update copies into the record (rec +0x228 / +0x2a0 = manager +0x274 / +0x2ec, byte 0
  and bytes 4 .. 0x77 each, 234 bytes per update): their source is the anim component's +0x538 / +0x5b0, which no dump covers (a dump holds 0x80 bytes);
  the replay fills the component from the post image, so those bytes would compare equal by construction.
- An entity record's selector (+0x88, beyond the 0x80 dumped bytes) is inferred from which lookup the recording makes next (table +0x80: above 0; list
  +0x58: 0). The port's branch on it is therefore not independently tested here (the oracle tests it).
- The hero's actor object (its scale +0x70, flag +0x5f, read in place by the locators): taken from the dump of the nearest update that has one (313 of
  the 677 updates use another update's dump, up to 21 updates away); the scale drifts by a few ulps over the take (1.0, then 0.99999988, then
  0.9999974), the replay passes with it.
- 28da300's stack arguments (the joint hash, the thread object) are not in the registers: not checked here.
- The push-apart 0x369dcf0 is never called in the take (no eu_369dcf0 record) and vf10's height blend never runs (c9c is 0 in all 677 images), vf11 is
  never called, vf12's component lookups all return null except the final host test: those parts are the oracle's. A mutant run on finish.cpp and
  game.cpp (84 mutants) shows the replay catches 3 of the game's and none of finish's (it only reaches the anchor-translation branch of kind 0): it
  proves the composition on the recorded path, the exactness is the oracle's. It does catch dropped / reordered steps in update.cpp (3 of 3 tried).
`syncanim_sam_motion_replay` (tests/syncanim/sam_motion_replay.cpp): the motion 0x369f210 on the `sam_motion2` calls of dev/syncanim-env-1: 659 calls
parsed with their `em_*` engine calls (the entity lookup and the actor matrix: 1318 calls, argument checks as above) and State_Dt computed from the recorded
frame's f64 dt times the manager's +0x18 (the sim dt equals the dt every recorded update received, 659 of 659). The recording does NOT hold the actor
object's own transform (+0x00 .. 0x40) or its scale (+0x70): the replay builds the object from the recorded actor matrix (the same matrix with its basis rows
divided by the scale) with a scale of 1 and replays only the calls where the nearest dumps of the object's scale before and after the call are exactly
(1, 1, 1): 290 of 659 calls (349 have another scale: it drifts by a few ulps later in the take; 20 have no dump on one side), all with the first participant
playing. Compared: the two recorded outputs (a, b; the third, c, is a stack argument no dump holds, and the manager's after-image is not recorded by
sam_motion2): 290 x 24 = 6,960 bytes, 0 mismatches. A mutant run of motion.cpp on this replay (54 mutants): 8 are caught (the playing test, the follow rule, the third-window rows, the slerp section's time, transpose, yaw and quaternion orders): the replay reaches the long pose-slerp section and the xformCopy section bit-exactly, but none of the window-threshold branches of the early sections (the oracle's).
The start replay is NOT done and cannot be from this take: HostPick and ClipRanges read the 0x20-byte event records behind the pointers 28d7820 and 3256630
return, and no dump holds them (the dumps are 0x80 bytes behind registers; the records are behind a pointer stored in those dumps). A re-record
with dereferencing dumps (`post ev [@rdx] 0x400` for 28d7820, `[@rcx]` for 3256630 and the same for the event definitions and payload objects they
point to: `[[@rdx]]`-style) would make it possible. All 18 recorded starts have the same 64 top-level engine calls.

Not done: the orientation hints 0x36a1160 with 0x36a18a0 (412 + 327 instructions, the three-participant syncs; they call the joint matrices, a config
lookup, reflection event objects and score the orderings of the guests): the takes reach 0x36a1160 only as its early exit (two participants), so it could
be ported with an oracle only. The start replay (see above). The manager's after-image of a motion call and its third output.

Rerun (worktree, `ulimit -c 0` first):
`tools/configure.sh "$PWD"; cmake --build build --target syncanim_anchor_solve_oracle syncanim_participants_oracle syncanim_game_oracle syncanim_sam_solve_replay syncanim_sam_update_replay syncanim_sam_motion_replay -- -j 6`
`build/tests/syncanim/syncanim_anchor_solve_oracle data/recordings tests/testset.txt 1000000`
`build/tests/syncanim/syncanim_participants_oracle data/recordings tests/testset.txt 1000000`
`build/tests/syncanim/syncanim_game_oracle data/recordings tests/testset.txt 7000000`
`build/tests/syncanim/syncanim_sam_solve_replay data/recordings dev/enemyreact-2 dev/enemyreact-5 dev/enemyreact-6`
`build/tests/syncanim/syncanim_sam_update_replay data/recordings dev/syncanim-env-1`
`build/tests/syncanim/syncanim_sam_motion_replay data/recordings dev/syncanim-env-1`
(the oracles ignore the recordings argument; `DBG=1` prints the failing cases, `TRACE=1` each case before it runs.) About 5 s per 1,000,000 cases.

## Notes

### Method
- Env: every engine callee is a virtual on SyncedEnv (port/include/msm2/synced_anim.h). Engine objects the manager reads in place are views
  over raw memory (EntityView: the owner record; GraphOwnerView: the graph owner record 0x28b6720 returns; the anim instance's floats at
  +0x3f4 / +0x400; the component's +0x48 and +0x98 words): the host must give those memory layouts.
- Oracle fixture: tests/syncanim/sam_fixture.h (the fake World, the logging stubs over the exe's engine calls, the port's PortEnv with the
  same answers), sam_case.h (the random manager). The math library (QuatToMatrix, Mat4_Mul, InverseRigid, BasisFromDirection,
  RotateAxisAngle, Atan2, the CRT's acosf / asinf from Wine's ucrtbase) runs for real in the original and as the port's own functions on
  the port side, so the oracle also checks the composition of those with the manager code.
- Local copies of three helpers that exist privately elsewhere (0x8a2460 row product, 0x56db00 point transform, 0x3129560 RotateY):
  port/syncanim/anchor_solve.cpp, tested here by the oracle (0xf4c690's QuatMul is the exported msm2::surface::QuatMul).

### Findings
- Unordered compares: `vucomiss; jne` treats a NaN as equal (ZF is set), `vcomiss; jb` takes the branch on a NaN; the port writes each as the
  instruction's branch (Retime, UpdateLocators). The oracle found one such slip (0x36a42f0's `t1 == t4` test).
- 0x36a25d0 reads the engine only through 0x36a0180 (the sync joint cache) and the anchor modifier components; 0x36a0180 writes the identity into
  the cache when the graph owner does not resolve and leaves +0xbc4 alone then.
- Boundary sampling needed for mutants: lengths near 0.05 and the heading near 1e-4 (the solve), NaN payloads in the specials.
- Equivalent mutants (the oracle cannot tell them from the original; checked by hand): operand-order swaps in commutative float operations whose
  NaN-payload result never reaches an output (normalising d = a - b when it is NaN: the result is unused because `len >= 0.05` is false;
  the NaN-tail of the max chains `fmax(fmax(|z|, |y|), |x|)`; `!(mx <= 0)` for `mx > 0`: same, the NaN branch stops at the next compare;
  `WrapPi(a2 - a1)` under an `abs`), and in participants.cpp the `!(a == a)` test of Retime (its next compare `!(a >= 0)` catches a NaN too).

### Wrong or loose in the recon (docs/re/synced-anim-manager.md)
- 0x369e370 is the lookup of a participant record by id (null without), not "participant time"; 0x36a0970 returns a record float (+0x338 / +0x33c).
- 0x36a0c00 / 0x36a0c80 return Mat4s at record +0xd0 / +0x110 and +0x1e8 (the locators and the transform copy), not the sync joint; 0x369cad0 is
  the lambda 0x36a42f0 passes (one locator at one clip time), the sync joint matrix itself is 0x36a0180 / the engine's 0x28da300.
- 0x369e170 releases a participant, 0x36a0940 gives the id at an index, 0x369e3f0 / 0x36a10e0 set record flag bits, 0x369d610 queues an anchor
  change (0x36a2290 applies it), 0x369ce70 adds a graph tag to every playing participant.
- The update also calls the graph query 0x28cb870 (a tag on the owner's synced component, class 0xba9e3a0) and the manager's vf +0x50.
- (second session) 0x369ee00 is not "picks the host": it tags the first participant's component with the manager's tags, lists the host
  graph's SyncedAnimImpactEvents into +0xa1c (12 bytes: kind +0, time +4, flags +8; the header had time / value swapped), fills the first
  participant's clip ranges (0x369e430) and, on a restart, applies a pending change and the orientation hints (0x36a1160, 3 participants only).
  0x369e430 is the participant's clip ranges: its six window times (+0x48 .. +0x5c), the impact time (+0x44; +0x40 when at most 2
  participants), the root pose at the first and second sync times (four position / rotation pairs +0x60 .. +0xd0) and a SetAnchorType
  event's queued change. 0x369d6b0 is the participant's transform update; the manager's vf +0x50 / +0x58 / +0x60 are SyncedAnimManagerGame
  vf10 / vf11 / vf12 (0x16ec2b0, 0x16ec510, 0x16ec580), game-specific code, not manager core. 0x369cf80 is not a manager function: it appends to
  the guest list of a SyncedAnimManagerGamePrius.
- (second session) 0x28d7820 stores only the 8-byte data pointer through its out argument (a stub that wrote the 16-byte list clobbered the
  caller's saved rbx: found when the oracle crashed). 0x3257200 / 0x32577b0 compare `t >= from` with `vcomiss; jb`, so a NaN time is skipped
  (EventTime) or ends the search (FindLastEvent): the port's first version tested `t < from` and the oracle caught it at once.
- No recorded manager has more than 2 participants, a pending change or flags bit 1: the recorded updates never reach HostPick, ClipRanges
  or the orientation hints.
- The solve's recorded changes are +0xbc4 .. +0xc8c as said, plus +0xbb8 (a mode fallback) and +0xc8c bit 3.
- (third session) Layout and callee findings. Record +0x318 (12 bytes) is the Motion's `a` output (UpdateParticipant clears it); +0x324 (12 bytes) is the vector
  the push-apart reads (no ported function writes it; the push-apart is not reached in the take). 0x369dcf0 has a third argument the decompile hides: r8, the
  participant being finished (the first one for anchor kinds 0 and 4, the host for 1 and 3). 0x36a09c0 has other callers (0x649b73, 0xaf9d89, 0x1458bb0,
  0x1458e25) and two more arguments than vf10 uses (r9: another point; a stack pointer that gets the carried local point): the port has both. vf10's tail
  runs only when the manager's byte +0xc9c is set: it is 0 in all 677 recorded images. The update's callees 0x29ba820 (State_Dt: the f64 at .data
  0xc10e6e8 as a float times the manager's +0x18; the sim dt every recorded update received, so the harness's per-frame f64 dt gives it) and 0x29ba760 (the
  owner's actor object +0x30, a static default without one) are not hooked in the spec.
- (third session) What dev/syncanim-env-1 holds: engine calls nested in other engine calls are recorded too (0x28cc750 LayerTime and 0x28cb870 QueryTag call
  0x28d2480 and 0x28b6720 inside), so the replay keeps only the top-level ones of a parent (sam_recorded.h CollectParents). Every update has one of three call
  sequences (24 / 22 / 23 top-level calls: with or without 0x28da300, with four or five 0x29bd860); in every one the manager's second participant has no entity
  (0x28a8970 answers null three times per update, the hero's entity once), the guests' branches of the update are therefore not exercised. All 18 starts have the
  same 64 top-level calls, 9 SetComponentTag among them, then 0x36a1160 as its two-participant early exit. The hero's actor object (0xc8c0e40) scale drifts from
  (1, 1, 1) to (1, 0.99999988, 1) at update 339 and to (0.9999974, 0.9999987, 0.9999974) at 596.
- (third session) Equivalent mutants of the new ports are listed in the table (NaN payload operand orders, `vmaxss` / `vminss` absorbing a NaN, an `<` vs `<=`
  at a boundary the oracle cannot reach); each was reasoned by hand.


## Host interface

Everything a host must answer for the manager (port/include/msm2/synced_anim.h, struct SyncedEnv; RVAs are the engine functions the
exe calls; the oracle's PortEnv / the stubs in tests/syncanim/sam_fixture.h show each call's arguments and the order the exe makes
them in). A participant is a record of the manager (0x344 bytes at +0x4c + 0x344 * i, at most 3, `count` at +0xa18): `id` (+0) names
its entity, `handle` (+4) its anim component.

Calls (SyncedEnv):
- Entities: `Entity(&id)` 0x28a8970 (the entity record of an id, null when gone; the manager's own owner record is `m.owner`, +0x10);
  `Resolve(&handle)` 0x29bd7b0 (the anim component of a handle, null when stale); `ComponentFromList(list, cls)` 0x29bea20 /
  `ComponentFromTable(table, cls)` 0x29bd860 (a component of a class on an entity: the entity's selector ushort at +0x88 chooses table
  (+0x80) when nonzero, else list (+0x58); classes 0xba9e3a0 the owner's synced component, 0xc22cdf0 the platform component).
- Graph: `GraphHandle(comp, slot)` 0x28d2480 (comp + 0x70; slot 0, or 0x17 as the fallback of the clip ranges), `InstanceHandle(comp,
  layer)` 0x28ce180 (the handle of the graph instance of a clip class), `LookupOwner(handle)` 0x28b6720 (the graph owner record), `CurrentInstance(comp,
  layer)` 0x28cc1a0, `LayerTime / LayerDuration / LayerRate(comp, layer)` 0x28cc750 / 0x28cc330 / 0x28cc700, `SetLayerTime` 0x28ce660,
  `SetClipRate` 0x28ce590, `SetSyncFlag` 0x28cc150, `ReleaseGraph(comp, flag)` 0x28d3e60, `SetGraphTag(graph, hash, value)` 0x28f3b50 and
  `SetComponentTag(comp, hash, value)` 0x28ce990 (tags: hash 0x93c5124a = 0x7ad14d6d / 0x6988cdee / 0xf0819c54 for participant kind 0 / 1 /
  2, and the manager's own list at +0xae0), `QueryTag(comp, tag)` 0x28cb870.
- The sync joint at a clip time: `JointMatrix(owner record, actor object, t, joint hash)` 0x28da300 (hash by participant:
  kSyncJoint, 0xbc899af4 for the host and the first guest, 0x95fef271 for the second); the locators are this at a participant's two
  window times (translation scaled by the owner object's +0x70).
- Clip events (new): `ConfigBegin(entity, owner record, limit)` 0x3256630 (the 0x20-byte event records of the participant's graph: a
  tagged pointer to a definition whose int at +4 is the type hash, the clip time as a float at +8); `EventsOfType(owner record, &data,
  actor object, limit, hash)` 0x28d7820 (the same filtered by hash; stores only the pointer, returns the count);
  `EventBegin(class, payload)` / `EventEnd` (the reflection object of one record: constructor 0x3a79670 / 0x3a797d0 / 0x3a796c0, vf +0x50, the
  reader 0x309fe10, vf +0x48 / +0x38 and the deserializer 0x30a38f0, then the two destructor calls); `SamplePose(owner record, t, out)` 0x28d79e0
  (the root pose of the graph at a clip time: 0x40 bytes, a quaternion at +4 and a point at +0x14, a quaternion at +0x24 and a point at +0x34).
- Participant update (new): `ActorMatrix(entity)` 0x3967b0, `PlatformQuery(out)` 0x2afa210, `PlatformPoint / PlatformDir` 0x3533c10 / 0x3533ae0,
  `ConfigRange(entity, owner record, 0x5dd4e5a5)` 0x3257000, `RootDelta(comp, block, t0, t1)` 0x28cbd60 (fills the participant's 0x78-byte block at +0x228),
  `ParticipantReady` / `AdjustParticipant` = SyncedAnimManagerGame vf11 / vf12 (0x16ec510, 0x16ec580; the manager's +0x58 / +0x60), `AppendEntry(prius)`
  0x38d0920 + 0x38d0c60 (the guest list of a SyncedAnimManagerGamePrius: 0x18-byte entries).
- Anchor modifiers: `IterBegin / IterNext` 0x29be8a0 / 0x29be600 over the owner's components of class 0xc24ea60, `ModifierInit / ModifierSolve` (their vf +0x58 / +0x60). Hosted for SAAMFixedDistance since the finisher round nine (HostSyncedAnim::addFixedDistance, port/syncanim/modifier.cpp; docs/log/claude-finisher.md): CarryUp is the only move of the install that creates one. The camera's anchor is not +0xc08 but `SyncAnchor` (0x36a0340, port/syncanim/sync_anchor.cpp), `HostSyncedAnim::syncAnchor`.
- Game virtuals (ported, third session: port/syncanim/game.cpp, finish.cpp): FinishParticipant, PushApart (its tunables are `SyncedEnv::push`: the host reads
  .data 0xa34dbcc / dd0 / dd4 from the install), OnParticipant (vf10), ParticipantReady (vf11) and AdjustParticipant (vf12) are functions of the port, no
  longer Env calls. Their engine calls are Env calls the host answers: `StateDt(m)` 0x29ba820 (the sim dt times the manager's +0x18), `ActorPosition(m)`
  0x29ba760 (the owner's actor object +0x30), `ComponentFromListB` 0x29becd0 (list lookup of class 0xc247f40), and the ones whose role is not decoded, named by
  RVA: `Faa950(comp, &float)`, `E28a5370(owner entity)`, `Afa230(comp, f, in)`, `E9d9a60(comp)`, `E3f6410()`, `E3675360()`, `E3675a90(comp, key)`,
  `E3f68c0()`, `E3f5ba0()` (records whose dword +0xc is read), `E3674f80(comp, v)`, `E8a2e70(comp)`, `E354cbb0(comp)`, `E3f8490(a, b, x, y)`. The component lookups
  they make are classes 0xb215ce0, 0xae90720, 0xb1e7120, 0xae76ea0, 0xc22b320 and 0xc247f40 (vf12, vf11), 0xb87e170 (vf10, written at +0x74).
- Still Env stand-ins (not ported): `OrientationHints` 0x36a1160 (with 0x36a18a0). The motion 0x369f210 is ported (`Motion`): it needs `StateDt`, `Entity` and `ActorMatrix` and
  reads the actor object (+0x00 .. 0x40 the world transform, +0x10 / +0x20 its rows, +0x74 / +0x78 its scale components) in place; it writes the record's rates, flags and `motion` (+0x318).

Raw-memory views the ports read in place (offsets as the exe reads them):
- Entity record (an Actor): +0 its object (null or dead when byte +0x5f is set), +8 ushort and +0xc id (participant id = (+0xc & 0xfffff) | (+8 &
  0x7ff) << 20), +0x58 component list, +0x80 component table, +0x88 selector; the object: +0x70 scale (Vec3), +0x80 a pointer-sized value passed to 0x28d7820.
  The exe dereferences a dead / null object unchecked in 0x369ee00, 0x3257960 and 0x3256630: the port passes null there.
- Graph owner record (0x28b6720): +4 flags (bit 25 selects the embedded graph at +0x58 for tags, bit 28 stops 0x3257960), +0x36c, +0x50 the graph, +0x3f4 clip rate, +0x400 clip
  time (the exe multiplies them), +0x42c the sync flag value.
- Anim component: +0x48 flags (bit 2, 0x1004 mask), +0x74 (bit 9), +0xdfc a rate factor, +0x538 and +0x5b0 two 0x78-byte pose blocks (copied by 0x28b67f0: byte 0 and bytes 4 .. 0x77).
- Event objects after deserialization: Impact: +0x138 uint kind. SetAnchorType: +0x138 kind, +0x13c mode, +0x140 host, +0x148 a pointer to
  {+0x28 / +0x29 / +0x2a flag bytes, +0x2c / +0x30 / +0x34 / +0x38 times}, +0x150 a pointer whose int at +8 is 0xc5cfc249 when the times are present.

Calling the host (round six; the layer is gta/plugin/src/msm2host/syncanim_host.{h,cpp}, tested by syncanim_host_take_test; nothing outside the tests calls it yet).
HostMeleeSynced (melee.cpp) keeps a host manager handle and the hits of the impact; HostEnemies::anchor (enemy.cpp) takes the bot's sync joint in the world at the join:
both are what a `HostSyncedAnim` replaces. The exact call order of a hero state (the engine's HeroStateMeleeSynced), with what the caller provides:
1. **Before begin**: the caller's graphs already hold each participant's clip class, requested the way the engine's states request it (hero `Graph::Request(cls)`, the guest's
   BotGraph likewise). The host never calls `Request`: the clip-group variant is drawn there (0x28c7080 -> the clip node's resolve 0x28dbef0 -> 0x28f70b0 -> the pick 0x28f7d90,
   from the graph's generator, runtime +0x410, and the shared `VariantHistory`), once per Request and again on the instance's next clock whenever the graph's tag set changed
   (the node's tag fingerprint differs). The host's own evaluations (JointMatrix, SamplePose, RootDelta, ConfigBegin, EventsOfType) run on copies of the instance and draw
   nothing: `VariantHistory::observe` counts 0 picks inside begin / update / join / the queries on both takes (the test gates it). begin's AddTag / Join set tags on the caller's
   graphs (SetGraphTag), which the engine does too: that tag change is what makes the instance re-resolve at its next clock.
2. **Per participant, a `SyncedActor`** (`GraphActor` for a graph with its Clips and Rig, `HeroActor` over a `SwingAnim`): `id()` (the entity id, generation << 20 | slot), `present()`,
   `componentFlags()` (anim component +0x48; bits 2 and 12 are the held clip), `graphSynced()` / `setGraphSynced` (graph flag bit 9: clear for a guest that has never been in a move, the
   first ClipRanges calls ReleaseGraph(comp, 1) which sets it; the hero's is set), `graph()`, `actorMatrix()`, `objectTransform()` / `objectScale()` (the actor object), `frameRoot()` /
   `rootFromStart()` (the component's root blocks of the latest advance), `instancePose` (the 0x28da300 sample, see "played clips" below), `rootMotion`, `rootBlock`. The matrices and roots
   are refreshed from the actors before every manager call (`refresh()`), so the caller sets them each frame.
3. **`begin(members, tags, setup)`**: zeroes a 0xcb0 manager, owner = the hero's entity, the participant records (members[0] the hero kind 0, guests kinds 1 / 2; handle = index + 1),
   AddGuest for `setup.guestEntries`, AddTag for each tag, `Start(hero)`, and, when `setup.joinGuests` (the default), `Join` + `Start` for every guest. The engine joins a guest frames after
   the hero's Start: set `joinGuests = false` and call `join(index)` when the guest's clip is ready (HeroStateMeleeSynced does it with the manager's updates and motion calls in between;
   the test replays exactly that order).
4. **Every frame, before the hero's own graph advance**: refresh the actors' matrices / roots / `setPresent`, then `update(dt)`. The hero state's per-frame `motion(id, &travel, &facing, &up)`
   (0x369f210) writes the blend rates the next update reads: call it as the state does (the chain test replays the recorded sam_motion2 calls between the updates; without them +0x338 stays 0).
5. **Queries** (the states'): `isPlaying`, `rate`, `locator`, `xformCopyOf` (the guest's placed transform), `allows`, `windowOpen`, `queueAnchor`, `markGuestDone`, `markPendingJoin`,
   `anchor()` (+0xc08, the solved anchor), `guestList()`.
6. **End**: `release(id)` for each participant as the state exits (Release 0x369e170: flags2 bit 0 ended, the clip rate back to 1, and, for a participant whose own ClipRanges released the graph (flags2 bit 3), ReleaseGraph(comp, 0), which clears the graph's synced flag through `setGraphSynced(false)`),
   then drop the HostSyncedAnim. The host keeps nothing else (no Graph state is owned by it).
**Played clips.** MSM2 streams a clip's bulk frames in when the clip plays; 0x28da300 (the sync joint at the window times) reads a clip's resident frames until then. A move's first joint
matrix is sampled before any of its clips play, so `GraphActor::instancePose` samples a clip with its bulk frames only after `markPlayed(clipKey | instance)`; a hero's `HeroActor::PoseFn`
does the same from `GraphSwingAnim::playedClips()`. Mark the hero's clips played when its state first advances the graph; a guest's only at its own Start (the guest's joint samples before
that read the resident frames). The recorded model is deterministic only as far as the takes show (docs/log/claude-qa.md: the engine's streaming cache sometimes lacks the bulk part on a
clip's first played frames and drops it after gaps).
**What begin leaves zero.** The engine's manager is a pool object: the bytes a Start does not write keep the last move's (the anchor +0xc08, the participants' xformCopy, the pending
change, the event padding and the flags' padding bytes). A zeroed image reproduces every row the Starts, the updates and the join decide; those pooled rows are written by the first anchor
solve and the first update that places the participants.

## Round four: the host layer (gta/plugin/src/msm2host/syncanim_host.{h,cpp})

`HostSyncedAnim` owns one manager image and implements `SyncedEnv` over participants given as `SyncedActor`s (the hero's graph through `HeroActor` over the host's
SwingAnim, a guest's / any graph through `GraphActor` over a Graph + Clips + Rig). Entry points: `begin(members, tags, setup)` (zero image, owner, records, AddTag,
Start, Join + Start per guest), `update(dt)`, `adopt(image, members)` (tests), and the queries isPlaying / rate / locator / xformCopyOf / allows / windowOpen / release /
queueAnchor / markGuestDone / markPendingJoin / motion, `anchor()`. The byte images the ported code reads in place are kept per participant and refilled from the
actors before every manager call: the entity record (+0 object, +8/+0xc id parts, +0x88 selector 1: the component table), the actor object (+0 transform, +0x5f 0,
+0x70 scale), the synced component (+0x48 SyncedActor::componentFlags, +0x74 bit 9 set, +0x538 / +0x5b0 the two root blocks: first pair from the actor's roots),
and one instance record per Graph instance looked up (+4 flags, +0x50 a token SetGraphTag gets back, +0x3f4 phase, +0x400 duration, +0x404 rate, +0x42c the sync
value). Handles: the records' handle is participant index + 1; an instance handle is (index + 1) << 24 | the Graph's handle; 0x80000007 is no instance. Clip events:
ConfigBegin / EventsOfType build the 0x20-byte records (tagged pointer to a 16-byte definition with the type at +4, the time at +8) from `Graph::EventsOf` of the
types the manager reads, time-sorted; EventBegin fills an Impact object's +0x138 from the event's `Participant` field. Answers as the takes gave them: component
classes other than the synced one (0xc22cdf0, 0xb215ce0, 0xae90720, 0xb1e7120, 0xae76ea0, 0xc22b320, 0xc247f40, 0xb87e170) are null, QueryTag is false, PlatformQuery
is false, no anchor modifier components.

Gaps (each throws `std::logic_error("HostSyncedAnim: ... is not hosted")`): SamplePose (0x28d79e0 returns two root pairs; the second is not derived: the recorded
output's first pair is RootMotion(0, t), the second looks like a local velocity step, 0.028 m at t = 0.302 on a 0.483 m pair-one); so begin() throws at the first
ClipRanges. SyncedAnimSetAnchorTypeEvent payloads (anchor type and times) and orientation-hint events; OrientationHints (three-participant syncs); AppendEntry (the
Prius guest list, so begin does no AddGuest); ReleaseGraph (0x28d3e60); PlatformPoint / PlatformDir (moving platforms); a component of any other class; the game
virtuals' ground-component calls (0xfaa950 ... 0x3f8490: only behind components the host has none of); an owner record that is no instance image of the host; a
LayerTime / LayerDuration / LayerRate of a layer without an instance. Not modelled and silent by construction: root block pairs 2 to 4 (identity), the sync value
(+0x42c) is kept by the host, LayerRate is the instance's rate (not exercised by the takes), RootDelta writes only the first pair, ConfigRange is FirstEvent's time.

### The comparison (tests/syncanim/host_sync_test.cpp, target syncanim_host_sync_test)
Every recorded update of dev/syncanim-env-1 (677), dev/enemyreact-2 / -5 / -6 (1421 + 1626 + 1241): the host adopts the pre image, runs `update(dt)` and the result is compared
with the recorded post image per field. The graphs come from the project's loaders (Data::Load of peter.tsag / hunter.tsag, the install's rig, Animsets and Clips, as
tests/assets/clip_events_test.cpp). Inputs taken from the recording (the host cannot know them): each participant's clip class (+0x3c), its clip time (the post image's
+0x330, set with SetLayerTime), its actor matrix (the post image's locator2), the root blocks (post +0x228 / +0x2a0), the hero's actor object scale (the nearest recorded
0x28da300 object dump, dev/syncanim-env-1 only; 1 elsewhere), the graph tags (the manager's own tag list +0xae0 and the participant kind tag: AddTag / Join set exactly
these), whether a guest's entity is present (it played, took a new actor matrix or changed its clip time) and the component flag 4 (the clip held: the recorded clip time
did not move). What the graphs alone decide: the locators (the sync joint at the window times), the clip times, the sync joint cache.

Result over all four sessions (4965 updates; every one ran through the host, nothing skipped):

```
4965 recorded updates, 4965 run through the host, 3514 with the whole image equal (but the pointers and root blocks)
field                               frames   exact  <=1e-4 | changed c.exact  c.1e-4 |   max diff
anchor +0xc08                         4965    4105    4105 |    4239    3553    3553 |       3.49
p0 clipTime/limit +0x330              4965    4965    4965 |    4617    4617    4617 |          0
p0 flags +0x340/1                     4965    4965    4965 |       0       0       0 |          0
p0 locator0 +0xd0                     4965    4714    4965 |    2546    2323    2546 |   9.54e-07
p0 locator1 +0x110                    4965    4714    4965 |    2546    2323    2546 |   9.54e-07
p0 motion/push vectors +0x318         4965    4965    4965 |    4315    4315    4315 |          0
p0 rates +0x338                       4965    4965    4965 |       0       0       0 |          0
p0 window times +0x48                 4965    4965    4965 |       0       0       0 |          0
p0 xform +0x1a8                       4965    4758    4758 |    4653    4446    4446 |       0.16
p0 xformCopy +0x1e8                   4965    4108    4119 |    4550    3837    3840 |       3.48
p1 clipTime/limit +0x330              4965    4942    4965 |     783     760     783 |   1.19e-07
p1 flags +0x340/1                     4965    4965    4965 |       0       0       0 |          0
p1 locator0 +0xd0                     4965    4883    4965 |     569     501     569 |   1.19e-07
p1 locator1 +0x110                    4965    4883    4965 |     569     501     569 |   1.19e-07
p1 motion/push vectors +0x318         4965    4965    4965 |     563     563     563 |          0
p1 rates +0x338                       4965    4965    4965 |       0       0       0 |          0
p1 window times +0x48                 4965    4965    4965 |       0       0       0 |          0
p1 xform +0x1a8                       4965    4031    4062 |    3342    2411    2439 |      0.319
p1 xformCopy +0x1e8                   4965    3872    3884 |    3807    2888    2892 |       3.48
sync cache +0xbc8                     4965    4965    4965 |      15      15      15 |          0
xform differences by the pre record's flags (bit 1 playing, 5 pending join, 6 settled): who flags: frames, differing
```
dev/syncanim-env-1 alone: all 677 updates give the whole image equal (but the owner pointer, the record handles and the root blocks), every field exact (table in the
test's output). Over the three live-guest takes the graph-decided fields are within 1e-6 in every frame (locators 9.5e-7 at most, guest clip times 1.2e-7, sync cache
exact in every frame); the exact counts are lower only by ulp rounding of the instance time (SetLayerTime's phase = t / duration, then phase * duration).
Classes of difference in the transforms and the anchor (xform, xformCopy, anchor: not decided by the graphs; they fail the exactness count and are not gated):
1. The held clip: while MSM2 holds a clip (a hit pause) the participant update returns early (settled participant, component flag 0x1004), so xform stays the actor
   matrix; the test guesses the flag from an unmoved recorded clip time, which accounted for 238 of the 443 differing hero xforms in the first run (443 -> 205). The rest
   is that guess being wrong or incomplete: the component flag is engine state no Graph carries (SyncedActor::componentFlags is the caller's).
2. The root blocks: for a participant that is not settled MSM2 runs RootDelta after copying the block; the test seeds the block from the post image (already
   modified), so the host applies the delta twice (the p1 flags 00 / 02 and 40 groups). Needs the comp dump of syncanim_host.spec.
3. Guests whose entity presence the test infers (319 p1 xform differences at flags 00).
4. The hero's actor object scale in the live-guest takes (no 0x28da300 dumps there: scale 1 assumed).
The anchor and xformCopy differences (up to 3.5) follow from those transforms (the anchor of a following kind is a transform of the participants').
begin() is not compared: it throws at SamplePose (147 recorded starts of the four sessions all stop there; ReleaseGraph, the first gap it hit, was passed by setting
the component's +0x74 bit 9 as the takes' components had it).

To close the classes above the take needs the hooks of re/specs/enemyreact/syncanim_host.spec (component bytes per Resolve, the entity's actor object, the event
records behind 28d7820 / 3256630, 0x28d79e0's output); record a fight with a live guest (dev/enemyreact-2's kind) with fight.spec + syncanim_env.spec + this spec.

Rerun: `cmake --build build --target syncanim_host_sync_test -- -j 6; ulimit -c 0; build/tests/syncanim/syncanim_host_sync_test data/recordings data/anim/graph $HOME/Games/MSM2 dev/syncanim-env-1 dev/enemyreact-2 dev/enemyreact-5 dev/enemyreact-6`
(registered as ctest syncanim_host_sync_test). It fails when an update does not run through the host or a graph-decided field is farther than 1e-4 in any frame.

## Round five: begin(), SamplePose and the live-guest take (dev/syncanim-host-1)

Take: a ground fight with live guests (3021 frames), recorded with syncanim_host.spec + syncanim_env.spec + health.spec + the slim fight.spec: 12 starts (12
sam_start2), 372 updates, 20 root pose outputs, the component bytes per Resolve (hs_comp), the entity records and actor objects (hs_ent). Test: `syncanim_host_take_test`
(tests/syncanim/host_take_test.cpp, shared helpers host_common.h), ctest-registered.

1. **SamplePose 0x28d79e0 (ported).** The lifted exe's root motion run (`rootRun`) already fills the whole 0x78-byte record; `pose::RootMotionBlock` /
   `Graph::RootMotionBlock` (port/pose, port/animgraph) return its four pairs (RootMotion is pair 0, unchanged). The recorded output's second pair is pair 1 of the
   same run over [0, t], not a separate sample (my round-four guess, a "local velocity step", was wrong). `HostSyncedAnim::SamplePose` writes pairs 0 and 1.
   13 of 15 compared outputs are exact in both pairs (all the hero's); the 2 guest outputs of the first start differ (the guest class picked another clip variant
   than the host's graph, translation 0.0442 / 0.0835) and 5 outputs have no instance of the recorded duration in the host's graphs for the same reason (the variant a
   guest class picks comes from the engine's random generator and the variant history, neither recorded; seeds 0 .. 399 of the Graph's generator did not reproduce
   them). `SyncedActor` gained `rootBlock(in, t0, t1)`; `HeroActor` takes a `BlockFn` for it (SwingAnim has no block query: without it the hero's rootBlock is not hosted;
   a `SwingAnim::rootBlock` would replace the function).
2. **begin() and the start path.** Each of the 12 recorded Start calls was run through the host (adopt the pre image, the participants' graphs, `Start(m, id)`)
   and the result compared. Hosted now: AppendEntry (the host keeps the guest list: `guestList()`, `SyncedSetup::guestEntries`, AddGuest in begin), the
   SetAnchorType event object (fields AnchorPosType / AnchorRotType / GuestAnchor and the blend object with the four times; the Participant enum defaults to 1 when an event
   does not serialize it: every recorded Impact event has kind 1 and none carries the field), OrientationHints' early exit (flag 4 and more than two participants; the
   exe's first test, taken in all 12 starts), the component's +0x74 bit 9 (ReleaseGraph is never reached). begin() itself ran on the 2 hero + guest pairs of the take
   (hero Start at 5381 / 5422, the guest's Start 20 / 14 frames later).
3. **The update with live guests** with the component bytes, the entity records and the actor objects as recorded: 372 of 372 updates ran, 370 with the whole image equal
   (but the owner pointer, the record handles and the root blocks' pairs 2 to 4); the other 2 differ by 3e-8 in the guest's xform. The held-clip flag, the root blocks, the
   guests' presence and the hero's object scale are the recorded ones now; the round-four classes 1 to 4 are gone.
4. **HeroActor** exercised: the "hero actor:" rows are the same 372 updates with the hero side built through `HeroActor` over a `GraphSwingAnim`
   (heroGraph(), instancePose, rootMotion): identical results (370 whole-image equal).

Result tables of the run (field, frames, exact, within 1e-4 | frames the recorded update changed the field, of those exact, within 1e-4 | largest difference):
```
SamplePose: 15 recorded outputs compared, 5 without an instance of the recorded duration (the guest class's variant differs)
update:  through the host: 372 updates ran (0 skipped), 370 with the whole image equal (but the pointers and root blocks)
field                                          frames  exact   1e-4 |  moved m.exct m.1e-4 |  max diff
SamplePose pair 1 (0..t)                           15     13     13 |     15     13     13 |    0.0442
SamplePose pair 2 (whole clip)                     15     13     13 |     15     13     13 |    0.0835
begin: clip events +0xa1c                           2      0      0 |      2      0      0 |  1.02e+37
begin: event count +0xadc                           2      2      2 |      2      2      2 |         0
begin: p0 flags +0x340                              2      0      2 |      2      0      2 |         0
begin: p0 impact / start offset +0x40               2      2      2 |      2      2      2 |         0
begin: p0 root samples + frame +0x60..0xd0          2      2      2 |      2      2      2 |         0
begin: p0 window times +0x48                        2      2      2 |      2      2      2 |         0
begin: p1 flags +0x340                              2      0      0 |      2      0      0 |  1.02e+37
begin: p1 impact / start offset +0x40               2      1      2 |      2      1      2 |  1.43e-05
begin: p1 root samples + frame +0x60..0xd0          2      1      2 |      2      1      2 |  1.15e-05
begin: p1 window times +0x48                        2      2      2 |      2      2      2 |         0
hero actor: anchor +0xc08                         372    372    372 |    263    263    263 |         0
hero actor: anchor settings +0xba4..0xbbc         372    372    372 |      4      4      4 |         0
hero actor: p0 clip time / limit / rates +0x330    372    372    372 |    319    319    319 |         0
hero actor: p0 flags +0x340                       372    372    372 |     15     15     15 |         0
hero actor: p0 impact / start offset +0x40        372    372    372 |      0      0      0 |         0
hero actor: p0 locator0 +0xd0                     372    372    372 |    154    154    154 |         0
hero actor: p0 locator1 +0x110                    372    372    372 |    154    154    154 |         0
hero actor: p0 root samples +0x60 (4 pairs)       372    372    372 |      0      0      0 |         0
hero actor: p0 sample frame +0x7c..0xd0           372    372    372 |      0      0      0 |         0
hero actor: p0 window times +0x48                 372    372    372 |      0      0      0 |         0
hero actor: p0 xform +0x1a8                       372    372    372 |    334    334    334 |         0
hero actor: p0 xformCopy +0x1e8                   372    372    372 |    321    321    321 |         0
hero actor: p1 clip time / limit / rates +0x330    372    372    372 |     17     17     17 |         0
hero actor: p1 flags +0x340                       372    372    372 |      2      2      2 |         0
hero actor: p1 impact / start offset +0x40        372    372    372 |      0      0      0 |         0
hero actor: p1 locator0 +0xd0                     372    372    372 |      4      4      4 |         0
hero actor: p1 locator1 +0x110                    372    372    372 |      4      4      4 |         0
hero actor: p1 root samples +0x60 (4 pairs)       372    372    372 |      0      0      0 |         0
hero actor: p1 sample frame +0x7c..0xd0           372    372    372 |      0      0      0 |         0
hero actor: p1 window times +0x48                 372    372    372 |      0      0      0 |         0
hero actor: p1 xform +0x1a8                       372    370    372 |    200    198    200 |  2.98e-08
hero actor: p1 xformCopy +0x1e8                   372    372    372 |    234    234    234 |         0
hero actor: pending change +0xc58..0xc90          372    372    372 |     10     10     10 |         0
start: anchor +0xc08                               12     12     12 |     10     10     10 |         0
start: anchor settings +0xba4..0xbbc               12     12     12 |      2      2      2 |         0
start: clip events +0xa1c (16 x 12 bytes)          12     12     12 |      9      9      9 |         0
start: event count +0xadc                          12     12     12 |     10     10     10 |         0
start: p0 clip time / limit / rates +0x330         12     12     12 |      0      0      0 |         0
start: p0 flags +0x340                             12     12     12 |     10     10     10 |         0
start: p0 impact / start offset +0x40              12     12     12 |     10     10     10 |         0
start: p0 locator0 +0xd0                           12      4      4 |     10      2      2 |     0.333
start: p0 locator1 +0x110                          12      4      4 |     10      2      2 |     0.333
start: p0 root samples +0x60 (4 pairs)             12     12     12 |     10     10     10 |         0
start: p0 sample frame +0x7c..0xd0                 12     12     12 |     10     10     10 |         0
start: p0 window times +0x48                       12     12     12 |     10     10     10 |         0
start: p0 xform +0x1a8                             12     12     12 |     10     10     10 |         0
start: p0 xformCopy +0x1e8                         12      4      4 |     10      2      2 |     0.329
start: p1 clip time / limit / rates +0x330         12     12     12 |      8      8      8 |         0
start: p1 flags +0x340                             12     10     10 |     10      8      8 |   1.3e+33
start: p1 impact / start offset +0x40              12      7     12 |      8      4      8 |  3.76e-05
start: p1 locator0 +0xd0                           12      4      4 |     10      2      2 |     0.333
start: p1 locator1 +0x110                          12      4      4 |     10      2      2 |     0.333
start: p1 root samples +0x60 (4 pairs)             12      5      8 |      8      2      4 |     0.188
start: p1 sample frame +0x7c..0xd0                 12      5      8 |      8      2      4 |     0.188
start: p1 window times +0x48                       12     12     12 |      8      8      8 |         0
start: p1 xform +0x1a8                             12     12     12 |      8      8      8 |         0
start: p1 xformCopy +0x1e8                         12     12     12 |     10     10     10 |         0
start: pending change +0xc58..0xc90                12     12     12 |     10     10     10 |         0
update: anchor +0xc08                             372    372    372 |    263    263    263 |         0
update: anchor settings +0xba4..0xbbc             372    372    372 |      4      4      4 |         0
update: clip events +0xa1c (16 x 12 bytes)        372    372    372 |      0      0      0 |         0
update: event count +0xadc                        372    372    372 |      0      0      0 |         0
update: p0 clip time / limit / rates +0x330       372    372    372 |    319    319    319 |         0
update: p0 flags +0x340                           372    372    372 |     15     15     15 |         0
update: p0 impact / start offset +0x40            372    372    372 |      0      0      0 |         0
update: p0 locator0 +0xd0                         372    372    372 |    154    154    154 |         0
update: p0 locator1 +0x110                        372    372    372 |    154    154    154 |         0
update: p0 root samples +0x60 (4 pairs)           372    372    372 |      0      0      0 |         0
update: p0 sample frame +0x7c..0xd0               372    372    372 |      0      0      0 |         0
update: p0 window times +0x48                     372    372    372 |      0      0      0 |         0
update: p0 xform +0x1a8                           372    372    372 |    334    334    334 |         0
update: p0 xformCopy +0x1e8                       372    372    372 |    321    321    321 |         0
update: p1 clip time / limit / rates +0x330       372    372    372 |     17     17     17 |         0
update: p1 flags +0x340                           372    372    372 |      2      2      2 |         0
update: p1 impact / start offset +0x40            372    372    372 |      0      0      0 |         0
update: p1 locator0 +0xd0                         372    372    372 |      4      4      4 |         0
update: p1 locator1 +0x110                        372    372    372 |      4      4      4 |         0
update: p1 root samples +0x60 (4 pairs)           372    372    372 |      0      0      0 |         0
update: p1 sample frame +0x7c..0xd0               372    372    372 |      0      0      0 |         0
update: p1 window times +0x48                     372    372    372 |      0      0      0 |         0
update: p1 xform +0x1a8                           372    370    372 |    200    198    200 |  2.98e-08
update: p1 xformCopy +0x1e8                       372    372    372 |    234    234    234 |         0
update: pending change +0xc58..0xc90              372    372    372 |     10     10     10 |         0
```
Unexplained in the start path (8 of 12 starts, hero and the guest locators that copy it): the hero's first sync joint matrix. The engine's 0x28da300 call (es_28da300:
t = the window time, the same the host passes; the recorded output is the engine's locator) returns a joint matrix 0.01 to 0.2 m away from `instancePose(instance, t).Joint(sync)`
of the requested class (the first two starts match; later classes do not: 1.0219 against 0.8184 at t = 0.3 for class 0x477872ae). The host's pose for that class at that
time is what the update replays match everywhere else, and no class of the hero's graph reproduces the engine's value; the instance in the engine is not "the requested
class alone" at the first frame (a crossfade, the synced phase window or another instance of layer 0 are candidates). The spec's new `hs_joint` hook dumps the owner
instance record and the output of that call in the starts; record it to decide. The anchor, xform and xformCopy rows follow it. The guest side also depends on the guest class's
variant (above) and, for p1 flags / event pad bytes, on pooled garbage the exe leaves in an unwritten manager image (a zeroed image differs there: begin()'s rows).

Remaining throws of the host layer (each one the take never reached; the 12 starts and 372 updates run without any): ReleaseGraph; PlatformPoint / PlatformDir; a component of
a class outside the synced one and the eight listed as null; anchor modifier components; orientation hint events and the three-participant orientation scoring;
LayerTime / LayerDuration / LayerRate of a layer without an instance; RootDelta without an instance; the hero's root block beyond pair 0 without a BlockFn; the game
virtuals' ground-component calls (0xfaa950 ... 0x3f8490); an owner record or component that is not the host's.
Rerun: `cmake --build build --target syncanim_host_take_test -- -j 6; ulimit -c 0; build/tests/syncanim/syncanim_host_take_test data/recordings data/anim/graph $HOME/Games/MSM2 dev/syncanim-host-1`
(gate: the 12 starts and 372 updates run, the graph-decided rows within 1e-4 in every frame, SamplePose 13 exact, begin() runs).

## Round six: the start path exact (dev/syncanim-host-2, dev/syncanim-host-1)

Take: dev/syncanim-host-2 (2937 frames, the plan and specs of host-1 plus the `hs_joint` hook): 16 sam_start2 (4 hero + guest pairs), 343 usable updates, 25 root pose outputs,
13 recorded 0x28da300 calls inside the starts (owner record 0x440 bytes, registers, the 0x40-byte output). Test: `syncanim_host_take_test` (now with `hs_joint`, `sam_motion2`,
`es_28d3e60` kept; works on both takes: a take without `hs_joint` skips that section).

1. **What the engine's 0x28da300 evaluates at a start: the same instance and time as the host, but over the clip's resident frames.** Facts from the 13 owner records: the call is
   0x28da300 -> 0x28da520 -> 0x28da330, which runs 0x28db610 on the live instance (blob swapped for a stack copy, the clock fields restored afterwards) with dt 0 and the time t
   (clamped to duration - 1e-4) and the pose-command interpreter on the rig; the recorded t equals the host's window time; the owner's duration (+0x400), layer, flags 0x00180000,
   phase 0 and rate 1 equal the host instance's; and **the host instance's identity (FNV of the visited clip keys, +0x3c8) equals the engine's in all 13 calls**, so the same
   clips are visited. The sample differed (1.0219 against 0.8184 at t = 0.3 for class 0x477872ae; 7 of 13 differ) because of the clip data: MSM2 streams a clip's bulk frames in
   when the clip plays (docs/log/claude-qa.md), and a move's first joint sample runs before its clips play, on the resident frames. Sampling the host instance with
   `Graph::InstancePose(..., attached = {})` (no clip's bulk part attached) reproduces **all 13 outputs bit for bit (16 floats each)**. The Graph already had the notion (`attached`);
   what was missing was the host passing it: `SyncedActor::instancePose` is now "bulk frames only for clips the actor has played" (`GraphActor::markPlayed(clip key | instance)`,
   `clearPlayed()`; `HeroActor` takes a `PoseFn` that the caller builds from `GraphSwingAnim::playedClips()`; without it the SwingAnim's all-bulk sample answers). The check is
   `JointCheck`: engine matrix against `HostSyncedAnim::JointMatrix`, 13 of 13 exact; 7 of the 13 differ between the resident and the bulk frames (so the check is not vacuous).
   The first guess (a crossfade, the synced phase window, another layer) was wrong: the t, the layer and the clock are the host's. host-1 has no `hs_joint`; its 12 starts reproduce the
   same way (p0 locators 12 of 12 exact; the rows below).
2. **ReleaseGraph (0x28d3e60) is hosted.** Round five assumed the component's +0x74 bit 9 was always set ("never reached in 18 starts"): in host-2 the engine calls it in 6 of the 16
   starts, all for a guest whose graph was not yet in a move (flags2 bit 3 of its record is the engine's trace, 0x801 at +0x340). It sets graph +4 bit 9 to the flag and flips the
   0x20000000 flag of the instances (the Graph has no such flag). `SyncedActor::graphSynced()` / `setGraphSynced(bool)` carry it (default set; the test clears it for a guest of a
   start in which the recording shows the call); `refresh()` writes the bit into the component image from it; `HostSyncedAnim::ReleaseGraph` implements the function. p1 flags
   +0x340 went from 10 of 16 to 16 of 16 exact.
3. **Where the guest's clip variant is drawn (item 3).** The pick is `0x28f7d90` inside `0x28f70b0` (ResolveClip) from the clip node's resolve `0x28dbef0` (Graph::ClipNode here),
   drawing from the graph's generator (graph runtime +0x410, the instance's +0x3b8 pointer) and the shared variant history; it happens at the Request of the class and again whenever the
   instance's tag fingerprint differs from the node's at a later clock. **HostSyncedAnim never requests and its evaluations draw nothing**: `VariantHistory::observe` counts the picks:
   host-2 10 at Request (the test's graphs), 0 inside begin / Start / update / join / JointMatrix / SamplePose; host-1 2 and 0 (gated: hostOp == 0). The caller's Graph is the single drawer,
   and it must Request before begin (the engine's states request, then Start; begin's tags change the fingerprint, the next clock re-resolves, as in the engine). Do the recorded
   guests' variants come from the draw? **No: none of the guest classes in either take has a random group**: requested with any generator state (600 to 3000 seeds per class) and either
   tag set (the manager's, or the tag list inside the engine's owner record, +0x64 pairs), every class gives one identity. The mismatches are therefore a different clip or duration
   than the hunter graph resolves, not a different roll: host-2 4706 (class 0xce19693f: engine instance duration 1.6333, the hunter graph has 2.2 only; none of the three hunter classes with
   1.6333 reproduces the engine's output either), host-1 4177 / 4586 / 4695 / 5381 (0x72e19e06, same duration 1.9, other clips: engine identity 8c87eee5 against the hunter's 4aa2bb66, which is
   what host-2 shows for the same class), 4217 / 5422 (0xebe8cfbc: engine 2.3333 (identity e07e7978) against 1.9; host-2 has 1.9, identity equal), 5461 (0x9cefff2a: 2.3667 against 2.9;
   host-2 2.9 equal) and 5504 (0x814b3b95: 2.0 against 2.0667). The same class hash resolving to different clips in the two takes points to another enemy type's graph in host-1 (the
   project has only hunter.tsag); unverified: nothing in the dumps names the enemy. So the guest variant cannot be matched from the take, and **no stand-in was added** (a seed search
   was tried and removed: nothing to find). The guest rows that depend on it are listed in the tables.
4. **begin() end to end (item 4).** begin() fills the manager from a zeroed image; the engine's manager is a pool object and the bytes a Start does not write keep the last move's. The
   test therefore runs two chains per recorded hero + guest start (the hero's Start at its frame, every recorded `sam_update` and `sam_motion2` between it and the guest's Start, then the
   guest's Join + Start, all on one running host with no image adopted after the first; actors fed from the recorded hs_comp / hs_ent answers, the hero's clips marked played after its Start):
   - `begin (...)`: `begin(..., joinGuests = false)` from a zero image, then the chain;
   - `chain (...)`: the same chain from the recorded image before the hero's Start (adopt + `Start`), then compared in full after the hero's Start, before the guest's Start (against the
     recorded pre image of the guest's Start) and after the guest's Start (the recorded post image).
   New API: `HostSyncedAnim::join(index)`, `SyncedSetup::joinGuests`, `GraphActor::markPlayed / clearPlayed`, `SyncedActor::graphSynced / setGraphSynced`, `HeroActor` `PoseFn`.
   Fixes found by the chain: the hero's motion calls must be replayed (the rates at +0x338 are written by them; the first chain run had them at 0), the guest's clips are not played before
   its Join (its joint samples read the resident frames; the hero's are bulk once it plays), and the chain slots must not share a `played` set across the two chains (`clearPlayed()`).

Tables (rerun commands below; every number from the test's own output).

**0x28da300 inside the starts** (host-2, 13 calls): exact 13 / 13, max diff 0 (16 floats each).
**SamplePose 0x28d79e0**: host-2 25 of 25 compared outputs exact in both pairs (1 more, the guest of start 4706, has no instance of the recorded duration: item 3); host-1 13 of 15 (the 2 guest outputs of its first start, 0.0442 / 0.0835, and 5 with no instance of the recorded duration: item 3).

**Start through the host** (adopt the pre image, `Start`), frames = recorded Start calls:

| row | host-2 (16) exact | host-1 (12) exact |
|---|---|---|
| anchor, anchor settings, clip events (1e-4: pad bytes), event count, pending change | 16 | 12 |
| p0: clip time / limit, flags, impact / offset, locator0 / 1, root samples, sample frame, window times, xform, xformCopy | 16 each | 12 each |
| p1: flags (was 10 of 16), locator0 / 1, window times, xform, xformCopy, clip time / limit | 16 each | 12 each |
| p1 impact / start offset | 15 (max 0.006 at 4706) | 7 (within 1e-4: 12; max 3.8e-5) |
| p1 root samples, sample frame | 15 (max 1.07 at 4706) | 5 (within 1e-4: 8; max 0.188) |

The 4 p1 rows that are not exact are the guest-variant starts of item 3 (the engine's guest instance is another clip or duration than the hunter graph resolves): host-2 4706 (1 start);
host-1 4177, 4217, 4586, 5422 / 5436 (the guest's own Start), 5461 and 5504. Nothing else in the start table is off.

**begin() chain** (4 hero + guest starts of host-2; host-1: 2, of which 1 has the guest-variant rows), the whole 0xcb0 image after the guest's Start, `chain (guest Start)`:
every row exact in 4 / 4 (anchor, anchor settings, pending change, both participants' window times, locators, xform, xformCopy, clip time / limit / rates, flags, impact offsets,
root samples, sample frames); the clip events (+0xa1c) are exact in the 12-byte entries and differ only in the pad bytes (exact 0 of 4, within 1e-4 4 of 4). After the hero's Start
(`chain (hero Start)`) and before the guest's Start (`chain (before guest Start)`, 69 intermediate updates `chain (updates)` each compared with the engine's post image): the same, 4 / 4.
The `begin (...)` chain from a zero image: every row exact except the pooled-garbage rows (anchor +0xc08: 0 of 4 exact, max 1; xformCopy of both participants; pending change; the clip
event padding): the hero's Start does not write them and the engine's pooled image holds the last move's. host-1: `chain (guest Start)` exact in 1 of 2 starts; the other differs only
in the guest's impact / root samples (<= 1.4e-5 on the impact offset: the guest variant).
**Updates** (343 of 343 usable in host-2, 372 of 372 in host-1; the hero side also through `HeroActor`): the gated rows (locators, clip times, anchor, p0 xformCopy) within 1e-4 in every
frame, the whole image equal in 339 / 343 and 370 / 372 (the others: p1 xform by 3e-8); `syncanim_host_sync_test` (4965 updates of the round-four takes) unchanged: PASS, 3514 whole-image equal.

Remaining throws of the host layer (each one the takes never reach): PlatformPoint / PlatformDir; a component of a class outside the synced one and the eight listed as null; anchor
modifier components; orientation hint events and the three-participant orientation scoring; LayerTime / LayerDuration / LayerRate of a layer without an instance; RootDelta without an
instance; the hero's root block beyond pair 0 without a BlockFn; the game virtuals' ground-component calls (0xfaa950 ... 0x3f8490); an owner record or component that is not the host's;
`join` of participant 0 or beyond the members. (ReleaseGraph left the list.) 111 of 343 updates in host-2 (85 of 372 in host-1) have no hs_comp dump for a participant (the test counts them as
"no component dump"; the generic actor keeps its previous flags and roots there).

Rerun: `cmake --build build --target syncanim_host_take_test syncanim_host_sync_test -- -j 6; ulimit -c 0;`
`build/tests/syncanim/syncanim_host_take_test data/recordings data/anim/graph $HOME/Games/MSM2 dev/syncanim-host-2` (and `dev/syncanim-host-1`; both PASS: the gate is every start row the port decides
exact, the 13 joint matrices exact, the chain's guest-Start rows exact, the updates within 1e-4, 0 variant picks inside host operations; ctest `syncanim_host_take_test` runs host-1),
`build/tests/syncanim/syncanim_host_sync_test data/recordings data/anim/graph $HOME/Games/MSM2 dev/syncanim-env-1 dev/enemyreact-2 dev/enemyreact-5 dev/enemyreact-6`.

### Lead review of round six (2026-10-11)
Reran `syncanim_host_take_test` on dev/syncanim-host-2 and host-1: PASS both. Mutants: GraphActor::instancePose always
on bulk frames -> FAIL; join() without the guest's Start -> FAIL; HostSyncedAnim::ReleaseGraph doing nothing -> PASS:
its write of component +0x74 and setGraphSynced are not gated (the test sets the flag from the take and the manager's
own record flag is written by the ported code). Open: a check that reads the flag back across two starts.


## Round seven: the manager's creation, and the hosted melee on the real manager

Wall-clock: reading and decompiling about 25 min, the port and its oracle about 20 min, the oracle's mutants 91 builds in about 12 min, the host and the test about 40 min.

### What the lead saw in the takes was not a missing function
The anchor settings are the Prius' fields, copied by the component's creation 0x369c1d0 (called by the game component's vf0 0x16ec130): `+0xba4 = +0xbb4 = prius +0x20`, `+0xba8 = +0xbb8 = prius +0x24`, `+0xbbc = prius +0x28`,
`+0xbc0 = prius +0x2c`, `+0xc50 = prius +0x34` (a float, -1.0 default), flags bit 0 = prius +0x30, bit 2 = prius +0x38 (default 1; vf25 clears it with move bit 21), bit 4 set, bit 3 clear, `+0xc48 = 1`, `+0xc4c = 1`.
The (1, 2) / (1, 4) / (3, 5) series came from different hero state classes: the recorded `syn_enter` calls are HeroStateMeleeSynced (vtable 0x54499f0: Prius kind 1, mode 2 = the state's f464, f460), the `sam_add` calls
at (1, 4) are HeroStateMeleeIntoCollision (0x5449758), and (3, 5) with +0xbbc 1 is HeroStateMeleeTweakSync (0x544b390), whose Prius dump at the AddGuest holds (1, 2) because that state writes kind, mode and project
itself afterwards (and IntoCollision / TweakSync set the anchor themselves). Nothing between the descriptor and the Start changes the settings of HeroStateMeleeSynced's manager; the later changes of kind / mode during a move are the
pending anchor change the Start's ClipRanges queued from the clip's SetAnchorType event (ported) and, for events that fire during play, the handler 0x36a0cf0 the creation registers (ported here, see below).

### Ported (port/syncanim/init.cpp; oracle tests/syncanim/init_oracle.cpp)
| function | RVA | oracle | mutants |
|---|---|---|---|
| AddParticipant (a record from an entity id, kind, clip class, sub-location) | 0x369cfd0 | syncanim_init_oracle, 111,000 cases | 91 of 91 over the file |
| InitManager (the settings from the Prius, the anchor at the owner's matrix, identity sync cache, participants, the anchor handler registration) | 0x369c1d0 | 111,000 | |
| GameInit (SyncedAnimManagerGame vf0: c94, ca0, InitManager, the participant / ground handler registrations) | 0x16ec130 | 111,000 | |
| SetActionF34 | 0x16ed1a0 | 111,000 | |
| GuestFlags | 0x16ed4f0 | 111,000 | |
| Detach | 0x16ed1b0 | 111,000 | |
| OnAnchorEvent | 0x36a0cf0 | 111,000 | |
| OnGroundOnEvent / OnGroundOffEvent | 0x16ed460 / 0x16ed4a0 | 111,000 each | |

1,000,000 cases, 3,000,000 checks (manager, objects, call log), 0 mismatches, 5 s. 91 mutants (data/scratch/claude-syncanim/mut_init.txt: operand and field swaps, dropped stores, wrong flags and widths, wrong guest-entry fields, dropped
conditions): 91 caught. Oracle notes: the exe's 0x29ba730 (the owner's participant id) is patched by the swing oracle's library with a stub; sam_fixture.h patches it back with the leaf's own disassembly (no log). New Env calls:
GuestEntry 0x38d0c80, LocationJoint 0x2afa600, AddHandler 0x29b9ef0, EventIgnored 0x32582c0. New field: the manager's own handle at +0x1c (GuestFlags writes it into the ground component). The exe faults when a fourth participant is added
(a null record); the port returns, the oracle never reaches it. Not ported: the participant handler 0x16ed3b0 (it adds a component of ClassInfo 0xb87db70).
The Prius' defaults (the constructor 0x1c6c9e0 -> 0x38d0e10: kind 1, mode 2, +0x28 1, +0x2c 0, +0x30 1, +0x34 -1.0f, +0x38 1, +0x48 3) are code constants of the exe, not install config: `PriusDefaults`.

### Replay (tests/syncanim/init_replay.cpp, target syncanim_init_replay, ctest)
Every recorded hero Start (the pre image of a `sam_start2` whose participant 0 has not started) of dev/syncanim-host-2 (12) and dev/syncanim-host-1 (10): the Prius from the first AddGuest's raw dump (+ the AddGuest arguments of the move as the guest
list) or, for a move without guests, from the `syn_vf25` state the way vf25 builds it; GameInit on a zeroed manager; the settings, participants, flags, locator2, local point, clip time / limit / rates, the anchor (HeroStateMeleeSynced only) and the
identity cache against the recorded image. 22 Starts (5 HeroStateMeleeSynced, 17 of other states), 9,452 bytes, 0 mismatches; the 5 Priuses are also checked against the state's f460 / f464 / f46c / f468 / animClass. What is circular and says so:
the entities' component handles and the move's damage mode (+0x2c) of the guest-less moves come from the recorded image; the engine's pooled bytes are not compared. A mutant run of the replay (36 of init.cpp's mutants): 28 caught; the survivors are
what the recordings never exercise (a zeroed pool, three participants, the flags width). The replay proves the composition on the recorded path; exactness is the oracle's.

### Host (B): gta/plugin/src/msm2host
- `HostSyncedAnim::create(members, SyncedDescriptor, tags)`: MSM2's vf25 order: a zeroed 0xcb0 manager, GameInit from a Prius image (PriusDefaults + the descriptor), `SetActionF34`, AddTag for each tag, the hero's Start. Also
  `guestFlags`, `detach`. The synced component image now carries its handle (+0x1c = participant index + 1); the component class 0xc22e2c0 answers null like the others. `ProxyActor` (moved out of syncedthrow.cpp, which uses it too).
- `MeleeManager` (melee_manager.{h,cpp}): `create` (the targets' peds from the WAM handles, each guest's preview from HostEnemies, the 8 linked tags `0xfb9900` takes from the hero graph's tag values, the Prius' fields from
  `ManagerDesc`), `frame` (joins, update, placement), `motion`, `aligned`, `guest4`, `release`, `guestFlags`, `detach`, `finisher`, `end`.
- `HostMeleeSynced`: AddManager, ManagerMotion (= motion 0x369f210), ManagerAligned (= WindowOpen 0x36a1040), ManagerGuest4 (= Allows(guest, 4)), ManagerRelease (= MarkPendingJoin), ManagerGuestFlags / ManagerDetach (the two game-class
  calls), ManagerFinisher (= Release of the hero), RemoveManager / ReleaseComp (= `end`), `step` runs the manager's tick before the state's batches. The hero graph's participant tag the old AddManager set by hand is now HostPick's own.
  `MeleeGuests::anchor` and `HostEnemies::anchor` are deleted (nothing calls them).
- `HostEnemies`: `syncPreview` (a private graph with its own VariantHistory playing the guest class; the bot stays Waiting, nothing shown), `syncRefresh` (the ped's matrix on the preview), `syncJoin` (once the bot's synced reaction
  started: the bot's own GraphActor, the bot is *driven*), `syncDriven`, `syncPreviewEnd`; `syncPlace` places a driven Synced bot; the Synced phase uses the manager's placed transform instead of the anchor formula while driven. The react graph's
  logic (the synced node's OnRelease / OnDone follow-ups) is untouched.
Order of one hosted melee move, MSM2's: begin(): RemoveManager (the old manager ends), vf22..vf24, vf25: AnimRequest(hero class), AddManager = preview of each guest, `create` (AddGuest, GameInit, f34, tag link, hero Start with its Update(0)), Vf27: MeleeStart ->
moveStart (the peds take the packet; they stay Waiting until the impact); then every frame step(): the manager's tick (a guest whose reaction started: `syncJoin`, `join` = Join + Start; `update(dt)`; `syncPlace` of every driven guest), batch A
(Vf32: ManagerAligned / ManagerGuest4; Vf30: ManagerMotion), batch B, C; the clip's gravity events call the state's ManagerGuestFlags / ManagerDetach; exit(): ReleaseComp = `end`.
STAND-INs (also in melee.h): the guest's preview graph (its variant is not the bot's), the tag link takes the hero graph's values, FaceTarget has no synced anim (0x369ffe0 not ported), no anchor modifier / ground components, no delivery of events to the manager's
handlers, ManagerFinisher is wired but the finisher event 0xba4d980 is not delivered to the state either.
GUESSES: (a) on a state exit the guests' graphs are not Released (the clip rate is not reset): the bot's follow-up request starts a new instance; (b) the participant ids are the hero 1 and the guest's GTA ped handle (the throw's convention); (c) the update runs at the
start of step() (after the graph advance, as the throw's): MSM2 runs it before the hero's update; the take replays cannot tell.

### Offline evidence (C): tests/host/melee_manager_host.cpp (ctest melee_manager_host)
MeleeManager over HostEnemies, a fake world and Peter's hero graph (GraphSwingAnim), the recorded move of dev/syncanim-host-2 frame 4706 (hero class 0x017bc414, guest class 0xce19693f, Prius kind 1 mode 2): 16 checks: the participants and their classes,
the anchor settings, the hero started and the guest not, the eight tags on the manager, the ped untouched by the preview, then 150 frames: the hero's motion is the manager's record every frame, no jump (largest step 0.047 m), the hero ends the move
1.3 m from the ped; the ped joined at frame 16 when its synced reaction started, the guest started at the join, and in 114 driven frames the transform the world holds for the ped equals the guest record's xformCopy bit for bit. Mutants of melee_manager.cpp
against it: 7 of 7 caught (no placement, no join Start, no motion, no update, no preview, no tag link, wrong Prius). What it does not run: HostMeleeSynced / HostWam (the move is a default one: the react graph picks its default reaction), no GTA.
`MeleeGuests::anchor` does not exist any more: any call to it fails to compile.

### Rerun
`ulimit -c 0; tools/configure.sh "$PWD"; cmake --build build --target syncanim_init_oracle syncanim_init_replay melee_manager_host syncanim_host_take_test -- -j 6`
`build/tests/syncanim/syncanim_init_oracle data/recordings tests/testset.txt 1000000`
`build/tests/syncanim/syncanim_init_replay data/recordings dev/syncanim-host-2 dev/syncanim-host-1`
`build/tests/host/melee_manager_host data/anim/graph $HOME/Games/MSM2 data/gta/tuning/react_hunter.twam [-v]`
Regression runs this round: participants oracle 1M, game oracle 7M, anchor solve oracle 1M, syncanim_host_take_test (host-1 and host-2), enemy_host, finisher_press_host, swingkick_host_testset: all PASS.

### Lead review of round seven, and the melee live on the manager (2026-10-11)
Rebased on main after the finisher's merge (one conflict in melee.cpp: the stand-in's alignment, which this round
deletes, had taken the finisher's join time; the manager code stays, HostMeleeSynced::joinTime still feeds
EnemyHero::impact). Reran syncanim_init_oracle (1M cases, 3,000,000 checks, 0 mismatches), syncanim_init_replay on
dev/syncanim-host-2 and -1 (671 checks, 0), melee_manager_host, syncanim_host_take_test on both takes, enemy_host,
finisher_press_host: PASS. Three mutants of my own, each caught by the oracle and by the replay: the host index 0 for
1 (66,835 / 22 mismatches), the mode taken from the requested kind (62,425 / 20), the participant's kind off by one
(100,128 / 44).
Live in GTA, the plugin built from this branch:
- melee-mgr-20261011-*: `combat_check.py --peds 2 --presses 4`: `idle:29 melee_synced:315 idle:173`, both peds dead
  (2.31 s, 3.34 s), no fatal. Sheet looked at: Trevor kicks the first ped, which reels back in its reaction, turns,
  strikes the second and leaps at it; the strikes meet the peds.
- finisher-mgr-20261011-*: Y+B with full bars: `idle:42 melee_synced:209 idle:97`, the ped dead at 3.84 s, no fatal.
  Sheet looked at: he walks in, takes hold, somersaults over the ped's head and comes down on its back.
Not checked live: a target that is no ped, a third participant, air melee into a target, a long move with a second
anchor change (the handler is ported, not wired: NOT DONE 2).

## Round eight: the finisher's placement (2026-10-11, branch claude-syncanim, offline)

Wall-clock: reading and take extraction about 1 h, probe programs and the cause 2 h, the test and the event wiring 1 h. No game, no harness, no new take.

### What was wrong (numbers from dev/finisher-feel-3: Kill_v23 at record frame 9410, Kill_v13 at 7718; heights above the hero's start)
1. **The finisher actions' HeroStateType stand-in (wam.cpp) was zeroed, so the manager was built with anchor kind 0, mode 0.** The class's own default image (exe constructor and SetDefaults, run by `tests/wam/type_defaults` on WAMHeroStateType_Synced, 216 bytes) is zero except AnchorPosType +0xa0 = 1, AnchorRotType +0xa4 = 2 and SnapOnImpactFrames +0xad = 1. MSM2's two finishers in dev/finisher-feel-4 (`cc_solve` images: Kill_Air_To_Ground_v1 at 6541, WAM_NonKill_1 at 8212) are built with request (1, 2), flags bit 0 set, c94 1; project 1 for the one that starts in the air (heightAbove > 0.2), 0 for the ground one. Kind 0 / mode 0 anchors the move on the hero: the target is carried ahead of him (Kill_v23 target at frame 24: 1.83 m from MSM2's, 0.34 m with kind 1 / mode 2) and the hero walks straight ahead instead of to the target. Fixed: the stand-in sets the three fields (`de76e9b9a`).
2. **The kick-height deficit follows from 1.** Hero height at frames 54 / 60 / 66: MSM2 1.12 / 1.42 / 1.74, live 0.47 / 0.78 / 1.10. Mechanism, found by running the real mover (`HostMover`, hero_mover.tmv, flat floor) under the manager: until the gravity-off event (clip 0.80 s, frame 48) the mover has flags 0x80000 and eases the hero to the ground (MSM2: 0.02 / 0.10 / 0.10 m at frames 42 / 45 / 48 against the clip's 0.14 / 0.41 / 0.69; the host mover reproduces 0.10). The vertical part of the manager's Motion is relative while project is 0, so the lost height is not recovered by the pose. What brings MSM2's hero to the clip's height within five frames is the game manager's height blend, vf10 = `OnParticipant` 0x16ec2b0: GuestFlags (from the gravity event, only when the state's project bit is clear) sets c9c, and it then moves the hero participant's placed y by up to |participant offset y| at 2.5 m/s plus the participants' differences. It returns at once when `reqKind == 0`. With kind 0 it never ran live; the hero stayed at "clip minus the mover's pull" (0.59 m, constant over frames 52 .. 108 in `fin-sync-20261011-190403`). With kind 1: 1.117 / 1.424 / 1.732 at 54 / 60 / 66 and within 0.008 m of the take over frames 51 .. 69. The mover's vyLimit and FloorClamp (0x145a970) are not involved (FloorClamp only limits downward moves; vyLimit is 0 once flags 0x20 is set).
3. **The anchor kind / mode "changes during the move" are the solve's own rewrites, not events.** In the 558 `cc_solve` images of feel-4 the request (+0xba4 / +0xba8) stays (1, 2) while kind / mode go (1,2) -> (1,1) -> (0,0) (the direction-under-0.05 fallback of 0x36a25d0, ported and replayed 558 of 558 in round nine). Of the install's 184 kill, multi-kill and finisher hero classes only 7 carry a SyncedAnimSetAnchorTypeEvent (MultiKill_2RL_v1 at 0.00 s, MultiKill_2RL_v2 0.51, MultiKill_2FF_v1 and WAM_MultiKill_2F_Kick_MJTest 0.57, Stealth_Kill_Beast_v1 and Stealth_Kill_Front_Beast_v1 0.02, WAM_Kill_Phin_Miles_01 2.10); none of Peter's one-target kills has one (Kill_v23's hero clip: gravity off 0.80, gravity on 1.895, nothing else).
4. **Latent bug found on the way: the payload's enum fields are crcs of the enumerator names** (e.g. AnchorRotType kGuestToGuest2D = 0x70365eb4 and kHost for AnchorPosType), and `HostSyncedAnim::EventBegin` put the raw word in the event object where the engine has the enumerator's value. Every Start of those seven moves with an event at t <= 0.05 s queued kind / mode garbage. Decoded now (AnchorPosType 91b33164, AnchorRotType b40cfc5d, Participant 19aa8603; tables from data/re/enums.tsv; an unknown word stays the value).

### Wired (host)
`HostSyncedAnim::anchorEvent` (0x36a0cf0 OnAnchorEvent, ported and oracled in round seven: 111,000 cases) <- `MeleeManager::anchorEvent` <- `HostMeleeSynced::anchorEvent` (the blend-out rule as the gravity events) <- `Ported::deliverEvents` for type 0xc5c71e93 while in MeleeSynced. Delivered one frame after the advance like the gravity events; the time in MSM2 is not known (no take has such a move). The two game-component handlers 0x16ed460 / 0x16ed4a0 (ground on / off) are still not delivered: their event types are unidentified.

### Tests (all through tools/capped.sh, ulimit -c 0)
- `melee_manager_host` (ctest, now takes hero_mover.tmv as 4th argument): 63 checks PASS. New: Kill_v23 on the mover from the take's poses: hero 1.117 / 1.424 / 1.732 m at 54 / 60 / 66 (take 1.12 / 1.42 / 1.74, tolerance 7 cm); within 0.008 m at every row of frames 51 .. 69; 0.102 m at frames 45 .. 48 (take 0.10); hero-to-target distance within 0.226 m of the take at every row from frame 12; target 0.34 m from the take's at frame 24 against 1.83 m with kind 0 / mode 0. Kill_v13 (target = the third enemy of the take's list, 1.4 m on the hero's left, NOT the nearest at the first frame: the lead's "0.84 m minimum" followed a bystander): hero and target within 0.18 m of the take's world positions at every row of frames 18 .. 120, distance within 0.15 m, closest approach 0.07 m (take 0.06: MSM2's pair also ends together), old kind 0 / mode 0 up to 1.70 m off. Anchor events: MultiKill_2RL_v1's event at 0.00 s gives request (0, 7); MultiKill_2RL_v2's 0.51 s event is queued and applied (mode 7).
- `finisher_press_host`: PASS, new check of the stand-in's +0xa0 / +0xa4 / +0xad. `syncanim_host_take_test` on dev/syncanim-host-1 and -2: PASS.
- Mutants of my own: stand-in +0xa4 2 -> 0 caught by finisher_press_host; `MeleeManager::anchorEvent` made a no-op caught by melee_manager_host (2 checks). No new exe oracle this round: no new MSM2 function was ported (OnAnchorEvent's oracle is round seven's).

### What is NOT reproduced, and why (in order of effect)
1. **Kill_v23 after frame ~70.** The take's hero stays at 1.40 m for frames 78 .. 97 (clip: 1.80) and the target peaks at 1.43 m (clip 1.75); the hero then follows the clip 0.3 m low to the landing (-0.13 m); the target's rise is also about 3 frames late and 0.22 .. 0.37 m low. The host on a flat open floor reaches 1.72 and 1.75; the check is limited to frames <= 69 and the deviation (up to 0.58 m) is printed. Cause NOT established. Most likely the scene (a ceiling or wall: the pair also slid 1.9 m where the open floor carries it 3 m; the world path of Kill_v23 is therefore not compared) combined with the guest's own mover, which MSM2 runs on the target (the host places the ped exactly at xformCopy and the manager sees no lag; vf10 lowers the hero by the target's lag, which is why the hero is lowered too). Test: a take of Kill_v23 on open ground with `cc_solve` (36a25d0 pre/post mgr 0xcb0) plus `sam_motion` and `nav_hero`/`wt_upd`, and the target's mover. A ped-pull of 0.25 m applied only to the printed output matched the take's ped height within 0.1 m but cannot be fed back (the bot owns its transform): a hypothesis, not evidence.
2. The hero's facing in the test is instant (the state turns him through the mover at a rate; MSM2: 62 degrees in 12 frames for Kill_v13); the host's moverFacing is not in this test.
3. Not run in a game; the live check is Y+B on Kill_v23 and Kill_v13 (feet on the chest at frames 54 .. 66, target at his feet at frames 20 .. 45).
4. Not done: the guest's own mover; the two ground handlers; the live order/time of the anchor events; `HostWam`'s other HeroStateType-less actions (Stealth*, BackAttack, ... are not given a stand-in at all).

## Lead review of round eight (2026-10-11)
Taken into claude-phase1 by cherry-pick (de76e9b9a, bd07393f2, c91a0104a) on main 1d5620ca6. Through tools/capped.sh:
melee_manager_host PASS (Kill_v23 on the mover: 1.116820 / 1.423704 / 1.732298 m at frames 54 / 60 / 66, within
0.0077 m of the take over frames 51 .. 69), finisher_press_host PASS, enemy_host PASS.
Live (plugin from that tree, clean plaza, session fin-kick-20261011-193934, Kill_v23): the hero's height from
combat.csv 1.11 / 1.41 / 1.72 m at frames 54 / 60 / 66 (take 1.12 / 1.42 / 1.74; before the fix 0.47 / 0.78 / 1.10);
hero / ped 1.72 / 1.74 at frame 96 and 1.40 / 1.40 at 108, 0.08 m apart at 114 (take 0.12), on the ground 0.26 m apart
at 126. Sheets of the side by side looked at (18 frames at 10 a second from 0.9 s, 11 frames of the rest): Trevor
flips up over the ped's head height, his feet meet the ped's chest, they go down together, the camera keeps him in
view to the end of the blend back. The ped died, no fatal. Three other moves of the run (Kill_v13, v11, v17) ended
with the ped dead and no fatal; their placement was not measured.
Delivered as 03_finisher_kill_v23_sbs_v4.mp4. Open as the worker lists: the take's pair 0.3 .. 0.4 m lower after
frame 70 (unexplained), the hero's turn rate, the ground-on / ground-off handlers.
