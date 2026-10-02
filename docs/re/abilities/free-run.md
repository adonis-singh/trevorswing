# Free run: rooftop mounts (HeroFreeRunTargeting, TransitionFreeRun, the mount)

At the end of a swing or in a fall, the air checks call TransitionFreeRun (HTM +0x308, 0x1112f90), which takes
the result of the hero's `Hero::HeroFreeRunTargeting` component and calls the mount (HTM +0x300, 0x1113130).
The mount requests `HeroStateSprintMountToVault` or `HeroStateSprintMount`. TransitionLedgeGrab (+0x2b0,
0x1110150) also calls the mount, with target data it builds itself.

Port: `port/state/mount.cpp` (msm2/state_mount.h), oracle `state_mount_oracle`; the hunter in `port/freerun/`
(msm2/freerun.h), recorded replay `freerun_replay` (below).

## HeroFreeRunTargeting

`Hero::HeroFreeRunTargeting`, vtable 0x542aea0 (10 vfuncs), 0x6328 bytes, at hero cache +0x240. The system
registration 0x11db80 sets four batch callbacks:

| Phase | Function | Work |
|---|---|---|
| inputs | 0x109c800 | 0x109d230, then up to 0x80 LedgePath entries (0x44 bytes each) from 0xfa1840([+0x48]+0x270, 8, &count) into +0x124 |
| search | 0x109c4f0 | 0x10a4ca0(c, dt * [c+0x18]) |
| sweeps | 0x109c570 | 0x10a3150 for the target list (+0x5d18, +0x5e58, count +0x5ee8, origin +0x84), and with +0x5b71 for the next list (+0x5eec, +0x602c, count +0x60c8, origin +0x5b40); then +0x6322 = 1 |
| results | 0x109c640 | +0x6323 = 0x14543b0(actor); counters +0x6320 / +0x6321 / +0x631c; with +0x6324 the perch entity's LedgePath flag 0xb into +0x6325 and its handle into +0x50; 0x109ff00; with global 0xb220980 0x10a06c0 and, with +0x6121, 0x28a8970(+0x60e0) |

Inputs (0x109d230): +0x54..+0x93 the actor matrix (`[c+0x10]`, identity .data 0xa019980 when null); +0xec the
stick direction in world space (StickWorldDirection, from +0x110 magnitude 0.01 on, else the actor forward
+0x74; StickWorldDirection args realign 1, window 0.02, dead zone 0, move x/y, snap 1); with +0x118..+0x120
nonzero (ucomiss / jne: NaN reads as zero), that point replaces the position +0x84 and +0x90 = 1; +0x94..+0xd0 the camera basis
([cache+0x108] vf+0x78) with +0xd4 its flattened forward and +0xe0 the perpendicular; +0xf8 the mover velocity
([cache+0xf8] vf+0x80) and +0x104 its XZ direction (from 0.1 m/s, else +0xd4); +0x114 = [cache+0xb8]+0x7c4 bit 8.

Config (0x10a06c0): HeroTraversalConfig 0x107da50([cache+0x80]), or the FreeRunConfigOverrideVolume
(0xb1f7c20) the hero is in ([cache+0x2f8], 0x33ddbe0); the free-run block is +0x30, or +0x158 while
+0x6323 is set (`hero_freerunconfig` / `hero_freerunconfig_basemiles`).

Search (0x10a4ca0): ledge query 0xfa2970 / 0xfa3250 from +0x84 along +0xec; candidates 0x10a00d0 into +0x2328
(0x58 each, count +0x3f28, at most 0x40), 0x10a3a50 scores into +0x3928, 0x10a0380, a second list +0x3f2c /
+0x5b2c scored into +0x552c; without +0x6324 the candidates in order through 0x10a59f0 until one fits (copied to
+0x5c24..+0x5c74, +0x5c64 = 0x101), then 0x10a2590; then 0x109ec40, the target list 0x109d730 (+0x5d18, 4 entries
of 0x50, count +0x5ee8), 0x109ddd0; with +0x6324 a perch check on the first target (+0x5d28.. within 2.5 m along
+0xec and 0.37 m above +0x88 for all targets) sets +0x5d64, +0x61f4, +0x61f0 and calls 0x10a1a90; with +0x5b71
the next list from the result point +0x5b40 (0x109d730 into +0x5eec, count +0x60c8).

