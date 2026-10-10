# The RB web shot (docs/re/web-shooter.md "WeaponWebShooter and the shot"): ShotWebShooter, its motion classes, the
# fired event, the damage packets sent to targets and every world query, for a take of RB taps and a held RB at
# enemies near and far from a wall. The world queries carry their return address (ret) to tell the shot's from others.
hook shot_vf0 1691aa0
  pre  regs
  post this   @rcx 0x200
hook shot_vf10 1691be0
  pre  regs
  pre  this   rcx 0x200
  post this   @rcx 0x200
hook shot_vf26 1691c40
  pre  regs
  pre  this   rcx 0x200
hook shot_vf27 1691d40
  pre  regs
  pre  this   rcx 0x200
  pre  a      rdx 0x100
  post regs
hook shot_vf29 1692540
  pre  regs
  pre  this   rcx 0x200
  pre  a      rdx 0x100
  post regs
hook shot_vf48 1692700
  pre  regs
  pre  this   rcx 0x200
  pre  a      rdx 0x300
  post this   @rcx 0x200
  post regs
hook motion_vf18 16668c0
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
hook motion_vf27 16671e0
  pre  regs
  post regs
hook motion_vf31 1666ea0
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
hook motion_vf51 16672f0
  pre  regs
  post regs
hook motion_vf60 1666be0
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
hook homing_vf53 3624b50
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
hook homing_vf18 36242c0
  pre  regs
  post regs
hook homing_vf60 3623c80
  pre  regs
  post regs
hook varspeed_vf51 362c820
  pre  regs
  post regs
hook varspeed_vf58 362cbe0
  pre  regs
  post regs
hook bullet_vf10 3607130
  pre  regs
  pre  this   rcx 0x200
  post regs
hook weapon_fired 37351d0
  pre  regs
  pre  this   rcx 0x200
hook hit_packet 69bdc0
  pre  regs
  pre  a      rdx 0x298
  pre  b      r8 0x298
hook q_ray 2c006d0
  pre  regs
  pre  ret    rsp 0x8
hook q_sweep 2c00900
  pre  regs
  pre  ret    rsp 0x8
hook q_capsule 2c007d0
  pre  regs
  pre  ret    rsp 0x8
hook q_ray_sync 2c00720
  pre  regs
  pre  ret    rsp 0x8
hook q_sweep_sync 2c00950
  pre  regs
  pre  ret    rsp 0x8
hook q_capsule_sync 2c00830
  pre  regs
  pre  ret    rsp 0x8
hook q_overlap_sync 2c006c0
  pre  regs
  pre  ret    rsp 0x8
