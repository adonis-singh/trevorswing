# Clip evaluation for the engine's anim port (engine/src/core/anim.cpp, owner engine-world): the motion-tree jobs that
# evaluate clips into frames, and the blended frame the mover extractor reads.
# Job dispatcher 0x22dd600(rcx = job): +0 u32 type (0 = mover delta), +8 frame buffer, +0x10 owner (+0x2e0 -> +0x30
# frame layout), +0x18 crAnimation, +0x20 time, +0x28 delta, +0x30 start, +0x38 end (type 0: time clamped to
# [start, end], then 0x1d2ff80 -> 0x1d36810 mover delta, written into the buffer's mover DOFs 5/6 by 0x1d354f0).
hook clip_job 22dd600
  pre job rcx 0x40
  pre anim [rcx+0x18] 0x50
  pre seq0 [[[rcx+0x18]+0x40]] 0x20
  post buffer [@rcx+8] 0x300
  max_calls_per_frame 512
# 0x1d36810 mover delta as the mover job calls it: rdx anim, xmm2 time, xmm3 delta, [rsp+0x28] start, [rsp+0x30] end,
# [rsp+0x38] out {quat, translation}; al = ok.
hook clip_mover_delta 1d36810
  callers 1d2ff80-1d2ffdf
  pre regs
  pre args rsp+0x28 0x18
  post out [@rsp+0x38] 0x20
  post regs
  max_calls_per_frame 512
