# claude-fincover: the ped stays standing in a finisher (the user, 2026-10-13, playing)

Worker claude-fincover (Claude Sonnet 5.5), worktree data/worktrees/claude-fincover, branch claude-fincover (rebased on main 43193a5ba, head see the hand-back). Scratch data/scratch/claude-fincover.
The user: "Also some finishers where he puts the guys between his thighs and flips them doesn't animate with the peds/cops at all? The ped just stays standing."
Tags: [run] I ran it, [read] I read it.

## Cause, as far as it is shown
1. [run, live, before] Any task another system gives the ped while MSM2 drives him replaces the clip task (the primary slot, GtaClipSink), and nothing noticed. Reproduced
   with `gta/harness/task_steal_check.py` (combat_check.py plus `CLEAR_PED_TASKS_IMMEDIATELY` and `TASK_STAND_STILL` on the peds 1.2 s after each join): three
   Y+B finishers (kill_v24, v23, v20), session fin-steal-before-20261013-212844: the bot host kept sending phases for 262 / 195 / 228 frames while GTA reported
   the clip not playing for 173 / 106 / 143 of them (`enemy` column, sent/gta = x/-1): the ped stands there. This is the user's picture, and the gunman of the lead's
   P5 (aim task every frame, commit 897c85a76) is one source of such a task; the lead's fix removes that source for taken peds, it does not stop the next one (a flee
   task, a scenario, GTA's cop AI). [read] nothing in HostEnemies asked whether GTA still played the clip.
