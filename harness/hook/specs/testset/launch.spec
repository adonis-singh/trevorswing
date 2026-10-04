# Point launch: HeroStateZipToPointLaunch processor + driver (docs/re/pointlaunch.md).
# Driver HeroStateZipToPointLaunchLocal (0x3b0 bytes), processor HeroStateZipToPointLaunch (0x540 bytes).
hook pl_enter 13a5300
  pre  regs
  pre  drv   rcx 0x3b0
  pre  td    rdx 0x100
  pre  tm    [rcx+0x110]+0x6e0 0x350
  pre  xform [[rcx+0x10]] 64
  pre  mvobj [rcx+0x128]+0xf0 8
  post drv   @rcx 0x3b0
# OnEnter replay (docs/re/pointlaunch.md section 4): callees recorded only when called from OnEnter.
# Driver checkpoints after the base OnEnter and around 0x144c390; 0x13abe50 from all its driver callers.
hook oe_base 3678b70
  callers 13a532d-13a532e
  post drv   @rcx 0x3b0
hook oe_handle 34d2e50
  callers 13a55f3-13a55f4 13a5625-13a5626
  pre  ret   rsp 8
  pre  in    rcx 8
  post h     @rdx 4
hook oe_path 13abe50
  callers 13a5666-13a5667 13a8cd0-13a8cd1 13a962c-13a962d 13abd30-13abd31
  pre  drv   rcx 0x3b0
  post drv   @rcx 0x3b0
hook oe_world 3967b0
  callers 13abe7a-13abe7b 13abefd-13abefe
  pre  ret   rsp 8
  post m     @rdx 64
hook oe_root 35357e0
  callers 13a568c-13a568d 13a5697-13a5698
  pre  ret   rsp 8
  pre  regs
  post regs
hook oe_ledgebit f9b220
  callers 13a57fc-13a57fd
  pre  comp  rcx 0x90
  post regs
hook oe_cplang f98180
  callers 13a58ef-13a58f0
  pre  comp  rcx 0xa8
hook oe_cpl190 f98190
  callers 13a5916-13a5917
  post regs
hook oe_plcfg 107dec0
  callers 13a5880-13a5881
  pre  p60   [[rcx+0x48]+0x60]+0xc0 4
  pre  p40   [[rcx+0x48]+0x40]+0x2b0 4
  pre  pdef  [rcx+0x48]+0x2da0 4
  post regs
hook oe_mover 350bac0
  callers 13a5a22-13a5a23
  post regs
hook oe_hint 144c390
  callers 13a5a74-13a5a75
  pre  drv   rdi 0x3b0
  post drv   rdi 0x3b0
hook pl_motion 13ab400
  pre  regs
  pre  drv   rcx 0x3b0
  pre  xform [[rcx+0x10]] 64
  post drv   @rcx 0x3b0
hook pl_check 13a5ae0
  pre  drv   rcx 0x3b0
  pre  xform [[rcx+0x10]] 64
  post regs
  post drv   @rcx 0x3b0
# Obstacle adjust, called once per launch from CheckTransitions. At entry the caller's registers hold the
# launch inputs: rsi driver, rbx/rdi exit data lerp ends, r14 HeroPointLaunchConfig, rbp-0x6c momentum bumps.
hook pl_obstacle 13a9170
  pre  regs
  pre  drv   rcx 0x3b0
  pre  anim  rdx 4
  pre  vel   r8 12
  pre  g     r9 4
  pre  elo   rbx 0x58
  pre  ehi   rdi 0x58
  pre  plcfg r14 0xf8
  pre  bumps rbp-0x6c 12
  pre  flag  img+0x9e8329 1
  post anim  @rdx 4
  post vel   @r8 12
  post g     @r9 4
# Exit data set getters (only caller: CheckTransitions launch block). Post r12 = PointLaunchBoostPerk
# component (0 when absent).
hook pl_set_default 107c920
  post regs
  post set   rax 0x130
  post mom   [rax+0x118] 0x180
hook pl_set_3a5 107ddf0
  post regs
  post set   rax 0x130
  post mom   [rax+0x118] 0x180
hook pl_set_3a9 107d6a0
  post regs
  post set   rax 0x130
  post mom   [rax+0x118] 0x180
