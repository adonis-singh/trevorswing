# Traversal camera (docs/re/swing-camera.md). Tests: tests/camera/. Workstream port-camera.
#
# HeroCameraManager::Update(cm, float dt /*xmm1*/): the whole manager (0x1430 bytes) before and after.
# Contains the FollowController (cm+0x3a8) and every traversal camera module.
hook cam_update 10665a0
  pre  regs
  pre  cm rcx 0x1430
  post cm @rcx 0x1430
# Camera target update 0x1064220(cm, float dt /*xmm1*/), inside cam_update: the reads of its mode points 0x105d2e0,
# the actor matrix [[cm+0x10]], the hero mover [[cm+0x78]+0xf8] and the HeroMacroState bits [[cm+0x78]+0xa8]+0x4c.
hook ct_update 1064220
  pre  regs
  pre  actor [[rcx+0x10]] 0x40
  pre  mover [[rcx+0x78]+0xf8] 0x780
  pre  macro [[rcx+0x78]+0xa8]+0x4c 4
# Jump-family camera event vf43 -> vf44 (msm2/jump_camera.h); capture at the callback, not ct_update.
hook jumpcam_callback 12ec730
  pre  regs
  pre  drv rcx 0x3c0
  pre  cm [[rcx+0x128]+0x108] 0x1430
  pre  mover [[rcx+0x128]+0xf8] 0x780
  pre  carry img+0xb247100 0x10
  post regs
  post drv @rcx 0x3c0
  post cm [[@rcx+0x128]+0x108] 0x1430
  post mover [[@rcx+0x128]+0xf8] 0x780
  post carry img+0xb247100 0x10
  max_calls_per_frame 8
hook jumpcam_update 12ec760
  within jumpcam_callback
  pre  regs
  pre  drv rcx 0x3c0
  post regs
  post drv @rcx 0x3c0
# The processor's predictor is at +0x108; retain the original getter return inside this vf44 only.
hook jumpcam_proc 119f3f0
  within jumpcam_update
  pre  regs
  post regs
  post proc rax 0x4e8
# SwingCam::Update(m = cm+0xc98, float dt /*xmm1*/, bool active /*r8b*/, bool snap /*r9b*/).
# Module is 0x308 bytes (FollowController +0x8f0..+0xbf8). *(m+0x30) = 13-float result block.
hook swingcam f74650
  pre  regs
  pre  m rcx 0x308
  post m @rcx 0x308
  post blk [@rcx+0x30] 0x34
# Game clocks read by StateValue setters (f64 at img+0xc10e6e0 and img+0xc10e6f8).
  pre  time img+0xc10e6e0 0x20
# 0xf74650 after the hero state class checks: r14 swing, [rbp+0x30] wingsuit glide, rbx fall, r15 jump,
# r13 wall-run idle, r12 corner hook, rsi 0xb24c040 state (0 when absent); fall +0x3a8 dive flag; hero flags.
hook swingcam_states f74830
  pre  regs
  pre  wsg rbp+0x30 8
  pre  fall rbx+0x3a8 1
  pre  hflags [rsp+0x70]+0x7d0 4
# 0xf74650: velocity object vf 0x80 result (before the vel_ovr override).
hook swingcam_vel f7498a
  pre  vel rax 12
# 0xf74650: rax = handle m+0x120 resolved; xmm0 = HeroCameraManager 0x105d280.
hook swingcam_h120 f74e33
  pre  regs
hook swingcam_camq f74e6f
  pre  regs
# Airborne base offset (BaseOffset sub-state 1): 0xf78a50(m, snap dl, dt xmm2) air state, 0xf785d0(m, cam
# rdx, r8b, dt xmm3) base target, 0xf77ad0(m, dl, cam r8, dt xmm3) wall-run aim context.
hook swingcam_air f78a50
  pre  regs
  pre  m rcx 0x308
  post m @rcx 0x308
# 0xf78a50: rdx = component of handle m+0x114 (vectors +0x104 / +0x110 / +0x11c); 0x9bf480 query result al
# and its output m+0x1c4; velocity object quaternion (0x35137d0).
hook air_obj f78ae7
  pre  o rdx+0x104 0x24
hook air_q f78bf8
  pre  regs
  pre  v rsi+0x1c4 4
hook air_velq f78d28
  pre  q rsp+0x50 16
hook swingcam_airto f785d0
  pre  regs
  pre  m rcx 0x308
  post m @rcx 0x308
# 0xf785d0: the three 0x2ffe460 vectors of the air camera config (0x107d200 of handle m+0x14).
hook air_cfg f78968
  pre  a rsp+0x30 12
  pre  b rsp+0x60 12
  pre  c rsp+0x70 12
hook swingcam_aim f77ad0
  pre  regs
  pre  m rcx 0x308
  post m @rcx 0x308
# 0xf77ad0: component of handle m+0x118 (+0x88 flag); StateValue elapsed times (0x3676890, xmm0) and
# 0xf50bd0 (xmm0); aim_live fires when handle m+0x120 resolves, aim_isa when it is the aim context class.
hook aim_comp f77bd0
  pre  c rdi+0x88 1
hook aim_sv1 f77bf0
  pre  regs
hook aim_f50 f77c06
  pre  regs
