# DropoffHunter (hero component +0xe8, docs/re/dropoff-hunter.md, owner attach-port). D = rcx.
#
# AsyncRequestCollision 0xf0af60(D): state before/after, hero matrix, HeroMacroState bits +0x4c
# (vf 0x60 0x3480020 = (bits & mask) != 0: suspended 0x14004, swinging 0x10001000).
hook dh_issue f0af60
  pre  st   rcx 0x4a0
  pre  m    [[rcx+0x10]] 64
  pre  macro [[rcx+0x48]+0xa8]+0x4c 4
  post st   @rcx 0x4a0
# MoverStandard::GetVelocity(this, out, excludePlatform) called by the issue.
hook dh_vel 350f0e0
  callers f0af60-f0b6bb
  pre  regs
  post v    @rdx 12
# Probe issue: Coll_IssueSweep / Coll_IssueRay (mgr, u32* handle, params, from* r9, to* [rsp+0x28], radius).
hook dh_sweep 2c00900
  callers f0af60-f0b6bb
  pre  from r9 12
  pre  to   [rsp+0x28] 12
  pre  rad  rsp+0x30 4
  post h    rax 4
hook dh_ray 2c006d0
  callers f0af60-f0b6bb
  pre  from r9 12
  pre  to   [rsp+0x28] 12
  post h    rax 4
# Collect 0xf0c700(D): state before/after, hero matrix; the ready check, result getter and hit position
# it reads.
hook dh_collect f0c700
  pre  st   rcx 0x4a0
  pre  m    [[rcx+0x10]] 64
  post st   @rcx 0x4a0
hook dh_ready 2beead0
  callers f0c700-f0cb0c
  pre  h    rcx 4
  post regs
hook dh_result 2bff6f0
  callers f0c700-f0cb0c
  pre  h    rdx 4
  post regs
hook dh_hitpos 2bf1a40
  callers f0c700-f0cb0c
  post pos  rax 12
# Queries: highest point within a ring 0xf0bb50(D, out, maxDist, minDistSq) and nearest point
# 0xf0b700(D, A, out, flag).
hook dh_high f0bb50
  pre  regs
  pre  pts  rcx+0x290 0x200
  pre  pos  [[rcx+0x10]]+0x30 12
  post out  @rdx 12
hook dh_near f0b700
  pre  regs
  pre  pts  rcx+0x290 0x200
  pre  a    rdx 12
  post out  @r8 12
  post regs
