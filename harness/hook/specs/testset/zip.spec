# Web-zip (docs/re/webzip.md): HeroStateWebZip processor (0x1c0 bytes) and HeroStateWebZipLocal driver
# (0x318 bytes). Readers: tests/zip/.
#
# Processor OnEnter(this, TransitionData* rdx). mover = [[rcx+0xf0]+0xf8] (MoverStandard).
hook zip_p_enter 1390520
  pre  regs
  pre  proc   rcx 0x1c0
  pre  td     rdx 0x100
  pre  xform  [[rcx+0x10]] 64
  pre  mover  [[rcx+0xf0]+0xf8]+0x2c0 0x360
  # Entry graph bindings include updates not exposed by the graph setter hooks.
  pre  vhdr   [[rcx+0xf0]+0x50]+0x70 0x30
  pre  vtab   [[[rcx+0xf0]+0x50]+0x90] 0x1000
  pre  tags   [[rcx+0xf0]+0x50]+0x158 0x10c
  post proc   @rcx 0x1c0
# OnEnter's hero-graph calls besides the class request (anim_request): vf20's layer-0 restart and rezip tag
# (0xfbb0a0(cache+0x1f0, td+0x9f)), then after vf23 the layer-0 duration, the ScaleAnim rate and tag 0xb7f0930d.
hook zip_anim_restart 28cb150
  callers 13913fe-13913ff
  pre  regs
hook zip_anim_rezip fbb0a0
  callers 13914e6-13914e7
  pre  regs
hook zip_anim_ldur 28cc330
  callers 1390dc4-1390dc5
  post regs
hook zip_anim_rate 28ce590
  callers 1390dea-1390deb
  pre  regs
hook zip_anim_tag 28ce990
  callers 1390e11-1390e12
  pre  regs
# vf23 motion setup(this, HeroSlingData* rdx)
hook zip_setup 1391670
  pre  regs
  pre  proc   rcx 0x1c0
  pre  sling  rdx 0x78
  pre  rezipfd [rdx+0x58] 0x60
  pre  pos    [[rcx+0x10]]+0x30 12
  post proc   @rcx 0x1c0
# HeroSlingData FallDataReZip[i] getter (sling, i) -> HeroSlingFallData*
hook zip_falldata 1941180
  pre  regs
  post regs
  post elem   rax 0x30
# vf25 motion(this, Vec3* outDisp, float dt /*xmm2*/)
hook zip_motion 1391b30
  pre  regs
  pre  proc   rcx 0x1c0
  pre  xform  [[rcx+0x10]] 64
  pre  mover  [[rcx+0xf0]+0xf8]+0x398 0xd0
  pre  gtol   img+0x99e7a98 4
  post proc   @rcx 0x1c0
  post disp   @rdx 12
# Batch A 0x1392450 after vf25: TimeInState 0x3673d70 (xmm0), then the mover up SetUp 0x3509be0(mover+0x5f4, up).
hook zip_up_tis 3673d70
  callers 1392519-139251a
  post regs
hook zip_up 3509be0
  callers 139256e-139256f
  pre  up     rdx 12
# Per-frame batch callbacks (states* rcx, count edx): processor HeroStateWebZip_BatchB and driver
# HeroStateWebZipLocal_BatchB move the zip with the mover's platform, through its yaw 0x3534300 and
# Platform_TransformPoint 0x3533c10.
hook zip_pbatch 1392610
  pre  regs
  pre  proc   [rcx] 0x1c0
  post proc   [@rcx] 0x1c0
hook zip_dbatch 1395ad0
  pre  regs
  pre  drv    [rcx] 0x318
  post drv    [@rcx] 0x318
hook zip_plat_yaw 3534300
  callers 1392610-1392790 1395ad0-1395ca0
  post q      @rdx 16
hook zip_plat_pt 3533c10
  callers 1392610-1392790 1395ad0-1395ca0
  pre  p      r8 12
  post out    @rdx 12
