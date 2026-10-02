# IK (hands and feet on perches, walls and landings)

Status: solver ported (abilities, 10-02): `port/ik/solve.cpp`, `msm2/ik.h` (0x28ea350 and its four leaves),
ik_solve_oracle 1M random chains, 0 mismatches. The actor pass 0x28eada0, the service store, IKManager and the rig
loader are not; the host poses without IK, so hands and feet keep the clip's placement on perches, walls and uneven
landings.

## Who turns chains on

States enable chains on the hero's IKManager at [HeroPointerCache+0x318] (vtable 0x5419640; the hero's
Hero::HeroIKManager 0x54196b0) with 0x325e780(mgr, chain, on, 0, 0, blendIn, blendOut, 0) and turn them off with
0x325e720; [cache+0x310] 0x3260310(mgr, chain, x) is a second manager the same callers clear. 53 call sites in 21
functions, among them:

| caller | state |
|---|---|
| 0x12031f0, 0x1202f20 | perch hand IK (BeamBase OnEnter, BeamBase/BeamHop vf20): arm chains, blends 0.45 / 0.45 |
| 0x13db050 / 0x13db1c0, 0x13dd4f0, 0x13dece0, 0x13df640 | wall crawl (all four chains, `wall-crawl.md` 532) |
| 0x1300e70 | JumpLand / JumpLandStrafe vf24 (feet on the landing ground) |
| 0x1360a70 | AimModeIdle / AimModePreFire vf21 (slingshot plant) |
| 0x13740d0 | StrafeStand / JumpLandStrafeStand vf34 |
| 0x12a4f70, 0x12b3f50, 0x11fa440, 0xfbd060 | web yank, vehicle takedown, melee parkour |

Targets come from target components: CustomIKChainTargets 0x541b310, BeamWalkIKTarget 0x546e908 (perch),
WallCrawlCustomIKTargets 0x5427428 (+ perch variants), MeleeParkourCustomIKChainTarget.

## Per frame

1. IKManager vf12 0x325dc70(mgr, actor, .., targets, i) per chain: weight `entry+8` (< 1e-4: skip) times a global
   scale; a target component's matching chain (0xd0-byte records keyed by hash at +0x80) wins when its +0x8a is set,
   else the chain's own target by kind (0 world point, 1 world matrix, 2 point in an entity's frame, 3 matrix in an
   entity's frame, 4 point at an entity joint, 5 matrix at an entity joint). It hands the target to the IK service
   (global image 0x9efc550): 0x28e92d0 (point) or 0x28e90f0 (matrix).
2. The service (0x28e92d0) finds the actor's per-actor block (0x28e8f40) and stores the target in the chain's
   0x48-byte slot (+0 weight, +4 flags: bit 0 active, bit 1 the caller's flag, +8 3x4 target), in the chain's root
   frame (the root joint's posed matrix inverse times the target).
3. After the animation update (0x28b1080 / 0x28b1c00 call 0x28ea110), each actor with IK runs 0x28eada0 (jobs when
   3 or more): copy the posed world matrices of the rig's IK joints, and for every active chain 0x28ea350, then
   re-normalise the joints' scale. 0x28ea350: 0x28e9c60 (setup), 0x28e9500 (solve; a second pass on failure;
   special cases for the arm chains 0x6c8e2082 / 0x96811de1), 0x28eb360 (write back). All four are leaves (only the
   frame allocator 0x2af35f0 / 0x2af4490 / 0x2af3660 and memcpy): about 1,500 decompiled lines.

## Rig data (model section 0x9a434b29)

Peter's hero_spiderman_body.model: header {u32 size 0x480, u32 chains 0x20, u32 joint params 0x1d0, u32 0x3e0 (8 x
0x10), u32 joint list 0x460, u8 chains 4, u8 joints 12}. Chains (0x6c bytes, hash at +4): 0x6c8e2082 joints 161 /
166 / 170 and 0x96811de1 190 / 205 / 207 (arms, under the chest joint 159), 0xbb15a07f 104 / 111 / 114 and
0xa8a6e397 13 / 14 / 19 (legs). Layouts in `msm2/ik.h`: IkChain 0x6c (tolerance, first joint and bone, flags bit 1
start with the pole push, end direction +0x44, bend axis +0x54, pole +0x60), IkJoint 0x2c (rest direction +0x10,
bend direction +0x1c, matrix index +0x28, bit 0 of +0x2a cone limit), IkBone 0x10 (joint pair, end weights).

## Port size

Solver (0x28eada0, 0x28ea350, 0x28e9c60, 0x28e9500, 0x28eb360) plus the service's store (0x28e92d0, 0x28e90f0,
0x28e8f40) and IKManager's target pass (0x325d950, 0x325da60, 0x325dc70, 0x325e780 / 0x325e720): leaf math on posed
matrices, suited to exe oracles. Then the targets per state (perch hand rays, wall crawl, landing feet), and on the
host the solve on the MSM2 pose before the Trevor retarget. Rig data from the model section above.
