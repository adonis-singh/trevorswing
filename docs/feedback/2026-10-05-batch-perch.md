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

## Verbatim (part 4: clipping-fix web_wings + anim-fixes videos)
in the one clipping fix video, trevor body looks a bit weird? fix does work but ensure this is intended. and while climbing his legs bug out. and he still looks weird in wingsuit, although wingsuit does atleast seem to work and its deploy animation on his body looks generally right

anim fixes:
f charge jump is amazing. well done.
sbs corner turn perch diag, trevor still snaps up like nearly instantly. same with next jump, he lands fine in msm mode and then tp's a bit back
sbs peter air tricks perch diag, trevor legs while mounting still weird. combo air 1 still turns him to face the camera, doing no clear animation of anything, then when the swing kick is done he faces back the other way. just the combo part feels off. rest is good.

## Triage (part 4)
F (fall into dive): ACCEPTED.
L2. web_wings (clip-20261005-154001): body pose looks odd during swing (web_swing_kick_lh_spin), legs glitch during wall_run, wingsuit pose still odd (deploy OK) - check vs MSM2 pose at same states (retarget vs bug).
A3. corners_turns: still snaps up at end of landing; after the next jump's landing he teleports a bit back (ped placement/hand-back position).
M2. air_tricks mount: legs weird; the overlay shows sprint_mount_rl with X 2.37 (outside 0..1) - suspect an out-of-range blend variable.
E3. air combo: still turns to face camera, no clear animation, then faces back after the swing kick.

## Verbatim (part 5: anim-fixes videos, sessions animplay-e3-20261005-155331)
in sbs peter air tricks perch diag, sometimes web's dont show up and they're not msm ones when they do.

sbs peter slingshot perch diag is a clear regression. animation is just wrong, one web is still missing. he looks like he's pulling from somewhere entirely else. and after landing, he does the land and snaps back into trevor pos.

in sbs peter zip wings perch, trevor looks really weird in web suit. in general he looks weird in the air at times. in this ss, his legs are like backwards? otherwise the feel is good, looks a bit off tho.

## Triage (part 5)
G2. air_tricks: webs sometimes missing, not MSM2-looking (claude-webs).
R1. REGRESSION slingshot: charge pose wrong (slingshot_charge_ground X 1.00; pulling toward a direction unrelated to the web line), one strand still missing, landing snaps back to Trevor's pose. Suspects: aim-view writer (dodgeaim dd91b8a0c) / aim-grid or Direction_Pitch bake (4667871fa, 990eb80c0) feeding the slingshot classes.
W1. zip_wings: wingsuit pose odd, legs appear backwards (wingsuit_intro_fromair X 0.5 Lean 0.5; Direction_Pitch grid new) - pose fidelity vs MSM2.

## Verbatim (part 6: leg-turn clip + webs videos)
leg turn bug video indeed does have the bag, claude was right there.
web videos: trevo legs when climbing the ledge or whatever, once again, were weird. combo looks weird in that it goes facing the camera fast, body is a bit weird, then snaps back forward again to do the swing kick i presume. is this intended?
webs look good. but I think the swing kick is missing the web?

## Triage (part 6)
Leg turn at swing release: CONFIRMED real (claude-pose).
Webs look: ACCEPTED ("webs look good").
M3 mount legs, E4 combo facing: not intended (claude-airmelee).
G3. swing kick has no web: MSM2 creates a rope kind 7 from a HeroRopeAttachEvent clip event during the kick (air_tricks ~MSM2 frame 4542); creator/update identified but not ported (docs/log/claude-webs.md).

## Verbatim (part 7: pose-fixes videos, sessions pose-*-20261005-17*)
towards the end of sbs peter fall landing diag, trevor does a random flip after already landed.
sbs peter slingshot perch diag is nearly perfect, just trevor bugs out a little after landing. and snaps back to standing once his superhero pose is done.
sbs peter zip wings perch diag is mwah, perfect now. well done here.
sbs web wings perch diag is nearly perfect, just one frame trevor rubberbands/tps back and forth and rest is mwah as well.

## Triage (part 7)
zip_wings perch: ACCEPTED ("perfect now").
web_wings perch: ACCEPTED except a one-frame rubberband/teleport during swing_jump -> fall (webzip_jump_airpose_lh) - ped placement (claude-airmelee task 4).
slingshot perch: nearly perfect; after landing a small glitch then snap to standing at hand-back (A).
fall_landing: after the landing hands back to GTA ("gta" state, 0 m/s, by a hedge/wall) Trevor flips upside down - GTA physics/ragdoll or collision at the hand-back position (claude-airmelee A/ped placement).

## Verbatim (part 8: airmelee4/5 videos, sessions airmelee4-20261005-193513, airmelee5-20261005-194854)
corners turn has trevor fall over after his landing, which is very much in character so its fine but he glitches/tps a bit in the 2nd ss u see this.
air tricks, the first jump has him in gta 5 flying mode I think? for a bit at least before he gets his parachute for a moment then goes into msm mode and nearly flies off screen. also trevor going over this wall feels weird, also another little snap/rubberband at this point where he goes a bit down for a frame and back up, rest is fine.
fall and land is mostly good but he has a little snap at that point, you can see the little yellow bump for it I think.
sling shot perch is perfect except once again leaving msm mode snaps trevor to his gta position.
web wings perch is perfect except the little snap/bump/tp he does after web zip
jump zips perch is is perfect till the landing where msm get up animation has him still moving while his legs are not moving, and then it snaps into gta trevor again.

