# Wall run: HeroStateWallRunMoveLocal per-frame motion 0x1428000 and its local helpers (docs/re/wallrun.md).
# this = WallRunMoveLocal (0x478), cache = [this+0x128], mover = [cache+0xf8], wall probe W = [cache+0x290]
# (probe records at W+0x38c + 0x38*i, i < 24; point/normal/flags +0x11b0..+0x1200; +0x19c8, +0x1c84).
hook wr_motion 1428000
  pre  regs
  pre  this    rcx 0x478
  pre  xform   [[rcx+0x10]] 64
  pre  mover   [[rcx+0x128]+0xf8] 0x460
  pre  wprobe  [[rcx+0x128]+0x290] 0x1d00
  pre  hc_a0   [[rcx+0x128]+0x50]+0xa0 16
  pre  trk     [[rcx+0x128]+0x108]+0x130 0x20
  pre  trk_e60 [[rcx+0x128]+0x108]+0xe60 8
  pre  g_dt    img+0xc10e6e8 8
  pre  g_now   img+0xc10e6e0 8
  pre  g_6f8   img+0xc10e6f8 8
  pre  msgdesc [rcx+0xf8] 0x1c0
  pre  msgkeys [[rcx+0xf8]+0x10] 0x100
  pre  msgvals [[rcx+0xf8]+0x18] 0x100
  pre  inobj   [rcx+0x130]+0x50 8
  pre  cmarkup [rcx+0x128]+0x2f8 8
  post this    @rcx 0x478
  post mover   [[@rcx+0x128]+0xf8] 0x460
  post trk     [[@rcx+0x128]+0x108]+0x130 0x20
  post trk_e60 [[@rcx+0x128]+0x108]+0xe60 8
hook wr_onenter 14211e0
  pre  regs
  pre  this   rcx 0x478
  pre  req    rdx 0x78
  pre  xform  [[rcx+0x10]] 64
  pre  inobj  [rcx+0x130]+0x50 8
  pre  inobja0 [[rcx+0x128]+0xa0]+0x50 8
  pre  cmarkup [rcx+0x128]+0x2f8 8
  pre  cptrs  [rcx+0x128]+0xf0 0x200
  pre  cam    [[rcx+0x128]+0x108]+0x80 0x60
  pre  cam_e64 [[rcx+0x128]+0x108]+0xe64 1
  pre  trk128 [[rcx+0x128]+0x250]+0x128 4
  pre  trk3bc [[rcx+0x128]+0x250]+0x3bc 4
  pre  c2d8   [[rcx+0x128]+0x2d8]+0x240 4
  post this   @rcx 0x478
  post cam    [[@rcx+0x128]+0x108]+0x80 0x60
  post cam_e64 [[@rcx+0x128]+0x108]+0xe64 1
  post trk104 [[@rcx+0x128]+0x250]+0x104 0x18
  post c2d8   [[@rcx+0x128]+0x2d8]+0x240 4
hook wr_ct 1422150
  pre  regs
  pre  this    rcx 0x478
  pre  wprobe  [[rcx+0x128]+0x290]+0x11b0 0x94
  pre  tm7c0   [rcx+0x110]+0x7c0 0x14
  pre  m6e0    [[rcx+0x128]+0xf8]+0x6e0 4
  pre  g_dt    img+0xc10e6e8 8
  post regs
  post this    @rcx 0x478
hook wr_onexit 1422f60
  pre  regs
# Local helpers of 0x1428000 (rcx = this unless noted): state before and after each call.
hook wr_local2world 1426cc0
  pre  this   rcx 0x478
  post this   @rcx 0x478
  max_calls_per_frame 8
hook wr_world2local 1426590
  pre  this   rcx 0x478
  post this   @rcx 0x478
  max_calls_per_frame 8
hook wr_input 1429030
  pre  regs
  pre  this   rcx 0x478
  post this   @rcx 0x478
  max_calls_per_frame 4
hook wr_anim 1427ce0
  pre  this   rcx 0x478
  post this   @rcx 0x478
  max_calls_per_frame 4
hook wr_anim2 1427500
  pre  this   rcx 0x478
  post this   @rcx 0x478
  max_calls_per_frame 4
hook wr_anim3 1427620
  pre  this   rcx 0x478
  post this   @rcx 0x478
  max_calls_per_frame 4
hook wr_speed 1423940
  pre  regs
  pre  this   rcx 0x478
  post this   @rcx 0x478
  max_calls_per_frame 4
hook wr_cfgblend 14249a0
  pre  regs
  post regs
  max_calls_per_frame 8
# 0x14237c0(out, a, b, t): out = (b - a)*t + a for the 14 floats at +0x08..+0x40.
hook wr_lerp14 14237c0
  pre  regs
  pre  a      rdx 0x40
  pre  b      r8 0x40
  post regs
  post out    @rcx 0x40
  max_calls_per_frame 16
hook wr_follow 1425510
  pre  regs
  pre  this   rcx 0x478
  post this   @rcx 0x478
  max_calls_per_frame 4
hook wr_facing 1424d10
  pre  regs
  pre  this   rcx 0x478
  post this   @rcx 0x478
  max_calls_per_frame 4
hook wr_steer 14233c0
  pre  regs
  pre  this   rcx 0x478
  post this   @rcx 0x478
  max_calls_per_frame 4
# 0x1423c00(out, actor, &this+0x35c, angle, this+0x2f3, flag): lane direction.
hook wr_lane 1423c00
  pre  regs
  pre  in     r8 12
  post regs
  post out    @rcx 12
  max_calls_per_frame 8
hook wr_volangle 1429b30
  pre  regs
  pre  this   rcx 0x478
  post regs
  post this   @rcx 0x478
  max_calls_per_frame 4
hook wr_comp 1429e50
  pre  this   rcx 0x478
  post this   @rcx 0x478
  max_calls_per_frame 4
hook wr_exitflags 142a110
  pre  regs
  pre  this   rcx 0x478
  post regs
  post this   @rcx 0x478
  max_calls_per_frame 4
hook wr_msg24b40 1424b40
  pre  regs
  pre  this   rcx 0x478
  post this   @rcx 0x478
  max_calls_per_frame 4
# 0x1413b90(out, a, b): SlerpDir(-b, side, t).
hook wr_1413b90 1413b90
  pre  regs
  pre  a      rdx 12
  pre  b      r8 12
  post regs
  post out    @rcx 12
  max_calls_per_frame 16
# 0x1414020(cache): config +0xb0/+0xb4, mover +0x78, W +0x1c84.
hook wr_1414020 1414020
  pre  regs
  post regs
  max_calls_per_frame 16
# Config getters as called from the wall run code (return = config block).
hook wr_cfg_dd60 107dd60
  pre  regs
  post ret    rax 0x100
  # CornerSlingData, WallRunCornerData (reflect.py: OutBoost +8 .. JumpHeight +0x18).
  post corner rax+0x138 0x20
  callers 1413000-142c000
hook wr_cfg_d060 107d060
  pre  regs
  post ret    rax 0x200
  callers 1413000-142c000
hook wr_cfg_c6f0 107c6f0
  pre  regs
  post ret    rax 0x200
  callers 1413000-142c000
hook wr_cfg_ce90 107ce90
  pre  regs
  post ret    rax 0x200
  callers 1413000-142c000
# External callees of the wall run code: register state at entry and return (return values, argument
# pointers), only for calls from the wall run module.
hook wrx_camxf 2985240 
  pre  regs
  post regs
  post m      @rdx 64
  callers 1413000-142c000
hook wrx_ovr_650 145e650 
  pre  regs
  post regs
  callers 1413000-142c000 1127070-1128633
hook wrx_ovr_600 145e600 
  pre  regs
  post regs
  callers 1413000-142c000 1127070-1128633
hook wrx_ovr_9b0 145e9b0 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_volang 145e3e0 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_ovr_0e0 145f0e0 
  pre  regs
  post regs
  post up     @rdx 4
  callers 1413000-142c000
hook wrx_markup 33ddbe0 
  pre  regs
  post regs
  callers 1413000-142c000 1127070-1128633
hook wrx_lane 146b7c0 
  pre  regs
  post regs
  post rec    rax 0x10
  callers 1413000-142c000
hook wrx_sidestep f65510 
  pre  regs
  post regs
  post rec    rax 0x10
  callers 1413000-142c000
hook wrx_sidestep2 28a8970 
  pre  regs
  post regs
  post ent    [rax] 16
  callers 1413000-142c000 3676890-36768fc 3676910-367698b 1129240-11295c8
hook wrx_comp_a20 29bea20 
  pre  regs
  post regs
  post comp   rax 0x380
  post p      rax+0x3d0 0x60
  callers 1413000-142c000
hook wrx_comp_860 29bd860 
  pre  regs
  post regs
  post comp   rax 0x380
  post p      rax+0x3d0 0x60
  callers 1413000-142c000
hook wrx_comp_6a0 f656a0 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_contacts 351f060 
  pre  regs
  post regs
  post count  @rdx 4
  post recs   rax 0x9a0
  callers 1413000-142c000
hook wrx_assist_980 1138980 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_assist_d30 1138d30 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_assist_df0 1138df0 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_anim_ltime 28cc750 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_hc_538 425ee0 
  pre  regs
  post regs
  post rm     @rdx+0x14 12
  callers 1413000-142c000
hook wrx_mover_190 350d190 
  pre  regs
  post regs
  pre  v      rdx 12
  callers 1413000-142c000
hook wrx_mover_2f0 350d2f0 
  pre  regs
  post regs
  pre  v      rdx 12
  callers 1413000-142c000
hook wrx_mover_030 350d030 
  pre  regs
  post regs
  pre  v      rdx 12
  callers 1413000-142c000
hook wrx_anim_d2480 28d2480 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_anim_inst 28b6720 
  pre  regs
  post regs
  post clip   rax 0x404
  callers 1413000-142c000
hook wrx_facereq 28c8f30 
  pre  regs
  post regs
  pre  req    r8 0x1c
  pre  f      rdx 12
  post f      @rdx 12
  callers 1413000-142c000
# Engine answers the wall run helpers read, for the replay world (WallRunWorld over a recording).
hook wrx_tis 3673d70
  post regs
  callers 1413000-142c000
hook wrx_tip 3673d20
  post regs
  callers 1413000-142c000
hook wrx_statedt 29ba820
  post regs
  callers 1413000-142c000
hook wrx_pos 29ba760
  post regs
  post pos    rax 12
  callers 1413000-142c000
hook wrx_clock 34588b0
  post regs
  callers 1413000-142c000 3676890-36768fc 3676910-367698b
hook wrx_eclock 28a5340
  post regs
  callers 1413000-142c000 3676890-36768fc 3676910-367698b
# 0x28ce180(hchar, &handle, hash, ...): clip request by hash; 0x28cc150 plays it.
hook wrx_anim_req 28ce180
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_play 28cc150
  pre  regs
  callers 1413000-142c000
