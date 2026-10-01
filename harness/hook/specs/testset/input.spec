# Pad -> Input_Axis pipeline (docs/re/input.md). Readers: tests/input/pad_test.cpp.
#
# GamepadXInput 0x3221970(dev, idx, x, y): idx 0/1 triggers, 2 left stick, 3 right stick, raw XInput
# shorts in r8w/r9w. dz = flags +0xd8..0xdf and dead zones +0xe0 (trigger), +0xe4 (left), +0xe8 (right);
# val = the converted floats +0xb8 (lt, rt, lx, ly, rx, ry).
hook in_xpad 3221970
  pre  regs
  pre  dz      rcx+0xd8 0x14
  post regs
  post val     @rcx+0xb8 0x18
# 0x2a263f0(player, side, ix, x, iy, y, ilen): stick shaper. cfg = per-side blocks of player 0 (settings
# [0x14bb50cf0]+0x10, sides at +0x2f0, 0x28 each: +0 callback, +8 mode word); radial = the switch the
# camera stick's callback (DeadZone) reads; out = the axis table +0xb0 after shaping.
hook in_shape 2a263f0
  pre  regs
  pre  stk     rsp 0x40
  pre  cfg     [img+0xbb50cf0]+0x300 0xa0
  pre  radial  img+0xbb50cf9 1
  post out     [img+0xbb50cf0]+0xc0 0xb4
# 0x29dbdf0(iter, hist, ctx, window, start): Input_Axis history walk (window >= 1e-4 only).
# hist = the source's history header (+8 current value, +0x10 ring), ring = capacity, count, head,
# then (value, state) pairs (capacity 60 seen); ctx = frame dt ring size/head/pointer, dts = that ring
# (300 entries seen); fdt = the f64 frame dt Input_Axis weights the current value with.
hook in_hist 29dbdf0
  callers 348aad0-348ad2f
  pre  regs
  pre  hist    rdx 0x18
  pre  ring    [rdx+0x10] 0x1ec
  pre  ctx     r8+0x2e0 0x18
  pre  dts     [r8+0x2f0] 0x4b0
  pre  fdt     img+0xc10e700 8
