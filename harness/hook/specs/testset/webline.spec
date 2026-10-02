# Web lines (webline, docs/re/webline.md, tests/webline/). Hero::HeroRopeManager [cache+0x2e8] (vt 0x5395950):
# ropes 0xa18 B at [mgr+0x50], count mgr+0x58; Hero per-rope records 0x1228 B at [mgr+0x618] (index rope +0x8c8);
# rope tuning [rope+0x18] (HeroSwingConfig +0x280 / +0x448 / +0x610 / +0x9a0 by kind).

# Manager update, HeroRopeManager vf10 (this rcx, dt xmm1): slot joints, previous slots, velocities, every rope.
hook wl_mgr_update 10e9550
  pre  regs
  pre  mgr    rcx 0x630
  pre  ropes  [rcx+0x50] 0x2850
  pre  hrec   [rcx+0x618] 0x48a0
  pre  clock  img+0xc10e6f4 4
  post mgr    @rcx 0x630
  post ropes  [@rcx+0x50] 0x2850
  post hrec   [@rcx+0x618] 0x48a0

# Rope update (manager rcx, rope rdx, dt xmm2).
hook wl_rope_update aafef0
  pre  regs
  pre  cfg    [rdx+0x18] 0x1c8
  pre  sway   img+0x9939db0 1
  pre  swayg  img+0xae8ae28 0x60

# Far end in world space (rope rcx, out rdx), from the update.
hook wl_far_end aad4c0
  callers aafef0-ab1f00
  pre  regs
  post out    @rdx 12

# Camera matrix (camera manager rcx, out rdx) the update builds the wobble basis from.
hook wl_camera 2985240
  callers aafef0-ab1f00
  pre  regs
  post out    @rdx 0x40

# Rope API: acquire (mgr, &handle, kind, slot, config, flags, +0x984), far end on an entity, far end point,
# release (mgr, &handle, _, keep), slot change.
hook wl_acquire aac7a0
  pre  regs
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
hook wl_hold ab5230
  pre  regs
