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
  pre  clock  img+0xc10e6e0 0x20
  post regs
  post this   @rcx 0x5c8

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
  pre  mv     [[rcx+0xf0]+0xf8] 0x780
  pre  glob   img+0xb216100 1
  pre  damp   img+0x99e8044 4
  pre  clock  img+0xc10e6e0 0x20
  post this   @rcx 0x5c8
  post mv     [[@rcx+0xf0]+0xf8] 0x780

# TweakSync vf30 motion: rdx displacement out, r9 flag out, [rsp+0x28] dt.
hook tws_motion 1257310
  pre  regs
  pre  this   rcx 0x5c8
  pre  xf     [[rcx+0x10]] 0x40
  pre  stk    rsp 0x30
  pre  disp   rdx 12
  pre  dir    r8 12
  pre  flag   r9 1
  pre  mv     [[rcx+0xf0]+0xf8] 0x780
  pre  glob   img+0xb216100 1
  pre  damp   img+0x99e8044 4
  pre  clock  img+0xc10e6e0 0x20
  post this   @rcx 0x5c8
  post disp   @rdx 12
  post dir    @r8 12
  post flag   @r9 1
  post mv     [[@rcx+0xf0]+0xf8] 0x780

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
# target, end time, dt) and its root-motion context (0x274 bytes).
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
  pre  warp   rcx 0xb0
  post regs
  post ctx    @rdx 0x274
  callers 32d2100-32d2199

# Anim controller [[this+0xf0]+0x50] reads from the TweakSync code: time, root-motion sample (out 0x80) and rate.
hook tws_anim_time 28cc750
  post regs
  callers 1256340-125c000
hook tws_anim_root 28cbd60
  pre  regs
  post out    @rdx 0x80
  callers 1256340-125c000
hook tws_anim_rate 28ce590
  pre  regs
  callers 1256340-125c000
# vf13's anim graph layer restart (rbx = the state): state +0x34 changed inside it at dev/swingkick-3 frame 4112.
hook sk_animrestart 28cb150
  pre  regs
  pre  st     rbx+0x28 0x10
  post st     @rbx+0x28 0x10
  callers 1256430-12565ae

# Replay of the TweakSync code (tests/swingkick/replay_test.cpp): every engine call the ported Begin / Step / Exit
# make (msm2::swingkick::Engine), from the TweakSync code only. Hooks that share an address are split by call site.
# Tail calls (the phase set 0x3676910 ending the warp and windup setups, the root handle release 0x29bd730 ending
# OnExit) do not pass the caller filter; the replay applies the phase set from the clock dumps. The melee base
# begin / exit and vf36 write base-class fields of the state: the replay applies the bytes they changed.
hook sk_rootpose 425ee0
  post out    @rdx 0x78
  callers 1256340-125c000
hook sk_heropos 29ba760
  post p      rax 12
  callers 1256340-125c000
hook sk_objpos 378800
  post p      rax 12
  callers 1257cbd-1257cbe 1257ea4-1257ea5 125bcef-125bcf0
hook sk_entpos 378800
  post p      rax 12
  callers 1259c5c-1259c5d
hook sk_traj 1455380
  pre  regs
  pre  from   r8 12
  pre  vel    r9 12
  pre  stk    rsp 0x58
  post probe  @rdx+0x24c 0x5c
  callers 1256340-125c000
hook sk_locator 36a0c80
  post m      @rdx 0x40
  callers 1256340-125c000
hook sk_hastarget 28a8970
  post regs
  callers 125ba0f-125ba10 12572c4-12572c5 1257c96-1257c97 125bcac-125bcad
hook sk_turn 28c8f30
  pre  q      r8 0x1c
  post regs
  post d      @rdx 12
  callers 1256340-125c000
hook sk_elapsed 3676890
  post regs
  callers 1256340-125c000
hook sk_root 369f210
  post d      @r8 12
  post r      @r9 12
  callers 1256340-125c000
hook sk_animrate 28cc700
  post regs
  callers 1256340-125c000
hook sk_vert 1053150
  post regs
  post dy     @rdx 4
  callers 1256340-125c000
hook sk_cushion afa230
  pre  regs
  pre  disp   r9 12
  post out    @rdx 12
  callers 1256340-125c000
hook sk_findcomp 29bd860
  pre  regs
  post regs
  post rw     rax+0x158 1
  callers 1256340-125c000
hook sk_findcomp2 29bea20
  pre  regs
  post regs
  callers 1256340-125c000
hook sk_sweephit 2beea10
  pre  h      rcx 4
  post regs
  callers 1256340-125c000
hook sk_hitpos 2bf1a40
  post p      rax 12
  callers 1256340-125c000
hook sk_sweep 2c00900
  pre  regs
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  pre  stk    rsp 0x48
  post h      rax 4
  callers 1256340-125c000
hook sk_bands 3098730
  pre  cnt    rcx+8 4
  post b      rax 0x100
  callers 1256340-125c000
hook sk_move fbe2c0
  post m      rax+0xd0 4
  callers 1256340-125c000
hook sk_tag 28f3ac0
  post regs
  callers 1256340-125c000
hook sk_kickvalid 36a0d30
  post regs
  callers 1256340-125c000
hook sk_kickloc 36a0c00
  post m      @rdx 0x40
  callers 1256340-125c000
hook sk_tsentry b58280
  post regs
  callers 1256340-125c000
hook sk_tsquery b580b0
  pre  regs
  pre  stk    rsp 0x30
  post regs
  post d      @rdx 12
  callers 1256340-125c000
hook sk_setphase 3676910
  pre  regs
  callers 1256340-125c000
hook sk_damage 10b7ff0
  pre  regs
  callers 1256340-125c000
hook sk_hunttarget f3d8f0
  pre  regs
  callers 1256340-125c000
hook sk_huntpoint f3d860
  pre  regs
  pre  p      rdx 12
  callers 1256340-125c000
hook sk_meleeend 10ba7e0
  pre  regs
  callers 1256340-125c000
hook sk_meleeflag 10ba890
  pre  regs
  callers 1256340-125c000
hook sk_vrelease 1053560
  pre  regs
  callers 1256340-125c000
hook sk_animreq fbb0a0
  pre  regs
  callers 1256340-125c000
hook sk_movervel 350f0e0
  post v      @rdx 12
  callers 1256340-125c000
hook sk_mgrvel 350b810
  pre  regs
  post v      @rdx 12
  callers 1256340-125c000
hook sk_stateexit 1248590
  pre  regs
  pre  this   rcx 0x5c8
  post this   @rcx 0x5c8
  callers 1256340-125c000
hook sk_basebegin 1247e20
  pre  regs
  pre  this   rcx 0x5c8
  post this   @rcx 0x5c8
  callers 1256340-125c000
hook sk_baseexit 12474f0
  pre  regs
  pre  this   rcx 0x5c8
  post this   @rcx 0x5c8
  callers 1256340-125c000
hook sk_cushrel afa4a0
  pre  regs
  callers 1256340-125c000
hook sk_channel ab2650
  pre  regs
  callers 1256340-125c000
hook sk_attackend 10b6c30
  pre  regs
  callers 1256340-125c000
hook sk_huntreset f3d7a0
  pre  regs
  callers 1256340-125c000
hook sk_vreset 10537b0
  pre  regs
  callers 1256340-125c000

# Every anim clip request 0x28ce180(hchar, &handle, class hash r8d, ...) with its return address: which class the
# melee move plays for the kick (the TweakSync code only reads the clip's time and root motion).
hook sk_clipreq 28ce180
  pre  regs
  pre  ret    rsp 8
  max_calls_per_frame 16
