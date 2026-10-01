# HeroStateZipToWall (processor 0x5f0, vtable 0x5464f68) and HeroStateZipToWallLocal (driver 0x410, vtable
# 0x54650f0), docs/re/pointlaunch.md section 6b. The base parts they call are in launch.spec.
#
# Processor reset vf10, OnEnter vf11 with its surface frame 0x13b2630, vf27, the anim event vf31, the motion
# vf32 and its warp 0x13a32d0, the phase change vf34, the normal query vf40 and the planted arrival vf41.
hook pz_reset 13b1f70
  pre  proc  rcx 0x5f0
  post proc  @rcx 0x5f0
hook pz_enter 13b1fb0
  pre  regs
  pre  proc  rcx 0x5f0
  pre  td    rdx 0xb4
  pre  hero  [[rcx+0x10]] 64
  post proc  @rcx 0x5f0
hook pz_frame 13b2630
  pre  proc  rcx 0x5f0
  post m     @rdx 64
hook pz_fpath 29e7250
  callers 13b2991-13b2992
  pre  regs
  pre  path  rcx 0x90
  pre  pos   r8 12
  post pt    @rdx 12
  post t     @r9 4
hook pz_ftan 310f410
  callers 13b29aa-13b29ab
  pre  regs
  post tan   @rdx 12
hook pz_vf27 13b2360
  pre  proc  rcx 0x5f0
  post proc  @rcx 0x5f0
hook pz_event 13b2310
  pre  regs
  pre  proc  rcx 0x5f0
  post proc  @rcx 0x5f0
hook pz_erange 3257000
  callers 13b2335-13b2336
  pre  regs
  post regs
hook pz_motion 13b20d0
  pre  regs
  pre  proc  rcx 0x5f0
  pre  hero  [[rcx+0x10]] 64
  post proc  @rcx 0x5f0
  post comp  [[@rcx+0xf0]+0xf0]+0xea0 0x18
# Warp 0x13a32d0(p, dt xmm1, frame r8, end xmm3): its layer 0 instance, layer time, whole-clip and remaining
# root deltas, the planted target vf+0xc0 and the mover outputs. Called by vf32 0x13b20d0 only.
hook pz_warp 13a32d0
  pre  regs
  pre  proc  rcx 0x5f0
  pre  m     r8 64
  pre  hero  [[rcx+0x10]] 64
  pre  gvel  [[rcx+0xf0]+0x50]+0x54c 12
  pre  gpose [[rcx+0xf0]+0x50]+0x5b4 0x1c
hook pz_winst 28b6720
  callers 13a3376-13a3377
  post inst  rax+0x3f0 0x18
hook pz_wtime 28cc750
  callers 13a3383-13a3384
  post regs
hook pz_wclip 28cbcf0
  callers 13a3585-13a3586
  post d     @rdx 0x30
hook pz_wrest 28cbdd0
  callers 13a35a2-13a35a3
  pre  regs
  pre  stk   rsp 0x28
  post d     @r8 0x30
hook pz_wplant 139b230
  callers 13a37c5-13a37c6
  post m     @rdx 64
hook pz_wup 3509be0
  callers 13a3a39-13a3a3a 13a3dd2-13a3dd3
  pre  up    rdx 12
hook pz_wset 3514690
  callers 13a3a4b-13a3a4c 13a3de4-13a3de5
  pre  ret   rsp 8
  pre  vel   rdx 12
  pre  basis r8 0x24
# 0x13a3a90(p, dt, frame r8 or null): the late root motion, shared with the base fly phase (vf32 0x139c090).
hook pz_late 13a3a90
  pre  regs
  pre  proc  rcx 0x540
  pre  m     r8 64
  pre  hero  [[rcx+0x10]] 64
hook pz_ltime 28cc750
  callers 13a3b01-13a3b02
  post regs
hook pz_lroot 28cbd60
  callers 13a3b2f-13a3b30
  pre  regs
  post d     @rdx 0x30
hook pz_lpos 29ba760
  callers 13a3c2c-13a3c2d
  post p     rax 12
