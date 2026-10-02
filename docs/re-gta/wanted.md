# GTA V wanted level (CWanted) and dispatch data (GTA5_Enhanced 1.0.1158.13)

RVAs are relative to 0x140000000 in `data/gta-re/GTA5_Enhanced.dump.exe`. Status: CWanted::Update, the level
from points, the spotted report, the difficulty and the crime pipeline (raise, set, report, witnesses) are
ported (engine/src/ambient/wanted.cpp) and verified in-process; the other per-frame callees are host hooks, not
yet ported. The port is story mode only: it requires 0x29cb211 (network game) = 0, 0x4713334 (crime mode) = 0
and no ped network object (ped +0xd0); the multiplayer radius table and 0x15a420 are left out.
The translation that replaces the port: engine/src/ambient/cwanted.h, Update and the five entries above lifted with
every callee (engine/tools/ambient/lift_wanted.sh) along held calls (tse_wanted_step_replay on
data/recordings/gta/wanted_step*, engine/tools/gta_wanted_session.py); a path no held call has run traps.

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
- 0x12c89f0(w, pos, a, b): the level from +0x20 (capped at 0x28e27fc = 10000) against WantedLevelThresholds,
  checked from 5 down to 1. Sets +0x44/+0x404/+0xa0 per level (1/1/0, 2/3/0, 2/4/12, 2/6/18, 3/10/30; cleared
  while +0xa2 & 7). A drop to 0 clears +0xc0, +0x3e8/+0x3f0, sets +0x400 = 1e8 and +0x4c8, and runs the ped
  and audio resets (0xb4a1c0, 0xc84030; 0x1b03790, 0x1832930, 0x1888040 when +0x4d4 is 3 or 5). A gain from 0
  sets +0x4cc = 0x4716654 (30 s), plus 0x12cb770 (dispatch services' timers) when +0x4c1 is set. A rise from 3
  or less to 4 makes the first nearby cop say REQUEST_NOOSE. Any change stamps +0x28 (unless 0x4738fbc) and
  sets +0x4c1. b then reports the position through 0x12cb8e0 without a cop.
- 0x12cb8e0(w, cop, pos, old level, a, seen by cop): a cop's report (also the no-cop path above). A cop
  reports only within its range (+0x10a0 -> +0xcfc, at least 80 m when both are in vehicles) and, for type
  0x18000, after +0xac ms since its +0x11c4. Then the scanner (0x9999f0, with "far" = more than 60 m from the
  search centre), speech after 2001 ms unseen, the last seen and search centre set to pos, the hidden timers
  (+0x8c/+0x90 less 0x4716648), the known-until time (+0x94, 0x471664c seen / 0x4716650 not), +0x70/+0x80;
  seen by cop also stamps +0x88/+0x84, sets +0x4cc = -1 and at level 1 reports a vehicle faster than
  0x47d930c (1.25) after 0x4716640 ms (0x12be1b0). Then 0x12cab80 and, with a, the vehicle's +0x97c |= 8.
- 0x12c9c50 (ported, wantedRelations): the police relationship groups 0x4473778, 0x4473780, 0x4473788 get
  relation 4 to the player's group 0x4473770 (0x10ae470) while the level is above 0; at level 0 each whose hash
  (+0x14) is not +0xe4 drops it (0x10ae4b0). A group keeps a relation byte per group index at +0x18 and the count
  of each relation at +0x144; its own index is +0x14c (engine/include/tse/relationship.h). Then 0x4716038 (a
  counter of 0xd68330) and +0xe4 are cleared. Oracle with fake groups: 82,134 relation changes in 995,532 calls,
  0 mismatches; 9 of 9 mutations caught (data/scratch/engine-ambient/mutate_relations.py).
- 0x12caed0 (ported, wantedEvasion): at level 0 clears +0x9c and sets +0x4cc = -1. Otherwise +0x4cc counts down
  by the timestep (or becomes -1 at once when the search area's +0x62..+0x72 is set); when it runs out while
  hidden (+0xa3 bit 4), +0x8c = timer - +0x90 and +0x90 = 0. With 0x28e2804 set, hidden and not bit 2, the time
  since +0x8c (capped at one hour) above HiddenEvasionTimes[level] ([0x4716fc8] through 0x12ce510, which in
  story mode only reads the table) sets the level to 0 now (0x12cca70, reason 0). +0x98 is stamped while the
  player is unseen for 5 s, drives a vehicle at 5 m/s or more (velocity virtual +0x388, 0xeb6ea0 for vehicles),
  or on foot has a move blend ratio (+0x588) above 1; +0x9c counts the time up to 5 s after that, else is 0.
  Clears +0xa3 bits 2 and 3. Oracle: 1,303 hidden evasions and 6,991 decay resets in 1,003,174 calls, 0
  mismatches; mutate_evasion.py 20/20.
- 0x12c9d40, 0x12ca870 and 0x12cab80: per-frame parts (not ported). 0x12ca870 is the
  witness manager at +0x410: three slots (+0x410 + 0x30 i, active byte at +0x20) through 0x12d3140, then
  0x12d3430, 0x12d3670, 0x12d37f0, which reach the witness records through the owner (+0x4a0) +0xd0.
- 0x12ca8e0 (ported, wantedWitnesses): for each witness record with a crime, either through the witness
  manager (+0x8a set: 0x12cd760 dispatches the record to 0x12d32b0 when the level is 0, the record is held by a
  witness and 1 s old; the report waits for record state 2) or after the crime's report delay (crime info +0x1c,
  10 s without an entry); reports the crime once (0x12cc6b0, +0x88) and frees the record when its time
  (+0x78 + +0x7c) is over.
- 0x12cc6b0(w, crime, pos, third, -, points, victim, team) (ported, wantedReportCrime): points 0 are computed
  from the crime type: the crime info's points (array 0x4716660, count u16 0x4716668, sorted by the hash
  0x4713270[crime]) or a fixed factor of the scale +0x38 (clamped at 0, times 0.333 for third-party), with
  types 5, 6, 34 ignored and a 2000 ms grace (0x4716644, +0x4c4) after a level set to 0 for reason 4 or 5 in
  which crimes below 2 stars are ignored. The crime goes into the 32-entry ring at +0xe8 (+0x3e8 tail, +0x3ec
  head, +0x3f0 count); +0x20 gains the points; level from points follows. With pedType2 it raises the crime
  event 0x1b20bc0 and, when the level rose, sets +0x4d4 = 14 and the scanner 0x997900.