2. [run, live, before] Without such a task every pickable move plays: 9 different finishers (kill_v11, v13, v14, v15, v16, v17, v20, v23, v24; 16 finishers in all), 3 stealth kills (v2, v3, v4) on
   clean peds and on armed standing cops all sent == GTA's clip time (fin-base-civ*, fin-base-cop, fin-back-*). So the move "between the thighs and flips" is
   not one whose enemy clip is missing: see the table (every ground move's enemy class is in the hunter graph, baked, and in the installed enemy0.ycd).
3. Which move the user means: not decided. The stealth kill Stealth_Kill_v3 is MSM2's "Takedown_Throw_LegSqueeze_Throw" (its sound event, docs/log/claude-audio-combat.md);
   his two messages came together with "one takedown ... the cop was still shooting me / in his shooting pose" (P5). His session log
   (data/scratch/claude/play1_out.txt) has 62 wam_start lines, all ground moves: ComboGround1 22, WebStrikeGround 14, ComboGround2 11, ComboGround3 5, ComboEnderGround 3,
   FinisherGround 3, StealthKill 2, KnockUp 1, ComboRailing1 1 (the action is the last action node of the line's `path`); the log does not say which variety.

## The moves (the table, [read] from the graph with data/scratch/claude-fincover/lsmoves.py, [run] by tests/host/synced_guest_host)
Peter's WAM graph has 82 action nodes and 117 (hero class, react class) pairs (HostWam::animPairs). Pairs whose react class is not in the bake: 4, all unreachable:
| action | hero class / react class | why not reachable in the host |
|---|---|---|
| FinisherAirNonKill (45, 115) | WAM_NonKill_Air_1 / React_WAM_NonKill_Air_1 | not in hunter.tsag; a finisher is a kill at any health (finisher_host.cpp) |
| FinisherAirToGroundNonKill (37, 112) | WAM_NonKill_Air_To_Ground / React_WAM_NonKill_Air_To_Ground | the same; its other variety React_WAM_NonKill_1 plays |
| StealthKillPerchToPerch (71) | StealthStrike_WebPopUp / React_StealthStrike_WebPopUp | HeroStateMeleeSyncedToPerch is not hosted (ported.cpp RequestSyncedToPerch) |
| TraversalStrikePerch (91, 102) | TraversalStrike_Perch / React_TraversalStrike_Perch | the same |
Every other pair: hero class and react class are in the graph tables and baked (peter_clips.tsv / hunter_clips.tsv), and the react clip is in
data/anim/ycd/trevorswing@enemy0.ycd (606 clips; every hunter_clips.tsv row has its clips there) [run].
Moves the picker can start against a ped in the host and that synced_guest_host runs (28), each: the ped joins the manager, plays its clip to the end:
FinisherGround 11 (kill_v6, v11, v13, v14, v15, v16, v17, v20, v23, v24, v26; v22 needs the Symbiote, v25 / v28 Iron Arms: excluded by MSM2's own variety filter),
StealthKill 4 (v1 .. v4), ComboGround1 / 2 / 3, ComboEnderGround v1 / v2 / v3, KnockUp, CarryUp, WebStrikeGround, TraversalStrikeGround, ParkourAttack, DodgeUnder, BackAttack.
Per move [run]: joined 28 of 28, ped clip phases sent to 0.39 .. 1.00 (the move's own end), 28 of 28 play. Before my change: also 28 of 28 offline (the fake world never
loses the clip); the case that failed live is the lost clip task, tested below. Ground combos 2 / 3 and the enders, KnockUp ... are run as bare moves (hero class and
react class by name, the tags a bare hero clip needs added): their real picks need combo depth, which the press rig does not reach.
The air, wall, railing and perch moves of the table have their react classes baked (air finishers Kill_Air_v1 .. v6, AF_Air_Kill_*, Air_Cat_Finisher, Kill_Air_To_Ground_v1,
Combo_Wall_*, Wall_Thrash_*, Combo_Railing_*, ...) and are not run by this test (the air state hosts its own guests, air.cpp; not looked at).

## What changed
1. `enemy.cpp` (HostEnemies::frame, the clip send) [ours]: a clip GTA reports no longer playing for two frames in a row (`ClipSink::lost()`, GtaClipSink: clip started and
   not IS_ENTITY_PLAYING_ANIM) is played again at the phase it has reached, without a blend; at most four times for a bot (a task that is taken at once is not won by
   asking again). `enemy_replays=` in the plugin status. `traversal.h` ClipSink::lost, `anim_gta.h`.
2. `wam.cpp` / `wam.h`, `ported.cpp` (two lines in setGuests), `traversal.h` MeleeGuests::canPlay, `enemy.cpp` HostEnemies::canPlay [ours]: MSM2's own
   RequireReactAnimExists (the anim plug's +0x30; the picker asks DriverCheck 0x3258070 for the react class on the target, which was "not hosted" and threw) is set
   in the host's copy of the graph on the anims of every action with more than one anim, and DriverCheck answers "the bot host has the class and its clips baked". A
   variety whose react class the ped cannot play is not picked while another is. Nothing is excluded today (all 28 are playable): this is the guard for a bake that
   loses a clip. Not set on an action with one anim (no other to pick; with none left the picker returns a move with no variety, which crashes the start; [run] in the
   test while building it). The four unplayable classes above are unreachable, which the test asserts.
No ported function under port/ was changed. Moves excluded from the pick: none today.

## Tests (tools/capped.sh, ulimit -c 0) [run]
`synced_guest_host` (new, ctest synced_guest_host; shared rig tests/host/synced_pair_rig.h, which takedown_press_host now includes instead of its own copy;
fake_ped_world.h records the phases, the plays and a task another system takes):
- the rule: for each of 28 moves the ped joins and plays (phases >= 10, last > 0.3); the sweep reaches at least 24;
- the canary: 117 pairs, the unplayable classes are exactly the four above;
- the fault: a task replaces the ped's clip after 30 frames: the clip is started again (2 plays), at the phase it had reached (no restart), ends where the unbroken run ends;
  a ped whose task is taken at once is asked at most 4 times more;
- the exclusion: with only React_Kill_v13 playable, 40 finishers all pick Kill_v13; an action with one anim is still picked when nothing is playable.
Mutants of my own (each against synced_guest_host), all caught: the watchdog never fires (2 checks fail); no cap on replays (1); the replay restarts at phase 0 (1);
HasClass answers false (28: the join then plays React_Knockback instead); guests refused (28); DriverCheck always true (1: the exclusion check); the flags never set (1); the flag also set on single-anim actions (1: ComboGround1 no longer picked when nothing is playable).
Other host tests with the change [run]: finisher_press_host, takedown_press_host, melee_manager_host, enemy_host, melee_range_host, hit_pause_host, hit_audio_host, jump_to_air_host, air_melee_ped_host, melee_land_host, finisher_feel_host, finisher_camera_host, webstrike_host, melee_weblines_host pass; webthrow_host FAILS its "Y alone, unarmed: the kick throw" checks: the lead's d9e84f601 (a held Triangle swings an unarmed ped round, no kick throw) changed that behaviour on main; not from this change (not run on a build of main to prove it).

## Live (GTA lock held 21:12 .. 21:32, headless, silent) [run]
Plugin built from the branch (e4c7dc632), hot-swapped into the booted game.
- before: fin-steal-before-20261013-212844 above (gta-not-playing 173 / 106 / 143 frames).
- after: fin-steal-after-20261013-212930, the same script: gta-not-playing 3 / 3 / 3 frames per ped (kill_v26, v23, v14), `enemy_replays=3`, sent == GTA's time again. Contact
  sheet (36 frames, 0.5 s apart) looked at: Trevor kicks, vaults and drops each of three peds; each ends lying on the ground while Trevor stands over him, none stands
  through the move.
- no regression: Y+B on civilians and armed standing cops (fin-base-*), X from behind (stealth v2, v3, v4 played; the fourth ped, already aware, got a knockdown), the
  gunman strike (fin-gun: no fatal).
The clip pack was not touched (nothing was baked), `anim/pack.py` not run. No file of data/anim was changed.
After the session the game was stopped and the lock released; the main checkout's gta/plugin/build holds main HEAD again (rebuilt with build.sh).

## Not done / unsure
- Which of the user's finishers is "between his thighs": not identified (his log has no variety). If it is one of the 12 played clean it plays in every run I made; the cause I
  reproduced is a task taken from the ped, not a missing clip. If it was a wanted-level cop, the watchdog covers it only if GTA reports the clip gone (IS_ENTITY_PLAYING_ANIM
  false); a task that keeps the ped's body while the anim still counts as playing would not be caught.
- kill_v6 was not drawn live (offline it plays); kill_v26 only live under the task theft; of the 11 pickable finishers 9 were seen playing clean and live.
- The air, wall, railing finishers' enemy side is read from the tables only.
- Whether the 2-frame / 4-replay numbers are right for real GTA tasks: measured only with TASK_STAND_STILL after CLEAR_PED_TASKS_IMMEDIATELY.

## Lead review (claude, 2026-10-13 night)

- Stacked on main 43193a5ba in data/worktrees/claude-phase1 (3 commits, no conflict); builds. [run] synced_guest_host, finisher_press_host, takedown_press_host,
  melee_manager_host, enemy_host, webwhip_host, finisher_feel_host, finisher_camera_host, hit_audio_host, melee_weblines_host, webstrike_host pass.
- webthrow_host failed, as the worker said, and it was the lead's doing: since bebddbc67 a held Triangle swings an unarmed ped, and the kick throw's scenes (checked
  against MSM2's takes) had lost their way in. Fixed by the lead: `g_holdSwingsPeople` (traversal.h, on in the plugin); the scenes run with it off. headcheck had not
  run that test.
- Lead mutants [run]: one replay more than the cap (`<=`): synced_guest_host FAILS (caught). The lost frames need not be in a row (no reset of the count):
  PASSES (not covered; a clip that drops single frames far apart would be replayed where the rule says two in a row).
- [read] takePed already blocks GTA's events on a taken ped (SET_BLOCKING_OF_NON_TEMPORARY_EVENTS), so GTA's own AI should not take the clip; what did was the
  plugin itself: GtaThreats::steer gave a gunman his aim task while he was a guest (fixed the same night, threats.cpp: a taken ped is no attacker). The user's two
  notes (the finisher "between his thighs" whose ped "just stays standing", the cop "still shooting me/ in his shooting pose" in a takedown) fit that one cause,
  and Stealth_Kill_v3 is MSM2's leg squeeze throw; that they are the same case is the lead's reading, not shown. The watchdog here is the net under it.
- Live [run, steal3-20261013-214913, task_steal_check.py --peds 1 --presses 1 --button Y,B --hold 0.15 --dist 1.8 on the stacked build]: react_kill_v20; the ped's
  tasks cleared at row 101: GTA reports the clip not playing for 2 frames (101, 102), then it plays again at the phase it had reached (sent 0.421, GTA 0.417);
  enemy_replays=1; the ped dead at 4.41 s. (`--focus` no longer exists in combat_check.py; the worker's and older commands that pass it fail on the argument.)
- Seen and not explained: at the start of the lead's first run Trevor stood at the hospital's respawn point with state gta, last_exit=scripted, 15 s after a
  run that had done nothing; a second reload of the same build was stable for 24 s. Not reproduced.