hook aim_sv2 f781a2
  pre  regs
hook aim_live f78296
  pre  regs
hook aim_isa f782b2
  pre  regs
# Host outputs of 0xf77ad0: aim context update 0x9ad7c0(ctx, dir /*rdx*/) then vf 0x80(ctx, xmm1..3); or
# creation 0x105fce0(cm, &weight /*rdx*/, 0, params /*r9*/). bo_release: BaseOffset's 0x105f7f0(cm) call.
hook aim_dir f782b9
  pre  d rdx 12
hook aim_set f782d2
  pre  regs
hook aim_new f78368
  pre  w rdx 4
  pre  p r9 0x48
hook bo_release f77983
  pre  regs
# Sub-updates, each (m, float dt /*xmm1*/, bool active /*r8b*/, cfg /*r9*/) unless noted.
# BaseOffset(m, cfg /*rdx*/).
hook swingcam_base f77810
  pre  regs
  pre  m rcx 0x308
  pre  cfg rdx 0x3f8
  post m @rcx 0x308
hook swingcam_fov f75120
  pre  regs
  pre  m rcx 0x308
  post m @rcx 0x308
hook swingcam_x f76160
  pre  regs
  pre  m rcx 0x308
  post m @rcx 0x308
hook swingcam_y f76630
  pre  regs
  pre  m rcx 0x308
  post m @rcx 0x308
hook swingcam_z f76cf0
  pre  regs
  pre  m rcx 0x308
  post m @rcx 0x308
# Pitch(m, dt, active, cfg, bool snap /*[rsp+0x28]*/).
hook swingcam_pitch f75470
  pre  regs
  pre  m rcx 0x308
  pre  snap rsp+0x28 8
  post m @rcx 0x308
# Actor local clock 0x28a5340 at its calls in the StateValue elapsed / set / restart functions 0x3676890 /
# 0x3676910 / 0x3676990 (rax = the actor of handle sv+8): a = actor +0x90 (rate f32, start f64, base f64).
hook sv_clk_e 36768cc
  pre  a rax+0x90 0x18
hook sv_clk_s 367694f
  pre  a rax+0x90 0x18
hook sv_clk_r 36769d2
  pre  a rax+0x90 0x18
# StateValue set 0x3676910(sv, u8 value): the change time written to sv+4 comes from a clock chosen by
# sv+2 (game clock, or an actor's local clock 0x28a5340 via the handle at sv+8).
hook statevalue_set 3676910
  post sv @rcx 8
# Pitch world queries. HeroCameraManager 0x105e120: follow camera is the active camera (al). Pitch clamp
# 0xf739a0(m, pitch xmm1) against camera pitch-limit volumes: result in xmm0, weight/pitch at m+0x2e4.
hook cam_follow_active 105e120
  post regs
hook swingcam_pclamp f739a0
  pre  regs
  post regs
  post w @rcx+0x2e4 8
hook swingcam_roll f75c60
  pre  regs
  pre  m rcx 0x308
  post m @rcx 0x308
# External-camera blend(m, float* block /*rdx*/, cfg /*r8*/, float dt /*xmm3*/).
hook swingcam_blend f73510
  pre  regs
  pre  m rcx 0x308
  pre  blk rdx 0x34
  post m @rcx 0x308
  post blk @rdx 0x34
# HeroStateSwingLocal swing-angle query 0x1339460(swing, float* outE0, float* outDC, 1, 0), called from
# SwingCam::Update while swinging: the whole swing driver at camera time.
hook swingcam_swing 1339460
  pre  swing rcx 0x730
# Current hero state processor / driver (StateMachine getters, many callers; the calls made inside
# SwingCam::Update are the ones between its pre and post records). vt -> class via data/re/vtables.tsv.
hook state_proc 3674340
  post vt  rax 8
hook state_drv 36742d0
  post vt   rax 8
  post f3a8 rax+0x3a8 1
  post f5e8 rax+0x5e8 12
# Camera2::LookCameraMover input (vf16), update A (vf13 body), update B (vf14 body). Shared by every
# LookCameraMover subclass: filter on the vtable (FollowCameraMover vt 0x537ff18). 0x3d8 bytes.
hook mover_input 3345800
  pre  mv rcx 0x3d8
  pre  g img+0xbb50cf8 2
  post mv @rcx 0x3d8
# Mid-function (pre only) inside 0x3345800: al = input gate 0x33612d0; xmm0 = right stick X action value (0x5404c1eb) or 0;
# xmm0 = -(right stick Y action 0x2303f17d) or +-0; mover+0x284/+0x288 after the invert settings.
hook mover_gate 33458a0
  pre  regs
hook mover_act_x 33458e9
  pre  regs
hook mover_act_y 334594b
  pre  regs
hook mover_inv 33459c9
  pre  xy rbx+0x284 8
# Stick to turn speed 0x3361230(stick cfg rcx, hold xmm1, x xmm2, y xmm3, out_x [rsp+0x28], out_y [rsp+0x30]).
hook mover_stick 3361230
  pre  regs
  pre  cfg rcx 0xd0
  post ox [@rsp+0x28] 4
  post oy [@rsp+0x30] 4
