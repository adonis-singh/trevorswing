# from /home/adityas/Projects/trevorswing/data/recordings/dev/wampick-tgt2
hook nav_hero f02130
  pre  xf     [[rcx+0x10]] 0x40
hook nav_cam 10665a0
  pre  cam    rcx+0x1c0 0x40
hook wt_upd fde4b0
  pre  c      rcx 0x150
  pre  xf     [[rcx+0x10]] 0x40
hook nav_cam2 999a50
  post cam    [[@rcx+0x10]] 0x80
hook wp_upd fcb280
  pre  regs
  pre  picker rcx 0x7a0
  pre  btn    [[rcx+0x48]+0x68] 0x2808
  pre  now    img+0xc10e6f8 0x8
  pre  t6a0   img+0xc10e6a0 0x8
  pre  t6e8   img+0xc10e6e8 0x8
  pre  g9b84  img+0x99c9b84 0x4
  pre  gfc0e4 img+0x9efc0e4 0x4
  pre  gd9b0  img+0xba9d9b0 0x1
  pre  actor  [rcx+0x10] 0x90
  pre  mat    [[rcx+0x10]] 0x80
  pre  c148   [[rcx+0x48]+0x148] 0x50
  post picker @rcx 0x7a0
hook wp_query fc7740
  pre  regs
  pre  stk    rsp 0x48
  pre  picker rcx 0x7a0
  pre  q      rdx 0x90
  pre  now    img+0xc10e6f8 0x8
  pre  t6e0   img+0xc10e6e0 0x8
  pre  g9b90  img+0x99c9b90 0x4
  pre  g9b84  img+0x99c9b84 0x4
  pre  gfc0e4 img+0x9efc0e4 0x4
  pre  gd9b0  img+0xba9d9b0 0x1
  pre  gba1c  img+0xba9ba1c 0x4
  pre  actor  [rcx+0x10] 0x90
  pre  mat    [[rcx+0x10]] 0x80
  pre  user   [[rcx+0x48]+0x1f0] 0x200
  post regs
  post q      @rdx 0x90
  post picker @rcx 0x7a0
hook wp_start fca200
  pre  regs
  pre  picker rcx 0x7a0
  pre  now    img+0xc10e6f8 0x8
  pre  t6e0   img+0xc10e6e0 0x8
  pre  g6100  img+0xb216100 0x1
  pre  actor  [rcx+0x10] 0x90
  post picker @rcx 0x7a0
hook wp_alloc fda130
  pre  regs
  pre  sys    rcx 0x1d0d0
  pre  mapk   [rcx+0x1d068] 0x800
  pre  mapv   [rcx+0x1d070] 0x1000
  post regs
hook wp_mkmove fbdc20
  pre  regs
  pre  move   rcx 0x1c0
  post move   @rcx 0x1c0
hook wp_variety fdb4d0
  pre  regs
  pre  sys    rcx+0x1d060 0x70
  post regs
  post out    entry:rdx 0x20
hook wp_eval fca810
  pre  regs
  pre  ctx    r8 0x160
  pre  tgt    r9 0x50
  pre  user   [r8+0x10] 0x200
  pre  cfg    [r8+0x18] 0x720
  pre  heroact [r8] 0x90
  pre  tgtact [r8+0x78] 0x90
  post out    entry:rdx 0x298
  post ctx    entry:r8 0x160
hook wp_cands fc6bc0
  pre  regs
  post regs
  post out    entry:rdx 0x298
hook wp_follow fc6f40
  pre  regs
  post regs
hook wp_valid fc6100
  pre  regs
  pre  ctx    rdx 0x160
  post regs
hook wp_result fc68a0
  pre  regs
  pre  q      rdx 0x90
  post q      entry:rdx 0x90
hook wp_next fc8c70
  pre  regs
  post regs
  post out    entry:rdx 0x4
hook wp_pick fc7b30
  pre  regs
  pre  stk    rsp 0x48
  post regs
hook wp_tbec00 fbec00
  pre  regs
  pre  comp   rcx 0xdd0
  pre  aim    r9 0x18
  post comp   @rcx 0xdd0
