# Suit cloth (Havok Cloth 2020.2 and Insomniac's glue)

Port: `msm2::hcl` (port/include/msm2/cloth_hcl.h, port/cloth/hcl.inc lifted by re/cloth/lift.sh), checked by
tests/cloth/cloth_oracle against the exe (re/cloth/run.sh).

## Data

- 21 of 103 hero suit models carry a cloth tagfile in section 0xEFD92E68 (re/cloth/suits.txt). The container's
  cloth datas share one transform set when consecutive datas name the same set definition (Peter: flannel, blazer
  and corduroy all use "skeleton", 812 transforms).
- 0x5A39FAB7 cloth joint remap: u16 header pairs (pair 0: offset in 16-byte units, count = all sets' transforms),
  then u16 joint per transform (0xffff: none). The second pair is read by the util vf3 0x2bdb590 for user sets.
- Model loader 0x2afe8b0: 0x06EB7EFC the meshes (+0x52 count = size / 0x40, +0x90), 0x4CCEA4AD the looks (+0x54
  count = byte 0, +0xc8 = byte 1 on: {u16* meshes, u16 count, u64 hash} 0x18 apart, the meshes an offset from the
  first look; arachknight: one look, meshes 0..3 of 6). 0x2b16da0(model instance, mesh) is a mesh shown: +0x88 bit
  26 hides all, +0x94 != 0xffff the instance's mask (pool .data 0xc0bd450 + 0xc0 * index, +0x30 -> +0 bits), else in
  look 0.
- 0x811902D7 (model +0xc0): one 0x50 entry per mesh, offsets at +0..+0x30 rebased to pointers. +0x10 list A
  (count +0x3c): the instances whose state the post-step switches. +0x18 the transform list (count +0x3e): Peter
  0..306 of 812 (the body and flannel joints; the other jackets' transforms stay identity), arachknight 0..164 of
  165. A model instance with +0x94 != 0xffff reads both lists from pool .data 0xc0bd450 + 0xc0 * index, +0x30.
- Skeleton (model +0x138, from 0x90CDB60C by 0x2afef60): u16 +2 joint count, +8 section 0x15DF9D3B (16 bytes per
  joint, joint 0 hash 0xb11bab9), +0x10 section 0xEE31971C (sorted {u32 hash, u32 joint}, searched by 0x307b2c0).
- TAG0 leaves runtime discriminants zero. The cloth reflection types' post-load callbacks (type metadata flag
  0x1000000) restore them: capsule 0x4527260 sets shape +0x18 to 2, tapered capsule 0x4530ce0 to 3, convex geometry
  0x4528690 to 9, plane 0x452e7c0 to 1. Operator/constraint callbacks set +0x24; hclClothData 0x452ef50 clears
  +0x90. `port/cloth/finish.cpp` has the 23 callbacks, called base before derived after relocation by the rig.

## Per frame

The frame 0x2bdec70(system): 0x2be2290 creates the records in bitset +0x27858, the pre-step 0x2be1250, gravity
0x2be1700, the warm-up 0x2bdfea0, step memory 0x454daf0 from the thread's lifo, then 0x2bdbb00 (hclWorld::step and
its tasks) with dt = max(.data 0x9f574a8 * 0x9f574b0, 1/60). The post-step 0x2be1920 runs after the frame. The
system's record bitsets (0x28 bytes: +0x10 the words, bit k = word k / 64 bit 63 - k % 64, +8 and +0 a bit per full
word below; +0x18 capacity, +0x1c count, +0x20 highest, +0x24 most ever): +0x277e0 used, +0x27808 stepping
normally, +0x27830 own gravity, +0x27858 to create. 0x2be0980(system, handle, flag), from the setup, picks the
instances to simulate from the meshes the model instance shows (0x2b16da0) and model +0xc0's lists.

Warm-up 0x2bdfea0, only when the pre-step set system +0x27888 (a record with +0xbb bit 3, which also gets
0x2bdd210 and counts +0xbd down): it deactivates the records stepping normally (+0x27808), steps the world up to
record +0xc0 times with a blend (0x2bde570), then activates all again. In dev/cloth-arachknight1 it never runs.
In the creation take dev/cloth-arachknight2, config bytes are `88 08 01 00 00 00 80 40`: the first hero frame
runs eight warm-up tasks and one normal task; subsequent frames run one normal task. The host's task queue runs
synchronously, so the worker wait 0x2bdbd70 returns after those tasks have already completed.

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