# 0x3256bd0(.., .., hash, out, max, ..) event times; 0x3257000(.., .., hash) range value.
hook wrx_events 3256bd0
  pre  regs
  post regs
  post ev     @r9 16
  callers 1413000-142c000
hook fn_3257000 3257000
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_volanim 145eaf0
  post regs
  callers 1413000-142c000
hook wrx_fwd 3967b0
  post fwd    @rdx+0x20 12
  callers 1413000-142c000
hook wrx_inentry 29e1050
  pre  regs
  pre  key    rdx 0x18
  post regs
  callers 1413000-142c000
hook wrx_analog 29df9b0
  pre  regs
  post regs
  callers 1413000-142c000
# StickWorldDirection(out, actor, &mag, &angle, ...): mag and angle are in/out.
hook wrx_stick 144e060
  pre  regs
  pre  mag    r8 4
  pre  ang    r9 4
  post out    @rcx 12
  post mag    @r8 4
  post ang    @r9 4
  callers 1413000-142c000
hook wrx_inquery 144da50
  post regs
  callers 1413000-142c000
# HeroCameraManager_GetCurrentMatrix (vf+0x80 of component 0xb21fd70) for the lane direction.
hook wrx_lanecam 1059030
  post m      @rdx 64
  callers 1413000-142c000
hook wrx_wallinfo f331d0
  pre  n      rdx 12
  pre  v      r8 12
  pre  d      r9 12
  callers 1413000-142c000
# Motion's message: 0x3093b20(keys, hash) -> index byte, 0x3505730(msg, index, value, size), send 0x3678bf0.
hook wrx_msgidx 3093b20
  pre  regs
  post idx    rax 1
  callers 1413000-142c000
hook wrx_msgset 3505730
  pre  regs
  pre  val    r8 12
  callers 1413000-142c000
hook wrx_send 3678bf0
  pre  regs
  callers 1413000-142c000
# OnEnter 0x14211e0 and its base 0x1414180: handle, ability lock, probe wall set, mover velocities, sound,
# camera, the assist selector.
hook fn_34d2e50 34d2e50
  pre  regs
  pre  ref    rcx 8
  post h      @rdx 4
  callers 1413000-142c000
hook wrx_lock 33cf040
  pre  regs
  callers 1413000-142c000
hook wrx_probeset f55f30
  pre  regs
  pre  p      rdx 12
  pre  n      r8 12
  pre  d      r9 12
  callers 1413000-142c000
hook wrx_f1ec40 f1ec40
  pre  regs
  callers 1413000-142c000
hook wrx_mgrvel 10ba910
  pre  regs
  post v      @rcx+0xd24 12
  callers 1413000-142c000
hook wrx_assist_9b0 11389b0
  post regs
  callers 1413000-142c000
hook wrx_movervel 350f0e0
  pre  regs
  post v      @rdx 12
  callers 1413000-142c000
hook wrx_sndh 29ba730
  post regs
  post h      rax 4
  callers 1413000-142c000
hook fn_2a3eea0 2a3eea0
  pre  regs
  callers 1413000-142c000
hook wrx_cam_e290 105e290
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_cam_0790 1060790
  pre  regs
  pre  v      rdx 12
  callers 1413000-142c000
# CheckTransitions 0x1422150: the HeroTransitionManager slots it tries ([rcx+0x110] vtable 0x542ebe0; stack
# arguments from rsp+0x28 at entry), the driver's lane jumps, 0x1427930, the jump button, the probe collection,
# the idle request's entity-space setters and the requests.
hook wrx_tm_swim 112ede0
  pre  regs
  pre  a      r9 0x1b
  post regs
  callers 1422150-1422f5a
hook wrx_tm_wrjump 1129240
  pre  regs
  pre  tmf    rcx+0x700 0x420
  pre  win    [[rcx+0x658]+0x250]+0x128 4
  pre  n      rdx 12
  pre  vd     r8 12
  post regs
  post rec    [[@rcx+0x658]+0x290]+0x1b74 0x34
  post a44    @rcx+0xa44 4
  callers 1422150-1422f5a
hook wrx_tm_leap 1128640
  pre  regs
  post regs
  callers 1422150-1422f5a
hook wrx_tm_launch 111cb10
  pre  regs
  post regs
  callers 1422150-1422f5a
hook wrx_tm_vent 111c640
  pre  regs
  pre  v      r8 12
  post regs
  callers 1422150-1422f5a
hook wrx_tm_jump 1111680
  pre  regs
  pre  stk    rsp+0x28 1
  post regs
  callers 1422150-1422f5a
hook wrx_tm_vault 112a780
  pre  regs
  pre  stk    rsp+0x28 8
  post regs
  callers 1422150-1422f5a
hook wrx_tm_sling 1128820
  pre  regs
  pre  v      r8 12
  pre  stk    rsp+0x28 1
  post regs
  callers 1422150-1422f5a
hook wrx_tm_run 1103340
  pre  regs
  pre  stk    rsp+0x28 0x40
  post regs
  callers 1422150-1422f5a
hook wrx_tm_idle 1103080
  pre  regs
  pre  stk    rsp+0x28 0x50
  post regs
  callers 1422150-1422f5a
hook wrx_tm_7a0 11319b0
  pre  regs
  pre  v      r8 12
  post regs
  callers 1422150-1422f5a
hook wrx_tm_top 11295d0
  pre  regs
  pre  stk    rsp+0x28 1
  post regs
  callers 1422150-1422f5a
hook wrx_tm_toledge 1129840
  pre  regs
  post regs
  callers 1422150-1422f5a
hook wrx_tm_animwr 112b2b0
  pre  regs
  pre  stk    rsp+0x28 0x10
  post regs
  callers 1422150-1422f5a
hook wrx_tm_fall 112b5c0
  pre  regs
  post regs
  callers 1422150-1422f5a
hook wrx_tm_tunnel 111fcb0
  pre  regs
  post regs
  callers 1422150-1422f5a
hook wrx_tm_yank 110c770
  pre  regs
  post regs
  callers 1422150-1422f5a
hook wrx_tm_wrmove 1128a70
  pre  regs
  pre  n      rdx 12
  pre  v      r8 12
  pre  tm     rcx+0x710 0x70
  pre  last   rcx+0xab4 0x14
  pre  g_now  img+0xc10e6e0 8
  post regs
  post last   @rcx+0xab4 0x14
  callers 1422150-1422f5a
hook wrx_lanejump 1414990
  pre  regs
  post regs
  callers 1422150-1422f5a
hook wrx_lanedodge 1414cb0
  pre  regs
  post regs
  callers 1422150-1422f5a
hook wrx_ledgechk 1427930
  pre  regs
  post regs
  callers 1422150-1422f5a
hook wrx_jbutton 1138710
  pre  regs
  post regs
  callers 1422150-1422f5a
hook wrx_jconsume 11396c0
  pre  regs
  post regs
  callers 1422150-1422f5a
hook wrx_idle_set 14140a0
  pre  regs
  pre  p      rdx 12
  pre  n      r8 12
  post regs
  callers 1422150-1422f5a 1127070-1128633
hook wrx_idle_dir 1417eb0
  pre  regs
  pre  v      rdx 12
  post regs
  callers 1422150-1422f5a
hook wrx_1148a40 1148a40
  pre  regs
  post regs
  callers 1422150-1422f5a
hook wrx_collect f4fd90
  pre  regs
  post w      @rcx+0x11b0 0x94
  callers 1413000-142c000
hook hero_request_transition 119fac0
  pre  regs
  pre  data  r8 0x100
  post regs
# Batch 0x1423230(drivers, count, dt): the first driver around it, the clock and the refresh period; the
# refresh message header 0x3678d40 (with the time since the last message it sets) and its send 0x3678e20.
hook wr_batch 1423230
  pre  regs
  pre  drvp   rcx 8
  pre  this   [rcx] 0x478
  pre  g_now  img+0xc10e6e0 8
  pre  period img+0x99e8388 4
  post this   [@rcx] 0x478
hook wrx_refresh_hdr 3678d40
  pre  regs
  callers 1423230-14233be
hook wrx_msgset_hdr 3505730
  pre  regs
  pre  val    r8 4
  callers 3678d40-3678de0
hook wrx_refresh_send 3678e20
  pre  regs
  post t108   @rcx+0x108 4
  callers 1423230-14233be
# TransitionWallRun 0x1127070 (HTM slot +0x5c8, rcx = tm, edx = flags, r8 = direction override or null,
# r9 = anim, [rsp+0x28] = min speed): the HTM fields +0x700..+0xb20, the .data thresholds 0x99c181c/0x99c1820,
# and the callee answers (callers 1127070-1128633). 0x145e650/0x145e600, 0x33ddbe0, 0x14140a0 and the lane
# 0x1423c00 are the wrx_ / wr_lane hooks above; the requests are SSM_RequestState (data r8).
hook TM_TransitionWallRun 1127070
  pre  regs
  pre  stk    rsp 0x30
  pre  tmf    rcx+0x700 0x420
  pre  ovr    r8 12
  pre  g181c  img+0x99c181c 8
  pre  g708   img+0xc10e708 4
  pre  e38    [rcx+0x50]+0xe38 1
  pre  m6e0   [[rcx+0x658]+0xf8]+0x6e0 4
  pre  cmarkup [rcx+0x658]+0x2f8 8
  post regs
  post a40    @rcx+0xa40 4
hook tw_cfg_e0 107e1e0
  post regs
  post cfg    rax+0x30 0x50
  callers 1127070-1128633
hook tw_cfg_f0 107e1f0
  post regs
  post cfg    rax+0x30 0x50
  callers 1127070-1128633
hook tw_cfg_200 107e200
  post regs
  post cfg    rax+0x30 0x50
  callers 1127070-1128633
hook tw_f31010 f31010
  post regs
  callers 1127070-1128633
# 0xf60490(hunter, &point, &normal, &handle, &dir, &vel, range, b17): stack args at rsp+0x28.
hook tw_attach f60490
  pre  regs
  pre  stk    rsp 0x48
  pre  dir    [rsp+0x28] 12
  pre  vel    [rsp+0x30] 12
  post regs
  post p      @rdx 12
  post n      @r8 12
  post h      @r9 4
  callers 1127070-1128633
hook tw_hvel f5f170
  pre  regs
  pre  v      rdx 12
  post v      @rdx 12
  callers 1127070-1128633
hook tw_hdir f5f140
  pre  regs
  pre  d      rdx 12
  post d      @rdx 12
  callers 1127070-1128633
hook tw_xf 3967b0
  post regs
  post m      rax 0x30
  callers 1127070-1128633
hook tw_rec f58b20
  pre  regs
  post regs
  post rec    rax+0x194 0x94
  callers 1127070-1128633