# vf26 facing(this, Vec3* out)
hook zip_facing 1391ee0
  pre  regs
  pre  proc   rcx 0x1c0
  post out    @rdx 12
# Driver OnEnter(this, TransitionData* rdx)
hook zip_d_enter 1394260
  pre  regs
  pre  drv    rcx 0x318
  pre  td     rdx 0x100
  pre  xform  [[rcx+0x10]] 64
  pre  mover  [[rcx+0x128]+0xf8]+0x2d0 0x180
  pre  m744   [[rcx+0x128]+0xf8]+0x744 4
  post drv    @rcx 0x318
# Driver CheckTransitions(this) -> bool. Time in state = (float)(actor clock - state+0xe0), actor clock =
# (game time - actor+0x98) * actor+0x90 + actor+0xa0.
hook zip_check 1394750
  pre  regs
  pre  drv    rcx 0x318
  pre  frtype img+0xb25749c 4
  pre  gtime  img+0xc10e6e0 8
  pre  aclock [rcx+0x10]+0x90 0x18
  pre  xform  [[rcx+0x10]] 64
  post regs
  post drv    @rcx 0x318
# HeroStateAutoLaunchSlingLocal (driver subclass, 0x320): OnEnter 0x1380140 (then 0x1394260) and
# CheckTransitions 0x1380170 (its own exit velocity 0x1380750, or HeroStateLedgeCrest with +0x31c).
hook zip_sling_enter 1380140
  pre  td     rdx 0x100
  post ext    @rcx+0x318 8
hook zip_sling_check 1380170
  pre  regs
  pre  drv    rcx 0x320
  pre  lctype img+0xb23845c 4
  pre  gtime  img+0xc10e6e0 8
  pre  aclock [rcx+0x10]+0x90 0x18
  pre  xform  [[rcx+0x10]] 64
  post regs
  post drv    @rcx 0x320
# WebZipExitVelocity(actor, Vec3* outVel, float* outRiseG, float* outFallG, float* outLockout /*[rsp+0x28]*/,
# Params* /*[rsp+0x30]*/, float* outTTP /*[rsp+0x38]*/). rbx = the driver when called from CheckTransitions.
hook zip_exitvel 1395cd0
  pre  regs
  pre  params [rsp+0x30] 0x34
  pre  dir    [[rsp+0x30]+0x10] 12
  pre  pos    [rcx]+0x30 12
  pre  mover  [[rbx+0x128]+0xf8]+0x2d0 0x180
  post regs
  post vel    @rdx 12
  post riseg  @r8 4
  post fallg  @r9 4
  post lockout [@rsp+0x28] 4
  post ttp    [@rsp+0x38] 4
# Launch solver (actor, Vec3* outVel, float* outRiseG, float* outFallG, float* outLockout [rsp+0x28],
# float* outTTP [rsp+0x30], Params* [rsp+0x38], float w [rsp+0x40], bool super [rsp+0x48]); callers: web-zip
# CheckTransitions with +0x30d and the slingshot launch. comps: the actor's component table (1024 slots of
# {ClassInfo*, component}, linear probing from (ClassInfo >> 4) & (n - 1)), n = [actor+0x88].
hook zip_launchvel 1396590
  pre  regs
  pre  args   rsp+0x28 0x28
  pre  dir    [[rsp+0x38]+0x10] 12
  pre  ncomp  rcx+0x88 2
  pre  comps  [rcx+0x80] 0x4000
  post vel    @rdx 12
  post riseg  @r8 4
  post fallg  @r9 4
  post lockout [@rsp+0x28] 4
  post ttp    [@rsp+0x30] 4
# HeroSlingshotConfig getter (HeroConfigManager) -> config.
hook zip_slingcfg 107dc30
  post regs
  post cfg    rax 0x200
# The four WebZipSetupConfig getters, only called from WebZipExitVelocity.
hook zip_cfg_340 107d340
  post regs
  post cfg    rax 0xf0
hook zip_cfg_390 107d390
  post regs
  post cfg    rax 0xf0
