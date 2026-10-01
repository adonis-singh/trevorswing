# HeroStateSprintMount / SprintMountToVault: processor (0xb24a1f0 0x310, ToVault 0xb24a4e0 0x318) and drivers
# (SprintMountLocal 0xb24a2e0 0x2a8, ToVaultLocal 0xb24a5e0 0x2b8). Reader: tests/state/sprint_mount_test.cpp.
# Every state function dumps its object before and after, the actor matrix, its ledge ref and the fields it reads
# directly (cache pointers, mover, graph flags and root record, TM bytes, camera handle, input, macro state);
# every engine callee of the port's SprintMountWorld / SprintMountDriverWorld is hooked (callers limited to the
# state's code) with the arguments the port passes and the results it reads. The ScaledAnimToLedge base calls dump
# the object after the call, since they write it. Processor code 0x1318650-0x131b11b, 0x131da30-0x131dcaf;
# driver code 0x131b150-0x131d83a, 0x131dce0-0x131dfd4, and the base update 0x1220dd0 the driver update calls
# (0x1219370, 0x3256ed0 and 0x1220ba0 return into it; vf20 and 0x1220840 are tail jumps).
hook sm_penter 1318650
  pre  regs
  pre  proc   rcx 0x310
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  cache  [rcx+0xf0]+0x50 0x208
  pre  f6dc   [[rcx+0xf0]+0xf8]+0x6dc 4
  pre  macro  [[rcx+0xf0]+0xa8]+0x4c 4
  pre  ft     img+0xc10e6e8 8
  pre  data   rdx 0xa0
  post regs
  post proc   @rcx 0x310
hook sm_penterv 131da30
  pre  regs
  pre  proc   rcx 0x318
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  cache  [rcx+0xf0]+0x50 0x208
  pre  f6dc   [[rcx+0xf0]+0xf8]+0x6dc 4
  pre  macro  [[rcx+0xf0]+0xa8]+0x4c 4
  pre  ft     img+0xc10e6e8 8
  pre  data   rdx 0xa0
  post regs
  post proc   @rcx 0x318
hook sm_pupdate 131a550
  pre  regs
  pre  proc   rcx 0x318
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  cache  [rcx+0xf0]+0x50 0x208
  pre  f6dc   [[rcx+0xf0]+0xf8]+0x6dc 4
  pre  macro  [[rcx+0xf0]+0xa8]+0x4c 4
  pre  groot  [[rcx+0xf0]+0x50]+0x538 0x20
  post regs
  post proc   @rcx 0x318
hook sm_pexit 1319690
  pre  regs
  pre  proc   rcx 0x318
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  cache  [rcx+0xf0]+0x50 0x208
  post regs
  post proc   @rcx 0x318
hook sm_denter 131b150
  pre  regs
  pre  drv    rcx 0x2b8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  cache  [rcx+0x128]+0x50 0x208
  pre  data   rdx 0xa0
  post regs
  post drv    @rcx 0x2b8
hook sm_denterv 131dce0
  pre  regs
  pre  drv    rcx 0x2b8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  cache  [rcx+0x128]+0x50 0x208
  pre  data   rdx 0xa0
  post regs
  post drv    @rcx 0x2b8
hook sm_dupdate 131d2a0
  pre  regs
  pre  drv    rcx 0x2b8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  cache  [rcx+0x128]+0x50 0x208
  pre  input  [rcx+0x130]+0x50 8
  pre  look   [[rcx+0x128]+0xe8]+0x490 0x10
  post regs
  post drv    @rcx 0x2b8
  post look   [[@rcx+0x128]+0xe8]+0x490 0x10
hook sm_dcheck 131b6a0
  pre  regs
  pre  drv    rcx 0x2b8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  cache  [rcx+0x128]+0x50 0x208
  pre  gflag  [[rcx+0x128]+0x50]+0xa0 0x10
  pre  e38    [[rcx+0x110]+0x50]+0xe38 1
  pre  t7c4   [rcx+0x110]+0x7c4 1
  pre  mvA    [[rcx+0x128]+0xf8]+0x2d4 0x3c
  pre  mvB    [[rcx+0x128]+0xf8]+0x3c4 0xc
  pre  mvC    [[rcx+0x128]+0xf8]+0x44c 4
  pre  mvD    [[rcx+0x128]+0xf8]+0x716 1
  post regs
  post drv    @rcx 0x2b8
