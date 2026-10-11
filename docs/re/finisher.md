# Active finisher (Triangle+Circle, Y+B): the path from the press to the start, and its gates

MSM2 1.131.0.0. Static recon of Spider-Man2.exe plus the takes `dev/finisher-3` and `dev/finisher-4` (2026-10-11). The decision code (the tracker, the
focus bars) is ported since round one: the section "Round one: the decision code" at the end; the rest is not ported.
Each claim is tagged **[disasm]** (read from the disassembly, RVAs below), **[take]** (read from dev/finisher-3) or
**[guess]**. Hook spec for the next take: `re/specs/enemyreact/finisher_gates.spec`. Parents: docs/re/wam.md,
docs/re/wam-user.md, docs/re/wam-targets.md, docs/re/web-yank.md.

## Verdict on finisher-3

Every Y+B (frames 12563, 12857, 12939, 13061) reached the WAM graph as a kind 6 query and stopped at the node
CanDoFinisherOnTarget (0xfd7700) **[take]**: wam_node ran MacroAttackType 0xfd8170, ButtonType 0xfd7670,
CanDoFinisherOnTarget 0xfd7700 and nothing after it, while the same state (AlertedIdle) with X (frame 12819) ran the
whole attack graph and started MeleeSynced. So the input, the buffer, the combo count and the ability locks are open,
and the finisher died on its **target**: that node needs a target whose WAMFinisherStateTracker passes 0xfc4580, and
no candidate existed **[disasm + take, inferred]**:
- 12563: Peter stood at y 1.21 on the ground. The targets within the ground finisher's range (XZ 4.5, height
  +-0.65, HeroMeleeConfig `ActiveFinisherMeleeRange`) were the twelve WAMTargets with flags 0x40800 (kInAir |
  kActiveFinisherVulnerable, never kOnGround / kNearGround, all 10530 frames from 2820 on, they never become aware):
  0x22707900 at 2.89 m, same height; 0x22707e40 at 2.13 m but 2.76 m above. Their positions and the screenshots
  (shots/006, 007: nothing within 3 m; shots/012: Peter standing on a mounted gun) say these are the **mounted guns
  [guess]** (docs/re/wam-targets.md: the swing kick of wamtgt-2 went into a mounted gun). A gun has no ground
  state, so the ground filter (flags 0x345: on ground, or near ground within the mover's height) and probably the
  tracker test reject it. The real hunters were 20 m away or more. fight.py's "standing enemy 2.9 m away" was
  that gun.
- 12857, 12939, 13061: Peter stood on top of a mounted gun (y 4.08 / 3.96); the aware hunters (flags 0x243000)
  were 1.5 to 2.4 m away horizontally but 2.75 to 2.87 m **below** him, outside the +-0.65 m height range of the
  ground finisher (and not 1.5..8 m above, the fallback range) **[take positions + disasm range]**.
- 10414 (the first press, before the plan reached anyone): combo count 0, so InCombo was false and the buffer
  would be cleared (not recorded: the hook had a gap there).
Confidence 80 % that "no valid finisher target" is the whole story; 20 % that a second gate (tracker level,
tracker +0x74 bit 0, the behavior blocker 0xfc41b0, the hostile test) also closes with a real target. The new spec
separates them (fin_valid, fin_trk_ok, fin_ctx).

To get the recording: stand on level ground, a live hunter within 3 m at the same height (|dy| < 0.5), no mounted
gun in the way, the combo count > 0, Y+B held for 2+ frames. fight.py's `nearest()` should skip WAMTargets whose
flags lack kOnGround or kNearGround (0x3000): the guns have 0x40800. After the bars are forced full, the combo count
(+0x118) is 0 until the first AddFocus (finisher-3: 0 at 11852, 3 from 12092); optional `copy` A in the spec sets it.

## The path

1. **Input** [disasm]. The chord is the action `kActiveFinisher` of the HeroControl enum 0x5316cb93 (index 28; hash
   0x80012eae = crc32 of the name). The input system maps Y+B to it (the binding lives in the input assets, not in
   the exe). It is one of 64 actions HeroButtonCache registers in its constructor 0x10573b0 (cache = [hero
   cache+0x68]); the cache's per-frame update stores a press / release time per action (records of 0x78 bytes from
   +0x9e0, +0xa18 release, +0xa20 press) and `Pressed(cache, hash, window, ...)` 0x1056720 answers; a hash in the
   cache's blocked list ([cache+0x27ec], count +0x27fc) always answers false. Other enums named kActiveFinisher:
   0x83de1841 (WAM button type, 6 = kActiveFinisher, 8 = kAccessibleFinisher), 0x41032d7a (HeroAbilityLock id, 56 =
   0x38), 0x2647efd (WAM move category 0), 0x3851707b (bit 4 of the ability-category flags), 0x847316cf (the
   shortcut option "ActiveFinishers" of system_accessibility).
