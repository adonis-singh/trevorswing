# StickWorldDirection 0x144e060 (docs/re/stick.md). Readers: tests/input/stick_test.cpp.
# The port starts from the two averaged stick axes (Input_Axis), the camera rows (0x144d370) and the
# actor's up vector; these hooks record exactly those inputs, filtered to the calls made for 0x144e060.
#
# (out, actor, float* mag, float* ang, a5, a6, a7, a8 up*, a9 x hash, a10 y hash, a11, a12 snap,
# a13 halving action).
# args = stack arguments 8..13; xf = actor transform (no-input fallback); lock/lockmax = the input-lock
# timer [0x14a196420+0x34] and its limit 0x1499e83a0; radial = radial dead zone switch 0x14bb50cf9.
hook stick_world_dir 144e060
  pre  regs
  pre  stk     rsp 0x40
  pre  args    rsp+0x40 0x30
  pre  xf      [rdx] 0x80
  pre  lock    img+0xa196454 4
  pre  lockmax img+0x99e83a0 4
  pre  radial  img+0xbb50cf9 1
  post dir     @rcx 12
  post mag     @r8 4
  post ang     @r9 4
# Input_Axis(input, hash, window): averaged axis value in xmm0. Two calls per stick read (x, then y).
hook sw_axis 348aad0
  callers 348a9e0-348aac5
  pre  regs
  post regs
# 0x29de910(device, binding, 0): the a13 action's binding is held (al); no call when it has no binding.
hook sw_held 29de910
  callers 144e060-144e3ef
  post regs
# 0x144d500(out Mat3, actor, a5, const Vec3* up): camera basis aligned to up.
hook sw_basis 144d500
  callers 144e060-144e3ef
  pre  regs
  pre  up      r9 12
  post basis   @rcx 36
# 0x144d370(out Mat3, actor): camera matrix rows 0..2 (actor transform rows when there is no camera).
hook sw_cam 144d370
  callers 144d500-144d797
  post m       @rcx 36
