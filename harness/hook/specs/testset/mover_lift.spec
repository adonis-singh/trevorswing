# HeroMoverManager's lift channels for hosting port/mover/lift.cpp (msm2/mover_lift.h). The hero's manager batch
# 0x10bbd60(mgr, dt): the joint lift (joint hash +0xf40 within 0.2 of the actor's ground plane: 0x350d2f0 and
# 0x350d190 with its x, z at rate 2), then the base update 0x350daf0. Manager +0x10 is the actor, +0xe30 the hero
# cache ([cache+0xf8] the MoverStandard); mgr covers the lifts +0xd18, the body size request +0xe14 and +0xf40.
hook hmm_upd 10bbd60
  pre  regs
  pre  mgr    rcx+0xd18 0x230
  pre  actor  [[rcx+0x10]] 0x80
  pre  mv     [[rcx+0xe30]+0xf8] 0x780
  post lifts  @rcx+0xd18 0x9c
  post mv     [[@rcx+0xe30]+0xf8] 0x780
# The joint matrix the batch reads (posed 0x2b15dc0, else Anim_JointMatrix 0x2b15fe0).
hook hmm_jposed 2b15dc0
  callers 10bbe26-10bbe2b
  post m      @rdx 0x40
hook hmm_jmat 2b15fe0
  callers 10bbe49-10bbe4e
  post m      @rdx 0x40
# The setters from every caller (return address at stk +0; b1, ceiling at +0x28, +0x30): capsule, probe, lift3, lift4.
hook hmm_set190 350d190
  pre  regs
  pre  v      rdx 12
  pre  stk    rsp 0x38
hook hmm_set2f0 350d2f0
  pre  regs
  pre  v      rdx 12
  pre  stk    rsp 0x30
hook hmm_set4b0 350d4b0
  pre  regs
  pre  v      rdx 12
  pre  stk    rsp 0x30
hook hmm_set030 350d030
  pre  regs
  pre  v      rdx 12
  pre  stk    rsp 0x30
# The zero-target forms (rate in xmm1).
hook hmm_zero8e0 350c8e0
  pre  regs
  pre  stk    rsp 8
hook hmm_zeroab0 350cab0
  pre  regs
  pre  stk    rsp 8
hook hmm_zerobb0 350cbb0
  pre  regs
  pre  stk    rsp 8
hook hmm_zero7e0 350c7e0
  pre  regs
  pre  stk    rsp 8
# Body size request 0x350b270 and HeroMoverManager's nested size selector 0x10b9ff0:
# the latter completes radius blending after vf16 (peter_wallcrawl frame 5292).
hook hmm_size 350b270
  pre regs
  pre size rdx 0x20
  pre stk rsp 8
hook hmm_bodysel 10b9ff0
  pre mgr rcx+0xd18 0x230
  post mgr @rcx+0xd18 0x230
