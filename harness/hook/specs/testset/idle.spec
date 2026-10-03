# HeroStateIdle (docs/re/abilities/ground-locomotion.md, zip-port): processor (0xb2503d0, 0x170) and driver IdleLocal
# (0xb2507c0, 0x180). Each driver function dumps its object before and after with the memory it reads (look flags
# [cache+0x118] +0x1b4, combat stance [cache+0x2a8] +0x50, hold button [cache+0x2c0] +0x174, tracker charge
# [cache+0x250] +0x2fc, alert [cache+0x128] +0x68, graph +0x48 and root block, actor, mover). The callees are
# recorded with their returns, callers limited to Idle code 0x1360230-0x1365000: the processor 0x119f3f0, the
# transition manager's slots (vtable 0x542ebe0) and 0x113b030 / 0x113b8b0 / 0x113b4e0, graph tag / facing, stick,
# message field index / set / send, HeroCameraManager stick vf 0x90 / 0x98, AimAngleGeneratorLocal vf 0x50 / 0x58,
# mover turn and velocity, the Update message calls, the 0x1a0 toggles and 0xa8e4d0(0x9937b60) (no fidgets when true). Time in state / phase are
# ground_move.spec's gm_timestate / gm_timephase. idle_flavor / idle_flavorovr are the HeroFlavorAnimConfig blocks
# (SharedHeroConfig +0xd60: FidgetData +0x8, LandData +0x20) and the hero's override that Idle's vf29 and the
# run-landing limits 0x144c000 read. idle_pupdate is the processor's update vf20, for its place in the frame.
hook idle_dreset 1363310
  pre  regs
  pre  drv    rcx 0x180
  post drv    @rcx 0x180
hook idle_denter 1363450
  pre  regs
  pre  drv    rcx 0x180
  pre  data   rdx 0xa0
  # Native Idle indexes request stance -1; retain the preceding gait word as well as entries 0..15.
  pre  gaitprefix [[img+0x9e9ba70]+0x20]-4 0x44
  pre  stance [[rcx+0x128]+0x2a8]+0x50 4
  pre  look   [[rcx+0x128]+0x118]+0x1b4 4
  post drv    @rcx 0x180
  post look   [[@rcx+0x128]+0x118]+0x1b4 4
hook idle_dcheck 1363590
  pre  regs
  pre  drv    rcx 0x180
  post regs
  post drv    @rcx 0x180
hook idle_dexit 13635d0
  pre  regs
  pre  drv    rcx 0x180
  pre  look   [[rcx+0x128]+0x118]+0x1b4 4
  post drv    @rcx 0x180
  post look   [[@rcx+0x128]+0x118]+0x1b4 4
hook idle_dvf19 13636a0
  pre  regs
  pre  drv    rcx 0x180
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  pre  groot  [[rcx+0x128]+0x50]+0x540 0xf0
  post regs
  post drv    @rcx 0x180
hook idle_dground 1363bf0
  pre  regs
  pre  drv    rcx 0x180
  post regs
  post drv    @rcx 0x180
hook idle_dmove 1363f40
  pre  regs
  pre  drv    rcx 0x180
  pre  hold   [[rcx+0x128]+0x2c0]+0x174 4
  post regs
  post drv    @rcx 0x180
hook idle_didle 1364060
  pre  regs
  pre  drv    rcx 0x180
  pre  stance [[rcx+0x128]+0x2a8]+0x50 4
  post regs
  post drv    @rcx 0x180
hook idle_dstrafe 13642f0
  pre  regs
  pre  alert  [[rcx+0x128]+0x128]+0x68 4
  post regs
hook idle_dphasea 1364850
  pre  regs
  pre  drv    rcx 0x180
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  pre  trk    [[rcx+0x128]+0x250]+0x2fc 4
  post drv    @rcx 0x180
hook idle_dupdate 13649f0
  pre  regs
  pre  drv    rcx 0x180
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  pre  ft     img+0xc10e6e8 8
  pre  look   [[rcx+0x128]+0x118]+0x1b4 4
  pre  g48    [[rcx+0x128]+0x50]+0x48 4
  post regs
  post drv    @rcx 0x180
  post mover  [[@rcx+0x128]+0xf8] 0x780
  post look   [[@rcx+0x128]+0x118]+0x1b4 4
hook idle_penter 1360320
  pre  regs
  pre  proc   rcx 0x170
  pre  data   rdx 0xa0
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  post proc   @rcx 0x170
hook idle_pexit 1360860
  pre  regs
  pre  proc   rcx 0x170
  post proc   @rcx 0x170
hook idle_pupdate 1360910
  pre  regs
  pre  proc   rcx 0x170
  post proc   @rcx 0x170
