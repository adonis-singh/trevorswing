# Slingshot launch (docs/re/abilities/slingshot.md). Needs SlingshotLaunchPerk.
# Drive: on the ground hold LT (aim) + A, steer with the left stick, release A.
# Driver HeroStateSlingshotPlantLocal (rcx, size 0x190); cache = [rcx+0x128]; mover = [cache+0xf8];
# HeroSlingshotConfig = [[[cache+0x80]+0x48]+0x11f8] (size 0x200).

hook sl_tm 111bd60
  pre  regs
  pre  tm     rcx+0x780 0x3a0
  post regs
  max_calls_per_frame 4

hook sl_enter 1311330
  pre  regs
  pre  td     rdx 0x100
  post this   @rcx 0x190
  post cfg    [[[[@rcx+0x128]+0x80]+0x48]+0x11f8] 0x200

# Charge timer (phaseA) and aim steering (phaseA).
hook sl_charge 13129f0
  pre  regs
  pre  this   rcx 0x190
  post this   @rcx 0x190
hook sl_aim 1312420
  post this   @rcx 0x190

# Launch: builds the SwingJump TransitionData (id 0x12) and calls HTM +0x3c0.
hook sl_launch 1311f20
  pre  regs
  pre  this   rcx 0x190
  pre  mover  [[rcx+0x128]+0xf8] 0x460
  post regs

# Shared launch velocity solver (also point launch; TraversalChargeBoostPerk).
hook sl_velocity 1396590
  pre  regs
  post regs
  max_calls_per_frame 4

hook sl_check 1311540
  post regs