# Exit data set array element 0x1fb4db0(array, i) from the getters' config array loops (ApplyMode +8:
# 0 kDefault, 1 kIndoor, 2 kOutdoor, 3 kAutoVault, 4 kPerchToPerch); every element up to the match.
hook pl_set_elem 1fb4db0
  callers 107c9ea-107c9eb 107d73a-107d73b 107de8a-107de8b
  pre  regs
  post set   rax 0x130
  post mom   [rax+0x118] 0x180
# Momentum = max(tracker+0x338, tracker+0x334).
hook pl_momentum f2f7b0
  pre  trk   rcx+0x334 8
  pre  ret   rsp 8
  post regs
# PointLaunchExitSpeedPerk data (+8 BaseSpeedBump, +0xc InputSpeedBump, +0x10 CapBump).
hook pl_speedperk 1585f90
  pre  ret   rsp 8
  post regs
  post perk  rax 0x18
hook hero_request_transition 119fac0
  pre  regs
  pre  data  r8 0x100
  pre  ret   rsp 8
  post regs
# Processor vf22 (shared by 4 classes): copies processor +0x1f4 (target transform) out.
hook pl_target 1398fd0
  pre  regs
  pre  proc  rcx 0x540
hook pl_window 13a0000
  pre  regs
  post regs
hook stick_world_dir 144e060
  pre  regs
  post dir   @rcx 12
  post mag   @r8 4
hook pl_speedsetup 139f910
  pre  regs
  pre  proc  rcx 0x540
  pre  xform [[rcx+0x10]] 64
  post proc  @rcx 0x540
# MoverStandard GetVelocity(excludePlatform 0) in ZipSpeedSetup's +0x4fc path 0x139f5f0.
hook pl_zipvel 350f0e0
  callers 139f747-139f748
  post v     @rdx 12
# Intercept extra speed for a moving target (only caller: ZipSpeedSetup), xmm1 = speed.
hook pl_intercept 139e910
  pre  regs
  post regs
hook pl_flight 13a4b10
  pre  regs
  pre  proc  rcx 0x540
  pre  xform [[rcx+0x10]] 64
  post proc  @rcx 0x540
hook hero_state_move 119e880
  pre  regs
  pre  disp  rdx 12
  pre  facing r8 12
# TM_TransitionPointLaunch (HeroTransitionManager). tm: +0x6e0 hero matrix .. +0xa28 last frame; pt: perch
# targeting +0xf9c/+0xf9d/+0xfb0; inp: input slots (+0xba86, 0x34-byte slots from +0xba88); sm: state machine
# vtable (request at +0x50).
hook tm_pointlaunch 111cb10
  pre  regs
  pre  tm    rcx+0x6e0 0x350
  pre  trk   [[rcx+0x658]+0x250]+0x328 4
  pre  pt    [[rcx+0x658]+0x248]+0xf9c 0x18
  pre  inp   [[rcx+0x658]+0x128]+0xba80 0x320
  pre  o1c0  [rcx+0x658]+0x1c0 8
  pre  frame img+0xc10e708 4
  pre  smvt  [[rcx+0x50]] 0x60
  post regs
  post tm    @rcx+0x6e0 0x350
hook perch_target_get 10c0f10
  pre  regs
  post regs
  post rec   rax 0x140
hook perch_target_alt 1148210
  pre  ret   rsp 8
  post regs
  post rec   rax 0x140
# Called from TM after the entity lookup; TM rbp = rsp+0x108 here: [rbp] LedgePath component, [rbp+0x18] entity.
hook tm_gate 1139300
  pre  ret   rsp 8
  pre  ledge [rsp+0x108] 0x90
  pre  ent   [rsp+0x120] 0x10
  post regs
hook tm_btn 1048c50
  pre  ret   rsp 8
  pre  ledge [rsp+0x108] 0x90
  pre  ent   [rsp+0x120] 0x10
  post regs
# 0x1056720 (trigger) is ~43 calls per frame; only the TM's call is recorded.
hook tm_trigger 1056720
  callers 111ce55-111ce56
  pre  ret   rsp 8
  post regs
hook tm_perchdist 10c8d20
  pre  ret   rsp 8
  post regs
hook tm_sethandle2 13a0700
  pre  ret   rsp 8
  post h     @rcx+0x48 8
# ToLocal 0x3535fd0 is also hooked by anim.spec, so it uses that name.
hook anim_tolocal 3535fd0
  pre  ret    rsp 8
  pre  h      r8 8
  pre  pos    rdx 12
  post out    @rcx 12
hook ent_to_world 3536b80
  pre  ret   rsp 8
  pre  h     r8 8
  pre  loc   rdx 12
  post out   @rcx 12
