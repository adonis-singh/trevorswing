# from /home/adityas/Projects/trevorswing/data/recordings/dev/enemyreact-2
hook nav_hero f02130
  pre  xf     [[rcx+0x10]] 0x40
hook nav_cam 10665a0
  pre  cam    rcx+0x1c0 0x40
hook wt_upd fde4b0
  pre  c      rcx 0x150
  pre  xf     [[rcx+0x10]] 0x40
hook nav_cam2 999a50
  post cam    [[@rcx+0x10]] 0x80
hook state_enter 3673ab0
  pre  vt     rcx 0x8
  pre  actor  rcx+0x10 0x8
  pre  data   rdx 0x28
hook hero_update f02130
  pre  actor  rcx+0x10 0x8
  pre  renderMaterialGlobals img+0xc144158 0x88
hook syn_enter 1252bb0
  pre  regs
  pre  data   rdx 0x40
  post st     @rcx 0x470
hook syn_vf25 1252e30
  post st     @rcx 0x470
hook syn_motion 12533f0
  pre  regs
  pre  st     rcx 0x470
  pre  face   r8 0xc
  post disp   @rdx 0xc
  post face   @r8 0xc
hook syn_exit 1252c50
  pre  st     rcx 0x470
hook sam_add 369cf80
  pre  regs
  pre  prius  rcx 0x80
hook sam_start 369cc80
  pre  regs
  pre  mgr    rcx 0xcb0
hook sam_motion 369f210
  pre  regs
  pre  stk    rsp 0x40
  pre  mgr    rcx 0xcb0
  post a      @r8 0xc
  post b      @r9 0xc
hook tm_enemies 36a8a70
  pre  regs
  pre  comp   rcx 0x160
  post list   @rdx 0x80
  post n      @r8 0x4
hook cb_hero f02130
  pre  tm     [[rcx+0x108]+0xb8]+0x7c0 0x60
  pre  ct     [[rcx+0x108]+0x148] 0xb8
hook cb_query fc7740
  pre  regs
  post regs
  post q      @rdx 0x90
hook cb_tm168 1108c30
  pre  regs
  pre  q      rdx 0x90
  post regs
hook cb_mstart 10b87a0
  pre  regs
hook cb_hit 10b7ff0
  pre  regs
hook cb_dodge 1088d40
  pre  regs
  pre  stk    rsp 0x40
hook mel_ev38 1248d78
  pre  regs
  pre  ev     rdx 0x40
hook mel_ev39 1248d84
  pre  regs
  pre  ev     rdx 0x40
hook mel_ev40 1248d90
  pre  regs
  pre  ev     rdx 0x40
hook mel_ev41 1248d9c
  pre  regs
  pre  ev     rdx 0x40
hook mel_evfx 1248f10
  pre  regs
  pre  ev     rdx 0x40
hook syn_ev 1254090
  pre  regs
  pre  ev     rdx 0x40
hook mel_batcha 1249490
  pre  regs
  pre  st     rcx 0x470
hook mel_batchb 12497f0
  pre  regs
hook cb_hmove 119e880
  pre  regs
  pre  disp   rdx 0xc
  pre  face   r8 0xc
hook jo_cfg f34cb0
  pre  cfg    [[[[rcx+0x48]+0x80]+0x48]+0x40] 0x1fe8
  pre  single [[[[[rcx+0x48]+0x80]+0x48]+0x40]+0x848] 0x90
  pre  sprint [[[[[rcx+0x48]+0x80]+0x48]+0x40]+0x8e0] 0x90
  pre  parkour [[[[[rcx+0x48]+0x80]+0x48]+0x40]+0x978] 0x90
  pre  webzip [[[[[rcx+0x48]+0x80]+0x48]+0x40]+0xda0] 0x90
  pre  venom  [[[[[rcx+0x48]+0x80]+0x48]+0x40]+0x18e8] 0x90
  pre  ssprint [[[[[rcx+0x48]+0x80]+0x48]+0x40]+0x1988] 0x40
  pre  sparkour [[[[[rcx+0x48]+0x80]+0x48]+0x40]+0x19d8] 0x40
  pre  sswing [[[[[rcx+0x48]+0x80]+0x48]+0x40]+0x1a28] 0x40
