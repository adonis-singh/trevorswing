# claude-worldbugs: water, falls through the world, hosted loops (2026-10-06)

## Water (commit "Water for the host", cb1a62166 after the rebase on f37abc4ab)

The previous agent's commit (959929694) had no GTA check and no log: its scratch (data/scratch/claude-worldbugs) has
tse_game runs only (sea1: "the hero entered water (swim)", f124: the LS river bed's 2 cm crack read as "below all
geometry" before the 0.25 m sweep). Rebased on main (conflict in ported.cpp: `o.wings` and the below-all check, both
kept).

GTA check (gta5b, wb1-20261006-131154 and wb2-20261006-131811, data/scratch/claude-worldbugs/worldbugs_check.py, play 1):
an RT press in the air enters the hosted fall; the CSV host state and IS_ENTITY_IN_WATER / IS_PED_SWIMMING polled.

| test | start | hosted | handed to GTA at | in water |
|---|---|---|---|---|
| sea_lsia (sea west of LSIA) | -1816,-2540 z 60 | fall | z 0.9 (sea 0) | yes, swimming |
| alamo_fall (Alamo Sea) | 1300,4000 z 130 | fall | z 30.5 (water 30) | yes |
| alamo_swing (travel pad) | 1500,3900 z 70 | fall | z 30.5 | yes |
| zancudo_fall (Zancudo river) | -1450,2300 z 110 | fall | z 13.7 (river 13.4) | yes |
| ls_riverbed_fall (the 2 cm crack) | 835.2,-548.6 z 140 | fall, jump_land_idle, idle | stands on the bed z 58.4 | no water there |

No hosted row under the water surface in any of them (before: sea-bed walking at z -18.8 to -280 in wm-hang3).

Two fatal_handbacks, both real holes in the host's collision, not false alarms of the below-all check: after GTA's story
scripts moved Trevor (clock 12:00 -> 7:00 and a 440 m / 1.3 km jump: switch scenes) to 360.8,-583.4 and -449.8,-341.4,
the travel pad's A started a pivot_dismount and a jump over a metro / underpass opening; the host world has no
surface under 355.0,-592.3 (metro_topen_step.ybn ends there; the tunnel below is GTA interior collision, which
cache_host_world does not hold) and -447.1,-343.5. Before this commit both were endless hosted falls; now GTA takes
the ped. Interiors (MLO collision) in the host world: not done, reported.