hook zip_cfg_3e0 107d3e0
  post regs
  post cfg    rax 0xf0
hook zip_cfg_430 107d430
  post regs
  post cfg    rax 0xf0
# Driver collision probes (this): UpdateCollProbes, UpdateVertProbes 0x1397510, UpdateFanProbes 0x1396d00.
# Their collision queries are the zip_cq_* hooks, the camera read is cam_matrix, the volume height zip_vol*.
hook zip_probes 1396a30
  pre  regs
  pre  drv    rcx 0x318
  pre  xform  [[rcx+0x10]] 64
  pre  gtime  img+0xc10e6e0 8
  pre  aclock [rcx+0x10]+0x90 0x18
  pre  mover  [[rcx+0x128]+0xf8]+0x288 0x24
  post drv    @rcx 0x318
# Volume containing a position (Vec3*) -> volume (shared with swing.spec: the dump is absent when null), and
# its height limit (volume) -> xmm0.
hook swing_volume 1007ee0
  post ret    rax 1
hook zip_volh 1007ff0
  post regs
# Transition into web zip from air/swing states (tm, flags, ...) and the targeting query it uses.
# Inputs of the transition data build: HTM +0x7b0..+0x80f and +0xa7c..+0xa8f, anim ids (r9, absent when
# null), cache +0xf0 +0xd24, cache +0x1c0, tracker +0x76f, re-zip tracker +0x48..+0x63, td type id.
hook zip_tm_webzip 111b670
  pre  regs
  pre  tm7b0  rcx+0x7b0 0x60
  pre  tma7c  rcx+0xa7c 0x14
  pre  anim   r9 8
  pre  d24    [[rcx+0x658]+0xf0]+0xd24 12
  pre  c1c0   [rcx+0x658]+0x1c0 8
  pre  t76f   [[rcx+0x658]+0x250]+0x76f 1
  pre  rezip  [[rcx+0x658]+0x260]+0x48 0x1c
  pre  tdtype img+0xb25511c 4
  post regs
# The query also carries the RNG state (.data 0xc149df8): nothing draws from it between this call and the
# attach side pick in 0x111b670.
hook zip_target_query 1148ac0
  pre  ret    rsp 8
  pre  regs
  post regs
  post entry  rax 0x130
  post rng    img+0xc149df8 16
# Attach point builders (ZipTarget* rcx, handle slot rdx, world point r8): the slot's entity transform.
hook zip_td_left 1393380
  pre  ent    [rdx] 0x7c
  post zt     @rcx 0x64
hook zip_td_right 13934e0
  pre  ent    [rdx] 0x7c
  post zt     @rcx 0x64
hook zip_td_point 1393920
  pre  regs
  post zt     @rcx 0x64
# The request (state machine, ClassInfo rdx, td r8), shared with state-machine.spec; also HTM vf129's
# HeroStateLedgeCrest / HeroStateAutoLaunchSling requests.
hook SSM_RequestState 3676d30
  callers 111b670-111bd5f 111d9d0-111de07
  pre  ret    rsp 8
  pre  regs
  pre  data   r8 0x100
  post regs
# Targeting (rcx = HeroTraversalTargeting): web-zip ray fan issue (this, origin rdx, query params r8) and
# the fallback target builder that reads the fan results. Fields: +0x84 hero pos, +0x1a8 aim dir,
# +0x235..0x247 flags, +0x264 fan handles [6][6], +0x2f4/+0x2f8 forward probes, +0x14a30.. fallback entry,
# +0x15032 fan pending, +0x15033 fan mode.
hook zip_fan 114c900
  pre  regs
  pre  tgt    rcx+0x40 0x2c0
  pre  origin rdx 12
  pre  fb     rcx+0x14a30 0x130
  pre  flags  rcx+0x15020 0x24
  post tgt    @rcx+0x40 0x2c0
  post fb     @rcx+0x14a30 0x130
  post flags  @rcx+0x15020 0x24
