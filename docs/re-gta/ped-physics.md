# GTA V on-foot ped physics (GTA5_Enhanced)

What moves the player ped's physics body each physics step, as far as it is read and ported. Port:
`engine/src/physics/ped/` (lift.py translations on GTA-layout ped images, `pedphys.h`), test `tse_ped_replay`,
recording spec `gta-re/hook/specs/pedphys.spec` (player ped only: `rcx == [[img+0x434a958]+8]`).

## Call structure

| RVA | What | Status |
|---|---|---|
| 0x1b67620 | CPed vf +0x3b8, ProcessPhysics (per physics step of the ped) | translated whole (129 functions, `1b67620.inc`), 5,947 of 5,947 returned calls equal to the exe on the five 08:29 recordings |
| 0x1b62070 | pre-step, called at 0x1b67901 (and from 0x1b66240, not read) | inside the 0x1b67620 translation |
| 0x18f2590 | CTaskMotionPed CalcDesiredAngularVelocity, task vf +0x2c0 | inside the 0x1b67620 translation |
| 0x18eff30 | CTaskMotionPed CalcDesiredVelocity, task vf +0x248 | inside the 0x1b67620 translation |
| 0x1b610b0 | velocity to collider, called at 0x1b67a78 / 0x1b67e23 | inside the 0x1b67620 translation |
| 0x1b42d00 | CPed vf +0x370, post-simulation write-back (heading +0x560, SetMatrix 0xc435e0) | translated (18 functions), 4,845 of 4,845 calls equal to the exe on the five 08:29 recordings |
| 0x1b50640 | CPed vf +0x378, ground update after the write-back (ped +0x15bc ground height, +0x340 ground state) | translated (`1b50640.inc`, `pedphys::groundUpdate`), 4,845 of 4,845 calls equal to the exe on the five 08:29 recordings |
| 0x10773a0 | archetype damping as a force: velocity minus +0x1c0 in the body frame, archetype +0x80/+0x90/+0xa0 (constant, linear, squared), added to +0x1e0 | in the job translation |
| 0x1077ec0 | collider integration job (simulator worker; per collider velocity update 0x10768f0, position, orientation 0x1075d30, matrix 0x1076ce0) | translated, `tse_ped_replay` 4,342 checks, 0 mismatches on the five 08:29 recordings |

Vtables seen on the player: CPed 0x2703400 (vf +0x380 0x1b82730, +0x388 0x1b826c0 GetVelocity, +0x390 0xc421e0
CEntity::SetVelocity, +0x398 0x1b82740), motion task 0x26da100 (+0x260 0x12280 returns 1, +0x320 0x1907a50,
+0x328 0x16f91e0), collider 0x26583a0. The collider is `[[ped+0x50]+0x50]` and `pp_apply`'s r8; collider +0x18
is the ped's physics instance `[ped+0x30]`.

## ProcessPhysics and the write-back against the exe

