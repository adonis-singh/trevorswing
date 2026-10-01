# Perch states: HeroStatePerchEnter (processor 0xb24d180, 0x1e0; Local 0xb24d280, 0x1e0), HeroStateBeamIdle
# (0xb237840, 0x1b0; Local 0xb237b40, 0x1d8), HeroStateBeamIdleChargeJump (0xb237940, 0x1b8; Local 0xb237a40,
# 0x1d8, shares BeamIdle's code), HeroStateBeamMove (0xb237d90, 0x1b8; Local 0xb237e90, 0x2b0) and the HTM
# perch entry vf218 0x112e110 on the zip gather's type-3 entry 0x11486e0. Every state function dumps its object
# before and after; Locals also their LedgeRef [+0x140] and the actor matrix. The Local CheckTransitions callees
# (caller ranges are the four vf12s and vf218) log arguments and results. Reader: tests/state/perch_*.
# ---- HTM perch entry
hook pc_tm6d0 112e110
  pre  regs
  pre  tm     rcx+0x700 0xe0
  pre  idmove img+0xb237e0c 4
  pre  ididle img+0xb2378bc 4
  pre  identer img+0xb24d1fc 4
  post regs
hook pc_gather 11486e0
  callers 112e110-112e53f 112e020-112e10a
  pre  regs
  post regs
  post rec    rax 0xc0
hook pc_tm6d8 112e540
  pre  regs
  pre  stk    rsp 0x38
  pre  ididle img+0xb2378bc 4
  post regs
# ---- PerchEnter
hook pc_pe_enter 134ca10
  pre  regs
  pre  proc   rcx 0x1e0
  pre  data   rdx 0x100
  pre  amat   [[rcx+0x10]] 0x40
  post proc   @rcx 0x1e0
hook pc_pe_exit 134cb90
  pre  proc   rcx 0x1e0
  post proc   @rcx 0x1e0
hook pc_pe_update 134d700
  pre  regs
  pre  proc   rcx 0x1e0
  pre  amat   [[rcx+0x10]] 0x40
  pre  clock  img+0xc10e6e0 0x30
  post proc   @rcx 0x1e0
hook pc_pel_enter 134e190
  pre  regs
  pre  loc    rcx 0x1e0
  pre  data   rdx 0x100
  post loc    @rcx 0x1e0
hook pc_pel_check 134e2e0
  pre  regs
  pre  loc    rcx 0x1e0
  pre  ref    [rcx+0x140] 0x44
  post regs
  post loc    @rcx 0x1e0
hook pc_pel_a 134eaa0
  pre  regs
  pre  loc    rcx 0x1e0
  post loc    @rcx 0x1e0
# ---- BeamIdle (and BeamIdleChargeJump through the same functions)
hook pc_bi_enter 1208350
  pre  regs
  pre  proc   rcx 0x1b8
  pre  data   rdx 0x100
  pre  amat   [[rcx+0x10]] 0x40
  post proc   @rcx 0x1b8
hook pc_bi_exit 12088c0
  pre  proc   rcx 0x1b8
  post proc   @rcx 0x1b8
hook pc_bi_update 1209580
  pre  regs
  pre  proc   rcx 0x1b8
  pre  amat   [[rcx+0x10]] 0x40
  pre  clock  img+0xc10e6e0 0x30
  post proc   @rcx 0x1b8
hook pc_bi_va0 12089a0
  pre  regs
  pre  proc   rcx 0x1b8
  post regs
hook pc_bi_vb8 1208ab0
  pre  regs
  pre  proc   rcx 0x1b8
  post regs
  post proc   @rcx 0x1b8
hook pc_bil_enter 120a330
  pre  regs
  pre  loc    rcx 0x1d8
  pre  data   rdx 0x100
  pre  ref    [rcx+0x140] 0x44
  post loc    @rcx 0x1d8
hook pc_bil_check 120a530
  pre  regs
  pre  loc    rcx 0x1d8
  pre  ref    [rcx+0x140] 0x44
  pre  amat   [[rcx+0x10]] 0x40
  pre  actor  [rcx+0x10] 0xb0
  pre  m744   [[rcx+0x128]+0xf8]+0x744 1
  pre  clock  img+0xc10e6e0 0x30
  post regs
  post loc    @rcx 0x1d8
hook pc_bil_exit 120afd0
  pre  loc    rcx 0x1d8
  post loc    @rcx 0x1d8
