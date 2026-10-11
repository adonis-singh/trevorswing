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

## Round one (2026-10-11): the decision code of the active finisher, ported (worker session, branch claude-finisher)

Question the host asks: "can the hero finish this target now, with how many bars, and does it kill". Answered by `port/finisher` (header
`port/include/msm2/finisher.h`, notes `docs/re/finisher.md` "Round one"), config readers `port/assets/finisher_config.cpp`.

| Function | RVA | File | Oracle cases / mismatches | Mutants caught | Replay (dev/finisher-4) |
|---|---|---|---|---|---|
| Level | 0xfc4500 | port/finisher/tracker.cpp | 1,000,000 / 0 | 70/70 | 10,099 calls vs the recorded level, 0 mismatches |
| CanFinish | 0xfc4580 | tracker.cpp | 1,000,000 / 0 | 70/70 | 10,099 calls (all true in the take), 0 mismatches |
| CanKill | 0xfc4320 | tracker.cpp | 1,000,000 / 0 | 70/70 | none recorded (no hook on it) |
| Damage scale | 0xfc4440 | tracker.cpp | 1,000,000 / 0 | 70/70 | none |
| Flat damage test | 0xfc4570 | tracker.cpp | 1,000,000 / 0 | 70/70 | none |
| FinisherLocked | 0xfc4cc0 / 0xfc4cd0 | tracker.cpp | 1,000,000 / 0 each | 70/70 | none |
| Configure | 0xfc3a10 (the part after Component::vf0) | tracker.cpp | 1,000,000 / 0 | 70/70 | none (hook spec written) |
| OnActivate | 0xfc3a80 | tracker.cpp | 1,000,000 / 0 | 70/70 | none (hook spec written) |
| Tracker state (+0x74, +0x75, +0x76) | 0xfc4a40 | tracker.cpp | 1,000,000 / 0 | 70/70 | none (hook spec written) |
| Batch update (percent, state, level-0 bit) | 0xfc3c10 | tracker.cpp | 1,000,000 / 0 | 70/70 | none (hook spec written) |
| Graph nodes' decisions | 0xfd7700 / 0xfd7770 | tracker.cpp (CanDoFinisherOnTarget, CanFinisherKillTarget) | 1,000,000 / 0 on the exe nodes themselves | 70/70 | the CanFinish part as above |
| AddFocus = SpendFocus | 0x10f1ed0 | port/finisher/focus.cpp | 1,000,000 / 0 | 56/57 | 4 calls (2 hits, 2 finisher spends), 60 checks, 0 mismatches |
| Bar count, bars available | 0x10f28f0, 0x10f2910 | focus.cpp | 1,000,000 / 0 | 56/57 | see above |
| Resets | 0x10f2d50, 0x10f3130 | focus.cpp | 1,000,000 / 0 | 56/57 | none |
| FocusAvailable | 0x10f2b60 | already wamuser::FocusAvailable | (wamuser_oracle) | - | - |
| ComboCount, InCombo, not locked, MoveStarted | 0xfb9c00, 0xfba480, 0xfba430, 0xfba4f0 | already port/wamuser/user.cpp | (wamuser_oracle, wamuser_combo_oracle) | - | - |

Commands (from the worktree root; `ulimit -c 0` first; the oracles and config check need the game files, `MSM2_DIR` or `~/Games/MSM2`):

    cmake --build build --target finisher_tracker_oracle finisher_focus_oracle finisher_tracker_replay finisher_focus_replay finisher_config_check -- -j 6
    build/tests/finisher/finisher_tracker_oracle data/recordings tests/testset.txt 1000000     # 22.9 M checks in 8 s
    build/tests/finisher/finisher_focus_oracle   data/recordings tests/testset.txt 1000000     # 9.7 M checks in 2 s
    build/tests/finisher/finisher_tracker_replay data/recordings tests/testset.txt dev/finisher-4
    build/tests/finisher/finisher_focus_replay   data/recordings tests/testset.txt dev/finisher-4
    build/tests/finisher/finisher_config_check
    # mutants: data/scratch/claude-finisher/mut.py <source> <target> <command...> < mut_tracker.txt (70) / mut_focus.txt + mut_focus2.txt + mut_focus3.txt (57); one-line changes of
    # tracker.cpp / focus.cpp, the oracle must fail