hook mover_upd_a 3345320
  pre  regs
  pre  mv rcx 0x3d8
  post mv @rcx 0x3d8
hook mover_upd_b 33454b0
  pre  regs
  pre  mv rcx 0x3d8
  post mv @rcx 0x3d8
# FollowController (HeroCameraManager+0x3a8): update 0xf7ee30(ctrl, dt xmm1, r8b, r9b), block blend 0xf7e8c0
# (ctrl, dt, r8b) and the output to the camera 0xf7be60 (lens FOV, mover offsets 0x3346f00 / pivot 0x3346ea0,
# 0x9bd8a0). 13-float camera blocks at ctrl+0x38/+0x6c/+0xa0/+0xd4/+0x108/+0x170...
hook fc_update f7ee30
  pre  regs
  pre  ret rsp 8
  pre  ctrl rcx 0xed0
  pre  time img+0xc10e6e0 8
  post ctrl @rcx 0xed0
# HeroCameraManager camera settings apply 0x105def0(cm, settings /*rdx*/, may be 0): +8 id, +0x30 / +0x34
# mover pitch limits (deg), +0x38 CameraTargetBlender part (0x3333540), +0x78 Follower part (0x9ab960; +0x80
# Follower on). Callers: selection 0x1062ef0 (cm+0x398) and the override slots 0x1061440 (cm+0x2c0..0x2d0).
hook cam_settings 105def0
  pre  regs
  pre  s rdx 0x100
hook cam_slot 1061440
  pre  regs
  pre  ret rsp 8
# HeroCameraManager API calls the host camera implements (docs/re/swing-camera.md 5a), with the return address:
# input time now / clear, Follower enable, pitch and response overrides, override clear, pitch limits set /
# clear, camera reset.
hook cam_api_inputnow 105f7f0
  pre  regs
  pre  ret rsp 8
hook cam_api_inputclear 1061950
  pre  regs
  pre  ret rsp 8
hook cam_api_enable 1060870
  pre  regs
  pre  ret rsp 8
hook cam_api_pitch 10611f0
  pre  regs
  pre  ret rsp 8
hook cam_api_resp 1061260
  pre  regs
  pre  ret rsp 8
hook cam_api_clear 105c440
  pre  regs
  pre  ret rsp 8
hook cam_api_pitchlim 10614d0
  pre  regs
  pre  ret rsp 8
hook cam_api_pitchlimclr 105c530
  pre  regs
  pre  ret rsp 8
hook cam_api_reset 105f0e0
  pre  regs
  pre  ret rsp 8
# Camera cut 0x105bf70(cm, blend time xmm1, dir r8 (12 bytes), r9b): when the camera system's active camera is
# this one, FollowController::Update(snap, dt 0.01) and a camera-system blend; otherwise dir into a component
# +0x234 and the reset 0x105f0e0. Called by hero states on zip transitions.
hook cam_cut 105bf70
  pre  regs
  pre  ret rsp 8
  pre  dir r8 12
# CameraTargetBlender (0x130) update 0x33343f0(blender, out, target, r9b) from the batch 0x3333460; +0x48 is the
# pivot target 0x3333780 returns. am = the owner actor's matrix, tgt = the CameraTarget's vtable pointer. The
# mid-function hooks take the engine reads right after each call: State_Dt (xmm0), target vf 0x50 position,
# vf 0x58 matrix, vf 0x60 vector; in the tracking step 0x3334c70 vf 0x98 offset, vf 0x58 matrix, vf 0x60 vector,
# vf 0x68 velocity.
hook ctb_update 33343f0
  pre  regs
  pre  b rcx 0x130
  pre  am [[rcx+0x10]] 0x40
  pre  tgt r8 8
  post b @rcx 0x130
  post out @rdx 12
hook ctb_dt 3334421
  pre  regs
hook ctb_p 333457d
  pre  p rsp+0x30 12
hook ctb_m 3334598
  pre  m rsp+0x60 0x30
hook ctb_v 33346c3
  pre  v rax 12
hook ctb_o 3334ce6
  pre  o rsp+0x100 12
hook ctb_m2 3334d30
  pre  m rsp+0x110 0x40
hook ctb_v2 3334d6b
  pre  v rax 12
hook ctb_vel 3335651
  pre  v rsp+0xf0 12
# CameraTargetBlender setters called by hero code (rcx = blender; arguments in xmm1 / xmm2 / dl / r9b): up targets
# 0x3333e10 and their reset 0x3333e30, forward reset 0x3333d50, overrides 0x3333e60 / 0x3333e90, lead 0x3333eb0 /
# 0x3333f10, reset on cross 0x3333f70, position 0x3333fc0 (p), signed axes 0x3333fd0, catch-up 0x3333fe0, snap
# 0x3334000.
hook ctb_s_e10 3333e10
  pre  regs
hook ctb_s_e30 3333e30
  pre  regs
hook ctb_s_d50 3333d50
  pre  regs
hook ctb_s_e60 3333e60
  pre  regs
hook ctb_s_e90 3333e90
  pre  regs
hook ctb_s_eb0 3333eb0
  pre  regs
hook ctb_s_f10 3333f10
  pre  regs
hook ctb_s_f70 3333f70
  pre  regs
hook ctb_s_fc0 3333fc0
  pre  regs
  pre  p rdx 12
