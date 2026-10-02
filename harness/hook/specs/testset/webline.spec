# Web lines (webline, docs/re/webline.md, tests/webline/). Hero::HeroRopeManager [cache+0x2e8] (vt 0x5395950):
# ropes 0xa18 B at [mgr+0x50], count mgr+0x58; Hero per-rope records 0x1228 B at [mgr+0x618] (index rope +0x8c8,
# the first 4 dumped); rope tuning [rope+0x18] (HeroSwingConfig +0x280 / +0x448 / +0x610 / +0x9a0 by kind).

# Manager update, HeroRopeManager vf10 (this rcx, dt xmm1): slot points, previous slots, velocities.
hook wl_mgr_update 10e9550
  pre  regs
  pre  mgr    rcx 0x630
  post mgr    @rcx 0x630

# Rope update (manager rcx, rope rdx, dt xmm2). sway: the sway enable byte; swayg: the global sway override
# pointer and the default sway block; swayp / swayt: the config's sway block and its type hash.
hook wl_rope_update aafef0
  pre  regs
  pre  mgr    rcx 0x630
  pre  rope   rdx 0xa18
  pre  hrec   [rcx+0x618] 0x48a0
  pre  cfg    [rdx+0x18] 0x1c8
  pre  owner  [[rcx+0x10]]+0x5f 1
  pre  clock  img+0xc10e6f4 4
  pre  sway   img+0x9939db0 1
  pre  swayg  img+0xae8ae28 0x58
  pre  swayp  [[rdx+0x18]+0x158] 0x40
  pre  swayt  [[rdx+0x18]+0x160]+8 4
  post rope   @rdx 0xa18
  post hrec   [@rcx+0x618] 0x48a0

# Far end in world space (rope rcx, out rdx), from the update.
hook wl_far_end aad4c0
  callers aafef0-ab1f00
  pre  regs
  post out    @rdx 12

# Entity world matrices (entity rcx, out rdx) on the far end paths: far end, far end on an entity, captured frame,
# capture on release.
hook wl_ent_matrix 60df50
  callers aad4c0-aad9a0 ab2800-ab298a ab52f0-ab55d0 aae450-aae910
  pre  regs
  post out    @rdx 0x40

# Splat state machine (manager rcx, rope rdx): impact sweep and rays, captured far end (+0x8fc, +0x930).
hook wl_splat ab39a0
  pre  rope   rdx 0xa18
  post rope   @rdx 0xa18

# Slot refresh HeroRopeManager vf+0xb0 from the update (manager rcx), when the manager update has not run.
hook wl_refresh 10eb680
  callers aafef0-ab1f00
  post mgr    @rcx 0x630

# Hero velocity (component rcx, out rdx) for the sway spring.
hook wl_velocity 3534250
  callers aaf1f0-aafef0
  pre  regs
  post out    @rdx 12

# Rope API: acquire (mgr, &handle, kind, slot, config, flags, +0x984), far end on an entity, far end point,
# release (mgr, &handle, _, keep), slot change, far end on an entity's joint. ret: the acquire's caller.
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