Segment query (port/ledge/query.cpp, tests/ledge/query_oracle.cpp). The query is 0x84 bytes: +0x00 the entry,
+0x08 the LedgePath component, +0x10 the curve transform, +0x18 origin, +0x24 dir, +0x30 / +0x3c the flat
origin and XZ-normalized dir, +0x48 / +0x54 the ends 250 m along, +0x60 the flat perpendicular, +0x6c..+0x7c
the limits (along max / min, dy max / min, lateral), +0x80 bit 0 flat. 0xfa2970 sets dir (0, 0, 1), along max
and dy max / min to 1e30 and along min to 0, and leaves +0x7c unwritten. 0xfa33f0 keeps the previous binding
when 0x34d2d20 does not resolve the handle. 0xfa2d70: segments shorter than 0.001 give their middle (s 0.5);
otherwise, in flat mode, s starts as the segment length (0x30d4880 leaves it for parallel flat segments) and is
clamped to [0.001, 0.999]. It is then blended with the 3D parameter by LinearStep(|dot of the XZ directions|,
0x99c9a88, 0x99c9a8c). When the 3D 0x30d4880 fails (|den| or |e| below 1e-4: a line within about 1e-4 of
parallel to the segment), the point is uninitialised stack and the parameter is the low 32 bits of the
caller's `s` pointer read as a float (the function passes its own argument slot as the output). The port uses
0 for both. The stick direction is unit length and the rounding of `a*e - b*b` keeps |den| above 1e-4 for
almost all near-parallel lines; the oracle skips those lines (3% of its cases, all built to be parallel).
0xfa2a90 walks npts - 1 segments (npts when looping), stops at max, skips segments shorter than 0.001 unless
the path has one segment, keeps |lateral| <= limit, dy and along within their limits (NaN fails), and writes
the entry with t = 0x3108c00 at the point's arc length, refreshed through 0xfaa060.

Candidates (0x10a00d0, port/freerun/search.cpp): per listed path, bind (0xfa33f0), skip without a LedgePath
component or with its +0x78 bit 12, test the bounding sphere of [[component+0x10]] (centre +0x40 through the
matrix, radius +0x4c times the largest |scale| +0x70; centre (0, -1048576, 0) without a transform) against
along min, lateral and |dy min| with 0.1 m margins, then 0xfa2a90 into the rest of the output; at most 0x40;
sorted by along with the engine qsort 0x3080580 (BSD qsort 0x307f6a0, port/math/qsort.cpp), comparator
0x10a30f0. Candidate +0x44 is the LedgePath component's own handle (component +0x1c).

Scores (0x10a3a50, 0x18 each, `CandidateScore` in msm2/freerun.h): the markup component (ClassInfo 0xb1f0c00)
of each candidate's entity (+0x1c, +0x133); the LedgePath component's path flags (0xf9b220 = bit of +0x78) and
kind +0x87; the side test from the hero position; two-point paths under 0.3 m (0x310dc40 points 0 and 1
through the matrix as 0x795640 sums them: the decompile drops the parentheses of `(a + b) + (c + d)`); pairs
of candidates within 0.5 m (XZ), 0.2 m (Y), facing within 25 degrees of opposite (dot <= -0.9) get 0x40.

Directed candidates (0x10a0380, the second list +0x3f2c, count +0x5b2c): with a target handle +0x6308 (0x28a8970,
position 0x378800) the line runs from the hero toward it in XZ and the flat direction is stored at +0x630c;
without one along +0x630c (nothing while all three are zero or NaN). Limits from the config: lateral +0xbc + 1,
dy +-(+0xc8 + 1), along 0..(+0xc0 + 1), or the target distance + 1 while +0xc0 is negative or NaN.

