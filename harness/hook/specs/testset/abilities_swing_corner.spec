# Swing corner (port-abilities, docs/re/abilities/swing-corner.md, tests/abilities/swing_corner_test.cpp).
# Driver HeroStateSwingCornerLocal (rcx, 0x1a8); cache = [rcx+0x128]; mover = [cache+0xf8];
# HeroSwingCornerConfig = [[[cache+0x80]+0x48]+0x1218]; HTM = [rcx+0x110]. Hooks on shared RVAs keep the names
# of state-machine.spec.

# Per-frame update (dt in xmm1): speed, SwingCornerCollision path/arc queries, motion, effects.
hook sc_update 1385fa0
  pre  regs
  pre  drv    rcx 0x1a8
  pre  actor  [rcx+0x10] 0xb0
  pre  xform  [[rcx+0x10]] 0x7c
  pre  clock  img+0xc10e6e0 0x30
  pre  mgy    [[rcx+0x128]+0xf8]+0x1b8 4
  pre  mgr    [[rcx+0x128]+0xf8]+0x24c 1
  pre  tm802  [rcx+0x110]+0x802 1
  pre  cfg    [[[[rcx+0x128]+0x80]+0x48]+0x1218] 0xd0
  post drv    @rcx 0x1a8

# OnEnter(this, TransitionData* rdx).
hook sc_enter 1384bb0
  pre  regs
  pre  td     rdx 0x40
  pre  xform  [[rcx+0x10]] 0x7c
  pre  mover  [[rcx+0x128]+0xf8] 0x6e0
  post drv    @rcx 0x1a8

# CheckTransitions; al = transitioned.
hook sc_check 1384e80
  pre  drv    rcx 0x1a8
  pre  actor  [rcx+0x10] 0xb0
  pre  clock  img+0xc10e6e0 0x30
  pre  cfg    [[[[rcx+0x128]+0x80]+0x48]+0x1218] 0xd0
  post regs
hook sc_roll_held 1138c50
  post regs

# SwingCornerCollision (component in rcx): StartPathCollision, path results, radius, arc poll, IssueArcCollision.
hook sc_path_start 10062e0
  pre  regs
  pre  pivot  rdx 12
  pre  vel    r8 12
hook sc_path_results 10060f0
  pre  regs
hook sc_path_radius 10057f0
  pre  regs
  post regs
hook sc_arc_poll 1005fc0
  pre  regs
  post arc    @rcx+0x68 4
hook sc_arc_issue 10058e0
  pre  regs
  pre  pivot  rdx 12
  pre  vel    r8 12

# HeroTraversalTracker momentum (rcx = tracker; rate xmm1, cap xmm2, decay delay xmm3).
hook trk_aero_momentum f2d830
  pre  regs
hook trk_momentum f2d8d0
  pre  regs

# Mover kinematic set (rcx = mover, rdx = position, r8 = facing, r9b = 1).
hook mover_set 3514920
  pre  regs
  pre  pos    rdx 12
  pre  face   r8 12
  max_calls_per_frame 16

# Exit callees (names as in state-machine.spec).
hook TM_TransitionWallRun 1127070
  pre  regs
  post regs
hook TM_TransitionSwing 1119d70
  pre  regs
  post regs
hook TM_TransitionJump 1105420
  pre  regs
  post regs
hook fn_f2fcf0 f2fcf0
  pre  regs
  post regs
hook hero_request_transition 119fac0
  pre  regs
  pre  data  r8 0x100
  post regs

# Entry: HTM slot 121 TransitionSwingCorner 0x111a870(tm, flags, arg). Component table probe windows for
# CornerTetherPerk 0xb6b0be0 (slot 190 of 1024) and HeroSwingCornerTargeting 0xb223940 (slot 916), image
# base aligned to 64 KB. The Roll queries are recorded: several actions can share one input slot through
# heap bindings the input object dump cannot resolve.
hook TM_TransitionSwingCorner 111a870
  pre  regs
  pre  sctm    rcx+0x700 0x420
  pre  scglob  img+0x99e7a04 1
  pre  scdbg   img+0xb223c44 1
  pre  scncomp [rcx+0x10]+0x88 2
  pre  scperk  [[rcx+0x10]+0x80]+0xbe0 0x100
  pre  sctgt   [[rcx+0x10]+0x80]+0x3940 0x100
  post regs
hook in_down 1056910
  callers 111a870-111affe
  pre  regs
  post regs
hook in_held 1056430
  callers 111a870-111affe
  pre  regs
  post regs
hook sc_target 10ff020
  callers 111a870-111affe
  pre  comp    rcx+0x68 1
  post regs
hook sc_cast 2c00950
  callers 111a870-111affe
  pre  from    r8 12
  pre  to      r9 12
hook sc_hitpos 2bf1a40
  callers 111a870-111affe
  post pos     rax 12
hook SSM_RequestState 3676d30
  pre  regs
  pre  data   r8 0x100
  post regs