hook wp_fab200 fab200
  pre  regs
  pre  c      rcx 0x80
  post c      @rcx 0x80
hook wp_comp 29bd7b0
  pre  regs
  post regs
hook wp_stickamt 1136cb0
  post regs
hook wp_stickdir 1136c70
  post v      entry:rdx 0xc
hook wp_stickadj f31670
  pre  regs
  pre  stk    rsp 0x40
  pre  v      rdx 0xc
  pre  a      r8 0x4
  post regs
  post v      entry:rdx 0xc
  post a      entry:r8 0x4
hook wp_inwin 1137d30
  pre  regs
  post regs
hook wp_animt 28cc750
  pre  regs
  post regs
hook wp_inmap 381260
  pre  regs
  post regs
hook wp_lockq 33cf2b0
  pre  regs
  post regs
hook wp_u430 fba430
  post regs
hook wp_u480 fba480
  post regs
hook wp_ust fb94e0
  pre  regs
  post regs
hook wp_ucc30 fbcc30
  pre  regs
  post regs
hook wp_u9cb0 fb9cb0
  post v      entry:rdx 0x8
hook wp_u8d00 fb8d00
  pre  regs
hook wp_tpick fc8320
  pre  regs
  pre  stk    rsp 0x48
  pre  dir    r8 0x14
  post regs
  post o2     entry:rdx 0x4
  post o4     entry:r9 0x4
  post o5     entry:[rsp+0x28] 0x1
  post o6     entry:[rsp+0x30] 0x50
  post o7     entry:[rsp+0x38] 0x8
hook wp_tupd fb7c80
  pre  regs
hook wp_tupd2 fada70
  pre  regs
hook wp_lockupd fab2f0
  pre  regs
  pre  c      rcx 0x80
  post c      @rcx 0x80
hook wp_ctxu fc9460
  pre  regs
  pre  src    r8 0x60
  post out    entry:rdx 0x70
hook wp_ctxt fc97e0
  pre  regs
  pre  src    r8 0x60
  post regs
  post out    entry:rdx 0x80
hook wp_tlist1 fb2930
  pre  regs
  post out    entry:rdx 0xc
hook wp_tlist2 fb3600
  pre  regs
  post out    entry:rdx 0xc
hook wp_tlist3 fb31c0
  pre  regs
  post out    entry:rdx 0xc
hook wp_tgtgraph fddd50
  pre  regs
  post v      entry:rdx 0x8
hook wp_smgraph 8b45b0
  pre  regs
  post v      entry:rdx 0x8
hook wp_inst fcd320
  pre  regs
  post regs
hook wp_runk fccb10
  pre  regs
  post out    entry:rdx 0x298
hook wp_runn fccb80
  pre  regs
  post out    entry:rdx 0x298
hook wp_runt fcca00
  pre  regs
  pre  who    r8 0x8
  pre  res    rdx 0x10
  post res    entry:rdx 0x10
  post tm     [@rdx+8] 0x40
hook wp_aim f3d860
  pre  regs
  pre  h      rcx 0x1a0
  pre  p      rdx 0xc
  post h      @rcx 0x1a0
hook wp_hasres f3d9b0
  pre  regs
  post regs
hook wp_sph f475b0
  pre  regs
  post regs
hook wp_pos 29ba760
  post v      rax 0xc
hook wp_actor 28a8970
  pre  regs
  pre  h      rcx 0x4
  post regs
  post a      rax 0x90
  post m      [rax] 0x40
hook wp_apos 378800
  pre  regs
  post v      rax 0xc
hook wp_c240 10a1170
  post regs
  post v      rax+0x50 0xc
hook wp_cfg 10b7370
  post regs
  post v      rax+0x700 0x20
hook wp_clock 28a5340
  post regs
hook wp_findc 29bd860
  pre  regs
  post regs
  post a      rax 0x720
  post b      rax+0x1060 0x120
hook wp_findc2 29bea20
  pre  regs
  post regs
  post a      rax 0x720
  post b      rax+0x1060 0x120
hook wp_drv 3258070
  pre  regs
  post regs
hook wp_set 1613060
  pre  regs
  post regs
