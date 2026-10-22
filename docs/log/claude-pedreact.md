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
