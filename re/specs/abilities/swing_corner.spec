# Swing corner / corner tether (docs/re/abilities/swing-corner.md). Needs CornerTetherPerk unlocked.
# Drive: swing past a building corner at >= 12 m/s, hold Dodge (B) and push the stick toward the building.
# HTM = HeroTransitionManager (rcx), driver = HeroStateSwingCornerLocal (rcx, size 0x1a8).
# cache = [driver+0x128] or [HTM+0x658]; mover = [cache+0xf8]; config = [[[cache+0x80]+0x48]+0x1218].

# TransitionSwingCorner(HTM, ...): input bits +0x7ff/+0x802, +0x7d4, speeds; rax = requested.
hook sc_tm 111a870
  pre  regs
  pre  tm     rcx+0x780 0x3a0
  pre  mover  [[rcx+0x658]+0xf8] 0x460
  post regs
  max_calls_per_frame 4

# Driver OnEnter(this, TransitionData* rdx): pivot +0x144, velocity +0x150, radius +0x174, markup flag +0x1a5.
hook sc_enter 1384bb0
  pre  regs
  pre  td     rdx 0x100
  post this   @rcx 0x1a8
  post cfg    [[[[@rcx+0x128]+0x80]+0x48]+0x1218] 0xd0

# Driver per-frame update (from phaseA batch 0x1385460), dt in xmm1.
hook sc_update 1385fa0
  pre  regs
  pre  this   rcx 0x1a8
  pre  mover  [[rcx+0x128]+0xf8] 0x460
  post this   @rcx 0x1a8
  post mover  [[@rcx+0x128]+0xf8] 0x460

# Speed boost / momentum and the pivot motion (called from sc_update).
hook sc_speed 1385d50
  pre  regs
  post regs
hook sc_motion 1386420
  pre  regs
  post this   @rcx 0x1a8

# SwingCornerCollision::IssueArcCollision; arc distance ends up in driver +0x180.
hook sc_arc 10058e0
  pre  regs
  max_calls_per_frame 4

# Driver CheckTransitions; rax = transitioned.
hook sc_check 1384e80
  pre  this   rcx 0x1a8
  post regs