hook cpl_anim f98130
  pre  ret   rsp 8
  post regs
hook cpl_f98530 f98530
  pre  ret   rsp 8
  post regs
hook cpl_f97f30 f97f30
  pre  ret   rsp 8
  post regs
  post h     @rdx 8
hook cpl_f98200 f98200
  pre  ret   rsp 8
  post regs
hook cpl_f98540 f98540
  pre  ret   rsp 8
  post regs
# PointLaunch transition data builders called from TM (TM rsp+0x48 = CustomPointLaunch component at rsp+0x50).
hook td_setpos 13a0dc0
  pre  ret   rsp 8
  pre  td    rcx 0x88
  post td    @rcx 0x88
hook td_anims 13a08d0
  pre  regs
  pre  cpl   rsp+0x50 8
  pre  td    rcx 0x88
  post td    @rcx 0x88
hook td_anim70 13a0740
  pre  regs
  pre  td    rcx 0x88
  post td    @rcx 0x88
# HeroPerchTargeting resolve 0x10c4190 and its collision result queries (0x14582a0 and 0x10c4190 call sites).
# It does work at most once per frame, in the first call (the rest return at once).
hook sel_resolve 10c4190
  max_calls_per_frame 1
  pre  ret    rsp 8
  pre  regs
  pre  t      rcx 0xfc0
  pre  frame  img+0xc10e708 4
  pre  dbg    img+0xb223da3 1
  post t      @rcx 0xfc0
hook sel_ready 2beead0
  callers 145832a-145832b 13a2396-13a2397
  pre  h      rcx 4
  post regs
hook sel_result 2beea10
  callers 1458337-1458338 10c4389-10c438a 13a23a6-13a23a7 13a23b5-13a23b6
  pre  h      rcx 4
  post regs
  post h      @rcx 4
hook sel_kind 2bf1920
  callers 1458358-1458359
  pre  regs
  post regs
hook sel_hit 2bf1720
  callers 145847b-145847c
  pre  regs
  post regs
  post info   rax 0x10
hook sel_hitpos 2bf1a40
  callers 14584de-14584df 10c439c-10c439d
  pre  regs
  post pos    rax 12
# Candidate builders 0x10c3490 / 0x10c2ca0 (tests/launch/build_test.cpp): targeting tail, candidate context, view,
# common config, LedgePath component, entity id and scoring mode at entry; world queries inside it.
hook pb_build 10c3490
  callers 10bfeca-10bfecb 10bff12-10bff13
  max_calls_per_frame 8
  pre  ttail  rcx+0xf28 0x98
  pre  ctx    rdx 0x90
  pre  cfg    [rcx+0xf28] 0x200
  pre  shared [rcx+0x60] 0x40
  pre  comp   [rdx+0x58] 0x90
  pre  ent    [rdx+0x50] 0x10
  pre  sctx   [rdx] 0x80
  post ttail  @rcx+0xf28 0x98
  post ctx    @rdx 0x90
  post comp   [@rdx+0x58] 0x90
hook pb_comp 29bd860
  callers 10bfd84-10bfd85 10bff61-10bff62 10c3560-10c3561 10c3b3e-10c3b3f 10c2d85-10c2d86 10c2e86-10c2e87 10c3206-10c3207 13a135a-13a135b 139b320-139b321 139dac8-139dac9 139dc87-139dc88 139a0d1-139a0d2
  pre  ret    rsp 8
  post regs
  post comp   rax 0xb8
hook pb_comp2 29bea20
  callers 10bfd9a-10bfd9b 10bff6c-10bff6d 10c356b-10c356c 10c3b49-10c3b4a 10c2d90-10c2d91 10c2e91-10c2e92 10c3211-10c3212 13a1365-13a1366 139b32e-139b32f 139dad6-139dad7 139dc95-139dc96 139a0dc-139a0dd
  pre  ret    rsp 8
  post regs
  post comp   rax 0xb8
hook pb_cpl 10c5ec0
  callers 10c3b5c-10c3b5d 10c3221-10c3222
  pre  pt     rdx 12
  post regs
  post pt     @rdx 12
hook pb_ledgeadj 10bf080
  callers 10c3bd1-10c3bd2 10c3290-10c3291
  post a      @rdx 12
  post b      @r8 12
  post c      @r9 12
hook pb_inside 146ad80
  callers 10c3bdd-10c3bde 10c329c-10c329d
  post regs
