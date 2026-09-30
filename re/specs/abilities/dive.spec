# Dive (docs/re/abilities/dive.md): player fall-dive and the swing-fail dive (HeroStateAirDive).
# Drive A: jump off a tall building, press the fall-dive input. Drive B: hold RT high above open ground
# with nothing to attach to.

# HeroStateFallLocal vf45 (this = Fall driver, 0x3c0): jump type +0x354, dive flags +0x36c/+0x3a9,
# fall speed caps +0x24c/+0x250.
hook dv_fall 12d3750
  pre  regs
  pre  this   rcx 0x3c0
  post this   @rcx 0x3c0

# TransitionAirDive(HTM): +0xab0 once-per-air flag, +0xb54 swing-fail timer;
# SwingFailDiveData = HeroTraversalConfig+0x7b0 (config = [[[cache+0x80]+0x48]+0x40]).
hook dv_tm_airdive 111c4e0
  pre  tm     rcx+0xab0 0xb0
  pre  cfg    [[[[rcx+0x658]+0x80]+0x48]+0x40]+0x7b0 0x10
  post regs
  max_calls_per_frame 4

hook dv_airdive_enter 12bd2e0
  pre  regs
  pre  td     rdx 0x100
hook dv_airdive_check 12bd530
  pre  this   rcx 0x168
  post regs
