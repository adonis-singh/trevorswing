# claude-pedreact: web zip victims that stand and die late (Task 1); the finishers' missing web lines (Task 2)

Worker claude-pedreact (Claude Sonnet 5.5), worktree data/worktrees/claude-pedreact, branch claude-pedreact (from main 43e15e601). Scratch data/scratch/claude-pedreact.
Tags: [run] I ran it, [read] I read it. Ours = `[ours]`.

## Task 1: the tool
`gta/harness/pedreact_check.py` (session.py script; harness only): spawns a ped of MODEL (or takes the crowd's own ped: case `ambient`), taps Y 0.1 s, and watches every ped
in the case for 7 s (`pedwatch`, a new ctl command: health, dead, ragdoll of many peds in one round trip; `spawn_ped` takes a ped type now) and the bot host's enemy column
(sent / GTA clip time). One line per ped the bot host drove (or that died): clip first frame, death frame, seconds from the last clip frame to death (`quiet_s`), verdict
OK / NO-REACT / STANDS / DIED-UNDRIVEN / ALIVE. Frames are 60 Hz frames after the press.

## Task 1: what ran (GTA headless, plaza 195,-933, Trevor facing the ped, one-hit rule on) [run]
- sweep1 (pr-sweep1, 20 models standing 10 m ahead facing Trevor): a_m_y_hipster_01, a_m_m_business_01, a_m_m_fatlatin_01, a_m_o_beach_01, a_m_y_soucent_01, a_m_m_eastsa_01,
  a_m_y_downtown_01, a_m_y_stbla_01, a_m_y_vinewood_01, a_m_m_tourist_01, a_m_m_tramp_01, a_m_o_tramp_01, a_m_y_musclbeac_01, a_m_m_afriamer_01, a_m_m_genfat_01, a_f_y_hipster_01,
  a_f_y_business_01, a_f_m_fatwhite_01, a_f_o_genstreet_01, a_f_y_tourist_01: 20 of 20 OK (React_Knockdown from frame 47-49, dead at frame 71-77 = at the clip's ragdoll event).
- sweep2 (13 cases, a_m_y_hipster_01 / a_f_y_hipster_01): standing unaware (back to Trevor), walking away unaware, walking across, wandering, scenario WORLD_HUMAN_SMOKING
  facing and not, 20 / 30 / 40 m, walking across at 25 m, wandering at 25 m: 13 of 13 OK. Unaware peds get the traversal strike (React_TraversalStrike_Ground), dead at its end (frame ~183).
- ped types: CREATE_PED's type argument changes nothing (GET_PED_TYPE of the spawned skater is 4, civmale, with 26 given); the sweeps' peds are ordinary civilians.
- ambient crowd (pr-sweep4: the crowd's own peds, 6-30 m ahead): the 3 peds the strike took were OK (traversal strike, 141 frames, dead at its end).

## Task 2: the finishers' web lines (so far)
Which web strands MSM2's hero clip shows, [read] from the install with assets/clip_events.py's reader (`finisher_bar.install_events`), against what the host drew before this branch ([read] melee_weblines.cpp / cineweb.cpp on main 43e15e601):
| finisher | hero clip | MSM2 strands (event, time) | host before |
|---|---|---|---|
| Kill_v6 | aggro_kill_hit_webwhip_spiderman | AnimPropActionEvent Prop_WebLine1 0.153 s, Prop_WebLine2 0.800 s (clips `_webr` / `_webl`) | none (prop webs not hosted) |
| Kill_v13 | combat/aggro_kill_launch_slam_spiderman | StartWebLineEvent left 0.100 s (stop 0.400 s), right 1.762 s (stop 2.333 s), left 1.800 s (stop 2.315 s), all WebLineLocationWebEndJoints (the hero's LF_ / RT_webEnd joints) | none (skipped, "not hosted") |
| Kill_v14 | combat/aggro_kill_kick_flip_webpull_spiderman (take camera clip kick_flip_webpull) | AnimPropActionEvent Prop_WebLine1 + 2 at 1.433 s (clips `_web1`, `_web2`, strand shown to 2.63 s) | none |
| Kill_v16 | combat/aggro_kill_backflip_necktoss_spiderman | StartWebLineEvent right hand 0.278 s to the guest's igLoc_attach_a (stop 0.794 s); `_necktoss_web` clip has no joints | a line to the ped's bounds centre (locator unmapped) |
| Kill_v20 | aggro_kill_v20_spiderman | two cine webs, 0.395 s (Kill_v20_02) and 1.333 s (Kill_v20) | hosted (cineweb.cpp) |
| Kill_v23 | kill_v23_spiderman | four cine webs | hosted |
| Kill_v11 | aggro_kill_popup_spinkick_spiderman | none | none |
Facts found [run, scratch scripts data/scratch/claude-pedreact/{fk,webact,handfit,clipjoints}.py: FK of the install's clips]:
- the `_web1 / _web2 / _webl / _webr` clips pose the same strand model as the cine webs (63 of their 66 joints are prop_web_tip_cine.model's);
- they are played at the hero clip's TIME, not its phase: `_webl` is 4.633 s for a 3.967 s hero clip; with the time its near end (web_1) sits on the hero's LF / RT_webAttach or webStart within 1 mm from 0.9 to 1.9 s (`_webr` 0.4 .. 1.9 s), with the phase it is 0.3 .. 1 m off;
- `_webr` shows its strand from 0.30 s (event 0.153 s), `_webl` from 0.83 s (event 0.800 s): the event -> clip assignment is by that;
- Kill_v14's `_web1` / `_web2` ends reach the hand at 2.1 s (3 mm), not before.
Not read (as docs/re/melee-weblines.md 10.3 left it): what the prop slot `Prop_WebLine1` is in MSM2 (PropConfig), and where `igLoc_attach_a` is on the thug.

## Task 1: FOUND. The cause: a MOVING ped gets MSM2's knock back and stands through it, then dies [run]
Not the model, not the sex, not scenarios, not groups, not the air strike, not frame rate (the models 40 of 40 OK standing at 10 m; scripts: gta/harness/pedreact_check.py, sessions pr-sweep1..12 in data/gta/sessions):
- 40 models (20 men, 14 women, 4 gang members, 4 cops, workers, fat / old / tramp / yoga ...) standing 10 m ahead facing Trevor: 40 of 40 `OK`: React_Knockdown from frame 46-49 after the press, dead 24-30 frames later (the clip's ragdoll event), hands / head move 0.9 m against the pelvis (not invisible).
- unaware (back to Trevor) standing, walking away, scenario, 12 ambient crowd peds of the plaza (their own models and walks), bystanders beside the target, 2 and 3 taps, a jump before the tap, 20 / 30 / 40 / 60 m, time scale 0.4 (about 150 fps): all `OK`.
- **a ped that MOVES when the strike joins** (wandering 12 m, walking across 12-25 m, fleeing 10 m): 8 of 8 `STAGGERS` (session pr-before): the react graph picks the knock back node (React_Knockback, hunter graph BotReactKnockbackNodeDef: the clip `react_knockback_v1a7aaa7c` 1.77 s, or `_v298455c5` 3.6 s) instead of the knock down; the bot plays it on its feet (the ped staggers back upright: head 0.45 m over the pelvis for 1.77 / 3.6 s by combat_pedbones.csv, contact sheet looked at: she is kicked, takes steps back, stands, then crumples and rolls); the ped is dead to MSM2 from the hit (World::pedDoomed) and GTA kills it only when the reaction ends: ragdoll + lethal damage `releasePed` at frame 162-307 after the press. That is the user's "they stood normally and then a second later fell over with no feedback" (and 2026-10-15's "getting into a fighting pose" then "crumple over"). The lead's runs (standing peds, gunmen, fist fighters) all gave the knock down.
- the numbers before: standing 10 m `OK` (upright 0.13 .. 0.18 s), moving `STAGGERS` upright_s 1.77 (4 of 8) or 3.6 (4 of 8).
Also found, harness only: ambient peds the game culls make IS_PED_DEAD_OR_DYING answer 1 (health -1): the first versions of the script counted dozens of "deaths" that were despawns (fixed: health -1 = gone).

### The fix [ours]
`HostEnemies::doomedStagger` (enemy.cpp): a bot the hero's hit has killed (World::pedDoomed, the one-hit rule) whose react graph picks BotReactKnockbackNodeDef, BotReactGenericNodeDef or BotReactStunnedNodeDef (a stagger on its feet) goes down with the hit instead: MSM2's own death animation (the ported DeathAnim, as the generic branch already did for a dead bot; the knock down of a melee hit), else the generic death. Applied at the join and at the release's follow-up node. Status word `enemy_staggercuts=` counts it, `enemy_responses=` the attack responses (new). Nothing under port/ for it.
After (session pr-after1, the same eight cases and two standing): 10 of 10 `OK`: React_Knockdown (v564599d2 / vbbdb47a3 variants) from frame 54-88, dead 80-123, upright 0.10 .. 0.43 s; `enemy_staggercuts=8`; standing cases unchanged (0.3 .. 0.4 s upright). Contact sheet (after_wander_sheet.jpg, 18 frames 0.25 s apart): she is kicked, flies, lies on her face; Trevor stands over her.
Tests: enemy_host and synced_guest_host pass with the change [run]. No unit test covers the new branch: the react graph's pick of the knock back node at a join needs the live context (which input makes it pick it was not isolated offline: with the fake world's contexts every pick was the generic branch or a synced class); the evidence is the live before / after above, not a hand mutant.
Not done / unsure: the knock back may also be picked for a doomed ped through `moveStart`'s DamageIncoming run (not covered: a stagger that is not a doomed join); other stagger node classes (BotReactFaceWeb ..., webbed ones) are webs' and stay MSM2's; a ped whose doom arrives after its join (hitPed after the join) would still stagger: not seen live (8 of 8 cut).

### Task 2: what changed [ours unless marked]
- `melee_weblines.cpp` / `ported.cpp` (MeleeWebFightImpl::bone): a StartWebLineEvent with WebLineLocationWebEndJoints (Kill_v13's three lines) is hosted: the line's far end is the hero's own LF_webEnd / RT_webEnd joint of the pose the clip poses (HostAnim::posedJoint x actor matrix), the rope's far joint on the hero's actor handle (the ropes' RopeEntities resolve it; MSM2's own mechanism, nothing ported changed).
- `cineweb.cpp/.h`, `anim_camera.h` (heroPathOf), `ported.cpp` (setPathOf): the prop webs of AnimPropActionEvent (Kill_v6, Kill_v14) are hosted as cine strands: the event takes the sibling clip `<hero clip without _spiderman>_web1 / _web2 / _webl / _webr` whose strand is shown from the time nearest the event, played at the hero clip's TIME, the cine web's align and drawing. [ours: the pairing, the actor prop_web_1.actor for MSM2's unread prop slot; the time is measured, handfit.py]
- `port/assets/assets.cpp`: ClipEvents also reads AnimPropActionEvent's payload (a reader of the install; no ported function).
- `world.cpp`: `igLoc_attach_a` (Kill_v16's line, the thug's shield locator) -> the ped's left hand.
- `finisher_bar.py` bar 9 "web lines" (the install's strands of the hero clip against the host's drawn strands, start within 0.15 s on the hero clip's clock), `install_events`, `host_strands`.
Tests [run]: `melee_weblines_host` 45 -> 62 checks, all ok (Kill_v13's six events hosted, three ropes, far joints on LF / RT_webEnd; Kill_v6's events and clip pairing (`_webr` 0.153 s, `_webl` 0.800 s), strands drawn from frame 10 / 48 to the move's end, near ends on the hero's webAttach / webStart within 1 mm (worst 0.00100 / 0.00123 m) 0.4 .. 1.9 s; Kill_v14's two strands from frame 86, near ends at the hand within 0.016 m at 2.05 .. 2.15 s; nothing after the move; no path, no prop web). ctest `_host$` (build of the 61 host tests): every test that ran passed (62), the 18 `Not Run` are tests whose executable that build did not make (abilities_wings_host, attach_host, camera_host, freerun_host, perch_host, launch_host, predict_host, zip_host ...), map_probe_host aborts (data), none touches these files.
Hand mutants of mine, each against melee_weblines_host, all caught: WebEndJoints not hosted (3 fail); the prop clip at the hero's phase (the near end 2.1 m off: 1); the event takes the farthest clip (1); the hero not a locator entity (1); AnimPropActionEvent ignored (4).
Live [run, fw-v* sessions of 2026-10-22 16:43 .. 16:51, `combat_check.py --sound --peds 1 --presses 1 --button Y,B --hold 0.15 --dist 1.8 --variety <class> --camera-clip <the take's>` (fin_run.sh)], `finisher_bar.py check` bars 1 .. 9:
| finisher | strands MSM2 shows | host drew (combat_webs.csv, first frame minus the event) | bars |
|---|---|---|---|
| Kill_v6 | 2 prop strands (0.153, 0.800 s) | 2 (+0.01, +0.02 s) | 1-9 PASS (finb-5#18; the first run after a reload had the known extra slow-motion window, bar 4) |
| Kill_v13 | 3 lines to the hero's webEnd joints (0.100, 1.762, 1.800 s) | 3 (-0.00, 0.00, +0.02 s) | 1-9 PASS against finb-3#3 with the camera clip cam01; against finb-10#17 (cam03) bar 2 FAILS (p95 1.72 m): the takes differ, finb-3#3 passes at 0.40 m |
| Kill_v14 | 2 prop strands (1.433 s) | 2 (0.00 s on the clip's clock; 0.81 s on the wall clock: the finisher's slow motion) | 1-9 PASS (finb-6#10; finb-1, -6, -7 were deleted afterwards) |
| Kill_v16 | 1 line, right hand to the shield locator (0.278 s) | 1 (-0.00 s), ends on the ped's left hand | 1-9 PASS on the second run (the first had the extra early slow-motion window) |
| Kill_v20 | 2 cine webs (0.395, 1.333 s) | 2 (+0.01, +0.02 s) | 1-9 PASS against finb-10#0 (place p95 1.00 m, the limit); finb-10 is deleted now: against finb-4#2, the one left, bars 2 and 3 FAIL (place p95 2.77 m) |
| Kill_v11 (accepted) | none | none | all PASS |
| Kill_v23 (accepted) | 4 cine webs | 4 | all PASS; 3 and 6 UNKNOWN (the take has no audio), as before |
Side by sides with sound (MSM2 with MSM2's sound, then the host with its own): data/scratch/claude-pedreact/out/kill_v6_webs_sbs.mp4, kill_v13_webs_sbs.mp4, kill_v14_webs_sbs.mp4, kill_v16_webs_sbs.mp4, kill_v20_webs_sbs.mp4 (v14's MSM2 half is the delivered video 14_'s: its recordings are deleted). Sheets looked at (kill_*_sbs_sheet.jpg, 16 frames 0.25 s apart, first half): v6: both sides show the thin strand from his hand to the enemy, the pair hanging from his hands to the enemy below him while he is upside down, and the strands to the floor at the end; v14: the two strands from his hands to the enemy at the pull, on both sides; v16: the line from his right hand to the ped's hand, drawn; v13: strands from his hands to the floor in the last third on both sides. Not looked at frame by frame at full size (the video is 640 px a side); the bar-9 numbers are the check.
Not done / unsure: MSM2's lead-in webs before the move (the swing web before v13 / v14 starts, the web the hero arrives on: not the move's); the web splat on the face at the end of v16 (not a web line: not looked up); where `igLoc_attach_a` is on the thug (the shield; the left hand is a stand-in); whether MSM2's prop strands are aligned to the guest (the host aligns them as the cine webs); finb-1, -6 .. -11 are gone, so the references for v14 / v20 / v13's other camera clips cannot be run again.

## Lead review (2026-10-22)

- Read: enemy.cpp doomedStagger (a doomed bot's Knockback / Generic / Stunned node replaced by the ported DeathAnim, else the generic death; at the join and
  at the release follow-up), assets.cpp (AnimPropActionEvent decoded), cineweb.cpp / melee_weblines.cpp / ported.cpp / world.cpp. One comment in enemy.h
  merged into one (97d63a221). Built: ninja + plugin from 97d63a221.
- ctest: enemy_host, synced_guest_host, melee_weblines_host, webstrike_host, webthrow_host, melee_land_host, dodge_host, ground_host, handback_host,
  combat_camera_host: 10 of 10 pass. Own mutant: AnimPropActionEvent dropped from ClipEvents: melee_weblines_host fails.
- Live [run: prlead-20261022-173058, plugin 97d63a221, pedreact_check.py]: hipster m wander 12 m, hipster f walk across 15 m, skater flee 10 m, business man
  walking away (back, traversal strike), cop wander 14 m, tourist standing: 6 of 6 OK, upright 0.12 .. 0.43 s, React_Knockdown in five, the traversal strike
  in one. None of the six drew the knock back node (enemy_staggercuts 0 here), so the replaced path itself is the worker's pr-after1 evidence (8 of 8).
- Looked at: kill_v14_webs_sbs.mp4 (12 frames): the line from his hand to the thug on both sides.
- Not established: a doom after the join (the worker's note); v20's bars against an MSM2 take (finb-10 deleted by the lead's cleanup the same day, the
  remaining finb-4#2 fails bars 2 and 3 on placement, not on webs).