Fit (0x10a59f0, `FitRequest` / `FitResult` in msm2/freerun.h; callers 0x10a4ca0, 0x109d730, 0x109ddd0,
0x109ec40): returns 2 for pair-flagged scores, outside dyMin..dyMax, beyond alongMax (+2 for a perched hero on
FlagB paths), without Flag4/Flag5 unless kind 4 is allowed, or against the Ahead bytes; 1 when along < 0.05 or
below alongNear with dy < 0.42. The facing is the candidate side, or minus the flat direction on Skip paths; it
passes with |facing . dir| >= facingMin and flatDir . dir >= sideMin. The lateral reach is
lerp(reachNear, reachFar, LinearStep(flatDist, 0, reachDist)) scaled from reachOblique to 1 as |facing . dir|
goes 0.92..0.98, +0.15 on Short paths. The force argument skips the range and facing/reach rejections. FlagD
paths use the score point (t = 0) unless keepPoint, rejected behind the origin. The result carries the entity
id (0x34d2e50), the markup bytes +0x12e..+0x131 (0x29bd7b0 on the score's markup handle) and the measures.

IssueRunLaunchValidation (0x10a2590): with +0x5c65 (fit.clear), five sphere sweeps on query preset 3 without the actor: 1 m above the hero to the midpoint (at the higher of the two ends) to 1 m above the fit point (0.2, +0x5c74/+0x5c78), the same through the point above the hero (+0x5c7c/+0x5c80), and 0.66 m beyond the point down 10 m (0.05, +0x5c90); +0x5d14 says whether they went out.

SelectStepUp (0x109ec40, tail-calls 0x10a2b10): fits the first list along the stick with dy 0.42..config +0x08,
along up to config +0x0c and kind 4 allowed, into +0x5b30 (`stepUp`). A fit replaces the best one when its side
dot is 0.005 higher and it is higher by ((further 1.8 + 0.2) - further/2) high + further/2, further and high
being clamp01 of half the extra along and of 0.4 (best dy - 0.5). The angle test before it compares acosf in
radians against 28.65 and never passes. Without +0x114 it then walks on from the kept index with along + 1.5,
reachNear + 0.1 and dyMax + 0.5 for a further step at most 1.5 up and 1.75 ahead (0.66 and 0.35 when the first
step is 1.5 m or more) and in line with it (lateral under 0.25 or 0.15 across); a fit there is kept, clear only
within along + 0.5. IssueStepUpValidation (0x10a2b10), with +0x5b71: four 0.35 sweeps 1 m above the hero to
1 m above the point, through a point short of it by half the distance (clamped 0.45..1, pulling the start back
to 0.45 when closer) and through the point above the hero at the higher end (+0x5b80..+0x5b8c); a ray 10 m on
(+0x5b98); and up to 16 0.2 drop sweeps of 10 m every 0.5 m to 2.1 m then every 1 m to 6.1 m (+0x5b9c, distances
+0x5bdc, count +0x5c1c); +0x5c20 says whether they went out.

The target list 0x109d730 keeps a fit only when two scans of the candidates before it pass. ClearOfLedgesBeyond
(0x10a5640) fails on a ledge 3.1 m or more along the stick, within 0.5 m of the hero-target line, with the Ahead
score and within 1.5 m in height of the hero and of that line, unless it is over 20 degrees lower than the target
seen from the hero and 0.5 m below the hero; the first such ledge without Ahead passes. A failure writes the
ledge's along to target +0x30 and clears +0x41. ClearOfLedgesAbove (0x10a6070) fails on a ledge 0.1 m or more
ahead, within 0.15 m of the line and 0.25 m or more above the target, when it is over 0.6 m above the hero or
higher above the target than 0.25 + 1.75 LinearStep(distance past it, 1, 6).

InsertTarget (0x10a12e0) ranks the kept fits into the 4-entry list with a 16-byte rank each (priority, distance
scale, flat distance, FlagB). The priority is (1 + max(velDir . flatDir, 0) / 2) * 2/3: its stick-angle term
clamps (angle - 5) * 0.025 with the angle in radians and is always 0. The distance scale follows config
+0xe8..+0x100: 0 at half of +0xec rising to +0xf0 at +0xec, to 1 at +0xe8, to +0xf8 at +0xf4, to +0x100 at +0xfc.
The fit goes before the first entry it beats and the last entry falls off; see `InsertTarget` in msm2/freerun.h
for the comparison. It writes the priority into the target at +0x2c.

MarkupTarget (0x10a0a70) makes a one-entry list from a markup component (0xb1f0c00): of the given entity, else of
the tracker's target (0xf2fde0 on [cache+0x250]), else of the kept fit's entity while +0x41 is set. Of the
markup's linked entities (0xf0f1e0 / 0xf0f150), the one whose flat direction from the hero is nearest the stick
wins, within 90 degrees unless markup +0x131 is set. A link with a LedgePath (0xb1f8b70) on a kind 4 path object
is placed at its curve middle (t 0.5, through the object's matrix), any other at its position (t 0). The target
faces the ledge direction (LedgeRef_Build at t), turned around (and +0x3c set) when that points away from the
hero; markup bytes are {+0x12e == 0, +0x12f, +0x130, +0x131}. Oracle: freerun_targets_oracle.

TargetList (0x109d730, args h, config, origin, dir, list, count) returns the markup target when there is one.
Otherwise it zeroes the 4-entry list and fits the candidates in order with the request {alongNear 1, alongMax
config +0x10, dy config +0x14..+0x18, facing 0.4, side 0, reach config +0x58..+0x64 (+0x70..+0x7c from the
second free run on, +0x631c >= 2), kind 4 allowed, both tests}. It stops at the first candidate beyond alongMax
(+4 for FlagB paths when the perch path has flag 0xb, +0x6325), and skips the kept fit and step-up candidates
while they are clear unless perched. A fit within 1.5 m (flat) that is level (dy in (-0.25, 0.42)), two-sided,
reversed and not Ahead stays out of the list. Under 0.42 m up, a fit also needs a flat distance of at least 0.5
and 3 - 2 Clamp01((dy + 4) / 3.5). Fits that pass both ledge scans go to InsertTarget. A fit that stays out
lends its markup's first link id when markup +0x131 is set (up to 8), and later candidates with that entity id
are fitted with force. If the list stays empty, the markup target of the last too-close or lending candidate
replaces it. The FlagB +4 is added to and then subtracted from the request, so its rounding carries over.

The directed search serves the melee vault: 0x10a1ed0 is IssueMeleeVaultTargetValidation by its query name.
SelectMeleeVault (0x109ddd0) clears the target's found/clear and +0x62f8..+0x6307. With the entity of
directedTarget (+0x6308), it heads flat toward that entity's position with alongMax = max(flat distance - 0.35, 0),
capped by config +0xc0 when that is positive, and keeps only fits within config +0xcc of the entity (when
positive). Without the entity it heads along directedDir with alongMax config +0xd0. When every component is 0 or
NaN (ucomiss + je), it returns before the validation and before clearing the request. The fit request is {dy
0.42..config +0xc8, reach config +0xb8..+0xc4, facing and side 0, kind 4 allowed, both tests}. It runs over the
second list (cand2 / score2) without markup, up to the first candidate whose along is beyond alongMax. The fit
with the best sideDot (by more than 0.005) is copied to +0x61f8 with found/clear set. The bytes Fit leaves
unwritten come from the original's stack. It then records directedTarget and the direction in +0x62f8 / +0x62fc,
clears the request and calls the validation. The validation writes the frame counter 0xc10e6f4 to +0x6318. With
+0x6239 set, it issues the step-up validation's four sweeps toward the target. If +0x62f8 resolves to an entity,
two 0.2 sweeps go from the target to 1.2 m above the entity (at least the target's height) and down. Then come a
10 m ray and up to 16 drop sweeps (+0x6270, distances +0x62b0, count +0x62f0) along Normalize(dx, 0, dz),
including its y. The loop's EntityHandle_Resolve result is unused and is not ported.

IssueDismountClearableTests (0x10a1a90, by its query name; preset 3 with the actor filters, no mask) starts 1 m
above the first target (+0x5d28). It sends a 0.4 sweep 10 m along the stick (+0x61d4), then six 8 m rays straight
down (flag 0, +0x61d8..+0x61ec) from 1, 2, .. 6 m along it, each step added to the previous ray's ends.

The search phase 0x10a4ca0 (Search) gets the config from 0x10a06c0. Its query box runs along the stick from the
hero (+0x84, +0xec): along -2..searchAlong + 1, dy +-(searchDy + 1), lateral searchLateral + 1 (searchLateral2
from the second free run, runCount > 1), flat. Candidates fill cand (max 64) and are scored, then the directed
candidates are found and scored. It then clears fit found/clear (+0x5c64). Unless perched, the run-launch fit runs
over cand: {alongNear -0.5, alongMax config +0x20 (+0x24 while pointOverride is nonzero; NaN reads as zero), dy
-0.25..0.42, facing 0.05, side 0, reach config +0x40..+0x4c, Ahead allowed, both tests, keep point}. It stops at
the first candidate beyond alongMax. A fit without Ahead or TwoSided ends the loop; otherwise it is copied to
+0x5c24 with found/clear. It ends there unless the candidate's along is at most 0 (so a later fit can replace one
at or behind the hero). Then comes IssueRunLaunchValidation. The result buffer reuses the query's stack, so the
fit's unwritten bytes in the copy are query bytes; nothing reads them. SelectStepUp, the target list from the
hero (+0x5d18, count +0x5ee8) and SelectMeleeVault follow. The dismount tests reset +0x61f4/+0x61f5 and
+0x61f0 = -1. They go out when perched, with targets, and the first target without markup +0x131 is within 2.5
along the stick and at most 0.36999997 above the hero. Every other target must be within max(along0, 2.5) and,
when it is, at most 0.36999997 above the first. Then the first target's +0x4c, +0x61f4 = 1 and +0x61f0 = the
furthest along are set, and IssueDismountClearableTests runs. Last, the second target list (+0x5eec, count
+0x60c8, zeroed first) starts from the step-up target's point (+0x60bc) while stepUp.clear.

The sweeps phase 0x109c570 (SweepsPhase) checks compFlags like the others. It calls PostProcessChainTarget 0x10a3150
(by its query name; preset 3 with the actor filters) for the targets from the hero (+0x5d18, results +0x5e58, 0x24
each). While stepUp.clear it does the same for the targets from the step-up point (+0x5eec, +0x602c, origin
+0x5b40), then sets +0x6322. Per target: a target that is not clear, or whose entity the markup of the tracker's
target links (0xf0f250), gets issued 0. The link test reads the entity from +0x5d18 for both lists. Otherwise the
reach is 0.25 for TwoSided targets. Else it is half the along gap from the target's candidate to the next candidate
of the same LedgePath component in cand (10 when there is none), clamped to 0.25..1. The 0.2 sweeps run from
1 m above the origin to 1 m above the target, and from there on by the reach along the flat direction. Then they go
from above the origin up to the lift height and across to above the target. When the target is higher, the lift is
min(rise, 1.5) blended toward 0.25 by clamp((flat distance - 1) * 2/3, 0, 1), and at most the rise. +0x1c gets
reach / 3. Without TwoSided, three 3 m rays go down from the lifted point above the origin, at 1, 2 and 3 thirds of
the reach toward the target (the third written as 0 + y).

The decompile prints `comiss a, b; ja skip` and `jae skip` as `if (a <= b)` and `if (a < b)`, which inverts the
NaN case: the original lets NaN through these tests. The candidate lateral and dy tests, the 0.3 m test and all
four pair tests are of this kind; the oracles feed NaN, infinity and -0 to catch it.

The results phase 0x109c640 (ResultsPhase, port/freerun/results.cpp) checks compFlags, sets indoor (+0x6323 =
0x14543b0(actor), which also picks the config block in 0x10a06c0), resets runCount (+0x631c) when +0x6320 is set
and +0x6321 clear or counts one when both are set, clears both, clears perchFlagB and perchHandle and, while
perched, fills them from the actor's LedgeRef component (0xb215be0): its handle +0x7c resolved, that entity's
LedgePath component flag 0xb and link id. Then Results 0x109ff00. Its debug draw (.data 0xb220980) is left out.

Results 0x109ff00 reads each validation's results once: every block starts by clearing its issued flag, so the
getters can call it again. Collision results come from Coll_GetResult 0x2beea10(&handle), which sets the handle to
0xffff on every path (0x2bf3110), positions from CollResult_HitPosition 0x2bf1a40(result, 0).
- Chains (0x109f2f0, both lists, its origin argument unused): with issued, a hit on sweep 0 while sweep 2 or 3 also
  hit clears the target. Otherwise the flat distance from the target to sweep 1's hit (10 without one) must be at
  least config +0x1c, or the target kind4; a kept target gets +0x1c..+0x27 zeroed.
- The volume target +0x60e0 (issued +0x61d0, sweeps +0x6130): blocked when sweep 0 or 1 and sweep 2 or 3 hit. Its
  writer 0x109e3f0 (from the volume list +0x60d0) has no caller in the exe, so in play it is never clear.
- Step-up (0x109fbc0): blocked the same way. While clear, the forward ray's flat hit distance (1e30 without) sets
  land[3] when over 7; land[0..2] start at 1. Each land sweep up to that distance: a miss clears land[3]; a drop
  below the target over 0.33 clears land[0] nearer than 1.6 m and land[1] nearer than 3.1 m, over 0.75 clears
  land[2] nearer than 2.1 m; over 1.5, or under 0.5 from the fourth sweep on, clears land[3].
- Run launch (+0x5d14): blocked the same way; a drop hit under 0.35 below fit.point clears it; then
  fit.nearDropoff = 0xf0c150(actor, 7, 5).
- Melee vault (0x109f510): blocked when also one of the two entity sweeps hit. While clear, markup[0..2] = 1, 0, 0,
  land[0..2] = 1, land[3] = whether meleeVaultEntity names an entity. Land sweeps up to the ray distance: a hit
  under 1 + config +0xd4 below the target and config +0xd8..+0xdc away (flat) sets land[3] and meleeVaultLanding
  (+0x6248); drops over 0.7 and 0.75 clear land[0..2] as for the step-up. Without land[3] the target loses clear.
- After the sweeps phase (0x10a44f0, swept): a clear volume target is weighed against a clear step-up target, then
  against the first clear listed target until one side loses. The one whose flat direction from the hero is nearer
  stickDir by 2 degrees or more wins, else the nearer in 3D; the loser's clear is cleared. 0x10a44f0 calls
  0x109ff00 again after each decision; by then every issued flag is clear, so those calls read nothing.
- Dismount (0x10a4320): dismount = 0, dismountClear = 1, cleared by a sweep hit or by any ray that missed or hit
  outside -0.25..3.1 below the hero (NaN fails).
The debug draws of 0x109fbc0 and 0x109f510 (.data 0xb220983, 0xb220988) are left out.

Getters, each first running 0x109ff00 (no caller references 0x10a5310, an unbatched copy of the results phase):
0x10a0920(c, withFlag42, checkDismount) the first listed target with clear and (withFlag42 or flag42 clear), null
with checkDismount when that target has markup[3] clear, dismount set and dismountClear; 0x10a1260(c, withFlag42)
the same over the step-up list; 0x10a0730 stepUp while clear; 0x10a11c0 fit while clear. TransitionFreeRun's
search 0x1114e70 (TM +0x348) uses 0x10a0920 and 0x10a11c0, the mount 0x1113130 uses 0x10a0730 and 0x10a1260.

Recorded replay (`harness/hook/specs/testset/free_run.spec`, `tests/freerun/free_run_test.cpp`): each of the four
batch phases runs from its recorded 0x6328-byte state, with every engine read served in recorded order (bound
LedgePath curves with their arc samples, component lookups, entity resolves, collision issues with their query
names and results) and the whole state compared after. The step-up loop's dropped resolve (0x109edc0) is left out
of the spec. The fit and step-up targets and the listed targets are copies of a stack FitTarget whose unwritten
bytes (+0x1c..+0x27, +0x34, +0x43, +0x48..+0x4f, and for fit and step-up also +0x2c, +0x30, +0x42) hold old stack
contents; the test masks those.

## TransitionFreeRun 0x1112f90 (HTM +0x308)

`(tm, a, dir, maxAngle, b, apex)`. Fails when .data 0x99c181c (0.04) > TM +0x7d4, without the hunter, or without
a result. alt = apex and the result point more than 0.42 above the TM position +0x710. With dir, the angle
(AngleBetween 0x31272c0) between dir and the XZ direction to the result (NormXZ_MaxZ0X) must not exceed
maxAngle. Then the mount with (result, a, b, alt). The air checks call it as (0, &forward, 0.785398, 1, apex)
(docs/re/swing-state-machine.md).

## The mount 0x1113130 (HTM +0x300)

`(tm, &target, a, b, alt)`; the target is 0x50 bytes (`MountTarget`: +0 entity handle, +4 normal, +0x10 point,
+0x28 ledge t, +0x38 id, +0x3c side flag, +0x44 ready, +0x45 needs the button, +0x46 button or alt, +0x48 no
vault, +0x49 / +0x4a copied to the request, +0x4b vault allowed). In order:

1. low = [cache+0x78] && 0x1069280 in {0, 1}. TM +0x7c0 bit 18 or +0x7c4 bit 4 fail. pressed =
   HeroButtonCache_Pressed(0xd69724b0, 0.3). Without +0x44, TM +0x802 bit 6 or alt: fail. +0x45: fail
   unpressed, else consume (unless SSM +0xe38). +0x46: consume when pressed, else fail without bit 6 or alt.
2. dir = the XZ direction to the point (m = vmaxss(vmaxss(|z|, 0), |x|), components (s*x)*k); offset =
   dir * 0.15. Unpressed and without bit 6, a point more than 2.25 above fails.
3. The markup component (ClassInfo 0xb1f0c00) of the target entity (0x28a8970, then Actor_FindComponent or
   0x29bea20 by entity +0x88). With its +0x132, dropped when the (side-flagged) normal faces along dir.
   [cache+0x1c0] without a markup and without b fails.
4. sprint = the anim tag 0x83646ce7 on [[tm+0x48]+0x50] (0x29e1050 / 0x29decf0); with option 0x59
   (0x3603cd0) instead bit 6 and (float)(now .data 0xc10e6e0 - TM +0xa0) >= 0.4.
5. With a markup: anim = +0x110 (not sprinting) else +0x108; with an anim, 0x28cd810 must accept it and the
   offset is 0; with +0xe8 == 0 dir = -normal. Without a markup but with [cache+0x1c0] and b: anim 0x49a6a98c.
   TM +0x7c4 bit 8 without a markup fails.
6. The next target: 0x10a1260(0) when the hunter result has the target's id, else 0x10a0920(0, 1); used when
   its id differs.
7. With a markup shape (+0x135, [[c+0x10]] kind 4): dir = Normalize((p.z, 0, -p.x)) of 0x429df0(shape, t),
   flipped to face dir.
8. The SprintMount request (0x131a140; ScaledAnimToLedge data 0x121c460 grown to 0x8c): handle, t, flag
   (0x12189f0), dir and offset in the ledge frame (0x121d180 / 0x121d260), +0x54 anim, +0x5c config +0x28,
   +0x60 0, +0x66 1, +0x67 1, +0x6c the next target's point, +0x84 markup, +0x85 anim set, +0x86 a, +0x87 /
   +0x88 target +0x49 / +0x4a, +0x89 b, +0x8a anim set and markup +0x139.
9. Vault when the markup has +0x136, or without a markup when not b, no next target, the point less than 1.1
   above (NaN passes), +0x4b set and +0x48 clear. The vault request (0x131dbb0, 0xa0) copies the SprintMount
   request and adds anims +0x8c / +0x90 (0xd79d4d07 / 0x7e4b5374 when low and not sprinting, else 0xb687045a /
   0x1f511a29; a markup's +0x108 / +0x10c, or +0x110 / +0x114 when set and not sprinting), +0x94 = 0x22 + a
   random variant (Xorshift128 * 0x3e9 >> 32, modulo the count), the counts from the anim graph lists
   0xb687045a (sprint) and 0x51afbda8 (0x32574a0, leading nonzero bytes) cached once in TM +0xb14 / +0xb18;
   with a markup +0x8b = its +0x138 (not sprinting), +0x9c bit 0 and +0x98 = 1 with [cache+0x1c0] (else -1).
   RequestTransition(0xb24a4e0) and, if refused, the SprintMount request (0xb24a1f0).

TransitionLedgeGrab builds the target in place and writes only +0, +4, +0x10, +0x28, +0x3c and +0x44..+0x46, so
the mount reads stack bytes at +0x38 and +0x48..+0x4b on that path.

## The free-run launch 0x1114e70 (HTM +0x348, vf105)

`(tm, forced, trackerForced, needFlagB, timed, ledge, withFlag42)`; ledge is an entity pointer. Callers:
JumpDownFromLedge (0, 0, 0, b, null, c), SprintMount's CheckTransitions for the chained mount (0, a, b, 1, ledge
entity, 0), ScaledAnimToLedge (1, 0, 0, 0, null, 0). Port `FreeRunLaunch`; it shares `state_mount_oracle`. In order:

1. TM +0x7c0 bit 18, +0x7c4 bit 4, [cache+0x1c0] or no hunter fail. t = 0x10a0920(hunter, withFlag42, 1), none
   fails. dir = Normalize 0x38a3d0 of the XZ offset from TM +0x710 to t's point; offset = t +0x1c..+0x27 (bytes
   the hunter's stack copies leave, see above).
2. The clip: the model locators 0x6c8e2082 (on LF_foot) and 0x96811de1 (on RT_foot), Anim_JointMatrix 0x2b15fe0
   times the actor matrix [[tm+0x10]] (Mat4_Mul 0x31151c0), measured along TM +0x700 from +0x710: 0xdb318ed2 when
   the right is further, else 0xf57f8c6e; with TM +0x7ff bit 0 instead 0xdb318ed2 when 0 < TM +0x7e8 (NaN too).
   These are the point launch clips. scaleRate (request +0x64) 1.
3. The tracker's markup: component 0xb1f0c00 of the entity at HeroTraversalTracker +0x50 (0xf2fde0([cache+0x250])),
   dropped when its +0x132 is set and the (flag-negated) target normal faces along dir. With it: 0xf0f250(m, t
   entity) false fails; when 0xf0f0b0(m, entity) gives an anim, that is the clip, scaleRate = +0x12d == 0 (0xf0f040),
   the lead / exit / turn clips +0x11c / +0x120 / +0x124 when the entity is +0x128 (0xf0f1f0, else 0), anim set.
4. go = trackerForced with that markup, or forced. Without go: .data 0x99c181c (0.04) > TM +0x7d4 fails; without
   go and t +0x44, TM +0x802 bit 6 is needed. t +0x45: HeroButtonCache_Pressed(jump, 0.3) is read; unpressed fails
   without go.
5. Without go and without the markup anim: t +0x3f (flagB) clear with needFlagB fails; then unless withFlag42 or
   (flagB and needFlagB): edge = 0xf0c660(actor, 1, 0.5) (drop_edge 0xf0bdd0 on the actor's DropoffHunter) and the
   run launch target 0x10a11c0; a launch target without an edge fails.
6. With the markup and its +0xe8 == 0, dir = -normal. The target entity's markup (0x28a8970) and the ledge's:
   without the tracker's markup, either one's +0x134 fails. t +0x45 consumes the jump unless SSM +0xe38. TM +0x7c4
   bit 8 without any markup fails.
7. The SprintMount request (0x131a140) as the mount's (handle, t, flag, dir and offset in the ledge frame, +0x5c
   config +0x28, +0x60 0, +0x66 1, +0x67 1) with +0x54 the clip, +0x64 scaleRate, +0x78 / +0x7c / +0x80 the
   markup clips, +0x84 any markup, +0x85 anim set, +0x86 timed, +0x8a anim set and the tracker markup's +0x139,
   no next target. RequestTransition(0xb24a1f0); on success TM +0xa98 = vmaxss(+0xa98, 0.1) unless SSM +0xe38.

## The states

HeroStateSprintMount (ClassInfo 0xb24a1f0, vtable 0x5459d58, Local driver 0x5459ed8) and
HeroStateSprintMountToVault (0xb24a4e0, vtable 0x545a100, Local 0x545a200) derive from ScaledAnimToLedge.
SprintMount overrides processor vf5 0x131a090, OnEnter vf11 0x1318650, OnExit vf13 0x1319690, vf23 0x131a080,
vf25 0x131a060, vf26 0x13198c0; its driver vf5 0x131cba0, OnEnter 0x131b150, CheckTransitions 0x131b6a0, OnExit
0x131b5c0, vf19 0x131c500, vf21 0x131cb90. ToVault overrides processor vf5 / vf11 / vf26 (0x131db00 / 0x131da30 /
0x131daf0) and driver vf5 / OnEnter / CheckTransitions (0x131dfe0 / 0x131dce0 / 0x131dd40). In the 13:06 test set
the processor OnEnter hook sees SprintMount 40 times and ToVault once (point_launch).