# Targeting context snapshot 0x11414b0(targeting, dt): its flags +0x234..+0x248, plane +0x214, +0x1503f, and the
# values they are read from (cache = [rcx+0x48]: +0xa8 HeroMacroState, +0xf8 MoverStandard, +0xb8 HTM, +0x250
# tracker, +0x128 component, +0x68 buttons). Its queries: zip_ctx_btn (buttons 0xcd07a28, 0x514d1888), the HTM
# queries 0x11387d0 / 0x11389b0 / 0x1138620, the component finds 0x29bd860 / 0x29bea20 and fn_f2fcd0.
hook zip_ctx 11414b0
  pre  regs
  pre  heroxf [[rcx+0x10]] 0x40
  pre  cam    [rcx+0x48]+0x108 8
  pre  c1c0   [rcx+0x48]+0x1c0 8
  pre  head   rcx+0x54 0x1c0
  pre  tail   rcx+0x200 0x64
  post head   @rcx+0x54 0x1c0
  post tail   @rcx+0x200 0x64
  pre  ctx    rcx+0x214 0x38
  pre  macro  [[rcx+0x48]+0xa8]+0x4c 4
  pre  m716   [[rcx+0x48]+0xf8]+0x716 1
  pre  htm    [rcx+0x48]+0xb8 8
  pre  trk104 [[rcx+0x48]+0x250]+0x104 0x18
  pre  t76f   [[rcx+0x48]+0x250]+0x76f 1
  pre  t770   [[rcx+0x48]+0x250]+0x770 1
  pre  t314   [[rcx+0x48]+0x250]+0x314 8
  pre  c128   [rcx+0x48]+0x128 8
  pre  c128v  [[rcx+0x48]+0x128]+0x68 4
  post ctx    @rcx+0x214 0x38
  post hero   @rcx+0x54 0x40
  post f3f    @rcx+0x1503f 1
# TM_TransitionWebZip's input gate: 0x1056910(input, 0x20198eae / 0x514d1888, 1) and
# 0x1056720(input, 0x8eed688b, window, 0, 0) (also its discarded 0xcd07a28 query).
hook zip_tm_down 1056910
  callers 111b670-111bd5f
  pre  ret    rsp 8
  pre  regs
  post regs
hook zip_tm_press 1056720
  callers 111b670-111bd5f
  pre  ret    rsp 8
  pre  regs
  post regs
hook zip_ctx_btn 1056910
  callers 1141fce-11421f2
  pre  ret    rsp 8
  pre  regs
  post regs
hook zip_ctx_387d0 11387d0
  callers 11419f0-1141a13
  post regs
hook zip_ctx_389b0 11389b0
  callers 11419f0-1141a13
  post regs
hook fn_1138620 1138620
  callers 1142408-1142416
  pre  regs
  post regs
hook zip_ctx_comp 29bd860
  callers 1142206-1142402
  pre  ret    rsp 8
  pre  regs
  post regs
hook zip_ctx_comp2 29bea20
  callers 1142206-1142402
  pre  ret    rsp 8
  pre  regs
  post regs
# Web-zip aim direction (targeting, Vec3* out); reads the camera through cam_matrix.
hook zip_aim 1148b20
  pre  regs
  pre  tgt    rcx+0x40 0x2c0
  pre  flags  rcx+0x15020 0x24
  pre  hero   [[rcx+0x10]] 64
  post aim    @rdx 12
# Native Zip helper 1393a70 calls 11618b0 -> tail-jump11618c0 at return1393eb8.
hook zip_aim_upd 11618c0
  callers 1393eb8-1393eb9
  pre  regs
  pre  target r8 12
  pre  actorxf [[rcx+0x10]] 0x40
  pre  aim rcx+0xd4 0x28
  post aim @rcx+0xd4 0x28
# HeroCameraManager vf16 (this, Mat4* out): the current camera matrix read by the aim.
hook cam_matrix 1059030
  callers 1148b20-1149002 1396a30-13977e0
  post m      @rdx 64
