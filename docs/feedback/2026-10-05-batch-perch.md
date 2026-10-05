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

## Verbatim (part 2)
wall crawl goes into some geometry? BRO HE CLIPPED INTO THE BUILDING lol.

peter zip wings perch has trevor go into the air and just be stuck in this weird pose? and animation bugs out at the start of the swing btw, for a few frames. he's just stuck in this pose till he lands. at which point he crumples.

swing jump chain has frames of weird animations. dk how much is vanilla (just peters animation looking weird on trevor, or actual bugs). otherwise it looks pretty nice acc.

webwings perch he just clips into some building and the whole recording is invalid. plus his webwings is not even there, he's in some weird pose instead.

(perch hands, from claude-perchik: MSM2 runs no hand IK on point perches; the grip pose holds the hands in front; Trevor's longer torso puts them 0.42 m ahead vs Peter's 0.28 m. Decision: add a retarget contact rule.)

## Triage (part 2)
I. Wall crawl: Trevor's body inside the wall (crawl surface offset / retarget thickness).
J. Web wings (glide): graph shows web_swing_jump_high, not the wingsuit classes; stuck pose until landing, crumples on wingsuit_to_land (camera 1.6 m). Also a few bad frames at swing start.
K. swing_jump_chain: some odd frames (decide native-on-Trevor vs bug).
L. web_wings: passes through a building (camera ends inside geometry: grey void, upside-down sky); wings pose missing (same as J).

## Verbatim (part 3, on handback-perchhands videos: sessions dodgeaim-ab-20261005-143935)
corner turns perch has trevor snap up. otherwise, perch is amazing.

peter air tracks has trevor glitched during the time he climbs onto the ledge, the mount ig. also after the jump he's close to being out of frame, intended? the combo air part is just wrong, he looks back and gets stuck in one position during the combo, there is no anim during it. then snaps forward for swing kick lean

## Triage (part 3)
B (perch hands): ACCEPTED ("perch is amazing").
A2. corners_turns: at the end of jump_land (crouch) Trevor snaps up to standing (landing -> hand-back still not smooth).
M. air_tricks: sprint_mount (climbing onto the ledge) pose glitch.
N. air_tricks: after stand_sprint_jump_backflip Trevor is nearly out of frame (camera 6.8 m, hero at top edge) - check vs MSM2's camera at the same moment.
E2. air combo (melee_air, combo_air_1): Trevor faces backwards (toward camera) and holds one pose with no animation, then snaps forward into swing_kick (Lean 0.50).
