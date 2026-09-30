# Web wings (docs/re/abilities/web-wings.md).
# Drive: jump off a tall building, hold RT and tap the web-wings button (hold mode), glide, dive, steer.

# Input test (kSwing + kWingsuit, height gate) and TransitionWingsuitGlide.
hook ww_input 1138ee0
  pre  regs
  post regs
  max_calls_per_frame 4
hook fn_1120960 1120960
  pre  regs
  pre  tm     rcx+0xae0 0x10
  post regs
  max_calls_per_frame 4

# Glide driver (this, size 0x838).
hook ww_enter 14370c0
  pre  regs
  pre  td     rdx 0x100
  post this   @rcx 0x838

# Per-frame: 4 sub-steps of dive boost / aero / integrate / steer, then wind sampling.
hook ww_update 143fbe0
  pre  regs
  pre  this   rcx 0x838
  pre  mover  [[rcx+0x128]+0xf8] 0x460
  post this   @rcx 0x838
  post mover  [[@rcx+0x128]+0xf8] 0x460
hook ww_aero 14395e0
  pre  regs
  post regs
  max_calls_per_frame 4
hook ww_integrate 143b1f0
  pre  regs
  post regs
  max_calls_per_frame 4
hook ww_steer 1441c70
  pre  regs
  post regs
  max_calls_per_frame 4
hook ww_wind 14414f0
  pre  regs
  post regs

hook ww_check 14378d0
  post regs
