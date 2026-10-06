# Game setting 0x6a as 0x11382a0 (TransitionJump's held-B queue) reads it: 0x3603cd0(settings, &id) -> al.
hook dodge_setting 3603cd0
  callers 11382a0-1138316
  pre  regs
  pre  id     rdx 4
  post regs
hook dodge_queued 11382a0
  post regs