hook sm_dcheckv 131dd40
  pre  regs
  pre  drv    rcx 0x2b8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  cache  [rcx+0x128]+0x50 0x208
  post regs
  post drv    @rcx 0x2b8
hook sm_dexit 131b5c0
  pre  regs
  pre  drv    rcx 0x2b8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  cache  [rcx+0x128]+0x50 0x208
  pre  camh   [[rcx+0x128]+0x108]+0x220 4
  pre  look   [[rcx+0x128]+0xe8]+0x490 0x10
  post regs
  post drv    @rcx 0x2b8
  post look   [[@rcx+0x128]+0xe8]+0x490 0x10
hook sm_dcam 131c500
  pre  regs
  pre  drv    rcx 0x2b8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  cache  [rcx+0x128]+0x50 0x208
  post regs
  post drv    @rcx 0x2b8
# Processor callees.
hook smp_benter 121bc90
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post proc   @rcx 0x310
  post ledge  [@rcx+0x100] 0x44
hook smp_clip 121c520
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post proc   @rcx 0x310
hook smp_basis 121cd20
  callers 1318650-131b11c 131da30-131dcb0
  post out    @rdx 0x40
hook smp_world 121cc80
  callers 1318650-131b11c 131da30-131dcb0
  post out    @rdx 0x40
hook smp_bupdate 121d320
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post proc   @rcx 0x318
hook smp_bexit 121c130
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post proc   @rcx 0x318
hook smp_pos 29ba760
  callers 1318650-131b11c 131da30-131dcb0
  post pos    rax 0xc
hook smp_aworld 3967b0
  callers 1318650-131b11c 131da30-131dcb0
  post out    @rdx 0x40
hook smp_low 1069280
  callers 1318650-131b11c 131da30-131dcb0
  post regs
hook smp_option 3480020
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post regs
hook smp_handle 28d2480
  callers 1318650-131b11c 131da30-131dcb0
  post h      @rdx 4
hook smp_lookup 28b6720
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post regs
  post hdr    rax 0xc
  post inst   rax+0x3d0 0x38
hook smp_request 28c7080
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post h      @rdx 4
hook smp_reset 28cb150
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
hook smp_var 28cebc0
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
hook smp_warp 32d1340
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post warp   @rcx 0xa0
hook smp_rate 28ce590
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
hook smp_now 28cc750
  callers 1318650-131b11c 131da30-131dcb0
  post regs
hook smp_dur 28cc330
  callers 1318650-131b11c 131da30-131dcb0
  post regs
hook smp_events 3256a00
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post regs
  post t      @r8 0x10
hook smp_tip 3673d20
  callers 1318650-131b11c 131da30-131dcb0
  post regs
hook smp_flags 119e120
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
hook smp_flags2 119e8f0
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
hook smp_move 35145b0
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  pre  step   rdx 0xc
  pre  dir    r8 0xc
hook smp_cliproot 28d79e0
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post out    @rdx 0x20
hook smp_collobj 2be4170
  callers 1318650-131b11c 131da30-131dcb0
  post regs
hook smp_ray 2c00720
  callers 1318650-131b11c 131da30-131dcb0
  pre  from   r8 0xc
  pre  to     r9 0xc
  post regs
hook smp_hitpos 2bf1a40
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post pos    rax 0xc
hook smp_exists 28a8970
  callers 1318650-131b11c 131da30-131dcb0
  pre  id     rcx 4
  post regs
hook smp_comp 29bd860
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post regs
  post camoff rax+0x300 0xc
hook smp_compb 29bea20
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post regs
  post camoff rax+0x300 0xc
hook smp_colid f9bf10
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post id     @rdx 4
hook smp_ledgeent 34d2e50
  callers 1318650-131b11c 131da30-131dcb0
  pre  h      rcx 8
  post id     @rdx 4
hook smp_sweep 2c00950
  callers 1318650-131b11c 131da30-131dcb0
  pre  from   r8 0xc
  pre  to     r9 0xc
  pre  rad    rsp+0x28 4
  post regs