What the oracles are: the original functions of Spider-Man2.exe, mapped as in the other oracles, called on random fake objects (byte images in the
engine's layout, 25 % to 85 % presence of each component, NaN / inf / -0 / denormal / threshold-edge floats) beside the port. The engine calls
the functions make (handle lookups 0x29bd7b0, class tests 0x29ba530, component lookups, hostility 0x36a60a0, the health getters, the message bus
0x2a3eea0, ...) are stubs answered from the fake world; every stub call is logged with its arguments and the port's Env calls are logged the
same way, and the two ordered logs must be equal (this is what catches an Env call made too often, in the wrong order or with the wrong argument).
Messages the focus manager posts are compared field by field (+8, +0x18, +0x138, +0x139, +0x148). The trackers' images (0x80 bytes) and the manager's
(0x140) are compared whole after every state-changing call.

Mutants (one-line changes of tracker.cpp / focus.cpp, thresholds, NaN branches, bit numbers, operand roles, event hashes, operand order of non-commutative
float operations; `mut.py` rebuilds the oracle and runs 300,000 cases): tracker.cpp 70/70 caught, all by mismatches. focus.cpp 56/57: 53 by mismatches,
3 by the oracle timing out (g25, g28, h52: the mutant loops forever or indexes past the bars), 1 equivalent that survives (g29, `rest < -1` instead of
`rest < 0` in the spend loop's second test: that branch is reachable only with a NaN, where the original and the port loop forever, so the oracle never
generates it). A first list had ten more equivalents (the amount is never 0 where `<` vs `<=` was mutated; the open-bar clamp absorbing an off-by-one;
`used > count` and a flags bit nothing reads) which I replaced by mutants that change the result. Against the **replays alone** the CanFinish mutants
m01..m09 are caught 6 of 10 (the take has bars 3 above every level, a state bit 3 never set, a blocker that always returns 0, and the exclude component
answered by the replay): the oracle is the gate, the replay a check that the layout and the real values pass.

What the replay is: finisher-4 has the CanFinish hook (fin_trk_ok with the tracker image, the level and the blocker) and the WAMTarget components
(wt_upd), so 10,099 calls are replayed with the target's flags of the last wt_upd record of that component and the recorded level / blocker. All of
them are positive (every call returned true), so the negative decisions are the oracle's. The take has no hook on CanKill, the update, configure or
activate: the hook lines that would record them are in `re/specs/enemyreact/finisher_tracker.spec` (validated with msm2.merge_specs together with
finisher_gates.spec, focus.spec, picks.spec, state.spec; not loaded in the game).

What the data says (finisher-4, nine trackers): configure's setup record is WAMTarget::vf7 0xfdc800's (see docs/re/finisher.md): threshold / damage /
percent -1, always / of-phase false for all nine; level 1 (eight) or 2 (one, percent 0.5 = HeroMeleeConfig HeavyBot); state byte 1 (possible) and
timer 0 at every call: **the global byte 0xb216a20 is 0 in the image, so the update sets "possible" at once** and the shipped game never runs the state
rules. The blocker returned 0 at all 10,099 calls.

Config values read from the install at run time (`port/assets/finisher_config.cpp`, `finisher_config_check` 16 checks): HeroMeleeConfig
`DefaultFinisherDamagePercents` (HeavyBot 0.5, MeleeWeaponBot 1, ShieldBot 1) through HeroConfigShared.MeleeConfig; BotConfigHitReactGame
`ActiveFinisherBarsRequired` (lizard 5, Kraven 2, unauthored 1); WAMTargetPrius' five override fields (unauthored: -1, -1, -1, false, false, the values
the nine trackers held); HeroSpiderAssaultConfig `Segments` and `RageModeMultiplier` through HeroConfigShared.SpiderAssaultConfig. A config authors
only what differs from the class default and the class defaults are not in the install: the unauthored values above are the take's, the others (a
segment's unauthored numbers, RageModeMultiplier) are 0 here and **unverified**.