hook idle_pvf27 1361070
  pre  regs
  pre  proc   rcx 0x170
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  post regs
  post proc   @rcx 0x170
hook idle_pvf28 13615e0
  pre  regs
  pre  proc   rcx 0x170
  post regs
  post proc   @rcx 0x170
hook idle_proc 119f3f0
  post proc   rax 0x170
  callers 1360230-1365000
hook idle_tmb0 1103dc0
  pre  regs
  pre  v      rdx 0xc
  post regs
  callers 1360230-1365000
hook idle_tm3b0 1119ae0
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm490 11210b0
  pre  regs
  pre  args   rsp+0x28 0x18
  post regs
  callers 1360230-1365000
hook idle_tm728 112fb30
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm78 11035c0
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm1c0 110aa60
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tmf8 11064e0
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm1f8 110af30
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm688 112d0b0
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm98 1103c90
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm270 110dd50
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm3e0 111b670
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm6b0 112d740
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm740 1130920
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm170 1108b50
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm260 110c8a0
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm4b0 1121890
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm2a8 110f620
  pre  regs
  pre  args   rsp+0x28 0x10
  post regs
  callers 1360230-1365000
hook idle_tmc8 11048d0
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm720 112f8f0
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm2a0 110f4e0
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm298 110f3c0
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm250 110c770
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm6b8 112d910
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm640 112b6c0
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tm68 1103080
  pre  regs
  pre  args   rsp+0x28 0x48
  post regs
  callers 1360230-1365000
hook idle_tm70 1103340
  pre  regs
  pre  args   rsp+0x28 0x38
  post regs
  callers 1360230-1365000
hook idle_tm88 1103a90
  pre  regs
  pre  f      r8 0xc
  post regs
  callers 1360230-1365000
hook idle_tm6f0 112e950
  pre  regs
  pre  q      rdx 0x18
  post regs
  callers 1360230-1365000
hook idle_tm6a8 112d700
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tmb030 113b030
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tmb8b0 113b8b0
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_tmb4e0 113b4e0
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_gtag 28cc260
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_stick f0c660
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_global a8e4d0
  pre  regs
  post regs
  callers 1360230-1365000
hook idle_gfacing 28c8f30
  pre  regs
  pre  dir    rdx 0xc
  pre  req    r8 0x1b
  post regs
  post dir    @rdx 0xc
  callers 1360230-1365000
hook idle_fidx 3093b20
  pre  regs
  post regs
  post idx    rax 1
  callers 1360230-1365000
hook idle_fset 3505730
  pre  regs
  pre  src    r8 0x10
  callers 1360230-1365000
hook idle_send 3678bf0
  pre  regs
  callers 1360230-1365000
hook idle_camx 1059250
  post regs
  callers 1360230-1365000
hook idle_camy 1059400
  post regs
  callers 1360230-1365000
hook idle_lookupd f68eb0
  pre  regs
  callers 1360230-1365000
hook idle_lookpitch f67530
  post regs
  callers 1360230-1365000
hook idle_lookyaw f67540
  post regs
  callers 1360230-1365000
hook idle_turn 35137d0
  post q      @rdx 0x10
  callers 1360230-1365000
hook idle_tsm 3678de0
  post regs
  callers 1360230-1365000
hook idle_movervel 350f0e0
  post vel    @rdx 12
  callers 1360230-1365000
hook idle_upddir 3536d00
  pre  dir    r8 0xc
  callers 1360230-1365000
hook idle_updt1 3678d40
  pre  regs
  callers 1360230-1365000
hook idle_updt2 3678cb0
  pre  regs
  callers 1360230-1365000
hook idle_updsend 3678e20
  pre  regs
  callers 1360230-1365000
hook idle_togon 10f8140
  pre  regs
  callers 1360230-1365000
hook idle_togoff 10f7600
  pre  regs
  callers 1360230-1365000
hook idle_flavor 107db20
  callers 1360230-1365000 144c000-144c070
  post cfg    rax 0x40
hook idle_flavorovr 107d9d0
  callers 1360230-1365000 144c000-144c070
  post ovr    rax 0x80
# Idle's virtual driver boundaries (derived vtables 0x545ddf8 vf20/vf21 and 0x545f1c8 vf22).
# Base Idle calls them from 0x1360230..0x1365000; preserve the derived writes for Idle replay.
hook idle_dground_override 1357600
  callers 1360230-1365000
  pre regs
  pre drv rcx 0x180
  post regs
  post drv @rcx 0x180
hook idle_dmove_override 1357640
  callers 1360230-1365000
  pre regs
  pre drv rcx 0x180
  post regs
  post drv @rcx 0x180
hook idle_didle_override 1362f40
  callers 1360230-1365000
  pre regs
  pre drv rcx 0x180
  post regs
  post drv @rcx 0x180