hook smp_count 2bf18b0
  callers 1318650-131b11c 131da30-131dcb0
  post regs
hook smp_hit 2bf1720
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post regs
  post hit    rax+8 8
hook smp_ignored 2bd7240
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post regs
hook smp_ignore 2bd6dd0
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
hook smp_unignore 2bd7490
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
hook smp_camcoll 105f890
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
hook smp_clipfor 28ce180
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post h      @rdx 4
hook smp_clipdone 28cc150
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
hook smp_sample 28da300
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  pre  stk    rsp+0x28 0x10
  post out    @rdx 0x40
hook smp_tenter fbadc0
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
hook smp_texit fbad50
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
hook smp_self 29ba730
  callers 1318650-131b11c 131da30-131dcb0
  post id     @rdx 4
hook smp_event 2a3eea0
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  pre  stk    rsp+0x28 0x28
hook smp_varclip 28daca0
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
hook smp_variant 28ce990
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
hook smp_next 10a0920
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post regs
hook smp_pendprep 3678470
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
hook smp_pending 3677680
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  post cls    @rdx 8
  post pdata  [@r8] 0xa0
hook smp_ledgept faa0a0
  callers 1318650-131b11c 131da30-131dcb0
  pre  regs
  pre  off    [rsp+0x28] 0xc
  post pt     @rcx+4 0xc
# Driver callees.
hook smd_benter 121f490
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post drv    @rcx 0x2b8
  post ledge  [@rcx+0x140] 0x44
hook smd_bupdate 1219370
  callers 131b150-131d83b 131dce0-131dfd5 1220dd0-1220e71
  pre  regs
  post drv    @rcx 0x2b8
hook smd_landread 1220ba0
  callers 131b150-131d83b 131dce0-131dfd5 1220dd0-1220e71
  pre  regs
  post drv    @rcx 0x2b8
hook smd_landprobe 1220840
  callers 131b150-131d83b 131dce0-131dfd5 1220dd0-1220e71
  pre  regs
  post drv    @rcx 0x2b8
hook smd_camblend 1220520
  callers 131b150-131d83b 131dce0-131dfd5 1220dd0-1220e71
  pre  regs
  post drv    @rcx 0x2b8
hook smd_bexit 121f740
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post drv    @rcx 0x2b8
hook smd_proc 119f3f0
  callers 131b150-131d83b 131dce0-131dfd5
  post regs
  post pa     rax+0x120 4
  post pb     rax+0x2a0 0x50
hook smd_basis 121cd20
  callers 131b150-131d83b 131dce0-131dfd5
  post out    @rdx 0x40
hook smd_root 378800
  callers 131b150-131d83b 131dce0-131dfd5
  post pos    rax 0xc
hook smd_evtime 3256ed0
  callers 131b150-131d83b 131dce0-131dfd5 1220dd0-1220e71
  pre  regs
  post regs
hook smd_adt 28a5370
  callers 131b150-131d83b 131dce0-131dfd5
  post regs
hook smd_tip 3673d20
  callers 131b150-131d83b 131dce0-131dfd5
  post regs
hook smd_tis 3673d70
  callers 131b150-131d83b 131dce0-131dfd5
  post regs
hook smd_findcfg 3256dd0
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post regs
  post cfg    rax 8
hook smd_evctor 23cbc70
  callers 131b150-131d83b 131dce0-131dfd5
  post ev     @rcx+0x144 0x28
hook smd_evparse 30a38f0
  callers 131b150-131d83b 131dce0-131dfd5
  post ev     @rcx+0x144 0x28
hook smd_handle 28d2480
  callers 131b150-131d83b 131dce0-131dfd5
  post h      @rdx 4
hook smd_lookup 28b6720
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post regs
  post hdr    rax 0xc
  post inst   rax+0x3d0 0x38
hook smd_clipfor 28ce180
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post h      @rdx 4
hook smd_clipdone 28cc150
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
hook smd_sample 28da300
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  stk    rsp+0x28 0x10
  post out    @rdx 0x40
hook smd_now 28cc750
  callers 131b150-131d83b 131dce0-131dfd5
  post regs