## In game (dev/cloth-arachknight1, Peter in Arachknight, high_swings)

- One hclWorld step per frame (cl_step 3394 of 3395 frames), dt in xmm3; two cloth records filled every frame: the
  hero's cape (record pool +0xe0, 165 transforms) and another character's model 3 km away (pool +0, 148 transforms).
- The cape's record: +0x90 4.0 (teleport past 2 m), +0xb4 = +0xb6 = 1, +0xb8 165, +0xba 3, +0xbb 0x02 (no QST path),
  +0xbc 1, +0xbf 8, +0xc0 8. The hero's model instance has +0x94 0x0513 (the list getters 0x2b159b0 .. 0x2b15aa0
  read the block at [.data 0xc0bd450] + 0xc0 * index, +0x30 when it is set: counts +0x48/+0x4a, list +0x20, else the
  model's) and +0x98 0x0808: the post-step's 0x2b3e530 then locks render pool entry +0x98 (64 bytes) and calls
  0x2b26cb0(entry data, model instance, model), the renderer taking the new joints; not cloth state.
- The former address-dependent collision was a loader bug: without post-load callbacks every shape had kind 0
  (sphere), and 0x46d6ef0 interpreted a convex shape's array pointer as its sphere centre. The former 4 GB DATA
  alignment workaround is removed; it did not describe MSM2's correctly loaded shape behavior.
- IgWindAction (vtable 0x5d4e318, created by the setup at record entry +8; apply slot 3 0x2bd75e0, called by the
  world step at 0x46a666c): 8 sources at action +0x18, 0x34 each (WindSource in msm2/cloth_wind.h). The apply
  gathers the enabled ones (+0x31) and adds to each particle, directional kind (+0x30 = 0): |n . dir| * strength
  (+0x1c) * per-particle weight * speed (+0x18) * dir; the point kinds 1 and 2 also fall off with distance (+0x20,
  +0x24, +0x28 .. +0x34 of the gathered copy). Without an enabled source it returns at once.
- 0x2be0690(system, handle, slot, source) copies a source into every action of the record (handle through the pool
  map), 0x2bde440 reads one back. Callers: HeroWindManager's update 0x11626d0 (slot 0: the hero's record [actor]
  +0x64 and every cloth attachment of component class 0xc246260, 0x365e4d0), and 0x2be3b27 / 0x2be5680 / 0x2be5e8c
  / 0x2be510f / 0x2be552f inside the cloth system.
- HeroWindManager (0x78 bytes, vtable 0x5431490, ported in port/cloth/wind.cpp): init 0x1162380 dir = rest = -Z
  row of the actor, flags 4; messages set/clear flags 1 (wind from motion, wakes the update) and 2 (direction =
  mover vf17 surface normal). The update, per component from 0x11625c0 with dt * time scale +0x18: velocity =
  MoverStandard GetVelocity 0x350f0e0(mover, out, 0); at speed >= 0.01 the target direction is -velocity/|v| and the
  target speed |v|, else the current direction and 0; dir = RotToward(dir, target, angVel, -5, -5, pi/2, dt) (snap
  with flag 4); speed = 0x3112d20(speed, up 20, down 50, target); source {actor position, dir, speed, strength 10 or
  the suit's +0x22d4 (cache +0xc8 component's +0x2128, 0x14b4380, +0x24dd bit 5)}. Without flag 1 and at speed <
  1e-4 the source is disabled and the update sleeps (0x29ba130(c, 0x10)).
- 0x2bdc220 runs 4145 times in the take (rcx the same object, rdx 2941 different handles), so it also runs for
  model instances without cloth.
- dev/cloth-arachknight2 starts from load and includes cape creation (first hero fill frame 2619, 5025 fills).
  All 15099 hero IgWindAction calls have no enabled source. Replays use the recorded config, initial joints,
  gravity and eight wind slots; RootWind is only the synthetic suit oracle's motion input.

## Record (0xe0, setup 0x2bdc220)

+0 root, +0x40 previous root, +0x80/+0x88 QST buffers (0x28 per transform: T, Q, S), +0x90 teleport distance
squared (config [model instance +0xd0] +4), +0x94 handle, +0x98 joint 0 world position, +0xb4 instance count (every
cloth data of the container), +0xb6 active count, +0xbb flags (config byte | 0x44), +0xbc/+0xbd/+0xc0 config bytes,
+0xbe QST buffer index, +0xd0 instances (0x18 apart, the hclClothInstance first).