hook tw_validate 113e080
  pre  regs
  pre  p      rdx 12
  pre  n      r8 12
  pre  v      r9 12
  post regs
  callers 1127070-1128633
hook tw_crawl_up 140cf70
  pre  regs
  pre  u      rdx 12
  callers 1127070-1128633
hook tw_move_up 14206e0
  pre  regs
  pre  u      rdx 12
  callers 1127070-1128633
hook tw_consume 1056b90
  pre  regs
  callers 1127070-1128633
hook SSM_RequestState 3676d30
  pre  regs
  pre  data   r8 0x100
  post regs
# TransitionJump 0x1111680 (HTM vf88, every caller) and its engine calls, for wallrun_replay.
hook TM_WallJump 1111680
  pre  regs
  pre  stk    rsp 0x30
  pre  vd     rdx 12
  pre  nrm    r8 12
  pre  tmf    rcx+0x700 0x100
  pre  tid    img+0xb245f0c 4
  post regs
  post e38    [@rcx+0x50]+0xe38 1
  post b48    @rcx+0xb48 8
hook wj_pressed 1056720
  pre  regs
  post regs
  callers 1111680-1111fd9 1129240-11295c8
hook wj_cfg 107d020
  post regs
  post cfg    rax 0x110
  callers 1111680-1111fd9
hook wj_movervel 350f0e0
  pre  regs
  post v      @rdx 12
  callers 1111680-1111fd9
hook wj_grav f2fcf0
  post regs
  callers 1111680-1111fd9
hook wj_tis 3673d70
  post regs
  callers 1111680-1111fd9
hook wj_plat f3b8b0
  pre  regs
  pre  hd     rdx 12
  pre  hs     r8 4
  post regs
  post hs     @r8 4
  post carry  @r9 12
  callers 1111680-1111fd9
hook wj_consume 1056b90
  pre  regs
  callers 1111680-1111fd9
# Receiver of Motion's message, HeroStateWallRunMove vf15 0x141fd10: the state around it and its animation part
# 0x1420730, the component it writes, the volume test and the move.
hook wr_recv 141fd10
  pre  regs
  pre  this   rcx 0x1f0
  post this   @rcx 0x1f0
hook wr_ranim 1420730
  pre  this   rcx 0x1f0
  post this   @rcx 0x1f0
  callers 141fd10-1420180
hook wrx_c590 28a42c0
  pre  regs
  post regs
  post f48    rax+0x48 4
  callers 141fd10-1420180
hook wrx_volfaces 145e5e0
  post regs
  callers 141fd10-1420180
hook wr_move 35145b0
  pre  regs
  pre  disp   rdx 12
  pre  facing r8 12
  post mover  @rcx 0x460
  callers 141fd10-1420180

# TransitionWallRunJump 0x1129240 callees (callers 1129240-11295c8): the jump button, the top crest
# (HTM +0x608), the entity key, the HeroStateWallRunJump request (ctor 0x141a320, setters 0x14140a0 / 0x141a690,
# SSM vf+0x50) and the ledge reference.
hook wrjx_crest 1129d30
  pre  regs
  pre  ref    rdx 0x40
  post regs
  callers 1129240-11295c8
hook wrjx_ledge fa5300
  pre  regs
  callers 1129240-11295c8
hook wrjx_setpn 14140a0
  pre  regs
  pre  p      rdx 12
  pre  n      r8 12
  callers 1129240-11295c8
hook wrjx_setvel 141a690
  pre  v      rdx 12
  callers 1129240-11295c8
hook wrjx_req 3676d30
  pre  regs
  pre  data   r8 0x60
  post regs
  callers 1129240-11295c8

# HeroStateWallRunJumpLocal (driver, 0x218 bytes, vtable 0x546c7f8): OnEnter 0x141afb0, vf19 0x141b5f0, motion
# 0x141ba30 (from the batch 0x141b790, which sends displacement, facing and gravity to the processor),
# CheckTransitions 0x141b0d0 (0x141bf00, the wall run re-entry vf22 0x1414610, Fall HTM +0xb0), OnExit 0x141b5a0.
hook wrj_l_enter 141afb0
  pre  regs
  pre  this   rcx 0x218
  pre  req    rdx 0x60
  pre  xform  [[rcx+0x10]] 64
  pre  cam    [[rcx+0x128]+0x108]+0x130 0x20
  post this   @rcx 0x218
  post cam    [[@rcx+0x128]+0x108]+0x130 0x20
hook wrj_l_vf19 141b5f0
  pre  this   rcx 0x218
  post this   @rcx 0x218
hook wrj_l_motion 141ba30
  pre  regs
  pre  this   rcx 0x218
  post this   @rcx 0x218
  post out    @rdx 12
hook wrjx_m_proc 3674340
  post regs
  post p      rax+0x3d0 0x60
  callers 141ba30-141be51
hook wrjx_m_pos 29ba760
  post pos    rax 12
  callers 141ba30-141be51 141bf00-141c04a
hook wrj_l_batch 141b790
  pre  regs
hook wrj_l_ct 141b0d0
  pre  regs
  pre  this   rcx 0x218
  pre  W      [[rcx+0x128]+0x290]+0x11a0 0xa4
  pre  xform  [[rcx+0x10]] 64
  pre  tmb04  [rcx+0x110]+0xb04 0x10
  post regs
  post this   @rcx 0x218
hook wrjx_ct_scale 2c82a80
  post regs
  callers 141b0d0-141b59f
hook wrjx_ct_phase 3673dc0
  pre  regs
  post regs
  callers 141b0d0-141b59f
hook wrjx_ct_fall 1103dc0
  pre  regs
  pre  a      rdx 8
  post regs
  callers 141b0d0-141b59f
hook wrjx_ct_rewr 1414610
  pre  regs
  pre  p      rdx 12
  pre  n      r8 12
  pre  stk    rsp 0x38
  pre  opts   [rsp+0x30] 0x2c
  post regs
  callers 141b0d0-141b59f
hook wrjx_rw_set 14140a0
  pre  regs
  pre  p      rdx 12
  pre  n      r8 12
  callers 1414610-141498f
hook wrjx_rw_up 14206e0
  pre  v      rdx 12
  callers 1414610-141498f
hook wrjx_rw_req 119fac0
  pre  regs
  pre  data   r8 0x78
  post regs
  callers 1414610-141498f
hook wrj_l_exit 141b5a0
  pre  this   rcx 0x218
  pre  cam    [[rcx+0x128]+0x108]+0x130 0x20
  post this   @rcx 0x218
  post cam    [[@rcx+0x128]+0x108]+0x130 0x20

# HeroStateWallRunJump (processor, 0x480 bytes, vtable 0x546c6f0): OnEnter 0x1419aa0, the receiver vf15
# 0x1419ce0 (MoverStandard_Move, then the velocity and its local copy), vf20 0x1419f70, phase A 0x141a8b0
# (landing prediction 0x1455380, anim 0x141a6e0, effects).
hook wrj_p_enter 1419aa0
  pre  regs
  pre  this   rcx 0x480
  pre  req    rdx 0x60
  post this   @rcx 0x480
hook wrj_p_recv 1419ce0
  pre  regs
  pre  this   rcx 0x480
  post this   @rcx 0x480
hook wrjx_p_move 35145b0
  pre  regs
  pre  disp   rdx 12
  pre  facing r8 12
  callers 1419ce0-1419f0a
hook wrjx_p_dt 29ba820
  post regs
  callers 1419ce0-1419f0a
hook wrj_p_vf20 1419f70
  pre  this   rcx 0x480
  post this   @rcx 0x480
hook wrj_p_a 141a8b0
  pre  regs
  pre  this   rcx 0x480
  post this   @rcx 0x480

# HeroStateWallRunToLedge (docs/re/wallrun.md): every state function with its object and each engine call's
# arguments and results, for a replay of the port and the host snapshot. Processor 0x1d8 bytes (cache +0xf0), driver 0x240 bytes (tm +0x110, cache
# +0x128). Function ranges: transition 1129840-112990f, processor OnEnter 1431470-1431704 (base 1413870-14138ce,
# vf20 1413920-1413ab9), pose 1431b00-1431c53, ledge frame 1431c60-1431fcf, driver OnEnter 14325b0-14327f9 (base
# 1414180-1414279, vf19 14142d0-1414469, vf20 1414470-1414566, feet 14155f0-1415695), CheckTransitions
# 1432800-1432a2f, driver OnExit 1432a30-1432a75 (base 1414280-14142d0), event 1432ed0-143321a, update
# 1432ac0-1432db4 with its rays 1433220-143394e.
hook wrtl_tr 1129840
  pre  regs
  pre  n      rdx 12
  pre  v      r8 12
  post regs
hook wrtlx_tr_rec f509a0
  post rec    rax 0x34
  callers 1129840-112990f
hook wrtlx_tr_href 34d2ea0
  post out    @rcx 8
  callers 1129840-112990f
hook wrtlx_tr_req 3676d30
  pre  regs
  pre  data   r8 0x58
  post regs
  callers 1129840-112990f

# The ledge frame and the pose (this = processor).
hook wrtl_frame 1431c60
  pre  this   rcx 0x1d8
  pre  xform  [[rcx+0x10]] 0x60
  post out    @rdx 64
hook wrtlx_f_ent 28a8970
  pre  h      rcx 4
  post regs
  post R      [rax] 0xc0
  post pts    [[rax]+0x80] 0x600
  post spl    [[rax]+0x90] 0x30
  post coef   [[[rax]+0x90]] 0x1800
  post seg    [[[rax]+0x90]+0x10] 0x400
  callers 1431c60-1431fcf
hook wrtl_pose 1431b00
  pre  regs
  pre  this   rcx 0x1d8
  post out    @rdx 64
hook wrtlx_groot 28cbd60
  pre  regs
  post out    @rdx 0x20
  callers 1431b00-1431c53

# Processor OnEnter / OnExit.
hook wrtl_p_enter 1431470
  pre  regs
  pre  this   rcx 0x1d8
  pre  req    rdx 0x58
  pre  xform  [[rcx+0x10]] 0x60
  pre  m154   [[rcx+0xf0]+0xf8]+0x154 4
  post this   @rcx 0x1d8
  post m154   [[@rcx+0xf0]+0xf8]+0x154 4
hook wrtlx_resolve 34d2e50
  pre  ref    rcx 8
  post h      rax 4
  callers 1431470-1431704 1413870-14138ce 14325b0-14327f9 1414180-1414279
hook wrtlx_ent 28a8970
  pre  h      rcx 4
  post regs
  post xf     [rax] 0x7c
  callers 1129840-112990f 1413920-1413ab9 14142d0-1414469
hook wrtlx_attach 119f190
  pre  regs
  callers 1413870-14138ce
hook wrtlx_animreq 28c7080
  pre  regs
  callers 1431470-1431704
