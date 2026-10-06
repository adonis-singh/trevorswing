# HeroStateMeleeAirLocal's transitions and the TM melee transitions (docs/re/melee-air.md): every input of
# CheckTransitions 0x1244950, vf26 0x1245de0, vf28 0x1245e80, vf29 0x1245d90, TM +0x168 0x1108c30, TM +0x170 0x1108b50
# and TM +0x148 0x11083e0, for tests/state/melee_air_check_replay.cpp. Not hooked (hot): ClassInfo_IsA of the processor
# lookup (the driver's own HeroStateMeleeAir processor) and 0x29bd7b0 of vf26 (the processor's +0x498 handle). Drive: the swing kick pad (melee held in the
# air), harness/testset/swing_kick.json.

# ---- CheckTransitions 0x1244950 and its direct callees (callers: its own range)
hook mc_check 1244950
  pre  regs
  pre  drv    rcx 0x488
  pre  f6dc   [[rcx+0x128]+0xf8]+0x6dc 4
  post regs
  post drv    @rcx 0x488
hook mc_tip 3673d20
  callers 1244950-1244d96 1245e80-1245f19
  pre  regs
  post regs
hook mc_ended 3673dc0
  callers 1244950-1244d96
  post regs
hook mc_paused 342a180
  callers 1244950-1244d96
  post regs
hook mc_actor 28a8970
  callers 1244950-1244d96
  pre  h      rcx 4
  post regs
hook mc_proc 36743a0
  callers 1244950-1244d96 1245de0-1245e80
  pre  regs
  post regs
  post proc   rax 0x4e8
hook mc_flags 14568e0
  callers 1244950-1244d96
  pre  regs
  post regs
hook mc_pressed 1056720
  callers 1244950-1244d96
  pre  regs
  post regs
hook mc_held 1056430
  callers 1244950-1244d96
  pre  regs
  post regs
hook mc_n178a 10b85f0
  callers 1244950-1244d96
  pre  regs
hook mc_n178b 10b8180
  callers 1244950-1244d96
  pre  regs
hook mc_n178c 10b7f30
  callers 1244950-1244d96
  post regs
hook mc_comp 29bd860
  callers 1244950-1244d96
  post regs
  post imp    rax+0x1078 0x104
hook mc_comp2 29bea20
  callers 1244950-1244d96
  post regs
  post imp    rax+0x1078 0x104
hook mc_tm148 11083e0
  pre  regs
  pre  w      r8 0x30
  pre  args   rsp+0x28 0x10
  post regs
  post out    entry:[rsp+0x30] 1
hook mc_animtr 11a0420
  callers 1244950-1244d96
  pre  regs
  pre  w      rdx 0x30
  pre  q      r9 0x28
  post regs
hook mc_airtr 119fb80
  callers 1244950-1244d96
  pre  regs
  pre  w      rdx 0x30
  pre  q      r9 0x28
  post regs
hook mc_gjump 110f620
  callers 1244950-1244d96
  pre  regs
  post regs
hook mc_swim 112ede0
  callers 1244950-1244d96
  pre  regs
  post regs

# ---- the driver virtuals the check calls (their own inputs too)
hook mc_vf26 1245de0
  pre  regs
  pre  f6dc   [[rcx+0x128]+0xf8]+0x6dc 4
  post regs
hook mc_synced 36a1040
  callers 1245de0-1245e80
  post regs
hook mc_vf27 12e9f30
  callers 1244950-1244d96
  post regs
hook mc_vf28 1245e80
  pre  regs
  pre  drv    rcx 0x3a0
  post regs
hook mc_idle 1103080
  callers 1245e80-1245f19
  pre  regs
  post regs
hook mc_landing 12ea100
  within mc_vf28
  post regs
hook mc_vf29 1245d90
  pre  regs
  pre  drv    rcx 0x3a0
  post regs
  post drv    @rcx 0x3a0
hook mc_value 3256ed0
  callers 1245d90-1245dd2
  pre  regs
  post regs
hook mc_fall 12ea620
  within mc_vf29
  post regs

# ---- TM +0x168 0x1108c30 and its direct callees
hook mt_melee 1108c30
  pre  regs
  pre  tm     rcx+0x700 0x90
  pre  buf    rdx 0x90
  pre  mover  [[rcx+0x658]+0xf8] 0x6e0
  pre  f128   [[rcx+0x658]+0x1f0]+0x128 4
  pre  b60    rcx+0xb60 4
  pre  frame  img+0xc10e708 4
  pre  throw  [rcx+0x658]+0x1c0 8
  post regs
  post f128   entry:[[rcx+0x658]+0x1f0]+0x128 4
  post b60    @rcx+0xb60 4
hook mt_move fbe2c0
  callers 1108c30-11097c9 1108b50-1108c29
  pre  regs
  post regs
  post move   rax 0x1c0
  post hst    [[rax+0x90]+0x258] 0x70
  post act    [rax+0x90]+0x1f0 4
hook mt_busy f1f570
  callers 1108c30-11097c9 1108b50-1108c29
  post regs
hook mt_actor 28a8970
  callers 1108c30-11097c9
  pre  h      rcx 4
  post regs
hook mt_comp 29bd860
  callers 1108c30-11097c9
  pre  regs
  post regs
hook mt_comp2 29bea20
  callers 1108c30-11097c9
  pre  regs
  post regs
hook mt_flag fdde50
  callers 1108c30-11097c9
  post regs
hook mt_sub fddcd0
  callers 1108c30-11097c9
  pre  regs
  post regs
  post sub    rax+0x1c 4
hook mt_interest f19de0
  callers 1108c30-11097c9
  post regs
hook mt_onground fb55c0
  callers 1108c30-11097c9
  post regs
hook mt_stance fb9650
  callers 1108c30-11097c9
  post regs
hook mt_cfg 107ddc0
  callers 1108c30-11097c9
  post cfg    rax+0x780 12
hook mt_held 10c8cf0
  callers 1108c30-11097c9
  post regs
hook mt_handle 34d2ea0
  callers 1108c30-11097c9
  post h      @rcx 8
hook mt_req 3676d30
  callers 1108c30-11097c9
  pre  regs
  pre  data   r8 0xc0
  post regs
hook mt_vf48 11097e0
  callers 1108c30-11097c9
  post regs
hook mt_vf49 1109a20
  callers 1108c30-11097c9
  post regs
hook mt_vf50 1109e20
  callers 1108c30-11097c9
  post regs
hook mt_vf51 110a0c0
  callers 1108c30-11097c9
  post regs
hook mt_vf53 110a310
  callers 1108c30-11097c9
  post regs
hook mt_vf54 110a520
  callers 1108c30-11097c9
  post regs

# ---- TM +0x170 0x1108b50 (its +0x168 is mt_melee)
hook mt_attack 1108b50
  pre  regs
  pre  tm7c0  rcx+0x7c0 4
  pre  picker [rcx+0x658]+0x208 8
  pre  b60    rcx+0xb60 0x18
  pre  frame  img+0xc10e708 4
  post regs
  post b60    @rcx+0xb60 0x18
hook mt_query fc7740
  callers 1108b50-1108c29
  pre  regs
  post regs
  post buf    @rdx 0x90

# ---- TM +0x148 0x11083e0's callees (the call itself is mc_tm148)
hook mt_lock fc8c30
  callers 11083e0-11084cc
  post regs
  post lock   rax+8 4
hook mt_gtime 28cc750
  callers 11083e0-11084cc
  post regs
hook mt_tm140 1108130
  callers 11083e0-11084cc
  pre  regs
  post regs
