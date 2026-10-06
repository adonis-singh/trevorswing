# HeroStateScaledAnimToLedge (processor 0xb238de0, 0x2d8; driver Local 0xb2390e0, 0x190; Jump variant 0xb238ee0,
# 0x198) and TransitionLedgeGrab 0x1110150 (HTM +0x2b0). Reader: tests/state/scaled_ledge_test.cpp and
# tests/state/ledge_grab_test.cpp. Every processor and driver state function dumps its object before and after,
# the actor matrix, its ledge ref and the cache fields it reads directly (graph +0xa0 flags, fx, ledge tracker,
# activator); every engine callee the port's ScaledLedgeWorld / ScaledLedgeFrameWorld / ScaledLedgeDriverWorld
# calls is hooked (callers limited to the state's code) with the arguments the port passes and the results it
# reads. Ported math (Mat4_Mul, inverses, bases, atan2, RotateVector, Distance, 0x32d1dc0) is not hooked.
hook sal_penter 121bc90
  pre  regs
  pre  proc   rcx 0x2d8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  gflag  [[rcx+0xf0]+0x50]+0xa0 0x10
  pre  cache  [rcx+0xf0]+0xa8 8
  pre  ltrk   [rcx+0xf0]+0x240 8
  pre  fx     [rcx+0xf0]+0x2e8 8
  pre  data   rdx 0x80
  post regs
  post proc   @rcx 0x2d8
hook sal_pbatch 121c300
  pre  regs
hook sal_pclip 121c520
  pre  regs
  pre  proc   rcx 0x2d8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  gflag  [[rcx+0xf0]+0x50]+0xa0 0x10
  pre  cache  [rcx+0xf0]+0xa8 8
  pre  ltrk   [rcx+0xf0]+0x240 8
  pre  fx     [rcx+0xf0]+0x2e8 8
  post regs
  post proc   @rcx 0x2d8
hook sal_ptarget 121cc80
  pre  regs
  pre  proc   rcx 0x2d8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  gflag  [[rcx+0xf0]+0x50]+0xa0 0x10
  pre  cache  [rcx+0xf0]+0xa8 8
  pre  ltrk   [rcx+0xf0]+0x240 8
  pre  fx     [rcx+0xf0]+0x2e8 8
  post regs
  post proc   @rcx 0x2d8
  post out    @rdx 0x40
hook sal_pbasis 121cd20
  pre  regs
  pre  proc   rcx 0x2d8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  gflag  [[rcx+0xf0]+0x50]+0xa0 0x10
  pre  cache  [rcx+0xf0]+0xa8 8
  pre  ltrk   [rcx+0xf0]+0x240 8
  pre  fx     [rcx+0xf0]+0x2e8 8
  post regs
  post proc   @rcx 0x2d8
  post out    @rdx 0x40
hook sal_pgrab 121d400
  pre  regs
  pre  proc   rcx 0x2d8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  gflag  [[rcx+0xf0]+0x50]+0xa0 0x10
  pre  cache  [rcx+0xf0]+0xa8 8
  pre  ltrk   [rcx+0xf0]+0x240 8
  pre  fx     [rcx+0xf0]+0x2e8 8
  post regs
  post proc   @rcx 0x2d8
hook sal_plate 121def0
  pre  regs
  pre  proc   rcx 0x2d8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  gflag  [[rcx+0xf0]+0x50]+0xa0 0x10
  pre  cache  [rcx+0xf0]+0xa8 8
  pre  ltrk   [rcx+0xf0]+0x240 8
  pre  fx     [rcx+0xf0]+0x2e8 8
  post regs
  post proc   @rcx 0x2d8
hook sal_pearly 121d890
  pre  regs
  pre  proc   rcx 0x2d8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  gflag  [[rcx+0xf0]+0x50]+0xa0 0x10
  pre  cache  [rcx+0xf0]+0xa8 8
  pre  ltrk   [rcx+0xf0]+0x240 8
  pre  fx     [rcx+0xf0]+0x2e8 8
  post regs
  post proc   @rcx 0x2d8
