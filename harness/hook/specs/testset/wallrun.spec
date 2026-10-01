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
  post this    @rcx 0x478
  post mover   [[@rcx+0x128]+0xf8] 0x460
  post trk     [[@rcx+0x128]+0x108]+0x130 0x20
  post trk_e60 [[@rcx+0x128]+0x108]+0xe60 8
hook wr_onenter 14211e0
  pre  regs
  pre  this   rcx 0x478
  post this   @rcx 0x478
hook wr_ct 1422150
  post regs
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
  post ret    rax 0x100
  callers 1413000-142c000
hook wr_cfg_d060 107d060
  post ret    rax 0x200
  callers 1413000-142c000
hook wr_cfg_c6f0 107c6f0
  post ret    rax 0x200
  callers 1413000-142c000
hook wr_cfg_ce90 107ce90
  post ret    rax 0x200
  callers 1413000-142c000
# External callees of the wall run code: register state at entry and return (return values, argument
# pointers), only for calls from the wall run module.
hook wrx_camxf 2985240 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_ovr_650 145e650 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_ovr_600 145e600 
  pre  regs
  post regs
  callers 1413000-142c000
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
  callers 1413000-142c000
hook wrx_markup 33ddbe0 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_lane 146b7c0 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_sidestep f65510 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_sidestep2 28a8970 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_comp_a20 29bea20 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_comp_860 29bd860 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_comp_6a0 f656a0 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_contacts 351f060 
  pre  regs
  post regs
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
  callers 1413000-142c000
hook wrx_mover_190 350d190 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_mover_2f0 350d2f0 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_mover_030 350d030 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_anim_d2480 28d2480 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_anim_inst 28b6720 
  pre  regs
  post regs
  callers 1413000-142c000
hook wrx_facereq 28c8f30 
  pre  regs
  post regs
  callers 1413000-142c000
