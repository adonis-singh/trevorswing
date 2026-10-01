# WallContourProbe (hero component, docs/re/wall-probe.md, owner attach-port). P = rcx; state dumps skip the
# component header (+0x48..+0x1ca8).
#
# Phase 0: clearance 0xf56700(P, dt xmm1) then collect 0xf4fd90(P) (the wall run also calls the collect).
# MoverStandard radius [[P+0x48]+0xf8]+0x78. The clearance's post state is the next collect's pre state.
hook wp_clear f56700
  pre  regs
  pre  st   rcx+0x48 0x1c60
  pre  rad  [[rcx+0x48]+0xf8]+0x78 4
hook wp_collect f4fd90
  pre  st   rcx+0x48 0x1c60
  post st   @rcx+0x48 0x1c60
# Phase 3: 0xf56370(P) = wall state update 0xf56fe0(P, dt xmm1) + issue.
hook wp_wall f56fe0
  pre  regs
  pre  st   rcx+0x48 0x1c60
  post st   @rcx+0x48 0x1c60
hook wp_issue f56370
  post st   @rcx+0x48 0x1c60
# Engine answers inside the probe (callers: return addresses of the probe's own call sites, without the
# contour searches 0xf52650 and the contour collect 0xf55640).
hook pi_ray 2c006d0
  callers f516b0-f52361 f533ea-f53507 f62d70-f63342
  pre  ret    rsp 8
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  post h      rax 4
hook pi_sweep 2c00900
  callers f51678-f523c7 f564f2-f56eb4 f62d58-f62e15
  pre  ret    rsp 8
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  pre  rad    rsp+0x30 4
  post h      rax 4
# 0x2c007d0(mgr, out, params, a, b, radius, move*).
hook wp_capsule 2c007d0
  callers f51270-f51271
  pre  a      r9 12
  pre  b      [rsp+0x28] 12
  pre  rad    rsp+0x30 4
  pre  move   [rsp+0x38] 12
  post h      rax 4
# 0x2c00950(mgr, params, from, to, radius): answered in the call; HitList* in rax.
hook wp_now 2c00950
  callers f56a31-f56a59
  pre  from   r8 12
  pre  to     r9 12
  pre  rad    rsp+0x28 4
  post regs
  post hl     rax 0x10
  post hits   [rax] 0x100
hook sel_result 2beea10
  callers f4fe13-f4ff72 f53ba2-f54cb9 f55bde-f56c10 f63b15-f63b16
  pre  h      rcx 4
  post regs
  post hl     rax 0x10
  post hits   [rax] 0x100
hook dh_ready 2beead0
  callers f56bfe-f56bff f63b05-f63b06
  pre  h    rcx 4
  post regs
hook zip_cq_id 2bf17e0
  callers f53fd8-f553be f63be7-f63be8
  pre  ret    rsp 8
  post id     @rdx 4
hook wrx_pos 29ba760
  callers f50108-f5680c
  post regs
  post pos    rax 12
hook wr_cfg_dd60 107dd60
  callers f51e3a-f5679b
  pre  regs
  post ret    rax 0x100
# 0x1423c00(out, actor, &normal, angle, 0, 0): lane direction.
hook wp_lane 1423c00
  callers f51b8b-f51b8c
  pre  n      r8 12
  post out    @rcx 12
