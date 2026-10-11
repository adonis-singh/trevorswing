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

## Round two (2026-10-11): from the ported decisions to a move the host can start

| Function | RVA | File | Oracle cases / mismatches | Mutants caught / total | Replay (dev/finisher-4) |
|---|---|---|---|---|---|
| WAMCanDoFinisherOnTarget node (the handle read at [WAMTarget+0x6c], Resolve, CanFinish with ctx+0x50) | 0xfd7700 | port/finisher/tracker.cpp `NodeCanDo`, handler in port/wam/nodes.cpp | finisher_tracker_oracle 1,000,000 / 0 (22,880,760 checks; the oracle now calls NodeCanDo / NodeCanKill with the context's WAMTarget pointer, as the exe node reads it) | 12/12 (n01..n12: handle offset, bars +-, node swap, null handling, kill / finish swap) | 1,554 node calls with a target (all true) + 54 without (all false): 4,770 new checks, tracker_replay 24,968 checks, 0 mismatches |
| WAMCanFinisherKillTarget node | 0xfd7770 | `NodeCanKill`, handler in nodes.cpp | same run | same list | no CanKill hook in the take |
| HeroWAMUser finisher hit window | 0xfba930 | port/wamuser/user.cpp `FinisherHit` | wamuser_combo_oracle 1,000,000 / 0 (12,599,492 checks; the messages 0xfbcbf4a2 / 0xe1f35ae4 and the first-attack hook logged in order). A combo depth kept by the ChainFinisherPerk (message 0x9f3868a, the timer 0x1570b80, the screen effect 0xa95f00) is NOT ported and throws; the oracle gives that case depth 0 | 12/12 (f01..f12) | none (hook lines `fin_hit` / `fin_end` added to re/specs/enemyreact/finisher_tracker.spec) |
| HeroWAMUser finisher end | 0xfba8e0 | `FinisherEnd` | same run | same | none |
| HeroSpiderAssaultConfig.Energies (MeleeDefault 3, DefaultKill 2) | - | port/assets/finisher_config.cpp `LoadEnergies` | finisher_config_check 18 checks (the take's +3.0 and +2.0) | - | - |
| Already on main, checked and unchanged: SelectFinisher 0xfaded0 (port/wamtarget, target_oracle), the picker's slot 6 buffer / 0.6 s window / keep check (port/wam/picker.cpp 0xfcb280, wam_picker_oracle: RandomPicker draws kind 6), MoveStarted's spend (port/wamuser/user.cpp: `SpendFocus(-100 x level)`) | | | wam_picker_oracle update 200,000 cases (600,000 checks) / 0 | 10 one-line kind-6 mutants of picker.cpp (p01..p10: window 0.6 / 0.5, kind 6 / 5, the keep check's `&&` / `||` and each operand, the target kind and flags, slot 8 to kind 6): 10/10 | the picker replay has no finisher take |

Wiring: `wam::World` has a defaulted `virtual finisher::TrackerEnv* FinisherEnv()` (null: a graph that reaches the finisher nodes in a world
without finishers throws, it does not answer "no"); its implementers (react graph, test worlds, the oracle and replay picker engines) build
unchanged, HostWam's Engine returns HostFinisher. Whole tree: `cmake --build build -- -j 6 -k 0`, 1080 targets, 0 errors. The Windows plugin with
mingw (`tools/configure.sh <dir> mingw` on a copy of gta/plugin/tools/snapshot.txt's paths, targets TrevorSwing and TrevorSwingCore) built at the
host commit; the last two small host edits (HeroStateType stand-in, persistence of the bars) are in the clang build only until headcheck.

**What the host now does on Y+B** (gta/plugin/src/msm2host: finisher_host.{h,cpp} new, wam.cpp; the offline test `finisher_press_host`):
1. the chord: data/gta/tuning/buttons.tbc is MSM2's real HeroButtonCache; its slot 9 is kActiveFinisher 0x80012eae bound to B+Y (the action hash
   is at slot +0x20). The picker's slot 6 buffers kind 6 when it fires. No input code was needed. host.cpp: Y near a vehicle is GTA's
   enter-vehicle intent unless B is held (a Y a frame before B still enters).
2. HostFinisher keeps a WAMFinisherStateTracker per listed ped: Configure 0xfc3a10 with the unauthored setup (-1, -1, -1, false, false), Activate
   0xfc3a80 (handles it makes up; level = the standard enemy hit react config's ActiveFinisherBarsRequired, 1), then the batch update 0xfc3c10
   every frame from HostWam::frame.
3. the picker keeps the press only with a full bar (InCombo, +0x118 of the focus manager); the target pick (SelectFinisher, TP_Valid ->
   CanFinish) and the graph (ButtonType, CanDoFinisherOnTarget, HeroLocationType, TargetLocationType, HasComboTag, CanFinisherKillTarget) pick
   `FinisherGround` for a healthy ped on the ground (the kill variant).
4. the start: StartMove -> MoveStarted: the targets' level, the spend `AddFocus(-100 x level, 10)` on the hero's bars (the install's segments),
   +0x134 = the target; the packet to the ped has kKill | kForceReact; the hit window runs `FinisherHit`, the end `FinisherEnd`.
5. the reward that fills the bars: a connected hit gives Energies.MeleeDefault (3), a kill DefaultKill (2) (STAND-IN, below). The bars persist
   across traversals (first bar 10.38 of 100 at the start, as the save).

STAND-INS and guesses (also named in the header comment of finisher_host.h and at each place in wam.cpp):
- the ped's MSM2 components: WAMTarget (HostWam::Actor's image), Health (GTA health 100..200 as 0..100: max 100, now health - 100; dead is the
  ped's), Bot (kind 0, no weapon: percent 1, a kill at any health). No WAMTargetExclude (AllowActiveFinishers true), no blocking behavior
  (FinishersDuringComboDisabler / ActivityCluePreventFinishersHelper are unidentified), every ped hostile, the image's switches (0xb216a20 = 0).
- the reward: MSM2's 0x1093480 -> 0x1093820 (the reward kind and its factors, then AddFocus at 0x1093535) is not ported; the host adds the config's
  numbers with flags 0 (the take's hit at frame 4124). A finisher rewards nothing (Energies.Finisher / MeleeFinisher are 0). No focus decay
  (0x10f41f0) and none of the other sources ('Invis Motion', 'Used Ability', 'Rage Mode Start', 'Focus Heal', ...: docs/re/finisher.md round two).
  The hero's focus factor 0xbeac40 is 1, no perks, no rage.
- messages (0xa8b23d43 to the target, 0x259ccc86, 0xfbcbf4a2, 0xe1f35ae4, 0xf1d2f487 / 0x2f70cc77, AddFocus's events), the lock markers, the
  actor event 0xab, FinisherStat: no listener on the host (the events are kept, `takeEvents()`); the ped's reaction is GTA's.
- the finisher actions have **no HeroStateType in the twam** (def +0x258 null, FinisherGround and the other Finisher* by name); MSM2's TM vf45
  reads it unguarded (0x1108e52) and the real finisher started MeleeSynced, so the loaded def holds an object; the host gives them a zeroed
  WAMHeroStateType_Synced. GUESS: the real object is a default Synced with zero fields; not read from MSM2.
- the anim variety filters (Setting6c2978 off, character type 1, no web flag, no gadget, no [cache+0x70] abilities) and the per-target variety record
  (+0x190, "never" 1e30): no take reached them, they were notHosted.
- TargetMarkerHeight 2.0 (the value MSM2 gives an actor without a marker), PostSelf and the other message calls no-ops.

The offline test: `finisher_press_host` (tests/host/finisher_press_host.cpp, ctest `finisher_press_host`) runs HostWam over a fake hero with the real
button cache and Peter's graph, one GTA ped 1.5 m in front. Checks (all `ok`): the save's bars at the start; full bars + Y+B -> FinisherGround on
the first press frame, its target the ped; X -> ComboGround1; one full bar is enough, 40 % of a bar -> nothing (the press is dropped); a ped 12 m
away / dead / immune (WAMTarget flag 0x20000) -> nothing; Y alone and B alone -> nothing; the move's HeroStateType Synced; the start spends one bar
(3 -> 2 full, the third bar 100 -> 0, the full-bars-lost event); the damage scale of a healthy ped 100; the start packet kKill | kForceReact; hit
window and end run; a hit rewards 3 and a killing hit 3 + 2. Host-side mutants (finisher_host.{h,cpp}, wam.cpp, nodes.cpp): 23, 18 caught; the 5
survivors are equivalent or unreachable here: NearGroundActor (read only when 0xb216a20 != 0), FinisherAllowed -> true (the graph node's CanFinish
says the same), FinisherDamage -> false (only a NonKill packet reads it; every GTA ped's percent is 1, a kill), the lock query's handle (nothing
reads it yet), `bars + 5` in the node (the oracle catches it; the host's level 1 never notices).

Pre-existing, not mine: wam_picker_oracle in modes query, next and start segfaults inside the original code (0xfc8f5d) on the head build 3aa7799 as
well (checked with data/build-head/latest); update, small, qsort, candidates, variety, result, timing and pick pass. ctest of finisher, wam, wamuser,
wamtarget, air_host, airdive_host, swingkick_host and melee: 40 of 43 pass, those 3 fail.

Not exercised without the game: HostMeleeSynced running a finisher move (its anim, the guest anchor of the ped, MeleeGuests::moveStart ->
HostEnemies' react graph for the packet named FinisherGround), the knock-out's camera / rumble / sound, GTA's pad path into the cache.

Rerun (from the worktree root, `ulimit -c 0`; the oracles need the game files):

    cmake --build build --target finisher_tracker_oracle finisher_tracker_replay finisher_config_check wamuser_combo_oracle finisher_press_host wam_picker_oracle -- -j 6
    build/tests/finisher/finisher_tracker_oracle data/recordings tests/testset.txt 1000000
    build/tests/finisher/finisher_tracker_replay data/recordings tests/testset.txt dev/finisher-4
    build/tests/finisher/finisher_config_check
    build/tests/wamuser/wamuser_combo_oracle data/recordings tests/testset.txt 1000000
    build/tests/wam/wam_picker_oracle update 200000 data/gta/tuning/wam_peter.twam
    build/tests/host/finisher_press_host $HOME/Games/MSM2 data/gta/tuning/wam_peter.twam data/gta/tuning/hero_meleeconfig.bin data/gta/tuning/buttons.tbc
    # mutants: data/scratch/claude-finisher/mut.py <source> <target> <command...> < mut_node.txt (12) / mut_fin_user.txt (12) / mut_picker.txt (10) / mut_host_*.txt

Wall clock (the machine's clock): 08:06 to about 08:40 on 2026-10-11, roughly 35 minutes: reading and the node wiring with its oracle and replay 12
minutes, the FinisherHit / End port 6, the host (finisher_host, wam.cpp, CMake) and the test 12, the detached mutant runs overlapping (node 3, picker
5, FinisherHit 2, host 6 minutes), the full-tree and mingw builds in the background. One oracle run: tracker 8 s, combo 2.5 s, picker update 200,000
cases 22 s; finisher_press_host runs in about 2 s including the three config reads.

## Handoff

Done in round one: the decision code (tracker, CanFinish / CanKill / level / damage scale / locked, configure, activate, the state and batch update,
the node decisions; AddFocus = SpendFocus, bar counts, resets), the config readers, oracles, replays and the hook spec for the missing dumps.
Done in round two: the two graph nodes, FinisherHit / FinisherEnd, the host layer (HostFinisher: trackers, bars, reward stand-in) and the offline
test (above).

**NOT DONE**
- Nothing was run in GTA or MSM2. HostMeleeSynced with a finisher move (anim, guest anchor, the ped's react: HostEnemies for the packet named
  FinisherGround) is untested: expect the first live press to find the next gap. The finisher actions' HeroStateType is a stand-in (zeroed Synced).
- The reward 0x1093480 / 0x1093820 (the real hit / kill / finisher focus amounts and factors), the focus decay 0x10f41f0, the other AddFocus
  sources, the perks and rage: not ported. The fill rate of the bars (3 per hit, 34 hits per bar) is MSM2's numbers on the host's hit count, untested
  for feel.
- The ChainFinisherPerk continuation of FinisherHit (0x9f3868a, timer 0x1570b80, effect 0xa95f00): throws if a hero with the perk ever reaches it.
- No NonKill finisher is reachable (every ped's percent is 1; it needs a bot kind / weapon / authored percent). FinisherAir / FinisherAirToGround
  are not tested (the test is on the ground).
- The tracker's blocking behaviors (0xfc41b0), the real health component class, WAMTargetExclude and the lock marker effects: unchanged stand-ins.
- Replays still missing: the update 0xfc4a40 / configure / activate / CanKill / FinisherHit / FinisherEnd have oracles only. The hook spec
  re/specs/enemyreact/finisher_tracker.spec (now with fin_hit / fin_end) is the next take's.
- Y pressed a frame before B near a car still enters the car (host.cpp); a vehicle takedown or phone press during the chord is not considered.
- The finisher's own feel (animation, camera, rumble, sound: AGENTS.md Phase 1 scope "exact knock-out") is not touched: the ped dies through the
  plugin's existing hit path (World::hitPed).

Open (unchanged from round one): the identity of the two per-frame wam_query callers, why the lock-on query is absent at 12529-12673,
FinishersDuringComboDisabler / ActivityCluePreventFinishersHelper (the blocking behaviors), BotStateRequestTakedownYank, what sets state bit 3
(level 0), +0x76 bit 2 and the +0x54 field of the tracker, the class of the health component.

Worktree data/worktrees/claude-finisher, branch claude-finisher; scratch data/scratch/claude-finisher (mutant lists and outputs, scan scripts, the
mingw build was deleted; delete the rest with the row).

### Lead review of round one (2026-10-11)
Reran finisher_tracker_oracle (1M cases, 22,880,760 checks, 0 mismatches), finisher_focus_oracle (1M, 9,732,560, 0),
finisher_tracker_replay (20,198 checks, 0) and finisher_focus_replay (60, 0) on dev/finisher-4, finisher_config_check
(16, 0). Seven mutants of my own at 300k cases: the immune / vulnerable flag bits swapped (124,061 mismatches), the
lock delay `>` for `>=` (2,742), the percent test `>` for `>=` (3,909), `lo & hi` for `lo | hi` in the state update
(9,235), BarsAvailable off by one (341,788): caught. Two survive and are equivalent: MoveBars' `*open >= avail - 1`
as `>= avail` (the loop's own bound and the clamp after it give the same open bar) and the bonus events' `full2 <=
before` as `<` (line 144 has already returned when the full count is unchanged).

### Lead review of round two (2026-10-11)
Reran finisher_tracker_oracle (1M cases, 22,880,760 checks, 0 mismatches), finisher_tracker_replay (24,968, 0),
wamuser_combo_oracle (1M, 12,599,492, 0), wam_picker_oracle update (200k, 600,000, 0), finisher_press_host (PASS).
Three mutants of my own at 300k cases, all caught: FinisherHit's flag test bit 8 for 4 (126,501 mismatches),
FinisherEnd's first-attack test without the flag guard (74,726), NodeCanKill negated (300,000).

First live press (session finisher-gta-20261011-08*, `combat_check.py --peds 1 --presses 1 --button Y,B --hold 0.15
--focus 300 --dist 1.8`; the new ctl commands `focus <amount>` and `finishers 1`): `idle:45 melee_synced:15 gta:180`,
then a fatal hand-back: "AnimImpactEventManager no-target hit 0xaf9be0 / 0xaf55e0 is not hosted". So the press is
buffered, the target picked, the graph reaches FinisherGround and HostMeleeSynced starts the move; it stops at
port/melee/anim_impact.cpp Component::Fire, where the finisher clip's NoTargetTime is reached with kind 2 / 5 and a
move. That hit is the next port. Until it is hosted the finisher is gated off in play (traversal.h g_finishers,
HostWam's FinisherAllowed; finisher_press_host checks the gate): full bars and Y+B would otherwise hand back to GTA.
Take dev/finisher-5 is recorded for it with re/specs/enemyreact/finisher_impact.spec (the impact manager's Init, kind,
fire, 0xaf9be0, 0xaf55e0, 0xaf61f0) and finisher_tracker.spec.
