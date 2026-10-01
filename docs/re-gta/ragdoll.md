# The RAGE side of GTA V's ragdoll (GTA5_Enhanced 1.0.1158.13)

GOAL Phase 2 item 5 lifts the ragdoll bit-exact. Euphoria (the NM agent, behaviours, messages, the incoming
transforms) is in `euphoria.md`; this file covers what RAGE does with the result: the ped's switch to the ragdoll
instance, the articulated body, and the simulator step that solves and integrates it. Static RE so far
(2026-10-01); the runtime probe is `gta-re/hook/specs/ragdoll.spec` with `engine/tools/gta_ragdoll_session.py`
(session `rag_probe`).

## The switch to the ragdoll instance

ped +0x30 is the active physics instance and ped +0x1430 the ragdoll instance (fragInstNM, `euphoria.md`);
CPed vf +0x3d8 0x1b53480 tests `[ped+0x30] == [ped+0x1430]` to pick the ragdoll contact path 0x1b535a0 over the
animated one 0x1b56f90. Only the CPed constructor and destructor (0x1b39980, 0x1b3aa50) store to +0x1430 directly.

0x1b44430(ped) is the switch (called from 0x1b44e80). It returns at once if 0x3e31b2e is set or ped +0x1468 bit
0x10. Otherwise it:

- looks the active inst up in `[0x44696f0]` (0x140ea70) and, when found, rewrites that record for the ragdoll inst
  (0x140c970 / 0x140ca40);
- calls 0x1b42160(ped, 1) when the animated inst ped +0x10f0 is the active one;
- when the simulator `[0x4469f18]` is inside its update (+0x85d, set by 0x1080dd0), only queues the ragdoll inst
  (0x107fd90), sets ped +0x1098 bits 4..7 to 4 and returns;
- otherwise sets bits 4..7 to 4, then 5 (0x1720510 first), writes the switch time (`[0x2e97268]`, the game timer)
  to ped +0x1118, and takes the ragdoll inst's velocity from 0x1040f70(inst, dt [0x2e97274]) when the inst is
  active in the level (level entry flags & 3 == 1; zero otherwise);
- for each link of the articulated body, sets the link's linear velocity to its point velocity (0x1ca0aa0) plus
  that velocity minus angular x offset, then copies the link's velocities into its joint (0x1ca0b10);
- calls ped vf +0xe0 (SetMatrix) with the ragdoll inst's matrix, and ends in 0x1b46020(ped, 1).

## The articulated body

`[[ragdoll inst +0x68] + 0x190]` (the fragment cache entry, then its body) and the articulated collider's +0x278
point at the same object. Its layout, from 0x1ca0aa0, 0x1ca0b10, 0x1b44430 and 0x1cada60:

| offset | contents |
|---|---|
| +0x0 | the body type: +0x88 u8 link count, +0x10 u32 per joint (the joint's child link) |
| +0x8 | u32, rewritten by 0x1ca0920 in 0x1ca0aa0; set to -1 by 0x1cada60 |
| +0x10 + 8i | link i: +0x30 the link's offset (the lever arm for its point velocity) |
| +0xc8 + 8k | joint k: +0x20 / +0x30 the child link's angular / linear velocity (0x1ca0b10) |
| +0x178 | link velocities, 0x20 per link: angular +0, linear +0x10 |
| +0x188 | a second 0x20-per-link array (zeroed with +0x178 by 0x1cada60; accumulated impulses) |

The point velocity of link i at its offset r is `linear + angular x r` (0x1ca0aa0). The code for the body, its
joints and the colliders sits at 0x1c9f000..0x1cd2000, together with other RAGE physics (272 functions; 131 are
called from outside the range).

## The simulator step

The simulator `[0x44696c0]` (constructor 0x10786f0, vtable 0x2658410) has Update = vf1 0x1080dd0, called from
0x1049a80 (`locomotion.md`). Update calls 0x1cad970 and then the step 0x1080ae0(simulator, dt, last slice):

1. 0x1080290: the collider job 0x1077ec0 (job object 0x4473050) over the active colliders, through the task queue
   on simulator +0x950 (inline when 0x4ef09d8 is set). This is the velocity half of the integration
   (`ped-physics.md`, collider job).
2. 0x10803f0: refresh each manifold of the list at simulator +0x40: +0xb0 / +0xb8 the two colliders, looked up
   from the level by the inst indices at manifold +0xf0 / +0xf2 (generation check against +0xf4 / +0xf6).
3. 0x1f164c0(solver = simulator +0x10, manifolds +0x40, dt): the contact solver (prepare 0x1f16870, iterate
   0x1f17f00, then up to 8 push passes of 0x1f18010 / 0x1f16870 / 0x1f17f00, and 0x1f182f0 / 0x1f16b70 /
   0x1f18430).
4. 0x107eef0 under the lock 0x4469ef0 when 0x4469f33 is set.
5. 0x1080640: the collider job again (job object 0x4473180): the position half. Then for each active object the
   level update 0x1ec8770(level, index, collider +0x140) and, when 0x28d51e0 is set, its inst's vf +0xf8.
6. 0x1ec90f0, the level's broadphase update (`[[level]+0x180]` vf +0xb0).
7. Up to `[0x28d5200]` collision iterations: 0x107c670 (find contacts), and for the colliders in new manifolds
   (flag collider +0x265 bit 7) 0x105d350, 0x10809d0, the articulated colliders' preparation 0x1cada60, the solver
   0x1f164c0 again on the new list, and 0x1080800.
8. For each active object 0x10767e0 (the instance matrix into collider +0x140 / +0x180), then 0x1f16390 and
   0x1f1a480.

0x1cada60 walks the collider list (0x481fac8 count) and, for each articulated collider in the solver set
(+0x265 bit 7), writes each link's point velocity to collider +0x350 and its angular velocity to +0x360, then
zeroes the body's +0x178 and +0x188 arrays.

## Not located yet

The joint limits and the muscle drive (where NM's targets become joint torques), the articulated body's own
solve inside 0x1f17f00, and which of these the collider job's articulated path (`1077ec0.inc`, functions
0x1ca4040, 0x1caca10, 0x1cac8f0, 0x1caf7d0, ...) already covers. The probe's watchpoints name the writers of the
link velocities, link 0, joint 0 and the inst matrix during a ragdoll.
