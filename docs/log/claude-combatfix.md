# claude-combatfix: the hero's open combat defects (PENDING 18, 21, 20, 22)

Worktree data/worktrees/claude-combatfix (branch claude-combatfix), scratch data/scratch/claude-combatfix. No game was started; everything offline:
the whole traversal (msm2host::makePorted) over a fake world with peds (tests/host/ped_world.h), the exe as oracle, MSM2's takes read by scripts.
Marks: **[exe]** read in the disassembly, **[take]** read from an MSM2 recording, **[run]** an offline run of the host, **[ours]** the host's own choice.

## 2026-10-13 Short version

| row | what PENDING said | what is true on main (38ed65abf), offline | what this branch changes | left |
|---|---|---|---|---|
| 18 | the air melee into a target throws; MeleeIntoCollision not ported | X in a jump at a ped **on the ground** is hosted (AirToGround, HeroStateMeleeTweakSync, the ped hit once). At a ped **in the air** (more than 1 m up) it still throws (`MeleeAir enter: SyncedAnimManagerGame`). MSM2 enters MeleeIntoCollision 33 and 17 times in dev/hitfx-1 / -2; the host never picks it | a test that pins both (air_melee_ped_host) | everything else: "Row 18" below lists it |
| 21 | the lock-on target and the picker's lock-on calls are not hosted | the picker's target (+0x64) is the port's and is hosted; the "lock-on component" is an accessibility option that is off; the lock entries are the Sandman boss's. One call was missing: 0xfc6450 from the aim manager | 0xfc6450 hosted (the buffered press is dropped while the aim trigger is held) | nothing of the row; the aim manager's place in the frame (found on the way) |
| 20 | passive lock 3 is not hosted, so X in a jump picks melee instead of a trick | the lock cannot hold in the air in MSM2 (it needs the mover standing): the trick-or-melee choice in a jump is TM +0x802 bit 3 alone, hosted and right by the user's rule. The lock itself (X on the ground while passive) was not hosted | the manager's passive state ported (oracle) and hosted | the emotes MSM2 plays on the locked X; two host questions for the lead |
| 22 | Aim_Horizontal / Aim_Vertical are not written in AimModeIdle | stale: both are written every frame and follow the camera | a check in lockon_host | nothing |

Commits (on main ed95086f7): bc6da7e23 air_melee_ped_host and pad_run.h; a26416e3d 0xfc6450 and lockon_host; 835166dad the passive state's port and
oracle; 7ad914b72 its host and passive_lock_host; 71c0343e4 the aim variables' check; then this log and PENDING.

## Row 18: X in the air with a ped in reach

**What MSM2 does [take].** The hero's state entries of dev/hitfx-1 and dev/hitfx-2 (harness/states.py's reader, a script): HeroStateMeleeTweakSync 16 and 7
times (the air attack on an enemy on the ground: the WAM action AirToGround, `Air_To_Ground_Attack`), HeroStateMeleeIntoCollision 33 and 17 times,
HeroStateMeleeSynced 142 and 89, **HeroStateMeleeAir never**. MeleeIntoCollision comes in runs at the ground combo's rhythm (hitfx-1 frames 10768, 10802,
10835, 10872): it is what the combo's hits are when the target stands near collision. dev/thin-1 has no hero_update call for the reader to find the hero by, not read.

**What the host does [run]** (tests/host/air_melee_ped_host.cpp: the hero jumps, A at frame 30, X at 50, 2 m up):
- a ped on the ground 1.5, 3 or 5 m ahead, or held 1 m up: `jump -> swing_kick` (the hosted TweakSync state, move type 0x9643ec51, one target), the ped hit
  once 15 frames later, the hero back in Idle. No exception. This part of the row is done on main (hosted after the row was written).
- a ped 7 m ahead, or nobody: the air melee without a target (HeroStateMeleeAir), no hit.
- a ped held 2 or 3 m up (WAMTarget kInAir without kNearGround, PedTargetFlags): the picker takes ComboAir1 **with** the target and the state's OnEnter throws
  `MeleeAir enter: SyncedAnimManagerGame (an air attack into a target) is not hosted`: live, a hand-back. A living GTA ped is in the air when it falls, jumps,
  flies in a ragdoll that did not kill it, or is launched with `one_hit 0`; with the one-hit rule a ped the hero hit is dead and no target.

**Not done. What a host of the air melee into a target needs [exe]:**
1. `MeleeAirEnter` (ported, port/state/melee_air_enter.cpp) already builds the manager's Prius (`SyncedAnimInit`: the same fields as `MeleeSyncedEngine::ManagerDesc`),
   so `MeleeManager::create` (melee_manager.h, the real SyncedAnimManagerGame) can answer `SyncedAnimCreate`; then 0xfb9900 (the user's tag link), 0x369cc80 (the
   hero's Start), 0x16ed1a0 (the action name), 0x369e3f0 (move bit 2).
2. The driver's OnEnter 0x12444a0 with targets (`MeleeAirEnterPre` is the no-target half).
3. The motion with a manager, not ported: vf56 0x1245250 has three branches; with the manager and driver +0x480 bit 2 it takes the manager's motion 0x369f210
   scaled by 0x36a0970 and the participant's record (0x369e370: +0x341 bit 4, +0x4c; the constants 0.266 and 7.46269 at .rdata 0x54493a0) and 0x12462d0;
   with the manager, +0x480 bits 0 and 3 clear and the hero not yet aligned (0x36a1040) it limits the manager's motion by the move's two ranges (0x1246220:
   +0x28, +0x2c); else the ported no-target path. vf57 0x1245be0 with a manager is 0x369f210's facing; vf48 0x1245d30 sets its out byte with a manager.
4. vf26's 0x36a1040 (`MeleeManager::aligned`), and TM +0x148 -> TM +0x140 0x1108130 (jump pressed with one target: HeroStateJumpToAirTarget, not ported).
5. The ped's side: its synced reaction in the air through HostEnemies (the guest clips of ComboAir1..3).
No take has this move (the fight takes never enter HeroStateMeleeAir), so a take of an air combo on a launched enemy comes first.

**HeroStateMeleeIntoCollision** (0x4f8 bytes, vtable 0x5449758; vf10, vf11, vf13, vf20, vf25, vf30, vf42): not ported. The picker takes it only with a
WAMCollisionFinder record of the target (docs/re/melee-synced.md; the host's finder has no records, wam.cpp `Location`; the heroes' pre-update 0xf07e30 runs
0xfbeac0 on [cache+0x210] just before the picker's update, which I take for the finder's and did not read), so on the host the same presses play the plain ground combo. Needs: the finder's collision search over GTA's world,
the state, the bots' reactions into a wall.

## Row 21: the picker's target, its "lock-on" parts, the buffered press

**What is what [exe].** [cache+0x208] is the WAMGraphAttackPicker itself. Four things carry "lock" in the notes:
- **+0x64, the running move's first target.** Set by the move's start 0xfca200, cleared by its end 0xfc5da0 (port/wam/picker.cpp `PickerStart` / `PickerMoveEnd`,
  the picker's oracle and replay). The target pick 0xfc8320 takes the direction of a press without the stick toward that actor (`AttackPickerView::lockHandle`,
  wam.cpp `TargetPick`). Hosted since the picker was.
- **+0x2f8, the lock-on entry** {move, from, to, time}: the running move's combo window (0xfc5e30), its events in the graph data since TSAG0006. Hosted.
- **+0x78c, the lock entries** (handle, type, kind; count +0x798, at most one): written only by 0xfcacb0, whose two callers 0x7d08c0 and 0x7d1780 are event
  handlers of **SandmanBot** (vtable 0x535a318): the boss forces the hero's next pick. No free-roam writer: the count stays 0, as on the host.
- **+0x5c, the "lock-on component"**: 0xfca050 adds it only when game setting 0x61 is 1 or 2, and its class (ClassInfo 0xb215de0) is
  **AutoMeleeAccessibilityTracker**: the accessibility option that plays combos from one held button (0xfab2f0 reads the X press and runs its own state). Off by
  default, absent in every take ("does not resolve"). `LockComponent` null, `PickerHitStamp` (0xfca1d0, which only forwards to it) empty: right as they are.
- The aim manager's target +0xb9e0 is PENDING row 31's (HostRangedTarget has 0x10481a0); not touched.

**The one missing call: 0xfc6450** (`ClearBuffered(picker, 0.0, now)`, ported with the picker): the buffered press is dropped and its slot marked taken. Callers
[exe]: the aim manager's update 0x104c100 on every frame the aim binding is held and the ability lock is not (`AimManagerUpdate`: `held`), at an aim type's
entry, and HeroStateAimModeIdleLocal's OnEnter 0x13572f0. The host answered all three with nothing.

**Where the aim batch runs [take].** testset/peter_slingshot, the hooks' order within each frame: `bc_update` (0x10573b0, the button cache's update in the heroes'
pre-update 0xf07e30, which calls the picker's 0xfcb280 next) > `idle_tm170` (the state's TM +0x170, the picker's query) > `aimm_upd` (0x104c100) > `hero_update`
(0xf02130), in all 123 frames that have the three. So the drop comes after the hero states have had the frame's press.

**Hosted** (a26416e3d): `HostWam::clearBuffered`; `AimManagerHost::targetTick` (aimmanager.cpp's `TargetTick`), which Ported remembers and applies after the
states' step; `GroundHost::aimTargetTick` for AimModeIdle's OnEnter (at once: it runs inside the states).

**Test [run]** tests/host/lockon_host.cpp (one-hit rule off, so a combo has an enemy to stay on), 14 checks with row 22's:
- a ped 1.6 m ahead and one nearer (1.17 m) at the side: three X without the stick: hits on the first ped at frames 81, 115, 153, none on the nearer one;
- the second press with the stick toward the other ped: it takes the second and the third hit (the third press has no stick: the move's target);
- X at 60 and at 80 (during the first hit): the second hit starts at 97 (the buffered follow-up);
- the same with the aim trigger held: one move, one hit: the buffered press is gone. A press in the frame a state takes it still starts (X at 60 in AimModeIdle).
Mutants in the host: the drop not applied (= main): the aim check fails; the drop applied before the states: fails (no first hit either); the picker's target not
handed to the target pick (`lockHandle = 0`): **passes**: after a synced hit the hero faces his target, so "toward the target" and "along the facing" pick the
same ped in every scenario I could build. That word is covered by wamtarget_oracle, not by a host test.

**For a player.** Combos behaved as MSM2's before and do now: they stay on their enemy, the stick redirects them. New: with LT held a follow-up X pressed early is
not kept; X has to come when the state can take it.

## Row 20: HeroEmoteManager's passive lock and trick-or-melee

**What MSM2 does [exe].** Two component batches of HeroEmoteManager (ClassInfo 0xb220580):
- 0x1090400 -> **0x1092690**(mgr, dt): +0xf6 (passive) = 1, then 0 when the avoid list is empty ([cache+0x2c0] HeroEnvironmentManager +0x184, filled by 0x1095540
  with the entities within 10 m), when the CombatTracker's state is not 1, or when the mover's vf18 0x350ec00 is not 0 (not standing). Then the emote prompt: while
  the lock is held and passive, with emotes configured, the graph tag 0x6341694 at 0x4796a3f6, the character one of two kinds, the state Idle or Run, the weapon
  state HeroWeaponStateIdleReady, TM +0x7d0 bit 6 clear: +0xf4 = 1 and +0xf0 counts the time. Tail call 0x1092950 (the next emotes).
- 0x1090480 -> **0x1090660**(mgr): with the hero's halos ([cache+0x2c8]): an actor of the enemies' halo (+0x1ac) within 10 m (0x347fab0) clears passive; each
  live actor of the melee targets' halo (+0x1b0) within 2 m whose direction from the hero has a dot above 0.3 with the stick (when pushed past .data 0x99c181c,
  0.04) or the facing clears it. Then, when +0xf5 differs from passive: +0xf5 = passive and HeroAbilityLock vf10(3, set 2, time 0) or vf11(3, 2).
Lock 3 is TM +0x7c0 bit 3, which TM +0x170 0x1108b50 tests first: the X press is no melee attack. 0x1091f40 (the manager's own state machine) plays an emote on
that press (HeroButtonCache_Pressed 0x2221b6d3) while the prompt is allowed.

**The takes [take].** testset/peter_ground (the city, civilians): the manager's lock calls (al_add / al_release with a return address inside the manager) against
the hero's states: Jump 4099 -> release 4100; JumpLandIdle 4127 -> add 4127; Jump 4600 -> release 4601; JumpLandIdle 4614 -> add 4614; Jump 4677 -> release
4678; add 4689 (JumpLand 4690); one release / add pair five frames apart inside Run (4384, 4389). The lock is held on the ground and off in the air, and the
calls come after `hero_update` in their frames, i.e. after the states.

**So the row's sentence is wrong in its second half.** The lock never holds in the air; X in a jump is a trick or melee by TM +0x802 bit 3 alone (the tracker's
traversal word +0x76f bit 5 and no enemy of the fight within 50 m, 20 m once set; ported.cpp `tmInput`, the fight by the user's rule). The GTA run the row cites
had split from MSM2 at row 227 and was in a jump off a landing at the press (docs/log/claude-wam.md), where X is melee.

**Port** (835166dad): port/include/msm2/emote_passive.h, port/state/emote_passive.cpp: `PassiveStart` (0x1092690 whole) and `PassiveLock` (0x1090660 whole).
**Oracle** tests/state/emote_passive_oracle.cpp (`state_emote_passive_oracle <rec> <testset> [cases]`, default 1,000,000): both functions in the exe with every
callee a logging stub (the handles' 0x29bd7b0, 0x347fab0, HeroEnemyHalo_Query 0x347f8b0, 0x34711b0, the stick's 0x1136cb0 / 0x1136c70, the lock's vf10 / vf11,
the mover's vf18, the prompt's 0x28cc260, 0x1069890, 0x11377b0, ClassInfo_IsA, 0x36743d0, 0x36743a0, 0x1092950; a fake TEB for the static 0xac3cc60's guard);
the manager's 0x200 bytes and the call logs compared: **1,000,000 cases, 2,000,000 checks, 0 mismatches** (passive after 322,304 / not 677,696; the prompt allowed
11,764 times; lock adds 80,160, releases 169,613; the melee halo's loop run in 269,783 cases, positions with NaN, infinity and missing transforms, the 0.3
edge with the dot exactly at, one ulp below and above it).
**Mutants** (the port changed, 1,000,000 cases each): the direction not normalized the second time: 20 mismatches in 420,514 checks (the run stops at 20); the stick
test `>` for `>=`: 20 in 244,856; combat state 0 counts as out of combat: 20 in 1,612; a dead halo actor counts: 20 in 2,596; the lock called on every update: 20
in 230; the prompt without the weapon state test: 21 in 8,712; the dot test `>=` for `>`: 0 before the edge cases were added to the generator, 20 in 26,570 after.
One survivor: the three components' maximum taken in another order: it only differs when a component is NaN, and then the dot is NaN on both sides.

**Host** (7ad914b72, ported.cpp `emotePassiveFrame`, after the states' step). Its answers:
- the avoid list: the frame's (`avoidFill`: World::crowd within 10 m);
- the combat tracker's state; the mover's mode: the one its GroundState published (+0x45c);
- the enemies' halo: `HostWam::enemyHaloAny`: a living ped with a clear line from the hero within the radius **[ours]**: every GTA ped is an enemy the hero can
  attack (the user's rule), so every ped in view is a halo actor, as in the target picker's world;
- the melee targets' halo: nobody (as the target picker's world answers halo B);
- the emote list: empty. The emotes are not hosted: a locked X does nothing where MSM2 greets the people near.
The lock a mode entry finds held is released with the manager's reset (the HeroAbilityLock outlives entries).

**Test [run]** tests/host/passive_lock_host.cpp, 31 checks. Three presses: X on the ground; X in a standing jump (no traversal word); X held in the jump off a
zip (A again 3 frames before the first jump lands zips ahead; its swing jump has the traversal word).

| the world | X on the ground | X in a jump | X held in the traversal jump |
|---|---|---|---|
| nobody | ground combo, no target | air melee, no target | air trick |
| a ped 5 m ahead in view, no fight | hits him | the air attack on him | **air trick** |
| a ped 5 m away out of view | **nothing** (lock 3; main: the ground combo) | air melee (the lock is off in the air) | air trick |
| the same, 12 m away, or the avoid list empty | ground combo | air melee | air trick |
| the same, in the fight | ground combo | air melee | **melee**, no trick |

Host mutants: the lock not run (= main): fails "out of view: X on the ground starts nothing"; the mover always standing: fails "the lock is off in the air"; the
halo taking peds out of view: fails the same check as the first.

**For a player.** In a jump nothing changes; the table's last column is the user's rule as main had it. On the ground, out of combat, with people within 10 m of
whom none is in view (behind a wall, a fence, a car), X no longer throws a punch at the air: it does nothing.

**Two things the lead should decide before this goes live** (the port is one commit, the host another, so the host can stay out):
1. `GtaWorld::crowd` lists every ped on foot, animals too, while the halo holds people only: next to a bird or a dog with no person in view the hero is passive
   and X is dead. Either the avoid list's count for this word takes people only (one condition in `GtaWorld::crowd`, which Run's steering would feel too), or the
   lock waits for the emotes.
2. Without the emotes the locked X is a dead button. MSM2's own answer is the emote (0x1091f40 and the manager's config list), which is not ported.
Not checked against a take frame by frame: the host's release comes on the frame after the mover leaves the ground, as MSM2's (Jump 4099, release 4100), but no
host run of that pad was compared.

## Row 22: Aim_Horizontal / Aim_Vertical in AimModeIdle

Stale. HeroStateIdle's processor vf28 0x13615e0 (`IdleProcLook`, port/state/idle.cpp, hosted in ground.cpp `ProcEnv::Vf28`) writes both from the look message's
yaw and pitch, and HeroStateAimModeIdle's processor inherits it. [run] lockon_host's last scenario, the aim trigger held from frame 30: at frame 70
Aim_Horizontal 0.5000 / Aim_Vertical 0.5002 (the camera behind the hero); after the camera stick right for 30 frames 0.2456 / 0.4999; after it up for 30 frames
0.2456 / 0.3034. What GTA shows of it (the baked grid of the class) is not something an offline test sees.

## Found on main on the way

1. **The aim manager runs a phase early on the host.** MSM2 updates it after the hero states (above: 123 of 123 frames of testset/peter_slingshot); Ported calls
   `aimManagerFrame` before them, so a state sees a new aim type one frame before MSM2's would (AimModeIdle's entry a frame early; not measured against a take). Not changed: it moves
   an accepted traversal's frames (the slingshot's side by side) and ported.cpp is busy; the new `aimTargetTick_` already applies its part after the states.
2. **A press in the last frames of a jump is lost [run].** X pressed 13 to 1 frames before the landing of a standing jump next to a ped starts nothing, neither in
   the air (the hero is near the ground: no air attack) nor after the landing; X pressed 3 frames after the landing starts the ground hit at once. Not compared
   with a take (the fight takes have presses in falls; the picker's replay is clean, so it may be MSM2's own), but a player will feel it.
3. An X **tap** (4 frames) in a traversal jump does nothing; held 22 frames it is the air trick. Probably MSM2's (the trick is the hold).
4. tests: `PedWorld` had no avoid list and every ped in view and out of the fight; it has the three as options now (`crowded`, `Ped::hidden`, `Ped::fighting`).

## Edits in shared files

- gta/plugin/src/msm2host/wam.h, wam.cpp: `clearBuffered()` and `enemyHaloAny()` added (two declarations, two small functions at `nextMove`); nothing changed.
- gta/plugin/src/msm2host/aimmanager.h, aimmanager.cpp: `AimManagerHost::targetTick`, `Env::TargetTick` calls it; the header's "not hosted" list loses the entry.
- gta/plugin/src/msm2host/ground.h, ground.cpp: `GroundHost::aimTargetTick` (pure), AimModeIdle's `TargetTick` calls it. tests/host/ground_host.cpp and
  melee_land_host.cpp answer it with nothing (no picker there).
- gta/plugin/src/msm2host/ported.cpp: the include; `GroundHostImpl::aimTargetTick`; `AimMgrHostImpl::targetTick` and `aimTargetTick_`; two lines after the
  states' dispatch (the drop, `emotePassiveFrame()`); `emote_` with `emotePassiveFrame`; the reset's three lines. Nothing in the camera frame or the attack tags.
- port/state/CMakeLists.txt, tests/state/CMakeLists.txt, tests/host/CMakeLists.txt: the new files.
- tests/host/ped_world.h: a ped above the floor is in the air; `hidden`, `fighting`, `crowded` with `crowd()`. Defaults as before: webstrike_host and
  webshooter_host print what they printed.

## Tests run (the rebased tree on ed95086f7, clang; mingw not built)

state_emote_passive_oracle (1,000,000 cases, 0 mismatches), lockon_host (14 checks), passive_lock_host (31), air_melee_ped_host (22), and, unchanged: aim_host,
aim_manager_oracle, state_aim_mode_idle_oracle, ground_host, run_host, melee_land_host, melee_range_host, melee_manager_host, enemy_host, takedown_press_host,
finisher_press_host, webstrike_host, webshooter_host, webthrow_host, ranged_target_host, kick_host, swingkick_host, groundexit_host, dodge_host, perch_host,
launch_host, wallcrawl_host, beam_host, air_host: all pass. The plugin files changed (ported.cpp, wam.cpp, aimmanager.cpp, ground.cpp) compile in the clang
host tests; world.cpp is untouched.

## Hand-over

Next, in this order: (1) the lead's two decisions on the passive lock; (2) a take of an air combo on a launched enemy, then the air melee into a target (the
five items of "Row 18"); (3) MeleeIntoCollision with the collision finder; (4) the aim manager's place in the frame, with the slingshot's side by side rerun.
Scratch (data/scratch/claude-combatfix): st.py (a take's hero states), order.py (hooks' order within a frame), lock3.py (the emote manager's lock calls).

## Lead review of round one (claude, 2026-10-13)

Stacked in data/worktrees/claude-phase1 on main 7bf3b82b0 with claude-animdata round three; one build.
- **The passive lock's host (7ad914b72) is taken back out** (one revert commit; `passive_lock_host`, `HostWam::enemyHaloAny` and
  ped_world.h's three additions go with it; pad_run.h's additions stay, lockon_host uses them). Reason: MSM2 holds lock 3 to hand X to the
  emotes when people are near and nobody is to be fought. The emotes are not ported, and by the user's rule every GTA ped is someone to
  attack. Hosted alone, the lock's only effect was a dead X on the ground with people (or a dog: GtaWorld::crowd) within 10 m and out of
  view. The port and `state_emote_passive_oracle` stay; PENDING row 20 says what is and is not on main.
- [run] state_emote_passive_oracle, lockon_host, air_melee_ped_host, aim_host, ground_host, melee_land_host: pass.
- Lead mutants: the drop of the buffered press not done (ported.cpp): lockon_host fails; the port's stick test `>` for `>=`:
  state_emote_passive_oracle fails. Restored, both pass.
- Live: r3-air1-20261013-051737 is this round's AirToGround press too (X in a jump at a ped on the ground at 1.6 m: hit once, dead).
- Open as the hand-over says: the air melee into a ped in the air still throws; HeroStateMeleeIntoCollision; the aim manager's place in
  the frame.

## Round two (2026-10-13): the air melee into a ped in the air (defect A); MeleeIntoCollision not started (defect B)

No game was started. Marks as above. Wall-clock: reading the takes and the disassembly about 15 min, the port and its two oracles about 15 min, the
mutant runs 4 min (31 builds), the host and its test about 20 min.