hook wp_web1 1069210
  pre  regs
  post regs
hook wp_web2 10ede10
  pre  regs
  post regs
  post v      entry:rdx 0x4
hook wp_web3 10699a0
  pre  regs
  post regs
hook wp_ef6830 ef6830
  pre  regs
  post regs
hook wp_ef6860 ef6860
  pre  regs
  post regs
hook wp_tprec fbe9c0
  pre  regs
  post regs
  post v      rax 0x8
hook wp_trec fbea50
  pre  regs
  post regs
  post v      rax 0x110
hook wp_reach 69a3d0
  pre  regs
  post regs
hook wp_tags fc30f0
  pre  regs
  pre  t      rdx 0x8
hook wp_untags fc37c0
  pre  regs
  pre  t      rdx 0x8
hook wp_hget 28d2480
  pre  regs
  post v      entry:rdx 0x4
hook wp_hanim 28ce180
  pre  regs
  post v      entry:rdx 0x4
hook wp_hrel 28cc150
  pre  regs
hook wp_asset 28b6720
  pre  regs
  post regs
  post len    rax+0x400 0x4
hook wp_ecbeg 3256630
  pre  regs
hook wp_ecf 3256e90
  pre  regs
  post regs
hook wp_ecr 3257000
  pre  regs
  post regs
hook wp_animreq 3b5da0
  pre  regs
  pre  req    rdx 0x110
hook wp_animplay 3b5ec0
  pre  regs
hook wp_rand 307ec20
  post regs
hook wp_animset 1959d70
  pre  regs
hook wp_aparam 28d2a10
  pre  regs
  post v      entry:rdx 0x4
hook wn_near fb5510
  pre  regs
  post regs
hook wn_kill fbcc30
  pre  regs
  post regs
hook wn_drv 3258070
  pre  regs
  post regs
hook wn_fin fc4570
  pre  regs
  post regs
hook wn_char 1069280
  pre  regs
  post regs
# from /home/adityas/Projects/trevorswing/data/recordings/dev/wamtgt-4
hook wam_upd fcb280
  pre  regs
  pre  picker rcx 0x350
  post picker @rcx 0x350
hook wam_query fc7740
  pre  regs
  pre  picker rcx 0x350
  pre  q      rdx 0x90
  post regs
  post q      @rdx 0x90
  post picker @rcx 0x350
hook wam_pick fc7b30
  pre  regs
  post regs
hook wam_tgt fc8320
  pre  regs
  pre  stk    rsp 0x48
  post regs
  pre  q      [rsp+0x30] 0x40
  pre  tp     [[rcx+0x48]+0x1e8] 0x31a8
  post out    @rdx 0x4
  post dir    @r8 0xc
  post pos    [@rsp+0x38] 0xc
  post tp     [[@rcx+0x48]+0x1e8] 0x31a8
  pre  amp    rcx 0x7a0
  pre  hxf    [[rcx+0x10]] 0x80
  pre  hact   [rcx+0x10] 0x10
  pre  mt     [[rcx+0x48]+0x178]+0x138 0x4
hook wam_ctxu fc9460
  pre  regs
  pre  src    r8 0x60
  post out    @rdx 0x80
hook wam_ctxt fc97e0
  pre  regs
  pre  src    r8 0x40
  post out    @rdx 0x60
hook wam_cands fc6bc0
  pre  regs
  pre  ctx    r8 0x160
  post out    @rdx 0x290
hook wam_eval fca810
  pre  regs
  pre  ctx    r8 0x160
  pre  tgt    r9 0x50
  post out    @rdx 0x290
  post ctx    @r8 0x160
hook wam_run 2bc4c30
  pre  inst   rcx 0x138
  pre  graph  [rcx] 0x180
hook wam_node 2bc5cb0
  pre  regs
  pre  task   rcx 0x30
  pre  fns    [rcx+0x18] 0x10
  pre  node   [[rcx+8]+8] 0x80
  pre  def    [[[rcx+8]+8]+0x18] 0x20
hook wam_variety fdb4d0
  pre  regs
  pre  seed   rcx+0x1d060 0x4
  post out    @rdx 0x20
