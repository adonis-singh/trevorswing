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

## Round three (2026-10-11): the impact path of the active finisher

The first live press stopped at `Component::Fire`'s no-target hit. 0xaf9be0 is not a hit but the **range gate** of the synced hit
(bool); 0xaf55e0 is the hit itself: it builds a **DamageRequest** (the DDLScoped event: constructor 0x39ec8b0, vf10 0x39ef690, fields,
properties 0x3425e70, hit effect 0x3409b40, send vf12 0x39eee10 / destructor 0x39ec9d0) for the target; 0xaf61f0 is the per-impact
version (the synced participant, the position slot, the gate, the clip-time wait, the AttackFailedEvent, else 0xaf55e0 with code 2);
0xaf7280 picks the impact nearest the graph's time (the request's joint). All five are ported as one set in `port/melee/anim_impact.cpp`
(`Component::Fire`, `HitImpact`, `Gate`, `Hit`, `Nearest`; header `msm2/anim_impact.h`, 35 new Env virtuals, one per engine callee with
its RVA in the comment). Details learned: the no-target hit runs for the move's targets with code 2 if the clip has no impact times
else 1 (so dev/finisher-5's 4344 hit is code 1, the impact at 4392 code 2); `[rbp+0x2c0]` of 0xaf55e0 aliases the third argument's shadow
slot (r8d = the impact index, -1 for the no-target hit), so the post-hit effects (0x42dee0 / 0x5ea5b0 / BehaviorHost / 0xc248be0) run
only for impact 0; every exit of 0xaf55e0 stores the code at +0x1164 and sends the request, built or not.

| Function | RVA | Where | Oracle cases / mismatches | Mutants caught / total | Replay (dev/finisher-5) |
|---|---|---|---|---|---|
| fire: the no-target hit, the impact loop | 0xaf8cb0 | Component::Fire | anim_impact_oracle 1,000,000 / 0 (4,485,863 checks) | 101/103 (below) | 275 fire calls (5 change the manager), 0 mismatches |
| impact's target hit | 0xaf61f0 | HitImpact | same run (called by the original fire) | same | the 4 recorded calls, 0 |
| synced range gate | 0xaf9be0 | Gate | same | same | the 2 recorded calls' result (true), 0 (the gate's arithmetic is the oracle's: the take has no dump of the world) |
| damage request | 0xaf55e0 | Hit | same | same | the 2 recorded calls: +0x1164 and one request with the call's code, 0 |
| nearest impact | 0xaf7280 | Nearest | same | same | not on the take's path |

Replay total: `finisher_impact_replay` 2,232 checks, 0 mismatches; `anim_impact_replay` (the old takes) 12,193 / 0 unchanged. Replay mutants (6, the
port edited): 5 caught; the survivor is the gate's flag byte (oracle's).

The oracle (`tests/melee/anim_impact_oracle.cpp`, linked with swingoracle) runs the **original fire 0xaf8cb0 with 0xaf9be0, 0xaf55e0, 0xaf61f0,
0xaf7280 and the record accessor 0x16eded0 real** on random 0x1728-byte managers in a fake world (records with payloads, a synced manager
image of four slots, three target actors with transforms, the hero's, a clip node, component presence), beside `Component::Fire` with a
PortEnv. The ~45 engine callees are stubbed and logged (graph and node lookups, component lookups, the synced manager's 0x36a0d30 / 0x36a0db0 /
0x36a0940 / 0x36a0c00 / 0x36a09c0 / 0x36a0970, 0x351f100, the event dance, the request's constructor / properties / 0xfb8d00 / 0x3409b40 / send,
the joint position chain, the target's nudges, 0x1157e70); the ordered logs with every argument (floats bit for bit, requests and events hashed
over their bytes from +8) must be equal; the manager image after the call and every sent request's bytes (+8..+0x200) are compared. Pure
lookups (handle to actor, positions, handles, dt, the move, the state types) are answered, not logged. The port must throw "not ported" exactly
when the original takes the effects of an impact without a sync index (checked every case: 20,599 of 1M). Coverage of the 1M: 547,660 requests sent,
50,082 attack-failed events, 176,244 hit-effect calls, 99,299 joint-position chains, 232,818 participant scans, 176,244 nearest-impact searches.

Not compared (stated limits): the **sign and payload of NaNs** (SSE returns the first NaN operand and the compiler may commute the operands, so
every NaN is one value in the logs; the request bytes are compared as they are); the special state type's branch (0xb6f463c9 with +0x28 > 0 or
NaN: the original builds a component of class 0xaea57d0, the port throws; the oracle never generates it); the effects of an impact without a sync
index (the port throws, 0x342a450 / 0xaf6870 / 0xaf6f70 / 0xaf5510 are not ported); the engine callees' own behaviour (black boxes whose answers the
world supplies: 0x36a09c0 and the other synced-manager calls, the request's constructor defaults and 0xfb8d00's fields, 0x3409b40, 0x3425e70).

Mutants (data/scratch/claude-finisher/mut_impact.txt, 101 one-line edits of anim_impact.cpp, 300,000 cases each, plus 5 re-runs after the generator
gained partly-zero impact points): 98 caught at once (m100 / m101 aborted on a hash the oracle did not know and were redone as m100 / m101 swaps, caught
with 8,578 / 74,639 mismatches), m20 (the zero test of the impact point `&&` to `||`) survived until points with some zero components were generated
(then caught: 31,274 mismatches, with m20b / m20c variants), and **2 survive: m59** (`impact <= count` in Hit: Fire only calls with `impact < count` or -1,
equivalent) and **m98** (the store of the code at Hit's end: both callers store the code again; the replay catches it). Total 101 of 103 caught by the
oracle, 102 with the replay.

**Host** (gta/plugin/src/msm2host/wam.cpp, wam.h; STAND-INS also in wam.h's header): the Impact Env answers the 35 calls from HostWam's actors
(the byte images already have MSM2's handle words and `[actor]` transform; the transform's +0x44 now holds the ped's bounds centre height):
- ImpactData / SyncIndex: the payload of the clip's i-th impact event with the fields found by name hash (DamageDuration, HitPauseDuration, NoSound,
  ImpactJoint, DamageAmountWeight; the layout from `re/reflect.py SyncedAnimImpactDataHero`), defaults hit pause -1 and weight 1 **(guess)**;
  the sync index is 1 for every impact (dev/finisher-5's record had 1) **(guess)**.
- The SyncedAnimManagerGame is a 0x1000-byte image (slot 0 hero, slot 1 the move's first target; flags, +0xba4, +0xbbc 0); its gate, offset, weight,
  point answers put the participants at their anchors, so the range gate passes **(STAND-IN)**; GraphHandle (mgr +0x50) is absent, so a participant
  that is out of range would send the AttackFailedEvent (counted, `attackFailed()`); not reachable with the anchors.
- The DamageRequest is a zeroed image (no constructor defaults, no 0xfb8d00 fields, no properties, no hit effect, no target nudges) **(STAND-IN)**;
  its send (`HostWam::requestSent`) records, for the target ped, the packet the move's start sent that ped (`requestHits()`: ped, packet, code,
  impact index) and plays the impact's sound (ApplySounds 0xaf6ac0 as `impactSound`, which the old SyncedImpact stand-in played). The ped's reaction
  and death stay on the existing path (the start packet through MeleeGuests / HostEnemies at the impact join): the request does **not** call
  `World::hitPed` itself (it would damage the ped twice). Whether that path kills the finisher's target is untested in the game.
- A special state type (0xb6f463c9) is reported absent: such a move sends no request and plays no impact sound (it did before this round).
- The hero's joints (the hit effect's place) are not hosted: the hero's position.

Offline test: `finisher_press_host`, new scenario 7 (tests/host/finisher_press_host.cpp): the fake hero plays dev/finisher-5's clip (0x60e0258e, impact at
1.3839 s, NoTargetTime 0.2500 s, 1.8 s long, phase set each frame); after the press `start(move, 0)` adds the impact component (kind 2, 1 impact,
NoTargetTime kept), 130 frames run, and the ped gets two damage requests: the no-target hit at 0.250 s (code 1, impact -1) and the impact at 1.383 s
(code 2, impact 0), each with the move's kill packet (kKill | kForceReact) for ped 7; the component ends with +0x1164 = 2, +0x1178 = -1, impact 0
fired, no attack-failed event, no exception. Host mutants (10 edits of wam.cpp): 6 caught; the survivors are the branches the anchors make unreachable
(GraphHandle, the pending-wait fields StateDt / ClipFields time) and the sound call (the test does not count sounds).

Rerun (worktree root, `ulimit -c 0`; oracle and test need the game files):

    cmake --build build --target anim_impact_oracle finisher_impact_replay anim_impact_replay finisher_press_host -- -j 6
    build/tests/melee/anim_impact_oracle data/recordings tests/testset.txt 1000000      # 4.5 M checks in 7 s
    build/tests/melee/finisher_impact_replay data/recordings dev/finisher-5
    build/tests/melee/anim_impact_replay data/recordings dev/animimpact-1 dev/animimpact-3 dev/animimpact-4
    build/tests/host/finisher_press_host $HOME/Games/MSM2 data/gta/tuning/wam_peter.twam data/gta/tuning/hero_meleeconfig.bin data/gta/tuning/buttons.tbc
    # mutants: data/scratch/claude-finisher/mut.py port/melee/anim_impact.cpp anim_impact_oracle build/tests/melee/anim_impact_oracle data/recordings tests/testset.txt 300000 < mut_impact.txt

Hook lines for the next take: `re/specs/enemyreact/finisher_impact.spec` now also dumps the target hit's engine calls (0x36a09c0 with the synced manager and its
output, 0x36a0970, 0x36a0940, 0x36a0c00, 0x378800, 0x29ba760, 0x28a8970, 0xfb8d00 with the request after it, 0x3425e70, 0x3409b40, 0x39eee10 with the
request at send), callers restricted to 0xaf4000-0xafa000 (validated with msm2.merge_specs; not loaded in the game). With them the replay can check the
gate's arithmetic and the request bytes against the game.

Wall clock: 08:43 to 09:12 on 2026-10-11: reading the five functions and their callees 12 minutes, the port 8, the oracle 10 (it passed at its first
run apart from the NaN-sign limit and one wrong stub signature), the detached mutant runs 6 minutes (101 mutants) + 1, the replay and the host 8, the full build in
the background. One oracle run of 1,000,000 cases: 7 s.

## Round four (2026-10-11): the knock-out's feel, recon and the world's slow motion

Task: what MSM2 does to the camera and to time during a finisher and a melee hit. Full account: **docs/re/finisher-feel.md** (new). In ten lines:

1. Camera of a finisher = **animation clips**: `aggro_finisher_26_camera`, `_camera1`, `_camera2`, `_camera3` (4.267 s each, root-motion track only, relative to an
   anchor, no events, no FOV channel), played by a `Camera2::MeleeRelAnimCamera` + `MeleeRelAnimCameraMover` that `CombatCameraManager` (0x103a570 -> 0x103bb90 ->
   0x1061f20 / 0x993e70 / 0x99ef80) creates at the melee manager's move start. The take shows four shots (cuts ~1.27 s, ~1.9 s, ~3.1 s after the start).
2. Blend in 0.35 s (follow-camera hook stops 21 frames after the state enter), blend out 1.0 s after the hero clip's `CameraStartBlendOutEvent` (hook back 58
   frames later); both are `camera_combat_animatedsettings.config` DefaultAnimated. Where the cut times live is **not found**.
3. Time of feedback-1's finisher: the global scale goes 1 -> 0.5 -> 0.2 (frames 4872-4873), holds 29 frames, 0.63 -> 1.0 at 4902-4903: 0.5 s real, from 0.30 s
   before the clip's impact (clip 2.324 s, ImpactLevel Heavy / Head / Kick) to 0.20 s after; the ramps are MoveTowards at the system's default 30 / s.
4. dev/finisher-4's finisher slows twice with 19-frame ramps in and 7 out; dev/finisher-5 (1.8 s clip) and finisher-3's X kill do not slow (the latter has the
   camera gap): the anim camera belongs to the move, the slow motion to something narrower.
5. `TimeScaleSystem` (global 0x9f97420, 28 channels, resolve 0x2dafaf0 with MoveTowards on the smallest request), `TimeScaleBase` / `TimeScaleRamped` components
   (0x2dade10), `CombatCameraKillingBlowHelper` (channel 0x11, 0x9d5900 / 0x9d6550 / 0x9d66e0 / 0x9d60a0) with `LastEnemyKillCameras` (0.2 scale, smoothstep
   blends) are the code; **who asked for feedback-1's 0.2 is not found** (no clip event, no melee-state caller).
