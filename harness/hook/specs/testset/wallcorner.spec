# WallCornerHunter (port/wallcorner, tests/wallcorner, docs/re/abilities/wall-corner.md): the hero component at
# [cache+0x298], 0x2358 bytes. The four phases with the whole component before and after, the engine calls of
# the hunter code (0xf57a60-0xf5bad0) by call site, the ray batch callbacks with their return, and the readers.

# Phases. Phase 0 also gets its inputs: actor matrix, MoverStandard +0x70/+0x74, frame id and the .data
# constants (0x99c1870 90 / 40 / 90 / 0.75, 0x99c182c 0.4).
hook wcn_p0 f597c0
  pre  regs
  pre  h      rcx 0x2358
  pre  xform  [[rcx+0x10]] 64
  pre  mstd   [[rcx+0x48]+0xf8]+0x70 8
  pre  frame  img+0xc10e6f4 4
  pre  consts img+0x99c1870 0x10
  pre  c182c  img+0x99c182c 4
  post h      @rcx 0x2358
hook wcn_p1 f59fe0
  pre  h      rcx 0x2358
  post h      @rcx 0x2358
hook wcn_p2 f5a340
  pre  h      rcx 0x2358
  post h      @rcx 0x2358
# Phase 3 thunk (list of components, count).
hook wcn_p3 f57b40
  pre  regs
  pre  h      [rcx] 0x2358
  post h      [@rcx] 0x2358

# Phase 0 engine answers: MoveProcessorGroundWallCrawl surface samples (row r8, col r9) and 0x14541f0(actor).
hook wcn_surf 152db40
  callers f59b77-f59b78
  pre  regs
  post out    @rdx 0x28
hook wcn_vol 14541f0
  callers f59936-f59937
  post regs

# Requests (handle at return) and results.
hook wcn_ray 2c006d0
  callers f57a60-f5bad0
  pre  ret    rsp 8
  pre  req    r8 0x18
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  post h      rax 4
hook wcn_sweep 2c00900
  callers f57a60-f5bad0
  pre  ret    rsp 8
  pre  req    r8 0x18
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  pre  rad    rsp+0x30 4
  post h      rax 4
hook wcn_capsule 2c007d0
  callers f57a60-f5bad0
  pre  ret    rsp 8
  pre  req    r8 0x18
  pre  a      r9 12
  pre  b      [rsp+0x28] 12
  pre  rad    rsp+0x30 4
  pre  move   [rsp+0x38] 12
  post h      rax 4
hook wcn_batch 2c00740
  callers f57a60-f5bad0
  pre  ret    rsp 8
  pre  req    rdx 0x18
  pre  from   r8 0xc0
  pre  to     r9 0xc0
  pre  user   rsp+0x48 8
  post out    [@rsp+0x30] 0x40
hook wcn_take 2beea10
  callers f57a60-f5bad0
  pre  ret    rsp 8
  pre  h      rcx 4
  post regs
  post list   rax 0x10
  post hits   [rax] 0x200
hook wcn_peek 2beea90
  callers f57a60-f5bad0
  pre  ret    rsp 8
  pre  h      rcx 4
  post regs
  post list   rax 0x10
  post hits   [rax] 0x200
hook wcn_release 2bff6f0
  callers f57a60-f5bad0
  pre  h      rdx 4
hook wcn_entity 2bf17e0
  callers f57a60-f5bad0
  post out    @rdx 4
hook wcn_nocrawl 146ad80
  callers f57a60-f5bad0
  pre  ret    rsp 8
  pre  p      rcx 12
  pre  n      rdx 12
  post regs

# Batch callback (user rcx, ray edx, first hit r8, count r9, group [rsp+0x28]) with its return. The hunter as
# the callback finds it (0x29bd7b0 from 0xf58056): records 0, 1, 7 of both banks and the tail.
hook wcn_cb f57fe0
  pre  regs
  pre  hit    r8 0x20
  post regs
hook wcn_cbh 29bd7b0
  callers f5805b-f5805c
  post r01a   rax+0x50 0x450
  post r7a    rax+0xf68 0x228
  post r01b   rax+0x1190 0x450
  post r7b    rax+0x20a8 0x228
  post tail   rax+0x22d0 0x88
hook wcn_gget 2bf3400
  callers f57fe0-f588f0
  pre  regs
  post from   @r8 16
  post to     @r9 16
hook wcn_gset 2bf3e90
  callers f57fe0-f588f0
  pre  regs
  pre  from   r8 12
  pre  to     r9 12

# Readers: record getter (ToStand, the crawl's edge turn) with the flip state, max angle reader and setter.
hook wcn_get f58b20
  pre  ret    rsp 8
  pre  regs
  pre  tail   rcx+0x22d0 0x88
  pre  frame  img+0xc10e6f4 4
  post rec    rax 0x228
hook wcn_maxang f58ba0
  pre  ret    rsp 8
  post regs
hook wcn_setang f59700
  pre  regs
  post ang    @rcx+0x2350 4