hook pb_cplset f98190
  callers 10c3db7-10c3db8
  pre  regs
  post regs
  post m      [rax] 0x30
# Alternate builder 0x10c2ca0 (targeting +0xfb8 set) and its score 0x1456b40; its queries share the pb_* hooks.
hook pa_build 10c2ca0
  callers 10bfec3-10bfec4 10bff0b-10bff0c
  max_calls_per_frame 8
  pre  ttail  rcx+0xf28 0x98
  pre  ctx    rdx 0x90
  pre  cfg    [rcx+0xf28] 0x200
  pre  shared [rcx+0x60] 0x40
  pre  comp   [rdx+0x58] 0x90
  pre  ent    [rdx+0x50] 0x10
  pre  sctx   [rdx] 0x80
  post ttail  @rcx+0xf28 0x98
  post ctx    @rdx 0x90
  post comp   [@rdx+0x58] 0x90
hook pa_score 1456b40
  callers 10c33a6-10c33a7
  pre  regs
  pre  rec    rcx 0x130
  post regs
hook pb_score 1456be0
  callers 10c3cdd-10c3cde
  pre  rec    rcx 0x130
  pre  vec    rdx 12
  pre  cam    r8 0x24
  post regs
hook pb_insert 10becc0
  callers 10c3f7f-10c3f80 10c342a-10c342b
  max_calls_per_frame 8
  pre  cand   rdx 0x130
# Ranked insert 0x10becc0 with the whole record array (tests/launch/insert_test.cpp), first call per frame.
hook pb_rank 10becc0
  callers 10c3f7f-10c3f80 10c0089-10c008a
  max_calls_per_frame 1
  pre  cand   rdx 0x130
  pre  recs   r8 0xbe0
  pre  cnt    r9 4
  post recs   @r8 0xbe0
  post cnt    @r9 4
  post regs
# Segment filter 0x10c0970 (tests/launch/segment_test.cpp): its control points 0x795640, LedgeRef set
# 0xfaa0a0 and refresh 0xfaa060 are replayed; the view test 0x10bf3e0 runs ported inside it.
hook sf_filter 10c0970
  callers 10bfef1-10bfef2
  max_calls_per_frame 8
  pre  ttail  rcx+0xf28 0x98
  pre  ctx    rdx 0x88
  pre  view   [rcx+0xf28] 0xf0
  pre  xf     [rdx+0x60] 0xc0
  pre  flags  [rdx+0x58]+0x78 4
  post ctx    @rdx 0x88
hook sf_pt 795640
  callers 10c09f6-10c09f7 10c0a10-10c0a11
  max_calls_per_frame 16
  post p      @rdx 12
hook sf_set faa0a0
  callers 10c0e6b-10c0e6c
  max_calls_per_frame 8
  post e      @rcx 0x44
hook sf_ref faa060
  callers 10c0ead-10c0eae
  max_calls_per_frame 8
  post e      @rcx 0x44
# Control point in world space 0x795640 and its point lookup 0x310dc40 (first calls per frame, nested).
hook pt_xf 795640
  max_calls_per_frame 4
  pre  regs
  pre  xf     rcx 0xb8
  post p      @rdx 12
hook pt_src 310dc40
  callers 79566a-79566b
  max_calls_per_frame 4
  pre  regs
  pre  c      rcx 0x40
  pre  pts    [rcx] 0x300
  post p      rax 12
# Perch gather 0x10bfbd0 (tests/launch/gather_test.cpp): mode select 0x1458500, entity lookups, the segment
# filter and builder calls (contexts only), the forced target insert and the post filter 0x10c1fe0, all
# from the gather's call sites. FindComponent: pb_comp / pb_comp2.
hook gt_gather 10bfbd0
  max_calls_per_frame 1
  pre  ttail  rcx+0xf28 0x98
  pre  cfg    [rcx+0xf28] 0x200
  pre  tgt    rcx+0x68 0x130
  pre  glob   img+0xb221e40 1
  pre  mset   [rcx+0x58]+0x48 0x100
  post tgt    @rcx+0x68 0x130
hook gt_mode 1458500
  callers 10bfcc9-10bfcca
  max_calls_per_frame 1
  pre  regs
  pre  mset   rdx 0x100
  pre  v      r8 0x30
  post mode   @rcx 0x60
