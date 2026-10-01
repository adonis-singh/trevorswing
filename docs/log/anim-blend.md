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
| 0x28cb150 | `Restart` | sets instance flag 0x2000000 (bindings and tags frozen) |
| 0x28daca0 | `SetInstanceFlag` | disables a variable binding on the last requested instance |

Blend time T for a request: no current instance on the layer -> class word 15; same class -> word 17; the
current class's transition table has an entry for the new class -> its seconds; else word 14. Seconds =
T * (blend < 0 ? 1 : blend).

Node durations (type: 1 clip, 2 bi-blend, 5 1-D blend, 7 random select, 9 index select, 10 mirror; other types
abort): Scaled(d, speed) = d/speed if speed > 1e-5, kept only if >= 1/30. Clip: pose clips 1/fps (or clip
duration with +0x28&0x10), loop length = duration/segments, non-loop length = segment - start, held while
+0x28&0x40 and unchanged. 1-D blend: input clamped to [lo0, hi_last - 1e-5], the first range containing it and
the next one if it also contains it, with the engine's A/B swap to keep the previous pair.

Not ported: phase sync to the previous animation (0x28b9c30), nested class nodes (clip kind sub-class). The
port marks such instances (`syncSkipped`, `subClass`); random choices go through the `Pick` callback (`picked`).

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