hook ctb_s_fd0 3333fd0
  pre  regs
hook ctb_s_fe0 3333fe0
  pre  regs
hook ctb_s_000 3334000
  pre  regs
# FollowCameraMover config swap 0x3346f60(mover, cfg; null = the mover's own +0x140), called by the mover config
# choice 0x1062c30 (reset 0x105f0e0, 0x10665a0).
hook mv_cfgswap 3346f60
  pre  regs
  pre  ret rsp 8
# Mover stick config choice 0x1062c30 at the end of the main branch: rbp the choice, r15 the mover, rsi cm, rbx
# [[cm+0x78]+0x128], refs the SharedHeroConfig stick config refs +0x280.. (0x20 each).
hook mv_sel 1062dc8
  pre  regs
  pre  f128 rbx+0x68 4
  pre  mode rsi+0x788 4
  pre  f1303 rsi+0x1303 1
  pre  f3a0 rsi+0x3a0 1
  pre  cur r15+0x50 8
  pre  refs [r14+0x48]+0x280 0x120
# 0x1062ef0 after the getters: al wingsuit flag, cl swing state, esi mode, rbx / r12 / r13 / r14 / r15 the comp /
# airborne / mode 2 / wingsuit / swing assets, gnd the ground asset (0x107d9e0), comp [[cm+0x78]+0x120]+0x68, refs
# the asset references +0x140..+0x260 of [[cm+0x78]+0x80]+0x48.
hook cam_sel 1062fb0
  pre  regs
  pre  gnd rsp+0x68 8
  pre  comp [rsp+0x60]+0x68 4
  pre  refs [[[rdi+0x78]+0x80]+0x48]+0x140 0x128
hook fc_blend f7e8c0
  pre  regs
  pre  ctrl rcx 0xed0
  post ctrl @rcx 0xed0
hook fc_out f7be60
  pre  ctrl rcx 0xed0
# FollowController late update 0xf7f6d0(ctrl, dt xmm1), from the mover offset step 0x33435d0 (HeroCameraManager
# vf31): camera object vf 0x80 / vf 0x120 matrices, mode 3 / 5 module vf 0x10, Blend(0, 0), Output.
hook fc_late f7f6d0
  pre  regs
  pre  ctrl rcx 0xed0
  post ctrl @rcx 0xed0
hook fc_late80 f7f6f8
  pre  m rsp+0x80 0x40
hook fc_late120 f7f70c
  pre  m rsp+0x40 0x40
# Perch late update 0xf7ab40 (mode 3 module vf 0x10): entity points of 0x3536b80 (a) / 0x3536740 (b); pl_comp
# fires when 0xf7bbf0 finds an actor with component 0xba9e3a0; 0xf7b490 animation offsets (out rdx); pl_stand
# fires when the actor of module+0x18 is live with [+0x68] == 0.
hook pl_ab f7ac04
  pre  a rbp+0x30 12
  pre  b rbp+0x20 12
hook pl_comp f7adcb
  pre  regs
hook pl_anim f7b490
  pre  regs
  post out @rdx 12
hook pl_stand f7b1cc
  pre  regs
# FollowController steps of 0xf7ee30: 0xf7cd10 / 0xf7d710 (mode change, al = result) and 0xf7f790 (before the
# blend, dt xmm1, r8b).
hook fc_cd10 f7cd10
  pre  regs
  pre  ctrl rcx 0xed0
  post regs
  post ctrl @rcx 0xed0
# Mode selection inputs. ms_a after the macro / tracker / state queries: r14 = 0xf31060, r15 = 0xf30ee0, dil =
# 0x119e2a0(state, 8), rsp+0x34.. the query bytes, rsp+0xa0 / +0xb8 the ground drag flags, HeroMacroState bits.
# ms_b after the manager queries (bpl aim, r13b / r14b / r15, rsp+0x3d.. +0x40, the config getters' holder
# [HeroConfigManager+0x48]+0xb00..). ms_vol: camera volume 0x9bcef0 config vf 0x50 (rax). ms_wpn: weapon vf 0x428 (al). ms_bd / ms_be: blend table of
# the mode change 0xf7da10 (data, then each entry).
hook ms_a f7cefc
  pre  regs
  pre  s rsp+0x30 0x18
  pre  a0 rsp+0xa0 0x20
  pre  mac r12+0x4c 4
hook ms_b f7d102
  pre  regs
  pre  s rsp+0x30 0x18
  pre  h [rsi+0x48]+0xb00 0x300
hook ms_vol f7d465
  pre  regs
hook ms_wpn f7d13d
  pre  regs
hook ms_bd f7da57
  pre  regs
  pre  d rax 0x58
hook ms_be f7db1a
  pre  regs
  pre  e rax 0x28
hook fc_d710 f7d710
  pre  regs
  pre  ctrl rcx 0xed0
  post regs
  post ctrl @rcx 0xed0
hook fc_f790 f7f790
  pre  regs
  pre  ctrl rcx 0xed0
  post ctrl @rcx 0xed0
# 0xf7f790 after Normalize(component+0x60c): q = component 0x35137d0 quaternion, tgt = the normalized vector.
hook fc_f790_in f7f807
  pre  q rbp-0x10 16
  pre  tgt rsp+0x40 12