hook gt_res 34d2d20
  callers 10bfc54-10bfc55 10bfd5b-10bfd5c
  max_calls_per_frame 128
  pre  ret    rsp 8
  pre  h      rcx 8
  post ent    rax 0x10
  post xt     [rax]+0x5c 4
  post xc     [rax]+0xb0 8
hook gt_id 28a8970
  callers 10bfcdf-10bfce0 10bfcf8-10bfcf9 10bff38-10bff39
  max_calls_per_frame 4
  pre  ret    rsp 8
  pre  id     rcx 4
  post ent    rax 0x10
hook gt_set faa0a0
  callers 10bfea8-10bfea9 10bffb9-10bffba
  max_calls_per_frame 16
  post e      @rcx 0x44
hook gt_filter 10c0970
  callers 10bfef1-10bfef2
  max_calls_per_frame 256
  pre  ctxt   rdx+0x4c 0x3c
hook gt_build 10c3490
  callers 10bfeca-10bfecb 10bff12-10bff13
  max_calls_per_frame 64
  pre  ctx    rdx 0x88
  post lock   @rdx+0x70 8
hook gt_abuild 10c2ca0
  callers 10bfec3-10bfec4 10bff0b-10bff0c
  max_calls_per_frame 64
  pre  ctx    rdx 0x88
  post lock   @rdx+0x70 8
hook gt_force 10becc0
  callers 10c0089-10c008a
  max_calls_per_frame 1
  pre  cand   rdx 0x130
hook gt_post 10c1fe0
  callers 10c0091-10c0092
  max_calls_per_frame 1
  pre  ret    rsp 8
# Post filter 0x10c1fe0 (tests/launch/post_test.cpp): targeting +0x68..+0xdcc before and after, the view, the
# standing ledge, the hero transform and the world queries 0x1457b40, 0xfa9840, 0x1464c50 from its call sites.
hook pf_post 10c1fe0
  callers 10c0091-10c0092
  max_calls_per_frame 1
  pre  rec    rcx+0x68 0xd64
  pre  alt    rcx+0xfb8 1
  pre  view   [rcx+0xf28] 0x200
  pre  stand  [[rcx+0x48]+0x250]+0x54 0x44
  pre  hero   [[rcx+0x10]] 0x80
  post rec    @rcx+0x68 0xd64
  post hero   [[@rcx+0x10]] 0x80
hook pf_snap 1457b40
  callers 10c2081-10c2082
  max_calls_per_frame 16
  pre  regs
  post regs
  post e      @rcx 0x44
hook pf_on fa9840
  callers 10c22e7-10c22e8
  max_calls_per_frame 16
  pre  regs
  pre  m      rdx 8
  post regs
hook pf_sph 1464c50
  callers 10c23ec-10c23ed
  max_calls_per_frame 16
  pre  regs
  pre  s      rdx 0x10
  post regs
# Processor phases (port/launch/proc.cpp, tests/launch/proc_test.cpp): vf33 play rate, intro exit 0x13a1af0,
# arrival 0x139d2b0 / 0x139d570, StartFlying 0x13a12f0, and their graph / engine calls.
hook pr_rate 139c5c0
  pre  ret   rsp 8
  pre  proc  rcx 0x540
  post proc  @rcx 0x540
hook pr_ldur 28cc330
  callers 139c623-139c624
  pre  inst  rdi+0x3f0 4
  post regs
hook pr_ttt 139ab60
  callers 139c650-139c651
  post regs
hook pr_setrate 28ce590
  callers 139e19d-139e19e 140886e-140886f 139a28c-139a28d 13a226c-13a226d
  pre  regs
hook pr_setup 139f910
  callers 139c6cf-139c6d0 13a204f-13a2050 13a1541-13a1542
  pre  proc  rcx 0x540
  post proc  @rcx 0x540
hook pr_intro 13a1af0
  pre  proc  rcx 0x540
  pre  hero  [[rcx+0x10]] 64
  pre  trk   [[rcx+0xf0]+0x250]+0x104 12
  pre  mover [[rcx+0xf0]+0xf8]+0x6dc 8
  post proc  @rcx 0x540
hook pr_request 28c7080
  callers 13a1b65-13a1b66 139d2fe-139d2ff 139d5af-139d5b0 13a14e6-13a14e7 139c96a-139c96b 13a10cb-13a10cc
  pre  regs
  post h     @rdx 4
hook pr_iflag 28db0d0
  callers 13a1b9f-13a1ba0 139c995-139c996 139c9a5-139c9a6
  pre  regs
