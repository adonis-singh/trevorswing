# claude-dodgeaim

Workstream: host HeroStateJumpDodge / HeroStateAirDodge, the AimModeIdle aim writer, Fall_ToDive_Slow's clip group, the
class bake's dictionary split, and the dodge / dismount state oracles that ran 0 cases. Worktree
data/worktrees/claude-dodgeaim, scratch data/scratch/claude-dodgeaim.

## 2026-10-05 State oracles ran 0 cases

difftest passes `<recordings> <test set>`; state_air_dodge_oracle, state_air_dodge_proc_oracle, state_jump_dodge_oracle,
state_jump_dodge_proc_oracle, state_jump_dismount_oracle, state_pivot_dismount_oracle and state_jump_camera_oracle read
their case count from argv[1] (atoi of a path: 0). They read argv[3] now, as the others do. 100,000 cases each (jump
camera 1,000,000): air_dodge 4.6M checks, air_dodge_proc 1.4M, jump_dodge 10M, jump_dodge_proc 1.4M, jump_dismount
1.5M, pivot_dismount 2.5M, jump_camera 6.95M, 0 mismatches.

## 2026-10-05 Fall_ToDive_Slow: a clip group, not a nested class

anim/graph_data.py wrote a clip node key that is a group in the clip lookup but also names a class as TSAG kind 2
("sub-class"), and the port resolved no clip for it. The clip node resolve 0x28dbef0 calls 0x28f87c0, which walks the
animset stack calling 0x28f70b0 on each animset's clip lookup: 0x308def0 finds the key, entry byte +4 zero is a clip
(0x28f81d0), anything else a group (record at +0x10). No class lookup on that path. 20 of Peter's keys were affected:
Fall_ToDive_Slow, Air_Dodge_Counter_Away / _Strafe, Wall_Crack_* (6), React_* (7), WebYank_Intro_2H, WebStrike_Intro,
WingSuit_WebStrike_Intro, Equip_Suit, Strafe_Idle. graph_data.py writes them as groups (peter 556 groups, 5198 clips;
miles 677 / 6101); TSAG kind 2 is not written any more and the port's ClipDef::SubClass / Instance::subClass are gone
(the reader refuses kind 2: regenerate old .tsag files). bake_classes.py takes those groups from the TSAG like every
other (its animset-entry fallback, variant 0, is gone).

Tests (staged data): graph_select_oracle 29.4M checks 0, graph_query_oracle 5.15M 0, instance_param_oracle 0,
clip_events_test PASS with the new pinned counts and digests (peter 8614 sound / 4333 foot, digest ef962193f3bae7ba;
miles 10166 / 4761, 630d402b2cee50ea: the 57 group member clips' payloads), anim_initanim PASS (34 sessions, 1260
checks), animgraph: entity joints 18140/18416 bit-exact (head 18130/18416), every other line as on head.

## 2026-10-05 The class bake in several dictionaries; all aim grids baked