hook smd_dur 28cc330
  callers 131b150-131d83b 131dce0-131dfd5
  post regs
hook smd_varget 28d2a10
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  v      rdx 4
  post v      @rdx 4
hook smd_var 28cebc0
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
hook smd_binding 29e1050
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  key    rdx 0x18
  post regs
hook smd_held 29deee0
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  prm    r8 0x14
  post regs
hook smd_analog 29df9b0
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post regs
hook smd_stick 144e060
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post out    @rcx 0xc
  post mag    @r8 4
hook smd_sweep 2c00900
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  from   r9 0xc
  pre  to     [rsp+0x28] 0xc
  pre  rad    rsp+0x30 4
  post h      @rdx 4
hook smd_result 2beea10
  callers 131b150-131d83b 131dce0-131dfd5
  pre  h      rcx 4
  post regs
hook smd_hitpos 2bf1a40
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post pos    rax 0xc
hook smd_resolve 34d2d20
  callers 131b150-131d83b 131dce0-131dfd5
  pre  h      rcx 8
  post regs
  post ent    rax+8 8
hook smd_comp 29bd860
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post regs
  post cdat   rax+0x78 0x10
  post mk     rax+0x131 1
hook smd_compb 29bea20
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post regs
  post cdat   rax+0x78 0x10
  post mk     rax+0x131 1
hook smd_f0f150 f0f150
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post regs
hook smd_trkreset f2edb0
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
hook smd_trktarget f32bb0
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
hook smd_trkmarkup f2fde0
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post regs
hook smd_hunter 10a3130
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
hook smd_lockon 33cf040
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
hook smd_lockoff 33cf200
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
hook smd_moverup 350f180
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post up     rax 0xc
hook smd_camdir 1058fd0
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post dir    rax+0x18 0xc
hook smd_camrel 105c380
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
hook smd_camtarget 1061090
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  p      r8 0xc
hook smd_modres 29bd7b0
  callers 131b150-131d83b 131dce0-131dfd5
  pre  h      rcx 4
  post regs
hook smd_isa 29ba530
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post regs
hook smd_facing 9ad7c0
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  dir    rdx 0xc
hook smd_facenew 105fce0
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  prm    r9 0x44
  post h      @rdx 4
hook smd_ground f0bf60
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post regs
  post h      @rdx 4
hook smd_f0c150 f0c150
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post regs
hook smd_tm1139b70 1139b70
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
hook smd_tma98 1135fb0
  callers 131b150-131d83b 131dce0-131dfd5
  post regs
hook smd_tm113a470 113a470
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
hook smd_tm11396a0 11396a0
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
hook smd_tm68 1103080
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  stk    rsp+0x28 0x50
  post regs
hook smd_tm70 1103340
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  stk    rsp+0x28 0x40
  post regs
hook smd_tmb0 1103dc0
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  v      rdx 0xc
  post regs
hook smd_tm178 11097d0
  callers 131b150-131d83b 131dce0-131dfd5
  post regs
hook smd_tm2a8 110f620
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  dir    r9 0xc
  pre  stk    rsp+0x28 0x10
  pre  jd     [rsp+0x28] 0x58
  post regs
hook smd_tm310 1113b30
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  dir    [rsp+0x28] 0xc
  post regs
hook smd_tm320 1113f00
  callers 131b150-131d83b 131dce0-131dfd5
  pre  data   rdx 0x1c
  post regs
hook smd_tm348 1114e70
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  stk    rsp+0x28 0x18
  post regs
hook smd_tm350 1115530
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post regs
hook smd_tm358 1115760
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post regs
hook smd_tm3e0 111b670
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  post regs
hook smd_tm6d8 112e540
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  stk    rsp+0x28 0x10
  post regs
hook smd_tm6e8 112e790
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  stk    rsp+0x28 0x10
  post regs
hook smd_tm6f0 112e950
  callers 131b150-131d83b 131dce0-131dfd5
  pre  data   rdx 4
  post regs
hook smd_request 119fac0
  callers 131b150-131d83b 131dce0-131dfd5
  pre  regs
  pre  data   r8 0x60
  post regs
