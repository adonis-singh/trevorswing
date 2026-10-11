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
