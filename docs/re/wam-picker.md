# WAM attack picker port (claude-wam-picker, 10-06)

Owner: claude-wam-picker, worktree data/worktrees/claude-wam-picker (branch claude-wam-picker, on claude-wam).
Parent: claude-wam ([wam.md](wam.md): the graph VM). Target side: [wam-targets.md](wam-targets.md), user side:
[wam-user.md](wam-user.md). Scratch: data/scratch/claude-wam-picker (take/ specs and run scripts, analysis scripts).

Port: port/include/msm2/wam_picker.h, port/wam/picker.cpp (picker), port/wam/moves.cpp (pool, variety, move, candidates),
the AttackTiming node 0xfd7350 in port/wam/nodes.cpp, three HeroButtonCache queries in port/input/buttons.cpp.
Tests: tests/wam/picker_oracle.cpp (exe oracle, modes), tests/wam/picker_replay.cpp (replay, picker_sessions.txt).

## Objects and layouts

- `WAM::WAMGraphAttackPicker` (ClassInfo 0xb216b50, registration 0x10ee10, ctor 0xfc6590): **0x7a0 bytes** (the
  ClassInfo's size; the 0x350 the earlier dumps took ends inside the move filters). `state::WamPicker` names every field
  the port touches: +0x10 actor, +0x48 cache, component handles +0x50 (HeroWAMTargetPicker) / +0x54 (swing point
  hunter) / +0x58 (graph instance manager) / +0x5c (lock-on component) / +0x60, +0x64 target, +0x68 / +0x6c / +0x74 /
  +0x78 move handles (current, last started, previous, combo-tag move), +0x7c stick, +0x88 stick amount, +0x8c aim,
  +0xa0 / +0xa8 / +0xb0 start time, actor clock, combo time, +0xb8 transition window, +0xe8 query flags, +0xec result
  tag, +0xf0 flags, +0xf4 / +0xf8 aim record words, nine input slots +0x100 (0x38: action hash, taken, down, held, linked
  slot +0x24, input id +0x2c, flags +0x30: bit 0 hold slot, bit 1 latched, bit 2 restart), lock-on entry +0x2f8
  ({move, from, to, time, follow}), buffered action +0x310 slot / +0x314 kind / +0x318 time / +0x320 buffered /
  +0x321 lock window / +0x322 forced, saved copy +0x328, started kind +0x340, eight move filters +0x348 (0x88: name
  +0x2c, mode +0x30, tag count +0x60, tags +0x78, allow +0x80, active +0x84), count +0x788.
- Query result `WamQuery` (0x90): move, time (-1 now), tag, targets + count +0x0c, target record copy +0x18..+0x7f,
  flags +0x80, the target pick's +0x24 answer +0x84.
- Move `WamMove` (0x1c0): +0x00 HeroPointerCache handle, +0x04 hero, +0x08 handle, +0x0c its graph instance's handle,
  +0x10 the 0x50-byte query block, +0x60 targets, +0x70 def id, +0x78 holders, +0x80 action runtime node, +0x90 the
  action def image (graph snapshot), +0x98 the picked WAMAnimVarietyPlug, +0xa8 weight, +0xac kind, tag masks +0xb0
  (target tags) / +0xb8 (hero tags) / +0xc0 / +0xc8 (combo tags), +0xd0 selector mask, combo depth / name +0xd8,
  callback +0xe8..+0xff, perch +0x108..+0x137, anim request +0x138, flags +0x1b8.
- `WAMGraphSystem` (global 0x1499c9ba0, ctor 0xfd93e0): `WamSystem` keeps the pool (256 moves, handle = generation << 8 |
  slot, cursor +0x1d010), the random words +0x1d060 / +0x1d064, the variety cooldown map +0x1d068 (MSM2's linear
  probing map 0x3093b20 / 0x3093350, 512 slots, key = anim crc, value = game time 0xc10e6e0 of the last start) and the
  two variety categories +0x1d098 (rings of the last ids, sizes 1 and 3, cooldowns 300 s and 60 s). Not MSM2's byte
  layout (the oracle converts).

Stack leftovers the original carries into its outputs (the port writes 0; tests take the original's bytes there): the
query block +0x29..+0x2b, +0x3c..+0x3f, +0x49..+0x4f (move +0x39.., +0x4c.., +0x59..), 0xfbdc20's move +0x104, the
aim record +0x14 bits 4..7 and +0x15..+0x17 (target record +0x1ac..+0x1af), the variety pick's +0x04..+0x07 and
+0x1d..+0x1f, the lock-on request sections' +0x05..+0x07.

## Functions ported

Update 0xfcb280 (slots, the 0x9d43c80f / kind 4 / 5 / 6 cancels, the target records through 0xfbec00, the swing hunter
aim via hunter::AimPoint 0xf3d860, flag bit 3 from 0x83646ce7), 0xfc9d30, 0xfc9d50, 0xfc6450, 0xfca4b0, 0xfc67c0.
Query 0xfc7740, pick 0xfc7b30, candidates 0xfc6bc0 with MSM2's qsort 0x307f6a0 (Bentley-McIlroy; 0x3080580 / 0xfc5360
by priority +0xbc; ties keep MSM2's order), graph runs 0xfca810 (incl. the multi-target pass), graph ids 0xfc9600,
follow-ups 0xfc6f40 (its loop over the context's +0x11c graphs throws: the graph runtime's insert graphs are not
ported), the KillingBlow / NextAction runs 0xfccb10 / 0xfccb80 (Instance::Run from that signal), validation 0xfc6100 with
0xfbd980 / 0xfbdbf0, result 0xfc68a0 with 0xfc9d90, follow-up move 0xfc8c70. Moves: 0xfbdc20 with the tag masks
0xfd6cb0 / 0xfd6b50, the variety pick 0xfdb4d0 / 0xfda640, pool 0xfda130 / 0xfbd5d0 / 0xfbe2c0 / 0xfbe290 / 0xfbe260,
0xfbe010 (0xfdba60 on the global). Start 0xfca200 with the lock-on entry 0xfc5e30, the AttackTiming run 0xfcca00 and
its node WAMAttackTimingNode 0xfd7350, the lock-on request 0xfc5a00, tags 0xfc57a0 / 0xfca5c0, 0xfab200.
HeroButtonCache 0x10563c0 (down time), 0x10560e0 (hold time), 0x1056680 (pending press, input held).

Notes from the code:
- Many compares are NaN-sensitive as the instructions take them (jb / ja / ucomiss): ported per site from the
  disassembly (0xfcb280, 0xfc68a0, 0xfc5e30, 0xfda640, 0xfd7350, 0xfc5a00); the oracles' random states include NaN.
- 0xf31670 takes the actor's low 32 bits (`mov ecx, [rdi+0x10]`); it is an engine call (StickAdjust).
- Move +0x0c is not the graph id: [[0x2bbed00(node)]+8]+8, the instance's handle (0x500011 in dev/wampick-1).
- An unconnected HeroTags / TargetTags element reads its own plug value (element 0x28 bytes, value +0x18); the graph
  runtime's private signal for an unconnected array element points at def + member + 0x18 instead (parent's
  graph.cpp: wrong for array elements; HasComboTag skips unconnected ones, so only 0xfd6cb0 / 0xfd6b50 saw it).
- 0xfcca00 runs the action's AttackTiming output with the timing context in the data object's +0xb8 / +0xc0; the
  Instance API has no slot for it, so the port runs it as Run with an `AttackTimingRun` in the context bytes (the only
  handler on those signals is 0xfd7350). Peter's graph connects 29 actions (ComboAir1-3, ComboEnderAir,
  ComboGround1-3, AirKillingBlow, BackAttack, CarryUp, ...); SwingKick and KnockUp have none.