`engine/src/physics/ped/1b67620.inc` (`pedphys::processPhysics`) and `1b42d00.inc` (`pedphys::postPhysics`) are
lift.py translations of the instructions the recorded calls executed (`--executed`, union of the four 05:58
recordings; the rest is `liftUnreached`). Virtual calls dispatch on the slot's GTA function (`--site`). The only
host calls are the camera heading 0x15f120 and pitch 0x15f480 (`pedphys::cameraHeading/cameraPitch`, the engine
camera's input; answered from the recording in the tests). The camera-mode query 0x1b5f3d0 and the player control
lookup 0x1b806f0 are translated: 0x1b5f3d0 returns 0 for a ped without player info (`[ped+0x10a8]`), otherwise
reads `[ped+0xd0]`, ped +0x1090 and the camera director `[0x2e97778]` (+0x8e5, then 0x15f340 / 0x1c2600 on the
director's cameras); 0x1b806f0 -> 0x4f0c30 picks one of the CControl objects in .data (0x3da71f8, ...) from the
player info (+0x274, `[+0x240]+0x1098`). The query has 7 call sites in the translation (in 0x1b6bff0, 0x18eff30,
0x1b623b0 and four in 0x1b68500); the `pp_q1b5f3d0` hook records only the first two.
The physics-level critical section (0x1388f0, 0x1ec7750) is a no-op.

Test: `tse_ped_dump_trace <rec> <dump> --snap <snapshot> --lifted [--hook pp_post]` runs each recorded call on the
original code and then on the translation, from identical memory (snapshot pages plus the call's pre dumps, .data
restored between runs), and compares every page either run can write, plus al. 05:58 recordings:

| recording | ProcessPhysics calls equal | write-back calls equal |
|---|---|---|
| walk_stop | 1221 of 1221 | 965 of 965 |
| turns | 1719 of 1719 | 1849 of 1849 |
| run_stop | 817 of 817 | 955 of 955 |
| sprint_stop | 714 of 714 | 899 of 899 |

The original faults in 17 / 253 / 247 / 292 ProcessPhysics calls on an empty physics-level slot in the snapshot;
those are skipped. A planted error in the write-back's heading store is caught in all 965 walk_stop calls.

The original must start with all 16 recorded xmm registers. With only xmm0..3 loaded, the host's xmm15 (0.25) was
saved by a prologue (0x190595c `movaps [rsp+0x130], xmm15`), restored, saved again and finally read as the w lane
of the force vector at [rsp+0x50] in 0x1b623b0, which only writes 12 bytes of it, so collider +0x20c held 0.25.

## What ProcessPhysics reads (inputs of an engine-built ped)

`tse_ped_dump_trace <rec> <dump> --snap <s> --loop <out> --access <log>` runs the whole step (below) with each
call's heap and .data pages protected and logs, per call, the first access of every address (read or write,
instruction, value before) and every page the first time a call touches it. `engine/tools/access_summary.py <log>`
groups the addresses by object and `engine/tools/access_paths.py <log> [--spec]` finds pointer paths from the ped
to the rest (and prints spec dumps for them, now in `pp_process`). On walk_stop + turns (08:29, ProcessPhysics
alone), read before written:

| object | inputs | varying across calls (distinct values) |
|---|---|---|
| ped | 134 offsets | +0x90 position, +0x304/+0x320..+0x328/+0x340/+0x360..+0x378/+0x3a0/+0x3a8 velocity state, +0x560 heading, +0x588 current MBR, +0x5b0, +0x15bc, +0x1634; flags (2..7 values) at +0x30, +0x60/+0x70, +0x5e0, +0x1020, +0x1090..+0x1098, +0x128c, +0x1448..+0x14ba, +0x163c |
| `[ped+0x50]` | 8 | +0x0..+0x8, +0x50, +0x60 |
| collider | 13 | +0x80..+0x88 velocity, +0x20 |
| instance `[ped+0x30]` | 10 | matrix +0x20..+0x58 |
| archetype, bound | 6, 16 | none |
| motion task `[ped+0x1898]` | 5 | +0x110, +0x2ac |
| .data | 34 addresses in 13 ranges (`pp_process` g* dumps) | |
| other heap | ~70 values in 28 objects | not known yet (they are snapshot values in the tracer; the next recording dumps them) |

The other heap objects by path: `[ped+0xff8]` and `[[ped+0xff8]]`; `[ped+0x10a0]` with `+0x380`, `+0x388` and
`[[+0x388]+0x20]+0x20`; `[ped+0x10c0]` and `[[ped+0x10c0]+0x60]`; `[ped+0x1290]` (matrices +0x1f0..+0x3f0) and
`[[ped+0x1290]+0x20]` (+0x310..+0x3b0); `[ped+0x1298]` (+0xc is the in-water type); the `[ped+0x1430]` chain
(+0x10, +0x68, +0x78 and their children; 0x1b610b0 compares it with `[ped+0x30]`); `[[ped+0x50]+0x40]` with its
+0x50/+0x58 objects (+0x314); `[[[ped+0x48]+8]+0x3b8]+0x3f8` (+0x2d0). Six addresses are not reachable from the
ped within four hops (instructions 0x1b6bc9e/0x1b6bcaa, 0x1b69e59/0x1b69e5f, 0x1b686fe, 0x1c4c117).

## Between ProcessPhysics and the integration job

From the recordings (pp_process post collider against the first pj_vel pre after it, same slice): only the force
accumulator changes. The z force ProcessPhysics leaves (950.6 N standing, the ped's ground support) drops by exactly
950.6 = 97 kg x 9.8 (gravity), and x/y get a force against the velocity (about -0.34 v at walking speed, larger
while running). The integration job then sees z = 0. Nothing else in the collider changes (no contact impulse) in
walk_stop, run_stop, sprint_stop or turns. The write-back's position (ped +0x90) equals the last job's collider
+0x70 in every call. Write watchpoints on the walking player's collider (session 08:07, `watchw`) show the
writers: +0x1e0..+0x1e8 by ProcessPhysics (0x1077bb1 under 0x1b61b02, main thread), then on a simulator worker
inside the job 0x1077ec0: gravity at 0x1078252 and the archetype damping 0x10773a0 (store 0x1077637, called at
0x107826a), which is the x/y force; the velocity +0x80 by 0x1076b9e and the force cleared by 0x1076c66 (both
under 0x1078111). pj_vel (0x10768f0) runs after both adds, so it sees them. On open ground the step is
ProcessPhysics, the job (gravity, damping, integration), the write-back.

## The physics level entries

rage's level (`[img+0x44696b8]`, object array at +0x50, 0x30 bytes per object, +0x20 = instance pointer | state,
state 0 active, 1 inactive) holds one entry per instance; the instance's index is the u16 at instance +0x18.
ProcessPhysics (0x1b6bc90 and ActivatePhysics 0xc41c10) reads the entry of `[ped+0x30]`: when it is inactive,
0xc41c10 wakes it in the simulator (0x107d180, which updates the broadphase through 0x1eca3e0 / 0x1ec5c90). The
write-back (0x1b42d72) reads the entry of `[ped+0x1430]`; when that one is not active it sets ped +0x14a0 bit
0x2000 and moves the instance (0x1ec9400). The snapshot taken at the end of a session has Trevor idle, so the
entries there are not the walking ones. Without per-call values the original took the wake-up path and faulted
(0x108550e) in 505 of 1130 walk_stop calls, and the write-back differed at +0x14a0 in 541 of 796. `pedphys.spec`
dumps both entries per call (`lvl_inst`, `lvl_1430`) since 29d9d78.

## Pre-step 0x1b62070 (ped, dt, calcVel, calcAngVel)

- Skipped when `[0x3e31acc] == 2` or `[0x3e31b2e] != 0`.
- Builds the ped matrix (0x40 bytes) from heading +0x560 and pitch +0x56c (inline sin polynomial). This matrix
  goes to the task calls as r8.
- The motion task is `0x1b38e00(ped, 1)`, which returns `[ped+0x1898]`. The other path, ped +0x1092 bit 2, is
  not traced.
- calcAngVel: task vf +0x2c0 writes into +0x310. calcVel: task vf +0x248 writes into +0x300.
- On a moving platform (+0x1578): adds the platform's angular velocity (+0x4f0) and integrates the heading. The
  heading is wrapped with fmodf, written to +0x560, and +0x5e1 |= 8. Not covered by the recordings.

## CalcDesiredVelocity 0x18eff30 / CalcDesiredAngularVelocity 0x18f2590 (task, out, matrix, dt)

Inputs:

- The mover velocity object `[ped+0x50]`, the same object as the player extractor's out object, and its +0x40
  and +0x50 objects. The angular velocity is at its +0x60.
- Camera heading 0x15f120 and pitch 0x15f480, read from the camera manager `[0x2e97778]+0x3c0`.
- The camera-mode test 0x1b5f3d0(ped, a, b, c, d, e) and the player's CControl 0x1b806f0. The control is a .data
  object at 0x3da71f8 or 0x3d7ec30; its ioValues are at +0xa850 (left/right) and +0xa898 (up/down), read through
  GetNorm 0x6d7ee0.
- Ped fields 0x5b0, 0x5b4, 0x560, 0x56c, 0x570, 0x1488, 0x14a6, 0x14b4 and 0x5e0.

Not traced: the task lookup 0x1b46a50 under ped +0x144c & 2. The magic-static initialisers 0x241a5bc / 0x241a624
are not reached because the TEB stand-in marks every static as initialised.

## 0x1b610b0 (ped, dt, collider)

- Returns early when `[ped+0x30]` (the physics instance) equals `[ped+0x1430]`, when there is no collider, or
  when the instance has no level index (+0x18 == 0xffff).
- In-water branch, taken when `[ped+0x1298]+0xc == 4`. It applies a spring towards the surface height at
  +0x15b4 with a wave term (sin/cos, tuning at 0x4816b50/0x4816b70) through 0x1b60c90. Every 30 frames
  (counter at +0x1968) it queries 0x1713c20 and creates a task. Not traced.
- Gravity term: computed when +0x14b2 & 4 is set and +0x14a9 & 0x40 and +0x14ac & 0x20 are clear. It is the
  archetype mass (`[[ped+0x30]+0x10]` vf +0x70) times the gravity factor (+0x48 when the type at +0x10 is
  1..3) times the gravity vector (0x1080fc0, which returns 0x4469f20).
- The velocity reaches the collider through CEntity::SetVelocity 0xc421e0:
  - When the instance's physics-level entry is inactive (state 1, entries `[[0x44696b8]+0x50] + index*0x30`,
    word +0x20) and the velocity is nonzero, it activates the object through 0x107d180 (traced since the 08:29
    recordings dump the level entries).
  - It then sets the collider velocity through 0x1cadf30 or 0x1077bf0, depending on collider +0x10.
