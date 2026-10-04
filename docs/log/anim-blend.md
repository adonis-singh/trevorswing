# Hero animation graph runtime (port/animgraph)

Port of the MSM2 animation graph that the traversal states drive: layered instances of driver classes, the
per-frame clock, node-tree durations, the blend-time rule and crossfades. `msm2::animgraph::Graph` implements
`msm2::anim::AnimGraph`, so ported state code can drive it directly.

## Data

`anim/graph_data.py <hero> data/anim/graph/<hero>.tsag` writes the classes and clips of the hero's animset stack
in the format `Data::Load` reads ("TSAG0001"): per class the 80-byte built header words and the class blob; per
clip lookup entry the kind (clip, group, sub-class, missing), flags, fps, duration, segment count, and for groups
the default entry and per entry the sorted tags {key, value} and the variant clip keys.

Stacks (first animset with a class or clip key wins): Miles `miles_spiderman_traversal`,
`hma_master\spiderman_traversal`, `hma_master\miles_spiderman_base`; Peter `hma_master\spiderman_traversal`,
`hma_master\spiderman_base`. Miles' swing processor requests classes that only the master traversal has
(Trick_Back_To_Back_ReSwing_Intro 0x09519aba / _Kick 0x2978633b, Web_Swing_Kick_2RH_Pull 0xf232dd3c), and his
fall state requests base classes (0x053a4e47, 0x40a66ef2, ...). Miles 1679 classes / 3545 clips / 334 groups,
Peter 1444 / 3115 / 229. The precedence order between the stacked animsets is inferred, not traced.

## Functions (RVAs)

| RVA | Port | Notes |
|---|---|---|
| 0x28cff60 | `Graph::Request` | layer slots (max 6, drop lowest-weight blending-out), blend time, BlendIn/BlendOut, rate inheritance (flags 0x800 / 0x400), var binding, Clock(dt=0) |
| 0x28d5050 | `UpdateBlends` | auto blend-out, blend steps at dt*blendRate, current = non-blending > max-weight blend-in > max-weight blend-out, output weights |
| 0x28db140 | `Clock` | step = dt*rate, evaluate root duration, phase advance, loop wrap (flag 0x800000), clamp non-loop |
| 0x28dab40 / 0x28daba0 / 0x28db420 | `BlendIn` / `BlendOut` / `StepBlend` | blend elapsed/secs/1/secs; out starts from secs*weight |
| 0x28d4ac0, 0x28d9be0 | `Bind`, `BindTags` | 12-byte var entries {hash, u16, u16 target (bit 15 ramp: none in data), u8 flags}; 16-byte tag bindings write the index of the matching value |
| 0x28f70b0 | `Graph::Match` | clip group entry choice from actor tags (score rule, default entry) |
| 0x28f3b50 | `Graph::SetTag` | actor tag write (fall mode 0xcf48f8a7, index 0x6db5aa73) |
| 0x28ce990 | `Graph::SetTag` | the graph's tag write: 0x28f3b50 on graph +0x158, then the sub-graph fan-out (+0xcd0 mask). Hooked as `anim_setvari` (the name predates this); it writes no variable |
| 0x28ceaf0 | `Graph::SetVarInt` | VarWrite(graph +0x70, hash, &v, type 0), dirty word +0x6a0 = -1 on a change, sub-graph fan-out |
| 0x28cb150 | `Restart` | sets instance flag 0x2000000 (bindings and tags frozen) |
| 0x28db0d0 | `SetInstanceFlag` | disables a variable binding on the last requested instance |
| 0x28daca0 | `PinTag` | (instance, tag, pin): keeps the tag's graph value (0x28f3ac0) for that instance in a list at +0x370 (count +0x36c, at most 8); while pinned, 0x28d9da0 skips the tag's bindings and 0x28dbef0 matches groups on the instance's merged set +0x58 (0x28f3970). The tracker (fall mode) and the jump states (0xe2e03384, 0x6db5aa73) pin layer 0's current instance (Handle_Get(graph+0x70, &h, 0)) before changing the graph tag |
| 0x28d8330 | `IsPinned` | (instance, tag) |
| 0x28d4b80 (blend at 0x28d4f8a), 0x291f940, 0x293cc30 | `Graph::LayerEvents` | a layer's crossfade: AnimCmd_EmitBlend (channel 0x7f, mode 1, force = instance flag 0x100); the event keep rule 0x293cc30 (from 0x293a7b0) keeps side a's events when 1-w > 0.498039, side c's when w > 0.501961, and at any weight events whose kind has bit 1 or with force. Cross-layer blends (0x28d4ce2) not ported |
| 0x28f3b50 from 0x12d2ca9 | (not replayed) | the fall state writes the fall mode into a probe instance's own tag set (instance from 0x28ce180), not the hero graph's |

Blend time T for a request: no current instance on the layer -> class word 15; same class -> word 17; the
current class's transition table has an entry for the new class -> its seconds; else word 14. Seconds =
T * (blend < 0 ? 1 : blend).

Node durations (type: 1 clip, 2 bi-blend, 5 1-D blend, 7 random select, 9 index select, 10 mirror; other types
abort): Scaled(d, speed) = d/speed if speed > 1e-5, kept only if >= 1/30. Clip: pose clips 1/fps (or clip
duration with +0x28&0x10), loop length = duration/segments, non-loop length = segment - start, held while
+0x28&0x40 and unchanged. 1-D blend: input clamped to [lo0, hi_last - 1e-5], the first range containing it and
the next one if it also contains it, with the engine's A/B swap to keep the previous pair.

Not ported: nested class nodes (clip kind sub-class). The port marks such instances (`subClass`); random
choices go through the `Pick` callback (`picked`). Phase sync (0x28b9c30) is ported since 10-02 18:00 (see there).

Graph +0x54c (the +0x538 record's translation) is this frame's root translation, not a velocity: on
testset/point_launch (hook wp_root, frames 5051-5054) it is 0.0273, 0.0278, 0.0276, 0.0276 m, the per-frame
increments of the same instance's RootDelta from 0 (0.0273, 0.0551, 0.0827, 0.1103). HostLaunch answers it with
its frameRoot (layer 0's RootMotion over the frame step). 0x28cbd40 is RootDelta (fn_28cbe50) over [0, 1e6].

## Differential test (tests/animgraph)

Replays all recorded graph calls on the hero's graph (requests, variables, rates, Restart, instance flags, tag
writes) in call order, advances by the frame dt, and compares LayerTime / LayerDuration / LayerPhase / NearEnd
bit-exactly. Requests are recorded only from the spec ranges, so the verified scope is the swing processor's
queries (0x1329f00..0x132f400) on layers whose current instance the swing processor requested. When the swing
processor had no call in the previous frame, every layer is treated as unknown until its next swing request.

Actor tags are not recorded (the fall mode comes from the traversal tracker, `TrackerFda0` in fall_proc). The
test keeps the current fall mode if every group of the requested class resolves with it, else picks the first
fall mode that does. Classes with a group whose clips have different durations (the swing kicks:
0x568987b1, 0x9b0f4f04, 0xd104919c, 0xff0dd6e7, 0xe6e5760f, 0xa2dc00a0) are counted as approx.

Result on the test set plus dev anim2/anim3 sessions (2026-10-01, hero from session.json):

- swing processor queries: 33924/33924 bit-exact (high_swings and peter_zip_wings are Peter sessions)
- approx (tag-dependent group, random pick, sync, sub-class): 9058/10169; all 1111 failures are Miles swing kick
  classes with fall-mode-dependent groups, consistent with a Reverse fall mode (ReverseFall/ReverseSkydive).
- other callers (layers last changed by an unrecorded request): 15661/87545, not a verification target.

To make the kicks exact, record the actor's fall-mode tag (0x28f3b50 on all callers, or the tag set at
graph +0x50 at each request).

## Clip events (TSAG0002)

Animclip section 0xdbf17de9 = {u16 groupCount, u16 eventCount, u32 tableOff}; section 0x6962f7de = groupCount x
{hash, -1}, the payload objects, and at 8*groupCount + tableOff eventCount x 16 B {u32 hash, u32 group, u16 kind,
u16 time, u32 pl}. The payload object is at section start + pl*4: {u32 0, u32 type}, then (when it has fields) a
serialized object (msm2lib.config layout, marker 0x03150044). Some pl are out of range; those events are skipped.
Float members can be serialized as integers (SwingTroughEvent MaxRiseAngle 180 -> 180.0f in the recorded
processor +0x238); `anim/graph_data.py` converts the known float members (FLOAT_FIELDS). TSAG0002 keeps the events
of the 9 payload types InitAnim queries.

Event time (0x293e8c0, bit-exact on the recorded answers): scale = D*F(0x37800080)/k; events with time >=
trunc(((1/D)*end)*65535 + 0.5) are dropped; t = u*scale, folded into a segment of length D/segments, minus the
start, normalised by the loop or remaining length and times the instance duration.

Query 0x28d7820 -> 0x28db610 (instance at time 0, window end = duration - 1e-4) -> node dispatch 0x28d75c0.
Blends merge child events (0x293a7b0, append 0x293cc30): factors fa = (op 2 or 3) ? 1 : 1-w, fc = op 3 ? 1 : w,
thresholds 0x3efefeff / 0x3f008080; mode 2 drops B, mode 3 drops A, mode 5 keeps both unconditionally.

Instance tags: each instance has its own tag set at instance +0x58 ({u16 flags, u16 count, 8 bytes, at +0xc count
sorted {u32 key, u32 value}}), which picks clip-group variants (e.g. FastFall kick clips have Kick/Flop events,
ReverseFall ones do not). New instances copy the actor's tags: in dev/anim-blend-ia2 all probes of each of the 19
InitAnim calls carry the same set. fn_3257000 `ent` (0x404 bytes) contains it; anim.spec dumps it (`itags`) on
anim_ia_wing. (Recordings before 10-01 06:00 dumped `itags` at +0x4e0, which is not the tag set.)

Graph test with the new-instance probes run under their recorded tag set (2026-10-01, test set + dev sessions):
swing processor queries 33292/33292 exact (corners_turns, high_swings, peter_zip_wings are Peter), event times
120/120, approx 9230/10509.

