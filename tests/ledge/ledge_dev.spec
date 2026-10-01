# LedgePaths runtime curves and LedgePathHunter, full dumps for dev recordings (docs/re/ledgepaths.md).
# Too large for the test set union; tests/ledge reads it from dev/ledge-* sessions.

# Loader 0x14623f0: baked curve blob (rdx) -> runtime curve transform R (rcx), curve at R+0x80.
hook lp_curve 29e7c90
  callers 146255d-146255e
  pre  src   rdx 0x1000
  post R     @rcx 0xc0
  post pts   [@rcx+0x80] 0x600
  post up    [@rcx+0x88] 0x600
  post spl   [@rcx+0x90] 0x30
  post coef  [[@rcx+0x90]] 0x1800
  post sup   [[@rcx+0x90]+8] 0x600
  post seg   [[@rcx+0x90]+0x10] 0x400
  post smp   [@rcx+0xa0] 0x1000

# LedgePathHunter::Update 0xfa24f0: list config and the nine query spheres.
hook lp_update fa24f0
  pre  regs
  pre  hun   rcx+0x4c8b0 0xc0
  pre  mat   [[rcx+0x10]] 64
  post hun   @rcx+0x4c8b0 0xc0
  post shp   @rcx+0x4c970 0x900
hook lp_sphere 30f01e0
  callers fa274e-fa274f
  pre  regs
  pre  c     rdx 16
  post sh    @rcx 0x100

# Filler job 0xfa1bb0: context, then the hunter it resolves (candidates per list, config).
hook lp_fill fa1bb0
  pre  ctx   rcx 0xa8
hook lp_hun 29bd7b0
  callers fa1c08-fa1c09
  post regs
  post cfg   rax+0x4c8b0 0xc0
  post cnt   rax+0x562bc 0x24
  post cand  rax+0x4d298 0x9000
# Every candidate that passes the R+0x5c bit 12 test: its entity and R header.
hook lp_ent 28a8970
  callers fa1dc2-fa1dc3
  pre  h     rcx 4
  post regs
  post R     [rax] 0xc0

# Closest point on the curve: vertical-line mode, linear, spline.
hook lp_cpv 29e75a0
  callers fa1f7e-fa1f7f
  pre  regs
  pre  R     rcx 0xc0
  pre  pts   [rcx+0x80] 0x600
  pre  spl   [rcx+0x90] 0x30
  pre  coef  [[rcx+0x90]] 0x1800
  pre  seg   [[rcx+0x90]+0x10] 0x400
  pre  smp   [rcx+0xa0] 0x1000
  pre  a     r8 12
  pre  b     r9 12
  pre  args  rsp+0x28 0x18
  post regs
  post out   @rdx 12
  post t     [@rsp+0x28] 4
  post idx   [@rsp+0x30] 4
hook lp_cpl 29e7400
  callers fa1fa2-fa1fa3
  pre  regs
  pre  R     rcx 0xc0
  pre  pts   [rcx+0x80] 0x600
  pre  spl   [rcx+0x90] 0x30
  pre  coef  [[rcx+0x90]] 0x1800
  pre  seg   [[rcx+0x90]+0x10] 0x400
  pre  smp   [rcx+0xa0] 0x1000
  pre  p     r8 12
  post regs
  post out   @rdx 12
  post t     @r9 4
  post idx   [@rsp+0x28] 4
hook lp_cps 29e7250
  callers fa1fbd-fa1fbe
  pre  regs
  pre  R     rcx 0xc0
  pre  pts   [rcx+0x80] 0x600
  pre  spl   [rcx+0x90] 0x30
  pre  coef  [[rcx+0x90]] 0x1800
  pre  seg   [[rcx+0x90]+0x10] 0x400
  pre  smp   [rcx+0xa0] 0x1000
  pre  p     r8 12
  pre  args  rsp+0x28 0x10
  post regs
  post out   @rdx 12
  post t     @r9 4
  post idx   [@rsp+0x28] 4

# Local tangent at t (curve = R+0x80), then the side vector and the list entry.
hook lp_tan 310f410
  callers fa1fe8-fa1fe9
  pre  regs
  pre  C     rcx 0x40
  post out   @rdx 12
hook lp_side fa5e20
  callers fa2274-fa2275
  pre  v     rdx 12
  post out   @rcx 12
hook lp_entry faa110
  callers fa22f3-fa22f4
  pre  regs
  pre  q     [rsp+0x30] 12
  pre  side  [rsp+0x38] 12
  pre  tan   [rsp+0x40] 12
  post e     @rcx 0x44