- 0x1cae5b0(collider, ...) calls vf +0xb8 on the instance at collider +0x18.
- The physics-level spin lock (0x138150 acquire, 0x1381b0 release) is a no-op in the translation. It is
  balanced and holds no simulation state.

In the walking recordings, 0x1b610b0 never takes the gravity or SetVelocity branches. Its only effects are a
force added to the collider's accumulator at +0x1e0 (0x1cae5b0 -> 0x1077ba0, mostly the z component at +0x1e8)
and a write to ped +0x15a8. So a velocity reaches the collider elsewhere, either in the task-tree physics
0xd661d0 or in the simulator.

## Tests

- `tse_ped_dump_trace <rec> <dump> --snap <s> --hook pp_process|pp_post|pp_ground --lifted`: the exe and the
  translation on identical memory per call (below). On the five 15:32 recordings every returned call is equal:
  ProcessPhysics 6,015 of 6,442 (the exe faults in the rest: 396 on the list at `[ped+0x10a0]+0xbb8` the
  snapshot holds garbage for, 20 in terrain at 0x16435cc, 11 on the level wake-up path), write-back 5,606 of
  5,606, ground update 5,606 of 5,606.
- `tse_ped_replay data/recordings/gta/ew_{walk_stop,run_stop,sprint_stop,turns,terrain}`: the collider job
  (below), 4,645 checks, 0 mismatches.
