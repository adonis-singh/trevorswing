# WAM: the combat graph that picks melee attacks (static + dev/wam-1, dev/wam-2, 10-06)

Owner: claude-wam. Log: docs/log/claude-wam.md. Scratch: data/scratch/claude-wam.

## Objects

- `WAM::WAMGraphAttackPicker` [cache+0x208] (vtable from 0xfc4d70, ctor 0xfc6590, 0x350 bytes): per-frame update
  0xfcb280 (input buffer of 8 action slots at +0x138 + 0x38 i, lock-on, the hunter aim), attack query 0xfc7740 (callers:
  TM +0x170 0x1108b50 and the anim transition windows' combat query), pick 0xfc7b30, move start 0xfca200.
  +0x48 the hero component cache, +0x50 / +0x54 / +0x58 / +0x5c / +0x60 component handles (HeroWAMTargetPicker,
  MeleeSwingPointHunter, WAMGraphInstanceManager, ?, ?), +0x68 / +0x6c current / last move handle, +0x310 / +0x314
  buffered action slot / kind, +0x318 its time, +0x320 buffered, +0x321 lock-on window open, +0x2f8 lock-on entry.
- `HeroWAMTargetPicker` (ClassInfo 0xb216010, 0x31a8 bytes) [hero cache +0x1e8]: target lists and the 16 selection
  algorithms 0xfc8320 dispatches on the query's targeting type (+0x20).
- `HeroWAMUser` [hero cache +0x1f0]: user state (+0xec state flags, +0x138 combo depth, +0x148 / +0x140 lock).
- `WAMGraphInstanceManager` (0xb216c50): graph instances by graph id (0xfcd320); the instance's WAM data object is
  instance +0x118 (`WAM::WAMGraphInstance`, vtable 0x534e3b0).
- `WAMGraphSystem` (global 0x1499c9ba0): move pool (0xfda130 allocates a handle, 0xfbe2c0 resolves a handle to the
  move), anim variety pick 0xfdb4d0 (cooldowns +0x1d068, seed +0x1d060).

## The query (0xfc7740 -> 0xfc7b30)

0xfc7b30: target pick 0xfc8320 (HeroWAMTargetPicker, by targeting type), then the context: user part 0xfc9460 into
ctx +0x00 (hero, cache, WAMUser, config, button type q+0x14 at +0x24, targeting type at +0x38, macro attack type
WAMUser+0xec at +0x54? (switch reads +0x34), location 0x10f2b60 at +0x4c, combo depth at +0x50, height above ground
mover+0x6e0 at +0x58, stick +0x5c..+0x68, perch flags +0x6c), target part 0xfc97e0 at ctx +0x70 (target handle,
actor, WAMTarget component, location type +0x98, state flags +0xbc, distance XZ +0xac?, Y, facing angle), graph ids
0xfc9600 at ctx +0xf0 (+0xf8 list, count +0x118; +0x11c follow-up list, count +0x13c). Candidates 0xfc6bc0: each graph
of the list runs 0xfca810 until one yields candidates; sorted by 0xfc5360 (node +0xbc, descending) with 0x3080580
(0x307f6a0); the leading entries with equal +0xbc are kept (max 16, 0x20 bytes each, count +0x200). 0xfbdc20 builds
the move from the variety pick 0xfdb4d0; 0xfc6f40 runs the follow-up graphs (+0x11c); 0xfc6100 validates; 0xfc68a0
fills the query result (0x90 bytes).

## The graph VM (NodeGraph runtime 0x2bc....)

The WAM graph is a NodeGraph asset (spiderman_default.wam.nodegraph 0x8E4A3F4BEA4223DD, Miles 0x87A772B0DCF6F0AB).
DAT1 sections: 0xe5065650 header (GraphTypeHash 0x3868b030 ... ApproximatePlugCount), one section per node (its tag
= BuiltNodeDataBufferNameHash), 0xd8110e80 `Nodes` (node order; FieldNameHash = crc32 of "<Class>Nodes", 38
classes in Peter's graph), 0x7884e530 `Connections` (source node/plug -> target node/plug; no input has two sources,
outputs fan out to up to 8), 0xa9894cdb IdMappings. Connections to nodes not in `Nodes` (16) are dead.

Instance construction 0x2bc3d90: per node a runtime object from the type registry (0x2bc6240, by node def type hash),
pass 1 over each node's output plug fields (reflected member order): a signal per output plug (pool 0x2bc5000) whose
primary handler is the registry's (node type, plug field hash) entry (0x2bc6220; static registrations call 0x2bc6560
with (type hash, field hash, {fn0, fn1})); pass 2 over input plug fields: the handler of (node type, input field) is
appended to the source output's signal list (0x2bc20b0). Each runtime node's vf1 binds its output plug signal handles
into slots +0x28.. (e.g. WAMButtonTypeNode 0xfd2ac0: +0x28..+0x3c from def +0x50/+0x70/+0x90/+0xb0/+0xd0/+0xf0).