hook pz_change 13b2160
  pre  regs
  pre  proc  rcx 0x5f0
  post proc  @rcx 0x5f0
hook pz_ctip 3673d20
  callers 13b2184-13b2185
  post regs
hook pz_cdone 3673dc0
  callers 13b2192-13b2193
  post regs
hook pz_normal 13b21f0
  pre  regs
  pre  proc  rcx 0x5f0
  post n     @rdx 12
hook pz_isa 29ba530
  callers 13b222e-13b222f
  post regs
hook pz_plant 13b2450
  pre  proc  rcx 0x5f0
  pre  m154  [[rcx+0xf0]+0xf8]+0x154 4
  post proc  @rcx 0x5f0
  post m154  [[@rcx+0xf0]+0xf8]+0x154 4
#
# Driver reset vf10, OnEnter vf11, CheckTransitions vf12 with its TM calls, OnExit vf13.
hook zd_reset 13b2c70
  pre  drv   rcx 0x410
  post drv   @rcx 0x410
hook zd_enter 13b2cc0
  pre  regs
  pre  drv   rcx 0x410
  pre  td    rdx 0xb4
  post drv   @rcx 0x410
  post c308  [[@rcx+0x128]+0x108]+0x308 1
  post c866  [[@rcx+0x128]+0x108]+0x866 1
hook zd_check 13b2dc0
  pre  regs
  pre  drv   rcx 0x410
  post regs
  post drv   @rcx 0x410
hook zd_cproc 29bd7b0
  callers 13b2dde-13b2ddf
  post f     rax+0x5ec 2
hook zd_cdone 3673dc0
  callers 13b2e0a-13b2e0b
  post regs
hook zd_wallrun 1127070
  callers 13b2eda-13b2edb
  pre  regs
  pre  stk   rsp 0x28
  pre  dir   r8 12
  post regs
hook zd_crawl540 1123dc0
  callers 13b2f18-13b2f19
  pre  regs
  post regs
hook zd_crawl530 1123360
  callers 13b2f58-13b2f59
  pre  regs
  pre  stk   rsp 0x40
  post regs
hook zd_exit 13b2f90
  pre  drv   rcx 0x410
  post drv   @rcx 0x410
#
# HTM vf131 0x111e330(tm, flags): the wall spot transition that requests ZipToWall (vf132 0x111ea60 for
# LedgePath curves). Its target entry, input tests and the request.
hook zt_131 111e330
  pre  regs
  post regs
hook zt_entry 11490d0
  callers 111e3b3-111e3b4
  post regs
  post e     rax 0x48
hook zt_btn 1048c30
  callers 111e3d2-111e3d3
  pre  regs
  post regs
hook zt_bind 381260
  callers 111e3ed-111e3ee
  post regs
hook zt_held 1056910
  callers 111e402-111e403
  pre  regs
  post regs
hook zt_buf 1056720
  callers 111e42e-111e42f
  pre  regs
  post regs
hook zt_gate 1139300
  callers 111e43a-111e43b
  post regs
hook zt_132 111ea60
  pre  regs
  post regs
#
# GatherZipToWallMarkupTarget 0x1146e20: every ZipToWallMarkup candidate (component from 0x29bd7b0 in its loop:
# entity flags, position, range fields +0x5c..+0x6a) and the view inputs and wall target it leaves.
hook zm_gather 1146e20
  pre  view  rcx+0x84 0x50
  pre  fov   rcx+0x144 4
  post tgt   @rcx+0x143a0 0x48
hook zm_comp 29bd7b0
  callers 1146fdf-1146fe0
  post comp  rax+0x50 0x20
  post ent   [rax+0x10]+0x10 1
  post pos   [[rax+0x10]]+0x30 12
# HTM vf130 0x111de10 (floor / ceiling / slope ZipToWall from the zip targeting's perch record 0x11488b0).
hook zt_130 111de10
  pre  regs
  post regs
hook zt_fentry 11488b0
  callers 111de6e-111de6f
  post regs
  post e     rax 0x130
