# claude-phase1: finishing Phase 1 (user scope 2026-10-10, AGENTS.md "Phase 1 finishing scope")

Worktree data/worktrees/claude-phase1 (branch claude-phase1), scratch data/scratch/claude.

## Handoff

**PAUSED by the user on 2026-10-15 16:33 ("pause all work").** Nothing runs: both workers stopped, their units stopped, the test game stopped,
the GTA lock free. The merge loop (tmux `merge`) is idle and was left running. Unmerged work to pick up on resume:
- branch claude-stairs3 (data/worktrees/claude-stairs3): round three of the stairs, 10+ commits not reviewed (headline finding in its commits: the run
  graph's slope variable held to 0 on stairs, the legs strobed at 60 Hz); a follow-up worker (claude-stairs4) was writing its log section and tests in that
  worktree when stopped; its final recordings st17 / st18 may be incomplete. Not merged, not live-checked by the lead.
- branch claude-weblineend (data/worktrees/claude-weblineend): the grab's web lines ending on the ground beside the target (the user's note on clip 20);
  stopped early, partial. Not merged.
- open user notes: docs/feedback/2026-10-13-play-session.md (the late web-zip deaths not reproduced, details asked; the heli's line-and-hold wait).

**State on 2026-10-13 night (section (47); read this block first):** the user cut Phase 1 to a final scope (AGENTS.md "Phase 1 final
scope"): 1 web shots from the wrist and the web's look (ACCEPTED), 2 the webbed ped's pose (ACCEPTED), 3 the air combo's height and
end (ACCEPTED on v4), 4 crash safety and a soak run (done and merged, c027efc27; docs/log/claude-robust.md and section (48)), 5 his own play session at this machine with a PS5
controller (docs/play.md, gta/harness/play.sh; section (48): the launcher was run to GTA's start page, the pad itself is unchecked). After 5 only: more finishers and takedowns. Everything else of the older lists below is cut.

State on 2026-10-13 evening (sections (38) .. (42) are the afternoon; main 2c64e8e48):
- Rule since 2026-10-13: at most two workers, both Sonnet 5.5; a fresh worker a round, briefed from its log's hand-over. A worker
  may be given GTA for a round (the lead stops its own instance and unlocks first); the lead does the live checks otherwise.
- The user's verdicts of the day: docs/feedback/2026-10-13-phase1-clips-05-10.md. Accepted: 07 (v2), 08. In the folder with no
  verdict yet: 05 v2, 06 v2, 09 v3. In wip/: 10 (the fire animation shows, smaller than MSM2's), the air combo, the fight camera.
- Running: claude-rangedtarget twenty-three (the fire animation's amplitude, the air burst, the hand pick; it has GTA),
  claude-yankport thirty (BotStateWallFlop's 0x895380 and 0x891f90; ports only).
- **The user's open requests, 2026-10-13 late night (do these first):** his words are in
  docs/feedback/2026-10-13-phase1-clips-05-10.md (the last block). Accepted so far: 05 v2, 06 v3, 07 v2, 08, 09 v3; "All current
  sound videos look good!" (with_sound/, re-cut). Open: (i) F10e the web shot leaves from the wrist, F10g the body web's look:
  claude-weblines thirteen (running, may take GTA); (ii) F10f the webbed ped curls up as MSM2's: claude-yankport thirty-three
  (running, may take GTA); (iii) FA09 "I can't seem to hear the spider sense warning": take **dev/senseaudio-1** (lead: a 16 s fight
  with MSM2's own audio.wav, hit_audio.spec, video) is recorded for it and NOT analysed (my quick look for the sense's event ids in
  ak_post_event's registers found none: the ids are behind the posts' pointers, as the audio rounds decode them). Next audio round:
  in that take, is there a sound at each warning in MSM2's own audio (spectrum around the activates against the same fight without
  one), what posts it, and host it; if MSM2 has none, say so with the spectrum, and decide with the user whether to add one of ours.
- Next after those: (1) whatever the user says about the clips; (2) the air combo: Trevor's side of the sink, the second
  hit's lift, the end phase, the ped's pause check (docs/log/claude-combatfix.md "Lead review of round nine"); (3) the vehicle
  line's offline test (docs/log/claude-weblines.md, the last entry) and props; (4) the camera: the reset at the hand-back, FrameA /
  FrameB; (5) hosting BotStateHitReactGame and the wall state.
- A branch's review pick: `git rev-list --reverse --no-merges <its last merge of main>..<branch>`, and look for commits made BEFORE
  that merge (claude-rangedtarget's WIP commit was one).

State on 2026-10-12 evening (the light-compute mode of that day is lifted; section (26) has the day's live results).
- On main (9207c173c and later): the slow motion from the clips' TimeScale events with MSM2's channel and cancel
  rules, the hero on the scaled clock; the Web Whip (HostWebWhip on the real graph, its clips baked); the ground
  stealth kill; melee web lines; ranged targeting stages 2, 7, 8; re/ida.sh and the image / asset search tools.
- Also on main since (4c0cdc8c8): the hit pause (combo hits hold the hero's clip 3 .. 5 frames live), the whip's
  target side (the weapon carried on the web and thrown back as the final blow: the ped is flung and dies; the hold
  point, the flight and the strike are ours), ranged targeting stages 1, 1b, 3, 4, 5 and the driver (ported, not
  hosted).
- Workers: claude-rangedtarget round six running (the collider's reads, HostRangedTarget for the Y web strike, the
  offline pick test). Next rounds in this order: the cine web actor of Kill_v23 (prop_web_1 with its own clips) in
  place of the straight ropes; BackAttack's hero clip (a 2-frame instance in peter.tsag where the bake has 63
  frames); the hit pauses not hosted (BotStateWallFlop's own, the enemies' attack pauses, the share at KnockUp /
  Flung starts); the whip on a vehicle through CrossGame::spinStart (claude-yankport round ten's design note).
- Takes: dev/hitpause-1 (hit pause), dev/whip-5 (whips with video, recorded 2026-10-12 late: look at it before the
  whip goes to the feedback folder).
- Open takes: the stealth takedown reference (fight.py's new step `sneak` does not yet get behind a hunter in
  peter_motorpool: three tries, the hero ends 1.7 .. 2.9 m behind a calm hunter that is on another level or the
  final test never passes; look at the take dev/takedown-1 with data/scratch/claude/td_diag.py first).
- Feedback folder: 05 and 06 (web throws) delivered 2026-10-13, no verdict yet; the state of the night's work is
  section (29).
- Feedback folder: 04 Kill_v11 slow motion side by side accepted ("lmao the clip is great. passed."). The user's four
  decisions of 10-12 are in AGENTS.md "Phase 1 decisions" and section (27).
- Dev loop: bot-side changes first in `build/tests/host/enemy_host <anim graph dir> <MSM2 install>
  <react_hunter.twam> [-v]` (a second; add a scenario there). Then one kept GTA (`session.py --owner claude --keep
  ...`), per change `gta/harness/gta.sh reload data/worktrees/claude-phase1` (builds the tree's HEAD: commit first)
  and `session.py --owner claude --attach --name X data/worktrees/claude-phase1/gta/harness/combat_check.py [--button
  RB|Y --hold S --dist 7 --side S --heading H --walk T --shot-gap 0.1 --shot-from T]` (it records combat.mkv and cuts
  the sheet from it; zoom on a ped with ffmpeg crop) or spin_check.py. MSM2 takes: `msm2.py lock claude`, then
  `harness/fight.py` as a games.slice unit with enemyreact/health.spec (docs/log/claude-yank.md; steps whip,
  rbhold@S, finisher with focus.spec); fight.py stops the game itself, unlock after.
- headcheck builds the test hosts too (tests/host/*_host.cpp implement GroundHost / RunHost): a new pure virtual
  needs them. A host class the hooks can re-enter keeps its running call's frame (HostWebShooter::Impl::Use).
- Open: the Conduit Knockback enum alias (conduit_reflect.py STAND-IN), the dodge roll's direction toward shooters,
  the 0.7 s combo cadence against MSM2's, the strike for the swing kick and air melee, the charged web shot (no hold
  fired one in MSM2's takes), HostSyncedAnim::ReleaseGraph ungated (docs/log/claude-syncanim.md, lead review). The
  full verification run at e44d189 ended: DIFFPASS 235, PARTIAL 79, FAIL 23, ONCE 294, ZERO 375 of 1006 tests, 35
  sessions, 17847 s (data/scratch/testset-verify/e44d189/table.txt); the 23 FAILs are being triaged.

## 2026-10-10 Reinstall recovery, the one-hit rule, first in-game run

- MSM2: the repack installs v1.130.1; the port is built against v1.131.0 (data/re/image.npy), shipped as
  `_Update to v1.131.0/` in the install: copied over (0 differing bytes in every section against image.npy). Before it
  seven oracles crashed (stubs landed mid-function); after it all pass (spider sense 3.5 M checks, threat queue 2 M,
  threat windows 4.1 M, air hit react 6.5 M, wall flop 2.4 M, 0 mismatches).
- GTA: RUNE ISO extracted with 7z (no mount), installed under Wine into ~/Games/GTAV (install-gta5.sh), Crackfix and
  ScriptHookV copied in. Lost inputs: ipl_active.txt (the plugin now asks GTA itself, main 84b44f3ea),
  outfit_save.json (boot records it when missing).
- One hit per enemy (2d633d890): HostWam's kill check answers a kill for every GTA ped; a ped MSM2 drives dies when its
  reaction hands it back (GtaWorld::releasePed), any other at the hit.
- GTA, kept game, gta/harness/combat_check.py (2 peds 1.6 m ahead, 6 X presses 0.9 s apart):
  main f85ae7727 (session combat-main-20261010-225254): first ped knocked down, second flees, both alive.
  claude-phase1 7f1751a32 (combat-p1-20261010-225452): ped 1 dead at 0.68 s, ped 2 dead at 1.81 s, one press each;
  enemy_starts 2, joins 2, ragdolls 2; no fatal. The bodies drop next to Trevor. Sheets: combat_sheet.jpg in each
  session directory.

## 2026-10-10 (2) Health, attackers, dodges (kept game, plugin e6563c4cb and later)

- Health: 1100 on the first hosted tick (state: health 1100 -> 928 after 12 pistol hits, 14-19 per hit).
- gta/harness/threat_check.py, two ballas with pistols 10 m ahead, 18 s, no input (threat-a-20261010-225706): every
  bullet's DamageEvent threw "Conduit: enum 0x7866b774 has no value 1" (5 fatal hand-backs): the packet's Knockback
  field names an enum whose static descriptor holds kNone alone. conduit_reflect.py now gives it KnockbackLevel's
  names (STAND-IN, e6563c4cb). After it (threat-b-20261010-230121): 12 attacks, each register -> ranged_warning (lead
  0.85 s, perfect 0.14 s) -> halo -> imminent -> shot -> hit -> end; hit_react 281 frames; no fatal.
- With B: pressed at imminent_start (9 frames before the shot) the roll starts after the shot: 9 shots, none
  dodged. Pressed 0.45 s / 0.25 s after the ranged warning (threat-dodge-0.45-20261010-230645, -0.25-230710): 6 / 6
  attacks dodged (result 2 accurate x3 / x4, result 3 perfect x3 / x2), the shots fired beside him (dodged=1), 1 / 2
  hits filtered, health lost 42 / 34 against 223 without dodging; no fatal. Sheet: Trevor flips and rolls between the
  two shooters under the white warning beams (threat_sheet.jpg).

## 2026-10-10 (3) Strikes on vehicles and objects (ours), melee attackers, traversal smoke

- Output::strike: the frame the hero's synced melee clip reaches its impact (HostMeleeSynced::struck, +0x430).
  CrossGame::strike (ours, no MSM2 original): vehicles whose model box is within 1.5 m of the point 1 m ahead and loose
  objects within 2 m are thrown at 22 m/s along his facing + 9 m/s up with a tumble, whatever their mass; a vehicle is
  wrecked (engine and body health 0, crushed at the contact).
- GTA (strike-car-20261010-231042, combat_check.py --peds 0 --vehicle blista --presses 3): the blista parked across his
  path flies over the plaza, 47.9 m, engine health 0; no fatal. Sheet in the session directory.
- threat_check.py --melee (threat-melee-20261010-231111): 8 melee registers, halo 6, imminent 7, hit reactions, no
  fatal. Traversal smoke at the Maze Bank plaza (pad: run, A, RT x4, LT+RT, B): run, wall_crawl, wall_run, fall,
  jump_land; no fatal.
- Not done here: swing kick / air melee impacts do not strike yet (only HeroStateMeleeSynced); helicopters and tanks
  not tried; the strike's numbers are a first guess to be tuned by the user's play.

## 2026-10-10 (4) What MSM2 does at a kill; cold boot on main; test set recording

- MSM2 takes dev/enemyreact-3 and -7 (hook re_ragdollgame on BotStateRagdollGame's OnEnter 0x868d50, 4 kills): the
  state's params carry no launch (+0x24 velocity 0,0,0; +0x34 -1; +0x3c FLT_MAX), and it is entered 59-88 frames after
  the move's start, after the reaction chain (SyncedHitReact; Flung x3 at -65..-52; SyncedHitReact, Flung, WallFlop at
  -70 / -32 / -31). So a killed enemy plays the move's own reaction and then goes limp where the reaction left it; a
  body flies only when the move's reaction is Flung / FlyBack (enders, swing kick). The host does the same (death at
  the reaction's hand-back). GTA picks-20261010-232231: 3 peds, 3 kills, enemy_picks 8d7d41b9 x3 (the synced
  reaction's node, no follow-up), the bodies drop beside him, as MSM2's ground combo hits 1-3 do.
  Open: whether the user wants every hit to use MSM2's ender / finisher moves (which fling) - his words "every hit
  should be a finisher" - instead of the combo's opening hits; that is the WAM pick, not the reaction.
- Cold boot on main 65f13d527 (boot-main-20261010-231848): the save's outfit recorded (legs 26: briefs, the t-shirt,
  boots); halo-20261010-232148: the halo's rings on his head, red at the imminent danger, the warning beams, 7 of 8
  attacks dodged with B, no fatal. Sheet: threat_sheet.jpg.
- Test set: record_testset.py needed GStreamer's cudaconvertscale (pacman: cuda), matroskamux and h264parse
  (gst-plugins-good, gst-plugins-bad); restarted 23:29 as user unit claude-testset-record, log
  data/scratch/msm2-harness/testset.log.
- gta/harness/play.sh: no Xwayland auth file on Hyprland; PULSE_SINK is the default sink (main 9bf37f2e3). Not run:
  it opens the game on the user's desktop. It needs the gta5 lock, which a kept harness game holds: stop that first
  (`GTA_OWNER=claude gta/harness/gta.sh stop; gta/harness/gtalock.py unlock`).

## 2026-10-10 (5) The reactions lasted one frame; the combo across enemies

- User: do not force enders ("If we only do enders then the user never sees normal first-ers?"; "Sure that does work"
  to keeping MSM2's own picks). The move choice stays MSM2's.
- Bug in (1)'s one-hit rule: GtaWorld::hitPed asked botPeds_ (filled by pedBotState) whether the ped is MSM2's, so the
  ped died at the hit and its bot lasted one frame (chain-0.4-20261010-234237: each bot in phase 1 for a single row;
  the bodies dropped limp). Now takePed registers the ped (taken_), its death waits for the reaction's hand-back, and a
  doomed ped is dead to MSM2 from the hit on (GtaWorld::peds dead, left out of enemies), so the next press takes the
  next ped. chain-fix2-20261010-234818 (5 peds, 8 presses 0.4 s apart): 5 starts, 5 joins, each ped plays its synced
  reaction for about 2 s (react_combo_ground_1 / _2) and dies at its end (2.4 .. 5.7 s); no fatal. Sheet: the peds reel
  back while Trevor moves to the next.
- OPEN, the combo's steps across enemies: with every earlier target still reacting the hero's moves go 1, 2, 1, 2, 1
  (graph classes 0x017BC414 / 0x987295AE alternate); when the targets died at once (the bug) they went 1, 2, 3, ender;
  on one ped that survives (b8c2ff4d8, chain-fix-20261010-234647) 1, 2, 2, 2, 3, ender. The pick reads the combo depth
  (HeroWAMUser +0x138), the hero's and the target's combo tags (docs/re/wam-picker.md) and the reacting bots' WAMTarget
  bits; which input differs is not found yet. No MSM2 reference of switching to a fresh enemy on every hit exists:
  record one (peter_motorpool, 3+ hunters, one X per hunter at combo pace) when the test set recording frees MSM2, and
  compare the picks (cb_query / cb_tm168 hooks). Until then the ender, and so MSM2's fling on it, is not reached when
  every hit goes to a fresh enemy.

## 2026-10-11 The combo's steps: it is the press timing (evt wam_start)

- New plugin event `evt wam_start frame= move= path=`: the graph nodes the hero's WAM ran before each move start
  (HostWam, at the melee manager's PickerStart). Every ground X pick ends ... 315, 179, 1, 170, 20, <action>: node 20 is
  the graph's ComboDepth, and the action it reaches is 69 (ComboGround1), 50 (2), 41 (3), 60 (the ender).
- path-20261011 (5 peds, X every 0.4 s): actions 69, 50, 69, 50, 41, 60 with move starts 48, 50, 42, 42, 48 frames
  apart: the depth fell back to 0 once, after the 50-frame gap. mash runs: X every 0.15 s gives 1 2 1 2 3 ender on six
  peds and 1 2 3 ender on every whiff cycle after; every 0.25 s gives 1 2 1 2 1 2. So the step is the WAM's combo
  depth and it follows when the press lands, not which enemy is hit. Whether MSM2 gives the same steps for the same
  press times is not shown: the host's attack timing and transition windows with a guest are partly stand-ins
  (HostMeleeSynced). To compare: an MSM2 take of X at fixed cadences on several hunters with the picker hooks
  (tests/wam picker_replay prints MSM2's node traces), once the test set recording frees MSM2.
- The ender does hit with knockback 6 (kFlyBack, amount 20) when it comes (melee_hit events), so its fly-back
  reaction can be checked on the next mash run's enemy picks.

## 2026-10-11 (2) The combo across enemies: combat state, and a like-for-like MSM2 reference

- MSM2 reference dev/combo-cadence-1 (harness/fight.py, peter_motorpool; X every 0.70 s on one hunter, which survives):
  HeroStateMeleeSynced enters with graph classes combo 1, 2, 3, ender, 1, the starts 43, 40, 43, 74 frames apart; a
  move left alone ends after 42 frames. dev/combo-cadence-2: whiffs chain 1, 2, 3 at 19 and 11 frames.
- GTA with the peds surviving (ctl `one_hit 0`, combat_check.py --survive, one ped): X every 0.4 s gives 1, 2, 3,
  ender as MSM2's; every 0.7 s gives 1 x6. The 0.7 s case sits on the move's end (MSM2 chained on the frame after its
  42-frame end; GTA runs at ~113 fps headless and the press lands one 9 ms frame after the state has left), so it is
  not a proven difference, and not proven equal either.
- A real bug on the way: (5)'s change left the hit peds out of World::enemies, so MSM2's combat state stayed 1 (out of
  combat) through a whole fight (path-20261011: combat 1 on every start). They stay in the fight now until GTA's death
  (2f82a1f37): combat 2 from the first hit.
- After it, six peds, X every 0.4 s, one hit each (pk1 / pk2 / pk3-20261011): runs 1 and 2 go 1, 2, 3, ender
  (knockback 6), 1, 2, 3 across the six peds, the picker's previous move carrying depth 1, 2, 3; run 3 goes 1, 2, 1, 2,
  1, 2, 3. The ender's ped gets MSM2's fly-back follow-up now (enemy_picks 8a175c3d BotReactFlyBackNodeDef, one per
  ender). The run-to-run difference follows when the presses land; not traced further.
- Tools: `evt wam_start` also prints the picker's move handles with their combo depths; ctl `one_hit 0|1`.

## 2026-10-11 (4) the RB web shooter in the host, first cut

gta/plugin/src/msm2host/webshooter.{h,cpp} (HostWebShooter), Move::WebFire. MSM2's own code on the hero: HTM +0x688
TransitionWeapon and +0x690 (weapon_fire_tm.cpp), HeroStateStationaryFire and its Local (stationary_fire.cpp: OnEnter,
CheckTransitions, the batches, the Update message's yaw / pitch through the processor's vf15 into the graph's blend
variables, OnExit), the weapon manager's words (weapon_manager.cpp), the shared ground window 0x11a0420 for a driver
that is no melee driver (kickcheck DriverGroundWindow; the melee windows' +0x688 now asks the weapon too) and
HomingShotMotion vf53 on each shot. The config is the install's (SwingAnim::webShooterConfig).

Stand-ins, each named STAND-IN where it is: the weapon between the RB press and the hero state (vf22, IdleReady /
Firing, vf43, the recharge: not ported), the shot's creation, move and segment test, the aim tracker's yaw / pitch,
the ranged target, the shot's look (a line per frame's segment), and the target's side (World::webPed in world.cpp:
status adds up, 30 = webbed for 4 s, a ragdoll or held against a wall within 2.5 m). HeroStateAirFire is not hosted:
RB in the air does nothing.

Checked in the kept game (combat_check.py --button RB --dist 7; sheets looked at):
- webfire-3 (5 taps 0.5 s apart): idle 2 frames, stationary_fire 447; Trevor steps into the aim stance
  (Stand_ToAimMode 0x1622dd14, then Dual_Aim_Full 0x21fdeac3 as the processor's batch restores it), the ped 7 m ahead
  is knocked by the shots. He stays in the stance: in dev/webshot-3 Peter stays in HeroStateStationaryFire 241 frames
  until the driver moves him and 850 frames while it stands.
- webfire-5 (5 taps 0.4 s apart): a passer-by nearer than the spawned ped takes the shots and lies webbed after three.
- webfire-6 (2 taps, then the stick forward 1.5 s): stationary_fire 75 frames, run 97, idle: the window's Run takes him
  out, as the take's HeroStateRun after the fire.
Found on the way: the window's TM +0x688 re-enters HostWebShooter inside its check; the running call's frame is kept
(Impl::Use). No fatal in the three runs.

Not checked yet: a target off to the side (the yaw's sign), the wall hold, the charged shot (not implemented), the
shot's emitter point against MSM2's.

## 2026-10-11 (5) the web status on GTA peds is MSM2's tracker

HostWebShooter keeps a StatusEffectTrackerWebbed (port/status, claude-webshooter round five) per ped it hit. A shot's
hit builds the DamageEvent with the ported 0x364b440 (type 22 kWebImpact, no damage, kTwitch, status {0x15,
StatusAmount 10}) and queues it; the next frame the tracker's vf10 takes it (HandleDamageEvent, AddStatusWebbed) and
every frame the batch 0x16ae690 runs (the idle clock, the decay, the effect's end). The tracker's values are the
install's for the Kraven melee hunter (threshold 30, decay 10 / s after 2 s; SwingAnim::webbedConfig), its other
fields as a fresh tracker held them in dev/webshot-3. The effect (StatusEffectWebbed) and its duration factor, the
action's fields, the falloff, tuner and weak spot, the web shell and every reaction are still stand-ins (named in
webshooter.cpp / world.cpp); the world shows a webbed ped as a 4 s ragdoll or a hold against a near wall.

Kept game (combat_check.py --button RB --dist 7 --presses 5 --gap 0.4; sheets looked at): webstatus-1: the per-hit
stagger of the first cut knocked the ped down after one hit, the next shots passed over it and it stood up again
(no webbing): removed, a hit below the limit shows nothing. webstatus-2: the ped stands through two hits and goes
down on the third (the tracker's limit) and stays down to the end of the 3.6 s sheet. No fatal.

## 2026-10-11 (6) the web spin of a vehicle (ours)

CrossGame::spinStart / spinFrame (gta/plugin/src/msm2host/crossgame.cpp), ours, no MSM2 original (AGENTS.md "the same
spin on people and vehicles including tanks helicopters"): the entity rises to 2.2 m above Trevor's origin and circles
him at its grab distance (at least half its length + 2.5 m), the turn rate ramping to 6.5 rad/s over 0.7 s; after 1.5
turns it is let go along the camera's forward (42 m/s and 7 up) when its path points there, a vehicle wrecked as it
leaves. It follows its point on the circle by velocity, so GTA's physics hits what is in the way. For now it is
started by the ctl command `web_spin ENTITY`; the hero's side (MSM2's yank and throw states) is not wired to it.

Kept game, gta/harness/spin_check.py (sessions spin-1, spin-rhino, spin-maverick; sheets looked at): a Blista, a Rhino
and a Maverick each circle him for about 1.2 s and are thrown once (engine health 0 or below). In the walled plaza the
Blista ends 17.7 m away, the Rhino 10.0 m after going through the yellow wall's corner and a lamp post, the Maverick
11.2 m: the throws are stopped by the plaza, not measured in the open yet. Trevor stands in idle throughout.

## 2026-10-11 (7) a webbed ped with a wall behind it is stuck there (MSM2's wall clips)

HostWebShooter, at the tracker's effect start: a ray 1.5 m behind the ped along the shot (dev/webshot-4's request:
the wall 1.3 to 1.5 m behind the hit); on a wall HostEnemies::webWall takes the ped as a bot, plays
React_Webbed_ToWall then React_Webbed_Wall held (the kinds 5 / 6 clips of BotStateWallStuck; docs/re/web-shooter.md
"Round six"), puts the body 0.165 m off the wall point with its back to the wall, and gives it the final blow (the
state's OnEnter queues the kill in MSM2; the ped stays pinned as the hunter does in the take). Stand-ins named in the
code: the probe, the kind (always the tall wall's clips; MSM2's 0x4bd5f0 picks the low ones against a crate, as in
the take's shot), the placement's height and facing. Not there at all: the web shell on the body (MSM2 wraps the
hunter in white web: data/recordings/dev/webshot-4/shots/003_rbx3_b.png), any web on the wall.

Kept game: combat_check.py --button RB --presses 5 --gap 0.4 --dist 8.6 --heading 100 (the ped 1 m in front of the
plaza's yellow wall; the wall's distance from the ctl `ray`), session webwall-*: the third hit pins the ped on the wall,
status enemy_bots=<ped>:3 (HitReact, held), no fatal. Sheet looked at, one frame enlarged: the ped hangs on the wall
head down, feet up, about a metre above the ground, and stays there. Whether MSM2's tall-wall pose is head down is not
checked (the take's hunter is stuck low against a generator).

## 2026-10-11 (8) the web spin from the pad

Ours: Y held 0.5 s while the hero is settled in Idle / Run with a vehicle within 45 m and 20 degrees of the camera's
forward starts the web spin on it (Host, after the traversal step; CrossGame::aimedVehicle), a line drawn from his
right hand to it while it spins (a stand-in for the web). A ped in front takes Y first (MSM2's web strike / yank), and
Y within 3 m of a vehicle is still GTA's "enter" (the host's existing rule), so the spin is for vehicles he does not
stand next to. No hero animation yet (MSM2's yank / throw states are not hosted).

Kept game restarted clean (the plaza was full of earlier runs' wrecks: every Y there was "enter vehicle"; the check
scripts now delete what they spawn). spin_check.py --pad --dist 9 (session spin-pad-*): Y held 0.8 s -> spinning=1,
the Blista circles him and is thrown once, engine health 0, ends 18.3 m away (the plaza's structures stop it).

## 2026-10-11 (9) plan: the yank's kick throw on GTA peds (HeroStateSyncedThrow)

Facts (takes dev/yank-1 frame 5857, dev/whip-1 frame 6634; claude-yankport's ports and docs/re/web-yank.md):
- Y held on an enemy in a fight: WebLineFire, then HTM +0x268 with the yank kind. Kind 0x26 -> HeroStateSyncedThrow
  with data anim 0xe57b1f84 (the hero class KickThrow, 61 frames, baked), kind 0x26, mode 1, f44 2, f48 1 and the
  throw direction; after the setup the processor holds event 0, jumpStart 0.5, jumpStop -1, jumpEnd 2. The guest's
  class is the hunter's React_KickThrow 0xfbaf0e01 (baked). Kind 0x5c -> WebYankGeneric (the pull; not ported). The
  Web Whip (RB during the yank, kind 0x13) -> HeroStateWebYankAndThrow: it spins and throws the ENEMY (the hero state
  never touches the weapon); 6 of its ~25 functions are ported.
- Ported and proven: HTM +0x268 / +0x480 (state_web_yank.h), every function of HeroStateSyncedThrow
  (state_synced_throw*.h: StInit, StOnEnter, StSetupManager, StBatchA = StStepEvent + StStep, StBatchB, StlInit,
  StlOnEnter and its four handlers, StlBatch = StlStep, StlCheckTransitions, StOnExit, StlOnExit), the
  SyncedAnimManager (port/syncanim) and its host layer HostSyncedAnim (syncanim_host.h: begin, update, isPlaying,
  windowOpen, motion, xformCopyOf; the per-frame update is exact on dev/syncanim-host-1, the start's hero locator is
  being settled by claude-syncanim round six).
Host work, in order:
1. MeleeGuests / HostEnemies: syncBegin(ped, guestClass) -> the bot's SyncedActor (a GraphActor over its BotGraph,
   the ped taken, its graph playing the class, Bot::Phase::Managed), syncPlace(ped, world) every frame (the manager's
   xformCopyOf(guest)), syncEnd(ped, velocity) (GTA's ragdoll with the throw's velocity; the final blow).
2. HostSyncedThrow (new file, as HostWebShooter): the three envs over SwingAnim, the host mover (MoverMove, as
   MeleeHooks::move), HostSyncedAnim (CreateManager = begin with the hero's HeroActor class KickThrow and the guest's
   actor class React_KickThrow; StartManager; IsPlaying / WindowOpen / Motion), the target's entity record,
   Transitions = DriverGroundWindow, AddHit = World::hitPed and the release. Move::SyncedThrow in Ported, entered
   from the web line fire's yank (webstrike.cpp answers YankType / YankAllowed 0 today: a ped has no yank), first
   through HTM +0x480's direct request (TransitionSyncedThrow), then HTM +0x268 with the hunter's reaction answers.
3. The throw's end on the ped: the velocity along the processor's throw direction (+0x114); what MSM2's bot does
   after the kick (the react graph's follow-up) is not read.

## 2026-10-11 (10) the yank's kick throw plays on a GTA ped

Y held 1.6 s at a ped 5 m ahead (`combat_check.py --peds 1 --presses 1 --hold 1.6 --button Y --dist 5 --shot-gap 0.1
--shot-from 0.3`, session yank-gta-20261011-071430): `idle:34 web_line_fire:26 synced_throw:109 idle:253`, the ped dead
at 1.94 s, no fatal, no hand-back. Sheet (looked at): Trevor fires the line, slides to the ped feet first, the ped stands
with its arms up, Trevor's flip kick, the ped leaves to the left; he lands in the kick's end pose and idles. Camera: no
step above 0.6 m or 6 deg in any frame of the log (the state's own camera calls are not hosted, see below).

What is MSM2's: HeroStateSyncedThrow's ported words (request data through TransitionSyncedThrow, vf10 / OnEnter with the
manager setup, CheckTransitions, the batches), the SyncedAnimManager placing both participants (HostSyncedAnim), the
clips KickThrow / React_KickThrow, the release at the hero clip's SyncedAnimReleaseEvent, the line fire's OnExit
releasing its WebLineEventManager (the line dissolves from the throw's first frame: rope flags 0x01 -> 0x03).

Checked against dev/yank-3 (throw at frame 5335): the manager puts the hero on the guest there too (participant
transforms 0.14 m apart from the first frame; Peter's actor reaches it in 8 frames from 1.1 m), so Trevor's 5 m slide
is the same code with a farther ped. Whether MSM2 picks the kick throw (kind 0x26) or the generic yank (0x5c) at 5 m
is the target's reaction record, not ported: the host always asks for the kick throw. STAND-IN.

Found on the way:
- A released guest must stay answerable: the layer refreshes every participant's transforms before a manager call.
  GuestProxy keeps the bot's last transforms and throws only if the manager asks a released guest's graph.
- The line's lethal hit (one-hit rule) killed the ped before the throw: no hit is sent while Y is held on the ground.
- HostWebStrike::exit passed next = 0 to the line fire's OnExit, which is MSM2's "no next state" (the manager and
  its lines stay, the graph rate is zeroed). Every hosted exit has a next state; none is a yank base, struggle,
  pull react or strike flight class (HeroStateSyncedThrow derives from HeroStateBase, data/re/rtti.tsv), so the
  manager goes. This also changes the exits to a melee and to the clip's window.
- After the release MSM2's react state goes on with the bot. STAND-IN: the bot's React_KickThrow plays on with its
  own root motion, then GTA's ragdoll takes the ped. It travels 12 m here; in dev/yank-3 the kicked enemy came down
  2.8 m away in a crowded room, so the flight is unverified.

Still not MSM2 in the throw: the request's source, the anchor modifiers, facing requests, camera, target lock (list
in syncedthrow.h). combat_check now records the game's video and cuts the sheet from it (--shot-gap, --shot-from): a
gamescope screenshot takes 0.2 s or more, too slow for a 0.5 s move.

## 2026-10-11 (11) the wall-stuck pose: what was tried, what is open

BotStateWallStuck is ported now (port/botstate, claude-webshooter round seven) but not hosted: HostEnemies::webWall is
still the stand-in. Session webwall-20261011-07* (RB x5 at a ped 1 m off the plaza wall), zoomed from combat.mkv: the
ped hangs head down, back to the wall, feet 2 m up, steady. The bot log shows `react_webbed_towall_vbc5c138d` for two
frames, then `react_webbed_wall_v82cee5da`: the first variant of each class's list (6 ToWall variants, many Wall ones,
hunter_clips.tsv), and the intro ends after two frames instead of its 14-frame clip.
- Tried and removed: setting the graph's direction tag 0x4548da6 (dev/webshot-5's value 0xa97bead5) before the
  request. The variant did not change, so the tag is not what picks it (or not alone).
- Open, in this order: (a) which variant MSM2 picks for ToWall and how Wall follows it (the pick is ResolveClip
  0x28f70b0 / 0x28f7d90: generator and VariantHistory; a take with a tall wall is needed, webshot-4 / 5 are kind 5 at
  a low obstacle with the Low clips); (b) why the intro ends early here (Bot::Phase::HitReact reads
  graph.current()->phase right after the request); (c) hosting the ported state: its Env is the graph's warp
  (WarpQuery / WarpTime), MoveBody and two arm sweeps, about 70 virtuals, most of them lookups.

## 2026-10-11 (12) the kicked ped's flight is the react graph's fly back; the bot host runs offline

New tool: `tests/host/enemy_host.cpp` (ctest `enemy_host`): HostEnemies over a fake World, no game. Two scenarios, the
wall stick and a thrown synced guest; a run takes about a second against 2 to 3 minutes for a plugin reload and a GTA
session. It found two defects on its first run:
- A clip-driven bot (Bot::Phase::HitReact) applied its clip's root translation but not its turn, so a clip that turns
  flew a circle (the released guest came back to within 0.2 m of its start). Fixed: the basis turns with the root
  (QuatToMat(root q) * frame); the same flight is then a straight 9.7 m.
- The wall clips' variants are drawn at random (the offline run picks other variants than the game session did, and
  ToWall and Wall are drawn independently): the "head down" pose of section (11) is one of six. Still open, (11) (a).

What MSM2 does after the kick (dev/yank-3, hooks re_* at frame 5366): BotStateSyncedHitReact ends at the release and
BotStateFlung starts with velocity (-13.8, 2.68, 16.9): 22 m/s at 7 deg up, along the horizontal from Peter to the
enemy (direction (-0.63, 0.77) against (-0.64, 0.77)), gravity 9.8, drag -0.5; the enemy hit a wall one frame later
(BotStateWallFlop), which is why it came down 2.8 m away. The values are the install's: the hunter's react graph has
a BotReactSyncedThrowNodeDef "YankGroundCloseRange" (ReactDriverName React_KickThrow, HostDriverName KickThrow) whose
OnRelease leads to a BotReactFlyBackNodeDef with ModifyDirectionData = FlybackModifiedDirectionSpeedBased
{OutgoingSpeed 22, OutgoingPitch 7, FlightGravity -9.8, FlightDrag -0.5}.

Host: HostEnemies::syncEnd(thrown) follows that connection in react_hunter.twam and launches GTA's ragdoll with the
node's speed and pitch away from the hero (section (10)'s "clip plays on" stand-in is gone). enemy_host: released with
(0.00 2.68 21.84) m/s, PASS. In GTA (session yank-gta-20261011-07*, Y held at a ped 3 m ahead): `web_line_fire:26
synced_throw:108`, ped dead at 1.66 s, launched at 21.0 m/s, 17.5 m/s after 0.4 s, at rest about 18 m away; sheet
looked at (Trevor lands the kick's end pose and stands up, the ped has left the frame). Ours: the flight after the
launch is GTA's ragdoll, not BotStateFlung (0x8341b0, not ported: its drag, wall flop, landing).

Noted for the request side (not done): the node's name says MSM2 picks the kick throw at close range only (the takes'
kicks start 0.7 to 1.3 m from the enemy; the host asks for it at any distance), and the synced throw node carries
AnchorPosType (+0xe0) / AnchorModType (+0xe4), which should replace the take's manager settings in syncedthrow.cpp.
Take dev/whip-4 recorded for the whip port (web_whip3.spec's target-side hooks; three whips at 3905, 5732, 6345).

## 2026-10-11 (13) the wall-stuck pose resolved: kind 5, the Low classes, the direction tag

Section (11)'s (a) and (b), answered with a probe in enemy_host (a fresh bot graph per request, the tag 0x4548da6 set
to each known value, the variant and its duration read back; the probe is not kept):

| class | no tag | 0xa97bead5 (the takes' front hit) | North 0x3444af63 | Up 0xfc9d388b | Down 0xc5de725a |
|---|---|---|---|---|---|
| React_Webbed_ToWall | c11140cd 0.27 s | bc5c138d 0.03 s | bc5c138d 0.03 s | b96dcc8c 0.43 s | c11140cd 0.27 s |
| React_Webbed_Wall | 9df2ba17 5.43 s | 82cee5da 0.03 s | 82cee5da 0.03 s | db8e806e 5.87 s | e49c8ae1 6.00 s |
| React_Webbed_ToWall_Low | 0800f3cd 0.23 s | 0800f3cd 0.23 s | d15c6e91 0.27 s | 0.03 s | 0.03 s |
| React_Webbed_Wall_Low | 43ea1178 5.97 s | 43ea1178 5.97 s | 39cb863e 6.20 s | 0.03 s | 0.03 s |

The tag picks the variant, the same one every time (no random draw). The tall classes are the Up / Down variants of
kinds 7 / 8 (BotStateWallStuck's OnEnter sets those tags) and are an empty one-frame clip under a front or back hit;
the Low classes are the ones with front / North variants, and they are what both takes play (kind 5). So the
"head down" pose was the tall class's default (= Down) variant, and the two-frame intro was the empty variant under
the front tag. "Low" is the body's place on the wall (feet on the ground), not the obstacle's height.

Host: HostEnemies::webWall plays kind 5: React_Webbed_ToWall_Low then React_Webbed_Wall_Low, the tag 0xa97bead5
when the ped faces off the wall, North (and the body turned to the wall, Directions 0x8960f0) when it faces it.
enemy_host checks both facings: variants 0800f3cd / 43ea1178 and d15c6e91 / 39cb863e, the intro 14 and 16 frames,
the body 0.165 m off the wall point, PASS. In GTA (session webwall-20261011-07*, RB x5 at a ped 1 m off the plaza
wall), zoomed from combat.mkv and looked at: the third shot knocks the ped back onto the wall, feet off the ground
for a moment, then it is held upright against the wall, slumped, arms across its chest, feet on the ground.
Still the host's own: the request (which ped sticks, the wall point; the kind is always 5), the height, no warp,
no web shell on the body. Still open from (11): hosting the ported state (c).

## 2026-10-11 (14) the verification run at e44d189: the 23 FAILs triaged

Run: `tools/verify_run.sh e44d189 4` as unit claude-verify, 35 sessions of testset.1011-0151, 17847 s: DIFFPASS 235,
PARTIAL 79, FAIL 23, ONCE 294, ZERO 375 of 1006 tests (data/scratch/testset-verify/e44d189/table.txt). The table's
"N/35" counts the sessions that ran checks, not the passes. Triage (a Haiku agent read each run's log; nothing rerun but
wam_picker_oracle_next once):
- An input file is missing (13; the standalone engine's and the offline tools' data, not regenerated since the
  reinstall): data/engine/ipl_active.txt (collision_query, map_probe_host, msm2_renderer_test, world_queries_host,
  world_queries_oracle), data/engine/audio/rel/manifest.json (ambient_audio_oracle, ambient_entity_oracle,
  audio_metadata_oracle), data/recordings/gta/weather_peek.json (ambient_live),
  data/recordings/gta/compose_job_scripted_{single,xfade,blend}/pre.bin (compose_bridge_*),
  data/engine/vehicles/cache/vehicles.tsc (model_handling_oracle). None is read by the Phase 1 plugin.
- Mismatches (5): aim_mode_replay (peter_wallcrawl, 294: "frame 4166 0x104c100 unused inner calls"; 0 of 35
  sessions pass), anim_swing (abilities_ground, 2: request +0x34; 28 pass), animgraph (peter_swing_launch, 4: variant
  pick history bytes; 6 pass), bot_react_replay (1: the CheckWantsSyncedReact run that needs 0x36a0db0, known since
  4979c989b), cloth_take (3589 of 9438: cloth transforms after the step).
- Crashes (4): launch_proc on beam_launch (abort: "0x28ccbe0 clip root motion not recorded"; the 8 sessions that ran
  pass), wam_picker_oracle_next / _query / _start (SIGSEGV after "82 action nodes, 132 variety ids").
- Registered wrongly (1): state_weapon_config was a difftest, so ctest handed the recordings directory to a tool that
  takes an asset path. Now a plain test of the typed config load.
Not looked into further: aim_mode_replay, anim_swing, animgraph, cloth_take, launch_proc, wam_picker_oracle (whether
they are the new test set's or older; the run before, 2026-10-04, had 9 FAILs on 499 tests).

## 2026-10-11 (15) a reference take for the air shot

HeroStateAirFire is ported (claude-webshooter, 10-10: 14 functions, state_air_fire_oracle) but not hosted: in the air
HostWebShooter's transition declines. Take dev/airfire-1 (peter_motorpool, 4034 frames): fight.py's new step
`jumprb@K*N` (a jump, then K taps of RB in the air) with re/specs/gadgets/air_fire.spec (the processor's and the
Local's OnEnter / OnExit, CheckTransitions, vf25, vf60, batch A, the step row 0x1222630, the listener, TM +0x688 /
+0x698), gadgets/shot.spec, enemyreact/health.spec and testset/state.spec. The first air shot enters
HeroStateAirFire at frame 3803, 19 frames into the jump. Next: the state in the air driver (HostAir has the pattern:
Processor::MeleeAir for the windup), checked by a replay of this take.

## 2026-10-11 (16) the user's feedback folder, batch 1, and what the side by sides showed

The user asked for videos of finished work in `~/Desktop/trevorswing-feedback/` (side by sides where MSM2 has an
original; only what is truly done). Tools: `harness/fight.py --video` (new: video.mkv of an MSM2 take and each step's
time in it), `combat_check.py`'s combat.mkv, ffmpeg hstack (MSM2 left, GTA right). MSM2 take dev/feedback-1 (combo,
finisher at frame 4751, generic yank at 5312, kick throw at 6491, with video).
Delivered: 01_car_strike_one_hit__gta_only.mp4 (session fb-car-20261011-10*: one X press, the car thrown 53.0 m,
engine health 0; sheet looked at).
Held back after looking at each side by side (data/scratch/claude/fb, not delivered):
- The finisher: MSM2's has a cinematic camera (close-ups, cuts), slow motion and flashes; the host stays on the
  follow camera at full speed. Next: the finisher's camera and time scale.
- The kick throw at 1.8 m: the GTA camera jumps to a close-up of Trevor for a moment at the throw's start (not seen
  at 3 m and 5 m). The state's camera calls are not hosted (syncedthrow.h).
- The melee: no usable MSM2 reference: in peter_motorpool the fight ends up between crates with the camera inside
  Peter. A reference needs an open spot (another save, or steering fight.py away from clutter).
- The vehicle spin (session fb-spin-*, a blista and a rhino): both lift and are thrown, Trevor stands idle
  throughout. Next: the hero's throw animation on it.
- The wall stick: no web on the body or the wall.

## 2026-10-11 (17) user verdicts on the car strike (feedback folder, batch 1)

- v1 (01_car_strike_one_hit__gta_only.mp4), user: "The video looks good. Can the window not break or something though,
  the side we kicked it on? The impact itself looks a bit weak".
- v2 (commit 440805e60: the struck face's glass, three dents, the nearest door, a camera shake; session
  fb-car-20261011-*, 51.6 m), user: "Yes new vid is way better."
- Asked, not to be built yet (user: "I am just asking, dont acc make em explode yet"): whether a weakened car could
  sometimes explode when struck. Answered that it can (the strike reads the vehicle's health before it zeroes it);
  nothing implemented.
- The explosion's timing, user: "at landing is good." Decided: a car that was already weakened before the kick is
  thrown as now and explodes where it comes down. Not built: the user's "dont acc make em explode yet" stands until
  they say to build it (asked).

## 2026-10-11 (18) a weakened car explodes where it lands (ours)

The user (after "at landing is good"): "for 1., kicks/punches can also weaken cars this way right? 2. good 3. yep":
only weakened cars, no chance, the hero not exempt, an ordinary GTA explosion. CrossGame::strike reads the vehicle's
health before it zeroes it: engine under 400, tank under 700 or on fire is weakened (a first kick zeroes the engine,
so the second kick of the same car explodes it); the vehicle gets a fuse (fuseTick, each hosted frame): once it has
been 1.5 m above the ground, its first contact or its return to 0.6 m after 0.3 s explodes it (EXPLODE_VEHICLE), or
8 s after the strike whatever happened.
Kept game (`combat_check.py --peds 0 --presses 1 --vehicle blista [--weaken]`, --weaken sets the engine to 300):
- fb-carx-20261011-*: weakened: moved 71.5 m, engine health -1177 at the end; sheet looked at: the car flies off,
  a fireball and smoke where it lands at the plaza's far end.
- fb-carh-20261011-* (second run; in the first a bystander walked into the kick and the car was not struck): healthy:
  moved 52.7 m, engine health 0, no explosion.
Delivered to the feedback folder as 02_weakened_car_explodes_on_landing__gta_only.mp4. User's verdict: "great, it looks
good." The session ended while this
was being written up (about an hour's gap); the two workers were resumed.

## 2026-10-11 (19) the Claude app was killed twice: a runaway test, and the cap that stops it

The user: "claude just closed itself again, see why". Evidence (journal, systemd-oomd, the user manager):
- 11:31:35 and 12:28:49: `systemd-oomd killed 333 / 254 process(es)` in `app-com.anthropic.Claude-<pid>.scope`,
  "memory used 66993283072 / total 66993283072 and swap used 120691113984 / total 133987753984 being more than 90 %".
  The scope's peaks: 41.6 G memory + 79.3 G swap (first), 42.1 G + 79.1 G (second, reached 2 min 24 s after the app
  started: 12:26:28 to 12:28:52, with 2 min 46 s of CPU). No kernel OOM kill, no core dump of the app.
- Everything an agent starts from its shell is in that scope (only systemd-run / heavy.sh jobs leave it).
- The whip worker's newest binary was `state_web_yank_generic_replay` (built 11:30:09, 85 s before the first kill);
  the second kill came two minutes after I resumed that worker, which reruns its work in progress.
- Reproduced under a cap: `systemd-run --user --slice=swarm.slice -p MemoryMax=3G -p MemorySwapMax=0` of that binary:
  "Consumed 855ms CPU time over 904ms wall clock time, 3G memory peak", result oom-kill. So it allocates about 3 GB a
  second without end; 62 G of RAM and 79 G of swap take it a minute or two.
Inferred, not proven: that no other process contributed (the journal does not list the scope's processes by size).
Lost: the two workers' in-flight turns (whip round seven's uncommitted files are in its worktree; the finisher
camera round five had committed nothing), and my own turn in progress both times. Nothing on main.
Done: `tools/capped.sh` (a transient scope in swarm.slice, MemoryMax 8 G by default, no swap): the same binary under
it at 2 G exits 137 in a second with the machine's memory flat. AGENTS.md has the rule; worker briefs carry it. The
built runaway binary is deleted; its source is the worker's uncommitted work, to be fixed there.

## 2026-10-11 (20) the finisher's camera: the fitted model is wrong live, the port is under way

claude-finisher round six hosted the finisher camera as a model fitted to one recorded move (Kill_v11 of
dev/finisher-feel-2); it stays on its branch, not on main. Live (the plugin built from the branch):
- fin-cam-20261011-133427, kill_v11: the camera behind the ped for 2 s with Trevor hidden, frames without a
  character, steps of 2.02 m / 45.8 deg in a frame. Diagnosed by the worker from the session's csv: the host picked
  camera clip 1 of 4 at random (MSM2 picks the one whose end facing matches the hero's: clip 4), and the blend ran
  3.5 times too fast on a step time divided by a time scale GTA had not reached yet. Both fixed on the branch.
- fin-cam2-20261011-134543 (after the fixes), kill_v20: the camera below the ground looking at the sky for most
  of the move; kill_v17: 48 deg in a frame. The model's start pose and one-shot reading do not hold for other moves.
So: no merge; data/gta/tuning/finisher_cameras.tsv deleted (the model cannot switch on); the finisher stays out of the
feedback folder. Take dev/finisher-feel-3 recorded with the hooks for a port (six finishers, five anim cameras,
cc_mupd 1228 calls, cc_anchor / cc_syncanchor 1139, cc_vf13 / cc_vf14 1111, cc_pickclip 56); round seven ports the
pick, the start pose and the mover's update from it and replaces the model. GTA and MSM2 were stopped after each
check and take.

## 2026-10-11 (21) the finisher camera: ported, right on one move live, the anchor is next

Rounds seven and eight (claude-finisher, unmerged): the mover's update, pose step, weight / ray step and look
direction are ported with exe oracles (1M cases each, 0 mismatches; rerun through tools/capped.sh) and replace the
fitted model; the camera clips are found in the install at run time (no generated table). I wired the mover's anchor
to the hosted melee manager's anchor (HostMeleeSynced::managerAnchor). Live (sessions fin-cam3-20261011-1440*, four
finishers, no fatal, no camera below the ground, steps up to 0.55 m / 5.2 deg): kill_v11 right (low and close, Trevor
in view throughout); kill_v13 an empty plaza for the whole move; kill_v23 right for a second, then both fighters out
of frame for about 1.5 s. Round eight's host test: with the take's anchor all five recorded moves are within 0.18 m
and 6.1 deg; with the hero's yaw as anchor Kill_v13 / Kill_v23 turn 180 deg. MSM2's anchor for Kill_v13 is 7.0 m
from the hero; the host's manager leaves it on him: the move's anchor modifier (SAAMFixedDistance and others) is not
hosted. Take dev/finisher-feel-4 recorded with cc_solve (558 solves of the manager, before and after); round nine
ports and hosts the anchor modifiers. The finisher stays out of the feedback folder until several moves are right
live. GTA and MSM2 stopped after each check and take.

## 2026-10-11 (22) the finisher's side by side delivered; the user: the finished ped is "just still"

03_finisher_kill_v23_sbs.mp4 (MSM2 dev/finisher-feel-3 from 109.2 s against session fin-fb-20261011-155003) went to
the feedback folder after the camera's merge (7d6a03605), with its known gaps listed. User: "The ped/npc thats getting
finished must also look like they do in msm, right now they're just still. This is known right". It was not known: I
had read the bot log (phase 1, react_kill_v23, joined 14 frames in, moved up to 3.13 m) as "the reaction plays" and
not looked at the ped itself. Larger frames of the session's video: the ped stays upright the whole move (arms out,
steps, a stagger), it is never taken down as MSM2's enemy is. Checked so far: melee_manager_host now records the
phases the bot host sends the ped's clip: 115 sent, 114 steps forward, 0.12 to 0.998 (new check), so the host does
advance the clip; the enemy dictionaries are loaded before any bot exists (HostEnemies::frame); react_kill_v23 is in
hunter_clips.tsv's bake (trevorswing@enemy0, 101 frames). Not yet known: whether GTA's ped shows the clip the host
sends (its time, its variant), whether the baked clip itself holds the takedown, whether the guest's variant is the
one MSM2 pairs with the hero's.

## 2026-10-11 (23) the finished ped: two causes, both on main; every bot reaction clip had been frozen

Worker claude-enemyfin, lead review and the live numbers in docs/log/claude-enemyfin.md; main cad32f240.
- (a) The guest never moved with its clip: the driven bot's GraphActor was not given the graph's root blocks
  (`setRoots`) and the manager's Motion was not asked for the guest (participant flags bit 7). melee_manager_host's
  Kill_v23 scenario checks it (the pelvis 0.88 m to 0.07 m, carried 2.5 m).
- (b) GTA never showed the clip time the host sent: GtaClipSink::setTimes set the phase on the secondary task slot,
  right for the player, but a taken AI ped runs TASK_SCRIPTED_ANIMATION as its primary task. Since the bot host
  exists every ped reaction (combo reacts, the kick throw's guest, the wall stick, the finisher) showed its clip's
  first frame and nothing else. Found with the worker's `sent/gta` pair in the enemy column (the phase sent and
  GET_ENTITY_ANIM_CURRENT_TIME): 0.22 .. 0.80 sent, 0.22 read. Now both slots; GTA reads one frame behind the sent
  phase (0.868 / 0.861).
Delivered 03_finisher_kill_v23_sbs_v2.mp4 (MSM2 dev/finisher-feel-3 from 109.2 s, session fin-ok-20261011-172703;
sheet of the delivered file looked at: the ped raises its arms, is flipped legs up, lands on its back and lies flat
with Trevor standing over it, at about the time MSM2's enemy is down; one empty view of about 0.4 s at the camera's
blend out, the known gap).

The other reactions looked at again with the clips running (plugin from cad32f240's content, kept game, sheets and
an enlarged strip looked at; the game stopped after):
- re-melee-20261011-173559 (2 peds, 6 X): react_combo_ground_1 runs 0.19 .. 0.96 on each ped, sent / GTA one frame
  apart; both die.
- re-surv-20261011-173618 (--survive, 5 X 0.4 s apart): ground_1, ground_2, ground_3, ender_ground_v3 in turn, each
  from its join phase (0.17 .. 0.18); the ped staggers at each hit and is thrown up and back by the ender.
- re-kick-20261011-173711 (Y held 1.6 s at 5 m): react_kickthrow 0.01 .. 0.43 on the ped; it bends over Trevor as he
  slides under, is turned over and leaves to the left (before: it stood with its arms up until the release).
- re-wall-20261011-173653 (RB x5 at the plaza wall): the intro 14 frames, then react_webbed_wall_low held with its
  clip running (0.003 .. 0.87 in 5 s); the ped slumps against the wall and its head moves. Hero states and the ped
  alive at the end as in webwall-20261011-073827 (the script's rc 1 is its "ped dead" count, the same before).
No fatal in any. Not done: the synced throw's guest has gap (a) still (its own proxy, HostSyncedThrow); the held wall
clip's end (what follows phase 1.0) was not watched; no MSM2 side by side of these four yet.

## 2026-10-11 (24) the user: "the ped is placed wrong ... he should be on trevors feet here but hes in front"

The frame the user sent (03 v2, Kill_v23): Trevor's flip kick points past the ped, which stands in the air beside him.
Measured (scripts kept in data/scratch/claude: rel_msm2.py on a take's nav_hero / wt_upd transforms, rel_gta.py on a
session's combat.csv, both in the hero's frame at the move start; ts_take.py / ts_windows.py for a take's global time
scale):
- MSM2 (dev/finisher-feel-3, the move at 9410): hero and enemy come down together, 0.12 m apart at frame 114, on the
  ground at 120. The take's global time scale is 1.0 for the whole move: Kill_v23 has no slow motion in MSM2.
- Session fin-ok-20261011-172703 (the delivered v2): the hero is down at frame 108, the ped hangs at 1.74 m until 114
  and lands at 138. The host's stand-in slow motion (every finisher impact, finisher_feel.h) ran frames 89 .. 113; the
  hero's clip went on at real speed (and gained 0.15 s more at the ramp in), the ped's clip at a fifth: 0.36 s apart
  from then on (hero phase 0.6052, ped 0.497 at frame 114).
Causes and fixes (e8c805d75, e58cc2295):
1. A synced guest advanced with the world's (scaled) frame time, the hero with real time (Ported::step divides by the
   feel's scale). The guest of the hero's move now advances by the hero's frame time (EnemyHero::dt). Offline:
   melee_manager_host runs Kill_v23 again with the world at 0.2 on frames 88 .. 113; the phases sent to the ped are
   the plain run's (difference 0.00000).
2. The host's frame clock (FrameClock, a six-frame average) averaged GTA's scaled frame times, so the world's dt took
   six frames to follow a slow motion and the hero's real-time dt was up to five times too large meanwhile. It now
   averages real intervals (GET_FRAME_TIME over the scale the last tick set) and applies the scale after. Live:
   host_dt follows the scale in the same frame, the hero's phase step stays 0.005 a frame through the window, and the
   stand-in's window is 28 frames (0.5 s of real time) where it was 20.
3. The stand-in gave Kill_v23 and Kill_v13 a slow motion MSM2 does not have (the takes: scale 1 throughout): the two
   are excluded by hero class (FinisherFeel::NoTimeScale, a labelled stand-in until the event's poster is ported).
   Seen in the takes and not selected per move: Kill_v25 0.5 for 13 frames then 0.25 for 29, Kill_Air_To_Ground_v1
   0.25 for 32, Kill_v6 0.15 for 20, Kill_Heavy_v1 0.2 twice, Kill_v11 0.05 twice.
Live after the fixes (clean plaza; fin-sync-20261011-190403 with the slow motion, fin-v3-20261011-190736 without):
hero / ped height 0.82 / 1.40 at frame 108, -0.09 / 0.18 at 120, on the ground 0.27 m apart at 132 (MSM2 1.12 / 1.07,
-0.13 / -0.11, 0.26 .. 0.35 m). Sheet of the new side by side looked at (16 frames from 1.2 s): the ped is lifted,
Trevor and the ped tangle in the air and come down together, he ends on top of it, the rows match MSM2's. Delivered as
03_finisher_kill_v23_sbs_v3.mp4.
A wrong turn worth knowing: three runs after the fix showed the script's ped ALIVE. The plaza had not been cleared
this boot and the finisher had picked a passer-by (ctl_out.txt's `melee_hit ... ped=` is not the script's ped, and the
enemy column's ped id differs): clear the area before every finisher run.
Still off (worker claude-syncanim round eight has the numbers): the live hero stays 0.5 .. 0.6 m low through the
airborne part (1.2 m where the take's rises 1.74 then holds 1.40; MSM2's hero leaves the ground at frame 50 and reaches
the clip's height within six frames, ours moves by per-frame deltas), and from frame 75 MSM2's pair sits 0.3 .. 0.4 m
below the offline host's (the manager's anchor kind / mode events during a move are not delivered). Kill_v13 live: the
hero passes through the ped (0.07 m) where MSM2 keeps them 0.84 m apart or more.

## 2026-10-12 (25) light-compute mode: IDA, the Web Whip's review, what waits for a game

IDA. The Ghidra project was imported with -noanalysis (re/decomp.sh decompiles single functions on demand), so the
project never had cross-references: "who calls / who posts this" was answered from rawcalls / riprel tables or not at
all. data/re/ida/msm2.i64 is IDA 9.1's full auto-analysis of the install's Spider-Man2.exe (192 MB), started
2026-10-12 17:53 as one nice-19 process capped at 16 GB (unit claude-ida-analyze; the database lives under data/, the
exe is a link to the install). re/ida.sh (query script re/ida/query.py) asks it without modifying it: xrefs, callers
to a depth, Hex-Rays decompilation into data/re/ida/decomp, strings with their references; a reference from a vtable
slot is printed with the RTTI table's class and slot (data/re/rtti.tsv). One IDA process at a time (flock), 12 GB cap.
The analysis: 838,328 functions in 2,286 s of one core (38 min), the saved database 2.9 GB; a question takes about
11 s (the database is unpacked and thrown away each time).

What it answered on its first day, and what it did not (the user asked whether it is useful):
- Useful, small: "nothing refers to 0x7c6640" (the one function that forwards a TimeScaleStartEvent from another
  actor; with a rel32 and an immediate scan of the image agreeing), the read of a clip event record in 0x2938e10
  (Hex-Rays: a u16 at +12), the chain from WAMHeroStateType_Synced's vtable through its constructor 0x19509e0 to the
  type descriptor at .data 0x9ac9b30 with each vtable slot named from the RTTI table. Hex-Rays' output is easier to
  read than Ghidra's here (typed loads, no "Could not recover jumptable"), and callers through vtables and data tables
  are one command; Ghidra's project has none of that.
- Not what cracked the slow motion (docs/re/finisher-feel.md section 16): that was the event key's nine places in
  the image (a numpy scan of data/re/image.npy), seven small Ghidra decompilations, and a byte scan of the install's
  assets for the key and the prius type hash. IDA's part was to rule the forwarder out.
- Answered, and this one is IDA's: who gives a WAMActionNodeDef without a serialized HeroStateType its object
  (Peter's finishers, StealthKill, ParryAttack, BackAttack, WebYankAttack, BlockBreaker: the key is absent in the
  asset; 0x1108c30 reads [def+0x258] unguarded; two worker rounds called the host's object a stand-in and the takedown
  recon found "the constructor stores 0 and SetDefaults does not touch it"). The static initializer 0x24e070 registers
  a default type for the member: sub_1430BC540(registry 0x14c14e4b1, .., 0x4e24ef8e WAMHeroStateType_Synced,
  0x561ec3a3 WAMActionNodeDef, 0xd063379a HeroStateType), and the member's default initializer 0x288c420 (reached from
  0x2882d80 <- 0x287ea10 and a table of 11 entries at .rdata 0x94f15c8) looks that type up (sub_1430BC3C0), constructs
  it (sub_1430BD460) and stores the object at +0x258 and its type at +0x260. So an action node without the key carries
  a default-constructed WAMHeroStateType_Synced: the object HostWam builds for the finisher actions (class default
  image, anchor kind 1 / mode 2 since claude-syncanim round eight) is MSM2's own, and the same holds for every other
  action node without the key, the stealth kills included. The path: the two hashes' places in the image (11 and 4),
  Hex-Rays on the three small functions holding both, `re/ida.sh callers`. (The same mechanism gives a
  TimeScaleStartEvent its Data: 0x2fb95c0 with 0x659a8191 / 0x9d6333d3.)

The slow motion's source (section 16 of finisher-feel.md): clip events, hidden from three worker rounds by a u32 /
u16 error in two event readers. claude-finisher round eleven (running) fixes the readers and hosts the events in
place of the stand-in.

Stealth takedowns: claude-takedown round one's recon is in docs/re/takedown.md on branch claude-takedown (f4c2adff8,
not merged): the takedown is the same X tap on the WAM graph (IsTargetStealthable 0xfd8450: behind the target, its
kAwareOfHero flag clear, within 3.1 m), then HeroStateMeleeSynced with Stealth_Kill_v1 .. v4 / React_Stealth_Kill_v1
.. v4, all nine pairs already baked; the host closes it today by flagging every ped aware. Perch / wall / ceiling
takedowns are five other hero states behind a stealth POI manager (deferred). Checked by the lead against the raw
graph asset: the HeroStateType key is absent on those nodes (data/scratch/claude/wam_nodes.py).

Web Whip, round eight (claude-yankport, stopped by the pause, then finished its log): reviewed offline, the numbers in
its log's "Lead review of round eight" (oracle 18M cases 0 mismatches, replays, webwhip_host ok, 5 of 5 lead mutants).
Two findings of the review:
- The takes run at 60 Hz (dev/whip-4 frames 3900 .. 4100: recorded game dt 0.01546 s mean; data/scratch/claude/
  take_dt.py), the round's test stepped at 1/30 s and fitted its clip lengths to frame counts: 3.9 s and 0.5 s where
  the real phases are about 1.95 s and 0.15 .. 0.2 s. Round nine (running) replaces the fitted clock with the hero's
  real graph instance and tests at the takes' dt.
- The whip's hero classes bake: a staging run of anim/bake_classes.py from that branch (system python3: data/venv has
  no scipy since the reinstall; 14 min of one nice-19 core; 973 classes, 9135 clips, 5 dictionaries, 11 GB with its
  intermediates, deleted after) wrote websling_spin_yank_whip (9 frames), websling_spin_throw_whip (52),
  websling_spin_yank (15, two variants), websling_spin_throw (71), _throw_fast (22), _prepare (45), _spin (32),
  webyank_intro_2h (16), websling (13). The shared bake and the GTA install are not updated yet.
Not run, waiting for a game: the whip from the pad (GtaWorld::disarmPed has never executed), the kick throw's guest
with the root-block / Motion fix (not written: no way to look at it), Kill_v25's lens curve and the wall pull of the
finisher camera, the placement of the finisher moves other than Kill_v23.
Workers running: claude-yankport round nine (above), claude-takedown round one (recon of the stealth takedowns,
docs/re/takedown.md: reading only).

Later the same day (still light mode; each item's numbers in its worker's log under "Lead review"):
- claude-finisher round eleven + the lead: the slow motion runs from the clips' events (finisher_feel_host: the nine
  windows of Kill_v11, Kill_Heavy_v1, Kill_v6, Kill_v25, Kill_Air_To_Ground_v1 against the takes, starts within 2
  frames, lengths and lows equal; Kill_v13 / Kill_v23 none). Read with IDA and hosted by the lead: the channel
  filter 0x10b7ac0 / 0x10b7090 (an unnamed TimeScaleStartEvent of the hero or a Camera actor goes to kHeroMeleeKill
  when the move's KillsTarget is set) and the cancel 0x2daf240, which is also the melee manager's TimeScaleClear at a
  move's start and end (finisher-feel.md 18). Branch claude-finisher, head 15cd49483.
- claude-yankport round nine: the whip on the hero's real graph, dev/whip-4's three whips frame for frame at the
  takes' dt on a regenerated peter.tsag. Branch claude-yankport, head 3064e0259.
- claude-takedown round two: the ground stealth kill offline end to end; every action node without a HeroStateType
  gets MSM2's default Synced object (BackAttack was a fatal on main before). Branch claude-takedown, head 8c7aa0d47.
- claude-hitpause round one (running): recon and port of the hit pause, starting from claude-finisher.
- Tools committed on this branch: re/ida.sh, re/image_find.py, assets/scan_assets.py, assets/clip_events.py.
The merge, when the heavy part is allowed (one headcheck each, or one for all four rebased in a row): claude-phase1
(tools, logs), claude-finisher, claude-yankport, claude-takedown, claude-hitpause. Hand conflicts expected in
anim/graph_data.py clip_events (finisher: the u16 offset; yankport: new event types and the marker), an event reader
(port/assets/assets.cpp against port/animgraph/graph.cpp: different files, check together), wam.{h,cpp} (finisher:
moveKills / timeScaleClears; takedown: the default state types, awareness, takedown flags), ported.cpp (all four,
small), finisher_feel.h (hitpause on finisher). Then: peter.tsag regenerated once (anim/graph_data.py, 1 s), the bake
(anim/bake_classes.py, about 15 min of one core, system python3), the GTA install of the new dictionaries, and the
live checks each worker lists.

## 2026-10-12 (26) heavy runs again: the merge, the bake, the first live runs of the day's work

The user lifted the light mode. The four reviewed branches were stacked (finisher on phase1, yankport on that:
one conflict in anim/graph_data.py clip_events, the u16 offset kept with the whip's marker; takedown on that: the
host tests' CMake list), built whole, tested (117 of 128 related tests; the 11 others: six time out under -j 8, two
need data/engine/ipl_active.txt from a running game, wam_picker_oracle's old segfault), and merged as one
(feb00de04), then ranged targeting round four (4edeb240f) and the web lines (9207c173c). peter / miles / hunter
.tsag regenerated with the fixed parser (peter: 18,134 events). The bake: 11 min of one core, 975 classes after the
whip's perk classes were added to it (they are named by the skill config since the whip reads it at run time; the
first bake of the day lacked them); a cold boot picks the dictionaries up.
Live, clean plaza each run (CLEAR_AREA and CLEAR_AREA_OF_PEDS before every session):
- Slow motion per move (fin-ts-*, fin-ts2-*, fin-web-* of 2026-10-12): Kill_v11 windows at +13 and +88 frames with
  the hero at real speed, at +13 and +128 after the hero was put on the scaled clock (MSM2: +12 and +128); Kill_v6
  +55 / 19 frames / 0.15 (MSM2 +53 / 20 / 0.15); Kill_v26 a dip to 0.05 with a long ease out (its clip: BlendIn 0.3,
  Duration 0.01, BlendOut 0.8); Kill_v16, v17, v14, v15 one window each; Kill_v13 none; Kill_v23 12 frames at 0.09
  when its camera pick is cam1. All peds dead, no fatal in 40 finishers. The first session after a plugin reload
  shows a spurious 8 frames at half the frame time at the move's start (not seen in later sessions).
- Stealth kill (td-20261012-2051..2052, combat_check --back): X 2 m behind a back-turned ped: `evt wam_start` path
  ends in node 96, Stealth_Kill_v1 twice and v2 once with React_Stealth_Kill of the same variant, the ped dead at
  3.0 .. 3.9 s, no fatal. Sheets looked at: v1 kicks the ped's leg out from behind, it drops to its knees and is
  struck down; v2 pulls it down from 2 m; MSM2's close camera plays in both.
- Web lines (fin-web-20261012-205520, Kill_v23): strands from Trevor's hands to the ped's chest through the flip and
  the slam; released strands trail on the ground about 2 s (the manager's rule; ours for this move's cine web).
- Web Whip (whip-20261012-2120..2122, combat_check --armed, Y held 1.6 s at 5 m): web_line_fire 26 frames, web_whip
  103 .. 104 frames (1.72 s; the takes 1.87 .. 1.92 s with their slow motion), the ped alive without its pistol, no
  fatal. Two faults found on the way: the test ped did not hold its pistol (IS_PED_ARMED 0 without
  SET_CURRENT_PED_WEAPON: the host then rightly chose the kick throw), and Move::WebWhip was missing from anim.cpp's
  onGraph list (the hero kept the line fire's last pose although the graph played 0x1987511d). After both: Trevor
  plays websling_spin_yank_whip and websling_spin_throw_whip, a web line runs to the ped (sheet looked at). The ped
  itself stands still and the weapon's flight was not looked at closely: the target side is the next round.
- Hit pause: take dev/hitpause-1 (hit_pause.spec, the lead's): 16 applies of 0.033 .. 0.1 s, hero and target
  together at an impact, a shorter target-only one about 16 frames later; the countdown on real time; and the
  freeze is the clip time: the manager's clip time of both participants stands still on frames 3980 .. 3983 and
  steps again at 3984 (data/scratch/claude/hp_clip.py). claude-hitpause round two wires it.
Delivered: 04_finisher_kill_v11_slow_motion_sbs.mp4 (MSM2 dev/finisher-feel-2 from 29.19 s against session
fin-ts2-20261012-205101; an 18-row sheet looked at: the handstand kick, the pop-up, the spin kick and the fall line
up row for row; MSM2's side is cluttered).
Not done today: the takedown's MSM2 reference (above), Kill_v25 and Kill_Heavy_v1 and the air-to-ground finisher
live (they did not come up / need a heavy or an airborne start), the kick throw's guest fix.

Later on 2026-10-12, each with its numbers in the worker's log under "Lead review": the hit pause merged and live
(hp-20261012-213832 / -213847: the hero's clip holds 3, 4, 4, 5 frames on the four hits of a ground combo); the
whip's target side merged and live (whip2-20261012-221530 / -221545: the ped dead at 1.66 s, the pistol held above
Trevor through the yank and thrown); ranged targeting round five merged (six oracles at 1M cases, 0 mismatches; a
surviving lead mutant on the query cap 0xc0, which the scenes never reach).

User, 2026-10-12 late: 04 (Kill_v11 slow motion) "the clip is great. passed."; the stealth takedown stays ("Keep
takedown"); the awareness rule "Thats good."; workers are Opus from now on, five at a time not counting the lead; and
a memory limit on the Claude app was approved ("give a generous limit ... just ensure it doesn't become a
bottleneck"): MemoryMax 48G, MemorySwapMax 20G, OOMPolicy=continue on app-com.anthropic.Claude-*.scope by a user
drop-in (the scope's normal peak over two days was 30 GB / 7 GB; the two killed scopes had reached 45 GB / 85 GB;
OOMPolicy was `stop`, which would have closed the whole app at the first kernel kill inside it). Applied to the
running scope by daemon-reload and read back from the cgroup.

## 2026-10-12 (27) the user's four decisions; the focus bars always full

The user on the scope audit's questions: "1. real spin, ours on msm animation. 2. always full 3. Yes its good 4. Yes!"
(1 the spin on people is a real swing round on the web and a throw, ours on MSM2's hero animation: with
claude-yankport, round eleven; 2 the focus bars; 3 a struck car explodes at its landing only when already damaged,
confirmed as it is; 4 gunmen fire on MSM2's attack timing, confirmed as it is). AGENTS.md "Phase 1 decisions".

Decision 2 in the host. OURS, by the user's choice: HostFinisher::refill (AddFocus, flags 0, until every bar is full)
runs after the trackers' batch update of every WAM frame while g_focusFull (default on; ctl `focus_full 0|1`). The
spend of a finisher stays MSM2's (MoveStarted, -100 x level) and lasts until the next frame. Deleted with it: the
reward stand-in (3 a hit, 2 more a kill: HostFinisher::reward and its loop in HostWam::deliverDamage), the ctl command
`focus <amount>` with g_focusGain, combat_check's `--focus`, FinisherInstall::energies (LoadEnergies stays in
port/assets with its config check). MSM2's reward path (0x1093480 / 0x1093820) and decay (0x10f41f0) are not hosted
and need not be.
Check: finisher_press_host scenario 6 (full after the rule's first frame, Y+B picks a Finisher without a fight
before it, MoveStarted leaves 2 of 3, the next frame 3 of 3, AddFocus's full-bars event posted); the rig's other
scenarios turn the rule off and set the bars themselves. Lead mutant (the refill call off): the test fails. The six
host tests around it pass (melee_manager, webwhip, takedown_press, finisher_press, hit_pause, finisher_feel). Live
check (Y+B on a fresh ped without a fight): with the next game session.
Live (the kept GTA of 23:25, the plugin of 689e57628): fin-full-20261012-233055, Y+B on a fresh ped with no focus
given and no fight before it: FinisherGround in melee_synced for 273 frames, the ped dead at 4.58 s, no fatal; the
sheet (27 frames, looked at) shows the jump kick, the web pull and the ped down. The two runs before it (-232925,
-233007) also started a finisher at once but on a cop: four cops stood on the plaza, and CLEAR_AREA /
CLEAR_AREA_OF_PEDS / CLEAR_AREA_OF_COPS leave them. combat_check.py now empties the scene itself (maxwanted 0 and
`delete` of every ped `peds 60` lists) before it spawns.

## 2026-10-12 (28) a readable MSM2 fight take: thin the crowd first; the stealth takedown's reference

dev/whip-5's four whips, looked at as sheets: all unreadable (a dozen hunters, a brute and a truck round Peter).
dev/thin-1 (peter_motorpool, video, hit_pause.spec + finisher_feel.spec + the nav hooks; plan fight:100, whip,
x@0.4*4, whip, x@0.7*2, finisher): 100 s of combos first. The fight drifts out of the crates onto open concrete, so
video 103 .. 125 s is a crowd fight on open ground with a clear camera, and by 141 s one hunter is left, calm, his
back to Peter: the X of step x@0.7*2 (record frame 11220, video 141.23; the move's camera starts at frame 11259) is
a ground stealth takedown, alone on open ground. The finisher step after it found only bodies. For the next take:
fight:60 .. 80 leaves a few enemies for the steps that need a fight.
The takedown against ours (kept GTA, combat_check --back, nine runs: v3 x5, v4 x2, v2 x2, v1 never): MSM2's is
Stealth_Kill_v3 by its shape (the dive past the shoulder, up on the shoulders, the flip, the slam, the low pose).
Diagnostic side by side data/gta/sessions/td5-20261012-233906/takedown_v3_sbs_diag.mp4 (sheet of 24 pairs looked at):
the same move on both sides, ours about 0.4 s early in my cut (the MSM2 start is a guess from the video, not from a
hook). NOT ready for the feedback folder: MSM2 webs the downed hunter to the ground (a web net over the body, Peter
holds the low pose and the line for about 2 s); ours has no web. The stealth kills carry companion clips for it
(…_web / …_webcocoon / …_camera / …_thug next to the hero clip), the same family as Kill_v23's web actor
(claude-weblines round two): its next round.
One hit on two peds (twoped-20261012-233129: dead at 2.35 s and 2.87 s, no fatal): the first ped staggers for over
a second before it falls. Whether MSM2's enemy does the same when a first combo punch kills it needs a reference
(thin-1's open-ground fight has kills by punches; not yet matched to hooks).

## 2026-10-13 (29) the night's merges; feedback clips 05 and 06; what runs next

Merged since section (28), each reviewed (oracles rerun, mutants of mine, a live pass) in the worker's log:
claude-yankport eleven and twelve (the web throw of vehicles and people), claude-weblines two and three (cine webs,
the web blanket's first cut), claude-rangedtarget six to eight (the pipeline and collider hosted, the held-Y fatal
fixed, the tap's kick), claude-hitfx one and two (lens kick, tracking, impact sounds), claude-animdata one (TSAG0005).
The last four rounds were stacked in this tree and looked at in one cold-booted GTA (sessions s4-*, wt-*).
Lessons of the night: fight.spec whole in a union takes MSM2 to 2 .. 5 fps (its react-graph hooks); the vehicle web
throw started with no button on main for about two hours (a worker's own whole-traversal test found it, my live
check held Y and could not); a pulled tank counted as a vehicle hit on the hero.
Feedback folder: 05 (car, Rhino, Maverick web throws; sessions wt-blista / wt-rhino / wt-maverick-20261013) and 06
(the ped's web throw; wt-ped-20261013), both ours on MSM2's hero animation, sheets looked at; README updated with the
user's decisions and the takedown's state.
Running (five Opus workers): claude-animdata two (the attack tags' target, the dropped clip event types),
claude-weblines four (the WebBlanket component: the takedown's net, the web-to-wall's webbing), claude-hitfx three
(replay of dev/hitfx-1, rumble and sound against MSM2, the knock-out's hero side), claude-rangedtarget nine (the RB
web shooter on MSM2's targeting, the web-to-wall's decision), claude-yankport thirteen (the kick throw's 108 against
119 frames, its close camera, the ped's reaction to a killing ordinary hit).
GTA and MSM2 are stopped, both locks free.

## 2026-10-13 (30) 01:00 .. 03:20: the second wave of reviews; feedback clips 07 and 08

Merged, each with its lead review in the worker's log: claude-weblines four and five (the web blanket visible, then
MSM2's own setup / issue / collect / update ported: the takedown's net and the wall's), claude-rangedtarget nine and
ten (the RB shooter on MSM2's pick, the wall check 0x4b2810, the knock-back of a ped webbed in the open, the firing
state), claude-hitfx three (the replay of dev/hitfx-1, the death voice at an ordinary kill), claude-yankport thirteen
(the unsynced death at a killing ordinary hit, the kick throw's direction variant: 120 frames), claude-animdata two
(the attack tags' target and the user's facing, clip event queries that throw, TSAG0006).
Takes: dev/webwall-1 (the web-to-wall with video, 56 fps; the worker's spec list stalled at 24 fps and was refused).
Feedback folder: 07_stealth_takedown_v3_sbs.mp4 (dev/thin-1 141.78 s against n5td3-20261013-020035, the ported net)
and 08_one_hit_three_enemies__gta_only.mp4 (onehit3-20261013: dead at 0.50, 1.25, 2.10 s). The web-to-wall has a
diagnostic side by side (n5wall3-*/webwall_sbs_diag.mp4) and stays out: ours sticks about 0.7 s sooner and the wall's
kind is still always the low one.
A question to the user: a ped webbed down without a wall dies at the third tap under the one-hit rule.
Running: claude-animdata three (defect 15, the swing kick's target, FinalizeMotionEvent), claude-yankport fourteen
(throw leftovers, defects 8 and 45), claude-rangedtarget eleven (the wall finder, the stick's order), claude-weblines
six (the web on a ped webbed in the open, the blanket's hints, defects 27 and 28), claude-hitfx four (the just-frame
tracker, the ender's early kick, AlertedIdle: defect 12). GTA and MSM2 stopped, locks free.

## 2026-10-13 (31) 03:20 .. 04:50: the third wave; feedback clip 09

Merged with lead reviews in the workers' logs: claude-hitfx four and five (AlertedIdle: defect 12 fixed on the host,
live 5.0 s of the alert stance then aggrostand_to_stand; the just-frame tracker, its sweetener live on a timed press;
the swing kick's and air melee's strikes; dev/hitfx-2 recorded twice, the second time with all 24 hooks),
claude-rangedtarget eleven (the web-to-wall in MSM2's order), claude-weblines six (the web shell and the net on a ped
webbed in the open), claude-yankport fourteen (round thirteen's kill path corrected: only a reaction without a
follow-up is skipped at a kill; defects 8 and 45 decided as MSM2's own).
Feedback folder: 09_bullet_dodge__gta_only.mp4 (bdodge-20261013-022319: two gunmen, B 0.45 s after each ranged
warning, 7 of 8 shots dodged, health 1100 -> 1013; threat_check.py records video now).
Harness: combat_check has --tail, --timed, --object / --object-dist, --vehicle-dist, --whip-rb and empties the scene
itself.
Running: claude-animdata three (defect 15, the swing kick's target, FinalizeMotionEvent), claude-rangedtarget twelve
(the wall finder ported, the try-fire hosted), claude-hitfx six (replays of dev/hitfx-2, then MSM2's combat camera
mover: more than one round), claude-yankport fifteen (the kill gate's oracle, the generic hit reacts), claude-weblines
seven (the shells' own rules and skinning, the blanket's hints and surface entity).
GTA and MSM2 stopped, locks free.

## 2026-10-13 (32) 04:50 .. 09:30: the fourth wave; MSM2's fights are framed by its combat camera

Merged with lead reviews in the workers' logs: claude-weblines seven to nine (the FullShell wrap on a webbed ped;
the blanket's follow / pose / limit ported, nets on a vehicle follow it; the drawer's budget rule),
claude-rangedtarget twelve to fourteen (WallHitTrajectoryCheck, the wall setup, the request builder ported;
BotStateWallStuck's port hosted: wallstuck.h), claude-yankport fifteen to seventeen (the synced start 0x4ba8e0
ported and hosted; the ender's fly back by the clip's root motion; kill.spec fixed, kill_health.spec),
claude-hitfx six to eight (replays of the just-frame tracker and the attitude; the track event in the graph data;
five functions of Camera2::CombatCameraMover ported, nothing hosted).
Findings that change the picture:
- MSM2 frames its fights with the CombatCameraMover (dev/hitfx-3: ccm_solve from record frame 3410 on); the host's
  follow camera in a fight is not MSM2's. The port is under way; nothing is hosted until the whole update replays.
- The tall wall's head-down pin is a fallback variant, not MSM2's pick (four graph tags from 0x69cb80 / 0x69cfd0 are
  not set); my "it is MSM2's tall-wall stick" of 05:30 was too strong.
- No take shows MSM2's enemy killed by an ordinary hit yet: dev/kill-1 had no kill; dev/kill-2 (with
  kill_health.spec, which sets a hunter's Health to 1 after its first synced reaction) is recorded and unread.
- The motorpool's fight never ends by fighting (330 s tried); fight.py has leave:S and walk:S now. dev/hitfx-6
  (fight:40, leave:25, wait:25) has the camera's switch back and the attitude's 5 s (frames 6700 .. 7000).
Workers: four ran out of context after 8 to 13 rounds and handed over; fresh workers continue on the same branches.
Takes of the night: dev/thin-1, hitfx-1 .. 7, webwall-1, kill-1, kill-2.
Running: claude-animdata three; the combat camera (claude-hitfx nine: the take's spec, the blender, vf13);
claude-rangedtarget fifteen (the wall's variant tags, the try-fire, the window); claude-yankport eighteen (dev/kill-2,
the fly back executor, the generic hit reacts); claude-weblines ten (the web status' decay, the deactivate event,
Kill_v6). GTA and MSM2 stopped, locks free.

## 2026-10-13 (33) 09:30 .. 13:00: two things I had told the user were wrong; feedback clips 08 again and 10

- A kill by an ordinary hit: dev/kill-2 (kill_health.spec) has one, record frame 3718: MSM2 runs the death animation
  (React_Knockdown: the enemy thrown back about 3 m, the ragdoll at the clip's event 30 frames on), not "limp at the
  hit, pushed 3 .. 6 m/s", which I had merged in claude-yankport thirteen and shown the user as clip 08. Ported and
  hosted (round eighteen); the first live run was a fatal in the plugin's log line (HostEnemies::row), fixed; the
  offline rig calls row() and status() every frame since round nineteen. Clip 08 replaced, with the correction in the
  README.
- The tall wall's pin: MSM2's pose tags (0x69cb80 / 0x69cfd0, ported in claude-rangedtarget fifteen) pick the Upright
  variants for a standing ped; the head-down hang I had called MSM2's was the bake's fallback. Live the ped is held
  upright in the net, back or face to the wall by how he stood. Clip 10 (web to wall, side by side with dev/webwall-1,
  lined up by the first tap) is in the feedback folder with what differs written out.
Also merged: claude-weblines ten (the wrap's 3.5 s after one hit), claude-hitfx nine and ten (the camera specs, the
attitude's phase A time, the context blender's blend and Solve whole replayed on dev/camera-1 .. 3), claude-yankport
nineteen (the synced guest's hit pause share).
Takes: dev/camera-1 .. 3 (the mover's whole 0x1130 bytes; none has a fight's end), dev/webtap-1 (the RB tap's read:
re/specs/gadgets/weapon_input.spec; the spec needed `img+0x...` and its own label beside shot_target3.spec).
Running: claude-animdata three (since 03:10); claude-combatfix one (defects 18, 21, 20, 22); a fresh worker on
claude-yankport (the four reaction ports), on claude-rangedtarget (the shot's timing), claude-hitfx eleven (the
camera's blender and vf13). GTA and MSM2 stopped, locks free.

## 2026-10-13 (34): three rounds merged (air combo data, lock-on, the blender's ports); takes camera-4..6; five workers

Main d94bedc16. Each round has its "Lead review" in its own log.
- **claude-animdata round three**: the air combo, the swing kick's target, FinalizeMotionEvent / AllowFiringEvent, the dodge manager's
  recovery. Graph files regenerated and installed (TSAG0006). Live: X in a jump with nobody and at a ped at 1.6 m; four ground starts and
  a turn-around (combat_check's new `--sticks`). PENDING row 15: no reproduction; the user's look decides.
- **claude-combatfix round one**: the buffered press is dropped while the aim trigger is held (row 21), the aim variables (row 22, was
  stale), X in a jump at a ped on the ground (row 18, narrowed). **The passive lock's host stayed out** (my call): without the emotes it
  only made X a dead button near people out of view. The port and its oracle are on main.
- **claude-hitfx round eleven**: BoomMix 0x9c8da0 and the collision source's channel 0x9cf4c0; the blender's blend replays through the
  port alone on three takes. Nothing of the combat camera is hosted yet.
- Takes recorded (lead): dev/camera-4 and dev/camera-6 (launchers, air combos, finishers; 60 fps), dev/camera-5 (the hero leaves the yard:
  the combat camera's wanted byte drops at frame 5001; the fight itself does not end there either: the spider sense still flashes in the
  video's last 20 s).
- Workers running: enemy reactions (claude-yankport round twenty), the web shooter's shot timing (claude-rangedtarget round seventeen),
  the combat camera's put, selection and host (claude-hitfx round twelve, fresh), the air melee into a ped in the air and
  HeroStateMeleeIntoCollision (claude-combatfix round two, fresh), the knock-out's sound and rumble against MSM2
  (claude-audio-combat, fresh).
- Machine after the merge: GTA and MSM2 stopped, both locks free, scratch c5 / r3 deleted.

## 2026-10-13 (35): six more rounds merged; the takes hitaudio-1..3 and jumptoair-1; fight.py's launcher steps

Main 2174bd103. Each round has its "Lead review" (rerun tests, my own mutants, live lines) in its own log.
- **claude-yankport twenty and twenty-one**: BotStateDeathAnimGame ported and hosted (a killed ped takes the knock-down's first pose on
  the contact frame, with blend 0 under the hit pause, and goes to the ragdoll at the clip's AnimRagdollEvent through the ported gate);
  the fly back's executor 0x4b30c0 ported and hosted. Live y20-*, y21-*.
- **claude-rangedtarget seventeen**: the weapon states' poll and MSM2's tap rule (RB fires when it is up again within 0.25 s; a longer
  hold does not shoot), press to shot 8 / 6 frames as dev/webshot-5, the wall window's countdown. Live r17-*.
- **claude-combatfix two**: X in a jump at a ped in the air is HeroStateMeleeAir with a target on MSM2's MeleeManager (no fatal any
  more). Live c2-launch (combat_check's new `--launch`). It is not MSM2's follow-up after a launcher: that is HeroStateJumpToAirTarget
  (A while the launched target has WAMTarget bit 3), in work.
- **claude-audio-combat one and two** (new workstream: the knock-out's sound and rumble against MSM2): the struck ped's pain voice
  (its reaction clip's SoundEvents) was missing and is posted now; a kill played the non-kill impact set with no death voice about one
  time in three, and repeated the hero's effort voice through the hit pause: both causes fixed (IsDead from the move's own packet;
  no clip events on a held frame). Sixteen live kills in a row right (a2-kill1..16).
- **claude-hitfx twelve**: the combat camera's context blender ported whole (update 0x9d2360; replays every update of three takes with
  the install's config), the config loader with the 97 named contexts. Still nothing of the combat camera hosted.
- Takes (lead): dev/hitaudio-1..3 (the audio hooks; launchers that land), dev/jumptoair-1 (launcher, A during the hold, X taps: the hero
  leaves the ground in most of ten tries; whether that is JumpToAirTarget is the worker's to read). What the takes taught: fight.py's
  `xhold` held X for 0.5 s, shorter than the launcher's 0.62 s to impact; holding X does not take Peter up after a launcher; in the
  motorpool yard a launcher lifts about three enemies in ten (shields and heavies tank or block it).
- fight.py: `xhold@S`, `launch@S*N` (mine), `airlaunch@S/D*N` (the combatfix worker's, on its branch until merged).
- One thing I told a worker wrong and corrected by message within the hour: that camera-4 / camera-6's `xhold,x@0.3*4` were launchers
  with air combos. They were not (no launcher landed, no air class played).
- Workers running: enemy hit reacts and knock-back (yankport twenty-two), HeroWeaponStateFiring (rangedtarget eighteen),
  MeleeIntoCollision and JumpToAirTarget (combatfix three), the combat mover's update, selection and host (hitfx thirteen), the hit
  sounds' frame offset and leftovers (audio-combat three).

## 2026-10-13 (36): five more rounds merged, one held back twice; the takes; feedback clip 08 with sound

Main b8e2ce848. Each round has its "Lead review" in its own log.
- **Merged**: claude-yankport twenty-two (the generic react executors; their host branch reached by no input) and twenty-three (the
  guest joins the synced move in MSM2's order: the lifted enemy's ENM_NV_PAIN_LAUNCH_MASTER is posted once, five rows after the
  launcher's impact; an X x4 combo on a survivor pushes him away with the hero following); claude-rangedtarget eighteen
  (HeroWeaponStateFiring: the shot at HeroGadgetConfig.DefaultFireTime 0.0333 s from the install); claude-hitfx thirteen (three more of
  the combat mover's steps; the corrected map of its frame: the host is further off than rounds eleven and twelve wrote);
  claude-combatfix three (WAMCollisionFinder and HeroStateMeleeIntoCollision's own virtuals as ports; the finder off in the plugin).
- **Not merged**: claude-audio-combat three and four (the impact batch after the frame's advance; the synced manager's impact rate
  0x36a3fd0, which is what puts MSM2's hero clip exactly on the impact time). Round three alone broke webthrow_host (the dying ped
  held two frames of the pause for three); round four fixed that on its own base, but on main with yankport twenty-three one check
  fails: a SURVIVING guest shows its reaction clip on frame 83 for a fire in frame 80 (after the pause instead of on the hit). The
  resolved stack is the tag audio-r4-stacked; a fresh worker integrates (round five).
- **Settled by reading, not by a take**: X on the ground at a lifted ped is the graph's own action "GroundToAir" (node 113,
  WAMHeroStateType_Air); the launched bot carries the Air target flags in MSM2 too (jumptoair-1). dev/groundtoair-1's one MeleeAir
  came after the hero's own AirHitReact, so the press itself is still unseen.
- **Takes (lead)**: dev/jumptoair-2 (no lift), jumptoair-3 (one JumpToAirTarget, with the audio hooks, no air hit), groundtoair-1,
  clipclock-1, intocollision-1 (786 finder reads, no state entry), intocollision-2 (one HeroStateMeleeIntoCollision with the mic hooks,
  46 fps), camera-7 (round thirteen's ten new hooks; about 56 fps on average with dips to 20).
- **Feedback folder**: 08_one_hit_three_enemies__gta_only.mp4 replaced by today's build WITH SOUND (combat_check's new `--sound`:
  audio.Recorder with the video, lined up by the recording's clocks plus demo_video's 0.18 s lag; not checked by ear). README entry
  rewritten with what is new and what is open.
- **A wrong statement of mine, corrected the same hour**: I told the sound worker dev/jumptoair-2 had air combo hits before anyone had
  read it; it has none.
- Dev recordings: 229 GB. To prune when their rows are done (30-minute notice as the rules say): the superseded camera-1 .. -3,
  webshot-1 .. -3, hitfx duplicates.
- Workers running: the web shooter's air slow motion, hand pick, tap hold source (rangedtarget nineteen); the combat mover's zoom,
  main target, source list, selection (hitfx fourteen); hosting MeleeIntoCollision, then JumpToAirTarget (combatfix four); the
  hit-pause order's integration (audio-combat five); BotStateKnockUp / HitReactGame / Knockback as ports only (yankport twenty-four).

## 2026-10-13 (37): the day's second half: twelve more rounds reviewed; what was held and why

Main 8849557cc; PROGRESS.md has the day's list. Each round's "Lead review" is in its worker's log.
- Merged since (36): claude-combatfix four (wall punch hosted) and five (jump to a launched enemy); claude-rangedtarget nineteen (air
  shot slow motion); claude-audio-combat three to five (the impact's frame, hit pause order, impact rate; with a seam crash I fixed in
  MeleeManager::preAdvance); claude-hitfx fourteen to sixteen; claude-camhost one (selection); claude-yankport twenty-four (knock up
  ports) and twenty-five (knock up hosted).
- Held: claude-audio-combat six (the hero clip's rate): with the jump round, jump_to_air_host's A at frame 124 no longer takes the
  jump (A at 140 does): the launcher's event arms 33 to 43 frames after the impact where dev/jumptoair-1 bounds it at 31. Tag
  audio-r6-stacked; round seven integrates.
- Pattern of the day, for the next lead session: two workers in one function (enemy.cpp's join; `BotTargetFlags`; the camera's
  CMakeLists) cost a round each time. What worked: one worker per region with the regions named in both briefs, "ports only" rounds
  while a file is contended, and stacking a returning round on main at once to find the seam before the next worker builds on it.
- Seen live and logged, not fixed: in jump_to_air_target the follow camera loses hero and ped for about 0.75 s (the combat camera's
  lane); the ped falls during the air combo (the communicator: claude-combatfix six).
- Workers running: claude-camhost two (the mover's enter, the requests, the host object behind `combat_camera 1`), claude-hitfx
  seventeen (0x9952d0, the whole frame's replay), claude-audio-combat seven, claude-rangedtarget twenty (wall check's update, hand
  pick, firing animation), claude-combatfix six (the communicator, the air combo's shape).
- Waiting for a slot: claude-yankport twenty-six (BotStateHitReactGame, BotStateKnockback, BotStateWallFlop as ports; PopUp_Flail /
  React_Flail to bake).

## 2026-10-13 (38): camera round six merged; AirCombatMotion ported, oracle and replay (lead)

- claude-camhost round six (Sonnet) merged as f4cc58097 with my wiring commit (the blend back's type 1 / flags 0x81 reach the follow
  camera's blend node; review in docs/log/claude-camhost.md). Open from the live run: the camera holds still for one frame at the
  hand-back (round seven).
- **AirCombatMotion** (the component that moves hero and target up and down through an air combo; class info 0xb215ce0). The port was
  claude-combatfix round seven's uncommitted work, never compiled; I read 0xfaacb0, 0xfaa440, 0xfaaa00, 0xfaa960 against it in the
  disassembly, built it and wrote the two tests. Files: port/include/msm2/air_combat_motion.h, port/state/air_combat_motion.cpp,
  tests/state/air_combat_motion_oracle.cpp, tests/state/air_combat_motion_replay.cpp.
  - [run] state_air_combat_motion_oracle: 1,000,000 cases, 25,000,000 checks, 0 mismatches (0xfaa440, 0xfaacb0, 0xfaa380, 0xfaa7b0,
    0xfaa920, 0xfaac60, 0xfaac80, 0xfaaca0, 0xfaa950, 0xfaaa00, 0xfaa960). Not covered: vf0 0xfaa1b0 and 0xfaa600's params.
  - [run] 31 hand mutants in the port: 27 caught. The four that are not, by the arithmetic: the acceleration's `to >= stop` as `>` (the
    mean is stored; the speed's is caught by a stop at the other zero, 143 mismatches), curve B's and A's steps added in the other
    order, the no downward step as max(step, 0) alone, the rate ramp at a timer of exactly 0. One clause of the port was redundant
    (a NaN stop) and is removed.
  - [run] state_air_combat_motion_replay on dev/aircombat-1: 469 updates: 435 bit for bit, 28 matching only with the actor paused (the
    frames after a hit: 3777, 7928, 7955, ...; the pause call is not in the take), 5 with the owner gone (the engine's header changed),
    1 removed; 15 vf0, 6 copies to the target, 16 curve reads, 9 ramp reads, 1 end phase start, 30 end steps (4 of them with the
    mover's height solved in 1.5 .. 2 m: 1.9956, 1.9431, 1.8621, 1.7380, each the last less the last step); 770 checks, 0 mismatches.
    Replay mutants: vf0's timer 0 (15), the step by the new speed (52), the fall blend's height from 2.5 m (6) caught; the copy's
    flag 1 keeping the ramp NOT caught: the hero's ramp is "none" at every hit of the take (0xfaa600's clearing is read only).
  - My mistake on the way: I ordered calls of different hooks by their call numbers; a number counts its own hook's calls. The replay
    orders by the records' clock.
- **What the take says the component does** [read in the take's vf0 params]: at most hits every curve is zero (curve C in use with no
  speed): the step is 0 and the component only holds the height. The hits at frames 7927 and 7954 (the later hits of one air combo)
  have curve B "a height in a time to rest": speed -2 m/s, acceleration 8 (a 0.25 m sink in 0.25 s), an end phase (blend 0.566 s)
  and the fall limit 55 m/s; the target gets the same params from the same frame. 0x3eeea0 was asked 204 times and never said yes.
  The rate ramp was never on. So the 0.35 m the take's pair sinks between air hits is this curve; the host has neither side today.
- Not done: the helper's builder 0x1052b40 (which config entry a hit takes: 0x1052f30, 0x1053210, the entries by the hit count), the
  config's file in the install, the hero's and the bot's side on the host.

## 2026-10-13 (39): the user's notes on clips 05 .. 10; the takedown's ped no longer jumps (F07)

- The user's verdicts and four answers of the day: docs/feedback/2026-10-13-phase1-clips-05-10.md and AGENTS.md "Phase 1 decisions (user,
  2026-10-13)". 08 accepted; 05, 06, 07, 09, 10 each have a next task (F05a .. F10 in the feedback file).
- **F07, "the ped just teleports once the takedown is done"**: measured in the clip's own session (n5td3-20261013-020035, React_Stealth_Kill_v3):
  the ped's entity steps 3.49 m and turns 164 deg in one frame at 0.541 of its clip; in MSM2's half of the clip the body stays where it was
  slammed. Cause [read: enemy.cpp, and run: takedown_press_host with the clip's real release time]: at the hero clip's
  SyncedAnimReleaseEvent (2.400 s in v3) the synced move lets the guest go with nothing to follow, and the host then (a) kept the manager's
  placement of that frame, where the manager's guest locator has already jumped (3.16 m in v3, 1.19 m in v4), and (b) from the next frame
  placed the ped by the anchor formula, a stand-in that ignores the flip's travel. takedown_press_host did not see it: it never gave a
  release time, and its note took the jump for the clip's own root.
- Fix (enemy.cpp): a guest let go with no follow-up goes on from the manager's placement BEFORE the release frame and moves by its clip's
  root motion (`Bot::rooted`, `Bot::placedBefore`). A release with a follow-up keeps the manager's placement of that frame: the launcher's
  knock up starts from it to 0.015 m of the take (jump_to_air_host; my first version changed that too and failed that test).
- [run] takedown_press_host now takes the release event from the hero's clip as HostMeleeSynced does and checks the ped's largest step:
  v3 0.121 m, v4 0.088 m, v2 0.167 m, v1 0 (before: 3.158, 2.650 / 1.192, -, 1.328). 11 host tests by exact name pass. Mutants: the
  manager's last placement kept; not rooted after the release: both fail the new check.
- [run] Live f07b-20261013-114159 (v3): the ped's largest step 0.12 m (during the move), none at the release; the sheet shows the body
  staying at Trevor's feet from the slam through the net.
- Not checked against a take: the bot's position per frame after the release in MSM2 (a takedown take with the bot's transform would
  settle whether its root moves at all there). What the video shows is that the body does not move.

## 2026-10-13 (40): gunmen that GTA's AI took back (F09, the user's note on clip 09)

- The user: "they shoot and hit him at 7 seconds in before which there was no spidey sense? u sure the peds are following the msm rule
  here?" He was right, and the clip's own text was wrong: it called the extra damage "blows landed at close range" without my having
  looked at what dealt it.
- Measured in the clip's session (bdodge-20261013-022319): 10 health drops, 1 of them at a host shot (frame +254, the undodged one); the
  other 9 (6.57 s .. 10.99 s, 8 or 9 points each) have no shot event near them. The gunmen were not holding the host's aim: one moved
  20.2 m from his start and came to 0.4 m of Trevor, the other 19.5 m. The sheet at 6.2 .. 8 s shows the first at Trevor's back with his
  pistol out. GTA's events (the player close, shots near) put a script-tasked ped back into its combat AI, which walks and fires at will;
  the host's `tasked` flag stayed set, so nothing gave the aim back.
- Fix (threats.cpp): SET_BLOCKING_OF_NON_TEMPORARY_EVENTS on a gunman while he is the host's (off again at the mode's end and when he
  leaves the fight, where he also gets GTA's combat task back); the aim task's status is read every frame and the task given again if
  GTA dropped it (`retask` in the event log); and damage of a held gunman that comes more than 0.5 s (kShotWindow, ours) after the
  host's last shot of his is undone like a dodged attack's (`filtered ... untimed=1`).
- [run] Live f09-20261013-114627, the clip's own command (`threat_check.py --peds 2 --dodge --dodge-at ranged_warning --dodge-delay 0.45
  --seconds 14`): 9 shots, each with its ranged warning 0.85 .. 1.20 s before it; 7 dodged; 2 health drops, each within one frame of an
  undodged shot; the gunmen moved at most 1.32 m from their starts. No `retask` and no `filtered` line: the blocked events alone held
  them, so **the re-task and the damage guard did not run in this session** (not exercised live; threats.cpp has no offline test).
- Seen in the sheet: with no stick held, Trevor's dodge flips forward, through the gunmen and into the fountain. [read] That is the
  ported rule on the install's values: port/state/transition_jump.cpp takes `noInputGoesBackward ? -facing : facing`, and
  hero_dodgeconfig.config has NoInputGoesBackward False for DodgeGround (True only for DodgeJumpOffTarget). Not checked against a take
  of a neutral-stick dodge under fire; the old open item "the dodge roll's direction toward shooters" stays until one is.
- Ours, by choice: the gunmen stand and aim between their shots. MSM2's own move about between attacks; GTA's combat AI cannot be
  left to move them without also firing.

## 2026-10-13 (41): the user's second round: 07 accepted; 09 again; 05 and 06 redelivered

- The user: "07 is good now." / "09 he still gets hit at 6 seconds in dude, without warning. do warnings not show up when its in mid
  dodge or smt?? improve this logic. also don't make it too easy. since we have msm shooting AI, maybe make health lower?"
- What the v2 run showed at 6 s [run: f09-20261013-114627's events, csv and frames]: the shot at 5.95 s had its warning from 5.10 s
  (halo and line, red from 5.82 s), but the warning began while the dodge of the shot before was still playing (dodge_ground to
  5.52 s), and threat_check.py pressed B 0.87 s after the warning for --dodge-delay 0.45, after the bullet (its loop slept and ran a
  screenshot subprocess between polls). So the viewer saw: he lands a dodge, stands, is shot.
- Changes: (a) [ours] no ranged job is offered while the hero is in a dodge state (the hosted dodges by state name: "roll" is the
  ground dodge, the others contain "dodge"); the job timing was already the host's stand-in for MSM2's ranged job manager;
  (b) the hero's health pool four times a ped's, 500, was 1100 (the number is my pick; the user asked for lower, not for a value);
  (c) threat_check.py's presses by the clock, its screenshots not blocking, and --dodge-skip N to leave warnings unanswered.
- My first version of (a) tested the state name for "dodge" only and did nothing: the ground dodge's state is "roll" (f09b: five
  warnings still began in dodge_ground). Found by printing the state at each warning, fixed, run again.
- [run] Live f09c-20261013-122139 (every warning answered at +0.45 s): 8 shots, each warned 0.85 .. 1.20 s before with the hero idle
  at the warning, 8 dodged, no health drop. f09e-20261013-122256 (--dodge-skip 4): 7 shots, 6 dodged, the one left unanswered hits at
  7.67 s, health 474 -> 465 at 7.68 s and nowhere else. In f09b one `retask` line: the aim task GTA dropped was given back (the path
  of (40) that had not run before); `filtered ... untimed` still has not run live.
- Clips 05 and 06: claude-weblines eleven with the lead's webropes fix (docs/log/claude-weblines.md "Lead review of round eleven");
  05_..._v2 from f05c / f05-rhino / f05-maverick, 06_..._v2 from f06b.

## 2026-10-13 (42): the air combo's sink and the fire animation merged; what the day leaves

- claude-combatfix nine (the air combo's height motion hosted) and claude-rangedtarget twenty-one / twenty-two (the fire animation on
  the hero's graph, then shown in GTA) merged as 2c64e8e48 with their lead reviews (live aircombo9-20261013-132215 and
  f10-20261013-132200). Both are improvements that are not yet MSM2's: the reviews say where.
- Feedback folder: wip/10_web_to_wall_hands_sbs__wip.mp4 (MSM2's half taken from the delivered clip 10, GTA's from f10, lined up on
  the first tap by eye; a second row zoomed on the two heroes).
- My mistakes of the afternoon, for the next lead: a README that explained damage I had not looked at (clip 09); a state name test
  that did nothing because the ground dodge is called "roll"; an offline scene for the vehicle's lines that passed with the fix
  switched off (kept, and labelled as proving nothing about the pin); a cherry-pick that missed a commit made before a branch's merge.


## 2026-10-13 (43): the evening: verdicts, the throw's power, recordings cleared

- The user: "5 is perfect." / "6 is almost perfect but can we throw them with a bit more power?" / "9 also looks perfect. maybe just work
  on the UI of the spider sense being same as msm?" and four answers (AGENTS.md "Evening answers"). 06 v3 (f06c-20261013-135035: the ped
  lands 31.9 m away, was 19.6; the launch 1.5 times the fly back's 20 m/s, ours) and 10 v2 (f10b-20261013-135020) are in the folder.
- Recordings cleared on the user's word ("Sure. ensure nothing relies on them."). Rule: a take under data/recordings/dev goes when it is
  older than 2026-10-11, named in no code, test, build file, harness script or spec (with its folder or bare) and mentioned at most
  twice in any log or doc: 184 takes, 84 GB (238 -> 154 GB). Kept: 184 takes that code or tests name (124 GB), everything from 10-11
  on, and 37 older ones the logs discuss. GTA sessions of 10-10 .. 10-12 deleted (262; no code reads a session); today's stay.
  The takes' names, deleted: air-tricks-midtown audio-rays anim-blend-req2 anim-blend-ev1 anim-blend-root1 peter_ground_stairs_ref post0005-wallrun miles_retained_graph_1004 port-
  abilities-wings1 zip-graph-inputs air_tricks_route peter_air_combo_ref anim1-swing_jump_chain wings_climb_d225 camera-set1 wings_climb_d000 camera-set
  2 peter_fall_present_1004 peter_roll_alerted_ref peter_fall_view_1004 peter_fall_jump_gate_1005 perch-issue-3 peter_fall_reference_1004 post0005-wallc
  rawl audio-ray-boundaries camera-dev9 hitref-4 peter_ground_roll_back_ref enemyreact-1 hitref-6 port-state-fproc2 ledge-grab-1 hitref-trav port-state-
  fproc4 peter_swing_intro_launch hitref-5 scaled-ledge-3 port-state-phys1 port-state-fdrv1 attach-port-sm1 port-state-phys2 port-state-fproc5 port-abil
  ities-tsground2 port-abilities-tsground3 port-state-dive1 hitref-2 post0005-peterground wallprobe-2 port-state-ar1 spidersense-2 port-zip-3 port-state
  -fproc1 wallprobe-4 port-abilities-ground1 enemyreact-10 port-zip-2 airdive-1 port-state-dev1 scaledledge_bulk_swing_jump_chain port-state-dev4 port-a
  bilities-tsground1 anim-survey-falls_landings harness-callers tracker-tim-1 wamtgt-2 spidersense-3 port-state-dev3 anim-survey-swing_jump_chain wam-4 
  wam-1 wam-3 port-abilities-explore1 wamtgt-live2 webline-2 wampick-tgt1 port-swing-hang2 anim-survey-point_launch gadgets-ground1 dodge-boundaries cla
  ude_polish_rum_peter_zip_wings port-swing-hang1 port-state-dev2 anim-survey-web_zip wamtgt-1 standalone-req3 wampick-tricks3 port-swing-hang3 wampick-
  tricks wampick-tricks2 standalone-req2 port-swing-dive3 port-swing-dive4 wallrun-survey1 port-state-sexit2 airmelee-ct3 airmelee-ct2 rumble_bake lock-
  tricks airmelee-ct5 airmelee-ct4 claude_polish_rumble_sling2 harness-input3 airmelee-ct claude_polish_rumble_sling animimpact-2 wamuser-5 standalone-o
  rder1 webline-1 crawl-size anim3-zip_wall standalone-loadstack2 airmelee-wk claude_polish_rum_air_combo scaledledge_bulk_fall_rt100 harness-fall150n a
  nim3-swing_dive harness-fall125n claude_polish_rum_peter_air_tricks port-zip-1 abilities-ik3 rumble_swing anim3-point_launch anim3-web_zip claude_poli
  sh_rum_peter_charge_jump air-tricks5 air-tricks4 air-tricks2 standalone-wload1 claude_polish_rum_peter_swing_launch air-tricks3 standalone-users-snap1
   claude-fixes-wall-crawl-corner surface-street-1 claude-fixes-wall-gap5-jump rec_test claude-fixes-wall-thin10-jump claude-fixes-wall-in10-jump claude
  -fixes-wall-in13-jump claude-fixes-wall-crawl-crawl claude-qa-corner_t3500R claude-qa-corner_t2600L claude-qa-corner_t2600R claude-qa-corner_t900L cam
  watch-mode claude-qa-corner_t0R airmelee-cfg claude-qa-corner_t3500L claude-qa-corner_t900R harness-watch1 claude-qa-corner_fr anim3-fall_rt130 claude
  _polish_bake_drop trick-probe claude-qa-corner_rrt claude-qa-corner_t0L peter_wall_dodge_jd claude-qa-corner_fl claude-qa-corner_r claude-qa-corner_l 
  a7c-watch-2 claude-qa-corner_lrt a7c-watch-1 animimpact-5 claude_ground_watch_allowidle standalone-cont2 standalone-readback1 standalone-loadwatch1 st
  andalone-push1 standalone-loadstack1 peter_land_probe standalone-lobby1 standalone-loadreq1 standalone-loadstate1 standalone-users-init1 standalone-wa
  tch1 hitches.union.spec anim-blend-root2 standalone-engine-init1 standalone-world1 standalone-sys1 abilities-run1.union.spec standalone-ins1 abilities
  -perch2 standalone-desc1 claude_polish_probe dev_attach-1.log standalone-cont1 
- Running: claude-spidersense (the look as MSM2's; it has GTA), claude-yankport thirty. Next: gunmen that move between their shots.

## 2026-10-13 (44): the night: sound on the clips, the spider sense's look, the wall state's ports

- Merged as 6c4574cac with lead reviews in the workers' logs: claude-spidersense (the look as MSM2's), claude-audio-combat eight (the
  sounds of the web shots, the web throw, the takedown, the sense and the dodge; threat_check.py --sound), claude-yankport thirty
  (197dac337: the wall state's hold and settle), claude-rangedtarget twenty-three (e385e06f8: the fire animation's share), the web
  throw's power 1.5 (the user: "6 is perect." on v3).
- Feedback folder: with_sound/ (five clips from snd-rb, snd-ped, snd-car, snd-td, snd-dodge of 20261013-143..). None of it heard by
  anyone yet: lead review of audio-combat eight has the posted ids and what to listen for.
- **threat_check.py --sound starts its press loop about 9.9 s after the csv and the gunmen start**: in snd-dodge the first seven
  warned shots hit a hero nobody dodges for (health 500 -> 439) before the first press. I saw it only because I checked the health
  drops against the shots before leaving the clip in the folder; the delivered cut starts at 10.6 s. To fix in the harness: start the
  recorder before the peds are armed, or arm them when the loop starts.
- Running: claude-weblines twelve (the web shots drawn, the web on the body after each hit; it may take GTA). Next: gunmen that move
  between their shots; the sounds not hosted yet (the RB shot's own, the thrown enemy's reacts, the slow motion's start).

## 2026-10-13 (45): the user on the clips with sound; a take for the web shots' sounds

- The user: "Rest of the videos look good." (the with_sound clips of the web throws, the takedown and the bullet dodge) / "Only other
  issue is the bullet dodge UI looks a bit too big? It takes up too much of the screen imo." / on the web shots: "web 2 wall audio
  seems desynced with his actions (or maybe just no audio for the first 2 web shots?) also the ped just stands normally when webbed
  up?" (docs/feedback/2026-10-13-phase1-clips-05-10.md).
- The sense's ring and chain at two thirds (threat_look.h: radius 0.46 -> 0.30 m, beads 0.16 / 0.36 -> 0.105 / 0.235 m; the red glow
  scales with the radius); threat_look_host updated. **Not looked at live yet** (claude-weblines had GTA): the next live run shows it.
- Take **dev/rbaudio-1** (lead; hit_audio.spec + fight_min.spec, video; plan rb*3, rb*3, rb*1 x3, rb*3 at frames 3343, 3696, 4055,
  4314, 4954, 5428; 11 HeroWeaponStateFiring entries): it has `src_post` calls on the frames of the shots (3352, 3353, 3357, 3364,
  3379, 3384 ...), `ak_post_event` and `cond_sound`. I did not decode the ids (they are behind the posts' pointers): for the next
  audio round, which is: (1) what MSM2 posts at each RB shot and at its hit, from this take, and host it (the user hears nothing on
  shots one and two); (2) threat_check.py --sound starts pressing 9.9 s late; (3) the web wrap three times, the sense's activate 14
  times for 9 warnings, the dodge's ids; (4) the thrown enemy's react sounds.
- F10d (the ped stands normally after web hits one and two) was passed to claude-weblines twelve by message, as recon or a small fix.
- My mistake: I launched the MSM2 take twice without the lock owner in the unit's environment (`--setenv=MSM2_OWNER=claude`) and once
  over a failed unit of the same name (`systemctl --user reset-failed` first).

## 2026-10-13 (46): the late night: sound clips accepted; the hit react and the wall state hosted; what is open

- Merged as ef3bed112 with lead reviews in the workers' logs: claude-audio-combat nine and ten (the web shot's own sounds; the clips'
  cut was 0.2 s early: my harness, fixed; the sense's focus mix), claude-weblines twelve (the shots drawn, the web's build-up),
  claude-spidersense (the look; the gunmen that move), claude-yankport thirty-one and thirty-two (the unaware enemy's turn at a web
  hit; BotStateHitReactGame and BotStateWallFlop on the bot host: live r-wall, the ped is pinned on the wall and goes down at its
  foot), the sense's ring at two thirds.
- The user: "All current sound videos look good! But: in web shots, the web shots don't come from his wrists it seems? They come
  from his chest or smt? Also the ped still doesn't curl up like they do in msm. Also the webbed up web texture looks low quality.
  I can't seem to hear the spider sense warning too". The four are in the hand-off above.
- fight.py --video records MSM2's audio.wav now.
- My mistakes of the night: I reported the first two shots' sounds as "not heard" from a full-band measurement lined up by file
  lengths (they were heard; the clips were cut early); I measured the cut's offset twice before it was right (+25 ms, then -25 ms,
  and a wav that starts after the video must be delayed, not cut at 0).


## 2026-10-13 (47): the final scope; the air combo's camera; the play session's sheet

- The user's cut and its order: AGENTS.md "Phase 1 final scope (user, 2026-10-13 night)". Items 1 and 2 accepted ("Those 3 videos are
  perfect, well done"). Item 3: his note "trevor just goes full out of view in air combo launcher jump air hits gta sound"; cause, three
  attempts without effect and the fix in docs/log/claude-combatfix.md "The camera through the jump to a launched enemy" (a7a2d411d on
  main; aircombo13: at most 9.7 degrees from the view's centre, was 30.8 with 27 frames outside). Clip
  with_sound/air_combo_launcher_jump_air_hits__gta_sound_v4.mp4 replaces v3 (to the Trash).
- Item 5, prepared [read, not run on the desktop]: gta/harness/play.sh exists since 2026-10-05 (Hyprland and the speakers since
  2026-10-10); it builds main's HEAD and installs the plugin, the clip pack and trevorswing_fx.ytd through boot.install. It named the
  Wayland socket wayland-0; this login's is wayland-1 (Wine draws through Xwayland :0, so it may not have mattered): it now looks the
  socket up. TREVORSWING_PLAY_SINK names another sink for a silent check of the script. The pad reaches the plugin through GTA's own
  control values (input.cpp readPad: the player CControl's ioValues and IS_DISABLED_CONTROL_PRESSED), so any pad GTA accepts works;
  rumble goes out through SET_CONTROL_SHAKE. No DualSense was connected on 2026-10-13 night (/proc/bus/input/devices): its buttons,
  triggers and rumble under Proton are not checked.
- docs/play.md: the start, the controls by PS5 names, the hand-backs, where a hand-back is written. Its rows come from the harness's
  own inputs for each move (combat_check.py, docs/log/claude-yankport.md "For the lead in GTA") and docs/menu.md.

## 2026-10-13 (48): item 3 accepted; item 4 reviewed and merged; the 30-minute soak; the launcher's check

- Item 3: "great air jump one looks good!" (on v4). ACCEPTED, in AGENTS.md and docs/feedback.
- Item 4: claude-robust reviewed (docs/log/claude-robust.md "Lead review": the tests, three lead mutants of which two survive because
  the drawing sites call natives, the frame's textured total live at most 493 of 500 with shells and the spider sense together, seven
  kinds of injected failure handed back live) and merged, main c027efc27.
- The long run [run on main c027efc27, soak.py --minutes 30 --segment 300 --seed 30000 --shots, unit claude-soak30]: 5 segments (plaza,
  street, roof, Vespucci beach, Alamo shore), 102,971 frames = 28.6 min of game time at 60 Hz; 0 hand-backs, 0 crashes, 0 frames over
  100 ms (worst 66 ms, the first frame of each script); the events of the player-like thread included 18 deaths, 29 car spawns, 26
  weapon draws, 14 ragdolls, 12 teleports, 9 wanted levels; Trevor alive, upright, on foot and the mod back at the end of every segment.
  Resident memory 6.2 GB at the start, at the segments' ends 7.2 / 7.5 / 7.6 / 7.8 / 7.9 GB: +0.1 to +0.3 GB a segment after the first
  (the worker's eight separate runs had shown +0.4 to +1.7 GB each from a fresh boot). Not told apart from GTA's streaming (no run
  with the mod off). Contact sheet of 14 of the 46 screenshots looked at: the weapon wheel open on a ledge, a car from above, a taxi,
  the Wasted screen, a swing on a web line, a ped on the ground after a fight, the hospital, a fade, standing by a ped, the phone
  open on a car's roof, a ragdoll on sand. Nothing frozen, nothing floating.
- The launcher [run once, silent: TREVORSWING_PLAY_SINK=trevorswing_games gta/harness/play.sh, unit claude-playcheck]: the plugin built
  from main, the install ran, a window "Grand Theft Auto V" (2400 x 1350, class steam_app_3240220) opened on the Hyprland desktop,
  ScriptHookV registered TrevorSwing.asi, the game's sound stream was on the silent sink; the game stood at its start page. NOT done:
  the start page was not passed (the harness passes it only after reading the STORY tab from a screenshot of its own headless display;
  a blind Enter on the desktop could pick Online), so the script's teleport of Trevor and the first hosted frame on the desktop were
  not seen. Closed with wineserver -k; the lock came free. docs/play.md tells the player to choose STORY.
- The pad: a DualSense appeared on USB at 20:27 (js1, event24) while this ran. Not checked in the game. /dev/input/js0 is "libvirtualhid
  Mouse (Absolute)", a virtual mouse that the kernel also lists as a joystick: if GTA does not react to the pad, that is the first suspect.

## 2026-10-13 (49): the user's play session, its notes, and five more finishers

- The user played (item 5) and sent notes; each is verbatim with its triage and state in docs/feedback/2026-10-13-play-session.md. Done and on main: the game
  standing still without focus (play.sh, not checked on the desktop), stairs (claude-stairs), a held Triangle throws a person (the lead), the gunman in a move
  and the settings menu's closing press (the lead), a ped's lost clip is replayed (claude-fincover). play.sh now claims the lock before test sessions
  (`gtalock.py want play`) and releases its own stale lock.
- His request during the session, five more finishers at the bars of the accepted ones: claude-finbatch (the script finisher_bar.py, takes finb-1..11),
  claude-fincam (the camera clip logged, forced and gated; five pass), claude-finsound (the finisher's start / end, the time scale's sound ported with an
  oracle, the landing stand-in, the Conduit walk by kind). Each has a lead review in its log. Clips 12 .. 16 delivered with the measured numbers.
- Seen twice and not explained: after a boot and `gta.sh reload`, `swing` shows active=0, state=gta, last_exit=scripted (once at the hospital's respawn point,
  once at the test spot); a teleport puts him back. The harness runs now teleport before each run.
- Open for the next session: the user's verdicts on clips 11 .. 16; v17 / v15 / v26 / v24; the camera clips not yet passing (v6 camera3, v13 cam02 / cam03,
  v20 camera2); the web shot sounds and the ground slam in finishers; data/gta/sessions is 44 GB (the day's sessions; to clear once the verdicts are in).

## 2026-10-22 (50): stairs, round four: GTA's leg IK popped the drawn body a step per tread

- The user on clip 11 v2: "there is still snapping in stairs dude, in the video u sent. look deeper." The capture had no dropped or repeated frames
  (stairs_frames.csv of st17 / st18: 6308 and 12852 frames, source_seq +1 each, no gap over 25 ms), and the logged ped, bones, camera and smoother were
  smooth at the worst frames. The video was not: the shirt's centroid on screen, less the logged head's projection, sank 1 .. 2 px a frame and then
  jumped 40 .. 67 px in one frame, about once a tread (st17 legion up jog: video frames 1916, 1929, 1962). The bone log is read at script time
  (GET_WORLD_POSITION_OF_ENTITY_BONE) and does not hold what GTA does to the pose after the script.
- Cause [run: ikab-20261022-154925, the same runs with the hosted ped's SET_PED_LEG_IK_MODE 0 + SET_PED_CAN_LEG_IK 0, then ikcan-20261022-155138 with
  SET_PED_CAN_LEG_IK 0 alone]: GTA's leg IK. Pops > 12 px, legion up jog / long down walk: IK as is 3 / 21; mode 0: 0 / 0 (largest 7 / 11 px);
  can-leg-IK alone: 3 / 21. Fix (host.cpp setGtaLegIk): mode 0 from enter(), 2 (LEG_IK_FULL) at exit() and in recover(). Not established: that 2 is
  the player's own mode before enter (no getter; 2 is what Rockstar's scripts restore).
- The camera's collision sweeps and rays meet the stair slopes (WorldSweeps, camera_world.h: StairsScope), as the mover's do: going down, the boom no
  longer shortens at each tread's edge.
- Measured on st19-20261022-155523 (plugin 4a00593b8) against st17 / st18, the nine runs of clip 11; pops = frame-to-frame change of the shirt's
  screen offset > 12 px, camera = frames with a camera acceleration > 15 mm/frame^2 / its maximum:
  | run | pops before / after | largest px before / after | camera kicks before / after | camera max mm before / after |
  |---|---|---|---|---|
  | legion up jog | 4 / 0 | 63.9 / 11.2 | 0 / 0 | 1.3 / 1.3 |
  | legion down jog | 3 / 0 | 40.5 / 2.5 | 0 / 0 | 2.3 / 2.3 |
  | 285 up walk | 9 / 0 | 78.2 / 3.4 | 0 / 0 | 1.7 / 2.0 |
  | 285 down walk | 18 / 0 | 68.9 / 10.3 | 22 / 10 | 338 / 304 |
  | long up walk | 12 / 0 | 48.9 / 9.4 | 0 / 0 | 1.0 / 1.3 |
  | long down walk | 21 / 1 | 67.1 / 13.8 | 14 / 3 | 132 / 133 |
  | long up run | 10 / 13 | 74.7 / 26.1 | 0 / 0 | 10.5 / 9.8 |
  | long up sprint | 17 / 11 | 64.5 / 18.3 | 3 / 5 | 22.5 / 25.8 |
  | 285 up zig | 39 / 5 | 160.9 / 19.0 | 7 / 8 | 913 / 890 |
  GTA's own Trevor (st1 / st4 / st6, same measure): walks and jogs 0 .. 7 pops, largest 8.9 .. 21.2 px; run 6 pops / 24.6 px; sprint 14 / 20.9: at a
  run and a sprint the remaining "pops" are the stride's bounce, as GTA's own.
- Open: the camera's pull-in when a landing's edge comes between it and him going down (one per descent: 0.30 m then an ease, 285 down at frame 30686;
  0.13 m on the long stairs) and in the zig against the railing (0.89 m). MSM2's own camera collision, unchanged; offered to the user as ours to smooth.
- Clip: ~/Desktop/trevorswing-feedback/11_stairs_gta_own_left_mod_right_v3.mp4 (data/scratch/claude/gen11.sh; contact sheet looked at: even strides in
  all nine; the camera close behind him in the 285 down and zig frames, the pull-in above).
- ctest: stairs_host, stairs_probe_host, stairs_climb_host, ground_host, groundexit_world, groundexit_host, handback_host, combat_camera_host, dodge_host,
  jump_to_air_host, melee_land_host, webstrike_host, webthrow_host, camera_blend_oracle, camera_activate_oracle, camera_mover, camera_stick pass.