Run: 0xfccf40 sets the WAM data object's +0xa8 (ctx) and +0xb0 (out), fires the start signals (+0xd8 list) through
0x2bc5dd0 (push on the instance's ring queue +0xc8, cap +0xd4, head +0xd8, tail +0xdc, count +0xe0), then 0xfccc50
loops 0x2bc4c30: pop (graph record +0x178 == 0: FIFO, as recorded) and 0x2bc23e0: the signal's primary entry, then
each list entry, through 0x2bc5cb0 ({fn0, fn1}: fn0(graph def, instance+0x18, data), else fn1(runtime node, data)).
Data inputs are pulled: 0x2bc23d0 runs the source signal's primary (producer) and 0x2bc2430 returns its value (+0x48).

Handlers (registry, f1 unless noted): WAMAction 0xfd6f40 (adds the node to the out list, max 16), OrSignal 0x35745b0,
HasComboTag 0xfd7dd0, Target 0xfd91e0 (data), Self 0xfd9010 (data), AttackTiming 0xfd7350, TargetLocationType
0xfd89b0, TargetState 0xfd8ba0, HeroLocationType 0xfd80f0, CompareFloats 0x3578480, ButtonType 0xfd7670,
CanFinisherKillTarget 0xfd7770, HeroHasUpgrade 0xfd8050, ComboDepth 0xfd79f0, TargetDistanceXZ 0xfd6980 (data),
IsBehindTarget 0xfd8390, CheckNamedInsert 0xfd77d0, CollisionFeature 0xfd78e0, DoesDriverExist 0xfd7ab0,
IsTargetStealthable 0xfd8450, FindPerch 0xfd7b90, CanDoFinisherOnTarget 0xfd7700, TargetHeightAboveGround 0xfd6ec0
(data), ParryPowerSetType 0xfd8870, HeroMacroAttackType 0xfd8170, StickInput 0xfd88f0, AttackDescentHeight 0xfd6e10
(data), HeightAboveGround 0xfd6e70 (data), CheckBool 0x3573f80 (f0). FloatOut, BooleanOut, StringOut, ComboTagOut,
AnimVarietyOutput, StartSelection have no handlers (constant outputs / start). Full table:
data/scratch/claude-wam/regs.txt (0x2bc6560 registrations), binds data/scratch/claude-wam/bind.txt.

dev/wam-2 (testset swing_kick pad, no enemies): 371 graph runs, 4 distinct handler sequences: MacroAttackType ->
ButtonType -> HeroLocationType -> CheckBool -> OrSignal -> Action (324 runs), the same ending at HeroLocationType (38),
and two with TargetLocationType / HasComboTag / CheckNamedInsert / CompareFloats / CollisionFeature / ComboDepth.

## Enum tables

Flags types: descriptor with count +0x30, values +0x48, names +0x50 (data/scratch/claude-wam/enums2.py); plain enums:
the names array, value = index.