hook sm_set 3675f10
  # pre  a reg:<registers not recorded> 0x18
  pre  ci     rdx 0x10
  pre  p      r8 0x100
  pre  stk    rsp 0x100
hook ag_req2 28c7080
  pre  regs
  pre  stk    rsp 0x40
hook hit_send 69bdc0
  # pre  a reg:<registers not recorded> 0x18
  pre  pk     r8 0x298
hook sam_solve 36a25d0
  pre  regs
  pre  mgr    rcx 0xcb0
  post mgr    @rcx 0xcb0
hook sam_update 36a3d60
  pre  regs
  pre  mgr    rcx 0xcb0
  post mgr    @rcx 0xcb0
hook sam_start2 369cc80
  pre  regs
  pre  mgr    rcx 0xcb0
  post mgr    @rcx 0xcb0
hook sam_motion2 369f210
  pre  regs
  pre  mgr    rcx 0xcb0
  post a      @r8 0xc
  post b      @r9 0xc
hook re_syncedhitreact 888980
  pre  vt     rcx 0x8
  pre  p      rdx 0x100
  post st     @rcx 0xf0
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook ru_syncedhitreact 889560
  pre  regs
  pre  st     rcx 0xf0
  pre  xf     [[rcx+0x18]] 0x40
  pre  mv     [[rcx+0x40]+0xf8] 0x780
  post st     @rcx 0xf0
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook rx_syncedhitreact 888700
  pre  vt     rcx 0x8
  pre  st     rcx 0xf0
hook re_knockup 8484f0
  pre  vt     rcx 0x8
  pre  p      rdx 0x100
  post st     @rcx 0x170
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook ru_knockup 8497e0
  pre  regs
  pre  st     rcx 0x170
  pre  xf     [[rcx+0x18]] 0x40
  pre  mv     [[rcx+0x40]+0xf8] 0x780
  post st     @rcx 0x170
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook rx_knockup 848470
  pre  vt     rcx 0x8
  pre  st     rcx 0x170
hook re_wallflop 892850
  pre  vt     rcx 0x8
  pre  p      rdx 0x100
  post st     @rcx 0x1f8
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook ru_wallflop 894a30
  pre  regs
  pre  st     rcx 0x1f8
  pre  xf     [[rcx+0x18]] 0x40
  pre  mv     [[rcx+0x40]+0xf8] 0x780
  post st     @rcx 0x1f8
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook re_groundflop 842f10
  pre  vt     rcx 0x8
  pre  p      rdx 0x100
  post st     @rcx 0xc8
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook ru_groundflop 843370
  pre  regs
  pre  st     rcx 0xc8
  pre  xf     [[rcx+0x18]] 0x40
  pre  mv     [[rcx+0x40]+0xf8] 0x780
  post st     @rcx 0xc8
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook re_hitreactgame 843cf0
  pre  vt     rcx 0x8
  pre  p      rdx 0x100
  post st     @rcx 0xf8
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook ru_hitreactgame 3300690
  pre  regs
  pre  st     rcx 0xf8
  pre  xf     [[rcx+0x18]] 0x40
  pre  mv     [[rcx+0x40]+0xf8] 0x780
  post st     @rcx 0xf8
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook rx_hitreactgame 32ff920
  pre  vt     rcx 0x8
  pre  st     rcx 0xf8