# World queries inside the targeting functions, matched to their caller by return address and record order.
# StickWorldDirection(out, actor, float* mag, float* angle, ...) is shared with launch.spec.
hook stick_world_dir 144e060
  callers 1148b20-1149002
  pre  regs
  post dir   @rcx 12
  post mag   @r8 4
  post ang   @r9 4
# Web-zip fallback target from the fan results (targeting); its queries are the zip_cq_* hooks below.
hook zip_fallback 114e8b0
  pre  regs
  pre  tgt    rcx+0x40 0x2c0
  pre  fb     rcx+0x14a30 0x130
  pre  flags  rcx+0x15020 0x24
  pre  rng    img+0xc149df8 16
  post tgt    @rcx+0x40 0x2c0
  post fb     @rcx+0x14a30 0x130
  post flags  @rcx+0x15020 0x24
  post rng    img+0xc149df8 16
# Closest registered zip object inside a cone around the aim (origin*, dir*, len xmm2, deg xmm3, Vec3* out
# [rsp+0x28]) -> bool; only caller is the fan.
hook zip_cone 146c570
  post regs
  post out    [@rsp+0x28] 12
# Hero's perch entity ([[actor+0x48]+0x2f8]) has the zip point component (targeting) -> bool.
hook zip_zc 114f680
  post regs
# Collision queries issued and read by the web-zip fan and fallback (~1.6 M calls, ~300 MB per session;
# the hooked functions have many other callers). Matched to the targeting calls by record order.
# callers: only calls from the fan / probe reader / fallback builder 0x114c900..0x114f310 and the probe
# functions 0x1396a30..0x13977e0 (every call nested in zip_fan/zip_fallback/zip_probes in port-zip-5/6).
# Collision result lookup (handle*) -> result (first hit record: +0x8 id, +0x18 position).
hook zip_cq_result 2beea10
  callers 114c900-114f310 1396a30-13977e0
  pre  ret    rsp 8
  pre  h      rcx 4
  post hit    [rax] 0x40
# Collision sweep / ray issue (mgr, u32* handle, params, from* r9, to* [rsp+0x28], radius [rsp+0x30]).
hook zip_cq_sweep 2c00900
  callers 114c900-114f310 1396a30-13977e0
  pre  ret    rsp 8
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  pre  rad    rsp+0x30 4
  post h      rax 4
hook zip_cq_ray 2c006d0
  callers 114c900-114f310 1396a30-13977e0
  pre  ret    rsp 8
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  post h      rax 4
# Hit entity id (result, u32* out, hit index).
hook zip_cq_id 2bf17e0
  callers 114c900-114f310 1396a30-13977e0
  pre  ret    rsp 8
  post id     @rdx 4
# CheckTransitions world calls (docs/re/webzip.md section 2.2). TransitionSwim (HTM vf+0x700), the tracker
# jump state and the swing-jump request are shared with state-machine.spec. callers: CheckTransitions
# 0x1394750, vf+0xc0 0x1395990 and AutoLaunchSling CheckTransitions 0x1380170 (all chunks).
hook fn_112ede0 112ede0
  callers 1394750-1394ae3 1395990-13959e8 1380170-1380400
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_f2fcd0 f2fcd0
  callers 1394750-1394ae3 1395990-13959e8 1380170-1380400 114234a-11423be
  pre  ret    rsp 8
  pre  regs
  post regs
hook TM_TransitionSwingJump 111a4b0
  callers 1394750-1394ae3 1395990-13959e8 1380170-1380400
  pre  ret    rsp 8
  pre  regs
  pre  vel    rdx 12
  pre  data   r8 0x60
  pre  stk    rsp 0x30
  post regs
# HeroTraversalTracker 0xf329f0(tracker, 0, 0, 0), 0xf37ca0(tracker, Vec3* vin, Vec3* vel) momentum reward,
# 0xf33110(tracker, float xmm1); zip lockout 0x1162150(cache+0x260, float xmm1, bool r8b) and 0x1162120.
hook zip_trk_329f0 f329f0
  callers 1394750-1394ae3 1395990-13959e8 1380170-1380400
  pre  ret    rsp 8
  pre  regs