hook wam_mkmove fbdc20
  pre  regs
  post move   @rcx 0x1c0
hook wam_start fca200
  pre  regs
  pre  picker rcx 0x350
hook wam_tm148 11083e0
  pre  regs
  pre  win    r8 0x30
  post regs
hook wam_tm170 1108b50
  pre  regs
  post regs
hook wam_macheck 1244950
  pre  regs
  pre  drv    rcx 0x488
  post regs
hook tp_gather fad550
  pre  regs
  pre  flt    r8 0x3d0
  post regs
  post flt    @r8 0x3d0
hook tp_select fb44e0
  pre  regs
  pre  flt    rdx 0x3d0
  pre  dir    r8 0xc
  post regs
  post res    rax 0x310
hook tp_selectt fb7ce0
  pre  regs
  pre  flt    rdx 0x3d0
  pre  dir    r9 0xc
  post regs
  post res    rax 0x310
hook tq_handle 28a8970
  pre  h      rcx 0x4
  post regs
  post act    rax 0x20
  post xf     [rax] 0x40
hook tq_comp 29bd860
  pre  regs
  post regs
  post comp   rax 0x120
hook tq_comp2 29bea20
  pre  regs
  post regs
  post comp   rax 0x120
hook tq_hcomp 29bd7b0
  pre  regs
  pre  h      rcx 0x4
  post regs
  post comp   rax 0x300
hook tq_pos 378800
  pre  regs
  post pos    rax 0xc
hook tq_drvpos 29ba760
  pre  regs
  post pos    rax 0xc
hook tq_loc fbe970
  pre  regs
  post regs
  post lt     rax 0x4
hook tq_side 10d2f20
  pre  regs
  post regs
  post r      rax 0x100
hook tq_flags fc33d0
  pre  regs
  pre  c      rcx 0x60
  post out    @rdx 0x8
hook tp_sel_fb0f90 fb0f90
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb1a70 fb1a70
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_faf920 faf920
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb0580 fb0580
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb0020 fb0020
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_faded0 faded0
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb56d0 fb56d0
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb1d00 fb1d00
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb2590 fb2590
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb2330 fb2330
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb12f0 fb12f0
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb1450 fb1450
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb1190 fb1190
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fafee0 fafee0
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb1bc0 fb1bc0
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb1e40 fb1e40
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb06f0 fb06f0
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb0be0 fb0be0
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fafd00 fafd00
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb26e0 fb26e0
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook tp_sel_fb15a0 fb15a0
  pre  regs
  pre  dir    rdx 0xc
  post regs
  post res    rax 0x310
hook rp_halo 347f8b0
  pre  regs
  pre  stk    rsp 0x40
  post n      @rdx 0x4
  post hits   [@rsp+0x30] 0x200
hook rp_comp 29bd860
  pre  regs
  post regs
  post c      rax 0x120
  post c1b0   rax+0x1b0 0x10
  post c6d8   rax+0x6d8 0x10
  post pr     [[rax+8]+0x10] 0xc0
hook rp_comp2 29bea20
  pre  regs
  post regs
  post c      rax 0x120
  post c1b0   rax+0x1b0 0x10
  post c6d8   rax+0x6d8 0x10
  post pr     [[rax+8]+0x10] 0xc0
hook rp_hcomp 29bd7b0
  pre  h      rcx 0x4
  post regs
  post c6d8   rax+0x6d8 0x10
hook rp_health 43e030
  pre  regs
  post regs
hook rp_health2 92a530
  pre  regs
  post regs
hook rp_ground 6ac240
  pre  regs
  post regs
hook rp_ground2 6ac360
  pre  regs
  post regs
hook rp_vis a3a0c0
  pre  regs
  post regs
hook rp_vel 350b840
  pre  regs
  post regs
  post dir    @rdx 0xc
hook rp_bounds 39c130
  pre  regs
  post b      rax 0x10
hook rp_sct f271a0
  pre  regs
  post regs
hook rp_sctget f27050
  pre  regs
  post h      rax 0x4