hook re_stunned 87a060
  pre  vt     rcx 0x8
  pre  p      rdx 0x100
  post st     @rcx 0x1b8
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook ru_stunned 87af40
  pre  regs
  pre  st     rcx 0x1b8
  pre  xf     [[rcx+0x18]] 0x40
  pre  mv     [[rcx+0x40]+0xf8] 0x780
  post st     @rcx 0x1b8
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook re_ragdollgame 868d50
  pre  vt     rcx 0x8
  pre  p      rdx 0x100
  post st     @rcx 0x3a0
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook ru_ragdollgame 868ef0
  pre  regs
  pre  st     rcx 0x3a0
  pre  xf     [[rcx+0x18]] 0x40
  pre  mv     [[rcx+0x40]+0xf8] 0x780
  post st     @rcx 0x3a0
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook rx_ragdollgame 868ce0
  pre  vt     rcx 0x8
  pre  st     rcx 0x3a0
hook re_flung 8341b0
  pre  vt     rcx 0x8
  pre  p      rdx 0x100
  post st     @rcx 0x300
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
hook re_flunglocal 835db0
  pre  vt     rcx 0x8
  pre  p      rdx 0x100
  post st     @rcx 0x300
  post xf     [[@rcx+0x18]] 0x40
  post mv     [[@rcx+0x40]+0xf8] 0x780
# from /home/adityas/Projects/trevorswing/data/recordings/dev/enemyreact-3
hook rq_4acc70 4acc70
  pre  regs
  pre  stk    rsp 0x100
hook rq_4b55e0 4b55e0
  pre  regs
  pre  stk    rsp 0x100
hook rq_4b89b0 4b89b0
  pre  regs
  pre  stk    rsp 0x100
hook rq_58f440 58f440
  pre  regs
  pre  stk    rsp 0x100
hook rq_4ac590 4ac590
  pre  regs
  pre  stk    rsp 0x100
hook rq_4ad150 4ad150
  pre  regs
  pre  stk    rsp 0x100
hook rq_4b1b70 4b1b70
  pre  regs
  pre  stk    rsp 0x100
hook rq_4b93b0 4b93b0
  pre  regs
  pre  stk    rsp 0x100
hook rq_4ba8e0 4ba8e0
  pre  regs
  pre  stk    rsp 0x100
hook rq_4c0490 4c0490
  pre  regs
  pre  stk    rsp 0x100
hook rq_51cc60 51cc60
  pre  regs
  pre  stk    rsp 0x100
hook rq_51da10 51da10
  pre  regs
  pre  stk    rsp 0x100
hook rq_590820 590820
  pre  regs
  pre  stk    rsp 0x100
hook rq_5946d0 5946d0
  pre  regs
  pre  stk    rsp 0x100
hook rq_5acb10 5acb10
  pre  regs
  pre  stk    rsp 0x100
hook rq_5ad3b0 5ad3b0
  pre  regs
  pre  stk    rsp 0x100
hook rq_4ac560 4ac560
  pre  regs
  pre  stk    rsp 0x100
hook rq_4acad0 4acad0
  pre  regs
  pre  stk    rsp 0x100
hook rq_4b5c70 4b5c70
  pre  regs
  pre  stk    rsp 0x100
hook rq_4b7620 4b7620
  pre  regs
  pre  stk    rsp 0x100
hook rq_4bfa40 4bfa40
  pre  regs
  pre  stk    rsp 0x100
hook rq_58e5f0 58e5f0
  pre  regs
  pre  stk    rsp 0x100
hook rq_58fb00 58fb00
  pre  regs
  pre  stk    rsp 0x100
hook rq_592790 592790
  pre  regs
  pre  stk    rsp 0x100
hook rq_5940f0 5940f0
  pre  regs
  pre  stk    rsp 0x100
hook rq_4ab2b0 4ab2b0
  pre  regs
  pre  stk    rsp 0x100
hook rq_4ac5c0 4ac5c0
  pre  regs
  pre  stk    rsp 0x100
hook rq_4ad2f0 4ad2f0
  pre  regs
  pre  stk    rsp 0x100
hook rq_4b9ab0 4b9ab0
  pre  regs
  pre  stk    rsp 0x100
hook rq_4bd3f0 4bd3f0
  pre  regs
  pre  stk    rsp 0x100
hook rq_4c0860 4c0860
  pre  regs
  pre  stk    rsp 0x100
hook rq_590540 590540
  pre  regs
  pre  stk    rsp 0x100