- `tse_ped_host_replay <capture> <GTA dir> <out> [--inputs f] [--access f] <rec>...`: the four translations on an
  engine-built ped (below, "Engine-built ped"); `engine/tools/ped_access_diff.py <loop log> <host log>` compares
  its first reads with the `--loop` run's, call by call.

## Engine-built ped: the capture (tse::GtaCapture)

`engine/tools/ped_image.py <GTA5_Enhanced.exe> --emit <capture> <loop access logs>` writes the memory the step
reads as a capture (format in `engine/src/physics/gta_capture.cpp`): runs of recorded heap pages as blocks, the
pointers between them and into the image as relocations (tag bits kept: level entry +0x20 is `instance | state`),
the .data words whose runtime value is not the exe file's (a logged read is the first 4 bytes of an access, so
the next 12 bytes come from the page bytes too: ProcessPhysics's yaw-only mask is word +8 of .data 0x481dfd0,
read with an 8-byte load at +4, and zero in the file), and the roots (ped, p50, collider, instance, archetype,
bound, motion task, the thread's TLS block). Page bytes are as the first call that touches the page found them. A
pointer with recorded pages up to 256 KB above it (an array base, such as the level entries `[level+0x50]` +
index * 0x30) gets every page from its base up to the highest of them in one block, so base + index stays inside
it. `tse::GtaCapture` loads it after `tse::mapGtaImage`, so the translations run on GTA-layout memory with the player's
own exe providing .rdata through .idata (translated code reads import slots). From the 15:32 logs: 41 blocks
(1,437 pages), 2,267 relocations, 98 .data words. The capture is data from the player's game (data/engine/ped,
gitignored); deriving it from game files is open.

