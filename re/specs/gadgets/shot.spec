# The RB web shot, second layout (docs/log/claude-webshooter.md): larger object dumps (the motion's fields run to
# +0x3e0), the hit handler's lookups and messages recorded inside it (h48_*), the homing update and its batch, the
# weapon's fire path and the firing state, and the shot library's own world queries only (callers).
# shot_vf30 is 0x1692540 (the first spec called it vf29); shot_vf29 is 0x16921c0.
hook shot_vf0 1691aa0
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
  post regs
hook shot_vf10 1691be0
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
  post regs
hook shot_vf26 1691c40
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
  post regs
hook shot_vf29 16921c0
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
  post regs
hook shot_vf30 1692540
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
  post regs
hook bullet_vf10 3607130
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
  post regs
hook shot_vf27 1691d40
  pre  regs
  pre  this   rcx 0x300
  pre  a      rdx 0x100
  post regs
hook simpleshot_vf27 36152c0
  pre  regs
  pre  a      rdx 0x100
  post regs
hook shot_vf48 1692700
  pre  regs
  pre  this   rcx 0x300
  pre  a      rdx 0x300
  pre  b      r8 0x100
  post this   @rcx 0x300
  post a      @rdx 0x300
  post regs
hook motion_vf18 16668c0
  pre  regs
  pre  this   rcx 0x400
  post this   @rcx 0x400
  post regs
hook motion_vf27 16671e0
  pre  regs
  pre  this   rcx 0x400
  post this   @rcx 0x400
  post regs
hook motion_vf31 1666ea0
  pre  regs
  pre  this   rcx 0x400
  post this   @rcx 0x400
  post regs
hook motion_vf51 16672f0
  pre  regs
  pre  this   rcx 0x400
  post this   @rcx 0x400
  post regs
hook motion_vf60 1666be0
  pre  regs
  pre  this   rcx 0x400
  post this   @rcx 0x400
  post regs
hook homing_vf53 3624b50
  pre  regs
  pre  this   rcx 0x400
  post this   @rcx 0x400
  post regs
hook homing_vf18 36242c0
  pre  regs
  pre  this   rcx 0x400
  post this   @rcx 0x400
  post regs
hook homing_vf60 3623c80
  pre  regs
  pre  this   rcx 0x400
  post this   @rcx 0x400
  post regs
hook homing_update 3625d60
  pre  regs
  pre  this   rcx 0x400
  post this   @rcx 0x400
  post regs
hook homing_362af10 362af10
  pre  regs
  pre  this   rcx 0x400
  post this   @rcx 0x400
  post regs
hook motion_362aa10 362aa10
  pre  regs
  pre  this   rcx 0x400
  post this   @rcx 0x400
  post regs
hook motion_362a770 362a770
  pre  regs
  pre  this   rcx 0x400
  post this   @rcx 0x400
  post regs
hook motion_issue 361a0a0
  pre  regs
  pre  this   rcx 0x400
  post this   @rcx 0x400
  post regs
hook motion_batch 361c210
  pre  regs
  post regs
hook weapon_vf22 1886870
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
  post regs
hook weaponbase_vf22 3732fd0
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
  post regs
hook weapon_vf32 1886b80
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
  post regs
hook weapon_vf42 1886cf0
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
  post regs
hook weapon_vf43 1886dd0
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
  post regs
hook weapon_fired 37351d0
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
  post regs
hook weapon_vf95 18872a0
  pre  regs
  pre  this   rcx 0x300
  post this   @rcx 0x300
  post regs
hook firing_enter 146ec80
  pre  regs
  pre  this   rcx 0x200
  post regs
hook firing_exit 146ea70
  pre  regs
  pre  this   rcx 0x200
  post regs
hook firing_batch 146eff0
  pre  regs
  pre  this   rcx 0x200
  post regs
hook h48_3093b20 3093b20
  within shot_vf48
  pre  regs
  pre  i_rdx  rdx 0x100
  pre  i_r8   r8 0x100
  post regs
  post o_rax  rax 0x100
  post o_rdx  @rdx 0x100
  post o_r8   @r8 0x100
hook h48_29bd7b0 29bd7b0
  within shot_vf48
  pre  regs
  pre  i_rdx  rdx 0x100
  pre  i_r8   r8 0x100
  post regs
  post o_rax  rax 0x100
  post o_rdx  @rdx 0x100
  post o_r8   @r8 0x100
hook h48_29bd860 29bd860
  within shot_vf48
  pre  regs
  pre  i_rdx  rdx 0x100
  pre  i_r8   r8 0x100
  post regs
  post o_rax  rax 0x100
  post o_rdx  @rdx 0x100
  post o_r8   @r8 0x100
hook h48_29bea20 29bea20
  within shot_vf48
  pre  regs
  pre  i_rdx  rdx 0x100
  pre  i_r8   r8 0x100
  post regs
  post o_rax  rax 0x100
  post o_rdx  @rdx 0x100
  post o_r8   @r8 0x100
hook h48_28a8970 28a8970
  within shot_vf48
  pre  regs
  pre  i_rdx  rdx 0x100
  pre  i_r8   r8 0x100
  post regs
  post o_rax  rax 0x100
  post o_rdx  @rdx 0x100
  post o_r8   @r8 0x100
hook q_ray 2c006d0
  callers 361a0a0-361a400 3622600-3622800
  pre  regs
  pre  ret    rsp 0x8
  pre  req    rdx 0x40
  pre  a      r8 0x20
  pre  b      r9 0x20
  post regs
hook q_sweep 2c00900
  callers 361a0a0-361a400 3622600-3622800
  pre  regs
  pre  ret    rsp 0x8
  pre  req    rdx 0x40
  pre  a      r8 0x20
  pre  b      r9 0x20
  post regs