## Triage (part 8)
OK: corners_turns fall-over after landing ("in character").
S1 one-frame snaps/teleports (speed-chart spikes): corners_turns after landing, air_tricks (down-and-up), fall_landing, web_wings after zip.
H1 hand-back to GTA snaps to GTA's position/pose: slingshot, jump_zips (after a get-up that slides with still legs).
G1 air_tricks: first jump is handed to GTA mid-air (host "gta" at 14.9 m/s: GTA skydive pose, parachute appears) before traversal resumes, then nearly out of frame.
V1 air_tricks wall vault: sprint_vault_flip_alt_lr with X 6.68 / Lean -1.74 (out of 0..1 range) - looks weird.

## Verbatim (part 9, 2026-10-06: handback-part8 and handback-2 renders, wings-feel)
In peter air tricks perch trevor during the fall just stands still, this hasn't in this clip previously, weird.
in peter air tricks handback part 8 (previous feedback was handback-2) rather than just standing in the air, he goes below the camera. and then we see him crumpled. I prefer handback 2 where he doesn't fucking fall and die every landing he makes lol.
everything else is essentially perfect but 2 caveats:
I only like handback 2, part 8 feels unbaked. 2 is good.
web wings. talk to me about it dude. first of all, give him the web wings model, if possible. second dude I really feel like in msm he can fly up after gaining a little speed from web wings and it's way harder to do that in gta. I will need to test the fixes out myself falling from maze bank or smt though. Feel wise it looks all perfect.

## Triage (part 9)
ACCEPTED: handback-2 renders (current main hand-back: frozen ped, blend-complete hand-back), except air_tricks.
F1 handback-2 peter_air_tricks_perch: in the hosted fall Trevor holds a standing pose (host state fall, graph webzip_jump_fastfall_rh, clip not shown on the ped) — regression, likely the ped freeze while hosted.
(handback-part8 air_tricks: GTA took over mid-air and he died on landing — superseded by handback-2.)
W1 web wings model on Trevor (MSM2's wing membranes).
W2 web wings climb: in MSM2 he can climb after gaining a little speed; much harder in GTA. User will test live from Maze Bank.

## Verbatim (part 10, 2026-10-06: dodges videos)
also dodges videos don't have the web when he dodges, rest is perfect.

## Triage (part 10)
ACCEPTED: dodges renders (air_dodge, wall_jump_dodge, ground_roll, ground_wall_dodge) except: D1 the web lines MSM2 shoots during dodges are not drawn (only the swing kick clip's web line events reach the WebLineEventManager).

## Verbatim (part 11, 2026-10-06: wings-2 mazebank_BEFORE_vs_AFTER)
his hands seem too close to his body, but yes it does look and feel, up drift wise, muuuch better and like msm.

## Triage (part 11)
ACCEPTED: web wings climb / up drift (mover gravity off in glide, 103d5d59a).
P1 glide pose: Trevor's hands/arms too close to his body (arms raised forward instead of spread like Peter's); with claude-wings2's finding that in the glide intro Peter is level and belly-down while Trevor is pitched head-down, feet up. Likely retarget/pose of the glide classes on Trevor's skeleton.

## Verbatim (part 12, 2026-10-06: handback-3 peter_fall_landing_perch)
He is climbing wierdly in fall landing perch. and clips into the wall at the end

## Triage (part 12)
C1 handback-3 peter_fall_landing_perch: wall_run (11.7 m/s, X 0.86, around script frame 304) looks wrong — body orientation/pose odd at an outside corner (Peter is swinging there; path diverged).
C2 same video, end (script frame ~696): wall_crawl at 0 m/s with Trevor half inside a louvred vent wall (penetration).
rest is perfect dude. web wings look amazing btw.
ACCEPTED (part 12): all handback-3 renders except peter_fall_landing_perch (C1, C2); the web wings model and glide pose (wings-2 pose_AFTER).

## Verbatim (part 13, 2026-10-06: ropes)
ropes seems perfect looking at ground now
ACCEPTED (part 13): ropes renders (air_dodge, wall_dodge clip webs). air_tricks' missing trick is with claude-wam.

## Verbatim (part 14, 2026-10-06: ground)
ground seems fine except the things u already mentioned. also ensure the swap when getting a gun is instant, and vice versa when equipping a fist. also maybe a settings menu where u can configure this, whether they want handoff based on fist/weapons, or the old way where only traversal is msm, and whatever else you think gives good useful choice.
ACCEPTED (part 14): ground renders, except the known open items (idle after stop, AlertedIdle, ped avoidance, stairs/slope refs).
G1 instant weapon/fists swap both ways. G2 in-game settings menu incl. control mode (fists/weapon split vs traversal-only, the user's explicit exception to one codepath). Both with claude-ground.