`tse_ped_host_replay` runs the recorded calls in order on it with `--loop`'s rules: bytes some dump covers carry
over, the rest (blocks, and image pages a call wrote) goes back to the capture before each call; the collider job
gets only its image dumps, ProcessPhysics also the dumps of the hooks inside it. With `--inputs` only the listed
words are applied. The ground update gets the matrix copy 0x1049b30 makes. All dumps, 15:32 recordings: the job,
write-back and ground update run in every call; ProcessPhysics in exactly the calls the exe returns from (walk_stop
1118, run_stop 712, sprint_stop 717, turns 1653, terrain 1815). The first reads differ from the loop's at 4
addresses in walk_stop and turns: two 4-byte reads that overlap a relocated pointer (ped +0x2e, +0x109f) and two
exe pointers in a heap object (+0x10473e0, +0xbc6a30, which the host holds at its own image address). run_stop
and sprint_stop add one word in the calls the exe faults in; terrain adds collider words in 2..15 of 8,245 calls.

## TLS

ProcessPhysics reads and writes the game thread's TLS block (slot `w[img+0x2e97518]` of `gs:[0x58]`) at
+0x5c0..+0x638, +0x13098..+0x130a0 (counters it increments and decrements) and +0x15cd0, and branches on the byte
at +0x638. The block has the exe's .tls template layout, 0x15ce8 bytes. `pp_process` dumps those ranges (`tls`,
`tls_13090`, `tls_15cc0`); `tse_ped_dump_trace` points every TLS slot at the recorded block, and the capture
carries it as root `tls` (`tse::pedphys::useTls`). Recordings before 0506c56a have no TLS dump.

## Collider integration job 0x1077ec0 (job)

Job fields: mode +0x88, work counter pointer +0x90 (lock xadd), count +0x98, u16 index list +0xa0, collider array
+0xa8, dt +0xb0, vector +0xb8..+0xc8, flag +0xd0, output pointer +0xe0. In mode 1, for each collider taken off the
work list:

- 0x10768f0 turns the force and torque accumulators (+0x1e0, +0x200) into velocity +0x80 / angular velocity +0x90
  and clears them;
- position +0x70 += velocity * dt;
- angular velocity clamped to +0xe8;
- 0x1075d30 integrates the orientation, 0x1076ce0 builds the matrix into the instance (`[collider+0x18]` +0x20..
  +0x50);
- +0x265 |= 4.

