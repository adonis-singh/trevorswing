# Pad polls with their times for harness/present_reference.py (claude-perchcam: the stick's first rows through the
# input axis average). HTM input update 0x113d250 (port/state/tm_input.cpp): the TM before and after and the native
# clock object (C10E6e0: +0 time, +8 dt, +0x28 frame counter). Input_Axis 0x348aad0(input, hash, window), every
# caller: the averaged axis in xmm0 (its history walk is testset/input.spec in_hist).
hook at_input 113d250
  pre  regs
  pre  tm     rcx 0xbc0
  pre  clock  img+0xc10e6e0 0x30
  post tm     @rcx 0xbc0
hook ia_axis 348aad0
  pre  regs
  post regs
