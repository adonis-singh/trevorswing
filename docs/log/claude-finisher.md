# claude-finisher log

## 2026-10-11 Finisher path recon (static + dev/finisher-3)

- Read: the Y+B chord is the HeroButtonCache action kActiveFinisher (0x80012eae), buffered by the WAM attack picker's
  slot 6 (0xfcb280), taken by the melee transition (TM vf46 0x1108b50 -> 0xfc7740 / 0xfc7b30), target-picked as kind 6
  (SelectFinisher 0xfaded0, TP_Valid with the tracker test 0xfc4580) and run through the graph node CanDoFinisherOnTarget
  0xfd7700. Full path and gates: docs/re/finisher.md.
- finisher-3: all four presses were buffered (slot 6, kind 6) and kept (no lock 0x38 / 3, combo count 3), the graph ran
  MacroAttackType, ButtonType, CanDoFinisherOnTarget and stopped. Candidates in range: only mounted guns (WAMTarget flags
  0x40800, never on the ground) and, standing on a gun, hunters 2.8 m below the hero. Best explanation: no valid
  finisher target (80 %).
- Hook spec re/specs/enemyreact/finisher_gates.spec (validated with msm2.merge_specs together with focus.spec,
  picks.spec, state.spec): fin_pressed, fin_keep_lock, fin_keep_incombo, fin_tm_melee, fin_lock_update, fin_tp_query,
  fin_tp_hold, fin_sel, fin_valid, fin_trk_ok (+ level, blocker), fin_node_cando, fin_ctx, fin_move_started; two optional
  `copy` hooks (combo count, finisher range) commented. Not loaded in the game (no session run).
- Wall clock: the whole recon about 2.5 h; the take scans take under 2 s each (data/scratch/claude-finisher).

## Handoff

- Next take: fight.py `nearest()` must skip WAMTargets without kOnGround / kNearGround (flags & 0x3000 == 0: the mounted
  guns, 0x40800) and keep |dy| < 0.5 m; hold Y+B for 2+ game-frames; load finisher_gates.spec with the three specs of
  finisher-3. Read fin_valid (post rax per candidate), fin_trk_ok (post rax, trk +0x74), fin_ctx (ctx +0x80, +0x50).
- Open: the identity of the two per-frame wam_query callers (the new spec splits them by `callers`), why the lock-on
  query is absent at 12529-12673, FinishersDuringComboDisabler / ActivityCluePreventFinishersHelper (no direct
  reference found), BotStateRequestTakedownYank.
- Worktree data/worktrees/claude-finisher, branch claude-finisher; scratch data/scratch/claude-finisher (delete with the
  row).
