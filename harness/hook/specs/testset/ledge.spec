# LedgePaths runtime curves and LedgePathHunter (docs/re/ledgepaths.md, tests/ledge). Sampled: every record
# carries its own inputs. Curve dumps hold 32 points / segments; tests skip longer curves.
# Mid-function hooks (fa1ec9, fa1fe8) are pre-only; r11 is unused in 0xfa1bb0.

# Loader 0x14623f0: baked curve blob (rdx) -> runtime curve transform R (rcx), curve at R+0x80.
hook lp_curve 29e7c90
  callers 146255d-146255e
  max_calls_per_frame 16
  pre  src   rdx 0x1000
  post R     @rcx 0xc0
  post pts   [@rcx+0x80] 0x180
  post up    [@rcx+0x88] 0x180
  post spl   [@rcx+0x90] 0x30
  post coef  [[@rcx+0x90]] 0x600
  post sup   [[@rcx+0x90]+8] 0x180
  post seg   [[@rcx+0x90]+0x10] 0x100
  post smp   [@rcx+0xa0] 0x400

# LedgePathHunter::Update 0xfa24f0: list config, hero matrix, the camera matrix it takes the forward row from
# (HeroCameraManager vf16 0x1059030, returns the matrix pointer) and the nine query spheres 0x30f01e0.
hook lp_update fa24f0
  pre  regs
  pre  hun   rcx+0x4c8b0 0xc0
  pre  mat   [[rcx+0x10]] 64
  post hun   @rcx+0x4c8b0 0xc0
hook lp_cam 1059030
  callers fa25db-fa25dc
  post m     rax 64
hook lp_sphere 30f01e0
  callers fa274e-fa274f
  pre  regs
  pre  c     rdx 16

# Filler 0xfa1bb0, bounds precheck at the 'ja reject' after vcomiss xmm3 (distance^2), xmm0 ((radius+pad)^2):
# rsi list, rdi hunter, r14 entity ([r14] = its transform, null for some), hero position at rsp+0x50.
hook lp_bnd fa1ec9
  max_calls_per_frame 8
  pre  regs
  pre  cfg   rdi+0x4c8b0 0xc0
  pre  P     rsp+0x50 12
  pre  X     [r14] 0x80
# Filler after the closest point and tangent (0xfa1fe8), before the accept tests: rbx = candidate R, rsi
# list, rdi hunter, r12 = buffer * 9 + list, k = candidate index. Size-0 dumps record a register value.
hook lp_dec fa1fe8
  max_calls_per_frame 4
  pre  ls    rsi 0
  pre  hun   rdi 0
  pre  bl    r12 0
  pre  R     rbx 0xc0
  pre  pts   [rbx+0x80] 0x180
  pre  spl   [rbx+0x90] 0x30
  pre  coef  [[rbx+0x90]] 0x600
  pre  seg   [[rbx+0x90]+0x10] 0x100
  pre  cfg   rdi+0x4c8b0 0xc0
  pre  cnt   rdi+0x4c860 0x48
  # 0xfa1d18..0xfa1d61 freezes these four list limits before filtering candidates.
  pre  limits rbp-0x80 16
  pre  P     rsp+0x50 12
  pre  k     rbp-0x48 8
# Entry write 0xfaa110 (accepted candidates only), keyed to lp_dec by candidate index and entry address: every
# call (lp_acc), and sampled with the entry bytes (lp_entry).
hook lp_acc faa110
  callers fa22f3-fa22f4
  pre  k     rbp-0x48 8
  pre  e     rcx 0
hook lp_entry faa110
  callers fa22f3-fa22f4
  max_calls_per_frame 8
  pre  k     rbp-0x48 8
  pre  h     rdx 0
  post e     @rcx 0x44

# Closest point on the curve (vertical-line mode, linear, spline) and the local tangent.
hook lp_cpv 29e75a0
  callers fa1f7e-fa1f7f
  max_calls_per_frame 1
  pre  R     rcx 0xc0
  pre  pts   [rcx+0x80] 0x180
  pre  spl   [rcx+0x90] 0x30
  pre  coef  [[rcx+0x90]] 0x600
  pre  seg   [[rcx+0x90]+0x10] 0x100
  pre  a     r8 12
  pre  b     r9 12
  pre  args  rsp+0x28 0x18
  post out   @rdx 12
  post t     [@rsp+0x28] 4
  post idx   [@rsp+0x30] 4
hook lp_cpl 29e7400
  callers fa1fa2-fa1fa3
  max_calls_per_frame 1
  pre  R     rcx 0xc0
  pre  pts   [rcx+0x80] 0x180
  pre  spl   [rcx+0x90] 0x30
  pre  coef  [[rcx+0x90]] 0x600
  pre  seg   [[rcx+0x90]+0x10] 0x100
  pre  p     r8 12
  post out   @rdx 12
  post t     @r9 4
  post idx   [@rsp+0x28] 4
hook lp_cps 29e7250
  callers fa1fbd-fa1fbe
  max_calls_per_frame 1
  pre  R     rcx 0xc0
  pre  pts   [rcx+0x80] 0x180
  pre  spl   [rcx+0x90] 0x30
  pre  coef  [[rcx+0x90]] 0x600
  pre  seg   [[rcx+0x90]+0x10] 0x100
  pre  p     r8 12
  pre  args  rsp+0x28 0x10
  post out   @rdx 12
  post t     @r9 4
  post idx   [@rsp+0x28] 4
# Tangent(curve = R+0x80, t = xmm2): R is dumped from rcx-0x80 so the curve rebuilds like the others.
hook lp_tan 310f410
  callers fa1fe8-fa1fe9
  max_calls_per_frame 1
  pre  regs
  pre  R     rcx-0x80 0xc0
  pre  pts   [rcx] 0x180
  pre  spl   [rcx+0x10] 0x30
  pre  coef  [[rcx+0x10]] 0x600
  pre  seg   [[rcx+0x10]+0x10] 0x100
  post out   @rdx 12

# LedgeRef refresh 0xfa9d80 (rcx entry, rdx candidate transform), called by every LedgeRef copy.
hook lp_ref fa9d80
  max_calls_per_frame 2
  pre  regs
  pre  e     rcx 0x44
  pre  R     rdx 0xc0
  pre  pts   [rdx+0x80] 0x180
  pre  spl   [rdx+0x90] 0x30
  pre  coef  [[rdx+0x90]] 0x600
  pre  seg   [[rdx+0x90]+0x10] 0x100
  post e     @rcx 0x44

# Inside 0xfa9d80 after 0xf9bf20: the joint offset at rsp+0x20 (0 without a LedgePath component). Every call
# (about 40 per frame on threads): a capped hook can miss the sampled lp_ref calls.
hook lp_refoff fa9e07
  pre  e     rbx 0
  pre  o     rsp+0x20 12