hook rq_592a90 592a90
  pre  regs
  pre  stk    rsp 0x100
hook rq_592d10 592d10
  pre  regs
  pre  stk    rsp 0x100
hook rq_594cb0 594cb0
  pre  regs
  pre  stk    rsp 0x100
hook rq_4aca00 4aca00
  pre  regs
  pre  stk    rsp 0x100
hook rq_4b85c0 4b85c0
  pre  regs
  pre  stk    rsp 0x100
hook rq_586e80 586e80
  pre  regs
  pre  stk    rsp 0x100
hook rq_3e6b60 3e6b60
  pre  regs
  pre  stk    rsp 0x100
hook rq_3e6d50 3e6d50
  pre  regs
  pre  stk    rsp 0x100
hook rq_62b000 62b000
  pre  regs
  pre  stk    rsp 0x100
hook rq_62d5d0 62d5d0
  pre  regs
  pre  stk    rsp 0x100
# from /home/adityas/Projects/trevorswing/data/recordings/dev/enemyreact-9
hook rg_inc 4c7390
  pre  regs
  pre  ctx    rcx+0x68 0xbe0
  post ctx    entry:rcx+0x68 0xbe0
  post res    entry:rcx+0xc48 0x36c0
hook rg_imp 4c76e0
  pre  regs
  pre  ctx    r8 0xbe0
  post ctx    entry:r8 0xbe0
  post res    entry:r8+0xbe0 0x36c0
hook rg_node_inc 2bc5cb0
  pre  regs
  pre  fns    [rcx+0x18] 0x10
  pre  node   [rcx+8] 0x40
  pre  def    [[rcx+8]+0x18] 0x20
hook rg_node_imp 2bc5cb0
  pre  regs
  pre  fns    [rcx+0x18] 0x10
  pre  node   [rcx+8] 0x40
  pre  def    [[rcx+8]+0x18] 0x20
hook rg_sel_inc 4c9c90
  pre  regs
  pre  cand   r8 0x308
  post regs
hook rg_sel_imp 4c9c90
  pre  regs
  pre  cand   r8 0x308
  post regs
hook rw_move_inc fbe2c0
  pre  regs
  post regs
  post mv     rax 0x100
  post mvc    [rax+0x90] 0x40
hook rw_special_inc be08d0
  pre  regs
  post regs
hook rw_cdhas_inc 3426850
  pre  regs
  post regs
hook rw_cdread_inc 3426610
  pre  regs
  post regs
  post out    entry:rcx 0x10
hook rw_move_imp fbe2c0
  pre  regs
  post regs
  post mv     rax 0x100
  post mvc    [rax+0x90] 0x40
hook rw_special_imp be08d0
  pre  regs
  post regs
hook rw_cdhas_imp 3426850
  pre  regs
  post regs
hook rw_cdread_imp 3426610
  pre  regs
  post regs
  post out    entry:rcx 0x10
# from /home/adityas/Projects/trevorswing/data/recordings/dev/enemyreact-11
hook rg_plug 45b580
  pre  regs
  pre  plug   r8 0x10
  post regs
hook rg_out 4c88f0
  pre  regs
  post regs
  post ctx    entry:rcx+0x10ae8 0xbe0
hook rg_node_out 2bc5cb0
  pre  regs
  pre  fns    [rcx+0x18] 0x10
  pre  node   [rcx+8] 0x40
  pre  def    [[rcx+8]+0x18] 0x20
hook rw_move_out fbe2c0
  pre  regs
  post regs
  post mv     rax 0x100
  post mvc    [rax+0x90] 0x40
hook rw_special_out be08d0
  pre  regs
  post regs
hook rw_cdhas_out 3426850
  pre  regs
  post regs
hook rw_cdread_out 3426610
  pre  regs
  post regs
  post out    entry:rcx 0x10
hook rg_sel_out 4c9c90
  pre  regs
  pre  cand   r8 0x308
  post regs
hook ex_knockup 4b89b0
  pre  regs
  pre  nd     r9 0x2e8
  post regs