hook zip_momentum f37ca0
  callers 1394750-1394ae3 1395990-13959e8 1380170-1380400
  pre  ret    rsp 8
  pre  vin    rdx 12
  pre  vel    r8 12
  post vel    @r8 12
hook zip_airtime f33110
  callers 1394750-1394ae3 1395990-13959e8 1380170-1380400
  pre  ret    rsp 8
  pre  regs
hook zip_lockout 1162150
  callers 1394750-1394ae3 1395990-13959e8 1380170-1380400
  pre  ret    rsp 8
  pre  regs
  pre  mgr    rcx+0x48 0x1c
  post mgr    @rcx+0x48 0x1c
hook zip_lockout4 1162120
  callers 1394750-1394ae3 1395990-13959e8 1380170-1380400
  pre  ret    rsp 8
  pre  regs
  pre  mgr    rcx+0x48 0x1c
  post mgr    @rcx+0x48 0x1c
# HeroWebZipManager ([cache+0x260], re-zip counters +0x48..+0x63): per-frame update 0x1161e50(managers**, count, dt)
# (+0x18 time scale, +0x25 flags) and the state change 0x1162000(mgr, new state ClassInfo) from HTM 0x11396f0, with
# its ClassInfo_IsA calls (HeroStateJump, HeroStateWebZip).
hook zip_mgr_update 1161e50
  pre  regs
  pre  mgr    [rcx]+0x18 0x4c
  post mgr    [@rcx]+0x18 0x4c
hook zip_mgr_state 1162000
  pre  regs
  pre  mgr    rcx+0x48 0x1c
  post mgr    @rcx+0x48 0x1c
hook zip_mgr_isa 29ba530
  callers 1162063-116207e
  pre  ret    rsp 8
  pre  regs
  post regs
# HeroState_RequestTransition (state, ClassInfo rdx, td r8), shared with state-machine.spec: here the requests of
# vf+0xb8 0x1395940 (HeroStateForceReturnWebDodge) and AutoLaunchSling CheckTransitions (HeroStateLedgeCrest), and
# the target entity lookup for the latter: 0x34d2d20(&+0x290) -> entity, 0x34d2ea0(&out, entity) -> handle.
hook hero_request_transition 119fac0
  callers 1380170-1380400 1395940-139598e 12178f0-1217a44
  pre  regs
  pre  data  r8 0x100
  pre  ret   rsp 8
  post regs
hook zip_lc_entity 34d2d20
  callers 1380170-1380400
  pre  ret    rsp 8
  pre  h      rcx 8
  post regs
hook zip_lc_handle 34d2ea0
  callers 1380170-1380400
  pre  ret    rsp 8
  pre  regs
  post h      @rcx 8
# Driver vf19 entry effects (this): HeroCameraManager mode reads and the camera modifier handles it stores at
# +0x28c (0x1060330 / 0x105fce0 -> handle*).
hook zip_effects 1394c10
  pre  drv    rcx 0x318
  pre  cmode  [[rcx+0x128]+0x108]+0xd4 4
  post drv    @rcx 0x318
hook zip_cam_mode 105cfe0
  callers 1394c10-1395318
  pre  ret    rsp 8
  post regs
hook zip_cam_mod1 1060330
  callers 1394c10-1395318
  pre  ret    rsp 8
  post h      rax 4
hook zip_cam_mod2 105fce0
  callers 1394c10-1395318
  pre  ret    rsp 8
  post h      rax 4
# HTM vf129 0x111d9d0 (ledge crest / point launch / AutoLaunchSling, tests/zip/zip_host_test.cpp): arg dl,
# position +0x710, +0x7a0..+0xaa0 (velocity +0x7a8, flag words, zip kind +0xa7c, swing exit +0xa90), game time;
# the swing held query 0x1056430, the perch record 0x1148210, the point launch HTM +0x400 0x111cb10.
hook zip_crest 111d9d0
  pre  regs
  pre  tm710  rcx+0x710 12
  pre  tm     rcx+0x7a0 0x300
  pre  gtime  img+0xc10e6e0 8
  post regs
