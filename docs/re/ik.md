# IK (feet on perches and landings, hands and feet on walls)

Status: solver ported (abilities, 10-02): `port/ik/solve.cpp`, `msm2/ik.h` (0x28eada0, 0x28ea350 and its leaves),
ik_solve_oracle 1M random chains and 250k random skeletons, 0 mismatches. Ported 10-05 (claude-crawl-ik): the
chain-target component's switches 0x325e780 / 0x325e720 and update 0x3260a80, IKManager 0x3260310 and vf12 0x325dc70
(`port/ik/component.cpp`, ik_targets_oracle 100k component and 100k vf12 cases, 0 mismatches; the ground fit 0x325f3f0
and the pelvis state 0x3260850 are callbacks, not ported) and WallCrawlCustomIKTargets ("Wall crawl targets" below).
Hosted: the wall crawl's IK (Move / Idle) in HostWallCrawl on the hero's entity pose; the standalone renders the entity
pose, and GTA gets it through the plugin's bone override (docs/anim.md 7.3: the solve's end-joint turns and shifts on
Trevor's composed skeleton, solved on his rig).

## Who turns chains on

States enable chains on the hero's chain-target component at [HeroPointerCache+0x318] (0xd0-byte records at +0x50,
count +0x58, keyed by chain hash at +0x80; +0x10 target matrix, +0x84/+0x85 enabled, +0x86/+0x88/+0x89 the call's
flags, +0x68/+0x6c probe distances up/down, +0x70 locator, +0x8a target set) with 0x325e780(c, chain, useLocator,
align, driven, up, down, locator) and
turn them off with 0x325e720(c, chain, b) (+0x85 = 0); [cache+0x310] 0x3260310(mgr, chain, x) is a second component
the same callers clear. 53 call sites in 21 functions, among them:

| caller | state |
|---|---|
| 0x12031f0, 0x1202f20 | perch feet (BeamBase OnEnter, BeamBase/BeamHop vf20): the leg chains with locator 0 (the actor), align, probes 0.45 / 0.45 m; once per state (proc +0x160); 0x12031f0 also turns the pelvis state on (0x3260850: 0 to 1, 2/3/5/6 to 4) |
| 0x13db050 / 0x13db1c0, 0x13dd4f0, 0x13dece0, 0x13df640 | wall crawl (all four chains, `wall-crawl.md` 532) |
| 0x1300e70 | JumpLand / JumpLandStrafe vf24 (legs: feet on the landing ground) |
| 0x1360a70 | AimModeIdle / AimModePreFire vf21 (legs: slingshot plant) |
| 0x13740d0 | StrafeStand / JumpLandStrafeStand vf34 (legs) |
| 0x12a4f70, 0x12b3f50, 0x11fa440, 0xfbd060 | web yank, vehicle takedown, melee parkour |

Targets come from target components: CustomIKChainTargets 0x541b310, BeamWalkIKTarget 0x546e908 (perch),
WallCrawlCustomIKTargets 0x5427428 (+ perch variants), MeleeParkourCustomIKChainTarget.

## Perch (claude-perchik, 10-05)

No perch state places the hands with IK. The chain calls in the beam code are 0x12031f0 and 0x1202f20, and both enable
only the leg chains 0x6c8e2082 / 0x96811de1 (locator 0, align, probes 0.45 m): BeamIdle's OnEnter 0x1208350 calls
0x12031f0 only on a plain perch (flags bit 3 clear) with holdDist < 0.03, BeamMove's OnEnter unless request +0x42 and
its update after 0.2 s, BeamBase / BeamHop vf20 0x1202f20 when the ref moves to another path. Every Peter opening is a
charge perch (flags 0x69), so no chain at all, as measured on the roof-edge perch above. The arm chains 0xbb15a07f /
0xa8a6e397 are enabled only by the wall crawl (0x13db050 / 0x13db1c0) and 0x11a62b0 (no direct caller or vtable
entry found; not a beam function). Peter's hands on a perch are his clip's, and BeamIdle only chooses the clip's grip:
the hand-pose ray of 0x1209580 (docs/re/abilities/perch.md, ported `BeamIdleHandPoses`, hosted) sets Perch_Grip
0x67421fec to 0 (hands on the surface 0.15 m ahead of the feet) or 1 (no surface there: LedgePerch_ToPointPerch, then the
point-perch grip).

