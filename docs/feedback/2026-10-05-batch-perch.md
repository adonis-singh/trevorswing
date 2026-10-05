# User feedback, 2026-10-05, batch perch diagnostics (captured on main f1dcf8cf1)
Sessions: data/gta/sessions/sbs-perch-c{1,3,4,5}-20261005-*; videos rendered with --diagnostic.

## Verbatim (part 1)
corner turns perch, not accepted in its current form as I see it since trevor snaps out of his msm animation instantly, not smooth.

high swings perch had hands in the air for trevor when he was perching, same issue as before so u know it. otherwise after trevor lands and begins to roll, mid roll he jumps ahead, it feels a bit clunky? is that intended, it interrupts his roll animation to jump ahead.

peter air tricks once again has trevor sliding a lot, his legs don't move but he does. feels off. also his air combo is just him having a siezure? he doesn't do any trick just locks up mid air into one pose. and after superhero landing he snaps back into trevor standing still a frame later, u also know that by now.

during the fall in peter charge jump, peter leans slowly, while trevor just snaps to facing down low after doing nothing for the most of his fall. and after superhero landing snaps back to trevor standing. yk this by now.

peter jump zips has a few frames of weird animations and the webs don't appear for the second zip and don't look like msm webs in the first place. and midair he like shakes his body slightly, weird i've never seen that in msm, but it doesn't feel jank

slingshot perches fall has the same issue as the fall in peter charge jump, trevor does nothing for a bit of the fall then at the end flips really fast. peter on the other hand is smooth throughout. the slingshot itself only shows one web? also the trevor character glithces for a few frames.

## Triage (claude)
A. Hand-back to GTA snaps: GTA standing/idle pose appears instantly after the MSM2 landing state, while moving (e.g. 8.3 m/s standing). corners_turns, air_tricks, charge_jump.
B. Perch hands in the air (high_swings): claude-perchik.
C. high_swings: mid-roll interrupted by a jump (land -> stand_jump). Check vs MSM2 / pad input.
D. Landing slide in "land" class (air_tricks, charge_jump: jump_land 9.6 m/s in a crouch pose, legs still).
E. Air combo (combo_air_1 / swing_kick / melee_air) frozen in one pose.
F. Fall: Peter leans gradually; Trevor holds fall_cycle (X 0.00) then snaps to the dive late (charge_jump, slingshot). Likely the unplayed graph layers (Air_Lean / Air_HeadAim are layer 1/2 classes the host never plays) and/or fall blend variables.
G. Webs: second zip shows no web; web look isn't MSM2's; slingshot shows one web line.
H. Slingshot: Trevor glitches for a few frames. jump_zips: a few frames of odd animation; slight mid-air body shake.