Guesses and things I could not explain:
- **0xfc41b0 (the blocking behavior) is behind `TrackerEnv::BlockingBehavior`**, not ported: it walks the BehaviorHost's (class 0xc1e3820) active
  behaviors under the host's lock and compares each one's vf+0x58 with the thread-local id 0x4b24a0 (or derives with 0x327c850). In the take it
  returned null 10,099 times; what blocks a finisher (FinishersDuringComboDisabler, ActivityCluePreventFinishersHelper) is still the open item of the recon.
- The health component's class is tested through vf+0x48 and ClassInfo_IsA against 0xad82720 (`IsHealth`); I did not identify the class by name
  (the +0x1a1 byte is "no finisher possible": probably the dying / invulnerable lock).
- 0x3470de0 (health fraction), 0x447080 (health of the current phase), 0x3ef7d0 / 0x760810 (the bot's weapon), 0x3f1c40 (bot type test), vf+0x328
  (bot kind), 0x5ea5b0 / 0x4b1010 / 0xfb5500 (the airborne finisher conditions) and 0xfc35d0 (the target's part kinds) are Env calls: their meaning
  is the names I gave them from how they are used; none is ported.
- The original **crashes** in 0xfc4440 when +0x76 bit 5 is set, the damage is negative and the actor has no health component (it dereferences address
  0x1c); the port returns the percent value instead. The oracle never generates it.
- The original **loops forever** in AddFocus's spend loop (0x10f22f0) when a bar's fill is -inf (-inf - -inf is NaN, and `jb` on a NaN loops): the port
  copies the loop (the jump conditions are the instructions' own, including the NaN cases), so it loops too. The oracle's fills avoid -inf and its factors
  are finite for that reason.
- AddFocus posts each message with options the engine call takes on the stack (r9, the stack words +0x20 and +0x40): two kinds, checked in the oracle
  (the gain and bar-step events: no handle pointer, a5 = 0, a9 = 1; all others: the sender's handle by pointer, a5 = 1, a9 = 0). `FocusEnv::Post(hash)`
  hides them; the host must apply this table. The message struct must start zeroed.
- The sender handle of a message is 0x29ba730 on the manager (the actor's handle); in the oracle process that function is the swing oracle's stub, so
  this oracle recomputes it with the original's formula.
- `Gain()` reads the segment arrays past their count the way the original does (`FocusConfig::segments` must have at least `bars` entries).

Wall clock: the round took about 50 minutes (07:17 to 08:05 on 2026-10-11): reading and the tracker port with its oracle about 20 minutes, the
detached mutant runs 12 minutes (tracker, 70 mutants) and about 30 minutes (focus, 57 + 15 + 1, many of them waiting on the oracle's 60 s timeout), the
focus port and oracle about 15 minutes. One oracle run of 1,000,000 cases: 8 s (tracker), 1.3 s (focus).

## Handoff

Done in round one: the decision code (tracker, CanFinish / CanKill / level / damage scale / locked, configure, activate, the state and batch update, the
node decisions; AddFocus = SpendFocus, bar counts, resets), the config readers, oracles, replays and the hook spec for the missing dumps.

**Not ported / not done**
- The two WAM graph node handlers in `port/wam/nodes.cpp` still `NotPorted` (WAMCanDoFinisherOnTarget 0xfd7700, WAMCanFinisherKillTarget 0xfd7770).
  Their decisions are `finisher::CanDoFinisherOnTarget(tracker, ctx +0x50, env)` / `CanFinisherKillTarget`; the adapter needs the World to resolve the
  tracker (`[WAMTarget +0x6c]` through 0x29bd7b0) and a TrackerEnv: six lines per node once `wam::World` (5 implementers) or a side interface carries them.
- SelectFinisher 0xfaded0 / TP_Valid 0xfb51d0 (already ported in port/wamtarget; its `World::FinisherAllowed` is now `finisher::CanFinish`), the blocker
  0xfc41b0, 0xfc4660 (hold / marker), 0xfc3eb0 (prompt-active), the lock-on query: unchanged.
- The finisher moves, SelectFinisher's variety pick (0xfdb4d0), the message handlers a finisher posts (0xa8b23d43, 0x259ccc86), and everything
  after the decision (HeroStateMeleeSynced is hosted).
- No replay of the update, configure, activate, CanKill: the take has no hook for them (`re/specs/enemyreact/finisher_tracker.spec` is the next take's).
  Replay of the focus manager covers only the 4 calls finisher-4 made (two +3 hits with the bars forced full, two -200 finisher spends: bars 100 / 100 / 100
-> 100 / 0 / 0, full bars 3 -> 1, open bar 2 -> 1); the spends skip the factors (flags 10) and the hits land on bars the spec forced full, so the gain path with the segment, perk, rage and hero factors is the oracle's alone (the replay assumes factor 1, no rage mode, no perks).

**What the host must supply** (`finisher::TrackerEnv`, `ActivateEnv`, `FocusEnv` in msm2/finisher.h; one implementation over the host's actors):
- `Resolve(handle)` and the component reads of the health (class 0xc21e6b0 / base 0xad82720: +0x1a1, +0xa0, +0xd0, +0x100 bit 1, vf+0x50, the
  fraction, the phase health), of the WAMTarget (0xb2173d0: +0x108 | +0x10c flags, +0x68 part, +0x6c tracker handle) and the Bot (kind, type tests,
  weapon). For a GTA ped the host maps its own state: a ped is "finishable" when it has an `Obj` the host gives these answers for.
- `BlockingBehavior(actor, derived)`: false until the finisher-blocking behaviors have an equivalent; `AllowActiveFinishers`: true.
- `Hostile(actor, hero)`: GTA's relationship / combat state of the ped toward the hero; the globals `Switches` (the image's: 0xb216a20 = 0, the others 1).
- Tracker creation: `Configure` with `LoadTrackerSetup` (the actor's WAMTarget properties; a GTA ped has none: the unauthored defaults), `Activate`
  with the three component handles and `ActiveFinisherBarsRequired`.
- Per frame: `finisher::Update(trackers, n, dt, hero's HeroWAMUser, HeroMeleeConfig percents from LoadFinisherDamagePercents, env)`.
- The focus manager: a `Focus` image (0x140 bytes: the existing `wamuser::SpiderAssault` fields), `FocusEnv` (clocks, `LoadFocusConfig`, rage mode, perks,
  the focus factor 0xbeac40, the DamageModMultOutgoing component, rage meter / cooldown writes, `Post` with a zeroed message and the options table).
  `WamUserHost::SpendFocus(float)` of the already ported MoveStarted is `AddFocus(m, amount, 10, env)`.
- A finisher decision: `CanFinish(tracker, ComboCount(user, host), env)` gates it, `CanKill` picks FinisherGround vs NonKill (graph),
  `DamageScale` is the damage of a NonKill finisher.

Open (unchanged): the identity of the two per-frame wam_query callers, why the lock-on query is absent at 12529-12673, FinishersDuringComboDisabler /
ActivityCluePreventFinishersHelper (the blocking behaviors), BotStateRequestTakedownYank. New: what sets state bit 3 (level 0), +0x76 bit 2 (percent
fixed) and the +0x54 field of the tracker; the class of the health component.

Worktree data/worktrees/claude-finisher, branch claude-finisher; scratch data/scratch/claude-finisher (mutant lists and outputs, scan scripts; delete
with the row).

### Lead review of round one (2026-10-11)
Reran finisher_tracker_oracle (1M cases, 22,880,760 checks, 0 mismatches), finisher_focus_oracle (1M, 9,732,560, 0),
finisher_tracker_replay (20,198 checks, 0) and finisher_focus_replay (60, 0) on dev/finisher-4, finisher_config_check
(16, 0). Seven mutants of my own at 300k cases: the immune / vulnerable flag bits swapped (124,061 mismatches), the
lock delay `>` for `>=` (2,742), the percent test `>` for `>=` (3,909), `lo & hi` for `lo | hi` in the state update
(9,235), BarsAvailable off by one (341,788): caught. Two survive and are equivalent: MoveBars' `*open >= avail - 1`
as `>= avail` (the loop's own bound and the clamp after it give the same open bar) and the bonus events' `full2 <=
before` as `<` (line 144 has already returned when the full count is unchanged).
