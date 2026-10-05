# The melee driver's ground contact (docs/re/abilities/swing-kick.md "Landing", claude-aim): HeroStateMeleeBaseLocal's
# CheckTransitions 0x1249e80 with its driver words and the move's WAMHeroStateTypeMeleeBase asset (UseLandingState
# +0x2c, read by vf19 0x124a6f0) and outro data, the swing kick driver's vf27 0x125c110 with its TM slots, the window
# chains it ends in, and HeroStateMeleeLand / MeleeLandIdle where a move lands into them. Replay target:
# tests/state/melee_land_oracle.cpp's port (port/state/melee_land.cpp).
hook mel_check 1249e80
  pre  regs
  pre  drv    rcx+0x140 0x60
  pre  f6dc   [[rcx+0x128]+0xf8]+0x6dc 4
  pre  graph  [[rcx+0x128]+0x50]+0xa0 16
  post regs
  post drv    @rcx+0x140 0x60
hook mel_move fbe2c0
  callers 1249e80-124a63a 124a6f0-124a80e 125c110-125c247
  post regs
  post flags  rax+0xd0 4
  post asset  [[rax+0x90]+0x258] 0x40
  post outro  [[rax+0x90]+0x248] 0x10
hook mel_vf19 124a6f0
  pre  drv    rcx+0x180 0x1c
  post drv    @rcx+0x180 0x1c
hook mel_vf27 125c110
  pre  regs
  post regs
hook mel_tmd0 11050c0
  callers 125c110-125c247
  post regs
hook mel_tm668 112c300
  callers 125c110-125c247
  pre  regs
  post regs
hook mel_window 119fb80
  callers 1249e80-124a63a
  pre  regs
  pre  w      rdx 0x30
  post regs
hook mel_animtr 11a0420
  callers 1249e80-124a63a
  pre  regs
  pre  w      rdx 0x30
  post regs
hook ml_penter 124f500
  pre  regs
  pre  data   rdx 0x60
hook mli_penter 124f6c0
  pre  regs
  pre  data   rdx 0x60
hook ml_dcheck 1250000
  pre  regs
  pre  drv    rcx+0x378 0x50
  post regs
  post drv    @rcx+0x378 0x50
hook mli_dcheck 124fa90
  pre  regs
  pre  drv    rcx+0x1c8 0x20
  post regs
  post drv    @rcx+0x1c8 0x20
