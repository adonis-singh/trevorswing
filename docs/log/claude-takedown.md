# claude-takedown log

Worker claude-takedown (Claude Sonnet 5.5), worktree data/worktrees/claude-takedown, branch claude-takedown, scratch data/scratch/claude-takedown.
Scope: stealth takedowns for Phase 1 ("finishers and takedowns", AGENTS.md). Result document: docs/re/takedown.md.

## Round one: recon (2026-10-12, static, light compute: no game, no take, no build, no oracle)

Wall-clock about 3 h: graph decoding 40 min, decompilation reading 1.5 h, hosts / takes search 40 min, writing 30 min. Ghidra: one run of 13
functions (4 s each); an overlong all-recordings byte scan was killed (not needed).

### What was read
- Peter's WAM graph (wam_peter.twam) with a new reader, gta/plugin/tools/wam_graph_dump.py (decoded defs, plug values, chains); react_hunter.twam
  for the guest side; hero / hunter class tables and clip lengths; hero_meleeconfig.bin (BehindTargetHalfAngle 95); the character list config
  (Peter: StealthAttack, TraversalStrike, WebStrike abilities on).
- Decompiled (new, under data/re/decomp): 0xfde4b0 (WAMTarget update: the aware bit), 0x10f79f0 / 0x10f7700 (stealth POI finder / resolver),
  0x10f83c0 (takedown end), 0x1121d50 / 0x11221d0 / 0x11222d0 (HTM slots 152 / 154 / 155), 0x112d740, 0x10ae140, 0x10fa990, 0x10fc750,
  0x12658f0, 0xa47830, 0x288a490. Read from the existing set: 0xfd8450, 0xfd8390, 0xfc97e0, 0xfc9460, 0x69a2d0, 0x10f87d0, 0x1121ef0, 0x1108c30,
  0x1122670, 0x11225d0, 0xfc9430.

### Findings (details and tags in the doc)
- Takedown actions: StealthKill (nodes 96 normal / 105 restricted space / 98 Miles), StealthKillFront (86, invisible hero only),
  StealthKillPerchToPerch (71, dead branch, no hunter guest class), TraversalStrike Perch / Ground / Air (91, 102, 94, 95: the web strike).
  Nine ground hero / guest class pairs and both TraversalStrike pairs are already baked.
- Ground route = X tap on the same WAM graph as the combo: hero on ground, stealthable target (not aware, behind >= 85 degrees, hit-react
  present), not prone, XZ distance < 3.1 m. No state of its own: HeroStateMeleeSynced via the default case, with a null HeroStateType (as the
  finishers; unexplained in MSM2, hook ready).
- "Unaware": WAMTarget flag 21, written only by 0xfde4b0 from the combat-mode global 0xc1e5a60 (1 all aware, 3 none), the awareness component's per-player
  mask (+0x150) or the bot's awareness byte (3 / 4 = aware). Its AI-side writers are unknown.
- Other routes: HTM slots 152-155 (stealth POI manager, X buffered, five HeroStateStealth* states), the web-strike takedown (Y, HeroStateTraversalStrikeFlight),
  the double takedown (skill WebLineDoubleTakedown, a perch two-target case).
- Corrected from docs/re/finisher.md: the "alert level 0x1069280 == 4" of 0xfd8450 is the hero's character kind, not the target's alert level.

### Unknown / not done
- What [def+0x258] holds when MSM2 starts StealthKill; the synced manager's anchor kind / mode for it; the camera clip per variant; the AI writers of
  awareness; what selects TraversalStrike over WebStrikeIntro; the POI manager's feeder. No take, no number of this recon was seen running.

### Build order (sizes in the doc, section 5)
take (lead) -> awareness stand-in (S) -> HeroStateType stand-in for 96 / 98 / 105 / 86 (S) -> takedown begin / end port (M) -> camera / feel (S-M) ->
web-strike takedown (M) -> perch / wall / ceiling pull-ups (L, defer).

### Take to record
dev/takedown-1 on peter_motorpool; specs: picks + finisher_gates + state + syncanim_host + enemyreact react hooks + re/specs/takedown/stealth_gates.spec
(new, never loaded); fight.py needs `sneak`, `sneak@wall`, `perchx` steps (design in the doc, section 6).

### Added to the repo
docs/re/takedown.md, docs/log/claude-takedown.md, re/specs/takedown/stealth_gates.spec, gta/plugin/tools/wam_graph_dump.py.

## Round two: the ground takedown on the host, offline (2026-10-12, light compute)

Wall-clock about 3 h: reading and design 40 min, code 50 min, test and builds 1 h (ccache made the builds quick; the first configure of this worktree and the
tse_traversal link are the long ones), docs 30 min. No game, no harness, no take, no IDA / Ghidra. Every test through tools/capped.sh with ulimit -c 0, one at
a time; single-target builds with -j 2. Plugin files that only the mingw build compiles (world.cpp, host.cpp, ported.cpp, wam.cpp) were compiled once with
the mingw toolchain (object targets, no link). Scratch under data/scratch/claude-takedown, deleted at the end.