hook wrtlx_winfo f331d0
  pre  regs
  pre  n      rdx 12
  pre  v      r8 12
  callers 1431470-1431704
hook wrtlx_clip 28b6720
  post regs
  callers 1431470-1431704
hook wrtlx_range 3257000
  pre  regs
  post regs
  callers 1431470-1431704
hook wrtlx_bone 28da300
  pre  regs
  pre  stk    rsp 0x38
  post out    @rdx 64
  callers 1431470-1431704
hook wrtlx_root 28cbdd0
  pre  regs
  pre  stk    rsp 0x30
  post out    @r8 0x20
  callers 1431470-1431704
hook wrtlx_pos 29ba760
  post pos    rax 12
  callers 1431470-1431704 1432800-1432a2f
hook wrtlx_rate 28ce590
  pre  regs
  callers 1431470-1431704
hook wrtl_p_exit 1431710
  pre  this   rcx 0x1d8
  pre  a8     [rcx+0xf0]+0xa8 8
  pre  m154   [[rcx+0xf0]+0xf8]+0x154 4
  post this   @rcx 0x1d8
  post m154   [[@rcx+0xf0]+0xf8]+0x154 4

# Driver OnEnter (base 0x1414180 with vf20 0x1414470 and vf19 0x14142d0, then the feet 0x14155f0).
hook wrtl_d_enter 14325b0
  pre  regs
  pre  this   rcx 0x240
  pre  req    rdx 0x58
  pre  xform  [[rcx+0x10]] 0x60
  pre  cptrs  [rcx+0x128]+0x50 0x2a0
  pre  inobj  [[rcx+0x128]+0xa0]+0x50 8
  pre  cam    [[rcx+0x128]+0x108]+0x80 0x60
  post this   @rcx 0x240
  post cam    [[@rcx+0x128]+0x108]+0x80 0x60
hook wrtlx_tis 3673d70
  post regs
  callers 1414470-1414566
hook wrtlx_inentry 29e1050
  post regs
  callers 1414470-1414566
hook wrtlx_analog 29df9b0
  post regs
  callers 1414470-1414566
hook wrtlx_stick 144e060
  pre  regs
  pre  mag    r8 4
  post out    @rcx 12
  post mag    @r8 4
  callers 1414470-1414566
hook wrtlx_lock 33cf040
  pre  regs
  callers 1414180-1414279
hook wrtlx_probeset f55f30
  pre  regs
  pre  p      rdx 12
  pre  n      r8 12
  pre  d      r9 12
  callers 1414180-1414279
hook wrtlx_campt 1059a40
  post m      rax 0x40
  callers 14325b0-14327f9
hook wrtlx_clear 1414020
  post regs
  callers 14155f0-1415695
hook wrtlx_feet_a 350d190
  pre  regs
  pre  v      rdx 12
  callers 14155f0-1415695
hook wrtlx_feet_b 350d2f0
  pre  regs
  pre  v      rdx 12
  callers 14155f0-1415695
hook wrtlx_feet_c 350d030
  pre  regs
  pre  v      rdx 12
  callers 14155f0-1415695
hook wrtlx_events 29b9ef0
  pre  regs
  pre  desc   rdx 0x30
  callers 14325b0-14327f9

# Driver CheckTransitions, OnExit, the event 0x1432ed0 (from the callback 0x1432ec0) and the update.
hook wrtl_ct 1432800
  pre  regs
  pre  this   rcx 0x240
  pre  graph  [[rcx+0x128]+0x50]+0xa0 16
  post regs
  post this   @rcx 0x240
hook wrtlx_remote 119f3f0
  post proc   rax 0x1d8
  callers 1432800-1432a2f
hook wrtlx_atime 28cc750
  pre  regs
  post regs
  callers 1432800-1432a2f 1432ed0-143321a
hook wrtlx_vault 112a780
  pre  regs
  pre  p      rdx 12
  pre  d      r8 12
  pre  h      r9 4
  pre  up     [rsp+0x28] 12
  post regs
  callers 1432800-1432a2f
hook wrtlx_setpn 14140a0
  pre  regs
  pre  p      rdx 12
  pre  n      r8 12
  callers 1432800-1432a2f
hook wrtlx_aereq 119fac0
  pre  regs
  pre  data   r8 0x50
  post regs
  callers 1432800-1432a2f
hook wrtlx_jumpover 1129910
  pre  regs
  pre  stk    rsp 0x38
  post regs
  callers 1432800-1432a2f
hook wrtlx_fall 1103dc0
  pre  regs
  pre  a      rdx 12
  post regs
  callers 1432800-1432a2f
hook wrtl_d_exit 1432a30
  pre  regs
  pre  this   rcx 0x240
  pre  cam    [[rcx+0x128]+0x108]+0x13c 12
  pre  mgr    [rcx+0x128]+0xf0 8
  post this   @rcx 0x240
  post cam    [[@rcx+0x128]+0x108]+0x13c 12
hook wrtlx_bexit 119f330
  pre  regs
  callers 1414280-14142d0
hook wrtl_ev 1432ed0
  pre  regs
  pre  this   rcx 0x240
  pre  xform  [[rcx+0x10]] 0x60
  post this   @rcx 0x240
  post cam    [[@rcx+0x128]+0x108]+0x13c 0x10
hook wrtlx_alen 28cc330
  post regs
  callers 1432ed0-143321a
hook wrtlx_comp 29bd860
  post regs
  post proc   rax 0x1d8
  callers 1431c60-1431fcf 1432ed0-143321a 1432ac0-1432db4 1433220-143394e
hook wrtlx_comp2 29bea20
  post regs
  post proc   rax 0x1d8
  callers 1431c60-1431fcf 1432ed0-143321a 1432ac0-1432db4 1433220-143394e
hook wrtlx_camhint 1061090
  pre  regs
  pre  t      r8 12
  callers 1432ed0-143321a
hook wrtl_upd 1432ac0
  pre  regs
  pre  d      [rcx] 0x240
  pre  hunter [[rcx]+0x128]+0x270 8
  post d      [@rcx] 0x240
hook wrtlx_event 3256ed0
  pre  regs
  post regs
  callers 1432ac0-1432db4
hook wrtlx_query f9ede0
  pre  q      r8 0xa4
  post regs
  post hit    @r9 0x28
  post ent    [@r9] 0x10
  callers 1432ac0-1432db4
hook wrtlx_cres 2beea10
  pre  h      rcx 4
  post regs
  callers 1433220-143394e
hook wrtlx_cflags 2bf1880
  post regs
  callers 1433220-143394e
hook wrtlx_cpos 2bf1a40
  post p      rax 12
  callers 1433220-143394e
hook wrtlx_cnormal 2bf1960
  post n      rax 12
  callers 1433220-143394e
hook wrtlx_cent 2bf17e0
  post id     rax 4
  callers 1433220-143394e
hook wrtlx_ray 2c006d0
  pre  regs
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  post h      rax 4
  callers 1433220-143394e

# HeroStateWallRunLeap (docs/re/wallrun.md): the transition, the processor's functions with the processor
# (0x2f0 bytes, cache +0xf0) and the driver's, and each engine call's arguments and results, for
# wallrun_leap_replay. Ranges: transition 1128640-1128815, leap code 1343e90-13465f5 (OnEnter 1343e90, OnExit
# 1344460, batch A 1344560, batch B 13445d0, clips 1344a30, landing 1344d10, frames 1344d50, motion 1345ae0,
# phases 1345860, hands 13460a0, request setters 1345710 / 1345770, driver CheckTransitions 1346430, driver
# batch 1346520).
hook lp_tr 1128640
  pre  regs
  pre  tm     rcx+0x760 0x80
  pre  e38    [rcx+0x50]+0xe38 1
  pre  hero   [[rcx+0x658]+0x100]+0x88 4
  post regs
hook lpx_pressed 1056720
  pre  regs
  post regs
  callers 1128640-1128815
hook lpx_consume 1056b90
  pre  regs
  callers 1128640-1128815
hook lpx_normal f30780
  post out    @rcx 12
  callers 1128640-1128815
hook lpx_target f50c70
  post regs
  post pt     @rdx 12
  post n      @r8 12
  post h      @r9 4
  callers 1128640-1128815
hook lpx_contact f508b0
  post regs
  post k      rax+0x30 2
  callers 1128640-1128815
hook lpx_ent 28a8970
  pre  h      rcx 4
  post regs
  post slot   rax+8 8
  callers 1128640-1128815 1343e90-13465f5
hook lpx_ref 34d2ea0
  post out    @rcx 8
  callers 1345710-1345805
hook lpx_dir 3535ac0
  pre  v      rdx 12
  post out    @rcx 12
  callers 1345710-1345805
hook lpx_point 35361d0
  pre  p      rdx 12
  post out    @rcx 12
  callers 1345710-1345805
hook lpx_req 3676d30
  pre  regs
  pre  data   r8 0x58
  post regs
  callers 1128640-1128815

# Processor.
hook lp_enter 1343e90
  pre  regs
  pre  this   rcx 0x2f0
  pre  req    rdx 0x58
  post this   @rcx 0x2f0
  post probe  [[@rcx+0xf0]+0x290]+0x88 1
hook lp_exit 1344460
  pre  this   rcx 0x2f0
  pre  ik     [rcx+0xf0]+0x2e8 8
  post this   @rcx 0x2f0
  post probe  [[@rcx+0xf0]+0x290]+0x88 1
hook lp_motion 1345ae0
  pre  regs
  pre  this   rcx 0x2f0
  pre  graph  [[rcx+0xf0]+0x50]+0xa0 0x10
  pre  ik     [rcx+0xf0]+0x2e8 8
  pre  mgr    [rcx+0xf0]+0xf0 8
  post this   @rcx 0x2f0
hook lp_frames 1344d50
  pre  this   rcx 0x2f0
  post this   @rcx 0x2f0
  callers 13445d0-1344650
hook lp_world 13452c0
  post this   @rcx 0x2f0
  callers 13445d0-1344650
hook lpx_resolve 34d2e50
  pre  ref    rcx 8
  post h      @rdx 4
  callers 1343e90-13465f5
hook lpx_pos 29ba760
  post pos    rax 12
  callers 1343e90-13465f5
hook lpx_mat 3967b0
  pre  regs
  post m      @rdx 64
  callers 1343e90-13465f5
hook lpx_attach 119f190
  pre  regs
  callers 1343e90-13465f5
hook lpx_fset 119e1c0
  pre  regs
  callers 1343e90-13465f5
hook lpx_fclear 119e210
  pre  regs
  callers 1343e90-13465f5
hook lpx_detach 119e140
  pre  regs
  callers 1343e90-13465f5
hook lpx_animreq 28c7080
  pre  regs
  callers 1343e90-13465f5
hook lpx_rate 28ce590
  pre  regs
  callers 1343e90-13465f5
hook lpx_cprobe 28ce180
  pre  regs
  post id     @rdx 4
  callers 1343e90-13465f5
