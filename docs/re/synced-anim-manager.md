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
