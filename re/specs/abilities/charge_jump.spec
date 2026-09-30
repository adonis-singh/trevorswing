# Charged jump (docs/re/abilities/charge-jump.md).
# Drive: stand still, hold RT + A for ~1 s, release A. Then sprint, hold A, release.

# HeroTraversalTracker charge update (this = tracker): charge +0x2fc, timers +0x300/+0x304.
# cache = [tracker+0x48]; ChargeJumpStandard/Indoors = HeroTraversalConfig+0x1ce8 (0x140 bytes).
hook cj_charge f34cb0
  pre  regs
  pre  trk    rcx+0x2f0 0x20
  pre  cfg    [[[[rcx+0x48]+0x80]+0x48]+0x40]+0x1ce8 0x140
  post trk    @rcx+0x2f0 0x20

# IsChargeReady (al).
hook cj_ready f30f00
  post regs
  max_calls_per_frame 4

# TransitionIdle (picks IdleChargeJump when charging) and TransitionGroundJump (the launch).
hook cj_tm_idle 1103080
  pre  regs
  post regs
  max_calls_per_frame 4
hook cj_tm_groundjump 110f620
  pre  regs
  pre  tm     rcx+0x780 0x3a0
  post regs
  max_calls_per_frame 4