### Commits (branch claude-takedown)
- f991d0123 default Synced HeroStateType for every action without one, the awareness rule, takedown begin / end, takedown_press_host (+ the shared rig).
- the doc / test follow-up commit (docs/re/takedown.md corrected and extended, the other-actions sweep in the test).

### What changed
1. **HostWam: every action node without a HeroStateType gets MSM2's default Synced object** (wam.cpp constructor; the Finisher-only name filter is gone; the
   comment is rewritten with the lead's proof: 0x24e070 registers the member's default type, 0x288c420 constructs it into def+0x258). 19 nodes: Finisher* x8,
   StealthKill x3 (96, 98, 105), StealthKillFront, ParryAttack x4, BackAttack, WebYankAttack, BlockBreaker. The object is the same class default image
   (+0xa0 1, +0xa4 2, +0xad 1). The word "stand-in" is gone from that code and from `HostWam::finisherStateTypes_` (now `defaultStateTypes_`). The
   constructor now throws if the graph has no authored Synced object to copy the header from (it used to skip silently).
2. **Awareness (OURS)**: `WorldPed::aware` (default true: a World that does not know, and the tests, keep the old answer) -> `PedTargetFlags` sets kAwareOfHero
   0x200000 only for aware peds. The rule is `GtaWorld::pedAwareOfHero(ped, player)` (world.cpp), the only place: IS_PED_IN_COMBAT(ped, player) or IS_PED_FLEEING,
   or hit by the hero / driven by MSM2's reactions (`struck_`, `taken_`, `doomed_`), or HAS_ENTITY_CLEAR_LOS_TO_ENTITY_IN_FRONT(ped, player). No hand-made cone: a ped
   with its back to the hero has no line "in front"; a civilian looking at him does. Not tuned, never seen in a game.
