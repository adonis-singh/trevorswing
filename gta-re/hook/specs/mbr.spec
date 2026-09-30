# Stick to move-blend ratio: input normalisation and the desired-MBR setter (docs/re-gta/locomotion.md).
# rage::ioValue::GetNorm(this = ioValue, opts = {f32 deadzone, u32 flags}) -> xmm0, clamped to [-1, 1].
# Called for every input read (many per frame); the player's move axes are control+0xa850 (LR) and +0xa898 (UD).
hook io_norm 6d7ee0
  pre value rcx 0x40
  pre opts rdx 8
  post regs
  max_calls_per_frame 24
# SetDesiredMoveBlendRatio(this = ped+0x530, out = ped+0x58c, xmm2 = forward MBR, xmm3 = lateral MBR,
# stack byte arg 5). Limits at this+0x64/+0x68, flag this+0xb0 bit 6.
hook mbr_set d692d0
  pre regs
  pre self rcx 0xc0
  pre arg5 rsp+0x28 8
  pre out rdx 8
  post out @rdx 8
  max_calls_per_frame 24