hook sal_pmid 121e530
  pre  regs
  pre  proc   rcx 0x2d8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  gflag  [[rcx+0xf0]+0x50]+0xa0 0x10
  pre  cache  [rcx+0xf0]+0xa8 8
  pre  ltrk   [rcx+0xf0]+0x240 8
  pre  fx     [rcx+0xf0]+0x2e8 8
  post regs
  post proc   @rcx 0x2d8
hook sal_phold 121dcb0
  pre  regs
  pre  proc   rcx 0x2d8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  gflag  [[rcx+0xf0]+0x50]+0xa0 0x10
  pre  cache  [rcx+0xf0]+0xa8 8
  pre  ltrk   [rcx+0xf0]+0x240 8
  pre  fx     [rcx+0xf0]+0x2e8 8
  post regs
  post proc   @rcx 0x2d8
hook sal_ptail 121e9b0
  pre  regs
  pre  proc   rcx 0x2d8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  gflag  [[rcx+0xf0]+0x50]+0xa0 0x10
  pre  cache  [rcx+0xf0]+0xa8 8
  pre  ltrk   [rcx+0xf0]+0x240 8
  pre  fx     [rcx+0xf0]+0x2e8 8
  post regs
  post proc   @rcx 0x2d8
hook sal_pexit 121c130
  pre  regs
  pre  proc   rcx 0x2d8
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x100] 0x44
  pre  gflag  [[rcx+0xf0]+0x50]+0xa0 0x10
  pre  cache  [rcx+0xf0]+0xa8 8
  pre  ltrk   [rcx+0xf0]+0x240 8
  pre  fx     [rcx+0xf0]+0x2e8 8
  post regs
  post proc   @rcx 0x2d8
hook sal_denter 121f490
  pre  regs
  pre  drv    rcx 0x198
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  gflag  [[rcx+0x128]+0x50]+0xa0 0x10
  pre  cam    [rcx+0x128]+0x108 8
  pre  camst  [[rcx+0x128]+0x108]+0x1f0 0xc
  pre  data   rdx 0x80
  post regs
  post drv    @rcx 0x198
hook sal_dcheck 121f7b0
  pre  regs
  pre  drv    rcx 0x198
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  gflag  [[rcx+0x128]+0x50]+0xa0 0x10
  pre  cam    [rcx+0x128]+0x108 8
  pre  camst  [[rcx+0x128]+0x108]+0x1f0 0xc
  pre  olt    img+0xb24762c 4
  post regs
  post drv    @rcx 0x198
hook sal_dexit 121f740
  pre  regs
  pre  drv    rcx 0x198
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  gflag  [[rcx+0x128]+0x50]+0xa0 0x10
  pre  cam    [rcx+0x128]+0x108 8
  pre  camst  [[rcx+0x128]+0x108]+0x1f0 0xc
  post regs
  post drv    @rcx 0x198
hook sal_dcam 121ff90
  pre  regs
  pre  drv    rcx 0x198
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  gflag  [[rcx+0x128]+0x50]+0xa0 0x10
  pre  cam    [rcx+0x128]+0x108 8
  pre  camst  [[rcx+0x128]+0x108]+0x1f0 0xc
  post regs
  post drv    @rcx 0x198
hook sal_dvf20 1220520
  pre  regs
  pre  drv    rcx 0x198
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  gflag  [[rcx+0x128]+0x50]+0xa0 0x10
  pre  cam    [rcx+0x128]+0x108 8
  pre  camst  [[rcx+0x128]+0x108]+0x1f0 0xc
  post regs
  post drv    @rcx 0x198
hook sal_dphA1 1220ba0
  pre  regs
  pre  drv    rcx 0x198
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  gflag  [[rcx+0x128]+0x50]+0xa0 0x10
  pre  cam    [rcx+0x128]+0x108 8
  pre  camst  [[rcx+0x128]+0x108]+0x1f0 0xc
  post regs
  post drv    @rcx 0x198
hook sal_dland 1220840
  pre  regs
  pre  drv    rcx 0x198
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  gflag  [[rcx+0x128]+0x50]+0xa0 0x10
  pre  cam    [rcx+0x128]+0x108 8
  pre  camst  [[rcx+0x128]+0x108]+0x1f0 0xc
  post regs
  post drv    @rcx 0x198
