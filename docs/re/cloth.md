# Suit cloth (Havok Cloth 2020.2 and Insomniac's glue)

Port: `msm2::hcl` (port/include/msm2/cloth_hcl.h, port/cloth/hcl.inc lifted by re/cloth/lift.sh), checked by
tests/cloth/cloth_oracle against the exe (re/cloth/run.sh).

## Data

- 21 of 103 hero suit models carry a cloth tagfile in section 0xEFD92E68 (re/cloth/suits.txt). The container's
  cloth datas share one transform set when consecutive datas name the same set definition (Peter: flannel, blazer
  and corduroy all use "skeleton", 812 transforms).
- 0x5A39FAB7 cloth joint remap: u16 header pairs (pair 0: offset in 16-byte units, count = all sets' transforms),
  then u16 joint per transform (0xffff: none). The second pair is read by the util vf3 0x2bdb590 for user sets.
- 0x811902D7 (model +0xc0): offsets at +0..+0x30 rebased to pointers by the loader 0x2afe9d2. +0x10 list A
  (count +0x3c): the instances whose state the post-step switches. +0x18 the transform list (count +0x3e): Peter
  0..306 of 812 (the body and flannel joints; the other jackets' transforms stay identity), arachknight 0..164 of
  165. A model instance with +0x94 != 0xffff reads both lists from pool .data 0xc0bd450 + 0xc0 * index, +0x30.
- Skeleton (model +0x138, from 0x90CDB60C by 0x2afef60): u16 +2 joint count, +8 section 0x15DF9D3B (16 bytes per
  joint, joint 0 hash 0xb11bab9), +0x10 section 0xEE31971C (sorted {u32 hash, u32 joint}, searched by 0x307b2c0).

## Per frame

1. 0x2be1250 pre-step, per active record (system +0x1ea88 set, record = pool +0x1ea80 + 0xe0 * index):
   root = model instance +0 matrix with rows divided by their lengths (0x40e0a0); each instance's origin =
   root translation (0x4554f80); flag +0xbb & 8: 0x2bdd210 (ComputePrevFrameAnimJointQstFromHavokCloth, the QST
   double buffer +0x80/+0x88 that 0x2bde570 interpolates for sub-steps), else the fill 0x2be2560: transform list[i]
   = rows-normalized(joint remap[list[i]] (model instance +0xd8) * root), translation minus the origin, then the
   inverse transposes (0x4555340). Teleport (0x4557f80 on list A's instances) when the root moved further than
   sqrt(record +0x90) or flag 4. Record +0 = root; flag 0x40 cleared.
2. hclWorld::step 0x454e660 and its tasks (Full 0x461f0a0, Pre 0x46202b0, Post 0x46200a0, Branch 0x461fbe0).
   SimpleMeshBoneDeformOperator writes the cloth bones into the same transform set.
3. 0x2be1920 post-step: list A's instances with a pending state (+0x58 != 0x7fffffff) switch (0x4551a00,
   0x4551e30, blend .data 0x9f574a8 * 0x9f574b0) and may deactivate (+0xb6 active count). Then for each active
   instance's transforms: joint = remap[list[i]] (0xffff skipped), M = transform + origin with each row scaled to
   the length of the joint's current row, joint matrix = M * inverse(record root) (model space). Model instance
   +0x88 |= 1 << 45; record +0x98 = world position of joint 0xb11bab9; record +0x40 = record +0.

## Record (0xe0, setup 0x2bdc220)

+0 root, +0x40 previous root, +0x80/+0x88 QST buffers (0x28 per transform: T, Q, S), +0x90 teleport distance
squared (config [model instance +0xd0] +4), +0x94 handle, +0x98 joint 0 world position, +0xb4 instance count (every
cloth data of the container), +0xb6 active count, +0xbb flags (config byte | 0x44), +0xbc/+0xbd/+0xc0 config bytes,
+0xbe QST buffer index, +0xd0 instances (0x18 apart, the hclClothInstance first).