hook rp_cfg 10b7370
  post regs
  post rng    rax+0x58 0x190
  post acc    rax+0x718 0x20
hook rp_sub fdd950
  pre  regs
  post out    @rdx 0xc
hook rp_trav f31670
  pre  dir    rdx 0xc
  post dir    @rdx 0xc
hook rp_pos 378800
  pre  regs
  pre  act    rcx 0x10
  pre  xf     [rcx] 0x80
hook rp_gnd fdde70
  pre  regs
  post regs
hook rp_move 350b700
  pre  regs
  post out    @r8 0xc
hook rp_handle 28a8970
  pre  h      rcx 0x4
  post regs
  post act    rax 0x10
  post xf     [rax] 0x80
hook tg_query fc7740
  pre  rec210 [[rcx+0x48]+0x210] 0xdd0
  pre  amp    rcx 0x7a0
hook tg_rec fbe9c0
  pre  regs
  post regs
  post rec    rax 0x20
hook tg_graph fddd50
  pre  regs
  post out    @rdx 0x8
hook tg_reach 69a3d0
  pre  regs
  post regs
  post out    @r8 0x4
hook tg_hit 69a2d0
  pre  regs
  post regs
hook tg_stairs 33ddbe0
  pre  regs
  post regs
hook tg_fc9d90 fc9d90
  post regs
hook tg_move fbe2c0
  post regs
  post m      rax 0x100
hook tg_list1 fb2930
  pre  regs
  pre  list   rdx 0x20
  post regs
  post list   @rdx 0x20
hook tg_list2 fb3600
  pre  regs
  pre  list   rdx 0x20
  post regs
  post list   @rdx 0x20
hook tg_list3 fb31c0
  pre  regs
  pre  list   rdx 0x20
  post regs
  post list   @rdx 0x20
hook state_enter 3673ab0
  pre  vt     rcx 0x8
  pre  actor  rcx+0x10 0x8
  pre  data   rdx 0x28
hook hero_update f02130
  pre  actor  rcx+0x10 0x8
  pre  renderMaterialGlobals img+0xc144158 0x88
hook in_xpad 3221970
  pre  regs
  pre  dz     rcx+0xd8 0x14
  post regs
  post val    @rcx+0xb8 0x18
hook in_shape 2a263f0
  pre  regs
  pre  stk    rsp 0x40
  pre  cfg    [img+0xbb50cf0]+0x300 0xa0
  pre  radial img+0xbb50cf9 0x1
  post out    [img+0xbb50cf0]+0xc0 0xb4
hook in_hist 29dbdf0
  pre  regs
  pre  hist   rdx 0x18
  pre  ring   [rdx+0x10] 0x1ec
  pre  ctx    r8+0x2e0 0x18
  pre  dts    [r8+0x2f0] 0x4b0
  pre  fdt    img+0xc10e700 0x8
hook tws_exit 1256430
  pre  regs
  pre  this   rcx 0x5c8
  pre  clock  img+0xc10e6e0 0x20
  post regs
  post this   @rcx 0x5c8
hook tws_update 1257030
  pre  this   rcx 0x5c8
  pre  xf     [[rcx+0x10]] 0x40
  pre  mv     [[rcx+0xf0]+0xf8] 0x780
  pre  glob   img+0xb216100 0x1
  pre  damp   img+0x99e8044 0x4
  pre  clock  img+0xc10e6e0 0x20
  post this   @rcx 0x5c8
  post mv     [[@rcx+0xf0]+0xf8] 0x780
hook tws_motion 1257310
  pre  regs
  pre  this   rcx 0x5c8
  pre  xf     [[rcx+0x10]] 0x40
  pre  stk    rsp 0x30
  pre  disp   rdx 0xc
  pre  dir    r8 0xc
  pre  flag   r9 0x1
  pre  mv     [[rcx+0xf0]+0xf8] 0x780
  pre  glob   img+0xb216100 0x1
  pre  damp   img+0x99e8044 0x4
  pre  clock  img+0xc10e6e0 0x20
  post this   @rcx 0x5c8
  post disp   @rdx 0xc
  post dir    @r8 0xc
  post flag   @r9 0x1
  post mv     [[@rcx+0xf0]+0xf8] 0x780