hook sal_jenter 121ee30
  pre  regs
  pre  drv    rcx 0x198
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  gflag  [[rcx+0x128]+0x50]+0xa0 0x10
  pre  cam    [rcx+0x128]+0x108 8
  pre  camst  [[rcx+0x128]+0x108]+0x1f0 0xc
  pre  data   rdx 0x80
  post regs
  post drv    @rcx 0x198
hook sal_jcheck 121ee60
  pre  regs
  pre  drv    rcx 0x198
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  gflag  [[rcx+0x128]+0x50]+0xa0 0x10
  pre  cam    [rcx+0x128]+0x108 8
  pre  camst  [[rcx+0x128]+0x108]+0x1f0 0xc
  pre  olt    img+0xb24762c 4
  post regs
  post drv    @rcx 0x198
hook sal_jhelp 121f240
  pre  regs
  pre  drv    rcx 0x198
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  gflag  [[rcx+0x128]+0x50]+0xa0 0x10
  pre  cam    [rcx+0x128]+0x108 8
  pre  camst  [[rcx+0x128]+0x108]+0x1f0 0xc
  post regs
  post drv    @rcx 0x198
hook sal_dvf5 121edc0
  pre  regs
  pre  drv    rcx 0x198
  pre  amat   [[rcx+0x10]] 0x40
  pre  ledge  [rcx+0x140] 0x44
  pre  gflag  [[rcx+0x128]+0x50]+0xa0 0x10
  pre  cam    [rcx+0x128]+0x108 8
  pre  camst  [[rcx+0x128]+0x108]+0x1f0 0xc
  post regs
  post drv    @rcx 0x198
hook sal_benter 12182b0
  pre  regs
  pre  proc   rcx 0x2d8
  pre  data   rdx 0x80
  post proc   @rcx 0x2d8
  post ledge  [@rcx+0x100] 0x44
hook sal_bexit 12183f0
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
hook sal_bdenter 1218fe0
  pre  regs
  pre  drv    rcx 0x198
  pre  data   rdx 0x80
  post drv    @rcx 0x198
  post ledge  [@rcx+0x140] 0x44
hook sal_bdexit 1219040
  pre  regs
  pre  drv    rcx 0x198
  post drv    @rcx 0x198
hook sal_bphA 1219370
  pre  regs
  pre  drv    rcx 0x198
  post drv    @rcx 0x198
hook sal_bphB 12193c0
  pre  regs
  pre  drv    rcx 0x198
  post drv    @rcx 0x198
hook sal_ba00 1218a00
  pre  regs
  pre  proc   rcx 0x2d8
  post proc   @rcx 0x2d8
# Engine callees.
hook sal_proc_resolve 34d2d20
  callers 121bc90-121ed00
  pre  h      rcx 8
  post regs
hook sal_proc_comp 29bd860
  callers 121bc90-121ed00
  pre  regs
  post regs
  post bits   rax+0x78 4
hook sal_proc_compb 29bea20
  callers 121bc90-121ed00
  pre  regs
  post regs
  post bits   rax+0x78 4
hook sal_proc_flag f9b220
  callers 121bc90-121ed00
  pre  regs
  post regs
hook sal_proc_vf58 f98f20
  callers 121bc90-121ed00
  post regs
hook sal_proc_vf60 f98f30
  callers 121bc90-121ed00
  pre  point  rdx 0xc
  pre  dir    r8 0xc
  post regs
  post point  @rdx 0xc
  post dir    @r8 0xc
hook sal_proc_cliph 28ce180
  callers 121bc90-121ed00
  pre  regs
  post h      @rdx 4
hook sal_proc_lookup 28b6720
  callers 121bc90-121ed00
  pre  regs
  post regs
  post inst   rax+0x3f0 0x14
hook sal_proc_cfgbegin 3256630
  callers 121bc90-121ed00
  pre  regs
  post regs
