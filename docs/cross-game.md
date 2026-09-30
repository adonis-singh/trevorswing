# Cross-game interactions

One rule (GOAL.md step 6): when MSM2 traversal touches something from GTA, GTA reacts the way GTA natively
would. The traversal never simulates a GTA object itself; it hands the contact to a GTA mechanism (physics,
attachment, AI event) and GTA does the rest.

How the traversal ped looks to GTA: while traversal mode is active the player ped is not ragdoll-capable
(`SET_PED_CAN_RAGDOLL` false) and its velocity is set every frame (`SET_ENTITY_VELOCITY`), so GTA's physics
still resolves its collisions (`gta/NOTES.md` "Driving the ped"). All checks use that exact state through the
host adapter (`swing_enter` / `swing_drop`), script `gta/harness/demo_crossgame.py [case ...]`, run with
`gta/harness/session.py --owner gta demo_crossgame.py`. Sessions are under `data/gta/sessions/` (gitignored);
each has `crossgame.log` (the numbers below), per-frame CSVs and the screenshots named in the table.

Measured with the stand-in traversal (`msm2host/standin.cpp`); the rules depend only on the ped state above,
not on which traversal drives it.

## Handover: GTA ped -> MSM2 Jump/Fall, never directly Swing

In MSM2 no ground state calls TransitionSwing. The hero always leaves the ground into HeroStateJump
(TransitionGroundJump) or HeroStateFall (TransitionFall). The shared airborne CheckTransitions 0x12e8950 then
starts the swing (docs/re/abilities/ground-entry.md). The mode switch hands over the same way (details in
`gta/NOTES.md` "Mode switch entry"):

| GTA ped at the RT press | MSM2 state seeded | seed |
|---|---|---|
| on foot, ground within 1.3 m below the ped origin | HeroStateJump, type 0 | position, velocity with v.y = max(v.y, 10.65 m/s) (SingleJumpConfig 2.1 m at gravity 27), facing |
| on foot, airborne (falling, jumping, dropped) | HeroStateFall, GTA's fall task cleared | position, GTA velocity, facing; the state's clock starts when GTA's ped left the ground |
| skydiving (parachute free fall) | HeroStateFall, GTA's skydive task cleared | as above |

While GTA's ped falls with the mod enabled, its ragdoll is held off until 0.1 s of fall before GTA's own
pre-impact ragdoll height (h = 4.86 m + 0.093 s x fall speed, measured). The press therefore always finds GTA's
animated fall pose, and the pose stays ragdoll-free through the handover. GTA's impact ragdoll and landing are
unchanged. At entry from the air the host clears GTA's fall task, which otherwise keeps moving the ped after a
refused early ragdoll (gta/NOTES.md "Free fall into swing").

From there the ported `AirCheckTransitions` / `FallCheckTransitions` run every frame on the host's `JumpLocal`
and `TransitionManager`. Their swing step calls the ported `TransitionSwing`, so the swing starts only once
MSM2's own gates pass: settled 0.2 s, RT held 0.05 s, at least 0.5 m above the ground, an attach point, and the
rising-speed limit. Their landing step hands the ped back to GTA. Swing releases and reswings go through the same
check. For the rules below this means:

- Any contact between the RT press and the swing start happens in the MSM2 Jump or Fall state. The traversal ped
  state GTA sees is the same (no ragdoll, velocity set per frame), so every rule applies unchanged.
- A contact test that starts airborne now runs in MSM2 Fall at gravity 27 instead of the old stand-in's 9.81.
  The contact flights in `demo_crossgame.py` therefore enter with +4 m/s vertical speed, so the traversal ped
  reaches the target at about the old height instead of landing first.

## Rule table

