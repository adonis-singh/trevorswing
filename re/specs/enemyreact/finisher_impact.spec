# The hero's AnimImpactEventManager during a finisher (port/melee/anim_impact.cpp, msm2/anim_impact.h): the first live Y+B on the host stopped at
# Component::Fire's "no-target hit" (kind 2 / 5, the clip's NoTargetTime reached with a move: 0xaf9be0 / 0xaf55e0, not ported). The component is
# read to +0x1724. Record with finisher_gates.spec, finisher_tracker.spec, focus.spec, picks.spec, health.spec and testset/state.spec, fight.py's
# plan of dev/finisher-4.
hook fi_init af44e0
  pre  regs
  pre  in rdx 0x40
  post self @rcx 0x1730
hook fi_kind af7d50
  pre  regs
  post self @rcx 0x1730
hook fi_fire af8cb0
  pre  regs
  pre  self rcx 0x1730
  post self @rcx 0x1730
hook fi_notarget af9be0
  pre  regs
  pre  self rcx 0x1730
  pre  a_rdx rdx 0x100
  pre  a_r8 r8 0x100
  post regs
  post self @rcx 0x1730
hook fi_hit af55e0
  pre  regs
  pre  self rcx 0x1730
  pre  a_rdx rdx 0x100
  pre  a_r8 r8 0x100
  post regs
  post self @rcx 0x1730
hook fi_impact af61f0
  pre  regs
  pre  self rcx 0x1730
  post regs
  post self @rcx 0x1730

# ---- the target hit's engine calls (callers in the component's code 0xaf4000-0xafa000): for tests/melee/finisher_impact_replay.cpp to
# check the gate's arithmetic and the damage request's bytes against the exe (the first take, dev/finisher-5, has the manager words only).
hook fi_g_offset 36a09c0
  callers af4000-afa000
  pre  regs
  pre  sm rcx 0xd10
  post out entry:rdx 0xc
hook fi_g_weight 36a0970
  callers af4000-afa000
  pre  regs
  post regs
hook fi_g_part 36a0940
  callers af4000-afa000
  pre  regs
  post regs
hook fi_g_point 36a0c00
  callers af4000-afa000
  pre  regs
  post pt [rax+0x30] 0xc
hook fi_g_apos 378800
  callers af4000-afa000
  post regs
  post p [rax] 0xc
hook fi_g_hpos 29ba760
  callers af4000-afa000
  post regs
  post p [rax] 0xc
hook fi_g_cap 28a8970
  callers af4000-afa000
  pre  regs
  post regs
hook fi_g_dmg fb8d00
  callers af4000-afa000
  pre  regs
  post req @r9 0x200
hook fi_g_prop 3425e70
  callers af4000-afa000
  pre  regs
  pre  val r8 0x10
hook fi_g_fx 3409b40
  callers af4000-afa000
  pre  regs
  pre  dir r8 0xc
  pre  pos r9 0xc
hook fi_g_send 39eee10
  callers af4000-afa000
  pre  regs
  pre  req rcx 0x200