hook pr_attach 13a0430
  callers 13a1bde-13a1bdf
  pre  proc  rcx 0x540
  post proc  @rcx 0x540
hook pr_height 35139b0
  callers 13a20c9-13a20ca
  post regs
hook pr_plant 139d2b0
  pre  proc  rcx 0x540
  pre  hero  [[rcx+0x10]] 64
  post proc  @rcx 0x540
hook pr_window 139d570
  pre  proc  rcx 0x540
  post proc  @rcx 0x540
hook pr_fly 13a12f0
  pre  proc  rcx 0x540
  pre  hero  [[rcx+0x10]] 64
  post proc  @rcx 0x540
hook pr_hash 28ce990
  callers 13a1389-13a138a 13a13a3-13a13a4
  pre  regs
hook pr_warp 32d1340
  callers 13a1539-13a153a
  pre  regs
  pre  w     rcx 0xa0
  pre  stk   rsp 0x30
  pre  scale [rdx]+0x70 12
  pre  inst  r8+0x400 4
  pre  clip  r8+0x42c 4
  post w     @rcx 0xa0
# Hold 0x13a4630 (vf32 sub-motion): facing request, mover up, mover set and tracker ledge point inside it.
hook pr_hold 13a4630
  pre  proc  rcx 0x540
  pre  hero  [[rcx+0x10]] 64
  post proc  @rcx 0x540
hook pr_face 28c8f30
  callers 13a48d6-13a48d7 13a452b-13a452c
  pre  fwd   rdx 12
  pre  req   r8 0x1c
  post regs
  post fwd   @rdx 12
hook pr_up 3509be0
  callers 13a493d-13a493e 13a42a2-13a42a3
  pre  up    rdx 12
hook pr_mset 3514690
  callers 13a4ac8-13a4ac9 13a42b4-13a42b5
  pre  vel   rdx 12
  pre  basis r8 0x24
hook pr_tpt faa060
  callers 13a4a04-13a4a05
  post pt    @rcx 0x10
# Align 0x13a3e40(p, dt, T r8, basis r9, a [rsp+0x28], b [rsp+0x30]) with its LayerTime and layer root.
hook pr_align 13a3e40
  pre  stk   rsp 0x38
  pre  t     r8 64
  pre  basis r9 0x24
  pre  hero  [[rcx+0x10]] 64
  pre  gpose [[rcx+0xf0]+0x50]+0x5b4 0x1c
  pre  proc  rcx 0x540
  post proc  @rcx 0x540
hook pr_ltime 28cc750
  callers 13a3eb9-13a3eba 139c7f0-139c7f1
  post regs
# IntroFly 0x13a2330(p, dt): probes through sel_ready / sel_result, Move through hero_state_move.
hook pr_ifly 13a2330
  pre  regs
  pre  proc  rcx 0x540
  pre  hero  [[rcx+0x10]] 64
  post proc  @rcx 0x540
hook pr_tis 3673d70
  callers 13a2646-13a2647
  post regs
# FollowRoot 0x13a4310(p, dt, flag r8b): facing through pr_face, then MoverStandard_Move.
hook pr_froot 13a4310
  pre  regs
  pre  proc  rcx 0x540
  pre  hero  [[rcx+0x10]] 64
  pre  gvel  [[rcx+0xf0]+0x50]+0x54c 12
  post regs
hook pr_mmove 35145b0
  callers 13a45f0-13a45f1
  pre  regs
  pre  vel   rdx 12
  pre  face  r8 12
  pre  stk   rsp 0x30
# vf32 0x139c090(p, dt): per-phase motion; sub-motions through their own hooks.
hook pr_motion 139c090
  pre  regs
  pre  proc  rcx 0x540
  pre  hero  [[rcx+0x10]] 64
  pre  gflags [[rcx+0xf0]+0x50]+0x48 4
  # Native FlyToTarget13a29a0 reads graph+54c/554 without calling FollowRoot13a4310.
  pre  gvel  [[rcx+0xf0]+0x50]+0x54c 12
  post proc  @rcx 0x540
hook pr_tip 3673d20
  callers 139c3a3-139c3a4
  pre  regs
  post regs
hook pr_tscale 139e660
  callers 139c0e7-139c0e8
  pre  regs
