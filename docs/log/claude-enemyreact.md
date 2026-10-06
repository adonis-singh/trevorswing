# claude-enemyreact log

Owner: claude-enemyreact (Claude), worktree data/worktrees/claude-enemyreact (branch claude-enemyreact), scratch
data/scratch/claude-enemyreact. Workstream: step 3, enemy side: GTA peds hit by Trevor react the MSM2 way (the
unarmed Kraven hunter's reactions), the real synced-attack alignment instead of claude-combat's 0.56 m stand-in, and
the moves outside the normal melee path (finishers, takedowns, BackAttack, BlockBreaker, web-yank, MeleeAir with a
target, jump to an air target). RE notes: docs/re/enemy-react.md.

## Handoff

- Merged: the enemy clip pipeline (9b9396af0): graph_data / extract_anims / extract_skeleton / retarget / bake_classes
  take the hunter (`--actor hunter`); baked from main 9b9396af0 into data/anim/ycd/trevorswing@enemy0.ycd (321
  classes) and data/anim/graph/hunter_clips.tsv (data/scratch/claude-enemyreact/bake.sh, under data/locks/bake).
- On the branch (not merged yet): HostEnemies (gta/plugin/src/msm2host/enemy.{h,cpp}) and its wiring (World ped
  control, Output::enemy, MeleeGuests, HostMeleeSynced's guest-anchored alignment), BakedClips (shared by
  GraphSwingAnim and the enemy graphs), the WAM graph runtime's node registry (for the bot react graph).
- STAND-INs (named in enemy.cpp / melee.cpp): the react decision (by knockback level, as MSM2 chose in the takes),
  the KnockUp / Flung flights (with the recorded node values), the synced manager (guest-anchored sync-joint
  alignment, no anchor modes / windows / modifiers).
- Next: the bot react graph port (port/bot, data/scratch/claude-enemyreact/react/react_hunter.twam built by
  gta/plugin/tools/wam_graph.py), the KnockUp state 0x8497e0 port, then the SyncedAnimManager port.

## 10-06 21:00-22:30 Recon, data, first cut

- MSM2 takes at peter_motorpool (msm2 / msm2b, fight.py: ground combo, launcher + air combo, pound, finisher, web
  strike, yank): dev/enemyreact-1 (every BotState OnEnter, HitReactGame / BotReaction* component calls),
  dev/enemyreact-2 / -3 (StaticStateMachine::SetState 0x3675f10 with class and params, the anim requests 0x28c7080, the
  reaction states' OnEnter / update / OnExit images with the bot matrix and mover, the synced manager's start / update
  / solve), dev/enemyreact-5..7 (the react graph runs and their node handler traces). Findings in
  docs/re/enemy-react.md.
- The bot's reactions are BotStateSyncedHitReact (the guest clip React_<attack>, joined to the hero's manager at the
  hero clip's SyncedAnimImpactEvent) then the react graph's attack reaction at the hero clip's SyncedAnimReleaseEvent
  (KnockUp, Flung, WallFlop, HitReactGame), then GroundFlop and Stunned's React_Prone_GetUp after a landing.
- Recorded knock up flights (dev/enemyreact-7): the launcher rises to its PeakHeight 2.64 m at TimeToPeak 0.568 s
  (9.3 m/s at the start), drifts 1.25 m/s away; air hits hold the bot (PeakHeight 0, a 0.25 m descent over 0.5 s,
  ~3 m/s travel) for the juggle.
