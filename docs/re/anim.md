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
| 0x2933f30 | AnimCmd_SampleClip | command +2 bit 0: interpolating 0x28c5b40, else 0x28c4450; then 0x292f450 maps the clip's joints into the rig | high |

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
