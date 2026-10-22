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