hook sal_proc_reswing 3256da0
  callers 121bc90-121ed00
  pre  regs
  post regs
  post ev     rax 0x170
hook sal_proc_config 3256e90
  callers 121bc90-121ed00
  pre  regs
  post regs
hook sal_proc_sample 28da300
  callers 121bc90-121ed00
  pre  regs
  pre  stk    rsp+0x28 0x10
  pre  inst   rcx 0x470
  pre  blob   [rcx+0x20] bytes:w[rcx+0xe] 0x1000
  post out    @rdx 0x40
# The clip node's command 0x291fea0 (from 0x28dddf0) inside the sample: rdx is the AnimClip record (0x28b6a50 layout:
# +0xa8 resident frames, +0xb0 bulk frames, null while the clip's bulk part is not loaded; 0x28b8c60 samples the bulk
# frames when +0xb0 is set, else the resident ones at the resident rate +0xc6 / +0xc8).
hook sal_proc_clipcmd 291fea0
  within sal_proc_sample
  pre  regs
  pre  rec    rdx 0xe0
# Every AnimClip_Init: the first load (AnimClipManager vf21 0x28bfa10 -> 0x28b69b0, bulk r9 null when the load request
# has one part), the bulk part's arrival (0x28bfe30 -> 0x28b69b0) and the in-place re-init without bulk (0x28b75c0).
hook clip_init 28b6a50
  pre  regs
  pre  hdr    rdx 0x60
  post regs
  post rec    @rcx 0xe0
hook sal_proc_pos 29ba760
  callers 121bc90-121ed00
  post pos    rax 0xc
hook sal_proc_rootm 28cbd40
  callers 121bc90-121ed00
  pre  regs
  post out    @r8 0x20
hook sal_proc_done 28cc150
  callers 121bc90-121ed00
  pre  regs
hook sal_proc_activate f1be40
  callers 121bc90-121ed00
  pre  regs
hook sal_proc_reset 28cb150
  callers 121bc90-121ed00
  pre  regs
hook sal_proc_var 28cebc0
  callers 121bc90-121ed00
  pre  regs
hook sal_proc_request 28c7080
  callers 121bc90-121ed00
  pre  regs
  pre  stk    rsp+0x28 0x10
  post h      @rdx 4
hook sal_proc_warpclip 32d1340
  callers 121bc90-121ed00
  pre  regs
  post warp   @rcx 0xa0
hook sal_proc_rate 28ce590
  callers 121bc90-121ed00
  pre  regs
hook sal_proc_flags 119e120
  callers 121bc90-121ed00
  pre  regs
hook sal_proc_flags2 119e8f0
  callers 121bc90-121ed00
  pre  regs
hook sal_proc_cb 29b9ef0
  callers 121bc90-121ed00
  pre  regs
hook sal_proc_id 29ba730
  callers 121bc90-121ed00
  post id     @rdx 4
hook sal_proc_event 2a3eea0
  callers 121bc90-121ed00
  pre  regs
hook sal_proc_advance 29ba030
  callers 121bc90-121ed00
  pre  regs
hook sal_proc_tip 3673d20
  callers 121bc90-121ed00
  post regs
hook sal_proc_tick 10a4a60
  callers 121bc90-121ed00
  pre  regs
  pre  point  rdx 0xc
hook sal_proc_ready 2beead0
  callers 121bc90-121ed00
  pre  regs
  post regs
hook sal_proc_result 2beea10
  callers 121bc90-121ed00
  pre  h      rcx 4
  post regs
hook sal_proc_hitpos 2bf1a40
  callers 121bc90-121ed00
  pre  regs
  post pos    rax 0xc
hook sal_proc_sweep 2c00900
  callers 121bc90-121ed00
  pre  regs
  pre  rad    rsp+0x30 4
  pre  from   r9 0xc
  pre  to     [rsp+0x28] 0xc
  post regs
  post h      rax 4
hook sal_proc_movermat 35133c0
  callers 121bc90-121ed00
  post out    @rdx 0x40
hook sal_proc_move 35145b0
  callers 121bc90-121ed00
  pre  regs
  pre  step   rdx 0xc
  pre  dir    r8 0xc
