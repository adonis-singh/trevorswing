# claude-enemyreact log

Owner: claude-enemyreact (Claude), worktree data/worktrees/claude-enemyreact (branch claude-enemyreact), scratch
data/scratch/claude-enemyreact. Workstream: step 3, enemy side: GTA peds hit by Trevor react the MSM2 way (the
unarmed Kraven hunter's reactions), the real synced-attack alignment instead of claude-combat's 0.56 m stand-in, and
the moves outside the normal melee path (finishers, takedowns, BackAttack, BlockBreaker, web-yank, MeleeAir with a
target, jump to an air target). RE notes: docs/re/enemy-react.md.

## Handoff

- Merged: the enemy clip pipeline (9b9396af0, baked into trevorswing@enemy0 / hunter_clips.tsv); the combat state
  change (claude-combatstate a9ba2911d, see 10-07 00:20).
- On the branch (not merged yet): HostEnemies (gta/plugin/src/msm2host/enemy.{h,cpp}) with the exact bot react graph
  (port/bot/react_graph.cpp, msm2/bot_react.h; tests/bot bot_react_replay 0 mismatches on dev/enemyreact-9), the host
  react context, World ped control (take / place / pose / release with GTA ragdoll), MeleeGuests, HostMeleeSynced's
  guest-anchored alignment, the per-frame `enemy` plugin log column.
- The exchange boundary (user's design, enemy.cpp Bot::Phase): MSM2 drives a hit ped through synced reactions,
  staggers (generic reacts), launches and air hits; GTA's euphoria ragdoll takes it at a fly back (final blow), a knock
  up's fall (knockdown), an air reaction without a follow-up, or death, launched with the bot's motion. An exchange
  without a knockdown hands the ped back to GTA's AI standing.
- STAND-INs: the react context fields MSM2 fills from bot components GTA lacks (enemy.cpp context()), the follow-up
  motions (the KnockUp node's values without its percent variances, not 0x849a60), the synced manager (guest-anchored
  sync-joint alignment, no anchor modes / windows / modifiers). Unhosted react node kinds throw.
- data/gta/tuning/react_hunter.twam: `gta/plugin/tools/wam_graph.py build 8354EB3574D2F8FC <defaults> <out>` with
  defaults from `wam_graph.py types` + tests/wam wam_type_defaults twice (data/scratch/claude-enemyreact/react/).
- Not merged on purpose: unhosted react node kinds (MeleeWallFlop, AirKnockDown, Stunned, Knockback, attack
  responses ...) throw, which hands Trevor back to GTA mid-fight; merge once those are hosted.
- Next: host the remaining follow-up kinds the hunter graph picks, the KnockUp state port (OnEnter 0x8484f0, update
  0x8497e0 / 0x849a60, params from the executor 0x4b89b0), the hero side of the launcher (MSM2's hero rises with the
  enemy into MeleeAir; in GTA Trevor stays on the ground, so no air juggle connects: claude-combat's melee), record
  0x36a0db0 / 0x36a0d30 for the replay's last CheckWantsSyncedReact run, finishers / takedowns (moves without a
  HeroStateType) and the SyncedAnimManager.

## 10-07 00:30-01:10 Reaction runs exact, GTA juggles

- Replay (tests/bot bot_react_replay, sessions dev/enemyreact-9 and -11): 209 hunter runs (DamageImpact, DamageIncoming
  and 744 reaction-output runs 0x4c88f0), 9086 checks, 1 mismatch (a CheckWantsSyncedReact run needs 0x36a0db0).
- Follow-ups: MSM2 picks them when the synced reaction releases: the synced node's OnRelease output (OnDone at its end)
  is fired (0x4c88f0, on the context vf12 rebuilds, later candidates win) and reaches the KnockUp's ContinueSyncedReact
  (0x4dc2c0 registered under it for five classes). The host does the same at the hero clip's SyncedAnimReleaseEvent.
- The WAM picker's killing-blow check (0x36a5f00 / 0x3424ce0 / 0x3424a70) threw in the air follow-up; hosted on GTA's
  health (a hit that takes the ped to 100 is a kill).
- GTA enemy10 / enemy11: ground combo on a ped: react_combo_ground_1 / 2 / 3 synced on each hit, then back to GTA's AI
  standing; launcher: react_knockup_attack, the KnockUp flight (the node's 3 m / 0.6 s), GTA ragdoll at the fall (3
  ragdolls); crowd: several bots at once. No fatal. Videos (Mac ~/Desktop/trevorswing-videos/enemy-reactions/):
  sbs_combo / sbs_launcher (MSM2 dev/enemyreact-9 left, GTA right), gta_combo_ped, gta_launcher_knockup_ragdoll,
  gta_juggle_crowd, gta_combo_crowd, combatstate_*.
- Differences seen: MSM2's 5-press combo ends with the thug knocked far (the ender's follow-up); in GTA the ped stays on
  its feet after 3 joined hits (Trevor's later presses did not join it). In MSM2 the launcher takes Spider-Man up into
  three MeleeAir hits; in GTA Trevor stays on the ground and the ped falls into GTA's ragdoll.

## 10-07 00:20 Combat state only once a fight begins (user)

- Branch claude-combatstate (merged a9ba2911d). Every GTA ped stays an attackable enemy (WAM picks, the web strike's
  ranged target), but MSM2's TargetData set (HTM vf12's combat words +0x801 / +0x802, CombatTracker's attackers) is the
  peds in the fight (WorldEnemy::fighting, GtaWorld::enemies): GTA's combat AI on the player (IS_PED_IN_COMBAT), a ped
  Trevor hit until it flees / dies / leaves 50 m, the police peds while wanted. CombatTracker leaves combat by its own
  CombatEndedQuietTime.
- GTA (sessions cs1 / cs2 / cs3, data/scratch/claude-enemyreact/combatstate.py): downtown_travel (claude-combat's 60 s
  pad) 0.0% of host frames in combat (claude-combat measured 92% before); downtown_air_tricks 0.0%, TM +0x802 bit 3
  (X = trick) set in swing_release / swing_jump; peter_air_tricks at its perch spot: air_trick plays, 0% combat; X near
  a ped still attacks (ground combo, swing kick) and starts combat; fight_leave: combat from the first hit (frame
  8696) to 2 s after Trevor swung away (9603); a hostile ped attacking idle Trevor: 99.9% in combat.
- Not changed by it: stealth takedowns (StealthKill* have no HeroStateType, not hosted). Seen: fatal_handback
  "HostKickCheck: unreachable for the no-target swing kick: 0xfdd430 (one target)" on an air X near a ped.

## 10-06 22:30-10-07 00:30 React graph, GTA reactions

- GTA enemy3..6: the peds stood in GTA's pose until the enemy dictionaries were requested; then the synced reactions
  play (react_combo_ground_1..3 re-joined per hit), the launcher lifts the ped 2.6 m, a combo ender flings it.
- The react graph port matched MSM2 once: binds by the plug id word, omitted plugs keep their signals, value objects
  sized by plug, the special react asked lazily, CheckWAMAction, and the snapshot's 12 missing nodes (wam_graph.py
  node arrays by element type). take dev/enemyreact-9 (react4.spec: graph runs + world calls) is the replay's test set.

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