# vf34 0x139c7c0 phase change: gdone = graph +0xa0 (bit 0 playing) and +0xa8 (bit 0 done).
hook pr_change 139c7c0
  pre  regs
  pre  proc  rcx 0x540
  pre  hero  [[rcx+0x10]] 64
  pre  gdone [[rcx+0xf0]+0x50]+0xa0 16
  post proc  @rcx 0x540
hook pr_ghash 28cc260
  callers 139c83f-139c840
  pre  regs
  post regs
hook pr_wclip 139e770
  pre  regs
  post regs
hook pr_wrange 3257000
  callers 139e7d1-139e7d2
  post regs
hook pr_fdone 2a3eea0
  callers 139ca3e-139ca3f
  pre  regs
hook pr_lroot 28ccad0
  callers 13a3ecc-13a3ecd
  post pose  @rdx 0x14
# Motion warp (pointlaunch.md section 5): update from every caller (point launch uses it only with
# substate 1-2; peds and other states use the same code), its sample with the hero matrix and instance
# lookup inside it (r15 = hero entity), the clip config lookups of init, and RootDelta from init, sample
# and the window sampler.
hook wp_upd 32d21a0
  pre  regs
  pre  w     rcx 0xa0
  pre  inp   r9 12
  pre  stk   rsp 0x40
  pre  indir [rsp+0x28] 12
  post pos   @rdx 12
  post dir   @r8 12
hook wp_samp 32d16f0
  callers 32d21df-32d21e0
  post s     @rdx 0x274
  post regs
hook wp_ent 28b6720
  callers 32d18cf-32d18d0
  pre  hero  [r15] 0x7c
  post regs
hook wp_cfg 3256e90
  callers 32d1467-32d1468 32d1479-32d147a 32d148b-32d148c 32d149d-32d149e
  pre  regs
  post regs
hook wp_root 28cbdd0
  callers 32d1bd0-32d1bd1 32d0fbe-32d0fbf 32d1619-32d161a
  pre  regs
  pre  stk   rsp 0x30
  pre  pose  rcx+0x538 0x78
  pre  inst  rdx+0x3f0 0x18
  post d     @r8 0x20
# Processor OnEnter vf11 0x1399e70(proc, td) (pointlaunch.md section 6): images around the whole call and each
# part, the engine answers the parts read. 0x139ed80 tail-jumps to vf33, so its post is after SetRate.
hook pe_enter 1399e70
  pre  regs
  pre  proc  rcx 0x540
  pre  td    rdx 0x90
  pre  hero  [[rcx+0x10]] 64
  pre  m154  [[rcx+0xf0]+0xf8]+0x154 4
  post proc  @rcx 0x540
hook pe_base 3673ab0
  callers 1399ea6-1399ea7
  post proc  @rcx 0x540
hook pe_handle 34d2e50
  callers 1399ec7-1399ec8 1399ef0-1399ef1
  pre  ret   rsp 8
  pre  in    rcx 8
  post h     rax 4
hook pe_refs 139b260
  callers 139a127-139a128
  pre  proc  rcx 0x540
  post proc  @rcx 0x540
hook pe_vf44 139e040
  callers 139a133-139a134
  pre  proc  rcx 0x540
  post proc  @rcx 0x540
hook pe_target 139d5d0
  callers 139a13f-139a140 139bf1a-139bf1b
  pre  ret   rsp 8
  pre  proc  rcx 0x540
  pre  hero  [[rcx+0x10]] 64
  post proc  @rcx 0x540
hook pe_vf27 139b4d0
  callers 139a14b-139a14c
  pre  proc  rcx 0x540
  post proc  @rcx 0x540
hook pe_clips 139ed80
  callers 139a28c-139a28d
  pre  proc  rcx 0x540
  pre  hero  [[rcx+0x10]] 64
  post proc  @rcx 0x540
hook pe_face 139baf0
  callers 139a6bb-139a6bc
  pre  proc  rcx 0x540
  pre  hero  [[rcx+0x10]] 64
  post proc  @rcx 0x540
hook pe_istart 13a1060
  callers 139f4ab-139f4ac
  pre  proc  rcx 0x540
  pre  hero  [[rcx+0x10]] 64
  post proc  @rcx 0x540
hook pe_wclip 139e770
  callers 139f41e-139f41f
  pre  regs
  pre  proc  rcx 0x540
  post proc  @rcx 0x540
hook pe_vf29 139b950
  callers 139ef2f-139ef30 139ef86-139ef87 139f0b9-139f0ba 139f24a-139f24b
  pre  ret   rsp 8
  pre  proc  rcx 0x540
  pre  inst  rdx 4
  post proc  @rcx 0x540