Translation: `engine/src/physics/ped/1077ec0.inc` (80 functions, the articulated-body path included), host call
`tse::pedphys::colliderJob`. Replay: for every `pj_vel` call on the player's collider, the recorded job
(`pj_job`, same thread, enclosing record range) is rerun with its work list replaced by that one collider, from
the collider and instance `pj_vel` saw; expected is the collider `pj_mat` left, with +0x265 |= 4.

## The whole step on persistent memory: --loop

`tse_ped_dump_trace <rec> <dump> --snap <s> --loop <out>` maps every page any pre dump of the recording covers once
and runs the player's step in recorded order on that memory: ProcessPhysics, the integration job for the player's
collider (as in the job replay, from the memory as it is), the write-back and the ground update, all four as
translations. Before each call it compares memory with the call's pre dumps per 4-byte word and then applies the
dumps. A word that differs was written between the calls by code outside the four functions, so it is an input
the engine's host has to produce. `<out>` lists those words (hook, dump label, offset, calls differing, calls
compared, first previous-step and recorded values). Calls that reach untranslated code stop and leave the
memory as the translation left it, so the list is only clean when the translations cover the recording.
Bytes no dump covers are reset to the snapshot before each call: GTA code outside the four functions keeps them
(for example the level's deferred-update bitset `[level+0x100]`, which 0x1ec7750 sets in the write-back and GTA
clears each frame); left as the previous call wrote them, the write-back takes 0x1ec77a3 (bit already set).

On the five 08:29 recordings every call runs to the end except 4 of 5,947 ProcessPhysics calls (where the exe
also hangs) and the job runs outside a recorded `pj_job` (31..148 per recording). Of the words that differ, the
ones the translations read (`--access`, a first read starting at most 12 bytes before the word) and that differ
in more than 3% of calls are the same in all five recordings:

| Where | Words | Calls differing | Producer |
|---|---|---|---|
| fwTimer .data 0x2e97260 | +0x8..+0x1c (times in ms, frame counter +0x18, step +0x14) | 65% (once per frame) | engine clock |
| .data 0x28d4b60 | +0 physics slices per frame (2) | 35..44% | engine step loop (0x1049b30 compares slice index + 1) |
| .data 0x4353a80 | +0xc frame counter | 65% | engine clock |
| motion task `[ped+0x1898]` | +0x38, +0x3c; +0x2ac, +0x2b0 | 65%; 4..11% | task update |
| ped | +0xdc, +0x1134 | 65% | per-frame game code |
| ped | +0x320..+0x328 (zeroed between steps), +0x564, +0x588, +0x5b0, +0x14a0 (bit 0x10000), +0x15c0, +0x1638 | 5..61% | per-frame game code |
| mover `[ped+0x50]` | +0x0..+0x8 (zeroed between steps), +0x60 | 10..60% | animation (extracted mover motion) |
| `[ped+0x1290]` | +0x104..+0x124, +0x300..+0x31c (matrices) | 3..21% | animation |
| ped (at the write-back) | +0x1090 bit 0x80000, set between ProcessPhysics and the write-back | 97..99% | simulator |
| ped (at the write-back) | +0x340..+0x348 and +0x15b4, the ground position (z 29.7 m where the loop has -1e6), +0x390..+0x39c the ground normal | 97% (terrain, 15:32) | 0x1b60130(ped, normal, hit inst, position) from 0x1b5e290 / 0x1b5d300 in 0x1b56f90, under CPed vf +0x3d8 0x1b53480 (below) |