# 0xf7f790 pivot modes 1 / 2: HeroCameraManager vf 0x120 matrix (mode 2 at f7f8ea, mode 1 at f7fb5b); mode 1:
# component (rsi) +0x2d4 / +0x3c4 / +0x304 when pivot_from follows it, pivot_from before (pv_xf_in) and after
# (pv_xf, rax) 0x3533c10.
hook pv_cam2 f7f8ea
  pre  m rbp-0x50 0x40
hook pv_cam1 f7fb5b
  pre  m rbp-0x50 0x40
hook pv_comp f7fabb
  pre  p rsi+0x2d4 12
  pre  a rsi+0x3c4 12
  pre  b rsi+0x304 12
hook pv_xf_in f7fb22
  pre  f rdi+0xe0c 12
hook pv_xf f7fb3a
  pre  r rax 12
# 0xf7c1c0 after camera object vf 0x120: the matrix whose inverse rotates the pivot vector.
hook fc_pivot_m f7c1fa
  pre  m rbp-0x29 0x40
# 0xf7ee30 game reads: clock delta and time scale (dt = clock / scale); al = r8b || GameLoadSystem vf17; rax = position checked against ctrl+0xe6c (0x29ba760);
# on a mode change the default block ctrl+0x170 filled from the config, then rax = handle ctrl+0xdc8 resolved.
hook fc_load f7ee82
  pre  regs
  pre  clock img+0xc10e6e8 8
  pre  clock_ui img+0xc10e700 8
  pre  scale img+0x9f97430 4
hook fc_pos f7ef5a
  pre  p rax 12
hook fc_b170 f7f1f9
  pre  b rdi+0x170 0x34
hook fc_dc8 f7f1fe
  pre  regs
# Mode 1 module 0xf72ea0 (ctrl+0x878, active only): rcx = the resolved component (or 0; v = +0x2fc used when
# fl & 1), h = module+0x28 after the handle refresh; rax = the config block given to 0xf7b8b0.
hook m1_comp f72f3f
  pre  regs
  pre  v rcx+0x2fc 4
  pre  fl rcx+0x76e 1
  pre  h rbx+0x28 4
hook m1_cfg f7306b
  pre  cfg rax 0xe0
# Camera block from config 0xf7b8b0(block, cfg a /*rdx*/, cfg b /*r8, may be 0*/, t /*xmm3*/).
hook fc_blockcfg f7b8b0
  pre  regs
  pre  a rdx 0xe0
  pre  b r8 0xe0
  post blk @rcx 0x34
# HeroCameraManager queries 0x105e020 on the camera handles cm+0x1a8 / cm+0x1ac (al = result); they gate the
# FollowController blend springs.
hook cam_q1a8 105e270
  pre  regs
  post regs
hook cam_q1ac 105e100
  pre  regs
  post regs
# Concrete FollowCameraMover vf 0x68 0x9999c0 (0x99ab50 up change, 0x3345320, camera FOV) and vf 0x70 0x999a50
# (0x33454b0, snapped matrix adjust). cam = camera transform object [[mv+0x10]]: matrix at +0, scale at +0x70.
hook mover_frame_a 9999c0
  pre  regs
  pre  mv rcx 0x3d8
  pre  cam [[rcx+0x10]] 0x80
  pre  clk img+0xc10e6f4 4
  pre  clkb img+0xc10e708 4
  post mv @rcx 0x3d8
  post cam [[@rcx+0x10]] 0x80
hook mover_frame_b 999a50
  pre  regs
  pre  mv rcx 0x3d8
  pre  cam [[rcx+0x10]] 0x80
  post mv @rcx 0x3d8
  post cam [[@rcx+0x10]] 0x80
# 0x3345320 after camera object vf 0xa0: the quaternion the basis (+0x210) is multiplied by.
hook upd_q 33453a0
  pre  q rax 16
# Gyro input vf 0x90 0x3342920 (only reached with setting 0x26 or global 0x14c200750).
hook mover_gyro_in 3342920
  pre  regs
# Camera FOV setter 0x2983b20(lens rcx, fov xmm1): lens+0x74 = max(fov, 0.001) when finite and in (1e-4, pi).
hook fov_set 2983b20
  pre  regs
  pre  lens rcx 0x80
  post lens @rcx 0x80
# FollowCameraMover vf 0x98: turn speed (+0x2d4/+0x2d8) toward the target speed (xmm2, xmm3); dt comes from
# the enclosing mover_upd_b.
hook mover_turn 3342c50
  pre  regs
  pre  mv rcx 0x3d8
  post mv @rcx 0x3d8
# FollowCameraMover 0x3345fc0: integrates the turn speed into yaw/pitch (+0x2cc/+0x2d0), dt in xmm2.
hook mover_integrate 3345fc0
  pre  regs
  pre  mv rcx 0x3d8
  post mv @rcx 0x3d8
# Mid hooks in 0x3345fc0/0x3346710: gyro gate reached when setting 0x26 or global 0x14c200750 is on;
# rax at 0x3346754 = CameraRotationLimiterBase component of the camera (0 when absent).
hook mover_gyro 334619f
  pre  regs