hook pc_bil_a 1204d00
  pre  regs
  pre  loc    rcx 0x1d8
  pre  ref    [rcx+0x140] 0x44
  post loc    @rcx 0x1d8
hook pc_bil_b 120b370
  pre  regs
  pre  loc    rcx 0x1d8
  post loc    @rcx 0x1d8
hook pc_bl_v98 1203a40
  pre  regs
  post regs
# ---- BeamMove
hook pc_bm_enter 120b7f0
  pre  regs
  pre  proc   rcx 0x1b8
  pre  data   rdx 0x100
  post proc   @rcx 0x1b8
hook pc_bm_exit 120b820
  pre  proc   rcx 0x1b8
  post proc   @rcx 0x1b8
hook pc_bm_update 1218f10
  callers 120bc60-120bd83
  pre  regs
  pre  proc   rcx 0x1b8
  pre  amat   [[rcx+0x10]] 0x40
  pre  clock  img+0xc10e6e0 0x30
hook pc_bm_v78 120b8c0
  pre  regs
  pre  proc   rcx 0x1b8
  post regs
  post proc   @rcx 0x1b8
hook pc_bml_enter 120cf90
  pre  regs
  pre  loc    rcx 0x2b0
  pre  data   rdx 0x100
  pre  ref    [rcx+0x140] 0x44
  post loc    @rcx 0x2b0
hook pc_bml_check 120d250
  pre  regs
  pre  loc    rcx 0x2b0
  pre  ref    [rcx+0x140] 0x44
  pre  amat   [[rcx+0x10]] 0x40
  pre  actor  [rcx+0x10] 0xb0
  pre  m744   [[rcx+0x128]+0xf8]+0x744 1
  pre  clock  img+0xc10e6e0 0x30
  post regs
  post loc    @rcx 0x2b0
hook pc_bml_exit 120d920
  pre  loc    rcx 0x2b0
  post loc    @rcx 0x2b0
hook pc_bml_a 12101d0
  pre  regs
  pre  loc    rcx 0x2b0
  pre  ref    [rcx+0x140] 0x44
  post loc    @rcx 0x2b0
hook pc_bml_b 1204d70
  pre  regs
  pre  loc    rcx 0x2b0
  post loc    @rcx 0x2b0
# ---- CheckTransitions callees: beam base helpers
hook pc_cfg 1203c30
  pre  loc    rcx 0x1d8
  post loc    @rcx 0x1d8
hook pc_next 1203f70
  pre  regs
  post regs
  post out    @rdx 0x44
hook pc_dir 1203da0
  pre  regs
  post regs
  post out    @rdx 12
hook pc_move 1204860
  pre  regs
  pre  stk    rsp 0x30
  pre  ref    r9 0x44
  post regs
hook pc_exit 1204a40
  pre  regs
  pre  side   rdx 12
  post regs
hook pc_45f0 12045f0
  pre  regs
  post regs
hook pc_4be0 1204be0
  pre  regs
  post regs
hook pc_9210 1219210
  callers 120a530-120afc4 120d250-120d91a 134e2e0-134e564
  pre  regs
  post regs
# ---- CheckTransitions callees: lookups (processor getter, BeamWalkConfig, entity resolve, components, owners,
# curve length)
hook pc_proc 119f3f0
  callers 120a530-120afc4 120d250-120d91a 134e2e0-134e564 134e780-134ea11
  pre  regs
  post regs
  post proc   rax 0x1b8
hook pc_travcfg 107e070
  callers 120a530-120afc4 120d250-120d91a
  post cfg    rax+0x150 0x28
hook pc_resolve 34d2d20
  callers 120a530-120afc4 120d250-120d91a 112e110-112e53f 134e2e0-134e564 134e780-134ea11
  pre  regs
  pre  h      rcx 8
  post regs
hook pc_comp 29bd860
  callers 120a530-120afc4 120d250-120d91a 112e110-112e53f 112e540-112e6de
  pre  regs
  post regs
  post comp   rax 0x90
hook pc_comp2 29bea20
  callers 120a530-120afc4 120d250-120d91a 112e110-112e53f 112e540-112e6de
  pre  regs
  post regs
  post comp   rax 0x90