The ground comes from the simulator's contacts, not from ProcessPhysics: ProcessPhysics resets ped +0x348 and +0x15b4
to -1e6 (0x1b67e42, 0x1b67fe8). The simulator's pre-compute-impacts dispatch 0x103d1f0 (rcx the phInst, entity from
inst +0x4c/+0x5c; rdx a contact iterator: +0/+8 manifold pointer lists with +0x2c/+0x30 entries, +0x10 the current
manifold) calls entity vf +0x3e8 per contact, then entity vf +0x3d8 with a copy of the iterator. CPed's +0x3d8 is
0x1b53480 (CPed vtable .rdata 0x2703400): 0x1b56f90(ped, iterator), or 0x1b535a0 when ped +0x30 is the ragdoll inst
+0x1430, then the tail 0xb08590(ped +0xeb0, ped +0x340, up, ...). 0x1b56f90 reads each contact through the manifold
(contact pointers at +0x60, insts +0xa0/+0xa8, contact count +0xfc, composite sub-manifolds through +0x90), takes the
contact normal at +0x50 (negated when the ped is not inst +0xa0), and sets the ground in 0x1b60130. With a ground
physical at ped +0x1578, 0x1b5f530 runs its own shape test against it and writes the same words. The loop runs over
list A [0, +0x2c) then list B [0, +0x30); a manifold with +0xfb > 0 is composite and its sub-manifolds are at
[[m+0x90]+0xa8+8k]. Recorded as `pp_impacts`; translated (`1b53480.inc`, `tse::pedphys::impacts`).

Who builds the manifolds (write watchpoints on the ground manifold's contact count +0xfc and its first contact's
normal +0x50, 10-02 00:14 gta5b, `data/engine/re/pedwatch.txt`):
- the narrow phase on the simulator's worker threads: pair 0x106f530(rcx, pair: +0x00..+0xbf matrices,
  +0x100/+0x108 bounds, +0x110..+0x11c type/include masks, +0x120 the manifold) dispatches by bound type, for the map's
  BVH to 0x10a4160 (ctx on its stack, contact points at ctx +0x61f0, stride 0x50), which hands them to 0x10a3ef0:
  0x1071310 finds or creates the sub-manifold for the child pair (bounds +0xc0/+0xc8, components +0xf8/+0xf9, insts
  copied from the composite), then 0x1074300 per point -> contact adder 0x105e7a0 (count at 0x105e9ab, normal at
  0x105e962 / 0x105e8bc) or 0x105e610 via 0x1071416 (count 0x105e58c);
- a refresh on the game thread in the simulator update 0x1080bf8 -> 0x107c88d -> 0x1066b07 (count 0x105d0b2,
  normal 0x105d039) / 0x1066aef (normal 0x105f98e), and 0x1066e12 -> 0x1066f09 -> 0x10672b0 (count 0x105e33b);
- the ped removing the contacts it consumed: 0x10734e9 from 0x1b5e5a9 under 0x1b53480.
Hook `nf_pair` records 0x106f530 for pairs whose manifold holds the player's inst.
| ped instance `[ped+0x30]` (at the write-back) | +0x20..+0x58 (matrix) | 4..24% | job runs outside a recorded `pj_job` (not run by the loop) or the simulator |

Writers from `gta_ew_session.py watch` (15:32 session, `data/engine/re/pedwatch.txt`; a hardware watchpoint
reports the instruction after the store), all on the game thread:

| Word | Writer (store) | Function, caller chain |
|---|---|---|
| ped +0x320..+0x32c | 0x1b492fe | CPed vf +0x210 0x1b49250(ped, frame time): the mover delta (below) |
| ped +0x1092 bit 2 | 0x1b649d3 set; 0x1b49310 cleared | 0x1b649c0 under vf +0x1e8 0x1b654f0; vf +0x210 |
| ped +0x1091..+0x1093, other bits | 0x1b65bb9, 0x1b60468, 0x1b605ff | vf +0x1e8 0x1b654f0 (0x1b65b90); 0x1b60130 (from 0x103d5e2); ProcessPhysics itself |
| ped +0x5b0 | 0x1b64c20, 0x19104bf | 0x1b64bf0 under vf +0x1e8; motion task 0x1910230 |
| ped +0x564 | 0x1b4f298 chunk | task code, from 0x18c2173 |
| ped +0x588 (current MBR) | 0xd69330 | 0xd692d0, from the motion task 0x1908c95 |
| ped +0xdc (+0xde) | 0x310e52 | 0x3109e0, from 0x312553 (the visibility scan) |
| ped +0x1134 | 0xd944d0 | 0xd93be0, from the main loop 0x15c279 |