hook lpx_clip 28b6720
  pre  regs
  post regs
  post len    rax+0x400 4
  callers 1343e90-13465f5
hook lpx_crel 28cc150
  pre  regs
  callers 1343e90-13465f5
hook lpx_wing 3256dd0
  pre  regs
  post regs
  post e      rax 0x10
  callers 1343e90-13465f5
hook lpx_hand 30a38f0
  post hand   @rcx+0x138 4
  callers 1343e90-13465f5
hook lpx_range 3257000
  pre  regs
  post regs
  callers 1343e90-13465f5
hook lpx_mvel 350f0e0
  pre  regs
  post v      @rdx 12
  callers 1343e90-13465f5
hook lpx_sound 2a3eea0
  pre  regs
  callers 1343e90-13465f5
hook lpx_bexit 3674a80
  pre  regs
  callers 1343e90-13465f5
hook lpx_rumble 1346690
  pre  regs
  callers 1343e90-13465f5
hook lpx_move 35145b0
  pre  regs
  pre  d      rdx 12
  pre  f      r8 12
  callers 1343e90-13465f5
hook lpx_feet_a 350d190
  pre  v      rdx 12
  callers 1343e90-13465f5
hook lpx_feet_b 350d2f0
  pre  v      rdx 12
  callers 1343e90-13465f5
hook lpx_feet_c 350d030
  pre  v      rdx 12
  callers 1343e90-13465f5
hook lpx_tip 3673d20
  post regs
  callers 1343e90-13465f5
hook lpx_reach 1414080
  post regs
  callers 1343e90-13465f5
hook lpx_ikacq aac7a0
  pre  regs
  post regs
  post id     @rdx 4
  callers 1343e90-13465f5
hook lpx_iktgt ab5290
  pre  regs
  pre  p      r9 12
  callers 1343e90-13465f5
hook lpx_ikrel ab25e0
  pre  id     rdx 4
  post id     @rdx 4
  callers 1343e90-13465f5
hook lpx_fps 2c82a80
  post regs
  callers 1343e90-13465f5

# Driver: CheckTransitions (the processor from 0x119f3f0) with its exits, and the batch's wall info.
hook lp_ct 1346430
  pre  regs
  post regs
hook lpx_proc 119f3f0
  post p      rax 0x2f0
  callers 1346430-1346520
hook lpx_wallrun 1127070
  pre  regs
  post regs
  callers 1346430-1346520
hook lpx_fall 1103dc0
  pre  regs
  pre  v      rdx 12
  post regs
  callers 1346430-1346520
hook lpx_winfo f331d0
  pre  regs
  pre  n      rdx 12
  pre  v      r8 12
  callers 1346520-13465f5

# HeroStateWallRunCornerHook (docs/re/wallrun.md): the processor (0x170 bytes, vtable 0x546c018) and driver (0x158
# bytes, vtable 0x546c0e0) with each function's state before and after, and the engine calls' arguments and results,
# for wallrun_cornerhook_replay. All their code is in 14158e0-1416b40 (OnEnter 14158e0, OnExit 1415b40, motion
# 14160a0, driver OnEnter 1416550, CheckTransitions 14165b0, OnExit 14167f0, camera batch 1416860).
hook ch_enter 14158e0
  pre  this   rcx 0x170
  pre  req    rdx 0x58
  pre  mat    [[rcx+0x10]] 0x40
  post this   @rcx 0x170
hook ch_exit 1415b40
  pre  this   rcx 0x170
  pre  lines  [rcx+0xf0]+0x2e8 8
  post this   @rcx 0x170
hook ch_motion 14160a0
  pre  regs
  pre  this   rcx 0x170
  pre  c80    [rcx+0xf0]+0x80 8
  pre  lines  [rcx+0xf0]+0x2e8 8
  post this   @rcx 0x170
hook chl_enter 1416550
  pre  this   rcx 0x158
  pre  req    rdx 0x58
  post this   @rcx 0x158
hook chl_ct 14165b0
  pre  regs
  pre  this   rcx 0x158
  post regs
hook chl_exit 14167f0
  pre  this   rcx 0x158
hook chl_batch 1416860
  pre  regs
  pre  drv    [rcx] 0x158
  post regs
hook chx_time 3673d70
  post regs
  callers 14158e0-1416b40
hook chx_clip 28b6720
  post regs
  post len    rax+0x400 4
  callers 14158e0-1416b40
hook chx_range 3257000
  pre  regs
  post regs
  callers 14158e0-1416b40
hook chx_anim 28c7080
  pre  regs
  callers 14158e0-1416b40
hook chx_rate 28ce590
  pre  regs
  callers 14158e0-1416b40
hook chx_layer 28cc750
  post regs
  callers 14158e0-1416b40
hook chx_move 119e880
  pre  disp   rdx 12
  pre  face   r8 12
  callers 14158e0-1416b40
hook chx_lstart aac7a0
  pre  regs
  post id     @rdx 4
  callers 14158e0-1416b40
hook chx_ltarget ab51d0
  pre  regs
  pre  p      r8 12
  callers 14158e0-1416b40
hook chx_lrelease ab25e0
  pre  regs
  callers 14158e0-1416b40
hook chx_proc 119f3f0
  post p      rax 0x170
  callers 14158e0-1416b40
hook chx_wallrun 1127070
  pre  regs
  post regs
  callers 14158e0-1416b40
hook chx_cfg 107dd60
  post jump   rax+0x14c 8
  callers 14158e0-1416b40
hook chx_grav f2fcf0
  post regs
  callers 14158e0-1416b40
hook chx_jump 119fac0
  pre  regs
  pre  data   r8 0xb0
  post regs
  callers 14158e0-1416b40
hook chx_cammat 1059030
  post m      @rdx 0x40
  callers 14158e0-1416b40
hook chx_cam 105fce0
  pre  regs
  pre  hint   r9 0x44
  callers 14158e0-1416b40
hook chx_unsched 29ba130
  pre  regs
  callers 14158e0-1416b40

# HeroStateWallRunAnimToWallRun (docs/re/wallrun.md): TransitionAnimToWallRun with its request setters, the
# processor's functions with the processor (0x340 bytes, vtable 0x546bd68) and each engine call's arguments and
# results, for wallrun_animto_replay. Ranges: transition 112b2b0-112b5b3, setters 14140a0-1414135 /
# 142c670-142c69c / 142c6a0-142c72d / 1412bc0-1412c2b, processor 14125e0-1412fc0, its base
# HeroStateWallRunScaledAnimToPoint 142aa10-142ce30 and the wall run base 1413870-1413ab9.
hook a2w_tr 112b2b0
  pre  regs
  pre  stk    rsp+0x28 8
  pre  pos    rcx+0x710 12
  pre  n      rdx 12
  pre  v      r8 12
  post regs
hook a2wx_hunt f50970
  post h      rax-0x48 0xa4
  callers 112b2b0-112b5b3
hook a2wx_tent 28a8970
  pre  h      rcx 4
  post regs
  callers 14140a0-1414135 142c6a0-142c72d
hook a2wx_tref 34d2ea0
  pre  regs
  post out    @rcx 8
  callers 14140a0-1414135 142c6a0-142c72d
hook a2wx_tpoint 35361d0
  pre  p      rdx 12
  post out    @rcx 12
  callers 14140a0-1414135
hook a2wx_tdir 3535ac0
  pre  v      rdx 12
  post out    @rcx 12
  callers 14140a0-1414135
hook a2wx_tpref 3535fd0
  pre  p      rdx 12
  pre  ref    r8 8
  post out    @rcx 12
  callers 142c6a0-142c72d
hook a2wx_tdref 3535910
  pre  v      rdx 12
  pre  ref    r8 8
  post out    @rcx 12
  callers 142c670-142c69c 142c6a0-142c72d 1412bc0-1412c2b
hook a2wx_req 3676d30
  pre  regs
  pre  data   r8 0x98
  post regs
  callers 112b2b0-112b5b3

# Processor: OnEnter, OnExit, the step and the rays of batch 1, the frames (batch 2 and OnEnter); with the actor
# transform, the mover flags, the graph's frame delta and the probe's wall.
hook a2w_enter 14125e0
  pre  regs
  pre  this   rcx 0x340
  pre  req    rdx 0x98
  pre  am     [[rcx+0x10]] 0x60
  pre  mover  [[rcx+0xf0]+0xf8]+0x154 4
  post this   @rcx 0x340
  post mover  [[@rcx+0xf0]+0xf8]+0x154 4
hook a2w_exit 1412750
  pre  this   rcx 0x340
  pre  ik     [rcx+0xf0]+0x2e8 8
  pre  mover  [rcx+0xf0]+0xf8 8
  post this   @rcx 0x340
hook a2w_step 142c730
  pre  regs
  pre  this   rcx 0x340
  pre  am     [[rcx+0x10]] 0x60
  pre  mover  [[rcx+0xf0]+0xf8]+0x154 4
  pre  delta  [[rcx+0xf0]+0x50]+0x54c 12
  pre  wall   [[rcx+0xf0]+0x290]+0x11b0 0x50
  post this   @rcx 0x340
  post mover  [[@rcx+0xf0]+0xf8]+0x154 4
hook a2w_rays 1412c50
  pre  this   rcx 0x340
  post this   @rcx 0x340
hook a2w_frames 14127b0
  pre  this   rcx 0x340
  post this   @rcx 0x340
hook a2wx_resolve 34d2e50
  pre  ref    rcx 8
  post h      @rdx 4
  callers 1413870-14138ce
hook a2wx_ent 28a8970
  pre  h      rcx 4
  post regs
  post xf     [rax] 0x7c
  callers 1413920-1413ab9
hook a2wx_rent 34d2d20
  pre  ref    rcx 8
  post regs
  post xf     [rax] 0x7c
  callers 142ad80-142af25
hook a2wx_attach 119f190
  pre  regs
  callers 1413870-14138ce
hook a2wx_fset 119e1c0
  pre  regs
  callers 142aa10-142ce30
hook a2wx_bexit 3674a80
  pre  regs
  callers 14138d0-1413920
hook a2wx_detach 119e140
  pre  regs
  callers 14138d0-1413920
hook a2wx_fclear 119e210
  pre  regs
  callers 142aa10-142ce30
hook a2wx_pos 29ba760
  post pos    rax 12
  callers 14125e0-1412fc0 142aa10-142ce30
hook a2wx_winfo f331d0
  pre  regs
  pre  n      rdx 12
  pre  v      r8 12
  callers 142aa10-142ce30
hook a2wx_animreq 28c7080
  pre  regs
  callers 142aa10-142ce30
hook a2wx_rate 28ce590
  pre  regs
  callers 142aa10-142ce30
hook a2wx_gvar 28cebc0
  pre  regs
  callers 142aa10-142ce30
