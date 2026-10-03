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

The switch is the second entry of the simulator step's translation (`tse::physics::ragdollSwitch`, below), lifted
along `tse_ragswitch_replay --trace` on a switch held inside SET_PED_TO_RAGDOLL (`gta_ragdoll_session.py`,
rag_switch). From RAGE it calls into Euphoria at 11 functions, among them the activation 0x2114060 (`euphoria.md`).

## The articulated body

`[[ragdoll inst +0x68] + 0x190]` (the fragment cache entry, then its body) and the articulated collider's +0x278
point at the same object. Its layout, from 0x1ca0aa0, 0x1ca0b10, 0x1b44430 and 0x1cada60:

| offset | contents |
|---|---|
| +0x0 | the body type: +0x88 u8 link count, +0x10 u32 per joint (the joint's parent link) |
| +0x8 | u32, rewritten by 0x1ca0920 in 0x1ca0aa0; set to -1 by 0x1cada60 |
| +0x10 + 8i | link i: +0x30 the link's offset (the lever arm for its point velocity) |
| +0xc8 + 8k | joint k: +0x20 / +0x30 the child link's angular / linear velocity (0x1ca0b10) |
| +0x178 | link velocities, 0x20 per link: angular +0, linear +0x10 |
| +0x188 | a second 0x20-per-link array (zeroed with +0x178 by 0x1cada60; accumulated impulses) |

The point velocity of link i at its offset r is `linear + angular x r` (0x1ca0aa0).

Joints: 0x100d510 (from 0x1001290, from 0xffee00 / 0x100fcf0) builds the body. Each joint is a base built by
0x1cb9d30 plus a joint type; the code switches on the type's kind byte (+0x15), not on the vtables:

| kind | joint (size, vtable) | type (size, constructor, vtable) | muscle defaults |
|---|---|---|---|
| 0, one axis | 0x210, 0x26555d8 | 0xb0, 0x1cb5380, 0x270b9b0 | +0x1fc 200, +0x200 10, +0x204 / +0x208 0 |
| 1, three axes | 0x460, 0x26555f8 | 0xf0, 0x1cb0240, 0x270b960 | +0x410 (200 x4), +0x420 (10 x4), +0x430 / +0x440 0 |
| 2, prismatic | 0x210, 0x26555e8 | 0xc0, 0x1cb7ad0, 0x270ba00 | +0x1f4 200, +0x1f8 10 |

| joint offset | contents |
|---|---|
| +0x10 | the joint type: +0x15 kind, +0x16 parent link, +0x17 child link, +0x20..+0x4c orientation rows, +0xa0 / +0xa4 / +0xa8 limits (two lean angles and the twist for kind 1, set by 0x1cb1f90; min / max angle for kind 0, wrapped to 2 pi by 0x1cb73b0; min / max for prismatic, 0x1cb9510) |
| +0x20 / +0x30 | the parent link's angular / linear velocity (0x1ca0b10, 0x1caca10) |
| +0xe0..+0x13c | the articulated inertia blocks (0x1ca5850) |
| +0x180..+0x1bc | the joint axes in the parent link (0x1cb0900) |
| +0x1e8, +0x1f0, +0x1f4 / +0x1f8 | kind 0 and prismatic: the current angle or offset, the violated side (-1 lower), the soft-limit margins |
| +0x290..+0x2e4 | kind 1: the joint frames (0x1cb0900) |
| +0x2c0..+0x2c8, +0x2ea, +0x2eb | kind 1: soft-limit deltas and flags (0x1cb1f90) |

The code for the body, its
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

The step is translated whole (`engine/src/physics/simulator`, `tse::physics::simulatorStep`) on the serial path:
the six job count / inline flag pairs at 0x4ef09b8..0x4ef09f4 (count 0, flag 1) make every job run on the calling
thread. `tse_simulator_replay` checks it against the original on a step held in GTA (`gta_ragdoll_session.py`).
The game runs the same jobs on its worker threads, so the capture sets those flags in the game for the held call
(`gta_held_step.py`, from the replay's `--serial`).

0x1cada60 walks the collider list (0x481fac8 count) and, for each articulated collider in the solver set
(+0x265 bit 7), writes each link's point velocity to collider +0x350 and its angular velocity to +0x360, then
zeroes the body's +0x178 and +0x188 arrays.

## The collider job's articulated path

The collider job 0x1077ec0 (translated whole in `engine/src/physics/ped/1077ec0.inc`) branches on collider +0x10
(0 rigid, 1 or 2 articulated) in each of its modes (job +0x88). For articulated colliders it runs the inertia
pass 0x1ca5850(body), the joint-limit pass 0x1ca4040(body, collider +0x2d0, ...), and 0x1caca10, 0x1cac310,
0x1cac080, 0x1cac050, 0x1cac680, 0x1cade90, 0x1cac8f0 and 0x1caf7d0 for the velocities and positions.
0x1ca4040 checks every joint against its limits (0x1cb6bb0 kind 0, 0x1cb0cd0 kind 1, 0x1cb8470 prismatic;
violations above 0.4 rad are counted at body +0x1ac) and writes the violated limits to the arrays the solver
reads.

## The muscle drive

0x1ca91e0(body, ...) (from 0x1cac8f0 in the collider job) applies each joint's muscle torque: 0x1cb7560 for kind 0
(target angle +0x204 times angle strength +0x1fc, target speed +0x208 times speed strength +0x200), 0x1cb27e0 for
kind 1 (the same per axis: +0x430 x +0x410, +0x440 x +0x420), 0x1cb9960 for prismatic. 0x1ca0b80 resets the
muscles to the defaults above; it is called from 0x100e9c0, 0x100fcf0, the NM task code 0x175aee0 and fragInstNM
0x2114ef0. So NM drives the body by writing those target and strength fields; which NM functions write them is
for the probe (`euphoria.md`).

## Runtime update boundary 0x1080dd0

`tse::physics::simulatorUpdate` (`tse/physics_update.h`) exposes the outer boundary
already present in the boot translation, with explicit services for its calls.
Its order is:

1. Set simulator +0x85d to 1 and clear articulated solver count 0x481fac8.
2. For each of the six job pairs above, set inline flag to 1 only when both the
   flag and worker count are zero. It does not reset a nonzero worker count.
3. Set active level `[0x4ef0468]+0x110` to 0 and call 1080ae0 with dt/lastSlice.
4. Flush `[simulator+8]` through 1ec8f30. Clear peak 0x44733e4, then compute the
   unsigned maximum first word of the nonnull entries in `[0x4469f58]`, using
   signed count 0x44733e0 (nonpositive counts skip the array).
5. When byte 0x4469f32 is nonzero, run 107d630, a level/broadphase iteration pass.
6. Clear simulator +0x85d, invoke `[simulator+0x8b0]` with simulator +0x898,
   set the active level +0x110 to 1 and clear 0x481fac8 again.

The completion callback therefore observes busy=0 and level flag=0. Each service
gets its native return-address slot on the persistent caller stack. The
`NativeUpdateServices` adapter uses the existing solver and level-flush
translation; boot/world owns the remaining pass and callback dispatcher.
This boundary preserves live objects but does not initialize them or replace
the outer CPhysics/world slice scheduler. Its controlled-service native oracle
and current integration limits are in `docs/log/physics-runtime.md`.

The older "not located" note predates the completed articulated-body captures.
The current solver includes 1f17f00 and articulated collider paths; the pinned
19-life shared-build evidence is in `docs/log/euphoria.md`. Standalone boot and
ped/world hosting remain open.


## Standalone simulator entry (2026-10-04)

Public `tse/physics_simulator.h` exposes `runSimulatorPhysics(cpu,targetVA,
actualTeb,counterHost)`. It runs the existing canonical1080ae0 solver,1ec8f30
level flush,1b44430 NPCswitch or exported1077ec0/10768f0/10767e0 collider
job/integration/post-entry on the fullcallerCPU/native return-slot stack.
Actual heap/level/CPed/collider/TLS and TrafficServiceScope belong to thecaller;
no captured state, flags, queues or body model are installed. Native counter
host is mandatory for1080ae0; counter-free roots acceptnullptr and any counter
read without a host fails. Nested calls restore the previous timer/TEB.

Step:RCX=simulator,XMM1.low=dt,R8D=lastslice;flush:RCX=level;switch:RCX=GTA
CPed. Colliderjob1077ec0:RCX=actualjob record;10768f0:RCX=collider,RDX=dt
record;10767e0:RCX=collider,RDX=postflag. Remaining registers/stack contents
are theactual nativecaller's,including volatile outputs and SIMD upper lanes.
The NPCswitch uses that ped's authored GTA body. Peter/Miles player ragdoll
body selection remains open and is separate from this NPC/core boundary.
