# Animation graph engine (MSM2 v1.131.0.0)

Owner: `anim`. How the hero's animation graph requests classes, blends instances and evaluates a class's node
tree. Data formats and the swing classes are in `docs/anim.md` section 5; the swing-state writers of the graph
variables are ported in `port/anim/swing_anim.cpp`.

## Requests and blend times

| RVA | Name | Role | Confidence |
|---|---|---|---|
| 0x28c6230 | AnimGraph_Init | graph constructor; graph+0x68 = 1.0 (default request blend scale) | high |
| 0x28c7080 | AnimGraph_Request | (graph, u32* out handle, class hash, 0, f32 blend, 0); blend < 0 -> graph+0x68 | high |
| 0x28d0580 | AnimGraph_RequestLayer | finds the layer (0x28f8cb0), calls 0x28d0620 | high |
| 0x28d0620 | AnimGraph_StartInstance | creates the instance, picks T with 0x28cff60 | medium |
| 0x28cff60 | AnimGraph_BlendTime | "previous" = layer's current instance [graph+0xe0][layer] (0x28d0284). T: none -> inst+0x420; same class -> +0x428; its transition entry (0x28d7da0) -> entry+4; else +0x41c. Then BlendOut (0x28daba0) of every layer instance with flag 0x80000 over T | high |
| 0x28d7da0 | AnimClass_FindTransition | binary search of prev+0x40 ({u32 hash, f32 secs}, count u16 at +0x1c) | high |
| 0x28d8ef0 | AnimInstance_Init | copies class record words 14..17 (+0x38..+0x44) to instance +0x41c..+0x428 | high |
| 0x28dab40 | AnimInstance_BlendIn | (instance, f32 secs) | high |
| 0x28daba0 | AnimInstance_BlendOut | (instance, f32 secs, 1), applied to previous instances with flag 0x80000 | high |

secs = T * scale. The hooks `anim_blendin` / `anim_blendout` in `harness/hook/specs/testset/anim.spec` record
both with the class hash, the instance's four times and the previous transition table.

## Node evaluation

| RVA | Name | Role | Confidence |
|---|---|---|---|
| 0x28d75c0 | AnimNode_Dispatch | by node type: 1 0x28dddf0, 2 0x28ddaa0, 3 0x28ded90, 5 0x28ddc60, 6 0x28de9a0, 7 0x28de8d0, 8 0x28de320, 9 0x28de930, 10 0x28de4e0, 11 0x28de8c0, 12 0x28de590 | high |
| 0x291f940 | AnimCmd_EmitBlend | command type 3 (24 bytes): +1 layer, +4 flags (bit 1 additive, set when both inputs are additive), +8/+0xa inputs, +0xc mode, +0x14 weight | high |
| 0x2921110 | AnimCmd_MergeSubtrees | merges identical command subtrees | medium |
| 0x2923030 | AnimCmd_Print | debug printer; mode 1 ' ', 2 '+', 3 '&', 4 '-', 5 'r' | high |
| 0x2921c50 | AnimOps_Run | runs 0x58-byte ops, 15 op types | high |
| 0x2930ce0 | AnimOp_Lerp | op 5: nlerp rotation, lerp translation / scale | high |
| 0x2931f50 | AnimOp_LerpB | op 7: same code as op 5 | high |
| 0x292fa70 | AnimOp_Additive | op 6: q = nlerp(qa, qb * qa, w), t = ta + w tb, s = (1-w) sa + w sa sb; w = node weight * joint weight | high |
| 0x2933120 | AnimOp_Difference | op 8: uses conjugates (difference mode) | medium |

Pose buffers: 48 bytes per joint (scale vec4, quaternion xyzw, translation vec4), 4 joints per 0xc0 block.
The mode-to-op mapping (additive = op 6) is inferred from the kernels: op 6 is the only product without a
conjugate and ops 5 / 7 have no product. The emitters writing command types 5-8 are 0x29206f0 (5),
0x2920930 (6), 0x2920140 (7), 0x291fba0 (8); the op emitter 0x2921400 takes the op type in dl and has no direct
callers.