The frame function around 0xc50d40 runs, for every entity, 0xc7f370 (fn_fed690(4), table .data 0x4454470): the
animation update 0x15c6d30 on `[[ped+0x50]+0x40]` with the frame time .data 0x2e97274, then a tail call of vf
+0x210. Later 0xc50e4d -> 0xc7f5d0 calls vf +0x1e8 0x1b654f0 (sets +0x1092 bit 2 and +0x5b0). The physics step
reaches ProcessPhysics through 0x1049898 -> 0x1047feb -> 0xc7f824. vf +0x210 is how animation moves the ped: it
adds the mover object's `[ped+0x50]` +0x0..+0x8 (the extracted root motion, allocated 0x70 bytes when missing) to
ped +0x320..+0x328, or with +0x1092 bit 2 stores it and +0xc to +0x32c and clears the bit, then calls 0x1b49430,
0x1b49ae0 and 0xc15d50. ProcessPhysics turns +0x320 into the desired velocity. `pedphys.spec` hook `pp_mover`
records it (from 56add769). `[ped+0x50]` +0x0 is written by the mover extraction 0x15c7340 (at 0x15c7429, from the
animation update 0x15c6eab; ported exactly, PENDING 3a) and cleared by 0xc15d50 (0xc15de6) after vf +0x210 used it,
so the engine host's physics input from animation is the extraction's output. `tse::pedphys::mover`
(`mover.cpp`, `1b49250.inc`, 7 functions) is vf +0x210 translated up to 0xc15d50, which it hands to
`animAfterMover`, the engine's anim side. `tse_ped_dump_trace --hook pp_mover --lifted` patches the exe's 0xc15d50 to
return at once so both runs stop there: 10-02 08:52 ew_* recordings, 4,142 calls, all equal.

The ground update's argument is not an input: 0x1049b30 copies the ped matrix +0x60..+0x9f to its stack just
before the call (0x104aa0e) and passes that (+0x30 = position); +0x40/+0x44 are stale stack bytes a 16-byte load
reads. The ped's position, velocity, heading and the collider carry over exactly between the four functions.
Writers of the per-frame words: `gta_ew_session.py watch` (hardware write watchpoints).

## Which code runs: tse_ped_dump_trace

`tse_ped_dump_trace <recording> <dump> [--snap f] [--missing f] [--trace f]` runs every recorded `pp_process` call
on the original code in the mapped dump (`engine/tests/gta_dump.h`). The memory is the snapshot pages, then the
pre dumps of the call and of every hook call recorded inside it. Pages nothing covers are listed as missing
(`--missing`, also with `--loop`), and `gta_ew_session.py fetch_snapshot` runs `--loop` on every recording, reads
the missing pages from the live game (peek) and reruns until none are missing. Missing pages are zero-filled
while they are missing, so the first rounds can ask for whole pools: the free-list walk at 0x105c341 (in
0x105bdc0) runs linearly through zero pages until the real ones are fetched (13,996 pages in round 1 of the 15:32
session), and pointer chains add a few pages per round. The snapshot is
`data/recordings/gta/ew_snapshot.bin` and is only valid with the recordings of the same session. Without a
snapshot (the 04:38 walk_stop), 309 of 1,122 calls return. The others fault reading the ped bound
(`[[[ped+0x30]+0x10]+0x20]` +0x70) at 0x1b69625/0x1b69629, in the task tree 0xd661f2, at 0x1b676b8 and at 0x1b6c0b7.