Random picks (not ported; the port's Pick callback returns 0 and such instances count as approx). Both use the
xorshift128 0x307ebd0 at the pointer instance +0x3b8:
- random select node 0x28dd0a0: with a weight table (+0x2e != 0xffff) r = (u32 rand) >> 16 walked down the u16
  weights; else k = (rand * n) >> 32; k = min(k, n - 1).
- clip node lookup 0x28dbef0 -> 0x28f87c0 -> group lookup 0x28f70b0 (tags at instance +0x58 when flag bit 25 or
  byte +0x36c, else the graph's set [instance +0x50]; 0xfe3ea8d6 matches any value): entry by RandInt 0x28f80b0
  (rng, lo, hi inclusive, (rand * (hi - lo + 1)) >> 32 + lo) when several match; variant by 0x28f7e80 ->
  0x28f7d90: entry byte +8 bit 0 = uniform, else u8 weights after the variant keys (sum u16 +0xe); with a last
  pick (+0xb != 0xff) it draws from the other n - 1 variants. The last pick is written back into the animset's
  entry (+0xb), so it is state shared by every instance.
Exact picks need the RNG state at instance creation and the entries' last picks recorded.

Hero of a session: `msm2.py record --hero` only labels session.json; the save picks the hero (midtown is Miles,
peter_tower Peter). dev/anim-blend-ia2 was recorded on midtown and is Miles (relabelled).

## SwingProc_InitAnim 0x132b040 (port/anim/swing_initanim.cpp)

Chooses the swing's classes and timings from the SwingAnimList (`anim/swing_anim_list.py` ->
data/anim/graph/swinganims.tsal) with the game's xorshift128 (0xc149df8) and the selection globals 0xb24b668.
Engine queries go through `SwingInitAnimEnv`; `msm2/animgraph_initanim.h` GraphInitAnimEnv answers the graph
ones (a new instance per Instance(cls) as 0x28ce180 does, FirstEvent times, payload fields), the host the hero
ones (chase, indoors, input axis 0x4453c00, character).

Tests (tests/anim/initanim_test.cpp):
- anim_initanim: every recorded call with the recorded engine answers, whole processor + selection state + RNG.
  dev/anim-blend-ia1 55/55. The test set (testset.new, 10-01 04:35) has no InitAnim input dumps.
- anim_initanim_table: host table vs the recorded list, 2585/2585.
- anim_initanim_graph: the same calls with GraphInitAnimEnv (hero answers recorded, every probe under the call's
  recorded instance tag set): ia1 6/6 exact, ia2 15/15 exact. Calls with a random variant pick are approx (the
  game's pick RNG is not the InitAnim xorshift).
- The test replays the graph variable writes recorded before each call (anim_setvar, anim_setvari, anim_varwrite;
  ordered by index in rec.records, since hook seqs count per hook) onto the fresh graph. Web_Swing_Kick_RH_A/LH_A's
  SwingTroughEvent sits on the Twist 1-D blend's middle child and is kept only when that child's weight passes the
  0.502 merge threshold, so with Twist = 0 the event was dropped and +0x234 fell back to duration/2 (0.28333 vs the
  event's 0.28282). The event has no payload: +0x238/+0x23c keep the event object's -1. With the replay the approx
  calls match except one per pick: ia1 4/5, ia2 4/4, testset.new abilities_ground 1/2 (frame 8571; before its
  clear). The remaining ia1 frame 3818 (class 4dbd642a, Twist 0.496) flips with the forced pick, as did 8571.
- ia2 (Miles, swing_jump_chain, 19 calls): anim_initanim 95/95, table 4465/4465.
- 10-01 06:50 test set (18 sessions): no InitAnim input dumps (recorded before the anim.spec InitAnim hooks).

## GTA plugin

`msm2host/swing_anim_graph.{h,cpp}` GraphSwingAnim (peter.tsag, peter_clips.tsv, swinganims.tsal) is the plugin's
SwingAnim: ported.cpp ProcInit calls initAnim, the swing anim update drives the graph, and AnimDriver
(`anim.{h,cpp}`, no natives) plays the newest layer-0 instance as its baked class clip (trevorswing@class)
through a ClipSink (`anim_gta.{h,cpp}` for GTA). Offline (private tse_game copy, swing_street.pad): 816 frames,
classes intro_2lh -> intro_flop_2lh -> web_swing_2rh_a -> kick_2rh_a -> intro_lh with the graph's blend times.

Evidence tools. The plugin CSV has anim_blend / anim_weights (5fa5a3c): the three baked clips of the grid triangle
holding the graph's (X, Lean) and their barycentric weights, '-' outside the swing. `anim/blend_overlay.py <session>`
burns them into a demo_video.py demo.mp4 (demo_blend.mp4). `anim/graph_trace.py` gives (class, X, Lean) per frame
for both games: MSM2 from a recording (latest layer-0 swing Request on the hero graph, its grid variables from the
recorded SetVariable calls; names from peter_classes.tsv, `anim/class_names.py`), GTA from a CSV row (X and Lean as
the weighted sum of the corners' grid values). The swing driver also requests grip classes (Web_Swing_Grip_RH,
_2RH, _LH) on another layer; they have no baked clip and the plugin never plays them. sidebyside 08:12 cycle (HEAD
with 5fa5a3c): high_swings 129 swing rows, 127 three-way blends; swing_jump_chain 83, all blended; corners_turns
459, 411 blended.

## Swing joints (04e0b7be, 1be80e93)

SwingVars (port/anim/swing_anim.cpp) reads three joints. JointA is the chest 0x23d65072, and only `.r[3].y` is
used. JointB and phase-1 JointAnim are 0xe3a5e47f, and only the position is used. 0xe3a5e47f is a model locator
on the aimTarget joint (224, a root joint) with an identity offset. It comes from model section 731cbc2e (sorted
hash -> index) and 9f614fab (64-byte records, parent at +0x8, 3x4 offset at +0x10). 'sync' 0xbc899af4 is root
joint 228. `anim/bake_joints.py` writes `<hero>_joints.tsj` (TSJOINT1: per clip, these joints' model-space
positions per frame by FK over the skeleton, with bind locals for joints the clip does not animate; additive clips
skipped). Graph::JointPosition evaluates an instance the way the pose does (ClipTime, bound-phase nodes,
lerp/additive BiBlends, 1-D blends, selects, mirror).

Timing, measured in recordings. JointAnim is layer 0's current instance at its current phase (lag 0, error 0.000
m). JointA and JointB are the entity's posed matrices: the layer-0 pose before the latest graph advance, one frame
behind. animgraph test on req2: chest y mean 0.014 m, JointB 0.010 m, JointAnim 0.000 m. Over 22 sessions, before
the one-frame rule: chest y 9776 reads, mean 0.044 m (stand-in 1.533 m); locator 12435 reads, mean 0.661 m
(stand-in 9.411 m). The rest is the additive layers (twist, bend, wiggle, lean) the joint evaluation leaves out.

## Class bake for every ported request (348766be)

`anim/bake_classes.py` bakes CLASSES, the trick classes, and every layer-0 class whose crc32 is a hex constant in
port/ or gta/plugin/src/msm2host/ (269 more; 540 classes, 1879 clips). GTA plays the newest layer-0 instance's
class, and an unbaked class is a plugin fatal (demo12 on Wall_Run_Jump_Spin 0b978139). This needed every hero clip
exported (assets/extract_anims.py, category 'other') and three evaluator changes: graph.cpp's 1-D blend range rule
(0x28dc4e0; the old breakpoint model disagreed on 89 of 462 type-5 nodes), lerp BiBlends, and type-7 random select
(first child). Channel-less loop clips get the wrap frame, as their root-motion records do.

## Graph playback in every graph state (e034d7e2)

AnimDriver played the graph only in Swing and the Jump / Fall states, so in the wall run the last swing clip held
(sidebyside 19:56, high_swings 211-297). It now plays layer 0's newest instance in every move whose ported state
requests on the hero graph: also LaunchPull (HostLaunch; its webzip_tohandplant one-shot and trevorswing@launch
are gone), WallRun and WallCrawl. The class bake missed classes that the states take from data: Wall_Run_Intro_L
is `0xfb9fcee` in port/wallrun/anim.cpp (7 digits, the scan wanted 8), and 63 more come from animset or config
data (REQUESTED: every playable layer-0 class testset.1001-1957 requests through anim_request 0x28c7080 that was
not baked; the survey listed 73, minus 7 on layers 1-4 and 2 Trick_Fail_* that play no clip). One of them has a
combine-additive BiBlend (op 3), baked as additive at weight 1 (graph.cpp's NodeEvents keeps both inputs at 1).
610 classes, 2005 clips, 47.2 MB. tse_game with them (scratch clips.tsc): street 1204 frames, air_zip 882,
high_swings 3422, all exit 0; the high_swings wall run plays wall_run_intro_r, wall_run_up_intro,
wall_run_up_tooverhang, wall_run_outro_up, wall_run_up_idle. Not covered: classes that no test-set session
requests (a GTA run reaching one stops at 'has no baked clip'; all 1344 playable layer-0 classes would be 3834
clips).

## HeroStateFall processor env on the host (handed off to swing-host)

What each FallProcEnv call (port/include/msm2/state_fall_proc.h) answers on the host, from the decompilations
(data/re/decomp) and the return values over the 23 test-set sessions (data/scratch/anim-blend/fall_env_survey.txt):

- Landing 0x1454230: 0 in all 6526 calls. TrackerF70 0xf30f70: 0 always, so 0xf37b80 is never reached.
  AbilityLocked(7): 0 always. Faa920: never called.
- TrackerFcc0 0xf2fcc0 = FallFlip, TrackerFlag 0xf2fcb0 = FallArg, TrackerState = JumpState,
  TrackerSetState = tracker::SetFallMode.
- TrackerFda0 0xf2fda0(trk, state): 1 0x0e53ce1d, 2 0x46a67755, 3 0x2236b6d6, 4 0xcc0ac10d, 5 0xc09e8794,
  else 0xc2b934e1.
- TmLandCheck 0x1135ff0(tm, vel = tm+0x7a8): if !(tm+0x7d0 & 0x100) and HeroTraversalConfig+0x364
  (SwimConfig.MinSpeedForDragFirst, 14.0) < |vel.xz|: return !(tracker+0x3f4 > 0.0001), else false.
- Anim28ce660(t) 0x28ce660(graph, t, layer 0): the layer's current instance gets u = clamp(t / duration, 0, 1);
  non-loop (flags & 4 clear): loops = 0, phase = u; loop: loops = int(u), phase = frac(u); prevPhase = phase and
  +0x8 |= 1. t is 0 in every recorded call.
- AnimSetState 0x28f3b50(probe's own tag set, 0xcf48f8a7, mode) then 0x28d7b40(e, 0): the probe instance's tag
  (an instance pin) and a re-resolve. Probes come from 0x28ce180 = Graph::Probe.
- CfgBegin 0x3256630(e): every event of instance e in [0, 1e30]. CfgFloat 0x3256e90(hash): the first event of
  type hash's time, else -1 (= Graph::FirstEvent). CfgEvent 0x3256da0(hash): that event's record (+8 time) or
  null. CfgActor 0x3256ed0(actor, hash, 0): FirstEvent on the actor's layer-0 current instance, else -1 (always
  -1 recorded). StartWebLineCfg / JumpPeakFlag / StartLeansTime read the payload fields of the CfgEvent's event
  (ClipEvent::Field, by the DDL member name hash at +0x164 / +0x138 / +0x138).
- Anim3256bd0 0x3256bd0: the first n event times of a payload type (Graph::EventsOf; 0xd7b720c7, n 1-3).
- Anim3257000 = Graph::FirstEvent time or -1 (0xa2db0e32 -> -1, 0x4b4fc056 0.23-0.40).

## Graph calls for the hosted Fall processor (answers to swing-host, 10-02 00:50)

From data/re/decomp. `Handle_Get(graph+0x70, out, i)` is layer i's current instance handle; instance +0x424 is
class word 16 (the blend-out time).
- Remove 0x28cae60(graph, cls): for layer i = 0..39, the first layer whose current instance has class cls: 0x28d1a20
  on it with scale 1, immediate 0; then, if the instance had no 0x200000 and was its layer's current,
  0x28caf40(graph, layer); return. Only current instances are matched, not ones already blending out.
- 0x28d1a20(slots, handle, scale, immediate): no instance -> 0; flag 0x80000 clear -> 1 (nothing); immediate:
  flags = (flags & ~0x380000) | 0x1000000, 0x28d5050, layer update; else if 0x200000 (already blending out) -> 0,
  else AnimInstance_BlendOut(in, scale * word16, 1) (port BlendOut(in, secs, true)), 0x28d5610, slots +4 |= 0x24.
- 0x28caf40(graph, layer): 0x28d1a20 on the layer's current (scale 1, immediate 0), then every listener in the
  bitmask +0xcd0 (slots +0xcd4) gets vf+0x58(layer). From Remove it blends out the layer's current as 0x28d5610
  (inside the first 0x28d1a20) re-picked it, so a second instance can go.
- FindLayer 0x28cc1a0(graph, hash): the layers' current handles in layer order (0x28d28a0: bitmask slots+0x30,
  table slots+0xe0, the table Handle_Get 0x28d2480 reads), the first whose instance has class hash, else null.
  Instances blending out are not seen. (Corrected 10-02 03:40 after swing-host's 9982938b; graph_test 724/724.)

## Phase 2 row 3, frame half: GTA's motion-tree compose (located 10-02 01:00)

Probe: data/recordings/gta/ab_compose_probe (walk_stop, 4 KB stack dumps at the clip samplers; spec and analysis in
data/scratch/anim-blend/compose_probe.spec, compose_stack.py). Static follow-up from data/gta-re/decomp.
- Per motion tree (object built by 0x22cb440: +0x1e0 frame state, +0x288 job fn 0x22dd600, +0x2d8 root node,
  +0x2e0 crCreature: +0x20 skeleton, +0x30 frame layout), 0x22ddd10 chains three jobs:
  0x22de040 update (0x22cd980 on the root), 0x22ddad0 compose, 0x22ddfc0 finish (0x22dd7c0: the composed frame
  +0x68 into the creature through 0x1d41a50 / 0x1d41970 / 0x1d41920).
- Compose 0x22ddad0: 0x22dab30 walks the tree and writes commands into a 0xa000-byte buffer, 0x22d9f50 runs them.
  A command is 0xa0 bytes: arguments +0..+0x48, next +0x50, handler +0x60, refcount +0x68, flags +0x6c.
- Handlers (leaf SIMD kernels unless noted) and their emitters: 0x22d4580 sample clip (0x1d26050 / mover
  0x22d3db0; emitter 0x22dc690), 0x22d34a0, 0x22d4780, 0x22d5000, 0x22d5800, 0x22d5b90, 0x22d6a10 (emitter
  0x22db0f0, the node-type switch), 0x22d4f60 (calls 0x1c6c680), 0x22d56b0 (0x22da9e0, 0x22daf20, 0x22dcbc0,
  0x22dd0c0), 0x22d5a10 (expressions: 0x1d3e080, 0x1d3f270, 0x1d403b0), 0x22d5b70, 0x22d6c00 (0x22da850);
  executor-side 0x22d7870, 0x22d7b90, 0x22d9e10.
- Not the compose: 0x1d29460 (frame blend with filter; callers 0x60a680, 0x1b46600, 0x1c72600 parameterized
  motion), 0x22dd890 (N-way node job: type 13 BlendN 0x1d302f0, 22 0x1d31210, 26 0x1d31ea0), 0x1d2f620 (mover DOFs
  only), 0x1d2f7c0 (bone sampler behind the clip adapter vtable 0x270a680, used by 0xbdcf80 jobs).
- Frame accessor (0x1d287c0): +0 buffer, +8 layout {+0 6-byte DOF records, +0x10 count, +0x1c signature}.

## Compose weighted commands and NaN order (10-02 01:20)

blend 0x22d4780, add 0x22d34a0, addFill 0x22d5000 lifted without --call options; record layout in tse/compose.h.
With the native simd path the oracle failed only in NaN payloads (blend 269, add 1389, addFill 980 of 2000):
0xffc00000 from invalid operations meets the frames' 0xffffffff lanes, and LLVM may swap commutative packed ops
and fold xor/and sign masks into fneg/fabs. Strict asm for add/mul/logic/blendv/sqrt only moved the failures.
The same translations built with -DTSE_SIMD_PORTABLE gave 0, so compose.cpp binds `simd` to tse::simd::portable
inside tse::compose::lifted before including runtime.h (LiftCpu and the helpers are then that namespace's own;
no shared definition differs). 7 handlers x 20,000 cases, 0 mismatches; replacing the first add_ps by sub_ps in
each new .inc fails blend 1983, add 1985, addFill 1875 of 2000.

## Compose sample command 0x22d4580 (10-02 02:10)

Record: +0 destination frame, +8 a sequence (32-byte header + data, as clips.tsc holds it), +0x10 track map: u16
destination offset per track at map[word >> 2] (the sequence's track words; 0x1d26050 writes each decoded vec4 to
frame + map entry), the map starting at entry u32 +0x48 (0: invalidate +0x70 bytes first), +0x18 f32 frame time.
Mover: +0x28 u8, 0x22d3db0(seq, time, delta +0x20, start +0x38, end +0x40) over the loop, results to the frame at
u16 +0x30 (translation) / +0x32 (rotation), 0xffff none; invalid lanes when the delta fails.
Tree: 0x22d4580, 0xaa8330, 0x1d26050 (track kernel), 0x22d3db0/0x22d3a30 (mover delta), with 0x1d280a0 bound to
tse::evalClipOps (lift.py --call; the hand port tse_clip_oracle verifies on every clip). fmodf import 0x512268c
patched in the oracle as clip_oracle does. lift.py gained bsf (as bsr).
A sequence with +8 set is unpacked in place on its first sample (memmove + 0xaa8330, then +8 = 0); none of the
2,668 clips.tsc sequences has it, so that path does not run on engine data and is not tested.
compose_oracle sample: random sequences (3/4 from animations with root motion refs, mover on), random 16-aligned map
entries, frame times at the ends/whole frames/outside, mover loops >= 1 frame (or start = end), steps up to 3 loops:
20,000 cases, 0 mismatches. Instruction coverage (--probe build): 0x1d26050 1896/1946, 0x22d3db0 455/455, 0x22d3a30
214/216. mul_ps -> add_ps at the first/middle/last site: 0x1d26050 117/4957/133 of 5000, 0x22d3db0 5/10/32.
Independent random start/end/step (inverted or tiny loops) made 300 cases take minutes, the time in the translated
0x22d3db0 (not examined further); the generator now draws loops as GTA's records hold them.

## Compose skeleton commands 0x22d6c00 / 0x22d5b90 (10-02 02:15)

Records from their emitters 0x22da850 / 0x22dd4c0 (ctx +0xfa8 = the skeleton object S, +0xfa0 = the frame layout; +0
is a frame slot, u32 ctx[+0xa20 + 4*ctx[+0xb30]], which the runner resolves to the frame pointer):
toSkeleton 0x22d6c00: +8 map (S+0xb0, +0x30), +0x10 hierarchy S+0x88, +0x18 default locals S+0x58, +0x20 matrices
S+0x60, +0x28 bones S+0xe6, +0x30 hierarchy entries S+0xe8, +0x38 u8 0, +0x40 u8 the emitter's flag. Locals from the
defaults unless +0x40, frame DOFs blended in on valid lanes (map: translation, rotation, scale counts), objects
(after the locals) = local * parent object per {bone, parent} pair unless +0x38.
fromMatrices 0x22d5b90: +8 map, +0x10 parents S+0x80 (u16 per bone), +0x18 matrices S+0x60, +0x20 bones, +0x28 u8 the
emitter's flag (skip the local recompute), +0x30 u8 1 (keep the frame; 0 invalidates +0x70 bytes). Locals of bones
bones-1..1 from object and parent object, then the map's DOFs out of the locals.
compose_oracle: random bones (1-150), maps, hierarchies and parents: 20,000 cases each, 0 mismatches; mul_ps ->
add_ps at the first/middle/last site: 0x22d6c00 1899/1256/1412 of 2000, 0x22d5b90 1490/685/1566.

## crmt nodes as the emitter reads them (node switch 0x22db0f0, static read 10-02 03:55)

Every node: +0xd u8 type, +0xe disabled (emits invalidate), +0x10 first child, +0x18 next sibling (type 0x15: child
+0x50). A frame filter object f is passed as f+0x30 (its per-DOF weights), or null.
- 4 clip: +0x58 crAnimation (null: invalidate), +0x48 time, +0x88, +0x80 track map object (+0x30: u16 frame
  offset per track, the sample record's +0x10) -> sample emitter 0x22dc690.
- 5 blend / 6 add: +0x48 weight, +0x60, +0x40 filter; blend's flag +0x71 -> blend 0x22d4780 / add 0x22d34a0 on the
  two top frames.
- 7 filter: +0x40 filter (null: nothing), +0x48 -> filter mask 0x22d5580.
- 8 and 0x11 (0x11 needs +0x40): a record running the frame state's callback S+0xa8, [rec] = 2 / 1, +0x10 S+0x48,
  +0x18 the node.
- 9 frame: +0x50 frame object (+0x1c signature against the layout's +0xc, +0x20 u16 bytes), +0x40 filter -> copy
  0x22d56b0.
- 10 skeleton: +0x40 object (+0xf0 solver count) -> skeleton write 0x22da850, solvers 0x22dd380, fromMatrices.
- 0xd / 0x16 / 0x1a N-way (blend / add / merge): children +0x10 + 0x18 i, weights +0x40 + 0x10 i, filters
  +0x48 + 0x10 i, count +0xcc, +0xc8 flag (0: an invalidated base frame first), +0xc0 filter. Without filters the
  weights are normalised (sum clamped to 1, rest = 1 - sum unless above 0.999) and run as pairwise blends
  (0x3000107, flag +0x38 = 1); with any, 0x22dd240.
- 0xf clip node: +0x40 crClip (u32 +0x10 kind: 1 animation (+0x50), 2 animation list (+0x50 entries of 0x18 bytes:
  start, end, rate, animation; u16 +0x58 count), 3 expressions (+0x68)), +0x6c time, +0x78 delta, +0xd0 track map
  object, +0xd8.
- Sample emitter 0x22dc690(ctx, animation, time, delta, start, end, +0x88, track map, chained): the sequence by
  frame, record +0x10 the track map (node's object +0x30), mover offsets from S+0xec/+0xee; a loop crossing
  with the animation's mover flag (u16 +0x10 bit 4) adds an S+0xa8 callback record ([rec] = 0, times).

## Compose job on held GTA calls (10-02 06:30)

- The hook replay of the job (ab_compose_cmds, deleted) compared only 28 of 503 runner calls and no emitter call:
  the node graph was never fully in the dumps, and the post dump of the block was taken after GTA's workers had run
  the commands, freed the block and (twice) handed it to another job (7 and 29 commands where the call wrote 21 and
  36). Its 26 complete runner calls were equal.
- `tse_compose_held` holds the call (held_step.h) and runs the original with the submit 0x142c40 as `ret` and the
  translation on the same pages. Job captures (compose_job_idle/walk/run): 798 / 1,024 / 1,013 words, 0 differences;
  original vs game 0 once the workers' writes are left out (`held::Call::handedOff`): the pending counts +0x68 of the
  block's commands and of the job's finish record [job+0x50], and the block's bitmap word. Expressions
  (compose_expr_idle, 8 words) and solvers (compose_solver_idle, 816 words) 0 differences.
- Mutant: the emitter's record flags 0x1000106 / 0x3000107 changed: 4 words differ on compose_job_walk.
- ab_spring (0x22d7b90 for the player) never ran in the 06:22 session: the runner appends it only with S+0xf3 and
  S+0xe4; the oracle covers it.

## The whole compose chain on held calls (10-02 07:10)

- `tse_compose_held <compose_job_*>` patches the job's submit 0x142c40 to a host loop that runs the block's commands
  in compose.cpp's order with GTA's own handlers (record +0x60), and the translation does the same with the lifted
  ones; the job's successor [job+0x50] only has its count lowered. 06:43 captures (gta_held_step now freezes the game
  while it holds): idle / walk / run 12,336 / 28,775 / 17,379 words written, 0 differences. The frozen post.bin has
  none of the commands run (pending counts 1 and 2), so `--job` (submit = ret) compares the job alone with the game:
  787 / 2,502 / 1,152 words, 0 differences, nothing left out (held_step `Call::compareGame` false for the chain).
- The walk block (24 commands): copy of an external frame through a map into slot A (the frame node, type 9),
  the network (samples of the active crClip's animations, invalidates for the disabled clip nodes, the N-way 0xd's
  pairwise blends), two Expression nodes (type 0x13: captures, then the expression command), fillInvalid A <- network,
  copy A out twice, toSkeleton, floatOutputs, finish. Types 0x1e/0x1f/0x20 (MoVE nodes) emit nothing; 0x15 is a
  reference whose +0x50 child is walked alone, and a +0xa bit 2 child already captured this frame is not walked again
  (0x22daf20).
- Player frame layout (job +0x10): DOF array at +0 (6 bytes: u16 frame offset, u16 id, two type bytes), +0xc signature
  0x6627c27f, u32 +0x10 743 DOFs, u16 +0x14/+0x16 303 / 316 vector DOFs, u16 +0x18 124 float DOFs, u16 +0x1a 10,448
  frame bytes.

## Swing-kick root flips (demo23 5213, 3775) are MSM2's crossfade math (10-02 07:50)

- The baked kick classes are smooth: SKEL_ROOT turns at most 21 deg per frame (Web_Swing_Kick_LH_Spin x0.5 l0.25),
  14 (Kick_RH_Side x0.5 l1); the 'yaw' jumps in feelcheck are heading readings of a body pitched 40-60 deg. Root
  motion yaw is 0 on every frame.
- SKEL_ROOT is a_body (MSM2's root joint, local = world) times constants (M conjugation, rest alignment), so
  quaternion dot products, and with them every shortest-arc choice, are the same in both skeletons.
- MSM2's layer crossfade is AnimCmd blend mode 1 -> AnimOp_Lerp 0x2930ce0: dot < 0 (vcmpltps at 0x2931060) xors
  b with -0.0 (0x2931065..0x29310a0), then nlerp: a per-frame shortest arc, as GTA's.
- data/scratch/anim-blend/flip_sim.py (bake poses, demo23's logged phases, weights, dt, 0.25 s blend) reproduces
  both flips: 5213 108 deg step (kick frozen at 0.0824, the host), 3775 146 deg. With the kick still advancing
  (MSM2's Graph::Advance clocks blending-out instances; 0.566 phase/s) the first flips at 5210 by 62 deg, the
  second is unchanged (that kick's phase moves 0.006/s). So MSM2 crossfading the same instances flips too.
- Host difference that is real: AnimDriver plays only the newest instance; the outgoing TASK_SCRIPTED_ANIMATION
  blends out at rate 0 (frozen phase, frozen grid weights), where MSM2 keeps clocking it.

## Bridge: what GTA prepares for the compose job (10-02 08:00)

- Fields the lifted job reads on the walk capture (scratch emit_reads: TSE_LIFT_REPLAY liftMap logging every
  access, job alone, translation = original): every node +0xa, +0xd, +0xe, +0xf, +0x10, +0x18; 5 Blend +0x40 filter,
  +0x48 weight, +0x60, +0x71; 7 Filter +0x40, +0x48; 9 Frame +0x40, +0x48, +0x50; 0xd N-way +0x50..+0x78 (child
  weights/filters), +0xc0, +0xc8, +0xcc count; 0xf Clip +0x40 clip, +0x6c time, +0x78 delta, +0xd0 track map, +0xd8;
  0x13 Expression +0x40, +0x70..+0xb0; 0x14 +0x40, +0x48, +0x50; 0x15 +0x50 (no +0x10); 0x18 +0x40. MoVE pass-through
  types 0x1e/0x1f/0x20 only their links.
- Track map (clip node +0xd0): from +0x30 one u16 frame offset per animation track; tracks the layout lacks point at
  0x28c0, a scratch slot after the float DOFs. Header corrected in "Track maps from the frame layout" below.
- Player frame layout (job +0x10) sources, from the game files (scratch layout/: CodeWalker dump): the yft skeleton
  (282 bones: rotation for every bone, translation for 201 with TransX|Y|Z flags, scale for 63 with ScaleX|Y|Z), the
  mover (tracks 5/6 id 0), the outfit's expressions from p_m_two.yed (peds.meta ExpressionDictionaryName p_m_two; one
  expression per component drawable, e.g. uppr_024_r, plus faceinit/head/teef), creature metadata player_trevor.ymt
  (track 0x17 WrinkleWeights per component mask, track 0x21 per component/prop variation). With every p_m_two
  expression: 26 layout DOFs short of a source (bones 0x101e/0x844d, SKEL_Spine1 translation, tracks 7/8 0x2991/0xdb82,
  0x22, six 0x35, 0x86..0x8c id 0, 0xa1/0xb1 on the spine), 9 extra (other drawables' expressions). The 26 are neither
  code immediates nor .rdata/.data pairs: next a full memory dump of the creature (components and their vtables).

## The player frame layout is skeleton + the creature's extra DOFs (10-02 08:50)

- Memory dump of Trevor walking (scratch memory_session.py, gta5b, data/recordings/gta/compose_memory/memory.bin,
  3.5 GB). Player ped [[img+0x434a958]+8] -> anim director (vt img+0x2654828, +8 the ped, components at +0x48:
  creature component vt 0x2699da0, 3 x 0x2699d50 motion trees, 0x2699f70, 2 x 0x2699e60, 0x2699ed0, 0x2699e10).
  Creature component +0x20 -> crCreature 0x11770510: +0 components by type (13 slots, sparse: type 1 skeleton
  vt 0x270cca0, type 2 extra DOFs vt 0x270ce00 (ctor 0x1d44440; its frame data holder +0x28 vt 0x2699df0, +0x38
  the extra layout), type 3 vt 0x270ceb0), +0x10 the present ones, +0x20 skeleton, +0x30 the frame layout, +0x50
  the layout cache key 0x3b72ecf5. Layouts are cached by key (heap table {key, layout}): the extra layout's key is
  its signature 0xecb5037d (the same in the walk capture's boot).
- Frame layout 0x753c0d60 (743 DOFs) = the skeleton's DOFs (rotation for every bone, translation for TransXYZ, scale
  for ScaleXYZ: 545) + the extra layout (197) + SKEL_Spine1 translation (bone flags 0x1007: not from the flags).
- Extra layout (197) = mover (5/6 id 0) + the non-bone-track DOFs (tracks 0x16..0x1a, 0x21) of the p_m_two.yed
  expressions of the drawables Trevor wears (161; the 5 of hand_001/3/4/5, hair_005/007, accs_015/016, uppr_009 are
  absent: not worn) + 34 fixed: bone tags 0x101e/0x844d T+R, 7/8 0x2991/0xdb82, 0x22 0x2991, 0x32 0, 0x35 b2a5 b2a6
  b2a7 bd05 bd06 78d1, 0x86..0x8c 0, 0xa1/0xb1 on root, Spine_Root, Spine0..3. The ids are eAnimBoneTag values
  (parser enum table img+0x28f9c58, 130 {name hash, tag}); no code adds them as immediates (fn_1b840f0 reads 7/8
  0xdb82 and the 0x35 floats from a frame: a consumer). The builder is not located; the bridge takes the 34 + Spine1
  translation as a table with this source.

## Frame layout: sources, offsets and signature (10-02 09:10)

- Built by the initializer 0x1d360e0 (rcx = initializer with virtuals +8 count, +0x10 fill; rdx = frame data):
  DOFs sorted by (track, id); offsets: vectors from 0, then quaternions from 16 * round4(vectors), then floats
  (4 bytes) from 16 * (round4(vectors) + round4(quaternions)); frame bytes = round16(end of floats) + 0x20, the last
  16 bytes the slot unmapped animation tracks write to (0x28c0 on Trevor). Signature +0xc: Fletcher-32 over the
  16-bit words (track << 8 | kind | 0x80, id) per DOF, the sums folded every 180 DOFs (0x1d361b0 loop). Checked on the
  7 layouts in compose_memory (offsets, header counts, sizes, signatures: all equal).
- Sources, all found (scratch verify_layout.py over compose_memory: 197 of 197 extra DOFs, kinds equal; every source
  needed): main = skeleton (rotation every bone, translation flags & 0x70, scale flags & 0x700) + extra. The skeleton
  flags are the yft's except SKEL_Spine1: ped setup ORs 0x70 into its bone flags (0x1b3c29c and 0x1b3ca7d, bone index
  by tag through 0x1c4c0f0, signature words not recomputed), so it gets a translation DOF.
  Extra = the non-skeleton DOFs (tracks other than 0/1/2) of: the expressions of the worn drawables in the ped's
  dictionary (peds.meta ExpressionDictionaryName p_m_two, names <component>_<drawable>_<u|r>: head_000_r, hair_000_u,
  uppr_016_u, lowr_022_u, hand_000_r, teef_000_u, accs_000_u for the save outfit) and its faceinit; the six default.yed
  expressions code 0x15c5xxx registers by hash through 0x1c6c230 when [[ped+8]+0x28] is 4 (upperbody_fixup,
  upperbody_shadow, independent_mover, independent_mover_shadow, rootheight_fixup, firstpersoncam); and the 9 DOFs of
  the static frame data 0x42e40b0 (fn_c0b020): mover translation/rotation, bones 0x844d and 0x101e translation and
  rotation, tracks 0x8a/0x8b/0x8c id 0 floats. The creature metadata (player_trevor.ymt) adds nothing beyond these.
  fn_1b3de70 also adds (0x21, 0x3cd2) when [ped+0x194] & 2; Trevor's layout does not have it.
- Scratch fdinit_session.py / fdinit.spec (gta5, outfit changes with the hook on 0x1d360e0, 46 calls) gave the
  builder's call chain.

## Engine frame layout from the game files (10-02 09:35)

- tse::buildFrameLayout (engine/include/tse/frame_layout.h: 0x1d37fa0 sort + repeats dropped, 0x1d381b0 offsets and
  Fletcher signature) and tse::pedFrameLayout (ped.h: skeleton + Spine1 rule + worn/faceinit/default expressions +
  static 9) over peds.tsc's new sections boneflags, expressions, exprdofs (engine/importer/Ped.cs).
- tse_frame_layout <capture> <peds.tsc>, on a --ped import (save outfit without the glasses prop: props are not
  imported and add no DOFs): compose_job_walk, compose_job_idle, compose_job_run all 743 of 743 DOF records equal,
  signature 0x6627c27f, 303/316/124 vectors/quaternions/floats, 0x28d0 bytes.

## Track maps from the frame layout (10-02 10:00, commit 13109ed0)

- crAnimation is 0x60 bytes: besides +0x10..+0x48, +0x1c is the Fletcher signature (the layout's algorithm) over its
  tracks in their order (track, id, kind), +0x50 the tracks {u16 id, u8 kind, u8 track} (the ycd's AnimationBoneId),
  +0x58 u16 track count. clips.tsc's ClipTrack now stores the kind (0/1/2; before only a quaternion flag), so the
  engine's signatures equal GTA's (walktorun_right 0xfffef031/0x32e47806, run 0x9d98141d/0x32e47806).
- Track map (clip node +0xd0): +0 a cache key (0xcd9c60f9 walktorun_right, 0xfeee76c8 run; not reproduced), +4 the
  layout signature, +8 a pointer, +0x10/+0x14 u32s, +0x18 body bytes; body from +0x30: per animation of the clip its
  tracks' frame offsets in track order (0x28c0 when absent), then one 0x28c0 entry, padded to 8 entries (padding is
  uninitialised). Clips whose animations have the same tracks share one map (idle and run).
- The lifted compose job reads no track map bytes (emit_reads over compose_memory): it reads the clip (+0x10 kind,
  +0x50 entries, +0x58 count) and each animation's +0x10..+0x18, +0x40, +0x48 and +0x58 (the track count, from which
  the emitter derives each animation's start in the map). So the key is not needed.
- tse::trackMapBody (frame_layout.h); tse_frame_layout <capture> <peds.tsc> <clips.tsc> also checks every enabled
  clip node's map against the clip in clips.tsc with the same animation signatures: compose_job_walk walktorun_right
  103/103 entries and run 91/91 equal, compose_job_idle idle 91/91 equal; compose_job_run's two clips (fall_med and
  one whose name is not captured) are in dictionaries not imported. Layout signature and body size equal on all.

## Hands on the web in the 2-handed swing (10-02 10:55, user FEEL 09:57 (1))

- MSM2 runs no hand IK in the swing. 0x132ee00 is the web line: [cache+0x2e8] is the web-line system (lines of
  0xa18 bytes at +0x50, count +0x58); 0.35 s after entry (+0x110 = 0x3eb33333 in fn_1328600) 0xaac7a0 acquires
  line +0x10c (type 2, hand +0x114) and 0xab5290 attaches its far end to entity +0x15c at XfB(+0x160, +0x1c4).
  0x132ea40 updates the web point +0x1ac (the hero-to-web direction), not a hand. The clips never animate
  RT_/LF_wristIK (bind on every frame of every swing clip).
- Peter's wrists in the 2-handed clips: 0.093 m apart, side by side (along the arm -0.015, across 0.092). The
  rotation-transfer retarget put Trevor's 0.16-0.19 m apart (wider shoulders); GTA session 093906: left hand
  0.18 m off the line (anchor -> right hand) through web_swing_kick_2rh_a.
- anim/retarget.py hand contact (2a5bb808): where Peter's wrists are closer than 0.12 m (fade to 0.2 m), a two-bone
  arm IK gives Trevor's wrists Peter's offset times the leg scale 0.9507 about their midpoint, hand world rotations
  kept. fastfall_kick_2rh_a 0.179 -> 0.088 m; test_hand_contact_keeps_the_grip (within 1 cm; straight arms stop a
  few mm short). Rebaked trevorswing@class (614 classes, 2009 clips, 676 s): 2RH kick classes direction max 14.7 deg
  on the upper arms, the rest 0.000.
- tse_game rt140 (head, 172 line frames): hand gap 0.184 -> 0.089 m, left hand to the line 0.181 -> 0.082 m (the line
  is drawn to the right hand). Shared data/engine/cache/clips.tsc replaced (10:56).

## The tree GTA composes for the host's clips (10-02 11:40, row 3c bridge)

- Captures (gta5b, scratch scripted_session.py): compose_job_scripted_xfade (TASK_PLAY_ANIM dive 3 frames in) and
  compose_job_scripted_blend (TASK_SCRIPTED_ANIMATION, web_swing_kick_2rh_a_x0/x50/x100_l50 at 0.2/0.5/0.3, phase
  0.4). tse_compose_held: 17,049 / 20,554 words, translation = GTA's handlers. (compose_job_scripted_single is idle
  only: trevorswing@class has fall_cycle only with a fall-mode suffix, so TASK_PLAY_ANIM did nothing.)
- Under the ped's network (the 0x13 expression nodes over the locomotion result n4), a played clip is
  Blend 5 (+0x60 weight 0.75, +0x64 rate 8 = the task's blend-in speed) [ref n4, Add 6 (w 1) [Blend 5 (w 1, +0x71 = 1)
  [ref n4, Filter 7 (no filter) [clip 0xf]], disabled Frame 9]]; TASK_SCRIPTED_ANIMATION adds one such Blend per
  priority. Pass-through 0x1f nodes carry a 0x15 reference to their own first child.
- Clip node: +0x40 clip, +0x6c time, +0x78 delta, +0x84 duration, +0xd0 track map. Clip objects: kind 1 +0x50 the
  animation, f32 +0x58 start, +0x5c end, +0x60 rate; kind 2 +0x50 entries {f32 start, end, rate, +0x10 animation}.
  trevorswing animations have +0x1c signature 0 in GTA (the ycd's; the job does not read it).
- Frame state (job +8), fields by the commands that read them: +0x58 default locals and +0x60 the skeleton's matrices
  (toSkeleton), +0x78 bone data 0x50 per bone (fromSkeleton), +0x80 parents, +0x88 hierarchy pairs, +0xb0 frame ->
  skeleton map (body from +0x30: u16 201/282/63 translation/rotation/scale counts, then {offset, bone}), +0xb8 its
  bytes, +0x50 the extra frame and +0xc0/+0xc8 the main -> extra map (copy 0x22da9e0), +0xd0 a third map, +0x98/+0xea
  float outputs, +0x90/+0xe4/+0x70/+0xe0 spring, +0 bounds (0x22d7870), +0xe6 bones, +0xe8 hierarchy entries,
  +0xf0..+0xf3 flags (toSkeleton's no-defaults, post commands, no finish, spring), +0x48 the output (+0x280 the
  block, +0x248 the frame).
- Bridge step 1 (tse_compose_bridge, ctests compose_bridge_{single,xfade,blend}): every enabled clip node's clip and
  track map replaced by ClipSet::rageClip (kind 1 and 2 objects built from clips.tsc, which now records the kind) and
  a trackMapBody map, the lifted job run against the captured objects: 0 differing words in the mapped pages (xfade 0
  of 46,064 8-byte words, the job writes 9,013; blend 0 of 64,990, writes 10,900; single 0 of 34,806, writes 6,691).
  Only the command records' sequence and map pointers differ, and they point at the engine's. The 0x70-byte clip
  matched: dive, move_p_m_two/idle (kind 2, 2 animations), the kick clips (6 candidates each: the x0/x50/x100 l50
  variants agree on every byte the capture holds). A clip start moved by 0.1 s gives 3,026 differing words.
- The 06:43 idle/walk/run captures use clips from dictionaries the import does not have.
- Bridge step 2 (same ctests): every Blend/Add subtree rebuilt as tse::mt nodes (tse/motion_tree.h) holding only
  the header (+0xa flags, +0xd type, +0xe disabled, +0xf silent, links) and its type's fields (decomp 22db0f0, the
  word probe agrees: Blend/Add +0x40 weights, +0x48, +0x60 weight, +0x71; Clip +0x40, +0x6c, +0x78, +0xd0, +0xd8;
  Filter +0x40, +0x48; Reference +0x50): single 20 nodes 0/34,805, xfade 37 nodes 0/46,062, blend 54 nodes 0/64,986
  words differ. Blend weights x0.9 gives 2,820 differing words. Walker (22dab30): silent nodes emit nothing,
  disabled ones an invalidate; flag 0x40 starts the walk at the second child (the 0x1f nodes' reference to their
  first), flag 2 keeps the output for references (0x22daf20 copies it when the target ran already).
- Bridge step 3: tse::mt::Composer (motion_tree.h/.cpp), the job's objects built by the engine for a frame layout:
  job record (staging 0xa000, +0x70 0xa000, priority 2), frame state with only +0x48 the output and +0xec/+0xee the
  mover offsets (flags clear: no skeleton, bounds, float outputs; the finish record frees the block), layout header,
  allocator (64 units of 1 << 13, one free-bit word), a no-op successor (0x12280). Probe of the captured job's reads:
  job +0/+8/+0x10/+0x18/+0x20/+0x50, layout +0/+0x10/+0x18/+0x30, allocator +0/+8/+0x18/+0x20, state +0x48..+0xf0
  (the skeleton fields only with +0xf1). compose_bridge: each Blend/Add subtree alone (outside references -> Frame
  node of the captured composed frame) composes the same frame in the captured job and in Composer: 6 subtrees on 3
  captures, 0 of 2612 words differ. Without +0xec/+0xee the locomotion subtree differed in 11 words (the mover
  delta went to offset 0).
- Bridge step 4: tse_game poses through GTA's job. PedComposer (anim.h) builds the task trees for ClipPlayer's layers
  (base pose as a Frame node; per layer Blend(w)[below, Blend(1, at full)[ref below, clips]], no outer Blend at full
  weight; three clips Blend(w2/sum)[Blend(w1/(w0+w1))[c0, c1], c2]), runs mt::Composer on pedFrameLayout and reads
  the bone lanes back. ClipSet::sample and blendPose deleted (ped_view poses through PedComposer). compose_bridge
  last stage: the captured task subtrees as PedComposer layers over Trevor's rest pose, every bone bit-equal: xfade
  dive at 0.75 0/282, blend dive at 1 0/282, the three kicks at 1 0/282. With an outer Blend at weight 1 the last
  two differed in 93/89 bones by 1 ulp and -0/+0: GTA drops that Blend once the layer is in.
- rt140 render through PedComposer (13:30): tse_game at 5eed4553 vs the bridge build, same pad and spot, 420 frames.
  Bone positions relative to the root: max 2.6 mm, median 0.3 mm. The root itself drifts up to 3.5 cm from frame 145:
  the 31 commits between the two builds change the mover (port/mover/standard.cpp, ground.cpp); the pose only draws.
  Both sheets identical (stand on the roof in the rest pose, no idle clip; jump, fall, swing over rooftops, land).
- demo28 4722 / demo30 4704, 4770: one-frame pose jumps of the whole skeleton (median bone turn relative to the
  root 20 deg; root 30-40 deg in and out) on the first frame of a TASK_SCRIPTED_ANIMATION started over one still
  running (AnimDriver::playBlend on a new handle). The nearest poses in demo28 are authored clip frames, not GTA's
  own fall pose. All other clip starts in both demos stay under 27 deg. Repro: plugin anim_blend takes blend in/out
  and starts a new blend over the running one (scratch overblend_session.py, gta5b).
- Overblend repro (gta5b, 13:42, scratch overblend_session.py; plugin anim_blend 70b7f5eb): intro -> flop (0.525/0/0.475)
  -> sling_high_2h, each started over the previous with blend in 0.25 s, phase held at 0. Bones log: the root turns
  96 deg in one frame (3357) halfway through the sling's blend-in; the body relative to the root moves 4.5 deg there.
  Held compose jobs (compose_job_overblend_{0,1,2}): GTA stacks the secondary-slot tasks, each new one as
  Blend(w)[everything below, its task] with +0x64 the rate (4 = 1/0.25 s); the sling's first frame is the second
  job of frame 477 (the forced update's), at w 0.059 over the flop at 0.659 over the intro.
- Cause: the clip data. Root (SKEL_ROOT) at t=0 through PedComposer: sling_high_2h (0.976, 0.016, 0.005, 0.218),
  pitched ~155 deg, 170 deg from the flop's (x0_l25 / x0_l50); it turns back to ~70 deg from the flop by its end
  (16 frames). rootmotion/web_swing_sling_high_2h.json has no rotation. A linear quaternion blend of two rotations
  170 deg apart turns 2 tan(85 deg) = 22.9 rad per unit weight at w 0.5: over a 15-frame blend-in ~87 deg in one
  frame (the probe's 96), over demo28's short sling blend-in the 40/83 deg pair at 4722-4723.
- MSM2 (dev/peter_swing_launch video frames 184-195, launch at 181): Peter stays upright through the sling (torso and
  head up, arms from one up to both up). So the 155 deg is relative to a hero frame that is pitched there; GTA's
  ped only gets the heading (host.cpp SET_ENTITY_HEADING), Output up/front (hero matrix in launch pull) is drawn by
  tse_game only. demo30 zip (air_sling -> webzip_jump_airpose): roots 48 deg apart at the start, the airpose root
  turns 45 deg in its first 0.1 s; milder, same blend.

## 10-02 15:00 Sprint_Vault_LR/RL in the class bake

- Sprint_Vault_LR/RL (0xf57f8c6e / 0xdb318ed2) are 1-D blends on Vault_Distance (0x76830dab) over
  sprint_vault_fwd_{0m,2m,4m,6m,6m_a,8m}; slow_vault, sprint_mount and sprint_dismount blend on it too. The class
  bake had no grid for it (all at 0.5), and bake_swing's duration_clip followed a 1-D blend's first child, so every
  vault baked to the 0 m clip's 3 frames. Now X_GRID Vault_Distance 0..8 m (1 m steps) and duration_clip follows
  the heavier active child (Graph.blend1d, shared with eval; 0x28dc4e0 interpolates the two durations, the baked
  clip is played by phase so only the sample count follows it): sprint_vault 3/3/6/6/10/10/15/15/20 frames at
  0..8 m. Other classes whose length changed (unbound blend input 0.5): beam_move_outro 57->67, crawl_move 27->26,
  crawl_towallfall 18->11, crawl_webzip_2h_pivot 11->15, slingshot_charge_idle_ground, stand_pivot_tosling_2h,
  water_slide.
- The host's lookup: 0x28ce180 -> 0x28d3aa0 makes a probe bound to the graph's current variables (Graph::Probe).
  SprintMountOnEnter runs it inside BaseOnEnter, before its Vault_Distance SetVar (port/state/sprint_mount.cpp:222):
  attach-port is checking which distance MSM2's recorded lengths belong to.

## 10-02 15:20 demo28 4722 snap: the sling clip's start pose, not the hero frame

- perch-issue (14:46): MSM2's hero up is (0,1,0) through peter_swing_launch's launch, so the hero-frame cause above
  is wrong. MSM2 source clips (scratch facing.py, a_body in MSM2 space): web_swing_sling_high_2h starts pitched over
  (tilt 155 deg, facing turned 178), sling_mid_2h at 121 / -169; both are upright by frame 8. That is the pose at the
  end of a swing (web_swing_rh_a's last frame: tilt 162, yaw 176). The flop is upright (tilt 13-43, yaw 0-6): a_body
  156-179 deg from the sling's first frame at every flop frame (root_gap.py, equal in MSM2 and GTA SKEL_ROOT, so not
  the retarget).
- MSM2 dev/peter_swing_launch (anim_request 0x28c7080, launch_requests.py): Web_Swing_Kick_LH_A at 5312 (swing
  processor), Web_Swing_Sling_Mid_2H at 5313 (launch processor 0x13a1b65), blend -1 (graph+0x68). demo28 4722
  started Sling_High (swing_exit.cpp:182, arc < 35) over the swing intro's flop. MSM2 crossfades with the same
  per-joint nlerp (AnimOp_Lerp 0x2930ce0), so it would snap too if it launched from the flop; whether it does
  (arc at the host's launch vs MSM2's) is the launch port's to check.
- 15:05 attach-port: head tse_game stopped at load ('no clip trevorswing@class/sprint_mount_rl_x300'), clips.tsc was
  the 12:11 import. Reimported (2251 class clips, 0 failures), mv'd over data/engine/cache/clips.tsc; build-head
  3dc2313c tse_game runs the street pad (170 -835 30.5 146) to 1204 frames. data/engine/bin/tsimport was the 10-01
  build (before the Clip kind, 00aed76a): rebuilt with engine/importer/build.sh. bake_classes.py now ends with that
  import (import_clips: 3 GTA clip sets + every trevorswing@*.ycd, renamed into place), as boot.py installs the GTA
  pack on every boot.

## 10-02 15:25 land4 air zips (user items 7-10), gta-host's land4-20261002-143108 (main 075ff7fb)

- Sheet data/scratch/anim-blend/zip_crop2.jpg (5033-5104, crops around Trevor): back to the camera, arms out,
  knees tucked through air_sling and webzip_jump_airpose; no inverted or folded limbs. Bones: in the airpose the
  body (pelvis -> neck) points along the velocity (head first), as the clip (tilt 62-78 deg over its first 50
  frames).
- Per-frame turns (demo_bones.csv, GET_ENTITY_BONE_ROTATION read as ZXY; XYZ/ZYX give 3x more spurious flips):
  first zip 5035-5036 root 47 / spine3 83 / head 77 deg in one frame, 6 frames into air_sling's blend from the
  swing-jump flip (body tilt 172 -> 35, the 4722 mechanism). Each airpose start (5043, 5103, 5177) turns the root
  26-37 deg on its first frame, then 20, 17, 10 (a ~4-frame blend in). Zips from the airpose (5091, 5160): <= 11.
- Video mapping: demo.csv qpc_us is CLOCK_MONOTONIC_RAW, demo_frames.csv mono_ns is CLOCK_MONOTONIC; map with
  demo.json clocks_mono_raw_ns + 18.4 ms as demo_video.py does (scratch sheet.py). A raw qpc -> mono_ns match lands
  seconds off (my first sheet showed an unrelated head-down fall).
- MSM2 blend-ins (testset.1002-1015/web_zip, anim_blendin 0x28dab40 xmm1, scratch blendins.py): Air_Sling 10521
  0.17 s, WebZip_Jump_AirPose 10530 0.05 s. The host's 4-frame airpose blend and the 5035 snap (6 frames = weight
  ~0.6 of 0.17 s, nlerp over a 140 deg pose gap) follow them.

## 10-02 16:25 demo32 air_zip root 82.7 at 4726 (gta-host 16:00)

- air_sling_fc2b934e1 (phase 0.65) -> webzip_jump_airpose: a_body 48 deg from the airpose's frame 0, 93 deg from its
  frames 2-3 (the clip turns the root 46 deg in its first 2 frames at 30 fps; scratch class_gap.py bakes both classes
  as bake_classes does). MSM2's blend-in is 0.05 s (10:15 entry). Simulated per-joint nlerp, linear weight over
  0.05 s: steps 21/33/33 deg at 16.7 ms frames, 62/32 at 37.5 ms. demo32 4726-4727 dt 38/37 ms: 2, 83, 12.
- Frame time: street 16.7 ms mean, 0 of 1533 frames over 30 ms; air_zip 20.7 ms, 86/500 over 30 ms; launch 65/600.
  Airpose entries at 16 ms frames step 38-42 (demo32 4794, 4868), land4 (before 2a40486f's forced anim update)
  26-37 at 12-20 ms: about the same degrees per ms, so the forced update does not double the first step.
- Sheet data/scratch/anim-blend/demo32_4726.jpg: crouched upright in air_sling at 4726, tipped head first at 4727.

## 10-02 16:45 sbs-20261002-155851 rt140_perch root 159 at 223 (sidebyside 16:24)

- Not the blend: clip, phase and the x50_l50/x50_l25 weights are smooth. At row 224 (frame 47227) all 282 bones turn
  the same 159 deg about world z and SKEL_ROOT sits 1.2 m lower; row 225 is back. 159 = the ped's heading (158.4),
  so that frame's bones read as if the entity had heading 0 and ~1.4 m less z. The entity row (x, y, z, heading) is
  smooth; drift_z (GET_ENTITY_COORDS at tick start minus the previous set) is 1.54 m there (0.15 around it).
- On screen (GTA capture, 69.5 ms latency): video frame 272 shows Trevor a body length lower, turned, for one frame.
  Sheet data/scratch/anim-blend/rt140p_224.jpg (scratch sbs_frames.py).
- Scratch flips.py over the last 30 sessions: one-frame whole-body flips during hosted traversal only here (and
  5 in sbs-20261002-003155, demo30 fall_land 5866-5874); the demo flips at host=gta are the segment teleports.

## 10-02 18:00 phase sync ported (0x28b9c30, row 87)

- .tsag TSAG0003 (anim/graph_data.py): per clip the built frame count (u16 +0x22), the motion frame count (motion
  u16 +0x44) and the i8 sync track (motion object, flags 0x100: packing 1 stride 32 byte 0x14, packing 0 stride 16
  byte 0xf, from mo + 0x7c + i32 [mo+0x3c]).
- Duration pass: each node gets a sync flag byte and a source record. Clip 0x28dc900: a new clip on a clocked
  instance (not +4 0x200 nosync) syncs to the instance's window +0x3d0; the hit start time goes to node +0x60, the
  duration to the instance's. Bi-blend 0x28dc2d0: child B syncs to A's record. 1-D 0x28dc4e0: a newly active A syncs
  to the source (else the window), B to A's record (flag 2: B does not consume the step). Random 0x28dd0a0: a new
  pick syncs. Index 0x28dd240: a changed index syncs when there is a source. Mirror 0x28dcdf0: source and record
  with lo, hi negated.
- Evaluate pass (AnimNode_Dispatch 0x28d75c0, after the phase update): clip records 0x28b8830 at the node's time,
  blends combine 0x28dd730 (i, j = 0xffff) or copy; Clock copies the root record to +0x3d0.
- Requests in the test set never pass a sync source (request params +0x20 unset on all hero requests), so Clock has
  no external sync. syncSkipped is removed.
- Event queries (fn_3257000) run on instances before their first clock (+0x3e4 = 0 in all 126 of swing_launch and
  peter_zip_wings), so the window is checked at RootDelta (anim_root) against the port's live instance of the class:
  whole test set 1016/1016 exact (phase, lo, hi, frac), 2614/2763 where the port instance's duration or bound
  variables differ from the dump (unrecorded variable writes, e.g. Sprint_VaultOver_Up's group clips). i, j are not
  compared: they differ where MSM2 combined two children with equal records and the port copied one
  (peter_zip_wings 6902, class d79d4d07's 1-D root); no consumer reads them.
- Same run: swing queries 24545/24545 (was 23453; 1092 left approx with syncSkipped), other callers 127356/151945
  (was 97706/118016), events 1250/1250, root deltas 3777/3779. Host tests on TSAG0003: sprint_mount_host,
  scaledledge_host, wallcrawl_host (46/46) PASS. anim_initanim_graph: the 3 high_swings +0x234 mismatches of the
  audit (port 3e90d34c, MSM2 3e911111), unchanged.

## 10-02 19:00 InitAnim RNG seed for side-by-sides (54ced0b5)

- SwingInitAnim's weighted pick draws from the game-wide xorshift128 0xc149df8, which other threads also draw
  from, so the host cannot reproduce it. sbs_host's msm2rec writes `_initanim.txt`: fn_132b040 pre 'rng' per call
  from script frame 0. The plugin's `initanim_rng` and tse_game's `--initanim-rng` hand these states to
  GraphSwingAnim::initAnimRng. The host's n-th InitAnim then starts from MSM2's n-th state; a host InitAnim past
  MSM2's count throws.
- testset.1002-1507/swing_launch has 1 InitAnim from script frame 0 (state dfdf91a6...). tse_game on
  peter_wallrun_up's pad (sbs-20261002-183812 start), frame 101: seeded web_swing_kick_lh_inverted_b (0x9477aa32,
  MSM2's pick at 5331), unseeded web_swing_kick_lh_inverted_a (0x0d7efb88).

## 10-02 21:10 GTA blend start (gta5b blendprobe-20261002-203735)

- Probe: Trevor standing, `anim_blend` holds clip A (air_sling_fc2b934e1) at phase 0.5 and switches to B
  (webzip_jump_airpose, 84 deg apart on SKEL_ROOT + pelvis), bones read at the start and end of each script tick
  (start = end within a tick: GTA poses outside the script). Weight = projection onto A -> B.
- With FORCE_PED_AI_AND_ANIMATION_UPDATE: linear at 1/T, but the first frame already has 2 frames of weight.
  0.25 s: 0.142, 0.202, 0.271, 0.338, ... 0.997 (+0.066 per 16.5 ms frame); 0.1 s: 0.344, 0.506, 0.667, 0.848, 1;
  0.05 s: 0.703, 1; cut: 1 at once. Without it: 0.865 off the A -> B line on the first frame (GTA's own pose), then
  a slow creep, so the forced start stays.
- The graph advances after CheckTransitions/OnEnter and before the motion, so an OnEnter request has weight dt/T on
  its frame and a motion request (the swing's kicks, regrids) weight 0 until the next frame. AnimDriver played
  list.back() at once with T, so GTA ran 1 (OnEnter) or 2 (motion) frames of weight ahead; demo38's zip exits
  (0, -39..-66, -34, ... deg) and 6380's 66 deg root step came from that.
- Fix: GraphSwingAnim::current() is the newest layer-0 instance with weight > 0, whose blend has always run one
  frame (dt/T); tse_game's ClipPlayer then matches the graph with T, and GtaClipSink blends over T + dt (first frame
  2dt/(T+dt), 1 on the graph's last blend frame).

## 10-02 Clip decoder (row 9 step 1, 9b37e404): oracle and mutants

- `animclip_oracle` (tests/assets): every clip the two hero traversal animsets depend on (Dag), the exe's
  AnimClip_Init 0x28b6a50 on a copy of the asset, dispatcher 0x28c5b40 vs `msm2::assets::AnimClip::Sample` at
  every frame, half frames, 24 random times and the duration (non-looping also -1, -0, 1e9, NaN): 3560 clips,
  379,392 samples, 84,016,417 joint samples, 1,138,176 checks (out bytes, mask, index map, arena mark), 0 mismatches.
- Mutants of animclip.cpp: quaternion norm grouping 6,902 mismatches (40 clips per set); padding word3 = 0 2,237;
  one override write dropped 6,660; loop wrap f1 = (f0 + 1) % n 17 on the full set (0 on 40 per set); B frame's
  denominator in place of A's and mask records ignored 0 on the full set: no hero clip animates the denominator or
  has mask records, so these two paths are unchecked by the data.

## 10-03 Pose VM and graph pose emission (row 9 steps 2-3)

- Samplers: AnimCmd_SampleClip 0x2933f30 always takes 0x28c4450 (SIMD, base pose 0x28c5c40: shifts >= 32 give 0,
  byte 15 and override values sign-extended). `AnimClip::SampleSimd`; `animclip_oracle` checks both samplers:
  3560 clips, 2,276,352 checks, 0 mismatches (was 3611 mismatches on Peter's joints 43/221 scale before the fix).
- Pose VM (3b325324): AnimOps_Run 0x2921c50 and the emitters lifted by re/pose/lift.sh; `pose_oracle` 2000 random
  trees, 10,000 checks, 0 mismatches.
- Start sync (f1ce4fe0): swing queries 24545/24545 as before on the full set; other callers (not a criterion)
  127356 -> 127349 exact, 135153 -> 134065 approx of 190362.
- Emission (9040e8bf): `Graph::Evaluate` is 0x28d75c0's dispatch with the emitters (docs/re/anim.md, Pose emission);
  `InstancePose` is 0x28da330 / 0x28db610; `Clips` resolves lookup keys in the hero's animset stack. animgraph
  compares the swing's 0x28da620 calls (anim_joint_anim) 64 bytes exact: air_tricks + corners_turns 399/417, all 18
  failures Miles (joint 226, a pure x rotation, 2-4 ulp in rows 1-2); Peter 303/303.
- Entity pose (for anim_joint_a/b, entity +0xd8): AnimTreeEvaluateJob 0x2922830 kind 0 runs AnimOps_Run(job +0xa0
  matrices, +0xa8 local, &job +0x80 (zeroed), +0x10 commands, &job +0x20 rig copy, +0x70, +0x78, u16 +0xc, +0xb0
  skeleton, arena); the job is filled by 0x28b3fc0 from 0x28cb1f0: matrices *0x3098620(skel +0xd8), local null, rig
  model +0x138, +0x70 = rig +0x28 (section 0x0AD3A708) + 0x10, +0x78 = 0x2b15b80(skel), +0xc = 0x2b15b30(skel),
  kind 3 when the buffer header has 0x40000000.
- Layer emission (433b8807): `Graph::Advance(dt, &emit)` emits 0x28d4b80's layer commands. 0x28b3fc0 runs no job on
  an empty buffer (node count +0x18 = 0, the first advance of a session) and the entity keeps its pose; without that
  rule AnimOps_Run read root op -1.
- Entity joints: 0x2b15dc0 (rig joint, anim_joint_a) and 0x2b15fe0 (locator, anim_joint_b) read the pose of the
  advance before the latest one: air_tricks + corners_turns 2684/2998 bit-exact; the latest advance 243/2998.
- Step 4: GraphSwingAnim(dir, msm2Dir, hero) runs the pose VM on the hero rig (`HeroModel`) every frameStart;
  JointA/B and posedJoint read that pose, JointAnim = InstancePose(current, 0) locator. JointTracks,
  anim/bake_joints.py and <hero>_joints.tsj are gone; tse_game takes --msm2 for the install.


## 10-03 Codex resumption: native pose/root and Miles (8115c32b)

- Preserved the dirty Cursor root-interpreter work, committed it and the saved entity-pose series; rebased the
  clean branch. All tests here run the shared headcheck builds, not a private whole-tree build.
- Root decoder needed .data translation scales 0x9efc190 and trigonometry coefficients 0xa019a90/0xa019b50 bound
  into the lift. Original __chkstk 0x50672d0 is stubbed only in the Linux oracle's mapped executable (Windows TEB
  is absent; the test's small stack is already committed). Generated root code has no unbound data addresses.
- Shared 8115c32b Linux/all targets + Windows plugin headcheck PASS. pose_oracle: Peter 1788 clips, Miles 1772;
  each 2000 random command trees, 14,000 checks, 0 mismatches (five pose checks + root q/t). Evidence:
  data/scratch/anim-blend/codex_pose.log and codex_pose_miles.log. Graph root replay now checks all 28 output
  bytes exactly, replacing the baked root-track tolerance. EvaluateAt clears both loop counters as 0x28db79d.
- Miles character id 0xca15752a is recorded in testset.1003-0354/web_zip anim_ia_char frames 9388/9432/9494.
  GraphSwingAnim loads his model and animset stack, passes his id to InitAnim; no Peter-only guard. Native paths
  do not require a baked GTA clip table. current() lazy-loads that oracle adapter. Miles run_host passes all five
  scenarios and deterministic hero matrices; evidence codex_run_miles.log.
- Native renderer API: nativePose()/previousNativePose() return entity matrices and joint hashes, including
  helpers, in MSM2 axes/row-vector convention. Suit model order/inverse binds stay the renderer's responsibility.
- seedPredecessor(class,time): after recorded tags/vars, request the real layer-0 class at zero blend, set time,
  evaluate InstancePose into entity/queued/prior poses. Requires empty layer 0. Lead owns seed parsing and applies
  this after graph reset, before OnEnter reads joints; sidebyside owns recorded predecessor extraction.
- SIMD sampled suite on shared e029339e: 2384 operations, 128,113,248 comparisons, 0 mismatches. Added min/max/cmp
  scalar doubles and blendv_pd; golden hashes updated for these and 36 existing shifts. The 12 unchanged exhaustive
  unary operations were not repeated. No graph verification claim: pinned 1003-0354 (32 sessions) run-to-end is
  underway; recorded modifier 0x2010037 aborts in abilities_ground. msm2-harness recorded ground-outputs with
  modifier lookup/application objects; analysis continues. Existing trick/fall events and entity/locator gaps remain.

## 10-03 Consolidated character scope: native modifiers and worn rigs

- Inherited character/cloth/audio trees were clean; no old source jobs remained alive. Preserved and resolved
  swing-port's PROGRESS append conflict, keeping both entries; normalization/HDR series merged ac18b8f6.
- Native modifiers: 0x293fa40 matches animset bone translations against the model rig by hash and sorts by target
  joint; 0x293fc90 builds sparse quaternion rotations/translation scales using 0x293ff10; 0x2940780 applies them
  to sampled local translations before rig remapping. Builder/application lifted into the existing VM. Heap/cache
  allocation is hosted; no correction arithmetic is replaced. Identity quaternion .data 0xa0199c0 is bound.
- Commands own a buffer-local modifier registry, reused by the pose and root interpreters. Clips binds each key
  to its first animset in the hero stack and that animset/model modifier; recorded node handles are game-pool
  identifiers, not host pointers. Unsupported unregistered handles still fail.
- ground-outputs identifies the hero target as hero_spiderman_base.model (234 joints), not the clip authoring
  hero_spiderman_body.model (233). HeroModel now chooses the default worn Peter/Miles models (234/240 joints).
  GraphSwingAnim's optional fourth constructor argument selects the chosen primary suit model; native current/
  previous pose pointers and hash ordering are unchanged. Rig retains the model asset id for modifier metadata.
- Shared 70fabf45 Linux/Windows build PASS. Modified command-tree oracle: Peter 1788 clips/2000 trees/14k
  checks/0, Miles 1772/2000/14k/0. Includes sparse corrections and root q/t. Modifier oracle: 100k synthetic
  builders/applications + all five hero/animset matches, 500025 checks/0. Original cache/heap/sort services are
  hosted; the numeric functions execute unpatched. Zero-match allocator case fixed before the passing run.
- Shared 88cfc708 Linux/Windows build PASS; anim_modifier dev/ground-outputs: 31572 hero object/index-prefix
  checks/0. Other model objects 859393, expected null id0 711361, no unexpected unreadable nonzero object.
  This checks the captured 0x90-byte object prefix and pointer offsets; full correction arrays are covered by
  the builder oracle, not this take (not dumped). Logs modifier_base.log, modifier_replay.log, pose_*_base.log
  under data/scratch/anim-blend.
- Full pinned 1003-0354 graph rerun on shared 70fabf45 reached all32 with no modifier abort: root deltas
  5131/5131 bit-exact; InstancePose locator matrices 3268/3268 bit-exact; swing queries 27223/27223 and event
  times 1150/1150. Still fails: fall-mode events 926/1085; entity joints 20482/23068 (diagnostic); delivered trick
  calls 5/5. 18 rc1/14 rc0, some zero-call sessions. Not graph/bone verified or Feel accepted. Saved all per-session
  exits/logs and totals.json under data/scratch/anim-blend/graph-modifiers.
- Correction to prior static-pose message: 0x2928fa0 remaps/fills local joints; 0x2928e40 builds entity matrices.
  Empty(0) remains the exact public bind-pose path.

Next: isolate entity pose scheduling/modifier paths and fall-mode delivery. Inherited cloth corrected finish-load
paths are retraced/relifted on engine-world; suit/take comparison running. Audio attenuation remains pending
against repaired hdr-ground; no game/render was produced by this work.

### 2026-10-03 12:25 — Bind-pose metadata and landing event payloads

Empty-only commands produce correct native bind matrices but no clip hash stream. Run now fills the public
Pose::hashes from the rig's model joints only when the stream is entirely zero. Numeric pose/root output is
unchanged. Published e27161f2: Peter/Miles 2000 modified trees each, 28000 checks/0. Logs
pose_{peter,miles}_empty.log under data/scratch/anim-blend.

The native transition-window event export includes AllowHeroTransitionEvent ad5d536a and Lock/Unlock
74afcc3f/cfa2c928. AllowedTransitions 6b90827d is an array of enum names in the asset, not a scalar; its
7-bit flag mapping comes from names .data9ac67d0 and values9ac67b0. da4dad75 merged e5d76f62. Rebuilt
both caches atomically: Peter20/Miles31 Allow events, no reachable Lock/Unlock. Every prior class, clip
metadata, sync stream, group and event stays byte-identical (parsed audit). Evidence
transition_export_audit.log. Landing hosting remains lead-owned; no new whole-set/Feel verification.

## 10-03 13:34 InitAnim input gap at high_swings5666

The remaining graph-env processor +0x234 mismatch is an event selection input gap, not clip-duration math.
Native class26558708 has duration3f111111 (0.566666663), no SwingTroughEvent875e46a8, and uses half-duration
3e911111. Last recorded AirTwist31b78a49 setter at5614 is3f04033e, while the native probe's binding at2a8
is zero. A probe on the published native graph with the stale value produces the unexpected event3e90d34c;
with zero it has no event and the same duration. Both probes preserve the other recorded bindings/tags.
The initial board finding said duration shortened; this was corrected after the isolated probe.
Evidence data/scratch/anim-blend/initanim_{timing,vars,allvars,probe}.log.

Requested fn132b040 PRE ia_vhdr/ia_vtab/ia_tags (graph [[rcx+f0]+50], variable header+70, table+90,
tags+158). InitAnim replay now prefers these captured inputs and validates pointer/count/readability. A
present but unreadable snapshot fails its own input checks without falling back to old setters. Legacy
recordings retain their comparisons and failure; separate counters identify snapshot and legacy calls.
Fresh snapshot replay remains pending the short capture. No runtime graph or event arithmetic changed.

## 10-03 13:36 Full local pose matrix API

pose::ModelMatrices(local, rig, parent) exposes native2928670 already used by AnimOps_Run. Full QST arrays
must match the selected model rig's joint order/count. Parent occupies native output[-1], so parent indices
and scale-inheritance flags use the same path as graph-produced poses. This is the character boundary needed
for the approved standalone GTA driving retarget and its later IK edits. No driving selection, timing, IK or
Game consumption is claimed yet. The lifter emits one new entry wrapper; 76/77 translated function bodies are text-identical after
regeneration (the output order changes). The other gains the current lifter's two signed-imul flag writes;
its data results are unchanged. Existing pose oracle now also rebuilds its
sampled local pose and compares every model matrix against native AnimOps_Run under random affine parents.

Published b4defc60 Linux/Windows PASS: Peter1788/Miles1772 clips, 2000 trees each, 32000 pose/root/matrix
checks total, zero mismatches. Random affine parents exercise the new API against native AnimOps_Run. Logs
data/scratch/anim-blend/model_matrices_{build,peter,miles}.log.

Fresh dev/initanim-graph-inputs on published b4defc60: all4 captured variable/tag snapshots readable;
processor20/0, table940/0, graph1/0, input checks4/0. Three other graph calls remain explicitly approximate
(random/nested/unavailable graph boundaries); this prefix does not close the historical whole-set failure.
Pinned high_swings5666 still fails1/14 graph checks and is retained. Logs initanim_snapshot_{fresh,legacy}.log.

## 10-03 13:56 Standalone driving pose adaptation WIP

The user approved GTA driving clips/timing/IK on Peter, standalone only (board13:09). DrivingRetargeter takes
GTA character-space object matrices in imported ped bone order and the selected MSM2 model/rig. It reads the
existing anim/bonemap.tsv; its55 mappings share the same rest aim/side alignment as the inverse GTA-host
adaptation. World rotation deltas transfer through the rest alignment, aimed bones follow their source
segment, leaf alignment follows parents, and unmapped local transforms stay at the selected rig bind.
Root offsets use target/source leg length; actor/seat placement remains the caller's parent transform.
Native2928670 rebuilds the target model matrices. Source bone->target joint lookup is available for the
native solver adapter. This is a pose boundary; vehicle clip selection, task clocks, seat attachment and
final hand/foot IK remain open with engine-ambient. Game consumption remains engine-render-owned.

Installed asset inventory:111 veh@std@ dictionaries,29 driver-seat sets. Scratch import of7 sets (base,
enter_exit, idle_a..e) contains90 clips/181 animations. No shared cache was overwritten. Native GTA clip
oracle:24187790 evaluations +11765 mover samples +200000 extractor +36200 mover delta checks, all zero
mismatches. Logs driving_{catalog,clip_import,clip_oracle}.log under data/scratch/anim-blend. The new adaptation
test samples each source clip at17 times and checks every mapped aim's world direction on each target rig;
no native Peter-driving reference exists for the approved adaptation. Validation pending the shared build.

## 10-03 14:07 Rig-order joint metadata

The driving adapter's bind check exposed a public pose lookup error on both heroes. Native2928fa0
remaps locals and model matrices into rig joint order, but2928e40 copies the sample hash stream without
remapping it. Empty(0) can return nonzero sorted hashes, so the earlier all-zero fallback was insufficient.
Run now labels every matrix from the original rig joint table; its native numeric arrays remain untouched.
The pose oracle compares every public hash query with the corresponding original executable matrix for
every tree. Retarget tests and native pose/root/matrix checks are running on the corrected shared build.

The first eight-frame skeleton sheet exposed a driving origin mismatch: the target inherited MSM2's standing
a_body bind height above GTA's seat origin. The adapter now anchors a_body at the leg-scaled source SKEL_ROOT
position under the caller's parent. This lets the native GTA actor/seat transform remain the attachment origin.
Expanded checks cover root placement and a translated, 90-degree turned seat on alternate samples.

Shared5ca84709 pose/root/matrix/hash queries: Peter484000/0, Miles496000/0. The full pinned32 graph rerun
is numerically unchanged (root5131/0, instance locators3268/0, swing queries27223/0, event times1150/0,
trick5/0; fall mode159/1085 failures, entity2586/23068 failures). The direct hash fix does not close the remaining recorded entity timing/modifier gap. Logs graph-joint-order/*.log.

Shared8d06014b Linux/all-targets and Windows plugin PASS. Both heroes:90 stock clips x17 samples =1530
poses each,65790 aim/root/seat checks each,0 failures. Maximum aimed-bone direction discrepancy is0.001380
deg Peter/0.001417deg Miles, including the translated turned seat. Inspected driving_sheet.png (eight
frames): both skeletons follow sitting, left/right steering, reversing, braking, horn and entering/exiting.
The sheet is a skeleton diagnostic; no textured frame, native task/IK integration or Feel claim. Native clip
composition oracle and native target matrix oracle provide the two exact boundaries; the retarget is the
user-approved adaptation between them. Logs driving_{peter,miles}.log, driving_retarget_build.log.

## 10-03 14:27 AllowRunTransitionEvent graph export

Lead's native RollLand subscription uses1f2f2bea (AnimMotionRunEvent12c5b50), which the graph cache omitted.
Added its payload type to the existing exporter. Both caches rebuilt into scratch and were atomically replaced
only after all prior class records/clip metadata/group records/events compared unchanged. Peter9 new events,
Miles8. Payload fields observed:768256de=0,8e660680=0 and4e2c3285=1; empty payloads are retained.
Audit/logs data/scratch/anim-blend/run_export_audit.log and {peter,miles}_run_export.log. No new format or
animation substitute. Native Ground/RollLand scenario regression is running with the rebuilt caches.

AllowRun export merged01ee194c. Ground_host from sharedcc79670b passes with both rebuilt caches (0.28s).

## 10-03 14:36 Remaining native graph stack evidence

Scratch crossfade_probe instruments the existing replay without changing its runtime inputs. Peter rt140 and
swing_launch first captured Fall requests each blend0.25s in the empty replay versus native0.05s, confirming
unrecorded initial history. Later rt140 entity differences4966-4967 remain despite matching recorded blend
seconds. Swing_hang has later fade differences at missing class requests (for example5950 d7ab2a8d).
Full108 installed hero animsets scanned for the14 unique missing class hashes printed across pinned32 logs:
CornerBump_* lives in hero_peterparker/peter_base.animset; native combat sets provide SwingKick/Dodge_* and
aggro classes. Master spiderman_base supplies Crawl_Idle/Crawl_Move_New/WallRun_L_ToCrawl_R absent from
our Miles stack. No stack order changed: the original stack precedence was explicitly inferred, not traced.
Native28f8cb0 reads the active stack at graph+f8: count byte0, enabled mask+4,0x30-byte entries at pointer+18.
Entry+8 is an animset record, generation/cookie at+10 must equal record+8. Native28f79c0 reads its sorted
16-byte class lookup table at record+58, count+60. Header count+first16 class hashes can fingerprint the
installed sets and their native precedence without oversized dumps. Requested this at the next naturally
captured Swing entry (eight slots), plus anim_advance pre regs for actual graph dt; harness owns the spec.
Logs/inventory data/scratch/anim-blend/{crossfade_probe.log,missing_graph_classes.json}.

## 2026-10-03 16:12 — seeded reverse-jump predecessor in the GTA adapter

The repaired native entry at dev/swing-binding-inputs row364 names layer-0 class9675a569, Web_Swing_Reverse_Jump_High, time0.567176163. It already exists in Peter's exported native graph and emits a single web_swing_reverse_jump_high_spiderman clip node; native seedPredecessor/InstancePose succeeded. The later AnimDriver::update lookup failed because the class is neither a previously recorded REQUESTED entry nor a hex constant in ported state sources. Added the observed predecessor to anim/bake_classes.py's existing request list. This changes only the GTA oracle adapter, not graph animset order, root motion, pose evaluation or native playback.

Rebuilt the existing adapter:641 classes/2260 clips; class9675a569 yields87 frames, GTA YCD roundtrip0.0000deg, existing retarget bone-direction worst10.482deg at SKEL_R_UpperArm. The importer atomically replaced data/engine/cache/clips.tsc, including all10 existing generated dictionaries and three stock GTA sets; rc0. Evidence data/scratch/anim-blend/seed364-class.log and seed364-bake.log/exit. No render, physics match or Feel claim. The harness owns the bounded row364 rerun.

## 2026-10-03 16:53 — complete swing-family GTA adapter export

The bounded row364 retry passed its predecessor but next requested83701a90,
Web_Swing_Jump_High_3_ReSwing_Intro. Extended the existing family export to all playable
layer-0 Web_Swing_*/Web_Reswing_* classes in the current stack, alongside the existing
trick families. Removed the redundant explicit reverse-jump request. This exports127
previously omitted classes without changing native graph resolution or the inferred stack.

The neutral grid of Web_Reswing_FromMidJump_2LH exposed a straight inactive arm in the
GTA contact correction: contact exists only on frames15–23, but the solver previously
normalized a zero elbow plane on earlier frames. The guard leaves only singular inactive
frames untouched and preserves the original solver on every nonsingular frame; active
singular corrections still fail. Retarget errors now include dictionary, clip and source.

All127 added classes and their mode/X/Lean grids evaluate finitely. The previous2260
clips/106758 frames/23486760 float32 quaternion words compare exactly, with zero double
delta and identical root-motion JSON. Full rebuild/import rc0:768 classes/3265 clips in
the class dictionary, all10 generated dictionaries and three stock GTA sets retained.
Seeded83701a90 has10 frames/five Lean clips; YCD roundtrip0.0000deg for each.
Evidence data/scratch/anim-blend/{retarget-family-fixed,retarget-existing-check,
swing-family-fixed-bake}.log. The harness owns the next bounded retry. No render or Feel claim.

## 2026-10-03 17:06 — actor-defined native animation stacks

Fresh dev/swing-contexts has three native Swing entries at rows100/301/481. Graph+f8
has12 active slots/mask0xfff, rather than the eight slots the initial spec captured.
Slot0 has no classes and six lookup keys; its dynamic asset ID is not a named DAG asset.
Slots1–7 match the installed actor's ordered Vehicle/Traversal/PeterCombat/Base/Swim/
Interact/SuitPowers sets by asset ID, entry cookie, class count and16 sorted keys.
Three entries/21 named slot matches/369 exact checks pass. Slots8–11 and the local
lookup keys are requested at the next natural take, not assumed captured.

The typed AnimControllerComponent.AnimSets is serialized in each body actor.
Section135832c8 contains32-byte component descriptors: name offset+8, property DAT1
offset+14/size+18. Section6d4301ef anchors the existing serialized-object alignment.
Reader uses that descriptor and the existing object parser, validates section bounds,
and preserves the named asset order. Peter lists11 sets; Miles13, with his own vehicle,
traversal, combat, base and interacts before/shared with Peter's counterparts. Native
28f8cb0/28f9460 resolve from the first enabled matching slot, checking entry cookies.

Replaced the inferred two/three-set lists in both C++ and Python with actor-derived
lists. Existing traversal pose oracle retains its explicit authoring sets and coverage;
modifier tests now cover every configured set. The asset test fingerprints all24 ordered
paths against the independent serialized-object reader. Graph export handles the
observed empty AllowedTransitions null array (count0) as an empty mask, preserving all
nonempty enum validation. Scratch export rc0: Peter2708 classes/5141 clips/536 groups;
Miles3121/6040/657. Shared caches have not yet been replaced; build and replay pending.
Evidence data/scratch/anim-blend/{actor_animsets.json,actor-stack-paths.json,
actor-stack-audit.log,actor-stacks/*-export.log}. Dynamic local overrides and the
remaining initial-history/entity/fall mismatches remain open. No verification claim.

Shared715709f0 Linux/all-targets+Windows PASS; asset reader PASS, Peter484000/Miles496000
pose/root/matrix/hash checks0. Expanded modifier fixture initially assumed every set had
an authoring skeleton; optional sets lackD614B18B. Shared000a09e5 fixture now compares
these against native293fa40(null source), which returns null, rather than skipping them.
All24 configured sets plus100000 random modifier cases:500112 checks/0. Repaired fresh
ground-outputs+swing-contexts modifier replay35916/0;868860 other model objects remain
outside these two default rigs,732673 null returns/unreadables explicitly counted.

The first graph isolation used a symlink for the recording root; kernel resolution of
recordings/../anim reached the shared old caches. That32-session control completed and
all numeric counters are identical to the previous graph-joint-order run. The corrected
actor-replay root is a real directory with child session symlinks and fingerprinted new
caches. Pinned1003-0354 completes all32:14 rc0/18 rc1, no aborts. Swing27223/0, event
times1150/0, sync windows1654/0, roots5321/0 and locators3268/0. Fall events153/1084
mismatch (previous159/1085); entity joints remain2586/23068 mismatches. Remaining missing
classes are the four CornerBump variants from the civilian Peter base set, outside the
default actor's configured list; do not append that set without a native activation trace.
Fresh swing-contexts: Swing773/0, events15/0, locators63/0; fall1/9 and entity25/556
still fail around the three entry blend windows. Logs actor-replay/{summary.json,*.log}.

New source changes only two prior Peter classes and one prior Miles class (native
Vehicle priority: Falcon_Ride_Idle; Peter's Portal_Pull_North likewise changes source).
All prior classes remain available. Two old clip records cease to be referenced; Miles
gains six previously missing groups plus one corrected clip metadata record. Synthetic
local overrides still await six keys. Reader branch queued before shared-cache activation;
the harness must retain exact graph fingerprints for its bounded/full runs.

Actor-stack bundle376ad1aa merged as a7d5242d with Linux/all-targets and Windows
headchecks passing. After the harness confirmed immutable run13 and bounded-input
copies, atomically activated both graph caches and class labels at17:33. Peter2708
classes SHA256 cf0caae8457f555c98ecf96bfa8461ca79046ded187fc82760800dbee071b083;
Miles3121 classes d48667ce636d2b95ba5c2aaf06528d1d999f584e3b30b2451ded8f53706450b5.

## 2026-10-03 17:47 — replay the captured native animation delta

The replay now uses anim_advance's captured xmm1 when its pre-register dump is
present, matching28d4560's native argument. Requires a readable full register
dump and the selected hero graph pointer; malformed current-schema inputs fail.
Older marker-only recordings retain the explicitly counted frame-clock input.

Shared2b438aa2 Linux/all-targets and Windows headchecks PASS. Fresh swing-contexts:
580 native delta inputs, all bit-identical to frame delta; zero legacy inputs.
Swing773/0, events15/0 and locators63/0 remain exact. Fall1/9 and entity25/556
mismatches remain at the same entry windows; the delta did not explain them.
Pinned1003-0354/peter_fall_rt140:388 legacy delta inputs, roots6/0 and locators4/0;
entity2/260 mismatches unchanged. No runtime numeric change or verification claim.
Logs data/scratch/anim-blend/advance-dt/{headcheck,fresh,peter_fall_rt140}.log.

## 2026-10-03 18:34 — native suit joint maps and entity binding

SkinManagerBase::BuildJointMapAndUnMatchedTrees365d4f0 builds matching joint records
and unmatched branch records from the source and target primary Model+138 rigs.
The native365ff40 consumer copies matching matrices, or with part+754 bit4000
calls2b1aaa0 to apply a joint-world transform to its contiguous descendants.
Bit2 uses the original mirror-pair lookup and mirror matrix. QST tree records,
hash lookup, inverse and descendant placement execute the translated functions;
allocation, model handles and writable-buffer placement are host boundaries.

The original consumer passes an unmatched tree's stored target INDEX to2b12a70,
whose lookup is by HASH. Preserving this native miss is required: the first
index-placement interpretation failed896/1512 comparisons. Corrected code
matches all installed rigs, and14 controlled low-hash copies reach the non-miss
branch without replacing the original callee. Target matrices retain their
prior state; initialize once through native part creation and apply subsequent cloth or
other native modifiers before skinning. Unmapped indices report actual write
coverage, including hash misses; they are not guessed body joints.

Sharede29b9545 Linux/all-targets and Windows headchecks PASS. Original builder
and frame vs port:21 installed suit rigs x4 modes x32 frames, plus14 controlled
branch rigs,4480 frames/28,309,504 matrix words/5040 comparisons/0 mismatches.
Includes random source matrices, world actor frames, mirrored mapping and
cloth-like perturbations of prior target matrices. msm2_suits_test resolves all
264 looks PASS. Lifter vextractf128/i128 support covers the emitted tree QST
matrix; native and portable extraction fixture11.2M words/0 (memory/register,
selector high bits, alias and upper-register clearing).

SuitPart.skinFlags reads SkinItemConfig's six bools;3650ba0 maps SkinToHead=1,
Flip=2, Mirror=4, ApplyOverridesToHead=8, ApplyOverridesToBody=10hex and
UpdateChildJoints=4000hex. Native3952180/3954be0 zero these defaults; all269
installed catalogue parts omit them. Normal suit parts therefore use mode0,
not a guessed descendant mode. SkinBinding currently supports pose modes0,
2,4000,4002; alternate source, duplicate mirror part and locator attachment
paths remain explicit unsupported modes. Rig references must outlive the
binding. Renderer owns integration/current-prior retention; cloth hosting and
actual gameplay capture remain open. No bone-for-bone/Feel verification.

Evidence data/scratch/anim-blend/skin-binding/{headcheck3,oracle3,suits3}.log,
skin-{flags-setup,default-load,default-fill,runtime-flags}.s and independent
suit-binding-configs.json. No game or render performed for this change.

## 2026-10-03 19:06 — native part creation before cloth

SkinBinding::Initialize reproduces365dd61..365df6f:2b13db0 copies ordinary
hash matches and restores unmatched matrices by inverting their inverse binds.
For each native selected-list joint, an unmatched child whose parent exists in
the source gets its local QST*source-parent matrix placed through2b1a990,
including contiguous descendants. Bit4000 skips this creation block. Mirror
mode does not affect creation. The returned helper-placement flag selects the
part's later cloth flags88/08. Empty0 alone is not complete native creation.
InitialJoints(Dat1) reads the default instance+94=ffff list, first811902D7 entry
pointer+18/count+3e; selected runtime looks supply their actual list explicitly.
Source/target matrices stay in model space; rig references must remain alive.

Sharedee2da55a Linux/all-targets and Windows PASS. Original creation block runs
with its real stack/register context, leaving before ownership/cloth allocation:
21 installed +14 controlled rigs,4 modes,actual/empty/reversed lists,420 cases,
2,654,016 matrix words/112 true helper flags/0 differences. Subsequent native
frame comparison remains4480 frames/28,309,504 words/0; combined5880 checks/0.
The first oracle harness used a call into a block without its own return slot;
native callees overwrote that shadow slot. Corrected jump-in/jump-out context;
no initialization arithmetic was changed. Logs skin-binding/headcheck5.log and
oracle5.log. Renderer consumption and cloth activation remain open; no render.

## 2026-10-03 19:15 — actor cloth settings and native creation flags

Generic ActorComponent reader replaces the animation-only component parser;
ordered ActorAnimsets fingerprints remain exact. LoadPhysicsConfig consumes
PhysicsComponentPrius's teleport distance,settle iterations,settling frames,
settle-on-spawn fields with original2f27800 defaults16/8/1/false. Both heroes'
installed actor objects serialize only distance2 (independent Python reader
cloth-actor-config.json). Model allocator's actual default squared threshold
is256,not hero4; Config now preserves this native default.

BodyConfig executes the native square/minss/steps/frames/OR-bit3 semantics;
PartConfig uses Initialize's actual placement result to select88/08,overwrites
squared threshold/steps,and retains warmupFrames/pad. Sharedf2361166 Linux/
Windows PASS; native allocator/defaults and isolated original component/body/
part blocks:1,200,014 checks/0 across400k random/special cases,both FTZ modes.
Actual first owned cape config matches8 bytes,5025 hero fill calls selected by
existing model/remap reader. First capture check incorrectly selected an NPC;
fixed ownership selection,no tolerance change. Native allocator's memset is
an explicit CRT boundary. Assets PASS; warm-up cloth300 frames/16,058,400
words exact; creation cloth_take10048/0 unchanged. Logs cloth-config/oracle4,
assets2,cloth,take2.log. Cloth frame hosting/control/wind lifecycle remains open.

## 2026-10-03 19:43 — hero gravity control and actual world simulation setter

Native HeroClothGravityManager106c260 is ported with explicit TM+801 bit1,
scaled actor matrix/YZ scale and controller vf12 flag inputs. Preserve high
component flags; root-space default,actor-axis direction,TM world transition
and no-write repeats match. ModelsPlaced106c160 resets world gravity. Wind
callbacks1162690..26c0 preserve unrelated flags and only Start wakes update10.

This exposed an existing Rig::setGravity(false) omission:joint tracking cleared
but simulation gravity never changed. Exported existing lifted2bdf700 through
Calls; it writes every native simulation parameter. World mode retains the
record's joint-space a4/b0. clearJointGravity removes tracking without inventing
a world input from stale a4. Capture replay now uses it when bb bit2 is absent;
first hero frame2619 has cc/a4=0,then all5024 frames have bit2/root -9.8.

Shared982c05c9 Linux/all-targets and Windows PASS. Original manager chained
1.2M frames/4,262,166 target commands:20,034,644 checks/0,both float modes,
random/special actor/scales/controller/TM inputs;62,054 held world-mode frames.
Initial oracle lacked identity Cinitializer294fa0 (file only first diagonal1);
running the original initializer fixed no-actor comparisons without numeric
port changes. Native/translated root/world cycle300 frames16,058,400 words0;
wind source5,273,907/0; creation cloth_take10048/0. Incorrect initial replay
using a4 as world input failed5024 frames; retained failing logs,corrected input
space restored all10k checks. Logs cloth-gravity/{control3,cycles3,take3,wind}.log.
Renderer/traversal must supply native state/control inputs before runtime cloth
claim. No render/Feel result. Suit teardown and extra message routes remain open.

## 2026-10-03 20:12 — native readiness and ended-layer masks

Held Run in the actual Game images is Walk_ToJog76742f5b with an unresolved
96c07181 group: GaitIndex06341694=4796a3f6 and Awareness5398d53b=f467ab84
are both required, but the host only supplies GaitIndex. HostRun's old class-
exists availability and unconditional Ready accept the empty 1/30s result.
Lead owns adapter changes; awareness must come from its actual native owner.

Graph::Ready implements28d7b40's selected-clip identity query, with native
FNV1 byte ordering and empty sentinel, preserving the caller's node/clock/tag
state. Query oracle runs original28d7b40/28db610/node dispatch/clip emission;
pre-resolved node duration28d9da0 and sync-record lookup are explicit inputs.
Peter/Miles five ground classes,64 tag/axis cases each:640 exact results,
198 empty and442 resolved, including both Walk_ToJog tag requirements.

AdvancePhase ports28dbb30 including omitted nonloop ended bit24, NaN/zero dt,
float truncation and wrapped flags. Graph::Completion caches28d4560's ended
and settled layer masks after Advance; graph requests leave them unchanged.
Shared558ce056 Linux/all-targets+Windows PASS. Original clock600k cases in
both FTZ modes,10k original layer-mask calls including12,871 fading-only
layers/4,436 settled layers,query checks:3,022,049 comparisons/0 mismatches.
Logs graph-ready/{headcheck,oracle}.log. Existing full-set graph failures remain;
this is native query evidence, not whole-graph or visual acceptance.

## 2026-10-03 20:25 — Hero::Attitude native awareness owner

Awareness is not an Omni component on the playable body: HeroEnvironmentManager
vf0 at1094d38 dynamically adds Hero::Attitude (class b1f0610). Attitude vf0
f09960 registers in HeroPointerCache+2a8 and initializes mode+50 to0. Its phase B
f0a370 writes kAwareness5398d53b: passivef467ab84 for mode0,aggressiveb5f3b93b
otherwise,only when the graph exists and its tag differs. An existing graph
with no tag reads0; API nullopt means graph pointer absent,not unassigned key.

Ported native initialization,preparef0a0e0,selectf09cf0,array phase A f09bb0,
phase B f0a370. External component/virtual results are explicit inputs with
native offsets; no movement-derived stand-ins. Preserves timers,mode changes,
no-write branches,NaN comparisons,global unscaled frame time versus scaled dt.
Lifecycle registration remains the host's job; signal handlers are not yet ported.

Shared32e353e4 Linux/all-targets+Windows PASS. Original2,256,000 calls including
4000 retained32-frame chains in both float modes:3,727,589 checks/0 differences,
143,589 native graph writes. Controlled query/virtual boundaries only; all
Attitude instructions execute in the original image. Logs attitude/{headcheck,
oracle}.log. Lead owns actual Run/Attitude integration and fresh visual check.
Graph query fresh swing-contexts remains773/773 timing,15/15 events,63/63
locator; known1/9 fall events and25/556 entity failures unchanged,not verified.

## 2026-10-03 20:29 — authored suit audio data boundary

SuitPart retains source item path and per-item ordered SwitchGroupList,
ConduitOverrideList asset paths and RTPCList authored ConfigNodes. No switch
deduplication or inferred RTPC values: the installed Mysterio parameter has
only ParamName. Audio lifecycle/application stays character-audio-owned.

Shared43225ac8 Linux/all-targets+Windows PASS. Existing full catalogue test
resolves264 looks/794 parts with244 switches,260 conduits and4 RTPC entries.
Independent Python traversal of assets/dump_configs.py JSON gives identical
ordered FNV64 digest0c38b6b7ba109b44. Existing suit/model/variant/localization/
selection checks pass. Logs suit-audio/{reference.json,headcheck,test}.log
(reference.json is the independent data summary). No audio mix/runtime claim.

## 2026-10-03 20:46 — native blend clock and complete actor-stack capture

Original28d5050 comparison covers50,000 retained graphs, layers0/1/23,
1..6 slots per layer, blend/held/additive/auto-out flags and current selection.
It exposed the missing28d50a8 max(dt,0) before weight updates: negative dt
ran the port backward. Phase clocks intentionally retain their separate input.
Shared eddcc3ff Linux/all-targets+Windows PASS;1,727,910 comparisons/0 after
fix (24,466 before). Logs stack-complete/blend{,-before,-headcheck}.log.

Fresh dev/swing-ray-position captures all11 configured Peter actor animsets:
three entries,33 slot headers,591 class/count/mask comparisons/0. Dynamic slot0
has no classes and six lookup records. Replay timing1026/1026, events15/15,
fall10/10,locator32/32,current5/5; entity604/624 and other2292/2303.
Remaining entity failures occur at Swing entry/fades. Captured blend durations
match there; applying full captured vars/tags at each entry leaves20 failures.
Negative-dt fix does not explain these positive-time failures. Per-session
logs/audit and scratch diagnostics are under stack-complete; no full-set claim.

## 2026-10-03 20:59 — command mixing and replay setter coverage

Extended graph_blend_oracle runs native28d4b80 over28d5050's actual entries,
with prepared empty-child output at28db140. Native mixer and command emission
remain original. Covers single/multiple layers, additive, normal/difference,
event flags, removal and empty graphs. Four nullable command-buffer pointers
are compared as buffer offsets; command bytes/stack/header otherwise exact.
Shared643503a7 Linux/all-targets+Windows PASS:50k cases,1,619,018 checks/0.
Initial fixture compared absolute buffer pointers; correcting only pointer
ownership restored exact equality. No mixer arithmetic change was needed.

Replay setters now dispatch by native RVA across state-specific hook aliases;
AirDodge ad_rate28ce590 was captured but ignored. Published643503a7 fresh
swing-ray-position:other queries2303/2303 (was2292),Swing1026/1026,events15/15,
fall10/10,locator32/32;entity604/624 unchanged. Full pinned32 rerun follows the
input-reader change. Harness has bounded hero-only command capture contract
in stack-complete/emission-capture.md for the remaining transition windows.

Next cloth ownership: located record removal2bdf800 (world remove454e4f0,
wind reference release,record arrays/QST buffers/bitsets/map cleanup) followed
by world destructor454c1c0. Scratch original teardown after Peter warm-up and
two frames returns;23,989 traced instructions saved under cloth-lifetime.
Port/destructor/allocation lifecycle checks still pending,not runtime evidence.

## 2026-10-03 22:10 — Cloth frame completion and owned lifetimes

Rig now finishes a pending frame, removes its record through native2bdf800,
then destroys the world through454c1c0 before freeing owned object storage.
The callbacks retain model/tagfile/record buffers until their native releases
complete. Heap counters independently cover the original and lifted allocator
boundaries; shared TLS/lifo and caller-owned world storage are excluded.

The full finish-frame2be0880 was missing: it waits for the completed tasks,
finishes the world, frees system+27880 frame scratch, then writes joints through
2be1920. Added beginFrame/finishFrame split so the oracle compares transient
vertex storage before native release and retained joints afterward. No skipped
values or tolerance changes. An initial dangling-buffer comparison was corrected
at this native lifetime boundary; the old post-joint entry alone leaked9232B/frame.

Young Peter exposed a second ownership gap: the raw static task graph had no
4798040 constructor/4798b60 reset, so dependency edges at+328/+330 accumulated
until a131072B allocation after frame3268. Each synchronous batch now constructs
an actual0x4c8 hkTaskGraph with its native inline arrays, runs tasks, resets and
destroys it through4798b60/47980b0. The original functions independently restore
the baseline over two3600-frame Young runs. No generic free/reset stand-in.

Shared bcebaf38a Linux/all-targets+Windows PASS. Cloth oracle/lifetime/Young
lifetime/gravity CTest4/4 PASS. All21 suits x3600 plus both full takes3394/5025:
1,605,936,920 float words identical; all23 tear down to the initial heap count.
Peter32 short warm-up lifecycles and Young2 long lifecycles retain separate
regressions. Cape creation dev/cloth-arachknight2 remains10048 checks/0.
Logs cloth-lifetime/{headcheck4,cycles4,suite4,take4}.log and data/cloth/lifted.
This is allocation/simulation evidence; Game per-frame hosting and rendered
cloth on native suit poses remain pending.

## 2026-10-03 22:10 — Authored clip audio payloads in native order

Common ConfigNode retains serialized type/rawbits/nameHash/stringHash alongside
existing semantic values. ClipEvents reads the native DBF17DE9/6962F7DE event
tables without reordering, with typed optional Sound/Footstep/Dialog accessors;
missing authored fields stay absent. Clips::Events lazily combines those audio
payloads with the existing numeric traversal rows, requiring every traversal
row to match native type/group/kind/time/order. GraphSwingAnim binds its retained
Clips reader; TSAG0003 and numeric recording replay are unchanged.

Shared4dda3bcb3 Linux/Windows PASS; clip_events170068 checks/0. Independent Python
Reader payload digests Peterb4fcad348f831a34/Miles843543866fe2fab0 match every
configured clip key:Peter5141keys8478Sound/4288Foot;Miles6040keys10012/4719.
Traversal7406/9304 event rows and100 leaf classes/6000 clock frames preserve
legacy event order/time exactly; host/assets/suits regression5/5PASS. Configured
clips contain no Dialog rows, so no actual dialog playback claim. Sound IDs and
names coexist in8105 Peter/9562 Miles rows; each hero has one zeroID/emptyname,
373/450 rows omit both, none are id-only/name-only. Native constructor/loader
finalization and audio event handling remain character-audio-owned. Evidence
clip-events/{events,regression,reference,digest}.log and reference.json.

## 2026-10-03 22:10 — Pinned graph run finished

Shared643503a7 all32 testset.1003-0354 sessions completed separately:14 exitPASS,
18 exitFAIL, no aborts. Swing27223/27223,events1150/1150,locator3268/3268,current
759/759; entity20495/23068,fall931/1083,retag56/57. This replaces the earlier
25/556 fresh and2586/23068 old totals as the current pinned result; full graph
still fails. Native layer mixing/setter fixes are published86ba02584. Bounded
hero command emission capture is installed for the next natural/daily take;
no unchanged replay or new game take requested. graph-set-643503a7/summary.json.

## 2026-10-03 22:44 — Simulation-owned native suit poses

`pose::SuitPose` owns its source Rig by installed AssetId and each ordered
SuitLook target Rig, SkinBinding, current/prior model matrices and cloth
instance. `Advance` runs binding and native cloth once per simulation step,
even when rendering is skipped. PhysicsComponent configuration and initial
gravity are explicit caller inputs; omitted subsequent gravity/wind commands
preserve native no-write behavior. Part creation uses native Initialize and its
helper flag before PartConfig. Actor/mirror pointers are consumed only by their
native part modes. Game and Renderer hosting remain lead/engine-render-owned.

The installed Havok section alone is not a cloth predicate: twelve body models
have Havok data without a remap. Native365dfe3..365e000 requires both the
hclClothContainer and remap links. This gate is now used by PartPose. New
original traces cover no-helper settling2be0380 and the second wind slot's
2bd776f branch; neither is skipped or replaced.

Shared78abc9536 Linux/Windows PASS. CTest suit_pose_test/suit_part_pose and both
hero pose oracles4/4PASS. All264 installed looks/794 parts (54 cloth parts)
construct, retain exact prior matrices and restore their heap baseline after
source-rig replacement. All21 cloth suits x300 frames x2 lifetimes compare
174,988,800 current/prior matrix words to the original, zero differences;
12,600 simulation frames preserve task counts and all21 native/lifted heap
baselines. Default part CTest adds900frames/35,366,400words0. Controlled wind
slots0/7, omitted messages, moving actor and world/root gravity cycles are
included. This is checked API coverage, not an actual Game/render cloth claim.
Evidence scratch/anim-blend/suit-pose/{headcheck4,oracle4,suite4}.log,
summary4.json and per-model .4.log/.exit.

The expanded original2b15fe0 locator oracle found a signed joint=-1 means the
locator's own offset, rather than indexing the current pose. Pose::Locator now
implements native2b160f3..2b16111. Every installed locator is checked on2000
random command trees per hero: Peter323 (four static), Miles329 (four static),
1,304,000 native locator matrices exact, including the six igLoc hand hashes.
Combined pose/root/joint/hash/locator checks2,284,000/0. Native lookup and
matrix multiplication execute unpatched; only model/instance placement is a
fixture. Existing positive-joint queries and pose VM timing are unchanged.

Landing diagnostic Land98901568 has valid root/left group bindings for both
heroes. Peter InstancePose(.0500000007) equals actual Game current frame1832
in all3744 matrix words, because GraphSwingAnim exposes the previous graph
step's entity output. Frame1830 is the transition blend from the preceding
Fall. No timing, forced tag or class change was made. Evidence
landing-{resolution,isolated,delayed}.log; render/host acceptance remains open.

## 2026-10-03 22:55 — GTA core composer native memory-call effects

The seventeen core22d* composition translations now follow the original
2479f10/20/30 thunks into the shared checked native UCRT memory helpers.
Explicit host memcpy/memmove/memset recipe overrides are deleted. This keeps
register clobbers, return slots and saved RSI/RDI stack effects in the actual
translated command flow. The original random-record oracle uses the same
installed UCRT imports through gta_dump's loader; former msMem* replacement
functions and thunk patches are deleted. Existing fmod math fixture is unchanged.
Vehicle task/DRIVING1/IK code is untouched; vehicle-runtime acknowledged ownership.

Shared850cf0f0d Linux/WindowsPASS. compose_oracle and three compose_bridge
CTests4/4PASS:300,000 random whole-arena command cases0 mismatches. All11 saved
held composition captures (nine job chains, expression and solver) compare
164,536 original written words, zero translated differences and zero stack
residue. Full-chain job original-vs-recorded output remains unscored because
held game post captures precede command execution, as in the existing test;
expression/solver original-vs-recorded writes remain exact. compose_spring_idle
contains only rec.bin/base.txt and no held pages/call, so is unavailable;
controlled spring command cases remain covered by compose_oracle. No game,
render, native network or driving integration claim. Evidence
scratch/anim-blend/compose-crt/{headcheck,oracle,held}.log and summary.json.

## 2026-10-03 23:27 — legacy Swing component-index mismatch

Run13's two anim_swing failures in abilities_ground9663 both compare processor
+34: pre/port18034 versus native post17ff5, during Request and its enclosing
Update. Native Component ctor29b9fc0 initializes +28..3c to -1; these six words
are update-list indices. Manager29c0fe0 removes entries from the selected lists,
swaps the last component into the removed entry, and updates that other
component's +28+4*slot (29c110c for slot3). Recursive partition movement29c04f0
and29c05e0 also write these indices. This word is neither padding nor animation
phase; the Swing processor itself does not write it in132e260.

Scratch original-executable29c0fe0 oracle:50,000 controlled cases/250,000
whole-buffer comparisons/0, over six lists/eight buckets, selected/unselected
masks, last/interior removal, mismatched membership and metadata counters.
A controlled slot3 removal also reproduces exactly18034->17ff5 in a different
component. This identifies a possible native writer; the pinned recording
contains neither the actual caller nor the global component lists at9663, so
it does not establish which callback/thread caused that observed relocation.
Both full-processor replay failures stay visible; no skip/mask or copied post
state was added. Evidence scratch/anim-blend/leaf-audit/component-list-oracle
.{cpp,log,exit}, component-list.asm and swing-fields.json.

Revisited InitAnim high_swings5666 is the existing13:34 input gap, not a new
numeric failure: duration remains3f111111(.566666663), native Twist0 yields no
SwingTroughEvent, while the last visible old setter leaves port Twist.51567447
and a blended trough event. Native absence gives duration/2=3e911111; the stale
port selection gives3e90d34c. Full pre-variable capture already exists in the
current spec and repaired dev/initanim-graph-inputs passed20 processor checks
and940 table checks, as recorded above. Legacy failure remains; no new take,
math change or tolerance was requested. Scratch diagnostic output is retained
in leaf-audit/init.log and native/port-release.bin.

### 2026-10-03 23:58 — new-hero pose initialization

GraphSwingAnim::initializePose evaluates the current layer-0 instance through
existing native InstancePose (28da330), without a graph request, clock advance,
physics step or event delivery. Entity, queued and prior poses are initialized
from that single result; an existing pose is retained and an empty graph returns
false. seedPredecessor retains its previous explicit request/time behavior.
This is the API boundary for lead's observed one-frame invisibility after a
Peter/Miles swap; Game integration remains lead-owned.

Narrow lifecycle fixture uses both heroes, Idle/Swing entry classes and three
entry clocks:12 cases, empty/current/prior/queued/live guards PASS, node blobs,
flags, handles, phase/laps and update counters unchanged by initialization.
Evidence data/scratch/anim-blend/pose-init/lifecycle.{cpp,log,exit}; linked against
the published port library and only the owned GraphSwingAnim translation unit.
Full shared Linux/Windows build still required before hosting.

### 2026-10-04 00:07 — controller frame root, queued initial pose

Native controller frame roots use2938e10/293c830 and its marked-current subtree
(2920cb0), not the interval-query interpreter2936380. Controlled single leaves
match the query result;17/100 random mirrored/blended trees differ. The port now
lifts the actual frame executor with only root outputs requested and the exact
28cb50e..28cb5f5 local-space conversion. No graph/entity/event service is replaced
by an inferred result. GraphSwingAnim caches the native538 record at frameStart;
subsequent same-frame requests retain it. The manual wrap split, translation sum
and discarded first rotation in SwingAnim::frameRoot are deleted. Existing
interval queries and pose queue timing stay unchanged.

Expanded existing pose_oracle compares the original frame executor plus original
local conversion block in-place with this API; random markers include subtrees
before later blends and unmarked buffers. Development native4000 Peter/Miles
pose/locator/root trees0 differences; portable backend100k root trees/500k checks0
(137788 descending windows,34514 looping,34240 reverse,34280 held flags,49900
mirrors,200338 blends). Shared-source builds/tests and host regressions pending.
Evidence scratch/anim-blend/frame-root/{oracle,portable}-{peter,miles}.log.

Lead's first-frame test showed Idle requests its entry class during the traversal
step, after an initial empty enter. initializePose therefore prefers an existing
next_ command-tree pose, retaining that queue and setting entity/prior from it;
InstancePose is the fallback only before any native queue exists. This preserves
layer blends instead of reevaluating a single current class. Hosting and actual
render checks remain lead-owned.


2026-10-04 00:19 — Shared frame root and first queued pose checks

Shared committed ca5ffcddd0f468cdf9ef3aea9badac3c8bcce795 Linux/all-targets and Windows plugin headcheck PASS.
Published pose_oracle/Peter and Miles each2,000 native trees pass (2,296,000 checks total), including entity
matrices, all locators, interval roots and the new original frame executor/local block. Each hero's native
root-only sweep50,000 trees/250,000 checks0; the same portable-source sweeps100,000 trees/500,000 checks0.
Across each100,000-tree pair:137,788 descending windows,34,514 loops,34,240 reverse,34,280 held,49,900 mirrors,
200,338 blends and85,440 subtree marks; every seventh tree has no mark. No interval query implementation changed.

Published CTest pose_oracle/pose_oracle_miles/beam_host/run_host/ground_host/launch_host/wallcrawl_host all7 PASS;
Miles run_host also PASS. The additional wallrun CTest fixture cannot find its untracked virtualenv inside the
published source snapshot; the failed log is retained. Ran that exact published gen_box_ledge.py with the
existing main volumes/.venv Python, then the same published wallrun_host/arguments:118 checks/0 mismatches.
No private whole-tree build or environment/source substitute. Logs scratch/anim-blend/frame-root/shared-*.log,
wallrun-{fixture,host}.log and matching exit files.

The shared first-pose lifecycle retains all12 original Peter/Miles class/time cases and adds4 real two-instance
transition blends. initializePose after frameStart promotes the existing next_ into current/prior, retains the
queue, and produces the same entity matrices as the normal next-frame handoff; node blobs, clocks, weights,
frame root and events remain unchanged. Before a queue exists, the current InstancePose fallback remains.
Existing live poses are retained. Evidence frame-root/initial-lifecycle.log. No runtime render or Feel claim.

Character-audio handoff: SoundEvent's native loader2fadee0 tail-calls30a38f0 with descriptor9fd91f0; scalar string
branch30a3772 calls30c91f0. That function reads length then serialized hash with309f8a0 and writes hash to its
DDLString+c at30c9270; TriggerLocator starts168, so its raw hash is174. ConfigNode.stringHash already preserves
that source word. Action member9's descriptor chain9fd91f0+50[9]→9fd8da0→832d5b0 has count4, name pointers+28
and hash words+20: kSoundEventActionPlay/Pause/Resume/Stop map0/1/2/3 with87e724f8/9d933326/be3f2db4/6038ecf4.
Native30a37c5 selects the enum descriptor and30bcfd0 returns its hash's first index, orffffffff if absent.
Read-only disassembly in leaf-audit/ddl-{read-all,final,load-proofs}.asm; no audio/common-reader edits made.

### 2026-10-04 00:49 — repeated native clocks and wind producer contract

Native frame-root/queued-first-pose bundle2a9ea9eca merged atcc09a6782 with Linux/Windows checks. Lead's
actual Game integration additionally retained3x1280 motion/graph/camera traces and native current/prior parts;
those runtime results belong to lead. No new Feel acceptance.

Fresh completed daily air_dodge supplies48 readable bounded anim_emit trees. The first replay had308 entity
reads/22 mismatches; all tree node counts/topology matched, but9 trees differed in blend weights or sampled
clip times. Native graph28d4560 has2366 calls:829 positive-time flags1 node clocks,829 zero-time flags203b pose
clocks after state variable writes,687 positive-time flags3b full clocks,21 flags3c phase-only updates. The old
replay discarded every second call in a frame. Restart consequently froze the preceding frame's bound value:
at4263 f8d44865 port3e31c8fe vs native3e3fc068. Preserve every captured node clock and only queue poses/events
with emit bit8. This changes the replay, not native graph arithmetic or traversal hosting.

Exact changed test linked against publishedca5ffcddd libraries: daily air_dodge entity308/308, locator39/39,
root/window128/128, Swing queries490/490 and event-time23/23 all exact. Other queries5028/5172 and fall-mode22/23
remain failures. Repaired dev/swing-ray-position entity616/624 (was604/624); queries1026+2303, events15/15,
locator32/32 and fall-mode10/10 exact. Eight entity failures4650..4657 remain. The phase-only calls are explicitly
unsupported (21/18 respectively), rather than simulated as a full node clock; these and entity/locator mismatches
now affect the executable exit. dev/dodge-rate has no graph checks; its zero-check output is not a pass.
The reader filters unrelated hook data but retains all aliases of the four native setters by RVA. Legacy schemas
retain their prior once-per-frame fallback. Record sizes/mtime unchanged before/after each run.

Scratch stack-complete/clock-{air_dodge,swing-ray-position}.log/err/exit and emission-diff.json retain evidence.
The48 numeric/tree comparisons exclude opaque native clip pointers/modifier handles and unwritten padding;
those are not verified identities. No recording outputs were fed into the graph. Full daily recording/pin and
verification remain harness-owned. Native291f4a0 command-time shifts are the next port dependency.

Wind producer handoff to lead: scratch/wind-producer/contract.md and original disassembly. ProcessorBase
OnEnter1436430 sets conduit10000000, calls actor119e1c0, then dispatches vf20 ONLY transition+23==0.
Glide14368f0 calls Base; its vf20 override1436aa0 replaces Base14365d0. These create WingsuitStart e2d240ca via
2a3eea0 using actual entity sender29ba730, retain actual wingsuit manager handle in traversal+78, and fill authored
start payload after creation. GlideExit1436940 first calls Base1436490, which emits Stop09e4ff0a only for a
nonnull next processor outside WingsuitBase; its manager elapsed/payload/release order is retained. The driver
BaseEnterNotify/EnterNotify/ExitNotify are separate services (correcting initial00:22 board wording). No state-name
aliases or synthetic actor handle; actual actor/event/wingsuit manager services and host wiring remain required.

### 2026-10-04 01:06 — retained command time update

Native291f4a0 advances an existing subtree without emitting new nodes. Lifted entry cmdAdvance follows
28b8830/28b9760 for actual clip phase/sync-track records and updates sample/start/end times with native
loop, clamp, mirror and blend selection. Commands::Top reads the active native stack before Finish; Advance
takes its relative offset, already rate-scaled delta and a native20-byte SyncRecord. Sentinelffff preserves
the record and returns null. Graph's existing SyncRecord now names the same canonical pose record.

Existing pose_oracle phase mode builds original and port command trees from1788 Peter/1772 Miles installed
clips, including native Empty8-byte, Clip72-byte, Blend24-byte and Mirror12-byte commands. Five sequential
updates per tree include held/positive/negative/random time, repeated updates and sentinel cases. It compares
return offsets, all20 sync bytes and all command bytes after relocating only known clip pointers. Native
CmdAdvance and its sync callees are unpatched; no recorded/native output is injected into port state.

Narrow changed-unit checks linked against publishedbabdc0826 libraries: native and portable each100000
trees per hero (400000 total),2000000 original command updates and6400000 comparisons,zero differences.
Each run100000 held/200000 positive/200000 negative calls,49993 mirrors and200284 blends. Logs
data/scratch/anim-blend/command-time/{native,portable}-{peter,miles}.log and matching exit0 files.
Added two2000-tree CTests using the same oracle. Shared rebuild and default full-pose/root regression follow.
Graph phase-only hosting/replay remains unsupported pending retained command lifetime; no runtime/Feel claim.

Shared058abe5bb Linux/all-targets+Windows plugin PASS. Seven selected CTests all pass: full Peter/Miles pose,
Peter/Miles retained command time, run_host, ground_host and wallcrawl_host. Full pose tests retain2000 trees
per hero /2,296,000 checks0; time CTests retain32000 checks0 each. Logs command-time/headcheck.log and
shared-tests.log; native+portable broad oracles above are unchanged. Public command API can be consumed.

Actor creation boundary requested by lead: read-only native contract scratch/actor-creation/contract.md and
installed.json. Existing HeroActor paths resolve Petera896ee61f3c11fb8/Miles93e0b3714a2afede; their installed
component tables have29/11 entries. 28a7060 initializes40B from an actual actor-asset manager record pointer,
zeroes qwords8/10/18+dword20 and leaves last4B unwritten. Initialize28a5a40 copies it toactor30 and retains
through2960c60: valid byte0, atomic count+4, byte3 ANDfa. Lookup28a7760 returns manager9efbfa0's live pool
record40+index*stride48 after3093c20 index lookup. Release29618e0 validates pool ownership/count and calls
actual unload services on1->0 before owned creation-data teardown28a8a60. C++ Archives/ActorComponent are
metadata readers, not native asset refs; a native loader/resource owner remains required. No ID cast, synthetic
reference or actor-pool/lifecycle edit. Lead retains actor creation/allocator integration ownership.

### 2026-10-04 01:23 — retained graph phases and subtree lifetime

Graph::AdvanceRetained models native28d4560 bit4 without node/blend bits1/2: sorted slots and active entries,
28dbb30 phase/loops/ended update, actual291f4a0 dt*rate over instance+3cc subtree, slot sync record copied to
instance window, completed/settled layer masks. No bindings, node resolution/evaluation, blend/step change or
update-count increment. Commands::ResumeRetained preserves native28d4826's finished-stack -2->0 restore;
caller Finish precedes pose evaluation. Full Advance records each subtree after clock and before layer blending,
with ffff on no new output, matching28d4f19. Borrowed Commands/Clips must remain alive; passing another buffer
for a retained nonempty subtree fails explicitly. Pose and retained-command event evaluation are separate.

Extended existing graph_query_oracle before its controlled sync mask boundary. Fixture feeds original28d4560
bit4 a relocated copy of the port's previously emitted commands and matching instances/slots; only registry
lookup is hosted. Native phase clock and291f4a0/clip sync callees run unpatched. Four sequential updates over
5000 retained graphs per hero compare whole buffers, scattered whole instance clock/window state, masks and
unchanged node inputs; active/inactive, missing-offset, held/negative/positive rates and dt, additive/blending
layers0/1/23 all exercised. This verifies the retained wrapper, not independent initial node emission.

Narrow changed-unit runs linked against published058abe5bb: native and portable each40000 updates/59984 active
instance clocks,10000 held/15053 negative dt,zero mismatches; combined query oracle3,282,049 checks0 each.
Existing blend oracle now also compares native instance+3cc output offsets, native/portable each50000 graphs
/2,073,434 checks0. No new recording or private whole-tree build. Logs retained-graph/{native,portable}.log
and blend-{native,portable}.log with exit0. Shared build/default pose+runtime regression follows. Retained
command event delivery and fresh graph replay consumer remain pending, so phase-only coverage is not promoted.

Shared30cc9c85d Linux/all-targets+Windows plugin PASS; full Peter/Miles pose, retained command time, graph
query/blend and Run/Ground/Crawl9/9 CTests PASS. Logs retained-graph/headcheck.log andshared-tests.log.
No runtime consumer/event claim; scratch retained pose replay is a separate diagnostic and keeps its phase
coverage unsupported counter/failed exit while native event evaluation remains absent.


## 2026-10-04 01:35 — Native root-from-start controller cache

Lead ACK01:26 transferred the narrow SwingAnim rootFromStart API and GraphFacing consumer. Existing
2938e10 frame execution already produces graph538 and graph5b0; FrameRoots now returns both records from
that single pass. GraphSwingAnim retains both until the next advance/reset, including when a new request
changes Current in the same frame. RootToEnd continues querying the native end interval [0,1e6], but now
reads the actual marked-subtree 0..current cache instead of reconstructing it with RootMotion(Current).
The stand-in throws for the unavailable cache; the existing empty-layer failure in RootToEnd is retained.
No graph phase/pose scheduling, root interpreter or traversal state edits. Replaced singular FrameRoot API
removed; only the existing two call sites used it.

Existing pose_oracle now compares both q/t records with original2938e10 and original28cb50e starting-frame
conversion; native functions and motion interpreter remain unpatched. Narrow changed-unit builds linked
against published b0e13bba5: native+portable Peter/Miles each100000 trees, total400000 trees/2800000 checks0.
Peter1788 and Miles1772 clips, descending/loop/reverse/held clocks, modifiers, mirrors and blends; every
seventh tree unmarked. Logs frame-root/from-start/{native,portable}-{peter,miles}.log and .exit0. No recording
or tolerance change. Shared Linux/Windows and host/facing regression pending, not runtime/Feel accepted.

The retained Graph bundle merged27f65c061; scratch retained-pose replay keeps explicit unsupported event
coverage. Immutable fresh AirDodge308/308 and repaired Swing616/624 remain unchanged; eight Swing pose
failures are separate from phase-only clocks. Logs retained-graph/phase-{air_dodge,swing-ray-position}.log.

Lead ACK01:35 also transferred only wallcrawl clipSoFar and launch GraphRootPose cache reads. Both now
consume native5b0; crawl empty-layer identity and launch layer0 required-instance exception remain intact.
No other crawl/launch state or scheduling changes. Final shared build/regression follows this second commit.

Final b45081252 Linux/all-targets+Windows plugin PASS; existing full Peter/Miles pose, facing, Run/Ground/
Perch/Launch/Crawl8/8 CTests PASS (11.50s). Logs frame-root/from-start-final/{headcheck,shared-tests}.log.
Broad native+portable400k trees/2.8M0 unchanged. No runtime render or Feel promotion.


## 2026-10-04 01:48 — Native clip event-track placement

Command event evaluation first requires Clip+78, which the pose Clip previously omitted. AnimClip now exposes
its owned installed bytes as a borrowed Asset span. Clip places the actual32-byte event track just as
28b722a..28b72b7: dbf17de9 header,6962f7de data,fb110305 optional group track, preserving unwritten bytes.
Pointers borrow the owning AnimClip; no payload reordering/parsing, group replacement, model cast or event
service stand-in. Existing assets::ClipEvents/audio payload reader remains unchanged.

Existing pose_oracle compares track presence and all32 placed bytes against original28b6a50 for every
traversal clip, relocating only the two known in-asset pointers. Native+portable eachPeter1788/Miles1772
clips:2636 whole event tracks+3560 presence checks; combined12392 checks0. Full2000-tree pose perhero and
SIMD path gives8000 trees/4,620,392 total checks0, including all local/model/joint/locator/root outputs.
Narrow changed pose+oracle units linked against published b45081252, no private whole-tree build.
Logs command-events/placement-full/{native,portable}-{peter,miles}.log and .exit0. Initial1000-tree root
checks also pass, retained separately. Shared Linux/Windows and runtime regression follow this commit.

Native event executor2938e10 produces32-byte array/count through its first two args; actual model locator/
joint lookup input at s50 is required. Rig.Record is only the50-byte skeleton and must not be cast to that
model resource. Event collection/retained graph replay integration remains pending; no actor/audio hosting
or full-suite/Feel claim. Scratch command-events/*.asm retains complete caller/callee disassembly.


## 2026-10-04 02:29 — Native command events and graph delivery metadata

pose::Events runs original2938e10/293c830/293e8c0 command selection and blend execution,
returning its32-byte records in native order. It requires the owning Rig's installed model locator/joint
tables and caller-owned retained scratch. Payloads borrow the living Clips, preserve their native low-bit
flag, and are not dispatched to any actor/audio handler. The output bump allocator ba9daa0 is scoped to
this call; comparator3080840/293e760 uses the existing native Qsort. Command descriptor9efcbe0's consumed
byte and clip segment48/authored hash tablea0/c0 are placed from original/installed inputs.

Initial broad50k Peter event comparison exposed15 differences in8 trees. Original empty-clip293c220
preserves event joint-mask scratch bytes, which later blending reads; the original and port fixtures had
different recycled workspaces. The API now requires that workspace as an actual caller input, and the
oracle copies the identical native pre-call bytes before either execution. No output masks, event skips,
zeroing patch, ordering relaxation or tolerance. Earlier failure logs and GDB evidence are retained in
command-events/executor-full and trace-{nodes,filter}-rare.log.

Native Peter50k command trees/75k zero-positive-negative retained updates now pass585172 comparisons0;
217703 actual output records across30768 nonempty trees. Peter full2000-tree pose including event output
passes1156172 checks0. Miles/portable broad checks are still active at this checkpoint, so this is not a
whole-graph or full-suite claim. Logs command-events/executor-workspace.

Graph::Evaluate also omitted original28de0e4..28de267's post-emitter command fields: node time mapping,
instance duration, handle, class and flags. It now copies the same original fields after a successful
clip emitter. Extended graph_query_oracle executes that actual write block via Site on emitted commands
from64 installed single-clip classes,64k cases per SIMD path: native+portable each3346051 total checks0
(includes prior phase/mask/retained/Ready proof). Logs command-events/metadata/{native,portable}.log.

Retained graph replay consumption is still pending. Fresh run14 fall_rt100 has entity4302-4303 and four
fall-event differences; Peter Swing-launch28 retained updates remain explicit unsupported in that pin.
The immutable full34 verifier is not rerun or changed. Actor/resource identity and event/audio delivery
remain required owner inputs; no runtime/Feel promotion.

## 2026-10-04 02:53 — Command-event oracle completion and rejected requests

The identical-workspace event executor checks completed for both heroes and SIMD paths:
200000 command trees, 300000 retained command shifts, 2340872 comparisons, zero differences.
Full pose plus events on another8000 trees passes4672872 comparisons0. Caller scratch remains an
explicit retained input; separate process runs can produce different event totals from different
actual pre-call workspace bytes. No zeroing or output masking. Shared8d27f42bf Linux/all-targets and
Windows plugin PASS, existing pose/query/Run/Ground/Perch/Launch/Crawl8/8 plus command-time/facing3/3
PASS. Logs command-events/executor-workspace, shared-tests.log and time-facing.log.

Fresh fall_rt100's frame4396 CornerBump_High_Lf_Partial/Additive requests both return80000004 in the
original. Both definitions are absent from all24 actor-configured installed animsets. Original28c7080
through28d0580 rejects a missing lookup before any graph/slot/blend/listener mutation. Graph::Request
now returns that same error without updating retained layers; the replay distinguishes recorded
rejections from missing successful classes and preserves the known base layer on a rejection.
Native public-wrapper oracle100000 cases per SIMD path verifies whole component, guarded output,
return pointer and retained port instance; query totals3946051 checks0 per path. Missing-class lookup
is the controlled boundary, the public wrapper and error-writing instructions remain original.
Logs command-events/rejected-request and corner-{class,request}-audit.{json,log}.

Changed recorded-reader and final shared checks follow. Entity4302-4303 and four fall-event differences
remain unresolved; the immutable run14 pin is unchanged. No whole-graph or Feel verification.

Changed graph_test reader on frozen run14 fall_rt100 checks both recorded rejections2/2, reduces
unknown-layer queries161 to1 and restores160 additional approximate comparisons, all160 exact.
Expected nonzero replay exit1 is retained for entity128/130 and fall8/12 failures. Other exact
queries326/326, events4/4 and locators13/13 unchanged. Logs command-events/rejected-reader.

Final functional0d06bdaac shared Linux/all-targets+Windows plugin PASS; graph_query_oracle, facing_oracle,
run_host and ground_host4/4 PASS3.90s. Final logs command-events/final/{headcheck,shared-tests}.log.
The earlier11 event/pose/time/host checks remain valid; no additional pose/interpreter edits since them.

## 2026-10-04 03:15 — Native instance event query

The existing pose::Events executor now accepts original2938e10 payload-type and maximum-count arguments.
Type0/all and count0/all remain its defaults; native limits before the final time sort. The existing
pose_oracle queries mode checks authored103Peter/99Miles types, unknown type, limits0/1/2/8/127, mirrors,
blends and retained zero/positive/negative command clocks. Native+portable eachhero5000 trees: total20000
trees/304194 checks0. Native mode0 (instance query) versus port mode2 (frame) has identical event outputs
when root outputs are absent. Logs command-events/filter-query. Two default-size CTests retain coverage.

Graph::InstanceEvents follows28d7820: copies the living instance, evaluates real commands over0..FLT_MAX
with28db610, finishes, then uses the same native event executor. Borrowed payloads remain owned by Clips;
returned records contain no command-buffer pointers. Existing graph_query_oracle now calls original
28d7820/28db610/emission/executor on prepared node inputs from128 installed classes per hero, six type
filters and four limits. Tag/clip resolution/duration is the controlled boundary; command emission,
metadata, event selection/order/time and native wrapper save/restore remain original. Native+portable
each6144 queries/5656 records/1844 nonempty, whole32-byte outputs and unchanged port nodes exact; total
query3976772 checks0 perpath. Logs command-events/instance-query. No runtime actor seed or answer stub.

GraphSwingAnim::range now consumes this native query with its actual owned Rig/Clips and retained scratch,
replacing its manual FirstEvent call. Other structured Graph::FirstEvent/EventsOf callers and frame
delivery remain pending; this raw API does not parse/synthesize actor/audio identity or source frames.
Shared063bf54f4 Linux/all-targets and Windows plugin PASS; focused pose/query/host regressions13/13 PASS87.05s. Logs command-events/instance-final/{headcheck,shared-tests}.log. No whole-graph claim.

Zip4114 audit on original28d7820 same prepared nodes matches the manual query16cases/48checks0. Peter's
absent/zero DirectionYaw yields21662;0.5 yields21712 and the recorded3e29a0aa event time exactly. This is
controlled input evidence, not an actual producer. Native28d8ef0 copies class blob (only random-select
indices reset),28d4ac0 skips absent variables and28d9be0 never reads binding+4 slot26. No default insertion
or graph-math patch. Native web-aim/default production and HostZip wiring stay host-integration-owned.
The diagnostic root+34 assertion assumed node type5; corrected on board, do not infer a root input before
checking its actual node type. Logs command-events/query-audit/query.log and instance-{init-bind,vars}.asm.

## 2026-10-04 03:27 — Authored Conduit root reader

LoadConduit extracts the installed asset's CEB30E68 root through the existing ConfigReader, requiring
its declared root extent to equal the section. It returns the owned ConfigNode tree, preserving
field order, scalar type/bits and authored identifiers;2F4056CE references remain in the actual asset.
No audio response, actor/source identity, handler or frame dispatch is supplied by this reader.

Existing msm2_assets_test gains four independent config.py typed-reader fingerprints: Peter/Miles
vanity defaults and base hero audio roots.397208 serialized bytes,12964 nodes,215592 canonical bytes;
whole field order/kind/type/text/exact scalar bits compared. Python reference and root ends:
data/scratch/anim-blend/conduit-reader/reference.{py,json}. Shareded787df5b Linux/all-targets and Windows plugin PASS; assets/suits/part binding/clip events/native event queries7/7 PASS39.53s. Logs conduit-reader/{headcheck,shared-tests}.log. No authored response or runtime audio claim.

## 2026-10-04 03:37 — Native event reader consumption and character reset

The recorded graph reader now obtains frame selection/time/class from pose::Events on the actual
emitted command buffer, and range/retag queries from Graph::InstanceEvents with the living hero rig
and clips. It removes the reader's manual Graph::Events/FirstEvent selection. Caller scratch is owned
and retained; its initial recorded native contents are unavailable and explicitly reported. Existing
phase-only updates remain unsupported, counted and failing; no frozen input or pin changes.

Changed-reader checks on frozen run14 fall_rt100, peter_swing_launch and air_dodge: exact event
queries31/31, entity508/510, fall37/42, roots129/129, locators64/64, rejected requests4/4. Entity4302-4303,
four fall_rt100 event differences, air_dodge5133 and49 unsupported updates stay visible. Swing687/687;
other6699/6843 failures unchanged. This is a changed event consumer, not whole-graph verification.
Logs command-events/reader/{compile,fall_rt100,peter_swing_launch,air_dodge}.log.

GraphSwingAnim's constructor bound the authored event reader before reset replaced the graph, dropping
the binding immediately and after every traversal reset. Binding now belongs to reset after replacement;
the ineffective constructor binding is removed. Existing clip_events_test exercises real character
construction and two subsequent resets for both heroes against installed authored payloads. Peter
class0026247a/27 outputs and Miles00055a92/9 outputs over three lifetimes each retain exact authored
payload fingerprints. Development170154 checks0, previous170068 clip-table/clock proof retained.
Previous unbound code fails the actual constructor lifetime check (negative.exit1); repaired code passes170154/0. Sharedb1846e3bf Linux/all-targets+Windows plugin PASS; native queries/events/assets/clip-lifetimes/Run/Ground/Launch/Crawl9/9 PASS38.80s. Actor/audio handlers remain outside this binding fix. Logs command-events/lifetime andreader/{headcheck,shared-tests}.log.

## 2026-10-04 03:54 — Live native frame-event ownership bridge

Clips::Events retains each known traversal/audio event's original table index (runtime only, TSAG is
unchanged). FindEvent resolves an original32B output only through its actual living clip asset, native
u16-word payload offset, hash and group. Foreign pointers and ambiguous matches fail; payload types
outside the existing reader's scope have no invented descriptor. No actor or sound-source ID is inferred.

Graph::DescribeEvents maps supported raw outputs to those retained authored fields and verifies emitted
metadata2/class and3/handle against the actual living instance. GraphSwingAnim::frameStart now selects
frame events with pose::Events on its real emitted commands, replacing the manual Graph::Events call;
raw nativeEvents() keeps all32B outputs, flags/time/value/metadata and borrowed payloads. reset/predecessor
clear both outputs. Clips and the character rig retain their ownership; event scratch remains explicit.

Extended original28d7820 oracle native+portable each6144 queries/5656 full32B records0, including4326
known descriptors and1330 types outside the traversal/audio reader. Every known type/group/table identity
matches; wrong original hash or group produces no descriptor. Total4004059 checks0 perpath, original
emitter/executor intact and controlled clip/tag resolution only. command-events/bridge/oracle-{native,
portable}.log. Actual character6lifetimes/36 authored outputs retain installed fields and correlate hash/group/class/handle/time with raw native outputs; final clip_events170196/0. Shared5284c5f26 Linux/all-targets+Windows plugin PASS;11 executed event/query/assets/Run/Ground/Perch/Launch/Crawl/Crest CTests PASS. Wallrun fixture/host could not start in CTest because ignored volumes/.venv is absent from published sources; exact published fixture script/host arguments using the existing installed interpreter PASS118/0. Original not-run log retained; no source or tolerance change. Logs bridge/{headcheck,shared-tests,wallrun-fixture,wallrun-host}. Actor dispatch remains owner-input gated, no Feel claim.

## 2026-10-04 04:25 — Bound native queries and frame consumers

BindEvents now borrows the actual character Clips, Rig and retained query workspace. FirstEvent runs
original28d7820's maxCount1 before final sorting; EventsOf uses the unlimited native query, then retains
only owned descriptors. The query validates emitted class/handle against the actual input instance,
including probes which need not belong to a live layer. Unbound numerical replays still use TSAG metadata.
Original native+portable each3072 bound queries/2340 described outputs0, across both installed heroes;
full query suite4014152 comparisons0/path. The recycled oracle workspace outlives the bound Graph.

Graph::SetFrameEvents retains the actual character's native descriptor outputs. Bound Events() returns
that frame cache, so existing Run landing and Ground Idle/Roll consumers receive the same native
selection as GraphSwingAnim.events(). The separate character descriptor cache is deleted. No Run,
Ground, Ported or actor/audio handlers are edited. Character reset/predecessor clears the actual cache.

Existing clip_events test now checks100 installed leaf classes/6000 native frames against emitted
payload identity/time/class/handle, replacing its manual-clock comparison. Actual constructor plus
two resets per hero keep query context and both frame APIs consistent:36 authored outputs over6
lifetimes; complete table/payload+frame/lifetime suite172273 checks0. Initial native recording workspace
and pre-emission retained trees remain absent and explicit; no whole-graph or Feel promotion.

Shared d62a132d4 Linux/all-targets+Windows plugin PASS;13/13 affected CTests PASS45.18s, including
Run/Ground/Perch/Launch/Crawl/Wallrun/Crest, native event queries and assets. Lead's published fixture
interpreter fix removes the prior wallrun not-run boundary. Logs command-events/frame-cache/{headcheck,
shared-tests,check}.log and bound-query/oracle-{native,portable}.log.

## 2026-10-04 04:39 — Authored suit fur material reader

Renderer handed native2ae6375..64cd/source-load.asm: material sceneHeader+8 bit28 selects section
D9B12454. Its nine u32 words are copied verbatim, followed by four texture string offsets relative
to DAT1. FFFFFFFF leaves the native default handle; it is represented as absent optional text.
Material::fur now exposes owned words[9]/optional textures[4]. The reader validates section size
52, texture bounds and terminating NULs, normalizes authored paths through the existing reader.
No float conversion, shader constants, graph or runtime wind values are invented. Header/BRDF
reads precede the branch; normal material graph/default/slot handling remains the existing path.
Fur materials have no authored graph: the string after Built File is their first texture.

Independent Python DAT1 reader compares all8 installed catalogue fur materials:72 raw words,
32 authored paths,3102 canonical bytes. Exact digests are checked by existing msm2_assets_test;
normal web/body materials,264 suits and native part binding are retained. Shared faa7c6293
Linux/Windows and assets/suits/binding/material4/4 passed, but the added native fur LoD oracle
crashed original2b497e2 in its collector indirection fixture (no LoadMaterial call). GDB/failure
logs retained; renderer corrected its fixture/decoded constants in6e081f914.

Clean rebase6ff5d2227 Linux/all-targets+Windows plugin PASS; all5 assets/suits/binding/material/
fur CTests PASS12.43s. Logs fur-reader/{reference.json,initial-gdb.log,shared-tests.log} and
final/{headcheck,shared-tests}.log. Renderer owns native LoD/length/layer texture/default handles
and actual mesh integration. No runtime fur draw, visual match, whole-set or Feel claim.


2026-10-04 05:25 — Native sync endpoint read extent (8e91252d2).

Harness froze/reproduced Run14 low_swings exit134 on d52d622; original logs remain in
scratch/testset-verify/crash-debug/animgraph-low_swings. A changed-unit diagnostic against
shared9a1b4ee690 identifies SyncSearch clip0d842f25,phase1,nonloop: scalar index164 versus
metadata size164. Original28b9d7f computes the same first index; it does not clamp it.
The installed clip's motion section has164 declared records/2752bytes, while native scalar
164 is at asset offset26083 in101816 installed bytes (value0). Original search executes
against the actual placed clip record. No copied last value or zero sentinel is invented.

The extractor now keeps max(records,motionFrames+1,frames+loopFrame) actual signed scalar
bytes, with a DAT1 source bound. TSAG0003 format is unchanged. Separate regenerated files
in sync-boundary/graph extend1133Peter/1269Miles entries; all class bytes, lookup entries,
other clip fields/events/groups and existing scalar prefixes are exact. Global metadata
and immutable Run14 inputs were not changed during the check. ClipPhaseRecord/FindSyncTime
expose the existing native arithmetic for an original-function oracle; graph semantics
and index rules are unchanged.

Shared8e91252d2 Linux/all-targets+Windows plugin PASS. graph_query_oracle checks2685 actual
installed clips,343680 directional searches (85937 phase-one cases,152079 native hits),
raw source bytes/whole phase records/hit/time, plus all existing graph suites:5152221
checks/0 differences. Frozen low_swings recording replay with separately repaired metadata
finishes rc1 rather than abort:Swing874/874,root106/106,instancePose91/91; entity639/878
(239fail),fall59/65(6fail),other4055/4099 remain. No skipped calls, tolerance changes or
whole-graph/Feel pass. Logs sync-boundary/{native.log,query.log,repaired-low_swings.log,
metadata-diff.json}. Actual retainedPRE Peter/Miles inputs are the next reader task.

### 2026-10-04 05:49 — Actual retained graph inputs and binding coverage

Optional graph_query_oracle --retained consumes the two repaired dev captures,
peter_retained_graph_1004 and miles_retained_graph_1004. It pairs scoped lookup
returns with their actual thread/parent update, validates resident header/tree
extents, slot handle order, instance/blob bounds and each native resolved clip key.
Only referenced clip pointers are relocated into owned installed records. Native
28d4560 and binding refresh28d2b60 run unchanged; lookup returns the captured
instances. Portable phase/command advancement is compared against whole native
instance470, completion masks, slot phase record, header40 and command bytes.
Uncaptured emission-stack bytes are neither read by this path nor claimed.

Shared c60f24f71 Linux/all-targets+Windows plugin PASS. Peter63 retained updates,
504 referenced leaves/380 checks; Miles62 updates,248 leaves/374 checks. All125
supported updates match. Both commands return1 because Peter3375 and Miles3352/
3353 change the inline tag fingerprint before phase lookup; those three missing
binding-stage inputs are explicit failed coverage. Full-emission calls1184/1215
are counted outside this fixture's scope, not treated as passes. Logs retained-
snapshots/{headcheck,shared-peter,shared-miles}.log preserve failures.

Original28d2b60 hashes inline runtime+e8 using28f3a60 and compares runtime+3fc.
Cache0/equal hashes naturally leave bindings unchanged; changed hashes may probe
Ready, allocate/clone an instance, replace a live handle and update its clock.
The captured phase lookup is after this stage, so its snapshot cannot serve as
that stage's PRE. No recorded flags, query result, clock or POST pose is fabricated.
The native branch proof is retained-snapshots/binding-refresh.asm; next-natural
capture handoff adds this stage without requesting an unchanged replay/take.

Lead's independent sync publication review found two nonzero added bytes per
hero. Independent installed DAT1 extraction confirms key9ed982b2/asset88a35371
d939ff79 at offset11664=ab and keydc4c0c1e/asset9098917556d6bbc2 at40315=a3.
Both are actual adjacent DAT1 bytes, not padding invented by the extractor.
Source hashes/offsets are sync-boundary/endpoint-source.json; the original query
oracle also checks every scalar byte for2685 clips. Frozen Run14 roots retain
their independently copied metadata. No whole-graph or Feel promotion.

### 2026-10-04 06:18 — Native tag fingerprint and binding lifecycle stage

RefreshNativeBindings ports complete28d2b60 against its actual runtime/slot/instance
layout. FingerprintTags ports28f3a60 and307b020's reflected CRC with native seed
edb88320, dirty/empty flags, writable terminator and deaddead empty hash. The
orchestrator preserves cached-hash gates, active/not-out predicate, held slot count,
live next-slot links, old identity before Ready, allocation failure, clone/clock
order, saved blend duration across insertion and the final live current-handle write.
Registry, Ready, pool, clone, clock copy, insertion, blend and pin services are
mandatory through BindingEnv; this does not fabricate an actor or pool.

graph_binding_oracle patches only the nine actual CALL sites, retaining original
clone28d9290, clock copy28dae90, BlendOut28daba0, BlendIn28dab40 and pin28dae00
bodies. Registry/readiness/pool/insertion are controlled services with mutations
across callbacks. Native vcruntime memory imports bind installed Wine UCRT exports;
the initial unresolved-memset fixture failure is retained. Whole state includes
all slots, original/allocated instances, blobs and current tables; call arguments,
order and allocation counts are compared.100k tag sets plus50k retained lifecycle
cases yield250000 checks0:178250 lookups,59743 Ready calls,25764 actual original
clones,4330 null allocations. Zero/equal-cache gates and changed bindings are covered.

Shared3b4373ef8 Linux/all-targets+Windows plugin PASS; registered binding CTest1/1
PASS. Optional real-input oracle adds128 complete native tag-set comparisons,
all0 differences. Peter63/Miles62 phase-only updates still match; totals444/438
checks include two failed coverage counters for the same three changed-binding
inputs. Both remain rc1. Logs binding-refresh/{headcheck,shared-test,shared-peter,
shared-miles}.log. No actual live binding-refresh or whole-graph/Feel claim.

Full insertion28cff60 audit shows actor28a8970/28a5340 clock minus runtime+420
drives blend aging at28d0068. The binding path's request flag1 skips the first
instance clock at28d041b; it is not an ordinary fresh class request. Native pool
registration, insertion-side mutation and those clocks remain needed for the owned
Graph adapter. Source proof retained-snapshots/binding-insert.asm; next-natural
binding-stage lookup/Ready/post-refresh-tree contract binding-capture.md is ACKed
and queued by harness32b21b35a. No immediate retake was requested.

Live metadata publication is complete: source9e808be7c, atomic checked-stage
replacement, Peter688b4bf2/Milese4f7684e SHA prefixes. publication.json records
full hashes and1133/1269 extents; the only nonzero extensions are actual ab/a3
bytes proved above. Frozen Run14 copied graph files remain unchanged.

### 2026-10-04 06:40 — Native clock-copy service

CopyNativeClock replaces the original-only BindingEnv clock helper with portable
28dae90. Partial writes retain the native 3f8-before-3f4 order, held 408 value and
+8 dirty flag even for overlapping inputs.50k direct same/overlapping-buffer cases
compare whole memory; the retained binding parent now composes that portable
helper. Total300000 checks0, including the prior250k parent/tag checks. Shared
2551f4bd4 Linux/all-targets+Windows plugin PASS; graph_binding_oracle1/1 PASS3.99s.
Logs binding-refresh/clock-{headcheck,shared-test}.log. Native insertion, registry,
Ready and ownership services remain required; no live graph refresh/Feel claim.

### 2026-10-04 07:00 — Portable native binding defaults

CloneNativeInstance ports every chunk of28d9290. It zeros the allocated header,
relocates28/30/40 pointers using signed32-bit offsets, copies the exact partial
header/tag/pin/sync fields, retains borrowed48/50 pointers and clears438. The
3133720 node copy writes floor(blobSize/16)*16 bytes; trailing bytes stay untouched.
Native flag4 skips blob copy/ref retention; flag26 skips ref retention alone.
Clip-kind1 retains through a required real registry service; the loop retains its
blob pointer and re-reads the live node count after callbacks. NodeSizes is shared
with existing Graph construction, checked against all13 original table bytes.
50k direct clones include37881 retain calls,10000 no-copy branches,7143 no-ref
branches and46875 partial-block lengths;150013 checks0. Initial fixture incorrectly
placed a later node over a zero-stride node; corrected legal ordering, failed log
clone-initial-node-fixture.log retained. Sharedb9eba8f7b3/3PASS19.02s.

StartBlendIn/Out is the single arithmetic body used by Graph and raw BindingEnv
defaults. Raw wrappers retain native dirty writes. Plain C++ multiplication let
LLVM reverse NaN payload operands; strict ordered SIMD wrapper fixes it. The
original oracle's restart argument is correctly32-bit (28dabb1 testsR8D, notR8B).
Initial diagnostic failures remain blend-initial.log/blend-diagnostic.log.400k raw
blends across allfour FTZ/DAZ modes include signed zeros, subnormals, infinities,
quiet/signaling NaNs, threshold neighbors and random words;0 differences on native
and portable SIMD. Owned crossfade behavior is also checked by graph_blend_oracle.

MergeNativePinnedTags ports complete28f3970, reused by portable FreezePins28dae00.
It merges sorted inherited tags with terminated overrides, retaining only inherited
keys, the96-entry cap, hash-cache shortcut, flags, CRC and terminator writes.
20k whole-memory direct merges plus20k freeze calls include same-source/destination
sets, empty/no-pin/no-write gates and truncation. The50k parent now uses allportable
clone/clock/blend/pin helpers, including nonempty pins; actual registry, Ready,
allocation, insertion and clip-retain callbacks remain controlled/required.

Shared9feca630e Linux/all-targets+Windows plugin PASS; binding/query/blend3/3PASS
15.88s; native and portable binding oracle each890013 checks0. Evidence
binding-refresh/defaults-{headcheck,shared-test,portable}.log. No owned Graph
binding adapter/live graph refresh/whole-graph or Feel claim. Complete insertion
28cff60 source includes actual actor-clock aging and initial-clock flag1 gate;
those services still need an adapter rather than an ordinary Request substitution.

### 2026-10-04 08:00 — Complete native insertion and canonical actor clock

InsertNativeInstance ports all chunks of28cff60. Native request options, sorted
six-handle slots, unordered lowest-weight eviction, current-handle tables,
registration errors, new-slot cleanup, sync selection and callback rereads retain
the original order. Its result handle is distinct from its return value (whether
it allocated a slot). Binding refresh uses request flag1, which skips initial
Prepare/Clock; ordinary requests still require both. No Request substitution.

The oracle compares20k original callers against the port:14703 successful
handles,1429 full slots,1690 returned slots and8402 initial clocks. Another5k
retained binding calls compose the complete original insertion,6494 registrations
and0 initial clocks. Registry/Ready/allocation/admission/blend aging/initial-pose
services remain controlled; their live providers are required.

actor::Time ports28a5340 as (actualClock-actor98)*widenedFloat(actor90)+actorA0,
using ordered double SIMD. The temporary animation helper was removed after lead's
07:38 transfer ACK. Existing actor::Lookup28a8970 remains the sole handle lookup;
the insertion oracle executes its unmodified original body against the canonical
port with actual generation/index/table semantics.100k raw time fixtures across
four FTZ/DAZ modes add200k result/read-only comparisons0. Sharede680697c0
Linux/all-targets+Windows plugin PASS; actor pool/storage and graph query/blend/
binding5/5PASS33.29s. Native and portable binding total1185013 checks0.

Insertion defaults additionally port slot return28d20a0, transition lookup28d7da0
with the original308def0 unsigned midpoint search, and active-loop query28d1d20.
Slot return writes the free/live links, presence mask, last-slot graph flag,
layer-index ff and current-handle80000001. AllActiveLooping requires at least one
active instance and every active instance's loop flag. It holds each count across
registry callbacks and reads live next links.20k slot returns,30k transition
queries (duplicate/unsigned keys),20k callback-mutating loop queries add170k whole
state/order/no-write checks0, composed into the full insertion parent.

Shared1c899b533 Linux/all-targets+Windows plugin PASS; graph/actor5/5PASS34.26s.
Native and portable binding oracle each1355013 checks0 on that exact published source. Evidence binding-refresh/{canonical-actor,insertion-defaults}-*.log and
retained-snapshots/{binding-insert,actor-time,insertion-services,insertion-queries}.asm.
Actual actor pool/global clock/registry/Ready/blend aging/initial-pose providers and
owned Graph adapter remain open; the three captured binding-stage input gaps stay
explicit failed coverage. No live graph, whole-graph verification or Feel claim.

### 2026-10-04 08:14 — Native variable admission and preparation

InsertionEnv::Admit now defaults to complete28d1060. Sorted12-byte instance
bindings merge into the16-byte graph variable cache with the native fixed
capacity, duplicate byte-reference counts, unsigned hashes and exact four/eight
byte initial values.28d8c20's indirect first target masks bit15 before addressing
the node blob. Failure retains partial writes and leaves the published count/
sorting untouched. Successful admission uses existing msm2::Qsort, the canonical
3080580/307f6a0 body and unsigned comparator; no second sorting implementation.
40k direct calls include5506 capacity failures and4445 no-binding gates.20k more
original insertion requests compose original admission and its unpatched address/
sort helpers. Shared453ac3ff1 Linux/all-targets+Windows plugin+graph/actor5/5PASS
40.06s; native and portable binding total1515013 checks0.

WriteNativeVariable ports complete28d9be0; InsertionEnv::Prepare ports28d4ac0's
ordered cache-to-binding walk. Frozen/disabled bindings do not write; target lists
retain their terminator and highbit15 selects the actual ramp workspace (+38)
rather than the node blob (+20). Kind0/1 copies4B, kind2 copies8B, other kinds
preserve bytes. Value reads and destination writes retain the native order even
when sources alias targets; changed bytes dirty instance+8. Prepare retains its
initial update count and extents, duplicate-key matching and cache-byte5 gates.
Actual ramp memory is required; the owned Graph ramp adapter remains open.

100k original writer calls/16784 changed results,40000 original Prepare calls and
20000 insertion chains compose the original writer unpatched. Fixtures include
99999 ramp-target offsets and54286 aliased source configurations, including native
no-write gates. Native and portable changed-unit total1755013 checks0. The first
fixture omitted indirect-list terminators needed by Prepare; original runs exited
139, and GDB later trapped at CALL validation after corrupt writes. The legal
terminators were added; no runtime guard or input values were changed. Initial
variable-binding-{first,portable-first,fault}.log retained. Shared9ad17a990 Linux/all-targets+Windows plugin PASS; graph/actor5/5PASS50.08s
and exact published native/portable binding1755013 checks0. Evidence
binding-refresh/variable-binding-*.
Actor/globalclock/registry/Ready/aging/initial-pose providers and owned binding
adapter remain required; three recorded binding PRE gaps stay explicit failures.
No live graph, whole-set verification or Feel claim.

### 2026-10-04 08:22 — Native crossfade clock

AdvanceBlend ports leaf28db420 and replaces Graph::StepBlend's duplicate
arithmetic. Native scalar SIMD preserves operand order, DAZ/FTZ and unordered
comparison flags. For blend-in, unordered elapsed/seconds select multiplication
and then clear BlendIn via native CMOVBE; the former ordered C++ comparison kept
it. Blend-out clears active/out flags on unordered/nonpositive elapsed; a nonblend
keeps elapsed and resets weight.400k raw cases acrossfour FTZ/DAZ modes compare
whole native instance bytes, including40426 unordered blend-in completions.

Shared84c5052e9 Linux/all-targets+Windows plugin PASS; graph query/blend/binding and
actor pool/storage5/5PASS49.67s. Exact published native/portable binding each
2155013 checks0. Existing50000 owned Graph crossfade/mixer scenarios pass with the
single shared arithmetic body. Evidence binding-refresh/blend-clock-* and
retained-snapshots/blend-step.asm. Native Actor/time/registry/initial-pose providers,
owned binding integration and the three captured binding PRE gaps stay required;
no whole-set/Feel promotion or unchanged corpus rerun.

### 2026-10-04 08:28 — Borrowed graph-instance registry reader

LookupNativeInstance ports leaf28b6720 in the character animation API. Native
zero/negative handles reject before registry access. The low14 bits select a
16-byte slot through registry+2a0; the16-bit generation at slot+a must equal
uint16(handle>>14). Bit30 is ignored, unlike the sign bit. No invented count guard
or actor-handle semantics are added. The caller must own the actual16384-slot
registry table and its pointed-to instance lifetimes.

The binding oracle's required registry provider now executes the unmodified
original lookup versus this reader. Its controlled ownership still defines the
records; allocation/registration/retirement are not replaced or fabricated.
500k direct queries cover matching/stale generations, null slots, arbitrary
handles, zero/sign and bit30 aliases. Complete borrowed registry/table snapshots
are checked throughout the query batches. Shareded877c379 Linux/all-targets+Windows
plugin+graph/actor5/5PASS51.15s; exact native/portable total2655991 checks0,
194709 resolved/71429 bit30-alias handles. Test-only12ec60409 additionally supplies
a null registry to zero/sign handles, exercising the native no-read edges. Final
shared12ec60409 Linux/all-targets+Windows plugin+graph/actor5/5PASS56.64s; exact
native/portable binding each2655991 checks0. Source
retained-snapshots/instance-registry.asm, binding-refresh/instance-registry-guards-* logs.

Lead08:25 confirms the actual Actor/time producer is unavailable:resource38/40,
retained pool, Scene, ActorPoolAcquire and component startup still require real
Settings/profile/context/storage. Canonical actor::Time is ready, but neither an
owned Actor nor actual global clock can be handed off yet. Owned graph binding
integration must preserve this prerequisite. Harness's three retained binding PRE
gaps and target Miles6eb97095 emission remain unavailable; next-natural spec is
already on main. No whole-graph, live factory or Feel claim.

### 2026-10-04 11:25 — Shared Actor/cloth bitmap allocation

`msm2/bitmap.h` exposes complete312af80 Allocate and312b8b0 UpdateSummary.
The native0x28-byte header borrows three64-bit arrays (top/middle full-word
summaries and occupied leaves), capacity/count/highest index/peak count. Bit0
is the MSB. Search preserves native32-bit wrapped capacity rounding, signed
bounds/counters, full-word propagation, no-write edges and aliased-array order.
This helper allocates slots, not heap memory; actual backing initialization and
lifetime remain caller-owned. Actor construction/hosting stays lead-owned.

Normal `re/cloth/lift.sh` regeneration replaces both duplicate generated bodies
with calls to the common API:388→386 functions,384 other bodies byte-exact;
only setup2bdc220 and setter312b110 call sites change. Program constants remain
unchanged. No manually patched generated source or new trace required.

Shared36c754729 Linux/all-targets+Windows plugin PASS; bitmap native/portable,
Actor pool/storage and cloth creation/lifetime/task-graph/gravity/finish-load
9/9PASS16.71s. Each bitmap oracle checks the unmodified original allocation
and summary helper against the common body:40004 retained chains,175310 slot
allocations/164954 exhausted calls,176000 direct summaries,20000 array aliases,
80004 signed/extent guards,13575 top/48083 middle changes;1549052 whole-header/
storage/result comparisons0. Cases cross64,4096,262144-bit boundaries and the
actual112640 Actor capacity; no registry or heap answers substituted. Existing
cloth300-frame native/lifted comparison16058400 floats0 and teardown baseline
pass. Evidence data/scratch/anim-blend/bitmap/{regen-audit.json,headcheck.log,
shared-tests.log}, exact CTest LastTest.log under the published SHA.

Actor bitmap API is ready for the lead. Actual Actor resource/pool/component
producer, graph binding PRE gaps and Miles6eb97095 emission remain required;
no whole-graph or live Actor/Feel claim.

### 2026-10-04 11:40 — Complete common bitmap lifetime and enumeration

Set312b110, Clear312b540, Reset312b810 and List312b1a0 now share the same
bitmap module. Set of an occupied slot still succeeds without counter writes.
Clear checks the native highest index (not capacity), updates summaries only
for formerly full words and scans backwards only after clearing the highest.
Reset holds signed capacity across three ordered zero fills, resets count/highest
and preserves peak. List holds highest/source pointer and each current word,
observes later words after output writes and deliberately truncates indices to
u16 without consulting capacity/count. Array/storage lifetimes remain borrowed.

The normal cloth generator now calls the common API for all six bitmap bodies;
none remain in hcl.inc. Complete regeneration audit:388→382 functions,377
unrelated bodies byte-exact; only five original cloth callers change. No program
constants or captured trace inputs changed. Allocation and Set share one ordered
occupancy/counter publication body. Lead retains Actor parent integration.

Sharedd4bc1f22e Linux/Windows+9/9PASS19.54s for lifetime; final762b30602
Linux/all-targets+Windows plugin+same9/9PASS24.45s adds original enumeration.
Native and portable each preserve the original40004 allocation chains/1549052
checks0, then248000 Set/233500 Clear/72500 Reset calls with141500 releases,
139508 backward scans and10000 reset aliases add1862000 checks0. List16000
roots emits410545415 u16 entries (325015506 above65535),10000 output/source
aliases add54000 checks0. Combined each3465052 whole-state/output/result
comparisons0; original parents/helpers unpatched and native reset uses installed
Wine UCRT memset. Source/operator contexts and complete old counters retained.
Cloth creation/teardown,3600-frame YoungPeter task lifetime,gravity,finish-load
and Actor pool/storage regressions pass. Evidence bitmap/{lifecycle-*,complete-*}
and exact published CTest LastTest.log. Actual Actor/backing/component producer,
retained graph input gaps and Miles6eb97095 emission remain required; no live
Actor, whole-graph or Feel promotion.

### 2026-10-04 11:54 — Native bitmap backing initialization and cloth controls

Init312b720 partitions actual caller-owned contiguous backing into top/middle/
leaf arrays, publishes capacity/count/highest/peak, then runs three ordered
zero fills. Nonpositive capacity or null backing clears the native header;
no allocation/default extent is invented. API is bitmap::Init(header,capacity,
backing). Lead owns actual2960ce0 resource storage and28a7220 parent composition.
Cloth Rig now uses this initializer instead of manually constructing four
bitmap headers around its existing64-slot backing.

Native Init starts highest=-1, exposing Rig's manual gravity tracking (leaf/
count/peak only). Replaced it with Set/Clear(record+c2), exactly as2bdf650 and
2bdf5a0 call them. Clearing retains the native flag2 gate; joint setter keeps
flag/joint/8-byte+4-byte source write order. Removed old direct bitmap writes.
Gravity-cycle reference now executes the unpatched original joint/world
setters, bitmap helpers and simulation update; owned-system availability and
existing single-record map remain controlled required services. Reference no
longer shares Rig::setGravity with the tested side.

Shared83e5a26b5 initializer Linux/Windows+9/9PASS; finala9d50f6d5 Linux/all-targets+
Windows plugin+9/9PASS24.27s. Each native/portable bitmap oracle adds47275
initializer roots/2731 invalid inputs/17272 actual Init→Allocate→Set→Clear→Reset
chains/10000 header-backing aliases;435449 new/3900501 total state/output/result
checks0. All prior allocation/lifetime/enumeration inputs and counters remain.
Strengthened300-frame native joint/world gravity cycles16058400 floats0;
two3600-frame YoungPeter task lifetimes321120000 floats0,teardown baseline
and other Actor/cloth checks pass. Evidence bitmap/{init-*,gravity-*} plus exact
published CTest LastTest.log. Actual Actor/components/owned backing providers
remain required; no wholegraph,live Actor or Feel claim.

### 2026-10-04 12:07 — Native ComponentPriusList storage and teardown

New msm2/components.h and port/actor/components.cpp expose Init29bf5a0,
InitPointers29bf720 and Destroy29bf510. Inputs retain actual authored32-byte
entries, offset/pointer payloads and source backing. Registry lookup, named heap
allocation/free and object reference release remain required services. Positive
entries retain their registry type across allocation; size is reread after each
callback/copy, rows publish payload offset/size as nativeu16, and the live count
field is incremented in native order. No class factory or backing is invented.
Destroy holds signed-u16 count while rereading the allocation per release and
the final free-size flag; it preserves trailing list storage. Transient pointer
arrays require the original nonnegative input-count domain.

Shared5852a6fbd Linux/all-targets+Windows pluginPASS; initial native and portable
fixtures faulted in original __chkstk at GS+10 before a comparison because the
fixture had no TEB.StackLimit. The corrected fixture supplies actual pthread
mapped stack bounds; original parents, stack probe and installed WineUCRT
memcpy/memset remain unpatched. No production port change from this fault.
First logs components/tests.log and first-fault.log retained.

Final shared6d7c3d920 Linux/Windows+9/9PASS14.84s. Native and portable each60196
retained roots/300980 whole-list/entry/heap/result/order comparisons0;499892
registry lookups,28389 allocations,836 allocation failures,242588 releases,
20015 frees,12459 allocation rereads,16 wrapped size cases and1000 entry aliases.
All seven prior Actor/bitmap/gravity regressions pass. Evidence components/
stack-{headcheck,tests}.log plus exact published CTest LastTest.log. Lead retains
ActorAsset/manager placement; actual registry/heap/refcount producers and Game
Actor remain required. No live Actor, wholegraph or Feel claim.

### 2026-10-04 12:17 — Actual component type lookup and reference release

LookupType29bfbe0 reuses settings::FindMap3093b20 rather than another hash
implementation. Caller passes actual BAE4948 map and live BAE4930 pointer
table; the current native row index selects a type only after the canonical
lookup succeeds. Existing Reader/Errors forward map division-fault policy;
there is no registry-ready/default-type substitute. Original registry map
constructor/setup/insertion produce this controlled fixture's storage. Native
initializers run through unpatched lookup/map functions in the composed mode.

ReleaseReference29ba8f0 uses the native plain wrapping u32 decrement at+8.
Only a zero result invokes the actual type vf10 with the owned object+10, then
clears type/object pointers and frees the wrapper. Callback mutations to
reference count/list allocation/free flag retain native ordering; class
destruction and named heap remain required ReferenceServices. Native last-owner
helper and list destructor are unpatched in the composed reference fixture.
No object factory, static class table or registration startup is fabricated.

Shared285323717 Linux/Windows+6/6PASS64.18s for actual lookup: nativeportable
each100000 direct/400000 state-result-fault checks0 (69952 types,26907 missing,
3141 actualDIV faults) and20000 actualInit→originalregistry/map→Destroy roots/
100000 state-order checks0. Existing60196 roots/300980 input/counters unchanged.
Final shared84a5f104a Linux/all-targets+Windows plugin+same6/6PASS74.91s adds
110000 original-reference roots/550000 state-heap-order checks0:16667 final
owners,83333 retained/wrapped counts,79974 composed list row visits. Combined
each190196 retained list/reference roots/950980 comparisons plus100000 direct
type lookups/400000 checks =1350980 comparisons0. Prior ActorAsset and Settings
regressions pass. Evidence components/{registry-*,reference-*} plus exact SHA
CTest LastTest.log. Actual class registration/factories, metadata, heap and
Game Actor producer remain required; no liveActor/wholegraph/Feel claim.

### 2026-10-04 12:25 — Component registry initialization parent

InitializeRegistry29bfcc0 uses the actual live registered type count/table and
initialized byte. Zero count returns without writes; otherwise the required
29bfdf0 builder runs before sizing a permanent hash-map allocation. Signed
count doubling wraps exactly, then capacity is at least8. Canonical SetupMap,
NameHash, FindMap and InsertMap build class-name→index entries; duplicate
diagnostics preserve native argument ordering and live count/table rereads.
No extra hash/map implementation, registered type graph or allocator is added.
Actual permanent heap, type builder, diagnostic and division-fault services
remain required. Original parent/CRC/map bodies stay unpatched in the oracle.

Sharede7e0106a5 Linux/all-targets+Windows plugin+8/8PASS75.83s. Native and
portable each60000 retained roots/420000 whole-map/heap/globals/result/order
checks0;55000 builders,51765 permanent allocations,184365 duplicate notices,
5000 early no-write edges,5959 failures,5000 negative and10000 wrapped initial
count cases. All prior component/reference/lookup, ActorAsset and Settings
input cases/counters retained. Evidence components/bootstrap-* and exact
published CTest LastTest.log. Actual component class/metadata producer29bfdf0
is now assigned here by lead12:21; heap/Actor/Game binding stays lead-owned.
No actual class startup, Game Actor, wholegraph or Feel claim.


## 2026-10-04 16:01 — Component type graph and Prius metadata

`port/actor/types.cpp` implements full native29bfdf0. Required scratch begin/end,
permanent/scratch allocation, metadata initialization and diagnostic services
preserve caller ownership. Registered linked classes become an ordered table
through native0x40 temporary nodes, inheritance children and explicit dependency
edges. The fixed ten-level native DFS, reverse topological stack order, partial
failure writes, live count/global rereads and signed capacity arithmetic are
retained. Native DIV by zero remains an explicit fault; normal failure runs the
scratch destructor. No allocator, registered class graph or startup object is
fabricated.

InitializeType29baad0 builds className+Prius in native256-byte scratch, queries
canonical settings::NameHash/LookupStruct and uses the first non-base ancestor
schema only when own schema is absent. Actual C14E4B0 registry and BAE48AC UID
are inputs. BoundedLength3082be0 and CopyBounded30822a0 now live in the existing
msm2/strings.h, after lead15:41 and character-audio12:30 narrow transfer ACKs;
PathBasename is unchanged and audio consumer replacement stays audio-owned.
The bounded helper preserves native endpoint reads, including the fault at a
protected limit byte. The copy only writes payload+NUL, retaining untouched tail.

RegisterType29bfb00/29bfb60 and RegisterDependency29bfb30/29bfb90 each share
one implementation. Actual startup gate9F017B8 and BAE4930/38/40 are caller
references; wrapping count increment, disabled dependency gate and empty-head
no-write link edges remain exact. Actual per-class static constructors/vtables
and DDL/heap/startup producers still must supply those records. This is not a
Game Actor or whole-graph/Feel verification.

Shared190663006 Linux/all targets+Windows plugin passed. Native+portable four
new tests PASS4.17s: each23192 builder roots/434536 wholeheap/global/result/order
checks0;3000 original static-registration→Build→original names/CRC/registry
chains,33205 retained schema pointers and zero controlled metadata answers.
Direct registration covers30000 types+30000 dependency roots,4286 disabled
gates,1766 count wraps and16000 empty-head retained links. Metadata100000
string pairs+2 protected-bound guards+60000 schemas/720002 checks0,45226
truncations,31779 own/15323 fallback/11888 absent schemas,90000 base skips,
1010 native DIVs. Eight unchanged component/reference/registry/ActorAsset/
Settings tests PASS70.48s. Final shared e788b799b Linux/Windows+new4/4PASS4.32s preserves all
original builder cases using isolated registration RNG;7382 successes,15683
normal failures,127 native DIVs and192 retained builder chains. Source bodies
match the prior12-test pin; eight unchanged regressions are not repeated.

Initial metadata-tests.log endpoint failure retained; corrected volatile read
passes protected-byte proof. metadata-bound-tests.log abort was the fixture's
coverage assertion: destination capacity had been linked to source length and
never truncated. Independent capacities fix coverage without changing outputs.
Initial GDB in metadata-bound-abort.log is retained. Authoritative positive
logs components/metadata-complete-{headcheck,tests,regression}.log and exact
published CTest LastTest.log. No game/capture/render was launched.


## 2026-10-04 16:17 — Native static class record producer

InitializeStaticType in the existing components API shares the complete
Component25ce60, HeroLocal102e00, PhysicsComponent266820, HeroCharacterf4060
and HeroBase2d4530 record construction. Original9F017B8 startup gate and
case-sensitive name hash precede all writes. A repeated hash emits only the
required duplicate diagnostic; new records preserve native+68 temporary pointer,
+c8 schema,+dc index and tail bytes, while setting the exact callback/name/size/
parent/flag fields and registering through the shared writer. Actual caller-owned
class storage, names, callable C++ bindings and parent identities remain required;
no native executable pointer is supplied by production code.

Complete five constructor sources read before the family extension; native
original parents/CRC/registration unchanged. Shared32ab3381f Linux/Windows+
8/8PASS6.27s first proof: three constructors60000roots+42857 retained/617142
whole-record/globals/order checks0 eachnativeportable. Shared5929e536d
Linux/Windows+two changed tests2/2PASS0.86s: all five100000 roots+71428 retained/
1028568 checks0;16667 disabled,11905 duplicate,71428 newly constructed records
and4202 count wraps. All earlier three-class fixture inputs/RNG retained.

New10000 retained five-class→fulloriginalBuild→originalPrius/CRC/DDL query→
fulloriginalRegistry chains add80000 checks0 each,combined1108568/path.
8104 ready,986 permanent-allocation failures,910 disabled no-write chains;
9090 actual Component constructors produce BAE48AC base UID, consumed by the
original metadata fallback. Original metadata is never a controlled answer.
Required permanent/scratch allocations are hosted; actual constructed DDL
registry storage is explicit, opaque schema payloads are not parsed by this
fixture. Actual callbacks, DDL/heap/startup and Game lifecycle hosting remain
open. No Actor identity, wholegraph or Feel verification.

Authoritative components/static-{headcheck,tests}.log and static-composed-*
plus each exact published CTest LastTest.log. No game/render/input capture.

## 2026-10-04 16:36 — Class registry through the permanent allocator

The static class oracle now appends10000 full five-class→Build→Prius→registry
chains with original2af4460/3131670/3131a10 left intact. The port uses lead's
canonical LinearHeap API. Only scratch allocation and final OS commitment/
failure/diagnostic services are controlled. No production heap body changed.
Prior100000 constructors+71428 retained+10000 class chains and their RNG inputs
still produce1108568 checks0 on each path.

Sharedc41e88212 Linux/alltargets+Windows plugin passed; both changed tests
PASS1.11s. Each native+portable adds110000 whole-class/table/backing/header/log/
global/result/order comparisons0:2879 ready chains,6212 allocation failures,
3440 OS commit calls,374 rejected commits,1127 mutating commit callbacks and
6212 actual failure callbacks. Commit callbacks mutate committed/used/peak,
base address and log pointer; native held offsets versus live field rereads are
preserved. Unused log bytes and heap state are compared; authored log purpose
strings compare by contents across PE .rdata/C++ literal address domains.

Actual platform page sizes/backing, heap startup, scratch lifecycle, constructed
DDL registry and callable class bindings remain required before Game Actor
startup. This fixture does not supply runtime IDs, component factories or global
graph clocks. Authoritative components/static-permanent-{headcheck,tests}.log,
exit0 and exact published CTest log; no game/capture/render or Feel claim.

## 2026-10-04 16:54 — Native object constructor family

The class record's+d0 slot is a constructor, not a destructor: original
Component25ce60 supplies29ba280 and HeroLocal102e00 suppliesf017c0.
StaticTypeDefinition now calls this member constructor; write/layout behavior
is unchanged. Reference teardown's actual+50 function is separate. The initial
board description incorrectly said f017c0 calls29ba280; it inlines those base
writes and calls only2d695d0. The correction and full source are retained.

components::Construct writes the native base+0/+1c/+20/+44 fields and retains
the Actor/owner and all other bytes. HeroBase347ccb0 uses the same final writes
with its supplied vtable. ConstructHero shares identical HeroCharacteref68a0/
HeroLocalf017c0 fields (+f0/+110/+118/+124). ConstructPhysics implements full
2be3e80 pointer/count clears plus native2bd6b80 invalid handle at+3bc. Actual
callable vtable bindings are required arguments; none is read from a native
executable or fabricated by production code. No Actor/cache/time/heap value is
initialized beyond the native constructor writes.

Sharedd3d13e0ee Linux/alltargets+Windows passed; native+portable changed tests
2/2PASS1.07s. Each executes the original static class registration, then calls
its actual+d0 function unpatched:50000 object cases per class/250000 full-object,
guard and retained-byte comparisons0. All earlier base/HeroLocal cases and RNG
inputs remain intact, alongside prior1218568 static/registry/allocator checks0
(combined1468568/path). Base-only d77950k and HeroLocal19ab100k proofs remain
available; final family reuses one hero initializer. Source files include
base-component-complete.asm,hero-local-constructor-complete.asm and
remaining-object-constructors.asm; both native handle leaves are unpatched.

Lead owns replacing DodgeManagerConstruct's copied base prefix after publication,
and real Actor/heap/class callback hosting. Actual virtual methods/destruction,
DDL/platform/startup and the missing graph binding clocks/emission remain open.
Authoritative components/object-family-{headcheck,tests}.log +exit0 and exact
published CTest log. No Game Actor, wholegraph, render or Feel claim.


## 2026-10-04 18:18 — AnimControllerComponent BODY startup dependency

Lead's installed BODY inventory contains eff0c38f (AnimControllerComponent)
in both Peter and Miles. Full native250380 static record producer and
28cac10 constructor sources were read, along with complete28f8670 graph-header
and307eba0 private RNG leaves. No clock or allocator service is called by this
constructor. ConstructAnimController reuses canonical Construct, resets the
exact embedded header words and private random state, then writes the native
trailing pointer/count fields. Most of the0xe08 object, including Actor/graph/
clock bindings, remains untouched. Actual callable base/controller vtables
are caller-supplied. ResetXorshift128 is now a public common helper; renderer
ACKed consuming it for the existing fur generator after publication.

InitializeStaticType now models the five additional native callbacks at+30..50
and raw+58 value0x80. Earlier board identification of BA9E3F8 as+f8 was wrong:
BA9E3F8−BA9E3A0=+58; corrected before the native comparison. +f8 remains retained.
Existing five-class records continue to clear30..58 exactly, preserving all
previous generated inputs/RNG/counters. No existing static callback is replaced
with a native executable pointer in production.

Shared0963aee3d Linux/alltargets+Windows plugin PASS; native+portable tests
2/2PASS1.24s. Each adds20000 original static roots/120000 full-record/globals/
order checks0 (3334disabled/2381duplicates/14285created),50000 class+d0→complete
object+embedded helper/guard/retained-byte checks0, and10000 six-class→original
Build/Prius/registry chains/88104 checks0. The actual generated registry resolves
eff0c38f8104 times;986 allocation failures and910 disabled chains remain exact.
Combined258104 new comparisons0/path; old1468568 inputs/checks unchanged,
combined1726672/path. Original static/constructor/header/RNG/metadata/map parents
are intact. DDL/scratch/permanent heaps and actual runtime class/vtable/lifecycle
bindings remain required; no Game Actor/wholegraph/Feel verification claim.

Evidence components/anim-controller-{headcheck,tests}.log, exit0 and exact
published CTest log. Sources lead/game-loop/anim-controller-{source,constructor}.asm
and components/anim-controller-helpers.asm. No game/render/capture jobs launched.


## 2026-10-04 19:10 — Installed BODY class source for live Actor placement

Observed integration dependency from lead: PlaceActorAsset28a6e30 calls
ComponentPriusList Init29bf5a0, whose actual LookupType29bfbe0 must resolve
the installed Peter29/Miles11 authored rows. InstalledComponentTypes now owns
cold0xe8-byte ClassInfo records from the installed PE and extracts declaration
names/sizes/flags/callback identities from bounded, validated native static
writer schemas. No game code executes in this reader. The inheritance closure
is29 records:26 authored class names plus Component, AnimListener and
SkinManagerBase. AnimListener250550 was omitted by the RTTI-derived index; its
complete source was read and the actual parent restored. Constructor/update
addresses remain opaque identities for checked C++ dispatchers, never callable
native pointers. InitializeStaticType now preserves all declaration slots and
the separate native property bytes/29ba870 wrapping UID counter. Real class
registration, BuildTypes and InitializeRegistry remain the canonical services.

InstalledImage previously rejected these cold records: .data has virtual extent
0x2a349a8 versus raw0x131f400 from RVA0x991c000. The narrow fix reads only the
raw overlap and zero-fills the declared virtual tail, matching the PE loader;
this also unblocks the independently observed SettingsHeap source failure.
No runtime/captured global or selected capacity replaces the installed input.
The first source failure is retained in installed-types-tests.log and GDB;
subsequent unresolved AnimListener and mistaken256B fixture extent failures
are retained too. Actual ClassInfo ends at0xe8; adjacent Component+f4 is the
separate BAE4924 property sequence, now compared separately rather than copied
into each owned class record.

Shared178d0938b Linux/alltargets+Windows PASS. New original-parent source
oracle29classes/29029 full-record/count/UID/registration/diagnostic checks0,
including5800disabled/5800duplicates/17400created and a complete cold sequence.
Existing native+portable component_static regressions passed unchanged on the
loader change; existing settings_input native+portable2/2PASS44.93s on the final
source pin. Authoritative components/installed-types-{extent,settings} logs.

SimpleEnterVolume has a Prius schema but no class name/static producer/RTTI or
class hash in installed code/data (only the Prius descriptor hash). No class
is invented for that authored row; the actual native lookup must still be
queried and its absence reported. Full registered Prius DDL ownership, real
permanent/scratch/limit providers and Game integration remain open. This is
component input proof, not a live Actor, playable change or Feel acceptance.


## 2026-10-04 19:43 — Common installed Prius DDL source for actual Actor registry

Lead's live Actor placement still needs the constructed DDL registry behind
InitializeType29baad0. Character-audio transferred its private Selector reader
after published8fd5922fc, preserving its four allocator getters and complete
authored parser proof. DdlMetadata is now the single rebasing owner for BODY
and Settings: complete0x110-byte installed header, primitive/struct/string
field tables, map-key kinds, name/description strings, enum wrappers and bitmask
tables. Callback slots through+108 and annotation identities+a0/+a8 remain
exact opaque installed identities. Callers must dispatch callbacks/annotations
to checked C++ providers; these addresses are never executed by the runtime
reader. No property backend or DDL defaults are fabricated. Settings retains
its existing stricter supported layout validation, not a second table owner.

DdlSource reads the actual CRT _initterm table chosen at5067e45..58, recognizes
only exact descriptor/registry/RegisterStruct registration leaves and resolves
the native last registration per hash. It owns only requested types plus their
actual kind13 struct dependency closure. registerLoaded uses canonical
RegisterStruct30bc4c0 with caller-owned storage/Reader/MapEnv, in original CRT
order. RuntimeSettings can equivalently consume types() in that order.
Metadata and class sources must live as long as their registered pointers.

This discovers zero-field Prius records absent from reflect.tsv: actual
SimpleLocatorFXCrawlManager317670, BreathIntensityTracker1dea40 and
SkinManagerBase319d80. AnimListener has no registration leaf; canonical
InitializeType retains its missing own-schema/fallback behavior. The authored
SimpleEnterVolume Prius is real while its component class remains absent;
those two facts are kept separate. No TSV/cache or captured registry is used
as production input. Full CRT source/inventory saved components/ddl-*.

Shared4cbf10b92 Linux/alltargets+Windows PASS; ddl_source_oracle1/1PASS0.37s:
71 BODY/Settings closure types,2248 full-table/header/string checks0,936 actual
native field queries,1602 string comparisons,31 enums/3 masks,213 original
registry queries,29 intact original component metadata parents. Actual
RegisterStruct/lookup/metadata parents stay unpatched. Original Wine UCRT
memcpy/memset imports are bound in the oracle; first unresolved import and
missing portable standalone link failures remain retained in ddl-source-* logs.

Authored allocator settings native/portable2/2PASS on af614091d: each16 complete
91265B parses/208 state-order-budget checks0,368 Limits rows/6016 notices/96
nonzero budgets. Existing settings_input native/portable initially failed at
the old line1505 guard requiring replaced selector fields to be zero. Narrow
common-reader fixture ownership was coordinated on the board19:40/47/51, with
lead/physics having no overlapping test hunk. The guard now compares exact
owned strings/auxiliary tables and their distinct pointer placement. Original
generators/counts/counters and all other test behavior remain unchanged.

Final shared efff2f72d Linux/alltargets+Windows PASS; combined5/5PASS48.78s:
ddl_source_oracle, allocator_settings_source/portable, settings_input_oracle/
portable. Original failure logs remain ddl-source-{linked,crt}; final logs
components/ddl-source-complete-{headcheck,tests}.log and exit0. No live Actor/
Game or Feel claim; actual heap/startup/component callback providers remain
lead's required consumer inputs.


## 2026-10-04 22:00 — real component registry and BODY placement consumer

Observed standalone blocker: lead's actual PlaceActorAsset28a6e30 delegates
PlaceComponents29bf5a0, which needs the registered native component ClassInfo
and Prius metadata plus normal scratch/permanent/Dynamic services. Narrow
consumer ownership ACK21:37; Settings registry accessor/lifetime ACK21:43/47.
Resource/Game orchestration remains lead-owned.

Msm2ComponentRegistry(host,ActorHeaps,requiredScratch) initializes the installed
29-class static registration, lazy actual class+Prius DDL dependency closure,
canonical BuildTypes/InitializeRegistry/LookupType and Init/InitPointers/Destroy.
It reads actual cold image state and the parsed Scene ComponentBlockSizeMax
field through the installed DDL selector; no literal class pointers/capacities
or captured registry inputs. Permanent and Dynamic storage use real checked
ActorHeaps. Actual type callbacks remain opaque identities with mandatory
providers. SimpleEnterVolume class stays genuinely absent; missing own schema
retains native ancestor fallback.

Shared DDL is retained by Settings through its teardown, so borrowed registered
metadata survives destruction of the component-registry owner. All placed
Actor/list users must be destroyed before the registry/Actor heaps. Caller owns
actual scratch startup/TLS selector and component reference vf10/heap release.
Scope/selector contracts are documented in
data/scratch/anim-blend/component-registry/scratch-contract.md.

Source25cab1abc Linux/alltargets+Windows PASS. New original-vs-runtime check
PASS0.41s; batched registry+existing Settings regression2/2PASS0.81s. Registry
209 state/order/lookup/payload checks0:29 complete0xe8 ClassInfo records,39 BODY
rows/18868 copied bytes across installed Peter/Miles,4 absent classes, native
teardown and registered-metadata lifetime. Settings201 checks/93671 bytes/33
strings0 retains the original real heap/authored startup proof. Native static
writers, builder, metadata/map, placement/teardown, __chkstk and scratch
Initialize/Begin/End/Allocate parents are intact. Only scratch main selector is
controlled in the oracle; runtime never calls mapped executable functions.

Initial785f test fixture incorrectly combined reserve+commit (unsupported
allocation type); fixed native separate calls. Next8756 original Lookup fault
at3093b2f was fixture ABI missing RCX map; corrected map/hash arguments,
production consumer unchanged. First failed logs and one pinned GDB remain
in component-registry/{785f143f0,8756d7f91}. Final headcheck.log, test.log and
regression.log preserved. No owned jobs/game locks. Next actual consumer
confirmation belongs lead after EngineSettings/normalScratch producer binding;
no live Actor, whole-graph verification or Feel claim.


## 2026-10-04 23:06 — authored Render settings for reached ModelManager startup

Lead22:56 assigned the actual ModelManager startup dependency: native Render
container a002608/name811d470/objectc144400/typea000690, size0x2d8/178 fields.
It must supply real RenderEnable and signed ModelSubsetGpuRegistrySize; installed
cold values or disabling the GPU table cannot substitute. Lead owns the sixth
Msm2Settings container/bootstrap consumer; engine-render owns actual Model
GPU/default geometry providers. Narrow additive settings.h/SettingsSource APIs
were announced22:58/59, leaving the Settings consumer untouched.

RenderSettings lifecycle reimplements complete Construct2fece80, Clear2fed0f0,
Default2fedb10→2ff3760, Reset2fec560→2ff2370 and Init2fedbe0→2ff2370. Actual
bootstrap Init is metadata+100, not field-default+e8 or copy/reset callback+e0.
Numeric stores preserve the two parents' original order and untouched padding;
Reset alone zeros title ownership before SetString. Title comes from the
installed2ff28c0 source operand8363550 (28 bytes plus NUL), with native context
rereads and managed string allocator/release boundaries. Native3046fb0/3047930
vector headers and masks are initialized in the same order, including both
presence masks. No new SIMD/platform assumptions or synthetic callback results.

SettingsSource owns Render and the required DDLVector2(a00ba90/0x28)/
DDLVector3(a00bd30/0x30) metadata through the canonical DdlMetadata owner.
Register all three in the actual Settings DDL registry. Callback identities and
annotations remain opaque; real providers are required. Public renderDefaults,
renderSelectorMetadata, renderVector{2,3}SelectorMetadata, renderEnable and
modelSubsetGpuRegistrySize read actual owned selectors/live objects.

Source4ab58ab86 Linux/alltargets+Windows PASS. render_settings_oracle/portable
2/2PASS4.41s, each30000 original lifecycle roots/210351 whole-object/arena/
callback-order/result/metadata/parser/body-guard checks0. Each16 complete
91265B authored parses/6064 notices match the intact native parser/registries;
RenderEnable1 and game-profile subset count131072 (81920 with that profile
omitted) are independently compared through native fields. Original parents,
canonical string routines, vector helpers and map/parser remain unpatched;
required heap/context/locale/diagnostics hosted only in the proof. Callback
mutations of context, storage and mask fields are retained.

Relevant unchanged Engine oracle/portable +real msm2_settings_host_test3/3
PASS4.82s on the same immutable4ab58 pin: Engine210222 checks0 each, real
SettingsHost213 checks/93964 bytes/38 strings0. Sharedsource addition retains
all five prior containers. Earlier fixture adaptation syntax miss was corrected
before commit; no failed native numeric run or tolerance change. Final logs
data/scratch/anim-blend/render-settings/4ab58ab86c8ad35ccf7d5d02ed0081c353bb436f/
{headcheck,test,regression}.log. Mechanical source audit under render-settings/
emit.py is scratch only; original sources are renderer/model-manager/
render-settings-*.asm. Next confirming run belongs lead: actual sixth-container
initialization→ModelManager startup with actual enabled GPU/device/default
providers. No loaded Actor, live animation or Feel promotion.


## 2026-10-04 23:34 — named-object creation for reached namespace startup

Lead/world23:23–25 transferred complete wineserver create_named_object3e210
and cold1745e into new input_names.h/.cpp. Ambient23:33's same real-thread
namespace preflight now reaches root initializer27f80; this helper is required
by that actual startup, not an invented Sessions tree. World retains root,
directory and namespace initialization. Existing lookupInputNamedObject,
allocateInputObject/Memory and grab/release APIs remain canonical.

createInputNamedObject(root,ops,name,attributes,descriptor,state,directory,
namedServices) preserves native empty-name allocation, OBJ_OPENIF existing-object
status/type gates, length-captured inline name allocation, security rollback,
actual live ops+78 link dispatch and OBJ_PERMANENT reference/flag writes. Name
storage is length+0x26, filled55; copied bytes at+24 do not invent a terminator.
Failure discards the new object directly in native free/type-count/list order;
it does not run release/destructor/unlink virtuals. Security and link callbacks
may mutate current thread, descriptor/type fields and name storage; live rereads
and untouched padding are retained. setSecurity receives descriptor, previous,
mask15 and actual current process token. linkName receives live callback identity,
object, record and resolved directory and preserves raw int32 truth semantics.
Both providers are required; missing security stops explicitly.

Source c9ab06bff990b31b7b61fc5fcf934453c0ae99d0 shared Linux/alltargets+Windows
PASS. New native/portable2/2PASS2.73s: each30000 original creation calls/150015
whole-arena/guards/globals/result/callback-state/order/cold/body checks0. Ten
original parents, including lookup/allocator/mem_alloc/ref/cold, remain intact;
only required set_sd_from_token_internal and link/lookup virtual boundaries are
controlled. Fixtures include allocation failures, failed/reused security,
collision/type errors, raw negative link success and original reference-overflow
assertions. Existing objects/directory/object_cleanup native+portable6/6PASS7.08s
same pin; old inputs retained, no repeated full set. No numerical fixture failure
or tolerance change. Final logs data/scratch/anim-blend/input-names/c9ab06bff/
{headcheck,test,regression}.log, exit0. Code rebase queue9f6984595.

Character owns the checked descriptor merge3dbe0 and is exporting its return-
pointer API; no duplicate security body added. World owns directory link27ee0
and lookup279b0; actual root/type/heap/token/name provider startup stays required.
Next confirming run: World root27f80 composition and ambient's same namespace
preflight after real startup binding. This is component proof only: no namespace
boot return, loaded Actor, playable locomotion or Feel promotion.


### 23:40 — original named parent with canonical security merge

Character's mergeInputSecurityDescriptor exportfc0893030 was already checked;
new fixture-only source82463f33bb533e2fdefc9d03592ee37ca08214d5 composes it with
createInputNamedObject. The corresponding original create_named_object→3dbe0
parents remain unpatched in the new3000-case mode. Original owner/group/DACL
lengths and control fields are explicit fixture inputs, not an initialized
namespace or token output. Real descriptor allocation, copy, replacement and
failed-allocation rollback execute through canonical object services; required
link virtual stays controlled in this proof and World-owned at runtime.

All earlier30000 creation inputs/RNG/counters remain unchanged. Shared Linux/
alltargets+Windows PASS; changednative/portable2/2PASS2.86s, each33000 calls/
165017 whole-state/order/result/cold/body checks0,2454/3000 composed successes,
37224 allocator calls/35419 frees/6099 links/28 original assertions. Eleven
source bodies intact,2337 actual existing-object returns. Old6/6PASS7.08s from
c9ab pin retained without unchanged rerun. Finalverbose test.log and LastTest
under data/scratch/anim-blend/input-names/82463f33b/ preserve exact counters;
exit0. No numerical failures or production-body changes during this extension.

Runtime setSecurity binding should call mergeInputSecurityDescriptor(desc,
previous,mask,token,actualInputObjectState,actualInputObjectServices). Returned
storage becomes the new object's descriptor only after native previous free;
parent rollback retains that ownership order. Borrow actual currentThread,
currentThread+88→process and process+170→token, root/type tables, error and recursion state. Directory
link receives the actual ops+78 identity; no synthetic link result or namespace
root. World/ambient next confirming run remains the same startup27f80→requestf4
preflight. Named helper published/queued; no own runtime/boot/Actor/Feel claim.