hook a2wx_atime 28cc750
  post regs
  callers 142aa10-142ce30
hook a2wx_aspeed 28cc700
  post regs
  callers 142aa10-142ce30
hook a2wx_alen 28cc330
  post regs
  callers 142aa10-142ce30
hook a2wx_root 28cbd60
  pre  regs
  post out    @rdx 0x20
  callers 142aa10-142ce30
hook a2wx_face 28c8f30
  pre  regs
  pre  f      rdx 12
  pre  req    r8 0x1c
  post regs
  post f      @rdx 12
  callers 142aa10-142ce30
hook a2wx_cprobe 28ce180
  pre  regs
  post id     @rdx 4
  callers 142aa10-142ce30
hook a2wx_clip 28b6720
  pre  regs
  post regs
  post len    rax+0x400 4
  callers 142aa10-142ce30
hook a2wx_crel 28cc150
  pre  regs
  callers 142aa10-142ce30
hook a2wx_range 3257000
  pre  regs
  post regs
  callers 142aa10-142ce30
hook a2wx_ctr 28cbdd0
  pre  regs
  pre  t      rsp+0x28 4
  post out    @r8 0x20
  callers 142aa10-142ce30
hook a2wx_event 3256ed0
  pre  regs
  post regs
  callers 142aa10-142ce30
hook a2wx_bone 28da300
  pre  regs
  pre  stk    rsp+0x28 0x10
  post out    @rdx 64
  callers 142aa10-142ce30
hook a2wx_events 29b9ef0
  pre  regs
  pre  desc   rdx 0x30
  callers 142aa10-142ce30
hook a2wx_ikprep 10ebfb0
  pre  regs
  callers 142aa10-142ce30
hook a2wx_ikid 29bd7b0
  pre  id     rcx 4
  post regs
  callers 142aa10-142ce30
hook a2wx_ikacq aac7a0
  pre  regs
  post id     @rdx 4
  callers 142aa10-142ce30
hook a2wx_iktgt ab51d0
  pre  regs
  pre  p      r8 12
  callers 142aa10-142ce30
hook a2wx_ikrel ab25e0
  pre  id     rdx 4
  post id     @rdx 4
  callers 14125e0-1412fc0 142aa10-142ce30
hook a2wx_joint 2b15fe0
  pre  regs
  post m      rax 64
  callers 142aa10-142ce30
hook a2wx_rdone 2beead0
  pre  h      rcx 12
  post regs
  callers 14125e0-1412fc0
hook a2wx_cres 2beea10
  pre  h      rcx 4
  post regs
  callers 14125e0-1412fc0
hook a2wx_cpos 2bf1a40
  post p      rax 12
  callers 14125e0-1412fc0
hook a2wx_ray 2c006d0
  pre  regs
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  post h      rax 4
  callers 14125e0-1412fc0
hook a2wx_move 35145b0
  pre  regs
  pre  d      rdx 12
  pre  f      r8 12
  callers 142aa10-142ce30

# HeroStateWallRunIdle (docs/re/wallrun.md): the driver (0x248 bytes) and processor (0x190 bytes) with each
# function's state before and after, and the engine calls' arguments and results, for wallrun_idle_replay. The
# base functions (0x1414180, 0x1414280, 0x1414470, 0x14142d0, 0x1413870, 0x1413920) answer from the wrtlx_ hooks,
# the re-entry 0x1414610 from wrjx_rw_*. Ranges: driver OnEnter 1417f90-14182c3, CheckTransitions 14182d0-1418699,
# vf21 1414570-1414610, OnExit 14186a0-1418747, refresh batch 1418800-141896b, frame 1418f80-1419214, motion
# 1419350-14197bf, hover 1413e00-1414020; processor OnEnter 1417a10-1417be0, anim batch 1417c30-1417cff.
hook wri_enter 1417f90
  pre  regs
  pre  this   rcx 0x248
  pre  req    rdx 0x50
  pre  cptrs  [rcx+0x128]+0x50 0x2a0
  pre  inobj  [[rcx+0x128]+0xa0]+0x50 8
  pre  cam    [[rcx+0x128]+0x108]+0x80 0x60
  post this   @rcx 0x248
  post cam    [[@rcx+0x128]+0x108]+0x80 0x60
hook wrix_mgr 10ba910
  pre  regs
  post feet   @rcx+0xd24 12
  callers 1417f90-14182c3
hook wrix_desc 3505f00
  pre  name   rcx 32
  post regs
  callers 1417f90-14182c3
hook wrix_winfo f331d0
  pre  regs
  pre  n      rdx 12
  pre  v      r8 12
  callers 1417f90-14182c3 1418800-141896b 1419350-14197bf

hook wri_ct 14182d0
  pre  regs
  pre  this   rcx 0x248
  pre  tm7d0  [rcx+0x110]+0x7d0 4
  pre  tmdir  [rcx+0x110]+0xb04 16
  pre  wall   [[rcx+0x128]+0x290]+0x11b0 0x94
  post regs
  post this   @rcx 0x248
hook wrix_assist 1138980
  post regs
  callers 14182d0-1418699
hook wrix_jbtn 1138710
  post regs
  callers 14182d0-1418699
hook wrix_fallreact 112b5c0
  pre  regs
  pre  p      rdx 12
  pre  n      r8 12
  post regs
  callers 14182d0-1418699
hook wrix_jump 1111680
  pre  regs
  pre  v      rdx 12
  pre  n      r8 12
  pre  stk    rsp+0x28 1
  post regs
  callers 14182d0-1418699
hook wrix_7a0 11319b0
  pre  regs
  pre  v      r8 12
  post regs
  callers 14182d0-1418699
hook wrix_ledgept f509c0
  post regs
  post p      @rdx 12
  callers 1414570-1414610
hook wrix_crawl 1123280
  pre  regs
  pre  p      rdx 12
  pre  n      r8 12
  pre  v      [rsp+0x28] 12
  post regs
  callers 1414570-1414610
hook wrix_fall 1103dc0
  pre  regs
  pre  v      rdx 12
  post regs
  callers 14182d0-1418699
hook wrix_jconsume 11396c0
  pre  regs
  callers 14182d0-1418699
hook wrix_launch 111cb10
  pre  regs
  post regs
  callers 14182d0-1418699
hook wrix_yank 110c770
  post regs
  callers 14182d0-1418699
hook wrix_jpress 11389d0
  pre  regs
  post regs
  callers 14182d0-1418699

hook wri_exit 14186a0
  pre  regs
  pre  this   rcx 0x248
  pre  lock   [rcx+0x128]+0x60 8
  post regs
hook wrix_tlock 33cf040
  pre  regs
  callers 14186a0-1418747
hook wrix_sound 2a3eea0
  pre  regs
  callers 14186a0-1418747

# The motion (batch 0x1418790 calls it per driver) with the pull 0x14189e0 and the hover.
hook wri_motion 1419350
  pre  regs
  pre  this   rcx 0x248
  pre  am     [[rcx+0x10]] 0x40
  pre  cptrs  [rcx+0x128]+0x50 0x2a0
  pre  inobj  [[rcx+0x128]+0xa0]+0x50 8
  pre  mover  [[rcx+0x128]+0xf8]+0x400 0x60
  pre  wall   [[rcx+0x128]+0x290]+0x11b0 0x94
  post this   @rcx 0x248
hook wrix_tis 3673d70
  post regs
  callers 1419350-14197bf 1418800-141896b
hook wrix_comp 29bd860
  pre  regs
  post regs
  callers 1419350-14197bf 1413e00-1414020
hook wrix_comp2 29bea20
  pre  regs
  post regs
  callers 1419350-14197bf 1413e00-1414020
hook wrix_contacts 351f060
  post regs
  post n      @rdx 4
  callers 1419350-14197bf
hook wrix_pent 28a8970
  pre  h      rcx 4
  post regs
  callers 1419350-14197bf
hook wrix_pvel 352f760
  post v      @rdx 12
  callers 1419350-14197bf
hook wrix_clear 1414020
  post regs
  callers 1419350-14197bf
hook wrix_feet_a 350d190
  pre  regs
  pre  v      rdx 12
  callers 1419350-14197bf
hook wrix_feet_b 350d2f0
  pre  regs
  pre  v      rdx 12
  callers 1419350-14197bf
hook wrix_feet_c 350d030
  pre  regs
  pre  v      rdx 12
  callers 1419350-14197bf
hook wrix_cfg 107dd60
  post regs
  post b0     rax+0xb0 4
  callers 1413e00-1414020
hook wrix_mset 3505730
  pre  regs
  pre  v      r8 12
  callers 1419350-14197bf
hook wrix_send 3678bf0
  pre  regs
  callers 1419350-14197bf

hook wri_refresh 1418800
  pre  regs
  pre  drv    [rcx] 0x248
  pre  now    img+0xc10e6e0 8
  post regs
  post drv    [@rcx] 0x248
hook wrix_since 3678de0
  post regs
  callers 1418800-141896b
hook wrix_upd 3678d40
  pre  regs
  callers 1418800-141896b
hook wrix_usend 3678e20
  pre  regs
  callers 1418800-141896b

# Processor: OnEnter, the anim batch and the frame batch (vf20 0x1413920 through 0x1414140).
hook wrip_enter 1417a10
  pre  regs
  pre  this   rcx 0x190
  pre  req    rdx 0x50
  post this   @rcx 0x190
# No caller filter: processor OnEnter 0x1417a10 tail-jumps here, so the return address is in its caller.
hook wrix_panim 3673ad0
  pre  regs
hook wrip_anim 1417c30
  pre  regs
  pre  proc   [rcx] 0x190
  post regs
  post proc   [@rcx] 0x190
hook wrix_nearend 3673e50
  pre  regs
  post regs
  callers 1417c30-1417cff
hook wrip_frame 1417d00
  pre  regs
  pre  proc   [rcx] 0x190
  post regs
  post proc   [@rcx] 0x190

# HeroStateWallRunTopMount (docs/re/wallrun.md): the processor (0x1b8 bytes) and driver (0x150 bytes) with each
# function's state before and after, and the engine calls' arguments and results, for wallrun_topmount_replay.
# Ranges: processor OnEnter 1434970-1434c40, OnExit 1434c40-1434c78, the root on the basis 1435140-14352a7, motion
# 14352b0-14359f8; driver OnEnter 1435dd0-1435e93, CheckTransitions 1435ea0-1435ff3, OnExit 1436000-143602e.
hook wrtm_enter 1434970
  pre  regs
  pre  this   rcx 0x1b8
  pre  req    rdx 0x3c
  post this   @rcx 0x1b8
  post ledge  [@rcx+0x100] 0x44
hook wrtmx_lpenter 12182b0
  pre  regs
  post proc   @rcx 0x1b8
  callers 1434970-1434c40
hook wrtmx_clipfind 28ce180
  pre  regs
  callers 1434970-1434c40 1435dd0-1435e93