Retarget and IK: the host's clips are Peter's poses retargeted to Trevor by joint rotation (anim/retarget.py; the
root's translation scaled by the leg ratio 0.951). Where MSM2 runs IK (feet on uneven ground, all four limbs in the
wall crawl), the port solves on the hero's own rig after his pose; on the host that is Trevor's rig built from Peter's
section (data/anim/ik/trevor.tsik, anim/ik_rig.py) on Trevor's bone lengths, so a target reached by Peter is reached by
Trevor. Where MSM2 runs none, as on a perch, Trevor's hands land where his arms put the rotations: in LedgePerch_Idle
Peter's wrists are 0.07 m ahead of his ankles at Perch_Grip 0 and Trevor's hands 0.25 m (0.28 / 0.42 m at 1): arms
for legs are alike (0.648 / 0.651), but Trevor's hip-to-shoulder is 0.562 m on 0.819 m legs against Peter's 0.491 m on
0.862 m, so the forward-leaning crouch carries his shoulders, and the hands, further ahead. Moving them onto the perch would be a retarget constraint (like the
web-hand contact of retarget.py step 6), not a port of anything MSM2 does there.

## Per frame

1. The IKManager (vtable 0x5419640, the hero's Hero::HeroIKManager 0x54196b0; 0x60-byte entries at +0x50, count
   +0x58: +0 kind, +4 chain hash, +8 weight, +0xc target weight, +0x10 rate, +0x14 entity handle, +0x18 matrix
   (point = its +0x48 row), +0x58 joint hash, +0x5c driven, +0x5e caller flag) updates weights in vf11
   0x325da60(mgr, dt): an undriven entry moves toward its target weight (MoveTowards, or snaps when mgr +0x5d); a
   driven one reads the animation graph float named by the chain hash (0x28cbff0, two fallback hashes) clamped to
   0..1, and stops being driven once the float is gone or below 1e-4 with target weight 0. 0x325e410(mgr, hash)
   makes an entry driven (target weight 1, weight 0, rate 0); 0x325e670 undoes it. Callers: BeamWalkIKTarget vf7
   0x1445e00 (both legs, manager [cache+0x310]), 0xf3ac40 / 0xf3af20 / 0xf3ce40 (vtable 0x541b1d0: both arms and
   0x1cd17317 / 0x2b230901, chains Peter's rig does not have).
2. vf12 0x325dc70(mgr, actor, .., targets, i) per entry: weight (< 1e-4: skip) times a global scale (0x4a03e8ac); the
   chain-target component's record for the chain wins when its +0x8a is set (matrix target), else the entry's own
   target by kind (0 world point, 1 world matrix, 2 point in an entity's frame, 3 matrix in an entity's frame, 4
   point at an entity joint, 5 matrix at an entity joint). It hands the target to the IK service (global image
   0x9efc550): 0x28e92d0 (point) or 0x28e90f0 (matrix).
3. The service finds or creates the actor's block (0x28e8f40: chain index by hash in the rig, mask bit set) and
   stores the chain's 0x48-byte slot (`msm2::ik::Slot`: weight, flags = caller flag * 2 | 1, result 0) with the
   target in world space: end joint * inverse(joint named by the chain hash) * target, where a point target takes
   that joint's orientation.
4. After the animation update (0x28b1080 / 0x28b1c00 call 0x28ea110), each actor with IK runs 0x28eada0 (jobs when
   3 or more): copy the posed model-space matrices of the rig's IK joints (pose object +0xd8; its world matrix at
   +0), for every chain in the mask 0x28ea350 on the target brought into model space, then rescale the solved rows
   to the posed lengths and multiply each IK joint and its subtree by inverse(posed) * solved (0x2b12ab0).
   0x28ea350: 0x28e9c60 (setup), 0x28e9500 (relax with end weights; the leg chains 0x6c8e2082 / 0x96811de1 retry
   after a pole push), 0x28eb360 (write back). All ported (`msm2::ik::SolveActor`, `SolveChain`).

## Ground foot targets (chain-target component update)