### What the takes have [take]
dev/camera-4 and dev/camera-6 do **not** contain the move (the lead's later correction says the same). Read with st.py and a per-frame script (X button,
state entries, the solving manager's action): camera-6's `xhold` holds X frames 3785 .. 3814; HeroStateMeleeSynced enters at 3788 (action e93fa9a0) and
3801 (c6738eee, the launcher, 80 frames), AlertedIdle at 3881; the `x@0.3*4` presses come from 3955 on, on the ground (three MeleeSynced entries 30 frames
apart). fight.py sleeps 1.2 s after a step and walks to the nearest enemy before the next. HeroStateMeleeAir is entered in no fight take (camera-4 / -5 / -6,
hitfx-1 .. 7, kill-2: 0); the takes that enter it (peter_air_combo_ref 12, air_combo_ref 16, wam-combo-1 18, combo-cadence-2 2) have no enemy. So
everything below is the exe on the oracle rig and the host offline; **nothing of the move with a target is compared with an MSM2 run.**

**dev/hitaudio-3** (the lead's take of the same morning, `launch@1.2*5`: X held 1.2 s, then four taps) [take]: HeroStateMeleeAir is entered 0 times
again. After each landed launcher the hero stays on the ground: his height is constant (1.21 m at the launchers of frames 4571, 4839, 5127, 5404; 2.72 m
at 6771 and 7042) through the launcher (action c6738eee, HeroStateMeleeSynced) and the taps, which play HeroStateMeleeIntoCollision (4626, action bb8d258e)
or the ground combo's second hit (7036f81a at 5452, 6821, 7107: the action camera-6's ground combo plays second, e93fa9a0 -> 7036f81a -> 0731c88c), or are
cut by a HitReact. The only melee in the air there is HeroStateMeleeTweakSync (the air attack on an enemy on the ground, 4249 .. 4334 and 7133, after the
hero was knocked up himself). So **X after a launcher is not what takes the hero up.** [exe, read in the host's ported checks, melee.cpp] HeroStateMeleeSynced's
CheckTransitions asks TM +0x138 (TransitionJumpToAirTarget, HeroStateJumpToAirTarget 0xb23ab90) when **jump** is pressed and the target's WAMTarget has bit
3 (0xfdd430(target, 8); the hero clip's EnableJumpToAirTargetEvent arms it): the way into the air combo is the jump button during the launcher, then X.
HeroStateJumpToAirTarget is not ported and the host's peds never carry bit 3 (wam.cpp), so on the host the same buttons give a plain jump and then X in
the jump at the ped still in the air: the case below.

### What the state is with a target [exe]
HeroStateMeleeAirLocal (driver 0x488) and HeroStateMeleeAir (processor) keep, with a target, a SyncedAnimManagerGame on the processor (+0x498):
- **OnEnter 0x12444a0**: at most two of the move's targets (+0x60, count +0x68) to +0x3a0, the first to +0x3ac; KeepMomentumWithNoTarget (bit 4) only
  without a first target; with exactly one target its location +0x3b0 (0x2afae80 on its transform, 0x2afa600 with a sub-location), else no sub-location.
  After the jump's enter: the combat camera's 0x103b1a0 and HeroJumpToAirTargetEvent (0x6bfa3f0c) for an IsJumpToAir type, the tracker [cache+0x118]
  (0xf69950 / 0xf698d0 on the first target), two subscriptions (0x29b9ef0: 0x12468c0 on message 0xc26b838, 0x1246890 on 0xba86f28), then a tail jump
  to 0x1246ca0 with force.
- **0x1246ca0(drv, force)**: heading +0x458, facing +0x144 and stick direction +0x150 = the flat direction to the target's location. Also run after every
  HeroStateJumpLocal_Update (0x1246c80, batch 0x1246190) without force: then only while +0x480 bit 3 is clear and (with a manager) the hero is not
  aligned, or (without one) the time in phase has not passed +0x474.
- **vf56 0x1245250** (the frame's travel), three manager branches before the no-target path: bit 2 (a synced damage application): the manager's motion
  0x369f210 scaled toward its rate 0x36a0970 over the 0.134 s after 0.266 s before the hero participant's +0x4c, through 0x12462d0; bits 0 and 3 clear and
  the hero not aligned: the manager's motion limited by MaxAirSnapDistanceXZ / Y of the travel so far (+0x464), through 0x12462d0; bit 0 without bit 3: the
  manager's motion as it is. Then, without bit 2 and with one target, the travel toward the target stops 0.25 m short of it.
- **0x12462d0**: a push of at most 2.5 m/s toward where the hero's **TargetSpaceChecker** (component 0xae97840) entry of the target wants him (manager
  mode 2, 0x36a0f10 false, the entry's +0x10 < 1.5 and |+0x18| < 0.1), then the checker's 0xb59070. Without a checker: the input.
- **vf57 0x1245be0**: with a manager the facing 0x369f210 returns. **vf48 0x1245d30**: its out byte is 1 with a manager.
- **0x1246980(drv, target)** (what both subscriptions call when the hit's answer names this move): the first time [cache+0x228]'s 0x10533b0, the clip's
  HeroAirAssistTimeScaleStartEvent time to the slow motion channel 2 (0x10b9400) and bit 0; for the move's own target the extra velocity +0x180 and both
  speed records are cleared (unless the action's +0x451), a Bot target is locked (0xf272a0).
- The processor: OnEnter 0x1242f30 (ported before, with the manager's creation as an env call); its update 0x12442e0 / batch 0x1243c90 (for a type with
  +0x40 and the user's stance 0x28320e0e: the stance tag on the manager, manager +0xc8c bit 1, +0xbbc 0, processor bit 6; and 0x1244230, the character
  controller's ignores back once aligned); OnExit 0x12439e0 (0x29bd730 on +0x498, 0x1244230, the event 0x791ccfa8, the anim's reset, the melee manager's
  move end, the targets' 0x848ef0, [cache+0x228]'s 0x10537b0).
- **TM +0x140 0x1108130** requests HeroStateJumpOffTarget (0xb2472b0), not HeroStateJumpToAirTarget as round one and melee.cpp's comment say: with
  the jump button, or forced (TM +0x148, port/state/melee_transition.cpp `TmMeleeTarget`, calls it with force 1 once the move's combo window is past and
  the target still resolves), when the target's 0xadf08f0 component takes a DamagePacket of type 0x1e (0x69a3d0). Not ported.

### Ported (port/state/melee_air.cpp, port/include/msm2/state_melee_air.h; air_motion.cpp calls them)
| function | RVA | oracle | cases / checks / mismatches |
|---|---|---|---|
| MeleeAirVf56 (whole, the three manager branches and the target stop added) | 0x1245250 | state_melee_air_oracle | 1,000,000 / 32,000,000 (all functions of the test) / 0 |
| MeleeAirSpace | 0x12462d0 | same | same run |
| MeleeAirVf57 (with a manager) | 0x1245be0 | same | same run |
| MeleeAirVf48 | 0x1245d30 | same | same run |
| MeleeAirFaceTarget | 0x1246ca0 | same | same run |
| MeleeAirOnHit | 0x1246980 | same | same run |
| MeleeAirEnterPre (targets, location) | 0x12444a0 | state_melee_air_enter_oracle | 1,000,000 / 3,000,000 / 0 |
The oracle's counts at 1,000,000 cases: vf56 277,820 synced (6,842 inside the rate ramp), 52,181 snapping (30,333 at a snap limit), 69,308 reached, 216,915
ending on the target's stop; 0x12462d0 243,145 with a checker (40,594 pushed); vf57 556,252 from the manager; 0x1246ca0 437,926 turned; 0x1246980 499,703
first hits; OnEnter 456,060 with one target (227,741 with a sub-location, 68,360 not resolving), 71,732 with two, 358,924 jump-to-air types. The engine
callees are logging stubs (the manager's 0x369f210 / 0x36a0970 / 0x369e370 / 0x36a1040 / 0x36a0f10 / 0x36a0c00, 0x28a8970, 0x378800, 0x29ba760, 0x2afa310,
the checker's 0xb582f0 / 0xb59070, 0x10533b0, 0x3256ed0, 0x10b9400, 0xf272a0; in the enter oracle 0x2afae80 / 0x2afa600, 0x103b1a0, 0x2a3eea0, 0xf69850 /
0xf69950 / 0xf698d0 and 0x1246ca0 itself); Normalize and BasisFromDirection run in the exe. The stub of 0x369f210 checks that the facing going in is the
actor's row 2 and the travel zero.
Read, not ported: 0x36a0f10 (a participant's instance time inside its record's +0x48 .. +0x54; reached only with a TargetSpaceChecker), the two
subscriptions' filters and 0x12468c0's 0xfdc360 for the action 0xabd9f777, the processor's update and OnExit, TM +0x140.

**Mutants** (in the port, each alone, 1,000,000 cases, by a scratch script; mismatches of 32,000,000 or 3,000,000 checks): 31 made, 30 caught.
vf56: ramp start 0.25 for 0.266: 14,059; rate not floored at 0: 43,081; synced motion not through 0x12462d0: 298,513; Y limit not scaling: 32,553; snap
branch with bit 3 set: 172,403; reached branch with bit 3 set: 206,263; stop 0.5 m short: 14,340; stop with bit 2: 242,115; stop with two targets: 60,981;
travel so far not kept: 48,275. 0x12462d0: 2 m/s: 54,487; 0x36a0f10 not asked: 341,443; unordered +0x18 stops: 757; basis along the direction: 53,162;
mark only with an entry: 57,884; aligned hero pushed: 721,722. vf57 heading with a manager: 1,900,220. 0x1246ca0: unaligned hero not forced: 284,578; time
test >=: 173; stick direction kept: 437,926; bit 3 ignored: 648,304. 0x1246980: slow motion only after 0: 2,414; another target stops the speed: 294,465;
vertical record kept: 515,471; bit 0 not set: 499,703. vf48 inverted: 1,000,000. OnEnter: KeepMomentum with a target: 284,994; first target only of one:
71,732; location with two targets: 132,668; sub-location kept without a target: 307,438.
**One survivor, equivalent**: "an unordered XZ snap limit limits" (`!(lim < 0)` for `lim >= 0`): 0 mismatches, because the next test (`total > lim`) is
false for an unordered limit anyway. The port keeps the exe's own test.

### Hosted (gta/plugin/src/msm2host/air.cpp, air.h, ported.cpp)
The processor's manager is MSM2's own (`MeleeManager`, the class the ground melee runs on), created by the ported OnEnter's `SyncedAnimCreate` from its
Prius; the move's start packets go to the target peds' MSM2 reactions (`MeleeGuests::moveStart`); the manager ticks before the state's motion
(`AirDriver::motion`); vf56 / vf57 / vf48 / 0x12462d0 / 0x1246ca0 ask it through `MeleeAirManagerAnswers`; the processor's exit and a next MeleeAir move
end it; `Ported` publishes the synced attack to the enemies (`AirDriver::meleeEnemy`, as `HostMeleeSynced::enemy`) and the guests to the hit pause.
The host's own answers:
- **[ours]** GTA's damage of the start packets is `World::hitPed` when the clip reaches its first AnimImpactEvent (`meleeHitsDue`), as HostMeleeSynced
  does; with the one-hit rule the ped is dead then. The guests' reactions start at that time too (or at the impact manager's NoTargetTime).
- **[ours]** the hit's answer to the state (0x1246980) is given at that same moment for each ped hit (`AirDriver::meleeHit`): MSM2 sends it from the
  target's HitReact; its place in the frame is not known from a take.
- **[ours]** TM +0x140 (the jump off the target) answers no: the move plays on to its own windows. With the one-hit rule the target is dead by the time
  it is asked (checked with the rule off: asked, no exception).
- no TargetSpaceChecker on the host hero (as the swing kick's): 0x12462d0 returns its input; the slow motion channel 2, [cache+0x228]'s calls, the Bot
  lock, the combat camera's 0x103b1a0, HeroJumpToAirTargetEvent, the tracker's 0xf69950, the processor's update (stance 0x28320e0e) and the rest of its
  exit are not hosted. The Prius' +0x28 is 1 unless the enter clears it and +0x38 is 1 (the class defaults the ground melee's descriptor uses).
- a target that is no ped, a sub-location, a HeroStateType that leaves tags off the manager, a finisher move in the air: still throw (named).

**Test [run]** tests/host/air_melee_ped_host.cpp, 47 checks (22 before): the hero jumps (A at 30), X at 50, 2 m up.
- a ped held 2 m or 3 m up, 2.5 m ahead: one move, HeroStateMeleeAir with the ped as its target; the hero flies to it (at the hit, frame 74: 1.03 m from it
  flat, 0.33 m in height); the ped is hit once in that state; fall at 110, landing, Idle. No exception.
- the same with the one-hit rule off: hit at frame 72, 0.50 m flat, 0.04 m in height; the ped lives; no exception.
- two peds 2 m up side by side, X at 50 and at 96: a second HeroStateMeleeAir at 110 on the other ped, hit at 125: each ped hit once. X at 85 instead:
  one move (the press is not kept; printed only).
What the run shows and no take confirms: after the hit the manager's anchor goes (1, 2) -> (1, 1) -> (0, 0) (its solve's own fallback, as in the
finisher takes) and the hero travels back 1.3 m over 0.45 s to near where the move began while the dead ped flies off; with a living enemy in MSM2 the pair
stays together. Whether MSM2's hero does the same after a hit that kills is the first thing to read in the new take.
**Host mutants** (each alone, the test rebuilt): the start packets' damage never due: fails (5 checks); the motion without the manager: fails (4); the
manager not ticked: fails (4). **Three survive**: the guests not told the move started (the rig sees World::hitPed, not the ped's MSM2 reaction); the hit
not handed to the state (with a synced damage application vf56 takes the same branch with or without bit 0); the old manager not ended before the next
move (`MeleeManager::create` ends it itself; the explicit end is for a next move without a target, which no scenario has).

### Not done
- **B, HeroStateMeleeIntoCollision: not started.** What round one wrote stands (the picker takes it only with a WAMCollisionFinder record; vtable
  0x5449758; entries in dev/hitfx-1 / -2 / -3 / -5 and camera-4: 33, 17, 23, 121, 6).
- TM +0x140 / HeroStateJumpOffTarget; the processor's update and the unhosted half of its exit; 0x36a0f10; the TargetSpaceChecker.
- A replay: re/specs/enemyreact/air_melee_target.spec (committed) hooks the driver's OnEnter, vf56, vf57, 0x12462d0, 0x1246ca0, 0x1246980, the processor's
  OnEnter / update / exit, the manager's motion as the driver asks it, 0x36a1040 and TM +0x140, for a take with an air combo that lands.
- Not run in a game.

### Shared files touched in round two
gta/plugin/src/msm2host/air.cpp, air.h (the MeleeAir parts; `AirHooks::meleeGuests`), ported.cpp (four places: `setGuests`, `o.enemy`, `airMotion`'s
hit hand-over, `meleeGuests()`); port/state/air_motion.cpp (three call sites); tests/host/CMakeLists.txt (air_host and airdive_host link
melee_manager.cpp and syncanim_host.cpp), tests/host/dodge_binding.cpp (the new hook). enemy.cpp and webshooter.cpp: not touched.

### The live check (not run: the lead's)
gta/harness/combat_check.py has two new options for it, **written and syntax-checked only, never run**: `--launch S` (X held S seconds before everything
else) and `--launch-wait S` (0.2). The move needs a living ped in the air while the hero is in a jump, so `--survive`:
`combat_check.py --peds 1 --survive --launch 0.9 --jump 0.3 --presses 2 --gap 0.75 --tail 4`. To see: the launcher (`melee_synced`), `jump`, then
`melee_air` with the ped as target and the ped hit in it, no fatal and no hand-back. If the hero states show `swing_kick` instead, the ped was less than
1 m up at the press (the launcher's reaction did not lift it or it had come down): raise `--launch-wait` or lower `--jump`. With the one-hit rule (no
`--survive`) the launcher kills the ped and X in the jump is the air melee without a target, as before.

## Lead review of round two (claude, 2026-10-13)

Cherry-picked on main 88bb800a6 in data/worktrees/claude-phase1; whole tree built.
- [run] air_melee_ped_host (47 checks), state_melee_air_oracle, state_melee_air_enter_oracle, lockon_host, melee_manager_host, enemy_host,
  swingkick_host, kick_host, airmelee_host, dodge_host, launch_host, webshooter_host, hit_audio_host and two more: 15 of 15 pass.
- Lead mutant: vf56's stop at the target 0.26 m for 0.25 m: state_melee_air_oracle fails (the enter oracle and the host test do not
  see it). Restored.
- Live (GTA, plaza): c2-launch-20261013-060813 `--peds 1 --survive --launch 0.9 --jump 0.3 --presses 2 --gap 0.75 --tail 4` (the new
  `--launch` works as written): idle, melee_synced 72 (the launcher: the ped goes up out of the frame), jump 26, **melee_air 53** with the
  ped in the air in front of him, swing_kick 84 onto the ped on the ground, idle. No fatal line, no hand-back. In an 8-a-second strip the
  hero and the ped meet in the air and part again; the ped sits on the ground at the end (`--survive`).
- What this is and is not: the X press in a jump at a ped in the air no longer throws. It is NOT MSM2's follow-up after a launcher:
  the takes (hitaudio-3) show the hero staying on the ground after X taps, and the real way up is HeroStateJumpToAirTarget (A while the
  launched target has WAMTarget bit 3), not ported. No take has HeroStateMeleeAir with a target, so nothing here is compared with MSM2.
- Next (fresh worker): HeroStateMeleeIntoCollision (B), then HeroStateJumpToAirTarget with a take (launcher held, A, then X).

## Round three (2026-10-13): the WAMCollisionFinder ported and hosted behind a switch; HeroStateMeleeIntoCollision's own virtuals ported, the state not hosted; HeroStateJumpToAirTarget: takes and what they show, not ported

No game was started by the worker (the lead recorded three takes). Marks: [exe] read in the disassembly, [run] run here, [take] read in a take, [inferred].
Wall-clock: the finder's disassembly about 25 min, its port and oracle 15 min, the mutant runs 12 min (35 builds of 1,000,000 cases), the host and its test 15 min.

### A1. The WAMCollisionFinder (ClassInfo 0xb216340, 0xde0 bytes, the picker's +0x50 component) [exe]
What feeds the picker's query +0x18 .. +0x7f. Layouts in `port/include/msm2/wam_collision_finder.h`. Per target the picker asks for (0xfbec00, flags 3) the
finder keeps a record (8 of 0x1b0 bytes) and runs two passes, each split over two frames:
- **the batch update 0xfbe400** (the component's, ClassInfo +0x20) issues: BehindTarget 0xfbfc60 for bit 0, ClearSpaceAroundTarget 0xfc0410 for bit 1, for
  every record whose target resolves; asked bits (+4) move to issued (+8).
- **0xfbeac0**, called by the hero's early update 0xf07e30 right after TM_UpdateInput, reads: a record with nothing asked and nothing issued is freed; else its
  result is reset (+0xa0, +0xa4, +0xa8, +0x104 to 0, +0x190 / +0x194 to -1) and the issued passes are read (0xfbed60, 0xfbf8a0).
- **BehindTarget's issue 0xfbfc60**: range +0x9c = HeroMeleeConfig.MaxWallCollisionRange (the install: 1.5 m; or the asker's +0x1a4) plus the target's body
  radius (component 0xc1e93c0's [+0x48] +0x70); direction = hero to target (the hero's own record: his forward; or the asker's +0x198), made level against the
  target's up (its mover's +0x1cc when +0x6dc > 0, else the basis' up), pitch limited to 45 deg; five directions fanned over +- MaxWallCollisionAngle (78 deg)
  in steps of half of it; per direction four sphere sweeps of radius 0.2 from a request that excludes the target (preset 1, mask | 0x80): at 1 m above the
  target's position along the direction, at 1.5 m, straight down 2 m at the range's end (from 1 m above), and back from 1 m beyond the range to the target.
- **BehindTarget's read 0xfbed60**: per direction a location type: 1 (wall) when the 1 m and the 1.5 m sweeps both hit, not more than 0.35 m apart in
  depth as far as "hit at the start" goes; 3 (low obstacle) when only the 1 m sweep hits, 0.8 m or more above the target's position; 2 (drop) when only the
  sweep back hits (nothing ahead, no ground at the range's end); the hit's flat normal has to face back within the fan's half angle and (types 1, 3) the hit to
  lie within MaxWallAngleFromAttackDirection (50 deg) of the centre direction, both unless the asker's bit 3. The best direction by
  ((1 - distance ramp over 0.5 m .. range) + angle ramp) / 2 wins; its position and normal are stored in the frame of what the target stands on
  (0x35135e0(mover): that object's transform at +0xac and handle at +0xa4), with the hit body's handle and material.
- ClearSpaceAroundTarget (0xfc0410 / 0xfbf8a0 / 0xfbfb80; writes +0x108 .. +0x197): **read only as far as its outputs, not ported**.

**Ported** (port/wam/collision_finder.cpp) [run]: `wam_collision_finder_oracle` runs the four functions of the exe next to the port on identical finder images,
with the handle / component lookups, the CollRequest calls, Coll_IssueSweep, Coll_GetResult and the hit accessors as logging stubs and the engine's math in the
exe: **1,000,000 cases, 4,000,000 checks, 0 mismatches** (reads: type 0 372,332, wall 189,609, drop 202,465, low 135,549, target gone 100,045, standing on an
object 287,670; issues: 119,958 for the hero's own record; frames: 3,240,898 records read, 2,076,585 issued, 2,723,186 freed).
| function | RVA |
|---|---|
| BehindTargetIssue | 0xfbfc60 |
| BehindTargetRead | 0xfbed60 |
| CollisionFinderRead | 0xfbeac0 |
| CollisionFinderIssue (one finder of the batch) | 0xfbe400 |
**Mutants** (in the port, each alone, 1,000,000 cases, mismatches of 4,000,000 checks): 35 made, 35 caught. Issue: mover up taken at 0: 76,794; range not
from the record: 592,289; body radius not added: 1,164,855; hero forward not scaled: 25,200; asker's direction ignored: 592,253; always the mover's up:
487,891; pitch limit 60 deg: 210,516; fan step a third: 1,721,043; second sweep at 1.4 m: 1,817,758; drop sweep from 0.5 m: 1,787,752; back sweep from the
range: 1,779,408; radius 0.25: 1,827,575. Read: angle limits with bit 3: 145,187; a hit at the start counts as away: 661,018; drop with the 1.5 m sweep
hitting: 648,655; drop with ground ahead: 648,044; low obstacle from 0.7 m: 182,589; wall with sweeps 0.5 m apart: 93,644; wall position always the upper
sweep's: 25,719; normal not flattened: 720,142; facing test dropped: 517,542; low obstacle without the attack angle: 189,797; wall without it: 262,973; score
without the distance: 100,013; without the angle: 81,889; distance ramp from 0: 22,702; ties take the later direction: 213,737; position not in the ground's
frame: 605,988; ground handle not written: 700,487; material default 0: 1,115,899; ramp middle value 0: 98. Frame: record kept when nothing asked: 856,763;
result not reset: 998,997; a gone target still issues: the oracle aborts (the exe never calls the issue then); component flags not tested: 112,285.
**Replay** [run]: `wam_collision_finder_replay` on the lead's dev/intocollision-1 (fight:60 with `re/specs/enemyreact/melee_into_collision.spec` and
fight_min.spec, 60 fps, 4165 frames): every call of the read 0xfbed60 with the answers the original took inside it, in its order (the target's position,
Coll_GetResult and the first hits' fraction, position, normal, body, material, 0x35135e0): **786 reads, 786 records compared after the call (0x1b0 bytes
each), 0 mismatches** (type 0 477, wall 137, low obstacle 172, drop 0; no target stood on an object). What the take corrected: **Coll_GetResult takes the
result and leaves the handle 0xffff** (all 20 handles of a record after every read): `CollisionFinderEngine::CollResult` says so and the oracle's stub, the
replay and the host do it. Also from the take: the range the issue adds to MaxWallCollisionRange is **0.45 m in all 786 issues** (the hunters' body radius);
the frame's read comes before the frame's issue (frame 3294 and on). Not replayed: the issue (the target's mover and the hero's transform are not hooked).
The take has **no HeroStateMeleeIntoCollision entry** (27 MeleeSynced): the state's hooks of the spec recorded nothing, a replay of the state's virtuals
needs another take (fights close to walls: the jumptoair takes had 5, 6 and 2 entries).

### A2. The finder on the host [run]
`HostWam::finderRead` (before the picker's update) and `finderIssue` (after it) over the port, in `HostWam::update`; `HostWam::FinderEngine` answers.
**It is off in the plugin**: `Traversal::setCollisionFinder(false)` is the default and nothing in the plugin turns it on, because with records the picker takes
WAMHeroStateType_IntoCollision moves and TM +0x168 asks for HeroStateMeleeIntoCollision, which the host does not have (it throws). Turn it on in
gta/plugin when the state is hosted. The host's answers:
- **[ours]** a sweep is answered when it is issued, by `World::sweep` (the map and whatever else the World's sweeps hit; never a ped), and read by the next
  frame's read; a hit's fraction is its distance over the sweep's length; a hit body has no MSM2 handle (+0xa8 0).
- **[ours]** a ped stands on nothing that moves (0x35135e0 answers none: the result is in world space), the ground under it is level (its mover image's
  +0x1cc = (0, 1, 0)), its body radius is 0.45 m (webshooter.cpp's kBodyRadius; [take] what MSM2 adds for its hunters in all 786 issues of dev/intocollision-1).
- the issue runs after the read in the same frame ([take] dev/intocollision-1); that it follows the picker's update is **[inferred]** (the picker's update
  is not in that take).
- ClearSpaceAroundTarget is not hosted: +0x190 / +0x194 keep the read's -1 (with the finder off they are 0, as before).
**Test** tests/host/into_collision_host.cpp, 8 checks: a ped 1.6 m ahead; no wall, finder on: the ground combo's hit (HeroStateMeleeSynced); a wall 1 m behind
the ped, finder off: the same; the wall, finder on: "TM +0x168 requested HeroStateMeleeIntoCollision" at the press's frame (63): the picker took an
IntoCollision move at the first press; the wall 1.8 m behind: the same (inside 1.5 + 0.45); 2.2 m behind: the ground combo.
**Host mutants** (each alone): the read not run, the issue not run, a sweep never hits, the hit's normal turned round, no ped radius (the 1.8 m case), the jobs
dropped before the read: each fails the test (2 checks). **One survives**: every fraction 0 (in the rig both sweeps hit a flat wall at the same depth).
[run] lockon_host, air_melee_ped_host, takedown_press_host, melee_land_host, ground_host, aim_host pass with the finder compiled in and off.

### A3. HeroStateMeleeIntoCollision (ClassInfo 0xb23b2c0, 0x4f8 bytes, vtable 0x5449758; driver 0xb23b3c0, 0x1a0, vtable 0x54498d8) [exe]; its own virtuals ported, NOT HOSTED
HeroStateMeleeBase (0x458) with its own +0x458 .. +0x4f7. Against the base it overrides vf11, vf13, vf20, vf25, vf30, vf42 and has its own batch update;
vf10, vf21, vf26, vf32, vf38, vf40, vf41 are the **base's** (HeroStateMeleeSynced overrides all of those: port/state/melee_synced.cpp has the base's vf21
apart, the base's vf25 / vf26 / vf32 inside Synced's). The driver is HeroStateMeleeBaseLocal with vf11 0x124da20 (the base's vf11 0x1249bb0, then its own vf20
0x124a6f0 when the class is exactly 0xb23b3c0), as Synced's.
- **vf11 0x124c280(state, data)**: from the 0x67-byte MeleeIntoCollisionData (the query's record): +0x45c location type, +0x460 the ground's handle, +0x464
  the body's, +0x4d0 the point and +0x4dc the normal in the ground's frame, +0x4e8 = -normal, +0x48c the material; +0x490 = the ground's transform (identity
  without); 0x124d6a0; the base's vf11 0x1247170; 0xfbbbc0([cache +0x1f0], {type, ground, body, point, normal, material}) (the WAM user's +0x68 .. +0x8f);
  vf29 0x1248060 when the class is exactly 0xb23b2c0; 0xfc2a60: the hero's WAMComboTagHelperWallThrash component (0xb216820) replaced by a new one.
- **0x124d6a0**: +0x468 the point, +0x474 the normal, +0x480 the direction in the world (the three of +0x4d0 / +0x4dc / +0x4e8 through +0x490).
- **vf25 0x124c4c0**: the base's vf25 0x1247bd0; an old SyncedAnimManagerGame removed; the direction +0x480 = the flat hero-to-target direction (the move's
  heading +0x144 without a target) turned toward -normal by at most 10 deg (QuatFromTo, the angle clamped to +- 0.1745), made flat; reversed when the move's
  clip (0x28ce180(graph, +0x150, 1) -> 0x28b6720 -> 0x28d79e0) gives a positive value at its +0x3c; the anchor = BasisFromDirectionPos((point.x, the target's
  (else the hero's) y, point.z), direction, up); a manager from a prius with anim class [move +0x98] +0x14, +0x20 = 1, +0x24 = 4, mode +0x2c 1 with a synced
  damage application else 7, +0x30 = a target resolves, +0x50 = 1, the target as its guest (0x369cf80(prius, target, [move +0x98] +0x24, sub-location));
  0x16ed1a0, 0xfb9900(user, manager, 0, 0); **the anchor written to the manager's +0xc08 (0x40 bytes)**; the start 0x369cc80; then +0x4d0 / +0x4dc / +0x4e8
  again from the world values through the ground's inverse.
- **the batch update 0x124d140 / 0x124d8e0**: the base's batch (0x29ba030(state, 0xb23b2c0, 2)), the ground's transform again, 0x124d6a0, and the manager's
  +0xc08 rebuilt by BasisFromDirectionPos from its own position and +0x480: the anchor follows what the target stood on.
- **vf30 0x124cc00**: with a manager its motion 0x369f210 and the flag 1; without: the graph's root motion (anim +0x538 ..) turned by
  BasisFromDirectionY(the hero's scaled up row, +0x480), the facing by 0x3129720(the hero's forward row, the root rotation).
- vf13 0x124c480 / vf20 0x124c4a0: the base's, then the manager's handle released; vf42 0x124cfb0: the base's, then 0x36a10e0(manager, target) per target.
**Ported** (port/state/melee_into_collision.cpp, msm2/state_melee_into_collision.h; the base's virtuals and the engine are calls of
`MeleeIntoCollisionEngine`) [run]: `state_melee_into_collision_oracle` runs the exe's functions next to the port on identical 0x4f8-byte processor images
and manager images, the base's functions (0x1247170, 0x1247bd0, 0x29ba030, 0x12474f0, 0x1247640, 0x1248a60, vf9 / vf29 through a fake vtable) and the engine's
(handles, the clip's sample, the prius, the component's add and start, the manager's motion, the user's place) as logging stubs, the math in the exe:
**1,000,000 cases, 6,000,000 checks, 0 mismatches** (vf11: 382,897 with a ground object's transform; vf25: 150,313 without a target, 372,455 turns limited
to 10 deg, 365,480 reversed by the clip; update: 750,348 anchors rebuilt; vf30: 249,652 from the root motion).
| function | RVA |
|---|---|
| MeleeIntoCollisionWorld | 0x124d6a0 |
| MeleeIntoCollisionEnter (vf11) | 0x124c280 |
| MeleeIntoCollisionVf25 | 0x124c4c0 |
| MeleeIntoCollisionUpdate (the batch 0x124d140 inlines it) | 0x124d8e0 |
| MeleeIntoCollisionVf30 | 0x124cc00 |
| MeleeIntoCollisionExit / Vf20 / Vf42 | 0x124c480 / 0x124c4a0 / 0x124cfb0 |
**Mutants** (in the port, each alone, 1,000,000 cases, mismatches of 6,000,000 checks): 32 made, 32 caught. 0x124d6a0: point without the translation:
1,214,131; normal with it: 1,221,143; direction's z from row 1: 1,942,656. vf11: direction not minus the normal: 1,000,000; ground transform not reset:
308,594; world values not made: 1,000,000; vf29 for any class: 200,459; the place without the material: 999,948. vf25: the height kept: 922,224; the heading
with a target: 849,687; turn limit 20 deg: 616,432; no turn limit: 871,574; direction not flattened: 269,207; reversed at 0 travel: 105,390; never reversed:
365,480; anchor at the point's own height: 999,971; anchor height the hero's: 849,687; mode 7 always: 499,812; local point not rewritten: 999,754; local
direction from the normal: 967,649. Update: ground transform not refreshed: 415,893; a transformless ground keeps the old: 33,708; anchor not rebuilt:
579,063; anchor moved to the point: 750,344. vf30: flag not set with a manager: 750,348; up row not scaled: 46,918; facing by the rotation: 234,616; root
motion not turned: 249,652; basis from the forward row: 244,243. vf42: targets released without a manager: 166,333; only the first target: 250,864. vf20:
manager not released: 1,000,000.
**Not covered**: the whole state through the real vtable (the base's vf10 / vf21 / vf26 / vf32 / vf40 / vf41 with this class's vf25 / vf30 inside the
base's vf29 and batch A): tests/state/melee_synced_oracle.cpp does that for HeroStateMeleeSynced with vtable 0x54499f0 and is the harness to run with
0x5449758 once melee_synced.cpp's base is split out. No replay (no take hooks these; the spec above does).

So it is a synced melee whose anchor is pinned to the wall point instead of solved between the two: the target's side is the manager's guest (the move's
guest clip), as in HeroStateMeleeSynced. **What hosting still needs**: (1) the base split out of melee_synced.cpp's Vf25 / Vf26 / Vf32 (and its vf10 / vf40 / vf41) so that a second class
runs on it (Synced's +0x458 .. +0x46f are this state's manager handle, type and handles), checked by melee_synced_oracle on vtable 0x5449758; (2) the host's
MeleeManager taking a pinned anchor at its +0xc08 and the prius' +0x20 = 1 / +0x24 = 4 (tests/syncanim/init_replay.cpp already notes that this state "sets
the anchor itself"); (3) HostMeleeSynced's engine answering `MeleeIntoCollisionEngine` (its calls are named after MeleeSyncedEngine's where they are the same); (4) the guests' reactions through
MeleeGuests::moveStart as the ground melee's (enemy.cpp untouched so far); then `setCollisionFinder(true)` in the plugin.
[take] MSM2 enters the state 5 times in dev/jumptoair-1, 6 in -2, 2 in -3 (besides the lead's counts for the hitfx / camera / hitaudio takes).

### B. HeroStateJumpToAirTarget: takes and facts, NOT PORTED
`harness/fight.py` has the step **`airlaunch@S/D*N`** (X held S s; A tapped D s into the hold and every 0.2 s until the hero is 0.6 m up or 1.6 s passed;
then N-1 taps of X). `re/specs/enemyreact/jump_to_air_target.spec` hooks every function of the two classes, TM +0x138 and the WAMTarget's runtime flags.
[take] (the lead's dev/jumptoair-1 / -2 / -3, read with `harness/take_calls.py`):
- **HeroStateJumpToAirTarget is entered three times**: jumptoair-1 frames 5901 and 9820, jumptoair-3 frame 5748, each with TM +0x138 0x1107fd0 that frame.
  Before each the target's WAMTarget runtime flags +0x10c get **bit 3** (0xfdd410(component, 8)) at 5879, 9790 and 5694: 22, 30 and 54 frames earlier.
  jumptoair-2 has none: bit 3 is never set there (no launcher lifted an enemy; the hero was hit 31 times).
- jumptoair-1 5901: the state lasts 26 frames, HeroStateFall 2 frames (5927), then on the X taps HeroStateMeleeAir with a target at 5929, 5955 and 5983,
  each with its hit (0x1246980 at 5944, 5970, 5998): **the three-hit air combo round two hosted, here with MSM2's inputs** (the hooks of
  air_melee_target.spec are in the take: the replay of port/state/melee_air.cpp's manager branches is now possible; not written). After 9820: MeleeAir 9890,
  hit 9907. jumptoair-3's entry is followed by Fall, no air hit. HeroStateJumpOffTarget is entered twice in jumptoair-1 and once in -3.
- per frame of the state: the processor's 0x1241d10, the driver's batch 0x1241ed0 -> 0x1242560 -> 0x1242c70; at entry the processor's 0x12418d0 and the
  driver's 0x1242c70; at exit 0x1241cd0 and 0x1241e90. TM +0x140 0x1108130 is asked every frame of this state and of MeleeAir.
[exe] sizes: the processor 0x118 bytes (ClassInfo 0xb23ab90), the driver 0x1a8 (0xb23ac90, batch 0x1241ed0). 0x1242c70 travels toward the target +0x144:
its position, or its 0xae3caf0 component's +0x6c while that one's +0x5c is set and the target has bit 3. **Bit 3 is set by BotStateKnockUp's vf2 0x8484f0**
(vtable 0x5303538; 0xfdd430(actor, bits) tests +0x108 | +0x10c). The other callers of 0xfdd410 set 0x40 (0x843cf0, 0x888980), 4 and 2 (0x86a100), 0x20
(0x898f10), 0x1000000 (0x878390). On the host a ped's WAMTarget flags come from `WorldPed::botFlags` (World::pedBotState, PedTargetFlags): bit 3 belongs
there while the ped's MSM2 reaction is the launcher's knock-up; where it is cleared again is not read.

### X on the ground after a launcher that lifted (the lead's live y22-lift sessions: melee_air straight from the ground)
[run, the session's log] the pick's path ends 229 HeroLocationType -> 29 TargetLocationType -> 113 Action: node 113 of wam_peter.twam is the action
**GroundToAir**, HeroStateType WAMHeroStateType_Air (hero on the Ground slot, target on the Air slot). So the move is one MSM2's graph authors. The target's
slot is the ported node 0xfd89b0's reading of its WAMTarget flags: Air = bit 11 (0x800) without 0x3000; the launched bit 3 is not read there (it only gates TM
+0x138). The host's PedTargetFlags gives 0x800 for a ped in the air and drops 0x1000 above 1 m (the 1 m is ours). [take] MSM2 sets the same on a launched
bot: dev/jumptoair-1's bot has +0x108 = 0x243000 when bit 3 is set (5879, on the ground), 0x240800 at 5944 .. 6002 (up), 0x243000 at 6081. **Not seen in a
take**: an X press on the ground during those frames (X was held and A took the jump). The lead's dev/groundtoair-1 (twelve `launch@0.6*3`) does not show
it either: its one HeroStateMeleeAir (4691, hit 4706) comes after the hero's own HeroStateAirHitReact at 4671, his height 1.21 -> 3.24 m by 4691: he was in
the air himself. The host's behaviour stays as the graph authors it.

### Not done
- A: the state on the base (the split above), its hosting, the bots' side; ClearSpaceAroundTarget; a replay of the finder's issue and of the state's virtuals (a take with entries).
- B: everything but the takes, the spec and the facts above. HeroStateJumpOffTarget: not looked at.
- Not run in a game (nothing of this round changes the plugin's behaviour: the finder is off).

### Hand-over
Branch claude-combatfix, worktree clean, scratch cleared (the take reader the lead used is `harness/take_calls.py`). Next, in this order: (1) the base of
melee_synced.cpp split out and checked by melee_synced_oracle on vtable 0x5449758 with port/state/melee_into_collision.cpp's functions in the class's
slots; (2) the pinned anchor in the host's MeleeManager and the state on HostMeleeSynced's engine; a take with entries for the state's replay
(`melee_into_collision.spec`: fights hard against walls); (3) `setCollisionFinder(true)` in the plugin and the live check; (4) B from dev/jumptoair-1 / -3:
the port of the two small classes (0x1241840 .. 0x1242c70), bit 3 from the peds' knock-up reaction through `WorldPed::botFlags`, TM +0x138 hosted.

### Shared files touched in round three
gta/plugin/src/msm2host/wam.cpp, wam.h (the finder: `FinderEngine`, `finderRead`, `finderIssue`, `finderLocation`, `setFinderWorld`; `update()` two calls;
`reset()` the finder's size and active flag; `frame()` the peds' mover +0x1cc; nothing in `impactSound`), ported.cpp (three lines: `setCollisionFinder`, its
member, `setFinderWorld` before `wam_->frame`; nothing in `animAdvance`), traversal.h (`Traversal::setCollisionFinder`, a default no-op),
tests/host/pad_run.h (`PadScript::collisionFinder`), tests/host/CMakeLists.txt, tests/wam/CMakeLists.txt, port/wam/CMakeLists.txt, harness/fight.py (the
step). enemy.cpp, webshooter.cpp, the camera's files: not touched.

## Lead review of round three (claude, 2026-10-13)

Cherry-picked on main 60312cf02 in data/worktrees/claude-phase1; whole tree built; the plugin's cross build passes (gta.sh reload).
- [run] wam_collision_finder_oracle, wam_collision_finder_replay, state_melee_into_collision_oracle, into_collision_host, lockon_host,
  air_melee_ped_host, webthrow_host, enemy_host, hit_audio_host, wam_picker_replay and eleven neighbours: 21 of 21 exact names pass.
- Lead mutants: the state's 10 degree clamp one bit larger (0x3e32b8c3): state_melee_into_collision_oracle fails; the finder's sweep
  height 1.4 m for 1.5 m: wam_collision_finder_oracle fails (into_collision_host passes with both). Restored.
- The switch: nothing in the plugin calls `setCollisionFinder(true)`; `collisionFinder_` is false by default.
- Live (GTA, plaza), no fatal line and no "IntoCollision" in ctl_out: c3-two-20261013-070709 (dead at 0.86 and 1.85 s);
  c3-launch-20261013-070723 (launcher, jump, melee_air 55, swing_kick, as c2-launch); c3-wall-20261013-070654 (the worker's line
  `--presses 3 --gap 0.4 --button X --dist 8.6 --heading 100`): melee_synced 148 frames and the ped ALIVE, and main gives exactly the
  same (main-wall-20261013-070905): at 8.6 m the presses do not reach the ped. So that line is no wall test; a line with the ped in
  reach and the wall behind him is still to be written when the state is hosted.
- The takes: dev/intocollision-1 (fight:60 in the open) has no MeleeIntoCollision entry; dev/intocollision-2 (jumptoair-2's plan with
  melee_into_collision.spec) is being recorded for the state's replay.
- Next (fresh worker): the base split out of melee_synced.cpp, the state hosted on the manager with the pinned anchor, the bots'
  side, the switch on with a live line; then HeroStateJumpToAirTarget and what sets WAMTarget bit 3 (BotStateKnockUp vf2 0x8484f0).

## Round four (2026-10-13): HeroStateMeleeIntoCollision hosted, the finder ON in the plugin; the bot's wall flop is a stand-in; HeroStateJumpToAirTarget NOT started

No game was started. Marks: [exe] read in the disassembly, [run] run here, [take] read in a take, [inferred]. Rebased twice (afd76f6d8, then b8e2ce848: the guest's join
of claude-yankport round twenty-three; one conflict in melee_manager.cpp, both lines kept). Wall-clock: the base split and its oracle about 25 min, the 20 oracle
mutants 9 min, the host 20 min, the host mutants 2 x 10 min, the replay 15 min.

### 1. HeroStateMeleeBase split out (port/state/melee_synced.cpp, msm2/state_melee_synced.h) [exe, run]
`MeleeBase` (0x458 bytes) is its own struct, `MeleeSynced` derives from it. The base's own virtuals are functions of their own: `MeleeBaseReset` (vf10 0x1247060),
`MeleeBaseEnter` (vf11 0x1247170), `MeleeBaseVf21` (0x1247760), `MeleeBaseVf25` (0x1247bd0), `MeleeBaseVf26` (0x1247cd0), `MeleeBaseVf29` (0x1248060), `MeleeBaseVf32`
(0x1248200), `MeleeBaseFrameA` / `B` / `C`, `MeleeBaseExit` (vf13 0x12474f0), `MeleeBaseUnlock` (vf36), `MeleeBaseGravityOff` / `On` (vf40 0x1248940 / vf41 0x12489d0).
The slots a subclass overrides and the base calls through the vtable are `MeleeBaseSlots` (vf21, vf25, vf26, vf30, vf32, vf42). HeroStateMeleeSynced's functions keep
their names and are the base's plus its own tails. Read for it: vtables 0x5449480 (base) / 0x54499f0 (Synced) / 0x5449758 (IntoCollision) slot by slot: IntoCollision
overrides vf11, vf13, vf20, vf25, vf30, vf42; its vf10 0x124c270 is a jump to the base's; the base's vf30 0x1248120 and vf38 0x12488a0 are empty. The classes'
batches (ClassInfo +0x00 / +0x10 / +0x18 = phases 0 / 2 / 3): base 0x1248ab0 (0x1249490, "A") / 0x1248cd0 (vf35, "C") / 0x1248b20 ("B"); IntoCollision 0x124d060
(0x1249490) / 0x124d140 (its update) / 0x124d0d0 (0x12497f0). **0x29ba030(state, class, n, dt) runs the parent class's batch n** ([class +0x80] is the parent):
the update's "base batch" is the base's batch 2, vf35 (the heading adjust). The drivers' vtables (0x5449df8 Synced, 0x54498d8 IntoCollision) differ only in the
class's own slots and vf18 (character kind 4): CheckTransitions 0x1249e80 and vf25 / vf26 / vf27 are the same code.
`MeleeIntoCollisionOnBase` (msm2/state_melee_into_collision.h) is the whole state: the base's calls of `MeleeIntoCollisionEngine` answered by the ported base, this
class's vf25 / vf30 / vf42 in the base's slots.
- [run] `state_melee_synced_oracle` (HeroStateMeleeSynced, unchanged harness): **1,000,000 cases, 8,000,000 checks, 0 mismatches** (7,000,000 before the manager's
  bytes were added to the comparison).
- [run] `state_melee_into_collision_base_oracle` (the same harness with the argument `into`): the exe's HeroStateMeleeIntoCollision through its real vtable
  0x5449758 (vf10 0x124c270, vf11 0x124c280 with the base's vf11 and vf29 inside, the batches 0x1249490 and 0x12497f0, the update 0x124d8e0 with the base's batch 2
  run through the ClassInfo's parent word, vf13 0x124c480, vf40, vf41, vf42 0x124cfb0, vf29 0x1248060) next to `MeleeIntoCollisionOnBase`, the engine's callees as
  the harness' logging stubs (plus 0xfbbbc0, 0xfc2a60, 0x28ce180, 0x28d79e0): **1,000,000 cases, 8,000,000 checks, 0 mismatches** (about 100,000 cases a function).
  What the first run corrected in the oracle's own engine: vf25 takes the move (0xfbe2c0) right after the old manager's removal.
- **Mutants** (in the port, each alone, 1,000,000 cases, mismatches of 8,000,000 checks; 20 made, 20 caught). In the composition: the update without the base's
  batch: 198,946; vf32 slot empty: 99,455; vf42 slot the base's only: 2,090; vf30's flag not handed back: 76,747; vf25 slot the base's only: 601,542; vf26 slot
  empty: 401,028; the exit the base's only: 199,554; gravity off without the event's flag: 19,970; the base's vf25 call empty: 200,514; vf21 slot empty: 287,750;
  vf10 empty: 200,260; the base's exit call empty: 311,852. In the base (IntoCollision / Synced run): vf32's time test `>=`: 14 / 11; vf26's +0x448 from start[2]:
  16,171 / 7,881; gravity on keeps mover bit 7: 20,332 / 20,162; vf26 before the config in vf29: 200,514 / 99,534; vf30 before vf32 in batch A: 66,553 / 83,610;
  the exit without its effect: 99,777 / 99,844; the base's vf11 without vf21: 287,750 / 290,465; vf25's start time test `>=`: 1,079 / 627.

### 2. The state on the host (gta/plugin/src/msm2host/melee.{h,cpp}, melee_manager.{h,cpp}, syncanim_host.{h,cpp}, ported.cpp) [run]
`HostMeleeSynced::begin(frame, MeleeIntoCollisionData)`: the same host object, driver and `Move::MeleeSynced`; the processor image is 0x4f8 bytes; the state's name
in the logs is **`melee_into_collision`**. TM +0x168's `RequestIntoCollision` is a request like `RequestSynced` (no exception any more). Frame order: the manager's
tick, batch 0 (A), the state's update (the base's batch 2, the ground's transform, 0x124d6a0, the anchor's direction rebuilt), batch 3 (B).
The manager is MSM2's own class (`MeleeManager`), made with prius kind 1, mode 4, project 0, the damage mode, the target as its guest; **the anchor is written to
its +0xc08 after the tag link and before the hero's Start** (`SyncedDescriptor::anchor`), as vf25 does; the update rewrites it in place
(`HostSyncedAnim::anchorWords`). [exe, port/syncanim] with mode 4 the solve keeps the anchor's rotation and, with kind 1, takes its translation from the host
participant (the guest): the pin fixes the DIRECTION of the pair's travel, the position follows the target.
The host's answers in MSM2's place, **[ours]**:
- **[ours]** the ground object's handle is 0 (the finder's host answer: a ped stands on nothing that moves): `Entity` resolves nothing, the ground's transform
  stays the identity. A non-zero handle throws.
- **[ours]** 0xfc2a60 (the hero's WAMComboTagHelperWallThrash component replaced) is not hosted: nothing is done. What reads that component is not read.
- **[ours]** vf20 (the base's 0x1247640: the clip swapped inside a move; who calls it is not read) throws; no hosted path calls it.
- the clip's travel (0x28d79e0's out +0x3c) is the z of the SECOND translation of the root record ([exe] the record's pairs: +4 / +0x14, +0x24 / +0x34, ...),
  taken from `SwingAnim::rootBlock(instance, 0, duration)`; **[inferred]** that `clip +0x400` is the instance's duration.
- 0xfbbbc0 writes the place to `HeroWAMUser +0x68` (the ported packet build copies it into the hit packet as custom 0x96f689f2, the ported move end clears it).
- everything else is HostMeleeSynced's engine (the round-seven STAND-INs of melee.h apply to this state too).
**The bot's side** [exe: docs/re/enemy-react.md's table "ground combo by a wall / railing: SyncedHitReact React_Combo_Wall_n / _Railing_n, 6 frames, WallFlop"; run]:
the move's guest class is `react_combo_wall_1` (the React class of the ComboWall move the rig picks); the bot's ported synced start 0x4ba8e0 reads the packet's
place (type 1 or 3: no separate wall reaction); the bot joins the manager at its reaction's start (round twenty-three's order) and is placed by it for the 7
frames to the hero clip's release (6 in MSM2's table); the react graph's OnRelease then picks **BotReactMeleeWallFlopNodeDef** (0x103b9074), executor 0x4b9ab0 ->
**BotStateWallFlop (ClassInfo 0xad6f810, 0x1f8 bytes, OnEnter 0x892850, Update 0x894a30): NOT PORTED.** The bot host's table already ended that node in GTA's
ragdoll; **[ours] STAND-IN**: the ragdoll is launched at the wall point of the packet (10 m/s flat, 2 m/s up, the numbers of the yank's stand-in). The ped dies
of the hit under the one-hit rule (World::hitPed at the clip's impact, as HostMeleeSynced's). enemy.cpp: ONE block added in `startClipReaction` after the
BotReactYankFlyNodeDef block (11 lines); the join's `b.graph.request(guestClass, ...)` and the `hero.share->take` lines are not touched.
**The finder is ON in the plugin**: `trav_->setCollisionFinder(true)` after both `setGuests` calls of host.cpp (Host's constructor and `restart`).

**Test** [run] tests/host/into_collision_host.cpp, **31 checks**: no wall / finder off / wall 2.2 m behind: the ground combo as before. A wall 1 m and 1.8 m behind
the ped: `idle@0 melee_into_collision@63 idle@148`, one move of state type 0xad6cf965, the ped hit once (frame 80), the host's from the move's start, moved by
the guest clip after the hit (z 1.60 -> 1.74 m by frame 87, the wall's face at 2.60 / 3.40 m), then dead in GTA's ragdoll thrown at the wall ((0, 2, 10) m/s); the
hero follows (0.78 m at the hit, at most 1.05 m). A ped 0.9 m to the hero's side with the wall behind it: the same, and **the guest's travel under the manager is
19.36 deg off the hero's first facing: the line to the ped (29.36 deg) turned 10 deg toward the wall, the state's limit** (the pinned anchor's direction).
A 1.2 m obstacle 1 m behind the ped (the finder's type 3): the same move and timeline. The wall, four presses 40 frames apart with the one-hit rule off: four
HeroStateMeleeIntoCollision moves (63, 103, 145, 195), one hit each (80, 123, 172, 222), idle at 283, no exception: the wall combo's later moves run too.
What the rig does not show: the wall itself stops nothing there (the ragdoll is GTA's); nothing is compared with an MSM2 run of the whole move.
**Host mutants** (each alone, the test rebuilt): the place not written to the WAM user: fails (3 checks); the manager's motion refused: fails (2); prius mode 2
for 4: fails (1); the clip's travel always positive: fails (9); no guest on the manager: fails (6); the ragdoll not thrown: fails (3); the request still
HeroStateMeleeSynced: fails (3). **Four survive**: the anchor not pinned before the Start, and the state's update not run (each alone: the other one sets the
same direction on a ground that does not move; BOTH together fail, 1 check: the ped travels along 0 deg for 19.36); batch 3 not run (flat ground, no rate
window: nothing to do); the exit the base's only (`MeleeManager::create` ends the old manager at the next move).

### 3. Replay [run, take]
`state_melee_into_collision_replay` on the lead's **dev/intocollision-2** (one entry, frame 4666 .. 4696; location type 3 (low obstacle), material 49, no ground
object, damage mode 1): **58 checks, 0 mismatches**: the 31 calls of 0x124d6a0 (0x4f8 bytes each, bit for bit); vf11 up to its vf29 (the place handed to the WAM
user against 0xfbbbc0's record, the state's own words +0x45c .. +0x4f7 against vf25's image: bit for bit; the base's words are copied from that image, they are
not in the take); vf25 (the direction +0x480 / +0x4e8, the anchor against the manager's +0xc08 at its start, the other own words; the manager's kind 1, mode 4,
project 0). **What the take lacks**: the hero's and the target's positions at vf25. The replay takes the state's heading +0x144 as the line to the target
**[inferred]**; with it the direction and the anchor come out bit-equal (largest float difference 0), which is what makes the inference credible: the take's
direction is that heading (-7.995 deg) turned exactly 10 deg toward the wall (-normal at 3.0 deg -> 2.0 deg). The clip's travel sign (not reversed) and the damage
mode are read off the take. Not replayed: vf30 (its outputs are the manager's motion), the update's anchor rebuild (the manager is not dumped there), the base.
[take] the manager's participant records at the Start still hold another move's transforms (4.7 m from the anchor): pooled bytes, not inputs.
Replay mutants (in the port): turn limit 20 deg: 8 mismatches; vf11's direction not minus the normal: 1; the anchor at the point's own height: 1; the place
without the material: 1. Two survive on this take (no ground object: the ground's transform is the identity): 0x124d6a0 without the translation, vf25's local
point not rewritten. The oracle catches both (round three).

### 4. Not done
- **B, HeroStateJumpToAirTarget: not started** (round three's facts stand). HeroStateJumpOffTarget: not looked at. The air melee's replay on dev/jumptoair-1: not written.
- BotStateWallFlop (above): the flop clip carried onto the wall is MSM2's; the ragdoll throw stands in for it. Its node's executor 0x4b9ab0 reads the react slot's
  +0x38c .. +0x3ac and the node's +0x5c / +0x60 / +0x8c / +0x9c / +0xa0 and asks for WallHitReactionTypeHeavy (0x4aecf0).
- ClearSpaceAroundTarget; the finder's issue replay; WAMComboTagHelperWallThrash; vf20; a take with a wall (type 1) entry and a ground object.
- Not run in a game. `gta/harness/combat_check.py --advance M` (Trevor moved M metres along his heading before the peds are spawned) is **written and
  syntax-checked only, never run**.

### Shared files touched in round four
port/state/melee_synced.cpp, port/include/msm2/state_melee_synced.h (the split; `MeleeSyncedEngine::Trajectory` takes `MeleeBase&`),
port/include/msm2/state_melee_into_collision.h; tests/state/melee_synced_oracle.cpp (the `into` mode; the manager's bytes compared), tests/state/CMakeLists.txt;
gta/plugin/src/msm2host/melee.cpp (the `Image` / `Into` members and `Impl::begin` at the head of Impl and before the check's namespace; `step`, `exit`,
`gravityEvent`: an `if (m.into)` each; `Trajectory`'s argument type; nothing in `releaseHits`), melee.h, melee_manager.{h,cpp} (`create`'s last argument and one
line `desc.anchor = anchor;`), syncanim_host.{h,cpp} (`SyncedDescriptor::anchor`, `anchorWords`, one line before the Start in `create`), air.h (`MeleeRequest`: two
members), ported.cpp (three places: `RequestIntoCollision`'s body, the `synced_.begin` call of `syncedEnter`, the state's name; nothing in `step`, `animAdvance`
or the impact code), host.cpp (two lines), enemy.cpp (one block in `startClipReaction`), wam.cpp: NOT touched; tests/host/pad_run.h (verbose only: the bots' row
and the status line), tests/host/ped_world.h (`Ped::ragdolled`, `releaseVel`; `releasePed` records them), gta/harness/sbs_diff.py (the state's name),
gta/harness/combat_check.py (`--advance`).

### The live check (not run: the lead's)
`combat_check.py --peds 1 --presses 1 --button X --heading 100 --advance 6.8 --dist 1.6 --tail 4` (the ped 8.4 m along heading 100 from the plaza spot, the tall wall
behind it; if the hero states show `melee_synced`, the wall is more than 1.95 m behind the ped: raise `--advance`). To see: `melee_into_collision` for about 85
frames, the ped hit once and dead, thrown at the wall about 7 frames after the hit, no fatal line, no hand-back, no "IntoCollision" exception in ctl_out. The same
without `--advance` in the open: `melee_synced` as before (the finder finds nothing). With `--survive` the ped lives through the same move.

### Hand-over
Branch claude-combatfix on main b8e2ce848, worktree clean, scratch cleared. Next, in this order: (1) the live check above; (2) BotStateWallFlop (0x892850,
0x894a30, the executor 0x4b9ab0) ported and the ragdoll throw deleted in the same commit; (3) B from dev/jumptoair-1 / -3 as round three's hand-over says: the two
small classes (0x1241840 .. 0x1242c70), bit 3 in `WorldPed::botFlags` while the ped's reaction is the launcher's knock up, TM +0x138 hosted in melee.cpp's
`CheckEnv::Tm138`; (4) a take with a type 1 entry on a ground object for the two replay survivors.

## Lead review of round four (claude, 2026-10-13)

Cherry-picked on main 2e152f958 in data/worktrees/claude-phase1; whole tree built; the plugin's cross build passes (gta.sh reload).
- [run] the 33 names of the worker's list less one I mistyped: 32 of 32 pass (the three IntoCollision oracles, its replay,
  into_collision_host, state_melee_synced_oracle, wam_picker_replay, the press, web, enemy and audio host tests).
- Lead host mutants in melee.cpp: the state's enter not run: into_collision_host fails. The state's update run BEFORE batch A: **not
  caught** (the host test's ground does not move, so the anchor's rebuild lands the same either way; the worker's own list has the
  like). The frame order (manager tick, batch A, update, batch B) rests on the base oracle through the real vtable, not on a host test.
- Live (GTA, plaza, the new `--advance`, which works as written), no fatal line:
  - c4-wall-20261013-074307 `--peds 1 --presses 1 --button X --heading 100 --advance 6.8 --dist 1.6 --tail 4`: idle 29,
    **melee_into_collision 84**, idle; the ped dead at 0.56 s. In an 8-a-second strip Trevor's kick drives the ped back into the tall
    wall and he drops at its foot; Trevor stays upright in the combat stance.
  - c4-wall4 (`--presses 4 --gap 0.67 --survive`): melee_into_collision 238 frames in a row; the ped is dead at 3.10 s although
    `--survive` (the wall flop's stand-in is a ragdoll throw at the wall; what kills him there was not looked into).
  - c4-open `--peds 2 --presses 4`: melee_synced as before, dead at 0.89 and 2.06 s: the finder finds nothing in the open.
- What is ours in it, to be replaced: BotStateWallFlop (OnEnter 0x892850, Update 0x894a30) is a ragdoll throw at the wall point (10 m/s
  flat, 2 m/s up); WAMComboTagHelperWallThrash is not hosted. No side-by-side with MSM2 yet: a clip for the feedback folder waits for
  the wall flop's port.
- Next (fresh worker): HeroStateJumpToAirTarget with WAMTarget bit 3 (BotStateKnockUp is being ported by claude-yankport round
  twenty-four: take the bit's rule from there), HeroStateJumpOffTarget, then BotStateWallFlop.

## Round five (2026-10-13): HeroStateJumpToAirTarget ported, replayed and hosted; the air melee's open question read in the take; HeroStateJumpOffTarget and BotStateWallFlop NOT started

No game was started. Marks: [exe] read in the disassembly, [run] run here, [take] read in a take, [inferred]. Rebased four times (660ddcd80, afe4471f6, and twice on
0124c5bce's line: the impact order rounds and claude-yankport round twenty-four are under this). Wall-clock: reading the two classes about 30 min, the port and its oracle
25 min, the 56 oracle mutants 9 min, the replay 15 min, the host and its test 40 min, the 14 host mutants 7 min.

### 1. What the state is [exe]
Round three's hook names had the two classes the wrong way round: every function from 0x12418d0 to 0x1242c70 is the DRIVER's (HeroStateJumpToAirTargetLocal, 0x1a8 bytes,
vtable 0x5448ef0: OnEnter vf11 0x12418d0, CheckTransitions vf12 0x1241d10, OnExit vf13 0x1241cd0, batch 0x1241ed0 -> 0x1242560, the point 0x1242c70). The PROCESSOR
(HeroStateJumpToAirTarget, 0x118 bytes, vtable 0x5448df8, parent HeroStateJumpBase 0xb245fb0, no batch) is OnEnter vf11 0x1241480, OnExit vf13 0x1241580 and the message
vf15 0x1241650; the takes have no hook on those three. 0x1241f40 / 0x1241fd0 / 0x1242160 / 0x1242340 / 0x1242440 / 0x1242b00 are out-of-line copies of pieces inlined in
OnEnter and the update (no code calls them; 0 calls in the takes).
- **TM +0x138 0x1107fd0(tm, target, force, class)**: refuses with tm +0x7c0 bit 3 or 5; unless forced asks the jump button (0.2 s); without a target argument takes the
  picker's ([[tm+0x658]+0x1e8] 0xfaf800); the request (0x12417a0: 0x2f bytes, the target's handle at +0x23, the class at +0x2b, 0x40a66ef2 unless the argument names one)
  goes to the state machine; the press is consumed unless [tm+0x50] +0xe38.
- **Who asks**: HeroStateMeleeBaseLocal's CheckTransitions 0x1249e80 (port/state/melee_land.cpp, ported before) with force 1 and the driver's +0x17c, when jump was pressed
  from the window's start, the move has one target, the processor's +0x456 bit 0 (the clip has EnableJumpToAirTargetEvent 0x6552220d), the driver's +0x180 bit 0, and
  0xfdd430(target, 8). **+0x180 bit 0 and +0x17c are written by 0x124bad0**, the driver's handler of the event's message (.data 0xba46228, subscribed in vf11 0x1249bb0):
  bit 0, +0x17c = the event's +0x144 (a class; 0 in the takes: r9 0 at TM +0x138), +0x178 = its +0x148, 0xf3d110(actor, class) for a class.
- **The driver's OnEnter**: the target, the point cleared, the class's clip (0x28ce180): +0x188 = its 0xf7b9026f time, at least 0 (0 without the event: the takes), +0x18c =
  its 0x4ca735f3 time, else the clip's length (0.484 s in the takes), the transition window from the clip (0.2 without); the combat camera (0x103b120 / 0x103b1a0), the point,
  the arc, HeroJumpToAirTargetEvent 0x6bfa3f0c, the lock [cache+0x1a8] 0xf272a0(target, 0x10000, -1, -1, 4).
- **The point 0x1242c70**: while the target has bit 3 and its **BotStateKnockUpCommunicator (0xae3caf0) is active (+0x5c)**: that component's point +0x6c; else, the first
  time, the target's position; else the old point through the target's 0xc22cdf0 component (0x3533c10) when it has one. From it: 1 m back along the flat line from the hero
  (direction (1, 0) under 1e-15 m2), and y = the point's y + (the target's bounds centre in the world, its y) - (the target's y) - 1.
- **The arc 0x1242340** (jump config 0xf3c0d0(actor, 3): height H, time to the peak P): h = max(point.y - hero.y, H); t2 = max(P*P*h/H, 0); acceleration -2h/t2, speed
  -(a*sqrt(t2)), time left sqrt(t2) + the clip's start time. **The update 0x1242560** every frame: the point again; with time left T > 0 the arc re-aimed from where the hero is
  (acceleration -2*dy/T2, flat speed distance/T toward the point); before the clip's start time the move is the clip's root motion, after it step = min(T, dt), the speed
  advanced, the mean speed moved; facing the target flat; the clip's rate 1 before the start time, then (arrival time - clip time)/T in 0 .. 2, 0 with no time left; the
  message (move 0xcb86ef8f, facing 0xb37847ee, rate 0xef7cff89, T 0x5f0458f5); T -= dt, not below 0.
- **CheckTransitions 0x1241d10**: the clip's window (0x119fb80, mask 0xffffffbf); while the clip plays, the mover is not low (+0x461 with +0x448 under .data 0x99e7a94, 2.2)
  and the speed is upward: nothing; else TM +0xb0 (the fall, with the arc's velocity); else, not rising, TM +0x68(1, 0, 1, 0, -1, null, 1.0, ...).
- **The processor**: OnEnter requests the class, macro bit 0x20, mover +0x77c bits 0xa0 and +0x154 bit 0x10, event 0xdefc3ae9. OnExit: HeroStateJumpBase's, the bits back, and
  **unless the next state is a HeroStateMeleeAir (0xb23ada0) the target's communicator is released: 0x848ef0** (its state +0x4c = 4, +0x58 = -1e30). The message: the rate to
  the graph (0x28ce590), **the time left to the target's communicator: 0x848f50(comm, hero, T)** (while its state is at most 2: state 2, +0x58 = T, +0x48 = the hero; 0x28a42c0
  adds the component when missing), then HeroStateBase's move. **This is the writer of the communicator's +0x4c / +0x58 that claude-yankport round twenty-four asks for**:
  HeroStateJumpToAirTarget's processor writes the arrival time every frame (0x848f50), HeroStateMeleeAir's processor OnEnter 0x1242f30 writes state 3 with +0x58 = 0
  (0x848f20, also from 0x1225670), and 0x848ef0 (state 4) comes from this OnExit, HeroStateMeleeAir's exit 0x12439e0, 0x1244da0 and 0x1225050.

### 2. Ported (port/state/jump_to_air_target.cpp, msm2/state_jump_to_air_target.h) [run]
| function | RVA | oracle |
|---|---|---|
| JumpToAirTargetPoint | 0x1242c70 | state_jump_to_air_target_oracle: **1,000,000 cases, 26,000,000 checks, 0 mismatches** (all rows; one run) |
| JumpToAirTargetTrajectory / Retarget | 0x1242340 / 0x1242b00 (the out-of-line copies) | same |
| JumpToAirTargetDriverOnEnter / CheckTransitions / DriverOnExit / Update | 0x12418d0 / 0x1241d10 / 0x1241cd0 / 0x1242560 | same |
| JumpToAirTargetProcOnEnter / ProcOnExit / ProcMessage | 0x1241480 / 0x1241580 / 0x1241650 | same |
| TmJumpToAirTarget | 0x1107fd0 (with 0x12417a0 and its base constructors running in the exe) | same |
The engine's callees are logging stubs whose answers change with every call (the hero's and the target's position, the clip's time), so the order and number of the port's
questions is compared too; 0x1456b20, 0x12417a0 / 0x119e0f0 / 0x34d2b30 / 0x34d2f80, the square roots run in the exe. Counts at 1,000,000: 428,923 points at the knock-up
point (81,250 with no direction, 8,708 with the flat distance squared exactly 1e-15), 111,223 first at the target, 180,058 on a platform; 554,223 updates re-aimed, 97,150
by the clip's root, 378,821 with the clip's time at the start time, about 500,000 with the time left 0 or dt; 150,014 entries without a clip; 99,860 window exits; 445,578 TM
requests taken. **Not covered**: the update's facing for a target without a transform (the exe's fallback is a guarded static behind the thread block, which the oracle
process does not have; the update always gets a transform there; 0x1242c70's own fallback for it is covered, 43,636 cases).
**Mutants** (in the port, each alone, 1,000,000 cases; mismatches of 22,000,000 checks, before the two out-of-line rows were added): **56 made, 55 caught, 1 equivalent**.
Point: 0.9 m for 1 m: 2,233,713; not 1 m short flat: 2,234,523; tiny test `<=`: 0 at first, **30,255 after the exact-threshold case was added**; tiny direction z: 362,814;
the communicator without bit 3: 1,521,748; an inactive communicator's point: 578,158; the platform also on the first frame: 1,495,376; a set point not refreshed: 1,640,760;
centre with the first position's y: 2,188,602; centre's rows swapped: 2,119,612. Arc: height not floored: 588,995; time without the clip's start: 116,410; t2 not floored:
18,711; speed sign: 1,000,000. Re-aim: time test `>=`: 635,185; acceleration kept: 1,004,745; flat speed over another time: 983,988; no re-aim past the time: 459,050; also
with no point: 58,485. Update: root test `>=`: 459,572; root not rotated: 97,265; step not limited: 504,688; end speed for the mean: 514,359; speed not advanced: 618,023;
facing with a height: 827,586; facing from the point: 899,359; rate cap 1.5: 150,173; rate before the start 0: 111,754; rate start test `>`: 151,215; rate with no time left:
659,920; message time after the step: 742,847; time left may go negative: 309,192. Enter: start may be negative: 519,209; arrival test `> 0`: 296,986; no clip keeps the
window: 150,014; arc before the point: 1,310,364; lock without a target: 100,641; point kept: 874,596. Check: low test `>=`: 31,473; low without the mover's flag: 13,980;
rising test `>`: 48,118; the clip's end ignored: 346,761; land while rising: 275,469; window mask all: the harness aborts (its stub checks the mask); graph +0xa0 ignored:
116,109. Processor: mover bits 0x20: 499,672; +0x154 bit kept at the exit: 899,834; released also before the air melee: 424,973; arrival before the rate: 1,000,000. TM: bit
5 not refusing: 109,664; forced still asks the button: 674,541; the event's class ignored: 223,078; the press consumed with +0xe38: 133,258; default class: 333,640; press
window 0.3: 425,500. **Equivalent**: the time left test `>=` for `>` (at equality the difference is +0, the other branch's value).

### 3. Replay [run, take]
`state_jump_to_air_target_replay` on dev/jumptoair-1 and -3: **3 entries, 49 update frames, 171 checks, 0 mismatches**. Per frame of the state the driver's 0x1a8 bytes before
0x1242560, the frame's dt (xmm1), the hero's position (nav_hero of that frame) and the point 0x1242c70 left (its post dump inside the update) go in; the driver after comes
out bit for bit (the re-aimed arc, its step, the time left). Per entry: the request's size, class (0x40a66ef2) and target against the driver at its first 0x1242c70, the point
cleared, the clip's start time 0. **Not in the takes, not replayed**: the target's position and its communicator's point (so 0x1242c70 itself), the clip's time (so the
message's rate), the jump config (the entry's arc: checked on the host's config, below), the callees' answers of CheckTransitions (and only 0x118 of the driver's bytes are
dumped there). Replay mutants (in the port): 8 made, 6 caught (acceleration over T: 49; flat distance without its scale: 49; speed not advanced: 49; the message's time: 49;
step not limited: 1; time left negative: 1); 2 survive there (the flat speed's sum order: equal for numbers; the mean speed: it only reaches the message, which is not dumped;
the oracle catches it).
[take] The launched enemy and the hero in dev/jumptoair-1 (wt_upd, nav_hero): the bot's +0x10c is 8 from 5879; the jump from 5901 lasts 26 frames (T 0.4227 s, acceleration
-32.65, first speed 13.80 m/s); the point is 1 m short of the bot flat and near the bot's own height (4.13 .. 4.17 m while the bot rises 4.03 -> 4.18 m); at 5924 the hero is at
4.27 m, the bot at 4.21 m. **The bot then stays up: 4.2 m at 5929, 3.5 .. 4.2 m through the three air hits to 6009** (the communicator's doing: the host has none). Through an
air hit the bot's +0x10c is 0x40 (5945 .. 5947, 5971 .. 5981) and 8 again after it.

### 4. Hosted [run]
`HostJumpToAirTarget` (gta/plugin/src/msm2host/jump_to_air.{h,cpp}), `Move::JumpToAirTarget`, the state's name in the logs **`jump_to_air_target`**.
- The request: `CheckEnv::Tm138` of melee.cpp -> `KickHost::jumpToAirTarget` -> `Ported::transitionJumpToAirTarget` (the ported TM function, forced, tm +0x7c0 from the host's
  TM); it waits for the melee state's OnExit (`KickNext::JumpToAir`).
- The driver's bit 0: `HostMeleeSynced::jumpToAirEvent` on the hero graph's EnableJumpToAirTargetEvent during the move (ported.cpp's event routing, as the gravity events).
- **The bit's host rule: a ped's WAMTarget has bit 3 exactly while its bot host phase is KnockUp** (`HostEnemies::BotTargetFlags` -> `World::pedBotState` ->
  `WorldPed::botFlags` -> `PedTargetFlags`): from the frame the knock up node starts (after a launcher: when it continues the synced reaction; frame 110 for a hit at frame 100
  in the test) to the frame the phase changes (169 there: the landing, or a new reaction). This is MSM2's rule as claude-yankport round twenty-four read it (BotStateKnockUp's
  OnEnter sets it, the bot's state change clears the word); **[ours] only in that the host's knock up flight is a stand-in for the state**. enemy.cpp's `BotTargetFlags` changed for it:
  an airborne Synced / HitReact phase answered 0x8, now 0x40 as on the ground (the take's +0x10c through the air hits).
- Frame order: CheckTransitions, then the graph's advance, the update and the processor's message (the takes: 0x1241d10, then 0x1242560, from the frame after the entry; the
  entry frame runs the update too). At the entry the processor's OnEnter runs before the driver's, so that the driver reads the class's clip on layer 0 **[inferred]** (MSM2
  looks the class's clip up by itself, 0x28ce180).
- The exits are the ported CheckTransitions over `KickHost`: the window is `MeleeAirWindow` (0x119fb80; the driver's vf16 / vf17 are the kick's 0x119f390 / 0x119f3a0), the
  fall `KickHost::fall`, the landing `KickHost::idle`. X up there is round two's HeroStateMeleeAir with the ped as its target.
The host's answers in MSM2's place, **[ours]**:
- **[ours] the BotStateKnockUpCommunicator**: a ped has none. Its point is the ped's position raised by (1 m - the bounds centre's height), which ends the arc level with the
  ped's feet (the take: hero 4.27 m, bot 4.21 m), active while the ped has bit 3. The arrival time (0x848f50) and the release (0x848ef0) go nowhere: **the ped falls on the
  host's knock up arc while MSM2's enemy hangs in the air for the whole air combo.** Hosting it needs claude-yankport's BotStateKnockUp on the host (its phase 1 replans the
  rise from the communicator's +0x4c / +0x58).
- **[ours] the event's class and float** (EnableJumpToAirTargetEvent's +0x144 / +0x148) are not read from the clip: the class is 0 (TM +0x138's own 0x40a66ef2, as in the three
  entries of the takes); 0xf3d110(actor, class) is not hosted.
- **[ours] under the one-hit rule** the launcher kills the ped; the flying body keeps bit 3, so A still jumps up to it; X up there has no target (the air melee without one).
- Not hosted (nothing done): the combat camera's 0x103b120 / 0x103b1a0, HeroJumpToAirTargetEvent, the event 0xdefc3ae9, the lock [cache+0x1a8], [cache+0x108] +0x80 / +0x84,
  0xfb8ca0(actor, 4), 0x115cb90, HeroStateJumpBase's activate / deactivate (the jump's camera group), [[cache+0x178]+0x1c]. The target's 0xc22cdf0 component: a ped has none.
- The jump config 0xf3c0d0(actor, 3) is `AirTuning::standMotion` (2.0 m, 0.35 s), the existing air tuning file; .data 0x99e7a94 is 2.2 as air.cpp has it.

**Test** [run] tests/host/jump_to_air_host.cpp, **35 checks**: a ped 1.6 m ahead, X held 0.9 s from frame 60 (the hold's second move, at 77, is the launcher; its hit at 100; its
clip's event at 0.82 s), the one-hit rule off unless said.
- the launcher alone, and A at frame 100 (before the event): `idle melee_synced@63 idle@175`; the ped's bit 3 from 110 to 169;
- A at 124: `jump_to_air_target@132 fall@156 jump_land_idle@184 idle@303`: 24 frames (26 in the take), the hero's feet 0.22 m up in the first frame (0.22 m in the take), at
  the end 3.13 m with the ped at 3.31 m, 1.02 m short of it flat; then the fall and the landing;
- with X at 150 / 185 / 215: `melee_air@157` three moves, each with the ped as its target, hits at 176 / 204 / 243; the ped lives;
- with the one-hit rule: the same jump, three air moves without a target, the ped not hit again;
- **the entry's arc from the host's jump config on dev/jumptoair-1's numbers** (the point after 0x1242c70 and the hero's position of frame 5901): acceleration -32.65306,
  speed 13.80167, time 0.42268: the take's, bit for bit.
**Host mutants** (each alone, the test rebuilt): 14 made. **7 fail**: TM +0x138 never taken; the event's handler sets nothing; the knock-up point inactive; the point 1 m
lower; the message's move not applied; the fall refused; the rig drops the bots' bits. **7 survive**: the clip's rate not set (nothing in the rig reads the clip's time at the
arrival); the processor's mover bits not set (the host's mover adds no gravity to a state that moves by its message); the sprint jump's config in place of the standing one
(the state's length stays inside the test's 20 .. 30 frames; the arc check uses the tuning directly); the window never asked (X at 150 is taken by the fall's own check at
157, as in the take, where the air melee comes 2 frames after the fall); the driver's OnEnter before the processor's (the clip's start time is 0 either way); the update
before the graph's advance; a rate reset at the exit (it was mine and is removed: MSM2's OnExit has none).
The rig (tests/host/ped_world.h) now keeps `World::pedBotState`'s bits for `peds()` as GtaWorld does (it dropped them: no host test could see bit 3 or 0x40 on a ped).

### 5. B: round two's air melee against dev/jumptoair-1 [take]; the function replay NOT written
The open question of round two (after the hit the hero travels back about 1.3 m while the dead ped flies off): **MSM2's hero does not travel back after an air hit.** In the
take the hit of the first air move is at 5944 with the hero 0.45 m from the bot flat and 0.17 m above it; over the next 15 frames the hero's place changes by under 0.05 m flat
(z -2369.87 .. -2369.79; he sinks 0.6 m) while the bot drifts away to 1.0 m; the next move (5955) closes in again (0.89 m at 5969, hit 5970). On the host, with a living ped
(jump_to_air_host's run): hit at 176 with the hero at z 2.44 m, 2.55 m at 186, **back to 2.03 m at 201**: 0.5 m back in 15 frames, then forward again in the next move. So the
manager's anchor fallback moves the host's hero where MSM2's stays. Where it comes from is not found: in the take the bot is in a synced reaction for 3 to 11 frames after
the hit (+0x10c 0x40) and in a knock up after it, held up by the communicator; on the host the guest's reaction ends and the manager loses its host participant. **Not done**:
a replay of port/state/melee_air.cpp's vf56 / 0x1246ca0 / 0x1246980 on the take's ma_* dumps (the manager's rate 0x36a0970 and the base displacement 0x12ed990 are not hooked;
0x369f210's outputs, 0x36a1040's answer and 0x12462d0's in / out are).

### 6. C and D: NOT started
- HeroStateJumpOffTarget (0xb2472b0, TM +0x140 0x1108130): [take] entered in dev/jumptoair-1 at 8341 (out of HeroStateMeleeSynced, 68 frames into it) and 10252 (out of
  HeroStateMeleeTweakSync, 65 frames in), each followed by HeroStateJumpDodge 20 and 22 frames later: in the takes it is the jump off an enemy on the ground, not out of the
  air melee. Its class's functions are not hooked in any take and not read.
- BotStateWallFlop: not looked at (round four's notes stand).

### Shared files touched in round five
gta/plugin/src/msm2host/ported.cpp (12 places, by main 0124c5bce's lines: the include at 77; `jumpAir_.drop()` after `synced_.drop()` 721; the frame dispatch 993; the event
routing 1209 .. 1211; the macro word 2486; `KickNext::JumpToAir` 4639 and its `meleeNext` case 4701; `KickHostImpl::jumpToAirTarget` 4821 .. 4823; the block after
`syncedMotion` 5010 .. 5059; the state's name 5743; the leave switch 6724; two members after `synced_` 7457 .. 7458; nothing in `step`, `animAdvance`, `sendHits` or the impact
code), melee.cpp (`CheckEnv::Tm138` at 520, `HostMeleeSynced::jumpToAirEvent` before `gravityEvent` at 667; nothing in `releaseHits` or `preAdvance`), melee.h (one
declaration), kickcheck.h (`KickHost::jumpToAirTarget`), traversal.h (`Move::JumpToAirTarget`), anim.cpp (`onGraph`), **enemy.cpp (`BotTargetFlags`: two comment lines added at 322 .. 323 and its
Synced / HitReact line, now 325, `return b.airborne ? 0x8 : 0x40;` -> `return 0x40;`)**, engine/CMakeLists.txt (one source), tests/host/CMakeLists.txt, tests/host/ped_world.h (4 lines), tests/state/CMakeLists.txt,
port/state/CMakeLists.txt, gta/harness/combat_check.py (`--launch-jump`, `--launch-jump-taps`: written and syntax-checked, never run), PENDING.md (row 18, one sentence).
**air.cpp, air.h, wam.cpp, wam.h, port/state/air_motion.cpp: not touched.**

### The live check (not run: the lead's)
`combat_check.py --peds 1 --survive --launch 0.9 --launch-jump 1.05 --launch-wait 0.15 --presses 4 --gap 0.35 --tail 4`: X held 0.9 s, A tapped 1.05 s and 1.25 s after
the hold began (the launcher clip's event comes about 1.2 s after it on the rig: the move starts 0.28 s in, the event is 0.82 s into the move, the hit pause adds 0.1 s), then
X four times from 1.48 s, 0.35 s apart (on the rig the jump runs from 1.2 to 1.6 s and the ped's knock up to 1.8 s; a press is kept 0.2 s). To see in the hero states:
`melee_synced`, **`jump_to_air_target` for about 24 frames**, `fall` a frame or two, `melee_air` (two or three moves, the ped hit in each),
no fatal line, no hand-back; in a strip the hero goes up to the launched ped and ends in front of it at its height. If the states show `jump` for `jump_to_air_target`, A came
before the event or after the ped's knock up ended (bit 3 gone): move `--launch-jump` by 0.1 s either way. Without `--survive` (the plugin's one-hit rule): the same jump up
to the body, then `melee_air` without a target. What will differ from MSM2 and is known: the ped falls during the air combo (no communicator), and the hero drifts back
0.5 m after an air hit (5 above).

### Hand-over
Branch claude-combatfix on main 0124c5bce, worktree clean, scratch cleared. Next, in this order: (1) the live check above; (2) the communicator on the host with
claude-yankport's BotStateKnockUp (the hero's side is here: `JumpToAirTargetProcEnv::CommunicatorArrival` / `CommunicatorRelease` and round two's 0x848f20 at the air
melee's enter are the three writers; `HostJumpToAirTarget::Impl::Communicator` is the reader), which also decides item 5's drift; (3) the air melee's replay on the ma_* dumps;
(4) HeroStateJumpOffTarget (a take with its class's functions hooked: `harness/fight.py` plan as dev/jumptoair-1's, A pressed after ground hits); (5) BotStateWallFlop.

## Lead review of round five (claude, 2026-10-13)

Cherry-picked on main 0124c5bce in data/worktrees/claude-phase1; whole tree built; the plugin's cross build passes (gta.sh reload).
- [run] 33 of 33 exact names: state_jump_to_air_target_oracle, its replay, jump_to_air_host, the melee oracles, air_melee_ped_host,
  airmelee_host, into_collision_host, the press, web, enemy and audio host tests, bot_knockup_oracle, combat_selection_oracle. The
  heavy three (air_host, airdive_host, state_air_motion) were the worker's runs; I did not repeat them (air.cpp is untouched).
- Lead mutants: the point's tiny threshold one bit larger (0x26901d7e): state_jump_to_air_target_oracle fails. The host's old bit rule
  back (`BotTargetFlags` 0x8 for an airborne Synced / HitReact phase): **not caught** by jump_to_air_host; that line rests on the
  take's frames quoted in the worker's log.
- Live (GTA, plaza; the new `--launch-jump` works as written), no fatal line, at three timings of the A tap (1.05, 1.2, 1.35 s into
  the hold): c5-jta1.05 / 1.2 / 1.35-20261013-0835xx..0836xx `--peds 1 --survive --launch 0.9 --launch-jump J --launch-wait 0.15
  --presses 4 --gap 0.35 --tail 4`: melee_synced 68 to 81, **jump_to_air_target 24 or 25** (the take: 26), fall 1 to 7, melee_air
  32 to 65, swing_kick, idle. In an 8-a-second strip of the first: the launcher, the ped rising out of the frame, Trevor going up
  after him, two of them together in the air with hits, then the kick down; the ped stands at the end (`--survive`).
- **Seen in that strip, a defect for the camera's lane**: for about six frames of the strip (0.75 s) neither Trevor nor the ped is in
  the picture: the follow camera looks at the empty plaza while both are above the frame. MSM2 calls its combat camera in this state
  (not hosted). To check again when the combat camera's host exists; not shown to the user.
- Known and the worker's: the host's ped falls on its knock up arc during the air combo where MSM2's hangs at about 4 m (the
  communicator: the hero's side writes are found: 0x848f50 / 0x848f20 / 0x848ef0; the bot's side comes with BotStateKnockUp's host,
  claude-yankport round twenty-five); the hero drifts back about 0.5 m after an air hit (MSM2: under 0.05 m).
- Next: the communicator on both sides (with yankport), the air melee's function replay on the ma_* dumps, HeroStateJumpOffTarget,
  BotStateWallFlop.

## Round six (2026-10-13): the knock up's communicator on the host, both ends (item 1); the air combo's shape read in the take, vf56's synced branch replayed, AirCombatMotion NOT ported (item 2); HeroStateJumpOffTarget and BotStateWallFlop NOT started

No game was started. Marks: [exe] read in the disassembly, [run] run here, [take] read in a take, [inferred]. Rebased on main 28dec00af (BotStateKnockUp's host).
Wall-clock: reading the two logs and the code 25 min, the setters' port and oracle 10 min, the host wiring 20 min, the take's rows and the test 35 min, the
mutants 15 min (detached units claude-combatfix-mut1 / -mut3).

### 1. The communicator's three setters, ported [exe, run]
port/bot/knock_up_comm.cpp, msm2/bot_knockup_comm.h (new files; nothing of claude-yankport's knock_up.cpp changed).
| function | RVA | oracle |
|---|---|---|
| KnockUpCommArrival | 0x848f50 | bot_knockupcomm_oracle: **1,000,000 cases, 3,000,000 checks, 0 mismatches** (first run) |
| KnockUpCommReached | 0x848f20 | same |
| KnockUpCommRelease | 0x848ef0 | same |
Each on a random 0x90-byte component (the state of every value, 0 .. 5 often; the value's flag bits 0 and 2), a random hero handle, time (NaN and 0 among
them) and clocks written to the exe's .data 0xc10e6e0 / 0xc10e6f8; 0x3676910 runs in the exe; every byte compared. Counts: the arrival taken 426,848 times,
refused 573,152 (a state above 2); the reached call changing the state 857,716 times. Not covered: 0x3676910's clocks of flag bits 1 and 3 (as
bot_knockup_oracle). **Mutants** (in the port, each alone, 1,000,000 cases; mismatches of 3,000,000 checks): **12 made, 12 caught**: arrival also at state 3:
142,284; only below 2: 142,148; the state compared signed: 74,718; without the hero: 426,848; its time not written: 426,848; reached keeps the time:
1,000,000; reached state 2: 1,000,000; release time -1e29: 1,000,000; release state 0: 1,000,000; the value before always kept: 424,713; flag bit 0 not set:
1,212,267; the set's time not written: 2,426,848. One in the test's env (clock B ignored): 970,536. **No replay**: the three functions are hooked in no
take (their effect is in the take's bot heights, below).

### 2. The call sites, each: ported or not [exe]
| setter | caller | where | on the host |
|---|---|---|---|
| 0x848f50 | 0x124173a | HeroStateJumpToAirTarget's message 0x1241650: ported (`JumpToAirTargetProcEnv::CommunicatorArrival`); finds or adds the component (0x28a42c0) | `HostJumpToAirTarget::Impl::CommunicatorArrival` -> `MeleeGuests::knockUpHero(ped, Arrival, T)` |
| 0x848ef0 | 0x1241580 | its processor OnExit: ported (`CommunicatorRelease`, unless the next state is a HeroStateMeleeAir) | -> `knockUpHero(ped, Release)` |
| 0x848f20 | 0x12434b4 | HeroStateMeleeAir's processor OnEnter 0x1242f30: ported (`MeleeAirEnterEnv::TargetKnockUp`, the first target; finds or adds) | air.cpp `MeleeAirEnterHost::TargetKnockUp` -> `knockUpHero(ped, Reached)` |
| 0x848ef0 | 0x1243b4d | HeroStateMeleeAir's processor OnExit 0x12439e0: **not ported** (every target of +0x49c that has the component) | the host's own lines of that exit: air.cpp `MeleeAirReleaseTargets`, called where the host runs that exit and at the air melee's exit into the fall |
| 0x848ef0 | 0x1244e10 | HeroStateMeleeAirLocal's OnExit vf13 0x1244da0: **not ported** (its first target +0x3ac, found only) | not called separately: the processor's loop above releases the same target |
| 0x848f20 / 0x848ef0 | 0x1225f12 / 0x12250bb | 0x1225670 / 0x1225050: **another class, not identified, not ported** (an object of 0x2637 bytes or more with a list of communicators at +0x1e0; it adds the component and writes its +0x7c = 0x82f5c141) | not hosted |
The component's life is BotStateKnockUp's OnExit 0x848ff0 [exe, read]: it stays (its +0x60 value 2, its point cleared) only when the next state is a
BotStateKnockUp, the next params exist, **the component's +0x7c is not 0** and equals the next params' +0x3c, and its state is not 4; else it is removed.
Neither the bot's OnEnter nor the three hero call sites above write +0x7c (only 0x1225670 does), so for the jump and the air melee the component always
goes with the knock up. The host does that: the image is the knock up's (`Bot::KnockUp::comm`, new with every entry); a component the hero adds to a bot
that is in no knock up (`Bot::heroComm`) is found by the next entry (`KnockUpState::AddCommunicator`).

### 3. Hosted [run]
- `MeleeGuests::knockUpHero(ped, KnockUpCall, time)` and `knockUpPoint(ped, &active, &point)` (traversal.h): the one interface; `HostEnemies` runs the
  ported setters on the bot's image and gives the component's +0x5c / +0x6c. The bot's reads are the ported knock up's own (nothing of the state's env
  changed but `AddCommunicator`).
- `HostJumpToAirTarget`: the point is the component's (the port's 0x1242c70 reads +0x6c, where the bot will be at the top of its rise: round five's
  stand-in point "the ped's position raised by 1 m less its bounds centre" is deleted); the arrival time every message; the release at the exit.
  `JumpAirFrame::guests` (ported.cpp gives its `guests_`).
- air.cpp: `TargetKnockUp`, `MeleeAirReleaseTargets`.
The host's answers in MSM2's place, **[ours]**:
- **[ours]** the hero's handle in the component (+0x48) is 1 (read by nothing ported).
- **[ours]** the frame's order: the hero's writes come before the bot's Update of the same frame (the host's order: the traversal's step, then
  `HostEnemies::frame`). MSM2's order of the two is not read; on the rig the bot's rise is slower from the frame the jump is entered, as in the take (row 22).
- **[ours]** a ped the bot host does not hold (no reaction running) has no components: a write to it does nothing, the jump's point falls to the ped's own
  position (the port's branch without a component).
- **[ours]** the bounds centre of the launched ped stays 0.88 m above its feet (HostWam, as before): in the take the term (the target's bounds centre - its
  place - 1 m) grows from -0.083 to +0.13 m while the bot turns over in its clip (the driver's point y 4.129 -> 4.343 with the bot's top at 4.213), so
  MSM2's hero ends 0.13 m above the bot's feet and the host's 0.12 m below them.
- **[ours]** of HeroStateMeleeAir's processor OnExit at the exit into the fall only the targets' release runs (the host's fall keeps the processor image
  and ran none of that exit there before either: the manager's and the move's end come with the next move or the landing, as before this round).
- The setting of the value's clock (+0x50) is the bot host's game clock of its last frame.

**Test** [run] tests/host/jump_to_air_host.cpp, **56 checks** (35 before; the two of section 4 among them). The bot host draws from seed 2927 (`PadScript::reactSeed`, new): its launcher's
TimeToPeak is then the take's (0.507 s by the take's rise; found by a scan of 3,000 seeds). The take's rows are in the test (dev/jumptoair-1 5879 .. 6010,
heights above the ground 1.2126: wt_upd's and nav_hero's transforms; row 0 = host frame 110, the frame after the knock up's entry on both sides).

| | host | dev/jumptoair-1 |
|---|---|---|
| the hit to the knock up's entry | 9 frames (100 -> 109) | 9 (5870 -> 5879) |
| the entry to the hero's jump | 22 frames (jump_to_air_target@132) | 22 (5901) |
| rows 0 .. 21 (before the jump), largest difference | 0.0101 m | |
| rows 22 .. 49 (the jump, to the air melee's entry), largest difference | 0.0262 m | |
| height at frame 110 / 118 / 126 / 130 / 134 / 138 / 142 / 146 / 150 / 154 / 158 | 0.362 / 1.628 / 2.483 / 2.758 / 2.879 / 2.918 / 2.950 / 2.974 / 2.990 / 2.999 / 2.999 | 0.365 / 1.636 / 2.491 / 2.764 / 2.856 / 2.903 / 2.941 / 2.969 / 2.988 / 2.998 / 2.999 |
| the top | 3.000 m in frame 157, the state's last | 3.000 m, rows 46 .. 47 (the jump ends at row 47) |
| without A (the launcher alone) | the top 3.000 m in frame 139; 2.706 m at 157; bit 3 off at 161 | (no such launcher in this take) |
| the air hits | frames 177 / 205 / 244: the ped at **2.637 / 2.579 / 3.467 m** | rows 65 / 91 / 119: the bot at 2.714 / 2.243 / 2.743 m |
| the communicator's state | 0 before the jump, 2 in each of its frames, 4 after its exit into the fall, 3 after each air move's entry (158, 190, 223), 4 after the last one's exit (273) | not in the take (no hook on the component) |
So **with A the ped is held up for the hero as MSM2's bot** (within 0.026 m a frame to the air melee's entry) **and is up at each of the three air hits**;
without A the knock up is the plan's own (webthrow_host's launcher checks unchanged, 105). After the first air hit the host's ped is NOT MSM2's: it hangs
at 2.579 m for 26 frames where the take's bot sinks 0.35 m, and the second hit's reaction lifts it 0.99 m (the take: 0.78 m): item 2.
**Host mutants** (each alone, the test rebuilt and run): **14 made, 11 caught**: the arrival time goes nowhere (7 checks fail); no point from the
component (6); the jump's exit does not release (3); the air melee's enter does not write (1); its exits do not release (1); its exit into the fall does
not (1); the arrival written as a release (7); the writes never reach the knock up's image (7); the point never active (6); half the arrival time (4);
the release for every call (1). **3 survive**: the jump's exit releases before an air melee too (on the rig the fall always comes between the jump and the
air melee, so the release is right there); a component the hero added not found by the next knock up, and a release that adds a component (no scene has
a hero write to a bot that is in no knock up).

### Found on the way [run]
- On the rig the hero stands 0.18 m above the floor from the launcher's first frames (melee_synced@63: y 0.137 at 64, 0.180 from 70) to the end of the
  run, idle included (frame 340: y 0.180). jump_to_air_host's "ground" is his height in the frame before the jump for that reason (round five's test).
  The synced move's alignment lifts him and nothing puts him back on the rig's floor. Not looked into (the melee manager's files are another worker's this
  round); to check live: Trevor's feet after a launcher.

### 4. Item 2, the air combo's shape: what the communicator changed [run], what the take shows [take], what is NOT done
**The hero's travel after an air hit** (jump_to_air_host, the 15 frames after the first air hit, the ped alive and held up; 2 checks):
| | host before (round five, the ped falling away) | host now | dev/jumptoair-1 (after 5944) |
|---|---|---|---|
| the hero, furthest forward | 0.11 m | 0.285 m | 0.09 m |
| the hero, back from there | **0.5 m** | **0.080 m** | 0.05 m |
| the ped ahead of him at the hit -> 15 frames later | (falling) | 0.48 -> 0.86 m | 0.45 -> 1.0 m |
| the ped ahead of him at the second hit | | 0.80 m | 0.86 m |
So the 0.5 m back was the falling ped's doing: the next move's synced pair found its guest a long way below and behind. With the ped held up the hero
stays as MSM2's does. What still differs: 0.2 m more forward in the frames right after the hit (host frames 178 .. 184), not looked into.
Host mutants on these two checks: the arrival time goes nowhere: 13 checks fail (7 before the two were added); the writes never reach the knock up's
image: 15.
**Round two's "the manager's anchor falls back (1, 2) -> (1, 1) -> (0, 0)" is MSM2's own** [take: sam_solve's manager dumps, +0xbb4 kind / +0xbb8 mode]:
dev/jumptoair-1 has kind 1 mode 2 from the air move's entry (5929), kind 1 mode 1 at 5946 (two frames after the hit), **kind 0 mode 0 from 5947 to the
next move's entry (5955)**, then 1 / 2 again. With 0 / 0 the solved anchor is the hero's own place (its translation at frame N is the hero's position of
frame N + 1, x and z to the millimetre), so nothing pulls him anywhere: his travel is his clip's. Nothing to fix there.
**vf56 by frame in the take** [take: ma_vf56 / ma_motion / ma_space / ma_aligned, dev/jumptoair-1 5929 .. 5959]: the driver's +0x480 is 0x64 from the
entry (bit 2: the synced damage application's branch): 0x12462d0's input is the two speed records' travel plus the manager's motion (5929: the manager
(-0.001, -0.004, 0.011), the input (-0.010, -0.013, 0.200): the horizontal record's approach, 0.2 m a frame at first, 0.03 m at the hit); 0x12462d0
returns its input in every frame (no push); 0x36a1040 answers 0. The hit (0x1246980 at 5944) sets bit 0 (0x65) and clears the records: from 5946 vf56's
answer is the manager's motion alone, bit for bit ((-0.003, -0.050, 0.096), then z 0.048, 0.038, 0.026, 0.015, 0.001, -0.002, -0.006, -0.006; y about
-0.055 a frame), and 0x36a1040 answers 1 from 5947. 5945 (5971 .. 5972, 5999): the hit pause, vf56 zero, no manager call. The next move's entry (5955)
has 0xe4.
**The bot is carried along with the hero's approach** [take]: 5929 .. 5938 the bot moves 1.45 m along the hero's travel, keeping 0.725 m flat from him to
the millimetre, in its knock up (+0x10c 8 throughout); from 5939 he closes in to 0.45 m. The knock up's own travel is 0.025 m a frame. What moves the bot
there is not found ([inferred]: the two character controllers pushing apart; the move's processor ignores its targets only with +0x4e4 bit 0). On the host
nothing carries the ped: the hero flies in to it (0.47 m at the hit).
**The function replay, vf56's synced branch only** [run] tests/state/melee_air_replay.cpp, ctest `state_melee_air_replay`, on dev/jumptoair-1: **162
frames of vf56 with +0x480 bit 2 and a manager, 488 checks, 0 mismatches**: 154 frames give the take's answer bit for bit with the manager's motion
unscaled (the frames before the hits too: no frame of the take needs the manager's rate), 8 are the hit pause (zero). READ per frame: the driver's
0x488 bytes before, dt (the stack dump's +0x18), the magnitude (xmm3), the manager's motion (ma_motion's post of that frame; a hook's calls are
numbered by themselves, so the pairing is by the frame). Compared: the answer, the driver's tail after (+0x3a0 .. +0x488) and the vertical velocity
+0x25c. Also checked: 0x12462d0 returns its input in every call of the take (308). **Not replayed**: 153 vf56 frames of moves without a manager (the
last branch: the base displacement 0x12ed990 is not hooked), the snapping branch (no frame has bits 0, 2 and 3 clear with a manager), the scale by the
manager's rate (0x36a0970, the participant's time and the clip's time are not in the take: a frame that needed it would be counted "scaled" when one
scale explains its three components; none does), 0x1246ca0 and 0x1246980 (their dumps are in the take: not written). Replay mutants (in the port,
each alone): 6 made, **3 caught** (the horizontal record's travel not added: 25 mismatches, after the test's "scaled" path stopped accepting a scale of
1: it passed before; the vertical velocity not taken from the answer: 149; the vertical record's speed not kept: 11), **3 survive on this data** (the
rate's ramp from 0 s: no frame is scaled; the synced branch only without bit 0: the third branch gives the same without a push; a hit-paused frame
moving by the records: they are zero in the pauses, which follow a hit); round two's oracle catches the first, the other two were not run on it.
**NOT done: the bot between two air hits.** After the first air hit the host's ped hangs level (2.579 m for 26 frames: a knock up of PeakHeight 0 with
no AirCombatMotion) where the take's bot sinks 0.35 m with the hero, and the second hit's reaction lifts it 0.99 m (the take: 0.78 m).
**AirCombatMotion, what it would take** [exe]: 0xfaa950 is a getter (`*out = component +0xd8; return 1`). The component's own code (0xfaa180 ..
0xfaa960 read; it goes on past 0xfaaa00) writes +0xd8 only once, to 0, in its reset at 0xfaa211. Its functions 0xfaa600, 0xfaa960 and 0xfaaa00 are
called by the HERO's [cache+0x228] component (0x1052b40 and 0x1053a10, each about 155 lines of disassembly with 14 calls, both holding the class info
0xb215ce0), the one whose 0x1053150 is vf56's vertical offset, 0x10533b0 the hit's call of 0x1246980, 0x10536a0 / 0x1053560 the processor's OnEnter
calls and 0x10537b0 its OnExit call (all answered "nothing" on the host). So the bot's height step between air hits is set from the hero's air combat
component: one port of two components (eight hero functions 0x1052b40 .. 0x1053c10 with 53 calls, and the AirCombatMotion's 0xfaa180 .. about
0xfaac00), not a small one. Which function writes +0xd8 is NOT found (not one of the eight by a search for the store). It needs a take with both
hooked (below); ku_airstep has only the getter's answers.

### 5. Items 3 and 4: NOT started
HeroStateJumpOffTarget (TM +0x140 0x1108130, class 0xb2472b0): no spec and no plan written; round five's notes stand (entered at dev/jumptoair-1 8341
and 10252 out of ground melee states, JumpDodge about 20 frames later). BotStateWallFlop: not looked at.

### Shared files touched in round six
- gta/plugin/src/msm2host/traversal.h: `MeleeGuests`, 8 lines appended after `carryAbort` (the enum, `knockUpHero`, `knockUpPoint`).
- enemy.h: 5 lines after `carryAbort` (`knockUpHero`, `knockUpPoint`, `knockUpCommState`).
- enemy.cpp: one include; `Bot::heroComm` (3 lines after `knockUp`); the communicator's paragraph of the comment above `KnockUpState` (7 lines for 4);
  one line in `KnockUpState::AddCommunicator`; `KnockUpComm`, `HostEnemies::knockUpHero`, `knockUpPoint`, `knockUpCommState` (new, before
  `HostEnemies::pause`). Nothing in the join, `startReaction`, `genericReact`, `frame()` or `BotTargetFlags`.
- air.cpp: `MeleeAirEnterHost::TargetKnockUp` (3 lines for 1); `MeleeAirReleaseTargets` (new, above `leaveFall`); its call and the comment in
  `leaveFall`'s MeleeAir exit; its call with 3 comment lines in `checkMeleeAir`'s fall branch. air.h, air_motion.cpp: not touched.
- ported.cpp: `jumpAirFrameIn` (one argument). jump_to_air.h / .cpp: this branch's own files.
- tests/host/pad_run.h: `PadScript::reactSeed`, `PadScript::bots` and their two lines in `RunPad`. port/bot/CMakeLists.txt, tests/bot/CMakeLists.txt.

### A take for the lead (for the replay and the AirCombatMotion; not needed for item 1)
The plan of dev/jumptoair-1 again (the same `harness/fight.py` steps that gave the launcher, the jump and three air hits), with
`re/specs/enemyreact/air_melee_target.spec` + `jump_to_air_target.spec` + `knockup_env.spec` + data/scratch/claude/fight_min.spec and one new spec to be
written for it (NOT written this round): the manager's rate 0x36a0970 (callers 0x1245250-0x1245bd1), the three communicator setters 0x848f50 / 0x848f20
/ 0x848ef0, and the hero's [cache+0x228] component's 0x1052b40, 0x1053150, 0x10533b0, 0x1053560, 0x10536a0, 0x10537b0, 0x1053a10 with the
AirCombatMotion's 0xfaa600, 0xfaa960, 0xfaaa00. Whether any of them is a hot hook is not known: none has been run.

### The live check (not run: the lead's)
`gta/harness/combat_check.py --peds 1 --survive --launch 0.9 --launch-jump 1.05 --launch-wait 0.15 --presses 4 --gap 0.35 --tail 4` (the line of
round five). To see: `melee_synced`, `jump_to_air_target` 24 or 25 frames, `fall` a frame or two, then **`melee_air` for far longer than today's 32
frames** (on the rig three moves last 115 frames: 158 .. 273), no fatal line, no hand-back. In a strip: while Trevor jumps the ped does not come down: it
is at its top (about 3 m) when he arrives, and it is still up there, in front of him, at each air hit (today it falls away under him and the later
presses become a swing kick onto the ped on the ground; `swing_kick` may no longer appear). Known and not MSM2's: between the hits the ped hangs level
instead of sinking with him, and Trevor ends about 0.1 m below the ped's feet at his arrival (MSM2: 0.13 m above).

### Hand-over
Branch claude-combatfix on main 28dec00af, worktree clean, scratch cleared, nothing running. Next, in this order: (1) the live check; (2) the rest of the
function replay of section 4 (0x1246ca0, 0x1246980, the moves without a manager); (3) the hero's
[cache+0x228] component with the AirCombatMotion (the take above first); (4) HeroStateJumpOffTarget: spec and plan; (5) BotStateWallFlop.

### Tests run on the final tree [run; tools/capped.sh, exact names, ulimit -c 0; whole tree built]
- 37 of 37 pass: bot_knockupcomm_oracle (new), state_melee_air_replay (new), jump_to_air_host (56 checks), state_jump_to_air_target_oracle,
  state_jump_to_air_target_replay, air_melee_ped_host, airmelee_host, into_collision_host, state_melee_air_oracle, state_melee_air_enter_oracle,
  state_melee_synced_oracle, bot_knockup_oracle, bot_knockupnode_oracle, bot_knockup_replay_enemyreact-2 / -5 / -7 / knockupenv-2, webthrow_host,
  enemy_host, hit_audio_host, hit_pause_host, hit_effects_host, just_frame_host, melee_manager_host, melee_land_host, takedown_press_host,
  finisher_press_host, kick_host, webstrike_host, webshooter_host, airfire_host, swingkick_host, lockon_host, ground_host, aim_host,
  combat_events_host, wam_picker_replay.
- The heavy three, one at a time (CAPPED_GB=12, started at a load under 10), on the tree with the final air.cpp (after them only tests/ and docs
  changed; port/state/melee_air.cpp was changed by the replay's mutants and put back): air_host 189 s, airdive_host 115 s, state_air_motion 134 s: pass.
- Not run: the plugin's mingw cross build; anything in a game.

## Lead review of round six (claude, 2026-10-13)

Cherry-picked on main 05b6d8ba6 in data/worktrees/claude-phase1, where claude-audio-combat's rate controller had rewritten
jump_to_air_host's air checks meanwhile: one conflict in that test, both sets of checks kept (the air moves' clocks AND the ped's
height at each air hit); they pass together. Whole tree built; the plugin's cross build passes (gta.sh reload).
- [run] 36 of 36 exact names: bot_knockupcomm_oracle, state_melee_air_replay, jump_to_air_host, the jump's and the knock up's oracles
  and replays, webthrow_host, enemy_host, the press, web, melee and audio host tests, combat_camera_host, anim_rate_window_oracle.
  The heavy three were the worker's runs (air.cpp changed): not repeated by me.
- Lead mutant: `KnockUpCommArrival` refusing a state of 2 (`>= 2` for `> 2`): bot_knockupcomm_oracle fails; jump_to_air_host passes
  with it (the rig's first arrival finds state 0). Restored.
- Live (GTA, plaza), no fatal line:
  - c6-jta-20261013-092943 (`--peds 1 --survive --launch 0.9 --launch-jump 1.05 --launch-wait 0.15 --presses 4 --gap 0.35 --tail 4`):
    melee_synced 68, jump_to_air_target 26, fall 1, **melee_air 137** (a7-jta on main: 56; c5: 32 to 65), fall 32, jump_land_idle.
    In an 8-a-second strip: Trevor goes up, meets the ped at the top, the two stay up together through the hits, the last one sends
    the ped far off, Trevor lands on his feet. The follow camera still shows the empty plaza for three frames of the strip while he
    rises (the combat camera's lane).
  - c6-launch (a launcher alone on a survivor): as y25-launch. c6-two: dead at 1.09 and 1.87 s.
- Known and the worker's: between air hits the host's ped hangs level where MSM2's sinks 0.35 m with the hero (the hero's
  [cache+0x228] component and the bot's AirCombatMotion: eight functions, not ported, needs a take); 0.2 m more forward travel after
  a hit than MSM2. "The hero stands 0.18 m above the floor from the launcher's first frames to the end of the run" on the rig: to
  look at live (Trevor's feet after a launcher) before anything of the launcher is shown.
- Next: the air combat component (the take's spec first), HeroStateJumpOffTarget, the 0.18 m.

## Round seven, stopped early (2026-10-13): the take's spec committed and requested; the air combat component read; its port written, NOT built, NOT tested, NOT committed

Stopped by the lead (the workers were cut) about an hour in. No game was started. Marks: [exe] read in the disassembly, [run] run here, [inferred].
Nothing of the host changed; no test was run; the tree builds as main's (whole tree built once after the merge, before any edit).

### State of the branch
- `claude-combatfix` = main 0bcdf744c through a merge commit ed2284dd2 (the branch's round six commits are on main under other hashes; a rebase stops
  on them; the merge's tree is main's, `git diff main` empty), then e9a1f529c (the spec) and this log.
- Committed: `re/specs/enemyreact/air_combat_motion.spec` (41 hooks; `harness/msm2.py merge_specs` accepts it with air_melee_target.spec,
  jump_to_air_target.spec, knockup_env.spec and data/scratch/claude/fight_min.spec: 81 hooks) [run: the merge only].
- **Uncommitted work in progress, untracked in the worktree** (not in any CMakeLists, never compiled): `port/include/msm2/air_combat_motion.h`,
  `port/state/air_combat_motion.cpp`: the component's functions below, written from the disassembly on the component's 0xf0-byte image with an env
  (`AirCombatMotionEnv`: OwnerAlive, ActorPaused, NoDown, HasMover, MoverHeight, Remove).
- The take dev/aircombat-1 was asked of the lead (the five specs, the twelve-step airlaunch plan); its hook counts are the lead's to add here.

### What the air combat component does [exe]
AirCombatMotion (class info 0xb215ce0, 0xf0 bytes) is a component that gives a character a height step every frame from three curves. The hero's air
combat helper (the object at [cache+0x228]) builds 0x90 bytes of params from its config entry, adds the component to the HERO (0x1052b40: any older one
of his is removed first, the new handle goes to helper +0x50) and, when the target has the character component 0xad6ec60, copies the hero's params to
a new component on the TARGET (0xfaa600, flag 1: without the rate ramp). So both run the same curves from the same frame: that is what makes the two
sink together between air hits. Each side adds its own component's step +0xd8: the hero in HeroStateMeleeAirLocal vf56 through the helper's 0x1053150,
the bot in BotStateKnockUp's motion through the getter 0xfaa950 (the host's env answers "no AirCombatMotion" today: claude-yankport round twenty-five
[ours] 6).
- **A curve** (0x24 bytes: +0 acceleration, +4 its change a second, +8 the acceleration it stops at, +0xc a delay before the change starts, +0x10
  speed, +0x14 the speed it stops at, +0x18 height covered, +0x1c time run, +0x20 in use, +0x21 held). One step (0xfaa440): once the delay is over the
  acceleration moves by change * dt toward its stop and the MEAN of old and new is stored; the speed moves by acceleration * dt toward its stop; the
  step is the mean of old and new speed times dt. 1e30 means no stop.
- **The three curves** are read from config nodes by 0xfaaa00, three node types by vf1's hash: 0x7c95d2b7 (a height in a time from rest: acceleration
  2h / t^2), 0xafaab1f0 (a height in a time to rest: acceleration -2h / t^2, speed 2h / t), 0xafb071d8 (explicit: speed, acceleration, final
  acceleration, delay, time). In the params: curve A (+0x50) from the entry's +0x58 with flag bit 1; curve B (+0x74) from the entry's +0x68 with flag
  bit 0, held (+0x95) with flag bit 3 until 0xfaaca0 lets it go; curve C (+0x98) from a second entry's +0x20 with flag bit 2 (and the entry's +0x19).
- **The config entry by the combo's hit count**: the helper picks the entry with 0x1052f30 (a predicate over the config's entries) and the second
  entry by walking the config's list (0x107d240, 0x1ee2fc0) to the first whose +0x18 is at least the helper's hit count +0x68 (or the last). The hit
  (0x10533b0, called from HeroStateMeleeAirLocal's 0x1246980) calls the builder with flags 7 (3 when the hit's record has +0xd0 bit 0); the air melee
  processor's OnEnter calls 0x1053560 (flags 6, or 0x16 with its byte argument: curves A and C, no B) and 0x10536a0; its OnExit and
  HeroStateJumpOffTarget's OnExit call 0x10537b0 (helper flags and counts cleared, the component ended with 0xfaac80). [inferred] B is the hit's own
  lift and A / C the sink that grows with the hit count: to be read in the take's acm_curve / hac_pick dumps.
- **The frame** (0xfaacb0(comp, dt), called by the batch 0xfaa310 with dt * the actor's rate for each active component): step 0; removed when ended
  (+0xe5) or when its owner (+0x4c, the state that asked) is gone; nothing while the actor is paused (0x342a180) or dt <= 0; step = B + A + C;
  step = max(-|+0xc8|, step / dt) * dt (the largest fall speed: +0xc8 = max(-0xf2fd50(hero actor), the entry's +0x2c)); with the actor's 0xad6ec60
  component answering 0x3eeea0 (its +0x124 handle alive or its kind 0xe75b715a) the step is never downward; then, outside the end phase, the rate
  ramp by the mover's height (+0xc4 set and +0xc0 > 0): r = LinearStep(step + mover +0x6e0, +0xbc, +0xc0), r = sqrt(r), +0xdc = r,
  step = max(r * step, step): a sink slows near the ground. The target's copy has no ramp.
- **The end phase** (+0xcc, from the entry's +0x38 unless flag bit 4; +0xd0 hold, +0xd4 blend from the entry's +0x3c / +0x40): 0xfaac60 starts the
  timer +0xe0 with a new owner; the update removes the component once the timer passes hold + blend; 0xfaa7b0(comp, &out, gravity, speed, dt) gives
  the step during it (the component's own in the hold, then blended toward the ballistic (speed - |gravity| * 0.5 dt) dt, faster below 2 m of
  height when falling). Its callers are not read (the hero's fall after the combo, most likely).

### Addresses read [exe]
| address | what |
|---|---|
| 0xfaa180 | the class info's getter (0xb215ce0) |
| 0xfaa1b0 | vf0: the params to +0x48, step 0, rate 1, timer -1, the actor's 0xad6ec60 and MoverStandard (0xc22b320) handles to +0xe8 / +0xec |
| 0xfaa310 | the system's batch: for each component with flag bit 0 and not bit 1 of +0x25: 0xfaacb0(comp, dt * its +0x18) |
| 0xfaa380 | (comp, x): the rate +0xdc by the mover's height for x; returns max(rate * x, x). Callers not read |
| 0xfaa420 | a ramp cleared (0, -1, 0) |
| 0xfaa440 | one curve's step |
| 0xfaa530 | the constructor |
| 0xfaa600 | (hero actor, target actor, flags): the target's old component removed, the hero's params copied to a new one on the target |
| 0xfaa7b0 | the end phase's step; 0xfaa920: what is left of its hold |
| 0xfaa950 | the step's getter (knockup_env.spec's ku_airstep) |
| 0xfaa960 | a ramp from its node (0xd47b6d68 none; 0x52e7b3dd: node +0xc, +8) |
| 0xfaaa00 | a curve from its node (0xfaab60 / 0xfaabb0 / 0xfaac00 are the three types' bodies alone) |
| 0xfaac60 / 0xfaac80 / 0xfaaca0 | the end phase started / ended (removed without an end phase) / curve B's hold off |
| 0xfaacb0 | the update |
| 0x1052b40 | the helper's builder (helper, entry, entry2, target, owner, flags): read in full (above); only with helper +0x78 > 0 |
| 0x1053a10 | the second builder (helper, edx, r8d, r9d): its first 20 lines only |
| 0x1053150 | (helper, &out): out 0; with the hero's component, its step |
| 0x10533b0 | the hit: helper +0x5c / +0x60 / +0x64 and flag bits 0 and 2 (0x1053210), the picks, then 0x1052b40 |
| 0x1053560 / 0x10536a0 | the processor's OnEnter calls (0x10536a0 counts +0x7c when the target handle is 0 and ends in 0x1053dd0) |
| 0x10537b0 | the exit: flags bits 0 and 2 off, +0x64 / +0x5c 0, 0xfaac80 on the component, +0x68 / +0x7c 0 unless the mover's +0x6dc is negative |
| 0x1053990 | with flag bit 0: 0xfaaca0 on the hero's component and on the target's (+0x64) |
| 0x3eeea0 | the character component's answer for "no downward step" |
| 0x12f1340 .. 0x12f2547 | HeroStateJumpOffTarget (vtable 0x54573e0: vf10 0x12f1370, vf11 OnEnter 0x12f1390, vf13 OnExit 0x12f19b0 (read: it calls 0x10537b0), vf15 0x12f1a60 the message HeroStateJumpOffTargetAction, vf5 0x12f1c10) and its driver (batch 0x12f1c50; 0x12f1d10, 0x12f1d50, 0x12f1e30, 0x12f1f50, 0x12f1f90, 0x12f1fd0, 0x12f22c0): located and hooked, NOT read. 0x12f1110 before them is a platform transform |
Not read: 0x1052f30, 0x1053210, 0x1053dd0, the rest of 0x1053a10, the helper's config asset (which file of the install holds its entries).

### Not done (all of the round's items)
- Item 1: no oracle, no replay, nothing hosted; the heights table is round six's. Item 2 (the rig's 0.18 m, the bounds centre), item 3
  (HeroStateJumpOffTarget beyond the hooks), item 4: not started.
- [ours]: nothing new (nothing hosted).
- Shared files touched: none. New files: the spec (committed), the two port files (untracked).

### Next steps, in this order
1. Add `air_combat_motion.cpp` to port/state/CMakeLists.txt, build, and write `tests/state/air_combat_motion_oracle.cpp` after
   tests/bot/knockupcomm_oracle.cpp: random 0xf0 images against the exe's 0xfaa440, 0xfaacb0, 0xfaa380, 0xfaa7b0, 0xfaa920, 0xfaaa00, 0xfaa960,
   0xfaac60 / 0xfaac80, with `o.exe.patch_jump` stubs for 0x29bd7b0, 0x342a180, 0x3eeea0, 0x29ba570 (as tests/bot/knockup_oracle.cpp patches
   them); cases AT every threshold (the delay equal to dt, an acceleration or speed exactly at its stop, 1e30 and NaN stops, the timer at hold and at
   hold + blend, |blend - hold| at 1e-4, +0xc0 at 0); then hand mutants. The NaN paths of `Limited` are the least certain part of the port.
2. On dev/aircombat-1: replay acm_update (the image before, dt in xmm1, the image after; NoDown from acm_nodown; the mover's height only from the
   rate +0xdc), and read hac_pick / hac_cfg_at / acm_curve / acm_init for the entries, the nodes and the params of each hit.
3. Port the builder 0x1052b40 (and what 0x1053a10 turns out to be) with the config read from the install through assets::ConfigNode; host the hero's
   component (air.cpp: vf56's vertical offset, the hit's call, the processor's enter and exit calls, all "nothing" today) and the bot's copy (the
   hosted BotStateKnockUp's env answer for the AirCombatMotion, enemy.cpp's `KnockUpState`); host test: the ped's and the hero's heights per frame
   through the three air hits against dev/jumptoair-1 (today: the ped level at 2.579 m for 26 frames, the take's bot 0.35 m down; the second hit
   +0.99 m against 0.78 m).
4. Items 2, 3, 4 as the round's brief has them.

## Lead note to round seven's hand-over (claude, 2026-10-13)

The round was stopped early on the user's word (workers cut to two, both Sonnet 5.5); what it has is the spec, the reading above and
two untracked files left in data/worktrees/claude-combatfix (`port/include/msm2/air_combat_motion.h`, `port/state/air_combat_motion.cpp`:
never compiled, no oracle).
- Take **dev/aircombat-1** recorded by the lead: the five specs of the request (air_combat_motion.spec at e9a1f529c, air_melee_target,
  jump_to_air_target, knockup_env, fight_min), the twelve-step airlaunch plan; the hook DLL took every hook (the 7-byte leaves
  included); 60 fps; 8447 frames. Call counts by harness/take_calls.py: JumpToAirTarget 1, MeleeAir 5 entries, ma_hit 2; acm_update
  469, acm_nodown 204, acm_blend 30, acm_curve 16, acm_init 15, acm_end 9, acm_ramp 9, acm_copy 6, acm_end_begin 1; hac_step 55,
  hac_cfg 22, hac_pick 16, hac_exit 14, hac_3210 13, hac_set 9, hac_cfg_at 9, hac_3dd0 7, hac_enter_b 7, hac_hit 6, hac_f154 5,
  hac_enter_a 3; ku_airstep 486, ku_impact 2; jta_tm138 1. **No jot_* call**: no HeroStateJumpOffTarget in this take. So it has one
  jump to a launched enemy and air hits with the component on two actors (acm_copy 6), which is what item 1 asked for; which frames,
  I have not read. The airlaunch log's heights: +0.70, -0.73, +1.11, +1.15, -0.03, +1.81, +1.67, +0.71, +1.11, -1.38, +1.53, +1.11 m
  at frames 3721, 4177, 5054, 5461, 5919, 6622, 6874, 7888, 9093, 9556, 10405, 10880.
- Live fact for item 2: the rig's "hero 0.18 m above the floor after a launcher" does not show in the game (c6-launch: Trevor's root
  z 30.682 before, 30.692 after).

## Round eight (Sonnet): the air combat helper (2026-10-13)

Ported, oracled, replayed on dev/aircombat-1 and given a config reader. Nothing hosted (the next round). Marks: [run] a test run here, [read] read in the
disassembly. Commits on claude-combatfix: 6f5c764a2 (port + oracle), fed4a9364 (config reader), 20b104b07 (replay), 72a1f4f11 (install replay),
94b90ee4a (unread-field check). `air_combat_motion.cpp` was not changed (no oracle showed it wrong).

### What is ported (port/include/msm2/air_combat_helper.h, port/state/air_combat_helper.cpp) [read]
The helper is its 0x90-byte image (offsets in the header) plus an `AirCombatHelperEnv` for the engine's callees. Config entries are structs
(`AirCombatMoveEntry` = AirCombatMoveMotionEntry 0x90 bytes, `AirCombatCountEntry`, `AirCombatConfig`).
| exe | port | what |
|---|---|---|
| 0x1052b40 | AirCombatBuildParams + AirCombatSet | params (all zero but: +0 helper+0x1c, +4 owner, +0x78 -1.0, +0x80 **-1e30** (0x52fb464; the update takes |.|)); with an entry: flags with bit 2 dropped when the entry's +0x19 is clear, B (bit 0, held +0x4d with bit 3), A (bit 1), +0x80 = max(-F154(hero), entry+0x2c), end phase (+0x84 1, +0x88 hold, +0x8c blend) unless bit 4 or entry+0x38 clear, cushion = the entry's unless its type slot (+0x80 -> +8) is the Base class, then the config's default (+0x58), C (bit 2) from the count entry. Set: only above helper+0x78 > 0; old component removed, new one added (handle to +0x50), copied (flags 1) to a target that has the character component 0xad6ec60 |
| 0x1052f30 | AirCombatPick | override list first (helper+0x58's object, 0xfe1060), then the config's MoveMotionData: enabled (+0x18), (+0x1c < 0 or >= hit count), (+0x20 < 0 or <= hit count), not (helper flag bit 2 and entry +0x24), then the matcher. Index to the slot (-1 none; between the lists too; nothing written without a config) |
| 0x1052a90 | AirCombatRecordMatcher | the WAM kind (0x5cee4230) through the record (0xfbd800); other kinds never match. The Named kind's closure 0x1052af0 (0xe04e6c2f, used by 0x1053100) is NOT ported (0x1053100 leaves its r8 / index slot unset) |
| 0x1053210 | AirCombatTargetFlag | bit 29 of the target's component 0xb2173d0 +0x108 or +0x10c |
| 0x10533b0 | AirCombatHit | hold bit (helper flag 0 -> +0x5c record, +0x60 -1), +0x64 target, flag bit 2 from 0x1053210, pick (+0x70), count entry (+0x74), builder with flags 7 (3 when the byte is 0 and record +0xd0 bit 0) |
| 0x1053560 | AirCombatEnterA | (owner, byte): only with flag bit 0, a record and [rec+0x90]+0x1f2 == 0; builder with target 0 and flags (byte << 4) + 6 |
| 0x10536a0 | AirCombatEnterB | (record): bit 0, +0x5c, +0x60 -1, +0x64 = rec+0x60 if rec+0x68 > 0, flag bit 2, then (no target and [rec+0x90]+0x451 == 0): +0x7c++ and +0x80 = config+0x34, else +0x7c = 0; pick without a slot; 0x1053dd0(entry's +0x28, or 1) |
| 0x1053dd0 | AirCombatAddMoves | n to +0x68 and +0x6c, each clamped at 0; with flag bit 2 and the config's +0x30 (ResetMoveCountForFlyers): +0x6c += n, +0x68 = 0 |
| 0x10537b0 | AirCombatExit | flag bits 0 and 2 off, +0x64 and +0x5c 0, 0xfaac80 on the component, +0x68..+0x6f and +0x7c..+0x83 zeroed unless 0 > [[owner+0xf8]+0x6dc] |
| 0x1053150 | AirCombatStep | the component's +0xd8 (0 without) |
| 0x1053990 | AirCombatReleaseB | with flag bit 0: 0xfaaca0 on the hero's component and the target's |
The count entry walk (hit and enter A): the first of MoveCountData whose MaxHitCount >= the hit count (signed), or the last (`AirCombatCountIndex`).
**Not ported:** 0x1053a10 (the second builder: **not reached in the take**, hac_set2 has 0 calls; 8 callers in other states: 0x11cd700, 0x12279f0, 0x122b400,
0x1230160, 0x127ea20, 0x129b9d0, 0x129e8e0, 0x12b17c0; only its first 20 lines were read before and now ~50, it loops over a list with 0x1ee3010 and builds
a params image at rbp-0x69 with other flags), 0x1053810 (the dodge states' Cache228 call), 0x1053100 (above). 0x1053990 is not reached in the take either
(hac_3990: 0 calls); it is ported from the disassembly and checked by the oracle only.

### The config (port/assets/air_combat_config.cpp, msm2/air_combat_config.h) [read, run]
`LoadAirCombatConfig(archives)` reads configs/hero/hero_air_combat.config through assets::ConfigNode; `AirCombatConfigUnread(content)` lists fields it does not
look at (editor strings and the WAM selectors excepted). The header is in port/include/msm2 like the other readers' (the brief said port/assets).
Reflection (re/reflect.py) gives the members; the defaults are the classes' vf10 [read]: AirCombatMoveMotionEntry 0x1ee38f0 (Enabled 1, ApplyMoveCountMotion 1,
+0x1c = +0x20 = -1, IgnoreVsFlyers 0, MoveCount 1, MaxFallSpeed -1000, its FallStateOverride 0x1ee3a20: Apply **1**, MaxDuration 0, BlendOutDuration 0.5),
HeightEaseIn / Out 0x1ee3810 / 0x1ee3840 (Enabled 1, Height 0, TimeToHeight 0.5), Gravity 0x1ee37b0 (Enabled 1, rest 0), GroundCushionSimple 0x1ee3770
(1.5, 1.0), MoveCountEntry 0x1ee3880 (MaxHitCount 0), HeroAirCombatConfig 0x1ee3a50 (+0x30 ResetMoveCountForFlyers 0, +0x34 2.0). An absent GroundCushionData is
the slot's default type, the Base class (the take's entry dump: +0x80 -> hash 0x6b5f93c6), so it takes the config's default cushion, itself a Base object:
no ramp. Type hashes are NameHash of the "Type" strings (equal to re/hashname.py's in the test). The reflection names MinMoveCount (+0x1c) and MaxMoveCount
(+0x20) behave the other way round in 0x1052f30 (+0x1c is the upper bound); the install holds neither key, so the names are unverified.

### Tests [run]
- **state_air_combat_helper_oracle**: 1,000,000 cases, 41,366,180 checks, 0 mismatches (the 10 functions on random images, random configs built as the port's structs and
  as the exe's memory, stubs for the engine callees with call logs: the logs, the helper image, the params handed to 0x28a42c0 (all but the stack padding
  0x2a, 0x2b, 0x4e, 0x4f, 0x72, 0x73, 0x7d..0x7f, 0x85..0x87), the pick's index and entry, the step and the flag). Thresholds drawn often: hit count at 0, 1,
  INT32_MAX / MIN and each entry's two counts and each count entry's MaxHitCount (value, +-1), the fall speed at -(hero's) and both float neighbours, 0 / -0 /
  nextafter(0) for the mover's +0x6dc, counts to 0 and 1 and wrapping. Ran: builder 850,146 (650,890 with an entry, 333,292 copied to a target; B in use 162,453,
  A 162,462, C 114,917; end phase 227,424), picks found 283,543 (24,007 in the override list). Stubs, not the exe: 0x107d240, 0xfe1060, 0x29bd7b0, 0x29ba570, 0x28a42c0,
  0x28a8970, 0x29bd860 / 0x29bea20, 0xfbe2c0, 0xfbd800, 0xf2fd50, 0xfaa600, 0xfaac80, 0xfaaca0; the exe's own: 0xfaaa00, 0xfaa960, 0x1ee2fc0, 0x3098730 and the vf1 stub of the nodes.
  Not covered: a null config in the builder / enter B / add moves (the exe dereferences it; the port too), the engines's handle tables.
- **Mutants** in air_combat_helper.cpp: 34, each built, run on 200,000 cases and the output read (the first run had 5 survivors: 2 in enter A, which the oracle did not reach because the held record's handle was random: fixed, now caught; 3 equivalent, below): 31 caught (the oracle's first mismatch printed for each; e.g. count1c `>=` as `>` 182,024 mismatches, hero fall not negated 158,576,
  default fall +1e30 170,149, enter A byte shift 4 as 3 5,476, flag bit 29 as 28 54,771). **3 survivors, all equivalent:** `hits > 0` as `>= 0` and `moves > 0` as `>= 0`
  in 0x1053dd0 (a 0 either way), and the missing -1 write before the second list in the pick (overwritten by the found index or the final -1; only a memory observer in
  between could see it).
- **state_air_combat_helper_replay** on dev/aircombat-1: 178 checks, 0 mismatches. 6 hits, 3 enter A, 7 enter B, 14 exits, 7 stand-alone 0x1053dd0 (also inside enter B),
  9 builder runs: the params built from the take's entry bytes and node dumps equal the hero's acm_init params bit for bit (9 of 9, padding masked), 6 copies to the
  target, one component added per run; 55 hac_step answers equal the +0xd8 of the last acm_update of the component the helper's +0x50 names. Replay mutants (same 34, same
  run): caught by the replay: exit zeroing only the hit count (3), max as min (5), hero fall not negated (5), end phase bit (3), held bit (2), default fall (4), enter A byte
  shift (3), enter B counter (4), hit's -1 mark (3). The other 25 are invisible to the take (the oracle catches them): its picks have the defaults -1 / -1, no
  flyer, no wrap.
- **state_air_combat_config_replay** (same executable, `--install`; needs MSM2_DIR or ~/Games/MSM2): 519 checks, 0 mismatches. The config read from the install: 28 entries,
  4 count entries, ResetMoveCountForFlyers 1, NoMeleeTargetMoveCountResetTime 2.0 (equal to the take's config object). For each window the entry is the install's at the
  index the exe left in helper +0x70 (enter B: the first equal one), equal field by field to the take's dump of the exe's entry (MoveCount 1 and 2 entries, the Base
  cushion type, the nodes' types and values, FallStateOverride defaults), the count entries visited equal to the install's, and the params built from the INSTALL's
  entry and count entry (the count entry from the ported walk over the install's counts) equal acm_init, 9 of 9. 0 fields unread. Config mutants (key names and
  defaults, 12 + 8 runs read): caught: curve Enabled default, MaxHitCount key, BlendOutDuration / MaxDuration swap, ResetMoveCountForFlyers, NoMeleeTarget time, MoveCount
  key (the pick died), and by the unread-field check: InitialGravity, ApplyMoveCountMotion, MaxFallSpeed, MinDistanceToGround, Height, BlendOutDuration, Enabled keys.
  Survivors: **a default the take does not use**: TimeToHeight 0.5, Simple cushion's 1.5 (the picked entries set their own), the key "MinMoveCount" (absent in the file).
- Exact ctest runs on the final tree: state_air_combat_helper_oracle, state_air_combat_helper_replay, state_air_combat_config_replay, state_air_combat_motion_oracle
  (1,000,000 cases, 25,000,000 checks), state_air_combat_motion_replay (770 checks): all Passed. Whole tree built.

### What the take cannot tell
- The hit record (0xfbe2c0's object) is not dumped: its +0xd0 bit 0 (flag 3 vs 7), +0x60 / +0x68, [+0x90]+0x1f2 / +0x451 are those the helper's output implies in the
  replay; the WAM selector match (0xfbd800) is "the entry the exe picked"; entries before the picked one are placeholders, entries the exe did not pick are not dumped, so the
  filters (+0x1c / +0x20 / +0x24) and the matcher order are checked for the picked entry only; the oracle checks them in general.
- helper +0x58 (override list) is 0 in every call; +0x78 is 1 whenever the builder ran (what writes it is unknown).
- 0x1053a10, 0x1053990, 0x1053810 and the Named closure are not in the take. Only 3 distinct builds: curve B with an entry (7927, 7954), no entry (zero curves), enter A
  (zero curves with an end phase). Count entry 0 only ever (hit counts 0..2): MoveCountData[1..3]'s Gravity values are not exercised; the cushion Simple never.

### Not sure of
- The pad bytes of the params (the exe leaves its stack's): the port writes 0; the hero's component copies them (vf0 memcpy) but nothing reads them.
- The Overrides path (who sets helper +0x58, "Temporarily add or replace MoveMotionData entries in the HeroAirCombatConfig", string at 0x5bd28b0, caller at 0x2588190) is in the port
  and the oracle only.
- Named moves' `key`: the reader uses NameHash(MoveName); the exe compares node +8 with a hash its caller passes (0x1053100); no Named entry in the take.

### Hand-over for the hosting round
Env mapping (the host's `AirCombatHelperEnv`): Config() = LoadAirCombatConfig once (assets); Record(handle) = the melee manager's move image (`MeleeManager::MoveOf`, 0xfbe2c0,
melee_manager.h:212; fields +0x60 target handle, +0x68 count, +0xd0 flags, [+0x90]+0x1f2 / +0x451); WamMatches = 0xfbd800, already ported in port/bot/react_graph.cpp:51 (move, attack);
HeroFallSpeed = 0xf2fd50 (the tracker component 0xb1f3990's +0x154, 50 without); TargetFlags = the WAMTarget's +0x108 / +0x10c (the host has `TargetWamFlag`, air.cpp ~2716);
TargetHasCharacter = the ped has the character component 0xad6ec60; AddComponent = AirCombatMotionInit on a host-held 0xf0 image (handle = its +0x1c); CopyToTarget =
AirCombatMotionParamsForTarget(hero comp, 1) then AirCombatMotionInit on the target's image; Remove / End / ReleaseB = AirCombatMotionEnd / ReleaseB / remove on the images
by handle; ComponentStep = AirCombatMotionStep; MoverField6dc = the hero mover's +0x6dc. Every frame the system batch 0xfaa310 must call AirCombatMotionUpdate(comp, dt * the actor's
rate, env) for each live image, before the states read their steps.
Calls from the states (the port's envs already name them; all "not hosted" today):
- HeroStateMeleeAirLocal's hit handler 0x1246980: `MeleeAirHitCalls::VerticalHit(move, target, f1c)` (state_melee_air.h:189) = `AirCombatHit(helper, move, target, f1c, 0, env)`;
  host: gta/plugin/src/msm2host/air.cpp `AirDriver::meleeHit`, the `Calls::VerticalHit` stub (~3642).
- The air melee processor's OnEnter: `Cache228Move(move, self)` (state_melee_air_enter.h:80) = `AirCombatEnterB(helper, move, env)`; `Cache228NoTarget(self, notTargetless)` (:81) =
  `AirCombatEnterA(helper, self, notTargetless, env)`; host air.cpp ~2714. Order in the take: enter B (picks, 3dd0), then enter A (builder).
- OnExit (processor, and HeroStateJumpOffTarget's): `AirCombatExit(helper, env)`; host air.cpp ~2140 (comment "[cache+0x228]'s 0x10537b0"), plus melee_synced / swingkick's `VerticalReset`.
- vf56: `VerticalOffset(float*)` (state_melee_air.h:157/210) = `*dy = AirCombatStep(helper, env)`; `VerticalMode()` (air.cpp ~3583) = the image's +0x7c.
- The helper image (0x90 bytes) needs +0x10 (hero actor), +0x1c (handle), +0x78 = 1 (the take's value), +0x70/+0x74/+0x80 start as the exe's constructor leaves them (+0x70 0x80000000, +0x74 -1, +0x80 0 in the take's first call; the constructor was not read).
- The bot side: enemy.cpp `KnockUpState::AirCombatMotion()` (~line 419-434, the stand-in at 419) returns the bot's image (`AirCombatMotionBytes*`); it exists only after CopyToTarget.
Check on the host: the ped and hero heights per frame through the three air hits against dev/jumptoair-1 (ped level at 2.579 m for 26 frames today; the take's bot 0.35 m down).

## Lead review of round eight (claude, 2026-10-13)

A Sonnet 5.5 round, ports only. The branch's seven commits after its merge of main cherry-picked on main 3a090b842 (the branch
itself still carries round six under other hashes: pick by `git rev-list --no-merges <its last merge>..claude-combatfix`).
- [run] state_air_combat_helper_oracle (1,000,000 cases), state_air_combat_helper_replay, state_air_combat_config_replay (the params
  built from the INSTALL's hero_air_combat.config equal the take's, 9 of 9) and the motion's oracle and replay pass.
- Lead mutants, output read: the count entry by `<` its MaxHitCount and curve C on flag 2: the oracle fails each (the replays do not:
  the take uses only count entry 0, as the round says); the end phase's blend read from MaxDuration: state_air_combat_config_replay
  fails.
- Open for hosting (the round's list is the plan): the helper's Env on the host, the component's update once a frame before the states
  read their steps, the four call sites in air.cpp, the hosted BotStateKnockUp's env answer; the helper image's constructor is not
  read; 0x1053a10 and the by-name pick are not ported (not reached in the take).

## Round nine (Sonnet): the air combo's height motion on the host

Marks: [run] run here, [read] read in code or in a take's dump, [take] a recording's value, [ours] the host answers what MSM2 computes elsewhere. Merged main first
(one conflict, this log: main's side). Commits: f6dc971be (the host), then two test commits. Not merged by me.

### What calls what [read]
New `gta/plugin/src/msm2host/air_combat_host.h` (header only, `AirCombatHost`; owned by `Ported`, built after `HostWam` from the install's archives; the config
`configs/hero/hero_air_combat.config` is read once in its constructor, the WAM selectors of its 12 WAM entries from the same file). It implements
`AirCombatHelperEnv` (the round-eight hand-over's mapping: Record = `HostWam::move`, WamMatches = 0xfbd800 on the entry's selector, HeroFallSpeed = the tracker's +0x154 as
`AirFrame::terminal`, AddComponent / CopyToTarget / End / Release on a handle table, MoverField6dc = the mover's +0x6dc) and, per component, `AirCombatMotionEnv`.
- Hero: `Ported::step` after `wam_->update()`: `airCombat_->frame(dt, air_.driverLive(), heroHitPaused, trkF(0x154), mover_)` = the system batch for the hero's component
  (before the states read it). air.cpp: `MeleeAirHitCalls::VerticalHit` -> `hit` (0x10533b0); `MeleeAirEnterHost::Cache228Move` / `Cache228NoTarget` -> `enterMove` /
  `enterNoTarget` (0x10536a0 then 0x1053560); the exit (0x10537b0) at the three places the host leaves HeroStateMeleeAir: `leaveFall`'s processor-OnExit branch (the comment
  near 2140), the chained next move in `enterWindup` (the old processor's OnExit), and the exit into the fall in `checkMeleeAir`; `MeleeAirCalls::VerticalOffset` -> `step`
  (0x1053150), `VerticalMode` -> helper +0x7c; `EnterEnv::AirCombatMotion` -> the hero's image (FallOnEnter keeps it for its end phase), `DriverExitEnv::ReleaseHandle` removes it.
- Bot: `MeleeGuests::setAirCombat` (set by `Ported::setGuests`); `HostEnemies::frame` updates the bot's component right after its hit pause is known (`held` is "actor
  paused") and before its states; `KnockUpState::AirMotionHandle / AirMotion / AirMotionStep` answer from the table (the state's +0x114 handle). Nothing else of enemy.cpp.
- A component made in a frame is first updated in the next one [take dev/aircombat-1 acm_update: copy at 7927, both components' first update at 7928, paused].
- Test access: `Traversal::airCombat()` (null by default) and `PadScript::hero` (a callback after each frame with the traversal).

### Heights [run] (jump_to_air_host, the new case with the take's taps 150 / 176 / 208: hits at 173, 199, 226, 26 and 27 frames apart, the take's 26 and 28)
| | today (a7be62c0e) | now | dev/jumptoair-1 |
|---|---|---|---|
| ped, first hit -> second hit (26 frames) | 2.768 -> 2.738 m (-0.030) | 2.768 -> 2.422 m (**-0.346**) | 2.714 -> 2.243 m (-0.471) |
| ped's steps after the hit | 0 (hangs level) | the curve's (-0.0322, -0.0300, -0.0278 ... m, 1/60 s), from step 3 on | dev/aircombat-1 and jumptoair-1 rows 69 .. 76: the same sequence |
| ped after the component is gone | level | -0.01222 m a frame (-0.73 m/s) constant | aircombat-1 vy -0.74 constant; jumptoair-1 -0.0147 a row |
| ped at the third hit | 3.646 m | 3.354 m | 2.743 m |
| hero, first hit -> second hit | 2.633 -> 2.098 | unchanged (2.633 -> 2.098) | 2.887 -> 2.089 |
Tolerance reached: the ped's sink in the window within 0.13 m of the take's (27 % short), not "a few cm". Why: (1) the host's reaction takes the component's steps from curve step 3 on (aircombat-1: step 2; jumptoair-1:
step 0 or 1): the three largest steps (-0.088 m) go to the old knock up's parabola; that is the reaction's start timing (pre-existing, the hit pause / join), not this round's;
(2) the take's fall after the component is -0.0147 m a row against -0.0122 (its rows run 0.0168 s on average, and its last component step differs); (3) 1/60 s frames against the take's.
The pair (ped - hero) changes +0.19 m from hit 1 to hit 2 on the host and +0.33 m in the take: the hero's side is **not** this round's change: the hero's vf56 is in its
synced (manager) branch in every one of these moves, which does not read the component (round six's replay: the answer is the manager's motion alone, bit for bit); in the take the
hero sinks -0.055 a frame for 10 frames after a hit, the host's manager motion -0.033 (the difference, 0.022, is about the component's mean step -0.023: **[inferred]** coincidence or
the manager's alignment following the guest; not found). The ped's second-hit lift is +0.98 m (take +0.78) as before, and the host's ped then stays at 3.40 m
(the pull to the hero's height holds it) where the take's sinks -0.0125 a row: the third hit meets it 0.6 m too high. Both open.
The component's own curve is exact: the ped's per-frame dy equals the closed form of curve B (-2 m/s, 8 m/s^2) to 0.5 mm for 6 frames.

### Test [run]
`tests/host/jump_to_air_host.cpp` (case "X up there as the take's hero": the 30 checks every case with taps makes plus 10 new ones: the taps make the take's spacing; the helper's pick is the install's entry 1 for each move and the hit count
1, 2, 3; the copy exists in the hit's frame with step 0, from the next frame until the hero's move ends (10 frames; take 11), curve B in use, owner not checked; the hero's component stands in his hit pause
and steps the same curve; the ped's dy are the curve's steps; the sink between the hits within 0.15 m of the take's; then constant fall). All 56 earlier checks unchanged, the launcher's rise within 0.015 m a frame.
**On today's code (air.cpp at a7be62c0e, everything else as now) it FAILS 7 checks** (pick -2147483648 / count -1, hit count 0, no ped component, hero steps, dy, sink -0.030 m, fall) [run, output read].
Exact-name ctest on the final tree: jump_to_air_host, enemy_host, hit_audio_host, into_collision_host, webthrow_host, takedown_press_host, airfire_host, state_air_combat_motion_oracle / _replay,
state_air_combat_helper_oracle / _replay, state_air_combat_config_replay: all Passed. Also Passed: airmelee_host, air_melee_ped_host, combat_events_host, lockon_host, melee_manager_host,
melee_range_host, webshooter_host, webstrike_host, webwhip_host, hit_pause_host, finisher_press_host, kick_host, melee_land_host, combat_camera_host, dodge_host, ground_host, air_host (196 s), airdive_host, airtrick_host.

### Mutants [run, each output read] (jump_to_air_host, one alone)
- hero frame update removed: caught (hero steps). pause ignored by every update: caught only after I added "the hero's component stands in the frame after the hit" (first run: 0 fails, a survivor; fixed).
- target's copy missing: caught (6). step's sign: caught (4). exit never called (all three sites): caught (4). target comps not removed at the exit: caught (4). WAM selector ignored (every move matches entry 0): caught (7).
- bot's AirMotionStep always false: caught (4).
- **Survivors**: (a) the born-frame skip removed: no scene reaches it (the bot's frame skips the creation frame by itself; the guard is for order); (b) the hero's `VerticalOffset` forced to 0: the hero's vf56
  manager branch never reads it in these scenes (a hit on the host always has a target and so a manager); the call is wired from the disassembly and the round-eight replay (55 getter answers), not exercised on the host.

### Ours
The owner (a state handle) is "the hero's air driver is live"; the copy is removed at the hero's exit (aircombat-1: the target's component is not updated again after the hero's, which is updated once more, ended; what removes it is not read);
the helper's counts are zeroed while the mover's ground clock is above 0 (the ground states' VerticalReset, melee_synced / swing kick, is not hosted); handles are counted here; the WAM selectors and the tag-name table (enum 0x2647efd) are read/embedded here;
a ped without a bot has no component; +0xe4 = 1 on the copy [take: set from the first update on].

### Not sure of
The copy's +0xe4 (set by 0xfaa600 or after); who removes the copy at the exit; the hero's extra sink in the manager branch; `0x1053990` (curve B's release) is wired in the Env and never called.

### Open
The hero's fall does not use the end phase (0xfaa7b0 `AirCombatMotionEndStep` has no caller in the ported fall driver): the component lives its 0.566 s and nothing reads it; the ground states' helper exits; the second hit's lift (+0.98 against +0.78) and the pull that holds
the ped; the hero's manager-branch sink (-0.033 against -0.055 a frame); the reaction's start timing (three curve steps lost).

### Live check for the lead
`gta/harness/combat_check.py --peds 1 --survive --launch 0.9 --launch-jump 1.05 --launch-wait 0.15 --presses 4 --gap 0.35 --tail 4` (the c6-jta line: launcher, A twice, X x4; the third press lands the third hit).
To read in combat.csv: `host` = melee_air for the hits, `melee_move` / `melee_targets`, `y` (the hero), and the `enemy` column: `ped:phase:clip:x/y/z(MSM2 world):x/y/z(GTA)...` - the **second number of the first x/y/z is the ped's
height**. Expected: after the first air hit the ped's height falls about 0.3 m over the next 25 rows (before: level), the first 10 rows -0.03 .. -0.012 m a row, then -0.012 m a row; the hero's `y` as before.

## Lead review of round nine (claude, 2026-10-13)

A Sonnet 5.5 round. Its five commits after its merge of main cherry-picked on main 820f83d5e, whole tree built.
- [run] 21 exact-name tests pass (jump_to_air_host with the new case, the air and enemy hosts, the five state_air_combat_* tests).
- Lead mutants, output read: the bot's component at half the frame time: jump_to_air_host fails. **The bot's component not paused in
  the bot's own hit pause (`updateBot(..., false)`): every check passes.** The round's pause check is the hero's; nothing checks the
  ped's height standing through its own hit pause. Open for the next round.
- What the round reached, in its own numbers: the ped now sinks 0.346 m between the first and second air hit (was 0.03; the take
  0.471), its steps the -2 m/s, 8 m/s2 curve to 0.5 mm. Not reached, and said so: the hero's side (vf56's synced branch reads no
  component on the host: his sink is 0.033 m a frame against the take's 0.055), three curve steps lost to the reaction's start
  timing, the second hit's lift (+0.98 against +0.78 m), the end phase in his fall.
- [run] Live aircombo9-20261013-132215 (launcher, jump, four X): no fatal. Between the first and second air hit the ped now sinks with
  Trevor (ped 3.01 -> 2.48 m above the floor over 43 rows, Trevor 2.89 -> 2.34): they stay within 0.15 m; before the round the ped
  hung level. After the second hit the ped is lifted to 3.45 m and Trevor climbs past it to 3.93 m (0.7 m above it at the third hit),
  and at the end he hangs at 3.31 m for 30 rows before he falls: the round's open items (the second hit's lift, his side of the sink,
  the end phase), seen live. Merged as an improvement; the air combo stays in wip/.

## Round ten (Sonnet): the hero's height through the air combo and its end

Marks: [run] run here, [read] read in code or in a take's dump, [take] a recording's value, [ours] the host answers what MSM2 computes elsewhere. Merged main first (one conflict, this
log: main's side). Commits: 874e4fdb5 (air.cpp, air.h, air_combat_host.h, enemy.cpp, enemy.h, melee_manager.cpp, melee_manager.h, traversal.h), then tests/host/jump_to_air_host.cpp
(647a50abd, 890044ff1, afe939881) and the header's comment (545945ba5). Nothing in port/ changed: no new port, so no new oracle; the end phase's function (0xfaa7b0) and the fall's
vf60 that calls it were ported and verified in rounds seven to nine, and only their host answers were missing.

### What the takes say [take]
The rig's hero stands with his transform's feet at 0.18 m where the ped's origin is 0 (the manager's view: hero y = pos.y - 1.0, ped y = its origin); the take's hero and enemies share one
origin convention (nav_hero / wt_upd y - 1.2126). Compared in the manager's convention (`heroFeet = pos.y - 1.0`) the host's hero-above-ped offsets at the hits 2 and 3 were already the
take's within 0.01 m (-0.144 / +0.488 against -0.154 / +0.478): what was wrong was the pair's heights (0.5 .. 0.7 m too high at the third hit) and what the hero does after it.
1. **The AirCombatMotion's step reaches both sync participants in the take.** dev/aircombat-1 7929 .. 7938 (after the first hit), the hero's manager motion y (ma_motion post, equal to
   ma_vf56's out): -0.0508, -0.0509, -0.0574, -0.0574, -0.0601, -0.0556, -0.0523, -0.0482 ...; the host's, with the same clip at the same clip times: -0.0451, -0.0214, -0.0302,
   -0.0331, -0.0359 ...; take - host = -0.0295, -0.0272, -0.0243, -0.0242, -0.0195 ... = the hero's component steps (-0.0296, -0.0276, -0.0251, -0.0237 ...) from the second frame on.
   After the second hit (dev/jumptoair-1, sam_solve, the same clip class 1d3d3f95 for the guest, same clip times): the guest's lift over the sync is 0.778 m, the host's 0.979 m, and
   the difference grows with the cumulative sum of the steps (-0.032, -0.062, -0.090, -0.116, -0.139, -0.160, -0.179, -0.196, -0.210) to within 0.01 m from the third frame on.
   The host had put the step on the ped's motion in the knock up only, and on the hero's in the vf56 else-branch, which the take's hero (flags 0x24 / 0x25: branch 1 or 3, the manager's
   motion) never takes (hac_step, 0x1053150, has no call in aircombat-1 7929 .. 7995). **What in the exe adds the step is not found**: faa950's four direct callers are
   BotStateKnockUp's motion, BotStateSyncedHitReact vf10 (in its path without the manager), 0x8a6a60 (a bot state) and 0x1053150; the hero's component is read once a frame in 7929 .. 7938
   by none of those I could place. The host models the effect, [ours]: `MeleeAirManagerAnswers::AirStep` adds the hero's step to the manager's motion (the vf56 calls with no `face`), and
   `MeleeManager::Frame::airStep` moves each driven guest's actor by it before the manager solves (`MeleeGuests::syncShift`, HostEnemies): the anchor of the pair and so the hero follow.
   Each alone is not enough (third tap at 208, the segment after the second hit, largest ped / hero difference to the take: hero's step only 0.56 / 0.62 m; guest's only 0.35 / 0.41 m; both 0.32 / 0.38 m, and 0.18 / 0.21 m with the third tap at 209).
2. **The fall's end phase was not hosted** (`HasVertical` false, `Vertical` threw): 0xfaa7b0 has one caller, HeroStateFallLocal vf60 0x12d34a0 (re/xref.py callers). dev/aircombat-1 shows
   the hero's component updated and blended for 30 frames after the exit (acm_end_begin, then acm_update + acm_blend 7996 .. 8025). The port's fall reads it through `Vertical(gravity,
   vy, dt)` (FallOnEnter keeps the handle and restarts the timer): hosted as `HostAirMotionEnv::HasVertical` (the handle still resolves) and `Vertical` (`AirCombatHost::endStep`).
3. **The hang is MSM2's.** In dev/jumptoair-1 the hero stays in HeroStateMeleeAir 33 frames after the last hit (5998 -> exit 6031) at 3.22 -> 3.06 m, then falls with the eased start
   (3.06 -> 3.00 m in 15 frames, 2.70 m in 29, 0.00 at the landing 51 frames after the exit); in dev/aircombat-1 42 frames (the move's clip). The host's state already ended 33 frames
   after the last hit (the processor's exit conditions are the take's); what differed was the 0.19 m climb after the last hit (point 1) and the fall without the ease (point 2).
4. **Ruled out**: the pull (kKpFlagsB bit 0 is clear in the take's re_knockup params, 0xa0, and in the host's, 0x20: neither pulls); the helper's pick and counts (entry 1 / count entry 0 / hit counts
   1, 2, 3 at the hits, as the take); the entry params of the bot's knock up (class, peak, descend, travel, drag, flags 0x4d equal; `risen` is 0 on the host and -0.092 / 0.770 in the
   take: it only matters with a peak above 0); the manager's c9c / ca4 / ca8 (the height blend is 0 in every frame of the take); the flag bits 6 and 7 of the driver's tail (stale: preserved
   across enters, 0xe4 / 0x64 / 0x24 in one take). The hang of the ped after the second hit's lift was a race: the bot's knock up resumes at hit + 12 and reads the component's last
   step (-0.0122 .. -0.0144) as its fall speed, while the hero's next move (and so the component's removal) came at hit + 12 on the host and hit + 13 in the take (the take's third tap
   209 against 208 in the rig: the hits are 26 and 28 frames apart, as the take's, where they were 26 and 27).
5. Not changed, found on the way: the jump to the launched enemy ends 0.12 m below the ped's origin on the host, 0.13 m above it in the take. The point is the communicator's apex plus the
   target's centre height minus 1 (JumpToAirTargetPoint); the host's centre is kPedBoundsStanding 0.88 (a GTA ped), the take's follows from 0.92 to 1.11 (assuming the apex 3.0). The state also
   ends a frame early (25 against 26 updates). Both move the combo's start by 0.05 .. 0.13 m and one frame; the centre height is used by other hosts (hit position), so it is left.

### Heights [run] (jump_to_air_host, the case "X up there as the take's hero": taps 150 / 176 / 209, the hits at 173 / 199 / 227, 26 and 28 frames apart; ped / hero (feet) / hero - ped, m)
| | take (dev/jumptoair-1 rows) | host before | host now |
|---|---|---|---|
| first air hit (row 65) | 2.714 / 2.887 / +0.173 | 2.768 / 2.813 / +0.045 | 2.768 / 2.813 / +0.045 |
| second air hit (row 91) | 2.243 / 2.089 / -0.154 | 2.422 / 2.278 / -0.144 | 2.358 / 2.213 / -0.145 |
| second hit + 8 (the lift's top) | 2.972 / 2.665 / -0.307 | 3.193 / 2.969 / -0.224 | 2.990 / 2.723 / -0.267 |
| third air hit (row 119) | 2.743 / 3.221 / +0.478 | 3.187 / 3.675 / +0.488 | 2.913 / 3.401 / +0.488 |
| third hit + 6 | 2.614 / 3.192 / +0.578 | 3.184 / 3.797 / +0.613 | 2.817 / 3.354 / +0.537 |
| third hit + 12 | 2.522 / 3.135 / +0.613 | 3.091 / 3.841 / +0.750 | 2.724 / 3.304 / +0.580 |
| second hit's lift over 14 frames | 0.778 / 0.576 | 0.98 / 0.74 | 0.775 / 0.566 |
| largest hero - ped from the first hit to the state's end | 0.613 (rows to 131; 0.636 at 6020) | 0.795 | 0.608 |
| climb after the last hit | +0.010 | +0.193 | 0.000 |
| HeroStateMeleeAir ends after the last hit | 33 frames | 33 | 33 |
| fall: drop from the end frame at +10 / +20 / +29 / +39 frames | 0.023 / 0.116 / 0.362 / 1.178 | 0.682 / 2.1 / 3.58 / 3.58 (landed) | 0.022 / 0.115 / 0.355 / 1.159 |
| the exit to the landing | 51 frames | 29 | 51 |
**Tolerance reached**: the ped's and the hero's heights from each hit to the next against the take's rows from the hit's row: largest difference 0.205 m (ped) and 0.207 m (hero)
(0.170 with one frame either way for the hero), before 0.559 and 0.700; the hero above the ped at the three hits within 0.13 m of the take's (first hit; 0.01 m at the other two); never
above it by more than the take's largest (0.608 against 0.613 m); the second hit's lift within 0.01 m of the take's; the fall's drop within 0.042 m of the take's over 50 frames.
**Why not tighter**: the whole combo sits 0.05 (first hit) .. 0.2 m (third hit) above the take's, by the three causes of point 5 and the first hit (the ped's first three component steps
go to the old parabola while the guest joins, -0.088 m: round nine's open item, untouched) and 1/60 s frames against the take's 0.0168 s: the steep parts (the lift's third frame, 0.2 m a frame)
differ by up to 0.2 m for a one-frame difference of the guest's first step (the ped's lift starts at the fourth frame after the hit on the host, the third in the take).

### Tests [run]
Exact-name ctest on the final tree: jump_to_air_host (the new checks below), airmelee_host, air_melee_ped_host, enemy_host, hit_audio_host, into_collision_host, takedown_press_host,
webthrow_host, state_air_combat_motion_oracle, _motion_replay, _helper_oracle, _helper_replay, _config_replay, air_host (170 s): all Passed.
New checks in "X up there as the take's hero" (7): heights from each hit to the next within 0.25 m of the take's; the hero above the ped at each hit within 0.15 m of the take's; never above it
by more than the take's largest + 0.03 m; no climb after the last hit (< 0.05 m); the state ends 33 +- 1 frames after the last hit, into the fall; the second hit's lift of the ped and the
hero within 0.08 m of the take's; the fall's drop from the end frame within 0.06 m of the take's (kTakeFall, dev/jumptoair-1 6031 .. 6082) for 50 frames. **On the host before round ten
(the eight files of 874e4fdb5 checked out from 4ed690f4b, the test as now) it FAILS 4 of them** (heights 0.559 / 0.700 m, hero above the ped 0.795 m, climb 0.193 m, fall 3.3 m; the lift
check was added after) [run, output read]. `-v` prints the per-frame rows (ped, hero, take, state) to frame 300 and the component rows.
### Mutants [run, each output read] (jump_to_air_host, one alone, the sources restored by git checkout + touch)
- end phase never hosted (HasVertical false): caught (the fall). Gravity and speed swapped in the end step: caught (the fall).
- hero step not in the manager's motion: caught (3: heights, offset, climb). Guest not shifted: caught (3: heights, lift, climb). Guest shift sign flipped: caught (3). Hero step doubled: caught (heights).
- guest shifted twice: **survived the first run** (all checks pass: the 0.25 m bounds are wider than the 0.2 m the second shift costs); the lift check (0.08 m) was added for it; caught now.
- **Survivors**: shift also for guests the manager does not drive (the `Managed` / driven test in `HostEnemies::syncShift` made false-proof): equivalent here, `MeleeManager::dropGone` clears
  a guest that is not driven before the shift and no scene has another; the end step without the mover (`HasMover` false): the mover's height only changes the blend below 2 m while the
  speed is negative, and the end phase's 30 frames are over before the hero is that low in this scene (the port's oracle covers MoverHeight).

### Ours
The hero's step in the manager's motion; the guest's actor moved by the step before the solve (both modelled from the takes, mechanism not found); the end phase's component is the hero's
(`vertical_` = the handle HasVertical found); the third tap of the rig at 209.

### Live check for the lead
`gta/harness/combat_check.py --sound --peds 1 --survive --launch 0.9 --launch-jump 1.05 --launch-wait 0.15 --presses 4 --gap 0.35 --tail 4`. In combat.csv (the hero's `z` over the floor,
the ped's height = the second number of the first x/y/z of the `enemy` column; aircombo9-20261013-132215 as the baseline, rows from the first `melee_air` row):
- After the second air hit (the first `react_combo_air_2` row) the ped rises about +0.78 m in 8 rows (baseline +0.98: 32.16 -> 33.14) and the hero's z about +0.57 m (baseline +0.75: 33.01 -> 33.76);
  the ped then sinks about 0.012 .. 0.015 m a row (baseline 0.0094 or flat, by the timing of the next press).
- After the third and fourth hit the hero's z does not rise more than 0.05 m above its value at the hit's row (baseline +0.17 after the third: 34.45 -> 34.62); his largest z of the combo
  is about 0.2 m lower than the baseline's 34.62.
- `melee_air` ends about 33 .. 36 rows after the last hit (baseline 36: unchanged), then `fall` lasts about 50 rows to `jump_land_idle` (baseline 30) with z falling < 0.01 m in 5 rows,
  0.02 in 10, 0.06 in 15, 0.12 in 20, 0.36 in 29, 1.2 in 39 (baseline 0.13 / 0.45 / 0.96 in 5 / 10 / 15 rows).
### Not done
The jump's point and length (point 5); the ped's first three component steps at the first hit; the exe's mechanism for the step in the sync (the rig models its effect); a live run (the lead's);
the plugin's cross build (the same sources build natively here; `gta.sh reload` was not run: it rewrites the shared snapshot).

## Lead review of round ten (claude, 2026-10-13)

A Sonnet 5.5 round on item 3 of the final Phase 1 scope ("Trevor no longer rises above the enemy by the third hit or hangs at the
end"). Its commits after its merge of main cherry-picked on main, built (the plugin's cross build too, by `gta.sh reload`).
- [run] 13 exact-name tests pass. No mutant of my own (the round ran nine; its two survivors are explained).
- [run] Live aircombo10-20261013-17.. against aircombo9 (the same input): no fatal. The largest (Trevor - ped) in melee_air 0.59 m
  (was 0.77; the take's largest 0.61). At the third air hit Trevor 3.43 m, the ped 2.95 m: +0.48, the take's offset (3.22 / 2.74).
  After the last hit he no longer climbs (2.90 -> 2.71 -> 2.61 m at the state's end; before he rose 0.17 m and stood at 3.31 m).
  melee_air ends 36 rows after the last hit and the fall takes 46 rows to the landing (was 30; the take 51), eased by the end phase.
- The round's finding on "hangs at the end": MSM2's own state lasts 33 frames after the last hit (dev/jumptoair-1); what was wrong
  was the climb and the fall without its ease.
- [ours], as the round says: the component's step added to the manager's motion for the hero and the driven guests (the effect is in
  the takes; the exe's code that adds it was not found). The whole combo sits 0.05 .. 0.2 m above the take's (the jump's end point,
  one frame of the lift): inside the cut scope.

## The camera through the jump to a launched enemy (claude, 2026-10-13 night)

The user on the air combo's clip: "trevor just goes full out of view in air combo launcher jump air hits gta sound".

- Measured [aircombo10, combat.csv]: through `jump_to_air_target` (27 frames) the camera's height stays 1.16 m above the ground while Trevor rises
  2.89 m; he is up to 30.8 degrees above the view's centre with a half lens of 20.5, 27 frames at the edge or outside. The camera catches up only
  in `melee_air`, whose driver runs the Jump's camera callback.
- Cause [read]: HeroStateJumpToAirTarget's OnEnter gives the combat camera its target (0x103b120 / 0x103b1a0 on [cache+0x110]); in MSM2 the combat
  camera frames this jump. The fight camera is off here by the user's choice (2026-10-13), and the follow camera's target stayed in the ground's
  mode 0 (camera_target.h: the mover's smoothed point, which kept the ground's height through the scripted jump).
- Three attempts that changed nothing live, kept in the history (916ddeb41, 185746072, fd7b1a55e): the Jump's callback needs the fall driver's
  view and threw in jump_to_air_host; `camTarget_.at(position, 0)` alone writes point A, which mode 0 does not read (aircombo11: +30.8 degrees
  again); counting the state as a jump state for the camera settings did not move the target either (aircombo12: the same).
- Fix [ours], a7a2d411d on main, ported.cpp: `jumpAirEnter` puts the target in its point mode (`targetMode(3, 2)`, as the web zip's entry does) and
  cameraFrame moves the point with the hero each frame (the zip's callback rule, 0x1061090(cm, 0, actor position, 0)). The mode change blends
  from the last output (0x1064e60), so there is no cut; the next state's `stateChange` releases it as after a zip.
- Live [aircombo13-*, run and measured with data/scratch/claude/camview.py]: through the jump, the air hits and the fall Trevor is at most 9.7
  degrees from the view's centre (half lens 20.1), 0 frames within 10 % of the edge or outside. Camera height above the ground at the jump's
  frames 77 / 83 / 89 / 95: 1.61 / 2.76 / 3.52 / 3.94 m with Trevor at 1.04 / 1.98 / 2.59 / 2.87 m. Largest camera step in one frame 0.29 m and
  largest pitch step 1.37 degrees, both in `melee_air` and the same as before the change (aircombo12: 0.29 m). No fatal. Contact sheet looked at:
  he is in the picture in all 18 frames; the launched ped is partly above the top edge for the first third of a second of the jump.
- Offline [run]: jump_to_air_host, airmelee_host, air_melee_ped_host, combat_camera_host, enemy_host, hit_audio_host, into_collision_host,
  takedown_press_host: 8 of 8 pass. No offline test covers the camera's target mode in this state: the check is the live measurement above.
- Not MSM2's: this is the follow camera doing a job MSM2 gives its combat camera. With the fight camera switched on it would be replaced.