hook wrtmx_clip 28b6720
  post regs
  post len    rax+0x400 4
  callers 1434970-1434c40 1435dd0-1435e93
hook wrtmx_clipdone 28cc150
  pre  regs
  callers 1434970-1434c40 1435dd0-1435e93
hook wrtmx_range 3257000
  pre  regs
  post regs
  callers 1434970-1434c40 1435dd0-1435e93
hook wrtmx_bone 28da300
  pre  regs
  pre  stk    rsp 0x38
  post out    @rdx 64
  callers 1434970-1434c40
hook wrtmx_greset 28cb150
  pre  regs
  callers 1434970-1434c40
hook wrtmx_gtag 28ce990
  pre  regs
  callers 1434970-1434c40
hook wrtmx_animreq 28c7080
  pre  regs
  callers 1434970-1434c40

hook wrtm_exit 1434c40
  pre  regs
  pre  this   rcx 0x1b8
  post regs
hook wrtmx_lpexit 12183f0
  pre  regs
  callers 1434c40-1434c78

# The motion (batch 0x1434cc0 calls it per processor) and the basis batch 0x1434d30 (no calls).
hook wrtm_motion 14352b0
  pre  regs
  pre  this   rcx 0x1b8
  pre  am     [[rcx+0x10]] 0x40
  pre  m154   [[rcx+0xf0]+0xf8]+0x154 4
  pre  m77c   [[rcx+0xf0]+0xf8]+0x77c 4
  post this   @rcx 0x1b8
  post m154   [[@rcx+0xf0]+0xf8]+0x154 4
  post m77c   [[@rcx+0xf0]+0xf8]+0x77c 4
hook wrtmx_adv 29ba030
  pre  regs
  callers 14352b0-14359f8
hook wrtmx_sready 2beead0
  pre  h      rcx 4
  post regs
  callers 14352b0-14359f8
hook wrtmx_sres 2beea10
  pre  h      rcx 4
  post regs
  callers 14352b0-14359f8
hook wrtmx_shit 2bf1a40
  post p      rax 12
  callers 14352b0-14359f8
hook wrtmx_sweep 2c00900
  pre  regs
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  post h      @rdx 4
  callers 14352b0-14359f8
hook wrtmx_ltime 28cc750
  post regs
  callers 14352b0-14359f8 1435ea0-1435ff3
hook wrtmx_rstep 425ee0
  post out    @rdx 0x20
  callers 14352b0-14359f8
hook wrtmx_root 28cbd60
  pre  regs
  post out    @rdx 0x20
  callers 1435140-14352a7 14352b0-14359f8
hook wrtmx_pos 29ba760
  post pos    rax 12
  callers 14352b0-14359f8
hook wrtmx_move 35145b0
  pre  regs
  pre  d      rdx 12
  pre  f      r8 12
  callers 14352b0-14359f8
hook wrtm_basis 1434d30
  pre  regs
  pre  proc   [rcx] 0x1b8
  pre  ledge  [[rcx]+0x100] 0x44
  post regs
  post proc   [@rcx] 0x1b8

# Driver.
hook wrtml_enter 1435dd0
  pre  regs
  pre  this   rcx 0x150
  pre  req    rdx 0x3c
  pre  cam    [[rcx+0x128]+0x108]+0x80 0x60
  post this   @rcx 0x150
  post cam    [[@rcx+0x128]+0x108]+0x80 0x60
hook wrtmx_lpdenter 1218fe0
  pre  regs
  post drv    @rcx 0x150
  callers 1435dd0-1435e93
hook wrtml_ct 1435ea0
  pre  regs
  pre  this   rcx 0x150
  pre  graph  [[rcx+0x128]+0x50]+0xa0 16
  post regs
hook wrtmx_gjump 110f620
  pre  regs
  post regs
  callers 1435ea0-1435ff3
hook wrtmx_run 1103340
  pre  regs
  post regs
  callers 1435ea0-1435ff3
hook wrtmx_idle 1103080
  pre  regs
  post regs
  callers 1435ea0-1435ff3
hook wrtml_exit 1436000
  pre  regs
  pre  this   rcx 0x150
  pre  campt  [rcx+0x128]+0x108 8
  pre  cam    [[rcx+0x128]+0x108]+0xd0 4
  post regs
  post cam    [[@rcx+0x128]+0x108]+0xd0 4
hook wrtmx_lpdexit 1219040
  pre  regs
  callers 1436000-143602e

# HeroStateWallRunAnimEntry (docs/re/wallrun.md): the processor (0x1e0 bytes) and driver (0x230 bytes) with each
# function's state before and after, and the engine calls' arguments and results, for wallrun_animentry_replay. The
# base functions answer from the wrtlx_ hooks, the re-entry from wrjx_rw_*. Ranges: processor OnEnter
# 140e870-140eab4, vf20 140eac0-140ecd3 (it tail-jumps to 0xf331d0), frame batch 140ed90-140ee00, motion
# 140f110-140f707; driver OnEnter 140f740-140f951, CheckTransitions 140f960-140facb with 140f0e0-140f101, OnExit
# 140fad0-140fb15, update batch 140fd90-141002c, refresh batch 1410030-141009c, event 1410100-1410388.
hook wrae_enter 140e870
  pre  regs
  pre  this   rcx 0x1e0
  pre  req    rdx 0x4c
  pre  am     [[rcx+0x10]] 0x7c
  post this   @rcx 0x1e0
hook wraex_winfo f331d0
  pre  regs
  pre  n      rdx 12
  pre  v      r8 12
  callers 140e870-140eab4 140ed90-140ee00
hook wraex_animreq 28c7080
  pre  regs
  callers 140e870-140eab4
hook wrae_motion 140f110
  pre  regs
  pre  this   rcx 0x1e0
  pre  am     [[rcx+0x10]] 0x40
  pre  froot  [[rcx+0xf0]+0x50]+0x53c 0x1c
  post this   @rcx 0x1e0
hook wraex_alen 28cc330
  post regs
  callers 140f110-140f707 140fd90-141002c 1410100-1410388
hook wraex_aevent 3256ed0
  pre  regs
  post regs
  callers 140f110-140f707 140fd90-141002c
hook wraex_atime 28cc750
  post regs
  callers 140f110-140f707 1410100-1410388
hook wraex_reach 1414080
  post regs
  callers 140f110-140f707 1410100-1410388
hook wraex_clip 28b6720
  post regs
  post c      rax+0x3f0 0x14
  callers 140f110-140f707
hook wraex_root 28cbd60
  pre  regs
  post out    @rdx 0x20
  callers 140f110-140f707
hook wraex_move 119e880
  pre  regs
  pre  d      rdx 12
  pre  f      r8 12
  callers 140f110-140f707
hook wrae_frame 140ed90
  pre  regs
  pre  proc   [rcx] 0x1e0
  post regs
  post proc   [@rcx] 0x1e0

# Driver.
hook wrael_enter 140f740
  pre  regs
  pre  this   rcx 0x230
  pre  req    rdx 0x4c
  pre  cptrs  [rcx+0x128]+0x50 0x2a0
  pre  inobj  [[rcx+0x128]+0xa0]+0x50 8
  pre  cam    [[rcx+0x128]+0x108]+0x80 0x60
  pre  camb   [[rcx+0x128]+0x108]+0x13c 0x10
  post this   @rcx 0x230
  post cam    [[@rcx+0x128]+0x108]+0x80 0x60
  post camb   [[@rcx+0x128]+0x108]+0x13c 0x10
hook wraex_campt 1059a40
  post m      rax 0x40
  callers 140f740-140f951
hook wraex_events 29b9ef0
  pre  regs
  pre  desc   rdx 0x30
  callers 140f740-140f951
hook wrael_ct 140f960
  pre  regs
  pre  this   rcx 0x230
  pre  tmdir  [rcx+0x110]+0xb04 16
  pre  wall   [[rcx+0x128]+0x290]+0x11b0 0x94
  post regs
  post this   @rcx 0x230
hook wraex_comp 29bd860
  post regs
  post proc   rax 0x1e0
  callers 140f960-140facb
hook wraex_comp2 29bea20
  post regs
  post proc   rax 0x1e0
  callers 140f960-140facb
hook wraex_tip 3673d20
  pre  regs
  post regs
  callers 140f0e0-140f101
hook wraex_f7d4 1136cb0
  post regs
  callers 140f960-140facb
hook wraex_fall 1103dc0
  pre  regs
  pre  v      rdx 12
  post regs
  callers 140f960-140facb
hook wrael_exit 140fad0
  pre  regs
  pre  this   rcx 0x230
  pre  cptrs  [rcx+0x128]+0x50 0x2a0
  pre  camb   [[rcx+0x128]+0x108]+0x13c 0x10
  post regs
  post camb   [[@rcx+0x128]+0x108]+0x13c 0x10
hook wrael_update 140fd90
  pre  regs
  pre  drv    [rcx] 0x230
  pre  wall   [[[rcx]+0x128]+0x290]+0x11b0 0x94
  post regs
  post drv    [@rcx] 0x230
hook wrael_refresh 1410030
  pre  regs
  pre  drv    [rcx] 0x230
  post regs
  post drv    [@rcx] 0x230
hook wrael_event 1410100
  pre  regs
  pre  this   rcx 0x230
  pre  am     [[rcx+0x10]] 0x40
  post this   @rcx 0x230
hook wraex_cammove 1061090
  pre  regs
  pre  t      r8 12
  callers 1410100-1410388

# HeroStateWallRunCornerSling (docs/re/wallrun.md): the processor (0x200 bytes) and driver (0x210 bytes) with each
# function's state before and after, and the engine calls' arguments and results, for wallrun_cornersling_replay.
# All of the state's code is 1341a70-1343d36 (OnExit tail-jumps to 0x119e140, 0x13423a0 to 0x3673e50).
hook wrcs_enter 1341a70
  pre  regs
  pre  this   rcx 0x200
  pre  req    rdx 0x50
  pre  am     [[rcx+0x10]] 0x40
  pre  cptrs  [rcx+0xf0]+0x50 0x2a0
  post this   @rcx 0x200
hook wrcs_exit 1341db0
  pre  regs
  pre  this   rcx 0x200
  pre  cptrs  [rcx+0xf0]+0x50 0x2a0
  post regs
  post this   @rcx 0x200
hook wrcs_motion 1341e40
  pre  regs
  pre  proc   [rcx] 0x200
  pre  am     [[[rcx]+0x10]] 0x40
  pre  cptrs  [[rcx]+0xf0]+0x50 0x2a0
  pre  gvel   [[[rcx]+0xf0]+0x50]+0x54c 12
  post regs
  post proc   [@rcx] 0x200
hook wrcs_frame 1341eb0
  pre  regs
  pre  proc   [rcx] 0x200
  post regs
  post proc   [@rcx] 0x200
