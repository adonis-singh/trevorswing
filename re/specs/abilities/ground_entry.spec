# Ground states into swing (docs/re/abilities/ground-entry.md).
# Drive: stand, run, jump (A), hold RT in the air; also run off a roof edge and hold RT.

# HeroStateJump OnEnter(this, TransitionData* rdx): jump type +0x354 after.
hook ge_jump_enter 12db620
  pre  regs
  pre  td     rdx 0x100
  post this   @rcx 0x498

# Air motion shared by Jump/Fall/AirTrick drivers (this = driver, 0x3a0; Fall driver is 0x3c0).
# StandardFall* = HeroTraversalConfig+0x68.
hook ge_air_motion 12f0380
  pre  regs
  pre  this   rcx 0x3c0
  pre  mover  [[rcx+0x128]+0xf8] 0x460
  pre  cfg    [[[[rcx+0x128]+0x80]+0x48]+0x40]+0x68 0x10
  post this   @rcx 0x3c0
  post mover  [[@rcx+0x128]+0xf8] 0x460

# Shared air CheckTransitions; rax = transitioned.
hook HeroStateJumpLocal_CheckTransitions 12e8950
  pre  this   rcx 0x3c0
  post regs

# TransitionFall (ground lost).
hook ge_tm_fall 1103dc0
  pre  regs
  post regs
  max_calls_per_frame 4

# HeroLocal RequestState(this, ClassInfo* rdx, TransitionData* r8): every state request with its caller
# ([rsp] = return address). Finds the requester of states such as HeroStatePoleSwing.
hook ge_request_state f00f60
  pre  regs
  pre  ret    rsp 8
  pre  td     r8 0x100
  post regs
