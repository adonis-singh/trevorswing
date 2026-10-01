# Point launch driver side (tests/launch/driver_test.cpp). Shares hook names with launch.spec and perch_issue.spec
# where the function is already hooked (only caller ranges are added).
# ZipToPointLaunch driver side (tests/launch/driver_test.cpp): batch B 0x13a8b30 (dt in xmm2) with its dodge
# clear sphere, Update 0x13aa320 (dt in xmm1), path clear test 0x13a9b50, exit probe 0x13ab030, path block
# flags 0x13aa810, 0x13abba0, flags 0x13aae70, OnExit 0x13a6ba0; world queries and results by call site.
hook pld_batch 13a8b30
  max_calls_per_frame 4
  pre  regs
  pre  dp     rcx 8
  pre  drv    [rcx] 0x3b0
  pre  xform  [[[rcx]+0x10]] 64
  post drv    [@rcx] 0x3b0
hook pld_sphere 2c00680
  callers 13a8caa-13a8cab 13abd0a-13abd0b
  pre  ret    rsp 8
  pre  regs
  pre  at     r9 12
  post h      rax 4
hook pld_update 13aa320
  pre  regs
  pre  drv    rcx 0x3b0
  # HeroStateZipToWallLocal (0x410 bytes) +0x3b4: the vector its aim offset 0x13b39b0 reads.
  pre  wall   rcx+0x3b4 12
  pre  xform  [[rcx+0x10]] 64
  post drv    @rcx 0x3b0
hook pld_flying 13a0090
  callers 13aa378-13aa379 13aafba-13aafbb 13a5ae0-13a6ba0
  pre  ret    rsp 8
  post regs
hook pl_zipvel 350f0e0
  callers 13aa521-13aa522
  post v     @rdx 12
hook pld_path 13a9b50
  max_calls_per_frame 4
  pre  regs
  pre  p      rdx 12
  pre  drv    rcx 0x3b0
  post drv    @rcx 0x3b0
hook pld_lpclose 29e7250
  callers 13a9d75-13a9d76
  pre  regs
  pre  path   rcx 0x90
  pre  p      r8 12
  post out    @rdx 16
  post d      @r9 4
hook pld_lptan 310f410
  callers 13a9d8d-13a9d8e
  pre  regs
  post out    @rdx 16
hook pld_vfd0 13a8810
  callers 13a9e39-13a9e3a
  pre  regs
  pre  d      r8 12
  pre  u      r9 8
  post out    @rdx 12
hook pi_aim 10bf850
  callers 13aa066-13aa067
hook pm_ent 28a8970
  callers 13a9d19-13a9d1a
hook pi_sweep 2c00900
  callers 13aa2af-13aa2b0 13ab2d6-13ab2d7 13ab39b-13ab39c
hook sel_result 2beea10
  callers 13aa84f-13aa850 13aa86b-13aa86c 13aa882-13aa883 13aa8be-13aa8bf 13aa8f0-13aa8f1 13ab11d-13ab11e 13ab177-13ab178
  pre  h      rcx 4
  post regs
hook sel_hitpos 2bf1a40
  callers 13ab12c-13ab12d 13ab18a-13ab18b
  pre  regs
  post pos    rax 12
hook pld_frac 2bf1a80
  callers 13aa89f-13aa8a0 13aa8d1-13aa8d2 13aa906-13aa907
  pre  regs
  post regs
hook pld_blocked 13aa810
  pre  drv    rcx 0x3b0
  post drv    @rcx 0x3b0
hook pld_exitprobe 13ab030
  pre  drv    rcx 0x3b0
  pre  xform  [[rcx+0x10]] 64
  post drv    @rcx 0x3b0
hook pld_380 13abba0
  pre  regs
  pre  drv    rcx 0x3b0
  post drv    @rcx 0x3b0
hook pld_flags 13aae70
  pre  regs
  pre  drv    rcx 0x3b0
  post drv    @rcx 0x3b0
hook pi_msg 2a3eea0
  callers 13aaefa-13aaefb 13aaf76-13aaf77 13ab012-13ab013
hook pld_onexit 13a6ba0
  pre  regs
  pre  drv    rcx 0x3b0
  post drv    @rcx 0x3b0
# CheckTransitions 0x13a5ae0 callees (pl_check dumps the driver): processor queries and TM transitions.
hook pld_done 139ffd0
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  post regs
hook pld_e890 139e890
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  post regs
hook pld_ffe0 139ffe0
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  post regs
hook pld_ffc0 139ffc0
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  post regs
hook pld_0fd0 13a0fd0
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  post regs
hook pld_pa0 139ab60
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  post regs
hook pld_tm86e0 11386e0
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  post regs
hook pld_anim 11a0420
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  pre  regs
  post regs
hook pld_tm478 1120dd0
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  pre  regs
  post regs
hook pld_tmb0 1103dc0
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  pre  regs
  pre  v      rdx 12
  post regs
hook pld_tm170 1108b50
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  pre  regs
  post regs
hook pld_tme0 1105420
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  pre  regs
  pre  flag   rsp+0x28 4
  post regs
hook pld_tm6d8 112e540
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  pre  regs
  pre  mode   rsp+0x28 4
  post regs
hook sel_result 2beea10
  callers 13a5bd9-13a5bda
hook pl_zipvel 350f0e0
  callers 13a5f21-13a5f22
hook pm_ent 28a8970
  callers 13a5ae0-13a6ba0
  post act    rax+0x10 1
hook pb_comp 29bd860
  callers 13a5ae0-13a6ba0
hook pb_comp2 29bea20
  callers 13a5ae0-13a6ba0
hook pld_0500 13a0500
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  post regs
hook pld_res 29bd7b0
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  pre  h      rcx 4
  post regs
hook pld_resolve 34d2d20
  callers 13a5ae0-13a6ba0
  pre  ret    rsp 8
  pre  h      rcx 8
  post regs