hook wrcsl_enter 13431b0
  pre  regs
  pre  this   rcx 0x210
  pre  req    rdx 0x50
  pre  cam    [[rcx+0x128]+0x108]+0xe64 1
  post this   @rcx 0x210
  post cam    [[@rcx+0x128]+0x108]+0xe64 1
hook wrcsl_ct 1343370
  pre  regs
  pre  this   rcx 0x210
  post regs
  post this   @rcx 0x210
hook wrcsl_exit 1343610
  pre  regs
  pre  cam    [[rcx+0x128]+0x108]+0xe64 1
  post regs
  post cam    [[@rcx+0x128]+0x108]+0xe64 1
hook wrcsl_cam 13436e0
  pre  regs
  pre  drv    [rcx] 0x210
  post regs
  post drv    [@rcx] 0x210
hook wrcsx_resolve 34d2e50
  pre  ref    rcx 8
  post h      rax 4
  callers 1341a70-1343d36
hook wrcsx_ent 28a8970
  pre  h      rcx 4
  post regs
  post xf     [rax] 0x7c
  callers 1341a70-1343d36
hook wrcsx_attach 119f190
  pre  regs
  callers 1341a70-1343d36
hook wrcsx_arm 28cebc0
  pre  regs
  callers 1341a70-1343d36
hook wrcsx_animreq 28c7080
  pre  regs
  callers 1341a70-1343d36
hook wrcsx_mvel 350f0e0
  pre  regs
  post v      @rdx 12
  callers 1341a70-1343d36
hook wrcsx_rate 28ce590
  pre  regs
  callers 1341a70-1343d36
hook wrcsx_trav 107e070
  post fov    rax+0x1fb4 4
  callers 1341a70-1343d36
hook wrcsx_camc 10ece70
  pre  regs
  callers 1341a70-1343d36
hook wrcsx_sound 2a3eea0
  pre  regs
  callers 1341a70-1343d36
hook wrcsx_clip 28b6720
  post regs
  post len    rax+0x400 4
  callers 1341a70-1343d36
hook wrcsx_range 3257000
  pre  regs
  post regs
  callers 1341a70-1343d36
hook wrcsx_root 28ccad0
  post out    @rdx 0x20
  callers 1341a70-1343d36
hook wrcsx_pos 29ba760
  post pos    rax 12
  callers 1341a70-1343d36
hook wrcsx_layer 28cc750
  pre  regs
  post regs
  callers 1341a70-1343d36
hook wrcsx_lstart aac7a0
  pre  regs
  post id     @rdx 4
  callers 1341a70-1343d36
hook wrcsx_ltarget ab5290
  pre  regs
  pre  p      r9 12
  callers 1341a70-1343d36
hook wrcsx_lrelease ab25e0
  pre  regs
  callers 1341a70-1343d36
hook wrcsx_facing 28c8f30
  pre  regs
  pre  req    r8 0x1c
  pre  f      rdx 12
  post regs
  post f      @rdx 12
  callers 1341a70-1343d36
hook wrcsx_move 35145b0
  pre  regs
  pre  d      rdx 12
  pre  f      r8 12
  pre  stk    rsp+0x28 1
  callers 1341a70-1343d36
hook wrcsx_bexit 3674a80
  pre  regs
  callers 1341a70-1343d36
hook wrcsx_tip 3673d20
  pre  regs
  post regs
  callers 1341a70-1343d36
hook wrcsx_nearend 3673e50
  pre  regs
  post regs
  callers 1341a70-1343d36
hook wrcsx_proc 119f3f0
  post p      rax 0x200
  callers 1341a70-1343d36
hook wrcsx_wallrun 1127070
  pre  regs
  post regs
  callers 1341a70-1343d36
hook wrcsx_cfg 107dd60
  post corner rax+0x140 0x14
  callers 1341a70-1343d36
hook wrcsx_grav f2fcf0
  post regs
  callers 1341a70-1343d36
hook wrcsx_plat f3b8b0
  pre  regs
  pre  hs     r8 4
  post hs     @r8 4
  post carry  @r9 12
  callers 1341a70-1343d36
hook wrcsx_jump 119fac0
  pre  regs
  pre  data   r8 0xb0
  post regs
  callers 1341a70-1343d36
hook wrcsx_blexit 119f330
  pre  regs
  callers 1341a70-1343d36
hook wrcsx_tis 3673d70
  post regs
  callers 1341a70-1343d36
hook wrcsx_phase 28cc700
  pre  regs
  post regs
  callers 1341a70-1343d36
hook wrcsx_hint 105fce0
  pre  regs
  pre  hint   r9 0x44
  callers 1341a70-1343d36
hook wrcsx_unsched 29ba130
  pre  regs
  callers 1341a70-1343d36

# HeroStateWallRunRangedEntry (docs/re/wallrun.md): the processor (0x210 bytes) and driver (0x160 bytes) with each
# function's state before and after, and the engine calls' arguments and results, for wallrun_rangedentry_replay.
# All of the state's code is 1346820-134868b (processor OnExit tail-jumps to 0x1347f40, driver OnExit to 0xf5dfe0).
hook wrre_enter 1346820
  pre  regs
  pre  this   rcx 0x210
  pre  req    rdx 0x50
  pre  cptrs  [rcx+0xf0]+0x50 0x2a0
  post this   @rcx 0x210
hook wrre_exit 1346b90
  pre  regs
  pre  this   rcx 0x210
  pre  cptrs  [rcx+0xf0]+0x50 0x2a0
  post regs
  post this   @rcx 0x210
hook wrre_update 1346c10
  pre  regs
  pre  proc   [rcx] 0x210
  pre  cptrs  [[rcx]+0xf0]+0x50 0x2a0
  pre  gbits  [[[rcx]+0xf0]+0x50]+0xa0 0x10
  pre  groot  [[[rcx]+0xf0]+0x50]+0x54c 0x84
  post regs
  post proc   [@rcx] 0x210
hook wrre_refresh 1346d30
  pre  regs
  pre  proc   [rcx] 0x210
  post regs
  post proc   [@rcx] 0x210
hook wrre_ev 1347190
  pre  regs
  pre  this   rcx 0x210
  pre  value  rdx+0x138 4
  post this   @rcx 0x210
hook wrre_evend 13471c0
  pre  regs
  pre  this   rcx 0x210
  post this   @rcx 0x210
hook wrrel_enter 1348100
  pre  regs
  pre  this   rcx 0x160
  pre  req    rdx 0x50
  pre  cam    [[rcx+0x128]+0x108]+0x80 8
  post this   @rcx 0x160
  post cam    [[@rcx+0x128]+0x108]+0x80 8
hook wrrel_ct 13481a0
  pre  regs
  pre  this   rcx 0x160
  post regs
hook wrrel_exit 1348260
  pre  regs
  pre  cptrs  [rcx+0x128]+0x50 0x2a0
  post regs
hook wrrel_frame 1348300
  pre  regs
  pre  drv    [rcx] 0x160
  pre  hunter [[rcx]+0x128]+0x288 8
  post regs
  post drv    [@rcx] 0x160
hook wrrex_resolve 34d2e50
  pre  ref    rcx 8
  post h      rax 4
  callers 1346820-134868b
hook wrrex_ent 28a8970
  pre  h      rcx 4
  post regs
  post xf     [rax] 0x7c
  callers 1346820-134868b
hook wrrex_attach 119f190
  pre  regs
  callers 1346820-134868b
hook wrrex_bind 28ce180
  pre  regs
  callers 1346820-134868b
hook wrrex_clip 28b6720
  post regs
  post len    rax+0x400 4
  callers 1346820-134868b
hook wrrex_range 3257000
  pre  regs
  post regs
  callers 1346820-134868b
hook wrrex_animreq 28c7080
  pre  regs
  callers 1346820-134868b
hook wrrex_rate 28ce590
  pre  regs
  callers 1346820-134868b
hook wrrex_events 29b9ef0
  pre  regs
  pre  desc   rdx 0x30
  callers 1346820-134868b
hook wrrex_pos 29ba760
  post pos    rax 12
  callers 1346820-134868b
hook wrrex_layer 28cc750
  pre  regs
  post regs
  callers 1346820-134868b
hook wrrex_warp 28c7f70
  pre  regs
  pre  req    [rsp+0x28] 0x4c
  post regs
  post disp   @rdx 12
  post dir    @r8 12
  callers 1346820-134868b
hook wrrex_root 28cbd60
  pre  regs
  post out    @rdx 0x20
  callers 1346820-134868b
hook wrrex_move 35145b0
  pre  regs
  pre  d      rdx 12
  pre  f      r8 12
  pre  stk    rsp+0x28 1
  callers 1346820-134868b
hook wrrex_lstart aac7a0
  pre  regs
  pre  stk    rsp+0x28 0x18
  post id     @rdx 4
  callers 1346820-134868b
hook wrrex_ltarget ab5290
  pre  regs
  pre  p      r9 12
  pre  stk    rsp+0x28 1
  callers 1346820-134868b
hook wrrex_lrelease ab25e0
  pre  regs
  callers 1346820-134868b
hook wrrex_bexit 3674a80
  pre  regs
  callers 1346820-134868b
hook wrrex_proc 119f3f0
  post p      rax 0x210
  callers 1346820-134868b
hook wrrex_wallrun 1127070
  pre  regs
  pre  stk    rsp+0x28 4
  post regs
  callers 1346820-134868b
hook wrrex_fall 1103dc0
  pre  regs
  pre  v      rdx 12
  post regs
  callers 1346820-134868b
hook wrrex_blexit 119f330
  pre  regs
  callers 1346820-134868b
hook wrrex_camexit f7bfc0
  pre  regs
  callers 1346820-134868b
hook wrrex_winfo f331d0
  pre  regs
  pre  n      rdx 12
  pre  up     r8 12
  callers 1346820-134868b
hook wrrex_hunter f640c0
  pre  regs
  pre  n      rdx 12
  callers 1346820-134868b
# TransitionWallRunInnerCorner 0x1128a70's engine calls (wrx_tm_wrmove has its inputs), for wallrun_innercorner_replay:
# the probe's lane fan 0xf508f0, the ray casts 0x2c00720 and the first one's hit position, the WallRun_Angle variable,
# the swing camera reset 0xf74430. Its request is SSM_RequestState's.
hook wric_fan f508f0
  post regs
  post pt     @rdx 12
  post n      @r8 12
  post h      @r9 4
  callers 1128a70-112923b
hook wric_ray 2c00720
  pre  from   r8 12
  pre  to     r9 12
  post regs
  callers 1128a70-112923b
hook wric_hitpos 2bf1a40
  post p      rax 12
  callers 1128a70-112923b
hook wric_var 28d2a10
  pre  regs
  post val    @rdx 4
  callers 1128a70-112923b
hook wric_cam f74430
  pre  regs
  callers 1128a70-112923b