6. Ordinary hits: no global slow motion and no hit pause on the world's clock; the follow camera's orientation is frozen to 0.01 deg through a four-hit combo; the hit
   camera work is the lens (CombatCameraHitEffects: FOV per ImpactLevel, joint tracking, roll) and rumble / shake from the impact payload, none of it recorded or hosted.

| Function | RVA | File | Oracle cases / mismatches | Mutants | Replay |
|---|---|---|---|---|---|
| (nothing new ported with an exe oracle this round) | | | | | |
| `KillCameraTimeScale` loader (a config reader) | - | port/assets/finisher_config.cpp | - | - | `finisher_config_check`: 0.2 / 0.3 / 0.2 from the install |
| `FinisherFeel::frame` (model: MoveTowards on a window) | MoveTowards 0x3113c10 | gta/plugin/src/msm2host/finisher_feel.h | no (a stand-in) | 6 of 6 caught by finisher_feel_host | dev/feedback-1 frames 4743-5010: first slowed frame 4872 = the take's, plateau 30 vs 29 frames, every frame within 0.115 of the take |

**Host**: `FinisherFeel` asks the world for 0.2 in [impact - 0.3 s, impact + 0.2 s) of the clip's time at every impact of a finisher move (selector bit 0), with the
three numbers read from `camera_standard_combat.config`; `HostWam::impactClock` supplies the clip time and impact times, `HostThreats::setExternalTimeScale` merges it
with the dodge's envelope (smaller wins) into GtaThreats' SET_TIME_SCALE, and `Ported::step` divides its dt by the scale so the hero and the synced victim run at
real speed while GTA's world slows. STAND-INS named in finisher_feel.h's header: who asks (every finisher impact, one take's shape), the numbers' origin (a value
coincidence), the hero's clock (real speed: the take's reading, 70 %), the channel (one, merged with the dodge's by min). **GUESS in the host**: GET_FRAME_TIME is scaled by SET_TIME_SCALE
(the dodge's stand-in assumes it; if it is not, dividing by the scale speeds the hero 5x in the window: look at the first live run). No camera work was hosted.

Offline: `build/tests/host/finisher_feel_host data/recordings data/anim/graph/peter.tsag $HOME/Games/MSM2` (ctest `finisher_feel_host`): 15 checks, PASS; mutants (rate 30 -> 15,
lead and tail swapped, the window end `<=` lead, tail doubled, `active` negated, the target 1 - scale): all caught. Regressions: finisher_config_check, finisher_press_host, the
dodge / threat oracles (22 tests) pass; whole tree `cmake --build build -- -j 6 -k 0`: 1113 steps, 0 errors; the mingw plugin was not built.

New hook spec for the take that settles the open items: `re/specs/enemyreact/finisher_feel.spec` (validated with msm2.merge_specs together with health.spec, focus.spec,
testset/state.spec; merge_specs returns 1778 for it alone and 2454 with those; not loaded in a game). Record with fight.py's feedback-1 plan plus a Y+B on a heavy target, and one Y+B with the bars of
finisher-4 (2-bar). The nav hooks of fight.spec conflict with state.spec's `vt` size (`rcx 0x8` vs `8`): take nav.spec as feedback-1 did.

Wall clock: 10:50 to about 11:25 on 2026-10-11 (reading takes and video 12 min, clip / config scans 10, exe reading 25, the stand-in and its test 15, docs 15).

## Round five (2026-10-11): the slow motion from the take, ported and hosted; the camera not

Take dev/finisher-feel-1 (three finishers; frames in docs/re/finisher-feel.md section 7). Findings (A, details in the doc):
1. Every slow motion is one `TimeScaleRamped` component on channel 0x15 = kHeroMeleeKill (all 138 ts_req from 0x2dade10, the removal's release from 0x2dada40; ts_start never called).
   Numbers: Kill_v6 (0.15, Duration 0.15, blend 0.1 / 0.1) once at +53 frames after the state enter; Kill_Heavy_v1 (0.2, 0.4 / 0.5, blend 0.4 / 0.1) at +106 and +213; the 1.8 s clip
   0x60e0258e none. Exponents 0.65 / 0.5, units 1 (real seconds). feedback-1's two-frame ramps = a component with blends 0 under the system's 30 / s (guess, 70 %).
2. The creator of the component and its numbers: **not found** (no config object, no clip event with them). The channel's name and `ts_comp` (new hook) are the next step.
3. Camera: the camera driver key is the CRC of the move's driver name (Kill_v6 = 0xc6c10a58, Kill_Heavy_v1 = 0x9f92d28e); the settings entry gives blend in / out (0.35 / 1.0; 0.25 / 1.5);
   the follow camera is off for 19 + 106 frames (E+19 .. E+125) / (E+13 .. E+304); the move 0x60e0258e starts no anim camera (0x99ef80 returns 0). **cam_cm is not the
   anim camera's pose**, and the take has no dump of it: the clips' choice, the cut times, the placement from the root track and anchor could NOT be derived from this take.
   `cc_mupd` (0x99b7a0 with the camera actor's transform) is added to the spec for the take that records it.

| Function | RVA | File | Oracle cases / mismatches | Mutants | Replay |
|---|---|---|---|---|---|
| TimeScaleSystem::Request | 0x2db0130 | port/timescale/timescale.cpp | 1,000,000 / 0 (7,125,326 checks, whole system image, events, call log) | 31 of 33 caught; the 2 survivors are equivalent (NaN cases that cannot reach the code) | timescale_replay: 138 component frames |
| TimeScaleSystem::Set | 0x2db0190 (+0x2dafa60 bitmask) | same | same | (in the 33) | same |
| TimeScaleSystem::Resolve | 0x2dafaf0 (+ MoveTowards 0x3113c10) | same | same | (in the 33) | 4356 resolves of dev/finisher-feel-1, global scale equal to the bit |
| TimeScaleRamped::vf10 + clock step | 0x2dade10, 0x2dae6a0 | same | same | (in the 33) | 138 calls: image, request and handle equal |
| TimeScaleBase::vf3 (release) | 0x2dada40 | same | same | (in the 33) | 3 releases |
| the finisher camera (MeleeRelAnimCamera / mover, clip choice, blends) | 0x99b7a0 ... | not ported | - | - | no data in the take |

Equivalent survivors: the equal-priority tie `cur < best` for `!(cur >= best)` (cur is never NaN there) and `oldGlobal == 1` for `EqOrUnordered` (a NaN old scale stays NaN). Oracle notes: the
owner is always present (the exe dereferences a missing one), powf exponents are non-negative (a pole error calls a kernel32 function the loader lacks), the CRT's memcpy behind
the name copy is stubbed. The system object is 0x988 bytes (the two callback pointers at +0x978 / +0x980), not the 0x980 the hook dumped.

**Host** (finisher_feel.h): `FinisherFeel` now runs a System image and TimeScaleRamped components through the ported functions; the window / MoveTowards stand-in is deleted in the same commit.
Still stand-ins (named in the header): who starts a component and with which numbers (feedback-1's window at every finisher impact: wrong for Kill_v6 / Kill_Heavy_v1 numbers and for the clip without
any), one channel and the dodge's by min, no system events, the hero's clock (real speed: round four's live check). **No camera** was hosted: the finisher keeps the follow camera.

Offline: `finisher_feel_host` (ctest): the model checks and the dev/feedback-1 replay as before (plateau 29 frames = the take's, first slowed frame 4872 = the take's) plus the three components of
dev/finisher-feel-1 through the hosted class: 282 frames, 212 equal to the bit, 2 transition frames off by more than 0.03 (worst 0.127: a window end one sub-frame early, the take's clock is
the six-interval mean, not the QPC step). 9 host mutants: 7 caught, 2 equivalent (the initial zero-dt update, the unrequested channels' initial rate). Whole tree
`cmake --build build -- -j 6 -k 0`: 858 steps, exit 0. ctest -R "timescale|finisher|threat|dodge": 29 of 29 pass (timescale_oracle 3.8 s for 1M cases).

Rerun: `tools/capped.sh build/tests/timescale/timescale_oracle data/recordings data/testset.txt 1000000`; `tools/capped.sh build/tests/timescale/timescale_replay data/recordings data/testset.txt dev/finisher-feel-1`;
`tools/capped.sh build/tests/host/finisher_feel_host data/recordings data/anim/graph/peter.tsag $HOME/Games/MSM2`. Mutants: data/scratch/claude-finisher/mut_ts.txt, mut_fh.txt (mut.py).
Wall clock: about 2 h of the round (take reading 40 min, exe reading 35, port 25, oracle 25, host 20, docs).

## Round six (2026-10-11): the finisher's camera, from dev/finisher-feel-2

Task: the anim camera of a finisher (take with `cc_mupd`, the mover's update, and `ts_comp`). Full account: docs/re/finisher-feel.md sections 9 and 10. In ten lines:

1. The take has **one** finisher with an anim camera (frame 4463, **Kill_v11** = CRC 0x7be98e31, hero clip aggro_kill_popup_spinkick_spiderman 3.5 s); the 2-bar one at 8762 is the 0x60e0258e clip again (no camera).
2. **One shot, no cut.** The camera clips are `aggro_kill_popup_spinkick_camera1..4` (75 frames, 30 fps, root track only, no events); the mover picked camera4 (its rotation angle follows the actor's: 168 / 169 deg at 4653).
   The pose is smooth (largest step 0.74 m / 7 deg: the clip's own whip at 4643 .. 4655); the "cuts" of feedback-1 are not how this move works.
3. **The clip's clock is the scaled game time**: sum(scale / 60) from the state enter is 2.48 s at frame 4690 where the camera stops (clip 2.467 s); in the slow-motion windows the camera creeps.
4. **Pose model** (fits the 273 images, not MSM2's code): `(Ry C(tau) Ry) * Start * anchor`, Ry = diag(-1, 1, -1), anchor the hero's yaw-only matrix (mover +0x54, follows the hero), Start constant in the
   anchor's frame: (0.7075, 1.5439, 3.1709), yaw 189.55 deg (looking back at the hero), pitch 14.9. Median error 0.42 m / 4.2 deg over the shown camera, 0.08 m in the clip's middle; the crates pull the real camera in
   (+0xac < 1) in 4476 .. 4548 (up to 1.5 m).
5. Timeline: state enter 4463 = mover start; follow hook off 4484 (blend in 0.35 s = 21 frames); CameraStartBlendOutEvent 4614 (hero clip 2.103 s); follow hook back 4674 (= 4614 + 60: BlendToGameplayTime 1.0 s);
   mover stop (cc_mrel) 4735; lens 79.9 -> 85.8 (4491) -> 75.0 (4564 .. 4676) -> 80.0 (4740).
6. **`ts_comp`**: TimeScaleRamped is created twice (4475, 4590) by **fn_2daf370 = an event handler** (return address 0x2daf406): the event carries a TimeScaleRampedPrius (+0x140), its type descriptor (+0x148) picks the
   ClassInfo, channel < 28 and enabled. The prius of Kill_v11: TimeScale **0.05**, Duration 0.3, units 1, blend in / out 0.5 / 0.5, exponents **0.5 / 0.15**, channel 21 (components at E+12 and E+127). No clip event of the hero clip
   or the camera clips carries it, so **who posts the event is still not found** (candidates: a conduit action of a ConduitAnimEvent, the sync-anim impact, the hit effect 0x3409b40). The host's per-impact stand-in therefore stays.
7. **Host**: HostWam records `CombatCameraStart` (driver key, force); `HostAnimCamera` (anim_camera.h) reads the clip from the install, plays it on the scaled clock, blends in from the follow camera (BlendInTime) and
   out at the hero clip's CameraStartBlendOutEvent (BlendToGameplayTime) through the ported node blend; the clip table is built from the install by `gta/plugin/tools/finisher_camera_tuning.py` (38 kill moves).
8. **Offline test** `finisher_camera_host` (13 checks, PASS) replays the 273 updates; 9 mutants of the model (clock on real time, mirror, mirror z, blend on scaled dt, start yaw, start height, composition order,
   decoder scale, blend out never requested) all caught.
9. **Not ported with an oracle**: the mover's update 0x99b7a0 and 0x99ffa0 / 0x99f7c0 / 0x9a02f0 / 0x99be40 / 0x99d0a0 / 0x99e1e0 / 0x99db60 (engine components, the synced anchor, a world ray and the global RNG feed
   them; the take dumps none of those outputs). No oracle, no mutant list of the exe's code was produced; the model is labelled as such.
10. Wall clock about 3 h: take reading and the pose fit 1.5 h, the doc 25 min, the host class and test 50 min, the hosting 25 min, the mutants 1 min (9 builds of one header).

| Function | RVA | File | Oracle cases / mismatches | Mutants | Replay |
|---|---|---|---|---|---|
| MeleeRelAnimCameraMover::Update | 0x99b7a0 (+ 0x99ffa0, 0x99f7c0, 0x9a02f0, 0x143347b60 -> 0x99be40, 0x99d0a0) | not ported | - | - | - |
| the camera's clip start / pick | 0x99ef80 -> 0x99db60 | not ported | - | - | the answers of 78 starts are in the take (cc_mover rax) |
| the pose, as a model | - | gta/plugin/src/msm2host/anim_camera.h (host, not port/) | none (a model, not a port) | 9 of 9 caught in the host test | finisher_camera_host: 273 updates, median 0.42 m / 4.2 deg |
| the blend with the follow camera | 0x2987f60 | port/camera/blend.cpp (existing, exact) | existing oracle | existing | used by the host class; ends at 4482 / 4674 as the take |

Rerun: `tools/capped.sh build/tests/host/finisher_camera_host data/recordings $HOME/Games/MSM2 data/gta/tuning/finisher_cameras.tsv` (the table: `tools/capped.sh python3 gta/plugin/tools/finisher_camera_tuning.py data/gta/tuning/finisher_cameras.tsv`).

## Round six, continued (2026-10-11): the live session, causes and fixes

Session fin-cam-20261011-133427 (Kill_v11 on a GTA ped; docs/re/finisher-feel.md section 11): (1) the host picked camera1 at random where MSM2 keeps the clip whose end facing best matches the hero's (camera4;
dots -0.99 / 0.04 / 0.31 / 0.99), so the camera sat 3 m ahead of the hero behind the target; (2) the blend in ran 3.5x too fast because the hero's dt (scaled dt over the model's scale) overshoots while GTA's
time scale lags: steps of 2.0 m. Fixed: `HostAnimCamera::pickBest`, wall-clock blends, the clip clock on step's raw dt. Test extended (view cone 212 / 212, occlusion 5 vs the take's 6, step limits from the take's
0.736 m / 6.88 deg, the GTA-session blend 0.62 m / 12.3 deg); 4 mutants of the old bugs caught. finisher_feel.spec gained cc_anchor, cc_syncanchor, cc_pickclip, cc_ray, cc_rayfrac, cc_vf13, cc_vf14 (merge_specs
over the take's four specs: valid, 3224 hooks). **Not checked in a game after the fix**; the reference direction of the pick (hero's facing), Start, the anchor (hero's matrix vs the synced anchor) and the single shot
stay guesses until a take with those hooks exists.

## Round seven (2026-10-11): the finisher camera as ports of MSM2's own functions

Task: replace round six's model by ports of 0x99db60 / 0x99e1e0 / 0x99b7a0 and the pose callees, replay all five anim cameras of `dev/finisher-feel-3`, host them, find who posts the slow motion.
Wall clock: reading the chain 1.5 h, the ports and oracles 4 h (LookDirection 25 min, the pose group 70 min, vf13 55 min, Update 35 min), the replays and the fit that found the clip's start pose 1.5 h,
the host and its test 1.2 h. Mutant runs 20 to 40 s each (300k cases); the 1M oracles run in 1 to 3 s.

**What the take shows, and the hooks.** All camera hooks dump what the spec meant (cc_anchor `m` == cc_syncanchor `m` on 1139 of 1139 calls: `0x99e1e0` always took the synced-anim-manager
path; cc_pickclip has the def and the orientation struct; cc_ray / cc_rayfrac give hit and fraction; cc_vf13 / cc_vf14 / cc_mupd give the whole 0x600 mover image and the camera actor's matrix). Missing,
added to finisher_feel.spec (valid over the take's spec set with msm2.merge_specs): `cc_mupd.def128` (the object at mover +0x128, which is NOT the pick's def and which `0x9a02f0` reads) and
`cc_animstate` (0x28cba80's two transforms per update, to check the host's clip sample directly). The five anim cameras: Kill_Heavy_v1 (5111), Kill_v25 (6789), Kill_v13 (7718), Kill_Air_To_Ground_v1 (8483),
Kill_v23 (9410); 1228 updates, 1111 pose steps (docs/re/finisher-feel.md section 12 has the findings: the pose is `Ry * ((C(tau) * Start) * X)`, Start is the clip's own start pose from its motion header,
the pick is the best start-facing dot against the FOLLOW CAMERA's forward).

| Function | RVA | File | Oracle cases / mismatches | Mutants caught / total | Replay (dev/finisher-feel-3) |
|---|---|---|---|---|---|
| Update (vf10) | 0x99b7a0 | port/camera/anim_mover.cpp | 1,000,000 / 0 (path split 216k pose, 650k idle, 134k ending) | 15 / 16 (1 order-only equivalent) | glue; the host runs it every frame |
| LookDirection | 0x9a02f0 | same | 1,000,000 / 0 | 28 / 30 (1 equivalent, 1 NaN-payload operand order) | 1109 of 1111 updates bit-exact with a fitted def (the take lacks def128); 2 off (0.7) |
| vf15 DriverPosition | 0x99bad0 | same | 250,000 / 0 | in the pose list | inside vf14 |
| vf16 RayDistance | 0x99bc00 | same | 250,000 / 0 | in the pose list | inside vf14 |
| base vf14 | 0x33486e0 | same | 250,000 / 0 | in the pose list | inside vf14 |
| vf14 (+ 0x99e7c0, 0x99e150) | 0x99d0a0 | same | 250,000 / 0 (180k node writes) | pose list 37 / 38 (1 equivalent) | 1110 of 1111 within 0.01 m / 0.01 of the take's node matrix; weight +0xac exact on all; position error 0 |
| base vf13 + vf13 | 0x3347ed0 + 0x99be40 | same | 500,000 + 500,000 / 0 | 27 / 30 (2 domain guards, 1 symmetric) | the host test (below) |
| clip pick | 0x99db60 | NOT PORTED as an oracle; the selection rule is in HostAnimCamera::pick | - | - | 5 of 5 moves pick the clip MSM2 played |
| start pose / anchor | 0x99e1e0, 0x99ffa0, 0x3349570 | NOT PORTED | - | - | the anchor is SUPPLIED from the recording in the host test |
| offset and ray | 0x99f7c0 | NOT PORTED | - | - | the offset height is SUPPLIED |

Domain of the oracles: finite inputs (ucrtbase's math error path calls a kernel32 function the loader lacks), scale >= 0.01 (SpringStep's expf); `.data 0xa019980` (the engine identity) is filled in by the oracles; the
base vf13 / vf13 port stops with `Unsupported()` outside the documented domain (the root-motion step +0xc3, the smoothing +0xc4, the explicit clip block +0x114, the hero-joint attachment +0x50, +0x2f0,
+0x300, +0x3a0): all of these are 0 on every recorded update. The return value of the update on the paths that end in a callee (AL left by 0x9a02f0 / 0x29bd730, the tail call to 0x28a4cf0) is not compared.

**Replays (B)**, `tools/capped.sh build/tests/camera/anim_mover_replay data/recordings`: vf14 per move (updates / within 0.01 m and 0.01 matrix elements): Kill_Air_To_Ground_v1 118 / 117, Kill_Heavy_v1 344 / 344,
Kill_v13 211 / 211, Kill_v23 200 / 200, Kill_v25 238 / 238. Supplied from the recording: the ray (hit, fraction, normal), the driver position, the hero matrix (nav_hero of the next frame), dt, the global scale,
and the config byte pair (searched: .data 0x9937338 = 1; the other is not told apart). The one update off is Air_To_Ground's first (the hero matrix timing).

**Host (C)**, `gta/plugin/src/msm2host/anim_camera.h`: the model and its Start constants are deleted; `HostAnimCamera` runs `Update` (Anchor and Offset as named stand-ins, Step = Vf13 then Vf14, Look not run)
through `AnimCameraMoverHost`, the clip's root track and start pose come from the install, the pick is MSM2's rule, the blends are the ported node blend. Stand-ins: the anchor (the hero's yaw-only matrix; MSM2's
synced anchor is up to 7.1 m and 180 deg away in Kill_v13, 4.9 m / 180 deg in Kill_v23, 2.8 m / 30 deg in Air_To_Ground, 3 m in Kill_v25), 0x99f7c0 (the offset height 1.35 m; the take's runs 1.35 .. 2.3), no ray,
no aim pull (needs the hero joint 0x37519912), the lens stays at 80 deg (the take's follows the clip's variable 0x3ea1c1a6, 80 .. 50 deg), the clip holds its last pose (Kill_v13 restarts), the follow camera keeps updating.
`startAnimCamera` (ported.cpp) now picks with the follow camera's forward. Offline test `tests/host/finisher_camera_host.cpp` (rerun: `tools/capped.sh build/tests/host/finisher_camera_host data/recordings $HOME/Games/MSM2
data/gta/tuning/finisher_cameras.tsv`, the tsv regenerated by `tools/capped.sh python3 gta/plugin/tools/finisher_camera_tuning.py data/gta/tuning/finisher_cameras.tsv`: 43 moves now, Kill_v23 included), with the
anchor, the offset, the ray and the aim joint supplied from the take, per move: pick = MSM2's clip; position error median / 90% / worst (m) 0.008 / 0.136 / 0.176 (Heavy_v1), 0.004 / 0.026 / 0.061 (v25), 0.002 /
0.042 / 0.086 (v13, 28 updates after the clip's end excluded), 0.005 / 0.033 / 0.128 (Air_To_Ground), 0.006 / 0.043 / 0.117 (v23); rotation worst 6.1 / 1.2 / 1.9 / 5.6 / 1.4 deg; hero in view in as many frames as the take;
below the hero's feet no more often than the take (v23 59 of 198 in both); largest step equal to the take's (0.575 / 0.500 / 0.249 / 0.270 / 0.730 m against 0.579 / 0.500 / 0.249 / 0.264 / 0.729). 40 checks pass.
Mutants of the old bugs: not run against the new test (the old mutants addressed the deleted model).

**Why the live camera went below the ground (round six, kill_v20 session)**: the model's Start constant (Kill_v11's camera4 header) and the hero-facing pick. With the clip's own start pose and the follow-camera pick, a
move whose anchor is the hero's gets the right shot; a move whose synced anchor is elsewhere (Kill_v13, Kill_v23) will still be rotated and displaced until the anchor is hosted (below).

**D, the slow motion**: not replaced. ts_comp in this take: Kill_Heavy_v1 two TimeScaleRamped (channel 21, scale 0.2, duration 0.4 / 0.5, blends 0.4 in 0.1 out, exponents 0.65 / 0.5, E+107 and E+215 via the event
handler 0x2daf406), Kill_v25 two components created through ts_start's caller 0x2daf209 on channel 0 (scale 0.5 / 0.25, durations 0.066 / 0.1, units 0; E+51, E+119: hit pauses), Kill_Air_To_Ground_v1 one (channel 21,
scale 0.25, duration 0.05, units 0, E+12 via the event handler), Kill_v13 and Kill_v23 none. The played camera clips carry no TimeScale events (the unplayed kill_v23_spiderman_cam1 has a TimeScaleStartEvent at 1.56 s);
the Heavy_v1 hero clip carries ConduitAnimEvents (payload hashes 0x40498965, 0xa9183a55, 0x62ff7215, 0x06c24996 ... at 0.11 .. 4.05 s): the Conduit actions are the candidate posters, not decoded.

## Round eight (2026-10-11): why the live camera lost the hero; the clip table replaced by a run-time rule

Task: diagnose the live kill_v13 / kill_v23 cameras against dev/finisher-feel-3, remove the host's stand-ins that matter, extend the host test, replace finisher_cameras.tsv by a rule.
Wall clock: reading and the numbers 2.5 h (session csvs, take scan, the inference tool), the rule and its dag additions 1 h, the test rewrite 1 h, the anchor-modifier recon 40 min. Dag build 0.21 s once at the first camera start; the 48-move rule check 1 s.

**Diagnosis (docs/re/finisher-feel.md section 13 has the numbers).** The cause of both live defects is the mover's anchor X, not the ported pose chain. On the take's five moves, the host class with the take's anchor reproduces the camera actor (position error median 0.002 .. 0.008 m, worst 0.18 m;
rotation worst 6.1 deg) and the hero is in view as often as in MSM2. With the hero's yaw-only matrix as the anchor, Kill_v13 and Kill_v23 are rotated by 180 deg (rotation median 179.5 deg, position median 4.2 / 5.8 m) and the hero is in view in 28 of 182 / 80 of 198 updates: in view for the first 0.5 s / 1.3 s, then not at all. That is the lead's observation
(v13: nothing in view between the blend in and out; v23: good first second, then lost). MSM2's anchor in v13 is 7.0 m from the hero and faces back at him (it stays within 0.3 m of one world point while the hero stays within 2.6 m of his start), in v23 4.9 m / 180 deg, in Air_To_Ground 2.75 m / 30 deg. From the live session the host's anchor in v13 is the hero's position to 0.05 m with his
heading (inferred from the held camera: approximate, determinant 0.75); in the good Kill_v11 session it is a rigid, solved anchor 1.8 m ahead. The likely reason (code read, NOT confirmed in a game): the move's anchor modifier component (SAAMFixedDistance / SAAMAlignToTargetLocation, named by the HeroStateType) is not hosted: `HostMeleeSynced::AddAnchorModifier` returns 0, and 0x36a25d0 ends with
"every anchor modifier turns the anchor in place". What can and cannot be compared: the take dumps only the anchor matrix (cc_syncanchor); the manager's kind / mode / participants were not in the spec. `cc_solve` (0x36a25d0, the manager image before and after) is now in finisher_feel.spec, and the host logs `animcam: ... anchor modifier type` at each camera start.
Leave-one-out contributions per move are printed by the host test (docs section 13): the ray (0x2c00950 inside vf14, 0x99f7c0) is the largest piece after the anchor (Heavy_v1 worst 1.99 m / 33.7 deg, Air_To_Ground 4.59 m / 26.5 deg, v23 0.43 m), the aim joint adds rotation only while the wall weight is below 1, the driver offset matters only in Air_To_Ground (0.89 m / 61.6 deg),
the node only in Air_To_Ground (0.46 m / 24.7 deg). The camera clip against the hero clip: Kill_v13's camera is 3.1 s against the hero's 3.6 s and restarts exactly for the 0.5 s difference, but Kill_v11's 2.47 s against 3.5 s holds, so the loop rule is not "shorter than the hero clip"; the restart is inside the blend out. The lens (80 -> 50 deg in the take) is framing only.

| Item | What | File | Evidence |
|---|---|---|---|
| Camera clip rule (replaces finisher_camera_tuning.py and finisher_cameras.tsv, both deleted) | `FinisherCameraClipsOf(dag, heroClip)`: `<dir>/<stem>_cam*.animclip` with the stem with and without a trailing `_spiderman`; `FinisherCameraClips`: from the hero graph instance's clip assets (`currentHeroClipAssets`, `Clips::AssetOf`, `Dag::PathOfId`, `Dag::WithPrefix`) | gta/plugin/src/msm2host/anim_camera.h, port/assets/assets.cpp, port/include/msm2/animgraph.h | 48 hero-clip moves of the old tool's list: 43 equal, the 5 without camera clips give none, 0 differences (scratch check against the tool's own output, then the tool was deleted); `finisher_camera_host`: the rule finds the played clips of the five moves; mutants of the rule: dropping the stripped stem 5 failing checks, dropping the unstripped stem 1, dropping the dedupe 3; dropping the sort, the suffix filter or the `_camera` tail change nothing on the install (equivalent: one `_cam` prefix covers `_camera`, the dag lists in order, no other asset type has the prefix) |
| Host test | `tests/host/finisher_camera_host`: runs the host class per move with all inputs supplied (the gate: 5 moves, 0 FAIL), without each supplied piece in turn, and with every stand-in; the empty-view check with its negative control (fires for v13 / v23 / Air_To_Ground, passes for Heavy_v1 / v25) | tests/host/finisher_camera_host.cpp | 47 checks, 0 failing |

No new exe oracle was written this round (no function of the chain was ported): the work was the anchor diagnosis and the rule.

## Round nine (2026-10-11): the anchor modifiers, and what actually gave the finisher camera its anchor

Task: host the SyncedAnimManager's anchor modifiers (SAAMFixedDistance, SAAMAlignToTargetLocation) so the hosted manager's anchor is MSM2's in Kill_v13 / Kill_v23 / Kill_Air_To_Ground_v1.
Wall clock (approximate): reading and the take scans 1 h; the modifier port, oracle and mutants 1.5 h; the host and its test 1 h; the sync-anchor discovery, port, oracle, mutants and replay 1.5 h.

**Result 1: the modifier hypothesis of rounds seven and eight is refuted for every recorded finisher.** (a) `syncanim_sam_solve_replay` now also reads `cc_solve`: dev/finisher-feel-4's 558 solves (ordinary
melee, a finisher with the anim camera at 6541 .. 6663 and one without at 8212) replay with NO modifier, 558 of 558 exact (every byte of the 0xcb0 image, 15.7 MB over the four sessions with enemyreact-2/-5/-6,
0 failures). The anchor timeline of the camera finisher is kind/mode (1,2,1) -> (1,1,1) at 0.42 s -> (0,0,1) at 0.71 s: the solve's own modes, no modifier. (b) `ts_comp` (the component factory 0x28a42c0, rdx =
ClassInfo) in feel-4 and feel-3: 8 and 19 SyncedAnimManagerGame creations, and not one SAAM component (0xb87db70 / dc70 / dd70 / de70 / df70, 0xc24e750 / 850 / 950) created in either take, so none of
the five moves of feel-3 (Heavy_v1, v25, v13, Air_To_Ground, v23) has a modifier. (c) `syncanim_modifier_survey` over Peter's WAM graph: the only HeroStateTypes that name a modifier are the two **CarryUp**
actions (SAAMFixedDistance 0xdfd5e633, config horizontal -1, vertical 4 m, the survey prints them); the Finisher*, Stealth*, BackAttack, ParryAttack, WebYankAttack and BlockBreaker actions author no HeroStateType
at all (the host gives the Finisher* ones a zeroed Synced stand-in). No move names SAAMAlignToTargetLocation (0x7c955b43); vf25 falls back to it only when the hero's participant lookup 0x369f160 fails.

**Result 2 (the actual cause): the camera's anchor is not the manager's solved anchor.** 0x99e1e0 asks the manager through 0x36a0340(m, out, id, flagA, flagB), and that function returns
`Orthonormalize(inverse(pose * start) * actor)`, per participant: pose = the participant's poseQuat / posePos (the clip's root pose now), start = samples[2].q with samples[0].p (the clip's start offsets), actor =
the participant's actor matrix and object position; which participant by their flags (bit 6, bit 0), and, with a flag, the solved settings (posB, anchorQuat, the placed copy) when the clip is before its windows.
`HostMeleeSynced::managerAnchor` returned `m.anchor` (+0xc08) instead: in feel-4 at 6541 the camera gets (-692.30, 4.55, -2370.00) = the hero, the solved anchor is (-693.91, 1.21, -2368.79) = the guest, 3.3 m apart,
and the two differ for the whole move. For Kill_v13 the sync anchor is the hero's actor transform moved back by the clip's root pose: a clip whose root starts far from its sync origin gives an anchor that far
from the hero (the 7.0 m, facing back at him) and nothing in the solve explains that. NOT verified on v13 / v23 (no manager image of them exists: the new spec hooks below record it).

| Function | RVA | Where | Oracle (cases / mismatches) | Mutants caught / total | Replay |
|---|---|---|---|---|---|
| SAAMFixedDistance Init | 0x16eb460 | port/syncanim/modifier.cpp `FixedDistanceInit` | 1,000,721 / 0 (`syncanim_modifier_oracle`, 5.0M cases over the 5 functions, 21.0M checks) | with the rest below | none: no take has a modifier |
| enable (vf +0x50) | 0x16eb400 | `FixedDistanceEnable` | 1,000,009 / 0 | | |
| Solve (vf +0x60) | 0x16eb600 | `FixedDistanceSolve` | 999,927 / 0 | | |
| creation from the Prius (vf +0x00 + base) | 0x16eb3b0, 0x369bc40 | `FixedDistanceCreate` | 999,998 / 0 | | |
| base per-frame update | 0x369bf80 | `FixedDistanceUpdate` | 999,345 / 0 | 68 of 74 (6 equivalent, below) | |
| Orthonormalize | 0x43ef00 | port/syncanim/sync_anchor.cpp | about 1,000,000 / 0 (`syncanim_sync_anchor_oracle 4000000`: 10.0M checks) | 43 of 44 (the one left is equivalent: the w of the target matrix's translation row never reaches the output) | |
| sync anchor | 0x36a0340 | `SyncAnchor` | about 3,000,000 / 0 | | `syncanim_sync_anchor_replay` on feel-4: 124 camera calls, all find their image and id (participant 0 every time); translation within 0.2 m in all (0.14 m only in the 7 calls at the move's first frame), the whole matrix within 5e-3 in 76; from frame 6583 on it is 1e-4 .. 1e-2 |

The equivalent mutants (reasons): modifier m09..m12 (operand order of a max / product / sum, and `zero <= big`, whose only effect is on a NaN length that the `> 0.01` compare absorbs either way), u06 / u11 (the
flag mask `& 0xfc` followed by `& 0xfd` is redundant). Mutant lists were kept in data/scratch/claude-finisher/mut_*.txt (deleted with this round).
What is supplied in the oracles: the engine calls (resolver, layer time and duration, root delta, component destroy, entity lookup, actor matrix) are stubs that log and answer from a stream; the library math
(QuatToMat4, Mul, InverseAffine) and the participant lookup run as the exe's own code; the entity object is never null in the sync anchor oracle (the null case reads a thread-local init guard a Linux process
cannot run: the port's default (-1048576 each) is read from the disassembly, not oracled); the modifier's frame without an object is .data 0xa019980, the identity at run time (set in the exe image).
What the replay supplies: the participant xform as the actor matrix and object position (the engine's actor matrix is not in the image; the new spec hook cc_actormat records it), the fifth argument
(the mover's byte +0x2a0; both values fit equally on feel-4), the manager image of the frame (the next frame's first solve's pre image, since the camera runs after the participant updates).

**Host.** `HostSyncedAnim`: the live modifiers behind IterBegin / IterNext (the component list block's count is set in refresh()), ModifierInit / ModifierSolve through the port, `addFixedDistance(prius)` (the
factory's Prius {window start, window end, horizontal, vertical}, the creation through `FixedDistanceCreate`), the per-frame component update before the manager's own (`FixedDistanceUpdate`), the manager's own component
handle resolved by Resolve; `syncAnchor(id, a, b)` = 0x36a0340. `HostMeleeSynced::AddAnchorModifier` makes SAAMFixedDistance for CarryUp's type (the Prius from the hero participant's window times [1], [2] and the
HeroStateType config +0x28 / +0x2c); any other type is `unhosted`. `HostMeleeSynced::managerAnchor(out, hero)` is now the sync anchor of the hero with his matrix as the state just moved him
(`MeleeManager::syncAnchor`). Stand-ins removed from the headers: "anchor modifiers not hosted" (melee.h, the anchorNote line, melee.cpp's AddAnchorModifier). Still stand-ins: SAAMAlignToTargetLocation
(no move reaches it), the synced throw's SAAMSyncJointTravelDir / AlignSyncJointPos (0x3699f40 is 1.6 KB, 0x369b300 2 KB, not small; the throw state is not a finisher path), the enable function's caller
timing (the host runs the component update before the manager's update each frame; the exe's order is not read: a one-frame difference at most), the +0x538 block the modifier reads at +0x54c (the host's
`frameRoot`, per its comment the latest advance's root motion; whether the engine's block is per frame or accumulated is not decided: on a ground attack the modifier's offset reaches only 0.09 m of a 2 m
distance, which suggests per frame, and only a CarryUp take decides it).

**Tests.** `melee_manager_host` (ctest) now drives the same move twice more: the sync anchor at the first frame is the hero's own position (0.050 m) and is not +0xc08 (1.56 m apart at most); and a SAAMFixedDistance with
Prius {0.302 s, 1.5 s, 2 m, 4 m} on the ground attack: enabled 70 frames exactly while the hero participant's flags bit 3 of the frame before is set inside the window, initialised before its first solve, horizontal factor
2 m over the clip's root travel to the window end, the vertical axis dropped by Init (no vertical travel, so CarryUp's 4 m cannot be seen on this move), the anchor's offset from the guest locator equal to the
root travel times the factor (error 3e-8 m) and its height the locator's, destroyed once the window has passed. `finisher_camera_host` is unchanged: its negative control (the yaw-only stand-in loses the hero for
v13 / v23 / Air_To_Ground) cannot be flipped to "the manager's anchor keeps him in view" because no manager image of those moves exists; that check needs the next take.

**Spec.** finisher_feel.spec: `cc_syncanchor` now also dumps the manager image and the fifth argument at the call (`pre mgr`, `pre arg5`), and a new `cc_actormat` (0x3967b0 filtered to callers inside 0x36a0340)
dumps the actor matrix the sync anchor reads. Validated with msm2.merge_specs over the take's four specs. With them a take of the five moves (Kill_v13 above all) gives the replay an exact input and says whether
the host's anchor is MSM2's on them.

## Round ten (2026-10-11): the camera clip's lens curve ported and hosted; the blend back is the follow camera's activation

Task: (1) the lens, (2) the blend out that showed an empty view, (3) 0x99f7c0 / 0x99f6f0 if time remained. Nothing was run in GTA or MSM2.
Wall clock (approximate): the lens decode (clip sections, the graph's output table, the sampler) 1.5 h, the port, oracle and mutants 1 h, the blend-back analysis of the take (hooks, scaled time, the follow camera at the resume) 2.5 h, the host change and its test 1.5 h, ray wiring and docs 40 min.
The Ghidra decompiles of 0x2938e10 / 0x293c220 / 0x28bbc80 / 0x28bc1a0 / 0x28bbcd0 (re/decomp.sh, 6 GB heap through capped.sh, under a minute each) are in data/re/decomp.

**1. The lens (docs/re/finisher-feel.md section 15).** The camera clip carries the lens as a variable curve: section 0x14014cb6 (40-byte records: hash, components, flags, key count, key offset) over the keys in 0x116eb684; the graph's output table is built by 0x293c220
and base vf13 reads the entry 0x3ea1c1a6 (0x28cbff0). Ported: `msm2::assets::SampleClipVariable` (0x28bbc80 -> 0x28bc1a0, the Catmull-Rom branch; the timed-key branch 0x28bbcd0 aborts: no camera clip has it) and `AnimClip::Variables()` / `Variable()` (the record parse of 0x28b6a50).

| Function | RVA | File | Oracle cases / mismatches | Mutants caught / total | Replay (dev/finisher-feel-3) |
|---|---|---|---|---|---|
| clip variable sample | 0x28bbc80 + 0x28bc1a0 | port/assets/animclip.cpp `SampleClipVariable` | 1,323,296 / 0 (`clip_variable_oracle`: 323,296 on the 2133 records of the install's 1427 camera clips at every key, every half key and 40 edge times each, 1,000,000 synthetic records: 0 .. 70 keys, 0 .. 4 components, loop flag, rate and duration edges, NaN / inf / -0 keys; 1,339,654 checks, the 16 result bytes bit for bit) | 29 / 30 (v24, the operand order of the first add of the 4-component sum with a zero accumulator, is equivalent) | the host test below |
| variable record parse | 0x28b6a50 | `AnimClip::Variables` | the same oracle compares hash, flags, components, key count, key data offset and fps / duration with the exe's records after its init on all 1427 clips: 0 differences | | |

Oracle domain (documented in the test): a looping clip has a finite non-negative duration and rate with duration * rate below 2^31 (the original indexes with a negative remainder and crashes otherwise); components above 4 are not ported (the original writes past its 16-byte result); 4-component sums use SIMD
operand order (a NaN payload only: found by the oracle). Mutants: 30 one-line changes of the clamp (operand orders, a dropped max / min), the key indices (end clamps, loop wrap, `<` for `<=`), the four weights, the count-1 case, the loop test, the floor mode, the component handling and the flag test.
Run: `tools/capped.sh build/tests/assets/clip_variable_oracle 1000000` (1 s); the mutant driver was a scratch script (deleted).

Host: `CameraClipTrack::Load` keeps the `AnimClip`; `AnimCameraMoverHost::AnimVar` answers from it at the mover's clip clock. `finisher_camera_host` now compares the mover's +0x294 with the take's after each update: Kill_Heavy_v1 340 of 340 updates bit-exact, Kill_v23 198 of 198, Kill_v25 68 of 237 (median 6e-8 rad, worst 0.019 rad = 1.1 deg
for 40 updates after a hit-pause window), Kill_v13 71 of 182 (median 1e-7, worst 0.009), A2G 62 of 117 (worst 4e-7). The residual is a clock offset of about 5 ms between the mover's scaled clock and the graph's, not diagnosed (the pose steps use the same clock).
Not checked against the take: the lens kick of CombatCameraHitEffects (the shown lens `cam_lens` also carries it) and the blend of the shown lens (the follow camera's 80 deg blended with the clip's).

**2. The blend back (section 15).** What the take shows: the follow camera's processor stops when the blend in is over and runs again at R, the blend back lasts BlendToGameplayTime from R (the mover is released at R + 1.02 s, Heavy_v1 R + 1.52 s), and **at R the follow camera has the anim camera's yaw and pitch** (within 1 deg in all five moves)
and stands 6.1 .. 7.3 m from the hero looking at him (within 8 deg), not where it was when the hook stopped (Kill_v13: 12 m away). That is the follow camera's activation from the previous view, which the host already has (HostCamera::activateFrom, used for GTA's camera hand-back).
Changed: `HostAnimCamera` no longer blends out itself against a live follow camera (the Out phase and its stand-in are deleted); at the blend-back start (the hero clip's CameraStartBlendOutEvent, else the camera clip's end, else the move's end) it ends and reports `takeHandBack(node, blendTime)`; `Ported::animCameraFrame` calls
`camera_.activateFrom(node, 0, BlendToGameplayTime, camWorld_)` on that frame (which still shows the anim camera) and the camera system's node blend carries the view to the re-seated follow camera. Cause of the empty view as far as the numbers say: a follow camera that kept updating behind the turned hero is up to 180 deg off the anim camera's view, and the blend sweeps through views
that miss the hero. The negative control reproduces this for Kill_v23 (below); it is a MODEL of the old host's follow camera (6.5 m behind the hero's heading), not a measurement of it.
Offline test (`finisher_camera_host`, now 68 checks, 0 failing): for all five moves with the take's inputs supplied, the host class hands back exactly once; **the hero's pelvis (feet + 1 m) is inside the shown view frustum (the lens as a vertical FOV, 16:9, near 0.1) on every frame from the camera's start to the hand back**
(341 of 341, 237 of 237, 183 of 183, 117 of 117, 199 of 199 frames; MSM2's own anim camera has him in 341 / 237 / 183 / 105 / 199: A2G's shot leaves him out for 12 frames and the host's, with the take's inputs, does not); and on **every frame of the blend back** (90 / 60 / 60 / 60 / 60 frames) with the ported node blend (HostCamera::push's
parameters: flags 0x81, ease 1.0, duration BlendToGameplayTime) toward the follow camera as the activation seats it, here MSM2's: the take's nav_cam2 from R, expressed in the hero's frame and put on the hero. Negative control: the same blend toward a follow camera 6.5 m behind the hero's heading loses the hero in Kill_v23 for 12 of 60 frames (the check fires: 1 of the 5 moves).
NOT checked offline: `HostCamera::activateFrom` itself (it needs a CameraWorld; its use here is the call the external-camera hand-back makes), and the plugin's wiring (compiled, `tse_traversal` builds).

**3. Stand-ins.** Not ported: 0x99f7c0 (the driver offset and its own ray; the offset stays 1.35 m) and 0x99f6f0 (the aim joint 0x37519912 needs the hero's joint matrix from the pose graph). Wired this round, without a port: the mover's own ray (vf16, 0x2c00950 = a sphere sweep from the driver point to the camera node, radius +0xbc = 0.15 as in the take) is answered by the GTA world's
sphere sweep on preset 11 (mask 0x20, the follow camera's collision preset: a GUESS, the request MSM2 passes was not read); with a hit the wall pull and, because the exe's static byte .data 0x9937339 is 1, vf14's lens widening toward 100 deg while the weight is below 1 now act on the host. Neither is checked on the take (the test supplies the take's rays) and neither was run live.

## Handoff

Done in round one: the decision code (tracker, CanFinish / CanKill / level / damage scale / locked, configure, activate, the state and batch update,
the node decisions; AddFocus = SpendFocus, bar counts, resets), the config readers, oracles, replays and the hook spec for the missing dumps.
Done in round two: the two graph nodes, FinisherHit / FinisherEnd, the host layer (HostFinisher: trackers, bars, reward stand-in) and the offline test.
Done in round three: the impact component's fire, the synced gate, the damage request and the nearest-impact search (oracle 1M / 0, 101 of 103 mutants),
their host Env (HostWam) and the offline test of the whole impact path. `g_finishers` (traversal.h) is still the gate: the lead removes it after a live check.

Done in round four: the knock-out's recon (docs/re/finisher-feel.md), the hook spec finisher_feel.spec, `FinisherFeel` (the world's slow motion around a finisher's impact, a labelled stand-in checked against dev/feedback-1's dt).

**NOT DONE**
- ROUND TEN NOT DONE (in order of effect): (a) NOT RUN LIVE: the hand-back (`camera_.activateFrom` from the anim view) and the swept ray are untested in GTA; if the blend back still misses the hero, the first suspects are the activation's flags / blend time for a previous view that is a combat camera (the host used 0.75 s default for an external camera; here BlendToGameplayTime) and the sweep's mask. (b) WHEN the blend back starts (R): the host starts it at the hero clip's CameraStartBlendOutEvent
  or the camera clip's end, MSM2's follow hook resumes 0.5 .. 0.95 s before the camera clip's end and 0.18 .. 0.31 s before the event where there is one (section 15): the rule is open, probably in the camera system's blend request (the combat camera manager's 0x103b000 family, hooks cc_end / cc_hold, or a camera-side timer); a take with a hook on the camera system's push (0x2986790) and the caller of the follow camera's activation (0x999960) names it. (c) the anim camera keeps updating through the blend back in MSM2
  (Kill_v13's clip restarts, A2G's yaw moves 13 deg); the host's from-node is frozen at the hand-back. (d) 0x99f7c0 (driver offset +0x2a8 and its ray, data/re/decomp/99f7c0.c, many engine reads) and 0x99f6f0 (the hero joint matrix at +0x1e8 / +0x228). (e) the lens kick of the hit effects and the ~5 ms clock offset of the lens curve on slow-motion moves. (f) the vf14 ray's request preset.
- ROUND NINE NOT DONE (in order of effect): (a) NOT RUN IN A GAME: the camera now gets the sync anchor; whether Kill_v13 / Kill_v23 / Air_To_Ground_v1 look right live is unknown. If one is still off, record a take with the new finisher_feel.spec
  (cc_solve + cc_syncanchor pre mgr / arg5 + cc_actormat + cc_start / cc_mupd of the five moves) and replay `syncanim_sync_anchor_replay` on it: the input is then exact (the replay uses the participant xform as the actor's matrix for lack of it),
  and per field a real check; what would still differ is the hosted manager's own participant data (poseQuat / posePos / samples / flags), the start path of which is verified only on the syncanim-host takes' ordinary melee moves, never on a finisher
  (HostWam's finisher HeroStateType is a zeroed stand-in; its Prius kind / mode / project come from the host, not from MSM2's loaded object). (b) the flagB argument of 0x36a0340 (the mover's byte +0x2a0): the host passes 0; both values fit
  feel-4 equally; cc_syncanchor's new arg5 dump decides. (c) SyncAnchor's null-object default (-1048576) and the TLS-guarded .data init are read, not oracled. (d) SAAMFixedDistance has never been seen in a take: CarryUp's real behaviour (the
  +0x538 block per frame or accumulated, the enable timing, the Prius window) is open until a take of CarryUp with `ts_comp` and the SAAM functions hooked; SAAMAlignToTargetLocation (0x16ead10 + 0x16efd10 + 0x16efd60, needs the target location
  resolver), SAAMSyncJointTravelDir / AlignSyncJointPos (the synced throw) are not ported. (e) the manager's event handlers (SetAnchorType delivery 0x36a0cf0 during play) are still not delivered by the host (round seven's item 2): the
  solved anchor changes kind / mode during a move in MSM2 ((1,2,1) -> (1,1,1) -> (0,0,1) in feel-4), the host's only at the start; it matters for the hero's motion, not for the camera's sync anchor.
- ROUND EIGHT NOT DONE (in order of effect): (a) THE ANCHOR MODIFIERS: host SAAMFixedDistance (vtable 0x54bd9d0: Init vf 0x58 = 0x16eb460, Solve vf 0x60 = 0x16eb600; read in docs/re/finisher-feel.md section 13) and SAAMAlignToTargetLocation (vtable 0x54bd8c0, Solve 0x16ead10, not read), the other SAAM classes (AlignUpVec, Slam, AlignSyncJointPos, AnimMotionTweak, SyncJointTravelDir: ClassInfo list in data/re/classinfo.tsv)
  in `HostSyncedAnim` (ModifierInit / ModifierSolve / IterBegin are NotHosted) and `HostMeleeSynced::AddAnchorModifier` (returns 0). Port with an exe oracle (the update oracle's mover_oracle.h shows the pattern) and replay on a new take with `cc_solve` (finisher_feel.spec; the lead records it): that take is also the only way to say which moves have which modifier
  and whether v23 / Air_To_Ground are modifier cases. Without it Kill_v13 / Kill_v23 / Air_To_Ground_v1 are rotated by up to 180 deg live (the hero is out of view for most of the move). (b) 0x99f7c0 (the driver offset +0x2a8 and its second ray; decompiled in data/re/decomp/99f7c0.c: the aim input from component 0x14b21fd70 +0x3a8, the hero component vf 0x60 with 0x5c000, the node matrix vf +0x58,
  SpringStep (-10, -45, 1000), ray 0x2c00950 radius +0xbc, flag +0x2b8 bit 3) and 0x99f6f0 (the hero joint 0x37519912 matrix at +0x1e8, then 0x1e8 * the hero object matrix at +0x228; decompiled): the host's offset is 1.35 m, the ray is not cast (World::ray exists), the aim joint is not provided; effect per move in section 13 (Heavy_v1, Air_To_Ground, v23). The LookDirection 0x9a02f0 port exists and is not run (its output feeds 0x99f7c0 only).
  (c) the clip's end rule (Kill_v13 restarts for 0.5 s inside the blend out, Kill_v11 holds: open), the lens (variable 0x3ea1c1a6), the follow camera's hook stopping 21 frames in. (d) not run in a game this round: the new clip rule, the log line `animcam:` (stderr), the clip-asset lookup of the hero graph's instance (`currentHeroClipAssets` is untested outside the install: the host test checks the rule from an asset id, not the instance).
- ROUND SEVEN NOT DONE: (a) not ported with oracles: the clip pick 0x99db60 (the selection rule is derived and checked on 5 of 5 moves, but its plumbing through the camera graph is not: the graph variable 0x6db5aa73 set to each of
  the 32 variant ids of the table at .data 0x14a885c28, 0x28d7b40, 0x28d79e0 at time 0, the Xorshift128 branch when the def's +0x2c is 0, the list copy 0x1ec1fe0); the start pose / anchor 0x99e1e0 (only its synced path is
  understood: 0x36a0340 from the synced manager, its fallback path of ~120 lines is unread), 0x99ffa0 with 0x99dad0 / 0x3349570 / 0x3348d90 (0x3348e90's hero-joint branch), the offset and ray 0x99f7c0 (needs the camera
  component's node, the hero component 0xb1f1e20 vf[0x60], 0x99f6f0's joint matrix, a world ray), and the branches outside the vf13 domain (+0xc3 root-motion step, +0xc4 smoothing, the explicit clip block, +0x2f0 aim,
  +0x300 clamp, +0x3a0 lens tweak). (b) host: the SYNCED ANCHOR (port/syncanim/anchor_solve.cpp 0x36a25d0 is ported; the host's synced manager state is not wired to the camera: until it is, Kill_v13, Kill_v23 and
  Kill_Air_To_Ground_v1 are displaced/rotated live); 0x99f7c0's offset and its ray (GTA shape test) and the aim pull's joint matrix; the clip's lens curve (graph variable 0x3ea1c1a6 in the clip's other sections:
  0x116eb684 / 0x3976e44c / 0x6962f7de, undecoded; the take's lens runs 80 .. 50 deg); the clip loop rule (Kill_v13 restarts, the others hold); the table must be regenerated by the python tool (the plugin cannot build
  it without the harness; a run-time rule would be: for the hero clip path of the move try `<stem>_cam1..9`, `<stem>_camera1..9`, `<stem>_cam01..09`, with and without `_spiderman`, by path existence in the archives);
  the follow camera's hook stops 21 frames in MSM2 (the host keeps it updating); hit effects' lens kick. (c) not live-tested: nothing was run in GTA or MSM2. (d) D: who posts the TimeScaleRamped events: the Conduit
  actions of the hero clip (see above); the host's per-impact stand-in in finisher_feel.h stays. (e) the spec additions (cc_animstate, def128) are not recorded yet: a new take with finisher_feel.spec checks the AnimState
  assumption (the two transforms) directly and gives LookDirection's real def. (f) the replay's hero matrix is nav_hero of the next frame (an approximation: one update of Air_To_Ground is 0.117 off).
- ROUND SIX NOT DONE: (a) the mover's update and its callees with oracles (above): the start pose A (0x99e1e0 from the synced anim manager's anchor), the candidate filter and random pick (0x99db60), the clip sample, wall avoidance (0x9d9980) and the camera ray, the final clamp (0x99d0a0); each needs the engine services stubbed and dumps of their outputs (the synced anchor 0x1436a0340, the ray's result, the clip sample) that no take has: add them to finisher_feel.spec (hooks at 0x99e1e0 pre / post, 0xc00950, 0x1403967b0). (b) a second and third take of the camera: only Kill_v11 is recorded; Kill_v6 / Kill_Heavy_v1 / Kill_v26 have no cc_mupd (finisher-feel-1 has the chain but not the mover), so the start pose and the one-shot reading are checked on one move; kill_v26's four shots with hard cuts (feedback-1's video) are unexplained (the mover plays one clip here). (c) who posts the TimeScaleRamped event (fn_2daf370's sender) and the per-move numbers (Kill_v6 0.15 / 0.15 / 0.1 / 0.1, Kill_Heavy_v1 0.2 / 0.4 or 0.5 / 0.4 / 0.1, Kill_v11 0.05 / 0.3 / 0.5 / 0.5, exponents 0.65 / 0.5 and 0.5 / 0.15): the host's per-impact stand-in in finisher_feel.h stays; a per-move table keyed by the camera driver (3 moves known, creation 53 / 106 + 213 / 12 + 127 frames after the state enter) is possible but unverified in a game. (d) the host camera was not run in GTA: the pose on a GTA ped's finisher, the shown camera and lens in GTA's camera, the blend with the follow camera there. (e) hit effects' lens kick (+10 deg), camera shake and rumble of the impact, the hero's clock in the slow-motion windows (the camera event at clip 2.103 s is E+151 frames: neither real nor scaled time).
- ROUND FIVE NOT DONE: (a) the finisher camera: nothing ported or hosted (the take records no anim camera pose; cc_mupd in the spec records it: the mover image and the camera actor's transform per frame; then port 0x99b7a0's chain 0x99ffa0 / 0x99f7c0 / 0x143347b60 / 0x9a02f0, the clip choice through the camera graph, the cut times, the blends 0x105e980). (b) who creates the TimeScaleRamped and from what numbers (ts_comp hook: 0x28a42c0 filtered by ClassInfo 0xc10e840, then the caller; per-move numbers for Kill_v6 / Kill_Heavy_v1 / kill_v26 / 0x60e0258e). (c) hit pause, rumble, shake (unchanged). (d) the live run of the new FinisherFeel; the mingw plugin build.
- ROUND FOUR NOT DONE: (a) the anim camera of a finisher (the camera clips sampled relative to an anchor, the four shots' cut times, the 0.35 s / 1 s blends, the lens, the
  return to the follow camera): nothing is ported or hosted; the finisher keeps the follow camera. (b) who requests the slow motion and its real values (the exe's
  requester is not found; dev/finisher-4's slower ramps and two windows and dev/finisher-5's none are not modelled; the host gives every finisher impact feedback-1's window).
  (c) no exe oracle of any function this round: TimeScaleSystem 0x2dafaf0 / 0x2db0130 / 0x2db0190 / 0x2db0240, TimeScaleRamped 0x2dade10 with 0x2dae6a0, the killing blow
  helper 0x9d5640 / 0x9d6550 / 0x9d66e0 were read, not ported. (d) hit pause (HitPauseDuration, actor-level), the rumble and camera shake of the impact payload, and
  CombatCameraHitEffects' FOV / joint tracking / roll at ordinary hits: not found in a take, not hosted. (e) whether GET_FRAME_TIME is scaled (the host divides the hero's dt by the scale).
  (f) the mingw plugin build. (g) the live run. Next step: record with finisher_feel.spec, then port TimeScaleSystem + TimeScaleRamped with oracles (small: ~3 KB) and replay `ts_*`.
- Nothing was run in GTA or MSM2. Unknown until the live press: whether the existing guest path (MeleeGuests::moveStart at the start, HostEnemies' join at the
  impact) kills the ped for FinisherGround (the DamageRequest does not call World::hitPed); whether the ped's reaction to code 1 (the no-target hit at
  0.25 s) is wanted (the host records both requests, acts on neither).
- The engine callees of the target hit are black boxes on the host: the synced manager's gate / offset / weight / point (0x36a09c0 and the others), the request's
  constructor defaults and the move's damage fields (0xfb8d00), the hit effect (0x3409b40: particles, camera shake, rumble), the properties, the target's
  nudges (0x42dee0 / 0x5ea5b0 / BehaviorHost 0x3277300 / 0xc248be0) and the hero's joint positions. The next take's hooks (finisher_impact.spec, fi_g_*)
  record their inputs and outputs for a replay; the first four are what the knock-out's feel (hit pause, camera, rumble, sound) needs. The AttackFailedEvent
  (a participant out of range) is only counted.
- The special state type's request (0xaf55e0's 0xaea57d0 branch, state type 0xb6f463c9, the kind 6 moves) and the effects of an impact without a sync index (0x342a450 /
  0xaf6870 / 0xaf6f70 / 0xaf5510) are not ported; the host reports the special type absent (no request, no impact sound for those moves).
- The impact payload defaults (hit pause -1, weight 1) and the sync index 1 are guesses; ImpactJoint, hit pause and DamageDuration come from the clip's events by
  name hash but nothing on the host reads them except the request's property (a no-op).
- Round two's items stay: the reward 0x1093480 / 0x1093820, the focus decay, ChainFinisherPerk's continuation (throws), NonKill finishers, FinisherAir /
  FinisherAirToGround, the tracker's blocking behaviors, the real health component class, WAMTargetExclude, the HeroStateType stand-in (zeroed Synced), Y near a
  car, the finisher's feel (camera, rumble, sound). The MSM2 take of a finisher that kills would show which request does the damage.
- A mingw (Windows) build of the plugin was not made this round; the clang tree builds (below).

Open (unchanged): the identity of the two per-frame wam_query callers, why the lock-on query is absent at 12529-12673, FinishersDuringComboDisabler /
ActivityCluePreventFinishersHelper (the blocking behaviors), BotStateRequestTakedownYank, what sets state bit 3 (level 0), +0x76 bit 2 and the +0x54 field of
the tracker, the class of the health component.

Worktree data/worktrees/claude-finisher, branch claude-finisher; scratch data/scratch/claude-finisher (mutant lists and outputs, scan scripts: delete with the row).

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

### Lead review of round three, and the finisher live (2026-10-11)
Reran anim_impact_oracle (1M cases, 4,485,863 checks, 0 mismatches), finisher_impact_replay on dev/finisher-5 (2,232,
0), anim_impact_replay (12,193, 0), finisher_press_host (PASS). Four mutants of my own at 300k cases, all caught: the
no-target hit's code 1 / 2 swapped (26,765 mismatches), `nt < t` for `nt <= t` (10), `count > 0` for `count > 1` in
the hit (11,814), kind 6 dropped from the impact hit (51,262).

Live in GTA (`combat_check.py --peds 1 --presses 1 --button Y,B --hold 0.15 --focus 300 --dist 1.8 --shot-gap 0.12
--shot-from 0.3`):
- finisher-gta-20261011-091952, round three as delivered: `melee_synced:245`, no fatal, the ped dead at 4.50 s, but the
  ped stood idle (bot phase Waiting) until the clip's impact at 1.38 s: the host joined the guest at the impact.
- MSM2 sends the first hit (code 1) at the clip's NoTargetTime, 0.25 s (dev/finisher-5 frame 4344, 12 frames after the
  start). HostMeleeSynced now joins the guest at the move's first hit (joinTime: the impact manager's +0x1178 when
  it has one, else the first impact) and aligns the hero for that time.
- finisher-gta-20261011-09* after it: `idle:44 melee_synced:256 idle:52`, the ped joined 54 frames in
  (react_kill_v26 against the hero's kill_v26) and dead at 4.63 s, no fatal. Sheet looked at (36 frames, 0.12 s
  apart): Trevor closes in and takes hold, vaults over the ped's shoulders, kicks it from behind, the ped is knocked
  forward and reels away while he lands and recovers.
The play gate (g_finishers) is removed with this: the path runs. Bars still fill at the stand-in rate (3 a hit, 2 more
a kill). Not checked live: air finishers, a non-kill finisher, the finisher's camera against MSM2's, its sound and
rumble; whether MSM2 starts the target's reaction exactly at the code 1 request has no recorded bot-side evidence (the
take hooks hero states only).

### Lead review of round four (2026-10-11)
Reran finisher_feel_host (PASS: first slowed frame 4872 in the take and in the model, largest scale difference
0.115) after a rebase on main. Nothing was ported with an oracle this round, so no mutants of mine.
Live in GTA (session finisher-feel-20261011-*, Y+B with full bars): `idle:49 melee_synced:238 idle:69`, the ped dead
at 4.76 s, no fatal. From combat.csv: 21 frames with GTA's frame time at 0.0033 s against 0.0167 s (the world at
0.2), and the hero clip's step per frame the same inside the window as outside it (0.00410 of the clip), so the
round's guess that GET_FRAME_TIME is scaled holds and the hero runs at real speed while the world slows.
Merged as the stand-in its header names (the window's shape is one take's; who asks for it in MSM2 is not found).
Take dev/finisher-feel-1 is recorded with re/specs/enemyreact/finisher_feel.spec and video for round five: the
requester of the slow motion, the anim camera's clip choice and cut times.

### Lead review of round five (2026-10-11)
Through tools/capped.sh, after a rebase on main: timescale_oracle (1M cases, 7,125,215 checks, 0 mismatches),
timescale_replay on dev/finisher-feel-1 (2,618,508 checks, 0), finisher_feel_host (PASS). Three mutants of my own at
300k cases, all caught by the oracle: the default channel rate 28 for 30 (109,018 mismatches; the replay 135), the
plateau's end `t > dur` for `>=` (381; the replay 0: no recorded frame lands on the boundary), the units test inverted
(27,938; the replay 200).
Live in GTA, the plugin built from this branch (sessions fin-ts-20261011-*, Y+B with full bars, twice): kill_v26:
`melee_synced:250`, 23 slowed frames, lowest scale 0.19, the ped dead at 4.89 s; kill_v16: `melee_synced:202`, 22
slowed frames, lowest 0.18, dead at 4.12 s; no fatal. The game was booted for this and stopped after it.
Take dev/finisher-feel-2 (the spec with cc_mupd and ts_comp): a first recording had one finisher of the kind without
anim camera or slow motion and no call of cc_mupd; recorded again with eight finisher attempts.

### Lead review of rounds seven to nine, and the camera live (2026-10-11)
Through tools/capped.sh after a rebase: anim_mover_{lookdir,pose,vf13,update}_oracle (1M cases each, 0 mismatches),
anim_mover_replay (PASS), syncanim_modifier_oracle (5M cases, 20,999,927 checks, 0), syncanim_sync_anchor_oracle (4M,
10,000,412, 0), syncanim_sync_anchor_replay on dev/finisher-feel-4, melee_manager_host and finisher_camera_host: PASS.
No mutants of my own in these rounds (the workers' lists stand; my check was the game).
Live, the plugin built from this branch:
- fin-cam3-20261011-1440* (round seven + the manager's solved anchor): kill_v11 right, kill_v13 an empty plaza for the
  whole move, kill_v23 the fighters out of frame for 1.5 s.
- fin-cam4-20261011-1548* (round nine: the anchor is 0x36a0340's sync anchor of the hero): five finishers, no fatal;
  the hero within 35 degrees of the camera's axis in 100 % of the move's frames for kill_v23 (twice), kill_v11 and
  kill_v13, 74 % for kill_v24; largest steps 0.18 to 0.41 m and 1.1 to 7.0 deg. Sheets looked at (kill_v13: low
  camera, both fighters in view through the launch and the slam).
- Side by side of Kill_v23 against dev/finisher-feel-3 (video from 109.2 s) with session fin-fb-20261011-155003,
  looked at: the same move and the same kind of camera on both sides. Seen on the GTA side: about half a second of
  empty view during the blend out (the host's follow camera keeps updating behind the turned hero; MSM2's hook is
  off during the move), a wider lens (80 against MSM2's 50). Delivered to the user's feedback folder as
  03_finisher_kill_v23_sbs.mp4 with those points listed.
Open, in order: the follow camera parked during the move (the blend out), the lens variable, 0x99f7c0 (offset and
ray) and 0x99f6f0 (aim joint), the clip-end rule, who posts the slow-motion event per move.

## Lead review of round ten (2026-10-11)
Rebased on main 1fd5ce893 (the hero / guest clock fixes). clip_variable_oracle through tools/capped.sh: 1,323,296
cases, 1,339,654 checks, 0 mismatches. Five lead mutants of SampleClipVariable, all caught: w3's sign (472,220
mismatches), i3's clamp (114,831), the looped i0 (38,406), the duration clamp removed (152,064), the loop flag's bit
(188,902). finisher_camera_host: no failing check.
Live (plugin from this branch, clean plaza, nine finishers fin-cam10-20261011-1912..1914: Kill_v26, v16, v24 x3, v11,
v23, v17, v14; all peds dead, no fatal). Kill_v23 (fin-cam10-20261011-191314), a 25-frame sheet of the video looked
at: the hero is in view on every frame, the blend back comes in behind him from the anim camera's side, no empty view.
GTA's field of view through it: 39.4 (follow) -> 28.4 at frame 144 -> 38.7 at 170; the moves with a 75 deg clip lens
(v11, v24, v26) read 39 .. 47. Not checked: the lens' timing against the take's final camera (the mover's +0x294
is replayed, the blended camera's lens is not), Kill_v25's curve live (the move did not come up), the wall pull (no
wall near the plaza spot), when MSM2's blend back starts (the worker's open item).
The side by side 03 v3 in the feedback folder is cut from that session.

## Round eleven (claude-finisher, 2026-10-12): the slow motion from the clips' own events
Task: host the TimeScale clip events of docs/re/finisher-feel.md section 16 in place of the stand-in. Done in one commit series on branch `claude-finisher`
(rebased on main 5f8eb6147, the lead's doc commit 2556a2a71 cherry-picked). No game, no recording, no bake, no graph data regeneration, no IDA.

### What changed
1. **`assets::ClipEvents`** (port/assets/assets.cpp): the payload offset is the u16 at +12 (`4 * u16`), as the exe reads it (0x2938e10) and graph.cpp's
   `FindEvent` already did; the u16 at +14 (`x`, 0x50 on the TimeScale family) is not read. It parses the payload object of TimeScaleStartEvent (0x659a8191),
   AnimCameraTimeScaleStartEvent (0xdc029525) and TimeScaleCancelEvent (0x298310ec) next to the three audio types. New in assets.h: the three type constants,
   `TimeScaleEventFields` / `AnimEvent::TimeScale()` (typed accessor: prius type, IsEnabled, TimeScale, Duration, DurationUnits, the blends and exponents,
   Channel; each optional = authored or not) and `ClipDuration(Dat1)` (header 0x9DF23F77 +16, as `AnimClip::duration`).
2. **What changed for the callers.** ClipEvents returns more events now: the 1,622 records of the install with x != 0 that were skipped as "native entries
   without a payload object" (21,178 clips with events scanned; none of the 1,622 has a nonzero first payload word, so no `Fail` is newly reachable): 639
   TimeScaleStartEvent, 62 TimeScaleCancelEvent, 29 AnimCameraTimeScaleStartEvent, 276 SoundRattleEvent, 249 AnimSpawnActorEvent, 204 ConduitAnimEvent, ...
   **None of them is SoundEvent / FootstepEvent / DialogEvent**, so the audio digests did not move.
   - `animgraph::Clips::Events` (port/animgraph/graph.cpp): aligns the native table with the tsag's metadata and keeps only metadata-matched events and audio
     ones; the new records are in neither, so they are skipped as before (the alignment loop only advances on a type/group/time/kind match). Unchanged.
   - tests/assets/clip_events_test (Peter and Miles, every class's events, native frame events, character lifetimes): **199,682 checks, 0 differences**, the
     digests `ef962193f3bae7ba` / `630d402b2cee50ea` and the counts 8614/4333 and 10166/4761 as before; it gained a check of the spinkick's two and Kill_v25
     camera1's two events (typed accessor and the absent fields).
   - tests/anim/pose_oracle `queries` (uses the clips' authored event types for its typed queries; the set grew to 103 types): peter 36,255 checks and miles
     36,679 checks, 0 mismatches. tests/finisher/config_check: 18 checks, 0 mismatches.
3. **`anim/graph_data.py clip_events`**: reads `<IIHHHH>` (offset = the u16). **Not regenerated.** What a regeneration changes (scanned over all 21,178 clips with
   events): the records with x != 0 whose payload type is in EVENT_TYPES join the clip event lists of the tsag: **230 events in 107 clips** (204
   ConduitAnimEvent, 8 AllowEarlyTransitionEvent, 8 SyncedAnimReleaseEvent, 7 SyncedAnimConnectEvent, 2 HeroRopeAttachEvent, 1 SyncedAnimImpactEvent). The
   dropped one-of-each in section 16 (impact, release, connect, rope attach) are among them. Nothing else in the file changes. The C++ loader needs no change (it
   matches by order, and the fixed ClipEvents returns them); a tsag generated by the fixed script with the old C++ would have failed the alignment, so C++ first
   (done here), regeneration after, in either order with this tree.
4. **Hosted** (gta/plugin/src/msm2host/finisher_feel.h, ported.cpp): `FinisherFeel` no longer decides anything. `ClipTimeScaleEventsOf(clip asset)` reads a
   clip's TimeScaleStartEvent / AnimCameraTimeScaleStartEvent (not the IsEnabled-false ones) / TimeScaleCancelEvent from the install, times in seconds =
   u16 / 65535 x the clip's duration, with the exe's class defaults for absent fields; `ClipTimeScaleEvents` caches them by hero clip asset id. `Ported::step`
   (MeleeSynced, the ground combo and the finishers) sets the hero track from `currentHeroClipAssets()` whenever the instance's clips change and calls
   `feel_->frame(hero playing, hero clip time, camera active, camera clip time, real dt)`; `startAnimCamera` sets the camera track from the picked camera clip.
   An event fires once when its clip's clock reaches it (a clock that goes back, or a clip that stops, rearms the track); it starts a TimeScaleRamped
   component through the ported system exactly as before (`FinisherFeel::start`). **Deleted**: `FinisherFeel::Window`, the per-impact start and `started_`,
   `NoTimeScale`, `HostWam::impactClock`, `FinisherInstall::killScale`, `finisher::KillCameraTimeScale` / `LoadKillCameraTimeScale` (header, loader, the three
   checks in finisher_config_check) and the feedback-1 replay of the test (it tested the stand-in). The channel is now a parameter of the component (it was
   fixed to 21) and the system's active channel starts at 0.

### The open points
- **(a) the channel.** The class defaults say 0 for both prius classes (wam_type_defaults on TimeScaleRampedPrius 0x9fc4bf0 and TimeScaleBasePrius 0x9fc4aa0:
  Channel 0, units 0 = kGameTime; Ramped TimeScale 0, Duration 0, BlendIn/Out 0.15, exponents 0.65 / 0.65; Base TimeScale 1, Duration 1; TimeScaleStartEvent's
  own default image has IsEnabled = 1, Data null; TimeScaleCancelEvent's Channel 0). The takes' components say: **TimeScaleStartEvent runs on 21
  (kHeroMeleeKill) when the clip names no channel, whichever clip carries it; AnimCameraTimeScaleStartEvent runs on 0.** Evidence: ts_ramped starts in
  feel-1/-2/-3/-4 (channel at +0x54): Kill_v6, Kill_Heavy_v1 (both takes), Kill_v11 and Kill_Air_To_Ground_v1 (its event is on a *camera* clip, below) are 21;
  Kill_v25's two camera events are 0 (feel-3 frames 6840, 6908), with the absent exponents at the class default 0.65 / 0.65 and units 0 (kGameTime). 557 of the
  607 Ramped-prius TimeScaleStartEvents of the install name no channel; 88 TimeScaleStartEvents (Ramped and Base) name one (kHeroMelee 17, kHeroDeath 24,
  kVehicleTakedown 22, kBoss 17, kHeroMeleeKill 5 ...) and are used as named. So the host rule is the take's, and **who writes 21 into the prius is still not read** (the TimeScaleStartEvent class, its
  Data setter 0x2fb9770 / 0x2fb95c0, or the handler 0x2daf370): a named STAND-IN with that question.
- **(b) the clock.** An event is compared with the clock of the clip that carries it. Hero events: the hero clip's own time on **scaled game time**: the second
  event of Kill_v11 (clip 1.440 s) comes at E+127 frames (2.12 s real), and integrating the scale of the first window over its 1.3 s gives 0.636 s of clip
  time for 1.3 s of real time, so 1.24 s of clip = 1.90 s real = 114 frames; Kill_Heavy_v1's second event (3.000 s) is at E+213. Camera events: the camera
  clip's clock, also the scaled time (Kill_v25 0.833 s -> +51 frames, 1.900 s -> +119). The move's first frame is at clip time 0 (the first advance is the next
  frame): with the clock stepping on the entry frame as well, every first window came one frame early. The host's hero runs at real speed (THE HERO
  stand-in), so a later event of a hosted move comes earlier in real time than MSM2's (the first one is exact).
- **(c) TimeScaleStartEvent on a camera clip: delivered.** The only forwarder in the exe, 0x7c6640, has no reference, but the take shows the effect:
  **Kill_Air_To_Ground_v1's hero clip `aggro_melee_killhit_webkick_spiderman` has no TimeScale event; its camera clips `aggro_melee_killhit_webkick_cam1..5`
  have one TimeScaleStartEvent each** (cam1: 0.25, Duration 0.05, BlendIn/Out 0.1, BlendOutExponent 0.5, at 0.192 s), and feel-3 frame 8495 (E+12 frames =
  0.2 s) starts a component with exactly these numbers on channel 21 (the camera clip finisher_camera_host.cpp says the take played: cam1 = index 0). Kill_v23's
  take plays cam3 (index 2, no events), which is why it shows none; cam1's Base-prius event (0.09 for 0.04 s at 1.56 s) would have fired. So the camera
  clip's TimeScaleStartEvent is hosted on the camera clip's clock, like AnimCameraTimeScaleStartEvent. (The 5 TimeScaleStartEvents of the install with no
  payload body, kind 0, are skipped: nothing to start.)
- **(d) IsEnabled false:** not started (the loader drops them). 48 Ramped and 5 Base events in the install are disabled; absent IsEnabled = the class default 1
  (the camera clips' events seen have none; AnimCameraTimeScaleStartEvent has no such field).
- **(e) Base against Ramped, units.** TimeScaleBasePrius (54 events) runs as a Ramped component with blends 0: STAND-IN (the exe's TimeScaleBase update was not
  read). DurationUnits kGameTime / kRealWorldTime / kAnimTime = the component's units 0 / 1 / 2 (the enum 7d9b794e); the component's ported clock handles 0
  (dt as is) and 1 (dt over the global scale = real time); 2 needs the actor's anim scale (RampedEnv::ActorScale) and runs as 0 here: STAND-IN (61 events in the
  install use kAnimTime, none on a finisher clip checked).

### Test (tests/host/finisher_feel_host, through tools/capped.sh: PASS)
Take = the recording's global scale after each resolve (`ts_update` sys +0x10); host = the class driven with the install's clips, the take's QPC frame steps and
MSM2's clocks (the model's own scale times the real step, from the move's state-enter frame = the `cc_pick` frame of the driver key). Window = run of frames
below 0.995; start relative to the move's start frame.

| move (take) | window | take: start / length / lowest | host: start / length / lowest | shape error |
|---|---|---|---|---|
| Kill_v11 (feel-2) | 1 | +12 / 76 / 0.050 | +12 / 76 / 0.050 | 0.019 |
| | 2 | +128 / 76 / 0.050 | +126 / 76 / 0.050 | |
| Kill_Heavy_v1 (feel-1) | 1 | +106 / 53 / 0.200 | +106 / 53 / 0.200 | 0.127 |
| | 2 | +213 / 59 / 0.200 | +211 / 59 / 0.200 | |
| Kill_v6 (feel-1) | 1 | +53 / 20 / 0.150 | +53 / 20 / 0.150 | 0.064 |
| Kill_v25 (feel-3, camera events) | 1 | +51 / 13 / 0.500 | +50 / 13 / 0.500 | 0.027 |
| | 2 | +119 / 29 / 0.250 | +119 / 29 / 0.250 | |
| Kill_Air_To_Ground_v1 (feel-3, camera clip's TimeScaleStartEvent) | 1 | +12 / 32 / 0.250 | +12 / 32 / 0.250 | 0.006 |
| Kill_v13, Kill_v23 (feel-3) | - | 1 throughout | 1 throughout | 0 |

Tolerances stated in the test: windows equal in count; start within 2 frames; length within 3; lowest within 0.03; each window's shape (3 frames before to 4
after, at the window's own offset against the take's frame and its neighbours) within 0.13. The only residual: the second windows of Kill_v11 and Kill_Heavy_v1
are 2 frames early (the hero clip in the take loses about 2 % of its time in the slow motion against real x scale; HeroAnimSetLocalTimeScaleEvent is not the
cause: see below). The three components of feel-1 through `FinisherFeel::start` as before: 282 frames, 212 to the bit, 2 off by more than 0.03.
Also checked from the install (the test's InstallEvents): the numbers of section 16 for all six moves and the four Kill_v25 camera clips, the combo ender
`aggro_melee_combo_e_finisher_dropkick_spiderman` (0.2 for 0.4 s at 0.357 s, kind 3), and that Kill_v13's and Kill_v23's hero clips have none.

### HeroAnimSetLocalTimeScaleEvent (0x85847721), what I learned
55 Set events in 34 clips, 32 Clear events (HeroAnimClearLocalTimeScaleEvent, field BlendTime): payload BlendInTime, BlendOutTime, Duration, PerceivedTimeScale,
WorldTimeScale (e.g. `ironarms_air_rush_intro`: World 0.2 with BlendIn 0.1, then Perceived 0.333 at 0.133 s; `symbiote_surge_activation`: World 0.1, Perceived 1, Duration
2). They are on ability clips (iron arms, venom, symbiote surge, parry follow-ups, the swing kick follow-up), **none on a Peter kill / finisher clip I looked
at**: it is the abilities' own "the world at WorldTimeScale, the hero perceives PerceivedTimeScale" mechanism, not the finisher's hero rate. It is not the
cause of the 2-frame residual and the THE HERO stand-in's reading stays open for the finishers. Not hosted.

### NOT DONE, in order of effect
1. Live in GTA: not run (no game this round). What to look at: a finisher with a hero-clip event (Kill_v11 two dips to 0.05, Kill_v6, Kill_Heavy_v1 two windows),
   Kill_v25 (camera events: 0.5 for 13 frames, then 0.25) and Kill_Air_To_Ground_v1 (camera clip's event); and an ordinary combo's ender (the dropkick, 0.2 for
   0.4 s) which now slows too, as in MSM2 (not seen in a take: the feature is hosted from the install's data, not from a take of the ender).
2. The hero's own clock in the slow motion (THE HERO): the hosted hero runs at real speed, MSM2's on the scaled time with the 2 % loss; the second event of a
   move comes earlier in real time than MSM2's in the host (the test models MSM2's clocks).
3. Other hosted moves with TimeScale events: only MeleeSynced reads the hero clip's events (swing kick, synced throw, web strike clips are not looked at;
   dodge / air assist have their own event types and managers).
4. The stand-ins above: the channel rule (a), TimeScaleBase (e), kAnimTime (e), TimeScaleCancelEvent's semantics (a release of the channel's components),
   AnimCameraTimeScaleCancelEvent (32 events) not hosted, the system's priorities / default types / events (owner absent), hit pause, sound.
5. graph data regeneration (230 events in 107 clips would join the tsag).

### Addresses wanted from IDA
- What writes `Channel = 21` into a TimeScaleStartEvent's prius (and leaves 0 in an AnimCameraTimeScaleStartEvent's): TimeScaleStartEvent's constructor chain
  (0x2fb7c90 -> 0x142f85f10), its Data setters 0x2fb9770 / 0x2fb95c0, the handler 0x2daf370 (an immediate 0x15?).
- The handler 0x2daf360 (TimeScaleCancelEvent): release or remove, and for which components (by channel? by handle?); AnimCameraTimeScaleCancelEvent
  (0xe536ff6d): who registers a handler.
- TimeScaleBase's update (the component the table 0xbae4948 maps TimeScaleBasePrius 0x2c29528c to).
- How a TimeScaleStartEvent on a camera clip reaches the time scale system (A2G's take proves it does; 0x7c6640 has no reference).
- The event record's `kind` (u16 at +8, values 0..3: TimeScaleStartEvent has 527 kind 1, 134 kind 3, 5 kind 0) and `x` (+14, 0x50) in 0x2938e10 and its
  callers: does kind select the delivery direction / loop behavior? The host ignores both.
- The ActorScale source for DurationUnits kAnimTime (0x28cc700 on the component 0xba9e3a0) and which actor handle goes into the component's +0x48.

## Lead review of round eleven (2026-10-12, light-compute mode: no game, no merge yet)
Built finisher_feel_host, clip_events_test and tse_traversal at 9327604c3 (-j 4, niced). Through tools/capped.sh:
finisher_feel_host PASS (the nine windows of the report's table, Kill_v13 and Kill_v23 at scale 1 with the take's
camera clips aggro_kill_launch_slam_cam01 and kill_v23_spiderman_cam3), clip_events_test 199,682 checks, 0
differences. Two lead mutants, both caught by finisher_feel_host: the payload offset read as a u32 again (14 failing
checks), the event time against 32768 instead of 65535 (16).
A correction to the lead's own section 16: it read "nothing refers to 0x7c6640" as "a TimeScaleStartEvent on a camera
clip may not be delivered". The round's evidence (Kill_Air_To_Ground_v1's window comes from its camera clip's
TimeScaleStartEvent) shows it is delivered; the table row is corrected. An address without a static reference is not
dead code here (handlers are also reached through tables built at run time).
Not seen in a game. Waiting with it for the heavy part: the merge (this branch and claude-yankport both change
anim/graph_data.py clip_events and an event reader: one rebase by hand, then peter.tsag regenerated once: +230 events
from this fix, +196 markers from the whip's), then live: Kill_v11, Kill_v6, Kill_Heavy_v1, Kill_v25,
Kill_Air_To_Ground_v1 against the takes' windows, the combo ender's dropkick (0.2 for 0.4 s: install data, no take),
and whether a move's second window feels early with the hero at real speed (the test's 2-frame residue).
For IDA (the worker's list): who writes channel 21, the cancel handler 0x2daf360, TimeScaleBase's component, the
record's kind and +14 word, the actor scale of kAnimTime.

## Lead, after round eleven: the channel rule read from the exe (2026-10-12)
Stand-in (a) of round eleven is replaced (docs/re/finisher-feel.md section 18): the melee system's filter 0x10b7ac0 /
0x10b7090 puts an unnamed TimeScaleStartEvent of the hero or of a Camera actor on kHeroMeleeKill when the current
move's WAMDamageProperties.KillsTarget is set (or a stealth takedown runs), else it stays on 0.
finisher_feel.h: ClipTimeScaleEvent::killFilter (a TimeScaleStartEvent whose prius names no channel), 
FinisherFeel::setKillMove; wam.{h,cpp}: HostWam::moveKills(); ported.cpp sets it each frame of a melee move.
finisher_feel_host PASS with two new checks (a cancel of channel 21 ends the unnamed event's component in a killing
move and leaves it otherwise); the take replays set the kill move (their moves are kills) and reproduce the same nine
windows. The install's expectations in the test now state the prius' own channel (0), not 21.
Also read with IDA: the cancel. TimeScaleCancelEvent's handler 0x2daf360 is 0x2daf240(system, the event's +0x138
channel): the owner's TimeScale components (ClassInfo 0xc10e740) on that channel are removed (0x29ba570) and the
channel's request is reset (+0x560 / +0x564 of the channel's record: 0 and 1e30, then 0x2db0190). It is the same
function the melee manager calls for channels 0 and 21 at every move's start and end (port/melee/manager.cpp
TimeScaleClear), which HostWam answered with nothing ("no slow motion on the host"). Now HostWam keeps the cleared
channels, Ported hands them to FinisherFeel::cancel before the frame's events: a move's start and end end the
slow motion of channels 0 and 21 as MSM2's do, so a window can no longer outlive its move. finisher_feel_host,
finisher_press_host and melee_manager_host pass. The component's removal here is still its release (scale 1
requested once), not 0x29ba570's exact path.
