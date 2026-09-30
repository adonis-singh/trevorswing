# Shared math helpers (docs/re/math.md), checked by tests/math/math_rec.cpp: inputs and outputs of the
# first calls of each frame, from every caller in the game. Engine helpers run thousands of times per
# frame, so every hook is capped (Ease runs only in wingsuit camera code and keeps a higher cap).
#
# SpringStep(cur, tgt, float* vel, c1 | c2, maxRate, dt on the stack) -> float
hook m_spring 3113210
  max_calls_per_frame 4
  pre  regs
  pre  stk   rsp+0x28 24
  pre  vel   r8 4
  post regs
  post vel   @r8 4
# RotateToward(Vec3* out, from, to, float* angVel | c1, c2, maxRate, dt on the stack)
hook m_rottoward 3113520
  max_calls_per_frame 4
  pre  from  rdx 12
  pre  to    r8 12
  pre  av    r9 4
  pre  stk   rsp+0x28 32
  post out   @rcx 12
  post av    @r9 4
# MoveTowards(a, b, rate, dt) -> float;  ExpDecay(cur, tgt, c, dt) -> float
hook m_movetowards 3113c10
  max_calls_per_frame 4
  pre  regs
  post regs
hook m_expdecay 3113120
  max_calls_per_frame 4
  pre  regs
  post regs
# Camera: Ease(t, a, b) -> float;  ProfileStep(x0, x1, float* vel, acc | dec, vmax, dt, vEnd, float* T on the stack)
hook m_ease 3114970
  max_calls_per_frame 16
  pre  regs
  post regs
hook m_profile 31126d0
  max_calls_per_frame 4
  pre  regs
  pre  stk   rsp+0x28 40
  pre  vel   r8 4
  post regs
  post vel   @r8 4
# Engine trig
hook m_atan2 3126910
  max_calls_per_frame 4
  pre  regs
  post regs
hook m_acos 3126590
  max_calls_per_frame 4
  pre  regs
  post regs
hook m_sincos 3126ed0
  max_calls_per_frame 4
  pre  regs
  post s     @rcx 4
  post c     @rdx 4
# MSVC static-CRT sincosf: all four xmm0 lanes in, (sin, cos) in xmm0 lanes 0/1 out
hook m_sincosf 5067a80
  max_calls_per_frame 4
  pre  regs
  post regs
# Vector helpers
hook m_len 4c1700
  max_calls_per_frame 4
  pre  v     rcx 12
  post regs
hook m_norm 38a3d0
  max_calls_per_frame 4
  pre  v     rdx 12
  post out   @rcx 12
hook m_axisangle 31235c0
  max_calls_per_frame 4
  pre  regs
  pre  axis  rdx 12
  post out   @rcx 16
hook m_rotate 31297d0
  max_calls_per_frame 4
  pre  v     rdx 12
  pre  q     r8 16
  post out   @rcx 12
hook m_slerpdir 3129880
  max_calls_per_frame 4
  pre  regs
  pre  a     rdx 12
  pre  b     r8 12
  post out   @rcx 12
# Matrices and quaternions
# Mat4::operator*(this = a, Mat4* ret, b)
hook m_mul4 31151c0
  max_calls_per_frame 4
  pre  a     rcx 64
  pre  b     r8 64
  post out   @rdx 64
hook m_basispos 311dad0
  max_calls_per_frame 4
  pre  pos   rdx 12
  pre  dir   r8 12
  pre  up    r9 12
  post out   @rcx 64
hook m_quatslerp 31233f0
  max_calls_per_frame 4
  pre  regs
  pre  a     rdx 16
  pre  b     r8 16
  post out   @rcx 16
hook m_inverse4 3118560
  max_calls_per_frame 4
  pre  m     rdx 64
  post out   @rcx 64