hook mover_limiter 3346754
  pre  regs
# vf 0xb0 0x33433e0: rotation from yaw/pitch; the mid hook reads the matrix passed to 0x2cf64f0.
hook mover_rot 33433e0
  pre  regs
  pre  mv rcx 0x3d8
hook mover_rot_out 33434eb
  pre  rot rbp-0x49 0x24
# FollowCameraMover vf 0x78 0x3345550: one camera step (dt xmm2, fov xmm3): stick config refresh, stick speed,
# modifiers, turn, integrate, rotation.
hook mover_step 3345550
  pre  regs
  pre  mv rcx 0x3d8
  pre  cfg [rcx+0x50] 0xd0
  post mv @rcx 0x3d8
# vf 0xa0 0x3343200: refreshes the stick config copy (+0x70) from the source config: mover vf 0x58
# (0x3344290, a component's config) or +0x50; mover_cfg_src dumps the one chosen.
hook mover_cfg 3343200
  pre  regs
  pre  mv rcx 0x3d8
  post mv @rcx 0x3d8
hook mover_cfg_src 334322b
  pre  cfg rdi 0xd0
# FollowCameraMover vf 0xe8 0x999ae0: FollowModifier driver (sorts the camera's modifiers, runs vf 0x50 on each,
# turns their target yaw/pitch into mod_vx/mod_vy/mod_w). fc = frame counter, t = game time.
hook mover_mods 999ae0
  pre  regs
  pre  dt rsp+0x28 4
  pre  mv rcx 0x3d8
  pre  fc img+0xc10e708 4
  pre  t img+0xc10e6e0 8
  pre  clk img+0xc10e6f4 4
  post mv @rcx 0x3d8
# 0x3347190: once per frame basis *= QuatToMat(camera object vf 0xa0); q is that quaternion.
hook mover_basis_q 33471ca
  pre  q rax 16
# vf 0xd8 0x3343c00: pivot point (followed position 0x3333780 + offset 0x300 in the camera object's matrix).
hook mover_pivot 3343c00
  pre  regs
  pre  mv rcx 0x3d8
  post p @rdx 12
hook mover_pivot_in 3343c42
  pre  tp rsp+0x20 12
  pre  m rsp+0x40 0x40
# FollowModifierFollower vf 0x50 0x9aa660 (ctx = rdx, 0xd0 bytes) and the values it reads from the game:
# state (al after 0x3603d40), hero velocity (camera object vf 0x68), up vector, target object and matrix,
# the component check in 0x9abdf0 (reached when its vf 0x60 returned true).
hook mod_follower 9aa660
  pre  regs
  pre  mod rcx 0x510
  pre  ctx rdx 0xd0
  post mod @rcx 0x510
  post ctx @rdx 0xd0
  post regs
hook fol_state 9aa7a6
  pre  regs
hook fol_vel 9aa87f
  pre  vel rax 12
hook fol_up 9aa9cd
  pre  up rax 12
hook fol_tgt 9aaeba
  pre  tgt rbx+0x20 0x20
  pre  m rbp-0x60 0x40
hook fol_cmp_on 9abe6f
  pre  regs
# FollowModifierTargetFacing vf 0x50 0x9ad3c0 (called by the Follower and TargetSettle); tf_gls = al stored to
# +0x1bf (GameLoadSystem vf17 result).
hook mod_tfacing 9ad3c0
  pre  regs
  pre  mod rcx 0x2e0
  pre  ctx rdx 0xd0
  pre  gdt img+0xc10e6e8 8
  post mod @rcx 0x2e0
  post ctx @rdx 0xd0
  post regs
# TargetFacing type 8 (0x9ae260 case 0x9aedc1): reached only when the entity resolved and the bone index is
# >= 0; p = bone position (0x36b0b70 result), obj = matrix of the object [[+0x10]].
hook tf8_pos 9aedf6
  pre  p rsp+0x50 12
  pre  obj [[rbx+0x10]] 0x40
hook tf_gls 9ad444
  pre  regs
# 0x9ae260 target type 1 with +0x1c1: camera object vf 0xa0 quaternion rotating +0x60.
hook tft_q 9ae366
  pre  q rax 16
hook mod_tf_target 9ae260
  pre  regs
  pre  mod rcx 0x2e0
  pre  ctx rdx 0xd0
  post mod @rcx 0x2e0
  post ctx @rdx 0xd0
  post regs
hook mod_tf_move 9af8d0
  pre  regs
  pre  mod rcx 0x2e0
  pre  ctx rdx 0xd0
  post mod @rcx 0x2e0
  post ctx @rdx 0xd0
  post regs
hook mod_tf_move2 9b0010
  pre  regs
  pre  mod rcx 0x2e0
  pre  ctx rdx 0xd0
  post mod @rcx 0x2e0
  post ctx @rdx 0xd0
  post regs
# FollowModifierTargetSettle vf 0x50 0x9b0430.
hook mod_tsettle 9b0430
  pre  regs
  pre  mod rcx 0x2e0
  pre  ctx rdx 0xd0
  post mod @rcx 0x2e0
  post ctx @rdx 0xd0
  post regs
# TargetSettle: camera object vf 0x68 velocity.
hook set_vel 9b0561
  pre  vel rax 12