hook fn_28a8970 28a8970
  callers 139b280-139b281 139b440-139b441 139bb91-139bb92 139d62d-139d62e 139a16e-139a16f 139a17d-139a17e 139a58a-139a58b
  pre  ret   rsp 8
  pre  regs
  post regs
  post path  [rax] 0xc0
hook pe_world 3967b0
  callers 139b295-139b296 139b45a-139b45b 139d68c-139d68d
  pre  ret   rsp 8
  post m     rax 64
hook pe_lpt 394bc0
  callers 139b36b-139b36c 139bc4e-139bc4f 139d708-139d709
  pre  ret   rsp 8
  pre  regs
  post p     rax 12
hook pe_clen 310ec80
  callers 139bbe2-139bbe3
  post regs
hook pe_ltan 310f410
  callers 139bcfd-139bcfe
  pre  regs
  post t     @rdx 12
hook pe_apos 29ba760
  callers 139bf77-139bf78 139a47e-139a47f
  pre  ret   rsp 8
  post p     rax 12
hook pe_epos 378800
  callers 139a459-139a45a 139a489-139a48a 139db5e-139db5f
  pre  ret   rsp 8
  post p     rax 12
hook pe_loc 36a8730
  callers 139daf1-139daf2
  post regs
hook pe_f98190 f98190
  callers 139dca6-139dca7
  post regs
hook pe_f981d0 f981d0
  callers 139a2cd-139a2ce
  post regs
  post e     rax+8 8
hook pe_mover 35357e0
  callers 139a188-139a189 139a193-139a194
  pre  ret   rsp 8
  post regs
hook pe_cinst 28ce180
  callers 139ef07-139ef08 139ef5e-139ef5f 139efca-139efcb 139f055-139f056 139f0f2-139f0f3 139f283-139f284 139e7a7-139e7a8
  pre  ret   rsp 8
  pre  regs
  post h     @rdx 4
hook anim_instance 28b6720
  callers 139ef17-139ef18 139ef6e-139ef6f 139efda-139efdb 139f065-139f066 139f102-139f103 139f293-139f294 139e7b7-139e7b8
  pre  ret    rsp 8
  post inst   rax 0x20
  post dur    rax+0x400 4
hook fn_3257000 3257000
  callers 139eff4-139eff5 139f08b-139f08c 139f134-139f135 139f162-139f163 139f193-139f194 139f1ad-139f1ae 139f2bd-139f2be 139f2dc-139f2dd 139bab0-139bab1
  pre  ret    rsp 8
  pre  regs
  pre  ent    rdx 0x404
  post regs
hook pe_croot 28cbd40
  callers 139f1c4-139f1c5
  pre  regs
  post out   @r8 0x20
hook pe_event 3256dd0
  callers 139f30f-139f310 139b990-139b991 139ba89-139ba8a
  pre  ret   rsp 8
  pre  regs
  post regs
  post ev    rax 0x10
hook pe_pay1 23dbd80
  callers 139f3d8-139f3d9
  pre  pay   rcx+0x144 4
hook pe_pay2 20ed710
  callers 139ba6a-139ba6b
  pre  pay   rcx+0x138 0x34
hook pe_gbool 28ceaf0
  callers 139eece-139eecf 139eee9-139eeea
  pre  regs
hook pe_grestart 28cb150
  callers 139eeb3-139eeb4 139f47e-139f47f
  pre  regs
hook pe_gvar 28cebc0
  callers 13a1216-13a1217 13a12b5-13a12b6
  pre  regs
hook pe_vhash 307b620
  callers 13a12a7-13a12a8
  post regs
# Launch web lines vf36 0x139cf50 (port/launch/proc.cpp WebLines): its two acquires 0xaac7a0 with the rope config
# from the RopeConfig asset id at processor (rbx) +0x534, for the host's asset configs (the rope's 0x1c8 config and
# its sway block and type, as webline.spec's wl_rope_update).
hook lw_acquire aac7a0
  callers 139d124-139d125 139d15a-139d15b
  pre  regs
  pre  ref    rbx+0x534 8
  pre  args   rsp+0x28 0x18
  pre  cfg    [rsp+0x28] 0x1c8
  pre  swayp  [[rsp+0x28]+0x158] 0x40
  pre  swayt  [[rsp+0x28]+0x160]+8 4
  post handle @rdx 4
