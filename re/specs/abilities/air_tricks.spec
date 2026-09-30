# Air tricks (docs/re/abilities/air-tricks.md).
# Drive: jump or release a swing, hold the trick-mode button, push the left stick in each direction.

# HTM input update: trick flags +0xaf8 (held), +0xafc (released), +0xb00 toggle, +0xb02 requested.
hook at_input 113d250
  post trick  @rcx+0xaf8 0x10

# TransitionAirTrick(HTM, desc* rdx, ...): stick +0x7a8/+0x7b0, +0x700/+0x708.
hook at_tm 1133780
  pre  regs
  pre  tm     rcx+0x700 0x10
  pre  stick  rcx+0x7a8 12
  post regs
  max_calls_per_frame 4

hook at_enter 12c2680
  pre  regs
  pre  td     rdx 0x100
  post this   @rcx 0x4e8

# Processor phaseA (trick chain / clip selection).
hook at_chain 12c3750
  pre  regs
  post this   @rcx 0x4e8
hook at_chain2 12c3350
  pre  regs

hook at_check 12c3cf0
  post regs