0x325e330 (batched per-component update) calls 0x3260a80(comp, dt) for every enabled component. Component: +0x10
owner, +0x50 records (0xd0 bytes, count +0x58), +0x5c up vector (from a virtual +0x88 of the owner's component at
+0xc4), +0x68 mode, +0x70 pelvis offset, +0x74 offset rate, +0x78 pelvis rate (JumpLand 0.5), +0x7c surface flag
mask, +0x80 / +0x84 / +0x88 / +0x8c fit limits, +0x90 / +0x94 / +0x98 pelvis timer, timer and state (0-6), +0x9c snap,
+0xa0 pelvis offset vector (applied to the pose root by 0x2cf6a30). Per record:

1. +0x10 = world matrix of the locator named by the chain hash (+0x80; 0x2b15fe0 then 0x31151c0); +0x8a and +0x87
   cleared, then each target provider of the owner (component list +0xa0, count +0xa8) may set +0x10 through its
   virtual +0x50(hash, &matrix, &flag87); a provider answering sets +0x8a.
2. Enabled (+0x84, +0x85): with +0x8a, 0x325f3f0 fits +0x10 to the ground when +0x87 is set; with +0x86, the target is
   the locator named by +0x70 (JumpLand: 0x1b8547c2 / 0xa0d49c6e), latched into +0x8c once when +0xcc is set, then
   fitted. The weight goes to the manager entry: driven (+0x89, 0x325e410) or target weight with blend time
   (0x325e480); the target matrix is written into the entry with kind 1 (0x3260f5d). Disabled: 0x325e670.
3. Pelvis: the lowest fitted offset over the records (arrays of count floats), moved toward by state +0x98 and timer
   +0x94, scaled by +0x78 per second; +0xa0 = +0x70 * up, added to the pose root.

0x325f3f0(comp, record, &target, &reference, dt) walks up to three surface handles in the record (+0x0..+0xc, 0xffff
when empty; 0x2beea10 / 0x2bf1620 iterators, points through 0x2bf1a60 and an object's virtual +0x50, flags masked by
comp +0x7c, normals 0x2bf1980), picks the closest point along the up vector within the component's +0x80 / +0x84
limits, rotates the target onto the surface normal (clamped by record +0x78 / +0x7c), smooths the offset (record
+0x5c / +0x60 / +0x64, MoveTowards 0x3112660 at comp +0x74 per second) and returns the offset for the pelvis.

0x325eba0(comp, record, &target, &reference) (ported, `GroundProbe`) fires the next frame's four ground queries
(0x2c006d0 on the collision world 0x9f57530) into record +0..+0xc: at the foot and +-0.05 * (row0 + row2) from it
with filter comp +0x6c, and at the foot with filter 6, each from probeUp (+0x68) above to probeDown (+0x6c) below.

Measured (dev/abilities-ik2, comp dump `ik_comp` 0x3260a80, peter_swing_launch): JumpLand and Idle enable both leg
records with useLocator (+0x86, igLoc_LF_foot_mJ 0x1b8547c2 / igLoc_RT_foot_mJ 0xa0d49c6e on Peter's LF/RT_foot_mJ
joints, the probe reference); Idle also sets +0x88. Mode 0, filter 13 (JumpLand 6), probes 0.45 up and down, clamps
0.47 / 0.70, comp rates 2 / 1, no provider answers, nothing latches. On the flat roofs the fitted offset stays 0 and
the entry's target is the animated foot locator: 99 weighted leg frames, all within 1 mm except the 2-3 frames after
a state exit, where the entry keeps last frame's target while its weight fades in 0.05 s (0.1-0.3 m).
dev/abilities-ik3 (two JumpLandIdle landings, Idle): 520 weighted frames, largest 7 mm. So the leg IK changes the
pose only on uneven ground; flat landings and idles look the same without it.

Wall crawl (dev/abilities-ik5, perch-issue's crawl_dev3 pad: WallGrasp, WallCrawlMove, WallCrawlIdle, ToJump on a
flat facade; pre-solve pose from 0x2cf61a0 called in 0x28eada0, +0xd8 model-space matrices, world at +0): all four
chains at weight 1 (mask 0xf). Weighted distance from each slot target to its end joint (skeleton 170, 207, 114,
19) before the solve, median / max: Move (44 frames) hands 4.0 / 8.3 and 1.1 / 4.4 cm, feet 1.2 / 5.3 and 1.1 / 5.7
cm; Idle (69) hands 2.1 / 3.7 and 2.3 / 3.8 cm, feet 0.2 / 0.5 and 1.9 / 2.6 cm. ToJump's two fade frames hold the
old contacts while the clip leaves (0.3-0.46 m weighted). So on a flat wall the crawl clips put Peter's hands and
feet within a few cm of the wall points; the IK is a small correction there.

