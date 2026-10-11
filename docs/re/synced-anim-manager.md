# SyncedAnimManagerGame (the synced animation between the hero and its guests)

MSM2 1.131.0.0. ClassInfo 0xb87e080 (SyncedAnimManagerGame), base 0xc24eb60 (SyncedAnimManager). The object is
0xcb0 bytes (the takes dump 3248). Used by HeroStateMeleeSynced (docs/re/melee-synced.md), HeroStateSyncedThrow
(docs/re/web-yank.md), the finishers and takedowns, MeleeAir with a target, and the bots' BotStateSyncedHitReact
(docs/re/enemy-react.md). Recon only (2026-10-11); the host stands in for it (HostMeleeSynced, enemy.cpp's anchor).

## Code

- 0x3699000 .. 0x36a1800: 162 functions, 31.0 KB. Largest: 0x369f486 (2902 bytes, in the motion 0x369f210), 0x369e430
  (2399: the participants' clip ranges, SyncedAnimStartEvent 0x89565fe0), 0x36a1160 (1712), 0x3699f7a (1589),
  0x369b383 (1378), 0x36a04d6 (1047), 0x369ee00 (849: picks the host), 0x369dcf0 (765), 0x369acb0 (762).
- 0x36a1800 .. 0x36a4800: 70 chunks, 11.9 KB. The anchor solve 0x36a25d0 (its body chunk 4352 bytes; 698 decompiled
  lines), the update 0x36a3d60 (calls 0x369be80, 0x369d6b0, 0x369e430, 0x369ee00, 0x36a0180, 0x36a2290, 0x36a25d0,
  0x36a3a10, 0x36a42f0, 0x36a4530, 0x36a4db0 and the anim calls 0x28cb870, 0x28ce590).
- Entry points the ported states and the bots already name: start 0x369cc80, add a guest 0x369cf80 (the guest's Prius,
  0x80 bytes), join 0x369d2e0 (a participant's graph), motion 0x369f210 (572 decompiled lines), rate 0x36a0970,
  participant time 0x369e370, started 0x36a1040, 0x369e170, 0x36a0940, 0x36a0c00, 0x36a0c80, 0x36a0d30, 0x36a0db0,
  0x36a10e0, the "sync" joint 0x369cad0, 0x369ce70, 0x369d610, 0x369e3f0.

## Layout seen in the recordings (dev/enemyreact-2: 1421 update and 1421 solve pre / post pairs)

- The update 0x36a3d60 changes +0x11c .. +0x38c and +0x490 .. +0x6d0 with the same pattern 0x344 bytes apart: the
  participants are 0x344-byte records (the first near +0x110; +0x1e8 .. +0x36f and +0x52c .. +0x6b3 are their large
  blocks, 0x188 bytes), and +0xbb4 .. +0xc8c.
- The solve 0x36a25d0 changes only +0xbc4 .. +0xc8c (60 bytes: the anchor).

## Reference data for the port

dev/enemyreact-2, -5, -6 hold, per call, the whole manager before and after the update (sam_update) and the solve
(sam_solve) (2842 / 3252 / 2482 calls each), every start (sam_start2, pre and post) and every motion call's manager
and outputs (sam_motion2: 3662 / 3724 / 2776). dev/enemyreact-3, -9, -11 hold the starts, adds and motions. A replay
test can run the port on each recorded pre image and compare the post image and outputs; the engine values the
functions read outside the manager (the participants' graphs, clip events and joints) are not in those takes and
need an exe oracle with stubbed callees, as the other ports use.

## Port order

1. The data: the participant record and the manager's fields, from the functions below.
2. start 0x369cc80, add 0x369cf80, join 0x369d2e0, the host pick 0x369ee00, the clip ranges 0x369e430.
3. The anchor solve 0x36a25d0 (replay on the recorded pairs: only +0xbc4 .. +0xc8c changes) and the update 0x36a3d60.
4. The motion 0x369f210 and the small getters (rate, participant time, started).
5. Host: HostMeleeSynced's stand-in replaced; then HeroStateSyncedThrow, the finishers, MeleeAir with a target.

## Layout (port/include/msm2/synced_anim.h; 2026-10-11, from the functions below and the 'mgr' images of dev/enemyreact-2)

The manager is 0xcb0 bytes. Offsets are asserted in the header; the fields named there are the ones a ported function reads or
writes. Names are what the code does with them, not MSM2's.

- +0x10 owner entity record (an Actor: +8 ushort and +0xc id make the participant id `(+0xc & 0xfffff) | (+8 & 0x7ff) << 20`,
  +0x58 the component list, +0x70 the object scale (through [owner] +0x70), [owner] the actor object whose byte +0x5f marks it
  dead); +0x4c .. +0xa18 three participant records of 0x344 bytes, +0xa18 the count (int).
- +0xa1c 16 clip event times (12 bytes: time, value, flags), +0xadc their count; +0xae0 16 graph tags (hash, value, mode byte:
  0 every graph, 1 the owner's, 2 the guests'), +0xba0 their count.
- +0xba4 / +0xba8 the anchor kind and mode asked for, +0xbac / +0xbb0 an override (-1 none), +0xbb4 kind (0 follows the first
  participant, 1 the host), +0xbb8 mode (0 and 1 the participant's rotation, 2 and 3 steer along the direction from the anchor
  point to the host's local point, 7 the line between the two guests; 4, 5, 6 keep the rotation), +0xbbc project (2 / 3: slide
  the translation to the other participant's height), +0xbc4 / +0xbc8 the cache of 0x36a0180 (the participant index and the
  'sync' joint matrix; identity when the graph owner does not resolve), +0xc08 the anchor (Mat4: rotation rows, translation row),
  +0xc48 the host index, +0xc58 .. +0xc88 the pending change 0x369d610 queues (0x36a2290 applies it), +0xc8c flags (bit 1 reselect
  the host, bit 3 the anchor has been solved once).
- A record (offsets relative): +0 id, +4 anim component handle (0x29bd7b0), +0x10 kind (0 host, 1 / 2 guests), +0x3c the clip class
  of 0x28cc1a0 (m+0x88 for record 0), +0x40 start offset, +0x48 .. +0x5c six sync window times (the clip's SyncedAnimStartEvent /
  Impact / ... ranges: 0x369e430 fills them; the solve reads times[1] and times[4]), +0x7c / +0x88 a point and quaternion of the
  second frame, +0xc0 a quaternion, +0xd0 / +0x110 the two locators (Mat4, translation at +0x100 / +0x140; 0x36a42f0 solves them
  at the first and the second clip time), +0x150 a third frame, +0x190 a local point, +0x19c a shift, +0x1a8 the world transform
  (Mat4), +0x1e8 its copy, +0x22c / +0x23c a quaternion and a point, +0x2a4 the pose quaternion and +0x2b4 pose position,
  +0x330 clip time, +0x334 clip limit, +0x338 / +0x33c rates, +0x340 flags (bit 1 playing, bit 5 pending join, bit 6 settled),
  +0x341 flags2 (bit 0 ended, bit 1 locator update wanted, bit 2 times changed, bit 3, bit 4 done).

## The anchor solve 0x36a25d0 (ported, docs/log/claude-syncanim.md)

The anchor is rebuilt every update from the participants. Rotation by mode: 0 / 1 the first participant's / the host's rotation
rows, with the pose turned back out (QuatMul of the inverse pose quaternion and +0xc0, as a matrix, times the rows) while the
window time +0x58 is still ahead of the clip time; 2 / 3 the direction from the anchor point (the first participant's translation
for kind 0, +0x180 otherwise) to the host's local point carried by the host's transform, normalised: BasisFromDirection when it
is at least 0.05 long; mode 2 first limits the heading against the locator's by an asin / acos turn about +y while the
participant window time +0x4c is ahead, and once the anchor has been solved never turns faster than the clip's own heading
change or dt * pi / 2, nor against the previous facing (dot < -0.707); a direction under 0.05 falls back to the rows of the
participant with the more settled facing (mode 1) or of the first (mode 0), and rewrites the mode; 7 the line between the guests'
points (0.25 m minimum, else mode 0). Translation: kind 0 the first participant's, kind 1 the host's, with project 3 / 2 sliding
along +y. Then every anchor modifier component of the owner (ClassInfo 0xc24ea60) turns the anchor in place (0x369be80).
Recorded modes in dev/enemyreact-2 / -5 / -6: 0, 1, 2, 4, 5 (never 3 or 7: the oracle covers them).

Corrections to the recon above (2026-10-11, found while porting): 0x369e370 looks a record up by id (it is not a time), 0x36a0970 returns a
record float (+0x338 / +0x33c), 0x36a0c00 / 0x36a0c80 return the locator / transform Mats at record +0xd0 / +0x110 / +0x1e8, 0x369cad0 is a
closure of 0x36a42f0 (one locator at one clip time); the sync joint matrix is 0x36a0180 over the engine's 0x28da300. Details: docs/log/claude-syncanim.md.

Second session (2026-10-11): the ports now cover the clip-event side (0x369e430, 0x369ee00, 0x36a1ef0 and the event list helpers 0x3257200,
0x32577b0, 0x3256da0, 0x3257960), start / add / join and the participant transform update 0x369d6b0. Corrections: 0x369ee00 tags the first
participant's component and lists the host graph's impact events (+0xa1c: kind +0, time +4); the manager's +0x50 / +0x58 / +0x60 are
SyncedAnimManagerGame vf10 / vf11 / vf12; 0x369cf80 appends to a Prius guest list. Participant record fields added: +0x44 impact time, +0x60 ..
+0xd0 four root pose pairs, +0x150 locator2 (the actor matrix), +0x228 / +0x2a0 two 0x78-byte root blocks. Details: docs/log/claude-syncanim.md.

Third session (2026-10-11): FinishParticipant 0x36a4530 (the participant's final position, record +0x218 = xformCopy's translation, by the anchor kind: 0 / 4 the
anchor point or the first participant's transform of the locator, 1 / 3 the host's local point or the same, 2 the anchor point turned by the pose; kinds 0, 1
and 4 add the push-apart 0x369dcf0 when the first participant and the host have flag 8 and the clip time is before the participant's third window time), the
game virtuals vf10 / vf11 / vf12, 0x36a09c0 (a participant's offset), and the motion 0x369f210 are ported. The motion 0x369f210 is (m, id, &a, &b, &c): a = the
offset the participant's root travels this frame (stored at record +0x318), b the facing, c the up, from the clip's windows (times[0] .. [5]) by the clip limit: before
window 0 and after window 2 (flag 0x80) the pose point through the actor object's rotation, between windows 0 and 1 a move toward the anchor by a rate blended from the
two pose distances, after window 1 the xformCopy minus the object's translation (flag bit 3); the facing / up follow the actor matrix and, between the third and
fourth windows, a slerp of the pose rotation toward the target (flag bit 4 when past the fifth). 0x369f210's tail 0x36a1160 / 0x36a18a0 (the orientation hints for three
participants) is not ported. Details and the oracle / replay evidence: docs/log/claude-syncanim.md.