- 0x12be1b0(w, pos, level, delay, reason, -, team) (ported, wantedRaiseLevel): applies a deferred level (+0x24)
  first, then sets the level unless it is already reached (level points = threshold + 20 compared with +0x20,
  or a pending set within its delay).
- 0x12cca70 (same arguments, ported, wantedSetLevel): caps the level at 0x28e1198 (SET_MAX_WANTED_LEVEL),
  stores the reason at +0x4d4, clears the witness records, and sets the level after the delay (+0x2c) or now.
- 0x12cdd30: the difficulty (+0x3c), refreshed every 0x471663c seconds.
- REPORT_CRIME 0x1d1f520 goes through 0x12cc6b0 and 0x12bd3a0 (not ported).

The port's `WantedHost` stands for every callee of 0x12c8eb0, 0x12c89f0 and 0x12cb8e0 that is not ported: the
side effects outside CWanted (audio, speech, ped resets, the network), the REQUEST_NOOSE scan, 0x12cb770,
the vehicle's velocity and +0x97c, the attached position 0x163d700, 0xd3ff30, the search area (0x12ec670, 0x12c98a0, pool 0x471b0b8), the reference assignment
0x33e90, the stats (0x20e9610, 0x1c3a430, 0x1ea5610, 0x1c3b070, 0x1c3b090, 0x1c3aaa0), the per-frame parts,
0x1a16da0/0x1a16cd0 (+0x3f8), 0x1a0fac0, 0x12cb100, the crime event 0x1b20bc0, the scanner 0x997900 and the
witness dispatch 0x12d32b0. The 400.0 static at 0x4716688 (the squared radius around
the last seen position) is a thread-safe static; its guard is read through gs:[0x58].

`tse_wanted_oracle` patches those callees in the mapped dump to stubs that log their arguments and draw results
and state changes from a generator seeded identically on the port side, then compares the whole object, the call
log, the vehicle mark and the rand() state. 993,925 calls (595,845 updates in single frames and sequences of up to
60, 199,480 direct level-from-points, 198,600 direct reports with and without a fake cop), 0 mismatches; 60 of
60 mutations of the port caught. With the crime pipeline (fake crime info tables of 0 to 64 entries, mostly real
hashes; witness records; the deferred level; the grace time; boundary levels) and the six other entries run
from random objects: 998,074 calls (373,840 updates, 125,237 level from points, 125,047 spotted, 124,829 set,
62,363 raise, 124,881 report, 61,877 witnesses), 0 mismatches, with 133,088 crimes recorded, 377 witness
dispatches, 98,400 delayed sets and 36,812 records freed; 49 of 51 further mutations caught, the two others
equivalent (graceUntilMs == 0 with an unsigned compare, and a nested reason the outer set overwrites; the same
argument changed to 5 is caught).

`tse_wanted_replay` replays the six entries where the game entered them outside each other on recordings made
with `gta-re/hook/specs/wanted.spec`, with the witness records in a copy and every unported callee answered from
its recorded call (object and, for 0x12ca870, the witness records before must match).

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