## Wall crawl targets (WallCrawlCustomIKTargets, ported)

Component 0xb21da10 (0x858 bytes, `msm2/wallcrawl_ik.h`, `port/wallcrawl/ik_targets.cpp`), added by the crawl's IK on
0x13db050 (Move / Idle OnEnter), removed by IK off 0x13daa60. Nine chains: legs 0x6c8e2082 / 0x96811de1 (flags 7),
arms 0xbb15a07f / 0xa8a6e397 (0xb), then 0x0b11bab9 (a joint of Peter), 0xd3491188, 0x54ab3147, 0x33e832a0,
0x311d089a (locators of Peter); Peter's model has all nine.

- Probes 0x1020ce0 (batch 0x101fd00, then the fit): per chain until the first the skeleton lacks, the locator (else
  joint) model / world matrix; while holding (0x1020210(1), Idle after its pending clip) x and z from the layer-0 clip at
  time 0. Rays along the hero's up from 0.5 m above his plane; look-ahead chains (flags bit 0) while not holding cast
  three more from the clip's pose at phase * length + k dt with the hero moved by k dt of his planar velocity. Last
  frame's results are taken first; the highest hit's height becomes the contact (point = sample 0's in-plane offset +
  that height along up). Hands without a hit at step 0 take the first of four rays stepped back 0.08 m along -forward
  (0x1020060). A hit on an entity whose mesh has at most 350 (3000 with flags bit 1) triangles is refined by 0x2afd370
  within 1.2 m (0.8 with flags bits 2-3).
- Fit 0x1020230: limb heights (+0x7f4) ProfileStep toward each contact's height above the hero plane (acc / dec 4.5 k +
  0.5, max 9.5 k + 0.5, k = LinearStep(planar speed, 0.5, 3.5), 1 while holding), the hands' in-plane offsets SpringStepV
  (-1, -1.5, 0.5), the mean height (49.5 k + 0.5). Then (byte 0x99e6ee0 = 1) the body fit: the least-squares slope of
  the contact heights over their forward distances (0x3504580), -atan clamped to -8..15 degrees, sprung (0x3112b60), tilts
  the hero about his side axis (0x3127740 from up to the turned up); the hero rises along up toward the mean height at
  the mean locator depth (0x844, not above 0 when 0x14541f0); 0x2cf66b0 sets the matrix, the old one kept at +0x770
  and put back by vf11 0x101fc80.
- vf10 0x101f650, the chain-target component's provider for its nine hashes: with a valid contact the target turns by
  the rotation from the hero's up to the held up and moves along the held up to its height above the hero plus the limb
  height, clamped to the body offset +- 0.2 m narrowing to 0.05 (bit 2) or 0 m as the locator's x-z distance from the
  root rises (0.1..0.8 or 0.2..1.0 m), plus the hand offset for the arms. So each limb lands at its clip height above
  the wall under it: on a flat wall with the hero on it the IK moves nothing.
- Oracle wallcrawl_ik_oracle: 400,000 random components (constructor, vf0, setters, batch with probes and fit, vf10,
  vf11; scripted skeleton, clip, mover, results with entities and meshes, platform), 0 mismatches.
- Host (HostWallCrawl, 10-05): after each crawl frame's batches, on Peter's entity pose. wallcrawl_host: all four
  chains stored in every Idle / Move frame, contacts on the face, every fully weighted end joint on its target; on the
  flat box face the hand locators stay where the clip puts them (left 0.051 m in front of the face, -0.019..0.134;
  right 0.016, -0.145..0.094; wrists 0.15 m); over a 2 cm strip the left hand rises by up to 1.8 cm. Trevor: his crawl
  hands are inside the face because of the retarget (his clip heights below the hero plane); this IK keeps clip
  heights, so it does not move them out (a retarget contact constraint would, as for the perch).