2. **Buffer** [disasm]. WAMGraphAttackPicker (cache+0x208) update 0xfcb280, called every frame from 0xf07e30 (hero
   update): for slots 1..8 (picker +0x138 + 0x38 i; action ids set in 0xfc4d70: slot 1 kMelee, 2 kMeleeAndJump, 3
   kMelee hold, 4 kWebStrike, 5 kRoll (dodge), **6 kActiveFinisher at +0x250**, 7 and 8 the accessible variants,
   id 0) it calls Pressed (call 0xfcb5af). A press stores slot +0x310, kind +0x314 (slot 6 gives kind 6; slot 8
   gives 6 too; slot 7 gives 3), time +0x318 and the flag +0x320 = 1. The buffer lasts max(window, 0.6 s) for kind
   6 (picker +0x314 == 6 raises it to 0.6). **Keep check** (0xfcba1e): for kind 6 the buffer is cleared at once
   unless 0xfba430 (no lock 0x38 or 3 in HeroAbilityLock [cache+0x60], vf14 +0x70) **and** 0xfba480 InCombo (below)
   [disasm]. A held slot 6 (or 8) also runs the kind-6 target pick every frame for the prompt (0xfc8320 at
   0xfcbdb9, then 0xfbec00 stores the result).
3. **Transition** [disasm]. Hero states that melee call the attack query 0xfc7740 (18 callers; the common one is
   HeroTransitionManager vf46 0x1108b50 = TM +0x170, in AlertedIdle). It returns 0 without asking when TM+0x7c0
   bit 3 is set (the HeroAbilityLock mirror, TM_UpdateInput 0x113d250 copies the lock words through 0x33cf900;
   bit index = lock id, so kMelee 3 = TM+0x7c0 bit 3, kStealthAttack 54 = TM+0x7c4 bit 22, kActiveFinisher 56 =
   TM+0x7c4 bit 24) or when the handle object [[TM+0x658]+0x2d8] +0x220 / +0x224 resolves. Query true: the move's
   state is requested by TM vf45 0x1108c30 (TM +0x168: MeleeSynced, MeleeTweakSync, MeleeAir, ...; it calls the
   wam_start 0xfca200).
4. **Query** [disasm]. 0xfc7740 -> 0xfc7b30: with the buffer set, kind = +0x314, targeting type by 0xfca4b0, then
   the **target pick** 0xfc8320. For kind 6 (types 0 and 1): if the WAMUser's lock list (+0x14c / +0x154, written
   by the lock-on update) is non-empty and no target was given, the list's first handle is the target
   (RefreshSlot); otherwise **SelectFinisher 0xfaded0**: ground = flags 0x345 with `ActiveFinisherMeleeRange`
   (heromeleeconfig: XZ 4.5, top 0.65, bottom -0.65, snap 180), in the air (user flag 4) 0x946 with
   `ActiveFinisherAirMeleeRange` (XZ 4), Venom (user flag 0x20000) `HeroVenomActiveFinisherMeleeRange` (XZ 7); then
   the fallback filter (air: `ActiveFinisherAirToGroundMeleeRange` XZ 4.5 bottom -5; ground: JumpToAirTargetRange,
   XZ 4, +1.5..+8 above). Candidates are tested by TP_Valid 0xfb51d0 with the finisher bit 0x40: **a
   WAMFinisherStateTracker on the candidate and 0xfc4580(tracker, ComboCount 0xfb9c00)** (code in port/wamtarget).
