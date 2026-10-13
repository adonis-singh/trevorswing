# Progress

Start time: **2026-09-30 15:33:47 +02:00**. No deadline: the work is done when GOAL.md's exit criteria are met.

Entries are dated and list evidence: test names and pass counts, recording sessions, files changed, screenshots.

## 2026-10-13 (afternoon) — the user's verdicts on clips 05 .. 10; takedown and gunmen fixed; the air combo's height motion ported
Main 6781bc196. The user's words: docs/feedback/2026-10-13-phase1-clips-05-10.md; his four answers: AGENTS.md "Phase 1 decisions (user, 2026-10-13)".
- ACCEPTED 08 (one hit, three enemies, with sound): "8 is good".
- NOT YET 07, fixed and redelivered (07_stealth_takedown_v3_sbs_v2.mp4, no verdict yet): the ped jumped 3.49 m at the synced move's
  release; now its largest step is 0.12 m (live f07b-20261013-114159; takedown_press_host bounds it for all four variants).
- NOT YET 09, fixed and redelivered (09_bullet_dodge__gta_only_v2.mp4, no verdict yet): nine unwarned hits came from a gunman GTA's
  AI had taken back; gunmen are held now (live f09-20261013-114627: 9 shots, each warned 0.85 .. 1.20 s before, 2 health drops at the
  2 undodged shots).
- NOT YET 05, 06 (web lines must stay on the target, one per hand; the throw's direction; a clean circle) and 10 (the hero's fire
  animation): with claude-weblines eleven and claude-rangedtarget twenty-one, running.
- Combat camera: the blend back's type and flags reach the follow camera; the one-frame hold at the hand-back is gone (cam7-run:
  0.095 m on that frame, was 0.000). Off by default, as the user confirmed.
- Ports with oracle and replay, nothing hosted yet: AirCombatMotion (1,000,000 cases; dev/aircombat-1: 435 of 469 updates bit for
  bit, the rest explained), the air combat helper and its config from the install (params equal the take's 9 of 9), BotStateWallFlop's
  start, Update and phase 0.

## 2026-10-13 (day) — death state, knock up, wall punch, jump to a launched enemy, hit order and sounds, air shot slow motion; the combat camera's ports
Main 8849557cc. Every item: exe oracle at 0 mismatches where a function was ported, the lead's own mutants, a live GTA session
named in the worker's log under "Lead review". Nothing here has the user's verdict.
- Enemy: BotStateDeathAnimGame hosted (knock-down's first pose on the contact frame, ragdoll at the clip's event); the fly back's
  executor; the generic reacts; BotStateKnockUp hosted (launcher: 3.0 m in 0.57 s, within 8.3 mm of dev/enemyreact-2 on the rig;
  WAMTarget bit 3 exactly while in the state); the guest joins the synced move in MSM2's order (lifted enemy's voice once, +5 rows).
- Hero: HeroStateMeleeIntoCollision with WAMCollisionFinder (c4-wall: melee_into_collision 84, dead at 0.56 s; the bot's wall flop is a
  ragdoll throw of ours); HeroStateMeleeAir with a target; HeroStateJumpToAirTarget (c5-jta*: 24 or 25 frames, the take 26; the ped
  is not held up for him yet, the follow camera loses both for about 0.75 s).
- Hit: the impact fires in the frame whose advance reached it; hit pause order; the synced manager's impact rate; a kill's sounds in
  MSM2's order (kill set, effort voice +4 rows, pain voice; sixteen and six live runs); the struck ped's clip SoundEvents.
- Web shooter: MSM2's tap rule (0.25 s from the exe's settings), HeroWeaponStateFiring (0.0333 s from the install), the air shot's
  slow motion (world 0.5 for about 55 frames, r19-air2).
- Combat camera (nothing hosted): the blender whole, the mover's vf13 steps, the zoom rules whole (the fit distance by the port alone
  on 5029 of 5029 calls of dev/camera-9), the source list's filler, the selection (42,822 calls of eight takes, 0 differ).
- Held, not on main: the hero clip's rate through a ground move (AnimRateWindowController; Combo_Ground_1's impact on frame 22 as
  MSM2, was 17): it moves the launcher's jump window against the take; in integration.
- Feedback folder: clip 08 re-rendered with sound. Takes: hitaudio-1..3, jumptoair-1..3, groundtoair-1, clipclock-1, intocollision-1/2,
  camera-7..9, selection-1, knockupenv-1/2, airslow-1, webopen-1.

## 2026-10-12 / 13 — the user's four decisions; web throw of vehicles and people; ranged targeting hosted; hit effects; cine webs; graph data TSAG0005

All on main b3c771004, each with its numbers under "Lead review" in the worker's log (docs/log/claude-<worker>.md) and in `docs/log/claude-phase1.md` (27), (28), (29).
- The user, 2026-10-12: "1. real spin, ours on msm animation. 2. always full 3. Yes its good 4. Yes!" (AGENTS.md "Phase 1 decisions"). Focus bars are always full: HostFinisher::refill, finisher_press_host scenario 6, live fin-full-20261012-233055 (Y+B on a fresh ped, dead at 4.58 s).
- Web throw (claude-yankport rounds eleven and twelve): the whip's hero state with its spin phase on vehicles and, with Y + RB, on an unarmed ped; the target's side is ours. Live: car 101 .. 111 m, Rhino 98 .. 100 m, Maverick 73 .. 82 m, all wrecked; a ped swung lying along the web and flung, dead at 3.60 s; webthrow_host 33 checks. Feedback clips 05 and 06 delivered, no verdict yet.
- Ranged targeting (claude-rangedtarget rounds six to eight): MSM2's pipeline and the collider's passes run on the host for the Y web strike; Y held is web_line_fire 50 frames then the kick throw / the whip / the web throw; a Y tap ends in the kick as the final blow; 28 + 4 oracles at 1M cases with 0 mismatches, webstrike_host 57 checks.
- Hit effects (claude-hitfx rounds one and two): the combat camera's lens kick, joint tracking and roll ported (oracle 1M cases, 0 mismatches) and hosted; live a four-hit combo steps the lens 39.4 -> 36.8 -> 34.3 and out to 43.0 at the ender; the clips' AudioAttackType reaches the impact sounds. The host already rumbled at every hit.
- Cine webs (claude-weblines rounds two and three): the finishers' prop_web strands with the ported joint align (oracle 1M components, 0 mismatches), drawn as the model's own strand meshes; the stealth takedown's web blanket is drawn but not yet readable.
- Graph data (claude-animdata round one): a clip key walks the animset stack as 0x28f87c0 (oracle 39M checks, 0 mismatches); the graph files are TSAG0005.
- Takes: dev/thin-1 (a readable fight on open ground and the stealth takedown's first MSM2 reference), dev/hitfx-1 (the hit effects', rumble's and sound's hooks at 59 fps).

## 2026-10-11 (later) — kick throw on GTA peds; wall stick kind 5; enemy_host; syncanim round six and webshooter round seven merged; verification run at e44d189

- Web yank, kick throw on a GTA ped: Y held runs MSM2's HeroStateSyncedThrow on the host's SyncedAnimManager layer (HostSyncedAnim), with the ped as its guest. At the release the ped is launched with the speed and pitch of the react graph's fly back node (22 m/s at 7 degrees, read from the install's react graph); the flight itself is GTA's ragdoll. Evidence: `docs/log/claude-phase1.md` sections "(10)" and "(12)". Session yank-gta-20261011-07* (section (12)): ped dead at 1.66 s, launched at 21.0 m/s, no fatal. Section (10)'s run (yank-gta-20261011-071430): ped dead at 1.94 s, no fatal.
- Wall stick of a webbed ped uses MSM2's kind 5: React_Webbed_ToWall_Low then React_Webbed_Wall_Low, the Low wall classes, with the variant picked by the graph's direction tag (0xa97bead5 when the ped faces off the wall; North, with the body turned to the wall by Directions 0x8960f0, when it faces it). In GTA the ped is held upright against the wall. Evidence: `docs/log/claude-phase1.md` sections "(11)" and "(13)" (variant table); session webwall-20261011-07* (RB x5 at a ped 1 m off the plaza wall), zoomed from combat.mkv and looked at.
- New offline test `tests/host/enemy_host.cpp` (ctest `enemy_host`): HostEnemies over a fake World, no game, about one second per run. Its first run found that a clip-driven bot (Bot::Phase::HitReact) applied its clip's root translation but not its turn, so a turning clip flew a circle; fixed (the basis turns with the root). Evidence: `docs/log/claude-phase1.md` section "(12)".
- `gta/harness/combat_check.py` records the game's video (combat.mkv) and cuts its contact sheet from it (`--shot-gap`, `--shot-from`). Evidence: section "(10)".
- Merged worker rounds, reviewed by the lead (oracles rerun, own mutants). The manager layer is hosted for the synced throw only; BotStateWallStuck is not hosted:
  - claude-syncanim round six: the manager's start path is exact on the recorded starts of dev/syncanim-host-2 (4 of 4) and dev/syncanim-host-1 (1 of 2; the other differs by the guest's clip variant), through `HostSyncedAnim::begin` + `update` + `motion` + `join`. Evidence: `docs/log/claude-syncanim.md` "Round six" and "Lead review of round six": 2 of 3 lead mutants caught; `HostSyncedAnim::ReleaseGraph` is not gated by a test.
  - claude-webshooter round seven: `BotStateWallStuck` ported in `port/botstate` (`wall_stuck.cpp`): `botstate_wall_oracle` 1,000,000 cases, 86,000,015 checks, 0 mismatches; replays on dev/webshot-5 and dev/webshot-4 with 0 mismatches; 5 of 5 lead mutants caught. Evidence: `docs/log/claude-webshooter.md` "Round seven" and "Lead review of round seven".
- MSM2 take dev/whip-4 recorded with `re/specs/enemyreact/web_whip3.spec` (three Web Whips at frames 3905, 5732, 6345; the spec's target-side hooks). Evidence: `docs/log/claude-phase1.md` section "(12)".
- Full verification run at commit e44d189 on test set testset.1011-0151 (35 sessions, 17847 s): DIFFPASS 235, PARTIAL 79, FAIL 23, ONCE 294, ZERO 375 of 1006 tests. Table: `data/scratch/testset-verify/e44d189/table.txt`. The previous recorded run (this file, the 2026-10-04 05:59 entry, Run14 d52d62254, 34 sessions): 179 DIFFPASS, 71 PARTIAL, 9 FAIL, 108 ZERO, 132 ONCE (499 tests). The two runs have different test counts (1006 and 499) and session counts (35 and 34), so the numbers are not comparable and this is neither an improvement nor a regression.
- The 23 FAILs (triage: `docs/log/claude-phase1.md` section "(14)"; 13 lack an input file of the standalone engine, 5 are mismatches, 4 crash, 1 was registered wrongly): aim_mode_replay, ambient_audio_oracle, ambient_entity_oracle, ambient_live, anim_swing, animgraph, audio_metadata_oracle, bot_react_replay, cloth_take, collision_query, compose_bridge_blend, compose_bridge_single, compose_bridge_xfade, launch_proc, map_probe_host, model_handling_oracle, msm2_renderer_test, state_weapon_config, wam_picker_oracle_next, wam_picker_oracle_query, wam_picker_oracle_start, world_queries_host, world_queries_oracle.
- The active finisher (Y+B) runs on GTA peds: with full focus bars the press is buffered, the target picked, the WAM graph reaches FinisherGround and HostMeleeSynced plays it; the ped's synced kill reaction starts at the move's first hit and it dies; no fatal. Ported for it (claude-finisher rounds one to three, each reviewed by the lead with oracles rerun and own mutants): WAMFinisherStateTracker and the focus bars (1M cases each, 0 mismatches), the graph nodes 0xfd7700 / 0xfd7770, HeroWAMUser's FinisherHit / FinisherEnd, the impact manager's hits 0xaf8cb0 / 0xaf61f0 / 0xaf9be0 / 0xaf55e0 (anim_impact_oracle 1M, 0; replay on dev/finisher-5). Evidence: `docs/log/claude-finisher.md` "Round one" to "Lead review of round three, and the finisher live"; session finisher-gta-20261011-09* (`melee_synced:256`, ped dead at 4.63 s); offline test `finisher_press_host`. Stand-ins: the focus reward rate, the request's effects, the hero's alignment (the melee's stand-in manager).
- Web Whip, round five merged (claude-yankport): HeroStateWebYankAndThrow's enter, update, exit with the launch, batches and message handler for the processor and the Local (oracles 7M and 13M cases, 0 mismatches; 6 of 7 lead mutants caught, the seventh an untested equality boundary). Not hosted: the four phase virtuals and the base's enter are round six, running. Evidence: `docs/log/claude-yankport.md` "Round five", "Lead review of round five".
- Take dev/airfire-1 (five HeroStateAirFire entries; `re/specs/gadgets/air_fire.spec`, fight.py step `jumprb`) for hosting the ported air shot. Evidence: `docs/log/claude-phase1.md` section "(15)".
- The hosted melee runs on MSM2's SyncedAnimManager (claude-syncanim round seven, reviewed and merged): the manager's creation from the state's descriptor is ported (0x369c1d0, 0x16ec130, AddParticipant, the game class's GuestFlags / Detach; syncanim_init_oracle 1M cases, 0 mismatches; replay on the 22 recorded hero Starts of dev/syncanim-host-1 / -2; 3 of 3 lead mutants caught by oracle and replay), and HostMeleeSynced uses HostSyncedAnim for the hero's motion and the guest's placed transform; the guest-anchored alignment stand-in is deleted. Live: two-ped melee and the finisher, no fatal. Evidence: `docs/log/claude-syncanim.md` "Round seven", "Lead review of round seven, and the melee live on the manager"; sessions melee-mgr-20261011-*, finisher-mgr-20261011-*; offline test `melee_manager_host`.
- Afternoon of 2026-10-11 (no worker running at its end; evidence in `docs/log/claude-phase1.md` sections "(16)" to "(23)" and the workers' logs):
  - Ped reactions now play on GTA peds. Until main cad32f240 GTA showed only the first frame of every reaction clip the bot host played (the per-frame phase went to the player's task slot, not an AI ped's), and a synced melee guest was not moved by its clip. Both fixed (claude-enemyfin, `docs/log/claude-enemyfin.md`); melee_manager_host's Kill_v23 scenario; live sessions fin-ok-20261011-172703, re-melee / re-surv / re-kick / re-wall-20261011-1735..1737 with sheets looked at.
  - Finisher feel: the time scale system ported (`port/timescale`; who posts the slow-motion event per move is a stand-in), the finisher camera is MSM2's anim camera mover ported (`port/camera/anim_mover.cpp`) and hosted on the hero's sync anchor; the hero stays in view on Kill_v11, v13 and v23 live. Stand-ins listed in `gta/plugin/src/msm2host/anim_camera.h`.
  - The air web shot (HeroStateAirFire) is hosted (`airfire_host`, `state_air_fire_replay`); its slow motion is not.
  - Web Whip state ported through round seven (claude-yankport); not hosted.
  - Ours (no MSM2 original): a strike on a car dents the struck face, breaks its window and nearest door and shakes the camera; a weakened car (engine < 400, tank < 700 or burning) explodes at its landing.
  - User verdicts from `~/Desktop/trevorswing-feedback/`: car strike v2 "way better", weakened car explosion "great, it looks good."; finisher side by side: "the ped ... just still" (fixed, v2 delivered, no verdict yet).
  - `tools/capped.sh` (8 GB cap, no swap) for every test, oracle, replay and script an agent runs, after a runaway replay had systemd-oomd kill the desktop app twice (AGENTS.md "Memory cap").
- Evening of 2026-10-11 (evidence: `docs/log/claude-phase1.md` section "(24)", `docs/log/claude-finisher.md` "Round ten" and its lead review):
  - A finisher's hero and ped run on one clock: the synced guest advances by the hero's frame time, and the host's frame clock averages real intervals with the time scale applied after (before, a knock-out's slow motion left the ped 0.36 s behind the hero and the hero 0.15 s ahead of real time). Kill_v23 live against the take (dev/finisher-feel-3 at 9410): the pair lands on the take's frame, 0.27 m apart (take 0.26 .. 0.35 m). melee_manager_host has a slowed-world scenario.
  - Kill_v13 and Kill_v23 get no slow motion (the take's global scale is 1 for both); the other moves keep the stand-in window.
  - Finisher camera round ten merged: the camera clip's lens curve ported (clip_variable_oracle 1,323,296 cases, 0 mismatches; 29 of 30 worker mutants and 5 of 5 lead mutants caught) and hosted; the blend back is the follow camera's activation from the anim camera's view (no empty view live on Kill_v23).
  - User on the side by side 03 v2 / v3: the ped "placed wrong" at the landing (fixed, the clock), then "the moment the kick lands looks different. spider mans lands on their chest": open. Measured: the hero is 0.65 m low at the kick (0.47 / 0.78 / 1.10 m at frames 54 / 60 / 66 where the take has 1.12 / 1.42 / 1.74); claude-syncanim round eight is on it, with the manager's mid-move anchor events.
  - The kick height is fixed (claude-syncanim round eight, lead review in its log): the finisher actions' HeroStateType stand-in carries the class's default image (anchor kind 1, mode 2) instead of zeros; live the hero is 1.11 / 1.41 / 1.72 m up at frames 54 / 60 / 66 of Kill_v23 (take 1.12 / 1.42 / 1.74). User on the side by side 03 v4: "yes now looks good".
- 2026-10-12 (evidence: `docs/log/claude-phase1.md` sections "(25)" and "(26)", each worker's log under "Lead review"):
  - The finisher's slow motion is the clips' own TimeScale events (hero clip and camera clip), read from the install: two event readers had dropped them (the payload offset is a u16). MSM2's channel rule (0x10b7ac0: kHeroMeleeKill in a killing move) and cancel (0x2daf240) read with IDA and hosted; the hero runs on the scaled clock. finisher_feel_host reproduces the takes' nine windows; live Kill_v11's windows start at +13 / +128 frames (MSM2 +12 / +128), Kill_v6 +55 for 19 frames at 0.15 (MSM2 +53 / 20 / 0.15).
  - An action node without a HeroStateType carries MSM2's default WAMHeroStateType_Synced (0x24e070, 0x288c420): the host gives it to all 19 such nodes. The ground stealth kill (X behind an unaware ped) runs live: Stealth_Kill_v1 / v2 with the matching victim clips; the awareness answer for GTA peds is ours.
  - The Web Whip runs live on an armed ped (state 1.72 s, the pistol taken, Trevor's whip clips, a web line); its target side (the ped's reaction, the weapon's flight) is not MSM2's yet.
  - Web lines are drawn in hosted melee moves (StartWebLineEvent family ported; Kill_v23's cine web is a straight-rope stand-in).
  - Ranged targeting: candidate add, stages 2, 7, 8 ported (oracles 1M cases, 0 mismatches; 3 lead mutants caught); not hosted.
  - Hit pause: measured in take dev/hitpause-1 (the clip time of hero and target stands still for the pause's real-time duration), ported (hit_pause_oracle 1M cases, 0 mismatches; replay on the take 229 checks, 0) and hosted: live the hero's clip holds 3, 4, 4, 5 frames on the hits of a ground combo. Not hosted: a flung ped's own wall pause, the enemies' attack pauses.
  - The whip's target side (late 10-12): the weapon is carried on the web and thrown back as the final blow (the ped flung, dead at 1.66 s live); the hold point, flight and strike are ours until MSM2's are read.
  - Ranged targeting round five: stages 1, 1b, 3, 4, 5 and the driver ported (six oracles, 1M cases, 0 mismatches); the host still uses the stand-in pick.
  - Tools: an IDA database of the exe with `re/ida.sh` (cross-references, callers, Hex-Rays), `re/image_find.py`, `assets/scan_assets.py`, `assets/clip_events.py`.
  - Feedback folder: 03 v4 accepted by the user on 10-11; 04 (Kill_v11 slow motion) accepted on 10-12 ("the clip is great. passed."). The user keeps the stealth takedown and the awareness rule.
- Nothing here is verified. No row is promoted.

## 2026-10-11 — web shooter in the host; yank, finisher and synced-animation references; ports merged

- RB web shooter in the GTA host (main d573ecd8a): `HostWebShooter` (`gta/plugin/src/msm2host/webshooter.{h,cpp}`). MSM2's own ported code runs the hero side: HTM +0x688 / +0x690, HeroStateStationaryFire and its Local, the weapon manager accessors, and HomingShotMotion's step on each shot. Stand-ins (labelled in the code): the weapon between the RB press and the hero state, the shot's creation / move / collision segment, the aim tracker's yaw and pitch, the ranged target, the shot's look (a line), and the target's side (web status adds up, three hits web a ped for 4 s, held against a wall within 2.5 m). HeroStateAirFire (RB in the air) is not hosted. The charged shot is not implemented.
- Checked in the kept GTA game: webfire-3, webfire-5, webfire-6 and two side-target runs; no fatal. Trevor enters the fire stance, shots hit and knock the ped, three hits web a ped, and the stick takes him out to Run.
- Ports merged with exe oracles at 0 mismatches: the shot's flight (IssueCollision 0x361a0a0, HomingShotMotion vf53 0x3624b50, ShotMotionWebShooter vf60 0x1666be0; 1M cases each) and the hit (ShotWebShooter vf48 0x1692700 with the damage tier pick 0x364b010, vf27 0x1691d40, BasicBullet vf27 0x36076c0; 1M cases, 14M checks; replay of 8 recorded hits).
- Reference takes: dev/webshot-1 and dev/webshot-2 (8 shots, 8 hits); dev/webshot-3 (21 shots and hits with the target side: web status tracker 13 calls, hit react 6, one wall stick).
- In progress (a worker): the target side (the DamageEvent build, StatusEffectTrackerWebbed, the react and BotStateWallStuck). Not started: the weapon's try-fire decision, firing states, fire and shot creation, ammo recharge.
- Web yank and synced throw, ported with exe oracles at 0 mismatches and merged: HTM +0x268 0x110d4b0 and +0x480 0x1120e60 (1M cases, 5M checks; replay of 5 recorded calls); six functions of HeroStateSyncedThrow (processor vf10 / OnEnter / OnExit, Local vf10 / CheckTransitions / OnExit; 6M iterations, 31M checks).
- Not ported yet (a worker): the throw's manager setup, both batches, the Local's OnEnter and message handlers. HeroStateWebYankGeneric is located (slot tables written). Reference takes: dev/yank-1 (four WebYankGeneric, one SyncedThrow of 120 frames) and dev/yank-2 (three WebYankGeneric with the enemy side hooked).
- Finding: in this save a held Y pulls the enemy to Peter (WebYankGeneric) or throws him (SyncedThrow). The weapon disarm did not occur and is not identified yet. Nothing of the yank is wired into the GTA host.
- SyncedAnimManager, round three merged (`docs/log/claude-syncanim.md`): PushApart, FinishParticipant, ParticipantOffset, the game class's vf10 / vf11 / vf12 and the participant motion 0x369f210 with exe oracles (7M cases, 34.0M checks, 0 mismatches), an update replay on dev/syncanim-env-1 (677 updates, 0 mismatches) and a motion replay (290 of 659 calls compared, 0 mismatches). Not ported: OrientationHints 0x36a1160. Not wired into the GTA host; HostMeleeSynced's stand-in is still in use.
- Finishers: recon merged (`docs/re/finisher.md`, `docs/log/claude-finisher.md`): the path from Y+B to the move start and its gates. First reference take dev/finisher-4: two finishers (move starts at record frames 4380 and 5686, each spending two focus bars). The take holds Peter's health, focus bars and finisher count through the hook's new `copy` action. Port not started (waiting for a worker slot): WAMFinisherStateTracker, AddFocus, CanFinisherKillTarget, the manager's finisher call. Takedowns: recon only (the ground takedown is a WAM move on the melee tap).
- Ranged targeting (`docs/log/claude-rangedtarget.md`): all reviewed ports are on main (oracles rerun 2026-10-11: 14 oracle targets, 1M cases each, 0 mismatches). Remaining per its Handoff: the aim-mode setup 0x10e1bd0, candidate add 0x10d8de0, stages 1-5, 7, 8, the pipeline 0x10e5a40, the collider / resolver and the aim manager. The GTA host still uses the stand-in target pick.
- One-hit strike on vehicles (`docs/log/claude-phase1.md` "(3)"): in the kept GTA game one ground hit throws a Rhino tank 32.6 m and a Maverick helicopter 94.9 m. This is ours, not MSM2's.
- Take tooling (`docs/log/claude-yank.md`): `harness/fight.py` reaches the yard's hunters at the first step (mounted guns skipped, sprint at obstacles); hook spec action `copy`; specs enemyreact/health.spec, focus.spec, picks.spec (graph hooks inside the hero's pick), synced_throw.spec, web_yank_generic.spec, finisher_gates.spec, gadgets/shot_target.spec.
- Verification run on test set `testset.1011-0151` at head e44d189 is still running (31 of 35 sessions done at 05:46). Its result is not in yet, so no pass count from it is given here.
- Nothing here is verified. No row is promoted.

## 2026-10-10 (evening) — games reinstalled; enemy reactions, spider sense and combat audio merged; one hit per enemy; strikes; faster in-game loop

- Games reinstalled. MSM2's repack installs v1.130.1; the port is built against v1.131.0, so `_Update to v1.131.0/` is copied over the install (`~/Games/install-msm2.sh`): seven oracles crashed before that copy, all pass after it (spider sense 3.5 M, threat queue 2 M, threat windows 4.1 M, air hit react 6.5 M, wall flop 2.4 M checks, 0 mismatches). GTA: the RUNE ISO extracted with 7z (no mount), installed by `~/Games/install-gta5.sh`, then Crackfix and ScriptHookV copied in.
- The plugin asks GTA for its active IPL groups itself (84b44f3ea; no `ipl_active.txt` input). `outfit_save.json` is recorded at boot when missing (dc1d02cd8).
- Faster loop: one kept GTA game (`session.py --keep` / `--attach`, f85ae7727); `gta.sh reload <tree>` hot-swaps the plugin in 66 s (build + swap), then `combat_check.py` runs in 20 s.
- main 65f13d527 contains claude-enemyreact (26 of 27 commits by patch-id; the 27th is on main as 2dfdcf2b1, same subject, rebased), claude-audio-combat (5 of 5) and claude-spidersense (15 of 16; a367003eb is fdf8a175b on main).
- One hit per enemy (main 59a52cab5): combat-p1-20261010-225452 (kept game): ped 1 dead at 0.68 s, ped 2 dead at 1.81 s, one press each; enemy starts 2, joins 2, ragdolls 2; no fatal.
- Health pool 1100 (246d91d02, ten times a ped's): 12 pistol hits took it to 928 (14-19 each).
- Bullets dodged (threat-dodge-0.45-20261010-230645 and -0.25-230710): pressed 0.45 s / 0.25 s after the ranged warning, 6 of 6 attacks dodged in each run; health lost 42 / 34 against 223 without dodging; no fatal.
- Conduit fix (01db01282): a GTA bullet's DamageEvent threw "enum 0x7866b774 has no value 1" (threat-a-20261010-225706, 5 fatal hand-backs). The Knockback enum now takes KnockbackLevel's names; this is a STAND-IN (conduit_reflect.py).
- Strike on vehicles and objects, ours and not MSM2's (20e8cfc85): strike-car-20261010-231042, a parked blista flew 47.9 m with engine health 0, no fatal; the numbers are a first guess. threat_check --melee (threat-melee-20261010-231111): 8 melee registers, no fatal.
- Traversal smoke at the Maze Bank plaza (run, wall crawl, wall run, fall, jump land): no fatal.
- Not done: the halo texture (build data/gta/spidersense/trevorswing_fx.ytd, then a cold boot); the dodge roll does not yet turn toward the shooters; the outfit check on the boot screenshot; what MSM2 picks for a killing blow and whether bodies fly; swing kick and air melee do not strike; helicopters and tanks untried; web yank/throw, RB web shooter, ranged targeting, finishers and takedowns still open.
- No new test set yet (`testset.1005-0709` was lost in the reinstall): nothing here is verified.

## 2026-10-10 — machine reinstall; Codex swarm stopped since 10-05 (docs catch-up)

- Machine reinstalled 2026-10-10 (CachyOS/KDE to Omarchy/Hyprland; `.agent/OMARCHY-MIGRATION.md`). Kept: the repo (124
  branches, 5 stashes), `.agent/`, `volumes/`, most of `data/` (recordings, anim, engine cache, gta tuning, msm2/re/gta-re,
  tools, audio, saves), `~/Games/{msm2-dl,gta5-dl,prefixes,tools}`, and five worktrees (claude, claude-audio,
  claude-enemyreact, claude-polish, claude-spidersense).
- Lost: the game installs (`~/Games/MSM2`, `GTAV`, `GTAVb`; to be reinstalled with `install-msm2.sh` / `install-gta5.sh`),
  test set `testset.1005-0709`, `data/gta/{gta5b,sessions,ctl,buildsnap}`, scratch, screenshots, the merge queue `data/merge`
  (queued work has to be queued again), agent logins.
- `tools/headcheck.sh` PASSES at a8c06268b on the new toolchain (clang 23.1.1, cmake 4.4.4, mingw GCC 16.2.0);
  `data/build-head/latest` published. The merge loop restarted 21:22 as user unit `trevorswing-merge`.
- No replay test runs until a new test set is recorded: every ctest that replays it aborts on the missing
  `data/recordings/testset`. So no new "verified" claim is possible yet.
- The Codex swarm was stopped on 2026-10-05 01:01 (root `STOP`: gpt-6.1-sol rejected for ChatGPT-account Codex since
  10-05 00:16). Work since then is Claude workstreams on `claude-*` branches (logs in `docs/log/claude-*.md`).

## 2026-10-07 — MSM2 sounds on the host; weapon wheel and swap; strike camera; live-play fixes

- Audio, approach A: MSM2's own Wwise 2022.1 runs in GTA's process from the install (863bde9ca: mapping, TLS, static init
  limited to the Wwise libraries); hero audio posted from the hosted states (3e4a48563, 85c8e61e2, 3b25c361d). Checked
  against MSM2's posts (`gta/harness/audio_posts.py`) and side-by-sides (`audio_sbs.py`); `docs/log/claude-audio.md`.
  User asked for wind, suit and web sounds and MSM2 sounds in general (625dafcdc, AGENTS.md).
- Weapon wheel: GTA's wheel works over MSM2 mode on the ground and in the air (6131997da); a fists pick enters MSM2 on
  LB release (81360e5cf; `docs/log/claude-swap.md`). Clip changes in MSM2 mode (d6bf7f771) were reverted by 9ab982feb:
  InitAnim 1 fatal in 2 of 3 peter_fall_landing_perch runs; to be redone.
- Web strike: ground strike hosted (be025f528); MSM2's strike camera mode 0xb drives the camera in GTA
  (`docs/log/claude-gadgets.md`, "10-07 00:40" section).
- Point launch: the button prompt manager's slot 14 ported in place of the stand-in (e5b76846f,
  `docs/log/claude-pointlaunch.md`).
- Live play: no hang dump (227b26487: pausing GTA for 3 s fired it and its thread unwind crashed the game); Options/Start
  opens GTA's pause menu (d06e0ff32).

## 2026-10-06 — Phase 2 dropped; Phase 1 on foot with fists (ground, combat, hit reactions, webs, wings, menu)

- User decisions (AGENTS.md): Phase 2 redirected (b1a40c3dc, 12:56), then dropped (df73f95dc, 15:33). Phase 1 becomes
  MSM2 always on with fists (34caf5c3d); death/damage split (56d6000ab); every GTA ped an MSM2 enemy (2fd1d3a1e); combat
  state only once a fight begins (c46f43856, a9ba2911d).
- Ground: d88f15571 (14:14) deletes the grounded hand-back; GTA takes the ped back for death, arrest, vehicles, weapons,
  phone (`docs/log/claude-ground.md`). Settings menu with control modes: 621e695dd (16:31), docs/menu.md (5ff4f9844).
- Combat: HeroStateMeleeSynced ported (b5ff9f67e) and hosted on GTA peds (7f4657457); combat words per fight (a9ba2911d);
  `docs/log/claude-combat.md`.
- Hit reactions: GTA's hits become MSM2 DamagePackets (aec800c3c, 19:34); reactions leave from every hosted state
  (3d40f24be, 22:16); `docs/log/claude-hitreact.md`.
- Webs and wings: air web strike hosted (ad0d7440c); MSM2's web wings mesh on Trevor (82984f60c); the glide climb
  (103d5d59a). Fuzzer with hang detection (427987d5a); `docs/log/claude-wholemap.md` GTA checks (3ee972556).
- User verdicts (`docs/feedback/2026-10-05-batch-perch.md`, parts 9-14): accepted handback-2, dodges, wings climb,
  handback-3 except peter_fall_landing_perch, ropes, ground (open items). Not accepted: air_tricks standing in a hosted
  fall (F1: a drunk-switch script's TASK_PLAY_ANIM ended the host's clip; fix in host.cpp, `docs/log/claude-freeplay.md` "2026-10-06 (3)"), web lines during dodges (D1), glide hand pose (P1),
  peter_fall_landing_perch wall run and crawl (C1, C2).

## 2026-10-05 — whole-map volumes and ledge paths; play-build fatal hand-back; fuzzer; user verdicts

- Whole map: the GTA plugin reads the whole map's swing volumes (93,776) and ledge paths (156,191) from
  `TREVORSWING_VOLUMES` / `TREVORSWING_LEDGEPATHS` (acf985a64, 23:36; tiles c0a9d86cf, 23:30; sea-bed volumes dropped
  e7ef91de4, 23:43); `docs/log/claude-wholemap.md`.
- Play build: an exception in the tick is a fatal hand-back to GTA, not a crash (`docs/log/claude-freeplay.md`). The
  free-play fuzzer found live-input fatals (ff95ca760, 22:26). Hand back on Idle/Run only on the ground (d7b9b2d29, 20:12).
- Variants and states: the air_sling baked variant is played (8c71fb6fc, 22:09); slingshot web flicker fixed (69061c892,
  22:37); pivot clip no longer holds at time 0 (2004d5896, 23:48); a first ground wall-crawl entry segfault at the
  hand-over fixed (73ff9a040, 23:25).
- User verdicts on the board, 10-05: ACCEPTED peter_fall_landing 04 (landfix-fall-landing-20261005-092422, main 91b399b0f;
  05 accepted with a note); perch hands; F charge-jump fall; web rendering look; peter_zip_wings_perch; peter_wallcrawl_perch.
- The Codex swarm's root `STOP` was written at 01:01 on 10-05 (see the 10-10 entry).

## 2026-10-04 23:32 — vehicle-runtime actual AssetHeap backing

Lead's reached pending→loaded Actor load needs real AssetHeap allocation/free.
Authored2af4356..441b startup+mode4 adapters published17a3890f0; guard correction
fba9355ae Linux/Windows+8/8 shared CTestsPASS3.25s. Original selected stage+17
helpers:288 state/range/size/payload checks/1195555 bytes0 on independent real OS
heaps,6 Small+6 Large alloc/free. Eight original mode4 wrappers20k/4000090 with
controlled OS responses; retained heap146310 and Dynamic230/16.95GB0 unchanged.
Actual installed mode0→4/flags4660/budget1623195648 and zero native range preserved;
Character's physical PlatformHeap reused. First7/8 stale negative guard failure
saved; only unported-callback probe changed, numeric inputs/checks unchanged.
Lead931c consumes backing after Scratch/sharedDevice; Peter/Miles1160 rows each
rc0/playing1160/13 motion columns0diff. Lead viewed eight-PNG sheet: stand→charge
crouch→high jump→land/stand, Vulkan clean. Actual loaded Actor/Place, driving/IK
and Feel remain open. Evidence asset-heaps/shared/{ctest.log,complete.json}, lead
actor-asset-device/game/sheet.jpg and docs/log/vehicle-runtime.md.

## 2026-10-04 22:25 — vehicle-runtime authored Engine/Scratch settings input

Observed normalScratch2af3fa0 needs Engine.ScratchSize/Persistent; the prior host
had no Engine container. Native defaults/lifecycle+owned Engine/Event selector
source58572 published8b66; source-matching sharedbf8b62fd8 Linux/Windows+4/4PASS5.18s.
Each nativeportable30k/210222 whole-state/heap/order/metadata/body checks0 +16
whole91265B original/owned parses/6078 notices exact;65fields/11 original bodies
retained. Actual Scratch sizes read through metadata, no selected budget/profile.
Retained allocatorSource2 checks also0. Lead6bf557 then confirms actual Engine
container→moduleTLS/main→normalScratch→29-class registry: shared4PASS1.13s/new97
checks0; Peter/Miles1160rows each rc0/playing1160,13motion/state columns unchanged.
Actual loaded Actor/Place and Feel remain open. Logs engine-settings/shared/ctest.log,
lead actor-scratch/game/checks.log and docs/log/vehicle-runtime.md. Desktop22c7
remains complete; no repeat tests or new driving query family.

## 2026-10-04 21:50 — vehicle-runtime native Desktop startup prerequisite

Published22c7b062a Linux/Windows and6/6 shared testsPASS7.30s: each native/portable
Desktop20k roots/160020 whole-state/order/assertion checks0;845 actual original
create→default attachment→thread lookup chains,3028 allocations/3738 attachments,
115 assertions. All16 original bodies intact; canonical object and kernel4 tests
retained. Explicit name/security/shared/heap/hook/raw-input/clock providers remain
required. Same firstExpose bootstrap now has typed Desktop/handle APIs for Ambient;
its current actual sync probe still stops at World-owned common release26a10.
No live Desktop/boot-return/Actor/driving/Feel claim. Evidence desktop/shared/ctest.log,
details docs/log/vehicle-runtime.md. CMake rebase preserved peer units; one coverage
count guard fixed, all original/native comparison inputs and checks unchanged.

## 2026-10-04 22:18 — host-integration Phase1 native image/camera reference gap

Harness's new frozen15ab1061 Peter Fall/Swing reference has862 actual PAD/f64
rows. Actual1510 native Present→measured NVAPI remap→Vulkan queue/selected commit
→1052 encoded-image joins remove inferred image timing; shown rows0..860 are
continuous,last861 unencodedEOS remains unavailable. Own camera audit finds
one actual Primary context counter/basis for every Present and4904 whole0x530
source/copy plus B5-matrix comparisons exact; only196 NULLworld/10746 NULLsource
branches lack dumps,0 selectedPrimary gaps. Native1199 Follow query pairs also
prove actual enabled/radius/margin settings with0 lineage errors. Viewed new
9-sheet:Peter perch/jump/Swing/dive/crouch-land/stand. No runtime/tuning/filter
changes and no Feel acceptance; the next confirming run is harness's exact862-row
GTA host on publisheddc8a5b22a/entry118, preserving old failures and using no old
split. Details docs/log/host-integration.md and camera/*remap_1004*.json.

## 2026-10-03 11:12 (engine-traffic) Traffic boot-state capture

- init_5 on gta5b: 31 paired init calls, 62 snapshots, 141 readable global page runs each; init order/types equal init_3/4. 1,749 eight-byte samples, 924 differ from installed-file initial state; 395 already changed before the first snapshot. Reports in data/scratch/engine-traffic/init5_*.txt, docs/re-gta/skeleton.md. Intervals and static stores locate candidates, not executed writers.
- Contact sheet data/screenshots/gta/init_5/contact.jpg inspected: boot screens, then Trevor idle in underwear at Legion Square. Boot diagnostic only; game stopped and lock released.
- Preserved traffic_22/23 re-lift committed dfddd3fa. Stopped private-build evidence on traffic_17/21/22/23 is recovered; published-head rerun follows merge. traffic_24 has two unlifted paths and stays unverified. Runtime init remains with engine-ambient, vehicle model registration with engine-vehicle.

## 2026-09-30 15:40 — Kickoff

- Read `GOAL.md`, `AGENTS.md`, `docs/ENVIRONMENT.md`.
- MSM2 binary survey (`~/Games/MSM2/Spider-Man2.exe`, 192 MB): plain MSVC x64 PE, no packer or DRM
  sections (`.text` 0x5297b1c bytes, full `.pdata`). The crack patched bytes relative to the
  `Spider-Man2.rne` backup (first difference at file offset 70976513).
- `strings` finds 27,192 MSVC RTTI type descriptors and `__FUNCSIG__`-style profiler strings naming
  traversal code, e.g. `Hero::SwingCollider::IssueSwingLineTest`, `SwingPointHunter::IssuePotentialValidationTests`,
  `Hero::SwingCornerCollision::StartPathCollision`, and state names `HeroStateSwing`, `HeroStateSwingJump`,
  `HeroStateSwingCorner`, `HeroStatePoleSwing`. Locating the traversal code by string and RTTI xrefs is viable.
- Created `PENDING.md` and the repo layout. Launched parallel workstreams (see `PENDING.md`, "Workstreams").
- MSM2 imports `VERSION.dll`: the hook DLL will be a `version.dll` proxy loaded with `WINEDLLOVERRIDES=version=n,b`.
- Wrote `docs/AGENT_BRIEF.md` (hard rules, machine sharing: each agent stops only its own gamescope by PID,
  in-process input injection preferred over a global uinput pad).
- Five Opus 5.5 subagents started: MSM2 harness + hook DLL (`harness/`), MSM2 static RE (`re/`, `docs/re/`),
  GTA harness + ScriptHookV plugin (`gta/`), GTA collision extraction (`volumes/`), MSM2 asset extraction
  (`assets/`). Each keeps an evidence log in `docs/log/`.

## 2026-09-30 16:25 — GTA collision extracted, first-pass attach volumes (workstream: volumes)

- Pipeline `volumes/setup.sh` + `volumes/run.sh` (about 2.5 min): CodeWalker.Core (pinned `485d56b`, one
  Linux path patch `volumes/codewalker-linux.patch`) derives keys from `GTA5_Enhanced.exe`, reads gen9 RPFs,
  extracts static bounds + embedded prop collision for x∈[-1100,700], y∈[-1500,100]. 323 ybn files, 6,389
  props, 12.47M triangles (11.62M default world state), 0 load errors. Output `data/gta/collision/`.
- Landmark check (`data/gta/renders/landmarks.json`): Maze Bank Tower roof z 325.1 (matches known roof
  ~326), FIB/IAA twin roofs both 265.9, Mile High Club crane top 305.2. Renders in `data/gta/renders/`
  (reviewed `persp_from_south.png`: downtown skyline correct).
- Features `data/gta/features/`: 96,670 edges, 79,343 vertical corners, 6,712 poles, 1,515 building boxes.
- First-pass volumes `data/gta/volumes/gta_swing_volumes_v0.npz` in MSM2's 116-byte SwingVolume layout
  (decoded by the assets workstream): 8,205 facade panels, 505 boxes, 4,640 pole tops, 1,489 tree tops.
  Median 71 volumes per 130 m tile vs 112 in MSM2 Midtown. Reviewed `volumes_v0_core_3d.png`.
- Commits `6b7c5d5`..`65c3e19`.

## 2026-09-30 19:25 — State after first wave; GOAL revised to two phases

Evidence from the workstream logs (`docs/log/*.md`), reviewed by the lead:
- MSM2 harness: `harness/msm2.py boot` reaches gameplay in 50.6–54.0 s (5 runs); the Midtown save starts
  the hero at a bit-identical position on two boots (`data/recordings/midtown_start_1/2`). Pad input is
  injected by hooking `XInputGetState` (game polls it exactly once per frame). Simulation dt is variable
  (smoothed/capped f64 at `img+0xc10e6e8`); recordings store it per frame. MSM2 lock and one-shot
  `msm2.py record` added (commits d19f850, d384e55). Test set: 9 sessions defined in `harness/testset/`,
  4 recorded before the run was interrupted.
- RE: 151 functions documented in `docs/re/functions.md` (swing physics, state machine, release, attach
  scoring, web-zip, point launch, camera, config map). Traversal code uses AVX scalar floats, no FMA, no
  rsqrt/rcp; engine acos/atan2/sin/cos are in-house double-precision; CRT math is imported (under Proton
  this is Wine's builtin ucrtbase, confirmed in the prefix).
- Assets: toc/DSAR/dag reader, 4,544 configs dumped, hero skeletons (233/235 joints), 727 Peter / 902 Miles
  swing-related clips to glb with root motion (Blender check max error 4.4e-05 m), baked SwingVolumes decoded
  (100,280 volumes city-wide).
- GTA: boot to Trevor downtown in ~74 s using a legacy 100% save (RUNE stores saves under
  `C:\users\Public\Documents\Socialclub\RUNE\...`); plugin with hot reload, raycasts (dummy traffic has no
  collision), self-integrated rope swing demo landing on a roof (`data/screenshots/gta/swing_*.png`).
- Lead: CMake/CTest skeleton, TSREC001 C++ reader (`tests/common/recording.h`), `smoke_dt` 1236/1236 PASS
  on `swing_from_midtown_save` (the older `swing_spec_midtown` used a different dt source and was dropped).
- Subagents were lost twice when the lead session was interrupted; orphaned GTA and MSM2 instances were
  stopped and the MSM2 lock released. Agents now keep a handoff section in their logs.
- GOAL.md revised: end state is a standalone engine (Phase 2); Phase 1 step 3 (port + differential tests)
  is the current priority. `PENDING.md` rewritten to cover both phases.

## 2026-09-30 19:40 — Second wave: 14 parallel workstreams

- Step 3 porting started in parallel: math (engine math + Wine ucrtbase CRT, oracle-execution sweeps),
  port-swing (UpdateMotion/Physics), port-state (state machine, release, swing jump, ground→swing entry),
  port-attach (SwingPointHunter, flag semantics), port-zip, port-launch, port-camera.
- msm2-harness finishes the 9-session test set, re-records it when porters add specs, adds video capture
  and a side-by-side tool. gta integrates the port library into the plugin (mingw), host adapter and mode
  switch, cross-game table. anim proves the ycd route and retargets clips. volumes finishes v1.
  re-traversal locates the full traversal set (step 7). Phase 2 started: engine-world (importer + first
  Vulkan renders), gta-re (GTA static analysis, oracle recorder, locomotion).
- `docs/AGENT_BRIEF.md` now has game locks, porting/test conventions, oracle execution of pure functions,
  and handoff rules. Table of workstreams in `PENDING.md`.

## 2026-09-30 21:25 — Test set recorded; first suite run on it (lead)

- Test set: 9 sessions in `data/recordings/testset/` (corners_turns, falls_landings, high_swings, hitches,
  low_swings, peter_zip_wings, point_launch, swing_jump_chain, web_zip), listed in `tests/testset.txt`
  (commit 84bd340).
- Full build 0 errors; `ctest` on the 9 sessions: 12 of 38 tests pass. Passing: smoke_dt,
  swing_physics_oracle (original Physics code run on Linux reproduces recorded calls), swing_shadow,
  swing_motion_shadow, attach_oracle, camera_mover, launch_velocity, launch_motion, launch_flight,
  zip_exit, zip_driver, zip_enter.
- Most failures report 0 checks: the test set was recorded before those workstreams committed their specs
  (state-machine, camera, math, later swing hooks). A re-record with the current spec union is needed.
  Real mismatches remain in e.g. zip_duration (1 of 63), math_oracle (3 functions with mismatches).
- Not yet "verified" for any system: that needs every test of the system passing on all 9 sessions with a
  test set that contains its hooks.

## 2026-10-01 01:55 — Core ported on dev sessions; 18-session test set; switch to swarm (lead)

Evidence from the workstream handoffs (`docs/log/*.md`); "dev exact" = 0 mismatches on dev sessions only.
- Test set re-recorded 00:50–01:36 with the union of all testset specs: 18 sessions (15 Miles, 3 Peter),
  0 failed, promoted in `tests/testset.txt`. Full-suite table: testset-verify on the board.
- Step 3, all dev exact unless noted: math 73 oracle tests 0 mismatches incl. NaN payloads, exhaustive over
  2^32 for 1-argument functions (BasisFromDir UB fixed, large-argument SinCosF ported); swing tick
  UpdateMotion + Physics end to end (`swing_physics`, `swing_motion`, `swing_motion_variants` with mutated
  pre states); state machine (swing start/exit/update/enter/release/jump, Jump and Fall air
  CheckTransitions); SwingPointHunter per-frame entry + SwingCollider (`attach_rec`/`attach_oracle` on all
  stages); web-zip (15 tests on port-zip-8/-10); point launch incl. selection (`launch_select` 9,442,378
  checks; `launch_tm` exact on 17 test-set sessions); swing camera for modes 1/2/3/6/7/8/0xf and the mover
  (every camera test exact on dev/camera-dev9).
- Step 4: RT handover to the ported Jump/Fall air CheckTransitions; falling screams, landing grunts and
  near-miss lines through GTA's speech on GTA's code-level conditions (`docs/re-gta/speech.md`, session
  voice7); vehicle jolt calibrated (cal11, cross11); oracle shots 132 PNGs; `padscript` replay (e1ec0bf).
- Step 5: MSM2 anim driver variables ported (`anim_swing`, `anim_vars` 287,040 checks, `anim_zip`); blend
  rule 0 mismatches over 200 requests; 155 retargeted variant clips play in GTA.
- Step 7: swing corner, slingshot, charged jump, swing-fail dive, player dive ported, dev exact; web wings
  decompiled; all 14 abilities located.
- Phase 2: timecycle → lighting constants 339,633 values 0 differences; deferred renderer from GTA shader
  bytecode (G-buffer, CSM, sky, fog, tonemap); GTA locomotion ports `gta_io_norm`/`gta_mbr_set` exact on 9
  GTA sessions; LS LedgePaths (8,732 paths) and v1 volumes (10,231).
- GOAL additions: Trevor pinned in underwear; screams via GTA speech; free-fall handover; "Feel" acceptance
  (no traversal row above "ported" until the side-by-side video exists). `PENDING.md` rewritten to match.
- Work moved to a swarm of `cursor-agent` processes (17 running at 01:45). Lead added `tools/headcheck.sh`
  (clean worktree build of HEAD: all 68 test executables, engine, mingw plugin): PASS at 30ba592.

## 2026-10-01 02:35 — Core exact on the 18-session test set; ported swing runs in GTA (lead, from board evidence)

- testset-verify run 1 (all 65 ctest tests at 8f200c1, 18 sessions, `docs/log/testset-verify.md`,
  `tools/verify_run.sh`, `tools/verify_table.py`): 45 tests 0 mismatches with checks on the test set.
  Owner reruns on the same 18 sessions, 0 mismatches each:
  - swing (swing-port): swing_physics 5,153,252 checks; swing_motion 5,221,811; swing_motion_oracle
    5,392,673; swing_physics_oracle 5,153,252; swing_motion_shadow 10,762,544; swing_motion_variants
    83,445,413; swing_shadow 1,495,159,989.
  - state (state-port): 14 of 15 state_* tests (e.g. state_swing_exit 422,993, state_air_exit 1,749,977,
    state_air_motion 2,288,845). state_fall_proc had 4 mismatches (graph +0x74 bit 2 set by anim var
    setters); fixed in cafcd6d, 0 mismatches on dev/port-state-dev5; it needs the next re-record.
  - zip (zip-port): all zip tests, e.g. zip_fan 3,894,253, zip_fallback 1,430,719, zip_aim 185,079.
  - launch (launch-port): 6/6 launch tests (select 649k–5.36M per session; velocity/motion/flight/enter
    only in the 4 sessions with launches).
  - attach: attach_rec 12.75M and attach_oracle 261M checks on 18/18; attach_host 7,879,045 checks.
  - math_rec: 19,675,226 checks.
  - abilities: swing_corner 114,402, charge_jump 308,975, dive 44,566, slingshot after a test fix.
  - anim: anim_swing 102,788 and anim_zip on the test set alone.
- Open on the test set:
  - camera_position/camera_frame: 1 frame in zip_wall, a blend start missing.
  - smoke_dt: peter_zip_wings recorded calls before its first FRAME record; recorder fixed in ce071b7.
  - anim_vars has no test-set evidence (callers filter).
  - 61 hooks are never called in any session (posted per owner on the board; owners are justifying or
    adding pads).
- Status stays "ported" for traversal rows until the GOAL "Feel" side-by-side exists.
- Step 4: swing-host's 42c732a runs the ported swing in the GTA plugin in place of the stand-in. It uses
  the ported state machine, UpdateMotion, anim driver update and attach-port's HostHunter. Tuning comes
  from testset/high_swings. airtest ALL PASS; offline run over LS collision: jump -> 4 ported swings.
  In GTA, sbs_high_swings-20261001-021639: 15 entries/exits, one 68-frame ported swing. Still stand-ins:
  the camera, air motion (swing-host claim), floor queries (attach-port DropoffHunter, ported and oracle
  exact).
- New ports, dev or oracle exact: StickWorldDirection 0x144e060 (msm2-harness); DropoffHunter
  (attach-port, 15.2M oracle checks); LedgePath curves, loader and hunter list filler (volumes);
  web wings frame update and sub-steps (abilities, 11,644 checks); HeroWebZipManager and the zip context
  flags (zip-port).
- Phase 2: tse_game runs the msm2host traversal unchanged over EngineWorld (.tsvol + engine BVH
  collision): data/engine/game/run1/swing_street_engine.mp4.
- HEAD build check (tools/headcheck_loop.sh) caught a break at ede1eea (engine main.cpp, attach
  host_hunter.cpp); fixed at 426c735, 15 min later.

## 2026-10-01 04:10 — Host camera exact on recordings, airborne states ported in the host, first Feel videos (lead, from board evidence)

- Host camera (camera-port): `tests/camhost/camera_loop.cpp` (2c846f7) carries the whole camera frame
  in MSM2 order over each session: on the 18 sessions loop_ctrl 61,959, loop_b_mods 71,228, all mover,
  camera and collision checks 61,655, 0 mismatches (76 zip_wall perch passes wait for the 02:52
  re-record). HostCamera (71758fb) on dev/camera-set1: 12 checks, 0 mismatches; Follower parameter-set
  switch 0x105def0/0x1062ef0 located and ported. The lead's camera survey (c252877) found mode 8
  (SwingCam) on every airborne frame and no overrides in the set.
- Host air (swing-host, 7d10cca): Jump/SwingJump/Fall run the ported OnEnter, air motion vf41 and Update;
  the stand-in integrator is gone. Evidence: air_host 38,536 checks and tracker_fall_speed 20,742 on 18
  sessions, 0 mismatches. attach-port wired DropoffHunter into the host (a3ac13e); attach_host 18/18.
- Feel side-by-side (sidebyside): three renders (high_swings, corners_turns, the wall-free
  swing_jump_chain in `data/gta/sessions/sbs_*`), all on the 02:19 core. On swing_jump_chain the events
  match to within about 25 frames through four swings (Swing 130/154, SwingJump 192/189, 291/296,
  423/410), and the host runs about 20% slower (30.4 vs 24.7 m/s). Gaps: the first attach is late, the
  host freezes for one frame at swing_jump entry, and there is no reswing at 451. high_swings diverges
  at frame 209, where MSM2 wall-runs and the host has no wall run. Display latency changes per boot
  (30–82 ms), so it is measured on every run. Traversal rows stay "ported".
- New ports, oracle or dev exact: pad -> Input_Axis plus camera stick and triggers (msm2-harness,
  2M-input oracles); wall run Motion 0x1428000 complete (swing-port, 6,866,667 oracle checks); perch
  targeting setup, markup candidates and the frame chain (perch-issue, 13,242,752 checks on
  dev/perch-issue-1); launch segment filter, gather and post filter (launch-port, 9.7M checks on
  dev/launch-14); LedgeRef refresh (volumes); web wings state machine (abilities, 189,167 checks); MSM2
  anim graph runtime (anim-blend, 817f195). Air tricks are found on X (volumes).
- GTA side: the move-network MBR, params and clip rate are exact (gta-re, 75,731 checks on 9 ts_*
  sessions); a MoVE evaluator for onfoothuman.mrf exists; rage clip evaluation (engine-world:
  2,617,550,045 checks over 2006 dictionaries) and mover delta 0x1d36810 (73,400) are bit-exact
  against the original called in-process.
- Phase 2: engine-world spawned engine-render, engine-vehicle and engine-traffic (rows 2, 4, 5). The
  renderer oracle shots from 09-30 were wet from a loop-order bug; engine-render is re-capturing them.
- Test-set re-record with the 02:52 spec union: 5/19 sessions at 03:28, swap expected around 05:15. The
  HEAD build broke 02:44–03:08 (state CMake list); the lead fixed it in 4474ba9 and HEAD passes since.

## 2026-10-01 06:55 — Run 3 on the re-recorded test set: 67 of 122 tests verified (lead, from board evidence)

- Test set re-recorded with the 02:52 spec union and swapped in at 05:13 (msm2-harness): 19 sessions,
  65,578 frames, 42.38 GB. `tests/testset.txt` lists 18 of them: fall_rt150n is new, and point_launch
  failed its state check (its Swing minimum was lowered for the next set). Run 3 (testset-verify,
  `data/scratch/testset-verify/4493828/table.txt`) ran each test on each session separately. Result:
  VERIFIED 67, FAIL 13, ONCE 8 (oracles), ZERO 34 (no hooks in this set yet).
  - Verified, among others: swing_shadow 1,314,159,215 checks; swing_motion_variants 73,382,473; every
    swing, state swing/fall and transition test; attach_oracle 262,262,031; dropoff_oracle 287,442,517;
    15 camera tests (camera_swingcam 574,911); launch_select/insert/build; ledge curve/fill/update/build;
    the zip unit tests; input_stick 1,977,826 (StickWorldDirection verified); wallprobe_oracle 120,775,464;
    wallrun_oracle 188,400,006; math_rec.
  - At HEAD 4d71a4d, state_release, state_air_motion and state_fall_update pass on 18/18.
  - Still failing:
    - The 4 abilities tests abort on a post-record order at one shared address (patch from volumes;
      with it, all 4 pass).
    - anim_swing expects Bend's tail-called SetVariable to be skipped.
    - camera_frame and camera_step segfault on fall_rt170 only.
    - zip_host aborts on zip_wall.
    - gta_mv_network: 734 of 76,557 (in progress).
- Traversal rows stay "ported" until the Feel video. Next set (21 sessions, new specs) swaps about 10:30.
- Host: two GTA crashes in ported air states (sidebyside, 05:35 and 06:00). The lead ran the same host
  code offline under ASan/UBSan (corners_turns pad and 6 roof-edge falls with swing, zip, swing_jump and
  landings): 0 reports, and the runs also pass with a 64 KB stack. The fault is in GTA-only code; a crash
  handler that logs the RVA was requested from gta-host.
- Since 04:10 (board evidence, dev or oracle exact):
  - Host camera pieces: CameraTargetBlender, collision query, mode selection.
  - Point launch: processor, warp and the whole driver.
  - Air tricks, the tracker port and tracker update, wall run OnEnter, WallContourProbe/WallHunter.
  - Phase 2: GTA vehicle handling import, integrator 0xf27cf0 (8,393 checks equal to the original),
    traffic path queries and drive controls, night lights.
- Incident: at 05:56 earlyoom killed PipeWire and the test-set recorder. Four 2.8 GB difftests were
  running in parallel next to both games. The user restarted PipeWire at 06:40 and set the rule: one
  heavy test at a time. Enforced by `tools/heavy.sh` (abaf963), a machine-wide lock with a 16 GB
  MemAvailable floor.

## 2026-10-01 10:50 — GTA plugin crash root cause fixed; memory limits; new test set (lead)

- The ported-air crashes in GTA (05:35, 06:00, 06:4x, 10:38) come from the compiler, not from the port.
  gta-host's fault reporter (ceac68e) named core+0xa18d6 in msm2::state Motion. The instruction there is
  `vmovdqa %ymm0,0xb0(%rsp)`. mingw-gcc does not realign the Win64 stack (16 bytes) for 32-byte AVX spills
  (GCC PR 54412), so the store raises #GP (logged as addr -1) whenever rsp is 16 mod 32. Fix 108ef68:
  `-Wa,-muse-unaligned-vector-move` for MINGW. The core goes from 7,059 aligned vector moves to 0, with no
  change to arithmetic. headcheck PASS. Earlier, offline ASan/UBSan runs of the same host code were clean,
  which fits this cause.
- Memory: earlyoom killed PipeWire twice (05:56, 10:01) while heavy tests ran in parallel. The user put
  every agent in swarm.slice (now MemoryHigh 40G, Max 44G). `tools/heavy.sh` runs heavy commands one at a
  time and waits for slice headroom (92ba4af). Recording::load now maps rec.bin (6c3e300, attach-port).
- Test set swapped at 09:54 (msm2-harness): 21 sessions, 73,390 frames, 94.93 GB. `tests/testset.txt`
  lists 20 (air_tricks, point_launch and web_wings are in; corners_turns ended in the water 3 times).
  input_pad 4,013,286 and input_stick 2,181,965 checks, 0 mismatches: 'Pad -> Input_Axis' is verified.
  Run 4 (testset-verify) is pending.
- Fall handover side-by-side (GOAL): config `gta/harness/sbs/fall_rt170.{json,pad}` (024f2be), queued for
  the gta5 lock.
- headcheck: a lock plus no C++ module scanning (68a4a33), after ninja's dyndep assertion gave false FAILs.

## 2026-10-01 13:10 (lead) Crash fix confirmed, fall side-by-side, hero mix

- 108ef68 (`-Wa,-muse-unaligned-vector-move`) confirmed in GTA: gta-host demo9-20261001-120653 and
  sidebyside sbs-20261001-120916 (3 configs) ran to the end with no plugin fault; the earlier sessions
  without it crashed or faulted.
- Fall handover side-by-side: `data/gta/sessions/sbs_fall-20261001-120310/sbs_fall_rt170.mp4` (latency
  81.4 ms). MSM2 Fall 82, Swing 176 after RT at 170; host fall, seeded Fall 170, Swing 172, release 352,
  lands 406, no crash. PENDING row "in progress" (2d74723).
- Hero mix: the host is Peter-only (Peter tuning, peter.tsag/peter_root.tsr/peter_clips.tsv), so the Miles
  configs (swing_jump_chain, fall_rt170) are diagnostics, not Feel acceptance. Asked msm2-harness for
  Peter recordings of both pads.
- Run 4 at 90fe24b: session 1 of 20 (abilities_ground) 116 PASS, 2 PART, 20 EMPTY, 5 FAIL of 143; 2.5 h
  per session serialized, runner now parallelizes small tests.

## 2026-10-01 16:25 (lead) Memory fix, Peter sessions, wall run hosting, Feel acceptance

- Recording loader (testset-verify 4b061ba): dump bytes are a span into the mmapped rec.bin. Peak RssAnon
  per test fell from median 0.9-1.2 GB / max 7.7 GB to 0.2-0.3 GB / 1.8 GB (fall_rt130/170/100), with 399 of
  399 runs byte-identical. Tests under 2 GB now run 3 at a time without heavy.sh; run 5 (21-session 13:06
  set) restarted at d8fcd77.
- Peter recordings of the Miles-only pads (msm2-harness, 14:00): dev/peter_fall_rt170 and
  dev/peter_swing_jump_chain, with video; sbs/fall_rt170.json (7460ba19) and sbs/swing_jump_chain.json
  (a636f08) now compare Peter against the Peter host. Both join the next test set (re-record running).
- Host wall run: HostWallRun in ported.cpp (swing-host ff4c54b/c954da5), WallCrawl (bae8837), ToLedge
  (swing-port 26d374e9), WallRunIdle ported (b0dff929). The GTA camera's wall-run sub-state is the blocker
  for GTA runs that reach a wall (camera-port, in progress).
- PENDING: 12 traversal rows set to 'verified' now read 'ported (tests verified; Feel pending)' (173eca42).
  The user's acceptance procedure (AGENTS.md 'Feel acceptance', 16:15): READY FOR ACCEPTANCE post, user
  verdict on the board.
- Parachute pack: GTA's skydive task ran under the host clips; the host hides the pack by restoring ped
  component 8 in traversal mode (gta-host 826c3632, verified in GTA packcheck-20261001-194047).

## 2026-10-01 19:50 (lead) Stand-ins on the swing path closed, Peter fall recording

- Feel readiness audit (lead 16:26): the swing joints come from the graph pose and GraphSwingAnim no longer
  uses the stand-in engine (anim-blend 04e0b7be); air states answer AnimDuration/AnimTime/AnimRot from the
  hero graph (3c81c3ef, air_host 21 sessions 67,032 checks 0 mismatches); the GTA camera hosts the wall-run
  sub-state (camera-port 59dc080f); bake_classes.py bakes every class the ported code requests (348766be,
  540 classes), which ends the 'no baked clip' fatals at wall-run jumps (sbs_pfall-20261001-175533,
  demo12).
- Peter fall into swing: harness/pads/testset/peter_fall_rt170.pad (1c6181e4), the high_swings opening off
  the roof edge with RT at script 140. dev/peter_fall_rt170: Jump 93, Fall 114, Swing 141 (27 frames of free
  fall), SwingJump 312, JumpLand 477; the 18:30 test set recorded the same pad. The Miles pad on Peter's
  roof had landed him on lower roofs before RT.
- Ground entry ruling (17:45): the host follows MSM2, so RT alone on flat ground stays GTA and A starts the
  ported ground jump (swing-host e18e6361).
- GTA side-by-side placement now matches the MSM2 hero's travel (sidebyside 9d05bd6d); fall configs need it
  matched at the takeoff row (asked 19:50).

## 2026-10-01 22:10 (lead) Day-1 review; wall run replays on the whole set; GTA MoVE; Euphoria started

- Wall run replays pass on the whole 17:27 test set (23 sessions, swing-port 5001f721): wallrun_replay
  3,165,803 checks, wallrun_jump_replay 88,276, wallrun_toledge_replay 44,483, 0 mismatches.
- Swing kick on the 19:57 set: swingkick_replay 47,889 checks, 0 mismatches (volumes).
- Ground entry hosted like MSM2: A runs TransitionGroundJump from Idle/Run, RT alone stays GTA (swing-host
  e18e6361, f53d0a6a); air_host 23 sessions 75,908 checks, 0 mismatches. The three Peter side-by-sides all
  open with a BeamIdle (perched) jump that the host has no state for; ruled 21:37: seed the takeoff with the
  recorded Jump request for READY candidates, perch states become a row (abilities).
- GTA MoVE network evaluator: 14 of 19 runnable sessions at 0 mismatches (gta-re a6a2e0d4), now engine-world's.
- Euphoria (Phase 2 row 5) started: NM tables (32 behaviours, 74 messages), per-frame step 0x2116fd0 located
  (gta-re); RAGE contact solver 0x1f164c0 translated (208 functions, engine-ambient 722ad513), not yet run
  on a recorded solve. NM side now with the new agent euphoria.
- Not done: no complete verification run yet (run 8 on the 19:57 set is running); two rows went back from
  'tests verified' to 'ported' (swing camera, SwingProc_InitAnim) after failures on newer sessions; no READY
  FOR ACCEPTANCE candidate. Cause of the last: the sidebyside watcher waited for a free gta5 lock that
  recordings kept retaking; render priority is enforced in gtalock.py since 9964cf6c.
- Process changes from the user's review: worktrees + merge queue (design in docs/EFFICIENCY.md, volumes),
  one test set per day, RESULT posts <= 400 characters.

## 2026-10-01 23:10 (lead) Worktree cutover; games ahead of tests on the CPU; traversal dodge

- 23:00 cutover (volumes ee13bc47, 1bce9bab, 5c3ed7e1): every agent works in `data/worktrees/<name>`; main
  moves only through `tools/merge.sh` + `merge_loop` (headcheck on the merged tree, build published to
  `data/build-head/<sha>`). First merges 22:50-23:08: volumes, lead, zip-port, gta-host, swing-port.
- MSM2 recorded at 10.9 fps under load and the 21:00 test set failed sessions (msm2-harness 22:51).
  swarm.slice now has CPUWeight 20 (lead) and CPUQuota 2000% (watcher); the games run outside it.
  `tools/heavy.sh` runs 4 jobs at once instead of 1 (370b735a; 14 jobs were queued behind one lock).
- Traversal dodge air motion ported (lead 4e51a549), not yet run on a recording (no set since 17:27 has one).
  The three air state tests had aborted on the 19:57 set at AirTrick2/MeleeAir drivers; they now count
  unported JumpLocal children and pass: state_air_motion 2,638,118, state_air_exit 1,885,846,
  state_fall_update 825,779 checks, 23 sessions, 0 mismatches.

## 2026-10-02 00:00 (lead) Side-by-side: early zip fixed, GTA velocity gap located

- Every seeded side-by-side (peter_fall_rt140, corners_turns, high_swings) zipped 6-11 frames after takeoff
  with no button held. The MSM2 recording shows TransitionGroundJump 0x110f620 consuming kJump at the
  takeoff frame, after which JumpLocal_vf36's web-zip press test (0.35 s window) is false; the seeded host
  jump never consumed it. Fix e8761b82 (lead). Rerun sbs-20261001-235632: no early zip in any config;
  rt140 now enters the swing at 142 (MSM2 141).
- Next split (rt140 frame 214, Trevor reaches a wall): GTA does not carry out the host's velocity. With
  IS_ENTITY_IN_AIR 1 the command is ignored (swing 168-276: commanded 2.8 -> 35 m/s horizontal, moved
  2.6 -> 1.05; vertical free fall); with in_air 0 it is followed less ~0.5 m/s. swing-host owns the probe and
  fix (plugin `velprobe`). No READY candidate until then.
- swarm: pre-commit hook refuses commits on main; merge_loop carries dirty main files across the
  fast-forward (8cde090b); GTA order on the board (engine-world on gta5b after a 4 h wait).

## 2026-10-02 00:35 (lead) GTA host follows MSM2 to the swing entry

- swing-host 3c210663 (main 02897e51): the host keeps the traversal's position and velocity and no longer
  reads them back from the ped; each frame GTA gets coords = the port's previous position and velocity = its
  step. GTA's on-foot drag (~0.5 m/s per frame with in_air 0) and its fall task (gravity and drag with
  in_air 1, which ignored SET_ENTITY_VELOCITY) are out of the loop. Trevor collides only through the port's
  world probes.
- sbs-20261002-003155 peter_fall_rt140: host Jump 93 / Fall 114 / Swing 141, MSM2 Peter's rows; jump speed
  6.82 -> 7.00 m/s on both; moved equals commanded in every segment. Next split: the Fall's vertical speed
  from row 117 (vz -14.8 vs -18.7 at 135), so the swing starts 3.8 m high; the hosted HeroStateFall
  processor (swing-host) fixes that once its four animgraph calls land.

## 2026-10-02 02:00 (lead) Traversal dodge ported; side-by-side time base

- Every HeroStateTraversalDodge override is ported (main 4c8be5d1..012291b0): the driver's air motion, vf26,
  vf29, vf50, OnEnter and OnExit, the processor's OnEnter, OnExit, vf37, vf39 and vf30, the HeroWebZipManager
  dodge count 0x11620e0, and the HeroState direction tag 0x119ed90 / 0x119e950 that twelve processors use.
  Recorded: state_air_exit and state_fall_update run the dodge on dev/air_dodge (57,893 and 26,510 checks,
  0 mismatches), the 19:57 set unchanged. Exe oracles: state_dodge_oracle 1M cases, 14M checks;
  state_direction_oracle 1M cases, 9M checks; 0 mismatches; 37 of 39 mutations fail (one equivalent, one
  one-ulp limit). The entry HTM vf33 0x1106930 (TransitionTraversalDodge) is ported too:
  state_dodge_transition_oracle 1M cases, 2M checks, 0 mismatches, 29 of 30 mutations fail (one equivalent).
  So is its caller, TM vf28 TransitionJump 0x1105420, the air dodge press that requests JumpDodge, AirDodge or
  the traversal dodge, and its hand-over vf29 0x1105fe0 to SplineDodge (docs/re/abilities/dodge.md):
  state_transition_jump_oracle 1M cases each, 5M checks, 0 mismatches, 54 of 56 mutations fail (two
  equivalent). Not hosted; the JumpDodge, AirDodge and SplineDodge states are not ported.
- Correction to the 00:35 entry: the Fall's vertical-speed gap at peter_fall_rt140 is the time base, not
  the Fall. MSM2 ran ~26 ms per pad row and GTA 16.7 ms (sidebyside 01:30); per second the two match. The
  side-by-side host will step each row with MSM2's recorded dt.

## 2026-10-02 03:15 (lead) AirDodge driver ported
- HeroStateAirDodgeLocal (OnEnter 0x12bee30 and the 15 JumpLocal overrides: transitions, early exit, fall
  request, intro and drag displacement, alignment to the layer root's motion, facing toward a target) in
  port/state/air_dodge.cpp; the motion overrides run through air_motion.cpp (`AirMotionAirDodge`). The
  dodge entries are now the reflected HeroDodgeJumpBase / HeroDodgeJump / HeroDodgeAir layouts.
  state_air_dodge_oracle: 1M cases each, 46M checks, 0 mismatches; 60 of 63 mutations fail (three
  equivalent). Not yet: the processor overrides, 0x12fb650 (facing toward the target), recorded tests
  (harness hooks requested), hosting.
- Others since 02:00 (their RESULT posts): mover history and placement ported with exe oracles
  (launch-port e600d6b0, perch-issue d05f9911); the GTA csv logs the ped's drift against the commanded
  position (swing-host 2ad74d99), the measurement for user bug (4).

## 2026-10-02 03:45 (lead) AirDodge processor ported
- HeroStateAirDodge processor (OnEnter 0x12bde20 with the direction tag and the target's group transition,
  OnExit, vf15, the clip-rate phases vf30, DodgeStart vf37 with the WebFX handler 0x12bed60, DodgeEnd vf38)
  and the jump-to-dodge type table 0xf3c9d0 in port/state/air_dodge.cpp and transition_jump.cpp;
  DodgeEntry gains the invulnerability times. state_air_dodge_proc_oracle: 1M cases, 14,001,512 checks,
  0 mismatches; 66 of 67 mutations fail (one equivalent, the direction limit one ulp up).
- 0x12fb650, the dodge facing toward a target (also used by the roll states), as `FaceTarget` in
  port/state/direction_tag.cpp: state_direction_oracle 1M cases, 0 mismatches, 32 of 33 mutations fail;
  both AirDodge oracles now run it from the exe. Not yet: JumpDodge, SplineDodge, recorded tests (harness
  hooks), hosting.

## 2026-10-02 05:30 (lead) JumpDodge and the ledge-drop states ported; dodge scope settled
- HeroStateJumpDodge fully ported (driver, motion as air_motion.cpp's `jd` branch, vf28 land request, processor
  and the north/south direction tag 0x119ef80): state_jump_dodge_oracle 1M cases x 20 functions, 100M checks;
  state_jump_dodge_proc_oracle 14M checks; both 0 mismatches; mutations 32/32, 48/49, 9/9, 54/55 (survivors
  equivalent). No recorded session enters JumpDodge yet.
- Dodge scope (PENDING 124): JumpDodgeLand derives from the ground Idle state, so it is the handover to GTA;
  SplineDodge needs a tracker target, which the host never sets. Hosting any dodge needs HeroDodgeManager,
  whose update is >2,000 instructions of combat code; not started, the dodges stay unhosted.
- The ledge-drop states that swing_jump_chain reaches: HeroStateJumpDismount (state_jump_dismount_oracle 15M
  checks, mutations 25/28) and HeroStateParkourPivotToDismountJump (state_pivot_dismount_oracle 20M checks,
  mutations 29/30), 0 mismatches, survivors equivalent. swing-host hosts both behind TransitionJumpDownFromLedge.
- Others since 03:45 (their RESULT posts): test set testset.1002-0256, 26 sessions all passing their state
  checks (msm2-harness); point launch batch B and OnExit ported and hosted (launch-port); free run hosted
  (attach-port 7f62e68f) and Jump type 2 tuning (6aed9952, air_host 90,948/0); MovingSurface ported and hosted
  (zip-port); body processor vf10/vf16 ported (perch-issue); wall-run top mount ported (swing-port); the host
  uses the port's velocity (swing-host). Feel: rt140 side-by-side 045202 not READY (root turn 77 deg at a clip
  switch); demo23's root flips come from the blend-in after a swing kick, not clip data (gta-host clipflip).

## 2026-10-02 08:00 (lead) rt140 swing energy located; pivot hosted
- rt140 swing energy (sidebyside, lead): at the old spot the host's web anchor was farther, and the swing reeled the
  line in 8.9-10.5 m against Peter's 4.6 (line work ~255 vs ~86 J/kg over rows 141-180, the whole energy gap). The
  swing physics is exact per call on the test set, so the gap was the city. sbs_spot now ranks spots by a tse_game
  run of the host against Peter's path; at the new spot (sbs-20261002-073221, all automatic checks pass) release
  energy is 302 vs 362 J/kg and speed 16.6 vs 15.5 m/s. Not READY: the host camera sits at the world origin in
  jump/fall (zip-port's fix), and the best spots' anchors are still 8-11 m off Peter's.
- tse_game follows the GTA run (gta-host 74b98337: seeded takeoff, pad-row dt): max 3.6 m over 420 frames on rt140.
  The GTA log has the web anchor (anchor_x/y/z, 97797a5f).
- Ledge drops (lead): PivotToDismount's motion step 0x12f6b30 ported (oracle 25M checks, 0 mismatches);
  HostPivotDismount on the test set's pivot requests, `pivot_host` 15 runs, 0 failures (its clips are in place).
  Ported wiring (pivot entry, JumpDismount via AirDriver::enterDismount) is a patch on swing-host's 3a42f9e4:
  air_host 90948/0, airdive_host 56744/0, sprint_mount_host pass; lands with his merge (TSAIR012).
- answer_diff (lead 6bc08d41, user GUIDANCE 09:38): tse_game --answers logs Ported's answers, tests/host/answer_diff
  compares them with the recorded inputs. rt140: the host's mover +0x2d4 is 0 on every frame (every MoverVelocity 0;
  MSM2 6.8 m/s xz), the tracker dt lags a frame.
- Others since 05:30 (their RESULT posts): BeamMove ported and hosted (abilities 025459b6); wall crawl body
  processors ported (perch-issue 1aebd757) and World::capsuleCast/overlap on the engine world (557e613e); mover
  rider motion ported, the truck demo fix (zip-port f35c25a4); setting 0x59 recorded per TransitionSwing
  (msm2-harness 0a96ff8d); the kick's root flips are MSM2's own crossfade on poses 155-180 deg apart (anim-blend).

## 2026-10-02 15:25 (lead) Game-time test set; user's demo30 list in progress; no side-by-side ready
- Feel: no READY post since 08:00. The user's 13:05 verdict on demo30 ("so many animation oddities", 15 items) and the
  13:05 rule (nothing shown unless camera continuity, landing and per-segment MSM2 reference checks pass) set the
  work. Done against that list: the hand-back camera eases out of the traversal camera (camera-port 837bb14f); the
  host steps with MSM2's frame clock, so GTA hitches no longer step the camera (camera-port 19d0c186, b7a50d0c); the
  air dive releases the jump camera target (c713c031); perch camera modes 6/7 (abilities 22331d5c); no fall-over
  after a grounded hand-back (lead cc52a434, gta-host exit12/exit13); feelcheck fails rule (a) camera steps and
  (b) landings (gta-host 11b0b0f8, 45f5dbb8). Open: the wall-run limb flail (items 1-4, WallRun_Angle rebake),
  the sling/flop crossfade (anim-blend, launch-port), Peter's animset stack lacks clip events (launch-port 15:23).
- rt140 side-by-side: the two-hand swing matches Peter (mover +0x448, lead 5063821c); camera yaw and pitch within
  on all rows (camera-port 23ead9d0); jump and fall turn through MSM2's facing spring (lead, HeroStateJump/Fall/
  MeleeAir vf41 rates, oracle 2.8M checks, 0 mismatches). A seeded swing after an earlier run in the same GTA
  session kept the fall clip: the swing processor's activation vf10 0x1328370 is not run on entry (swing-host
  porting it).
- Test sets: pads play by game time (msm2-harness d612cf11); testset.1002-1507 published, 27 of 27 sessions,
  87,175 frames, with the TS_setting hook (state_swing_start 61,233 checks, 0 mismatches). testset-verify run 11
  on it started 15:18 (run 10 on 10:15 set: 187 of 302 verified when stopped, 9 failures all fixed or owned).
- Ported and hosted since 08:00 (their RESULT posts): ledge grab, ScaledLedge, SprintMount, LedgeVault and jump
  down (attach-port); BeamPathFinder, BeamIdleChargeJump, slingshot (abilities); RangedEntry, CornerSling, TopMount
  (swing-port); wall crawl on the hero mover (perch-issue); truck carry and zip hands (zip-port, swing-host); point
  launch standing ledge and StartFlying (launch-port); TSAIR014 with the step-down kind 9 (lead).
- Engine: tse_game poses Trevor through GTA's lifted compose job (anim-blend 70b7f5eb); Euphoria NM agent lives
  bit-exact over 1,679 held calls (euphoria 2ce50697); vehicle step re-lifted, 0 mismatches on drive-18 (engine-
  vehicle 7e01939f); population steps on engine memory (engine-traffic c3a373fe); gta_mv_network 23 recordings
  run (engine-world 8b609a22); fog rays, cascades, wetness, foliage ambient (engine-render).

## 2026-10-02 16:45 (lead) Truck no longer hangs; demo is street, air_zip, launch; no side-by-side ready
- Feel: no READY post since 08:00. demo32-20261002-155415 (a2726c64): launch passes every check; street fails one
  frame (wall_crawl 3623, ped 2.42 m low; perch-issue), air_zip a root step (82.7 deg at 4727; anim-blend). The
  truck segment is out of the demo (16:39): MSM2 traffic differs per boot, so no MSM2 reference of a drop onto a
  moving vehicle can be recorded (rule (c)); truck2-20261002-161534 rides the flatbed and passes feelcheck as a
  diagnostic.
- Truck hang fixed: the hero mover's riding branches of FacingTurn 0x3511d80 and MovePose 0x3514690 with the
  rider's turn 0x35137d0 (lead 0c5f80da, 13be4df3); mover_oracle 1M cases, 28,505 ridden facing turns and 19,198
  ridden pose moves, 0 mismatches; mutants caught.
- Swing entry: the swing processor activation vf10 0x1328370 runs before every swing (swing-host 9e4f3d49;
  oracle 100k cases, 0 mismatches), so a seeded swing after an earlier run requests its intro. Seeded takeoffs
  face MSM2's forward (zip-port 3bbf637f). Clip event tables with two groups read right (anim-blend eb548759;
  peter.tsag 3,186 -> 3,257 events; install 16:50); launch-port measured beam_idle 229 vs Peter 230 on it.
- Camera: host camera gets MSM2's Follower at start (camera-port 37ee15d3; jump/fall yaw -23.9 vs MSM2 -19.3,
  was 0). Wall run camera calls hosted (766511c8).
- Ported since 15:25: WallGrasp (perch-issue, 2x1M oracle cases), VaultDismount (attach-port, 824,846 checks),
  ledge jump-down into a SprintMount, tracker setter 0xf32d20 for the ground charge jump (abilities).
- Tests: testset.1002-1507 input_stick 2.79M and input_pad 5.12M checks, 0 mismatches (msm2-harness); mover_host
  1.11M checks, 0 mismatches (testset-verify 9481c549); gta_mv_network 148,388 checks, 13 -> 2 mismatches
  (engine-world).

## 2026-10-02 20:00 (lead) demo38 passes street and launch; web line port started; no side-by-side ready
- Feel: no READY accepted. sbs-175741 launch and fall_rt140 were posted READY at 18:04 and held at 18:14 (swing
  intro one- vs two-handed at the attach; launch perch on a path end, launch 9.4 deg off the ledge). Causes were
  the spots: sbs_spot now rejects class, wall, perch kind/path end, launch bearing, wall gap and aborts
  (sidebyside 31bbfcbf, launch-port). Searches so far: launch 0/156, wallrun_side 0/392 (rerunning).
- demo38-20261002-185919: street and launch pass every check incl. the new swing_body_backward rule (user
  18:31; gta-host 73ec56ec); air_zip fails one root step 67.1 deg at a zip -> airpose cut (anim-blend).
- Fixed since 16:45: air swings refused after a downward zip exit (tracker EnableSwingEvent 0xf30aa0, oracle
  339,583 checks, 0 mismatches; swing-host); swing-jump clip rate 0.61 -> 0.87 via the full HeroStateJump
  OnEnter (abilities 3040c584, user 18:37 item 2); zip position steps = MSM2's within 0.09 mm (mover flags +
  PairRandom, zip-port 70037687); InitAnim pick seeded from MSM2's RNG in sbs runs (anim-blend 54ced0b5);
  host tracker no longer in air+exertion while GTA holds the ped (gta-host 9a0ad29c, 04e50959); wall run
  gravity off (swing-port 63b67d09); crawl camera follows the climb (camera-port 03d3f03e, e215ca89).
- Web line (user 18:37 item 3), new row: webline's rope update 0xaafef0 oracle 200,000 cases, 0 failed
  (45bbc2b9); webline-render's tube builder 0x2b1c760 oracle 20,000 ropes, 0 mismatches, MSM2 assets read
  at runtime (776e48a4). Not yet drawn in either game.
- Open: user 18:31 first-swing facing and 18:37 (1) forward lean (swing-host: vf15 0x1328ec0 not hosted);
  crawl reference take at full rate (two takes ran at 31 ms/frame under load; quiet lock in progress).


## 2026-10-02 23:45 (lead) fall_rt140 ACCEPTED by the user; tse_play runs with the suit menu; Peter's suit shading and cloth exact
- Feel: ACCEPTED fall_rt140 (user 22:46, "accepted actually, this is nice"; sbs-20261002-215521, READY sidebyside
  22:24): checks pass, sbs_diff PASS, lead review OK with
  three notes for the viewer (GTA holds Trevor standing before the hand-over, rope 43.1 vs 47.9 m, landing clip in
  the last 6 rows). Crawl sbs-223305 diagnostic: states equal 101-469, feelcheck FAIL on one camera step (2.6 m vs
  MSM2's 1.9 at the crawl->jump, camera-port on it). The launch reference dev/peter_swing_launch was overwritten by
  a union check and re-taken (beam_idle 216, was 230); record_testset now refuses to overwrite a session an sbs
  config names (msm2-harness 1820ae94).
- Peter (row 8): suit G-buffer VS ported (16 cases, 0 differing words, webline-render 29035689) and MSM2's
  DualAniso lighting compute program lifted from its DXIL (14 cases, 0 of 32768 words differ, 9496a314).
  Cloth (row 14): MSM2's Havok Cloth step lifted, 21 suits x 300 frames bitwise equal to the exe (engine-world
  03b56ca7); Insomniac's transform fill lifted on top.
- Ground movement (row 10): Run CheckTransitions, phase B and processor graph vars ported, each 1M exe-oracle cases
  0 mismatches (abilities); AnimMotion/RollLand (zip-port), Idle claimed.
- Miles (row 12): launch, perch and crawl tuning equal to Peter's (launch-port, perch-issue); one tuning set serves
  both heroes.
- Playable build (row 15, new): tse_play (e5a61d3b) = SDL window, the player's gamepad (LivePad, live_pad_test on
  a virtual pad), tse::Game (tse_game's loop, byte-identical outputs on 5 runs), Renderer into a memory buffer
  (a85db6f5). 45-90 ms per frame under load; real time is engine-render's next item. Suit menu (row 13) in it:
  MSM2's 90 suits by their English names (msm2::Localization), colours, hero, choice saved per user.
- GTA renderer: lens artefacts and light streaks (engine-render ffae2cac; 132 shots mae .0197 -> .0196).
- Tooling: heavy.sh caps each job at 20 GB in its own scope after the user killed a 29.6 GB job; headcheck builds
  the plugin snapshot (gta-host d6960b24) after a missing header broke GTA boots 22:25-23:20 (a86b7b9f).
- Waiting on the user: driving as Peter (BLOCKED.md, gta-host's three options).

## 2026-10-02 22:00 (lead) MSM2 webs drawn in GTA; Peter's model and skinning read from the install; no side-by-side ready
- Feel: no READY. sbs-202927 fall_rt140 has the same swing class as Peter from attach to release (the 18:14 hold) and
  passes the MSM2-relative facing check (gta-host d943f82c); sbs-213245 then attached a 29.0 m rope vs Peter's 47.9 and
  stopped on an InitAnim count (sidebyside rerunning on the current plugin). Launch spot 486.5,-919.5 launches twice
  where Peter walks off (GTA ledge geometry, launch-port); sbs_spot now rejects unequal launch counts (cf8eb9b2).
- GTA host no longer leads tse_game on the launch: 1-5 cm from the same start, was 1.5 m (gta-host 0d3f67bf: no
  ground() frames during GTA's boot character switch; sbslaunch7-20261002-214004).
- Webs (user 18:37 item 3): GTA host runs the ported HeroRopeManager (webline ea556a29, 887f6c4f); swing, wall run
  (c2b309dd) and launch (0f9ef435, 1M cases 0 mismatches) lines are on it; zip lines posted. GTA draws each rope as
  MSM2's tube + knots with the install's web look (webline-render f1a186bb, web1-20261002-213411, diagnostic;
  close-up vs MSM2 requested).
- Peter (GOAL 20:25): msm2::assets loads hero_spiderman_body.model (12 meshes, 135,759 tris, 233 joints; bind pose
  rendered); MSM2 skinning ported, 0 words differ from MSM2's own DXIL on 92,450 vertices (webline-render 96e7c1d6).
  Ground movement (row 10): 8 Run pieces ported, each 1M exe-oracle cases 0 mismatches (abilities), landing choice and
  JumpLand/JumpLandIdle (zip-port 1dcdca65, 50c98a3f); ground_move.spec and land_states.spec fire in dev takes.
- Located: suit catalogue (docs/re/suits.md, 90 suits, 174 variants), hero audio (docs/re/hero-audio.md; Wwise hooks
  and audio.wav in takes, msm2-harness 0b254ae5), Miles (docs/re/miles.md; traversal tuning shared), suit cloth
  (Havok Cloth in 21 of 103 suits, engine-world 5e78922d).
- Also: world probes are sphere sweeps as in the exe (swing-port 65565330; wall run hop cycle gone); crawl Enter
  camera cut ported (camera-port 695f0162); 4 tracker stand-ins replaced (swing-host 76c9854d).
- Reference takes: dev/peter_wallcrawl (the test set's peter_wallcrawl spec, same pad) replaced the first clean crawl take (p50 16.7 ms, 3/685 frames > 25 ms) after two
  takes ruined by load; quiet now blocks MSM2 boots (be20ba01) and pauses heavy.sh jobs (testset-verify quiet.sh).

## 2026-10-03 — Row 11 media envelope (swing-port)

72c09861 retains WEM akd analysis on decoded PCM and ports the cached sample-space envelope reader.
Shared Linux/Windows headcheck PASS; ctest -R wwise 6/6 PASS. wwise_analysis_oracle compares all three
exe entries on 100,000 random envelopes and 7,842 media (7,699 akd): 34,312,109 checks, zero mismatches.
Evidence: data/scratch/swing-port/analysis-tests.log and docs/log/swing-port.md. The player includes enabled
envelopes in the HDR peak; loudness gain, attenuation, voice participation and pipeline timing still need work.
No render or Feel acceptance. Repaired dev/hdr-ground is the next replay input.

## 2026-10-03 11:16 (lead) Codex swarm resumed; seeded wall entry; repaired dodge take

- User-authorized Cursor-to-Codex migration is on main 6d733c32; current AGENTS.md uses independent
  GPT-6.1 Sol/xhigh CLI processes and ChatGPT login. Existing role handoffs/worktrees were preserved;
  agents posted RESUMED for their old claims. Root STOP/DONE absent at resume; no old job assumed live.
- Lead's swing seed was already merged as 30050df6. Wallrun seed 770a9dda merged as 3f4108aa:
  recorded TransitionWallRun inputs plus a remapped world hit, then normal OnEnter/live probes/motion.
  Linux + Windows headcheck PASS; published wallrun_host 118 checks/0 mismatches, including start without
  hunter history, two rejection gates and 43 live wall frames to exit. No side-by-side READY yet.
- Recovered dev/post0005-dodge on published 08dbd6c2: vf25 122/vf39 123 exact, vf30 124 completed calls;
  total 1,206 checks/3 missing ad_rate callees. The first fall-rate update tail-jumps at 0x12be815;
  the filtered hook excludes it. msm2-harness owns the capture fix/retake; tests remain strict.
- Standalone remains the end goal, Peter/Miles on their own movement, skeletons, suits and shaders.
  Driving remains an unanswered user choice in BLOCKED.md.

## 2026-10-03 11:23 (testset-verify) Freerun replay on the pinned October 3 set

- `freerun_replay` on published `bb604be8`, all 32 sessions of testset.1003-0354: 4,647,953 checks,
  0 mismatches (`data/scratch/testset-verify/probe/freerun-full.log`). The previous one-frame failure was
  unwritten stack bytes in the melee-vault fit; replay now uses the same mask as its existing exe oracle
  (`cafc2c0c`, merged `554526bc`). No port behavior or Feel status changed.
- Run 12 recovered after the Codex migration with 30/32 session batches saved and resumed on its original
  `ec091726` snapshot. Whole-suite verdict remains pending. The verifier now preserves both its session
  list and resolved recording paths across restarts, writes results atomically, and checkpoints unfinished
  sessions (`3672c09d` / `31b7c6f8`; synthetic resume checks pass). Details in docs/log/testset-verify.md.

## 2026-10-03 11:24 native animation resumption (anim-blend)

Shared 8115c32b builds on Linux and Windows. Native pose/root interpreter oracle: Peter 1788 and Miles 1772
traversal clips, each 2000 random trees/14,000 checks/0 mismatches. Miles native graph run_host passes five
locomotion scenarios with repeatable matrices. Baked joint/root readers and generators removed; native entity
and previous poses exposed to suit rendering. Full recording graph/bone verification remains open (modifier,
locator/entity and event discrepancies); no Feel acceptance or render claimed. Evidence docs/log/anim-blend.md
and data/scratch/anim-blend/codex_{pose,pose_miles,run_miles}.log.

## 2026-10-03 — Web rope end cone (webline)

7f607f00 ports end-cone states 2..6, frame/length, query filter, hit picker and leg scale in
`port/webline/cone.cpp`. Published-head webline_oracle, webline_cone_oracle and webropes_host 3/3 PASS;
end cone 200k cases/2.6M checks/0 mismatches (`data/scratch/webline/shared-cone.log`). Added the
original model joint+descendant placement 0x2b1aaa0 next: expanded development oracle 200k cases,
614,975 actual exe joint placements, 3.4M checks/0 mismatches (`data/scratch/webline/cone-joint.log`).
Recorded replay/model collision adapter remain pending; no render or Feel acceptance claimed.

## 2026-10-03 — Row 11 normalization and recorded HDR (swing-port)

Shared a0387580: Linux/Windows headcheck PASS, seven Wwise tests PASS. Media analysis/gain oracle
50,469,689 checks/0. HDR update oracle 200k random + dev/hdr-ground all 19,120 recorded calls, including
release coefficient and changing flag: 1,172,080 checks/0, no missing dumps. Player uses the exe's 512-sample
frame and media normalization factor. Diagnostic 925-post audio render: mean -37.6 dB, peak -7.6, recorded
-33.5/-7.6 including city bed; inspected sheet shows Miles perched, street movement and wall-running.
Evidence docs/log/swing-port.md, data/scratch/swing-port/audio/{analysis-render.log,sheet_analysis.jpg}.
HDR voice participation and full positioning/mix chain remain unverified; no Feel acceptance.

## 2026-10-03 11:49 rendering consolidation (engine-render)

Shared fb43d44a: translated CLensFlare geometry replay on GTA postfx_10031129 east1930 passes
18,837 checks / 0 mismatches (7 draws, 350 batches, 16,016 vertices). Runtime MSM2 suit G-buffer
`msm2_hero_test` passes 6/6 transforms: 12 Peter meshes, indexed vs expanded draws, every colour/depth
word equal. Inspected data/scratch/engine-render/hero/sheet.jpg: red/blue Peter in static bind pose
through six orientations, unlit diagnostic albedo. Native pose/frame lighting and GPU-resident targets
remain pending; no render/Feel completion claim. Details docs/log/engine-render.md.

## 2026-10-03 12:10 native modifiers and worn hero rigs (anim-blend)

Shared 70fabf45 Linux/Windows headcheck PASS: modifier builder/application oracle 500025/0; Peter/Miles
modified pose/root trees 28k/0. Defaults pose actual worn base rigs (234/240 joints); GraphSwingAnim accepts
the selected suit model path. Shared 88cfc708 ground-outputs modifier object/index prefix replay 31572/0.
Pinned 1003-0354 graph reached all32: root5131/5131 and locators3268/3268 bit-exact, no modifier abort.
Fall-mode events926/1085 and entity20482/23068 remain mismatched; not bone verified or Feel accepted.
Evidence docs/log/anim-blend.md and data/scratch/anim-blend/graph-modifiers.

## 2026-10-03 12:10 — Euphoria full pinned lives (engine-ambient)

Published 08dbd6c2: all 19 interleaved NM/simulator lives PASS, 6,644/6,644 calls,
30,920,984 written words, zero translation/original/game compared mismatches and
zero carried mismatches. Recording identities remained unchanged. Consolidation
interrupted the run; --resume preserved 15 completed lives and reran the interrupted
life on the same binary (SHA256 pinned in the manifest). Resume fixture 6/6 PASS.
Evidence: data/scratch/euphoria/verify-08dbd6c2/{manifest,summary}.json and per-call
logs; summary complete=true. Standalone ped/fragment/physics integration remains
pending; documented residue and unrelated worker writes stay counted separately.

## 2026-10-03 — Native cloth creation replay (anim-blend, inherited engine-world)

Corrected reflection finish-load and relifted cloth paths: 21/21 suits x3600 frames and both full takes
(3394/5025) bitwise equal to the executable on published 677c3f2c. Published 6b4eff9a strengthens cloth_take
to compare every output matrix: dev/cloth-arachknight2 from creation passes 10048 checks/0 across 5024 steps
(44 kept +121 simulated matrices). Older mid-simulation take remains FAIL, 6786 checks/3393 mismatches.
Native suit mesh integration, other game suit captures and full-set verification remain open. Evidence
docs/log/engine-world.md and data/scratch/engine-world/cloth2/strict_cloth-arachknight{1,2}.log.

## 2026-10-03 12:43 — Native ground and landing (lead)

Shared beabcfae Linux/Windows headcheck and ground_host/run_host PASS: native Idle/Run movement/jump,
soft/hard JumpLandIdle (Idle58), soft/hard JumpLand (Run16/Idle63),180frames upright/locks released.
Full Traversal Run30/Jump72/JumpLandIdle94/Idle154 uses the actual landing request and mover without
GTA hand-back. Run derived virtual oracle200k/2.2M/0; repaired dev/ground-boundaries Idle replay368147/0;
dev/dodge-rate AirDodge replay1896/0. Real beam mover host regression also passes. RollLand/charged Idle,
legacy recording input gaps, full-set/Feel acceptance remain open. Evidence docs/log/lead.md and
data/scratch/lead/{ground,dodge}. These are standalone host checks; no newer GTA session proof claimed.

## 2026-10-03 — Traffic held replay coverage (engine-ambient)

Inherited traffic_22/23/24 replay covers 45 held population, ped AI, vehicle control
and creation calls. Shared f7cbdb7e: 216 original/game, 45 original/original,
45 port/original checks and 216 engine-memory output checks across the four
existing host hooks, zero compared mismatches. Shared a3f6bb6e adds nine creation
return checks and resolves the image matrix pointer restored from the recorded
stack; all nine pass, all runner exits0. Failure propagation fixture6/6 PASS.
Evidence data/scratch/engine-traffic/shared-{held,create-relocated}.log and
per-call logs/build.txt. These checks use held start-state fixtures; live world
initialization and standalone vehicle/ped frame integration remain required.

## 2026-10-03 13:04 — Charged Idle hosting (lead)

Shared01bbd62b Linux/Windows headcheck and ground_host PASS. Native Ground/tracker scenario:
IdleChargeJump42,38 crouch-loop frames, release Jump180,50.00m arc, JumpLandIdle291 and Idle308.
Actor upright throughout, no GTA hand-back. Test holds through the native3.333333s intro; rate unchanged.
Crawl regression shared8a01ed3b wallcrawl_host48/0 and facing root-to-end oracle1M/0 also pass.
RollLand, remaining adapters, full-set and Feel acceptance remain. Evidence docs/log/lead.md and
published build Testing/Temporary/LastTest.log; no new render or user acceptance claimed.

## 2026-10-03 13:49 — Hero tricks and entry graph replay (lead)

Airtrick_host shared4848d8d5 on pinned1003-0354 all32:15577 checks/0 after loading the selected hero's
native trick configuration. Swingkick_host shared e00fd03e all32:17079/0 and existing dev takes73763/0
with ported facing requests. Both Linux/Windows headchecks PASS. Fresh exact-input Zip entries on
shared d9dc453d:query70608,start7280,zip1679,target19998 checks/0 across two dev prefixes and4 entries.
Legacy graph-input failures remain; these do not grant Feel acceptance. Evidence docs/log/lead.md and
data/scratch/lead/{tricks,kick,zip} logs. RollLand frame port/oracle in progress, hosting still open.


## 2026-10-03 14:07 — native suit material scene records (engine-render)

Shared0f6073ec passes `msm2_material_oracle`:200064 random/special placed records/4801536 words/0,
plus4564 cases/109536 words/0 from every2282 unique standard material across90 suits/264 looks.
The asset initializer and GPU upload builder execute in the installed MSM2 executable for the oracle;
the runtime reads asset metadata and runs portable C++. Eight fur materials need a separate native path
and remain explicitly excluded. `msm2_assets_test` PASS; logs under data/scratch/engine-render/material.
Scene configuration capture, object records and actual Renderer frame integration remain; no Feel claim.

## 2026-10-03 — Standalone boot foundation (engine-ambient)

Published d024ca76 Linux/Windows headcheck PASS includes the 29 preserved boot
commits: native static initialization, startup, files/game config, pools, thread
scheduler and asynchronous fragment completion. Native/portable SIMD sample
2501 operations/134,044,256 checks/0 mismatches, including added AES/CLMUL and
conversions. The published boot library diagnostic reaches display registration
148464; startup has not returned and Game does not invoke this unfinished boot.
REP string native oracle800k/0 and InitOnce Wine cases5/5 passed. Evidence
data/scratch/engine-ambient/boot/{shared-build.txt,shared-probe.log,shared-boot-simd.log}.
Remaining dependencies include display/D3D services, shaders/model streaming and
live world/vehicle/ped integration. No gameplay or whole-suite verification claim.

Further display adapters measured: E_NOTIMPL registration with untouched cookie/event
and tearing support true. Native Windows-build query22 requests/0 with GTA manifest;
condition-mask524,288/0. Diagnostic passes these boundaries and stops at LoadLibraryExW
(return23eafb2). Boot completion and Game invocation remain pending. Evidence
docs/re-gta/boot.md and docs/log/engine-ambient.md.

## 2026-10-03 14:22 — Native joint lookup and standalone driving pose boundary (anim-blend)

Native pose matrices/local joints are rig order, while the interpreter's sampled hashes can be sorted. Public
Pose::Joint now uses rig-order metadata. Shared5ca84709 original executable oracle: Peter484000 and
Miles496000 pose/root/matrix/joint checks,0 mismatches. Pinned32 graph replay remains unchanged: root5131/0,
instance locator3268/0; entity2586/23068 and fall-mode159/1085 failures stay open.

The approved DRIVING1 adapter accepts native GTA composed bone matrices and the selected MSM2 model/rig,
using the existing55 bone mappings. Root anchoring preserves GTA's actor/seat origin; native2928670 builds
target matrices. Shared8d06014b Linux/Windows PASS;90 stock driver clips x17 samples per hero,131580
aim/root/rotated-seat checks,0 failures. Native GTA clip oracle24435755 checks/0; native MSM2 matrix/pose oracle
passes. Inspected eight-frame skeleton sheet: seated steering/braking/reversing and vehicle entry/exit.
Native task/seat/IK, textured Game integration and driving Feel evidence remain required.
Logs and sheet under data/scratch/anim-blend/driving_*; details docs/log/anim-blend.md.

## 2026-10-03 14:18 — native RollLand ground integration

Shared9aa7af67: ground_host and wallcrawl_host PASS; Linux/Windows headcheck PASS.
Peter/Miles use the native RollLand driver/processor, graph root phases, real mover
and camera1/2. Four grounded roll scenarios: Idle39/34 after1.54m, or Run44 after8.01m
then Idle63,180 upright floor frames and cleared landing macro. Existing normal/hard
landings, full traversal jump and charged50m arc pass. AnimMotion frame exe oracle
200k cases/800k checks/0 on38e063a9. Evidence docs/log/lead.md and published LastTest.log.
AllowRun event export merged01ee194c and both hero caches rebuilt without changing prior graph data.
Handspring/default-path coverage, full recording replay and user Feel acceptance remain open. No render or acceptance claim.

## 2026-10-03 — Row 60 curve ZipToWall requests (launch-port)

Curve WallFrame and window time-to-target override merged cb53a4c8: curve 100k/0, query 1M/0,
launch_host 1294/1294; RootHold bit 1 set on all 205 launch motion calls in pinned 1003-0354.
HTM vf132 + region up/shape query ported in 39c7be32: vf132 300k/0, region shapes 300k/0,
complete vf131->vf132 chain 30k/0, old vf130/vf131 600k/0; shared Linux/Windows headcheck PASS.
Evidence data/scratch/launch-port/{wall-curve,spline-crawl,root-hold-1003}. Driver hands/effects,
ZipToGround and markup gather/host placements remain. No ZipToWall recording or Feel acceptance.

## 2026-10-03 14:39 — native dodge landing callbacks (lead)

JumpDodgeLand Idle-derived processor11/13/25 and driver11/12/13/19 ported. Shared626139d6
Linux/Windows headcheck PASS; executable oracle200k cases/11.2M checks/0, including400k motion
field writes and100164 transition masks. Complete processor/driver images, optional components,
ordered target/graph/mover callbacks and exact facing/motion bits match. Ground regression also
passes with the AllowRun cache export. Native dodge landing hosting and full recorded/Feel
coverage remain required. Evidence docs/log/lead.md and the published build LastTest.log.

## 2026-10-03 14:44 — suit records and world camera compatibility

Sharedcc79670b native material initialization/upload matches6846 installed asset cases/164304 words; all605 fresh dev/swing-seed-inputs material-global records match native baseline. Sharedc797eeb6 GTA→MSM2 viewport bridge passes589824 independent CPU projection/depth/reconstruction checks and46572 native G-buffer/hardware reversed-Z depth samples (max relative1.6e-7). Existing indexed/resident/composition comparisons remain exact; Vulkan validation clean. Inspected six-frame data/scratch/engine-render/hero/viewport/sheet.jpg: Peter's native charge-jump crouch from six camera/FOVs. Diagnostic albedo only; GTA scene lighting and playable frame wiring remain. Details docs/log/engine-render.md.

## 2026-10-03 15:12 — native dodge landing frame and edge guard (lead)

Shared1a1453df DodgeLand window/constructor/batch frames and seven callbacks:
200k cases x13 paths/20.8M checks/0; Linux/Windows PASS. Sharedceba3a96 native
ground-motion edge guard and Dropoff direction request:200k cases/600k checks/0,
including synced-height and contact correction branches. Native combat animset
clips, gait-table[-1] capture and host request integration remain required.
No recorded landing replay, render or Feel acceptance claimed. Details docs/log/lead.md.

## 2026-10-03 — Cloth runs without the executable (anim-blend, inherited engine-world)

Published87e0a628 owns cloth constants and vtable function identities (220 entries/5683B), replacing the
executable-data image. Linux/all-target and Windows builds pass; the existing native oracle matches21 suits
x3600 frames and both full takes (3394/5025) bitwise. Strict creation replay dev/cloth-arachknight2 remains
10048/0 across5024 steps; its openat trace contains no Spider-Man2.exe open. Native pose/cloth/render part
integration and other suit creation captures remain open. Evidence docs/log/engine-world.md and
data/scratch/engine-world/cloth-metadata/owned-{headcheck,suite,take,openat}.log.


## 2026-10-03 15:27 — native lighting scene records (engine-render)

Sharedde9241d9 uses installed t107 blue-noise/t88 skin-profile/t63 BRDF tables in frame14555 Skin+DualAniso GPU replay:2228736 unique input bytes equal,7419600 output words/0 unexpected differences (native half-tile races counted). Sharedd6ed5cca GlobalWorldCB2c62bc0 executable oracle:200000 cases/both float modes,59200000 words/0 differences, including null scene refs, special floats and preserved bytes. Atlas/volume/debug queries are explicit adapters; native numeric helpers execute. Logs data/scratch/engine-render/material/{captured-lookups,world-oracle}.log. Actual GTA scene bindings and playable Renderer frame integration remain; no Feel claim.

## 2026-10-03 — Audio decoding without the executable (anim-blend, inherited swing-port)

Shared420a9ee6 loads71991 packed Vorbis codebook bytes from ignored imported data; all598 entries equal
MSM2's native table. Removed the unused executable-data loader. Linux/Windows PASS;7842 media decoder
checks and1710-event resolver pass with existing numeric tolerances. The925-post diagnostic WAV remains
byte-identical; runtime openat trace shows no Spider-Man2.exe read. Inspected reference sheet shows Miles
perched, street swinging and wall-running. Positioned mix and native gameplay output remain open.
Evidence docs/log/swing-port.md and data/scratch/swing-port/audio/codebooks-*.log, sheet_analysis.jpg.

## 2026-10-03 15:55 — GTA/native hero shadow receiver bridge (engine-render)

Sharedc0f866da Linux/Windows headcheck PASS; msm2_shadow_test284256 packed comparisons/0 over24 external GPU frames.
Native t99 UNORM22 consumes the existing GTA CSM/cloud/fog-height resolve at hero depth, with no submission/upload/readback inside frame batches. Cloud mip derivatives and empty-depth helper behavior checked; six dusk/night world renders byte-identical to pre-refactorf88ab0b2. Contact sheet inspected: static downtown views, hidden character. Evidence data/scratch/engine-render/shadow; docs/log/engine-render.md. Actual Game/Renderer frame wiring and remaining lighting bindings stay in progress; no Feel/acceptance claim.

## 2026-10-03 15:57 — native traversal entry dependencies (lead)

Shared4da690f9 gait[-1] prefix0 matches three live Idle entries and all574 enum hashes; ground_host passes native-constructor stance-1 landing for Peter/Miles. Shared48441a2a scripted Swing first physics now uses native age0 and row stick/clock; ground_host/wallcrawl_host2/2 and Linux/Windows PASS. Fresh Swing142 camera failure moves149->153, path still FAIL (max1.9208m): sloping-roof floor lift differs. Native row364 request/graph seed reader passes but predecessor9675a569 clip is missing; active-animset recovery remains open. DodgeLand native combat clips/config/request integration and Feel acceptance remain open. Details docs/log/lead.md.


2026-10-03 16:20 engine-render: shared4f8068de native model metadata95 models/190 fields/0; numeric object400k/128M bytes+12.8M GPU words/0. Native skin12/12 PASS covers Peter and A-Punkalyptic (485 joints,771 u16 clusters); stale u16 loader rejection removed. Assets PASS. Evidence `data/scratch/engine-render/material/{model-fields,skin-u16}-shared.log`; no runtime/Feel claim.


## 2026-10-03 16:27 — native dodge config and Swing entry motion (lead)

Shared46f53230 native dodge defaults/selector/name CRC2.2M checks/0, complete dirty objects and ordered calls. Installed11-entry reader matches414 recorded FromAir entries/3726 checks/0; other entry coverage and manager/request hosting stay open. Shared3166ec40 seeded Swing row668 keeps actual recorded velocity through entry blend: same91.2 path mean3.906->0.123m/max5.254->0.349m, bounded position/height/camera checks pass. Fresh swing_motion194656/0, ground/crawl2/2 and Linux/Windows builds PASS. Full Feel/render acceptance remains pending; no READY claim. Details docs/log/lead.md.


2026-10-03 17:28 engine-render: shared2a803558 native resident deferred+SSS34 Skin/Subsurface cases/4,822,016 output words/0, one submission/no in-frame texture upload/readback. Native dispatcher selects Skin or Subsurface for kind1; kind6 is Uber. Shared50bc0df6 original Skin kernel800k words/0 (200k cases, both FTZ/DAZ), world writer59.2M/0 retained. Combined suit/world pass is implemented; actual Renderer/Game scene bindings and frame wiring remain open. No Feel/acceptance claim. Logs docs/log/engine-render.md.


## 2026-10-03 17:43 — native dodge management and standalone character selection

Shared7b26a0c8 DodgeType selector and config defaults/reader oracle2.6M comparisons/0;
sharedc387a35a manager Start/Continue/direction200k dirty cases/1.4M whole-state/call-order
comparisons/0. Linux/Windows headchecks PASS. External reaction/damage/cooldown queries,
manager config reader and native request hosting remain required.

Sharededc373d5 Dive replay passes all32 pinned1003-0354 sessions122489/0 incl10353Pressed;
fresh396/0. Held/HoldTime unavailable in those captures, explicitly counted; next-natural
hooks added by harness. Shared593a592d standalone hero selection uses native Peter/Miles
graph/rig and saved/menu hero. Peter180 Idle/Run frames pass234joints/playing180/6.196676m;
Miles aborts in the remaining GTA clip adapter on missing miles_clips.tsv. Native Renderer
replacement remains open. Details and invocation evidence docs/log/lead.md.

Full seeded Swing668 remains FAIL despite pathmean0.123/max0.349m: velocity first695,
energy711 and camera pitch689 exceed existing tolerances. Native pose57/57 ready/playing,
prior pose/actor continuity pass. Facing old-set bound differs from fresh MSM2; fresh
comparison is retained. No Feel verification or READY. Lead traces actual driver/camera
inputs next; exact evidence scratch/sidebyside/resume/native-third-full/91.2.


2026-10-03 17:46 engine-render: shared2d808627 complete native suit frame6/589824 geometry-composition words/0; external command buffers retained through fences, no in-frame image upload/readback/submission. Corrected119 resident lighting cases/23396352 words/0. Viewed scratch/engine-render/hero/complete/sheet.jpg: Peter crouches/raises arm with half/full occlusion. Synthetic lighting fixtures; actual GTA Renderer integration and suit helper binding still open. No Feel claim.

## 2026-10-03 18:34 — native suit pose binding (anim-blend)

Sharede29b9545 Linux/all-targets and Windows PASS. SkinBinding365d4f0/365ff40
original builder/frame oracle:21 installed Peter/Miles suit rigs +14 controlled
branch rigs,4 modes,4480 frames/28,309,504 matrix words/5040 checks/0 mismatches.
Native hash-miss behavior, mirror maps, QST branch matrices, descendant world
placement and retained prior target matrices match. SuitPart config flags retain
native defaults; all269 catalogue parts use mode0,264 resolved looks PASS.
Lifter lane extraction native/portable11.2M words/0. Renderer integration and
cloth/runtime capture remain pending; full graph entity/fall failures retained.
Evidence docs/log/anim-blend.md and data/scratch/anim-blend/skin-binding.


## 2026-10-03 18:52 — seeded traversal context and Swing camera order (lead)

Shared7553e4b4 explicit prior-frame tracker seed retains native momentum/setup/
exertion while preserving host references and clocks. Shared2b2a5a01 places
CameraEnter105ea30 at native SwingOnEnter132fe71 before physics; GDB call order
matches recorded668. Linux/Windows PASS; ground_host/wallcrawl_host2/2 PASS.
Same frozen668/heading91.2 full58-row numeric comparison keeps position/height/
rope/graph/spacing/yaw within and energy57/57 within, but velocity first695
17/57 and pitch69029/58 fail. No render/Feel/READY. Exact manifests and traces
in scratch/lead/swing/third-camera-order; details docs/log/lead.md18:52.
2026-10-03 19:06 anim-blend: sharedee2da55a native suit creation block passes420
cases/2,654,016 matrix words/0 on21 installed+14 controlled rigs,4 modes and
actual/empty/reversed selected joint lists.112 native helper-placement flags
agree; later4480 binding frames/28,309,504 words/0. Combined5880 checks/0;
Linux/Windows headcheck PASS. Initialize replaces incomplete Empty0-only part
setup; cloth config/render hosting remains open. No runtime/Feel claim.

2026-10-03 19:15 anim-blend: sharedf2361166 native actor/body/suit cloth config
1,200,014 original-code comparisons/0,including defaults,NaNs,both float modes
and Arachnight creation8-byte config selected from5025 owned hero calls. Generic
actor-component reader/assets PASS. Creation replay10048/0 unchanged,warm-up
300 frames/16,058,400 float words exact. Linux/Windows PASS; runtime cloth frame
control/application pending. Evidence scratch/anim-blend/cloth-config.

2026-10-03 19:43 anim-blend: shared982c05c9 HeroClothGravityManager+wind message
controls20,034,644 native checks/0 over1.2M chained frames,4,262,166 target
commands and62,054 exact no-write frames. World gravity now reaches native
simulation parameters; root/world cycles300 frames/16,058,400 words0,cape
creation10048/0,wind-source5,273,907/0. Linux/Windows PASS;runtime control inputs
and cloth-before-skinning remain pending. docs/log/anim-blend.md.

2026-10-03 19:07 msm2-harness: full replay run13 on immutable112749e5 completed all32 pinned
testset.1003-0354 sessions,266 tests/8512 jobs in13648s.244 differential tests pass,15 have no checks,
seven fail (118 session results);20,381,008,411 checks/29,650 mismatches. Animation/legacy schema/Zip
failures remain recorded; unchanged once-oracles skipped. AirTrick15577/0 and SwingKick17079/0 pass
whole32. Table/logs data/scratch/testset-verify/112749e; details docs/log/testset-verify.md. No Feel claim.


## 2026-10-03 19:24 — standalone native character feed (lead)

Shared4830bea44 removes Game's GTA clip adapter/PedModel; native current/prior
poses,actual actor placement,Rig,SuitLook and dt now feed Renderer. Menu hero/suit/
variant choices are wired. Sharedf0316075b logs the actual positive-weight native
layer0 class/handle/weight separately from a new requested Current at weight0.
Draw count/source are sampled after the same frame renders; headless draw0 stays
unrendered. No-clips.tsc Peter/Miles180 Idle/Run frames each pass234/240 joints,
playing178 and6.197/6.025m; shared ground/crawl2/2 and Linux/WindowsPASS. Actual
native render and Feel remain pending; no READY. Details docs/log/lead.md19:24.
Manager numeric defaults/reader a28fecd80: expanded original oracle4.4M/0,
existing manager1.4M/0, fresh installed entry414/3726/0; live manager hosting open.


2026-10-03 19:30 engine-render: sharedf0316075b actual persistent GTA Renderer passes12 native Peter/Miles current/prior graph-pose frames (10/13 suit meshes), asynchronous presentation, resize and hero replacement; Vulkan validation clean. Viewed8-frame scratch/engine-render/native-scene/sheet3.jpg: both heroes crouch/raise one arm over a sunny/dusk downtown roof. Native suit graphs, skin/deferred/SSS, GTA key/local/environment/shadow receiver and HDR/depth before fog/post are wired; independent6-frame external comparison589824 words/0. Diagnostic placement only, no Feel. Warm presentation305–413ms with validation, first-use/resize stalls remain; performance, cloth/web draw and forward/fur paths still open. docs/log/engine-render.md.


2026-10-03 19:40 lead: actual Game f0316075b Peter/Miles180 rows,6 PNGs each
with no clips.tsc. Native draws10/13 on rows30/60/90/120/150; same-frame source,
played handle/positive weight and finite234/240-joint poses pass. Viewed12-frame
scratch/lead/game-native/render/sheet.jpg: both translate with arms out and no
Run leg cycle,then Idle; first VM frame empty. VisualFAIL,no READY. Single
Walk_ToJog request stays phase1/time1/30s; unresolved clip availability/ready and
actor tag initialization are under repair. Numeric playing does not prove feel.
Shared e87ff3a94 adds --frames-from ROW (default0), preserving all scripted
physics/CSV while rendering only requested rows; Linux/Windows PASS.

2026-10-03 20:00 engine-render: shared92be97d53 passes12 native Peter/Miles render frames, validation clean, zero warm/resize native pipeline builds or texture uploads; eight snapshot PNGs unchanged. Viewed12-frame native-scene/live/sheet.jpg includes actual single-sample live frames. Resize4.9s→0.31s in validation run. Completed30-frame1280x720 throughput without validation: Peter27.04ms, Miles33.99ms, three warmups excluded; diagnostic fixed rooftop, not gameplay/Feel. Actual Game held Run pose remains visual FAIL under lead/anim-blend investigation. Shader-source index and camera-up feed are next.


2026-10-03 20:05 engine-render: camera-up published through world/native suit projection and CPU occlusion. Sharedd6bfebdfa12 frames PASS, validation clean;8 default-up snapshots byte-identical. Viewed native-scene/rolled/sheet.jpg: skyline and both heroes rotate together under supplied up. Rolled light bounds68,986 points/0. Shader-source index806a03288 checks all1003 native names/26,793,048 bytes0 plus source invalidation; first suit frame ~6.7/7.0s→2.7/3.0s. Game up/log feed stays lead-owned; diagnostic only.

## 2026-10-03 20:08 — Vehicle model handling setup (vehicle-runtime)

Shared5e9368837 Linux/Windows PASS; native1337d50/134b400 oracle200000 cases/1200000 checks/0,
whole model/handling/subhandling/class-statistic writes. Installed-cache native comparison1654/0.
The trailers model setup explains all three old TRAILER differences:COMz=-1,spring=-36,damping=30.
Compared live handling now827/827 and nonweapon subhandling2315/2315;125 weapon bodies excluded,
as are existing pointer/runtime+140 live-fixture exclusions. Native oracle does compare+140.
Boot/model streaming and Game driving remain open; no whole-session/visual acceptance.
Evidence:docs/log/vehicle-runtime.md and data/scratch/vehicle-runtime/handling/oracle.log.

## 2026-10-03: world-population frame scheduler

Shared bc88c8605 ports native gameSkeleton update-mode/group/element traversal (156fe0/15c260/15c200).
`tse_frame_oracle`:100000 generated trees/1329388 native callbacks/200000 checks/0, including callback link
mutation, first matching mode, exact callback RCX and stack/return slots. Linux/Windows headcheck PASS.
Evidence data/scratch/world-population/frame-oracle.log; docs/log/world-population.md. This is scheduler
semantics, not a booted world or full frame. Runtime integration still needs boot-created model/population
state and all frame callbacks. Inventory corrects434d128 to ped-intelligence factory (its pool434a940),
separate from the already-translated CPed pool434a928; no duplicate pool port or snapshot runtime added.

## 2026-10-03 — Native hero audio geometry (character-audio)

Inherited audio ports remain intact. Shared052d67acb Linux/Windows PASS and Wwise11/11
PASS: native listener transform, ray distance/cone angles, spherical angles and
built-in dispatch400k cases/2.2M checks0. Shared070ff631e adds listener ray selection
and spread/focus gains,600k cases/4,004,194 checks0. Portable arithmetic also matches.
Spatial frame preparation4db7870 follow-up700k combined cases/4,303,579 checks0 is
queued separately. Recorded geometry capture requested; strict reader rejects old
sessions missing its hook. Player positioned mix/gameplay bindings remain open;
no audio/visual acceptance claimed. Evidence docs/log/character-audio.md.

## 2026-10-03 20:20 (engine-render) Actual native-buffer storage

Shared402033498 real Vulkan allocation/Map/Unmap/GPU-address backend passes27 heap/size address-compute cases,9,450,837 readback words/0; nested/concurrent mapping and invalid contracts PASS, validation clean. Native descriptor mapping is explicit; original CPU heap selection remains boot-owned. Log `data/scratch/engine-render/buffer/gpu-test.log`. Boot COM/window/message integration remains open; no boot-return/render claim.

## 2026-10-03 20:19 — native physics update boundary (physics-runtime)

Shared105ac59c3/b375197f8 exposes simulatorUpdate1080dd0 with persistent caller
state and required native services; NativeUpdateServices reuses the existing
solver/level flush. Native boundary oracle:50k retained chains/200k frames/400k
whole-state+order checks/733332 stack checks/0, with controlled service bodies.
Thirteen chained simulator captures plus rag_switch:178764 written words/0
compared or carried, existing residue exclusions retained. Shared7d4e578c1
CPhysics1049720 slice selection: native and portable each400k cases/1.2M checks/0.
Shared50f78e074 full CPhysics1049720 orchestration: native+portable each90k retained
frames/180k state-order checks/1,611,144 return-slot checks/0, including2,502 TLS
config initializations. Simulator-slice1049a80 each200k cases/600k checks/0.
Completion1828060 shared e480ecfac each50k calls/100k state-order checks/0, with
2,208,742 collision groups; reaction/submission/release services remain required.
Linux/Windows headchecks pass. Boot-created objects, downstream native services
and Game integration remain pending; no runtime/render/Feel claim. Evidence in
docs/log/physics-runtime.md and data/scratch/physics-runtime/update.
Required lock/job/clock-service+actual-Teb GS pin98af25a85 full19 NM lives
6644/6644,30,920,984 written words0 translation/recorded/carried;unchanged takes.
Shared56e9af3cd checked five entity/seven slice/two NM alias roots: native+portable
each280k calls/3,075,049 services/10.08M wholeCPU-stack-state checks0;740 positive
classifications,11888 active/4626 queued contact reactions (callees controlled).
physics6/6PASS. Shared85750c66d explicit fragment zero/infinity/NaN/denormal
dt/config edges each260k/9.36M0. Collider strong symbol duplicate removed without
changing the80-function body;shared72bab3123 allfive sessions6073checks0.

Whole public ped actual-Teb pin da43b58bf five sessions/six hooks ran to end:
46448calls/5161 original snapshot faults/576 uncovered/40711 equal/0 differ;
27/30 hook runsPASS. Process/post/ground/narrow have0 coverage stops;impact360/
mover216 still uncovered. Seven successful original saved-call traces extend only
impact77/mover14 trees;sharedefc4cd6618 allfive affected10hooksPASS:11451calls/
21originalfaults/0uncovered/11430equal/0differ. Other20 unchangedhooks retain
da43 proof;original snapshot gaps remain. No status promotion,
complete live world or player ragdoll choice. Native runEntityPhysics/runSlicePhysics
APIs handed to world-population; geometry/virtual reactions/event services required.
Evidence data/scratch/physics-runtime/{native-teb/lives,ped-coverage,contact-reaction,
fragment-edges} and docs/log/physics-runtime.md.

## 2026-10-03 20:34 (engine-render) Actual shared window/presentation

Shared74f15deea:6 real X11 window frames/566,784 RGB bytes0, resize/image replacement/retained frame/UI/events PASS,Vulkan clean. Viewed `data/scratch/engine-render/window/presented/sheet.png`:colour fields+white overlay, no character. Sharedc8bdc9f49 tse_play180frames rc0/Vulkan clean; viewed `window/live/sheet.jpg`:roof empty during initial setup, then Peter Idle. Duplicate play Vulkan setup removed; menu/presenter/device lifetime ordered. Boot native HWND/message adaptation remains open; diagnostic only.

## 2026-10-03: world process and control scheduling

Sharedbd8d6409d outer worldc4fde0:100000 native cases/1562822 callbacks/600000 checks0. Sharedc50240edf
entity-controlc50bf0:native+portable each20000 cases/929696 callbacks/476000 checks0. Native stack-backed
reference lists, callback-mutable gates, deferred AI/physics ordering, vehicle queries and reverse cleanup
match controlled native service calls. Frame/outer/control/portable CTest4/4PASS; Linux/Windows headcheckPASS.
Evidence data/scratch/world-population/frame-suite{,-detail}.log. No boot return, callee implementation,
recorded full-frame or visual claim. docs/log/world-population.md retains scope and initial oracle correction.

## 2026-10-03 20:46 — native standalone locomotion transitions (lead)

Shared91e7fac75 Linux/Windows PASS: native hero Attitude lifecycle and installed profile defaults now feed graph awareness. Existing Peter/Miles Run assertions, including reverse-facing, pass; ground/crawl pass. Actual180-row native Game scripts each playing179 and10/13 drawn meshes on sampled rows. Walk_ToJog advances and returns to Move. Viewed12-frame `data/scratch/lead/ground/attitude/render/sheet.jpg`: both heroes run with changing limbs then Idle. Initial frame is empty; combat/vehicle attitude inputs remain unhosted. This repairs the held ground pose but is diagnostic, without a matching MSM2 reference or Feel acceptance. Swing velocity/pitch failures and full-world integration remain open.

## 2026-10-03 20:47 — Phase 1 charged Idle and host camera adapters (host-integration)

- Merged8ed8e61ed standing charge borrows existing native IdleChargeJump while GTA keeps ordinary walking/driving. Full charge enters42,jumps180,lands/handsback291 at50m; B cancel80 and RT-release unwind85 return without unwanted jump/reentry. Published ground_host+wallcrawl_host pass. Host input history retained across temporary ground ownership.
- Harness live charge_lifecycle-20261003-203350 confirms42/180/291,49.995m,244/249 playing,upright2s landing hold and walk/Y entry. Viewed9-frame charge_charge_sheet.png: Trevor crouches,lands,walks and enters parked car. Car driving/Yexit FAIL remains; injection was already71/75, readPad incorrectly logged foot24. Merged901b73db9 reads actual vehicle axes/triggers; driving cause still under harness probe.
- charge_cancel-20261003-204310 confirms cancellation80 and RT-unwind85, no jump or reentry; viewed both9-frame sheets: crouch then stable GTA idle. No MSM2 reference/READY. Read-only exact state mapping initially reports139/61/121 camera failures; the constant charge view falsely gets8.54e-7deg from acos(dot(f,f)). Stable atan2(cross,dot),without changing limits, leaves1/61/61: charge entry cut0.06m>native0.016m and actual GTA handback view changes. scratch/host-integration/charge-stable-angle-checks.json; production comparator fix is harness-owned.
- Camera seed roll and output rotation now use GTA native order2 algebra (builder13d45f0/extractor2264d0), including exact vertical singular branch. Shared901b73db9 Linux/WindowsPASS, camera_seed_oracle100025 finite cases/1900475 words0 at common host-libm boundary; merged ground_host/wallcrawl/camera3/3PASS. This is not a CRT port or Feel acceptance. docs/log/host-integration.md.

## 2026-10-03: native entity registry dispatch

Shared901b73db9 fed690/fed6e0:100000 native cases/763818 entity updates/94446 TLS initializations/74875
deferred removals/300000 checks0. Live count changes, all33 callback-table targets, callback-mutated registry
and deferred buffers match. Scheduler/control/entity CTest5/5PASS; Linux/Windows headcheckPASS. Evidence
data/scratch/world-population/entity-suite{,-detail}.log. Controlled services; boot/full-world frame still open.

## 2026-10-03 20:54 (engine-render) Shared GPU lifetime and window inputs

901b73db9:owned GraphicsDevice before native window/scene,Renderer borrowing same device;12 Peter/Miles PNGs exact vs previous,Vulkan clean. Viewed `native-scene/shared-device/sheet.jpg`:crouch/raised arm above sunny/dusk roofs,roll intact. 3e35e9fb1:X11 window/key/cursor/capture/coordinate/icon checks PASS,6 presented images566784RGB0/unchanged;viewed `window/complete/sheet.png` colour/UI fixture. Boot Win32 adaptation remains owner work. Fresh MSM2 render config195152words0;full nested scene replay still open. Logs under `data/scratch/engine-render`.

- **2026-10-03 20:45 — native boot buffer service, still incomplete startup** (engine-ambient):
  published c50240edf passes Linux/Windows builds. `boot_resource_test` uses actual
  Vulkan storage for6 native heap contracts:222 checks/0, validation clean; preserves
  device/resource lifetime, native Map failures/output guards, nested maps and contents.
  Window rectangle native/portable each200k cases/800k checks0, outer message loop
  200k/4,245,612 ordered calls0 with controlled OS boundaries. SDL Win32 adaptation
  and remaining device services still gate full boot; no initialized world/Feel claim.
  Evidence `data/scratch/engine-ambient/boot/resource-gpu.log`, `window-rect-check*.log`,
  `window-loop-check.log`; schemas in `docs/re-gta/boot.md`.

## 2026-10-03 21:11 — Native audio cache, panner and suit decisions (character-audio)

Shared31fd487279 audio CTest14/14 PASS. Source parameter/switch caches and native
name hash63bc9701d:4.8M retained operations/14.6M checks0; channel matricese480ecfac:
600k complete-buffer checks0; horizontal panner/builder3e35e9fb1:2.4M checks0,
all also portable. Skin audio3654250 development oracle:20000 retained scenes/
200000 applications/347751 ordered calls/800001 complete-state checks0 against
native code. Controller/asset/component services remain explicit. Player positioned
mix, native subscriptions/HDR timing and gameplay/conduit hosting remain open; no
full-set audio/Feel acceptance. Evidence docs/log/character-audio.md and
data/scratch/character-audio/{shared-audio-suite,skin-audio-oracle}.log.

## 2026-10-03 21:52 — Native positioned speaker math (character-audio)

Full horizontal dispatch4dc5690 published2ec2a9ab8, Linux/WindowsPASS; shared
speaker/panner/suit tests4/4PASS. Mono..7,headphones,continuous spread/focus/center:
native+portable40000 cases/77258 ordered device-cache calls/120001 whole padded
matrix+guard checks0. Existing helper ports reused; device caches required.
Spread template4dc2b30/resize4dc8680 ported: native+portable80000 retained calls/
9769 allocations/1937 failures/240001 checks0, exact original trigonometry and
allocation-failure metadata. Suit removal29138f14e shared2/2PASS, all264 installed
looks/794 parts/4 RTPCs bind. Logs data/scratch/character-audio/{shared-speaker,
shared-skin-remove,speaker-oracle,speaker-portable,spread-oracle,spread-portable}.log.
No positioned Player/runtime or recorded/Feel acceptance claim; device lifecycle,
subscriptions,HDR timing and gameplay event wiring remain open.

## 2026-10-03 22:47 — Native hero event/source lifecycle (character-audio)

Source locator538432b70 shared2/2PASS, native200k retained operations/650001
complete-component/order checks0. Play policy59c5b9584 shared2/2PASS, native+
portable400k retained queries/800k complete-output checks0. Full source event
60d01dc4e Linux/WindowsPASS, shared3/3PASS: native+portable240k dispatches/345044
calls/16049 distance queries/9140 removals/960001 checks0. NPC remap, actions,
last-locator selection, exact distance rejection and cleanup retain original
state/call boundaries. Installed event lookup port: original unpatched loader/
search matches115005 events/3567 banks/138 NPC mappings/50000 initializer cases/
265148 checks0 native+portable. Owned Archives storage; no executable-data loader.
Actual actor/source-pool/per-bank/player bindings, native subscriptions/HDR timing
and audible/recorded/Feel acceptance remain open. Evidence docs/log/character-audio.md
and data/scratch/character-audio/{shared-source-event,event-lookup-oracle}.log.

## 2026-10-03 23:20 (character-audio) Native bank metadata and source allocation

Per-bank playback metadata shared9f16aff36 passes all3018 installed banks/
92245 authored policies plus100k retained initializer cases:298281 checks0.
Source allocation2d4ea40 and row initialization2d4c130 match original native
bodies in native+portable modes:200k retained creates/20k aliased initializers/
160k allocations/127965 failed registrations/4.845M service calls/820k
wholeheap/order/return checks0. Property/registry/queue/listener services are
explicit required inputs; Game lacks actual actor/entity and listener/probe
objects. No positioned playback or audio acceptance claim. Evidence in
docs/log/character-audio.md and scratch/character-audio/source-pool-*.log.

## 2026-10-03 23:31 (character-audio) Native source lifetime and reuse

Creation shared126ff673d source/event/bank4/4PASS. Native full release2d4eff0/
2d4df60 and lookup2d4c6e0 pass native+portable320k retained destroys/160k
subsequent creates/1.28M source queries/6.485M service calls/3.2M wholeheap/
order/return checks0. Deferred generation bits,103901 released slots reused,
failed unregister and auxiliary-link free lists match original bodies.
Actual registry/queue/property services and actor/listener hosting remain
required; positioned Player playback is open. Evidence docs/log/character-
audio.md and scratch/character-audio/source-release-*.log.

## 2026-10-03 23:44 (character-audio) Native prepared channel-frame routing

Full4db8a30 routing around existing native horizontal panner matches20k
cases/89615 prepared frames/221885 service calls/60k wholematrix/guard/order
checks0 in native+portable modes. Minimum-ray selection, spread correction,
2D/full-spread blend and parameter-query miss semantics are retained.
Source lifetime sharedc010d27c1 source-release/creation/event3/3PASS. Actual
2D and subscription services, actor/listener inputs and Player integration
remain required; no positioned/audible acceptance. Evidence docs/log/
character-audio.md and scratch/character-audio/wwise-mix-*.log.

## 2026-10-04 00:04 (character-audio) Native 2D channel fallback

Enclosing routing dfbee0404 published bd59b7443 Linux/Windows PASS; shared
mix/speaker/matrix/parameter4/4PASS. New full horizontal2D balance/steering
4dc50e0 uses existing default/LFE/downmix matrices; original whole function
native+portable40k whole matrices/padding/guards0. Mix now calls this panner
directly:20k retained scenes/89615frames/60k wholeoutput/order/input checks0
native+portable. Native mask allocation/update800k retained operations/2.4M checks0;
actual invalidation4d8b60060000 cases/1.288Mcallbacks/180k checks0 native+portable.
Live links/header mutation and audio-thread dirty routing retained. Required
thread/allocator/subscriber services remain; Player is centered and gameplay/actor
ownership integration open. Logs
`data/scratch/character-audio/wwise-{pan2d,mix-native-2d}*.log`; details
`docs/log/character-audio.md`. No audible/Feel acceptance.

## 2026-10-04 00:34 — Authored hero Sound binding (character-audio)

Native DDL309f690/30c91f0 and Action descriptor832d5b0 bind numeric event IDs,
stored locator hashes, action hashes and borrowed initiator/locator strings.
50000 generated cases plus all18490 installed Peter/Miles Sound payloads:
465608 checks0 against unmodified hash reader/enum lookup. Footstep collision,
Dialogue scheduling and actual actor/source/Player runtime ownership remain open;
no audible or Feel claim. Evidence docs/log/character-audio.md and
scratch/character-audio/authored-sound-oracle.log.

## 2026-10-04 00:46 — Native actor source properties (character-audio)

Native actor caller2d37330 preserves cached name, root normalization, actual
owner generation/index, source flags and live property/shared-slot writes.
Checked pool creation/lookup reused. Native+portable200000 retained calls/
805993 services/800000 whole state/order checks0, including callback mutations,
failed registrations and aliases. Actual actor registry, property/normalization/
shared-slot services and Player playback remain required; no audible/Feel claim.
Evidence docs/log/character-audio.md and scratch/character-audio/actor-source-*.

## 2026-10-04 00:54 — Native shared audio slots (character-audio)

Actual source+18c is a shared-slot index, not a frame/timer; renamed owned API
and docs. Native allocate/retain/release2d55fb0/2d56160/2d55f20 preserve high-bit
occupancy, byte-count wrap and partial16-of48B record resets. Native+portable
800000 retained operations/1600000 whole-state/alias checks0. Actor/event renamed
regressions800000/960001 checks0; actual initialized storage and playback wiring
remain required. Evidence docs/log/character-audio.md and scratch/shared-source-*.

## 2026-10-04 01:06 — Native voice matrix routing (character-audio)

Full caller4db92a0 dispatch reuses checked channel matrices/2D/positioned mixer.
Native+portable20k voice dispatches+20k frame-mix cases/120k whole output/input/
service-order checks0; original full helper tree untouched. Prior-matrix copies,
object configs, device no-write and final LFE write covered. Actual voice/context,
per-ray PCM accumulation, parameter values and HDR/audio-thread timing remain open;
unsupported panner domains explicit, Player still centered diagnostic/no Feel.
Evidence docs/log/character-audio.md and scratch/character-audio/voice-matrix-*.

## 2026-10-04 01:14 — Native horizontal output LFE (character-audio)

Corrected validation around unchanged4dc5690 native panner; output may include
LFE while filtered spatial input remains horizontal. Native+portable40000 speaker
cases/120001 whole matrix/cache-order checks0; enclosing20000 mixed-LFE voice
cases+20000 routing cases/120000 checks0. Actual Player/gain/voice/timing wiring
still open, height/ambisonic3D and pure-LFE2D unsupported; no audible/Feel claim.
Evidence docs/log/character-audio.md, speaker-output-lfe and voice-matrix-lfe logs.

## 2026-10-04 01:26 — Native per-frame voice gains (character-audio)

Complete4db9730/4d6ab60 reuses checked panners for per-frame/output gains and
sum/maximum-magnitude accumulation. Original complete helper tree native+portable
20000 gain calls/89842 frames/60000 whole-output/order/input checks0; combined
routing/voice/gain180000 checks0. Gain/prior aliases, mode/override, device misses,
LFE and vector/scalar NaN behavior covered. Actual voice/context/PCM and native
parameter/HDR timing remain required; Player centered diagnostic/no Feel.
Evidence docs/log/character-audio.md and scratch/character-audio/voice-gain-*.

## 2026-10-04 01:39 — Native voice matrix lifetime/settings (character-audio)

Input/output matrix lifecycle4e374e0/4e4a650/4e4a710 preserves actual pool5/6
allocation, exact-size reuse, failures and partial resets. Native+portable100000
retained operations/300000 full storage/order checks0 (8463 failures,5883 overlaps).
Cached settings4e3ade0:320000 retained merges/64000 self aliases/640000 whole
voice/contribution checks0. Combined routing/voice/gain/lifetime1120000 checks0.
Stored input+d0 semantics named without behavior change; actual allocator,
live voice/listener/context/Player PCM/native timing remain required, no Feel.
Evidence docs/log/character-audio.md and scratch/character-audio/voice-settings-lifetime*.

## 2026-10-04 01:53 — Native audio command writers (character-audio)

Register/unregister and object/playing RTPC command writers preserve original
readiness/key/float gates, partial record layouts and atomic current-queue publish.
Native+portable400000 cases/224431 reservations/1600000 whole record/queue/order
checks0, including20458 queue changes/17233 counter overlaps. Actual live source
record is native Wwise object key; actor identity remains separate. Reservation,
registry/drain/actual audio thread and Player playback remain required; no Feel.
Evidence docs/log/character-audio.md and scratch/character-audio/command-*.

## 2026-10-04 02:03 — Native command ring reservation (character-audio)

Complete4d85d50 fast ring leaf preserves native atomic increment/CAS/rollback,
uint32 size rounding, four-byte guard and wrap marker writes. Native+portable
120000 cases/360000 whole ring/header/return checks0, including6547 wraps and
3871 size-counter aliases. Eight-thread contention:511 native/511 port unique
records, full bytes/pointers/counters exact. Combined command fixture1960002
checks0 per build. Slow wait/drain, initialized queue/registry/Player remain
required; no audible/Feel claim. Evidence command-fast{,-portable}.log.

## 2026-10-04 02:17 — Native command reservation/writer wait (character-audio)

Complete4d85e40 reservation preserves fast-first capacity checks, actual lock/
wait/fence/drain/retry order and header publication. Native+portable100000 cases/
300000 whole ring/header/order checks0;124462 waits+drains,36167 repeated locks.
Complete4d7ed90 writer wait:100000 cases/232124 counter reads/120237 sleeps/
300000 count/scalar/order checks0, including9091 live scalar changes and failed
reads. Actual ticks-per-millisecond scalar gives native0.01ms spin then1ms sleep.
Combined command fixture2560002 checks0 per build. Initialized queue/consumer/
registry/audio thread and audible Player remain required; no Feel claim.
Evidence docs/log/character-audio.md, command-reserve-wait{,-portable}.log.

## 2026-10-04 02:23 — Native audio queue storage (character-audio)

Complete4d7e6e0/4db5210 construction and4d80b50 initialization preserve original
0xd0 record, required stamp/configuration/allocator/Counter, two32-slot pools and
partial allocation failures. Ring now borrows actual queue fields for atomics.
Native+portable100000 cases/232629 allocations/62106 failures/500000 whole record/
heap/ordered service checks0. Combined command3060002 checks0 per build.
Parent engine startup/teardown/consume/registry/Player remain open; no audible/
Feel claim. Evidence docs/log/character-audio.md and command-queue*.log.

## 2026-10-04 02:34 — Native audio queue teardown (character-audio)

Complete queue4d87b40/list4d87a50/history4d7e820 teardown preserves required
action/drain/cancel/context-ref/destructor/free order and native partial resets.
Native+portable120000 cases/360000 whole record/pools/action/context/refcount/
order checks0;69536 context destroys/17144 outside-pool frees/32000 history frees.
Borrowed ring/0xd0 layout retained; combined command3420002 checks0 per build.
Actual processing/destructor/allocator/queue-parent/registry/thread and positioned
Player remain required; no audible/Feel claim. Evidence command-release*.log.

## 2026-10-04 02:47 — Native queued audio command discard (character-audio)

Complete4d85670 teardown discard preserves reference/cancel/cookie/payload
ownership, registered callback address/length, post-callback cursor reload and
capacity wrap markers. Native+portable100000 cases/227401 records/300000 whole
queue/heap/context/history/order checks0;11484 wraps/6962 history callbacks.
Combined command3720002 checks0 per build; published teardown2b2ff4e8c shared
command1/1PASS. Normal consumer/engine startup/registry/voice/Player and actual
parent quiescence/services remain required; no audible/Feel claim.
Evidence docs/log/character-audio.md and command-discard*.log.

## 2026-10-04 03:06 (character-audio) Native Footstep preparation

- Complete prequeuec40a20 and subtype defaults2f5f3d0 ported in existing sound event files. Actual type chain/sender/local hero values retained; foot0/1 selects native locator; local hero collision0.2m and dirty masks exact. Ground collision/material response only located; actor/event bus/audible Player still open.
- Native+portable120000 records/320000 whole-record/type/actual shared-ID ordering checks0;66616 matching types,60035 no-write records. Same policy fixture keeps400000queries/800000checks0; combined1120000checks0 per build. Logs data/scratch/character-audio/footstep-prequeue{,-portable}.log.
- Discard publishedc8948ef74; shared6aa5 command1/1PASS3720002checks0, shared-command-discard.log. No audible/Feel claim.

## 2026-10-04 03:12 (character-audio) Footstep material loudness

- Complete tracker refresh3c94d0/batch3c96d0/apply3c9a20 ported; native cached material, first authored reduction and RTPC3af373a3 exact. Actual registry/row-reader/parameter services required; audio runtime still open.
- Native+portable60000 entries/180000 whole-state/service-order checks0;55605 resolves/97219 row reads/20997 parameters, including callback-mutated handles/config/count/material/later batch flags. Combined policy/footstep/loudness fixture1300000checks0 per build. Logs data/scratch/character-audio/footstep-loudness{,-portable}.log.
- Prior Footstep preparation published321e47f0b Linux/WindowsPASS; shared sound-event1/1PASS1120000/0, shared-footstep-prequeue.log. No audible/Feel claim.

## 2026-10-04 03:30 — Native Conduit Wwise responses (character-audio)

Complete29cc5b0 now ports RTPC/state/switch/trigger response execution using
actual actor/source/DDL/backend service boundaries. Native switch owner gate,
dynamic value-name hashing and missing-actor global8004 handling preserved.
Original unchanged function plus native UCRT hash:120k retained entries/360001
whole records/guards/ordered calls/coverage checks0 native+portable; combined
existing sound-event fixture1660001checks0 per build. Actual actor creation,
Conduit filter/Sound response execution and Player playback remain open.
Evidence docs/log/character-audio.md, conduit-wwise-{oracle,portable}.log.
No audible runtime/Feel claim.

## 2026-10-04 03:34 — Audio playback name contract (character-audio)

Corrected SourceEventEnv playback/control name pointer from output-byte flag
to constchar*eventName using original backend guards/diagnostics. Native Sound
caller deliberately supplies an empty C string; Conduit supplies authoredname.
Existing original caller oracle240k retained dispatches/960001checks0 native
and portable, including name contents/ordered arguments. No numeric changes;
actual playback backend remains mandatory. source-event-name-*.log.
Conduit WWise response e22f373a0 sharedsound-event1/1PASS1660001/0.

## 2026-10-04 03:52 — Native Conduit Sound responses (character-audio)

Complete 29cc9a0 preserves native proxy positioning, source geometry/locator
selection, material switch caches, bank lookup and authored playback names/flags.
Actual actor, transform, source, resource, queue and backend services required.
Native+portable 100000 retained entries / 300001 complete-state/order/boundary
checks0, including 17647 matrix aliases and 7693 source-event aliases; 18816
position queues, 98679 switches and 80605 posts. Combined existing sound-event
fixture 1960002 checks0 per build. conduit-sound-{oracle,portable}.log.
SourceEvent name correction 85424c064 shared source-event 1/1 PASS.
Conduit selectors and audible positioned Player remain open; no Feel claim.

## 2026-10-04 04:00 — Native Conduit source cache (character-audio)

Complete 29cd3f0 preserves cached actual generation/type checks, owner lookup,
scoped DDL factory lifetime, default locator, source flags and final cached handle.
Registry/class/actor/factory/DDL/locator services remain mandatory. Native+portable
100000 retained entries / 300001 complete-state/order/boundary checks0 each;
34434 cached returns, 3891 factory calls, 1517 failed creates, 18737 locator acquires
and 27272 config aliases. Combined existing sound-event 2260003 checks0 each.
Conduit Sound shared 1d470c75f Linux/Windows and 2/2 audio CTest PASS.
Evidence conduit-cache-{oracle,portable}.log and docs/log/character-audio.md.
No audible Player or Conduit selector claim.

## 2026-10-04 04:09 — Native source RTPC command binding (character-audio)

Complete2d53300+2d32f90 now bind checked source lookup and RTPC command writer
with actual SourceRecord pointer keys, native policy/name gates and fade conversion.
Runtime flags/metadata/source pool/queue and diagnostic/reservation services required.
Original full backend+lookup+pool+writer native+portable120k calls/480001 checks0,
2665 actual source keys/45759 diagnostics/53427 suppressed; combined command
4200003 checks0 each. Logs source-rtpc-{oracle,portable}.log.
Conduit cache315757b05 sharedsound-event1/1PASS2260003/0,Linux/WindowsPASS.
Actual actor/registry/subscription/thread and positioned PCM remain open.

## 2026-10-04 04:15 — Native state/switch command binding (character-audio)

Complete2d53550/2d536a0 now bind actual metadata/source policy and native
kind7/8 command writers4d640e0/4d642f0. Names/flags/order/None semantics exact;
switches validate group only, with actual SourceRecord pointer keys.
Native+portable100k direct writers/300k checks0 plus200k retained backends/800001
checks0 each;1541 state posts/7994 switch posts/2625 unknown switch values/464
None states. Combined command fixture5300004/0. Required actual runtime services
and positioned PCM remain open. Logs source-gamesync-{oracle,portable}.log.
LowerRTPC10b6e8eec sharedsound-source+command2/2PASS,Linux/WindowsPASS.

## 2026-10-04 04:28 — Native voice matrix observer (character-audio)

Complete4db7520 forwards actual configs/current matrix/geometry and native
playing/bus identities through mandatory node/context/registry callbacks.
Native+portable100k retained entries/300001 state+defined-payload+order+scratch
checks0 each;83316 playing/16684 bus callbacks. Native unset fields retained;
bus clears00/10 and preserves08. Combined mix fixture1420001/0.
Initial fixture pointer fault and bus-offset mismatch logs retained; no tolerance
change. voice-observer-{oracle,portable}.log. State/switch148d4d126 shared2/2PASS.
Enclosing4e3aa80 and actual positioned Player remain open; no audible/Feel claim.

## 2026-10-04 04:44 (character-audio) Native RTPC reset

- Complete2d52830/4d60c40 source reset and kind5/6 writers reuse native source-pool/metadata/queue ports. Actual SourceRecord key, roundf/CVTT fade, diagnostics at all log levels,20/32-byte payloads and current-queue publication preserved.
- Same command oracle: native+portable100k direct writers/300k checks0 +120k retained backends/480001 checks0 each;4076 real source keys/66231 diagnostics/53769 bypasses/309 curve5. Combined6080005 checks0; source-reset-{oracle,portable}.log.
- Registry/actor/voice/thread/normal-consumer services and positioned Player PCM remain open. Numeric controlled-service port, no audible or recorded-set/Feel claim.

## 2026-10-04 05:02 (character-audio) Retained native voice-update caller

- Complete4e3aa80 +4d6c110/4dbacd0 orchestration reuses checked matrix lifecycle/settings/spread normalization; actual retained records, registry/listener and mandatory existing selector/frame/gain/observer adapters required.
- Same mix fixture native+portable100k caller entries/300001 whole record/heap/history/service-order/coverage checks0 each;144324 allocations/109163 frame+gain updates/87994 observers,3449 aliases and29420 dynamic child-count changes. Combined1720002/0; voice-update-{oracle,portable}.log.
- Actual voice/actor/thread/registry/curve/parameter providers and positioned Player PCM remain open. Controlled stage-boundary caller evidence, no recorded-set/Feel or audible claim.

## 2026-10-04 05:11 (character-audio) Native lower trigger

- Complete2d53810/4d5e450/4d86e70 backend and kind10 writer borrow actual metadata/source/queue. Name precedes InitBank43==3, source precedes policy1, actual SourceRecord key and diagnostics/current-queue order retained; no flags bypass.
- Same command fixture native+portable100k writers/300k checks0 +120k backends/4800010 each;3295 keys/63460 InitBank-unavailable/1588bit20 posts. Combined6860006/0; source-trigger-{oracle,portable}.log. Capture quiet respected through heavy runner.
- Voice caller publishede9badd6e0 Linux/Windows+sharedmix1/1PASS2.57s. Runtime actor/voice/registry/thread/normal consumer and positioned Player remain open; no audible/Feel claim.

## 2026-10-04 05:37 (character-audio) Native event instance lifetime

Complete source acquisition/release2d4d4c0/2d4da20+radius2d4f8c0 port in existing
source_pool files, reusing lower source release. Native+portable12k retained
lifetimes/12k direct radii608516 added checks0 each;10142 pending source completions,
13312 guarded exhaustion rollbacks. Existing3.2M source checks retained,
combined3808516/0. Actual manager/property/actor/position services are mandatory;
full post/consumer/positioned PCM startup still pending. Controlled-original
proof only, no recorded-set/Feel claim. Logs scratch/character-audio/source-instance*.
Triggere634e95c7 sharedsource+command2/2PASS16.99s;Linux/WindowsPASS.

## 2026-10-04 05:46 (character-audio) External audio cookie lifecycle

Complete4d59710/4d607f0 owned external source rows/UTF-16 filenames/failure
cleanup ported in command files+existing oracle. Native+portable100k builds/
100k retained releases600001 added checks0 each;5883 aliases/21567 failures/
34377 memory inspections,combinedcommands7460007/0. Actual allocator/memory
services required;post writer/consumer/positioned PCM remains open. Logs scratch/
character-audio/external-cookie*. Source-instance97ae74522 Linux/Windows+
sharedpool/release/actor3/3PASS6.46s; no runtime/Feel claim.

## 2026-10-04 05:58 (character-audio) Native audio post writer

Complete4d5d700 registry/retained context/actual playing-counter/callback writer
ported in command files+existing oracle. Native+portable200k retained entries/
600001 addedchecks0 each;90470 reserves/43384 context destroys/5337 wrap-to0
counters,combined8060008/0. Actual registry/locks/playing registration/queue/
context destruction mandatory;outerpost/normal consumer/positioned PCM still
open. Controlled-original proof only; no runtime/Feel claim. Logs scratch/
character-audio/post-event*. Externalcookies publishedcd9f3dd5d Linux/Windows;
sharedcommand result follows.

## 2026-10-04 06:08 (character-audio) Native external event-post wrapper

- Complete4d5d620 reuses checked cookie/writer/release; nonzero count allocates
  before readiness, native20B pointer+zeros ignores builder flags, return0 frees
  and nonzero playing ID transfers ownership. Counterwrap0 retains native free.
- Original parent+children intact: native+portable200k direct+100k outer entries/
  1000001 added checks0 each; combined8460008/0. 122032 cookie allocations,
  99033 frees/4339 transfers. post-event-outer-{oracle,portable}.log.
- Published direct writer63d2f1f3e command1/1PASS17.13s,8060008/0. Actual source/
  playing registry/normal consumer/thread/allocator and positioned PCM open;
  fullSourcePost2d51bf0 next. Controlled-services evidence, no Feel acceptance.

## 2026-10-04 06:27 (character-audio) Complete native source-event posting

- Complete2d51bf0 reuses checked pool/instance/policy/radius/Wwise post. Actual
  callback pool/high-bit bitmap/flags/external IDs/pause-frame state borrowed;
  SourceRecord address remains Wwise key. No synthetic Actor/playing IDs.
- Native+portable60k retained entries/240001 whole state/order/guards checks0
  each; 3594 successes/2127 delays/8583 suppressed/25847 early callbacks/
  38319 positions/15k preallocated. Original parent+checked children intact;
  required engine services controlled,propertymask0. Combined8700009/0,
  source-post-{oracle,portable}.log. Wrapperf2f2919d1 shared1/1PASS18.61s.
- Actual delay/dialog/callback consumers/Actor/source/registry/thread/positioned
  Player startup remain open. Controlled evidence, no recorded-set/Feel claim.

## 2026-10-04 06:31 (character-audio) Actual external event metadata policy

- Complete2d2bc80 uses actual ready lookup/36B record and asset registry, live
  bankBase/stride then checked bank policy. Special-row flags/padding preserved;
  native kind/distance-load/resource-store order retained on output aliases.
- Original lookup/policy intact; native+portable120k/360001 added checks0 each,
  41315 successful/30783 special/30552 asset resolutions/5218 aliases. Existing
  installed metadata265148 retained,combined625149/0. external-policy-*.log.
- SourcePosta834b1fcc shared4/4PASS30.17s,command8700009/0. Actual Actor/registry/
  bank/consumer/thread/positioned Player remain open; no recorded-set/Feel claim.

## 2026-10-04 06:44 (character-audio) Native instance callback and canonical half

- Complete2d52560+enum gate use actual instance/bitmap and exact4B queue message;
  retain duration/completion/dialog paths. Queue/dialog consumers still required.
- Existing ToHalf public boundary handed off engine-render06:35. Single tiny
  branch now integerRNE as original3079ae0 immediate0;10447 raw-mode failures
  removed. No other tube/renderer functions changed or conversion duplicated.
- Native+portable100k callbacks/gate/rawhalf modes400001 checks0 each;5190 queues/
  1783 durations/31078 dialogs. Combined9100010/0,instance-callback-*.log. FPU
  status bits excluded. Whole shared tube regression follows publication.
- ExternalPolicy89a57a824 lookup+sound2/2PASS2.51s. Actual Actor/registry/thread/
  callback+normal consumer/positioned Player open; no recorded-set/Feel claim.

## 2026-10-04 07:08 (character-audio) Native callback consumer

- Complete2d51090 consumer now composes checked source release and loop reload
  PostSourceEvent. Native copy-before-consume, live bitmap, first completion
  sentinel, dialog removal, callback order/fields preserved; actual queue and
  Actor/registry services remain mandatory.
- Same command oracle: native+portable3006 retained successful posts/1486loops,
  12024 composed whole-state/ordered-service checks0 each; prior9.1M retained,
  combined9112035/0. Logs scratch/character-audio/source-callback-consumer-{oracle,portable}.log.
  Original consumer and checked children unchanged; controlled actual services,
  no recorded-set/PCM acceptance.
- Published callback6f6158ea4 shared5/5PASS42.52s including fulltube20k/19972built0
  after canonical half rounding fix. Native normal consumer/thread/Actor startup
  and positioned Player remain open. No rendered session.

## 2026-10-04 07:22 (character-audio) Actual source callback/delay queue

- Complete six native queue constructor/init/peek/consume/reset/scatter-copy
  bodies now use borrowed SourceMessageQueue in existing command files; native
  wrap guard/packed indices/partial writes/ordered overlap copies preserved.
  Actual storage and producer serialization/lifetime required.
- Native+portable985558 wholeheap/return checks0 each:10k initialization,100k
  raw gates,10k retained24-step lifetimes,50k header aliases;1197 actual overlaps
  and423 wraps. Original functions/actual WineCRT copy intact.
- Original callback consumer also uses unpatched native Peek/Consume on real
  queue9f6a620;3006 retained lifetimes/1486loops/24048 composedchecks0 each,
  combinedcommands10109617/0. Logs scratch/character-audio/source-message-queue-{oracle,portable}.log.
  No recorded-set/Actor/thread/normalconsumer/positionedPCM acceptance.
- Consumer7415f97d8 shared audio4/4PASS29.41s,Linux/Windows; queue shared checks
  follow publication. No rendered session.

## 2026-10-04 07:34 (character-audio) Delayed native bank-event consumer

- Complete2d51340 uses actual queue/Post/Release; loaded post-before-consume,
  failed-bank cleanup, first-wait40B rotation-and-return and pendingpause
  boolean/append/swap/live rereads match native. Actual source/bank/pause/registry
  services required; SourcePostEnv Pause now retains real bool return.
- Same oracle native+portable2127 retained two-step requests/8508 added whole
  state/order checks0 each;889 waits/961 errors/277 ready/515 pauses. Original
  consumer+queue+checked children intact. Complete256 bankstatus names0;
  combinedcommands10118382/0. Logs scratch/character-audio/source-delayed-consumer-{oracle,portable}.log.
  Initial fixture kind0/live gate corrected, no production workaround.
- Queue d451b1a03 shared4/4PASS29.25s,Linux/Windows. Actual Actor/asset+banks/
  playingregistry/thread/normalconsumer/positionedPCM still open. No rendered
  session or recorded-set/audible acceptance.

## 2026-10-04 07:47 (character-audio) Native event control command writer

- Complete4d59e80/size4d86b60 now queues retained event action kind34/40B.
  Shares existing Post registry lookup/retain/lock body;102/15/1 statuses,
  ordered writes and currentqueue publication preserved. Actual registry,
  platform and reservation providers remain required.
- Same oracle native+portable200k/600001 added whole state/order checks0 each,
  90470writes/59530missing/50000unready/7033aliases. Previous Post/outer and
  source/consumer proofs retained,combined10718383/0. Logs
  scratch/character-audio/event-action-writer-{oracle,portable}.log.
- Delayedconsumerd34fec1b8 Linux/Windows+shared4/4PASS28.99s. SourcePause/control
  enclosing backend next; actual Actor/registry/thread/normalconsumer/positioned
  PCM remain open. No rendered or audible acceptance.

## 2026-10-04 08:03 (character-audio) Native source event controls

- Complete source pause/resume/stop2d50640 +instance search2d4d980 reuse actual pools, metadata, playing token and checked action writer. Native+portable120k controls+queries/600001 new whole-state/order checks0 each:26201writes/13662external/16199specificplaying/772aliases;previous commands retained,11318384/0 total. Original parents/roundf/queries/writer unpatched; required backend services controlled. Logs data/scratch/character-audio/source-control-{oracle,portable}.log.
- Native duration conversion preserved across raw/FTZ/all4 caller rounding modes. Initial811 host-round failures retained; complete private Wine roundf6e2f0 sequence fixes them without fixture restriction or FPU mode override. Native actionwriter b0220855a shared Linux/Windows+audio4/4PASS30.11s. Playing registration next;actual Actor/banks/registry/thread/normalconsumer/positionedPCM remain open. No recorded-set/Feel acceptance or audible runtime claim.

## 2026-10-04 08:14 (character-audio) Native playing registry

- Complete original4d73130/4d730f0/4d74860 registration+27-size growth compared with ports in existing command files. Native+portable100k register+100k growth/500001 new whole-state/order checks0 each;80000success/20000null allocation/388288 existing rehash rows/5792 cookie wraps/5883 input aliases,11818385 combined commands0. Required heap/locks controlled, original parents unchanged. Logs data/scratch/character-audio/playing-registry-{oracle,portable}.log. Post registration now receives full36B native key/token/external payload.
- Source controls0f5bdf80b shared Linux/Windows+audio4/4PASS33.29s. Composed Post+actual registration and native cancel/release next. Actual Actor/banks/registry startup/thread/normalconsumer/positionedPCM remain required;no captured-set verification/audible runtime/Feel claim.

## 2026-10-04 08:22 (character-audio) Post with actual playing registration

- Same command oracle50k original Post->Register->Grow parents, controlled registration answer removed in newmode. Native+portable200001 new whole-heap/global/ordered-service checks0 each;29146registrations/4140allocationfails/13871grows/25006cookies/1278zero-IDwraps/2252aliases. All original bodies/previous proofinputs retained,12018386 combined commands0. Logs data/scratch/character-audio/playing-post-{oracle,portable}.log.
- Playing registrybe5f66f26 shared Linux/Windows+audio4/4PASS41.56s. Token cancel/release and actual ResetEvent/SetEvent completion next. Actual Actor/banks/registry startup/thread/normalconsumer/positionedPCM remain required;no audible runtime/captured-set/Feel claim.

## 2026-10-04 08:34 (character-audio) Native playing token cancellation and release

- Complete native4d747d0/4d73540/4df88d0 cancel/release/observer drain ports reuse checked cookie release;original parents intact. Native+portable100k/300001 new whole-heap/global/ordered-service/defined-payload checks0 each:76376releases/148113observers/16965context destroys/24463cookie frees/27948End+Reset-Set pairs;old proofs retained,12318387 combined commands0. Undefined observer scratch padding excluded;fully-defined24BEnd compared whole. Logs data/scratch/character-audio/playing-lifetime-{oracle,portable}.log.
- Post7de1c205f shared Linux/Windows+audio4/4PASS42.80s. Actual Post-token lifetime composition next;heap/critical/context/observer/event/startup providers remain required. Actor/normalconsumer/thread/positionedPCM still open,no recorded-set verification/audible runtime/Feel claim.

## 2026-10-04 08:51 (character-audio) Actual posted-token cancellation composition

- Original Post->Register->Cancel->Release50k lifetimes native+portable200001 new whole-state/global/ordered-service checks0 each:24884 registered/released,8361End callbacks,2774cookie frees,1087successful zero-ID wraps,2265command aliases;all previous proofinputs retained,commands12518388/0. Logs data/scratch/character-audio/playing-token-{oracle,portable}.log. First null-End fixture crash preserved and illegal mock voice mutation fixed only;production unchanged.
- Lifetime55d681 shared Linux/Windows+audio4/4PASS45.19s. Native observer routing next;actual subscription/metadata/Actor/banks/startup/thread/normalconsumer/positionedPCM still required. No recorded-set/audible runtime/Feel claim.

## 2026-10-04 09:01 (character-audio) Native playing observer removal

- Complete typed4da3ab0/entry4e1d230/event4dbd1c0+leaf4e04d10 ports reuse one private108/268 registryreader. Native+portable150k/450001 new whole-state/global/ordered-service checks0 each:73409typed/52447event/36642cleanup/26257contextdestroy/9515recursionguards/12500locks/4072signals/8824aliases,12968389 combinedcommands0. Originalparents intact,defined scratch fields only;required subscriptions/metadata remain explicit. Logs data/scratch/character-audio/playing-observer-{oracle,portable}.log.
- Posted-tokena9ea8b448 shared Linux/Windows+audio4/4PASS44.78s. ActualRelease->observerrouter composition next;Actor/banks/startup/thread/normalconsumer/positionedPCM still required,no audible runtime/recorded-set/Feel claim.

## 2026-10-04 09:08 (character-audio) Actual release and observer registry composition

- Original Release->Drain->typed/event Router->entry/leaf30k lifetimes native+portable120001 new whole-heaps/live-globals/cross-stage order checks0 each:30000releases/46453typed/13893event/19298cleanup/6948contextdestroy/10884End/8491cookie frees. Prior proofinputs retained,13088390 combinedcommands0;logs data/scratch/character-audio/playing-observer-lifetime-{oracle,portable}.log. Defined native descriptor fields only,originalparents intact.
- Observerrouters6ac2ab16c Linux/Windows published;actualsubscription/metadata/platform/heap/voice/startup services stillrequired. Actor/thread/normalconsumer/positionedPCM integration open,no audible runtime/recorded-set/Feel claim.

## 2026-10-04 09:28 (character-audio) Native object position updates

Complete4ddc440/4df0f30/4dbbb40+raw listener transform ported in existing
position APIs. Nativeportable120k/360001 added whole-state/status/order checks0
each,48k overlapping inputs/39412 allocations/26731 emitterrefresh/47539
listenerrefresh; combined position4,663,580/0. Actual registry keys/live
component ownership/u16 rows/type/dirty/failure ordering retained; native
parents intact, required acquire/pool/spatial refresh providers controlled.
Initial CRT import and portable rounding fixture stops retained/fixed,
production unchanged. object-position-{oracle,portable}.log.
Prior observer6ac2 audio4/4PASS47.26s; actualRelease->Router e33bbe61d
Linux/Windows+audio4/4PASS47.61s,13,088,390commands0. Actual Actor/startup/
normalconsumer/positioned PCM remain open; no recorded-set/Feel claim.

## 2026-10-04 09:35 (character-audio) Native positioned component acquisition

Complete4dda470/510 cached/lazy acquire parents ported;actual owner/key/
allocation/init/failure teardown order retained. Nativeportable60k direct
acquisition and actualregistry->acquire->position parents,180001 added0 each;
20k cached/12465 created/7535 failures/6426 destroy-free pairs. Original
parents intact;required constructor/vf/heap/refresh services controlled.
Combined position4,843,581/0; position-component-{oracle,portable}.log.
Previousposition41efc9e75 Linux/Windows+position/matrix2/2PASS4.39s.
ActualActor/startup/normalconsumer/positionedPlayer remainopen;no Game/Feel.

## 2026-10-04 09:47 (character-audio) Actual positioned class constructors

Emitter4defcb0/listener4db7240+listenerVFinit4dbae20 ported;actualclass roots
and suppliedmetadata/native defaults+signedzero retained. Nativeportable60k
direct/actualregistry-acquire-constructor-initializer parents,240002 added0
each;44853 registrations/22432 emptyheads/3428 counterwraps,zero controlled
constructor/VF answers. Combinedposition5,083,583/0;position-constructor logs.
Requiredheap/spatial/destruction/startup providers explicit;no Game/Feel.
Acquire2e0549219 Linux/Windows+position/matrix2/2PASS6.80s.

## 2026-10-04 09:56 (character-audio) Positioned component teardown

Full4defe90/4deff30/4db7710 ported:actualpool order/inline suppression/live
nested buffers/probe/context/classunlink/terminalmetadata/Cppdelete exact.
ReleasePlaying context-ref block factored into one shared checked helper.
Nativeportable60k/180001 added0 each;15k probe removals/5658 retire/3247
destroy/9962 C++ deletes,combinedposition5,263,584/0. Originalparents intact,
required heap/probe/metadata services controlled. position-lifetime logs.
Ctor e5ca17fc4 Linux/Windows+position/matrix2/2PASS7.62s. Shared command
checks next;emitter arraywrapper/actualstartup/Actor/normalconsumer/PCM open.
No current-set/Game/Feel claim.

## 2026-10-04 10:24 (character-audio) Native audio-object registration

Complete4ddb2d0 registration/4ddb760 growth/4ddaea0 lookup/4d692e0 listener-key
query/4d8b810 voice constructor ported. Native27-prime selector shared with
playing growth; actual metadata/default56B row/context list borrowed, required
heap/destruction/spatial services explicit. Nativeportable100k original roots,
400001 new checks0 each:6363 object/5968 node/17443 bucket allocations/16580
registered/3420 failures. Full heap+actual globals/default padding+result+
provider order exact;combinedposition5,663,585/0. Logs object-registry*. Original
parents/constructors/VF intact; no controlled component answers. Previous
teardown e58c4105c Linux/Windows+audio6/6PASS56.77s,commands13,088,390/0.
Actual Actor/startup/banks/normalconsumer/thread/positionedPCM open; no audible
Game/captured-set/Feel claim. Details docs/log/character-audio.md.

## 2026-10-04 10:34 (character-audio) Native object teardown and registration chain

Full4df0340 object/4d8b850 base teardown ported; playing+object observers share
one exact12B drain reader. Nativeportable60k original roots/180001 new0 each,
109048 observers/211090 component frees/13333 lists/5455 aliases; live storage,
manager and current/future component mutations exact. Another100k actual
registration→object/base→real positioned-component teardown/400001 new0 each,
2037 cleanups/20987 frees; zero controlled destructor/VF answers. Combined
position6,243,587/0; object-{lifetime,registry-lifetime} logs. Registryc3b2e
Linux/Windows+audio6/6PASS58.43s. Required metadata/heap/observer startup and
actualActor/normalconsumer/thread/positionedPCM remain open; no Game/Feel.
Details docs/log/character-audio.md.

## 2026-10-04 10:49 (character-audio) Native unregister and real component teardown

Full4ddcad0 one-key/4ddc900 retained-list sweep ported. Nativeportable60k
original roots/180001 new0 each:96288 node frees/34607 retire/16696 destroyed/
23242 pool4 frees,positive3278 emitter+3268 listener original teardowns.
Fullheap/classroots/provider order exact;combinedposition6,423,588/0.
Initial7542 fixture differences fixed by restoring earlier acquire mock's
emitter entry; port unchanged/cases retained. Coverage correction: previous
registration cleanup proved450 listeners/zeroemitters, not positive emitter
teardown. Prior ea89a25af Linux/Windows+audio6/6PASS64.40s. Logs object-removal*;
actual retirement/startup/Actor/consumer/PCM still required; no Game/Feel.

## 2026-10-04 10:59 (character-audio) Native active-emitter registry

Full4ddaef0 retaining lookup/4ddb5c0 active add/4ddb8c0 growth/4ddcb80 retire
ported. One owned bucket allocation body preserves object/emitter rehash
policies; actual c2ea998 initialization remains required. Nativeportable60k
original/composed roots/180001 new0 each,all4rounding/FTZ:11381 alloc/10441
frees/17834 found/2166 missing/14770 word clears. Actual retain→unpatched
revive→add/grow matches;fullheap/registry/result/order0,combinedposition
6,603,589/0. Logs active-emitter*. Previous removal6230aab84 Linux/Windows+
position/matrix2/2PASS21.00s. ActualActor/startup/consumer/thread/positionedPCM
open; no Game/captured-set/Feel claim.

## 2026-10-04 11:06 (character-audio) Native unregister-to-retirement composition

Another60k original unregister/sweep→4d8ba30→4ddcb80→object/base/component
teardown roots,240001 new0 each nativeportable. Actual registry7006 removals/
1755 word clears/7006 emitter+10518 listener frees;zero controlled retirement
answers. Fullheap/class roots/actual24Bregistry/order exact,oldcases retained;
combinedposition6,843,590/0. No production changes/native patches. Logs
object-removal-retire*. Active303ff466d Linux/Windows+position/matrix2/2PASS
21.00s. Requiredstartup/Actor/thread/normalconsumer/positionedPCM stillopen;
no Game/captured-set/Feel claim.

## 2026-10-04 11:24 (character-audio) Scalar/array emitter allocation teardown

- Ported complete4df03c0 wrapper on checked inner destructor:reverse128B array teardown,cached count/16B preheader,live sized-delete count and unsigned wrap. Same original nativeportable40k roots/120001 new checks0 each,79980 components/10000 scalar+10000 array deletes/2860 empty arrays/3650 live-size changes;combinedposition6,963,591/0. Fullheap/class/result/provider order exact;original parents intact.
- Initial fixture count3+NULLmetadata crash corrected onlycallback;all cases retained,failedlogs/core kept. Logs data/scratch/character-audio/emitter-allocation-{oracle,portable}.log;details docs/log/character-audio.md. Actual-retire659255571 Linux/Windows+position/matrix2/2PASS23.58s. ActualActor/registry/thread/normalconsumer/positionedPCM required;no Game/Feel claim.

## 2026-10-04 11:33 (character-audio) Position update dirty queues

- Ported complete union4defb10/insertion4d869d0 and nativefind/growth;shared sorted-key helper preserves existing listener query. Actual32B dirty/subscription lists,inline1/heap,live callback header rereads,overlapping sorted move and capacity wrap retained. Same oracle100k nativeportable roots300001new0 each,plus30k original positionedUpdate→unpatched queues/find/grow90001new0 each;22936 actualglobal changes/zero controlledqueue answers,wholeheap/global/provider order exact,position7,353,593/0.
- Unbound memmove fixture import bound to actual Wine UCRTmemmove+memcpy,parents unchanged;failedlogs retained. Logs data/scratch/character-audio/position-dirty-keys-{oracle,portable}.log. Prior emitter898c63063 Linux/Windows+position/matrix2/2PASS25.96s. ActualActor/startup/thread/normalconsumer/positionedPCM required;no captured-set/Game/Feel claim.

## 2026-10-04 11:50 (character-audio) Observer subscription cache teardown

- Ported complete4e1c560/4e1c920/4e1c2d0: four nested24B arrays,cached backward counts/live pointers,ordered flags/frees,two40B-row passes and free-list reset. Same original nativeportable40k roots120001added0 each,151138 pool0/17731 pool16/9937 unregisters/1655 second-pass observers;wholeheap/metadata/registry arguments/provider order exact,commands13,208,391/0. Original parents intact;required heap/registry terminals controlled.
- Initial raw-array/pointer fixture Store fault corrected onlycallback,all cases retained,failedlogs/core kept. Logs data/scratch/character-audio/subscription-lifetime-{oracle,portable}.log. Dirty0c9149bbd Linux/Windows+position/matrix2/2PASS29.25s. Actualsubscription matching/metadata/Actor/thread/normalconsumer/positionedPCM required;no captured-set/Game/Feel claim.

## 2026-10-04 11:56 (character-audio) Actual subscription unregistration

- Ported complete4d8a300 pointer-list leaf:actual reference/identity/swap-last/preserved tail/live count/status1/2. Original nativeportable100k direct roots200001new0 each plus40k cache lifetime→unpatched unregistration120001new0 each;3499 actual removals/zero controlled unregister answers. Wholeheap/reference/slot/provider order exact,commands13,528,393/0. Required heap/reference creation/metadata remain explicit;old lifetime cases retained.
- Logs data/scratch/character-audio/subscription-unregister-{oracle,portable}.log;previous teardown5cc1676f6 Linux/Windows+audio6/6PASS76.07s,position7,353,593/0. Actualmatching/Actor/thread/normalconsumer/positionedPCM required;no captured-set/Game/Feel claim.

## 2026-10-04 12:17 — character-audio: subscription removal parent

Complete4e19060+query/erase/rowreset,one private sorted-key reader reused
by ownedposition. Nativeportable each100k roots/400001new0 plus30k original
observer callers/120001new0,1926 releases/1446 actualunregisters;wholeheap/
result/order0,14,048,395commands0. Required4e18940 matching+heap remain
explicit,all other parents unpatched. Prior623b audio6/6PASS76.05s.
Logs subscription-observer-removal-*. Actor/thread/normalconsumer/positioned
Player PCM stillopen;no captured-set/audible Game/Feel.

## 2026-10-04 15:41 — character-audio: property entry removal

Preserved shutdownWIP/output:complete4e18940/query/erase/four-levelcache
nativeportable each100k roots/400001 new0,actual outerparent composition
included;862 actualunregisters/2361 livepostfreecounts,14,448,396commands0.
Required lower4e18d10+heap remain explicit. New depth reuse+raw-array fixture
corrections checked;failedlogs/core retained. Prior76638 audio6/6PASS77.27s.
Logs subscription-property-*. ActualActor/thread/normalconsumer/positioned
Player PCM remainopen;no captured-set/audible Game/Feel.

## 2026-10-04 15:56 (character-audio) Native subscription value parent

Complete4e18d10+4e1c380, identical32-bit query/erase reused. Same oracle:
native/portable100k original query/erase/cache/property/entry/outer roots,
400001 new checks0 each;27693 lower calls/2234 actual unregisters/
3333 post-free counts. Original parent chain intact,4e18400+heap only
controlled. Whole state/result/order0;combined14,848,397commands0.
Logs scratch/character-audio/subscription-value-{oracle,portable}.log.
Prior94861ec1a Linux/Windows+audio6/6PASS77.10s;position7,353,593/0.
Required lower matching/Actor/thread/normalconsumer/positionedPCM remainopen.

## 2026-10-04 16:15 (character-audio) Complete typed subscription removal chain

4e18400/4e18700/4e18210+byte24B/uint64-key16B queries/erases and
cache depth1/0 compose all original4e19060 parents. Nativeportable60k
roots/240001 new0 each,2880 actual unregisters/353 keyed empty buffers
retained. Full five heaps/result/provider order0;onlyheap controlled,
combined15,088,398commands0. Fixture NULL-growth fault fixed,port unchanged;
failedlogs/core saved. subscription-tree-{oracle,portable}.log. Prior2112cc
Linux/Windows+audio6/6PASS78.66s;position7,353,593/0. Separate event family,
registry creation/Actor/thread/normalconsumer/positionedPCM remain required.

## 2026-10-04 16:20 (character-audio) Canonical suit-audio name copy

Private CopyName removed; skin_audio.cpp uses checked common30822a0
CopyBounded (anim972b74d39/862d8cace). Existing original3654250 oracle:
nativeportable20k retained scenes/400k add-removes/1,420,001 checks0 each,
unchanged prefix/truncation/terminator/tail. skin-audio-strings-{oracle,portable}.log.
Typed-removal6d266380c publishedf4006796c Linux/Windows; one combined
shared audio pin follows. Actual Actor/thread/consumer/positionedPCM open.


## 2026-10-04 16:46 (character-audio) Native registration cleanup

Complete4e06b50 first-reference16B row removal,4d8d380 source-list
unlink/defer/free-list,4dac6e0 ID drain and4e15b10 finalizer ported.
Nativeportable80k original roots/320001 new checks0 each;17111 found/
2889 missing/8467 duplicate rows,1294 inline/15588 heap/16803 deferred,
99660 registered removals/14984 live-manager changes/15883 shifted
bounds/5917 expanded/5417 late counts. Wholeheap/globals/result/order0;
original parents intact,4da3730 router+heap required and controlled.
Combined15,408,399commands0; logs registration-cleanup-{oracle,portable}.log.
Priorce8f2399c Linux/Windows+audio8/8PASS83.22s,including264 actual suit
looks and position7,353,593/0. Actor/registry/thread/normal consumer/
positionedPCM remain required; no audible Game or Feel claim.


## 2026-10-04 16:56 (character-audio) Native registration routing and finalizer composition

Complete4da3730/4da37c0/4e1b040/4e06e90 ported around checked source/
reference removal and registry retention. Nativeportable100k original
node/event/router/finalizer roots/400001 new checks0 each;68634 typed/
45051 event selections/12527 last-owner destroys/9961 locks/1850 signals,
40061 manager changes/3794 source changes. All original parents intact;
actual descriptor/selector/OS/heap/vf3 boundaries required and controlled.
Wholeheap/globals/result/order0;combined15,808,400commands0. Logs
registration-routing-{oracle,portable}.log. Prior5fe8ce75a Linux/Windows
+audio6/6PASS85.71s. Actual Actor/registry/thread/normal consumer/PCM open.


## 2026-10-04 17:16 (character-audio) Native registration selection and full finalizer tree

Six selectors4e1a420/6a0/520 and4e04a10/4890/4710 +40B sorted queries
ported; checked reader/queries reused. Nativeportable120k original roots/
360001 new0 each:85127 selected/34873 missed/116515 fallbacks/3461
context hits. Defined descriptor fields checked separately because original
reset copies uninitialized stack padding; whole tree bytes retained.
Actual finalizer→drain→router→original selectors→reference/registry
chain30k/120001 new0 each:64264 descriptors/5409 destroys/17811 row
removals/2736 locks/505 signals. No controlled selector answers; actual
metadata/OS/heap/vf3 required. Combined16,288,402commands0; logs
registration-tree-lifetime-*. Priorf8b4404e8 Linux/Windows+audio6/6
PASS84.41s. Registry creation/Actor/thread/normal consumer/PCM open.


## 2026-10-04 17:27 (character-audio) Event subscription context traversal

Complete4e031b0 leaf and4e03550 context-kind ported around required
4e15b10 finalizer. Live control qword/terminal bounds, cached signed
40B outer counts/live storage and selective scratch resets preserved.
Nativeportable100k original roots/300001 new0 each;80191 callbacks/
1504 defaults/13123 aliases/1613 negative counts/6217 shifted terminal
bounds/20659 relocated outer arrays. Wholeheap/order0, original queries
and parents intact; only finalizer boundary controlled. Combined
16,588,403commands0;event-subscription-context-*. Prior9fea7de39
Linux/Windows+audio6/6PASS84.75s. Higher event traversal/Actor/registry
creation/thread/normal consumer/positioned PCM remain required.


## 2026-10-04 17:36 (character-audio) Event subscription parent traversal

Complete4e03290 kind/4e03950 entry/4e03720 property reuse checked
context operations/40B queries; default-before-key, live control, cached
signed counts/live storage and selective scratch resets retained. Native
portable60k original parent roots/180001 new0 each;7138 callbacks/7874
aliases/1936 negatives/2178 relocations/2175 late counts. All original
lower/query bodies intact, only finalizer controlled;whole trees/heap/
order0,16,768,404commands0. event-subscription-branch-*. Prior04cb2e259
Linux/Windows+audio6/6PASS87.57s. Outer4e01dd0, actual registry/Actor/
thread/normal consumer/positioned PCM remain required.

## 2026-10-04 17:54 (character-audio) Complete event subscription outer traversal

Original4e01dd0 and all lower/query bodies retained: native/portable40k roots/120001 new0 each,1263 finalizers/2353 aliases/1291 negative counts/259 relocations/279 late counts. Private control/cache invariants and whole-state/order exact; only required finalizer controlled. Commands16,888,405/0. Priorca6b733bc Linux/Windows+audio6/6PASS85.54s. Logs data/scratch/character-audio/event-subscription-outer-*. Actual observer chain/Actor/thread/consumer/positioned PCM still open.

## 2026-10-04 18:00 (character-audio) Event observer through actual subscription/finalizer/source lifetime

Original observer/leaf/outer/lower/query/finalizer/drain/router/source all intact: nativeportable40k/160001 new0 each,10561 finalized/7911 drained/6322 inline removed/1589 deferred/15199 destroyed/2106 aliases. Whole heap/free-list/globals/order exact; only required OS/vf3 controlled. API flag0 corrected; old inputs retained. Commands17,048,406/0. Prior0f5e566eb Linux/Windows+audio6/6PASS89.92s. Logs data/scratch/character-audio/event-observer-lifetime-*. Actual startup/Actor/thread/consumer/positioned PCM open.

## 2026-10-04 18:11 (character-audio) Concrete checked typed/event observer backend

AudioPlayingObserverBackend composes checked trees/cache/finalizer with mandatory actual vtable/heap/manager/drain/lock/vf3 providers. Nativeportable20k intact typed observer roots/80001 new0 each,3020 last-row releases/3682 unregisters/415342 storage relocations. Existing40k full event chain unchanged and now uses backend; whole-state/order exact. Commands17,128,407/0. Prior3e47c3a9e Linux/Windows+audio6/6PASS90.52s. Logs data/scratch/character-audio/observer-backend-*. Actual startup/Actor/thread/consumer/positioned PCM open.

## 2026-10-04 18:28 (character-audio) Native normal audio consumer control boundary

Original4d82b80 control/inline cases100k/400001 new0 each nativeportable,38602 wrapping/51876 markerchanges/15466 configurations/5105 clocks/16084 aliases. Whole queue/cache/count/order exact; other authored execution remains mandatory. Commands17,528,408/0. Older Reserve fixture mock was restored to original head; first failed logs/core retained. Prior e0810ad4f Linux/Windows+audio6/6PASS93.62s. Logs data/scratch/character-audio/command-consumer-control-*. User delivery priority received; next helper expansion paused for live audio contract. Actual Actor/thread/full consumer/positioned PCM open.

## 2026-10-03 21:19 (engine-render) Native buffers retained until frame completion

39282e6a5:12 native Peter/Miles images exact at matching invocation,Vulkan clean;skin/queue/hero/resident-light4/4PASS. Zero steady driver buffer allocations. Completed300-frame1280x720 rooftop diagnostic Peter5.93ms/Miles6.76ms,1scene/1AO. Viewed `data/scratch/engine-render/native-scene/buffer-pool-reference/sheet.jpg`:both crouch/raise arm above sunny/dusk roof,rolled views intact. Not end-to-end gameplay or Feel. Logs `native-scene/buffer-pool-{reference,regression,performance}.log`; details docs/log/engine-render.md.


## 2026-10-03 21:40 (lead) Seeded Follower history and Swing input isolation

- Shared2b0b5b1bf Linux/Windows PASS. Standalone --seed-follow-turn YAW PITCH restores native Follower angular speeds once before CameraEnter,with the recorded Swing camera history. ground/crawl2/2 and5CLI guardsPASS;726-row production matches scratch across105 columns exactly,default run unchanged. Native8 restored bytes equal and1288 other Follower bytes preserved.
- Frozen668/91.2 native camera/stick yaw initially matches,then loses existing angular speed; restoring that history reduces pre-686 yaw error3.10→0.14deg. Native ahead probes hit a Manhattan building from669,LS probes remain clear;native lateral avoidance begins686. Controlled native distances+once-only turn history pass all58 numeric gates. Actual LS run still fails velocity27/57 andposition3/58. No production query replacement,tolerance change,images or READY. Evidence scratch/lead/swing/follower-history-port andfollower-collider-port;details docs/log/lead.md.

## 2026-10-03 22:10 (lead) Native landing contact eligibility

Sharedca41aa749 Linux/WindowsPASS. Complete JumpLocal vf26 landing gate now feeds the air
adapter from actual clip, processor flags and mover contact; height proxy removed from that
gate. Native200k cases/1.2M checks0 within expanded jump-exit oracle4,000,001/0. Ground/crawl
2/2PASS, including charge42/180/291,Bcancel80,RTreturn85 and stable-after-land guards.
Actual unseeded unchanged peter_ground.pad,Peter/Miles2031 rows each2030playing/finite:
state changes107→25,standing landing1580 remains grounded,no negative-contact landing rows.
Formerly landing1578 began with contactTime-0.7166666 and oscillated Fall/Idle until1656.
Evidence scratch/lead/ground/jump-contact; same-call recorded inputs wait next daily set,
no whole-set verification or Feel/READY claim. Viewed12-frame jump-contact/render/sheet.jpg:
both jump,crouch→stand,then running jump and final Idle;running landing1830 arms out remains
to diagnose.17 PNGs each,same-frame draw/source/playback gatesPASS;all2031 physics rows equal
the headless run. Diagnostic without a matching MSM2 reference.

## 2026-10-03 22:35 (lead) Unseeded native walk/jump/swing/landing loop

Actual Game Peter/Miles each1160 frames,1159 positive native playback rows,finite motion:
walk→charge262→50m Jump540→natural hunter Swing725→release742→landing755→Idle788→Run920→Idle1045.
No scripted state/graph/tracker/camera history entry seeds. This is headless gameplay evidence,
not Feel acceptance. The Game omitted WebRopes::update; shared6ccade76b now advances the native
manager each simulation step using installed igLoc hand matrices times the actual actor.
All previous logged cells remain identical on both1160-row runs; webropes/ground/crawl3/3PASS,
Linux/WindowsPASS. Actual live-point native web draw and matching reference remain pending.
Evidence data/scratch/lead/game-loop/playable andweb-update; details docs/log/lead.md.

## 2026-10-03 22:55 (lead) Actual native Game live web draws

Shared53da4a616 Linux/WindowsPASS feeds simulation-owned live rope spans to Renderer,
including native generation/index, points, width, tiling and linear flag. Per-step/hero-swap
span clearing and same-frame native_web_draws/native_web_ropes/native_web_points CSV added.
Extending only held RT at the same unseeded plaza start produces natural Swing725..825,
SwingJump826, landing1062, Run/Idle return. Peter/Miles each1280 rows/1279 playing; live
polylines745..945, one rope with11..80 points. All previous headless CSV cells unchanged;
ground/web/crawl3/3PASS. Actual37 PNGs each preserve prior motion/playback cells and draw
10/13 suit meshes plus one native web on sampled rows760..940, zero stale draw counts on
unrendered rows. Viewed12-frame game-loop/web-render/sheet.jpg: both jump, swing on a thin
dark web, land, then Idle. No MSM2 reference or Feel/READY claim. Cloth simulation feed,
previous web spline/knots/cones, full world and matching traversal acceptance remain open.

## 2026-10-03 23:20 (lead) Game-owned suit poses and native cape simulation

Shared961e7dc2c/ee5ba016d Linux/WindowsPASS: Game owns native SuitPose and advances ordered
part current/prior matrices every simulation step, including skipped renders. Renderer now
consumes those cloth-modified matrices and retains GPU resources; hero/suit changes release
old simulation state. Compact native_parts.csv records actual paths/assets/joint counts and
current/prior matrix hashes. Default Peter/Miles1280 rows each3834 prior chains pass; all74
sampled PNGs byte-identical to the earlier render. Viewed12-frame suit-render/sheet.jpg.
Saved-choice CLI reuses the native suit menu format;4 malformed/mismatched choice guardsPASS.
Actual Arachnight1280 rows/37 PNGs:1279playing,one cloth part/1287 native tasks including
creation warmup,3834 prior chains0,part hashes identical headless/render,prior motion and
playback unchanged,Vulkan clean. Viewed12-frame suit-cloth-render/sheet.jpg: cape folds
through jump,web swing,rolling landing andIdle. Runtime gravity/wind controls are unavailable,
explicitly logged0; no fabricated mirror/actor/controller values. Matching MSM2 reference,
full native actor/world/voice and user acceptance remain open; no READY.

## 2026-10-03 23:52 (lead) Game native cloth gravity and swap readiness audit

Shared626850586 Linux/Windows PASS: Game initializes the native gravity manager and
feeds its frame update the actual traversal TM+801 byte. The unseeded Arachnight1280-row
loop emits1279 root-space commands; all prior motion/playback remains exact,3834 part
history chains pass and each1279 cape matrix output changes versus creation-only gravity.
Ground/crawl/gravity-cycles/part-pose4/4 PASS. Actual37PNG matrices match headless exactly,
Vulkan clean. Viewed12-frame cloth-gravity-render/sheet.jpg: cape folds through jump,
Swing and flips,then settles Idle. Wind/axes actor messages remain unhosted; diagnostic,
no matching MSM2 reference or READY. The actual Game swap API probe also preserves
placement/velocity/camera at four hero changes and releases103 cape allocations to0;
each new graph has one frame without entity/prior pose. That gap is retained as a failure
pending checked graph initialization. Suit changes evaluate on their next simulation step.

## 2026-10-04 00:12 (lead) Native hero swaps stay visible; menu game clock stays paused

Shared375e659e8/ce614759d Linux/Windows PASS. The same80 SDL presented-frame input
sequence makes49 actual Game calls. Simulation frames remain0..48 through31 paused
menu frames; three return steps are16.7ms,versus66.7ms in the old shared build. Actual
renderer stats record10 Peter/13 Miles meshes on all49 steps,including initial frame0
and the first frames after both hero swaps. Viewed12-frame menu-hero-after-frame/sheet.jpg:
both native heroes stand through suit-menu switches without disappearing. Scratch menu
preferences only. The four Run/Swing API swaps retain call placement/velocity/camera,
have current/prior pose+suit ready on the next actual step and release old cloth to0.
Default Peter/Miles and Arachnight each1280 rows now1280playing/pose-ready,3840part rows,
3837prior chains0; all prior motion/graph/camera and non-cloth matrix outputs remain exact.
Ground/crawl/part/input/menu5/5 PASS. Native Idle requests its class during the first frame;
initialization runs after that step,without extra clock/physics/request. An earlier too-early
placement aborted and remains in diagnostic logs. Animation owner is refining the API
to retain the first full emitted command-tree pose. Matching MSM2 reference/Feel remains
open; no READY. Runtime wind/axes messages,actual world/actor/voice and driving still open.

## 2026-10-03 21:46 (engine-render) Actual upload commands and GPU completion

5014b6d52:64 DIRECT/COMPUTE buffer uploads1,048,396words0; held actual GPU verifies busy reset/timeout and client-release lifetimes. Buffer BDA9,450,837words0 retained. Native12-frame PNGs exact,Vulkan clean; viewed `native-scene/queue/sheet.jpg`:Peter/Miles crouch/raise arm above sunny/dusk roof,roll intact. Native COM/allocator/event integration remains ambient-owned; monotonic upload signals only, no boot return/Feel. Logs `data/scratch/engine-render/buffer/queue{,-detail}.log`, `native-scene/queue.log`.

## 2026-10-03: world/population required native services

Published142c0ba38 world/population7/7PASS, including new f03640 live-pool result application:
original10k cases/15,044 velocity callbacks/57,344 intelligence callbacks/40k state/order checks0.
Callees are controlled, while manager/count/bitmap mutation, result rows and SIMD mean are compared.
Traffic allocator/reference/lock/job replacements moved to test-only fixtures; seven translated trees
now require full register/stack native services. Publishedff1203a32 actual BootTrafficServices direct/IAT
adapter matched installed UCRT300k calls/10.2M register/stack/overlap checks0. Shared Linux/WindowsPASS.
Evidence data/scratch/world-population/{native-world-suite,traffic-boot-oracle}{,-detail}.log.
Boot completion, external worker registration and the actual live world frame remain open.


2026-10-03 21:59 engine-render: publisheda8eff338c actual Vulkan upload tests2/2PASS,
256 native buffer transitions,64uploads/1,048,396words0,64odd-byte copies/131,072guard bytes0.
Held-GPU completion/reset/client-release and BDA27cases/9,450,837words0 retained; validation clean.
Native COM/events/allocator integration stays boot-owned; no boot-return or Feel claim.
Publishedb84825e44 procedural web bounds2b59d90 original1.6M checks0; asset subsets3.20M0.
Logs data/scratch/engine-render/{buffer/barriers,world/procedural-bounds}.log; web draw pending.

## 2026-10-03 22:08 — Initial camera view and native vehicle exit inputs (host-integration)

Shareda14a91c58 Linux/WindowsPASS: camera placement now seeds the camera-system base
node as well as the mover matrix/lens. First view/first queued push64cases/1152words0;
existing native GTA coordinate oracle1900475words0, ground_host/wallcrawl/camera3/3PASS.
Native camera blend formulas unchanged; standing-charge entry/handback cuts remain.
Harness drive_input-20261003-210939 confirms continuous/restarted native driving
21.6/21.0m/s over34.0/30.1m; viewed both9-frame drive sheets: Trevor enters, drives
into plaza arch and remains seated. Y exit stillFAIL. Native164fa10 consumes io75
edges and timed history; controlled SETNEXT→ioUpdate produces current1/one edge
but history0, so normal75 alone is insufficient. Harness owns actual history take
and device injection. No new Feel/READY. Evidence docs/log/host-integration.md and
scratch/host-integration/{camera/node-tests,exit/input_native}.log.
## 2026-10-03 22:10 (anim-blend) Native cloth lifetimes and clip event payloads

Sharedbcebaf38a Linux/WindowsPASS: cloth lifetime/frame completion uses original
record removal,world destructor and task graph constructor/reset/destructor.
All21 suits x3600+both full takes:1,605,936,920 float words identical,23/23 heap
baselines restored; lifecycle/gravity CTest4/4PASS,cape creation10048/0. Runtime
Game cloth/pose hosting still pending. Shared4dda3bcb3 authored clip audio reader
170068/0 with independent complete-payload digests,100classes/6000clock frames
preserve traversal order/time,host/assets/suits5/5PASS. Character-audio owns
handling/playback. Pinned32 graph643503a7 completes14pass/18fail:entity2573/23068,
fall152/1083,retag1/57 failures remain;hero-only command capture installed for
next natural take. Evidence docs/log/anim-blend.md and scratch/anim-blend.

## 2026-10-03 21:57 (vehicle-runtime) Native vehicle call paths and task services

Pinned31fd487279 all8 veh-traffic-1 hooks69405 port/native checks0; recorded3269
failures and uncovered queries remain. ProcessControl's former3 native stack-lane
differences are fixed by complete CRT call-path integration. Sharedff1203a32 driving
required-service migration:7 freshTLS+2 old callbacks35652 port/native0, recorded1131
fresh+997 old failures retained. Entry100k native reference-pool constructors/400k
whole-task/input/registry checks0;4/4 vehicle oraclesPASS,Linux/WindowsPASS. Entry/exit
lifecycle, scheduling, MoVE/IK and Game driving remain open; no runtime/Feel claim.
Evidence data/scratch/vehicle-runtime/{control/shared,driving/services-shared} and
control/probe-prep-complete.log; details docs/log/vehicle-runtime.md.

2026-10-03 22:32 engine-ambient: actual native upload COM bridge37e161a20 Linux/WindowsPASS; boot resource/command/callback3/3PASS. DIRECT+COMPUTE64 actual GPU uploads/262144 byte comparisons/265060 total checks0, native reset/close errors, public refcounts, entry-stack/LastError guards and real completion events. Device ownership remains renderer-bound through all work; full boot has not returned. Logs data/scratch/engine-ambient/boot/command-shared.log.

## 2026-10-03 22:24 — native procedural web material draw (engine-render)

Shared5323c8aea six static tube frames use the installed core/knot material graph programs, authored textures and explicit scene framebuffer input. Indexed/independently expanded/resident paths match13,271,040 colour/depth words0, with1,900–2,269 covered pixels per frame; suit regression passes and Vulkan validation is clean. Viewed `data/scratch/engine-render/world/web-draw/sheet.jpg`: white curved/linear ropes on a dark field, no character. This is core/material evidence, not knot instance rendering or Feel acceptance. Native procedural packing whole20k-case oracle passes after correcting swapped colour/UV references (failed log retained); model placement400k/78M header+dirty checks0. Details `docs/log/engine-render.md`. Persistent actual Game rope feed/frame and native previous-spline history remain pending.

Shared8cef3e6c3 native core scene test passes12 Peter/Miles frames with10/13 suit meshes, one rope core on0..4 and none on5; live1/1 and snapshot8/32, warm pipeline/texture/buffer allocations0, resize/hero swap and Vulkan validation pass. Both release images exactly match independently repeated no-web scenes. Viewed native-scene/web-core/sheet.jpg: crouch/raised arm above sunny/dusk roofs with a thin white core; actual Game point feed, native previous spline, knots/cones and Feel remain open.

## 2026-10-03 22:44 (anim-blend) Native suit pose API

Shared78abc9536 Linux/WindowsPASS; simulation-owned SuitPose retains binding,
cloth and current/prior matrices independently of render frequency. All264
looks/794parts (54 cloth parts) survive source replacement/prior/heap checks.
All21 cloth suits x600frames:174,988,800 original current/prior matrix words0;
4/4 CTestsPASS. Full installed entity-locator oracle (including six hand hashes
and static offsets) adds1,304,000 exact matrices; pose/root/query total2.284M/0.
Game cloth hosting and visible suit comparison remain pending; no Feel claim.
Evidence docs/log/anim-blend.md and scratch/anim-blend/suit-pose/summary4.json.

### 2026-10-03 22:42 — native vehicle entry callbacks and lifecycle (vehicle-runtime)

Shared37e161a20 exit-history-1003 four entry callbacks861calls/3444state+return checks0
against native AND recording;195 snapshot pages0unreadable. Shared60d01dc4e native
enter/release/exit/release100k cases/1.6M guarded-task,return,input,registry,config checks0;
4/4 vehicle oraclesPASS,Linux/WindowsPASS. Existing native clip-manager coverage reused
and extended by approved transfer; caller allocations retained, last-owner virtual delete
services untested. Actual boot pools/scheduler/Game/native clip composition+IK remain open.
New actual inputs reduce original-recorded driving gaps to3AApre+1signals, but expose
4d7665/eb6ee0 missing port branches; recipe extension queued,20-hook regression pending.
Evidence data/scratch/vehicle-runtime/entry/{recorded/shared,exit-release-shared},
driving/exit-history and docs/log/vehicle-runtime.md. No gameplay/Feel verification.
## 2026-10-03 22:50 (world-population) Required native world services and population initialization

Required-service traffic142c0ba38 all45held traffic_22/23/24 calls/engine225checks0.
Boot external population workers2542b5073 held18/18PASS,vehicle jobs9,ped0explicit;
independent positive94ec30 native20k/680k register+stack+heap checks0. Actual
direct/IAT boot memory adapter300k/10.2M0 retained. BootWorldFrame composes live
skeleton/actual TEB/timer with existing physics/NM callbacks, gated on successful
startup; no replay-state initialization. Shared3aaa0c8b4 direct+actualboot pool/
config CTest4/4PASS:each d69050/d4e8d0 pool20k/180kchecks0,each d6a5a0/13b9040
configuration20k/200k0,including live config mutation/native rounding/TLS.
Boot not returned; d6a6d0 startup prefix/arrays and actual Game world frame open.
Evidence docs/log/world-population.md; scratch/world-population/native-services/,
boot-workers2/ and population-config-suite{,-detail}.log. No runtime/Feel claim.

## 2026-10-03 22:55 (anim-blend) GTA native pose composer CRT relift

Shared850cf0f0d Linux/WindowsPASS; core17 retained composition trees use native
UCRT register/stack effects, replacing explicit host memory-call overrides.
compose_oracle/three bridges4/4PASS,300,000 whole-arena cases0;all11 held compose
captures164,536 original written words0 differences. Spring held capture has no
pages/call; no full network/driving/runtime claim. Vehicle owner reuses core API.
Evidence docs/log/anim-blend.md and scratch/anim-blend/compose-crt/summary.json.

## 2026-10-03 23:06 — Native input and comparison evidence (msm2-harness)

Frozen GTA exit-history-1003 proves software SETNEXT75 reaches current1 but leaves
all5609 observed history snapshots zero; native held842/842 and timed421/421 return
false. Identical12Y/release through the existing XInput recorder fills659 history
snapshots and performs unforced native enter/exit:1202 task callback pairs complete,
final player upright on foot, full memory4385169408B/0 skipped. Both nine-frame sheets
viewed:Trevor sits/stays versus gets in/gets out/stands. Host owns the production repair.

Charge cancel/unwind camera snapshots578/575 are fully readable. +494 drops0.05236rad
on each return, while +440/+444 remain -pi/+pi; native relative pitch drops about3deg.
Both nine-sheets viewed:Trevor crouches then stands; each still fails61 handback camera
rows. Native field interpretation/fix is owner work. No READY or mechanics verification.

Native reference readers identify actual hero graphs from Idle/Run snapshots and retain
only same-hero observed pre-script locomotion:Peter59/Miles15 ground-prefix rows are
BeamIdle, not Idle; all existing known states/vectors and Swing790 rows unchanged.
Comparison requires state/class/clip coverage on every shown native row; actual58-row
Swing verdict remains velocity/path FAIL. Ownership/prior guards12, coverage11, cache7
cases and Python checks PASS. Exact evidence and hashes in docs/log/msm2-harness.md,
docs/log/sidebyside.md and data/recordings/gta/{exit-history-1003,exit-device-history-1003,
charge-camera-1003}. Repaired daily full-set recording remains scheduled00:05.

- 2026-10-03 23:26 engine-ambient: Sharedd65b31797 Linux/WindowsPASS; thread-local default TEB/TLS plus scoped actual TEB accessor. Eight workers compare2.4M original GTA TLS calls/4,803,325 checks0; callback700k0/random regression3/3PASS. Only regenerated --gs gTeb translations use scoped pointers; boot host/scheduler remains serialized. Actual GPU+UI startup reaches CreateWindowExW at1f4311e; fullboot has not returned. Evidence data/scratch/engine-ambient/boot/teb-shared.log,boot-size-shared.log.

## 2026-10-03 23:35 — Native vehicle control and boot task routes (vehicle-runtime)

Sharedf996fe951a:14 direct+14 registered boot callback routes,48228 native-state/return
comparisons0;5/5 vehicle oraclesPASS. Actual control update1278/held842 calls now match
recorded outputs after correcting replay image-pointer/output addressing;225-page
snapshot SHA unchanged. Each route still has4 native/recorded task differences.
Native+portable CControl retained200k update/query pairs/1M checks0. BootVehicleBindings
registers17 existing native roots with full CPU/current TEB/required traffic services;
it creates no player/vehicle/pool/scheduler. World owner composes after this published
check. Earlier20-callback suite50880 native checks0 and exit-decision12-hook suite16912/0
retain recorded failures. Natural exit-device capture is available for the next port;
MoVE composition/seat/IK/Game and driving acceptance remain open. Evidence
data/scratch/vehicle-runtime/driving/boot-bindings/shared +docs/log/vehicle-runtime.md.
## 2026-10-03 23:34 — native suit and rope frame ownership (engine-render)

Simulation-owned SuitPose replaces renderer-owned binding/history (e775fcf10).
Default12-frame images exact; Arachnight/classicMiles12-frame15/13meshes pass with
installed PhysicsConfig+ModelsPlaced gravity only. Viewed suit-cloth/sheet.jpg:
hooded Peter cape folds behind raised-arm crouch; no runtime controls/Feel claim.
Lead owns actual per-step Game producer.

2026-10-04 native fur state/sampler prerequisites: original172 state creations +
200k ordered state choices1,005,355 checks0; all five texture sampler descriptors
200k/13M raw words0 (63d2f1f3e), nine original defaults retained. Shared60e55bb37 assets
checks32 authored32B headers exact; generated headers absent. Initial fixture
home-space/source failures retained. Actual Vulkan culling4.805M colour/depth0
and equal-depth3003120;12 current/prior native scene images byte-identical,
Vulkan clean. Viewed fur/sampler-raster/scene-sheet.jpg:raised-arm crouches/
rolled roofs/whitepink cone fans. Final sampler view/update, native per-frame
LoD/wind, full fur GPU draw/resource bindings/voxel pass0x26 and graphless shadow selection remain open; diagnostic/noFeel.
Complete GPU sampler fields b7ee69716:780 volume address/filter/border/bias/LOD
cases199680 exact channels0; cache restore sampler/pipeline builds0,5 preGPU
guards.12 native scene PNGs exact,Vulkan clean;viewed sampler-gpu sheets show
colour grids and raised-arm Peter/Miles rooftop crouches. Final view selection
and runtime fur producer/draw remain required.
Retained D32+S8 boundary63ff10821:160 native EQUAL/disabled/reference/reversed
cases566618 colour/depth/stencil checks0,copy/LOAD/borrowed preservation,
6 preGPU guards/cache restore0.12 scene PNGs exact,Vulkan clean;viewed stencil
sheets show white/black gates and rooftop crouches. CTest source-root d8a7b6dc2
routes published caches correctly; current renderer+hero2/2PASS,frozenRun14
fixture/old clip-Y failures stay retained. Native fur draws remain unhosted.
Native device shim1a0fc0f22 resolves the streamed bias marker:original whole
2cd43e0 retains raw GetDesc words but subtracts50 before D3D12 creation only
for >25/unordered. Four FTZ/DAZ modes200k/8.4M words0,70195 marker paths;
GPU788 cases/201728 exact channels0,decoded/restored caches0,5 guards.12 scene
PNGs exact,Vulkan clean;viewed device-sampler sheets show rooftop crouches/
cones and six brown sampling grids. No guessed clamp or live streaming proof.
Shared6d72327cf native fur primitive:original ordinary/Wind VS+PS,four authored
2D textures,procedural t2 and fixed/retained-primary samplers. Three actual suit
parts(TheEnd/Peter+Miles FlyFresh),12 native bind-rotation frames compare
14,745,600 exact colour/depth/stencil words0 against independent expanded
triangles/resource packets,18 guards,no resident uploads/readbacks/submissions.
Ordinary hero PASS and12 scene PNGs exact,Vulkan clean;viewed fur/draw sheets
show isolated hood/blue-purple gloves and rooftop crouches/cones. Actual live
fur per-mesh LoD/wind, native voxel pass0x26 and graphless caster selection still required;diagnostic/noFeel.
Native parameter placement09005e05f:200k original warm-TLS roots/9.6M raw
words0,171428 base/output aliases,33572 null blocks,26256 negative counts,
5 guards;actual original name hash/order/subset filters retained. Actual Actor
parameter buffers remain required. Sharedb84f199b0 portable-SIMD original proofs
retain0,including9.6M placement words; native parameter-to-GPU composition12
frames/14.7456M exact words0/18guards andall12PNGs exact,Vulkan clean. Viewed
fur/composed/sheet.jpg:isolated rotating hood/blue-purple gloves;no live/Feel.

Sharedc2780b2b4 graphless caster:original whole selector200k/3M0,full entry
writer400k/52M whole-storage/order0 plus state200k/600k cache+indices0,
native+portable. Required Fx/alignment/uniform services explicit;initial
fixture descriptor/premature allocation failures retained. Actual VS/PS
12 authored part frames/1,474,560 exact atlas-depth words0/5guards;fur14.7456M0
andordinaryhero PASS,all24fur/scenePNGs byte-identical,Vulkan clean. Viewed
caster/checked sheets:rotating hood/glove depth silhouettes,isolated coloured
parts,andPeter/Miles raised-arm rooftopcrouches/cones. Actual collector,
livefur producer,voxel andfull catalogue remain open;diagnostic/noFeel.
Sharedddb09b403 original Fx body nowcomposes400k calls/38.4M words0,
266666views/66666ID-output aliases/4guards,native+portable. Both192/384B
allocations/unwrittenbytes/mode56 exact;entry103.2M/state600k0. Normal
graphlessroot passes separate entryMode0;Fx requiredonlymodes2..5.
Shared11037351e wholegraphless2ae8f20 caller200k/1.2M state-cache-result0
native+portable;11765 post-raster rereads,12212 nativeextra-clears,168416Fx/
219372skip cases;entry103.2M/Fx-clear38.4M0 and2 pre-service guards.
Actual2adfea0/3133b60 andFx body unpatched;services/frame producers required.
Shared1fd6f8c7c fur b1 parent composition200k/12.4M storage/source/order0
native+portable;25k original type2 clears and25k type5 source writes.
Resolved collector2b4961e..49902 composes original parameters+LoD:50k branches/
29,243,748 arena/cursor/queue/source checks0 each;43,748 queues/49,576 overflow
calls/1,888 null overrides/12,500 template aliases across4FTZ/DAZ modes.
Override subset ID is the separate resource descriptor,not LoD ModelSubsetData.
Three fixture failures/firstlogs retained;actual2b45460 parent packet/Actor/
overflow and queue ownership remain required. No unchanged GPU rerun/no Feel.
Shared2a801e8b5 native MatDraw prefix200k/38.4M storage words0/16 rounding-FTZ
modes; portable50k/9.6M0/four nearest-only modes. Explicit actual IDs/flags/alpha,
ordered source aliases/signbit4096-CVTT; directed-portable guard preserved.
Shared4ea3a0480 resident fur requires actual four-word packet,27 source-ID guards.
GPU/hero/scene3/3PASS:14.7456M fur+1.47456M caster words0,all36 PNGs exact,
Vulkan clean. Viewed packet-gpu sheets:hood/gloves rotate,raised-arm rooftop
Peter/Miles crouches. Actual Game packet/Actor/LoD-wind and frame services remain
required;controlled diagnostics only,no full-catalogue/runtime/Feel claim.
Shared6b49fa0b5 actualoptionalGS:12 nativevoxel stage frames/5,880,852 all7
attribute-colour-depth words0;caster18-strip/absent/restore101394depth0.
Geometry/fur/scene3/3PASS,warm pipelines0,all36PNGs exact,Vulkan clean.
Viewed voxel/checked sheets:projected trianglesflip,Peter/Miles roofcrouch.
Actual voxel fragment volumes/environment/frame providers remainrequired.
Shared1d6091794 persistent3D UAV/SRV volumes:original7-volumeCS copy557700
words0,whole3Dclone/depth1 68704words0,7guards/twoheld snapshotsPASS.
Four GPU jobsPASS,all36 PNGs exact,Vulkan clean,warm allocations/transfers0.
Viewed volume-checked sheets:copiedcolourcells andPeter/Miles roofcrouch.
Actual fragment/environment/parent frame providers remainrequired.
Shared70d95418a nativeGS+diagnostic voxelPS12frames73728six-volume payload
words0+768depth0,6paired/6singleplane paths. Four GPU jobsPASS,all36PNGs
exact,Vulkan clean,warm allocations/transfers0. Viewed fragment-checked sheets:
packedplanes changecolour,Peter/Miles roofcrouch. Native regularPS/pass3
material/environment/Actor/frame providers remainrequired;no live/Feel claim.
Sharedde2369d93 wholevoxelpass3 binder native/portable2/2PASS:200k roots,
73.8M storage/state/order0 each,133334uniform aliases/18182callback snapshots,
6guards;canonicalentry/Fx tail retained. Actualdepth/raster GPU states,
regularvoxelPS/environment/Actor/frame providers remainrequired.
Sharedc248ff92a nativefixedstates/GPU6/6PASS;final3a2c3f0bb geometryPASS.
Whole state tables1,009,857checks0 eachnative/portable.12 binder-fed frames
73728volume+768preserveddepth0,6conservative/6ordinary;subpixelLESS/ALWAYS
sixframes384depth0/3guards/cache0. All60priorPNGs exact,Vulkan clean.
Viewed state-final payloadplanes +state-checked Peter/Miles roofcrouches.
Regularvoxelprogram/environment/Actor/frame remainsrequired,no Feel.
Sharedec5686572 voxelprogram/primary-view originalnative+portable200k/
49.6Mchecks0 each,threeviewpaths/26666aliases/4guards;GS regressionPASS,
36PNGs exact/Vulkan clean. Viewed selection-checked packedplanes,nocharacter.
Actualfur2b08dc0 overridespixel withPS_BaseMapMaterialVoxel;that shader also
requiresfull lighting/volumehierarchy. Actualbatch/environment/Actor staysopen.

Native retained rope CRC/old-spline resampling/packed previous positions checked
against20k original chains:7.67GB defined GPU bytes0. Shared790a41d9b12-frame
cache/rebuild/prior/release/hero-swap counters pass, warm driver allocations0.
Projection c767cf78e moves clip-Y flip into Vulkan viewport: independent6-frame
velocity error<=0.00214pixel;13.27M indexed/expanded/resident words0. All12 scene
PNGs exact, Vulkan clean; viewed native-projection/sheet.jpg: Peter/Miles raised-arm
crouch/thin core over sunny/dusk rolled roofs. History currently advances on draw,
final-frame refraction and temporal reprojection pending; no traversal acceptance.

Platform mouse confinement/release proven by real X11 server relative motion,
6 presented frames566784RGB0; viewed window/confinement/sheet.png colour fields/UI.
Native knot prerequisites:102 installed headers/918 fields0; classified placement
400k/78M0; cull/dither whole20k330859knots0 +frustum400k0. Knot-model draw and cones
still pending. Details and failed/corrected motion-reader logs:docs/log/engine-render.md.

- 2026-10-03 23:38 engine-ambient: Native window adapter904de0fc7 Linux/WindowsPASS;4 actual PlatformWindow creations/166 callback/live rectangle/style/DPI/rejection/lifetime checks0 on UI executor. Installed icon retained, construction callbacks run on requesting guest. Original GTA WndProc now reaches WM_CREATE input router6d8cdc/GetKeyboardLayout. Focus/position/message pump remain explicit gaps; boot has not returned. Evidence data/scratch/engine-ambient/boot/window-create-shared.log,boot-window-shared.log.

2026-10-04 complete fur voxel batch429c7d4b0: native/portable100k roots each/
210,247,824 storage/source/order/draw checks0;391302 entries/315350 draws,
13044 nonpositive/10871 repeated/326079 ready callbacks/6689 late subsets/
5116 null tables/4 extent guards. Original parent/selector/binder/cleanup tail
unpatched; streaming and GPU terminal services controlled and still required.
First fixture device slot4 collided with adjacent blend cache; corrected only
new fixture to0..3,port unchanged,failed pin/GDB retained. Three shared checks
PASS/all36 stage PNGs exact/Vulkan clean;viewed voxel/batch-address-fixed sheet:
magenta/purple planes/projected triangles,no character. Actual full shader
lighting/volume environment,streaming/Actor/frame and Feel remain open.

2026-10-04 native buffer readiness/copy659255571: nativeportable600k retained
calls each/22,821,590 state+copy+order checks0;300k immediate/30003waits/
10716progress/38935copies/14553actualallocation aliases/4guards. Original
2b3e450/2c901e0/immediate2c7dd60+false2c836a0/device2c572b0 intact; terminal
fence/progress/deviceVF controlled. Synthetic sync dependency removed because
installed gate is literal false. Initial3GPUchecks/all36stagePNGexact/Vulkan
clean;viewed buffer-checked sheet purpleplanes/triangles,nocharacter. OnlyCPU
checks repeated after gate/router changes. Actual upload/environment/Actor/
frame/Feel remainrequired. Existing14555 modules contain no native voxel draw;
real lighting environment exports located for bounded reuse audit,no newtake.

2026-10-04 explicit native-null SRVs f031ca810/2ab9b3204: actual enabled-device
capability, never missing-resource fallback. Shared4d2c990c4 volume/geometry/fur/scene
4/4PASS:6272 null/regular float,uint,array,3D words0,6guards,2pending fences,warm
alloc/pipelines0; prior72PNGs exact/Vulkan clean. Viewed voxel/null-checked/sheet.jpg:
Peter/Miles roof crouches/raised arm, sunny/dusk and rolled views. Offline14555
7-view export35,703,872B plus11 retained views proves actual global99 NULL;19 globals
available without copied large exports. Regular voxel fixture first stopped on
actual sampler5 border10000; no voxel draw verdict. Custom-border feature tests
queued fe4080baf. Actual Actor/frame/Feel remains open.


2026-10-04 physical border/environment shader: shared eedb9924a actual enabled
formatless custom-border colours retained by raw float4 cache,333312 channels0,
9guards/warm0. Volume/fur/scene pass and all72priorPNGs exact/Vulkan clean;
viewed custom-border-checked scene/fur sheets retain rooftop crouches/parts.
Regular PS_BaseMapMaterialVoxel b35811e51 controlled12frames/74496 six-UAV+depth
words0/152 finite-positive RGB cells/all6directions,0nonfinite,warm0. Actual19
captured globals/CB0/6 retained except explicit voxel viewport/clip-range fixture;
primary65 is controlled capturedwhite choice. Viewed lighting-finite/environment-
sheet.jpg:bluefar/warmnear smallvoxelmarks,nocharacter. EarlierRGB0 inference
was wrong PNG byte unpack,notshader. Four actual captured Hair/Dual/Skin/SSS
lighting dispatches0 after identical-alias repair; skin PASS and validation clean.
Synthetic Skin16 red/alpha1–2ulp failures persist on old/current builds,retained
for diagnosis;no tolerance widened. Existing14555 has no voxel draw,so no actual
voxel capture/Actor/frame/full-suit/Feel claim. Logs voxel/lighting-{valid,finite}
and custom-border-checked; native CPU/GPU frame producers remain required.


2026-10-04 packed authored voxel primitive9b1d271c6:12 skinned original triangles
versus independent expansion592896 six-volume+depth words0,828finite-lit cells,
8guards/warm0. Original VS/GS/BaseMapPS/native range/state and explicit supplemental
resources required. Core-layer metadata promotion preserves9799 shader-body words;
18modules spirv-valPASS,264looks/2126programs cataloguePASS. Six shared checks0,
Vulkan clean;96priorPNGs exact. Viewed layer-checked scene/packed12-sheets:Peter/
Miles rooftop crouches and authored lit voxelmarks,no fullfurActor. First exact-CB
fixture stop and legacy-capability validation failures retained. Actual per-frame
Actor/LoD/wind/caster/environment collection/runtime/Feel remain required.

2026-10-04 checked bounded2-suit retention b8bacba69: plain+cloth six cached
restores, six live switches, two held submissions and authored-style LRU PASS;
5,308,416 same-row uncached-reference RGB bytes0,36PNGs exact,Vulkan clean.
Viewed cache-checked/sheet.jpg:Peter/Miles duskroof raised-arm crouches/cape.
Snapshot returns~2.3s→37–51ms; validated384x256 live16–20ms. No Actor/Feel claim.
Actual PlatformMemory backing a4312742d:host page4096/28,763 checks0 and64
canonical LinearHeap→OS chains/4222allocations/3970capacity failures/1408commits;
stable addresses/zero-recommit/readonly/teardown PASS. Raw flags/diagnostics and
Actor startup remain lead-owned; Windows runtime/ARM not yet tested.

2026-10-04 cached1280 timing8271fad57:300 completed alternating-owner renderer-only
frames7.20ms,0builds/uploads/hostallocs;perhero CPUpose+render6.66/7.81ms.
12startupPNGs/4.718592MRGB exact toprior5090timeline;viewedcache-timing/sheet.jpg
Peter/Miles raised-arm rooftop crouches/rolledviews. No new simulation/Actor/Feel.
Reservation extentc2f651eb9:sole original-base owner-map query,foreign/interior/
released absent;changed shared04cb platform_memory_test1/1PASS2.09s.

2026-10-04 original pointer packet e3ded8ff1:shared default8core/89XI2 +core-only97
packet checks0,old576 state/time/root checks retained each,window relocation +
synthetic/relative absence PASS. Window/brush12PNGs1.156608MRGB exact,Vulkan clean;
viewed packet-checked/sheet.jpg colour/UI/brush fields,nocharacter. XI2clientXY
checked via recordedroot/originalorigin;serial upper bits unexercised. Ambient
actual input/server producers remain required.

2026-10-04 18:54 live window gate: published28725dafe actual unseeded
tse_play on5090, real evdev→SDL:1464 displayed/1378 native steps,86 menu
frames pause without new draws. All steps actual234/240 current/prior pose
and10/13 suit draws/positive played layer. Peter walk→chargedJump→Swing/
release→landing763→ground397rows;Miles menu swap/run. Viewed12frame
live-play/first/sheet.jpg:run,crouch,airborne,land,authoredmenus. Vulkan clean.
Diagnostic: Actor still absent/no reference/Feel; menu A leak triggers Miles
Jump1246, narrow fix queued, confirming live run pending. Validationon mean
43.3ms/first8.74s is not production timing. Archive cache8bac assetsPASS:
18,590,112bytes0,262144budget/peak,2hits/28evictions,old fingerprints intact.

2026-10-04 19:42 live menu release36c715a79:actualevdev/SDL session1513
frames/1409steps,draw10/13/pose234/240,17checksPASS;16heldA rows suppressed
only atgameplay, Miles groundedIdle→realRun/stop (unrequestedJump gone).
Viewed12 live-play/release-gate/sheet.jpg:Petercharge/air/ground,menus,
Mileswalk. ValidationOFF warm1280completed24.36ms/first2.72s,not attributed
speedup; actualliveframe profile next. RealActor/reference/Feel stillopen.

2026-10-04 20:28 actual GPU-backed live loop b4cc:360rows/app0,
draw10/positive234current-prior,standardVulkanvalidationclean with optional
gamescopeWSIlayer disabled for this launch. Warm1280/60Hz16.64630ms; no shader/
simulation/pacing change. Viewed6 live-play/compositor-standard/sheet.jpg:
Peter stands in sunny plaza. Stockgamescope faults during post-app global
command-buffer teardown through an unmapped vkFreeCommandBuffers pointer;
core/source proof retained, no clean outer exit/Actor/reference/Feel claim.

2026-10-04 21:04 required Expose12 file backing8a281→3c6be2d39:
PlatformFile borrows realFD,owns shared views;pwrite1/truncate/position,
two-map/cross-process/growth/lifetime/actual errors36979checks0,shared
platform_file_test1/1PASS0.01s. Linux/Windows build positive; Windows
positionedwrite explicitly unsupported,no seek/write replacement. Native
session/fd-object/temp-file producers+live bootstrap still required.
Physical memfd/close557a→bb54:actual wine-mapping/flags10/name/OSerrors and
two sharedviews afterfdclose4108new/41087totalchecks0,old36979retained;
sharedplatform_file_test1/1PASS. World21:13 transferred native temporaryFile36650
parent: shared4bab04b4a native/portable2/2PASS, each24000 intact roots/318209
differential+24695 physicalmemfd/map checks0; required directory/name/error
helpers remain explicit. First failed name fixture retained; production384B
parent unchanged. Physicalkernel ab1c→a29a3a8ac Linux/Windows+2/2PASS:
actual/dev/ntsync+CLOEXEC/4eventFDs,epoll128 packed12B ADD/MOD/DEL/readiness,
futex5zeros(-1/EINVAL),requesting-thread errno61new+41087retained checks0.
Actual UNIX UID leaf da3c→26f619f2a Linux/Windows+changedkernel1PASS:
uid1000 matches actualprocess/proc+getuid,4errno states preserved,7new+61old
checks0. API handed ambient for InitSID/Admin. SameExpose session/FD/object/
kernel binding and live process/Desktop/Actor remain required,not boot return.


2026-10-04 23:05 required BODY ModelManager startup eb9d/d863:
static2653f0+vf0 2b20140+record2b044b0 reuse canonical UID/storage/bitmap.
Sharedstartup nativeportable2PASS1.95s, each23k original roots/114k whole-state
andorder0,8fullbodyguards intact. FullGPUregistry2c8a6e0/defaultbuilder2b04250
parents newnativeportable2PASS0.76s, each30kGPU/210k +20kdefault/140k0,
partialoutputs/cleanup/profile/fallbacknames/rawAL retained. Requiredphysical
allocation/device/geometry/profile providers controlled in these proofs.
API/runtimehandoff sentlead; actualRender settings nowanim-owned. LiveGPU
contextc0afad0/CreateResource/SRV/UAV andfiveprimitive geometry children
remainrequired,notloadedActor orbootreturn. No render/Feel claim.


2026-10-05 00:29 required Model GPU service continuation:
Buffer descriptions/object/realization nativeportable each1.6M/192k/210k0;
owner31cd810/31dcbe0/budget/counter shared0afe6 nativeportable2PASS84k0 each.
Factory2cdb260 shared83dd83 nativeportable2PASS96k0 each, original bodies
intact; device/reuse/texture/profile/lifetime services required. Actual5090
placedheap77a9 new+retained3PASS101035+37.8M+1.18M words0/Vulkan clean;
architecture/budgete4e7 1PASS52 actual driver-bracketed checks0+5guards.
Default geometry API nowvehicle0e9469; managed upload/bounds/material/Havok
remainrequired. Normal allocator/cache/tracked allocation/SRV/UAV/lifetime
and Game-owned GraphicsDevice binding pending; no loaded Actor/new render/
boot/Feel milestone. Source/launch/logs:model-manager; details owned log.


## 2026-10-04 00:01 — Phase 1 fresh camera entry (host-integration)

Fresh GTA seeds now use the native previous-view camera activation, consumed
once after binding the world; recorded Swing/Wall and standalone defaults
retain their prior path. Shared2dd83c8b9 Linux/WindowsPASS, camera seed/activate/
blend,ground,crawl,padscript6/6PASS. Rolled-GTA flat-floor charge/cancel/unwind
first visible step1.741mm versus raw Follow0.630m; charge42/jump180/handback291,
cancel80/unwind85 unchanged. Integration fixture only; actual capture pending.
Native device clock capture later shows plugin and vehicle input consumption
one frame after raw device return; authored dt alignment still needs the
harness's explicit consumer-clock proof. No Feel/READY. docs/log/host-integration.md.

## 2026-10-04 00:04 — installed web knot draw (engine-render)

Shared1aabd5a79: original template200k/64M bytes0 and rigid model GPU6.4M words0;102 installed model headers1122 fields0. Seven installed knot models+six procedural/history cases28,753,920 GPU target words0;12 Peter/Miles native scene frames core+5–14knots,cache/prior/release/resize/hero swapPASS,Vulkan clean. Viewed native-scene/knots-checked/sheet.jpg: raised-arm crouches over sunny/dusk rolled roofs with thin knotted web; world/knots-draw/sheet.jpg shows seven authored white knot forms. Explicit list AssetId guards unknown lists; actual Game manager count0 remains absent, no runtime/Feel promotion. Original CRT identity and unset-frustum-interval failed logs retained before corrections. SDL keycode/KeymapChanged11f8472d0 proven by actual private X11 map mutation/shift/input;6 presented frames566784RGB0,Vulkan clean,viewed colour/UI sheet. Native HKL remains boot-owned. Details docs/log/engine-render.md.

## 2026-10-04 02:14 — native Uber lighting and checked shader IDs (engine-render)

Shared552889da0 original Uber flags/eight append queues and installed material lighting pass102 cases/14,466,048 words0; queue2,311,082 checks0, clean Vulkan. Explicit descriptor replacement removes an actual texture/buffer collision; duplicate live bindings reject before GPU work. Shared44c7b1831 compact program IDs use bounded bucket samples plus owned complete shader equality: deliberately colliding same-address/same-size executable edits, restoration and equal copies pass GPU pixels/cache counters. Twelve Peter/Miles cone frames retain source/prior/release/resize/swap/two held-GPU gates; all12 PNGs byte-identical to pre-ID b0e. Viewed native-scene/sampled-key/sheet.jpg: raised-arm crouches above sunny/dusk rolled roofs, white/pink lit cone fans. Warm native pipelines/textures0. Profile removes former9.32% full-byte hashing cost; adjacent500-frame runs remain about6.0ms Peter/6.8ms Miles, so no throughput improvement claim. Controlled rooftop poses only; live cone producer/reference/Feel and full catalogue remain open. Evidence docs/log/engine-render.md and native-scene/{sampled-key,sampled-profile}.

## 2026-10-04 02:37 — native shadow pass selection and real queued keyboard metadata (engine-render)

Shared800749265 original2ae8830 material shadow selection200k cases/3M packet+order checks0, including clamp/debug/displacement/resource guards. Native program/state handles remain actual caller-owned inputs; GPU casting and runtime graph-pass placement remain open. Shared992ba28d9 actual X11 key metadata matches an independent connection across two later pointer warps: original server time/root point retained separately from SDL processing ticks; synthetic/worker/focus metadata explicitly unavailable. Full window+brush1,156,608 RGB checks0,12 PNGs identical,clean Vulkan. Viewed window/native-event/sheet.jpg: colour fields/white UI/solid brushes,no character. Actual Win32 message conversion/boot producer remains ambient-owned; no boot-return/Feel claim. Evidence docs/log/engine-render.md.

## 2026-10-04 03:44 — native suit casting into the GTA atlas (engine-render)

Shared93bf03370: six poses589824 native indexed/resident vs independent expanded caster depth words0; original G-buffer/shadow vertex positions exact with equal raster state. Four GTA cascades reuse the original skin output and supplied native material/object records;12 Peter/Miles frames40/52 caster draws,prior/heldGPU release/resize/hero swap PASS,Vulkan clean,warm native pipelines/textures0. Viewed shadow/checked/scene-sheet.jpg: both raised-arm crouches over sunny/dusk rolled roofs with controlled lit cone fans. Independent atlas225234 exact depth0,10 guards,187695 real hardware-bias uniform/restored checks; GTA/native receiver2842560. Catalogue264looks/525passes/2126translated programs PASS (eight fur unsupported); original hull200k/1M0. Failed opposite-viewport comparison retained (1–6ULP,coverage0); same-raster exact comparisons resolve it without tolerance. Old occlusion minimum replaced by actual nonempty visible/hidden reference coverage. No full-catalogue runtime/native GPU scheduler/Feel claim. Details docs/log/engine-render.md.

## 2026-10-04 04:48 — native fur source preparation (engine-render)

Shared6e081f914 LoD200k original blocks/400006words0;57189171e procedural32-layer/4mip FurLayerMap fourFTZ/DAZ modes2,785,296byte+retained-RNGchecks0. Shared691901dc9 all2290 installed materials x3settings164880words0 plus existing4.801M recordchecks0;includes8fur/24creations240authored+zero-windwords/96native texturelookups. Anim's optional raw9/4path reader is consumed; fur BRDFdefault+override stays native. No GPUfurdraw or liveproducer claim. Initial indirection/countguard failures retained, corrected without relaxed comparisons. Details docs/log/engine-render.md;fur raster/resources/shaders/shadow pass still pending.

## 2026-10-04 04:25 — native fur batch records and shell instances (engine-render)

Shared46584cb0c original2b08850 whole batch200k cases/3,800,001 model/material/count/program checks0. Preserves native b2 unwritten tail, signed CVTT shell count and unordered wind-VS selection; no replacement shader/material. Actual Vulkan indexed/resident/nonindexed12 instance/count/base/reverse cases450468 independent D32 words0,pipeline reusePASS. Persistent scene12 frames/prior/release/cache/resize/swap/two held-GPU gatesPASS,Vulkan clean. Fixed core+cone12 PNGs byte-identical to shared prechange10b6e8eec. Viewed fur/checked/{fixed,atlas}-sheet.jpg:raised-arm Peter/Miles over sunny/dusk rolled roofs;atlas depth bands,no character. Address-seeded knot scenes vary between identical runs because native seed is tube instance address%65535; those whole PNGs are not claimed identical. Eight installed fur materials located (raw nine words/four paths); layer producer2b4961e/native LoD, reader and runtime fur draw still required. No full-catalogue or Feel claim. Details docs/log/engine-render.md.

## 2026-10-04 03:53 — actual current X11 server clock (engine-render)

Sharedc2c896ea7: UI-owned PlatformVideo::nativeClock() uses actual server PropertyNotify time, available before application-window creation, in the same wrapping domain as captured key events. Independent requests bracket27 samples; advancement/multiple owners/worker rejection/UI marshalling/key domain PASS. Full platform_window_test1,156,608 RGB bytes0,12 PNGs exact and clean Vulkan. Viewed window/server-clock/sheet.jpg: colour fields/white UI/solid brushes,no character. Unsupported backends return unavailable; ambient owns native Win32 clock/message conversion and complete boot. Logs data/scratch/engine-render/window/server-clock. Initial caster timing included validation by environment-presence error, retained separately. Corrected UNSET-validation300 completed1280x720 frames:Peter6.72/Miles7.79ms including four suit cascades;warm pipeline/texture/buffer allocations0. No speedup/full-city claim; unvalidated profile removes the apparent lock hotspot, so no descriptor rewrite.

- 2026-10-04 00:19 anim-blend: Shared ca5ffcddd Linux/Windows PASS; native controller frame-root2938e10 plus
  original local conversion28cb50e replace the host's interval-splitting wrapper. Peter/Miles full pose4000
  trees/2.296M checks0; native+portable root200k trees/1M0, including loop/reverse/held/blended marks. Published
  pose/beam/run/ground/launch/crawl CTest7/7 PASS; published wallrun118/0 after using existing fixture Python,
  Miles run PASS. First queued full-tree pose promotion16 lifecycle cases PASS, no clock/event step. Interval
  queries retained. Evidence docs/log/anim-blend.md and scratch/anim-blend/frame-root; no render/Feel claim.

## 2026-10-04 00:28 — Phase 1 consumed-input and mixed lifecycle proof (host-integration)

Harness captures on published9cb877262:input-consumption-1004 actual306/306 raw
and consumed seven controls/authored dt exact,34 hosted dt exact,0 missing;
explicit recorderN/pluginN+1. Two dt values0.015625/0.03125 and software75=0.
Frozen phase1-device-1004 then runs1164/1164 controls+dt exact:50m charged jump,
stable native landing,walking1.06m,Sultan entry,driving33.09m and unforced Yexit.
Native upright return windows2211/2137ms,0ragdoll;playing244/249,rootmax24.3deg.
Viewed9-frame sheet:Trevor crouches,stands,walks,drives and exits beside the car.

Actual shown entry3353/3354 cuts0.001389/0.003332m<0.016;handback3602/3603 within.
Charged Jump3492 shown cut0.795802m>0.24 and three rawFollow failures remain.
Requested shake stop does not clear actual query:2468 readable director snapshots,
511 non-null shake+2d0 including entry/Jump/handback. Saved native Miles50m jumps
also exceed broad Jump p99 cut (0.505/0.429m);not a Peter acceptance reference.
Matching Peter charged camera inputs/reference remain required;no READY or
traversal status promotion. Evidence recordings/gta/{input-consumption-1004,
phase1-device-1004} and docs/log/host-integration.md.
## 2026-10-04 00:24 — Native world thread state and composed service boundaries

World-population published7804caa17 actual scoped TEB across708 owned GS reads. Frozen traffic_22/23/24
all45 held calls PASS with required services, engine225checks0; inherited traces/recordings unchanged.
Shared35970b8444500ccff34b4291cdc8992ebc6985a0 Linux/WindowsPASS and25/25 world CTestsPASS. Entity
borrowedTEB tests poison defaultTLS; direct+actualboot tests each100k/300kchecks0 (boot initializedTLS/
deferred0 subset, direct retains init/removal). Canonical BootWorldFrame now owns vehicle/ped/Euphoria
bindings; physics-owned duplicate collider C export fixed without body changes. New junction direct/boot
100k/200kchecks0 each, CPopCycle direct/boot100k/700k0 each, paused control native/portable20k/460k0 each.
Cycle/physics callees remain required; these oracles control their boundary, not their implementation.
Logs scratch/world-population/{teb-held-summary.json,teb-suite-detail.log,world-composed-suite-detail.log}.
Full boot still has not returned; actual frame/handles/residency and Game caller remain pending. No Feel claim.

- 2026-10-04 00:33 engine-ambient: REP string stores be2c07d45 Linux/WindowsPASS,production-generated/native400k calls/1.2M whole-buffer/register/flags checks0. Window visibility bed733c8b original800k/800k0+4 actualwindows/254 checks0;topmost cc09a6782 4 actualwindows/446 checks0,UI executor +livegeometry retained. Real GPU/UIstartup nowstops at1f443e4→fullscreenquery1e97440;CPUroot/mandatory actualpaint boundary WIP,fullboot neverreturned. Evidence data/scratch/engine-ambient/boot/{stos,window-virtual,window-show,window-position,boot-position}-shared.log.

### 2026-10-04 00:36 — vehicle-runtime: physical task callbacks and boot dispatch

Sharedf9c13a885: all64direct/registered-boot replay routes finish,77,248 port/native
comparisons0;5/5oracles pass and190/225-page snapshots remain SHA-identical.
Physical-device entry781+exit421calls match original and recording on both routes;
ADframe180 calls exact is pedmode2 only (no MoVE evaluation). AApre/signals361
original calls per route fault on uncaptured/reused helper/network state; physical
ADpre360+exitDecision2 recorded differences and older4/route remain. Whole driving
is not verified; native clip/IK/Game and actual boot state remain open. Harness
accepted narrow next-natural child/network dumps; pure XInput ABI/services are
vehicle-owned, actual SDL producer lead-owned, boot import routing ambient-owned.
Evidence: data/scratch/vehicle-runtime/entry/native-exit/covered-shared/verdict.json.
2026-10-04 00:49 anim-blend: native frame-root/current-subtree and queued-first-pose bundle2a9ea9eca published
cc09a6782, Linux/Windows PASS; pose4000/2.296M0, native+portable roots200k/1M0,7CTest+wallrun118/0+MilesRunPASS.
New native emission capture isolates replay's skipped zero-time clock: corrected fresh AirDodge entity308/3080,
all48 known numeric trees0; repaired Swing616/624 still fails, phase-only21/18 updates remain unsupported. No
whole-graph verification/Feel. Wind producer lifecycle contract handed to lead; details docs/log/anim-blend.md.
## 2026-10-04 00:50 — Native Game frame-root integration and dodge decision (lead)

Published9bd4d0551 consumes animator's native controller frame-root and queued full-tree
first-pose APIs. Unchanged unseeded Peter/Miles/Arachnight loops each retain1280 playing/
pose-ready frames,all32 checked motion/graph/camera columns and all non-cloth current
matrix hashes exactly;3840 part rows/3837 prior chains each pass. Two suit changes and
four Run/Swing hero changes retain all16 placement/velocity/camera call cells;all six
next steps have current/prior/suit,old cape103 allocations release0. Six CTest pass.
No repeated render; prior actual diagnostic images remain unchanged for these inputs.

Fresh completed daily1004 air_dodge replay:1265 checks/0,all six driver/processor
categories have complete entry/added inputs. New native DodgeManager decision1088a70
port on shareda174c0092 passes Linux/Windows and2,000,026 original-block checks,including
all23 native switch types and8,431 counter queries (4284 absent/2111 unblocked/2036
blocked). Ordered whole event/manager/output snapshots and null output are checked;
per-target1088650 and actual actor/event services remain required. The actual B665
Game pilot still enters no dodge: TrackerMode3 rejects before RollPressed and general
TransitionJump is not hosted. No whole-corpus,playable Dodge or Feel claim. Evidence
scratch/lead/ground/dodge-{daily-1004,decision-coverage-oracle.log};docs/log/lead.md.

## 2026-10-04 00:51 — Native world callback registration and population counter

World-population published ef7e957b52dcd3894ae2fb19ab740c656a54bf85 Linux/WindowsPASS,15/15 shared tests.
Native fed200/fed280 direct100k/400k wholeCPU/table/stack checks0, boot100k/300k0;32-slot clear leaves
deferred pointer untouched, zero-mask slot32 and irregular masks preserved. CPopCycle d8d160 periodic
ped-pool scan direct20k/160k checks0 and boot20k/140k0, including wrap/equality, reverse/zero stride,
empty pool and actual bitmap/status flags. Parent direct/boot each100k/1M global/pool/position/order
checks0 with the actual counter on both sides, five other mandatory boundaries controlled. Six checked
physics slice callbacks reuse the owner API; prior entity bindings actualboot8/8PASS on85750c66d.
Evidence docs/log/world-population.md and scratch/world-population/population-counter-suite{,-detail}.log.
Native startup still pending; no complete live world/physics frame or gameplay/Feel claim.

2026-10-04 01:06 anim-blend: native retained-command time291f4a0 plus actual clip sync28b8830/28b9760 ported.
Narrow native+portable Peter/Miles400k trees/2M native updates/6.4M whole-command+phase+return comparisons0,
linked publishedbabdc0826. Shared rebuild/default pose regression pending; Graph phase-only consumer still
unsupported, no runtime/Feel claim. docs/log/anim-blend.md; scratch/anim-blend/command-time.

2026-10-04 01:12 anim-blend: retained-command time058abe5bb shared Linux/Windows PASS; full Peter/Miles pose,
command-time and Run/Ground/Crawl7/7 CTests PASS. Broad native+portable400k trees/6.4M checks0 unchanged.
Native actor-asset creation/refcount ownership contract handed to lead; metadata reader is separate from live
manager-backed references. No Graph phase-only runtime/Feel claim.

## 2026-10-04 09:53 — Normal-speed charge diagnostic (msm2-harness)

User-reported Phase1 charge speed was the diagnostic pad's fixed1/30 clock at actual~60Hz:
old hosted sim/QPC2.000748x. Published e5ca17fc4, one GTA boot, two natural420-row charges
(no-dt device script and raw XInput without a plugin script) run at0.99972/0.99977x.
Both flights take3.70s wall time versus old1.85s, retaining50m height/native physics.
All840 controls/1511 clock rows match; both full2s upright landings pass.
Replacement data/recordings/gta/phase1-charge-clock-1004/scene.mp4 preserves all1529 MKV
relative packet timestamps exactly. Viewed9-sheet: Trevor launches/falls/lands/stands.
User09:55: "yes that video looks good" accepts replacement pacing; charge-speed complaint closed.
Rawcamera6FAIL and missing MSM2 reference remain; diagnostic only, no whole-row READY/Feel.
Evidence docs/log/msm2-harness.md and timing-audit.json/remux-audit.json beside the video.

## 2026-10-04 01:20 — Recording and validation timing fidelity (msm2-harness)

Published c3979be8b fixes the existing calibrator's undefined onset-print variable: controlled30ms
and actual new-nightly high_swings17.6ms return correctly without rewriting latency/maps. Five
completed nightly videos have4456 packets/paired-clock CSV rows and original reader pairs exact;
viewed Peter source sheet shows roof jump, courtyard fall, charge/jump and landing, with source
video indices only. Exact native-row/display-latency correspondence remains unproven.

Verifier a0392b829 pins runner source/hash with the build and propagates exceptions through tee;
four shell/reflink snapshot/resume/failure checks pass, preserving shared heavy scheduling.
2026-10-05 00:43 — msm2-harness confirms the published gravity fix through one full host session.
fc192/core729f run003511 completes874 exact controls/f64 rows;470/486playing/root19.2deg, displayedcamera0cuts/rawFollow2FAIL. Handback557..677 has2s upright0fall/rag; later805 leaves1.134sFAIL. Viewed9sheet:TrevorSwing/dive/crouchland/walk/wallhang. Full756-row channelFAIL; host30818/standalone30164 answerdifferences retained, plus311ignoredKind10/11 records lackingnativePRE (Leadreader handoff). Firstcamera169/clip173/velocity186; no oldphysicalsplit copied, no encode/READY. Collector nowpreservesmissing-tail failure+sheet; originalabortlog kept. Games/jobsfinished, docs/log/msm2-harness.md00:43.

2026-10-05 00:32 — msm2-harness closes the measured multi-input EOS reader blocker.
Version3 accepts only a measured contiguous post-recording suffix, preserving all missing cameras/PAD/sequence fields.39 saved/controlled guardsPASS; savedv1/v2 maps exact. Existing7399 join proves1067images/876candidate input rows; final876/877+2encoded images remain unavailable, independentPrimary/PAD proof absent/no companion. Originalfailure/source hashes untouched. Previously viewed9sheet:Peterroofjump/leap/land,0Swing; no game/render/READY. Next confirming run is changedgravity consumer +valid6484 full874host inputs, retaining Kind10/11 nativecoverageFAIL. docs/log/msm2-harness.md00:32.

2026-10-05 00:19 — msm2-harness supplies the missing Jump-gate inputs for the same Fall→Swing→landing blocker.
One changed48-hook diagnostic7399 supplies98Vf27/106Vf30 readable PRE inputs and132 exactdriver queries,0 parent/TID/pointer/PAD errors; actual878 PAD/f64 rows. NativefirstJump117/type28 differs from old118;0Swing makes this diagnostic-only. Viewed9sheet:Peterperch→roofjump→leap/land. Strictmap rejects2EOSinputs, originalfailedlog/all1069images retained/no companion. Host found discarded JumpAction gravity field and owns exactconsumer; no runtime/Feel fix claimed. Valid37hook6484 map98816587 nowcovers873images, five rawaliases resolve byowner+whole530source/sixnegativesPASS. Prepared874actualhost PAD/f64 rows exact; final873+4EOSimages unavailable. Games/locksfree, no pairedGTA/retake/READY. Evidence docs/log/msm2-harness.md00:19.

2026-10-04 23:47 — msm2-harness closes six missing native answer definitions for the Fall→Swing→landing target.
One bounded37-hook reference has2894 new complete pairs/0unreadable and874actualPAD/f64 rows.1064native image identities proven; all1068encoded images retained,4 after-recorder EOS images/finalscript873 unavailable. Seventeen suffix-reader guardsPASS and savedv1 map unchanged. Viewed9sheet:Peterjump/Swing/dive/railing landing. Independent Primary/PAD proof and early host Jump/Fall phase remain blocked; no pairedGTA/SBS/READY. Oldreference/743-row failures retained. Evidence docs/log/msm2-harness.md23:47 andanswer-reference/.

2026-10-04 23:26 — msm2-harness qualifies the same finished capture and preserves its remaining SBS failure.
Separate witnessed split168 report keeps all743 original channel rows/values, complete862-input execution/full landing tail and226Swing clip rows; channels and displayed Feel pass. Original unsplit comparison/raw Follow failures remain. Lead e23f completed answer logs rc1 each:6 missing hooks,18027 host/18305 standalone numeric differences; early117/138/145 phase/hosting audit remains host-owned. Existing report now saves failed outputs/status/counters and stops before encoding;13 saved/controlled guardsPASS,25 source hashes unchanged,0 games/replays/encodes. No passing SBS/READY. Evidence docs/log/msm2-harness.md23:26 andpresent-remap/matched-host/qualification.

2026-10-04 23:11 — msm2-harness finishes the matching host and validates displayed-camera evidence.
e2bb6eeb8/session225539 completes862 exact actual PAD/f64 rows;430/438playing/root17.5deg,handback556→676full2s upright/on-foot0fall/ragdoll. Viewed9sheet:Trevorjump/Swing/dive/crouchland/stand.438 activeSET_CAM/nextFINAL pairs validate the displayed source; inactivehandback usesactualGTAgetter. UnchangedFeel caps pass for thatstage, rawFollow2FAIL retained;three source negatives and savedlegacy872-row exact regression pass. Full743-row comparison remainsFAIL(camera169,velocity186,path188,state556), actualwall-light obstruction168 retained. Answer checks nowstop missingtm_pointlaunch, nottrk; lead owns explicitcoverage reader. Image/input gaps and prepabort removed, no passingSBS/READY. Evidence docs/log/msm2-harness.md23:11 anddelivery-fall/present-remap/matched-host.
2026-10-04 22:54 — msm2-harness measures the host preparation blocker before matching capture.
Published5c777d32c preflight:31 same-frame native getter packets,554 neutral CSV rows; relative heading/pitch/eye fixed,gameplayROT=finalROT31. Native shake26→0 naturally; final5 exactyaw−137.5. Three<.02deg steps during shake would falsely settle. Preparation now requires actualshake0 alongside unchangedgetter/.02deg/900-frame bound; saved31-packet replay rejects false stable samples,permanent-shake timeout/stationary guards pass. Viewed7sheet:Trevor stands/looksabout onroof. Same862-row matching host next; no runtime/acceptance change. Evidence delivery-fall/present-remap/preparation-getters.
2026-10-04 22:43 — msm2-harness closes native presentation/input identity; host preparation remains blocked.
Changed15ab1061 native reference:1510 captured Present scopes and3654 actual installed NVAPI application→device scopes link1052 encoded images through Vulkan/commit/fence/PipeWire with0 identity errors. Independent4904 Primary source/B5 checks and1510 clock/basis matches pass. Host's1721 dt casts/861 f64 time recurrences/six state-entry clocks prove the consumed PAD phase without ground-camera position assumptions. Installed measured map covers displayed rows0..860 exactly; final861 unencoded and old17 timestamp holes remain. Reader checks retain2 positives/14 negatives plus actual1052-image/191-setup proof and four new negative guards. Viewed9sheet:Peter perches/jumps/swings/dives/lands/stands. Matchinghost dc8a stopped before PAD;900-frame wait retains0.02deg but is unproved. Next bounded gameplay/relative/final getter preflight diagnoses preparation before the same862-row host. Original source/failures untouched; no playable/Feel verdict. Evidence delivery-fall/present-remap and docs/log/msm2-harness.md.

SBS814f1c5bc retains recorded dt precision: original504 f64 samples and429 production pad-parser
rows have0 byte/float32-button differences; five cache cases pass. Daily recording remains active
with frozen2769 hooks, run14 waits for the completed audited corpus, and the prior32-session pin
remains current. No motion, full-suite or Feel acceptance claim; Swing/charge failures are retained.
## 2026-10-04 01:43 — Preserve native graph failures in verification reports (msm2-harness)

Verifier eaf85716c recognizes native graph successful/total counters that the prior checks/mismatches
parser omitted. Ten graph formats, six legacy conventions and invalid-ratio rejection pass; all32
saved graph logs independently yield63210 checks/2746 mismatches,27 FAIL/5 PASS instead of18 EMPTY/
14 PASS. Nine old rc0 sessions explicitly failed entity-pose counters. Historical results/log SHA
are unchanged, no replay/runtime change or acceptance promotion. Fresh run14 will pin this parser.
Source9-sheet reviewed for the ongoing nightly: Peter stands/crouches/clings, Miles hangs, with two
occluded/offscreen samples retained and estimated map labels. No matched Game/Feel evidence.
Logs docs/log/{msm2-harness,testset-verify}.md; scratch/testset-verify/graph-counter-parser/check.json.

2026-10-04 02:03 msm2-harness: repaired dailytestset.1004-0159 completed34/34 state-checked captures,
78340 frames/208.27GB,19 Miles/15 Peter, frozen57 specs/2769 hooks. Whole capture metadata/magic/union/
map audit passes;4443 mapped video gaps,288 uncalled hooks and44 never-readable dump labels retained.
Paired source-clock21 videos/54012 actual packets exact;13 legacy-clock videos remain valid. Viewed
source9-sheet:Peter stands/crouches/clings,Miles hangs,two occluded/offscreen views. Run14 pins all34
explicit paths +published d52d62254 and snapshot runner/data, all replays+once checks to end. No
numerical/full-suite/Feel conclusion. Source pairing alone does not establish display latency.

2026-10-04 05:14 msm2-harness: two repaired bounded Peter/Miles dev takes on57/2775 union pass state
checks,1123/1048frames;2527 exact resident PRE trees/128 same-thread instance blobs,0 pointer/extent/
lineage errors. Worker983/925 calls match actual prior HeroLocal ownership. Peter13 Zip aim pairs and
Miles16 Run packet inputs/71 count0 arrays readable; target6eb97095 emission remains outside12-call
window. Viewed8/9 sheets:Peter crouch/leap/Swing/Dodge,Miles drop/Swing/wallcling/Run;19/62 video holes
retained. Games/quiet released; inputs handed to existing owners. Run14 immutable, no Feel claim.

2026-10-04 05:59 msm2-harness: full immutable Run14 d52d62254 finished all34 sessions/271 replays
+228 once=9442 jobs in13764s. Final exact-pidfd artifact audit0 missing/0 consistency errors;
75,829,271,896 recognized checks/191,187 mismatches,179 DIFFPASS/71 PARTIAL/9 FAIL/108 ZERO/132 ONCE.
ZERO means no recognized counter; native assertions may use other output formats. Original logs,
input/build/runner snapshots and failures unchanged;95 additional original failure cases handed to
owners. Units inactive/MainPID0; no replay, blanket verification or Feel promotion. Evidence
scratch/testset-verify/d52d622/{table.txt,audit-final.json,additional-failure-handoff.json}.

2026-10-04 01:23 anim-blend: native retained Graph phase-only wrapper and emitted subtree offsets ported.
Original28d4560 bit4 native+portable each40k updates/59,984 active clocks0; query3.282M0 each, emitted-offset
blend2.073M0 each. Shared build pending; actual retained pose/event replay consumer still pending.
Evidence docs/log/anim-blend.md and scratch/anim-blend/retained-graph; no runtime/Feel claim.

2026-10-04 01:26 anim-blend: retained phase wrapper30cc9c85d Linux/WindowsPASS,9/9 selected CTests PASS
including fullpose,command-time,graph query/blend and Run/Ground/Crawl. Broad native+portable retained/offset
evidence unchanged; event delivery/replay/runtime consumer pending. docs/log/anim-blend.md.
2026-10-04 engine-render: controlled cone draw ef7e957b5 passes12 native Peter/Miles frames, actual320B source-record guards, ordered current/prior9-joint GPU skin, resize/hero replacement and two held-GPU draw/release gates. Independent six cone+core/knot draw42,024,960 words0; native skin18 cases0. Viewed native-scene/cone-snapshots/sheet.jpg: raised-arm crouches with dark fans above sunny/dusk roofs. Actual cone pixels are lightable Uber kind6, previously skipped by scene lighting; native Uber original programs/queues are in progress, appearance and live producer remain open. Queue shared e6236ae56 independent2,311,082 checks0/Vulkan clean; full lighting verdict pending. No Feel/verified claim. UI pump814f1c5bc realX11 key refresh/event retention/worker guard PASS;12 old window/paint PNGs exact,1,156,608 RGB0,Vulkan clean,viewed window/pump/sheet.jpg (colour/brush fields, no character). Docs/log/engine-render.md retains failures and exact evidence paths.

2026-10-04 01:49 — Native actor identity/pool lifecycle prerequisite (lead)

Shared6e91074fb Linux/WindowsPASS;9 native roots run20k retained chains/320k calls
with0 whole-state/callee-order differences. Includes dirty untouched bytes,last4
creation bytes,aliasID reload order,reference count wrap/validity,real native asset
retain+table ctor,active-list swap deletion,free-queue/generation and failed acquire.
3,181 warnings,18,432 scene deletes,36,978 owned-data calls,1,671 empty acquires.
First4654 oracle caught8,916 alias-only read-order failures;corrected port order,
retained first log. Published owned source hashes equal tested worktree despite
transient completed Git repack warnings in headcheck log;no Git object edits made.

This ports allocation/lifetime numerics only. Actual pool/configured storage and
actor resource38/40 placement/loading/release/component startup remain required.
Game has no live native actor yet;wind/audio must not use a metadata AssetId or
invented sender. Evidence data/scratch/lead/game-loop/actor-pool.

Pool reset2cef7f0 extends the same oracle to10 roots:shared da1fbb3d5 Linux/Windows
PASS,20k chains/320k whole-state+order0;403187 requiredactor teardown calls,28092 UID
map clears,4090 zero-capacity branches. Actual lifecycle callback capacity changes
are reread;0-capacity leaves list/map/bitset state untouched. Original native memory
import is bound to installed Wine CRT;first unbound-import stop retained. Actual
resource/storage/teardown implementations remain open;no Game identity claim.


2026-10-04 03:22 — Native actor storage step (lead)

Shared4ff7b6a09 Linux/WindowsPASS; actor pool/storage2/2PASS. Original
EntityManager actor slice2ceb145..2ceb3bf runs12k cases/72k full-pool/heap/
service-order/result/allocator/config comparisons0,including6023 callback config
changes/4863 active-array aliases/8983 failures/1197 final-null successes and
the authored112640-actor capacity. Native ResetPool/large-clear/UCRT remain real;
only allocator/UID/two direct-clear boundaries are controlled. Partial failures
remain native. Scene profile/parser assignment, actual services/resource38/40
placement and component startup remain required; no Game actor/wind/audio claim.
Evidence data/scratch/lead/game-loop/actor-storage.


2026-10-04 01:31 — Actual SDL input provider bound to standalone Game/native imports (lead)

Shared d751ee319 Linux/Windows PASS. Existing live_pad fixture now uses the actual
SDL virtual device, raw integer axis helpers, UpdateComplete event path, motor
callback and capability property:92 checks/0;ground/crawl/suit_menu also PASS.
Native Get never pumps a frame;focus suppression is separate from Enable polling,
suspend cancels pending completions and motors,resume itself writes no packet.
Held controls present before connection transfer from the actual SDK cache at
connectionrevision1;later completed-update events advance the nonzero packet.
SDL suppresses unchanged HID reports,so original HID packet/open-timing parity is
unavailable and no display/input-loop tick substitutes for a report.

GameSetup borrows the provider through Game's scoped boot binding;live SDL outlives
Game. Published-object headless Game probe runs Peter/Miles45rows each,all90playing;
275 actualIAT/pose/hero-change/lifetime checks0,unbound imports reject before/after.
This proves real SDL-to-native import/provider ownership;Game's current Boot only
maps GTA/timer,and full startup/world-frame execution remains open. No render or
Feel promotion. Evidence data/scratch/lead/game-loop/native-input.


## 2026-10-04 01:40 physics-runtime: contact helpers and bounds boundary

Shared3b18f3ecd physics6/6PASS: native andportable each380000 calls across19
entity/slice/NM-alias/contact/geometry/packet roots,3169842 required-service
calls and13680000 wholeCPU-stack-state comparisons0. Actual original helpers
produce5192 eligible owner callbacks,11119 active and4610 queued contacts;
remaining FX/material/virtual callees are controlled in the oracle and required
at runtime. The randomfloat fixture now compares bytes (including NaNs),and
the actual G4ef0ab8 material-manager pointer is initialized. No tolerance or
runtime correction was needed. Changed-solver full19NM replay remains active.

Bounds9513d0/93a450 API nowdrafted with fullCPU andactual caller TEB, mandatory
lock/TLS/placement/import services. Existing61 bodies retained;private typed
place/set wrappers replaced. Sharedraw/held checks pending. The saved83spb
assets resolve through their original store name hashes into the current821
resource cache (83/83 identity audit);76sp references no longerhave their exact
original memory source. Historical159-resource proof is retained. No boot,
persistent world collision,Game ragdoll orFeel milestone is claimed.

## 2026-10-04 01:25 — Native world entity callback routes

World-population published7f4b18ca7 Linux/WindowsPASS; nine registered c7f entity callback proxies
match native direct+actualboot each180k cases/85,338 tails/900k wholeCPU/heap/stack/callee/global checks0.
Ten shared entity/registration/ped-count/callback tests PASS. Component history selection uses actual
four-slot/sentinel/null gates; manager routing reuses existing original+translated1afe900 cached getter,
including its guest stack writes. Other tail callees remain controlled in this boundary oracle; native
root bytes unchanged and no runtime manager/actor snapshot is installed. Earlier seven-root60047-tail
proof retained. Three callback roots and native world initialization/boot caller remain open; no live
world frame or gameplay/Feel claim. Logs scratch/world-population/world-manager-callback-suite{,-detail}.log.

2026-10-04 02:05 world-population: published71383c487 Linux/WindowsPASS,12/12 shared testsPASS;
all12 registered world callbacks direct+actualboot each240k cases/180699 controlled calls/1.2M
wholeCPU/heap/stack/order/global checks0. Native held/sentinel reference and retained registration/
deferred bodies reused; other entity callees controlled/mandatory. Direct fixture index-query binding
omission retained in first failed log, corrected on both routes. dd2140 fullCPU export bodies SHAexact,
native earlygate direct+boot100k/300k0 each; active ProcessControl4179/0 remains vehicle-owner proof.
Six checked slice+two bounds roots composed through owner APIs (11void+51fullCPU), existing component
proofs separate. Native fullboot/world caller/handles/residency pending, no liveframe/Feel claim.
Evidence scratch/world-population/world-complete-suite.log and docs/log/world-population.md.

2026-10-04 02:30 world-population:4ffb632b0 Linux/WindowsPASS,14/14 shared testsPASS.
Newd8cd20 direct+actualboot each50k cases/322376 controlled calls/250k CPU/heap/stack/globals/order
checks0;actual quality interpolation/getter reused,7143 nullzones/9520 sqrt imports/20713 positive
budgets. Identical pre-call guest stacks now restored;C7 twelve roots retain1.2M0 each. Canonical
simulator6 routes actualTEB+TimerHost composed6266036ac,constructor/entity subset3/3PASS,11void+
57fullCPU roots. c4f210 transfer explicitlyACKED;native boot/world handles still pending,no liveframe/
Feel. Evidence population-tuning-suite.log,simulator-bindings-suite.log and docs/log/world-population.md.

2026-10-04 02:40 world-population:50cb86761 Linux/WindowsPASS,16/16 shared testsPASS.
Nativec4f210 direct+actualboot each100k/500k fullCPU/heap/stack/globals/order0;20k mode1 init+13.3k
each2/8,60k controlled allocation/constructor/tail calls. Originalfed200/fed280 actual15 registrations
reused; no runtime lifetime substitute. Three articulated+13th slice bindings992ba28d9 constructor
subset3/3PASS;11void+62fullCPU roots. Native startup/caller/residency pending,no liveframe/Feel.
Evidence scratch/world-population/world-init-suite.log and docs/log/world-population.md.

2026-10-04 03:00 world-population:f8a5e9257 Linux/WindowsPASS,20/20 shared testsPASS.
Region/reaction wrappers direct+boot each80k/400k fullCPU-heap-stack-global-order0,17620 mutated
list counts;world-list ctor/replacement each40k/200k0,159964 removed nodes/13333 appends. Original
roots unchanged,selector reused;required manager/pool/allocator/leaf services controlled. Corrected
init callback TABLE+guards5810 each100k/500k0;first omitted-table/duplicate-fixture logs retained.
Four world generated bodies SHAexact after compile split;14th physics slice composed,11void+70CPU.
No fullboot/liveworld/Feel. Evidence world-lifecycle-suite.log and docs/log/world-population.md.

2026-10-04 03:22 world-population: c78c306f7 flags/budget4/4PASS; native1332470 direct+boot each100k/300k0,actual flags replace budget stand-in,bodySHA unchanged. Manager1597e0 published62db24edd direct+boot each50k/200k fullCPU-heap-stack-order0;init/list/manager6/6PASS,Linux/WindowsPASS. Allocator/free/list-tail services controlled and mandatory;11void+72CPU roots,no fullboot/liveframe/Feel. Evidence population-flags-suite.log,world-manager-suite.log and docs/log/world-population.md.

2026-10-04 03:30 world-population:21a6bfada Linux/Windows+11/11PASS. Existingambientccca30 nowcanonicalfullCPU service/API+boot route,onebody;direct+boot each50k/200k0 inclmutatedheads,399979 frees. Manager actualtail each50k/200k0/734701 frees;controlledtailanswer removed. Ambient setup/entity/metadata3/3PASS aftercurrentlifterregen. 11void+73CPU roots,no fullboot/liveframe/Feel. Evidence world-linked-suite.log and docs/log/world-population.md.

2026-10-04 03:42 world-population:dc256be74 Linux/Windows+10/10PASS. Native93e670 reference-store constructor direct+boot each20k/100k fullCPU-heap-stack-global-order0;80k actualexisting pool pops/40k controlled storage calls/679944 records each. Four pool answers removed;prior world bodiesSHAexact. Canonical22 contact API composed,11void+83CPU roots;owner physics proof separate. Storage allocator/world handles/fullboot/liveframe/Feel pending. Evidence world-reference{-slots,}-suite.log and docs/log/world-population.md.

2026-10-04 03:52 world-population:a90847e1d Linux/Windows14/14PASS. Native159880 retained-storage allocator direct+boot each50k/200k fullCPU-heap-stack-order0;96828 controlledcalls/10084 compactions/31933 allocations/22878 remainders. First two fixtures crashed on adjacentallocator stub overlap;5B jumps fix fixture only,firstlogs retained. Required compaction/heap/insertion services open,11void+84CPU roots. No fullboot/liveframe/Feel. Evidence world-storage-corrected-suite.log and docs/log/world-population.md.

2026-10-04 04:14 world-population:3f6997855 Linux/Windows16/16PASS; actualstorage15a180/159a90/15d270 direct+boot each150k/600k wholeCPU-heap-stack-order0,28571 installedUCRT moves/11538 actualnestedinsertions/2621 allocationoverlaps. Requiredheap services remain. Parent93e670 actualstorage10b6e8eec Linux/Windows18/18PASS;each2k/12k0 with8000actualpoolpops/8000heapcalls/5,248,000records;two controlled storageanswers removedincomposedmode. Previous20k caller-boundary proof retained.11void+89CPU roots,canonical24 contactAPI ownerproof separate. Fullboot/worldcaller/handles/residency/Feel pending. Evidence world-{storage-helpers,reference-storage}-suite.log and docs/log/world-population.md.

2026-10-04 04:26 world-population:cd31aa135 Linux/Windows8/8PASS; existingff1b00 FragmentChildEnabled query direct+boot each100k/300k wholeCPU-heap-stack0,6unrecordedstops retained;world90CPUroots. Actual9412 world ctor each2k/12k0/5.248Mrecords,boot15a7c0 reused. Completec4f210 mode1 shared37db1599a Linux/Windows8/8PASS;actual15registration→9412/93/storage→940listattach each2k/12k0/5.248Mrecords/12000heapcalls. No controlledconstructor/attach/storage/pool answers in composed mode;liveheapservices remainrequired. Fullboot/Gameworld/handles/residency/Feel pending. Evidence world-{construction,initialized}-suite.log and docs/log/world-population.md.

World component query and ordinary zone arrays: shared bd1423bbe component/region/fragment6/6PASS, original c1ea30 direct/boot each100k/300k0 using actual type3/4 getter/read-only tails; shared019bddb2c zone/storage/construction/init8/8PASS, dae3e0/dae510 each100k/400k CPU-heap-stack-order0 with12118 allocator overlaps. Previous8 world bodies unchanged. BootWorldFrame11void+96CPU routes; protected initializers and actual runtime heap/world handles remain required, fullboot neverreturned. Evidence world-{component,zone-arrays}-suite.log and docs/log/world-population.md.

Complete fragment/resource-handle queries: b8a295c8a10/10PASS, ff1b00 each100k/300k0 across all4paths and c6fd40/c67000 each100k/500k0 with mandatory child providers. e9badd6e06/6PASS, actual93b6e0 each100k/300k0/150k hashcollisions. 3c1778afc8/8PASS, c67000 each50k/250k0 nowuses complete existingboot15a9c0+93f550,33333actuallookups/25000writes/zero controlledcalls. 9a1b4ee69 worldinit2/2PASS;103CPU callbacks compose31checked slice roots,710pending excluded. Constructed registry/live pool startup still required;fullbootneverreturned. Evidence world-{complete-queries,resource,handle-writers,source-routes}-suite.log and docs/log/world-population.md.

Resource parent and absent components: e634e95c7 query8/8PASS,c6fd40 actual93b6e0 each100k/500k CPU-heap-stack-registry-pool0/62858childcalls,zero answers. 9aaaee902 query6/6PASS,c1ea30/70 each100k/300k0/50knulls;disabledtype5/otherabsent types now nativezero,activecreation remains explicit. f03890 regeneration2144/2144bodySHAexact;shared60e55bb37 affected45held port/native45/0 +engine225/0,all45captureSHApinned/no recapture. Actual boot-created registry/pools/protectedinitializers still required. Evidence world-resource-parent/component-null-suite.log and docs/log/world-population.md.

2026-10-04 05:49 world-population:cd9f3dd5d Linux/Windows+8/8PASS. Native population resource d8cb20 direct+actualboot each100k/500k CPUheapstackglobalsorder0;70588 first typeB/29412defaults/20000disabledtails,626647 modelcallbacks,40002 count/12548 list/12547 registry mutations. Original313B unchanged;previousbudget/flags bodiesSHAexact. Parser/reset/model services mandatory;104CPU worldroots,no live/Feel. Evidence population-resource-shared-suite.log and docs/log/world-population.md.

2026-10-04 06:08 world-population:dd11487f6 model+worldinit14/14PASS;unsigned upper-half keys/sentinels100k/300k0 each.649e9f0fe flags16/16PASS each100k/500k0/9267aliases/15384livecountchanges.808464123 actualresource18/18PASS each100k/500k0,100krealflag resets+626647realmodelqueries,remainingservicesmandatory. Linux/WindowsPASS;110CPUworldroots/35owner-checked slices,actualstartup/registry/heap/streams stillrequired. Evidence population-{model,model-state,resource-state}-shared-suite.log and docs/log/world-population.md.

2026-10-04 06:11 world-population:2e2d8393a parser wrapper Linux/Windows+20/20PASS. Native9398e0 direct+actualboot each100k/400k CPUheapstackorder0,200k required builder/parser calls,66667true/33333false+100k upper-return preservation. Original92B unchanged;previous4bodiesSHAexact.111CPU roots;actualstreams/boot/frame stillrequired. Evidence population-parser-shared-suite.log and docs/log/world-population.md.

2026-10-04 06:30 world-population:75514be73 parent22/22PASS each100k/500k0,80kactualparser+100kflags+626647queries. a834b1fcc context24/24PASS each100k/600k CPUheapstackTLSglobalsorder0;33334cold/66666warm,20000poll clears/33334worker changes. Linux/WindowsPASS;normal2LOD+6population recipe bodiesSHAexact.114CPU roots/37owner-checked slices;actual thread/stream/heap/boot stillrequired. Evidence population-{resource-parser,parser-context}-shared-suite.log and docs/log/world-population.md.

2026-10-04 06:52 world-population:sharedc2518815d Linux/Windows+26/26PASS11.53s. Resourceparentactual939940/9398/d901/c108 direct+boot each100k/500k0,80k contexts/80k parsers/100k flags/626647 model queries. Original bodies unchanged;actual cold/warm TLS included. Required stream/thread/heap/model providers and fullstartup remain open. Evidence population-resource-context-shared-suite.log;docs/log/world-population.md.

2026-10-04 07:11 world-population:shared74a4ee0b6 Linux/Windows+28/28PASS18.45s. Application/list resize/copy/release4roots25k cases eachperroute/500k wholeCPU-heap-stack-global-order0,61899 actual nestedhelpers/3743 aliases. Original4byte ranges unchanged,6 previous bodiesSHAexact. Boot118CPU routes;lookup/reset/heap/virtual providers remainrequired. Evidence population-application-shared-suite.log anddocs/log/world-population.md.

2026-10-04 07:21 world-population:shared728a2b0f8 Linux/Windows+30/30PASS21.05s. Nativecache623B+existingbootgetter25B direct+boot each100k/500k0,32821duplicates/3054overlaps/2051livecountchanges;10previousbodiesSHAexact. Boot119CPU routes;gettertable/application/flags/heap providers remainrequired. Evidence population-cache-shared-suite.log anddocs/log/world-population.md.






## 2026-10-04 01:42 — vehicle handling/input/task boot boundaries

vehicle-runtime shared8c9e52f0f: existing model1337d50/134b400 fullCPU roots now
join the canonical23-root vehicle binding. Same original fixtures200k/2.8M
checks0 include1.6M actual boot routes; installed3308 checks0, runtimehandling
827/827 and nonweapon subtypes2315/2315 (125 weapon bodies excluded). Selected
driving/control/entry/model CTests4/4PASS,Linux/WindowsPASS. NativeXInput8754
100k/1M cached-state/motor/Enable checks0,800001 boot imports0,5 lifetime0 and
196608 axes0 are retained; lead owns actualSDL provider/report policy. ADframe
sharede682 whole12-instruction wrapper200k/1.8M direct+boot0 preserves actual
task158/currentdt at existingMoVE boundary, controlledcallee only. Physical180
mode2 native+recorded checks remain exact on both routes. No native model/world
startup, composed driving pose/IK, live driving or Feel claim.
Evidence docs/log/vehicle-runtime.md and data/scratch/vehicle-runtime/handling/boot/shared.

2026-10-04 02:52 vehicle-runtime: required native job/reference/lock/module/search/init
services now replace production fixtures; eight existing physics/integrator fullCPU
exports bring the canonical binding to31roots. Shared71383c487 fullveh-traffic-1
16direct+actualboot routes/46,270successfulcalls/140,716port-native checks0,5CTests
and Linux/WindowsPASS;3008pages SHAunchanged. Original-recorded6206FAIL retained.
Four articulated stops now call canonical physics/boot services (800749265),
with articulated capture coverage still unavailable. Fragment services/exception
cleanup merged84fd37996; original placement stops on an uncaptured graphics-ring
page BEFORE translation, so no placement proof. Fresh player input/task corpus
1374frames,held player compose12342writtenwords0 but0solverrecords;34task routes
remain active,exit-decision PRE TLS unavailable. Five fresh entry cases expose
unported4d6fae and are being traced. No fullboot/live driving/IK/Feel claim.
Evidence control/native-physics/shared/verdict.json and docs/log/vehicle-runtime.md.

2026-10-04 03:29 vehicle-runtime: fresh player instruction unions published639c7ca4c;
complete34 direct/actualboot routes23,550 calls/88,704 port-native checks0,
5CTests/Linux/Windows and frozen221pages/source hashesPASS. Entry187 and AAframe798
now recorded-exact; original-recorded75,724 checks/3,304FAIL retained (AApre50,
signals4,ADpre1598 per route). ExitDecision missing PRE TLS remains explicit;
ADpre ped50/child PRE spec queued next-natural, no historical inputs fabricated.
Held player compose12,342writtenwords0 contains0solverrecords, no IK claim.
Existing retarget test shared2a262d628 now consumes its checked full-block output:
Peter+Miles172 aim/root checks0,7bad-source rejects,old90clips131580/0 retained;
282native bone identities/546tag maps/296parents/846translations match cache.
Source is executed native/lift-checked output,not emission-only gamepost. Actual
seat placement and Game pose consumption remain open.
Native seatedAA/AD constructors shared115f4e6cb100k/1.8M direct+actualboot checks0,
native+portable development same, existing lifecycle1.6M0 and4/4 shared testsPASS.
Seated release85424c064 shared4/4PASS; active-clip fixturef7113b015 shared1/1PASS,
100k/4.8M whole task/input/registry/stack0,100k native clip releases incl50k parents
(native+portable development same). Binding now35 fullCPU roots, reusing world
task bases; residual base+40 branch,allocated helper,last-owner/physics and
actual scheduler/ped/world/vehicle/network producers remain required. Viewed preserved
9-sheet:Trevor drives into plaza wall, exits upright and re-enters Sultan.
No fullboot/live Peter/Miles driving/DRIVING1/READY claim.
Evidence driving/player-1004/shared/verdict.json,driving/construction/shared/ctest.log.

2026-10-04 05:16 vehicle-runtime: canonical seated task-state16d5790 published
1e2cd173c, sharedbb8a6e9106. Existing dd2140 body completed; two duplicate closures
retired with world-owner acknowledgment. Native+portable each98,182 calls/589,092
direct+actualboot state/order checks0; shared state mode and four CTestsPASS.
Complete45-held traffic_22/23/24 regression45 port-native checks0+225 engine-memory
checks0, sourceSHAexact. BootVehicleBindings now36 roots. Fifteen required callee
services are controlled in the state fixture;1,818 helper cases and allocation-null
INT3 remain outside that fixture. Original recorded helper paths retain regression.
No live allocator/task lifecycle, fullboot, DRIVING1 or Feel claim.
Evidence driving/construction/factory/shared/verdict.json;docs/log/vehicle-runtime.md.

2026-10-04 01:35 anim-blend: native marked root-from-start5b0 now exposed alongside frame538 from the same
2938e10 pass; GraphFacing replaces its interval reconstruction. Original native+portable Peter/Miles400k
command trees/2.8M checks0; shared build/regression pending, no Feel claim. docs/log/anim-blend.md.

2026-10-04 01:42 anim-blend: root-from-start cache b45081252 Linux/WindowsPASS, pose/facing/Run/Ground/
Perch/Launch/Crawl8/8PASS. Native+portable400k trees/2.8M0; GraphFacing and ACKed crawl/launch5b0 reads now
use actual controller cache. No render/Feel; docs/log/anim-blend.md and frame-root/from-start-final.

## 2026-10-04 01:54 — Native boot reaches window-message wait (engine-ambient)

Published28c3a3017 Linux/WindowsPASS:originalcallback1,600,000 calls/1,600,000 surroundingflags/windowobject/callerstack+getter checks0. ActualGPU/UIstartup nowreaches nativewindowworker WaitMessage(return1f43426). Windowcreate09c1040b4 actual4creations/2realdevicepaints/472 callback/rectangle/style/DPI/rejection/lifetime checks0 remains scopedUIservice proof. Fullboot has neverreturned; no liveworld/frame/Feel claim.

Published a0392b829 binds actualXInput provider throughoriginalIAT2/3; vehicle/lead own originaladapter and actualSDLproducer. Published efa75021d nativeposted queue/guestWait/Peek passes61 originalMSG48+outputguards/newness/productionGPR/XMM/stack/error/lifetime checks0; a peekedoldmessage cannotwake, a reallaterpost wakes theparkedguest. TheactualSDL/nativepostedmessage producer remainsmandatory; sourceclock/point are not synthesized, system/key/timer/paint and lifecycle conversions remainrequired. Evidence scratch/engine-ambient/boot/{window-flags,message}-shared.log,boot-flags-shared.log and originalprobe/window-messages.out.


## 2026-10-04 03:09 — Native window geometry and message contract (engine-ambient)

Published5810a111b actualSDL/UI window checks20creations/2GPUpaints/2497 guardedcontracts0, including112originalposition-default routes,273 DPIpointcalls and48 liveMonitorFromWindow calls. Native rectangle-store1c39340 originalcallback1.7Mchecks0 on9e267b853; earlymonitor-null tail checked, fullmonitor-manager paths stillrequired. ActualGPU/UIstartup paints then stops at missingposted source; fullboot has NEVERreturned. Published139fe8f41 nativeposted/WM_CHAR contracts66productionGPR/XMM/stack/error/wholeMSG checks0. Native keytranslation/newCHAR queueclock and fullShow/focus/erase lifecycle remainrequired. Details docs/log/engine-ambient.md; no runtime/Feel claim.

### 2026-10-04 04:05 — Actual current platform clock (engine-ambient)

Published e6b753d80 passes Linux/Windows builds and the actual SDL/UI window test:
20 creations, two GPU paints and 2,649 guarded contracts, zero differences. Nine
pre-window brackets exercise TimeGetTime through its production IAT against the
real X11 server clock; removing that service rejects the call. WM_CHAR dispatch
also retains ten original routes. Startup paints and still stops at the required
posted-message producer. The protection timestamp model and physical Win32
posted-key clock conversion remain unproved. Full boot has never returned.
Evidence `data/scratch/engine-ambient/boot/window-clock-shared.log` and
`boot-clock-shared.log`; no runtime or Feel acceptance claim.

### 2026-10-04 04:20 — Native startup registry dependency (engine-ambient)

Published cbda20e71 passes Linux/Windows builds and 224,000 original-code calls /
572,000 state, ordering, TLS and caller-frame checks, zero differences. This covers
100,000 retained registry-start pairs, both enum sorting routines, and 6,000 cold /
warm group pairs through the existing native allocator dispatch. Only allocator
vf8 is controlled. The original duplicate-name trap exposed invalid generated
names; the fixture was corrected and its first trap/GDB logs retained. Registry
static cold initialization remains unchecked. Complete3030 startup and factory
stores remain unwired; boot has never returned. Evidence
`data/scratch/engine-ambient/boot/startup-registry-cold-shared.log`.

## 2026-10-04 02:29 physics-runtime: public native state boundaries

Shared1064f4be62137b7c057dcdffcce96dd723e9c9c3 public simulator fullCPU/
actualTEB API passes13 heldsteps+NPCswitch14/14,178764 nativewrittenwords0/
carried0; one captured outsidewrite retained. World owner binds6 canonical
roots with retained TimerHost and callerTEB; Peter/Miles ragdoll choice OPEN.
Newfull19NM API-consumer replay stillrunning; prior3b18 full19/6644/30.92M0 retained.

Bounds public9513d0/93a450 shared8c9e52f0f fivechecksPASS:83raw resources
2784256words0 andfourheldcalls863words0/outside0. Names resolve through actual
originalmemory identity to current821-resource catalogue. Old76source was
overwritten anditsimagebase mismatches the recording;no new159 proof claimed.

Sharedb43370702eed1557e734ca33e309705ac93fbfa4 contact history sixchecksPASS:
eachnative+portable420000 entries/3206414 controlledservice calls/14400000
wholeCPU-stack-statechecks0;36572 referencewrites across20000 retainedtwo-frame
owners. Firstparent R10FAIL camefrom un-restored embedded499e3e0 (native LEA),
fixture nowclones that actualstate;runtime unchanged. Failedlog retained.
Existing13/166/137instruction articulatedbody entries1cadf30/1cae5b0/1caebb0
exposed through fullCPU runPedPhysics,not relifted/copied. Vehicle owner removes
legacy integrator stops; new articulated-capture coverage remainsrequired.
Evidence physics-runtime/{simulator-api/results.json,bounds/results.json,
contact-history-fixed/physics.log,articulated/body-audit.json} underdata/scratch.
No worldliveframe,bootreturn,player ragdoll orFeel claim.

2026-10-04 02:53 anim-blend: native command-event executor200k trees/2.34M comparisons0 and8000 full
pose/event trees4.67M0 across Peter/Miles and native/portable SIMD; retained scratch is an explicit
caller input. Graph delivery metadata64000 emitted commands per path exact. Missing-class original
public request200k cases/1.2M added checks0; fresh fall_rt100 rejection2/2 retains base layer and
restores160 query comparisons0. Entity128/130 and fall8/12 still fail, no whole-graph/Feel promotion.
Shared8d27f42bf Linux/Windows+11 CTests PASS; final0d06bdaac Linux/Windows+query/facing/Run/Ground4/4PASS. docs/log/anim-blend.md.

2026-10-04 03:00 — physics-runtime: shared9e267b853 native300-slot contact
lookup/allocation and retained parent state pass all6physics oracles. Native and
portable each520kentries/16.56M wholeCPU-stack-heap-global-order checks0,
12,625 selected owner pairs/18,181 retained second allocations. Public runSlice16
roots; native material/event/reaction services remain required. Logs
`data/scratch/physics-runtime/contact-pool-shared/physics.log` and fingerprints.
Configuration1db9580 API/oracle ported; its shared differential check pending.
Boot-created world/Game integration and player ragdoll choice remain open.


2026-10-04 03:20 — physics-runtime: sharedcdd31ecaa configuration335 +model-history
36/79 +record flags20 native+portable caller proof6/6PASS. Each640kentries/
19.44M wholeCPU-stack-heap-global-order checks0;20k retained configuration
tables/4444 allocations,39884 model references/18286 slots. First literal
pointer/coverage fixture failures retained;no tolerances changed. Public
runSlice19 checked and configureContactManager(fullCPU,actualTeb),existing boot
helpers/resources mandatory. contact-model-shared/physics.log+fingerprints.
Adjacent record eligibility/release21-root API shared check pending;boot-created
world/Game and player ragdoll choice remain open.
2026-10-04 03:23 anim-blend: native instance-event query28d7820/28db610 through the original emitter/executor:12288 cases/11312 complete32-byte records0 across native/portable SIMD, controlled clip/tag resolution only. Typed/limited command event oracle20k Peter/Miles trees/304194 comparisons0. GraphSwingAnim range consumes the same API with owned rig/clips and retained caller scratch. Shared063bf54f4 Linux/Windows PASS, focused pose/query/host13/13 PASS87.05s. No actor delivery or whole-graph/Feel promotion. command-events/{instance-query,filter-query,instance-final}; docs/log/anim-blend.md.

2026-10-04 03:52 — physics-runtime: shared023c678ca contact owner classification
1dbddb0 retains85 native instructions and passes6/6 physics tests. Each native+
portable entity suite740,000 entries/17,745,711 required-service calls/22,320,000
fullCPU-stack-heap-global-order checks0, including3612 fragment-child queries
and19963 positive categories. Fixture-only coverage correction; original failed
logs retained. PublicrunSlice23 roots checked, resource/reaction/fragment services
mandatory, boot-created world/Game integration pending. Evidence
`data/scratch/physics-runtime/contact-owner-class-fixed/physics.log`.

2026-10-04 03:51 lead: native settings input43800105e Linux/WindowsPASS,
settings_input_oracle1/1PASS. Original embedded decrypt201/18.35Mbytes0;
profile hash+membership60k/120k0; complete installed-text lexer and controlled
edge/domain cases1,198,221 calls plus200k number/string/unit/filter calls,
4,275,175 whole-reader/value/result comparisons0. Native UCRT C-locale provider
is explicit; dirty token bytes/null/alias/overflow/fatal boundaries retained.
Actual profile discovery/container/DDL assignment/resource startup still required;
no actual Game actor or wind/audio producer claim. scratch/lead/game-loop/settings-input.
2026-10-04 04:53 lead: current-reader native camera threefresh sessions
zip_wall/air_tricks/corners_turns504377/0 on shared5f36;frozen Run14 remains
unchanged with24369 original failures. Actual selector identities only,
tuning/source fingerprints unchanged; no images/Feel. Settings container
registration5f36 +inactive filter prefix070e Linux/Windows+native/portable
2/2PASS,each60k+60k calls/combined9,143,455 retained-state/error checks0.
Actor registry/init/fullstatement/resource hosting still open.

2026-10-04 04:40 lead: nativeDDL type table537f7dc90 Linux/Windows+
native/portable2/2PASS;each60k original queries/11329hits/975DIVfaults,
combined8,723,455 buffer/result/error checks0. Actual registry construction/
profile statement/component resource producer still required; no Game actor.

2026-10-04 04:34 lead: native settings selector/DDL fieldsf71a57941
Linux/Windows+native/portable2/2PASS, each120k field calls/60k selectors/
8,363,455 combined retained-buffer/error/notice checks0; installed Scene28
actual fields/56 root+field selections exact.3961 fatal/17726 warning/1907
required struct calls retained. Actual registry/profile/statement/resource
startup still required; no Game actor/wind/audio/Feel claim.

2026-10-04 04:24 lead: double-token nativeDDL314ec70 a2698d7de
Linux/Windows+native/portable2/2PASS,each300k double assignments/7,883,175
combined retained reader/destination/error checks0.13143 real DIV faults/82090
aliases; width-specific truncation/U64 split/NaN bitfield behavior preserved.
Actual profile/registry/selector/statement startup and Game actor still pending.

2026-10-04 04:17 lead: native Scene zero/default +typed integer settings
assignment3a4d48d22 Linux/WindowsPASS; native/portable2/2PASS. Each100k Scene
calls and300k assignments,combined6,383,175 reader/destination/error checks0;
2462 real division faults/82090 aliased destinations retained. Actual profiles/
DDL selectors/other assignment kinds and actor resource/component producer remain
required; no Game actor/wind/audio/Feel claim. Wallrun interpreterb858e2fba
Linux/Windows+fixture/host2/2PASS; shared snapshot now uses installed provider.

2026-10-04 04:00 anim-blend: live GraphSwingAnim frame events now use native commands/executor, replacing manual selection. Actual clip payload pointer/table index/hash/group maps authored fields; class/handle checked on living graph. Original-wrapper12288 queries/11312 whole32B outputs0,8652 known descriptors0,2660 outside typed reader retained raw; mismatched hashes/groups reject. Actual Peter/Miles6lifetimes/36 authored outputs retain fields and raw class/handle/time. Shared5284c5f26 Linux/Windows+11 executed CTests PASS; wallrun118/0 after exact published fixture with installed interpreter (CTest snapshot missing ignored venv retained). Actor dispatch/initial native workspace/retained replay gaps remain; no whole-graph or Feel claim. command-events/bridge; docs/log/anim-blend.md.

2026-10-04 04:13 — physics-runtime: shared10b6e8eec native contact record updater
1dc33a0 retains426instructions;6/6 physics checksPASS. Eachnative+portable800k
entries/17,997,344 required-service calls/23.76MwholeCPU-stack-statechecks0,
59008material queries/7168flags over20k two-call recordlifetimes. Fixture-only
retained materialref correction; firstnativeSEGV/GDB retained/body unchanged.
25runSlice roots checked;835parent fixture stillcontrolled until real legal
ordinary contact, remainingasset/material/virtual/world providers mandatory.
Evidence `data/scratch/physics-runtime/contact-record-update-fixed/physics.log`.

2026-10-04 04:25 anim-blend: bound FirstEvent/EventsOf now use actual Clips/Rig/native query arena; first-query max1 applies before sorting. Original native+portable each3072 bound queries/2340 owned outputs0, full query4.014M0/path. Bound graph Events() now shares character's actual native frame cache with existing Run/Ground consumers; separate descriptor cache removed.100 leaf classes/6000 native frames plus6character lifetimes/36 authored outputs1722730. Sharedd62a132d4 Linux/Windows+13/13 CTests PASS45.18s. Unbound TSAG replay path/recorded initial-workspace gaps and actor dispatch remain; no whole-graph/Feel claim. command-events/frame-cache/shared-tests.log.

2026-10-04 04:28 — physics-runtime: shared148d4d126 native contact severity110/
componentflag8 instructions passes6/6 physics tests. Eachnative+portable840k
entries/18,020,966 required-service calls/25.2M wholeCPU-stack-state checks0,
30,724 controlled curve samples/8503 component flags. Public27slice roots checked;
actual curve/resource/world services remain mandatory, world/Game integration
pending. Evidence data/scratch/physics-runtime/contact-severity-shared/physics.log
and source/build fingerprints. No runtime/Feel acceptance claim.


2026-10-04 04:35 — physics-runtime: sharedb90fe18c3f contact source66/predicate15
instructions passes6/6 physics tests. Eachnative+portable880k entries/18,111,909
required-service calls/26.64M wholeCPU-stack-state checks0,39426source queries/
27254predicate tails. Public29slice roots checked;actualworld/component/camera
providers and runtime integration remain required. Fresh135ordinarycontact pairs
show41created/12retained two-owner records;input audit only,held discovery incomplete.
Evidence contact-source-shared/physics.log and contact-response/actual-pairs/audit.json
under data/scratch/physics-runtime. No liveworld/Feel acceptance claim.

2026-10-04 04:39 anim-blend: Material/LoadMaterial preserve native suit fur D9B12454's nine raw words/four optional authored paths; sceneHeader+8bit28 bypasses absent graph. Independent8installed catalogue materials/72words/32paths/3102bytes match exact fingerprints. Shared6ff5d2227 Linux/Windows+5/5 asset/material CTests PASS12.43s. Original LoD fixture2b497e2 crash retained, renderer6e081 corrected it before final pin. No authored texture fallback or runtime wind inferred; actual fur draw/visual acceptance remains renderer-owned. fur-reader/final/shared-tests.log.


2026-10-04 04:52 — physics-runtime: shared57189171e source lifecycle159/material
binding40 instructions passes6/6 physics tests. Eachnative+portable960kentries/
18,217,453 required-service calls/28.08M wholeCPU-stack-state checks0,11540pool
allocations/64924binding queries/12312virtual tails. Actualbinding runs inside
source lifetime;31slice roots checked. Nativepool/registry/entity/handle and
world/Game producers remain required. contact-lifetime-shared/physics.log and
fingerprints underdata/scratch/physics-runtime. No liveFX/world/Feel claim.

### 2026-10-04 04:45 — Canonical native buffered-state query (engine-ambient)

Published149624dfa Linux/Windows PASS:100k original2a9ab0 queries/600k
fullCPU/TLS/stack/global/error checks0, direct and actual boot-provider route.
Wind20k updates/audio83140 zone updates/entity3053 updates all0 after removing
duplicate query bodies. Caller-owned initialized nativeTeb is required; cold
TLS trap/runtime service binding remain outside this proof. Evidence
`data/scratch/engine-ambient/boot/buffered-flag-shared`. Fullboot neverreturned.

### 2026-10-04 04:57 — Original WinMM clock mismatch (engine-ambient)

Live32-query probe disproves the former TimeGetTime=X11-domain assumption:
64/160 checks fail. Original WinMM timeGetTime/GetTickCount64 both match
independent Linux raw-monotonic brackets; the adjusted X11 clock is about
4987ms ahead. Existing source-routing proof remains scoped to routing only.
A separate actual nativeUptime backend and production correction are ported,
shared build/live regressions pending. No offset guess/tolerance change.
Evidence `data/scratch/engine-ambient/probe/time-clock-*`; fullboot neverreturned.

- 2026-10-04 05:16 physics-runtime: shared9a1b4ee690 full1dbfa30 reaction caller
  native+portable and4 retained physics checks6/6PASS228.06s. Each1M entries/
  18,393,093 required-service calls/28.8M wholeCPU-stack-state comparisons0;
  7444 actual native-payload events/1508 controlled list allocations. Public
  slice32roots checked. First provider-fixture failure retained, runtime
  unchanged; FX/audio/heap/virtual/math providers remain mandatory. Evidence
  data/scratch/physics-runtime/contact-reactions-fixed. No liveGame/Feel claim.

2026-10-04 05:18 — lead: native Settings type registry4bc27964f shared
Linux/Windows+native/portable2/2PASS;each240k map calls/2000 registrations,
5227DIV faults/4119allocations/3589frees,combined10.049M retained-state/order0.
Actual Scene metadata registered;Settings heap/profile grammar/Game Actor
producer remains open. Run inputguard7c003 stops frozen Mileschain6476 abort
without concealing missing points:166960checks/112FAIL,15typed capture gaps.
Repaired Miles packet/clock reader ae1497b82 passes8637/0 across9Run counters
with0desync;only changed targeted inputs,Run14 immutable. Evidence
scratch/lead/{game-loop/settings-registry,run-avoid-coverage,run-boundaries/send-inputs}.
No new Feel acceptance or live-actor hosting claim.

### 2026-10-04 05:13 — Original WinMM uptime correction (engine-ambient)

Published0e9e1fa4d Linux/Windows PASS:32 actual Wine WinMM/GetTickCount64 pairs
match independent raw-monotonic and production nativeUptime brackets,160 checks0.
Canonical actual SDL window regression20creates/2devicepaints/2649 contracts0.
No constant offset; original X11-domain64-failure logs retained. X11 event time
remains separate. Physical Win32 MSG conversion/posted producer still required;
fullboot neverreturned. Evidence boot/{clock-domain,window-uptime}-published.log.
2026-10-04 05:25 anim-blend: native sync endpoint DAT1 extent8e91252d2 Linux/WindowsPASS;2685 installed clips/343680 searches,whole graph query oracle5152221/0. Separate metadata extends1133Peter/1269Miles entries with other fields/classes/scalar prefixes exact. Frozen low_swings now finishes instead of index164/164 abort:Swing874/0,root106/0,instancePose91/0;239entity+6fall failures retained. FrozenRun14/global metadata unchanged;no wholegraph/Feel. sync-boundary/{query,repaired-low_swings}.log.

2026-10-04 05:30 — lead: native Settings31543f0 initialization f7f5f9a5f
Linux/Windows+nativeportable2/2PASS21.55s;each20k retained lifetimes/147846
custom+default callbacks/14479 callback-mutated lists,combined10.189M
whole-global/table/profile/object/service-order0. Native original sort and
Scene defaults retained. Required heap/sort/metadata providers,profile grammar
and Game actor/resource startup remain open. settings-system logs;no Feel claim.

- 2026-10-04 05:24 physics-runtime: shared ec56c2758 actual ordinary-contact
  manager leaf operations native+portable each135paired calls/270PRE+POST
  snapshots/400lookups/540retainedallocations/33840wholeCPU-stack-object-
  index-global comparisons0. RecordingSHA checked before/after. Existing
  oracle consumes canonicalTSREC,opaque owner keys unchanged. Evidence
  data/scratch/physics-runtime/contact-manager-snapshots-shared; snapshot
  leaves only,no captured reaction POST,live boot/Game or Feel claim.


### 2026-10-04 05:34 — Native Zip entry and movement-batch aim (host-integration)

Native web-shooter aim now runs before Zip/Sling Request and in BatchA after
facing, before queued translation and web lines. Shared9e808be7c Linux/Windows
PASS; actual Peter4106..4117 helper13/13 complete40B outputs plus102 retained
state/graph/phase checks0. New Zip session52049/0 and entry/helper51/0; native
aim300k whole-state/ordered-write cases0, ground/crawl/crest/oracle4/4PASS.
Four prior Peter/Swing/air-dodge/Miles sessions retain654022 numerical checks0
after43 previous differences were removed by native entry aim and three typed
Dodge manager inputs. Those old captures lack the new per-frame aim hook:
reader now completes with explicit aimcoverageFAIL/rc1, rather than abort134;
no whole-current-set verification. FrozenRun14 and raw recordings unchanged.
Harness owns matching Zip/Sling SBS prerequisite audit; no images/Feel/READY.
Evidence docs/log/host-integration.md05:30 and scratch/host-integration/zip/
aim-shared-verdict.json, aim-shared-*.log, aim-captured-inputs.json.

- 2026-10-04 06:17 vehicle-runtime: repaired driving branches sourcea17f55826,
  shared77b8ad31 exact7 fingerprints,5CTestsPASS. Four takes134 scheduled routes
  finish;130 positive routes261636 port-native checks0. Four older AA routes
  originalNULL fault at162d445/zero checks;oldplayer ExitDecision TLS missing
  excluded. Original-record211544/4158FAIL retained. Newcontact36routes25306
  calls95684port-native0,79702/122recordFAIL;actual803ADchild PRE+753exitTLS,
  exit exact,initialvehiclePRE/AA MoVE gaps remain. Viewed9sheet:Trevor enters
  Sultan,driveswall,exitsupright,re-enters. contact-1004/shared/aggregate.json;
  no whole-set verification,liveGame,IK or Feel claim.

- 2026-10-04 06:35 vehicle-runtime: native seated helper44c6e78de state100k/
  600k0 (1818 prior exclusions covered),5CTests+all45held port-native45/0,
  engine-memory225/0;exact3SHA. Auxiliarycb380ea6f37-root API:5CTests/state600k0,
  50k actual construction/450k added0,2273aliases/50k required heap boundaries;
  prior4.8Mlifecycle0,exact6SHA,portable development identical. Only heapfree
  controlled;actual ctor/reference registry retained. Fullcreator/querytrue/
  allocator/owning scheduler/seats/IK/Game remain open. Evidence
  construction/{helper,auxiliary}/shared;no live/DRIVING1 or Feel claim.

- 2026-10-04 05:37 physics-runtime: shared2b3d39be9 complete contact-manager
  maintenance native+portable and4 retained checks6/6PASS233.82s. Each1.04M
  entries/19,921,357 service calls/29.52M wholeCPU-stack-state checks0;20k
  retained two-frame managers reclaim64000slots and expire110624owner
  histories.33publicslice roots checked. Actual source/FX/math/reference
  providers remain required,canonical existing helpers reused. Logs
  data/scratch/physics-runtime/contact-maintenance-shared;no liveGame/Feel.
2026-10-04 05:38 — lead: settings hash sort913806d6b shared Linux/Windows+
nativeportable2/2PASS24.96s;each100k tables/23.63M entries,whole padding/ties0,
7827 no-read gates/69130 unaligned. Initializer20k lifetimes now use ported
Sort;combined10.289M checks0 per path. Native heap/profile grammar and Game
actor/resource startup remain open. Evidence settings-sort;no Feel claim.

2026-10-04 05:51 — lead: settings statement3151dc0/ParseAll18fc12652 shared
Linux/Windows+nativeportable2/2PASS25.51s;each40k roots/15284 fatal prefixes,
6122 alias allocations/2180 mutated lifetimes,whole reader/heap/map/chains+
order0;combined10.609M0. Real lexer/profiles/maps;selectors/assignment/heap
remain required providers. Native Actor/full settings startup stillopen.
Run14 completed9442 planned jobs with0 artifact-consistency errors; recognized
75,829,271,896 checks/191187 mismatches per harness audit-final. Numerical and
missing-input failures remain explicit;no traversal verification/Feel promotion.

### 2026-10-04 05:39 — Native startup phase registration (engine-ambient)

Shared97ae74522 Linux/Windows+2startup CTests PASS. Registration78e0 runs after
actual metadata initializer aa2f70 and CRT phase-table constructor1561f0:
1000 cold/warm pairs/5000 original roots/7000 wholemetadata-phase-heap-order-
caller comparisons0;591000 controlled allocator services. Existing registry
224k original roots/572k checks0 retained. Both original omitted-prerequisite
SEGV traces retained; translation unchanged by fixture repairs. Complete3030
ordering/domain initializers and fullboot return remain open. Evidence
boot/startup-registration-initialized-shared.log.

- 2026-10-04 05:52 physics-runtime: shared77b8ad31a actual source clock
  helpers now execute inside full710 reaction caller;native+portable and4
  retained physics checks6/6PASS240.82s. Each1.08M entries/30.96M wholeCPU-
  stack-state checks0,10771positive/9229negative cooldowns/18153 rawupperEAX
  returns. Native payloads7094/0 after actual clock semantics;35slice roots
  checked. Evidence data/scratch/physics-runtime/contact-source-clocks-shared;
  source/FX/world/Game construction stillpending,no Feel/playerpolicy claim.
2026-10-04 06:03 — lead: settings selector expression/hash644c70ed1 shared
Linux/Windows+nativeportable2/2PASS27.30s;each120k raw/escaped hash queries+
60k expression roots/35214 fatal edges,combined11.389M retained-state/order0.
Real Select/lexer/map bodies;named-index/expected-token services stillrequired.
Actual profile/heap/assignment/resource/component/Game actor startup open.
Evidence settings-expressions;no Feel claim.

- 2026-10-04 07:42 physics-runtime: actual835→166 receiver-tail shared9e598a24e
  sixPASS303.96s,eachnativeportable1.34Mentries/36.72M wholeCPU-stack-state0;
  8834actualtails/nativeglobal49aef30+generation/clock writes. Original4PASS/
  2FAIL stalecontrolled-counter gate retained; correctedactualcoverage+all
  numericalinputs unchanged.43checked slices;remaining835/source/backend
  services required. Deferred metadata21→95 shared proofpending,no live/Feel.
- 2026-10-04 08:03 physics-runtime: actualdeferred21→95 metadata lookup shared
  d893708a9 sixPASS321.01s,eachnativeportable1.34Mentries/36.72MwholeCPU-stack-
  state-order0;40000lookups/18566hits/21434missing. Actualembedded3fa0400,
  originaloptional-lock absentbranch only;source/property/initializedlocks
  remainrequired. TwofixtureSEGV suites+GDB kept;staging/address corrected,
  bodies/thresholds unchanged. source-metadata-address evidence;no live/Feel.
- 2026-10-04 08:07 physics-runtime: actual835→182 shared3d5af4f6c sixPASS302.79s,
  eachnativeportable1.34Mentries/36.72MwholeCPU-stack-state-order0;1718actual
  motiontails+8834receivertails,originalbodies reused. Added875parentqueries
  allmissing;successfulparent queue/source coverage next,notclaimed. Actual
  source/registry/event and bootstate required;contact-response-motion-shared.
- 2026-10-04 16:30 physics-runtime: bank26d694ea1 all40CTests+full45held/
  225engine0/45SHAexact; nativeportable each2000 retained creations/3000
  banks/6000allocations/76000whole-state-order0. Native strides/freeIDs/
  pointer producers intact, existing lock constructor shared; realheap
  resources/startup/Game required. Lockcallback fullCPU/order log improved,
  onlytwo changed tests next, completed40+45 proof preserved separately.
- 2026-10-04 16:21 physics-runtime: nativebank producer1fab540/a9a910
  173ins ported/all24 previous helpers exact. Original2000 retained
  creation inputs construct native strides/pointers/freeIDs, declared
  aligned allocator backing and existing lock constructor; fullCPU
  state/order compared. Syntax4PASS;new2+old38/full45 pending, actual
  allocator/resource/startup/Game stillrequired. No runtime pool seed.
- 2026-10-04 15:58 physics-runtime: record providers dd49ae980 all38CTests
  +full45held/225engine0/45SHAexact. Eachnativeportable direct20k/740k0
  (7093clock/1169wait), originalpose→actualref/packet20k/760k0. Required
  virtual/clock/wait inputs controlled, allparents/setter intact. Native
  source APIs readyWorld; actual bank/owner/resource/clock/startup/Game
  producers remain required. Next real bank-producer source audit underway.
- 2026-10-04 15:54 physics-runtime: complete12+112-ins reference/packet
  providers addedcanonicalWorldhelper/all22 prior bodies exact. Required
  existingclock/wait remain explicit; no duplicate/runtimeclock defaults.
  Direct+original1fac130 retained20k recordfixtures, unsignedtick/timestep/
  ring/backpressure cases prepared,nativeportable syntax4PASS;shared38
  checks+held45 pending. Actual source/metadata/resource/lock/Game open.
- 2026-10-04 15:41 physics-runtime: saved pre-shutdown5b5bef745 complete34
  CTests+full45held/225engine0/45SHAexact; no numeric rerun after reboot.
  Pose2/2 6.03s,eachnativeportable20k/740k wholeCPU-stack-TLS-state-order0;
  nonnull owner/target/manager output/callback paths,original roots/setter
  intact,ref+packet/virtual services controlled. Required native metadata/
  source/lock/resource/startup/Game providers remain open; ragdoll choice
  undecided. Vehicle alias repair closes earlier3db e8de40 route failures.
- 2026-10-04 12:30 physics-runtime: actual3 sourceleaves3db1c33 all32CTests
  PASS;each20k/760k whole-state0,12350ref/6385parent/2096ring updates.
  Full45 finishes3 knownvehicle55 e8de40 route failures,other43 engine
  PASS/all45 SHAexact; no full-set promotion. Firste1819 fixturewrong
  manageraddress corrected28fdc90→289dc90 only,original155ins unchanged.
  Complex1fac130+nonnull manager tail independent20k fixture prepared;
  canonicalboot setter reused/nativeportable syntax2PASS,numericpending.
  Actual pool/owner/resource/metadata/initializedlock/startup/Game open.
- 2026-10-04 12:09 physics-runtime: four lower source155ins ported,
  all18 prior helpers exact; actual3 small-leaf composition/native ring0..3
  oracle prepared, syntax4PASS/shared32+45 pending. Complex1fac130 remains
  controlled in composition, its own numeric proof pending. Existing boot
  setter reused; pose/packet/virtual providers remain required. No live/Feel.
- 2026-10-04 11:57 physics-runtime: source-list sharedbeb5b8ef all30PASS,
  nativeportable20k/760kwhole-state0 each,18314freed+43332retained/
  13346refs;full45held/225engine0/exact45SHA. Actual parents/NULL locks
  intact,borrowed native pools/four lower terminals controlled. FullCPU
  source APIs ready; native metadata/pool/owner/resource/startup/Game open.
  Lower four body transfer11:55; reuse existing setter, no live/Feel claim.
- 2026-10-04 11:51 physics-runtime: registryupdates0c9149bbd all34PASS,
  nativeportable each40000/1.48Mwhole-state0, sixphysics360.21s/full45held
  225engine0/45SHAexact. Public a839b0/a83ae0 frame routes ready; actual
  metadata/source/virtual/lock/startup/Game providers required. New sole
  source-list134/193ins ports/all16 prior exact+retained20k oracle prepared,
  syntax4PASS; new30+full45 sharedproof pending. No live/Feel promotion.
- 2026-10-04 11:33 physics-runtime: registryupdates9ba native40000/1.48M
  checks0; portable fixture aborts at documented setcsr non-nearest guard,
  pinnedGDB+ELF branch proof. Uses supported nearest+FTZ/DAZ now; native
  integer-SIMD bodies/10000 cases/thresholds unchanged. Old26/full45/six
  did not start; changed34-check pin pending. Failedlogs/GDB preserved.
- 2026-10-04 11:26 physics-runtime: complete registry updates a839b0/
  a83ae0 ported75/128ins, all14 previous bodies exact; World transfer11:13.
  New retained enable/disable/owner/reference/queue/clock oracle uses actual
  producers as setup, source/virtual terminals controlled and mandatory.
  Four syntaxchecksPASS, shared numeric28+sixphysics+full45 held pending.
  Metadata/resources/initializedlocks/startup/Game required; no live/Feel.
- 2026-10-04 11:14 physics-runtime: actual produced registry lifetime
  shared01f849e4f all26PASS; each4922 boot-prepared managers/51622native
  base ctors/51616 registrations+removals,6full2048+6rejects/39,536,412
  CPU-state-order0. Activation13.42s,registry14.98s,old22 14.72s. Boot
  constructor/register SIMD shared; metadata/update/initialized-lock
  providers stillrequired. Prior6230 full45 proof unchanged. Evidence
  registry-produced-constructor-shared; no runtime/Game/Feel promotion.
- 2026-10-04 11:10 physics-runtime: shared303ff object composition failed
  only4,922 final-head assertions each; all29.26M native/port state checks
  otherwise exact. Fixture omitted mandatory existing a834c0 row-link
  initialization. Corrected setup reuses boot constructor before second
  activation; original randomized activation generator retained. No runtime
  body change or relaxed assertion; new26-check pin pending. Failed logs
  registry-produced-lifetime-shared; prior6230 full32/45 proof unchanged.
- 2026-10-04 10:58 physics-runtime: actual registry activation shared6230aab84
  all32 checks PASS (activation2/2 3.68s,six physics306.99s), full45held/225
  engine0/45SHAexact. Native/portable each10k/4922cold+3078warm+2000reject/
  23.11M state-order0; native free IDs/3fa3278 publication and clock reread.
  Metadata/update services controlled. Actual base constructor→registration→
  teardown composition on produced IDs prepared; no used-state seed or new
  body copy. registry-activation-shared; actual boot/Game still required.
- 2026-10-04 10:49 physics-runtime: registry consolidation shared7955fb5ad
  all24 checks+45 held/225 engine0,45SHAexact; four guarded helper copies
  removed with surviving instructions exact. Complete activationa87520
  now prepared (cold free lists/3fa3278 publication), existing constructor/
  register reused; numerical proof and actual metadata/update providers
  remain pending. Evidence registry-canonical-shared; no live/Feel.
- 2026-10-04 10:38 physics-runtime: actual registry helpers shared8a5c6b765
  native/portable15,000 roots/630,812 wholeCPU-stack-TLS-state-order checks0
  each;7,878 slots/31,483 source links/7,083 handles, both neighbours/free
  lists/queue guards preserved. All24 checks pass (14.86s+14.39s), full45
  held/225 engine0 with exact capture hashes. Missing-service regression
  resolved; four historical helper copies retire to sole exports. Actual
  registry producers/startup/Game still required. registry-closure-address-fixed.
- 2026-10-04 10:28 physics-runtime: canonical base traffic consolidation
  shared7a94 passes22 targeted tests14.61s. Full45 held snapshots completed:
  two traffic22 ped_population processes abort on required a84250;43 engine
  cases pass, so full45 is not verified. Complete canonical registry/atomic
  handle helpers and actual recording-fixture routes prepared; native
  retained-state comparison pending. Evidence traffic-base-shared.
- 2026-10-04 10:13 physics-runtime: constructed native manager teardown shared
  2a573069f all8PASS;two lifecycle checks1.70s,each400managers/263680refs/
  266sources/266registry+300handles/200queued+66capacity scans/2805aliases/
  602707wholeCPU-stack-TLS-state-order0,protected tail actual stack exact.
  Sixphysics301.81s/1.34Mentries+36.72Mstate0 each;failed675 local-vtable
  pointer logs retained,actual addresses fixed. Terminal registry/resources
  required,no live/Feel. contact-teardown-address-fixed evidence.
- 2026-10-04 09:47 physics-runtime: constructed contact manager→configure→pool
  shared3f0df3462 Linux/Windows+8checksPASS. Constructor2/2 in1.35s each
  1200roots/400configs/4674allocations+13exhaustions/245993wholeCPU-stack-
  TLS-state0;heap/global owner retained. SixphysicsPASS312.20s,each1.34M/
  36.72Mstate0. Earlier45eca missinghoststack fixture fault kept/repaired,
  bodies/thresholds/guards unchanged. contact-constructed-pool-fixed;actual
  resource/TLS/world producers stillrequired,no runtime/Feel promotion.
- 2026-10-04 09:32 physics-runtime: canonicalcontact construction API shared
  677019b51 Linux/Windows +8checksPASS;constructor2/2 in0.72s each1200 actual
  boot roots/46800 wholeCPU-stack-TLS-state0,800cold/400warm. Six physics
  regressionsPASS306.64s;1.34Mentries/36.72Mstate0 each. Singleboot SIMD body
  explicit;originalhelpers unpatched. contact-construction-shared evidence;
  initializedTLS/profile/resources/boot return still required,no live/Feel.
- 2026-10-04 09:15 physics-runtime: actual835→710 reaction shared1d6091794
  sixPASS315.89s;eachnativeportable1.34Mentries/19,527,130services/36.72M
  wholeCPU-stack-state0.8439calls/98positive+8341negative/98payloads+87list
  allocations;all8439ownerpairs retained. Canonicalbody reused,allpriorguards
  PASS. reaction-parent-shared logs;FX/audio/heap services andactualbootstate
  remainrequired. Canonical constructor API checking next,no Game/live/Feel.
- 2026-10-04 09:03 physics-runtime: actual835→1109390 embedded-source query
  shared51fc876cc sixPASS301.30s;eachnativeportable1.34Mentries/19,501,097
  services/36.72M wholeCPU-stack-state0.2528queries/1620 embedded hits/908
  missing;actual182106validIDs/91queue advances retained,allpriorguards PASS.
  Canonical world body reused,portable world unit checked;model-vf78 remains
  required. source-shared evidence;actual710 parent next,boot/Game/Feel open.
- 2026-10-04 08:53 physics-runtime: actual373 material response inside835
  sharedfbef5ef67 sixPASS299.68s,eachnativeportable1.34Mentries/19,475,446
  services/36.72MwholeCPU-stack-state-order0;1346calls/507positive+839zero/
  1536curves/264pedtails. First322s coveragefailure +hardwarewatch retained;
  legal ownerflags/mode corrected,strictguards/originalbodies unchanged.
  material-fixed logs;actualembedded sourcequery next,providers/bootstate
  remain required,no live/Feel.
- 2026-10-04 08:33 physics-runtime: actual426 record updater inside835 shared
  eb9c0aa91 sixPASS307.14s,eachnativeportable1.34Mentries/19,473,486services/
  36.72MwholeCPU-stack-state-order0;17302calls/3763classification changes.
  Prior motion178queue advances retained; actual materialrefresh60predicate
  10510yes/1180no,6c224/68. Failed144SEGV/GDB retained;required initializer
  material80/88 outputs corrected only,originalbodies unchanged. Record-fixed
  logs;actual373 parent checking,bootstate/providers open,no live/Feel.
- 2026-10-04 08:15 physics-runtime: positive parent motion+materiallimits shared
  25ba90eb6 sixPASS303.24s,eachnativeportable1.34Mentries/36.72MwholeCPU-stack-
  state-order0;217validIDs/658missing/178queue advances,actual60predicate
  11690(8975yes/2715no),6c292(232yes/60no). Original bodies unpatched,
  source/event/registry providers required. contact-response-limits-shared;
  actual426 recordupdate parent next,no live/Feel promotion.



- 2026-10-04 07:28 physics-runtime: canonical packed-key within182 shared
  95b00726e sixPASS321.63s and atomicretain within78/direct+18deferred shared
  d451b1a03 sixPASS299.31s. Each native+portable1.34Mentries/36.72M wholeCPU-
  stack-state0. Actualquery15609/2720hits/12889missing,atomic20006 retains/
  fourbytealignments+wrap; native originals unpatched, canonical owner bodies
  reused and controlledanswers deleted. Registry/property/reference-event
  services and boot-created producers stillrequired.43checked slices unchanged;
  actual835 receiver-tail proofpending. Logs contact-{motion-query,source-retain}-shared.
- 2026-10-04 07:10 physics-runtime: transferred source creators50/18 +queue78
  shared4405cad9d physics6/6PASS305.22s. Native+portable each1.34M calls/
  19,489,810 services/36.72M CPU-stack-state0;80000 metadata lookups/
  54856 creation+property calls/40012 held references/22856 queued.
  Public43 slices checked;actual registry/property/atomic services and
  boot-created state remain required. contact-source-creators-shared;no Feel.

- 2026-10-04 06:55 physics-runtime: motion event1dc2ff0 shared895fb8d07
  sixchecksPASS273.74s,native+portable each1.22M calls/19,374,948 services/
  34.56M CPU-stack-state comparisons0.31218 queries/16916refs/22298events/
  10776 actualCRT roots/7053queued,canonical config-copy helper retained.
  Public40 slices checked;source/event providers and boot-created runtime
  state remain required. Evidence contact-motion-event-shared;no live/Feel.

- 2026-10-04 06:48 physics-runtime: receiver history1dc2d40 shared74c44834d
  sixchecksPASS254.40s,native+portable each1.18M calls/19,334,344 services/
  33.84M CPU-stack-state checks0.40012 spatial queries/53296 registered
  references/780 count advances+19220 unchanged over20k retained receivers.
  Public39 slices checked;actual services/boot state required,no live/Feel.
  Evidence contact-receiver-history-shared.

- 2026-10-04 06:40 physics-runtime: per-side material response1dbdec0
  sharedfaefadff8 passes6/6 checks253.12s. Native+portable each1.14M calls/
  19,287,690 services/33.12M CPU-stack-state comparisons0;37324 curve calls/
  380 metadata lookups/3336 ped tails,9823 positive+10177 zero outputs.
  Public38 slices checked;required services controlled,actual world/Game
  integration remains open. Evidence contact-material-response-shared;no Feel.

- 2026-10-04 06:21 physics-runtime: sharedcd0655291 canonical ambient
  curve/ramp inside retained327 maintenance,physics6/6PASS244.77s. Each
  native+portable1.12M entries/32.4M wholeCPU-stack-state0;112714actualcurves/
  ramps+98302requiredoriginalCRT calls. Controlled answers removed. Actual
  source/FX/world/Game construction and production CRT provider remain open.
  Logs data/scratch/physics-runtime/contact-maintenance-math-shared;no Feel.

- 2026-10-04 06:06 physics-runtime: shared63d2f1f3e native material-limit
  predicates plus4 retained physics checks6/6PASS242.09s. Native+portable
  each1.12M entries/32.4M wholeCPU-stack-state checks0;17604positive/
  22396negative/34884upperRAX outputs.37publicslice roots checked,actual
  parent/source/factory closure remains required. Logs
  data/scratch/physics-runtime/contact-material-limits-shared;no live/Feel.
2026-10-04 06:12 — lead: native named array index3152fe0/0624b9a2f shared
Linux/Windows+nativeportable2/2PASS29.70s;each100k calls/77477 fatal edges,
2534 appends/5077 found/9091 skip inputs,whole reader/array/DDL/lifecycle0;
combined12.689M0. Required array/context/DDL/string services explicit. Native
profile/assignment/heap/resource/component/Game Actor startup remains open.
Evidence settings-named-index;no Feel claim.

### 2026-10-04 06:12 — Required ambient math CPU services (engine-ambient)

Shared808464123 Linux/Windows+5CTest PASS5.94s. Existing curve/ramp exports
a859e0/a9ccc0 native+portable each150k original roots/900001 CPU-stack-object
checks0;45000 original CRT oracle calls, unbound rejection. Existing1.7M
callback checks0 each, buffered600k/audio83140/entity3053 retained. Production
fullCPU CRT provider remains required; boot never returned. Evidence
data/scratch/engine-ambient/boot/ambient-math-shared.log.

Startup phase156e00 sharedd9235b1f0:60k retained original roots/240001
wholeCPU-stack-state-order checks0;354237 actual service CALL entries,54157
init callbacks,43770 flushes,5507 manager replacements. CTest3/3PASS9.37s
including retained registry/registration. First original fixture assertion
used wrong poll context; corrected from actual156efb LEA, translation unchanged,
failedtrace retained. Remaining fullCPU stream/debug/poll and domain startup
services required;3030 ordering/fullboot remains open. Evidence
data/scratch/engine-ambient/boot/startup-phase-corrected-shared.log.

Ordinary3030 helpers shared800fcc50e:350k original leaf calls/1.4M wholeCPU-
stack-fields-object checks0;atomic links/poll registration/reset/constructor/
singleton writes. All three startup CTests PASS9.60s,prior phase/registry/
registration retained. Actual first-registration schema232 entries and phases
1/2/4/8/16/order exported for domain owners;warm repeated group indices kept
separate. No actual domain startup or boot return. Evidence
data/scratch/engine-ambient/boot/startup-ordinary-shared.log.

Canonical packed-key a9b510 sharedd4f4c0587 native+portable each100k roots/
400k wholeCPU-stack-table-object checks0; five retained CTests PASS11.30s.
Actual GUI physical-key source probe finishes with six matched Win32/X11
events,three extra unpaired X11 releases retained. MSG clock preserves462..
487ms queue delay and LastError; measured5090ms clock difference is evidence
only, not a runtime conversion. Real posted-source/clock binding stillrequired,
boot never returned. Evidence probe/key-clock-correspondence.json and
boot/packed-key-shared.log.

WindowMessageClock shared2e0a86e60 Linux/Windows:500k retained installedELF
calls/1M return-state-guard checks0, CTestPASS0.02s; zero/cold/future/wrap and
native adjustment writes preserved. Clock import only controlled in oracle;
actual production event source/clock/first-event ordering remain required.
Evidence boot/message-clock-conversion-shared.log. Stream collectors
ac30e0/ac27b0 canonical bodies now compiling with retained-manager oracle;
whole startup and boot return still open.

Collectors ac30e0/ac27b0 sharedd893708a9 Linux/Windows+phase2/2PASS10.41s:
60k retained original roots/420k wholeCPU-stack-manager-heap-TLS-global-order0;
28232nested,437934queued,4620busyguarded. Existing phase60k/2400010,
ordinary1.4M0,array300k0 retained. Only obsolete phase guard fixture corrected;
9508 prior generatedbody hashes identical. Actual lock/wait/window producer
stillrequired,boot neverreturned. boot/stream-collectors-corrected-shared.log.

Canonical a91950 retain shared e2da58a93 native+portable each300k originals/
1,800,001 CPU-stack-object checks0 +8workers/200k atomic increments perpath;
6/6CTest PASS10.60s. Stream insertion95b00726e60k retained originals/300k
CPU-stack-header-heap-order0;9335 grows/30k source aliases/18655 allocator
calls. Seven boot CTests PASS16.14s; existing registry/phase/callback retained.
Both Linux/Windows builds PASS. Full startup/collectors/platform source remain
required. Evidence boot/atomic-ref-shared.log and boot/array-insert-shared.log.


2026-10-04 06:18 — anim-blend: native tag fingerprint28f3a60 and binding lifecycle28d2b60 shared3b4373ef8 Linux/Windows+1/1PASS;100k tag sets+50k retained cases250000 checks0,25764 actual original clones/4330 allocation failures. Both new hero captures match128 tag sets and125 phase-only updates;3 binding-stage missing inputs remain rc1. Required registry/Ready/pool/insertion services and native actor-clock aging remain open for the owned Graph adapter. Live metadata1133Peter/1269Miles extents published atomically with actualab/a3 endpoint proof;frozenRun14 unchanged. No wholegraph/Feel promotion. docs/log/anim-blend.md.

2026-10-04 07:00 — anim-blend: native binding clone/clock/crossfade/pin defaults shared9feca630e Linux/Windows+3/3PASS15.88s;890013 checks0 each native/portable,400k raw blends across4FTZ/DAZ modes. Original clone trailing-byte behavior and callback order retained; one crossfade implementation replaces duplicated arithmetic. Required registry/Ready/pool/clip-retain/insertion and owned adapter remain open; no live graph/Feel. docs/log/anim-blend.md.

2026-10-04 08:00 — anim-blend: complete native insertion28cff60 plus canonical actor::Lookup/Time, slot return/transition/all-active-loop defaults shared1c899b533 Linux/Windows+graph/actor5/5PASS34.26s; nativeportable1355013 checks0.20k original requests+5k retained binding chains preserve registration/errors/clock flag1/ordered callbacks. Actual actor pool/global clock/registry/Ready/blend-aging/initial-pose providers and owned adapter remain required; three recorded binding-stage gaps stillfail coverage. No wholegraph/Feel. docs/log/anim-blend.md.

2026-10-04 08:14 — anim-blend: native variable admission28d1060 with existing canonical Qsort, shared453ac3ff1 Linux/Windows+graph/actor5/5PASS40.06s;nativeportable1515013 checks0.40k originalcalls/5506 capacity failures/4445 empty gates+20k composed insertion calls retain partial writes/duplicate refs. Native writer/Prepare shared9ad17a990 Linux/Windows+graph/actor5/5PASS50.08s,exact nativeportable1755013 checks0. Actual Actor/globalclock/registry/Ready/aging/initial-pose/ramp providers and owned adapter remain required;no wholegraph/Feel. docs/log/anim-blend.md.

2026-10-04 08:22 — anim-blend: native crossfade clock28db420 now shared by Graph and raw BlendState;400k raw four-FTZ/DAZ cases0,40426 unordered blend-in completions correctly clear. Shared84c5052e9 Linux/Windows+graph/actor5/5PASS49.67s;exact nativeportable2155013 binding checks0. Required Actor/time/registry/owned adapter and actual binding inputs remain open,no wholegraph/Feel. docs/log/anim-blend.md.

2026-10-04 08:35 — anim-blend: borrowed graph-instance lookup28b6720 reader composes actual original registry query inside binding/insertion oracle;500k directqueries/500978 checks0,194709 resolved/71429 bit30 aliases. Zero/sign handles need no registry;index14/generation16 exact. Shared12ec60409 Linux/Windows+graph/actor5/5PASS56.64s;exact nativeportable2655991 binding checks0. Actual registry ownership/Actor-time producer (lead08:25),three binding PRE gaps/Miles emission remain required;no live factory/wholegraph/Feel. docs/log/anim-blend.md.
2026-10-04 06:30 — lead: native DDL local/default context lookupc9aed30af,
shared70a01665e Linux/Windows+nativeportable2/2PASS30.56s; each200k queries/
whole live tables+objects+identity order0, combined14.489M0. Fixture protected
pointer corrected, original failure retained. Actual context/heap/bootstrap/
assignments/resources/components/Game Actor startup stillrequired; no Feel.
Evidence settings-context/recheck.

2026-10-04 06:42 — lead: full settings assignment31525b0 +input substitution/
whitespace8a84333f1 shared Linux/Windows+nativeportable2/2PASS30.78s; each120k
roots/83528 fatal edges/371 DIV faults+20k input lifetimes,whole parser/value/
service order0,combined15.149M0. String/array/enum writers and actual heap/
profile/resources/components/Game Actor stillrequired. settings-assignment-router.

2026-10-04 06:53 — lead: native enum/bitfield writerf4557f67d shared84315f1c7
Linux/Windows+nativeportable2/2PASS31.17s;100k lookups/87520hits/75k aliases
+50k writers/43366fatal edges,whole metadata/Reader/value/errors0. Full120k
assignment now composes real name writer,controlled substitute deleted;
combined15.799M0. Actual strings/arrays/heap/Actor startup open,no Feel.
Evidence settings-name-writer/recheck.

## 2026-10-04 06:54 — Native TraversalDodge host binding (bounded adapter proof)

Host-integration reused the finished native transition1105420→1106930, Dodge
driver/processor/manager and motion ports. The borrowed binding exposes actual
required Actor/cache/event/config services and globals for bound base Jump entry;
activation12dc8b0 and derived Start inside12db620 vf37 keep native order. Ordinary
Jump/Fall behavior remains unchanged. Actual captured c4 request from
`dev/peter_retained_graph_1004`, installed Peter/Miles graph+config:
`dodge_binding`226 checks/0; nativeDodge oracle2.8M/0; ground/crawl/crest/oracle/binding
5/5PASS4.64s on shared fca9d3c92b015ce5814bc158eee515c8a80592b3,
Linux/WindowsPASS. Failed runs retained in scratch/host-integration/dodge.
This is controlled terminal-service proof, not a live Actor or manager replay.
Full base exit, driver/config resource edges, actual Actor/manager production,
current-set and user Feel remain open. No render/READY. Details in
docs/log/host-integration.md.

2026-10-04 07:08 — lead: native string/asset writer+copye12880387 shared
Linux/Windows+nativeportable2/2PASS33.31s;each100kcopies/6596aliases+80kwriters/
70823fatal,whole buffer/Reader/value/order0,combined16.319M0. Fullassignment
uses real string+name bodies;actual context/storage/asset-hash services remain
required. Named-index raw-write test repaired(848 actual raw writes). Native
heap/profile/array/resource/component/Game startup stillopen,noFeel.

## 2026-10-04 07:20 — Bound Dodge base exit and native constructor

Host-integration exposed the existing JumpOnExit12dc930 body without changing
Fall's event tail and wired it before derived Dodge release. Shared a673f5b71:
100k original calls/1,150,509 whole-state/order checks0; captured Peter/Miles
lifecycle232 checks0; Linux/Windows+5/5PASS5.37s. Native platform/resource branches
and Game Actor remain open.

Transferred manager constructor1084130 plus packed target108e460 now preserve
partial writes/32 native slots/unwritten bytes and require actual metadata.
Shared728a2b0f8da9741ad5e283e2f0ed364c4e466c95:100k full managers+100k
unaligned targets/guards,400003 checks0; Linux/Windows+5/5PASS7.02s.
Constructor does not supply Actor/cache/components/handlers; native10839d0
initialize is next. Tests remain controlled terminal-service proof, no Game/Feel.
Logs in scratch/host-integration/dodge and docs/log/host-integration.md.


2026-10-04 07:24 — lead: scalar string clear/set827433ca2 shared Linux/Windows
+nativeportable2/2PASS35.80s;200k lifetimes/120kfrees/100kallocs/80kaliases/
1031wrapping lengths,whole field+source+heap order0;combined17.319M0. Real heap
provider remains required;asset-reference caller extent,arrays/profiles/Actor
startup stillopen. Evidence settings-string-storage;no Game/Feel promotion.

2026-10-04 07:40 — world-population: actual initializer/context/parser/cache/getter/flags/query sharedcf43a5f0d Linux/Windows+32/32PASS18.73s, direct+boot each100k/500k wholeCPU-state-stack-order0;690173 actualcaches/getters,790173 flag resets. Initial64-event fixture overflow diagnosed/fixed with256+prewrite bounds(max79),failedsuite retained. Application/allocator/stream/model providers remain required. World125CPU+11void routes/all43checked Slice APIs shared9e598a24e6/6constructor/entity/initPASS2.99s;canonical bodies/fullCPU/currentTEB reused,no live startup/Feel. Evidence population-resource-cache-shared-suite.log and world-contact-routes-shared-suite.log;docs/log/world-population.md.

2026-10-04 07:43 — lead: heapInitialize312cc30 shared9f6b06916 Linux/Windows+
nativeportable2/2PASS36.60s;200k lifetimes/171428reserve/32036snapshots/50001fail/
76923aliases,whole heap/guards/metadata/globals/service order0;combined18.719M0.
Real OS/backend providers required,mode1 free-list allocator located next.
No Game Actor/bootstrap/Feel claim. Evidence settings-heap-init.

## 2026-10-04 07:48 — Dodge manager initialize caller

Host-integration complete10839d0 caller published4f3718d9dbc593467891abb8b6448ec31fcf8d73:
Linux/Windows+5/5 host testsPASS5.49s.50k original calls/1,800,002 whole manager/
cache/components/scoped-object/descriptor/ordered-argument checks0; four native
subscriptions, callback-driven handle/Actor rereads and scoped cleanup exact.
Terminal Actor/Prius/message services controlled; actual native UCRT memset used.
First unresolved-import failure retained. Constructor400003/baseexit1,150,509/
nativeDodge2.8M0 retained; totalbinding3,350,7460. Actual Actor/registry/config/
driver/resource lifecycle and Game/current-set/SBS/Feel remain open. Evidence
scratch/host-integration/dodge/initialize-summary.json and docs/log/host-integration.md.

2026-10-04 07:50 — world-population: canonical bootreset+actual warmTLS free shared2cb7dfa17 Linux/Windows+33/33PASS20.77s,100k/600k wholeCPU-state-stack-TLS-order0,995863 allocator calls/69614 live allocator switches. Actual lifetime in4 application/list roots sharedb0220855a direct+boot each100k/600k0,35/35PASS24.47s;391901 actualfrees/25k resets/61899 nestedhelpers/62815 switches. Original bodies unchanged;heap/lookup/virtual services mandatory,coldinit explicitstop,no boot/live/Feel. Evidence population-reset-shared-suite.log and population-lifetime-shared-suite.log;docs/log/world-population.md.

2026-10-04 07:56 — lead: actual TLSF arena793007be6 sharedabb380238 Linux/Windows+
2/2PASS39.81s;each10k initialization cases+2k160-step retained chains,320k alloc/
free calls,whole arena/guards/free-lists/user data0;19.397M total checks0/path.
Original malformed aligned-size fixture crash retained/fixed,port unchanged.
Real mode1 backend/platform/Actor producer remainsopen,no Feel. settings-arena.

2026-10-04 08:00 — world-population: full native resource initializer/application/list/reset/free closure sharedd893708a9 Linux/Windows+37/37PASS26.45s,direct+boot each100k/600k wholeCPU-state-stack-TLS-order0;690173 applications/793699helpers/790173 resets/3450865 explicitfree wrappers,max188 events. All original bytes intact,older35 inputs retained;newwarmTEB scoped,coldallocator stop+stream/lookup/heap providers remain mandatory. No liveboot/world/Feel. Evidence population-resource-application-shared-suite.log;docs/log/world-population.md.

2026-10-04 08:17 — vehicle-runtime: shared984479667 AAstartup+repaired adapter
3.5M controlled-mode checks0,5/5CTests9.71s;full45held traffic22/23/24
port-native45/0+engine225/0,11source hashes exact. Controller-onlye3bdac122
native100k/900k0+5/5PASS6.30s,seven service branches positive. Actualctor/seat/
registry retained;heap/animation providers remain required,no live driving/Feel.
Evidence construction/{startup,controller}/shared;docs/log/vehicle-runtime.md.

2026-10-04 08:21 — lead: mode1 TLSF backend1aebcc4f6 Linux/Windows+native/
portable2/2PASS44.23s,10k initialize/5k wholeheap roots/64k retained operations/
100k accounting0. Complete heap111d9cfdf Linux/Windows+2/2PASS45.25s,each28k
allocations/36k frees/28k size queries/20k child-pool routing,whole heap/arena/
guards/ordered services0;20.092M combined checks0/path. OS/pool/RNG/failure
providers remain mandatory;native context/profile/Actor startup stillopen.
Evidence settings-{tlsf-backend,heap-allocation};docs/log/lead.md. No live/Feel.

## 2026-10-04 08:23 — Dodge manager lifetime and initialized delegates

Host-integration shared79d8fd1f24f9fa3d17ffb36d92da97941e3efa4a,
Linux/Windows+5/5PASS6.00s. Native deactivate/detach50k retained cases/200k
original callers/3,617,819 checks0; four native message delegates50k retained
cases/200k original callers/1,103,701 checks0. Whole manager/event/Actor/component/
cache, native conditional/fallback order, fresh callback reads and linked targets
compare. Measured native indexed6248/list6252/create3159/recovery4686 guardPASS.
Totalbinding8,072,2660,priorinitializer/ctor/baseexit/Dodge2.8M retained.
Required SDK/registry/reaction/reset helpers controlled; actual Actor/resource/
metadata/provider and driver lifecycle still open, as lead08:20 confirms.
No Game/current-set/SBS/Feel. Exact logs/sourceSHA in
scratch/host-integration/dodge/lifetime-delegates-summary.json and
lifetime-delegates-check.log;details docs/log/host-integration.md.

2026-10-04 08:19 — world-population: canonical metadatahash cache0f5bdf80b Linux/Windows+39/39PASS26.95s,direct+boot each100k/500k wholeCPU-state-stack-order0,100k getter answers removed. Full initializer30829f08e Linux/Windows+41/41PASS29.68s,each100k/600k0,739274 applications/842800 list helpers/839274 resets/3696370 free wrappers,max161;all original bytes intact. Actual table init/streams/lookup/backend/warmTEB and fullboot remain required,no live/Feel. Evidence population-cache-hash-shared-suite.log,population-resource-hash-shared-suite.log;docs/log/world-population.md.

2026-10-04 08:35 — lead: native DDL context30a40a0/30a44e0 shared6fb019d90
Linux/Windows+nativeportable2/2PASS46.40s;each30k init/30k destroy/310 DIV/
705 static begins(140 peer-completed)/2969 fallback heaps/20k owned releases0.
Whole globals/entries/GS TLS/heap/guards/ordered services0;20.632M combined0/path.
Initial portc0/c8 layout error fixed in production; failed logs retained. Actual
OS/CRT/fallback heap/profile/Actor startup remainsopen. settings-context-lifecycle;
no live/Feel promotion.

2026-10-04 08:35 — world-population: active1109390 +actualc1ea30 parent a03f94537 Linux/Windows+47/47PASS36.21s,direct+boot each100k/400k wholeCPU-state-stack-order0;168750 requiredmodel calls,6250 count/flag/vtable mutations each. Samepin full45heldtraffic45/0+engine225/0,all45SHAs retained. 126CPU/all43Slice routes;canonical query/native80atomic upgrades retained. Realmodel/pool/boot/Game producers remain required,no live/Feel. Evidence component-active-shared-suite.log,component-traffic/summary.json;docs/log/world-population.md.

2026-10-04 08:35 engine-ambient: native startup timing poll c690ed1ef
150k retained original calls/750k CPU-stack-object-clock checks0,
156660QPCqueries/6660callbacks;phase+collectors2/2PASS16.45s. Actual X11
mouse provenance ca3d9c112 88motion/button/wheel events/264 independent
server-record time/root/clock0 throughpointergrabs;8synthetic+relative
unavailable. Linux/WindowsPASS. Runtime/header identical to1fd6f8c7c's
12windowframe1.156608M RGB0 regression; viewed boot/mouse-window/sheet.png:
colourfields+whiteUI,nocharacter. Production postedMSGsource and complete
CPU startup remain required; boot has never returned. Logs under
scratch/engine-ambient/boot/{startup-poll,mouse-observer-device-records}-shared.log.

2026-10-04 08:44 — lead: native Settings module/profile bootstrapd356f0d0a
Linux/Windows+nativeportable2/2PASS47.69s;60k roots/12k filename failures/216k
actual Wine UCRT lowercase bytes/378931 caller profiles/13247 gated starts0.
Whole profile table/caller array/flags/completion/order0;21.052M combined0/path.
Native module/profile normalizers unchanged;actual platform/SystemInit/parser
providers mandatory. settings-module-bootstrap;no Game Actor/Feel claim.

2026-10-04 08:46 engine-ambient: mouse MSG Translate/Dispatch84f14e57b
shared Linux/WindowsPASS,542imports/0 (15kind×6raw64-bit pairs),whole80B
guard/CPU/XMM/stack/error/callbackorder/thread/stalewindow. Existing actual
window/lifetime20creates/4635contracts0 incloldgeometry/DPI/monitor/default/
character routes. Installeduser3290controlledpostedcases COMPLETE; GUIwrapper
139 happenedaftercompletion andisretained. No physicalevent→MSG producer or
bootreturn claim. Evidence boot/mouse-msg-shared.log; previousbackend12frame
sheet viewed withallpaintframes:colours/whiteUI thenblack/solidbrushes,nocharacter.

2026-10-04 08:47 — world-population: actualmodel getters+installedvtable queryclosure d234169a4 Linux/Windows+53/53PASS36.39s,direct+boot getters each300k/900k0/query+actualparent each100k/400k0;159722 actualmodelcalls,zero controlledanswers. Native17/8/8B +D0B installedtable intact/all2115 f038bodies unchanged.129CPU/all43Slice routes;actualfield producers/modelresidency/boot/creation remainrequired,no live/Feel. Evidence component-model-shared-suite.log;docs/log/world-population.md.
2026-10-04 09:04 — lead: embedded Settings caller322e066..ea shared4ab7f77dd
Linux/Windows+nativeportable2/2PASS46.70s;201 caller slices/18.35M decoded
text+key bytes/profile/flags/service order0,21.054M combined0/path. Original
slice shadow-frame fault fixed in fixture only; actual decoder/bootstrap
unchanged. Native source37329f supplies installed profile; parser/SystemInit/
Actor providers still required. settings-embedded-bootstrap;no live/Feel.

2026-10-04 09:11 — lead: native Settings array314f9c0 element writer shared
75218e587 Linux/Windows+nativeportable2/2PASS47.79s;120k calls/24k aliases/
100891 unsupported pairs,whole array/token/Reader/order0;21.773M total0/path.
Malformed64-bit extent fixed fixtureonly after original GDB proof. Actual
array orchestration/backends/Actor startup remainsopen. settings-array-element.

2026-10-04 09:03 — world-population: complete9755009af286090 Linux/Windows+55/55PASS37.02s,direct+boot each100k/500k wholeCPU-state-stack-globals-order0;62500creates/50000physics-init/37438responses/12500fail+aliases/20834 scalar mutations. Samepin full45heldtraffic45/0+engine225/0,45captureSHAs retained.130CPU/all43Slice routes,2114 otherf038bodies exact;actual creation/model/physics/boot/frame producers remainmandatory,no live/Feel. Evidence component-creation-shared-suite.log,component-creation-traffic/summary.json;docs/log/world-population.md.

2026-10-04 08:50 — vehicle-runtime: sharedca3d9c112 native seated animation
helpers16e3610/16e36a0 complete;100k startup900k+200k helper1.2M checks0,
9148 command appends/4453 required growth calls. All7 modes6.5M0,5/5CTests
6.69s+full45held traffic22/23/24 port-native45/0+engine225/0,11SHAexact.
46boot routes;1288 prior body hashes retained. Runtime providers/seats/IK/Game
remain open,no Feel. construction/role-helpers/shared;docs/log/vehicle-runtime.md.
2026-10-04 09:26 — lead: native array assignment3150510 shared495938c6c
Linux/Windows+nativeportable2/2PASS47.85s;30k roots/27300 fatal edges/715
resets/1636 appends/475 substitutions,whole Reader/owner/order0;21.954M/
21.953M total0. Boolean dispatch corrected in production; unused reset arg
excluded by actual call contract. Typed backends/Actor remain required.

### 2026-10-04 09:27 — Startup debug CPU closure and explicit vehicle callbacks (engine-ambient)

Published `076a84c88` passes Linux/Windows headcheck and four shared boot tests
in12.41s. The original397-instruction debug closure12f8e0→12f6e0/12f930/12f620
is translated; all9,511 preexisting boot bodies are byte-identical. Original
drain/barrier/wrapper12,000 roots pass442,486 wholeCPU/stack/global/list/task/
TLS/clock/order/handle checks with zero differences:47,462 callbacks,41,573
waits,23,717 releases,6,502 active barriers. Enqueue30,000 retained calls pass
150,000 checks0,covering13,332 appends/16,668 full/416 wraps/24,000 aliases.
Native API/task boundaries are controlled in the oracle; runtime uses actual
registered boot handles. Actual contention and startup worker initialization
remain required. Evidence:`data/scratch/engine-ambient/boot/startup-debug-drain-shared.log`.

`1e90ebfdd` publishes explicit `setCallbackOverride` for only vehicle command
roots162d430/162d380; ordinary providers keep boot-body priority. Each native/
portable fixture passes6,144 API calls/18,432 CPU-stack-object checks0 plus
eight workers/nested dispatch/10 lifetime negatives; vehicle-runtime owns
canonical command-body evidence. Existing callback/startup/stream tests pass.
The full startup has **never returned**. Actual input/posted-message producer,
first clock ordering, window lifecycle and complete3030 domain integration
remain open; `frameStack()` is still gated on successful startup.

2026-10-04 09:25 — world-population: canonicalcycle reset b46a7f4fa Linux/Windows+56/56PASS37.37s;50k/250k wholeCPU-banks-stack-TLS-order0,3.823M actual warm frees,positive pointer/allocator/count/capacity changes,max166calls. Original390/97B intact,production unchanged;onlyallocatorvf50 controlled. Actual bank/TLS/model producers,cold allocator,protectedstartup/live world remainrequired,no Feel. Evidence population-cycle-reset-shared-suite.log;docs/log/world-population.md.
2026-10-04 09:41 — lead: Settings load/parser3154060/3151c30/3153f00 shared
ecadfb9f4 Linux/Windows+nativeportable2/2PASS48.72s;30k roots/13998 native
register restores,partial Reader+ordered calls+results+failure FP control0;
22.164M total0/path. Portable observer corrected only; explicit diagnostic/
unwind/platform/metadata/backing/Actor providers remain required.

2026-10-04 09:40 — vehicle-runtime: shared677019b51 actualMoVE command
composition nine modes10.1M checks0,5/5CTests6.26s,full45held traffic22/23/24
port-native45/0+engine225/0,13sharedSHAexact. Actualunpatched startup/helpers/
bool+float writers produce117672/171428 command appends.48vehicle roots,
explicitoverride only2knownboot roots;actualproviders/seats/IK/Game remainopen.
Evidence construction/commands/shared/verdict.json;docs/log/vehicle-runtime.md.


2026-10-04 09:48 engine-ambient: canonical native file line wrapper4f92a0
published d710b4ddc (Linux/Windows pass). Original wrapper+existing buffered
reader/refill: 54,000 retained roots/486,000 full CPU-stack-file-buffer-data-
device-order checks, zero differences; EOF/errors/CR/LF/NUL/pending writes and
143 aliases covered. All 9,515 prior boot bodies unchanged; five targeted boot
tests pass in13.74s. Device leaves controlled, original readers/UCRT intact.
Installed population schedule loading and successful startup remain required.
Evidence: data/scratch/engine-ambient/boot/file-lines-shared.log.

## 2026-10-04 09:54 — Charge-jump diagnostic now uses the live clock

Host-integration and sole capture owner msm2-harness reproduced the user’s
scene.mkv speed complaint: authored1/30 seconds per60Hz tick advanced simulation
2.000748× real time. Removed that diagnostic override, preserving native tuning
and timing bodies. Published e5ca17fc4 capture phase1-charge-clock-1004 validates
both no-dt replay and no-plugin-script device input: hosted sim/QPC0.999722/
0.999771; airborne3.700677/3.701576 real seconds (old1.852854), both50.000m.
840 controls+1511 native-clock rows have zero errors; both full2s landings pass,
animation712/720/root19.9deg/voice0. Unretimed video1529frames/25.419s matches
capture wall-time. Viewed9-sheet:Trevor charges, jumps above the plaza, lands and
stands twice. Rawcamera6FAIL/matchedMSM2 reference remain; diagnostic,noREADY/
Feel acceptance. Evidence data/recordings/gta/phase1-charge-clock-1004/{scene.mkv,
sheet.png,timing-audit.json}; independent host charge-timing/live-clock-audit.json.
Details docs/log/host-integration.md.

2026-10-04 09:55 — User accepted the normal-speed replacement
`data/recordings/gta/phase1-charge-clock-1004/scene.mp4`, verbatim:
"yes that video looks good". Charge-jump timing complaint closed with measured
native/live-clock evidence above. Camera/reference failures and full charged-jump
SBS/Feel remain open; no additional pacing reconfirmation capture requested.

2026-10-04 09:48 — world-population: schedule7roots e5ca17fc4 Linux/Windows+58/58PASS39.09s,direct+boot each5000/25k wholeCPU-bank-stack-globals-order0;7790groups/2922grows/229129allocs/145402frees/2.356M canonicalhashcalls,max5312. All11prior bodies exact,137CPU routes. Fixture2048-bound/target-name failures corrected,failedlogs retained;required file/CRT/heap/model producers+protectedstartup/liveworld open,noFeel. Evidence population-schedule-checked-suite.log;docs/log/world-population.md.
2026-10-04 09:58 — lead: complete installed Settings→Scene composition
shared8fdff91ac Linux/Windows+nativeportable2/2PASS48.37s;16 full91265B parses
perpath,112B Scene+6354 diagnostic notices+result0. Metadata-derived ActorMax
112640,without installed i30 profile16384. Six public ParserEnv defaults reuse
canonical bodies;actual runtime PE/registry/Actor resource hosting remainsopen.
2026-10-04 10:08 — vehicle-runtime: cachedrole16e7d50 sharedc248ff92a
complete:actualstartup/helpers/commandwriters/getter4.1M checks0,all10modes
14.2M0+5/5CTests7.98s+full45held/225engine0,13SHAexact.100k directgetters
42198 validations/16908 cached/83092 fallbacks,six output aliases;only1 of
1290 DD bodies changed,49vehicle routes. Requirednative providers/seats/IK/
Game remainopen,no Feel. construction/selection/shared/verdict.json.

2026-10-04 10:03 — world-population: schedule→zone+resource parent1cf27ed4f Linux/Windows+62/62PASS44.33s,direct+boot each5000/30k wholeCPU-bank-stack-zone-order0;4182 application/3346 parentchanged zones+indices,actualschedulebank+IEEE/packedwrites. All18prior bodiesexact,139CPU routes;old58 countsretained. Requiredterminalmetadata/context/cleanup/file/heap/model producers+protectedstartup/liveworld open,noFeel. Evidence population-zone-shared-suite.log;docs/log/world-population.md.

2026-10-04 10:22 — world-population: actualfile reader→schedule a98873841 Linux/Windows+64/64PASS47.08s;direct+boot each1000/6000wholeCPU-bank-stack-file-globals-order0,3.14MB/58456device reads/1000EOF+sizequeries,1558actualgroups/585grows. Canonicalreader unpatched+nativeUCRT memcpy,old62 retained. Terminaldevice/file/heap providers+protectedstartup/liveworld required,noFeel. Evidence population-file-shared-suite.log.

2026-10-04 10:19 — lead: Actor Scene copy/place/creation sharedf8719a90b
Linux/Windows+4/4PASS4.70s. Native+portable each180k roots/360k whole-state+
allocation-order checks0;157500 aliases/42799 allocations/6115 failures/12000
retained/24342 type2. Canonical matrix classifier reused; resourceScene+40 and
allocator mandatory. Actual loader/components/Game Actor remainopen,noFeel.
Evidence game-loop/actor-scene;docs/log/lead.md.

2026-10-04 10:20 — lead: shared installed PE data reader0fbda009b
Linux/Windows+Settings nativeportable2/2PASS48.24s; six actualranges/92065B
match plus4badaddress/section rejects. Narrow renderer-reader transfer ACK,
no renderer logic/voxel edits. Portable target source dependency corrected;
actual Settings/runtime registry/Actor stillopen. settings-installed-image.

2026-10-04 10:29 — lead: owned installed Settingsd4bb3fd8c Linux/Windows+
2/2PASS47.16s;91265decodedB/five rebasedtables/28fields/64bootstrap roots0,
16fullScene parses/6354 exactnotice offsets0;metadataActorMax112640. Separate
owned-address observer corrected only. Scalarprefix notfullDDL/resource;
actual registry/Actor hosting stillrequired,noFeel. settings-owned-source.


2026-10-04 10:12 engine-ambient: same-packet native pointer modifiers/buttons/
known-bit coverage published736611831 (Linux/Windows pass). Actual independent
X11 RECORD88 events/528 checks0 after25ms delay, later Shift/Control/middle-button
releases and two moves. Synthetic8/relative1 metadata remains unavailable.
Unavailable higher-XI2 observer removed; restored601562b56 passes88/528 with
identical runtime/header/test blobs. Higher-bit proof, actual input→MSG/first-
clock/lifecycle and full startup remain required. Evidence:
data/scratch/engine-ambient/boot/mouse-packet-restored-shared.log.

2026-10-04 10:37 — world-population: actualguard-selected5906b63 controller f12f3d14b Linux/Windows+66/66PASS45.59s;direct+boot50keach/250kfullCPU-state-order0,12500firstinit/6250resources/2474schedules/2263zones/1923liveheader switches. Original25/588B intact,old64inputs retained;callee terminals controlled,actualguard/platformtime/fullstartup/liveworld remainrequired,noFeel. Logs population-phase-shared-*.
2026-10-04 10:38 — vehicle-runtime: nativegraph initialization16e3310
shared4e5103974 all11modes18.9M checks0,5/5CTests6.28s,FULL45held/225engine0,
13SHAexact. Actual100kinit/600k direct+boot0,66241success/260202appends;
profile/resource/vf118 outputscontrolled,nonlastowneronly.50vehicle roots,
1290prior DD bodiesexact. No live/seats/IK/Game/Feel. Evidence
construction/initialize/shared/verdict.json;docs/log/vehicle-runtime.md.
2026-10-04 10:38 — lead: Actor UID closure+allocation61f1b2a6a Linux/Windows+
5/5PASS4.18s. Nativeportable eachUID160k/460k checks0 incl14284aliases/2565DIV;
storage18000/108000checks0,6000unpatchedUID compositions+old12000required-service
cases. Actual resource/allocator/components/Game Actor stillrequired,noFeel.
Evidence actor-storage-uid;docs/log/lead.md.

2026-10-04 10:44 — lead: actual Actor asset lookup/releaseca50d34f7
Linux/Windows+Actor9/9PASS9.07s; nativeportable each200k roots/880k whole-
state/result/fault/order checks0 incl7095lastowners/7872DIV. No AssetId casts;
loader/residency/last-owner services/components/Game Actor stillrequired.
Evidence actor-resource;docs/log/lead.md.

2026-10-04 10:47 — world-population: canonicalregistry lifetime boot routes7955fb5ad Linux/Windows+6/6PASS3.02s,145CPU/45Slices. Two fullCPU entriesreusephysics actual15k/6308120 each+full45held/225engine0;no copied helperbody. Guardedstartup,actualmanager/pools/lock services andGame/liveworld remainrequired,noFeel. Evidence world-registry-routes-shared-*.

2026-10-04 10:54 — world-population: d90c50 groupedzones3c1b55048 Linux/Windows+68/68PASS46.78s,direct+boot100keach/400kCPU-state0;3031empty/14286aliases/899392negativecenters/1.2Mlarge+.4Msmall flags. Complete542B intact,all20prior bodiesexact,146CPU/45Slices. Actualzone arrays/count/guard/platform/installeddata required,no live/Feel. Logs population-bound-shared-*.
2026-10-04 10:56 — vehicle-runtime: native vehicle mode gate shared429c7d4b0
all12 modes24.4M checks0,5/5 tests6.22s,full45 held/225 engine checks0,
13 source hashes exact. One new151-instruction body;all1291 prior bodies
unchanged. Actual callerTLS/guard path and rawEAX preserved;100k directgate
800k checks0,53056 positive AL,3244 cold guard callbacks. Terminal player,
controller and guard outputs controlled. Vehicle/player production,seats,IK
and Game remain open;no live driving/Feel. construction/gate/shared/verdict.json.
2026-10-04 10:57 — lead: fullasset acquire2961000 shared67c6abab8
Linux/Windows+nativeportable2/2PASS1.05s;each50k/400k state+order0,37729creates/
5386activations/22697loads/5900fails/1767wraps. Realload index argument fixed
(case1native5/port0); original bodies unchanged. Required actual record/name/
loader/placement/components/Game Actor remainopen,noFeel. actor-acquire.

2026-10-04 10:59 — engine-ambient: guarded population-cycle entry7c944d915
Linux/Windows+nativeportable2/2PASS8.36s;each256 actuald8c8c0 entries/192retained/
1539wholeCPU-16KiBStack-wholeImage-clock-continuation checks0,64RDTSC/64cached-time/
256real5906b63 targets. Originalguards unpatched; decoder-only self-decrypted
4-byte RDTSC slot +alternate fault-provider stack corrected. Requiredphysical
clock/controller services remainexplicit; no bootreturn/liveworld.
Evidence protection-corrected-shared.log;docs/log/engine-ambient.md.
2026-10-04 11:08 — lead: native295f800 record creation/name ownership9464b078f
Linux/Windows+nativeportable/Settings4/4PASS48.27s; each100k roots/900k state+
order0,2550aliases/18510notifications/33305deletes. Original parent+name setters
intact; allocator/catalogue/free-slot/insertion services required. Typed resource/
Scene/loader/components/Game Actor stillopen,noFeel. Evidence actor-create.

### 2026-10-04 19:10 — Installed BODY class input for Actor placement

InstalledComponentTypes reads29 real cold ClassInfo declarations from native
static writers (26BODY class names+three inheritance records), with live UID
and parent links. Shared178d0938b Linux/WindowsPASS; new original-parent
29029 whole-record/count/order checks0, prior static native/portable unchanged,
Settings input2/2PASS44.93s. InstalledImage's declared PE zero-tail support fixes
actual cold ClassInfo and SettingsHeap source rejection. Failed source/fixture
logs retained; components/installed-types-*.log. Actual Prius DDL registration,
heap/services and Game Actor creation still required; no playable/Feel claim.

### 2026-10-04 18:18 — Native AnimControllerComponent construction

anim-blend shared0963aee3d Linux/Windows+nativeportable2/2PASS1.24s: each
80000 new roots/258104 whole-record/guard/retained-byte/order checks0. Original
class250380→constructor28cac10→graph-header/RNG leaves intact; six actual
classes→Build/Prius/registry resolve BODY typeeff0c38f8104 times. Old1468568
inputs/checks unchanged. ConstructAnimController and common ResetXorshift128
exposed; static callbacks30..50/raw58 modeled. Actual callable vtables/DDL/
heap/Actor/graph/startup remain required, no wholegraph/Game/Feel claim.
Evidence components/anim-controller-{headcheck,tests}.log.

### 2026-10-04 16:54 — Native component object constructors

anim-blend sharedd3d13e0ee Linux/Windows+nativeportable2/2PASS1.07s:each
250000 original class+d0→object constructor cases/whole-record+guards checks0,
prior1218568 static/registry/allocator checks unchanged. Base/HeroBase share
Construct; HeroCharacter/HeroLocal share ConstructHero; Physics full constructor
and handle leaf ported. StaticTypeDefinition+d0 renamed constructor after source
audit. Actual callable vtables/Actor/cache/time/startup remain required; no Game/
wholegraph/Feel claim. components/object-family-*.log.

### 2026-10-04 16:36 — Component registry with the permanent allocator

anim-blend sharedc41e88212 Linux/Windows+nativeportable2/2PASS1.11s:each
10000 added original five-class→Build→metadata→registry→permanent allocator
chains/110000 checks0;2879 ready,6212 allocation failures,3440 commits/374
rejected/1127 mutating callbacks. Original2af4460/3131670/3131a10 intact;
canonical LinearHeap reused,prior1108568 checks/RNG unchanged. Actual platform
backing/page sizes/scratch/DDL/class bindings/startup remain required,no Game/
Feel claim. components/static-permanent-*.log.

### 2026-10-04 16:17 — Native hero class record producer

anim-blend shared InitializeStaticType preserves full native gate/hash/field/
duplicate/registration writes for Component/HeroBase/HeroCharacter/HeroLocal/
PhysicsComponent. Shared5929e536d Linux/Windows+nativeportable2/2PASS0.86s:each
100k constructors+71428 retained/1028568 checks0 plus10000 full original class→
Build→metadata→registry chains/80000 checks0;actual Component produces baseUID
9090 times. Prior8/8PASS32ab6.27s. Callback bindings/class/DDL/heap/startup remain
required; no Game Actor/Feel. components/static-composed-*.log.

### 2026-10-04 16:01 — Native component type graph and metadata

anim-blend ports full29bfdf0, Prius metadata29baad0 and shared static type/
dependency writers. Actual registration graph, DDL registry/UID and heaps remain
caller-owned; no class/vtable/startup or Game identity fabricated. Shared
190663006 Linux/Windows+12/12PASS: eachnativeportable434536 builder/order +
720002 metadata/string/fault checks0,3000 original registration→Build→CRC/map
chains and8 unchanged regressions70.48s. Native endpoint fault fixed, initial
failed fixtures retained; isolated-RNG e788b799b Linux/Windows+4/4PASS4.32s.
components/{types-final,metadata-complete}-*.log; no wholegraph/Feel claim.

### 2026-10-04 12:25 — Native component registry bootstrap

anim-blend ports full29bfcc0 with required type builder/permanent allocation
and canonical name/hash-map operations. Sharede7e0106a5 Linux/Windows+8/8
PASS75.83s;nativeportable each60k roots/420k whole-state/order checks0,184365
duplicate notices,5000 empty no-write gates,5959 failures and wrapped counts.
Old component/reference/ActorAsset/Settings inputs retained. Actual29bfdf0
metadata/type producer assigned here; no Game Actor/wholegraph/Feel claim.

### 2026-10-04 12:17 — Component registry lookup and references

anim-blend composes ComponentPriusList through original type lookup/map and
last-owner reference teardown. Canonical settings::FindMap reused; actual
class table/factory/vf10 and heap providers required. Shared84a5f104a Linux/
Windows+6/6PASS74.91s;nativeportable each1350980 combined state/result/order/
fault checks0,16667 direct last owners/3141 native DIV faults,prior60196 cases
unchanged. components/reference-tests.log; no Game Actor/wholegraph/Feel claim.

### 2026-10-04 12:07 — Native Actor component list

anim-blend ports ComponentPriusList29bf5a0/29bf720/29bf510 with actual type
lookup, named heap and reference-release services still mandatory. Shared
6d7c3d920 Linux/Windows+9/9PASS14.84s; native+portable each60196 retained
roots/300980 whole-list/entry/heap/result/order checks0,242588 releases and
12459 live allocation rereads. Initial missing StackLimit fixture fault retained;
corrected actual-thread stack bounds leave original parents/probe/CRT intact.
Evidence components/stack-tests.log; no live Actor, wholegraph or Feel claim.

2026-10-04 11:54 — anim-blend: bitmapInit312b720+clothnative gravitytracking
a9d50f6d5 Linux/Windows+9/9PASS24.27s;nativeportable each47275Init roots/17272
actual Init-lifetime chains/10000 backingaliases,435449new/3900501total checks0.
Rig manual header/bitmap writes removed;native joint/world reference setters
compose original bitmap/simulation300frames16058400floats0. Existing3600frame
tasklifetimes321.12M0+Actor/cloth checks pass. Actualbacking/resources/components
remain mandatory,no live/wholegraph/Feel. Evidence bitmap/gravity-*.

2026-10-04 11:40 — anim-blend: completecommon bitmap Set/Clear/Reset/List
762b30602 Linux/Windows+9/9PASS24.45s;nativeportable each3465052 whole-state/
output/result checks0,141500 releases/139508 backward scans/410545415 entries/
325015506 u16 wraps/10000 output aliases. Normal cloth regeneration removes
all6 duplicated bitmap bodies,377 others exact;Actor pool/storage+cloth
creation/lifetime/task/gravity/post-load pass. Actualbacking/Actor integration
remain caller-owned,no live/wholegraph/Feel. Evidence bitmap/complete-*.

2026-10-04 11:25 — anim-blend: shared Actor/cloth bitmap312af80/312b8b0
36c754729 Linux/Windows+9/9PASS16.71s; nativeportable each40004 retained chains/
1549052 whole-header/storage/result checks0,175310 allocated/164954 exhausted/
20000 aliases/80004 guards. Normal cloth relift removes2 duplicate bodies,384
unrelated bodies exact; old creation/lifetime/gravity+Actor pool/storage pass.
Actual bitmap backing/Actor producer remain required,no live/Feel. Evidence
data/scratch/anim-blend/bitmap/{regen-audit.json,headcheck.log,shared-tests.log}.

2026-10-04 11:05 — world-population: actualfile→schedule→zone/resource→bounds1d5a38e9a Linux/Windows+72/72PASS48.79s;fournewmodes1000each/7000wholeCPU-state-order0,1000bounds/941changedgroups each. Originalnative rootsintact/old68inputs retained. Protectedstartup/actualplatformclock/data/heap/model providers+Gameworld remainrequired,noFeel. Logs population-composed-shared-*.
2026-10-04 11:16 — lead: native UID insertion3093650+doubled rehash d28bfa5de
Linux/Windows+4/4PASS3.57s;nativeportable each90k/630k state+order0,57849growth/
40737free/1765DIV/30000retained. Original insert/setup/slot/UCRT intact; heap
provider mandatory. Existingcloth owner resumedfor canonical full312af80 pool;
actual resource/Actor/Game stillopen,noFeel. actor-insert/release-name logs.

2026-10-04 11:24 — vehicle-runtime: group52 shared659255571 all13modes
30.5M checks0,5/5 tests6.32s,full45held/225engine0,14 source hashes exact.
Actual group→clip→pool→residency chain+camera getter reuses4 unchanged boot
bodies;one47-ins body added/all1292 previous DD bodies exact. Direct100k
chains600k0,14787hits/5477parenthits/11695cachewrites. Fixture-owned registry
inputs;actual resource/camera/player/frame providers,seats/IK/Game remainopen,
no live/Feel. construction/groups/shared/verdict.json.

2026-10-04 11:24 — world-population: protectedoriginalcycle→controller93545c9c4 Linux/Windows+76/76PASS70.27s;each256cases/192retained/64RDTSC/64cachedtime/537events,2304direct+2048boot checks0 inclwholeimage. Fixturetagwrite corrected,productionunchanged148CPU/45Slices. Actualclock/data/heap/model producers+bootreturn/liveGame open,noFeel. Evidence population-guard-corrected-shared-*.
2026-10-04 11:25 — lead: catalogue/name+creation composition46113ce92
Linux/Windows+6/6PASS5.22s;nativeportable name120k/480k0 each incl2334DIV;
creation200k/1.8M0 each (old100k+100k unpatched catalogue/copy/UID). Native
resource placement/component/ref services stillrequired before Game Actor;
located38modelpath/40Scene,not synthesized. No live/Feel. actor-names logs.

2026-10-04 11:31 — world-population: originalzonecontroller1a6db12 9baed1a83 Linux/Windows+78/78PASS70.28s;two50k directmodes/250kCPU-state-order0,12500init/6250group/5755actualbounds changes. Original14+511B intact,149CPU/45Slices route;canonicalpost-guard continuationAPI pending. Actualguard/PEB/heap/hash/data/startup+Game open,noFeel. Logs population-zone-phase-shared-*.

2026-10-04 11:42 — world-population: canonicalzone continuationdce8bec85 Linux/Windows+80/80PASS78.96s;twoactualboot50k/250003 fullCPU-state-order0 each incl3 invalidframes. Old78 modes/counts retained,normalCALLalignment8 unchanged. Actuald90a30guard/PEB/hash/heap/data/bootreturn+Gameworld open,noFeel. Logs population-zone-boot-shared-*.

2026-10-04 11:53 — world-population: actualzonearrays e46f838a4 Linux/Windows+82/82PASS69.87s;native+direct/boot each50k/250k(+3boot)state-order0,23810alloc/constructors/21400frees/5755boundchanges. All5 rootsintact/old80inputs retained. Actualguard/PEB/metadata/heap/data/bootreturn+Gameworld open,noFeel. Logs population-zone-arrays-anchored-shared-*.

2026-10-04 11:59 — world-population: actualtype1 zonehash8e266226f Linux/Windows+84/84PASS71.76s;each50k/250k(+3boot)state-order0,25khashes/23810constructors/5755boundchanges. All8rootsintact/old82inputs retained. Registryupdatesedd1d7a82 existingrouting6/6PASS3.15s,151CPU/45Slices. Actualguard/PEB/metadata/heap/data/bootreturn+Gameworld open,noFeel. Logs population-zone-hash-shared-* andworld-registry-update-routes-shared-*.

2026-10-04 15:56 — world-population: canonical source/registry six world routes7c1996b4f Linux/Windows+6/6 existing routing regressionsPASS2.88s,157CPU/45Slices;physics5b5bef74534checks+45held/225engine0/45SHA reused,no bodycopy/newwholeframe claim. Protectedzone entry58functions remains partial:ebe266aab oldcycle2PASS/newzone nativeGS60 failure10.48s;exactepoch/source audits identify requiredPEB/thread-context/ntdll query/guestFLAGS. Actualruntime producers/fullboot/Gameworld stillrequired,noFeel. Logs world-registry-source-routes-shared-*;docs/log/world-population.md.

2026-10-04 16:19 — world-population: exact CMP53df036/PUSHFQ59629f9 primitive37925a9b0 Linux/Windows+selected86/86PASS65.50s(old84+newflags2;wholezone2 knownfailed excluded). Nativeportable each100k originalinstructionpairs/300k fullCPU-stack-flags0;requiredguestinitialstate,no enginehostflags/defaultTF. All31oldguard bodies exact. Canonicalrecord2world routesb2703fa78 Linux/Windows+6/6existingroutingPASS2.86s,159CPU/45Slices;physicsdd4938+45held/225engine0/45SHA proof reused,no bodycopy/newwholeframe claim. Wholezone latestnativeGS60 failure remainsopen;actualPEB/threadContext/NT query/entryFLAGS/boot/Game producers mandatory. Logs population-zone-flags-shared-* andworld-registry-record-routes-shared-*;docs/log/world-population.md.

2026-10-04 17:38 — world-population: canonical zone guard f4d0fc90b Linux/Windows+88/88PASS74.36s;eachnativeportable256 originalentries/192retained/1797 fullCPU-stack-wholeimage-clocks-importorder0,128RDTSC/256actualtargets. All31cyclebodies exact. Actualguard→controller/hash/arrays/bounds eda590901 new2+old88+routing6PASS;direct/boot256cases each128hash/122constructors/59changedbounds,2560+2304 whole-state/order0. MandatoryPEB/guestFLAGS providers added,actualruntime/fullboot/Game remainsopen. Singleton2routes6d1665475 Linux/Windows+sixroutingPASS2.83s,164CPU/45Slices;physics40/full45+19lives+changed2 proof reused,no bodycopy/newwholeframe claim. Logs population-zone-{decoder,composed}-shared-* andworld-registry-singleton-routes-shared-*;docs/log/world-population.md.

2026-10-04 18:15 — world-population: actualAAregistratione3ded8ff1 Linux/Windows+new2/old90/routing6PASS;each256wholeTLS/local/global/arena0,300heapvf8/128nodes,2816direct+2560boot fullstate-order0. ActualCRTaa2f70→aa3b40→protectedzone b4a0ec3bf Linux/Windows+new2PASS9.90s/old92PASS101.99s/routing6PASS2.90s;each512cold-warm constructor fullCPU0+256wholeimage/TLS/1MiBarena0/1152heapvf8/6912roles,3328direct+3072boot state-order0. Originalmetadata/AA/guard/controller/hash/arrays/bounds intact;descriptor/hash/globalheaders now actualinitializer writes in newmode. Thread/localheader/heap/PEB/kernel/clock/guestFLAGS/fullboot/Game providers remainrequired,no runtime snapshot orFeel claim. Logs population-zone-{registration-fixed,metadata}-shared-*;docs/log/world-population.md.

2026-10-04 18:28 — world-population: NULL-cache actualCRT→globalregistratione91a335e1 Linux/Windows+new2PASS13.92s/old94PASS130.60s/routing6PASS2.89s;each512cold-warm fullCPU0+256wholeimage/TLS/1MiBarena0/960heapvf8/6912roles,3328direct+3072boot state-order0. InstalledrawTLS7d0/7d8 authored0,allocator/threadstartup stillrequired. Fourwave/passenger worldroutesd83e252a2 Linux/Windows+sixPASS2.88s,168CPU/49Slice/all164prior exact;peer67df96k/3.648M0 each sourceproof reused,no newwholeframe claim. Deliveryaudit:GameBoot onlymapsdata/timers,worldframe stilloracle-only;actualbootreturn/TEB/heap/input→firstpopulationframe andGame NPCs is nextplayablegate,not moreleaf families. Logs population-zone-metadata-global-shared-*,world-explosion-routes-shared-*;docs/log/world-population.md.


2026-10-04 11:40 — vehicle-runtime: cinematic getter53 shared5fdeab802
all14modes36.6M0,5/5 tests6.31s,full45held/225engine0,14 source hashes exact.
Native15f0a0 reads camCinematicDirector,not input controller;labels corrected
and narrow owner transfers acknowledged. Only2 native instructions added,all
1293 previous DD bodies exact. Actual camera/player/profile/frame providers,
seats/IK/Game remainopen,no live/Feel. cinematic-getter/shared/verdict.json.

2026-10-04 12:01 — vehicle-runtime: native cinematic query54 sharede195f8412
all15modes43.5M checks0,5/5 tests6.19s,full45held/225engine0,14 source hashes
exact. Actual query/getters/group/clip/pool chain preserves native class
identities and raw returns;4903 positives/79558 type calls/13366 activity calls/
2292 callback index changes/407 cold guards. Two test-only coverage faults
retained with corrections;native/port code unchanged. Actual camera/player/
resource/frame providers,seats/IK/Game remainopen,no live/Feel.
Evidence construction/cinematic-query/shared/verdict.json.

2026-10-04 15:58 — vehicle-runtime: canonical helper dispatch60/personality
shared4ee020c3eb4b937019b34f216357f0a75bf7efd9 COMPLETE:17 modes59.7M checks0,
5/5 tests6.28s,full45 held/225 engine0,16 source hashes exact. Resume retained
completed mode/tests and restarted only interrupted held replay; partial logs/
captures and9bc e8de40 failure retained. Seven canonical export aliases/five
bindings/fixture routing change no1295 helper bodies. Original personality
getter1b38870 atstartup/cachedrole/gate/direct,zero controlledgetter answers.
Actual native metadata/player/frame/vehicle providers,seats/IK/Game remain
required;no live driving/Feel. Evidence construction/personality/shared/verdict.json.


2026-10-04 11:46 — engine-ambient: actual protected clock sources4d2c990c4
Linux/Windows+5/5PASS11.50s. Shared writer native20k/15kretained/80002wholeELF-
page-call/write-order0,178633observedstores/6211TZ/3801DST; cold sentinels retained.
Actual64 wall/raw/mono brackets+64worker waits+1024physicalRDTSC/1670checks0,
138UIcalls; cache changes only on explicit refresh. Oldguard1539 each+conversion
1M0 unchanged. Runtime refresh scheduling/zone PEB/first input/window lifecycle
and boot return stillrequired; no liveworld/Feel. protection-time-shared.log.
2026-10-04 15:50 — lead: Actor asset reference/lifetime nativeportable
each150k/600k0 saved65f2c0ee6 Linux/Windows+4/4PASS2.13s before shutdown.
Complete reference→original acquire/UID/release ece517006 Linux/Windows
+2/2PASS1.16s,each20k/160k0,2284lastowners/2858stale/doubleDestroy.
Required bundle/type/heap/loader providers remain;no liveGame/Feel.
Evidence actor-references/{checks.log,composition/checks.log}.

2026-10-04 12:23 — lead: installed AssetManager settings source/defaults
shared67815c319 Linux/Windows+4/4PASS48.01s. Nativeportable each60k/300k0
+16 full91265B parses/6266 notices0;actual Actor.MaxCount3072 from nested
metadata distinct Scene.ActorMax112640. Original parser/registry/enum bodies
intact;actual metadata/heap/startup/Game hosting required,no live/Feel.
Evidence asset-settings/source-linked;docs/log/lead.md.

2026-10-04 11:59 — lead: resource storage2960ce0 +Actor manager28a7220
sharedee527b2c5 Linux/Windows+6/6PASS6.70s. Nativeportable each50k/320k
whole-manager/default/records/backing/result/order0;original parents+UID+bitmap
constructors intact. Actual capacity/heap/registry/loader/components/startup
required before Game Actor;no live/Feel. Logs actor-manager/{headcheck,checks}.log.

2026-10-04 11:42 — lead: ActorAsset8a1045de1 Linux/Windows+2/2PASS1.88s;
nativeportable each80k/880k state/order0+160k nativeDAT1queries+actual Peter/
Miles8placements/64checks0. Initialfixture NULLrefs unload correctedviaactual
constructor,productionunchanged. Threeinstalledreader regressionsPASS4fba.
Actualcomponent/ref/heap providers+manager/loader/Game Actor remainrequired;
no live/Feel. Evidence actor-assets/constructed;docs/log/lead.md.

2026-10-04 15:54 — engine-ambient: cached input tick a42322d2d Linux/Windows+
1/1PASS3.31s,2824 actual clock/cache/counter checks0. Readonly original SDK cold
Enter→firstMSG1692reads/12physical/5188field checks0,SDK/RECORDrc0; internal tick
read bracketed only,observed adjustments never constants. MouseEnter retention
6d1ebfffa shared88prior+8crossings/576 independent checks0;10synthetic+1relative
remain unavailable. Input/lifecycle/runtime refresh/boot return stillrequired;
no gameplay/Feel. Logs input-cache-shared,enter-metadata-shared,clock-anchor-audit.

2026-10-04 16:14 — lead: permanent Actor allocator/commit3131670/3131a10,
shared7eb99b731 Linux/Windows+4/4PASS3.42s. Eachnativeportable192k retained
operations/1.344M state/order/fault0 +20k original manager→permanent allocator
constructors/180k0; prior50k inputs/320k0 unchanged. Actual backing/platform
commit/heap startup/class/Actor/Game still required; no live/Feel.
Evidence linear-heap/composition;docs/log/lead.md.

2026-10-04 16:26 — lead: complete permanent heap Init/Destroy3131ab0/3131960,
shareda245b64dd Linux/Windows+4/4PASS3.99s; nativeportable each80k lifecycle/
640k state/order/fault0 with original parents+20k native startup argument tuples.
Prior120k allocator and70k manager/storage cases unchanged. Actual platform
backing/multiheap settings/context/Actor/Game remain required; no live/Feel.
Evidence linear-heap/lifecycle;docs/log/lead.md.

2026-10-04 16:38 — physics-runtime bank initialization order dcc2bef9d:
Linux/Windows+two changed checksPASS2.21s,each2000 retained roots/3000
lock callbacks/78000 whole CPU-stack-TLS-state-order checks0. Earlier
26d694ea1 all40+45held/225engine0/45SHAexact retained separately; runtime
producer173 instructions unchanged. Actual allocator/backing/resource/
startup/Game required;no live/Feel. registry-bank-lock-order-shared.

2026-10-04 17:06 — physics-runtime simulator canonical vehicle query
fc97bf4af Linux/Windows,14 chained ragdoll calls+all19 Euphoria lives
6644/6644PASS,translation/game/carried0,recordings unchanged. Partial
13662f0 removed;602 survivor bodies exact,six native LOCK increments
corrected by published lifter/shared SIMD. Only replay consumers bind
vehicle; runtime fullCPU service remains required. Actual heap/world/
NPC state/Game providers pending,no live/Feel. simulator-canonical-vehicle.

2026-10-04 17:20 — physics-runtime singleton native initialization
9a74fd4cf Linux/Windows+two new checksPASS1.49s; each8000 retained roots/
8000 actual allocation calls/320000 whole CPU-stack-TLS-state-order0.
Original parents/CRT intact,47 instructions/all26 prior helpers exact;
backing inputs controlled,actual heap/resource/startup/Game required.
Earlier40/full45+19lives retained separately. registry-startup-singletons.

2026-10-04 18:10 — physics-runtime explosion-wave queue producer

Shared678e45b54 new2+existing entity/update4PASS. Eachnativeportable
48,000 retained calls/1,824,000 wholeCPU-stack-TLS-state-order checks0;
16,380 queued pairs/276 damage events/all8 service branches positive.
Original322 source instructions and canonical queries intact; damage/event/
reference services controlled. First fixture RSP0 and coverage-correlation
failures retained. Existing19-life/14-rag proof reused, no Game/Feel claim.
Evidence scratch/physics-runtime/explosion-wave-coverage/complete.json.

2026-10-04 18:17 — physics-runtime native passenger queue production

Shared67df6712a new2+completion2PASS: each96,000 retained roots/3,648,000
wholeCPU-stack-TLS-state-order comparisons0,75,122 queued pairs and147,056
actual CPed instance reads. Original4 producers/passenger/getter queries
intact; vehicle-policy/damage/event/reference services controlled.529 source
instructions; existing getter body reused without copy. Native NULL-model
fixture failure retained. Actual initialization/resources/Game remain required.
Evidence scratch/physics-runtime/explosion-wave-vehicle/complete.json.



2026-10-04 16:35 — vehicle-runtime: canonical model lookup13662f0 and
predicatesde87f0/df5670 publishedfdebee66b, shared37925a9b Linux/Windows+
5/5PASS5.85s. New100k original roots/6.8M wholeCPU/stack/metadata0; all18
modes66.5M0,full45held/225engine0,31SHAexact. Three matchingpartial copies
retired; actualmetadata/vehicle/frame creators and seats/IK/Game required.
Samepin16physics routes46270 calls/140716native0;original-recorded6206
failures remain separate.
Evidence construction/model-predicates/shared; no live driving/Feel.

### 2026-10-04 16:42 engine-ambient — checked process/thread CPU boundaries

Published720d6ccaa ordinary thread/context imports: original KernelBase100k/
1,200,005 state/buffer/order/import/lifetime checks0; SDK60/74,3950;3/3PASS0.41s.
Publishedf493f3b8e class31 query/named export: nativeportable each100k/600,012
image/buffer/order/register/lifetime0,39,561 server/4947 close calls;SDK120/27050;
3/3PASS1.49s, Linux/Windows.9517 original boot CPU bodies unchanged. Actual NT
thread/debug-object state, PEB and posted/lifecycle providers remain required;
full startup has never returned. Evidence scratch/engine-ambient/boot/{thread-
context,process-debug}-shared.log, ordinary SDK captures under probe/.

2026-10-04 16:58 — vehicle-runtime: native seatdescriptor e8de40/tails and
e89bb0/16d3980 predicates publisheddf873512e, shared22dcc3ee Linux/Windows
+5/5PASS5.91s. Nativeportable each100k/6.8M fullCPU/stack/state0,old18modes
66.5M0; shared19modes73.3M0+full45held/225engine0,38SHAexact. Tenpartial
copies retired,existing133ced0 reused. Actualvehicle/seatplacement/IK/Game
providers open;34 frozenplayer-task routes stillrunning,no live/Feel.
Evidence construction/task-queries/shared;docs/log/vehicle-runtime.md.

2026-10-04 16:42 — lead: native DDL configure312cb60→312d3b0 reuses existing
InitializeHeap null-memory path, no duplicate port/API. Shared70b42dba8 Linux/
Windows+settings2/2PASS45.52s; nativeportable each20k/140k whole-state/order0,
prior complete settings/RNG retained. Actual OS/backend/context/startup/Game
providers stillrequired; no live/Feel. Logs heap-configure;docs/log/lead.md.

2026-10-04 17:06 — lead: page reserve/commit/decommit/release wrappers3134*
share canonical heap unit. Shared2712a7266 Linux/Windows+2/2PASS1.06s; native/
portable each100k direct+2k original heap→platform→OS chains/816k whole-state/
result/import/order checks0; prior200k roots unchanged. Actual OS services and
diagnostics required; renderer backing positive separately, runtime binding
next. No live Actor/Feel. Evidence linear-heap/pages;docs/log/lead.md.

2026-10-04 17:10 — engine-ambient: native X11 mouse send/event CPU stages
published865e68d9b/66afcb14f Linux/Windows+5/5PASS0.10s. Each native/portable
100k intact send/400013 checks0 and100k original Enter/Motion/Button→map/send/
converter/800005 whole-input-thread-window-clock-order checks0. Clock1M0 retained.
Actual cached tick/root/window/thread/cursor/hardware services required; no MSG
synthesis or successful startup claim. Evidence boot/mouse-events-shared.log.

2026-10-04 17:31 — lead: Msm2Memory binds checked guest3134*/LinearHeap calls
to sole PlatformMemory backing. Shared7b83d6145 Linux/Windows+2/2PASS2.42s:
64 original/runtime full heap chains/7,039,447 field-offset-payload/error0,
7,008,256 physical bytes, base-only normalization. OS/query/diagnostic and
thread paths checked; actual configured manager/Actor/Game still pending.
Dodge canonical Component prefix shared175f8f0fb dodge_binding8,072,266/0.
Evidence physical-memory,dodge-component;docs/log/lead.md.

2026-10-04 17:38 — engine-ambient: mouse hardware wrapper/request7A
6db4979bb Linux/Windows+7/7PASS0.12s; each native/portable100k roots/500011
state-packet-order-status0. Server allocator47be68bb4 each100k/4000040; live
key-state6d1665475 each800k/800001 whole table+guard0,4/4PASS0.14s. Original
parents intact; actual heap/desktop/thread/server/queue/input lifecycle still
required. Startup has not returned. Evidence boot/{mouse-hardware,hardware-
message,hardware-keys}-shared.log; packet metadata retention renderer-owned.

2026-10-04 17:40 — lead: MemoryBudget30f7cc0 reuses canonicalNameHash and
shared RelativeData3098730. Shared785fdbc57 Linux/Windows+4/4PASS1.78s; each
nativeportable100k whole-table/300k0 +100k raw references0, original helpers
intact. Actual initialized MemoryConfig/profile producer and configured
manager/Actor/Game remain open. Evidence heap-budget;docs/log/lead.md.

2026-10-04 18:00 — vehicle-runtime: canonical mode16d3750+speed e2c940
source66f9d8e7f merged2eb06bbd0;shared20modes80.3M0+fiveCTests5.99s,
full45held/225engine0,38sourceSHA exact. Two partialparent copies retire;
original CDtask-list helper reused. Samepin34player routes continue; previous
seat3 AApre uncovered16d391f failure retained until recordedproof completes.
Actual vehicle/player/profile/frame providers,seats/IK/Game remain required.
Evidence construction/mode-query/shared; no live driving/Feel.

2026-10-04 18:05 — lead: complete configured312c7b0/bookkeeping312d3b0 heap
parents reuse canonical field writes and MemoryBudget. Shared ed4c5e743
Linux/Windows+new nativeportable and old settings4/4PASS48.00s;each100k roots/
600k whole-state/order0,19958 pool calls. Original parents intact; required
backend/bookkeeping/pool/profile services controlled. Actual multiheap startup,
registered Actor/Game providers remain open,no live/Feel. Logs configured-heap.

2026-10-04 18:07 — vehicle-runtime: mode66 same2eb06bbd0 all34player task
routes23550calls/88704native0, recording/memory/snapshotSHA exact,exit0.
Previous45uncovered16d391f/90AApre differences repaired. Original-recorded
75724checks/3304failures remain unchanged; no full driving/Feel.
Evidence construction/mode-query/recorded-shared/verdict.json.

2026-10-04 18:18 — lead: complete backing312bfa0/312c3e0→3133e00/platform
binds Msm2Memory mode1. Shared6929c9387 Linux/Windows+6/6PASS5.17s;nativeportable
each160k/960k state/order0,5599DIV/33029rollback. Real64 original/runtime TLSF
chains10560 heap/offset/size/payload0,1.56M bytes/704 reuse frees;prior physical
and linear inputs unchanged. Actual profile/pool/type/Actor/Game startup open,
no live/Feel. Evidence game-loop/heap-backing;docs/log/lead.md.

2026-10-04 18:16 — engine-ambient native input server CPU: published original
queue/key-writers/finder composition b2e06c85d nativeportable each100k/600001
whole arena/globals/order0,10/10PASS2.41s; previous100k parent inputs retained.
First lock-gate failure preserved then corrected. Canonical fresh counter
5b065f305 each20k/80000state/order0, old cached writer80002 retained;actual
UI/cache/physical clocks3018/0,5/5PASS5.63s. Linux/Windows PASS. Required live
desktop/window/thread/raw/hook/heap/dequeue remains; no posted-input/boot-return.
Evidence scratch/engine-ambient/boot/hardware-window/server-clock-shared logs.

2026-10-04 18:18 — vehicle-runtime: profile/player3 published86e52ae66,
21modes88.7M0+fiveCTests5.97s/full45held225engine0/40sourceSHA exact.
Nativeportable each120k/8.4M0 original speed/player/profile parent queries,
13partials retired. Samepin34player+16physics continue, knownoriginal-record
3304/6206 gaps separate. Actual providers/seats/IK/Game stillrequired.
Evidence construction/profile-queries/shared; no live driving/Feel.

2026-10-04 18:39 — engine-ambient: no playable change. Existing constructor
failure input+150 versus native+50 repaired7e0106e40→8bac3bf3e; changed native/
portable2/2PASS0.17s,40000 retained roots/160001 whole-state-order checks0 each,
failed logs retained. One full-boot run on5090 with actual OS100ns Counter instead
of zero still exits134 after11.5s at required posted-message source boot.cpp335.
Window worker1f43400 reaches WaitMessage; startup has never returned. Lead/world
received exact pinned command+next required bridge; further helper expansion
paused for delivery coordination. Evidence scratch/engine-ambient/boot/
delivery-boot.{json,log},hardware-creation-shared.log;docs/log/engine-ambient.md.

2026-10-04 19:01 — physics-runtime: permanent Actor allocator binding
f7af18453→23bf19d27 Linux/Windows+shared memory1/1PASS0.43s. Exact first
2af3fa0 InitAllocator tuple and canonical2af4460 allocation use real OS backing;
2 original-parent chains114056 state/offset/payload checks0. Prior64 linear
7039447 and64 TLSF10560 checks retained. No captured manager/default capacity.
Lead received API for ActorPool/ActorAsset storage; actual manager/Actor/Game
integration remains required, no live/Feel. permanent-runtime/complete.json.


## 2026-10-04 19:13 (character-audio) Actual Actor heap settings input

Lead delivery transfer removes missing authored settings input for configured
Actor heap312c7b0/MemoryBudget30f7cc0. Native lifecycle/array parents:90k roots,
520000 whole-state/order checks0 each ordinary/portable. Complete installed91265B
parser:16 profile/mode variants,208 state/order/budget checks0,368 actual Limits
rows/6016 exact notices/96 nonzero native budget comparisons each implementation.
SettingsSource owns enum/bitmask/fixed/dynamic tables and opaque0x108-byte callback prefix.
Heap/context/DDL services remain required; lead runtime consumer and physical
reallocation backend integration remain open. No live Actor or playable claim.
Details docs/log/character-audio.md; allocator-settings-*.log. Shared batch pending.

2026-10-04 19:15 — physics-runtime: actual Limits parser dependency
ReallocateHeap312d1a0 publishedc757bfe22 Linux/Windows+settings2/2PASS48.91s.
Nativeportable each23072 new roots/115744 state-payload-order checks0,
128 retained TLSF chains; prior settings inputs/RNG unchanged. Canonical
heap helpers reused, required backend/pool/lock services controlled. Vehicle/
audio received API for live SettingsHeap/30c1450; Actor/Game integration still
required, no live/Feel. heap-reallocate/complete.json.


2026-10-04 19:18 — character-audio authored Actor heap input published8fd5922fc.
Linux/Windows+relevant8/8PASS25.68s: four new native/portable defaults/source
checks and four retained settings/asset checks. Actual authored configuration
and native budget lookup composition are positive; lead runtime consumer still
must initialize real heap/Actor. No playable/Feel claim. Shared log
 data/scratch/character-audio/allocator-settings-shared.log.

2026-10-04 19:55 — anim-blend: actual BODY/Settings DDL registry input now
shares one installed metadata owner. Source CRT leaves select71 requested
types+struct dependencies; full headers/tables/strings/enums/masks2248/0,
936 original field and213 actual registry queries0,29 intact component Prius
parents. efff2f72d Linux/Windows+changed-reader5/5PASS48.78s; original Settings
generators retained,16 authored allocator parses208/0 each. Raw callbacks and
annotations remain required checked-provider identities. No live Actor or
playable change; lead's actual startup/heap/component binding is next. Evidence
components/ddl-source-complete logs;docs/log/anim-blend.md.

2026-10-04 19:56 — engine-ambient: reached boot packet bridge provenance is
published714988a3d Linux/Windows+actualX11check1/1PASS3.16s;2property+4lifecycle
RECORD packets exact, old96pointer/576checks0 retained. Same actual fullboot
now identifies XdndAware/_NET_WM_ICON then Expose, still exits134/noMSG orreturn.
Expose CPU parent892e6ac7e nativeportable each20k/100001 state/order0;related
4/4PASS0.15s. World live driver/server records and actual context/surface/redraw
providers remain required. No playable change. Evidence boot/delivery-property-
source.{json,log},window-expose-shared.log;docs/log/engine-ambient.md.


2026-10-04 21:40 — world-population: reached first-Expose object/session/class
providers published1588bf62a/3c6be2d39/ec1b669d2. Native+portable changed checks
2/2 each PASS; whole-arena/order outputs0, original parents intact. Retained
object/session inputs and12 actual ops/7 type definitions245ef9c5a each112283
checks0. Runtime heap/name/atom/Desktop/FD/security/window providers remain
required. Lead assigned Desktop/token to existing owners; Ambient retains
kernel+boot hook integration. Same fullboot has not returned and no playable
change is claimed. Evidence input-{objects,session,classes,bootstrap-types}-shared
logs; docs/log/world-population.md21:40. Atom/NLS19c8aa55d native+portable
new2PASS0.42s/retained6PASS3.26s;153494 checks0 each,16 original parents
intact,actual installed2694B case-map bytes exact. Runtime boot binding open.

2026-10-04 22:43 — world-population: actual process release reached3e870;
getter/destructor+ACKed handle/ID helpers published6c6138171 Linux/Windows.
Native+portable new2 PASS0.11s, each8000/32028 whole-state/order/fault checks0,
4000 destructions,12 original parents intact. Retained kernel/cleanup4 PASS0.17s.
Canonical object release and actual ID bank reused; signal/fsync providers
remain required. API returned Ambient for same real process-release probe;
no boot-return/live-frame/playable claim. input-process-lifetime-shared logs.

2026-10-04 22:54 — world-population: same actual process release advanced
through3e870/3f5d0/31a70 to required HandleTable31680. Narrow destructor
publishedf056ee5d9 Linux/Windows; new2 PASS0.28s, each16000 process/table roots
and88042 state/order/fault checks0,16 original parents intact,9178 close calls.
Original allocator→canonical release chain retained; old8000 inputs unchanged.
Retained4 PASS0.18s. Actual nonempty close virtual remains required; same real
release confirming probe Ambient-owned. No boot-return/live-frame/playable
claim. input-handle-table-shared logs.


2026-10-04 23:21 — world-population: actual session1 namespace preflight reaches
req28500; request/open/name/root APIs published51221b324 Linux/Windows, new2
PASS1.03s each24k roots/240057 state/output/order/fault checks0;16 original
parents intact,3041 handles/7269 chains/4000 cold stops. Directory metadata
appended; prior12 schemas exact. Retained object/Desktop4 PASS3.42s. Required
actualroot27f80/ops70 remain explicit; API returned Ambient for SAME preflight.
Full startup and create_named_object provider are next observed dependencies,
not seeded Sessions/1 records. No boot-return/live-frame/playable claim.
Evidence input-directory-shared logs; docs/log/world-population.md23:21.


2026-10-04 23:46 — world-population: real process32/thread36/current/requestf4
on6cc97c15c reaches mandatory directory-root startup27f80. Complete original
27f80/27b10/3db40 orchestration plus22 live type schemas and42 UTF16 policy names
publisheda1ccefc1c; finalcold registry link/guard6e8bda3a0 Linux/Windows+new2
PASS0.48s, each3600 roots/29211 state/type/order/fault checks0,600 fulloriginal
startup roots/5829 namespace allocations/214 existing/1173 failureinputs.
Six originalparents intact; old13 ops/8 descriptors preserved with live aliases,
not copied counters. Related names/directory/atoms6 PASS2.76s. Root and typesDir
writes retain originalorder; required device/session/link/mapping/atom services
are controlled only in the proof. Ambient must supply actualload_intl_file7e700
FD before the same startup; no partial Sessions tree/root or header seed.
Current namespace/firstExpose/fullboot/live frame/playable session remain open.
Evidence input-directory-{startup,storage}-shared logs and runtime-handoff JSON;
docs/log/world-population.md23:46.


2026-10-05 00:04 — world-population: reached NLS file producer now reuses one
publicreadInputCaseMap, preserving three headers→allocation→live pointer write
before payloadread/fatal; existing byte constructor delegates, actual decoded
words retain indexvalidation. Published77a937463 Linux/Windows+changed2 PASS0.59s,
each153576 checks0,eleven complete original NLS parser cases/80 new order/fault
checks; prior atom600/5000/65536 inputs and16 original bodies unchanged. Actual
2694B map exact, no hash/atom edits. Ambient duplicate parser hunks dropped;
full1067B opener/path/FD parent remains theirs1516122cc, separate proof pending.
Next same real7e700→27f80 startup must name first required child. Fullboot/live
frame/playable session remain open; input-case-map-shared logs.


## 2026-10-04 20:08 — physics-runtime: actual Actor settings host

Lead's required four-container settings consumer now has Msm2SettingsHost over
installed pages/cold DDL/data-exe profile plus actual Msm2Memory, OS recursive
locks/thread and checked TLSF heap. Published486b4a353 shared original1/1PASS
0.36s: intact installed decoder→Bootstrap→InitSystem→parser/defaults/arrays/
CRC/native heap vs independent real arenas;201 whole-state/string/budget checks,
93671 bytes and33 strings0,24 Limits/6 nonzero budgets/404 notices exact.
Only owned pointer bases/contexts normalized. Scope teardown succeeds. Removes
the runtime settings-service gap; lead still owns actual Actor/Game creation.
No playable/Feel promotion. Evidence data/scratch/physics-runtime/settings-host/
original/startup.log and startup-result.json; no own jobs/locks remain.


2026-10-04 20:50 — engine-ambient required boot input providers: actual X11
context/visual296131384 Linux/Windows+6/6PASS3.33s,128 native cycles/1047checks0.
Canonical process/thread/ID ce5d12ef6 each4000 process/1575 process→thread+old8000
roots/64004 whole-state-order0,changed2/2PASS0.23s;thread prior6/6positive.
Failed signature/fixture-size guards retained. World actual class/Desktop/shared
owner resumed; kernel token/fd/sync and live record/redraw binding still required.
No playable change or fullboot return. Evidence boot/{window-context,input-thread,
input-process}-shared.log;docs/log/engine-ambient.md.


2026-10-04 21:00 — physics-runtime: reached DynamicHeap small-pool dependency
published5f3a1709f. Native+portable2/2PASS2.25s;each378611 tracked original
calls/663383 whole-header/backing/order/return checks0 across64 pool lifecycles
and256 free-list chains. Twelve original pool/slab/free-list roots and native
page parents intact; onlyOS storage responses controlled,actual thread IDs.
Canonical pool.h/settings/pool.cpp reuse checked page allocation/release and
preserve invalid-release count/full-empty slab/owned-borrowed teardown writes.
Removes absent pool routines from required Actor-startup path; real DynamicHeap
binding vehicle-owned, actual Actor resource/Create/Place lead-owned. No
live/physics/Feel promotion. Evidence data/scratch/physics-runtime/pool/pool.log.

## 2026-10-04 21:16 — Phase 1 fresh comparison remains failing (host-integration)

The full872-row Fall→Swing→landing host retains its upright5.267s tail; fresh
comparison fails camera169 and velocity/energy186, with different recorded
attach points. No geometry split or runtime fix claimed. Camera query logging
390422aeb is published after initial linking failure: Linux/WindowsPASS,shared
camera_activate_oracle+ground_host2/2,48 observer cases624 exact checks0.
Installed presentation source shows NVAPI remaps native frame IDs before vkd3d;
explicit native/device/worker/compositor/image joins remain required. Harness
owns numbered-image proof and next changed capture; no new video/READY.
Evidence docs/log/host-integration.md21:16 and scratch/host-integration/camera.


2026-10-04 21:19 — physics-runtime delivery prerequisite: Actor manager
lifecycle original proofa0660589f Linux/Windows +native/portable2/2PASS1.19s.
Each30000 complete original roots/180009 reported state-payload-order checks0;
50136 Cancel/Remove each,9000 heap-release boundaries and nine original
manager/UID/bitmap bodies intact, actual UCRT. Full manager/records/backing and
callback mutations/aliases compared. Required Cancel/Remove/free responses
controlled only in proof. Lead real Actor resource manager consumer can now
use the checked lifecycle API; actual creation/live Game remains next gate.
No physics/Feel promotion. Evidence actor-manager-lifecycle/lifecycle.log.


2026-10-04 21:42 — host-integration Phase1 camera failure now has actualquery
evidence: d5d/corefd12d changed872-row host records440queries; first solid
compression168 is4.479→2.139m. Four actual167..170 queries replay bitwise12/0
against unchanged cached collision; wall-light prop is the forward hit.
Exact prior standalone argv/PAD872×118CSV fields unchanged. Viewed9sheet:
Trevorroofjump→Swing/release→crouchland→uprightstand;handback556/full2s677,
5.249stail0fall/ragdoll,428/438playing. Raw2cameraFAIL retained,separate
shown-stage diagnosticPASS. Native query settings +actual gameimage identity
remain required despite neutral241commit/SPA/image proof; no behaviorfix,
geometrysplit or READY. docs/log/host-integration.md21:42.


2026-10-04 21:42 — physics-runtime reached active Actor resource lifetime:
canonical Cancel29619e0/Remove295fc40/FreeBase295fea0/UIDerase3095dd0 published
98fd9cf61. Linux/Windows +native/portable2/2PASS1.29s;each30k intact original
roots/300010 whole-state-payload-order-result-fault0,265 DIV partial states,
3389yes/1505no cluster erases. Original UID/bitmap/name/manager composition
retained. Required virtual/deferred-release/profile/name-heap providers are
controlled only in proof; lead actual resource Create/Place/Game binding next.
No live/physics/Feel promotion. Evidence resource-lifecycle/record.log.


2026-10-04 21:48 — character-audio reached input-process token dependency
published0c27605ef; shared native/portable2/2PASS3.41s, each24000 cases/
120013 whole-state/order/fault/body checks0. Original admin/default-DACL/token/
label/localSID plus six ownership helpers intact;9864 creates/4703 releases/
5217 labels/365 guards/2606 failures/59 actual machine-id+UID cases. First cold
RID guard failed before roots; corrected production RID1000, failedlog kept.
Removes absent CPU parent on create_process3f850→69380; actual SD/heap/object/
UID-file services remain required and ambient same-bootstrap binding is next.
No audio/playable/boot-return claim. input-token-shared.log+runtime-handoff.md.


2026-10-04 21:48 engine-ambient: required cold FD/sync/handle chain bb54ba311
Linux/Windows+6/6PASS, each12k/48014 native state/order0; support/device14219691e
each8k/32008, teardown8eaf2 each2k/8000, final registrationb9ee982 each4k/16000
all0, earlier inputs retained. Published b7c3629 actual platform composition
opens real ntsyncFD and creates canonical event/object without image/headerseed;
first required release26a10 handedWorld. Token/Desktop/whole-client/redraw remain
unbound; fullboot unchanged, no playable completion. Logs engine-ambient/boot.
2026-10-04 21:50 — lead actual Game resource startup and pending lifetime.
Shared3db86c3b7 Linux/Windows PASS; same unseeded1160 rows per Peter/Miles,rc0,
playing1160,13 motion/state columns0diff. Real authored Dynamic/permanent
heaps and3072-slot Actor resource manager now run in Game. New pending-record
Create/discard/shared dab1e81c7 1/1PASS checks16 real lifetimes,UID removal,
name allocation/free,bitmap reuse and shutdown. Native status2 retained.
Real Actor placement/activation/Pool/live binding is still open; no Feel/READY.
Evidence docs/log/lead.md and game-loop/actor-resources-{game,create}.

2026-10-04 22:00 — anim-blend delivery prerequisite: installed component
registry/placement consumer on real Settings and Actor heaps. Shared25cab1abc
Linux/alltargets+Windows PASS; msm2_component_registry_test +
msm2_settings_host_test2/2PASS0.81s. Registry209 state/order/lookup/payload
checks0 covers29 complete ClassInfo records and39 Peter/Miles BODY rows/18868
payload bytes; Settings201 checks/93671 bytes/33 strings0 retained. Original
static classes, metadata/map, placement, native scratch scopes/allocator and
teardown stay intact; scratch selector controlled only in this proof. Registered
DDL remains Settings-owned through teardown. Enables lead's actual
PlaceActorAsset→PlaceComponents consumer, but normal EngineSettings/Scratch
startup and Resource→Game integration remain required; no live Actor/Feel claim.
Evidence data/scratch/anim-blend/component-registry/{headcheck,test,regression}.log.

**2026-10-04 22:10 — cold input ownership advances (engine-ambient):** published1a648b044 native FD/async lifetime new2+retained2PASS1.59s; each12000 roots/36003 whole-state/order checks0, three original bodies intact. Actual shared device/event last-reference release closes its FD and restores heap/list/type; actual FD→sync→poll release now works, actualFILE/machine-id/UID InitSID reaches required Admin688f0 security source (audio-owned). Logs data/scratch/engine-ambient/boot/input-platform-{release,token}-shared.log and input-fd-lifetime-shared.log. No recorded header/image/default answers. Full boot/posted Expose/Actor/playable remain required.

## 2026-10-04 22:11 — physics-runtime normal Scratch prerequisite

Published78aaa6795 Linux/Windows+4/4 sharedPASS13.98s. New native/portable
main-thread registration/query each61024 original roots/610247 whole-state,
order/result checks0; actualGS/TLS cold1/FFFFFFFF/0 exact. Prior scratch each
120256 roots/839919 header/payload/order/fault checks0 retained,292 nativeDIV;
10 unique original allocator/scope/page/thread bodies intact. This supplies
Lead's reached BuildTypes normalScratch/selector API; real configured backing,
TLS/runtime binding and Actor placement remain Lead's next confirming run.
No realActor/Feel change. Failed diagnostic-word/ambiguous fixture logs retained;
production allocator exact. Evidence scratch-thread/thread.log, details
[physics-runtime log](docs/log/physics-runtime.md).


2026-10-04 22:16 — character-audio reached token security dependency
publisheddc8a5b22a; changednative/portable2PASS12.44s +retainedtoken2PASS4.02s.
Each6000 new/30020 checks0 +24000 prior/120013 checks0;19 original bodies
intact. Actual Admin label now composes original SD validation/default/merge/
label replacement without controlled SD answers. 4810 positive/1190 zero/965
invalid/6 overflow/15 actual file cases. Ambient realSID/token consumer next;
actual heap/UID/file/object/destructor remain required. No bootreturn/Actor/
audio/Feel claim. Evidence character-audio/token-sd/shared.log+comparison logs.


## 2026-10-04 22:30 — character-audio reached input Token release provider

Ambient actual SID/Admin construction on dc8a5b22a passed with real UID/FILE/
heap, then canonical release reached Token ops+90 getter68290. Transferred
68290/68370 plus process session getter69cd0 now published3750192af, reusing
World common cleanup. Shared Linux/Windows buildsPASS; changed security
native/portable2/2PASS16.88s +retained token2/2PASS3.92s. Each6000cases/42024
new whole-state/order/fault/getter checks0 and24000/120013 prior checks0;
23 original parents intact. Original Admin→actual SD→canonical cleanup→ported
destructor composed; actual heap/OS state required at runtime. Names corrected
for session+a4 and impersonation+b0 without changing numeric argument slots.
Bindings delivered for ambient's same process/release→firstExpose probe; no
boot-return/playable/Actor/Feel claim. Evidence data/scratch/character-audio/
token-lifetime/{shared.log,security-comparison.log,retained-comparison.log},
details docs/log/character-audio.md22:30. Earlier audio/voice WIP preserved.
2026-10-04 22:32 — actual Engine settings, Scratch and registry in Game

Game now constructs the fifth native Engine settings container from installed
metadata/defaults and whole91265B text parsing. ScratchSize/Persistent fields
are read from that actual object; DebugScratch comes from authored Allocator.
Normal backing is borrowed InitAllocator storage, debug backing uses real page
reservations. Actual PE module TLS+b0 supplies thread identity; explicit main
registration preserves native counter/query behavior and per-host-thread TLS.
Worker selection still requires its real scheduler/table instead of a fallback.
Game then initializes actual29-class ComponentRegistry over normal Scratch.

Shared6bf557e07 Linux/Windows passed. Settings/Scratch/resource/registry4/4PASS
1.13s: Settings213 checks/93964 bytes/38 strings0; new intact original configured
Scratch/module TLS/scopes/capacity +actual registry97 checks0; prior resource411
and registry209 unchanged. The native Scratch startup test skips unrelated heap
stages only; original allocator/Dynamic/Scratch bodies use independent physical
OS mappings. One missing strings.h test include caused first compile failure;
failed source/log retained, production unchanged.

Same unseeded1160-row Peter and Miles playable.pad each rc0/playing1160; all13
motion/state columns exactly match prior actor-resources-game baseline. This
removes normal Scratch/registry startup prerequisites in Game, not real Actor
loading/activation. Actual BODY references are50 Peter/38 Miles; model kind
A4070B70 maps native manager9F16630 and needs its real resource load producer.
No loaded status/Actor identity or captured manager seed. No images/Feel claim.
Evidence data/scratch/lead/game-loop/actor-scratch/{header-fix,game} and
actor-ref-inventory.log. Next actual resource completion→Place→Actor creation.



## 2026-10-05 00:31 — actual input startup reaches NLS name production

Same firstExpose prerequisite: published151612 NLS parent2 PASS, each2400/9602
checks0;55f2d FD-opening/descriptor+unpatched native error chain2 PASS0.44s,
each18k+6k roots/81601 state/order/ownership checks0. Actual configured-path
probe opens the installed NLS file after native missing-path error handling,
then advances through checkedNT namead2ed (new2/93601checks0 each) to required
UNIX-name producer. Native FD object return/root27f80,
client context/Desktop/window and fullboot remain open. No playable change.
Evidence: scratch/engine-ambient/boot/input-{intl,file-error}-shared.log and
input-platform-file-name-required-shared.log; failed flags pins retained.

2026-10-04 23:45 engine-ambient: client policyfc0893030 Linux/Windows+
new2/2PASS0.16s, each12k/48002 whole-state/order/launch/ownership0; original1599+
237B intact. Required actual launch/window/registry providers remain explicit.
Same canonical actual process32/thread36 namespace preflight on6cc97c15c now
binds checked server directory handler and reaches requiredroot init27f80; World
owns that startup. No fake PEB, Desktop/root seed, fullboot return/live input or
playable promotion. Failed fixture evidence retained; docs/log/engine-ambient.md
23:45 and boot/input-platform-directory-root-shared.log.

2026-10-04 23:12 engine-ambient: same actual freshprocess canonical release
at e27bffe14 now restores heap/list/type/FD and frees nativeID32; only three
owned poll/ID backing allocations remain. Real endpoint factoryf056ee5d9 kernel
CTestPASS0.01s; current_time5c777 clocks3PASS5.56s. Namespace0a87 Linux/Windows
+nativeportable2PASS0.05s: each20k NT+4k wholeclient chains/64002new0 and prior
12k/48001unchanged. Original237+226+79B intact. Actualsession1 preflight emits
requestf4/name68/access6→required directory server/root startup; World owns that
reached lookup/producer. Client launch parameters/handshake, Desktop assignment,
firstExpose and fullboot return remain required. No playable/verified/Feel claim.
Details docs/log/engine-ambient.md23:12 and boot/input-platform-nt-directory-shared.log.

2026-10-04 22:45 engine-ambient: shared9e6800540 native thread/process association
new2+retained kernel2 PASS0.56s, each12000/48003 new checks0; two original parents
intact, previous12000/64004 checks0 unchanged. Actual cold bootstrap now creates
and returns processID32/threadID36 using own heap/metadata, real UNIX endpoints,
poll/device/sync/token/security and actual clock samples; canonical Admin release
restores heap/list/type. Next actual Desktop lookup fails INVALID_HANDLE because
native client WinStation/Desktop initialization/assignment is still absent.
Full boot/first Expose/live input/playability remain open. Logs engine-ambient/boot.

2026-10-04 22:45 — Phase 1 reference input/image association closed

The changed15ab1061 native reference now has an explicit consumed-input map for
every encoded script row0..860. Original Primary handler clock writes at
2cfc32c/332 read C10E708 into context+790. All861 f64 elapsed-time recurrences
use actual Frame(native_tick) dt bit-for-bit;1721 available Primary dt casts
and6 original Jump/Swing entry clock/time/dt anchors match exactly. No pose
proximity or fixed render-frame shift supplies this association. The234 ground
final-view/Follow position residuals remain separate source-stage evidence.

Harness installed the measured map22:42:1052 real images,861 script rows with
no internal holes; final neutral861 unencodedEOS and old17 arrival-map holes
stay retained. Viewed9-sheet:Peter perches, jumps, swings, dives, lands crouched
beside a van and stands upright. This removes a reference proof blocker, not a
playable/Feel verdict. First matching host dc8a5b22a stopped before PAD because
camera preparation did not settle. Native getter audit distinguishes actual
gameplayDirector+1f0 rotation from active-camera relative heading and final
rendered CSV rotation; sole harness owns the bounded neutral comparison before
changing preparation. Next confirming run remains exact862 PAD/f64 rows plus
full upright landing tail and unchanged SBS/Feel gates. No native physics,
camera tuning, collision filters, encoded timing or original recordings changed.
Evidence scratch/host-integration/camera/peter_fall_present_remap_1004-pad-clock-contract.json
and gta-preparation-getters-traced.asm; details docs/log/host-integration.md22:45.


2026-10-04 22:58 lead: native archive availability published946763996, shared17fd
Linux/Windows+4/4PASS2.64s. Nativeportable each210373 checks0, independent
installedTOC resolves all88 authored BODY references+both Actor assets; retained
Acquire/reference50000+20000 roots560000 checks0 each. Runtime language, loading,
asset mode4 backing and Model providers remain required: no loaded Actor/Feel.
Evidence docs/log/lead.md and scratch/lead/game-loop/archive-lookup/header-fix.
## 2026-10-04 22:59 — physics-runtime: loaded-buffer/queue/failure prerequisite

Lead22:33 actual resource pending→Place dependency: canonical3099e70 DAT1
endian/relocations,295f9e0 vf22/23 loading,295f4f0 queues and2960500 failure
APIs publishede27bffe14. Linux/Windows +sharednative/portable2/2PASS1.14s;
each48258 intact original calls/482576 whole-state/payload/order/result
checks0 (1.13GB),2000 actual2960290 vf17 chains,1790/256 queue writes.
Nine original source bodies+actual Actor vtable intact. Two installed BODY
buffers34032B exact,0 authoredrelocs; controlled positive endian/self-edit
relocs and live callbacks covered. First e2bb final coverage guard failed
secondary0; retained all48k inputs/RNG and appended256 cases,source unchanged.
Proof virtual/diagnostic services controlled only; actual loader/Place/Game
lead-owned, real AssetHeap backing vehicle-owned, no loadedActor/Feel claim.
Evidence `data/scratch/physics-runtime/resource-loading/loading.log`; details
and exact ABI in `docs/log/physics-runtime.md`. Ragdoll OPEN.
2026-10-04 23:06 — anim-blend reached ModelManager dependency: authored Render
settings lifecycle/owned metadata. Shared4ab58ab86 Linux/Windows+new2PASS4.41s,
each30000 original roots/210351 whole-object/heap/order/metadata/parser checks0
and16 complete91265B parses/6064 notices0; RenderEnable1/subset count131072
comes from actual authored game profile. Original parents/string/vector/map/
parser intact, required heap/context hosted only in proof. Existing Engine2
+real SettingsHost1 regressions3PASS4.82s on same pin; fifth-container inputs
retained. Lead owns sixth-container integration/actual Actor/Model run, renderer
actual GPU/default geometry; no cold disable/loaded Actor/live/Feel claim.
Evidence data/scratch/anim-blend/render-settings/4ab58ab86*/{test,regression}.log.

## 2026-10-04 23:07 — Phase 1 matching run reaches full landing (host-integration + harness)

The e2bb6eeb8 matching host now passes the former camera preparation abort: actual
native shake must finish naturally before the unchanged yaw stability check.
All862 inputs/durations match frozen15ab,430/438 animation frames play,root17.5deg,
and handback556→676 has full2s upright0fall/ragdoll plus5.083s tail. Viewed225539
nine-sheet: Trevor jumps, swings, dives, lands crouched and stands. No READY:
rawFollow2cameraFAIL and full743-row camera169/velocity186/state556 failures remain.

New installed-map replay reproduces all12 target/limit/count bits for actual
queries167..170. First host obstruction168 is walllight prop_wall_light_02a entity
94083; native samePAD168 is clear,first177. Physical split168 is now evidenced,
not applied. All438 active camera commands match NEXT actual rendered XYZ/FOV
at CSV precision;47 raw Follow rows differ after nativeBlend. Handback keeps GTA's
actual rendered view. Harness owns source-aware same-capture comparison next;
lead owns absent-hook coverage handling. Old failures/referenceEOS remain intact.
Details docs/log/host-integration.md23:07 and scratch/host-integration/camera/.


## 2026-10-04 23:12 — character-audio reached Asset private heap backend

Actual Asset startup selected mode4 and stopped firstHeapCreate; transferred
platform backend now31b27775f, Linux/Windows shared buildsPASS. PlatformHeap
supplies real owned backing and opaque handle/size/zero/alignment/lifetime APIs;
Vehicle retains six MSM2 wrappers and same configured prefix binding. Actual
installed Wine364events/1092 fields0, Linux+Windows backend4000serialized cases
and physical Destroy/owner unmapPASS. Initial shared heap+retainedmemory2PASS
2.17s; Windows mutex/error fix changedheap1PASS0.10s and actualWine rerunPASS,
first failure logs preserved. No mode1/size/pointer fallback or loaded Actor
claim. Next confirmingrun is Vehicle's same authored Asset prefix before Lead
normal Resource/Model Acquire. Details docs/log/character-audio.md23:12,
evidence data/scratch/character-audio/private-heap/{manifest.json,*comparison.log}.


2026-10-04 23:10 lead: owned native Actor Acquire48d6ecd65 Linux/Windows+
runtime1PASS442checks0: actual BODY records/queue/reacquire/cancellation with
explicit archive/locale, no loaded Actor. Harness-transferred answer_diff reader
now preserves available frozen15ab comparisons and fails6 missing hooks instead
of abort;18027/18305 numeric differences remain. No traversal/Feel acceptance.
Evidence docs/log/lead.md and scratch/lead/game-loop/answer-coverage.

## 2026-10-04 23:19 — physics-runtime: full resource completion/state4 producer

Lead22:59 completion→Place dependency delivered17a3890f0: complete native
29606f0 HandleLoad,2960330 state4/generation/notify producer and ordered
295f260 job copy, reusing checked load/DAT1/failure APIs. Linux/Windows
+sharednew2/retainedload2 =4/4PASS2.81s. Eachnew36k original calls/360012
whole-state/payload/order/profile checks0 (1.38GB);1509 originalLoad chains,
3107 loaded/972 pending/6213 failed,10034 notify. Eleven source bodies+Actor
vtable intact; callbacks/profile controlled only in proof, actual runtime
providers mandatory. Old482576 loading checks0 each retained. Lead real
completion/Place/Game consumer next; no loadedActor/live physics/Feel claim.
Evidence `data/scratch/physics-runtime/resource-completion/completion.log`;
exact API/provider contract in owned log/runtime-contract.json. Ragdoll OPEN.
- 2026-10-04 lead: actual six-container Settings startup d6581b66f Linux/Windows+4/4PASS1.13s; original full embedded Bootstrap/parser vs real runtime221checks/94696B/39strings0. Game931c4d936 initializes authored Small/Large Asset heaps after Scratch and owns one physical GraphicsDevice before resources, Renderer borrows it; old cold heap/range twins removed. Settings/Asset/resources3/3PASS0.72s. Same Peter/Miles1160rows each rc0/playing1160/13motion-state columns0diff;8 PNGs same-frame draw10/13 +source/played-weight PASS. Viewed actor-asset-device/game/sheet.jpg: stand→charge crouch→high jump→stand after landing. Diagnostic only; actual loaded Actor/Model resource providers/normal load-job/Feel still pending. Evidence docs/log/lead.md.


## 2026-10-04 23:34 — anim-blend: named creation for actual namespace startup

Reached real-thread namespace preflight now requires root27f80; its native
create_named_object3e210/cold1745e helper is ported in new input_names.h/.cpp.
Sharedc9ab06bff Linux/Windows+new2/old6PASS9.81s: eachnative/portable30000
original creation calls/150015 whole-state/order/cold/guard checks0; ten
parent/lookup/allocator/ref bodies intact. Security/link providers remain
required; rollback keeps native direct-free/type/list order. World owns actual
root/directory startup and ambient the same namespace preflight; no root tree
seed, boot return or playable change claimed. API and evidence in
docs/log/anim-blend.md and data/scratch/anim-blend/input-names/c9ab06bff/.

## 2026-10-04 23:37 — character-audio: reached locale and named-object SD providers

Normal Actor Acquire locale producer9d4f03ad4 published: actual installed language
table/strings +mutable cold globals, authored Audio+128 thenText+12c. Linux/Windows
+sharedlanguage2/Archive2=4/4 PASS2.34s; each60k roots/245136 checks0,55384aliases,
20k intactmanager prefixes/all1024 installedpairs; actual whole-textAudio1/Text1.
Lead owns same normal Acquire run; loadedActor still pending. Anim's reached
named-objectSD service now reuses public3dbe0 wrapperfc0893030, body unchanged;
native/portable security2PASS17.01s,1500direct roots retaining6000inputs/49525
whole-state/ownership/order checks0 each,23 originalbodies intact. No firstExpose,
playable or Feel claim. Evidence docs/log/character-audio.md23:37 and
`data/scratch/character-audio/archive-language/{shared,descriptor-shared}*.log`.


- 2026-10-04 23:40 anim-blend: changed named-parent oracle composes actual checked
  security merge, source82463f33b Linux/Windows+2/2PASS2.86s. Each33000 calls/
  165017 whole-state/order checks0; 3000 intact3e210→3dbe0 chains/2454 successes,
  all30k prior inputs retained. Eleven original bodies intact; previous6/6
  relevant regression proof retained. World/ambient actualroot/link/startup
  binding remains required, no playable/boot-return promotion. Evidence
  docs/log/anim-blend.md and input-names/82463f33b/test.log.

## 2026-10-04 23:42 — physics-runtime reached Model GPU allocation/cache

Final18e21500c Linux/Windows+nativeportable2/2PASS0.84s; each40000 original
31d26a0/31d34e0 roots/208000 whole-state/payload/order/result/fault checks0,
225792000 bytes,141 nativeDIV. Live pool counts/descriptor callback mutations,
lock failure/rawAL, budget wrapping/custom heap selection and fallbacks retained.
First262cd cached marker failure fixed by original loop-index shift, old inputs
unchanged/log saved. API/actual persistent layout delivered Renderer; lower
31cf450/31d1c90/31d17a0 resource/lock services remain mandatory. No runtimeActor/
GPU/Feel claim. Evidence scratch/physics-runtime/gpu-allocation/{build.json,
allocation.log,runtime-contract.json}; docs/log/physics-runtime.md23:42.
- 2026-10-04 lead: native pending queue2961410 +authored archive-language Game consumer00dd84931 Linux/Windows and3/3PASS0.92s. Each native/portable40k original roots/240004 whole-state/order checks0; resource4570. Original failed fixture count/decrement pin retained and corrected without production change. Game same Peter/Miles1160rows eachrc0/playing1160/13motion-state columns0diff. No repeated render/loadedActor/Feel claim. Actual identity getters, loader/Place/completion and Model GPU/default resources are the reached dependencies; evidence docs/log/lead.md23:49 and scratch/lead/game-loop/actor-language-runtime.


## 2026-10-04 23:55 — character-audio: normal-load queue identity services

Reached missing EventBank2d54730/Localization2adc1e0/lazy2adc210 providers are
ported as AssetQueueIdentities(image), using actual installed strings/cold state
and canonical AssetId/CopyBounded. Published332cd62d2 Linux/Windows and
nativeportable2/2PASS0.88s: each40000 roots/240037 state-output-source checks0,
5007cold/54993retained/11430outputAliases/1818truncation checks; six original
getter/AssetRef/CRC/Concat parents intact. First985fa fixture import failure
retained, corrected only to actual vcruntime memcpy boundary. Lead receives
actual pending Actor queue bindings; admission/localized live asset/normal jobs/
Place/completion remain required. No loaded Actor, playable or Feel claim.
Prior audio/voice/locale/SD/private-heap proof preserved, no extra unchanged run.
Evidence docs/log/character-audio.md23:55 and
`data/scratch/character-audio/queue-identities/{manifest.json,fixed-shared*.log}`.


## 2026-10-05 00:06 — physics-runtime: pending Actor file-request parent

Published55bed2d78 canonical FileSystem2a42210 CPU/API on the reached standalone
pending queue→load→Place path. Shared Linux/Windows build and native/portable
asset_load_request2/2PASS1.45s: each24000 intact calls/216000 whole-state,
payload, callback order and result checks0/498048000 compared bytes. Original
request/language/frequency/CRT five bodies intact; actual Wine memcpy and cached
frequency used. Live count/pointer/extra/timing/commit/worker mutations and aliases
compare; NULL/zero-length copies and empty/odd-language requests retained.

Actual primary-language parity does not enable metadata: native reads the
high byte of type2. Nonzero worker selector uses uninitialized original local
storage and remains an explicit stop. API borrows actual state and mandatory
Scratch/QPC/Reserve/Commit/vf19 services; submission return never supplies loaded
state4. Lead owns normal manager/runtime consumer. Evidence and service recipe
in data/scratch/physics-runtime/asset-load-request and docs/log/physics-runtime.md.
No loadedActor, playable physics, Feel or ragdoll promotion; inherited WIP preserved.

2026-10-05 00:18 — vehicle-runtime required native Model default geometry:
source0ccc4955f published0e9469900, Linux/Windows and6/6 shared CTests PASS3.49s.
Plane2b02280/Sphere2b026d0/Torus2b032e0/Cube2b002a0/Decal2b01460 plus nine chained
CPU helpers preserve full instruction/store order. Each native/portable240 intact
builders/3840 whole-state-buffer-order-result checks0,14910900 active payload
bytes0;205 success/35 allocation failures,10 positive Sphere collision roots/
325 controlled required child calls. All14 original CPU bodies/34 chunks unchanged.
Signed-zero/negative/subnormal/infinity/NaN Plane sizes, old owned names, render
branches and callback changes to managed offsets/live flags remain checked.

Canonical naming/strings/SinCos/AxisAngleToMat/BasisFromDirPos/Norm reused. API
msm2/model_defaults.h borrows actual model/material/manager records; physical
upload/bounds/publication/flags and23 Sphere Havok child services remain required.
Native collision getter reads actual livebe28211, not a chosen disabled value.
Renderer owns actual Model/GPU context binding and lead loaded Actor/Place.
First collision fixture misread MassConfig+8 as text; source proves integer,
only fixture corrected and failed log kept. Evidence/runtime recipe under
data/scratch/vehicle-runtime/model-defaults. No render/Actor/Feel promotion;
driving/task/seat WIP preserved, sole shared job finished0 and no own games/locks.
- 2026-10-05 lead: native manager update295e1e0→25 intact2961410 gathers→requiredFileSystem submit81acc Linux/Windows+4/4PASS3.17s; each5000 roots/496529 state/order/request checks0. RealScratch+installed identity owner consumer34a4 Linux/Windows+4/4PASS2.79s, resources4820/Scratch970. Actual2 BODY records retain pending2/coldadmission0, zero requests twice, manager unchanged and physicalscope restored. Same GamePeter/Miles1160eachrc0/playing1160/13motion-state columns0diff. Loader observer explicitly controlled; actual worker/commit/time/admission+Model GPU/defaults remain required before loadedActor/Feel. Evidence docs/log/lead.md00:21.
