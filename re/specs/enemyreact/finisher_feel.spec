# The knock-out's feel: what MSM2 does to time and to the camera during a finisher and a kill move (docs/re/finisher-feel.md).
# Not loaded in any game yet. Record with fight.py's plan of dev/feedback-1 (x@0.4*4, finisher, ...) plus one Y+B finisher that
# shows the slow motion, together with health.spec, focus.spec, testset/state.spec and the nav hooks of fight.spec (nav_hero,
# nav_cam2, wt_upd). Every hook here is cold (a few calls per move) except ts_update, ts_ramped (60 / s while a time scale runs)
# and cam_cm / cam_lens (60 / s).
#
# What decides the host's behaviour, in order of how much it settles:
#  1. who asks for the slow motion and with which values: ts_req / ts_set / ts_enable / ts_clear / ts_start carry the channel, the scale,
#     the rate and the return address of every call (the return address names the function in the exe);
#  2. the ramp of the global scale: ts_update's system image (global scale +0x10, channels' scale +0x18 + 4 c, rate +0xf8 + 4 c,
#     requests +0x560 + 0x24 c) before and after the per-frame resolve 0x2dafaf0, ts_ramped's component image before and after its update;
#  3. which camera starts for which move: cc_start (melee manager's 0x103a570), cc_req (0x103bb90, the anim camera / killing blow
#     request), cc_pick (0x993e70, the camera def it picks), cc_mover (0x99ef80), and the helper's blends cc_kb_update / cc_kb_scale;
#  4. what the camera does: cam_cm (HeroCameraManager::Update, the final matrix cm +0x1c0), cam_lens (0x29851a0, the lens FOV), cc_mrel
#     (the relative anim camera mover's update, its clip time and anchor).

# ---- the time scale system (global .data 0x9f97420; 28 channels, 0x24-byte requests at +0x560) -----------------------------------
hook ts_req 2db0130
  pre  regs
  pre  ret    rsp 8
  pre  name   [rsp+0x28] 0x18
hook ts_set 2db0190
  pre  regs
  pre  ret    rsp 8
  pre  name   [rsp+0x28] 0x18
  pre  sys    rcx 0x980
  post sys    @rcx 0x980
hook ts_enable 2db0240
  pre  regs
  pre  ret    rsp 8
hook ts_clear 2daf240
  pre  regs
  pre  ret    rsp 8
hook ts_start 2daf1b0
  pre  regs
  pre  ret    rsp 8
  pre  prius  r8 0x70
  post out    @rdx 4
hook ts_update 2dafaf0
  pre  sys    rcx 0x980
  post sys    @rcx 0x980
  post glob   @rcx+0x10 8
hook ts_ramped 2dade10
  pre  regs
  pre  self   rcx 0x90
  post self   @rcx 0x90
hook ts_dt 2dae6a0
  pre  regs
  post regs

# ---- the combat camera manager (HeroPointerCache +0x110) and the relative anim camera ----------------------------------------------
hook cc_start 103a570
  pre  regs
  pre  ret    rsp 8
  pre  mgr    rcx 0xe0
  post mgr    @rcx 0xe0
hook cc_req 103bb90
  pre  regs
  pre  ret    rsp 8
  pre  mgr    rcx 0xe0
  pre  tgt    rdx 0x100
  pre  stk    rsp+0x28 0x20
  post regs
  post mgr    @rcx 0xe0
hook cc_pick 993e70
  pre  regs
  post regs
  post def    rax 0x100
hook cc_mover 99ef80
  pre  regs
  pre  ret    rsp 8
  pre  self   rcx 0x600
  pre  stk    rsp+0x28 0x40
  pre  def    [rsp+0x40] 0x100
  post regs
  post self   @rcx 0x600
hook cc_mrel 99b5e0
  pre  regs
  pre  self   rcx 0x600
  post self   @rcx 0x600
hook cc_end 103b000
  pre  regs
  pre  ret    rsp 8
  pre  mgr    rcx 0xe0
hook cc_hold 10395c0
  pre  regs
  pre  ret    rsp 8
hook cc_on 103a4d0
  pre  regs
  post regs
hook cc_cam_create 1061f20
  pre  regs
  pre  ret    rsp 8
  post regs

# ---- the killing blow helper (the last-enemy kill camera's blends and its time scale, channel 0x11) -------------------------------------
hook cc_kb_update 9d6550
  pre  regs
  pre  self   rcx 0x100
  pre  cfg    [rcx+0xa8] 0x100
  post regs
  post self   @rcx 0x100
hook cc_kb_scale 9d66e0
  pre  regs
  pre  self   rcx 0x100
  pre  cfg    [rcx+0xa8] 0x100
hook cc_kb_blend 9d5640
  pre  regs
  pre  self   rcx 0xe0
  pre  w      rdx 4
  pre  blend  r9 0x30
  post regs
  post w      @rdx 4

# ---- the camera each frame -----------------------------------------------------------------------------------------------------------
# HeroCameraManager::Update 0x10665a0: the manager (cm +0x1a8 / +0x1ac the main cameras, +0x1bc the camera handle, +0x1c0 the final matrix) and
# the camera node's lens (0x29851a0 returns the lens FOV in degrees as the hero's targeting reads it).
hook cam_cm 10665a0
  pre  cm     rcx 0x260
  post cm     @rcx 0x260