hook sal_proc_rootstep 425ee0
  callers 121bc90-121ed00
  post out    @rdx 0x20
hook sal_proc_rootrem 28ccbe0
  callers 121bc90-121ed00
  post out    @rdx 0x20
hook sal_proc_root 28cbd60
  callers 121bc90-121ed00
  pre  regs
  post out    @rdx 0x20
hook sal_proc_now 28cc750
  callers 121bc90-121ed00
  post regs
hook sal_proc_dur 28cc330
  callers 121bc90-121ed00
  post regs
hook sal_proc_handle 28d2480
  callers 121bc90-121ed00
  post regs
  post h      rax 4
hook sal_proc_warp 32d21a0
  callers 121bc90-121ed00
  pre  regs
  pre  warp   rcx 0xa0
  pre  inpos  r9 0xc
  pre  indir  [rsp+0x28] 0xc
  pre  stk    rsp+0x30 0x10
  post warp   @rcx 0xa0
  post pos    @rdx 0xc
  post dir    @r8 0xc
hook sal_proc_fxobj 3093c20
  callers 121bc90-121ed00
  post regs
hook sal_proc_spawn aac7a0
  callers 121bc90-121ed00
  pre  regs
  pre  stk    rsp+0x28 0x18
  post h      @rdx 4
hook sal_proc_fxmove ab51d0
  callers 121bc90-121ed00
  pre  regs
  pre  point  r8 0xc
hook sal_proc_fxstop ab25e0
  callers 121bc90-121ed00
  pre  regs
  pre  h      rdx 4
  post h      @rdx 4
hook sal_proc_fxclear 10ebec0
  callers 121bc90-121ed00
  pre  regs
  pre  h      rdx 4
  post h      @rdx 4
hook sal_proc_exittick 109d720
  callers 121bc90-121ed00
  pre  regs
hook sal_drv_resolve 34d2d20
  callers 121ed00-1220e00
  pre  h      rcx 8
  post regs
hook sal_drv_comp 29bd860
  callers 121ed00-1220e00
  pre  regs
  post regs
  post bits   rax+0x78 4
  post proc   rax 0x2d8
  post pledge [rax+0x100] 0x44
  post pamat  [[rax+0x10]] 0x40
hook sal_drv_compb 29bea20
  callers 121ed00-1220e00
  pre  regs
  post regs
  post bits   rax+0x78 4
  post proc   rax 0x2d8
  post pledge [rax+0x100] 0x44
  post pamat  [[rax+0x10]] 0x40
hook sal_drv_flag f9b220
  callers 121ed00-1220e00
  pre  regs
  post regs
hook sal_drv_vf60 f98f30
  callers 121ed00-1220e00
  pre  point  rdx 0xc
  pre  dir    r8 0xc
  post regs
  post point  @rdx 0xc
  post dir    @r8 0xc
hook sal_drv_entityid 34d2e50
  callers 121ed00-1220e00
  pre  h      rcx 8
  post id     rax 4
hook sal_drv_camapply 1061090
  callers 121ed00-1220e00
  pre  regs
  pre  start  r8 0xc
hook sal_drv_cb 29b9ef0
  callers 121ed00-1220e00
  pre  regs
hook sal_drv_advance 29ba030
  callers 121ed00-1220e00
  pre  regs
hook sal_drv_eventtime 3256ed0
  callers 121ed00-1220e00
  pre  regs
  post regs
hook sal_drv_ready 2beead0
  callers 121ed00-1220e00
  pre  regs
  post regs
hook sal_drv_result 2beea10
  callers 121ed00-1220e00
  pre  h      rcx 4
  post regs
hook sal_drv_hitpos 2bf1a40
  callers 121ed00-1220e00
  pre  regs
  post pos    rax 0xc
hook sal_drv_clip 28ce180
  callers 121ed00-1220e00
  pre  regs
  post h      @rdx 4
hook sal_drv_lookup 28b6720
  callers 121ed00-1220e00
  pre  regs
  post regs
  post inst   rax+0x3f0 0x14
