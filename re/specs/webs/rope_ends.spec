# The hero's rope manager per frame, for where each web line leaves and ends (claude-airwebs, 2026-10-22): the slot points the manager
# keeps (hands: webStart +0x288, gunAttach +0x30c, webAttach +0x390, webEnd +0x414, 12 B a slot, slots 0 = left hand, 1 = right), every rope
# after its update (near / far end, points, kind, slot, +0x984), the far end the update reads, and the API calls that put a rope's far end
# on a point, an entity or an entity's joint. A trimmed copy of testset/webline.spec (no per-rope config and hero records: 40 KB a rope a frame).
hook wl_mgr_update 10e9550
  pre  regs
  post mgr    @rcx 0x630

hook wl_rope_update aafef0
  pre  clock  img+0xc10e6f4 4
  post rope   @rdx 0xa18

hook wl_far_end aad4c0
  callers aafef0-ab1f00
  post out    @rdx 12

hook wl_acquire aac7a0
  pre  regs
  pre  ret    rsp 8
  pre  handle rdx 4
  pre  args   rsp+0x28 0x18
  post regs
  post handle @rdx 4
hook wl_target ab5290
  pre  regs
  pre  pt     r9 12
  pre  args   rsp+0x28 8
hook wl_target_pt ab51d0
  pre  regs
  pre  pt     r8 12
hook wl_release ab25e0
  pre  regs
  pre  handle rdx 4
hook wl_slot ab5170
  pre  regs
hook wl_joint ab5230
  pre  regs

# Whether an anim event's clip instance is alive for its handler (0x3258280(msg): the instance handle at msg+0x3c in the instance table, not blending out):
# the StartWebLineEvent handler 0x1032d90 returns when it is not. The message and the answer.
hook wl_event_enabled 3258280
  callers 1032b30-1032e70
  pre  regs
  pre  msg    rcx 0x140
  post regs