5. **Graph** [disasm + twam]. Peter's WAM graph (data/gta/tuning/wam_peter.twam; node #304 ButtonType `ActiveFinisher`
   -> #4 **CanDoFinisherOnTarget** 0xfd7700): True -> HeroLocationType Ground / Air -> TargetLocationType (Ground,
   Perch, Air) -> HasComboTag (the character tag; both branches exist) -> CanFinisherKillTarget 0xfd7770 -> a
   WAMAction: **FinisherGround / FinisherGroundNonKill, FinisherAir / FinisherAirNonKill, FinisherAirToGround /
   FinisherAirToGroundNonKill** (nodes 54, 58, 63, 90 ground; 44, 45, 72, 115 air; 77, 37, 97, 112 air to ground).
   CanDoFinisherOnTarget reads ctx = [[2bbed00()]+0xa8]: ctx+0x80 the WAMTarget component of the picked target (0 =
   no target -> its False output, which connects to nothing), [WAMTarget+0x6c] the handle of the target's tracker,
   ctx+0x50 the combo depth (3) as the bars available; True needs fc4580(tracker, ctx+0x50).
6. **Start** [disasm]. 0xfbdc20 builds the move (variety pick 0xfdb4d0), 0xfc6100 validates, TM vf45 starts it; the
   melee manager 0x10b87a0 calls HeroWAMUser MoveStarted 0xfba4f0 for a finisher (move +0xd0 bit 0): bars spent
   through SpendFocus 0x10f1ed0(manager, -100 x level, 10, "Used Finisher"), messages 0xa8b23d43 to the target and
   0x259ccc86 to the hero (docs/re/wam-user.md). No hero state of its own: the moves run in MeleeSynced.

## Gates

