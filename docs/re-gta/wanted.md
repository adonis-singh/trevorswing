# GTA V wanted level (CWanted) and dispatch data (GTA5_Enhanced 1.0.1158.13)

RVAs are relative to 0x140000000 in `data/gta-re/GTA5_Enhanced.dump.exe`. Status: CWanted::Update and the
difficulty are ported (engine/src/ambient/wanted.cpp) and verified in-process; the level-from-points and per-frame
callees are host hooks, not yet ported.

## Where it lives

CWanted is embedded in CPlayerInfo at +0x830 (player ped +0x10a8 holds the player info; natives use
`info ? info + 0x830 : 0`).

| Offset | Field (read off 0x12c8eb0 and the natives; meanings not yet checked live) |
|---|---|
| +0x20 | wanted points to apply (copied from +0xc0 when a pending set-now fires) |
| +0x2c | timer ms of a pending SET_PLAYER_WANTED_LEVEL_NOW (0 none) |
| +0x30 | ms the player has been outside the search radius |
| +0x34 | timer ms of the last crime (cleared after the escape time) |
| +0x3c | difficulty (0x12cdd30) |
| +0x40 | seconds since the last 0x12cdd30 refresh |
| +0x50 / +0x60 | last seen position (vec4) / search centre |
| +0x70 | last seen position of the player's vehicle or ped |
| +0x80 / +0x84 | timer ms when last seen |
| +0x94 | timer ms until which the police know where the player is |
| +0xa3 | flags: bit 0 crime pending, bit 1 seen this frame, bit 4 hidden (lost the cops) |
| +0xb8 | wanted level (GET_PLAYER_WANTED_LEVEL) |
| +0xbc / +0xc0 | wanted points / points of the pending level |
| +0xd0 / +0xd8 | witnesses (0x90 bytes each) / count |
| +0x4c1 | SET_PLAYER_WANTED_LEVEL no-drop flag |
| +0x4e0 | the player ped |

Functions:
- 0x12c8eb0: CWanted::Update(pos, vehicle, local, single player). It is called from 0xd80df0 (the player update), 0x152bbc0 and 0x129e210, and from SET_PLAYER_WANTED_LEVEL_NOW 0x1d1ecc0.
- 0x12c89f0: set level from points.
- 0x12c9c50, 0x12c9d40, 0x12ca870, 0x12ca8e0, 0x12cab80 and 0x12caed0: per-frame parts.
- 0x12cdd30: the difficulty (+0x3c), refreshed every 0x471663c seconds.
- REPORT_CRIME 0x1d1f520 goes through 0x12cc6b0 and 0x12bd3a0.

The port's `WantedHost` stands for every callee of 0x12c8eb0 except 0x12cdd30: level from points, the attached
position 0x163d700, 0xd3ff30, the search area (0x12ec670, 0x12c98a0, pool 0x471b0b8), the reference assignment
0x33e90, the stats (0x20e9610, 0x1c3a430, 0x1ea5610, 0x1c3b070, 0x1c3b090, 0x1c3aaa0), the per-frame parts,
0x1a16da0/0x1a16cd0 (+0x3f8), 0x1a0fac0 and 0x12cb100. The 400.0 static at 0x4716688 (the squared radius around
the last seen position) is a thread-safe static; its guard is read through gs:[0x58].

`tse_wanted_oracle` patches those callees in the mapped dump to stubs that log their arguments and draw results
and state changes from a generator seeded identically on the port side, then compares the whole object, the call
log and the rand() state: 993,817 frames (single frames and sequences of up to 60), 0 mismatches, and 26 of 26
mutations of the port caught.

## Tunables: CDispatchData (update.rpf common/data/dispatch.meta)

| RVA | atArray (pointer, count u16 at +8) | dispatch.meta |
|---|---|---|
| 0x4716f98 | int[6] | WantedLevelThresholds: 0, 50, 180, 550, 1200, 3800 |
| 0x4716fa8 | float[6] | SingleplayerWantedLevelRadius: 0, 145, 227.5, 340, 510, 850 |
| 0x4716fb8 | float[6] | MultiplayerWantedLevelRadius |
| 0x4716ff8 | int | GET_WANTED_LEVEL_TIME_TO_ESCAPE; compared with the time outside the radius (+0x30) |

The same file holds HiddenEvasionTimes (30000 to 82500 ms), ParoleDuration 9000, ImmediateDetectionRange 25,
OnScreenImmediateDetectionRange 45, InHeliRadiusMultiplier 1.5, the law spawn delays, WantedResponses (units per
level) and the dispatch vehicle and ped sets. Also relevant: `update.rpf x64/data/tune/wantedtuning.ymt`,
`dispatchtuning.ymt`, and `common.rpf data/ai/crimeinformation.meta` (crime types to wanted points).

## Plan

The update depends on police perception (line-of-sight checks, cops seeing the player), witnesses, blips, the
police scanner audio and stats. Port order:
1. The point and level state machine with its timers: set level from points, evasion, the search radius, the
   escape time. Verify it in-process against the dump (as for CClock and CWeather), with the perception results
   as inputs.
2. Perception, against recordings of a wanted chase.
3. Dispatch, once ambient peds and traffic exist in the engine.