# Mover vf 0xb8 0x3343510 (position chain): m is the camera matrix [[mv+0x10]] the offsets are rotated by.
hook mover_pos 3343510
  pre  regs
  pre  mv rcx 0x3d8
  pre  m [[rcx+0x10]] 0x40
  pre  collide rsp+0x28 1
  post mv @rcx 0x3d8
# CameraCollisionBase vf 0x50 0x3349f90: scales the camera offset by the world query result.
hook coll 3349f90
  pre  regs
  pre  comp rcx 0x78
  pre  piv r8 12
  pre  woff r9 12
  pre  out [rsp+0x28] 12
  pre  scale [rsp+0x30] 4
  pre  f364 rsp+0x48 4
  pre  gdt img+0xc10e6e8 8
  post comp @rcx 0x78
  post out [@rsp+0x28] 12
  post scale [@rsp+0x30] 4
# vf 0x60 0x334a440: the world query; d2 and d1 are the distances it returns, line = CameraCollisionLine samples
# (+0xb8..+0x2c8) read by vf 0x68 0x334c4c0.
hook coll_query 334a440
  pre  regs
  pre  comp rcx 0x78
  pre  ext rcx+0x74 0x44
  post comp @rcx 0x78
  post d2 [@rsp+0x30] 4
  post d1 [@rsp+0x38] 4
  post line @rcx+0xb8 0x210
# CameraCollisionLine vf 0x58 0x334bcd0 (GetMaxAvailableDistance)(line, from rdx, dir r8, margin xmm3, &a, &b,
# filter, min distance): ext = +0x74 enabled .. +0xb0 / +0xb4 sweep radii. Its sphere sweeps 0x2c00950(world,
# filter, from r8, to r9, radius) return a result (rax, null = none); cq_n = hit count, cq_pos / cq_flags = hit rdx.
# a and b are read in the caller (coll_query d2 / d1): the query reuses its stack argument slots once a sweep hits.
hook cq_line 334bcd0
  pre  regs
  pre  ext rcx+0x74 0x44
  pre  line rcx+0xb8 0x210
  pre  from rdx 12
  pre  dir r8 12
  pre  mind rsp+0x40 4
  post line @rcx+0xb8 0x210
hook cq_sweep 2c00950
  callers 334bcd0-334c4b4
  pre  regs
  pre  a r8 12
  pre  b r9 12
  pre  r rsp+0x28 4
  post regs
hook cq_n 2bf18b0
  callers 334bcd0-334c4b4
  post regs
hook cq_pos 2bf1a40
  callers 334bcd0-334c4b4
  pre  regs
  post p rax 12
hook cq_flags 2bf1880
  callers 334bcd0-334c4b4
  pre  regs
  post regs
# 0x29838f0 result (xmm0) used for the collision decay rate.
hook coll_spd 334a1a8
  pre  regs
# HeroCameraManager batch C: copies the camera component's world matrix into cm+0x1c0 (final pose).
hook cam_final 105a760
  post mat [@rcx]+0x1c0 64
# Mode 2 (wall crawl) module 0xf7a640: up-check hit position, the vf 0x78 matrix read twice, the positions
# A (rsp+0x50) and B (rsp+0x40) and cm+0x307, and the up volume request 0xf7cac0 (writes ctrl+0xdd8 / 0xddc).
hook m2_hit f7a8c3
  pre  h rax 12
hook m2_m1 f7a8ec
  pre  m rax 0x24
hook m2_m2 f7a94e
  pre  m rax 0x24
hook m2_ab f7a9bf
  pre  regs
  pre  f r12+0x307 1
  pre  a rsp+0x50 12
  pre  b rsp+0x40 12
hook m2_vol f7cac0
  pre  regs
  post k @rcx+0xdd8 8
# Mode 6 / 7 module 0xf71640 (0xf71740): module +0x68..+0x97 after the queries, the vf 0x80 matrix, and +0xe8 at
# the end of 0xf71740.
hook m6_q f71a69
  pre  q rdi+0x68 0x30
hook m6_mat f71c73
  pre  m rax 0x40
hook m6_end f71e30
  pre  e8 rdi+0xe8 1
# 0xf7f790 pivot mode 5: 0x3533c10 result for ctrl+0xe18.
hook pv_e18 f7fcd6
  pre  r rax 12
# SwingCam X offset 0xf76160, wingsuit without swinging: the glide component (0xb2600d0) fields read by
# 0x143cac0 (+0x530 / +0x538), 0x143cd00 (+0x560), 0x143cbc0 (+0x770) and 0x143ccf0 (+0x774).
hook swx_glide f763c8
  pre  v rax+0x530 12
  pre  t rax+0x560 4
  pre  s rax+0x770 8
# Mode 3 (WallPerch) module 0xf7b800: m3_ok fires when the activation query succeeds (component +0x68 == 0);
# m3_pos is the 0x35365e0 result passed to the up volume request.
hook m3_ok f7b830
  pre  regs
hook m3_pos f7b86f
  pre  p rsp+0x20 12
# Mode 0xf AimMode module 0xf71040 after its config choice (0xf71288): rbx = chosen block config, rsi = the camera
# config it belongs to (rbx - rsi = 0x2f8: spring gain -1, rate 1). Not reached on the 0x100000 path (0xf70d40).
hook aim_sel f71288
  pre  regs