| # | Gate | Function (RVA, bytes) | Reads | finisher-3 | Record / force |
|---|---|---|---|---|---|
| 1 | The chord is kActiveFinisher | HeroButtonCache Pressed 0x1056720 (0x13a), ctor 0x10573b0 (0x4e2) | hash 0x80012eae, blocked list cache+0x27ec / +0x27fc, press record | **open**: slot 6 buffered at all 4 presses [take: picker +0x310 / +0x314 / +0x320] | fin_pressed (post rax, blocked list) |
| 2 | Slot fires, buffer set | picker update 0xfcb280 (chunks, ~0xd30) | slot 6 at picker+0x250, +0x310..+0x322, game time f64 0xc10e6f8 | **open** (same) | wam_query's picker dump (picks.spec) |
| 3a | No ability lock 0x38 / 3 | 0xfba430 (0x41) | HeroAbilityLock [cache+0x60] vf14 (+0x70) with 0x38, 3 | **open** at all 4 (the buffer survived its window: 36 frames = 0.6 s of game time at 12563; 6 frames = 0.4 s at 12857 / 12939 / 13061, where the game ran at dt 0.0667 s per frame) [take] | fin_keep_lock (post rax, alock) |
| 3b | InCombo | 0xfba480 (0x43), mode global 0x99c9b50 = 1 | [cache+0x188] (HeroSpiderAssaultManager) +0x118 (full bars) != 0, or user +0x138 depth, or byte user +0x16c < 0 | **open** at 12563 (+0x118 = 3, +0x110 = 2); **closed** before the first AddFocus (0 at 11852, 3 from 12092) [take] | fin_keep_incombo; force: spec option A (`copy mgr+0x118 mgr+0x108 4`) |
| 4 | TM melee transition | vf46 0x1108b50 (0xd9) | TM+0x7c0 bit 3, [[TM+0x658]+0x2d8] +0x220 / +0x224 | **open** (the query ran every frame in AlertedIdle) [take] | fin_tm_melee (mirror words, post rax) |
| 5 | Query reaches the graph | 0xfc7740 (0x225), 0xfc7b30 (0x7e2) | buffer, user flags +0xec, picker +0xe8 | **open**: wam_run ran with the finisher nodes [take] | wam_query / wam_node (picks.spec) |
| 6 | A target is picked | 0xfc8320 (0x90c) -> 0xfaded0 (0x339), TP_Valid 0xfb51d0 (0x2df), reach 0xfb7f70 | HeroMeleeConfig +0x1e8..0x288 ranges (config pointer = [[[[[[cache+0x178]+0x48]+0x80]+0x48]+0x558], the one 0x10b7370 returns), candidate Health (dead / dying), TargetData +0x1b6 targetable, WAMTargetExclude +0x48 AllowActiveFinishers, awareness, WAMTarget flags bit 13 on ground / 12 near ground (0xfb5510), tracker component 0xb216a40 | **closed (inferred, 80 %)**: no candidate in range had on-ground flags (guns 0x40800; hunters 2.8 m below the hero) [take positions] | fin_tp_query, fin_sel (post slot), fin_valid (post rax per candidate) |
| 6b | Lock-on list (finisher prompt) | lock-on update 0xfbbe70 (chunks, ~0x400) | locks 0x38 / 3, InCombo, user +0x16c bit 3, [cache+0x128] present, user +0x168 <= TM+0xb60, 0x1049190([cache+0x128], 3 / 10) false; query 0xfc7740(..., 0x2c4) | **unknown**: a second query per frame at a constant stack depth (0xd98) is absent at 12529-12673 though InCombo was true [take; identity of that call is a guess] | fin_lock_update (every term) |
| 7a | Tracker: possible flag | update 0xfc4a40 (chunks) via 0xfc3c10; tracker +0x74 bit 0 | user present, WAMTarget handle (+0x4c), target hostile to the hero (36a60a0: table 0xc24edb0[allegiance(a)][allegiance(b)] == 2, only if +0x76 bit 0, set by default), Health alive and not dying, global byte 0xb216a20 == 0 (static 0: bit 0 then set at once), else the bar / status conditions via globals 0x99c9b75..7b (all 1) | **unknown** | fin_trk_ok (trk dump +0x74) |
| 7b | Tracker: bars | 0xfc4500 (0x64) | tracker +0x5c = BotConfigHitReactGame +0x6c `ActiveFinisherBarsRequired` (configs: 1 / 2 / 5; regular hunters usually 1 or 2), 0 when Health +0x1a1 is set or tracker +0x74 bit 3; needs level <= available (3) | **unknown** (3 bars full) | fin_trk_level |
| 7c | Tracker: target flags | 0xfc4580 (0xca) | [WAMTarget +0x108 | +0x10c]: bit 17 kActiveFinisherImmune must be clear, bit 18 kActiveFinisherVulnerable set (hunters 0x43000 / 0x243000: set; guns 0x40800: set) | **open for hunters** [take] | fin_trk_ok |
| 7d | Tracker: blocking behavior, AllowActiveFinishers | 0xfc41b0 (0x169) in 0xfc4580 | BehaviorHost (ClassInfo 0xc1e3820) behaviors of the target against a thread-local type id (global TLS slot 0xc349cf0); WAMTargetExclude +0x48 must be non-zero when the component exists | **unknown** | fin_trk_blocker (rax != 0 = blocked) |
| 8 | Graph: CanDoFinisherOnTarget | 0xfd7700 (0x67) | ctx+0x80 (WAMTarget), its +0x6c handle, ctx+0x50 depth | **closed** at every press (no later node ran) [take] | fin_node_cando, fin_ctx (ctx 0x150 bytes) |
| 9 | Graph: location nodes, kill test | 0xfd80f0 HeroLocationType (kWall / kBeam / kPerch give another output: no finisher), 0xfd89b0 TargetLocationType, HasComboTag 0xfd7dd0, CanFinisherKillTarget 0xfd7770 -> fc4320 | WAMUser +0xec bits 2 / 4 / 8; target flags; tags; tracker +0x68 / +0x6c health thresholds | not reached | wam_node (picks.spec) |
| 10 | Move built and started | 0xfbdc20 (0x392), 0xfc6100 (0x2ed), TM vf45 0x1108c30 (0x53d), MoveStarted 0xfba4f0 | move pool, variety cooldowns | not reached | fin_move_started, wam_mkmove, wam_start |
| 11 | Config / script switches | HeroMoveAbilities.ActiveFinisher (character list: Peter and Miles true, entry 11 false) | `data/msm2/configs/configs/hero/hero_characterlistconfig.config.values.json`; script ability locks on id 0x38 | Peter: true; lock 0x38 not held [take, via 3a] | alock dump |
| - | Not on the path of the move | hero flag bit 17 kEnableActiveFinisherPrompts (enum 0xc1e2b7b6, a cinematic action's flags) | UI prompt only [guess] | - | - |
| - | Classes not traced | FinishersDuringComboDisabler 0xad82a20 (`Moves`: combos named so, config FinishersDuringComboDisablerPrius), ActivityCluePreventFinishersHelper 0xae28760, HeroInfiniteFinisherScriptAction 0xb225930, ForceVulnerableToFinisherAction 0xb6c7c60 (probably sets 0x40000) | no direct reference by class id found: only the vtables / registrations | unknown | - |

## What finisher-3 proves (scripts in data/scratch/claude-finisher, deleted with the row)

- Pad runs with 0xa000: 10414-10422, 12563-12571, 12857-12858, 12939, 13061 (the later presses are 1-2 frames).
- wam_query pre dump, picker +0x310 / +0x314 / +0x318 / +0x320: (6, 6, t, 1) from the press frame on at 12563 (until
  12599 = 36 frames), 12857 (6 frames), 12939 (6), 13061 (6). The X presses read (1, 1, t, 1).
- wam_node per press frame: 0xfd8170, 0xfd7670, 0xfd7700, end. X: ..., 0xfd80f0, 0xfd89b0, 0xfd7dd0, ... 0xfd79f0,
  0xfd6f40 (WAMAction), wam_mkmove, wam_start.
- focus manager (focus_avail pre): bars 100 / 100 x 3, +0x108 = 3, +0x110 = 2, +0x118 = 3 from 12092 (AddFocus 3.0
  and 2.0 at 12092: Energies MeleeDefault 3, DefaultKill 2 of hero_spider_assault.config), 0 at 11852.
- wt_upd (WAMTarget component 0x150 bytes + the actor matrix): 12 components with flags 0x40800 from frame 2820 to
  the end, 36 with 0x43000 (0x243000 once aware, from 12673 on), a few at 0x40000 after the death (13448).
- The mapping between "A" / "B" query callers (entry rsp of 0xfc7740 in the take: 0xc48 / 0xa18 / 0xb88 vary with
  the hero state, 0xd98 constant from 12143, 0xe48 from 11825 to 12093) and their call sites is not decided by the
  recording: the spec splits them by `callers`.

## Classes and functions of the finisher itself

- `WAM::WAMFinisherStateTracker` (ClassInfo 0xb216a40, vtable 0xfc3a10 start; a component of every finishable
  actor): configure 0xfc3a10 (0x6d; +0x5c level 1, +0x64 / +0x68 / +0x6c / +0x70 / +0x75 / +0x76 from the config),
  OnActivate 0xfc3a80 (0x102; handles +0x4c WAMTarget, +0x50 Health, +0x58, level +0x5c from the hit-react config
  +0x6c), 0xfc3b90, update 0xfc3c10 (0xaf) -> 0xfc4a40 (sets +0x74), 0xfc47c0 (0x33 first chunk; also fc4500 /
  fc41b0), 0xfc4320 CanKill (0xbf), 0xfc4440 (damage scale), 0xfc4500 level (0x64), 0xfc4570 (+0x68 <= 0),
  0xfc4580 CanFinish (0xca), 0xfc4660 (hold / marker), 0xfc4cc0 FinisherLocked (jump to 0xfc4cd0), 0xfc3eb0 (calls
  0xfbbdc0, the prompt-active test: 0x41 + locks 0x38 / 3 + InCombo + user +0x16c bit 3).
- HeroWAMUser: 0xfb9c00 ComboCount (mode 1: [cache+0x188]+0x118), 0xfba480 InCombo, 0xfba430 not locked,
  0xfbbdc0 PromptActive (0x98), 0xfbbe70 lock-on update, 0xfba4f0 MoveStarted, 0xfbade0 update (calls the lock-on
  update by a tail jump).
- HeroSpiderAssaultManager (cache+0x188): AddFocus / SpendFocus 0x10f1ed0 (0x90f; +0x110 index of the open bar,
  +0x118 number of full bars), FocusAvailable 0x10f2b60, reset 0x10f2d50 / 0x10f3130 (+0x110 = +0x118 = 0).
- Graph nodes: WAMButtonType 0xfd7670, WAMHeroMacroAttackType 0xfd8170, WAMCanDoFinisherOnTarget 0xfd7700,
  WAMCanFinisherKillTarget 0xfd7770, WAMHeroLocationType 0xfd80f0, WAMTargetLocationType 0xfd89b0, WAMAction
  0xfd6f40; moves FinisherGround / FinisherAir / FinisherAirToGround and the NonKill variants.
- Config: BotConfigHitReactGame +0x6c ActiveFinisherBarsRequired, WAMTargetExcludePrius.AllowActiveFinishers,
  HeroMeleeConfig ActiveFinisherMeleeRange +0x1e8 / AirMeleeRange +0x210 / AirToGround +0x238 / Venom +0x260,
  FinisherBias +0x758, HeroSpiderAssaultConfig (Energies Finisher 0, MeleeFinisher 0, FinisherHealthRestorePercent
  30), BossHealth PhaseEndVulnerableWindow / PreventWastedFinishers, perks ExtraFinisherStoragePerk, ChainFinisherPerk,
  BonusUltimateMeterOnFinisherPerk, FinisherGivesAmmoPerk, HealthOnFinisherPerk (docs/re/wam-user.md: mode 1 uses
  the bar count, not the storage perks).
- WAMTarget flags (enum 0xab516b88, +0x108 | +0x10c): 0x20000 ActiveFinisherImmune, 0x40000 Vulnerable, 0x80000
  CantKill, 0x100000 ForceLethal; 0x800 InAir, 0x1000 NearGround, 0x2000 OnGround, 0x200000 AwareOfHero.

## Stealth takedown (an hour's reading)

- **Ground** (and perch via the same graph): not a state of its own. It is a WAM move on the **melee tap** (X /
  Square, kind 1): graph #206 StartSelection -> #230 MacroAttackType Default -> #304 ButtonType MeleeTap -> #229
  HeroLocationType Ground -> #29 TargetLocationType (Ground, Perch) -> #199 OrSignal -> #311 IsTargetStealthable
  0xfd8450 -> TargetState / CompareFloats -> IsBehindTarget 0xfd8390 -> HasComboTag -> WAMAction `StealthKill`,
  `StealthKillFront` (node 86, no behind check), `StealthKillPerchToPerch`, `StealthStrike_WebPopUp`, the
  `Stealth_Kill_v1..v3` / `Stealth_InPlace_Back` variants [twam]. Needs [disasm]: ctx+0xbc bit 21 (kAwareOfHero)
  clear, the target's alert level (0x1069280(WAMTarget+0x78 comp) == 4 together with ctx+0xc0 bit 0 in 0xfd8450),
  the hero behind: |ctx+0xb4 facing| >= 180 - HeroMeleeConfig `BehindTargetHalfAngle` (+0x70c), ability lock 54
  (TM+0x7c4 bit 22) clear for the HTM slots below. Hero states are the melee ones (MeleeSynced / MeleeTweakSync).
- **Perch / wall / ceiling / vent** takedowns are HTM slots requested by the state's CheckTransitions: slot 152 TM
  +0x4c0 0x1121d50 HeroStateStealthKillPerchPullUp (called from BeamIdle, BeamMove, PerchEnter, DynamicSplineMove),
  slot 153 +0x4c8 0x1121ef0 (WallCrawlPerch ... WallPullToSurface / WallFromBelow / CeilingVentPullUp; called from
  the WallCrawl Enter / Idle / Move / Perch locals), slot 154 +0x4d0 0x11221d0, slot 155 +0x4d8 0x11222d0
  **HeroStateStealthCeilingTakeDown** (0x15c; called from HeroStateCeilingHangLocal 0x13cc040). Slot 155: lock 54 clear
  (TM+0x7c4 bit 22), the picker's buffered kind (0xfc9430(picker, 1)) unless the caller passes the flag, the stealth
  POI manager [cache+0x1a0] 0x10f79f0 / 0x10f7700 (an entry of type 0x40 whose data class is
  StealthAttackCeilingAnimData 0xc9a09c48), then the state request through [TM+0x50] vf 0x50. The prompt "Web-strike
  Takedown" in the shots is the POI manager's.
- BotStateRequestTakedownYank (the enemy side of the web-line takedown) was not read.
- Vehicle takedown: slot 237 +0x768 0x1130fa0 HeroStateVehicleTakedown.

## Round one: the decision code (port/finisher, msm2/finisher.h; oracles and replays in tests/finisher)

What a finisher asks, as the code answers it (all of it ported and oracle-checked, docs/log/claude-finisher.md "Round one"):

- **WAMTarget::vf7 0xfdc800 builds the tracker's setup record** (the unknown config source of configure 0xfc3a10): WAMTargetPrius
  `OverrideFinisherHealthThreshold` (+0xc4) -> tracker +0x64, `OverrideActiveFinisherDamage` (+0xcc) -> +0x68, `OverrideActiveFinisherDamagePercent`
  (+0xd0) -> +0x70 and +0x6c, `IgnoreStateForFinishers` (+0xc0) -> +0x75, `OverrideIsPercentOfCurrentPhase` (+0xd4) -> +0x76 bit 5. The tracker is
  created there (class 0xb216a40 on the actor); the unauthored values of dev/finisher-4's nine trackers are -1, -1, -1, false, false.
  OnActivate 0xfc3a80 takes the handles of the actor's WAMTarget (0xb2173d0, +0x4c), health (0xc21e6b0, +0x50), Bot (0xad6ec60, +0x58) and the
  level (+0x5c) from the Bot's hit react config (BotConfigHitReactGame.ActiveFinisherBarsRequired; class default 1).
- **Level 0xfc4500**: 0 when the health component (base class 0xad82720) has its +0x1a1 byte set or the tracker's state bit 3 is, else +0x5c.
  **CanFinish 0xfc4580(tracker, bars)**: state bit 0 ("possible"), bars >= level, the WAMTarget flags (kActiveFinisherImmune 0x20000 clear, Vulnerable
  0x40000 set), no blocking behavior (0xfc41b0: the BehaviorHost's active behavior of the target, matched by type id), WAMTargetExclude
  `AllowActiveFinishers` (true when the component is absent).
- **State bit 0 (0xfc4a40, every frame, every tracker)**: needs the hero's HeroWAMUser, the target's WAMTarget, hostility to the hero (0x36a60a0, cached by
  clearing +0x76 bit 0), a living, not dying health. Then **the global byte 0xb216a20, 0 in the image, sets bit 0 at once**: in the shipped game every
  living hostile target is "possible" and only the level, the WAMTarget flags, the blocker and the exclude decide. (When that byte is not 0 the
  state rules run: IgnoreStateForFinishers, the WAMTarget flags 0x40000001 / 0x400 / 0x8000000 / 0x10000000 with globals 0x99c9b76..7b, the hero in the
  air with 0xfb5500 / 0x5ea5b0 / 0x4b1010, the target's part 0xfc35d0 kinds 5 / 8, and the health threshold: the timer +0x60 runs while health <= the
  threshold; FinisherLocked 0xfc4cd0 holds the prompt back until it passes 0.15 s.)
- **CanKill 0xfc4320** (the graph node's FinisherGround vs NonKill): true when the global byte 0x99c9b74 is 0, or the flat damage (+0x68 >= 0) is
  at least the health now (+0xd0), or the percent (+0x6c in [0, 1)) is not below the health fraction (0x3470de0), or the WAMTarget's kForceLethal
  (0x100000) is set. **Damage scale 0xfc4440**: the flat damage, else percent x health max (+0xa0), else the phase health (0x447080) x percent when
  +0x76 bit 5. The percent in use (+0x6c) is computed once by the batch update 0xfc3c10: the weapon's override (BotWeaponPrius +0x400), else
  the setup's, else HeroMeleeConfig `DefaultFinisherDamagePercents` by bot kind (vf +0x328 = 3: HeavyBot 0.5; 0x3f1c40 kind 8: MeleeWeaponBot 1; kind 10:
  ShieldBot 1); 1 when still negative. The 2-bar tracker of dev/finisher-4 has 0.5.
- **AddFocus / SpendFocus 0x10f1ed0** (one function): bars are (fill, max) pairs at +0xe8; a gain is the amount x the open segment's FocusMultiplier x
  (rage mode / perk bonus) x the perk factor x +0xc0 x the hero's focus factor (0xbeac40), unless flag 2 / 8 skip parts; it fills the open bar
  (+0x110) and moves on; a loss empties from the open bar down. The full bars (+0x118) follow; when they change the segment's
  DamageMultiplierWhenFull goes to a DamageModMultOutgoing component (created on first use), RageMeterMultiplier to the rage meter, AbilityCooldownRate
  to the cooldown, and messages 0xaa419fdb / 0xea3937ca / 0x89510a93 / 0x2285f3b0 / 0xddb02caa / 0x9190f51f / 0xbeee89b7 fire (docs/log/claude-finisher.md).
  A finisher is SpendFocus(-100 x level, 10, "Used Finisher"). The resets 0x10f2d50 / 0x10f3130 empty the bars and add the saved amount / an amount.

## Round two: from the decisions to a move the host can start

What a Y+B press does on the host now (gta/plugin/src/msm2host/finisher_host.cpp, wam.cpp; test `finisher_press_host`):

1. **The chord** is the real button cache's: data/gta/tuning/buttons.tbc holds MSM2's HeroButtonCache with slot 9 = kActiveFinisher
   0x80012eae bound to B+Y (ids 6 and 8; the slot record's action hash is at +0x20). The picker's slot 6 (action 0x80012eae, ported
   in port/wam/picker.cpp) buffers kind 6 when it fires. Nothing was added to the host's input. One conflict outside it: host.cpp took Y
   near a vehicle as GTA's enter-vehicle intent; with B held it no longer does (a Y a frame before B still enters).
2. **The keep check** (0xfcba1e: no ability lock 0x38 / 3 and InCombo) is the ported picker's; InCombo is the hero's full bars +0x118 (the
   focus manager's), so a press with less than one full bar is dropped. The target pick (SelectFinisher 0xfaded0 in port/wamtarget,
   TP_Valid's tracker test through `World::FinisherAllowed` = CanFinish 0xfc4580) and the lock-on update's query (0xfbbe70 with query flags
   0x2c4, now hosted: `UserHost::LockQuery` runs `PickerQuery`) were already ported; the host supplies the tracker.
3. **The graph** runs ButtonType (kActiveFinisher) -> CanDoFinisherOnTarget 0xfd7700 -> HeroLocationType -> TargetLocationType ->
   HasComboTag -> CanFinisherKillTarget 0xfd7770 -> the Finisher action. Both finisher nodes were NotPorted; they are the handlers
   `CanDoFinisherOnTarget` / `CanFinisherKillTarget` in port/wam/nodes.cpp over `finisher::NodeCanDo` / `NodeCanKill` (the WAMTarget
   +0x6c handle through `TrackerEnv::Resolve`), reaching the tracker through the new `wam::World::FinisherEnv()` (null by default: a graph
   that reaches the nodes in a world without finishers throws).
4. **The start**: the melee manager's 0x10b87a0 calls MoveStarted 0xfba4f0 (ported), whose spend is `SpendFocus(-100 x level)` =
   `AddFocus(manager, amount, 10)` through `HostFinisher::spend`; the target's level is the tracker's 0xfc4500. The hit window's
   0xfba930 and the end's 0xfba8e0 were `notHosted`; they are ported now (`wamuser::FinisherHit` / `FinisherEnd`, oracle 1M; the part
   of FinisherHit that continues with the ChainFinisherPerk's depth is not ported and throws).
5. **Not found, stand-ins**: see the header of finisher_host.h. The one that matters for the next take: the finisher actions' HeroStateType
   (`[def+0x258]`, read unguarded by TM vf45 0x1108c30 at 0x1108e52) is null in the twam although MSM2 started HeroStateMeleeSynced for
   FinisherGround in dev/finisher-4 (the focus spend and the state enter are in the same frame); so the loaded def holds an object whose
   type hash is none of the special states. The host gives these actions a zeroed WAMHeroStateType_Synced (wam.cpp). The stealth takedown
   actions are the same case (docs/re above), left alone.

**Callers of AddFocus 0x10f1ed0** (the labels are the reason strings each passes in r9): 'Used Finisher' (0xfba8ac, MoveStarted), 'Invis
Motion' (0x10b2362, 0x10b2c27: invisibility upkeep), 'Rage Mode Start' (0x10d10b4), 'Used Ability' (0x10ed98e), 'Focus Heal' (0x10f3653),
'Ammo Crafting' (0x115e552), 'Script' (0x11911ad, the SpiderAssaultAdjustMeterAction), 'HeroStateDashBaseLocal' (0x12caa9e), 'Dive'
(0x12d5326), 'Swing Jump Exit' (0x1330f1c), 'Swing Corner' (0x1385391), 'Zip Launch Exit' (0x13a7142), 'Wingsuit Glide' (0x1440b92),
'AdrenalinePerk' (0x1569f4c), 'BonusFocusOnSpecificAttackPerk' (0x156f0fa); the resets 0x10f2d50 / 0x10f3130 and 0x10f2f50 (sets the used
bars) are in the manager. The hit / kill reward is **0x1093480(hero cache, reward kind, ...)** -> 0x1093820 (the amount from
HeroSpiderAssaultConfig.Energies and the kind), then AddFocus at 0x1093535 with flags 2 or 0 (| 0x20); dev/finisher-4's hit (frame 4124)
was `AddFocus(3.0, flags 0)`. 0x1093480 is not ported; the host uses Energies.MeleeDefault / DefaultKill straight (finisher_host.h).
The decay 0x10f41f0 (a negative AddFocus over time, by the hero's config +0x1d8 / +0x1dc) is not hosted either.