- 0xfdba60 draws Xorshift128 (0x307ec20) twice after each start: the host draws them with its Xorshift128 state; the
  replay feeds the words of the next recorded system state.

## Engine interface (WamPickerEngine : wam::World)

Globals as fields (now 0xc10e6f8, gameTime 0xc10e6e0, rate 0xc10e6a0, dt 0xc10e6e8, holdLimit 0x99c9b84, facingLimit
0x99c9b90, forcedVariety 0xba9ba1c, noAttackTiming 0xb216100, gameMode 0x9efc0e4, recordsOff 0xba9d9b0); one virtual
per MSM2 call, see the header. Who answers in the GTA host:
- target side (port/wamtarget, msm2/wam_target.h): TargetPickerUpdate 0xfb7c80, TargetPickerPost 0xfada70,
  TargetPick 0xfc8320, TargetContext 0xfc97e0, TargetList1-3 0xfb2930 / 0xfb3600 / 0xfb31c0, TargetPickerComponent
  (its bytes), TargetRecord190 0xfbe9c0, TargetGraph 0xfddd50, TargetReachable, MoveTargetCallback, WamTargetOf,
  LockComponent / LockComponentUpdate 0xfab2f0;
- user side (port/wamuser, msm2/wam_user.h): UserContext 0xfc9460, UserState 0xfb94e0, UserFba430 / UserFba480,
  UserGraph 0xfb9cb0, UserKillingBlow 0xfbcc30, ComboTagsAdd / Remove 0xfc30f0 / 0xfc37c0 (and the target's),
  AbilityLocked (HeroAbilityLock vf14 0x33cf2b0);
- host: buttons, stick, input window, anim time / params / requests / configs, actors, hero matrix / position, the
  swing hunter and its engine, graph instances, Random (Xorshift128), the remaining component reads.

## What MSM2 picks (dev/wampick-2, testset swing_kick pad, no enemies)

2183 queries, 582 graph runs, 524 moves built, 473 queries returned a move, 14 started (11 of them through the
AttackTiming graph and a lock-on request). Moves built: KnockUp (ground X hold, 461), SwingKick (air X hold, 52),
ComboGround1 (ground X press, 9), ComboAir1 (air X press, 2). (dev/wampick-1, the same pad: 287 / 78 / 6 / 4; the pad's
holds start as the hero lands, so most holds pick on the ground.) Graph paths (node indices of
data/gta/tuning/wam_peter.twam):
- X press (buffered kind 1): StartSelection 206 -> HeroMacroAttackType 230 (query +0x18 = 0: its first output) ->
  ButtonType 304 (kind 1: output 0) -> HeroLocationType 229. In the air (kInAir) -> TargetLocationType 30 (NoTarget)
  -> OrSignal 194 -> CheckNamedInsert 353 (no insert graph: Continue) -> ComboDepth 19 (depth 0) -> Action 93
  **ComboAir1** (Combo_Air_1). On the ground -> TargetLocationType 29 -> HasComboTag 337 / 336 / 321 (none) ->
  CheckNamedInsert 352 -> CompareFloats 315 (TargetDistanceXZ 308) -> CollisionFeature 1 -> ComboDepth 20 -> Action 69
  **ComboGround1**.
- X hold (buffered kind 3: a hold slot fires once held for holdLimit 0.26667 s): ButtonType 304 output 1 ->
  HeroLocationType 226. In the air -> CheckBool 361 (Bool from BooleanOut 300: false) -> OrSignal 183 -> Action 53
  **SwingKick**; on the ground -> CheckBool 360 (false) -> OrSignal 188 -> Action 65 **KnockUp** (KnockUp_Attack);
  near ground (kNearGround) and other locations: no output, no move.
Every query while a move plays first tries the move's NextAction graph (0xfc8c70); with none connected (ComboAir1)
the pick runs again. ComboAir1 / ComboGround1 starts run their AttackTiming graph (timings by the anim parameter
0xe69327f1: no target, 0) and request the anim with lock-on sections (0xfc5a00); SwingKick / KnockUp starts play the
variety's anim (0x3b5ec0).

## Tests

- wam_picker_oracle (Spider-Man2.exe at 0x140000000, every engine call a stub into the same scripted engine; the
  graph through the port's runtime; modes update, small, qsort, candidates, variety, result, timing, pick, query, next,
  start): 0 mismatches each. Mutants (data/scratch/claude-wam-picker/mutants*.sh): 10 of 12 caught; survivors: the
  leading-priority break of 0xfc6bc0 (no run of Peter's graph, random or recorded, yields two candidates: every
  recorded run has 0 or 1), the AttackTiming weight clamp (unreachable: below <= t <= above keeps it in [0, 1]).
- wam_picker_replay on dev/wampick-2 (spec data/scratch/claude-wam-picker/take/wampick2.spec: the parents 0xfcb280 /
  0xfc7740 / 0xfca200 with the picker (0x7a0), button cache, globals, actor; every engine callee from the picker's
  own ranges with its arguments and answers; the pool at each allocation): 3795 updates, 2183 queries, 14 starts,
  286111 checks, 0 mismatches.