hook pc_owner 35357e0
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_entity 28a8970
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_curvelen 310ec80
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
# ---- CheckTransitions callees: hero queries
hook pc_e000 115e000
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_c720 115c720
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_c690 115c690
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_dd50 115dd50
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_b0d0 113b0d0
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_b9a0 113b9a0
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_f7e0 f2f7e0
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_9050 1209050
  callers 120a530-120afc4
  pre  regs
  post regs
hook pc_1750 f11750
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_16a0 f116a0
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  pre  in     rdx 12
  post regs
hook pc_3d70 f93d70
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_4780 ba4780
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_button 1056720
  callers 120a530-120afc4 120d250-120d91a 112e110-112e53f
  pre  regs
  post regs
# PerchEnterLocal::CheckTransitions 0x134e2e0 and its jump 0x134e780: phase done, at target, phase / state time,
# TransitionJump-like tm +0x2f0, the stick, the jump binding and gate.
hook pc_phase 3673dc0
  callers 134e2e0-134e564
  pre  regs
  post regs
hook pc_attarget 134d5d0
  callers 134e2e0-134e564
  pre  regs
  post regs
hook pc_tip 3673d20
  callers 134e2e0-134e564 134e780-134ea11
  pre  regs
  post regs
hook pc_tis 3673d70
  callers 134e2e0-134e564 134e780-134ea11
  pre  regs
  post regs
hook pc_tm2f0 1112ca0
  callers 134e2e0-134e564
  pre  regs
  post regs
hook pc_stick 1136c70
  callers 134e780-134ea11
  pre  regs
  post out    @rdx 12
hook pc_bind 29e1050
  callers 134e780-134ea11
  pre  regs
  pre  key    rdx 0x18
  post regs
hook pc_gate 29deee0
  callers 134e780-134ea11
  pre  regs
  pre  gate   r8 0x14
  post regs
# vf218's LedgePath parameter remap and its state request (SSM vf+0x50, ClassInfo rdx, data r8).
hook pc_remap ba4520
  callers 112e110-112e53f
  pre  regs
  post regs
# TransitionBeamIdle 0x112e540: the entity handle (inside 0x1218970) and the graph float 0x67421fec.
hook pc_handle 34d2ea0
  callers 1218970-12189ae
  pre  regs
  post out    @rcx 8
hook pc_getvar 28d2a10
  callers 112e540-112e6de
  pre  regs
  post v      @rdx 4
hook pc_req 3676d30
  callers 112e110-112e53f 112e540-112e6de
  pre  regs
  pre  data   r8 0x54
  post regs
# ---- CheckTransitions callees: HTM transitions (vf offset in the name)
hook pc_tm0b0 1103dc0
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  pre  v      rdx 12
  post regs
hook pc_tm0e0 1105420
  callers 120a530-120afc4 120d250-120d91a 134e2e0-134e564 134e780-134ea11
  pre  regs
  post regs
hook pc_tm170 1108b50
  callers 120a530-120afc4 120d250-120d91a 134e2e0-134e564 134e780-134ea11
  pre  regs
  post regs
hook pc_tm1c0 110aa60
  callers 120a530-120afc4 120d250-120d91a 134e2e0-134e564 134e780-134ea11
  pre  regs
  post regs
hook pc_tm1f8 110af30
  callers 120a530-120afc4 120d250-120d91a 134e2e0-134e564 134e780-134ea11
  pre  regs
  post regs
hook pc_tm260 110c8a0
  callers 120a530-120afc4 120d250-120d91a 134e2e0-134e564 134e780-134ea11
  pre  regs
  post regs
hook pc_tm278 110e4a0
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_tm2a8 110f620
  callers 120a530-120afc4 120d250-120d91a 134e2e0-134e564 134e780-134ea11
  pre  regs
  pre  dir    r9 12
  pre  stk    rsp 0x38
  pre  jd     [rsp+0x28] 0x58
  post regs
hook pc_tm318 1113e10
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_tm340 1114df0
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_tm3e0 111b670
  callers 120a530-120afc4 120d250-120d91a 134e2e0-134e564 134e780-134ea11
  pre  regs
  post regs
hook pc_tm4c0 1121d50
  callers 120a530-120afc4 120d250-120d91a 134e2e0-134e564 134e780-134ea11
  pre  regs
  post regs
hook pc_tm528 1123350
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_tm650 112baf0
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_tm688 112d0b0
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
hook pc_tm728 112fb30
  callers 120a530-120afc4 120d250-120d91a
  pre  regs
  post regs
