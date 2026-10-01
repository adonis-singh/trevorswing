# Swing kick (docs/re/abilities/swing-kick.md): the WAM-picked melee attack played in HeroStateMeleeTweakSync with a
# web anchor from MeleeSwingPointHunter. Drive: next to enemies (free-roam crime), swing or jump toward one and hold
# melee.

# MeleeSwingPointHunter::IssueSwingKickAsync: flags +0x48 (bit 0 swing kick), target handle +0x90, target point
# +0x94, ray count +0x100 after the call.
hook sk_issue f3de10
  pre  regs
  pre  hunt   rcx 0x1a0
  post hunt   @rcx 0x1a0
  max_calls_per_frame 4

# HTM +0x168 melee transition used by the Jump-family motion.
hook sk_tm_melee 1108c30
  pre  regs
  post regs
  max_calls_per_frame 4

# HeroStateMeleeTweakSync processor OnEnter (vf11, TransitionData rdx) / OnExit (vf13, next ClassInfo rdx).
hook tws_enter 1256340
  pre  regs
  pre  td     rdx 0x100
  post regs
  post this   @rcx 0x5c8
hook tws_exit 1256430
  pre  regs
  pre  this   rcx 0x5c8
  post regs

# HeroStateMeleeTweakSyncLocal (0x1a0) OnEnter / OnExit.
hook twsl_enter 125c0c0
  pre  regs
  pre  td     rdx 0x100
  post this   @rcx 0x1a0
hook twsl_exit 125c100
  pre  regs
  pre  this   rcx 0x1a0

# Every hero state request (ClassInfo rdx): which state requests the kick and what follows it.
hook hero_request_transition 119fac0
  pre  regs

# TweakSync vf27 (per frame): target +0x50c, then warp setup 0x1258660 / 0x1258e10. xf: hero world matrix.
hook tws_update 1257030
  pre  this   rcx 0x5c8
  pre  xf     [[rcx+0x10]] 0x40
  post this   @rcx 0x5c8

# TweakSync vf30 motion: rdx displacement out, r9 flag out, [rsp+0x28] dt.
hook tws_motion 1257310
  pre  regs
  pre  this   rcx 0x5c8
  pre  xf     [[rcx+0x10]] 0x40
  pre  stk    rsp 0x30
  post this   @rcx 0x5c8
  post disp   @rdx 12

hook tws_warp_setup 1258660
  pre  this   rcx 0x5c8
  post this   @rcx 0x5c8
hook tws_warp_setup2 1258e10
  pre  this   rcx 0x5c8
  post this   @rcx 0x5c8

# Phase 0 / 1 / recovery motion (this, displacement out, ..., dt) and the integrator (this, out, dt xmm2).
hook tws_motion0 125b7c0
  pre  regs
  post disp   @rdx 12
hook tws_motion1 125b330
  pre  regs
  post disp   @rdx 12
hook tws_motion2 125bb60
  pre  regs
  post disp   @rdx 12
hook tws_integrate 125aa10
  pre  regs
  pre  this   rcx 0x5c8
  post this   @rcx 0x5c8
  post out    @rdx 12

# Generic motion warp at TweakSync +0x45c: init (warp, actor, clip, ...), basis, warped position (warp, out,
# target, end time, dt) and its root-motion context (0x270 bytes).
hook warp_init 32d1340
  pre  regs
  post warp   @rcx 0xb0
  callers 1258660-1258e02
hook warp_basis 32d1dc0
  pre  regs
  pre  basis  rdx 0x40
  post warp   @rcx 0xb0
  callers 125b330-125bf6c
hook warp_pos 32d2100
  pre  regs
  pre  warp   rcx 0xb0
  pre  tgt    r8 12
  post out    @rdx 12
  callers 125b330-125bf6c
hook warp_ctx 32d16f0
  pre  regs
  post ctx    @rdx 0x270
  callers 32d2100-32d2199

# Anim controller [[this+0xf0]+0x50] reads from the TweakSync code: time, root-motion sample (out 0x80) and rate.
hook tws_anim_time 28cc750
  post regs
  callers 1257000-125c000
hook tws_anim_root 28cbd60
  pre  regs
  post out    @rdx 0x80
  callers 1257000-125c000
hook tws_anim_rate 28ce590
  pre  regs
  callers 1257000-125c000