hook sal_drv_cliproot 28d79e0
  callers 121ed00-1220e00
  pre  regs
  pre  stk    rsp+0x28 0x8
  post out    @rdx 0x20
hook sal_drv_clipdone 28cc150
  callers 121ed00-1220e00
  pre  regs
hook sal_drv_sweep 2c00900
  callers 121ed00-1220e00
  pre  regs
  pre  rad    rsp+0x30 4
  pre  from   r9 0xc
  pre  to     [rsp+0x28] 0xc
  post regs
  post h      rax 4
hook sal_drv_dur 28cc330
  callers 121ed00-1220e00
  post regs
hook sal_drv_now 28cc750
  callers 121ed00-1220e00
  post regs
hook sal_drv_camblend0 f7df50
  callers 121ed00-1220e00
  pre  regs
hook sal_drv_camrate f7df10
  callers 121ed00-1220e00
  pre  regs
hook sal_drv_camexit f7bfc0
  callers 121ed00-1220e00
  pre  regs
hook sal_drv_soundfind 2cf5d60
  callers 121ed00-1220e00
  pre  regs
  pre  h      rcx 4
  post regs
hook sal_drv_soundstop 2cf4590
  callers 121ed00-1220e00
  pre  regs
hook sal_drv_binding 29e1050
  callers 121ed00-1220e00
  pre  regs
  pre  desc   rdx 0x18
  post regs
hook sal_drv_held 29df9b0
  callers 121ed00-1220e00
  pre  regs
  post regs
hook sal_drv_pos 29ba760
  callers 121ed00-1220e00
  post pos    rax 0xc
hook sal_drv_indoor 14543b0
  callers 121ed00-1220e00
  pre  regs
  post regs
hook sal_drv_request 119fac0
  callers 121ed00-1220e00
  pre  regs
  pre  data   r8 0xb0
  post regs
hook sal_drv_wallrun 1127070
  callers 121ed00-1220e00
  pre  regs
  post regs
hook sal_drv_mount 1114e70
  callers 121ed00-1220e00
  pre  regs
  pre  stk    rsp+0x28 0x18
  post regs
hook sal_drv_jumpdown 1113f00
  callers 121ed00-1220e00
  pre  regs
  pre  data   rdx 0x30
  post regs
hook sal_drv_fall 1103dc0
  callers 121ed00-1220e00
  pre  regs
  pre  vel    rdx 0xc
  post regs
hook sal_drv_ljprep f3b840
  callers 121ed00-1220e00
  pre  regs
  post regs
hook sal_drv_ledgejump f3ba60
  callers 121ed00-1220e00
  pre  regs
  pre  sj     r8 0x58
  post sj     @r8 0x58
hook sal_drv_fromentity 34d2ea0
  callers 121ed00-1220e00
  pre  regs
  post out    @rcx 8
hook sal_drv_rel f33110
  callers 121ed00-1220e00
  pre  regs
hook sal_drv_jb f33280
  callers 121ed00-1220e00
  pre  regs
hook sal_drv_f3d0 f332d0
  callers 121ed00-1220e00
  pre  regs
hook sal_drv_f3d8 f32890
  callers 121ed00-1220e00
  pre  regs
hook sal_drv_instate 3673e50
  callers 121ed00-1220e00
  pre  regs
  post regs
hook sal_drv_entobj 28a8970
  callers 121ed00-1220e00
  pre  id     rcx 4
  post regs
hook sal_drv_pathhandle 34d2b10
  callers 121ed00-1220e00
  pre  regs
  post out    @rcx 8
hook sal_base_reftick faa060
  callers 1219370-12193c0
  pre  regs
hook sal_base_pathtick fa3f90
  callers 1219370-12193c0
  pre  regs
