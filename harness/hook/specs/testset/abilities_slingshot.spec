# Slingshot driver HeroStateSlingshotPlantLocal (0x190): charge 0x13129f0, CheckTransitions 0x1311540, launch
# 0x1311f20 (port/abilities/slingshot.cpp, tests/abilities/slingshot_test.cpp). Hooks shared with zip.spec and
# state-machine.spec keep their names and dump lines.
# input: [TM+0x60] up to the action flags (0x1056910 reads +0x48 hash map, +0xa40 + slot*0x78 flags,
# +0x27ec blocked list).

hook sl_charge 13129f0
  pre  regs
  pre  drv    rcx 0x190
  pre  input  [[rcx+0x110]+0x60] 0x2840
  post drv    @rcx 0x190
# Action queries from the charge (0x13129f0..0x1312bdf); abilities_swing_corner.spec adds its own callers.
hook in_down 1056910
  callers 13129f0-1312bdf
  pre  regs
  post regs
hook zip_slingcfg 107dc30
  post regs
  post cfg    rax 0x200
# Perk modifier 0x1585840(base xmm0, data rdx): op data+0x20, value data+0x24.
hook perk_mod 1585840
  pre  regs
  pre  data   rdx 0x28
  post regs

hook sl_check 1311540
  pre  drv    rcx 0x190
  post regs
hook sl_ready 1310850
  post regs
hook sl_tm_beamidle 112e540
  pre  regs
  post regs
hook cj_tm_idle 1103080
  pre  regs
  post regs

hook sl_launch 1311f20
  pre  drv    rcx 0x190
  post regs
  post drv    @rcx 0x190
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
hook zip_trk_329f0 f329f0
  pre  ret    rsp 8
  pre  regs
hook zip_momentum f37ca0
  pre  ret    rsp 8
  pre  vin    rdx 12
  pre  vel    r8 12
  post vel    @r8 12
hook zip_lockout 1162150
  pre  ret    rsp 8
  pre  regs
hook TM_TransitionSwingJump 111a4b0
  pre  regs
  pre  vel    rdx 12
  pre  data   r8 0x60
  post regs
hook zip_airtime f33110
  pre  ret    rsp 8
  pre  regs
# 0xf37bf0(tracker, boost xmm1, cap xmm2, decay xmm3, retrigger [rsp+0x28]).
hook trk_momentum_reward f37bf0
  pre  regs
  pre  stk    rsp+0x28 4
hook trk_aero_momentum f2d830
  pre  regs
