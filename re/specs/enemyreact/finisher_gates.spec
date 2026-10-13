# Every gate between a finisher press (Y+B) and the start of the finisher, as read from the disassembly in
# docs/re/finisher.md. Load it next to focus.spec + picks.spec + state.spec (picks.spec already records wam_query,
# wam_pick, wam_run, wam_node, wam_mkmove, wam_start; this file adds nothing under those names). Every hook that is
# hot has `callers` or `within`; the rest run once or twice a frame. Reader: harness/recording.py (see
# docs/re/finisher.md for the offsets of each dump). Nothing here changes the game except the commented `copy` lines.
#
# Object chain used by the dump expressions (hero cache = [HeroWAMUser+0x58]):
#   cache+0x60 HeroAbilityLock, +0x68 HeroButtonCache, +0xb8 HeroTransitionManager, +0x128 lock-on gate object,
#   +0x178 melee manager, +0x188 HeroSpiderAssaultManager, +0x1e8 HeroWAMTargetPicker, +0x1f0 HeroWAMUser,
#   +0x208 WAMGraphAttackPicker, +0x2d8 the object whose +0x220 / +0x224 handles block the melee transition.

# 1. The chord reaches the picker's slot 6. HeroButtonCache_Pressed 0x1056720, only the call of the slot loop in
# 0xfcb280 (call at 0xfcb5af, returns to 0xfcb5b4). rdx is the action hash: kActiveFinisher is 0x80012eae (slot 6),
# kMelee 0x2221b6d3, kWebStrike 0x775e96e1. post regs rax = 1 on the press frames of the finisher. The dump is the
# cache's blocked-action list (4 hashes at +0x27ec, count at +0x27fc): a press whose hash is in it returns 0.
hook fin_pressed 1056720
  callers fcb5b4-fcb5b5
  pre  regs
  pre  blocked rcx+0x27ec 0x14
  post regs

# 2. The buffer survives only while the finisher is allowed: 0xfba430 (no HeroAbilityLock 0x38 / 3) and 0xfba480
# InCombo, both called at the end of the picker's buffer update for kind 6 (returns 0xfcba30 / 0xfcba3c). post rax =
# 1 on both keeps the press (picker +0x320). user = HeroWAMUser (0x190): +0x138 depth, +0x16c flags (bit 7 forces
# InCombo, bit 3 blocks the lock-on update), +0x168 frame gate, +0x140.. lock list. assault = HeroSpiderAssaultManager:
# +0x118 combo count (full bars; 0 until the first AddFocus after the bars are filled), +0x110, +0x108 bar count.
# alock = HeroAbilityLock object (lock 0x38 kActiveFinisher, 3 kMelee: look for their bits / entries).
hook fin_keep_lock fba430
  callers fcba30-fcba31
  pre  user    rcx 0x190
  pre  assault [[rcx+0x58]+0x188] 0x120
  pre  alock   [[rcx+0x58]+0x60] 0x80
  post regs
hook fin_keep_incombo fba480
  callers fcba3c-fcba3d
  pre  user    rcx 0x190
  pre  assault [[rcx+0x58]+0x188] 0x120
  post regs

# 3. The melee transition that takes the buffered press: HeroTransitionManager vf46 0x1108b50 (TM +0x170), once a
# frame in the states that melee. Returns 0 without asking the picker when TM+0x7c0 bit 3 (kMelee lock) is set or
# the handle object at [cache+0x2d8]+0x220 / +0x224 resolves. mirror = the HeroAbilityLock words copied each frame
# (TM+0x7c0 bit 3 kMelee, TM+0x7c4 bit 22 kStealthAttack, bit 24 kActiveFinisher). post rax = the query's result;
# vf45 0x1108c30 (TM +0x168) starts the move and the hero state.
hook fin_tm_melee 1108b50
  pre  mirror rcx+0x7c0 0x14
  pre  tmframe rcx+0xb60 0x18
  pre  carry   [[rcx+0x658]+0x2d8] 0x228
  post regs

# 4. The lock-on update 0xfbbe70 (HeroWAMUser, once a frame through 0xfbade0): its query is the finisher prompt's
# target list that kind 6 reuses (picker userLocks +0x14c). It runs only if no lock 0x38 / 3, InCombo, user +0x16c
# bit 3 clear, [cache+0x128] present, user +0x168 <= TM+0xb60 and 0x1049190([cache+0x128], 3 / 10) both false.
# gate = the object at [cache+0x128]; tmframe = TM+0xb60; mcfg = HeroMeleeConfig 0x1e8..0x288: the four finisher
# ranges (ground, air, air to ground, venom; 0x28 each: XZ, top, bottom, snap angles ...).
# If the next take has no second wam_query per frame after the bars are full, this hook shows which term fails.
hook fin_lock_update fbbe70
  pre  user    rcx 0x190
  pre  gate    [[rcx+0x58]+0x128] 0x40
  pre  tmframe [[rcx+0x58]+0xb8]+0xb60 4
  pre  assault [[rcx+0x58]+0x188] 0x120
  pre  alock   [[rcx+0x58]+0x60] 0x80
  pre  mcfg    [[[[[[rcx+0x58]+0x178]+0x48]+0x80]+0x48]+0x558]+0x1e8 0xa0
  post user    @rcx 0x190
  post regs

