# claude-landing

Peter Fall→Swing→release→landing, reference dev/peter_fall_answer_1004 (rec 6484fac6), host run
phase1-fall-gravity-20261005-003511 (main fc192fe96), report
data/scratch/msm2-harness/delivery-fall/answer-reference/gravity-comparison/report.json. Work offline; outputs in
data/scratch/claude-landing/.

## 2026-10-05 clip 173, hand-back 556/557, late tail 805, Lean 239 / Swing_Time 412

**Clip 173 (fall_cycle vs fall_land): geometry, not a port/host defect.** Native requests layer-0 fall_land
(0xf7d9c7f9) at 173, the host graph at 175 (class channel, 2 rows: within RUN) and the GTA clip at 176 (anim_clip is
logged a row after graph_class at every change: 165/166, 175/176, 186/187), so the clip channel reaches 3 rows.
FallVf29 (port/state/fall_proc.cpp) requests the landing anim when `lim = timeToLand <= f4bc - f4b8` (the fall_land
event 0xa2db0e32 = 0.433333 s, f4b8 0, f4c8 -1, TmLandCheck false at 7 m/s horizontal, clampTime 1000, normal.y
> 0.3). timeToLand is the Fall batch A landing predictor (FallUpdateA → PredictLanding → PredictTrajectory
0x1455380, segment sphere casts r 0.3, flags 1; host HostPredict over World::sweep). The standalone replay of the
same run (tse_game argv of answers_peter_fall_landing, frames.csv byte-identical) under gdb at FallVf29 entry
(ttl/fallvf29.json, 113 calls): host timeToLand 0.4797 (172), 0.4630 (173), 0.4462 (174), 0.4298 (175 ≤ T →
request). Landing point MSM2 (280.961, 69.150, 56.58) every frame; recomputed from the host feet and vel.y to 1e-4.
The surface is hw1_rd_0.ybn CONCRETE at GTA z 69.152, normal z .996 (ttl/land-witness.cpp, the same
CollisionWorld::capsule probe as GtaWorld). Native is falling identically (vy -17.3751/-17.8756 vs host
-17.3752/-17.8757); a request at 173 and not 172 needs a surface at MSM2 y [80.523, 81.033), i.e. 12.68..13.19 m
below Peter's perch (93.7106); the GTA surface is 14.11 m below Trevor's roof (83.2635). The Manhattan landing
surface under the arc is 0.93..1.44 m higher (relative) than LS's road; the spot's own note already records a 1.21 m
mean height difference. Native timeToLand itself is not in the recording (no Fall processor / predictor hook in
answer-reference.spec); the bound above is derived from the recorded request row and position/velocity.
Split input: first geometry-driven divergence 173 = Fall batch A PredictTrajectory segment cast, host object
hw1_rd_0.ybn (static map, CONCRETE). (claude-camera's camera obstruction 168/169 is earlier.)

**Hand-back 556/557: geometry after the attach, not premature.** Host: Fall from 485 (release 414 vs native 412),
mover contact on hw1_16_0.ybn CONCRETE at GTA z 67.21 at row 555 (headless; GTA log 556), ported
FallCheckTransitions → FallLanding requests the landing state and the host hands back (GOAL Mode switch), as native
leaves Fall for HeroStateJumpLand at its own landing (610, y 22.51, 71.2 m below the perch; host lands 16.05 m below
its roof). Position diverges from 199, after the attach at 186 chose a different point (rope 43.4 vs 48.1 m).

**Late tail 805.** The second hand-back (GTA-controlled Trevor re-entered wall_crawl at 759, fall 803, hand-back 805)
was recorded only 1.667 s: sbs_host run logged a fixed 30 frames after the script (rows 874..905), and the checks
(script_checks → feelcheck.checks over the shown window) plus msm2-harness's scratch collector (range(count))
dropped those 32 rows (reported 1.134 s). The collector's original StopIteration stays in
answer-reference/gravity-audit.log. Fix: sbs_host run keeps logging until the last hand-back has LANDING_S of rows
(live log, complete lines only); script_checks appends the logged rows after the window. 003511 re-checked offline
(003511-checks-with-tail.json): all checks unchanged except the 805 window now spans 1.667 s, still short
(needs a GTA run with the change); 805..905 no fall/ragdoll, on foot, root up ≥ .68.

**Lean 239 / Swing_Time 412: after the attach (186), follow from it.** Lean departs from 188 (0.471/0.477, growing to
0.316/0.367 at 240) with rope 48.06 vs 43.41 m and |dv| 2-7 m/s; Swing_Time starts 0.349/0.329 at 188 and first
exceeds 0.03 at 412, where native releases (412) and the host two rows later (414). Not investigated as defects
(post-attach-vars.txt).
