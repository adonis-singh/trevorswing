# HeroStateMeleeAir with a target (the air combo on an enemy in the air: docs/log/claude-combatfix.md "Round two"): the driver's
# OnEnter, motion, facing and hit handler, the processor's OnEnter and update, the manager's motion as the state asks it, the
# TargetSpaceChecker push and TM +0x140 (the jump off the target). For a replay of port/state/melee_air.cpp's manager branches and
# of the host's order (tests/state/melee_air_oracle.cpp has them against the exe on random inputs; no take had the move).
# Drive: the hero has to be in a jump with the enemy in the air. MSM2's way up after a launcher is the JUMP button during the launcher
# (HeroStateMeleeSynced's check: jump pressed and the target's WAMTarget bit 3 -> TM +0x138, HeroStateJumpToAirTarget), not more X: in
# dev/hitaudio-3 (launch@1.2*5) the hero stays on the ground after every landed launcher and the X taps play the ground combo. So a
# harness/fight.py step that holds X for the launcher (1.2 s), taps A at the end of the hold, waits about 0.3 s and taps X three or four
# times 0.3 s apart; the enemy must be one a launcher lifts (the plain hunters; shields and heavies may refuse it),
# together with data/scratch/claude/fight_min.spec (state_enter, hero_update, sam_solve, nav_hero). None of these addresses is hooked
# by hit_audio / hit_effects / finisher_feel / hit_pause / health / fight_min.

# ---- the driver (HeroStateMeleeAirLocal, 0x488 bytes)
# OnEnter 0x12444a0(drv, data): the targets +0x3a0, the location +0x3b0, the flags +0x480; data is the 0xc0-byte MeleeAirData.
hook ma_enter 12444a0
  pre  drv    rcx 0x488
  pre  data   rdx 0xc0
  post drv    @rcx 0x488
# vf56 0x1245250(drv, &out, &dir, mag xmm3, disp [rsp+0x28], spd, cp, dt [rsp+0x40]): the frame's travel.
hook ma_vf56 1245250
  pre  regs
  pre  drv    rcx 0x488
  pre  stk    rsp+0x28 0x20
  post drv    @rcx 0x488
  post out    @rdx 0xc
# vf57 0x1245be0(drv, &out): the facing.
hook ma_vf57 1245be0
  post out    @rdx 0xc
# 0x12462d0(drv, &out, &disp, dt xmm3): the TargetSpaceChecker push (called by vf56's manager branches).
hook ma_space 12462d0
  pre  regs
  pre  disp   r8 0xc
  post out    @rdx 0xc
# 0x1246ca0(drv, force dl): the heading toward the target (OnEnter's tail and every update).
hook ma_face 1246ca0
  pre  regs
  pre  drv    rcx 0x488
  post drv    @rcx 0x488
# 0x1246980(drv, target edx): the move's hit arrived (bit 0 of +0x480, the speed records).
hook ma_hit 1246980
  pre  regs
  pre  drv    rcx 0x488
  post drv    @rcx 0x488

# ---- the processor (HeroStateMeleeAir, +0x498 the manager's handle, +0x49c the targets, +0x4e4 the flags)
hook ma_proc_enter 1242f30
  pre  proc   rcx 0x4f0
  pre  data   rdx 0xc0
  post proc   @rcx 0x4f0
# its update 0x12442e0(proc, dt xmm1) (the batch 0x1243c90 inlines the same body: when this hook is silent, read ma_vf56's frames)
hook ma_proc_update 12442e0
  pre  proc   rcx 0x4f0
  post proc   @rcx 0x4f0
hook ma_proc_exit 12439e0
  pre  proc   rcx 0x4f0

# ---- the manager as the state asks it
# 0x369f210(manager, id edx, &disp r8, &face r9, 0): only the driver's calls (vf56, vf57).
hook ma_motion 369f210
  callers 1245250-1245bd1 1245be0-1245ce8
  pre  regs
  pre  mgr    rcx 0xcb0
  pre  face   r9 0xc
  post disp   @r8 0xc
  post face   @r9 0xc
# 0x36a1040(manager, id): aligned, as vf56, 0x12462d0, 0x1246ca0 and the processor's update ask.
hook ma_aligned 36a1040
  callers 1245250-1245bd1 12462d0-124679c 1246ca0-1246e41 12442e0-12443fc 1243c90-1243e40
  post regs

# ---- TM +0x140 0x1108130(tm, target rdx, force r8b, dir r9): the jump off the target, asked by TM +0x148 after the move's window.
hook ma_jumpoff 1108130
  pre  regs
  post regs
