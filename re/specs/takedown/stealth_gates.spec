# Every gate between X (melee tap) near an unaware enemy and the start of a stealth takedown, plus the three other
# routes (HTM slots 152..155, the web-strike takedown, 0x10f87d0 / 0x10f83c0), as read from the disassembly in
# docs/re/takedown.md. NOT RECORDED YET: written in the recon round (2026-10-12) from the decompilation, never loaded.
# Load it next to picks.spec (wam_query, wam_pick, wam_run, wam_node, wam_mkmove, wam_start), finisher_gates.spec
# (fin_ctx already covers the ctx accessor 0x2bbed00 at 0xfd8450 and 0xfd8390 through its callers filter), state.spec
# and syncanim_host.spec (sam_*, cc_solve: the anchor kind / mode / project of the synced manager, the camera). Hook
# names here start with td_; a name can only be hooked once per process.
#
# Object chain (hero cache = [HeroTransitionManager+0x658]): cache+0x60 HeroAbilityLock, +0x160 (hero invulnerable
# byte +0x94), +0x188 HeroSpiderAssaultManager (+0xd8 bit 0 set by a takedown), +0x1a0 the stealth POI manager
# (HeroStealthAttackManager, inferred), +0x1f0 HeroWAMUser (+0xec state flags, bit 0x40000 kStealthTakedown),
# +0x208 WAMGraphAttackPicker (+0x310 slot, +0x314 kind, +0x320 buffered).

# 1. The move reaches the transition manager. TM vf45 0x1108c30 (TM +0x168): rdx = the query result (0x90 bytes: +0x00
# the move handle, +0x14 the direction). Unguarded read of [[move+0x90]+0x258] at 0x1108e52: td_move is the move
# resolver 0xfbe2c0 inside it (post rax = the WamMove, 0x1c0 bytes: +0x90 the def, +0x98 the variety, +0xd0 the
# selector mask, bit 10 kStealth, bit 12 kTraversalStrike); td_def dumps the def (+0x258 the HeroStateType object,
# +0x260 its type info, whose +8 is the type hash; the null case shows as an unreadable dump), td_hst the object (the
# first 8 bytes are its vtable: the class), td_hstinfo the info. mirror = TM +0x7c0 (bit 3 kMelee lock, TM+0x7c4 bit 22
# kStealthAttack lock 54). THE question this answers: what [def+0x258] holds for StealthKill / StealthKillFront
# when MSM2 starts them (null in the asset).
hook td_tm168 1108c30
  pre  regs
  pre  q rdx 0x90
  pre  mirror rcx+0x7c0 0x14
  post regs
hook td_move fbe2c0
  within td_tm168
  post move rax 0x1c0
  post def [rax+0x90] 0x2a0
  post hst [[rax+0x90]+0x258] 0x100
  post hstinfo [[rax+0x90]+0x260] 0x40
  post variety [rax+0x98] 0x60

# 2. The aware bit. wt_upd 0xfde4b0 (WAMTarget update, every target every frame) is the only writer found of bit 21
# (kAwareOfHero 0x200000 of +0x108): +0x4c = the actor's handle-pair for the bot component whose vf+0x50 answers the
# awareness byte (3 or 4 = aware), +0x60 = the awareness component (its +0x150 mask indexed by the hero's player
# number) when it exists. Post dump of the component (flags +0x108 / +0x10c / +0x110, handles +0x4c / +0x60 /
# +0x70, the aware timer +0x130) plus the global combat mode 0xc1e5a60 (1: all aware, 3: none aware). Hot: one record
# per target per frame; cap it. If wt_upd is already loaded (state.spec / fight.spec) drop this hook and read its
# dump instead.
hook td_wt fde4b0
  max_calls_per_frame 16
  pre  wt rcx 0x150
  post wt @rcx 0x150
  post mode img+0xc1e5a60 4

