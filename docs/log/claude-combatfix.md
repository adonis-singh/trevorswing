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