CodeWalker's ResourceBuilder.Build failed on one 8427-clip dictionary (ResourceBuilder.cs:596 reads the system stream
into a buffer sized by its page flags, which describe fewer pages than the blocks fill), and GTA hangs at the Trevor
switch with the 143,189,016-byte trevorswing@class.ycd of 4667871fa + Perch_Grip (claude-perchik; 133,077,573 loaded):
GTA's 128 MiB resource limit. anim/bake_classes.py now fills dictionaries trevorswing@class0, 1, ... in class order, a
new one when the next class would take the current one past DICT_FRAMES (160,000 frames, ~95 MB), and builds each as
soon as it is full (memory stays one dictionary's); anim/pack.py refuses a dictionary of 128 MiB or more. peter_clips.tsv gets an 11th column, the class's dictionary. The aim grid is no longer limited to
AimModeIdle and the web zips: every class whose 1-D blend input (or select) is Aim_Horizontal, or whose blend input or
clip phase is Aim_Vertical, is baked on its grid (43 classes: idles, perches, slings, Dual_Aim_*, crawl aims, ...).

Plugin: ClipPlay carries its dictionary; AnimDriver's slots carry dictionary and clip; ClipSink::playBlend takes a
dictionary per clip (TASK_SCRIPTED_ANIMATION's ANIM_DATA has one per priority); AnimDriver::load requests
trevorswing@land and every dictionary peter_clips.tsv names (GraphSwingAnim::bakedDicts). main.cpp's anim_blend probe
passes its one dictionary three times.

Result (on main with Perch_Grip, which X_GRID now orders before Aim_Horizontal so LedgePerch_Idle keeps its grip on X
and Aim_Vertical on Y): 800 classes, 9421 clips in 6 dictionaries (75.6, 90.8, 64.6, 43.2, 108.2, 17.8 MB), installed in
data/ 12:23; perch_takeoff_host checks the Perch_Grip column (x0_l* / x10000_l*) now that LedgePerch_Idle has a Y grid. Regenerate (outputs under data/ are gitignored):
```
data/venv/bin/python anim/graph_data.py peter          # data/anim/graph/peter.tsag (seconds)
data/venv/bin/python anim/graph_data.py miles
data/venv/bin/python anim/bake_classes.py               # ~10 min: data/anim/ycd/trevorswing@class<n>.ycd,
                                                        # data/anim/graph/peter_clips.tsv, data/engine/cache/clips.tsc
```
bake_classes.py takes an optional data directory (it reads <dir>/anim/graph/peter.tsag and writes under <dir>), used
to stage the bake in data/scratch/claude-dodgeaim/stage before installing it. Not checked in a game (no game runs):
whether GTA streams three ~135 MB clip dictionaries at once where it streamed one of 141 MB.

## 2026-10-05 The AimModeIdle aim: AimAngleGeneratorLocal's source 0x40

Who writes Aim_Horizontal / Aim_Vertical in AimModeIdle: HeroStateIdle vf28 0x13615e0 (AimModeIdle keeps Idle's slot;
ported IdleProcLook, hosted in HostGround) on the driver's look message 0x3cb31d7d / 0x3ecc7218, which IdleDriverPhaseB
fills from AimAngleGeneratorLocal [cache+0x118] (HostAim). On the host the graph already held them (Aim_Horizontal 0.5,
Aim_Vertical 0.529 in aim_host's AimModeIdle: the camera look), but HostAim declined source 0x40: in aim mode
0xf68eb0 takes, before the stick and camera sources, [cache+0x128]'s aim point while its type +0x68 is 1 or 2
(0x10481a0's aim target, else 0x1048750(m, &p, 0)). That point is the aim manager's camera view collision, record 0 of
five at +0x90 ("RequestCameraViewColl", HeroViewCollData, 0x40 each): batch 0x104cae0 (ClassInfo +0x28) requests a ray
and a 0.06 m sweep along the camera's forward turned by the record's pitch about the camera's right axis (0x1049bd0,
ends 0x10487f0: from where that line passes the hero, 0.35 m short, 256 m long without a weapon), batch 0x104da90
(+0x10) turns the finished results into the point (0x104a090: the hit projected onto the camera ray, or 256 m along it).

Ported (msm2/aim_view.h, port/aimmode/view.cpp): 0x10487f0's geometry (ViewRay, ViewRange), 0x1049bd0 (ViewCollRequest),
0x104a090 (ViewCollResult), 0x1048750 (ViewPoint), the activation's record words (ViewCollActivate in
AimManagerActivate). Exe oracle `aim_view_oracle` (tests/aim): 0x10487f0 / 0x1049bd0 / 0x104a090 / 0x1048750 from the
exe with QuatFromAxisAngle, RotateVector, 0x30d4560 and 0x185a9a0 real, the camera, IsA, handle table, collision
filter builders, Coll_IssueRay / Sweep, query state, Coll_GetResult and CollResult_* stubbed: 200,000 cases (59,865
with a weapon, 29,928 not done, 118,561 hits, 102,079 with an entity), 2,200,000 checks, 0 mismatches. Mutants 7/10
killed; the 3 survivors are commutative swaps (two) and `<` vs `<=` at exactly 1e-15.

Hosted: HostAimManager runs record 0 after the update (result, then request) on the host camera and the hero
transform, the queries on the World (GTA ray / sweep). HostAim's source 0x40 takes HostAimManager::viewPoint(0) in aim
types 1 / 2; the stick source's gates read the aim type and HeroMacroState +0x4c & 0x100000. Not MSM2, named
(aimmanager.h, aim.h): the queries finish at the next frame's result and the batch order +0x00 / +0x10 / +0x28 is
assumed (neither recorded); a GTA hit has no MSM2 entity, hit flags or material (0, 0: no hosted reader); records 1..4
do not run (viewPoint throws for modes 1..4); 0x10481a0 finds no target (no MSM2 targets in Los Santos). Shared-file
hunks: msm2/aim_manager.h (+0x90 records), port/aimmode/manager.cpp (activation), aim.h / aim.cpp (constructor takes the
manager and the macro), aimmanager.h / .cpp, ported.cpp (member order, the frame's camera / hero / world), the tests
constructing HostAim (ground_host, beam_host, melee_land_host, run_host, wallcrawl_host, dodge_binding) and their
CMakeLists (aimmanager.cpp next to aim.cpp).

Host test aim_host aim_view (new): AimModeIdle with LT held, the right stick turning the camera: the graph's
Aim_Horizontal leaves the centre with the camera, Aim_Vertical follows its pitch, and the baked grid weights put the
pose at the graph's values every frame. Needs a recorded check: aim_mode.spec's next test set with the record 0 words
(+0x90..+0xd0) dumped at aimm_upd would compare the host's point with MSM2's.

## 2026-10-05 HeroStateJumpDodge off a wall: TM +0x158 0x1108580 ported

HeroTransitionManager vf43 0x1108580 (DodgeToWall's jump press, type 0x21; the wall crawl grasp's, 0x23 with request
+0xa4 bit 6): not a TransitionJump call but its own JumpDodge request: entry 0x1086810(mgr, 0x21) for both types
(enabled), SwingJumpData for the type, speed (Ramp(stick, 0, 0.9) between MinForwardStickSpeed and BaseTranslationDistance) / (TimeToFall + TimeToPeak),
the wall normal flattened (NormXZ_MaxZ0X), consume the jump press unless +0xe38. Ported `TransitionJumpDodgeOffWall`
(port/state/transition_jump.cpp); exe oracle in state_transition_jump_oracle (0x1086810 stubbed, the rest as for
0x1105420): 200,000 cases, 61,740 requests, 0 mismatches (the oracle 1,400,000 checks with 0x1105420 / 0x1105fe0).
Not wired into HostDodgeToWall: its next call, SwingJumpFill's 0xf3c0d0(actor, 0x21), has no host config (below), so
the host still throws at the same decision (the jump press with the wall entry enabled).

### What hosting HeroStateJumpDodge / HeroStateAirDodge still needs (not done)

The states themselves are ported and exe-oracled (driver, processor, the `jd` / `ad` motion branches); the host has
the TraversalDodge path only through AirDodgeBinding, which no plugin provides (B is GTA's cancel on the host:
Ported::step o.cancelled). Missing, each needing its own port and recorded evidence:
- the JumpDodge / AirDodge driver and processor images: tools/airtuning.py kinds. testset/air_dodge holds one
  JumpDodge entry (type 0x22) and four AirDodge entries (type 0x24), with drv dumps of 0x3c0 bytes (the drivers are
  0x3e0 / 0x3d8); DodgeToWall's type 0x21 is not recorded (the wall jump off DodgeToWall never happened in a take).
- 0xf3c0d0 / 0xf3c610 for the dodge jump types (SwingJumpFill's MotionConfig): HeroTraversalConfig fields airtuning
  does not export.
- [cache+0x228] (0x1053810 start, 0x1053150 the vertical offset JumpDodge vf60 adds, 0x10537b0 stop) and the
  CeilingCushioner (0xafa480 / 0xafa230 / 0xafa4a0): the swing kick host stands both in by recorded zeros
  (swingkick.cpp); the dodges start them, so their motion depends on them. Not recorded for dodges (union.spec hooks
  1053150 / afa230 only under the kick's callers).
- HeroDodgeManager state: 0x1086c10(mgr) +0x128 (JumpDodge OnEnter), Continue / Start's actor, cooldown and event
  services (AirDodgeBinding's DodgeStartEnv: cooldown component 0xc205e40, damage immunity 0x108a410, ...).
- HeroStateJumpDodgeLand in HostGround (ported Idle-derived callbacks, state_jump_dodge_land.h).
- The dodge button: B cancels the hosted traversal; a dodge needs another cancel binding (a user decision).

## 2026-10-05 User feedback batch perch (docs/feedback/2026-10-05-batch-perch.md): A-D

- A (hand-back snap), 18d4a005b, not merged, not yet seen in GTA: Host::exit on a grounded hand-back from a hosted
  ground state forces GTA's MotionState_Walk / _Run / _Sprint nearest the carried horizontal speed (Trevor 1.85 / 4.65 /
  6.39 m/s, docs/log/gta-re.md; idle below 0.925) after the CLEAR_PED_TASKS_IMMEDIATELY the fall task needs, and
  AnimDriver::handBack holds the graph blend's heaviest clip at its phase (rate 0) as a single clip; the next tick's
  AnimDriver::release blends it out (STOP_ANIM_TASK, 0.25 s) over GTA's locomotion. Before: tasks cleared, GTA idle pose
  at once, whatever the speed (corners_turns 8.3 m/s).
- B (perch hands), same commit: anim/retarget.py step 7 (perch_grip, shared arm_ik with the web-hand rule): in
  ledgeperch_* / ledge_perch_* clips Trevor's wrists go to his ankle midpoint plus Peter's wrist-to-ankle offset x the
  leg scale while Peter's wrist is within 0.35 m above his ankles (fading by 0.6 m: the leaps stay as they were).
  LedgePerch_Idle mid clip, left wrist ahead of the ankles: grip 1 0.42 -> 0.26 m (Peter scaled 0.26), grip 0 0.24 ->
  0.12 m (Peter 0.06: the arm's reach clamps it); LedgePerch_Leap_ToAir unchanged. Needs the rebake (staged bake3 in
  data/scratch/claude-dodgeaim/stage was held by the 12:55 quiet window of the daily test set) and an install.
- C (high_swings: the landing roll cut by a jump): not a host early transition. The pad has A at script rows 367-369
  (GTA rows 1460-1464); MSM2 was swinging there (re-swung at 235, SwingJump at 367: the A is its release), the host had
  fallen (no attach point at 235 over GTA's buildings), landed at 351 and JumpLand's ground jump took the A, as MSM2's
  own JumpLand does (Land -> Stand_Jump is a native cut, claude-baketags). The divergence is the missing swing at 235.
- D (Land slides): the variant is the graph's pick: Land is a select on Initial_Phase_Ascending (0x33655333; nothing on
  the host writes it, child 0) over Jump_Land_Group / Jump_Land_L_Group; with kRange Long, kSpeed Run it plays
  jump_land_roll_tosprint_r, whose first half is the roll and the crouch up. JumpLand moves by RunMotion at the RT
  sprint speed (9.4-9.9 m/s, air_tricks / high_swings: RT held, so no deceleration to ~4.6 as in landfix's stick-only
  landings) and leaves at the clip's end range near phase 0.49, so the crouched half of the roll is shown while the
  mover sprints. Open: whether MSM2 writes Initial_Phase_Ascending at a landing (writers 0x421fa0, 0x553240, 0xef8170 crawl
  corner, 0x32e8b20, 0x176fd60.., none in the hosted states) and an MSM2 take of an RT-sprint long landing to compare.

### D: who writes Initial_Phase_Ascending (0x33655333)

Hero code writing it: only HeroCharacter's 0xef8170 (the rest are BotState*, the crawl's reads 0x13dd8e0 / 0x13f4980..
via 0x28d2a10, and non-hero code). 0xef8170 freezes the binding of 0xdeb9e3f and 0x33655333 (0x28db0d0) on the
current instance of each of layers 0..3, then writes both: with HeroTraversalTracker +0x1bd == 1, 1.0 / 1; == 2, -1.0 /
0; else from the current instance of layer 0, else layer 0x17: Initial_Phase_Ascending = 1 if its sync window
(+0x3d4 -> +0x3d8) rises, 0 if it falls, else its own bound value; 0xdeb9e3f = window phase (+0x3d0) < 0 ? 0 :
+0x3d4 + (+0x3d8 - +0x3d4) x +0x3dc. So it is the foot phase that picks Land's right (Jump_Land_Group) or left
(Jump_Land_L_Group) landing, not the slide. Callers: HeroCharacter vf7 0xef5470 and vf19 0xef5e70 (both through
0xef84d0 first), and 0xef5f50 / 0xef8360 (each after 0x29ba030 on .data 0xb1e7120 / its own: message handlers). When
they run during traversal is not known from the exe alone; no recording hooks them (the anim_setvari hooks filter on
the swing / jump callers). Next: a dev take with hooks on 0xef8170 (tracker +0x1bd, layer 0 / 0x17 windows, the two
values written) and the callers' ret, then the port (no new host state needed: the instance windows are the port's
SyncRecord). The host writes neither variable now, so Land always selects Jump_Land_Group (right foot).

### JumpDodge components: [cache+0x228]

0x1053810 (JumpDodge's Cache228(4, 0, id)) is not a single call: it sets the component's +0x60 / +0x64 mode words,
looks the mode up in a config (0x107d240 on [cache+0x80]), creates an entity on +0x50 (0x1052b40, 0x1053dd0) whose
0xfaa950 is the vertical offset 0x1053150 reads and 0xfaac80 its stop (0x10537b0 also clears +0x68 / +0x7c on a
falling mover). Porting it is its own job (the entity's update 0xfaa950 and creation), not started.

## 2026-10-05 B is the dodge, Back cancels

User decision: B becomes MSM2's dodge in traversal, the cancel moves to Back / View. B already reached the ported
HeroButtonCache as circle (HostTmInput id 6, 0x5f911068); only Ported's Output::cancelled read B. It reads Pad::Back now
(ported.cpp), host.h documents the controls, ground_host's charge_cancel presses Back. No padscript / sbs tool encoded
the cancel (the pad scripts are MSM2's own inputs; their B rows now reach the dodge). Consequence until the dodges are
hosted: B in the air throws in AirDriver's TransitionJump ("Dodge actor/component binding"), B on the ground takes
Idle's / Run's TM +0xc8 roll, which the host declines. The standalone (engine/src/game/play.cpp) quits on Back: its owner
decides its cancel.

## 2026-10-05 A and B in GTA (perch configs)

Plugin from main (61d2ee985 / afc73100c / d7c2314c7), the split class bake installed 14:39. Sessions under
data/gta/sessions/: dodgeaim-ab-20261005-143935 (corners_turns_perch; air_tricks aborted at the spot check "Trevor
moved 0.016 m before the hand-over", a placement flake: it ran in its own session later), dodgeaim-ab2-20261005-144952
(charge_jump), dodgeaim-high_swings_perch-20261005-145544, dodgeaim-peter_air_tricks_perch-20261005-150041. Every
session after the first ends rc 1 on the harness's capture stop (sbs_host.py:534 cap.wait(30) TimeoutExpired on 150 MB
mkvs) after the play and the CSVs are written, so the next config in the same session does not run; one config per
session works. sbs_host render refuses while the root STOP exists, so the mp4s are cuts of the GTA capture
(data/scratch/claude-dodgeaim/out/*_host_DIAGNOSTIC.mp4) plus contact sheets (*_sheet.png).

- A: corners_turns hands back from jump_land at 5.2 m/s, GTA runs on at ~4 m/s from the roll with no idle pose;
  high_swings at 4.3 m/s with the stick released: GTA runs and slows to a stop (at a wall) from the crouched run;
  charge_jump and air_tricks end at rest (idle). air_tricks has a one-frame hand-back sprint_mount -> gta -> jump (row
  1410, 9.4 m/s): the release on the next tick runs before the re-entry, no visible snap.
- B: the perch crouch on all four (ledge, pole top, vent rim, roof edge) has the hands down at the feet on the edge.
- C again in high_swings: the host swung this time (perch leap -> swing), swing-jumped, dived, landed at row 1430 and
  JumpLand took the A at 1445 (stand_jump at 1454): MSM2's A there is the release of its second swing, which the host
  does not get (no attach point). Unchanged diagnosis.
