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
  post proc   @rcx 0x1c0
# vf23 motion setup(this, HeroSlingData* rdx)
hook zip_setup 1391670
  pre  regs
  pre  proc   rcx 0x1c0
  pre  sling  rdx 0x78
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
# vf26 facing(this, Vec3* out)
hook zip_facing 1391ee0
  pre  regs
  pre  proc   rcx 0x1c0
  post out    @rdx 12
# after the mover step (this, dt /*xmm1*/) and vf27 (this, dt /*xmm1*/)
hook zip_after_move 1393a70
  pre  regs
  pre  proc   rcx 0x1c0
  post proc   @rcx 0x1c0
hook zip_vf27 1392010
  pre  regs
  pre  proc   rcx 0x1c0
  post proc   @rcx 0x1c0
# Driver OnEnter(this, TransitionData* rdx)
hook zip_d_enter 1394260
  pre  regs
  pre  drv    rcx 0x318
  pre  td     rdx 0x100
  pre  xform  [[rcx+0x10]] 64
  post drv    @rcx 0x318
# Driver CheckTransitions(this) -> bool. Time in state = (float)(actor clock - state+0xe0), actor clock =
# (game time - actor+0x98) * actor+0x90 + actor+0xa0.
hook zip_check 1394750
  pre  regs
  pre  drv    rcx 0x318
  pre  gtime  img+0xc10e6e0 8
  pre  aclock [rcx+0x10]+0x90 0x18
  post regs
  post drv    @rcx 0x318
# WebZipExitVelocity(actor, Vec3* outVel, float* outRiseG, float* outFallG, float* outLockout /*[rsp+0x28]*/,
# Params* /*[rsp+0x30]*/, float* outTTP /*[rsp+0x38]*/). rbx = the driver when called from CheckTransitions.
hook zip_exitvel 1395cd0
  pre  regs
  pre  params [rsp+0x30] 0x34
  pre  dir    [[rsp+0x30]+0x10] 12
  pre  pos    [[rcx]]+0x30 12
  pre  mover  [[rbx+0x128]+0xf8]+0x2d0 0x180
  post regs
  post vel    @rdx 12
  post riseg  @r8 4
  post fallg  @r9 4
  post lockout [@rsp+0x28] 4
  post ttp    [@rsp+0x38] 4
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
# Driver collision probes (this) and batch A (timer + probes).
hook zip_probes 1396a30
  pre  regs
  pre  drv    rcx 0x318
  pre  xform  [[rcx+0x10]] 64
  post drv    @rcx 0x318
# Transition into web zip from air/swing states (tm, flags, ...) and the targeting query it uses.
hook zip_tm_webzip 111b670
  pre  regs
  post regs
hook zip_target_query 1148ac0
  pre  regs
  post regs
  post entry  rax 0x130