hook tws_integrate 125aa10
  pre  regs
  pre  this   rcx 0x5c8
  post this   @rcx 0x5c8
  post out    @rdx 0xc
hook warp_init 32d1340
  pre  regs
  post warp   @rcx 0xb0
hook warp_ctx 32d16f0
  pre  regs
  pre  warp   rcx 0xb0
  post regs
  post ctx    @rdx 0x274
hook tws_anim_time 28cc750
  post regs
hook tws_anim_root 28cbd60
  pre  regs
  post out    @rdx 0x80
hook tws_anim_rate 28ce590
  pre  regs
hook sk_animrestart 28cb150
  pre  regs
hook sk_rootpose 425ee0
  post out    @rdx 0x78
hook sk_heropos 29ba760
  post p      rax 0xc
hook sk_objpos 378800
  post p      rax 0xc
hook sk_entpos 378800
  post p      rax 0xc
hook sk_traj 1455380
  pre  regs
  pre  from   r8 0xc
  pre  vel    r9 0xc
  pre  stk    rsp 0x58
  post probe  @rdx+0x24c 0x5c
hook sk_locator 36a0c80
  post m      @rdx 0x40
hook sk_hastarget 28a8970
  post regs
hook sk_turn 28c8f30
  pre  q      r8 0x1c
  post regs
  post d      @rdx 0xc
hook sk_elapsed 3676890
  post regs
hook sk_root 369f210
  post d      @r8 0xc
  post r      @r9 0xc
hook sk_animrate 28cc700
  post regs
hook sk_vert 1053150
  post regs
  post dy     @rdx 0x4
hook sk_cushion afa230
  pre  regs
  pre  disp   r9 0xc
  post out    @rdx 0xc
hook sk_findcomp 29bd860
  pre  regs
  post regs
  post rw     rax+0x158 0x1
hook sk_findcomp2 29bea20
  pre  regs
  post regs
hook sk_sweephit 2beea10
  pre  h      rcx 0x4
  post regs
hook sk_hitpos 2bf1a40
  post p      rax 0xc
hook sk_sweep 2c00900
  pre  regs
  pre  from   r9 0xc
  pre  to     [rsp+0x28] 0xc
  pre  stk    rsp 0x48
  post h      rax 0x4
hook sk_bands 3098730
  pre  cnt    rcx+8 0x4
  post b      rax 0x100
hook sk_move fbe2c0
  post m      rax+0xd0 0x4
hook sk_tag 28f3ac0
  post regs
hook sk_kickvalid 36a0d30
  post regs
hook sk_kickloc 36a0c00
  post m      @rdx 0x40
hook sk_tsentry b58280
  post regs
hook sk_tsquery b580b0
  pre  regs
  pre  stk    rsp 0x30
  post regs
  post d      @rdx 0xc
hook sk_damage 10b7ff0
  pre  regs
hook sk_hunttarget f3d8f0
  pre  regs
hook sk_huntpoint f3d860
  pre  regs
  pre  p      rdx 0xc
hook sk_meleeend 10ba7e0
  pre  regs
hook sk_meleeflag 10ba890
  pre  regs
hook sk_vrelease 1053560
  pre  regs
hook sk_animreq fbb0a0
  pre  regs
hook sk_movervel 350f0e0
  post v      @rdx 0xc
hook sk_mgrvel 350b810
  pre  regs
  post v      @rdx 0xc
hook sk_stateexit 1248590
  pre  regs
  pre  this   rcx 0x5c8
  post this   @rcx 0x5c8
hook sk_basebegin 1247e20
  pre  regs
  pre  this   rcx 0x5c8
  post this   @rcx 0x5c8
hook sk_baseexit 12474f0
  pre  regs
  pre  this   rcx 0x5c8
  post this   @rcx 0x5c8
hook sk_cushrel afa4a0
  pre  regs
hook sk_channel ab2650
  pre  regs
hook sk_attackend 10b6c30
  pre  regs
hook sk_huntreset f3d7a0
  pre  regs
hook sk_vreset 10537b0
  pre  regs