## Clip decoding

Ported in `port/assets/animclip.cpp` (`msm2::assets::AnimClip`), test `animclip_oracle` (the exe's init and
dispatcher in-process on every clip of both heroes' traversal animsets). Python reader: `assets/msm2lib/animclip.py`.

| RVA | Name | Role | Confidence |
|---|---|---|---|
| 0x28b6a50 | AnimClip_Init | (clip 0xe0, header copy, DAT1, bulk DAT1): flags +0x30, frames u16 +0x34, fps +0x40, joints u16 +0x80, overrides +0x82, masks +0x84, frame bytes +0x88, channels +0x8c, base +0x90, elements +0x98, hashes +0xa0, resident +0xa8, bulk +0xb0, second-pass channels +0xb8, resident frames +0xc6, resident fps +0xc8 (codec (flags & 0x2011) != 0) | high |
| 0x28c5b40 | AnimClip_Sample | (out, mask, index, clip, t, frame0, frame1, alpha, context): flags bit 15 -> 0x28b8950; bit 0 and joints > 0: bit 19 -> float codec 0x28c4f20, else 0x28c5340; otherwise index[0] = -1 | high |
| 0x28c5340 | AnimClip_SampleBitpack | frames from 0x28b8c60 (bulk: +0x34 frames at +0x40 fps, else the resident ones), optional u16 frame remap (bit 16), base pose 0x28c5e70 into out, copy, deltas 0x28c4100 for both frames (+ second pass 0x28c4290), then per joint: scale = lerp(i * inv) with inv = 1 / frame 0's denominator, both quaternions normalized (1 / sqrt(max(sum of squares, 0))), lerped, normalized; translation = lerp(i * 2^-k) with frame 0's k (table .data 0x149efc190, 17 entries); lerp is (b - a) * alpha + a. Words 3 and 11 keep the integers. Joints padded to 4 with identity. Scratch from the context's arena (+8, 0x3132ba0), mark restored | high |
| 0x28b8c60 | AnimClip_FrameAt | x = t * fps, alpha = x - floor(x); mode 0: looping (flags bit 5) f0 = int(floor) % frames, f1 = f0 + 1 (the stream has a wrap frame), else f0 = clamp(int, 0, frames - 1), f1 = min(f0 + 1, frames - 1) | high |
| 0x28c5e70 | AnimClip_BasePose | per joint 16 B: i16 x7 at words 4-10, words 0-3 = 1 << byte 14, word 11 = byte 15; 32-B overrides {u16 values, byte offsets at u16 6, 7, 14, 15}; mask 0xff per joint, {u16 index, u16 value} records, 0 for padding | high |
| 0x28c4100 | AnimClip_Deltas | channel c: bits = (w & 15) + 1, shift w >> 4, u64 load at word bitpos >> 5, value << shift added to the pose word at byte offset offsets[c], into both frames | high |
| 0x2933f30 | AnimCmd_SampleClip | op +2 bit 0: 0x28c5b40, else 0x28c4450 (the compile 0x2921660 never sets the bit, so the VM samples with 0x28c4450); then 0x292f450 maps the clip's joints into the rig | high |
| 0x28c4450 | AnimClip_SampleSimd | 0x28c5b40's dispatch (bit 15 0x28b8950, bit 19 0x28c4f20) with 0x28c4660 for the bit-packed codec | high |
| 0x28c4660 | AnimClip_SampleBitpackSimd | 0x28c5340's frames and deltas on 0x28c5c40's base pose, then 4 joints at a time: scale (all 4 lanes) = r2 * fma(b - a, alpha, a) with r = rcpps(frame 0's denominator), r2 = (2 - d r) r; rotations transposed to SoA, each scaled by rsqrt(sum of squares, fma chain x, y, z, w), lerped by fma, scaled by one Newton step of rsqrt ((1.5 - 0.5 r r n) r); translation (all 4 lanes) like the scale with d = float(1 << k), 0 for k >= 32. Padding joints identity | high |
| 0x28c5c40 | AnimClip_BasePoseSimd | 0x28c5e70 with vector loads, two joints per step: words 0-3 = 1 << byte 14 (0 for shifts >= 32), word 11 sign-extended byte 15, override values sign-extended i16 (0x28c5e70 zero-extends them); mask through 0x28c60a0 | high |

## Pose VM

The buffer a graph emits (0x2920c00 init, 0x291fea0 clip, 0x291f940 blend, 0x2920140 mirror, 0x291fac0 empty,
0x2920b00 finish; byte +1 of each command is its tag) and AnimOps_Run 0x2921c50 (compile 0x29292e0, the ops, the
bind pose fill 0x2928fa0/0x2928e40 from 0x292a520/0x292ab60, model matrices 0x2928670) are lifted whole by
`re/pose/lift.sh` into `port/pose/vm.inc` (`msm2::pose`, `port/include/msm2/pose.h`). The host gives the scratch
arena (0x3132ba0: {base, capacity u32 +8, mark +0xc, align +0x14}), the samplers (AnimClip::Sample, SampleSimd)
and memcpy/memset. The rig record is 0x2afef60's (see pose.h). Paths the hero has not been seen to take abort
through poseUnported: ops 3, 4, 9, 10, 13, 0x2929070, the skin 0x292c210 and
the entity joints 0x292bff0/0x292c040. Test `pose_oracle`: random command trees of 1-5 clips from Peter's
traversal animset (all four blend modes, mirrors, empties, flags) on the worn Peter/Miles rig, including native modifiers, built and run by the
exe's own functions in-process and by the port; local joints, mask, hashes, model matrices and flags compared.

## Root motion interpreter

`Graph::RootMotion` follows RootDelta 0x28cbdd0: clamp the start to zero and the end to duration - 1e-4;
when the two requested times differ by at most 1e-4, clamp both to the start. AnimInstance_RootMotion
0x28d79e0 emits a 0x2000-byte command buffer (stack depth 0x32) through EvaluateAt 0x28db610, finishes it,
then runs 0x2936380 in mode 2. Both loop counters are zero during EvaluateAt (0x28db79d).

The interpreter and its dispatch 0x29374b0 are lifted with the pose VM by `re/pose/lift.sh`.
`pose::Clip` exposes the install's DAT1 motion section 0xE08AA35F at record +0x68, frames at +0x34 and fps
at +0x40; a motion track with records sets flag 0x8000000, and flag 0x10 also sets bit 23, as in
AnimClip_Init 0x28b6a50. `pose::RootMotion` reads quaternion xyzw at output +4 and translation at +0x14.
No baked root tracks are used. `pose_oracle` also compares these 28 bytes with the exe's interpreter on
each random command tree; `animgraph` compares RootDelta calls with their recorded instance/blob inputs
bit for bit.

## Pose emission (ported in `ag::Graph::Evaluate` / `InstancePose`)

| RVA | Name | Role | Confidence |
|---|---|---|---|
| 0x28da620 | AnimInstance_LocatorMatrix | (inst, out, entity, t xmm3, locator hash [stk+0x28], arena): locator 0x2afcb10 (model +0x148 sorted {hash, index} 0x731CBC2E, +0x140 64-B records 0x9F614FAB {hash, ?, i32 joint, ?, offset rows 0-3 xyz}), 0x28da520 -> 0x28da330 into out, then out = Mat4_Mul(offset, out) | high |
| 0x28da330 | AnimInstance_Pose | buffer 0x2920c00(stack, 0x2000, ..., 0x32), header \|= 0x20; 0x28db610(inst, cmd, 0, 0, t, 0, 1, 1), finish; AnimOps_Run into an identity parent + the joints' matrices, rig model +0x138 | high |
| 0x28db610 | AnimInstance_EvaluateAt | duration pass 0x28d9da0, t1 = min(dur - 1e-4, t (FLT_MAX -> dur - 1e-4)), prevPhase = t0 / dur, phase = t1 / dur (0 when dur <= 1e-5), +0x3e8 = \|t1 - t0\|, loops +0x3fc / +0x3fe = 0, stepPhase = +0x3e8 / dur, +0x400 = dur; dispatch 0x28d75c0; restores the instance | high |
| 0x28db880 | AnimNode_EvalChild | dispatches a child; true when it pushed a node (buffer +0x18 grew) | high |
| 0x28dddf0 | AnimNode_Clip | no clip: Empty(2). Unbound and !(flags & 0x11): t / t0 = clip times at phase / prevPhase (laps +0x3fc / +0x3fe), node +8 / +0x58 = t / d, t0 / d. Not 0x10: flag 1 -> i16 +0x2a / fps, bound -> clamp01(+8) * d, t0 = t, command flag 4. 0x10: phase * d, prevPhase * d. Command flags \|= (stepPhase < 0) \| loop 2; Clip(clip, +0x48, t, t, t0, flags, layer); instance flag 0x10000000 takes 0x291fba0 (not ported) | high |
| 0x28ddaa0 | AnimNode_BiBlend | both children pushed: Blend(clamp01(+0x34), +0x2c, layer, +0x2e, +0x2f, +0x30, 0); command +0x10 = record mode (both +0x2d, 2 only A, 3 only B) | high |
| 0x28ddc60 | AnimNode_Blend1D | both pushed: Blend(+0x38, (+0x28 & 1) * 2 \| 1, layer, 1, 1, 1, 0); no child index: Empty(0x8000); command +0x10 = 1 / 2 / 3 | high |
| 0x28de4e0 | AnimNode_Mirror | child pushed: Mirror(+0x2a, layer). Types 7 and 9 pass through; the other types emit Empty(4) (not ported) | high |
| 0x28d4b80 | AnimGraph_EmitLayers | per 0x28d5050 entry: clock 0x28db140; after the first entry that pushed, EmitBlend(w, additive ? 2 : ((flags >> 12) & 4) \| 1, 0x7f, 1, e, e, all events) with w the entry weight (slot +0x30 when the layer changes, non-additive), e = 1 on a change to layer 0x17 else 5; one additive entry: Empty(0x80, 0x7f) first | high |

Test `animgraph`: the swing processor's 0x28da620 calls (anim_joint_anim) against `InstancePose` of layer 0's
current instance at the recorded time, the locator and Mul, 64 bytes bit-exact.

## Variable table and drivers outside the swing state

| RVA | Name | Role | Confidence |
|---|---|---|---|
| 0x28cebc0 | AnimGraph_SetVariable | (graph, hash, f32): returns 0 if bit 10 of [[graph+0x10]+0x10]; VarWrite(graph+0x70, type 1); changed -> graph+0x6a0 = -1; for each bit of graph+0xcd0: handle graph+0xcd4+4*slot, 0x29bd7b0, vf 0x70 (hash, value) if resolved. Ported, test `anim_vars` | high |
| 0x28d4340 | AnimVars_Write | (table, &value, hash, type): update (type must match; flags \|= changed \| 2; table flags \|= 4 if changed) or insert (flags 2, byte 6 = 1, re-sort 0x3080580). Ported | high |
| 0x308def0 | BinarySearch | (base, stride, count, key) -> index or -1. Ported | high |
| 0x28ce990 | AnimGraph_SetVariableTyped | other typed setter, calls VarWrite (return address 0x28ceb41 for type 0) | medium |
| 0x139caf0 | HeroStateZipTo*::vf35 | web-zip anim variables (Aim_Vertical, Aim_Horizontal, Direction_Pitch, 0x8f07d7bd arrival) for ZipToPointLaunch / Ground / Wall / WallCrack (target vf22 0x1398fd0 = +0x1f4) and ZipToVent (vf22 0x1408150 = +0x540). Ported (`ZipAnimVars`), test `anim_zip` | high |
| 0x12d2800 | AirDive_DivePitch | Direction_Pitch = Sat(Atan2(v.y, LenXZ(v)) * -0.818511) * 0.75 + 0.25; callers AirDive OnEnter 0x12bcf10, 0x12bd0d0, 0x12bd1f0, 0x12bd250. Ported (`DivePitch`) | high |
| 0x11618c0 | WebYank_AimVars | combat aim variables (Direction_Yaw/Pitch, Aim_Horizontal/Vertical springs) for HeroStateWebYank*; not traversal, not ported | high |

## Enum strings (.rdata 0x85e2518..)

`kBlendDurationType{Interpolate,BranchA,BranchB,BranchC}`, `kBlendAuxType{Dominant,BranchA,BranchB,BranchC,
BranchAll}`, `kBiBlendNodeType{Default,Additive,CombineAdditive,Difference}`, `kBlendNodeType{Default,
CombineAdditive}`, `kTriBlendNodeType{Default,CombineAdditive}`, `kMirrorNodeAxis{YZ,XZ,XY}`,
`kClipNodeFlagsIsAdditive`. The node blob stores these 1-based.

## Animset/model pose modifiers

0x28f9f20 resolves a clip stack entry's modifier with 0x293fa40. Animset 0xD614B18B
headers (0x38 bytes each) contain joint count +0, source asset +8, bone-table offset +0x10, translation-table
offset +0x14 and skeleton signature +0x18; tables live in 0x42F16D0C. Sorted bone entries are 12 bytes
{hash, name offset, original index}; translation float3 values use the sorted table position. The matcher
intersects hashes with rig +0x10, reads rig local translations +0x18 and sorts matches by target joint index.
The cache key is target signature high32 | source signature low32. Equal signatures return null.

0x293fc90/0x293ff10 create sparse rotations/scales with angle threshold bits 0x3f7fffe6 (0x536ed88) and
translation threshold 1 (0x52f5cb8; multiplied by 0.001 in the builder). Record +0xe/+0x10 are rotation/scale
counts, +0x18 the key, +0x30 joint indices (rotations then scales), +0x38 quaternions then scalar scales;
+0x4c/+0x54 source and destination assets. 0x2940780/0x29407a0 rotate/scale local translations.
`pose::Modifier` retains this record; Commands::ClipModified registers it in the command buffer for both
AnimOps_Run and RootMotion. Clips binds modifiers to the rig selected for the worn model.

### SkinManager suit binding

The primary body graph pose is mapped into each part's Model+138 rig by
SkinManagerBase365d4f0. `pose::SkinBinding` preserves its8-byte matched joint
records and68-byte unmatched-tree records. The365ff40 pose consumer copies
matches, premultiplies the native mirror when part bit2 is set, and with bit4000
uses2b1aaa0 to place matches and their contiguous descendants in the part frame.
A tree delta is `(local*sourceParent)*inverse(existingTargetRoot)`, passed to
2b12a70 with the stored target index. That callee performs a hash lookup; the
native index-as-hash misses must remain misses. Keep each part's prior entity
matrices rather than reinitializing the unmapped joints each frame.

The config mode comes from SkinItemConfig+90..95 through3650ba0; bool defaults
are zero in3952180/3954be0. `SuitPart::skinFlags` retains the config bits. The
269 installed catalogue parts all omit these fields, hence native mode0.
UpdateChildJoints is bit4000 and opt-in. Initialize the target once through
`SkinBinding::Initialize`: ordinary hash copies, inverse inverse-binds for
unmatched joints, and2b1a990 descendant placement for native listed unmatched
children with matched source parents (365dd61..365df6f). InitialJoints(Dat1)
reads the default instance+94=ffff first-mesh list; runtime selected looks pass
their actual list. Initialize returns the native helper-placement flag used
by later cloth setup; bit4000 skips this creation block. Empty0 alone does not
implement part creation. Apply body mapping and native cloth each frame before
inverseBind*entity; model-space initialization does not apply the actor frame.
The public binding supports modes0/2/4000/4002 and rejects other pose paths;
attached parts and custom source selection require their native adapters.
Original builder/frame oracle covers21 real rigs and14 controlled low-hash
copies,4 modes,4480 frames/28,309,504 matrix words/0 differences.
Original creation-block oracle additionally covers420 actual/empty/reversed-list
cases/2,654,016 words/112 helper flags/0 differences (sharedee2da55a).