hook cam_lens 29851a0
  max_calls_per_frame 8
  pre  regs
  post regs

# ---- round five: what dev/finisher-feel-1 did not record ---------------------------------------------------------------------------------
# The component factory (any component, hot: filter offline by rdx = the ClassInfo, 0xc10e840 = TimeScaleRamped): who creates the slow motion, with which prius.
hook ts_comp 28a42c0
  pre  regs
  pre  ret    rsp 8
  pre  prius  r8 0x70
# The relative anim camera mover's update (vf10), every frame while an anim camera runs: the mover image and the camera actor's transform (the final pose).
hook cc_mupd 99b7a0
  pre  regs
  pre  self   rcx 0x600
  pre  def128 [[rcx+0x128]] 0x80
  post self   @rcx 0x600
  post xf     [[@rcx+0x10]] 0x40

# ---- round six, continued: the pose chain's inputs (what turns anim_camera.h's model into a port) ------------------------------------------------
# The camera start pose A and the anchor: 0x99e1e0(mover, hero handle, ..., out matrix at [rsp+0x40]) composes the camera relative pair from the synced anim manager's
# anchor; its callee 0x36a0340 (the synced anchor transform, the out matrix in rax); the clip choice 0x99db60 (key rdx, hero actor r8, the orientation struct r9 whose
# +0x20 / +0x28 is the reference direction of the best-facing pick, the def at [rsp+0x40]); the camera ray 0x2c00950 and its fraction 0x2bf1a80 (the wall pull
# of 0x99f7c0 / 0x99bc00); the pose function vf13 0x99be40 and the final write vf14 0x99d0a0 with the camera actor's transform before and after (the clip sample).
hook cc_anchor 99e1e0
  pre  regs
  pre  stk    rsp+0x28 0x20
  post regs
  post m      [@rsp+0x40] 0x40
hook cc_syncanchor 36a0340
  pre  regs
  pre  mgr    rcx 0xcb0
  pre  arg5   rsp+0x28 8
  post regs
  post m      rax 0x40
hook cc_pickclip 99db60
  pre  regs
  pre  ori    r9 0x40
  pre  def    [rsp+0x40] 0x100
  post regs
hook cc_ray 2c00950
  pre  regs
  pre  from   r8 0x10
  pre  to     r9 0x10
  post regs
hook cc_rayfrac 2bf1a80
  pre  regs
  post regs
hook cc_vf13 99be40
  pre  self   rcx 0x600
  pre  xf     [[rcx+0x10]] 0x40
  post self   @rcx 0x600
  post xf     [[@rcx+0x10]] 0x40
hook cc_vf14 99d0a0
  pre  self   rcx 0x600
  pre  xf     [[rcx+0x10]] 0x40
  post xf     [[@rcx+0x10]] 0x40

# ---- round seven: what dev/finisher-feel-3 did not dump -----------------------------------------------------------------------------------
# cc_mupd's def128: the object at mover +0x128 (NOT the pick's def): LookDirection 0x9a02f0 reads +0x38 .. +0x50 of it (distance range, speed range, rates, slerp weight).
# The camera clip's pose state each frame: 0x28cba80(anim component, out): the two transforms (quat at +4, vec3 at +0x14, quat at +0x24, vec3 at +0x34) base vf13 composes
# into the camera's pose; the host's clip sample must reproduce them. Called from base vf13 (0x3347ed0) and 0x3348d90's neighbours.
hook cc_animstate 28cba80
  pre  regs
  pre  ret    rsp 8
  post st     @rdx 0x80
# The hero's up vector LookDirection reads (component 0xc22b320 at +0x60c) is not dumped: it is the world up on a level hero (the replay assumes it).

# ---- round eight: why the live host's anchor differs (Kill_v13: MSM2's anchor is 7.1 m from the hero and faces back at him; the host's is the hero's) ----------------------------
# The anchor solve 0x36a25d0(manager, dt) every frame of a synced move: the manager image 0xcb0 before and after = kind +0xbb4, mode +0xbb8, project +0xbbc, host index +0xc48, the
# participant records (xform = the world transform the anchor follows, locators, clip times, flags) and the anchor +0xc08. The hosted manager's inputs can then be compared with MSM2's.
hook cc_solve 36a25d0
  pre  regs
  pre  mgr    rcx 0xcb0
  post mgr    @rcx 0xcb0

# ---- round nine: the camera's anchor is 0x36a0340 (SyncAnchor, ported), not the solved anchor. Its two engine inputs the replay lacks: the manager image at the call (cc_syncanchor
# pre mgr) and the actor matrix 0x3967b0 returns for the participant's entity (only the calls made from inside 0x36a0340); the fifth argument is the mover's byte +0x2a0 (arg5).
hook cc_actormat 3967b0
  callers 36a0340-36a08ed
  pre  regs
  pre  ent    rcx 0x100
  post mat    @rdx 0x40