# 5. Target pick for kind 6. 0xfc8320 from the attack query (return 0xfc7cca) and from the picker's held-button
# prompt picks (returns 0xfcbbb0 / 0xfcbdbe). amp = the attack picker beyond the 0x350 bytes wam_query dumps: +0x78c
# lock entry (handle, type, kind, count +0x798), +0xf0 flags.
hook fin_tp_query fc8320
  callers fc7cca-fc7ccb
  pre  regs
  pre  amp rcx+0x350 0x4a0
  post regs
hook fin_tp_hold fc8320
  callers fcbbb0-fcbbb1 fcbdbe-fcbdbf
  pre  regs
  post regs

# 5b. SelectFinisher 0xfaded0 (kind 6, from fc8320 and from fn_eeaca0): post rax = the result slot (best index,
# best score, count, entries of 0x18) or 0. fin_valid is 0xfb51d0 (TP_Valid) for each candidate inside it: rdx =
# the filter (flags dword at +0xa0: 0x40 = the finisher test, 0x1 on ground, 0x200 near ground ok), r8 = the
# candidate actor (handle at +8 / +0xc, components at +0x58 / +0x80), post rax = valid.
hook fin_sel faded0
  pre  regs
  post regs
  post slot rax 0x58
hook fin_valid fb51d0
  within fin_sel
  pre  regs
  pre  filt rdx 0xd0
  pre  cand r8 0x90
  post regs

# 6. The tracker test, 0xfc4580(tracker, bars available): from fb51d0 (return 0xfb5483) and from the graph node
# CanDoFinisherOnTarget (return 0xfd773e). trk = WAMFinisherStateTracker (0x80: +0x10 actor, +0x4c WAMTarget handle,
# +0x50 Health handle, +0x5c bars required, +0x60 timer, +0x64 / +0x68 / +0x6c / +0x70 config floats, +0x74 flags
# (bit 0 finisher possible, 1 hold, 2 timer), +0x75, +0x76 flags (bit 0 needs a hostile hero)), owner = its actor.
# post rax = 1: allowed. Inside: fc4500 (level) and fc41b0 (a behavior on the target that blocks, rax != 0 = blocked).
hook fin_trk_ok fc4580
  callers fb5483-fb5484 fd773e-fd773f
  pre  regs
  pre  trk   rcx 0x80
  pre  owner [rcx+0x10] 0x90
  post regs
hook fin_trk_level fc4500
  within fin_trk_ok
  post regs
hook fin_trk_blocker fc41b0
  within fin_trk_ok
  post regs

# 7. The graph node CanDoFinisherOnTarget 0xfd7700 (post: no later node ran when the target gate fails; the node
# follows ButtonType kActiveFinisher in wam_node's list) and the context it reads. fin_ctx is the accessor
# 0x2bbed00 at the three finisher / stealth nodes (returns 0xfd7712, 0xfd777e, 0xfd846c, 0xfd839e); ctx = [rax+0xa8]:
# +0x24 button type, +0x28 combo tags, +0x38 targeting type, +0x4c focus, +0x50 combo depth (the bars available),
# +0x54 macro attack type, +0x70 target handle, +0x78 target actor, +0x80 WAMTarget component (0 = no target: the
# node fires its False output), +0xbc target WAMTarget flags (bit 21 aware of hero), +0xb4 facing degrees.
hook fin_node_cando fd7700
  pre  regs
  post regs
hook fin_ctx 2bbed00
  callers fd7712-fd7713 fd777e-fd777f fd846c-fd846d fd839e-fd839f
  post ctx [rax+0xa8] 0x150
  post regs

# 8. MoveStarted 0xfba4f0 (HeroWAMUser, called by the melee manager 0x10b87a0 for a finisher move: +0xd0 bit 0):
# the first sign that a finisher began. rdx = the move handle; user before / after shows depth, +0x134, +0x158 / +0x160.
hook fin_move_started fba4f0
  pre  regs
  pre  user rcx 0x190
  post user @rcx 0x190
  post regs

# --- optional: both change the game; use only after a take showed the matching gate closed. -------------------
# A. The combo count is 0 until the first AddFocus after the bars were forced full (dev/finisher-3: 0 at 11852, 3
#    from 12092). Copy the bar count over it so Y+B works from the first frame:
# hook fin_force_count 10f2b60
#   copy rcx+0x118 rcx+0x108 4
#   max_calls_per_frame 1
# B. The ground finisher's range is XZ 4.5, top 0.65, bottom -0.65 (heromeleeconfig). To finish a hunter standing
#    below the hero (Peter on a mounted gun: 2.8 m below) copy the air-to-ground range (bottom -5) over it. The
#    config pointer chain is the one 0x10b7370 returns (cache+0x178 -> +0x48 -> +0x80 -> +0x48 -> +0x558).
# hook fin_range 1108b50
#   copy [[[[[[rcx+0x658]+0x178]+0x48]+0x80]+0x48]+0x558]+0x1e8 [[[[[[rcx+0x658]+0x178]+0x48]+0x80]+0x48]+0x558]+0x238 0x28
