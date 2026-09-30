# Pole swing (docs/re/abilities/pole-swing.md). Record together with ground_entry.spec: its
# ge_request_state hook logs the caller of RequestState(ClassInfo 0x14b238be0 + image offset).
# Drive: find a horizontal pole (flag pole, scaffold bar) and jump or swing into it.

# Processor OnEnter(this, TransitionData* rdx).
hook ps_enter 121a700
  pre  regs
  pre  td     rdx 0x100
  post this   @rcx 0x1b0

# Processor per-frame (rotation around the pole).
hook ps_update 121acb0
  pre  regs
  pre  this   rcx 0x1b0
  post this   @rcx 0x1b0

# Driver CheckTransitions (release on kJump).
hook ps_check 121b4e0
  post regs

# Every state request with its caller; HeroStatePoleSwing requests have rdx = image + 0xb238be0.
hook SSM_RequestState 3676d30
  pre  regs
  pre  ret    rsp 8
  pre  data   r8 0x100
  post regs
