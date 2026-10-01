# HeroTraversalTracker second frame update 0xf348e0(trk, dt) (port/tracker/frame.cpp, tests/tracker/frame_test.cpp):
# effects 0xf36860, the +0x3e8 fall mode timer, UpdateAudio 0xf33910, timers 0xf35280 (tracker_timers.spec), wall
# run time 0xf376e0, +0x1bc, +0x771 bit 0, charge 0xf34cb0, +0x308 / +0x30c (wings mesh 0xf33370), the +0x328 lock
# 0x2a (ability_lock.spec al_add / al_release, ret in 0xf34b67 / 0xf34b6c) and the camera-space stick +0x3a0.
# [trk+0x48] is the HeroPointerCache: +0xb8 HTM, +0xf8 mover, +0x80 config owner, +0xa0, +0x128, +0x148.
hook trk_frame f348e0
  pre  regs
  pre  trk    rcx 0x780
  post trk    @rcx 0x780
  pre  tm     [[rcx+0x48]+0xb8]+0x740 0xc8
  pre  m6dc   [[rcx+0x48]+0xf8]+0x6dc 4
  pre  ca0    [rcx+0x48]+0xa0 8
  pre  c128   [[rcx+0x48]+0x128]+0x68 4
  pre  c148   [[rcx+0x48]+0x148]+0x48 1
  pre  swflag img+0xb220200 1
  pre  sw0    [[[[rcx+0x48]+0x80]+0x48]+0x5f8]+0xfa8 0x68
  pre  sw1    [[[[rcx+0x48]+0x80]+0x48]+0x618]+0xfa8 0x68
  pre  dbg    img+0x99c9700 3
  pre  wrs    img+0xb223c48 8
# Effects 0xf36860(trk, dt, 0): speed lines, hand contrails and the screen effect (not ported; replayed).
hook trk_fr_fx f36860
  callers f3490c-f3490d
  post trk    @rcx 0x780
# Charge jump update 0xf34cb0 (abilities_charge_jump.spec has the call's own inputs; replayed here).
hook trk_fr_charge f34cb0
  callers f34a8b-f34a8c
  pre  trk    rcx 0x780
  post trk    @rcx 0x780
# Components: HeroStateBase (UpdateAudio, ret 0xf3395e / 0xf33969: vtable = current state class), HeroStateFallLocal
# (ret 0xf33d23 / 0xf33d2e: +0x3a0 dive time, +0x3a8 dive), HeroStateJumpLocal (glue, ret 0xf34a13 / 0xf34a1e).
hook trk_fr_comp 29bd860
  callers f3395e-f3395f f33d23-f33d24 f34a13-f34a14
  pre  ret    rsp 8
  post regs
  post vt     rax 8
  post fl     rax+0x3a0 0x10
hook trk_fr_comp2 29bea20
  callers f33969-f3396a f33d2e-f33d2f f34a1e-f34a1f
  pre  ret    rsp 8
  post regs
  post vt     rax 8
  post fl     rax+0x3a0 0x10
# HeroStateBase procFlags test 0x119e2a0(state, mask): masks 8 and 0x10 (ret 0xf33a45 / 0xf33a56), 0x20 (0xf33dd3).
hook trk_fr_flags 119e2a0
  callers f33a45-f33a46 f33a56-f33a57 f33dd3-f33dd4
  pre  regs
  post regs
# ClassInfo_IsA: the HTM state vs HeroStateBeamEnter (ret 0xf349d3), [.data 0xb223c48] vs HeroStateWallRunIdle
# (0xf37881).
hook trk_fr_isa 29ba530
  callers f349d3-f349d4 f37881-f37882
  pre  ret    rsp 8
  post regs
# HeroStateJumpLocal vf19 (dive available), called through the vtable at 0xf34a29: 0x12e9910, and 0x12d3290 for
# HeroStateFallLocal and HeroStateStrafeFallLocal.
hook trk_fr_dive 12e9910
  callers f34a2f-f34a30
  post regs
hook trk_fr_dive2 12d3290
  callers f34a2f-f34a30
  post regs
# BasisFromDirectionY((0,1,0), camera Z row r8) for the stick (ret 0xf34c00).
hook trk_fr_basis 311e700
  callers f34c00-f34c01
  pre  camz   r8 12