# 3. The graph nodes of the ground route need no hook of their own: wam_node (picks.spec) lists the handlers that ran
# (0xfd8170 MacroAttackType, 0xfd7670 ButtonType, 0xfd80f0 HeroLocationType, 0xfd89b0 TargetLocationType, 0xfd8450
# IsTargetStealthable, 0xfd8ba0 TargetState, 0x3578480 CompareFloats, 0xfd8390 IsBehindTarget, 0xfd7dd0 HasComboTag,
# 0xfd78e0 CollisionFeature, 0xfd6f40 WAMAction) and fin_ctx dumps ctx = [[2bbed00()]+0xa8] 0x150 at 0xfd8450 and
# 0xfd8390: ctx+0x54 the user flags (bit 0x2000 kInvisible skips the behind test), +0xb4 the signed facing angle in
# degrees (behind = |angle| >= 180 - HeroMeleeConfig +0x70c), +0xbc the target's WAMTarget flags (bit 21 aware), +0xc0
# bit 0 (HitReactGame present and its +0x310 object's byte +0x95 set: 0x69a2d0), +0x98 the target's location type.

# 4. The takedown component (HeroStealthAttackManager, inferred): 0x10f87d0 begin (called by the melee manager's
# StartMove 0x10b87a0 at 0x10b8c99 for a kStealth move, and by the five states at 0x12660c5 / 0x12684c0 / 0x1269a17 /
# 0x126c6f9 / 0x126d69b), 0x10f83c0 end. rdx = the target handle list ({?, ?, count, handles...}); the object is
# 0x15a1+ bytes: +0x48 cache, +0x68 mode, +0x1588 random word, +0x1598 victim-side byte, +0x15a0 bit 0 active.
hook td_begin 10f87d0
  pre  regs
  pre  mgr rcx 0x1600
  pre  list rdx 0x40
  post regs
  post mgr @rcx 0x1600
hook td_end 10f83c0
  pre  regs
  pre  mgr rcx 0x1600
  pre  list rdx 0x40
  post mgr @rcx 0x1600

# 5. The stealth POI route (perch pull-up, wall, ceiling, vent): the manager's finder 0x10f79f0 (rcx = manager, dl =
# check-the-aim-flag) returns a record (+0x00 the first handle, +0x08 target count, +0x10 type 2 / 4 / 8 / 0x10 / 0x20 /
# 0x40, +0x14 ..) or null; the resolver 0x10f7700 maps it to the config entry (StealthAttack*AnimData, the hero
# anim and bot anim names at +0x28 / +0x38). The four HTM slots call them: 0x1121d50 (152 PerchPullUp), 0x1121ef0
# (153 wall / ceiling vent), 0x11221d0 (154), 0x11222d0 (155 CeilingTakeDown); post rax = the state request answered.
# The slots run every frame in the states that list them (htm_slots.tsv): the finder is cheap, the hooks capped.
hook td_poi_find 10f79f0
  max_calls_per_frame 4
  pre  mgr rcx 0x1600
  post rec rax 0x40
  post regs
hook td_poi_resolve 10f7700
  max_calls_per_frame 4
  pre  rec rdx 0x40
  post cfg rax 0x80
hook td_htm152 1121d50
  max_calls_per_frame 2
  pre  regs
  pre  mirror rcx+0x7c0 0x14
  post regs
hook td_htm153 1121ef0
  max_calls_per_frame 2
  pre  regs
  pre  mirror rcx+0x7c0 0x14
  post regs
hook td_htm154 11221d0
  max_calls_per_frame 2
  pre  regs
  post regs
hook td_htm155 11222d0
  max_calls_per_frame 2
  pre  regs
  pre  mirror rcx+0x7c0 0x14
  post regs

# 6. The web-strike takedown. TM +0x260 0x110c8a0 (kWebStrike press, Y) requests HeroStateWebLineFire; the slots
# 0x4e8 (0x11225d0, kind 2 type 3) and 0x4f0 (0x1122670, kind 1 type 2, flag 0x20) ask the picker for the strike move
# (TraversalStrike*: kTraversalStrike | kStealth) and request HeroStateTraversalStrikeFlight (ClassInfo 0xb258580).
hook td_htm157 11225d0
  pre  regs
  post regs
hook td_htm158 1122670
  pre  regs
  post regs