| Contact | GTA reaction | Mechanism | Status | Evidence |
|---|---|---|---|---|
| Swing into a vehicle | vehicle gets the momentum the ped lost, GTA vehicle physics moves it | host: `APPLY_FORCE_TO_ENTITY` impulse (`msm2host/crossgame.cpp`); GTA alone does not move it | calibrated against GTA's ragdoll impact: peak rocking speed 0.68-1.20 m/s against 0.73-1.02, displacement 0.028-0.045 m against 0.014-0.030 (table below) | `cal11-20261001-002646/impulse_cal.json`, `cross11-20261001-003018/cross_car_impact.png`, `cross_car_native_impact.png` |
| Land on a car roof | grounded handback; GTA's ped stands on / slides off the car | GTA ped physics | verified | `cross4-20260930-204505/cross_car.csv` frames 3140-3160 |
| Land on a moving truck | ped rides the truck on GTA physics after the grounded handback | GTA ped physics (no host code) | verified | `cross3-20260930-204121/cross_truck_ride_25.png`, `cross_truck_native_ride_25.png` |
| Zip to a helicopter | heli keeps flying on GTA heli physics and AI with the ped attached; detach hands back to traversal with the heli's velocity | `ATTACH_ENTITY_TO_ENTITY` / `DETACH_ENTITY` | verified | `host2-20260930-203427/cross_heli_attached.png`, `cross_heli_landed.png` |
| Swing into a ped | ped ragdolls (Euphoria) and is knocked away | GTA physics + ragdoll-from-impact (no host code) | verified | `host2-20260930-203427/cross_ped_impact.png`, `cross3-*`, `cross5-*` |
| Swinging over / near peds | ambient peds stop and watch | GTA registers `EVENT_SHOCKING_SEEN_WEIRD_PED` for the traversal ped itself (no host code) | verified (watch); no film or flee, as GTA's tuning for this event sets (below) | `host2-20260930-203427/cross_shock_0.png`, `crossgame.log`, `shockingevents.ymt` |
| Crimes / police | wanted system untouched: level, dispatch and chases stay GTA's | host calls no wanted natives | verified | `host2-20260930-203427/cross_wanted.png` |

## Measurements