hook zip_crest_held 1056430
  callers 111d9d0-111db08
  pre  regs
  post regs
hook zip_crest_perch 1148210
  callers 111d9d0-111db08
  post regs
  post rec    rax 0x130
hook zip_crest_pl 111cb10
  callers 111dcc0-111dce8
  pre  regs
  post regs
# HeroStateLedgeCrest (tests/zip/zip_lcrest_test.cpp). Processor OnEnter 0x12161a0 (td 0x54; the clip event
# times come from EntityConfig_Range 0x3257000), batch motion 0x12171e0 (this, dt) with MoverStandard_Move, the
# ledge reference 0xfa5300(out, handle, t, flag, 0) from both, driver OnEnter 0x1217830, CheckTransitions 0x12178f0
# (requests HeroStateJump through 0x119fac0), driver OnExit 0x1217a50.
hook lc_penter 12161a0
  pre  regs
  pre  td     rdx 0x54
  pre  proc   rcx 0x198
  pre  xform  [[rcx+0x10]] 64
  post proc   @rcx 0x198
hook fn_3257000 3257000
  callers 12161a0-12163dc
  pre  ret    rsp 8
  pre  regs
  pre  ent    rdx 0x404
  post regs
hook lc_ledge fa5300
  callers 1216d30-1216e50 12171e0-1217600
  pre  regs
  post out    @rcx 0x48
hook lc_motion 12171e0
  pre  regs
  pre  proc   rcx 0x198
  pre  xform  [[rcx+0x10]] 64
  pre  mover  [[rcx+0xf0]+0xf8]+0x70 0x10
  post proc   @rcx 0x198
hook lc_move 35145b0
  callers 12171e0-1217600
  pre  regs
  pre  disp   rdx 12
  pre  face   r8 12
hook lc_d_enter 1217830
  pre  td     rdx 0x54
  pre  drv    rcx 0x188
  post drv    @rcx 0x188
hook lc_ct 12178f0
  pre  regs
  pre  drv    rcx 0x188
  pre  xform  [[rcx+0x10]] 64
  post regs
hook lc_d_exit 1217a50
  pre  drv    rcx 0x188
# Inputs of the numeric head and tail of 0x11414b0 (tests/zip/zip_ctxnum_test.cpp): FOV, config words,
# HeroAbilityLock queries 0x1c/0x20/0x21, height query.
hook ctx_fov 29851a0
  callers 1141633-1141634
  post regs
hook ctx_cfg 107df10
  callers 114242c-114242d
  post cfg    rax+0x9d8 8
hook ctx_lock 33cf2b0
  callers 114245f-1142460 1142499-114249a 11424ad-11424ae
  pre  regs
  post regs
hook ctx_floor 145ec70
  callers 11424e2-11424e3
  post regs
  post fid    @rcx 4
# HeroInputWorldLockToAngle (msm2/zip_stick_lock.h): set 0x145f1f0(actor, &dir, weight xmm2, remove r9b) with its
# StickWorldDirection 0x144e060 (mag r8, angle r9), read 0x145e9d0(actor, &dir), batch update 0x145c210(list, n,
# dt xmm2) on the first instance, its stick read 0x144db50 (mag rdx, angle r8) and removal 0x29ba570.
hook stk_set 145f1f0
  pre  regs
  pre  dir    rdx 12
hook stk_set_stick 144e060
  callers 145f2d3-145f2d4
  post mag    @r8 4
  post angle  @r9 4
hook stk_read 145e9d0
  pre  ret    rsp 8
  post regs
  post dir    @rdx 12
hook stk_update 145c210
  pre  regs
  pre  c      [rcx] 0x60
  post c      [@rcx] 0x60
hook stk_polar 144db50
  callers 145c302-145c303
  post mag    @rdx 4
  post angle  @r8 4
hook stk_remove 29ba570
  callers 145c35d-145c35e
  pre  regs
