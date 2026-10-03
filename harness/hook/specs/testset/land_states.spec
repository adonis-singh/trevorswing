# Landing states (docs/re/abilities/landing.md, zip-port): HeroStateJumpLand processor (0xb246af0, 0x1a0) and
# JumpLandLocal (0xb246c10, 0x378, on Run: ground_move.spec's Run hooks fire in it too), HeroStateJumpLandIdle
# (0xb250bc0, 0x188) and JumpLandIdleLocal (0xb250cc0, 0x1c8, on Idle), HeroStateRollLand (0xb248310, 0x100) and
# RollLandLocal (0xb248410, 0x190). Each override dumps its object before and after (enters also the transition
# data at rdx); the transition checks add the actor matrix, the mover and the graph's state block. The
# HeroTransitionManager slots (vtable 0x542ebe0) the checks and jump requests call are recorded with their
# returns, callers limited to those functions. The graph queries they read (phase 0x28cc750, event 0x28cb8c0,
# EntityConfig_Range 0x3257000) likewise.
hook jl_preset 12e5cb0
  pre  regs
  pre  obj    rcx 0x1a0
  post obj    @rcx 0x1a0
hook jl_penter 12e5cf0
  pre  regs
  pre  obj    rcx 0x1a0
  pre  data   rdx 0x5c
  post obj    @rcx 0x1a0
hook jl_pexit 12e5e80
  pre  regs
  pre  obj    rcx 0x1a0
  post obj    @rcx 0x1a0
hook jl_panim 12e5ef0
  pre  regs
  pre  obj    rcx 0x1a0
  post regs
  post obj    @rcx 0x1a0
hook jl_pvf25 12e5ec0
  pre  regs
  pre  obj    rcx 0x1a0
  post regs
  post obj    @rcx 0x1a0
hook jl_denter 12e6080
  pre  regs
  pre  obj    rcx 0x378
  pre  data   rdx 0x5c
  post obj    @rcx 0x378
hook jl_dcheck 12e61d0
  pre  regs
  pre  obj    rcx 0x378
  pre  lock   [[rcx+0x128]+0x128]+0x68 1
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  pre  graph  [[rcx+0x128]+0x50]+0xa0 16
  post regs
  post obj    @rcx 0x378
hook jl_dinput 12e68f0
  pre  regs
  pre  obj    rcx 0x378
  post obj    @rcx 0x378
hook jl_djump 12e6910
  pre  regs
  pre  obj    rcx 0x378
  post regs
  post obj    @rcx 0x378
hook jl_dvf52 12e69f0
  pre  regs
  pre  obj    rcx 0x378
  post regs
  post obj    @rcx 0x378
hook jli_penter 1365b40
  pre  regs
  pre  obj    rcx 0x188
  pre  data   rdx 0x54
  post obj    @rcx 0x188
hook jli_pexit 1365cc0
  pre  regs
  pre  obj    rcx 0x188
  post obj    @rcx 0x188
hook jli_pmove 1365f20
  pre  regs
  pre  obj    rcx 0x188
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  pre  groot  [[rcx+0xf0]+0x50]+0x538 0x78
  post mover  [[@rcx+0xf0]+0xf8] 0x780
hook jli_panim 1365d10
  pre  regs
  pre  obj    rcx 0x188
  post regs
  post obj    @rcx 0x188
hook jli_pupdate 1365dd0
  pre  regs
  pre  obj    rcx 0x188
  post obj    @rcx 0x188
hook jli_denter 1366250
  pre  regs
  pre  obj    rcx 0x1c8
  pre  data   rdx 0x54
  post obj    @rcx 0x1c8
hook jli_dcheck 1366330
  pre  regs
  pre  obj    rcx 0x1c8
  pre  lock60 [[rcx+0x128]+0x60] 8
  pre  c2d8   [[rcx+0x128]+0x2d8] 8
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  pre  graph  [[rcx+0x128]+0x50]+0xa0 16
  post regs
  post obj    @rcx 0x1c8
hook jli_dexit 13667d0
  pre  regs
  pre  obj    rcx 0x1c8
  post obj    @rcx 0x1c8
hook jli_dvf23 1366840
  pre  regs
  pre  obj    rcx 0x1c8
  post regs
  post obj    @rcx 0x1c8
hook rl_preset 12fc160
  pre  regs
  pre  obj    rcx 0x100
  post obj    @rcx 0x100
hook rl_penter 12c4760
  pre  regs
  pre  obj    rcx 0x100
  pre  data   rdx 0x84
  post obj    @rcx 0x100
hook rl_pexit 12fc340
  pre  regs
  pre  obj    rcx 0x100
  post obj    @rcx 0x100
hook rl_dreset 12fc530
  pre  regs
  pre  obj    rcx 0x190
  post obj    @rcx 0x190
hook rl_denter 12fc560
  pre  regs
  pre  obj    rcx 0x190
  pre  data   rdx 0x84
  post obj    @rcx 0x190
hook rl_dcheck 12c4ee0
  pre  regs
  pre  obj    rcx 0x190
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  pre  graph  [[rcx+0x128]+0x50]+0xa0 16
  post regs
  post obj    @rcx 0x190
hook rl_dexit 12fc6b0
  pre  regs
  pre  obj    rcx 0x190
  post obj    @rcx 0x190