**Vehicle, native behaviour** (`host2-20260930-203427`, `cross3-20260930-204121`, `cross4-20260930-204505`).
The traversal ped flying into a parked Sultan at 20 m/s stops (player speed 20 -> 0.2 m/s within 0.2 s,
`IS_ENTITY_TOUCHING_ENTITY` true) but the car stays at rest (moved 0.000 m, peak speed 0.014 m/s): GTA's
collision stops the velocity-driven ped without passing momentum to the vehicle. Reference with a plain GTA
ped, ragdolled and thrown the same way (`car_native`): the vehicle rocks (Sultan peak 0.76 m/s, moved 0.002 m).
Hence the host rule (`msm2host/crossgame.cpp`): on the first frame the ped loses 1 m/s or more to a collision,
J = 80 kg x (velocity set last frame . lost direction), the ped's momentum into the obstacle. If the ped touches a
vehicle or is within 0.6 m of its box, gain x J goes to it as a GTA physics impulse, split over that frame and
the next, at the ped's position in the vehicle frame times the lever. One impulse per contact episode. In `cross4` the Sultan impact came after a grounded
handback (the stand-in's ground probe found the roof one frame before contact, see the roof row), so the
vehicle test uses a Mule box truck hit 1.8 m above the road, where the impact happens in traversal mode
(`cross7` frame 3169: 20 -> 0.8 m/s, traversal still active).

With the defaults, `demo_crossgame.py car` (cross11, 0.1 s samples): Mule peak 0.53 and 0.27 m/s, moved 0.016
and 0.013 m; `car_native` 0.50 m/s, 0.014 m.

Calibration (`gta/harness/impulse_cal.py`, sessions cal1-cal11, cross11). Reference: a plain GTA ped, ragdolled and
thrown at 20 m/s into a parked Mule 1.8 m above the road. Rule: the traversal ped flown into the same Mule the
same way. The Mule is traced every frame for 90 frames. Metrics: peak linear and angular speed, final and
maximum displacement, frames above half the peak speed. Score: the sum of |log ratio| to the native mean plus
the width error.

| | peak m/s | peak rad/s | final disp. m | max disp. m | frames above half | runs |
|---|---|---|---|---|---|---|
| GTA ragdoll reference | 0.73-1.02 (mean 0.93) | 0.17-0.21 | 0.014-0.030 | 0.068-0.086 | 3-4 | 15 (cal5-cal11) |
| traversal, no rule | 0.014 (Sultan) | | 0.000 | | | host2 |
| rule, gain 9, lever 0.5 (default) | 0.68-1.20 (mean 0.88) | 0.18-0.27 | 0.028-0.045 | 0.065-0.11 | 3-5 | 5 (cal11, cross11) |

How the rule got there:
- J summed until GTA reported the touch clustered at 680 and 1080 kg m/s for the same flight, because the touch
  comes one or two frames after the stop starts (cal1, cal2). J from the approach momentum on the first loss
  frame is 1037-1111 (cal5 on).
- The same impulse at the same point moved the Mule in two regimes, about 0.19 and 0.08 m/s per unit of gain
  (cal6, cal7). GTA applies about a third of impulses at exactly half: a Mule in free fall got 2.5 instead of
  5 m/s in 7 of 20 trials with time-warp scaling and 8 of 20 without (halve1, `impulse_halving.py`). Which runs
  are halved follows the frame phase of the flight (visible in J's vertical part) and flips when the impulse
  moves one frame later (cal8, cal9). ACTIVATE_PHYSICS on the vehicle changed nothing. GTA exposes no vehicle mass
  to set the velocity instead. Splitting the impulse over two frames raises the low/high ratio from 0.45 to about
  0.6 (cal10). The remaining
  spread, about +-25% around the mean, is the rule's run-to-run variation. The native reference varies by 9%
  (standard deviation over 15 runs).
- At lever 1 the gain that matches the peak speed overshoots angular speed and displacement (cal10, gain 8:
  0.31-0.41 rad/s). Half the lever arm brings them within the native range on average (cal11).
- A counter-impulse (`back`, `delay`) did not improve the score in any grid (cal1-cal5).

**Truck** (`host-20260930-201444`, `host2-20260930-203427`, `cross3-20260930-204121`). Flatbed driven by a
trucker AI, traversal ped dropped 4 m above the bed with the truck's velocity, falls in traversal mode,
grounded handback on the bed. Truck at 4.6 m/s: on the bed 30/30 samples over 6 s. Truck at 12-14 m/s: 30/30
in `cross3` (ped speed follows the truck, 11.9-15.9 m/s, no ragdoll); in `host2` the ped ragdolled on landing
and fell off. Native control (`truck_native`: traversal cancelled right after the drop, ped velocity set to the
truck's, GTA handles the fall): 28/30 (first two samples still in the air), no ragdoll.

**Helicopter** (`host-20260930-201444`, `host2-20260930-203427`). Maverick with a pilot on
`TASK_HELI_MISSION`; traversal ped attached to the skid (0.8, 0, -2.2) with `ATTACH_ENTITY_TO_ENTITY`:
attached 20/20 samples, heli flew 34.9-36.4 m in 4 s and climbed 82 -> 107 m. `DETACH_ENTITY` then
`swing_enter` with the heli's velocity: traversal falls, grounded handback on the street.

**Ped** (`host2`, `cross3`, `cross5`). Traversal ped at 15 m/s into a standing `a_m_y_business_01`: touch
reported, target ragdolls (`IS_PED_RAGDOLL` 3-6 samples of 0.1 s), moved 1.9-4.1 m at up to 6.3-7.7 m/s; the
traversal ped stops (15 -> 0 m/s). GTA does this by itself.

**Shocking events** (`host2-20260930-203427`). During a traversal leap GTA itself registers
`EVENT_SHOCKING_SEEN_WEIRD_PED` (eEventType 119) around the ped; the only shocking type in a 60 m sphere
(`IS_SHOCKING_EVENT_IN_SPHERE` over types 76-123). Ambient peds within 40 m: 3 in `TASK_SHOCKING_EVENT_WATCH`.
Adding `ADD_SHOCKING_EVENT_FOR_ENTITY` for the ped with PARACHUTER_OVERHEAD (93), SEEN_WEIRD_PED (119),
SEEN_WEIRD_PED_APPROACHING (120) or RUNNING_PED (108) did not change the reactions (3, 0, 3, 3 watching), so the
host adds none. Script-spawned peds showed no reaction in any run. No filming (`TASK_SHOCKING_NICE_CAR_PICTURE`,
phone tasks) or fleeing observed; that is GTA's own response to this event type.

GTA's tuning for the event (`update.rpf/x64/data/tune/shockingevents.ymt`, converted with
`gta/harness/psoxml`; names are joaat of `CEventShocking<Name>`) confirms it. For `CEventShockingWeirdPed`:
visual reaction range 4 m, watch 1-2 s, ChanceOfFilmingEventOnPhoneIfWatching 0, PedFearImpact 0.25,
SMALL_REACTION. `WeirdPedApproaching` is the same with 5 m, 2-4 s, fear 0.5. GTA gives phone filming to other
events: `ParachuterOverhead` (film chance 0.6, 45 m), `CarCrash`, and so on. A swinging Trevor raises only the
weird-ped event, so watching without filming or fleeing is GTA's own reaction, and the host adds no events.

**Wanted** (`host-20260930-201444`, `host2-20260930-203427`). Wanted level 2 set, traversal swing: level
still 2 right after and 8 s later. The host has no wanted-level code.