3. **Takedown begin / end** (wam.cpp `Melee::StealthTakedownStart / End`, ported.cpp one line, host.cpp the hit filter): kStealthTakedown 0x40000 on the
   HeroWAMUser (MSM2's own flag write 0xfb8c80 / 0xfbb010), `HostWam::takedownActive()`, `Output::heroInvulnerable`; host.cpp then gives back the health GTA
   took in the frames of the takedown (as GtaThreats::filtered does) and starts no MSM2 hit reaction. The victim's tasks are frozen by the bot host's `takePed`
   at the start packet. The rest of the component is listed in docs/re/takedown.md section 4 (not hosted).
4. Test: `tests/host/takedown_press_host.cpp` + `tests/host/wam_press_rig.h` (the rig of finisher_press_host moved out, the finisher test includes it).

### Tests (through tools/capped.sh, ulimit -c 0)
- takedown_press_host: PASS, 92 ok lines. X toward an unaware ped 2 m ahead with its back to the hero picks StealthKill (frame 3), type Synced, anchor 1 / 2, one target;
  24 starts in a row show all four variants v1..v4, each a Stealth_Kill_vN / React_Stealth_Kill_vN pair; the aware ped, the ped faced from the front (unaware), the
  ped at 4 m and the prone ped all get ComboGround1; a ped at 3.0 m still StealthKill. The start sets takedownActive and the 0x40000 flag, sends the ped a kKill packet
  (amount 10, request flags 0x24100), the hit window clears both, an EndMove without a hit window clears both, a combo starts no component. The move runs on the real
  MeleeManager + GraphSwingAnim + HostEnemies for six seeds (v1 x2, v2, v3, v4 x2): the bot host takes the real move and packet (the react graph asks for no synced
  reaction on DamageIncoming), the ped joins and plays React_Stealth_Kill_vN, the hero clips last 2.93 s (v1), 4.37 s (v2), 4.50 s (v3), 4.27 s (v4) and the
  bot host gives the ped back at their end. Closest approach hero to ped: v1 0.53 m, v3 0.18 m, v4 0.10 m, v2 2.00 m (v2 never closes: it is a distance move, probably the leg kick).
- Mutants of my own, each caught: aware always (6 FAIL), stand-in only for Finisher* (exception "a move without a HeroStateType (action StealthKill)"), takedown start a
  no-op (3 FAIL).
- finisher_press_host PASS (47 ok), melee_manager_host PASS (50 ok), enemy_host PASS (21 ok).

### What the change does to the other HeroStateType-less actions (docs/re/takedown.md section 10)
Before: a pick of any of them made `HostWam::stateType` throw "a move without a HeroStateType" (a fatal live; reproduced in combat8 and fuzz seed 12007 for the stealth kills).
After: they start HostMeleeSynced as MSM2's default-Synced moves.
- ParryAttack (39, 46, 51, 89): needs the combo tag Parry on target and hero (HeroStateParry unhosted, never set), then ParryPowerSetType, which the port refuses with a named
  NotPorted throw. Unchanged and explicit. The baked pair (ParryAttack_Venom / React_Knockback) runs on the manager.
- BackAttack (57): reachable today (DodgeUnder adds AllowBackAttack to its target; X at the aware ped from behind). Its guest class plays; **the hero class BackAttack is a 0.033 s
  instance in the host's graph**, so the hero's state would end at once while the ped plays 93 frames of React_BackAttack. Cause not found (question 10 in the doc). I did not gate it
  (MSM2 may have the same data); the live check is DodgeUnder then X.
- WebYankAttack (59): the yank is hosted, the node reachable; pair Combo_Ground_1 (already in melee_manager_host). BlockBreaker (104): pair BlockBreaker_Ground / React_HeavyKnockback runs on
  the manager (1.37 s).
No refusal was added: the only one that applies (ParryPowerSetType) was already explicit.

### Not done / open
- The restricted-space takedown (node 105, a wall within reach): `Location()` answers the finder record's location type, 0 for every ped. Answering it needs the finder's search
  (not ported: IDA question 8), a rule from GTA geometry for wall / railing / ledge next to the ped, and a host write of the type into the picker's finder record (+0xa0 of the
  ped's record) before the query. Left.
- v3 and v4: the guest clip's own root steps by 3.2 m (2.400 -> 2.417 s) and 1.2 m in a frame with the hero standing still; the manager places the ped where the clip's locator says.
  MSM2 has the same data; whether the pose hides it is for the live sheet.
- The hero's turn and approach before the move (the take's mover), the camera clips, sound, rumble, the victim-side events: not this round.
- A lethal hit during the takedown reaches GTA before the refund (the hero's health pool is large, so remote).

### What the lead looks at live in GTA (build the plugin from this branch)
1. Walk up behind a calm pedestrian (not looking at you, not fleeing) to within 3 m and tap X: the takedown (one of four variants) instead of the combo; watch that
   `evt wam_start` names StealthKill (path through node 96) and the log shows melee_state 4e24ef8e. Then a pedestrian looking at you, one facing you, one 4 m away, one lying down: the combo.
2. The awareness rule: does a civilian that sees you walk up count as aware at the right distance? A ped that notices you only at 1 m (GTA's LOS native) would be taken
   as unaware at 3 m facing away: that is the intended behaviour. If the native returns true behind the ped's back (it should not) the rule is wrong: log `aware` per ped.
3. The move: the hero closes on the ped for v1, v3, v4 (0.5 .. 0.1 m); v2 stays 2 m off (check the clip is a kick, not a bug); v3 / v4 at 2.4 s / 3.7 s: any visible pop of the victim.
4. During the move GTA must not hurt the hero (shoot him from a second ped: the health stays) and, after the hit window, must again.
5. The victim dies at the end (the kill packet dooms it; the bot host gives it back dead), no fatal, the next X works; the camera is the combat camera, not the clip's (not ported).
6. After a DodgeUnder attack, X at the same ped from behind: BackAttack: the hero state should not end after 2 frames.

### Addresses to decompile / cross-reference (the lead's IDA database)
- WAMCollisionFinder's vtable and update (writer of the record's +0xa0), and its callers.
- Readers of HeroWAMUser flag 0x40000 and of [cache+0x160]+0x94; 0x34717c0's body; 0xee5bd0.
- The BackAttack class's animset nodes (hash 0x80cd410c) in the install (clip variants, tags).
- BotStateSyncedHitReact / the react graph's OnRelease / OnDone for the stealth kill's guest classes (what ends the bot, whether it dies).
- Callers of 0xfde4b0's awareness writers (still open from round one, questions 3 and 6 in the doc).

## Lead review of round two (2026-10-12, light-compute mode: no game, no merge yet)
Built the four tests at 2a63af809 (-j 4, niced); through tools/capped.sh: takedown_press_host 92 ok / PASS,
finisher_press_host 47 ok, melee_manager_host 50 ok, enemy_host 21 ok. Two lead mutants of wam.cpp against
takedown_press_host, both caught: the awareness flag inverted (20 failing checks), the takedown's end leaving it
active (see below).
Read: GtaWorld::pedAwareOfHero (in combat with the player or fleeing; struck, taken or doomed by the hero; a clear
line of sight to him in front: three GTA natives, no hand-made cone). It has never run.
A side effect worth knowing before the live check: BackAttack was reachable on main (DodgeUnder adds AllowBackAttack
to its target) and threw "a move without a HeroStateType", a fatal in the game; it now starts as MSM2's default
Synced move. Its hero class is a 0.033 s instance in the host's graph (a clip node without a clip: peter.tsag lists
117 missing clip keys); find the clip before judging the move.
For the user: with this branch a calm ped approached from behind within 3.1 m gets the stealth takedown (2.9 .. 4.5 s
moves) on X instead of the one-hit combo; that is MSM2's rule with our awareness answer.
Waiting for the heavy part: the merge (wam.cpp is also changed on claude-finisher: moveKills / TimeScaleClear, small),
then the worker's six live checks.