## Rig data (model section 0x9a434b29)

Peter's hero_spiderman_body.model: header {u32 size 0x480, u32 chains 0x20, u32 joint params 0x1d0, u32 0x3e0 (8 x
0x10), u32 joint list 0x460, u8 chains 4, u8 joints 12}. Chains (0x6c bytes, hash at +4): 0x6c8e2082 joints 161 /
166 / 170 and 0x96811de1 190 / 205 / 207 (legs: LF/RT upleg, loleg, foot under the pelvis 159), 0xbb15a07f 104 / 111 /
114 and 0xa8a6e397 13 / 14 / 19 (arms: LF/RT uparm, loarm, wrist). Layouts in `msm2/ik.h`: IkChain 0x6c (tolerance, first joint and bone, flags bit 1
start with the pole push, end direction +0x44 in the end joint's frame with the end offset length +0x50,
root-to-end rest direction +0x54, pole +0x60, both in the root frame), IkJoint 0x2c (rest direction +0x10,
bend direction +0x1c, matrix index +0x28, bit 0 of +0x2a cone limit), IkBone 0x10 (joint pair, end
weights, rest length). Peter: bones run along +x; end weights {0, 1} then {0.25, 0.75}; bendDir is the axis turned 90
degrees in the bend plane.

## Host plan (10-02)

Trevor's rig: `anim/ik_rig.py` -> data/anim/ik/trevor.tsik (Peter's section rebuilt on player_two; joint list in
player_two bone order, tags appended). What a visible result still needs, in order:

1. Weights: the leg entries are driven by the anim output named by the chain hash (0x28cbff0: anim component +0x6a4
   count, up to 129 hashes at +0x6a8, 16-byte values at +0x8ac). The chain hashes are crc32 of locator names
   (0x6c8e2082 igLoc_foot_l, 0x96811de1 igLoc_foot_r, 0xbb15a07f igLoc_LF_gunAttach, 0xa8a6e397
   igLoc_RT_gunAttach). No clip or animset of Peter's stack has a channel with those names: they occur only as the
   TriggerLocator of sound events (event types 0x3609711f / 0xf786c9b6) in 38 clips.
   Measured (`ik.spec`, dev/abilities-ik1, Peter peter_swing_launch): the roof-edge BeamIdle perch (8450-8469) runs
   no IK. The legs run in Run, Idle and from 11 frames after JumpLand's entry, as undriven kind-1 (world matrix)
   entries: target weight 1 at rate 6.67 (0.15 s) on, 0 at rate 20 (0.05 s) off through 0x325e670(mgr, hash, time)
   (time < 0.01 snaps to 0), re-armed at each Idle entry; results 3, sometimes 2. The arms stay kind -1. So the
   ground states set the leg targets, not BeamWalkIKTarget.
2. Targets: the chain-target component's records (perch: BeamWalkIKTarget 0x546e908; landing / strafe: their
   states' vf24 / vf34) or the IKManager entry's own target by kind.
3. Store: slot.target = E * inverse(H) * T with E the end joint's world matrix and H the model locator named by the
   chain hash (Anim_JointMatrix 0x2b15fe0: locator record +8 parent joint, +0x10 3x4 offset; identity if absent);
   for a point target T takes H's rotation rows normalised (0x4dfa40). Trevor needs Peter's locator offsets carried
   like the rig vectors.
4. Hook: tse_game after the composed pose (engine/src/game/main.cpp, anim-blend 17:12): locals -> model matrices,
   SolveActor with trevor.tsik and the descendants from the parents (player_two is depth-first), the 12 joints back as
   locals. GTA: done (claude-bones, docs/anim.md 7.3), the plugin's hook on the motion-tree finish 0x22dd7c0.

## Port size

Solver (0x28eada0, 0x28ea350, 0x28e9c60, 0x28e9500, 0x28eb360) plus the service's store (0x28e92d0, 0x28e90f0,
0x28e8f40) and IKManager's target pass (0x325d950, 0x325da60, 0x325dc70, 0x325e780 / 0x325e720): leaf math on posed
matrices, suited to exe oracles. Then the targets per state (perch hand rays, wall crawl, landing feet), and on the
host the solve on the MSM2 pose before the Trevor retarget. Rig data from the model section above.