hook rl_dvf19 12fc6c0
  pre  regs
  pre  obj    rcx 0x190
  post regs
  post obj    @rcx 0x190
hook rl_dvf20 12fc710
  pre  regs
  pre  obj    rcx 0x190
  post regs
  post obj    @rcx 0x190
hook rl_dvf21 12fc740
  pre  regs
  pre  obj    rcx 0x190
  post regs
  post obj    @rcx 0x190
hook rl_dvf22 12fc780
  pre  regs
  pre  obj    rcx 0x190
  post regs
  post obj    @rcx 0x190
hook rl_dvf23 12fc810
  pre  regs
  pre  obj    rcx 0x190
  post regs
  post obj    @rcx 0x190
hook ld_tm70 1103340
  pre  regs
  post regs
  callers 12e61d0-12e68f0 1366330-13667d0 12c4ee0-12c53a0
hook ld_tm78 11035c0
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tmb0 1103dc0
  pre  regs
  post regs
  callers 12e61d0-12e68f0 1366330-13667d0 12c4ee0-12c53a0
hook ld_tmc8 11048d0
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tmf8 11064e0
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tm170 1108b50
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tm1c0 110aa60
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tm1f8 110af30
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tm250 110c770
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tm260 110c8a0
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tm270 110dd50
  pre  regs
  post regs
  callers 12e61d0-12e68f0 12fc710-12fc810
hook ld_tm2a8 110f620
  pre  regs
  post regs
  callers 12e6910-12e69f0 12fc710-12fc810 1366330-13667d0 12c5620-12c5680
hook ld_tm330 1114d00
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tm398 1118dc0
  pre  regs
  post regs
  callers 1366330-13667d0
hook ld_tm3e0 111b670
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tm490 11210b0
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tm640 112b6c0
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tm688 112d0b0
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tm6b8 112d910
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tm6e8 112e790
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_tm6f0 112e950
  pre  regs
  post regs
  callers 12e61d0-12e68f0 1366840-1366870 12c5680-12c57c0
hook ld_tm6f8 112eb90
  pre  regs
  post regs
  callers 12e61d0-12e68f0 12c4ee0-12c53a0 1366330-13667d0
hook ld_tm700 112ede0
  pre  regs
  post regs
  callers 12e61d0-12e68f0 1366330-13667d0 12c4ee0-12c53a0
hook ld_tm728 112fb30
  pre  regs
  post regs
  callers 1366330-13667d0
hook ld_tm7c0 1132840
  pre  regs
  post regs
  callers 12e61d0-12e68f0 1366330-13667d0
hook ld_gphase 28cc750
  pre  regs
  post regs
  callers 12e61d0-12e68f0 1366330-13667d0 12c4ee0-12c53a0
hook ld_gevent 28cb8c0
  pre  regs
  post regs
  callers 12e61d0-12e68f0 1366330-13667d0 12c4ee0-12c53a0
hook ld_range 3257000
  pre  regs
  post regs
  callers 12e61d0-12e68f0 1366330-13667d0 12c4ee0-12c53a0
# Callees of the checks that only answer: Idle slot 0x1103080, time in state, Ready 0x115e000, tracker mode,
# 0x3471260, the anim transition 0x11a0420 (its request at r9), the drivers' vf37 (Run 0x13054f0) and vf20 (Idle
# 0x1363bf0), the mover velocity vf16 0x350f0e0 (out at rdx), the clip instances the checks look up (id
# +0x3c8, length +0x400, first word) and the window reset 0x14563e0 (it rewrites driver +0x180..+0x1b0).
hook ld_tm68 1103080
  pre  regs
  post regs
  callers 12e69f0-12e6a70 1366330-13667d0 12c5680-12c57c0 12fc810-12fc880
hook ld_tis 3673d70
  pre  regs
  post regs
  callers 12e61d0-12e68f0 1366330-13667d0 12c4ee0-12c53a0
hook ld_ready 115e000
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_trkmode f30370
  pre  regs
  post regs
  callers 1366330-13667d0
hook ld_hard 3471260
  pre  regs
  post regs
  callers 1366330-13667d0
hook ld_animtrans 11a0420
  pre  regs
  pre  req    r9 0x26
  post regs
  callers 1366330-13667d0 12c4ee0-12c53a0
hook ld_vf37 13054f0
  pre  regs
  post regs
  callers 12e61d0-12e68f0
hook ld_vf20 1363bf0
  pre  regs
  post regs
  callers 1366330-13667d0
hook ld_movervel 350f0e0
  pre  regs
  post vel    @rdx 12
  callers 12e61d0-12e68f0 12c4ee0-12c53a0
hook ld_clip 28b6720
  post regs
  post head   rax 4
  post clip   rax+0x3c8 0x3c
  callers 12e61d0-12e68f0 1366330-13667d0 12c4ee0-12c53a0
hook ld_winreset 14563e0
  pre  regs
  post win    @rdx 0x30
  callers 1366330-13667d0
hook ld_apos 29ba760
  pre  regs
  post pos    rax 12
  callers 12c4ee0-12c53a0
hook ld_indoors 11389b0
  pre  regs
  post regs
  callers 12fc780-12fc810