# Camera effects on the camera actor's transform: component batches registered by 0x8fc30 (CameraRollEffect,
# 0x88 bytes) and 0x8fad0 (CameraPitchEffect, 0x70 bytes); rcx = component pointer array, edx = count, apply
# xmm2 = dt. Remove multiplies the transform by the inverse of the stored quaternion, apply steps the springs and
# multiplies by the new one. c = the first component, m = its actor's transform ([[c+0x10]], 0x40).
hook fx_roll_rm 9bdd90
  pre  regs
  pre  c [rcx] 0x88
  pre  m [[[rcx]+0x10]] 0x40
  post m [[[@rcx]+0x10]] 0x40
hook fx_roll 9bdfb0
  pre  regs
  pre  c [rcx] 0x88
  pre  m [[[rcx]+0x10]] 0x40
  post c [@rcx] 0x88
  post m [[[@rcx]+0x10]] 0x40
hook fx_pitch_rm 9bd370
  pre  regs
  pre  c [rcx] 0x70
  pre  m [[[rcx]+0x10]] 0x40
  post m [[[@rcx]+0x10]] 0x40
hook fx_pitch 9bd580
  pre  regs
  pre  c [rcx] 0x70
  pre  m [[[rcx]+0x10]] 0x40
  post c [@rcx] 0x70
  post m [[[@rcx]+0x10]] 0x40
# Second roll spring setter (+0x64 target, +0x6c/+0x70/+0x74), from 0x9b4ff0 only.
hook fx_roll2 9be3a0
  pre  regs
# Effect spring gate: 0x2983a60(component 0xbae3190 of the camera actor, 1); false snaps the spring to its target.
hook fx_active 2983a60
  callers 9bd5a0-9bd81e 9be210-9be2be
  post regs
# FollowController pivot setters (pivot_mode +0xdfc, called by hero states with the controller in rcx):
# 0xf7de20 (mode argument), 0xf7dfa0 / 0xf7e040 (mode 2), 0xf7e220 (mode 1), 0xf7e360 (mode 0), 0xf7e4b0 (mode 0
# with its default spring; also from 0xf7f790), 0xf7e5f0 (mode 5). ret = return address; p = +0xdfc..+0xe58.
hook fc_piv_de20 f7de20
  pre  regs
  pre  ret rsp 8
  post p @rcx+0xdfc 0x5c
hook fc_piv_dfa0 f7dfa0
  pre  regs
  pre  ret rsp 8
  post p @rcx+0xdfc 0x5c
hook fc_piv_e040 f7e040
  pre  regs
  pre  ret rsp 8
  post p @rcx+0xdfc 0x5c
hook fc_piv_e220 f7e220
  pre  regs
  pre  ret rsp 8
  post p @rcx+0xdfc 0x5c
hook fc_piv_e360 f7e360
  pre  regs
  pre  ret rsp 8
  post p @rcx+0xdfc 0x5c
hook fc_piv_e4b0 f7e4b0
  pre  regs
  pre  ret rsp 8
  post p @rcx+0xdfc 0x5c
hook fc_piv_e5f0 f7e5f0
  pre  regs
  pre  ret rsp 8
  post p @rcx+0xdfc 0x5c
# Override cameras: 0x1060630 (FollowModifierTargetFacing in override slot r8d, cm+0x220 + 4*slot) and 0x1060ae0
# (slot 0); while one is live, 0x105e120 (follow_active) is false. Callers (stack) to find who creates them in
# the traversal states.
hook cm_ovr_tf 1060630
  pre  regs
  pre  stk rsp 0x200
  pre  desc r9 0x80
hook cm_ovr 1060ae0
  pre  regs
  pre  stk rsp 0x200
  pre  desc r9 0x80
# The other override slot writers: 0x105fce0 (aim contexts, e.g. SwingCam's "Aim Context Wall Run"), 0x1060330,
# 0x10604f0.
hook cm_ovr_ctx 105fce0
  pre  regs
  pre  stk rsp 0x200
  pre  desc r9 0x80
hook cm_ovr_330 1060330
  pre  regs
  pre  stk rsp 0x200
  pre  desc r9 0x80
hook cm_ovr_4f0 10604f0
  pre  regs
  pre  stk rsp 0x200
  pre  desc r9 0x80
# Slingshot camera (HeroStateSlingshotPlant OnEnter 0x1311330, OnExit 0x1311690): hold 0x105c230 -> 0x1063030
# (cm+0x310 moving-surface handle), blend-in 0x1311d50: block read 0xf7dd50 (r8 = the aim-context asset object),
# e40 setter 0xf7def0, block push 0xf7ddf0 (rdx = the block); blend-out 0xf7bf50 (delay [rsp+0x28]).
hook cam_hold 1063030
  pre  surf rcx+0x310 4
hook cam_aimblock f7dd50
  pre  cfg r8 0xe0
hook cam_e40 f7def0
  pre  regs
hook cam_aimpush f7ddf0
  pre  regs
  pre  blk rdx 0x34
hook cam_e40out f7bf50
  pre  regs
  pre  delay rsp+0x28 4
