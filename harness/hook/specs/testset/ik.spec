# IK (docs/re/ik.md). IKManager weight update vf11 0x325da60: the manager (+0 vtable, hero 0x54196b0; +0x58 count)
# and its 0x60-byte entries before and after (+4 chain hash, +8 weight, +0xc target weight, +0x5c driven: weight =
# anim output named by the hash). Actor solve 0x28eada0: the block (+0 handle, +4 chain mask, +8 world) and its
# 0x48-byte slots (msm2::ik::Slot: weight, flags, result, world target) before and after.
hook ik_weights 325da60
  max_calls_per_frame 16
  pre  mgr    rcx 0x60
  pre  ents   [rcx+0x50] 0x300
  post ents   [@rcx+0x50] 0x300
hook ik_actor 28eada0
  max_calls_per_frame 16
  pre  block  rcx 0x60
  pre  slots  [rcx+0x50] 0x120
  post block  @rcx 0x60
  post slots  [@rcx+0x50] 0x120