# TransitionLedgeGrab 0x1110150 (HTM +0x2b0), reader tests/state/ledge_grab_test.cpp: the TM fields +0x6e0..+0x810
# (basis, +0x760 dir, +0x7c0..+0x802 bits, +0x7fe cache), the mover (+0x70 height, +0x78 radius, +0x380 ground,
# +0x45f), the cache pointers it tests (+0x1c0, +0x270, +0x2f8), SSM +0xe38 and the two globals; then each engine
# callee with the arguments and results the port's LedgeGrabWorld needs, including the TM virtuals +0x300
# (0x1113130 mount) and +0x610 (0x112a1f0 TransitionWallRunLedge) and the SSM request vf+0x50 0x3676d30.
hook sal_grab 1110150
  pre  regs
  pre  tm     rcx+0x6e0 0x130
  pre  mover  [[rcx+0x658]+0xf8]+0x70 0x10
  pre  ground [[rcx+0x658]+0xf8]+0x380 4
  pre  m45f   [[rcx+0x658]+0xf8]+0x45f 1
  pre  f1c0   [rcx+0x658]+0x1c0 8
  pre  hunter [rcx+0x658]+0x270 8
  pre  ntvc   [rcx+0x658]+0x2f8 8
  pre  e38    [rcx+0x50]+0xe38 1
  pre  g181c  img+0x99c181c 4
  pre  g7a90  img+0x99e7a90 4
  post regs
  post f7fe   @rcx+0x7fe 1
hook sal_grab_ntv 33ddbe0
  callers 1110150-11110a0
  post regs
hook sal_grab_pressed 1056720
  callers 1110150-11110a0
  pre  regs
  post regs
hook sal_grab_cfg 107e070
  callers 1110150-11110a0
  post cfg    rax+0x38 0x30
hook sal_grab_query f9ede0
  callers 1110150-11110a0
  pre  regs
  pre  q      r8 0xa4
  post regs
  post hit    @r9 0x28
hook sal_grab_path 29becd0
  callers 1110150-11110a0
  pre  regs
  post regs
  post bits   rax+0x78 4
hook sal_grab_fromhit fa51b0
  callers 1110150-11110a0
  pre  hit    rdx 0x28
  post ref    @rcx 0x44
hook sal_grab_walk0 fa9000
  callers 1110150-11110a0
  pre  regs
  pre  ref    rcx 0x44
  post regs
  post ref    @rcx 0x44
  post walked [@rsp+0x28] 4
hook sal_grab_walk1 fa90f0
  callers 1110150-11110a0
  pre  regs
  pre  ref    rcx 0x44
  post regs
  post ref    @rcx 0x44
  post walked [@rsp+0x28] 4
hook sal_grab_walkon fa54e0
  callers 1110150-11110a0
  pre  regs
  pre  ref    rcx 0x44
  post ref    @rcx 0x44
hook sal_grab_resolve 34d2d20
  callers 1110150-11110a0
  pre  h      rcx 8
  post regs
hook sal_grab_actor 34d2ae0
  callers 1110150-11110a0
  post out    @rcx 8
hook sal_grab_standing fa9840
  callers 1110150-11110a0
  pre  regs
  pre  ref    rcx 0x44
  post regs
hook sal_grab_hang 10ba5a0
  callers 1110150-11110a0
  pre  point  rdx 0xc
  pre  side   r8 0xc
  post regs
hook sal_grab_flag f9b220
  callers 1110150-11110a0
  pre  regs
  post regs
hook sal_grab_wrl 112a1f0
  callers 1110150-11110a0
  pre  regs
  pre  ref    rdx 0x44
  pre  stk    rsp+0x28 8
  post regs
hook sal_grab_capsule 2c00950
  callers 1110150-11110a0
  pre  from   r8 0xc
  pre  to     r9 0xc
  pre  radius rsp+0x28 4
  post regs
hook sal_grab_hitpos 2bf1a40
  callers 1110150-11110a0
  pre  regs
  post pos    rax 0xc
hook sal_grab_entityid 34d2e50
  callers 1110150-11110a0
  pre  h      rcx 8
  post id     rax 4
hook sal_grab_mount 1113130
  callers 1110150-11110a0
  pre  regs
  pre  data   rdx 0x48
  post regs
hook sal_grab_req 3676d30
  callers 1110150-11110a0
  pre  regs
  pre  data   r8 0x70
  post regs
hook sal_grab_consume 1056b90
  callers 1110150-11110a0
  pre  regs
